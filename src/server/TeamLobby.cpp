#include "TeamLobby.h"

#include <set>
#include <algorithm>
#include <chrono>
#include <iostream>

#include "raknet/RakServer.h"
#include "raknet/BitStream.h"

using namespace team;

// a running game whose last player lost the connection waits this long (frames) for someone to take a seat
static const int ORPHAN_FRAMES = 75 * 120;

TeamLobby::TeamLobby(RakServer& server, int fps) : mServer(server), mFps(fps)
{
	mThread = std::thread([this]() { loop(); });
}

TeamLobby::~TeamLobby()
{
	mRun = false;
	mThread.join();
}

void TeamLobby::inject(const packet_ptr& packet)
{
	std::lock_guard<std::mutex> lock(mInboxMutex);
	mInbox.push_back(packet);
}

void TeamLobby::playerLeft(PlayerID id)
{
	std::lock_guard<std::mutex> lock(mInboxMutex);
	mLeftInbox.push_back(id);
}

int TeamLobby::roomCount() const
{
	std::lock_guard<std::mutex> lock(mStateMutex);
	return (int)mRooms.size();
}

int TeamLobby::runningGames() const
{
	std::lock_guard<std::mutex> lock(mStateMutex);
	return (int)std::count_if(mRooms.begin(), mRooms.end(), [](const Room& r) { return r.match != nullptr; });
}

void TeamLobby::send(const RakNet::BitStream& s, PlayerID to, bool reliable)
{
	mServer.Send(&s, HIGH_PRIORITY, reliable ? RELIABLE_ORDERED : UNRELIABLE_SEQUENCED, 0, to, false);
}

void TeamLobby::loop()
{
	using clock = std::chrono::steady_clock;
	const auto dt = std::chrono::nanoseconds(1000000000LL / mFps);
	auto next = clock::now();
	while (mRun)
	{
		std::deque<packet_ptr> packets;
		std::deque<PlayerID> left;
		{
			std::lock_guard<std::mutex> lock(mInboxMutex);
			packets.swap(mInbox);
			left.swap(mLeftInbox);
		}
		{
			std::lock_guard<std::mutex> lock(mStateMutex);
			for (auto& p : packets)
				handle(p);
			for (auto& id : left)
			{
				leave(id, true);
				mClients.erase(id);
			}
			bool countChanged = false;
			for (auto& r : mRooms)
			{
				if (!r.match && !r.done && r.countdown > 0)
				{
					// starting: called off when a seat came free, else one second per number, then the match
					const int before = (r.countdown - 1) / mFps;
					if (std::any_of(r.seats.begin(), r.seats.end(), [](const Seat& s) { return s.kind == SEAT_FREE; }))
						r.countdown = 0;
					else if (--r.countdown == 0)
						tryStart(r);
					countChanged |= r.countdown == 0 || (r.countdown - 1) / mFps != before;
					continue;
				}
				if (!r.match || r.done)
					continue;
				if (humans(r) > 0)
				{
					r.orphanFrames = 0;
					step(r);
				}
				else if (++r.orphanFrames > ORPHAN_FRAMES)
				{
					// nobody came back: the game is over
					std::cout << "team: room " << r.id << " closed, nobody came back\n";
					end(r, -1);
				}
			}
			auto before = mRooms.size();
			mRooms.remove_if([](const Room& r) { return r.done; });
			if (mRooms.size() != before || countChanged)
				sendRooms();
		}
		next += dt;
		auto now = clock::now();
		if (next < now - std::chrono::milliseconds(200))
			next = now;     // fell far behind: don't try to catch up
		std::this_thread::sleep_until(next);
	}
}

TeamLobby::Room* TeamLobby::room(unsigned short id)
{
	for (auto& r : mRooms)
		if (r.id == id && !r.done)
			return &r;
	return nullptr;
}

int TeamLobby::humans(const Room& r) const
{
	return (int)std::count_if(r.seats.begin(), r.seats.end(), [](const Seat& s) { return s.kind == SEAT_PLAYER; });
}

int TeamLobby::seatOf(const Room& r, PlayerID id, bool second)
{
	for (size_t k = 0; k < r.seats.size(); ++k)
		if (r.seats[k].kind == SEAT_PLAYER && r.seats[k].id == id && r.seats[k].second == second)
			return (int)k;
	return -1;
}

RoomInfo TeamLobby::info(const Room& r) const
{
	RoomInfo i;
	i.id = r.id;
	i.mode = r.mode;
	i.settings = r.settings;
	i.running = r.match != nullptr;
	i.countdown = r.countdown > 0 ? (r.countdown - 1) / mFps : -1;
	if (r.hasHost)
		i.hostSeat = seatOf(r, r.host);
	for (auto& s : r.seats)
	{
		i.kind.push_back(s.kind);
		i.name.push_back(s.name);
		i.power.push_back(s.power);
		i.color.push_back(s.kind == team::SEAT_PLAYER ? s.color : 0);
	}
	return i;
}

void TeamLobby::sendRooms(const PlayerID* only)
{
	RakNet::BitStream s;
	header(s, TM_ROOMS);
	unsigned char n = (unsigned char)std::min<size_t>(mRooms.size(), 40);
	s.Write(n);
	int k = 0;
	for (auto& r : mRooms)
		if (k++ < n)
			writeRoom(s, info(r));
	if (only)
	{
		send(s, *only);
		return;
	}
	for (auto& c : mClients)
	{
		Room* r = room(c.second.room);
		if (!r || !r->match)     // players in a running game don't need the list
			send(s, c.first);
	}
	// the players in rooms that have not started: their seat may have moved (a seat change, a new mode)
	if (!only)
		for (auto& c : mClients)
			if (c.second.room && !c.second.watching)
				if (Room* r = room(c.second.room))
					if (!r->match)
						sendInRoom(c.first, c.second.room);
}

void TeamLobby::sendInRoom(PlayerID id, unsigned short roomId)
{
	// with the player's own seat in it (names are not unique: a client cannot find itself by its name)
	int seat = -1, second = -1;
	if (Room* r = roomId ? room(roomId) : nullptr)
	{
		seat = seatOf(*r, id);
		second = seatOf(*r, id, true);
	}
	RakNet::BitStream s;
	header(s, TM_INROOM);
	s.Write(roomId);
	s.Write((unsigned char)(seat < 0 ? 255 : seat));
	s.Write((unsigned char)(second < 0 ? 255 : second));
	send(s, id);
}

void TeamLobby::sendSeats(Room& r)
{
	RakNet::BitStream s;
	header(s, TM_SEATS);
	s.Write((unsigned char)r.seats.size());
	for (auto& seat : r.seats)
	{
		s.Write((unsigned char)seat.kind);
		writeStr(s, seat.name);
		s.Write(seat.color);
	}
	forEveryone(r, [&](PlayerID id) { send(s, id); });
}

void TeamLobby::handle(const packet_ptr& packet)
{
	RakNet::BitStream s(packet->data, packet->length, false);
	unsigned char id = 0, sub = 0;
	if (!s.Read(id) || id != ID_TEAM || !s.Read(sub))
		return;
	const PlayerID who = packet->playerId;

	if (sub == TM_HELLO)
	{
		unsigned char proto = 0;
		std::string name;
		unsigned int color = 0;
		unsigned char power = 0;
		if (!s.Read(proto))
			return;
		if (proto != PROTOCOL)
		{
			// another version: say so, or the client takes this for a server without team games
			RakNet::BitStream v;
			header(v, TM_VERSION);
			v.Write(PROTOCOL);
			send(v, who);
			return;
		}
		if (!readStr(s, name) || !s.Read(color) || !s.Read(power))
			return;
		leave(who, false);
		Client& c = mClients[who];
		c.name = name.empty() ? "Blobby" : name;
		c.color = color;
		c.power = (unsigned char)clampPower(power);
		c.room = 0;
		sendRooms(&who);
		return;
	}

	auto ci = mClients.find(who);
	if (ci == mClients.end())
		return;    // must say hello first
	Client& c = ci->second;

	switch (sub)
	{
		case TM_CREATE:
		{
			unsigned char mode = 0, touches = 0, stw = 0, flags = 0;
			unsigned short width = 0;
			if (!s.Read(mode) || !s.Read(width) || !s.Read(touches) || !s.Read(stw) || !s.Read(flags))
				return;
			if (mode < 1 || mode > 3)
				return;
			leave(who, false);
			mRooms.emplace_back();
			Room& r = mRooms.back();
			r.id = mNextRoom++;
			if (mNextRoom == 0) mNextRoom = 1;
			r.mode = (Mode)mode;
			r.settings.width = std::max(600, std::min<int>(1400, width));
			r.settings.maxTouches = std::min<int>(touches, 50);
			r.settings.scoreToWin = std::max(1, std::min<int>(stw ? stw : 15, 50));
			r.settings.setFlags(flags);
			r.seats.resize(playersFor(r.mode));
			Seat& seat = r.seats[0];
			seat.kind = SEAT_PLAYER;
			seat.id = who;
			seat.name = c.name;
			seat.color = c.color;
			seat.power = c.power;
			r.host = who;
			r.hasHost = true;
			c.room = r.id;
			std::cout << "team: " << c.name << " opened room " << r.id << " (" << modeName(r.mode) << ")\n";
			sendInRoom(who, r.id);
			sendRooms();
			break;
		}
		case TM_JOIN:
		{
			unsigned short rid = 0;
			if (!s.Read(rid))
				return;
			Room* r = room(rid);
			if (!r || r->match || c.room == rid)
				return;
			auto freeSeat = std::find_if(r->seats.begin(), r->seats.end(), [](const Seat& x) { return x.kind == SEAT_FREE; });
			if (freeSeat == r->seats.end())
				return;
			leave(who, false);
			r = room(rid);       // leave() may have changed the list
			if (!r) return;
			freeSeat = std::find_if(r->seats.begin(), r->seats.end(), [](const Seat& x) { return x.kind == SEAT_FREE; });
			freeSeat->kind = SEAT_PLAYER;
			freeSeat->id = who;
			freeSeat->name = c.name;
			freeSeat->color = c.color;
			freeSeat->power = c.power;
			c.room = rid;
			sendInRoom(who, rid);
			sendRooms();
			break;
		}
		case TM_SEAT:
		{
			unsigned char to = 0;
			Room* r = room(c.room);
			if (!s.Read(to) || !r || r->match || to >= r->seats.size() || r->seats[to].kind != SEAT_FREE)
				return;
			const int from = seatOf(*r, who);
			if (from >= 0)
				std::swap(r->seats[from], r->seats[to]);
			sendRooms();
			break;
		}
		case TM_PLAYER2:
		{
			// a second player on the same device: sits down, moves, changes its blob or leaves
			unsigned char to = 255, power = 0;
			std::string name;
			unsigned int color = 0;
			Room* r = room(c.room);
			if (!s.Read(to) || !readStr(s, name) || !s.Read(color) || !s.Read(power))
				return;
			if (!r || c.watching || seatOf(*r, who) < 0)
				return;
			const int from = seatOf(*r, who, true);
			if (r->match)
			{
				// a running game: only a bot's seat, which keeps its blob character (as TM_TAKE)
				if (from >= 0 || to >= r->seats.size() || r->seats[to].kind != SEAT_BOT)
					return;
			}
			else if (to == 255)
			{
				if (from >= 0)
					r->seats[from] = Seat();
				sendRooms();
				break;
			}
			else if (to >= r->seats.size() || (to != from && r->seats[to].kind != SEAT_FREE))
				return;
			if (from >= 0 && from != to)
				std::swap(r->seats[from], r->seats[to]);
			Seat& seat = r->seats[to];
			if (r->match)
				power = seat.power;
			seat = Seat();
			seat.kind = SEAT_PLAYER;
			seat.id = who;
			seat.second = true;
			seat.name = name.empty() ? "Blobby 2" : name;
			seat.color = color;
			seat.power = (unsigned char)clampPower(power);
			if (r->match)
			{
				sendInRoom(who, r->id);
				sendStart(*r, who, seatOf(*r, who));
				sendSeats(*r);
			}
			sendRooms();
			break;
		}
		case TM_ADDBOT:
		{
			unsigned char at = 255;
			Room* r = room(c.room);
			if (!s.Read(at) || !r || r->match)
				return;
			Seat* seat = nullptr;
			if (at < r->seats.size() && r->seats[at].kind == SEAT_FREE)
				seat = &r->seats[at];
			for (auto& x : r->seats)
				if (!seat && x.kind == SEAT_FREE)
					seat = &x;
			if (!seat)
				return;
			seat->kind = SEAT_BOT;
			seat->name = "BOT " + std::to_string(++mBotCounter % 100);
			seat->color = 0x808080;
			seat->power = (unsigned char)(mBotCounter % POWER_COUNT);   // the bots take turns with the characters
			seat->bot.reset(new Bot(1));
			sendRooms();
			break;
		}
		case TM_BEGIN:
		{
			// the host starts the room, once every seat is taken
			Room* r = room(c.room);
			if (!r || r->match || c.watching || !r->hasHost || r->host != who)
				return;
			if (std::any_of(r->seats.begin(), r->seats.end(), [](const Seat& st) { return st.kind == SEAT_FREE; }))
				return;
			if (r->countdown)
			{
				// START during the countdown: skip it
				r->countdown = 0;
				tryStart(*r);
			}
			else
				r->countdown = 4 * mFps;
			sendRooms();
			break;
		}
		case TM_SETTINGS:
		{
			// the host changes the rules before the start
			unsigned char mode = 0, touches = 0, stw = 0, flags = 0;
			unsigned short width = 0;
			Room* r = room(c.room);
			if (!s.Read(mode) || !s.Read(width) || !s.Read(touches) || !s.Read(stw) || !s.Read(flags))
				return;
			if (!r || r->match || r->countdown || c.watching || !r->hasHost || r->host != who || mode < 1 || mode > 3)
				return;
			r->settings.width = std::max(600, std::min<int>(1400, width));
			r->settings.maxTouches = std::min<int>(touches, 50);
			r->settings.scoreToWin = std::max(1, std::min<int>(stw ? stw : 15, 50));
			r->settings.setFlags(flags);
			if ((Mode)mode != r->mode)
			{
				// another mode, another number of seats per side: the players keep their side where they can,
				// then bots fill what is left; a mode with fewer seats than players is refused
				const std::vector<int> newSides = seatSides((Mode)mode);
				if (humans(*r) <= (int)newSides.size())
				{
					const std::vector<int> oldSides = seatSides(r->mode);
					std::vector<Seat> seats(newSides.size());
					std::vector<bool> used(r->seats.size(), false);
					for (int pass = 0; pass < 2; ++pass)
						for (size_t k = 0; k < r->seats.size(); ++k)
						{
							Seat& old = r->seats[k];
							const bool player = old.kind == SEAT_PLAYER;
							if (used[k] || old.kind == SEAT_FREE || (pass == 0) != player)
								continue;
							// the same side first, then any free seat
							int to = -1;
							for (size_t n = 0; n < seats.size() && to < 0; ++n)
								if (seats[n].kind == SEAT_FREE && newSides[n] == oldSides[k]) to = (int)n;
							for (size_t n = 0; n < seats.size() && to < 0 && player; ++n)
								if (seats[n].kind == SEAT_FREE) to = (int)n;
							if (to >= 0)
							{
								seats[to] = std::move(old);
								used[k] = true;
							}
						}
					r->seats = std::move(seats);
					r->mode = (Mode)mode;
				}
			}
			sendRooms();
			break;
		}
		case TM_BOTPOWER:
		{
			// the host picks the bots' blobs before the start
			unsigned char seat = 0, p = 0;
			if (!s.Read(seat) || !s.Read(p))
				return;
			Room* r = room(c.room);
			if (!r || r->match || r->countdown || c.watching || !r->hasHost || r->host != who || seat >= r->seats.size()
				|| r->seats[seat].kind != SEAT_BOT)
				return;
			r->seats[seat].power = (unsigned char)clampPower(p);
			sendRooms();
			break;
		}
		case TM_POWER:
		{
			unsigned char p = 0;
			if (!s.Read(p))
				return;
			c.power = (unsigned char)clampPower(p);
			// in a room that has not started: the seat changes too
			Room* r = room(c.room);
			if (r && !r->match && !c.watching)
			{
				for (auto& seat : r->seats)
					if (seat.kind == SEAT_PLAYER && seat.id == who && !seat.second)
						seat.power = c.power;
				sendRooms();
			}
			break;
		}
		case TM_WATCH:
		{
			unsigned short rid = 0;
			if (!s.Read(rid))
				return;
			Room* r = room(rid);
			if (!r || !r->match || c.room == rid)
				return;
			leave(who, false);
			r = room(rid);
			if (!r || !r->match) return;
			r->watchers.push_back(who);
			c.room = rid;
			c.watching = true;
			sendStart(*r, who, 255);
			break;
		}
		case TM_TAKE:
		{
			// a running game: take a bot's seat (a new player, or one coming back after losing the connection).
			// The seat keeps its blob character: every client simulates the match with it
			unsigned short rid = 0;
			unsigned char at = 255;
			if (!s.Read(rid) || !s.Read(at))
				return;
			Room* r = room(rid);
			if (!r || !r->match || at >= r->seats.size() || r->seats[at].kind != SEAT_BOT)
				return;
			leave(who, false);
			r = room(rid);
			if (!r || !r->match || r->seats[at].kind != SEAT_BOT)
				return;
			Seat& seat = r->seats[at];
			seat.kind = SEAT_PLAYER;
			seat.id = who;
			seat.second = false;
			seat.name = c.name;
			seat.color = c.color;
			seat.bot.reset();
			seat.inputs.clear();
			seat.last = 0;
			seat.lead = 0;
			c.room = rid;
			c.watching = false;
			r->orphanFrames = 0;
			std::cout << "team: " << c.name << " took seat " << (int)at << " in room " << r->id << "\n";
			sendInRoom(who, rid);
			sendStart(*r, who, at);
			sendSeats(*r);
			sendRooms();
			break;
		}
		case TM_CHAT:
		{
			std::string text;
			unsigned char team = 0;
			Room* r = room(c.room);
			if (!r || !readStr(s, text, CHAT_MAX) || !s.Read(team))
				return;
			for (auto& ch : text)
				if ((unsigned char)ch < 32) ch = ' ';
			if (text.find_first_not_of(' ') == std::string::npos)
				return;
			RakNet::BitStream out;
			header(out, TM_CHAT);
			writeStr(out, c.name);
			writeStr(out, text, CHAT_MAX);
			out.Write((unsigned char)(team ? 1 : 0));
			if (!team)
			{
				forEveryone(*r, [&](PlayerID id) { send(out, id); });
				break;
			}
			// team message: the players on the sender's side; a spectator's goes
			// to the other spectators
			if (c.watching)
			{
				for (auto& w : r->watchers)
					send(out, w);
				break;
			}
			const std::vector<int> sides = seatSides(r->mode);
			const int own = seatOf(*r, who);
			const int mySide = own >= 0 ? sides[own] : -1;
			std::set<PlayerID> to;     // two players on one device: once
			for (size_t i = 0; i < r->seats.size(); ++i)
				if (r->seats[i].kind == SEAT_PLAYER && sides[i] == mySide)
					to.insert(r->seats[i].id);
			for (const auto& id : to)
				send(out, id);
			break;
		}
		case TM_LEAVE:
			leave(who, false);
			sendRooms(&who);
			break;
		case TM_INPUT:
		{
			unsigned int frame = 0;
			unsigned char n = 0;
			Room* r = room(c.room);
			if (!s.Read(frame) || !s.Read(n) || n == 0 || n > 64 || !r || !r->match)
				return;
			unsigned char bits[2][64];   // the player's, then the second player's on the same device
			for (int i = 0; i < n; ++i)
				if (!s.Read(bits[0][i]))
					return;
			bool two = true;
			for (int i = 0; i < n && two; ++i)
				two = s.Read(bits[1][i]);
			const unsigned int nextFrame = r->match->state().frame + 1;
			for (auto& seat : r->seats)
				if (seat.kind == SEAT_PLAYER && seat.id == who && (two || !seat.second))
				{
					seat.lead = (int)frame - (int)nextFrame;
					for (int i = 0; i < n; ++i)
					{
						unsigned int f = frame - (n - 1 - i);
						if (f >= nextFrame && f < nextFrame + 600)
							seat.inputs[f] = bits[seat.second][i];
					}
				}
			break;
		}
		default:
			break;
	}
}

void TeamLobby::leave(PlayerID id, bool disconnected)
{
	auto ci = mClients.find(id);
	if (ci == mClients.end() || ci->second.room == 0)
		return;
	Room* r = room(ci->second.room);
	ci->second.room = 0;
	if (ci->second.watching)
	{
		ci->second.watching = false;
		if (r)
			r->watchers.erase(std::remove(r->watchers.begin(), r->watchers.end(), id), r->watchers.end());
		if (!disconnected)
			sendInRoom(id, 0);
		return;
	}
	if (!r)
		return;
	for (auto& seat : r->seats)
		if (seat.kind == SEAT_PLAYER && seat.id == id)
		{
			if (r->match)
			{
				// game on: a bot takes over the seat, named after the player, who can take it back
				seat.kind = SEAT_BOT;
				seat.second = false;
				seat.name = seat.name.substr(0, 25) + " (BOT)";
				seat.bot.reset(new Bot(1));
				seat.inputs.clear();
			}
			else
			{
				seat = Seat();
			}
		}
	if (r->hasHost && r->host == id)
	{
		// the next player in the room is the host now
		r->hasHost = false;
		for (auto& seat : r->seats)
			if (seat.kind == SEAT_PLAYER)
			{
				r->host = seat.id;
				r->hasHost = true;
				break;
			}
	}
	if (!disconnected)
		sendInRoom(id, 0);
	if (humans(*r) == 0)
	{
		if (r->match && disconnected)
		{
			// the last player lost the connection: the game waits (see loop) for a player to take a seat
			sendSeats(*r);
			sendRooms();
			return;
		}
		if (r->match)
			end(*r, -1);
		r->done = true;
	}
	else if (r->match)
		sendSeats(*r);
	sendRooms();
}

template <class F> void TeamLobby::forEveryone(Room& r, F f)
{
	// (a second player has no connection of its own)
	for (auto& seat : r.seats)
		if (seat.kind == SEAT_PLAYER && !seat.second)
			f(seat.id);
	for (auto& w : r.watchers)
		f(w);
}

void TeamLobby::sendStart(Room& r, PlayerID to, int you)
{
	const std::vector<int> sides = seatSides(r.mode);
	RakNet::BitStream s;
	header(s, TM_START);
	s.Write(r.id);
	s.Write((unsigned char)r.mode);
	s.Write((unsigned short)r.settings.width);
	s.Write((unsigned char)r.settings.maxTouches);
	s.Write((unsigned char)r.settings.scoreToWin);
	s.Write(r.settings.flags());
	s.Write((unsigned char)r.seats.size());
	s.Write((unsigned char)you);    // 255: spectator
	for (size_t i = 0; i < r.seats.size(); ++i)
	{
		s.Write((unsigned char)sides[i]);
		s.Write((unsigned char)r.seats[i].kind);
		writeStr(s, r.seats[i].name);
		s.Write(r.seats[i].color);
		s.Write(r.seats[i].power);
	}
	const int second = seatOf(r, to, true);
	s.Write((unsigned char)(second < 0 ? 255 : second));
	send(s, to);
}

void TeamLobby::tryStart(Room& r)
{
	if (r.match || std::any_of(r.seats.begin(), r.seats.end(), [](const Seat& s) { return s.kind == SEAT_FREE; }))
		return;
	const std::vector<int> sides = seatSides(r.mode);
	for (size_t i = 0; i < r.seats.size() && i < (size_t)MAX_SLOTS; ++i)
		r.settings.power[i] = r.seats[i].power;
	r.match.reset(new Match(sides, r.settings));
	r.match->takeEvents();
	for (size_t you = 0; you < r.seats.size(); ++you)
		if (r.seats[you].kind == SEAT_PLAYER && !r.seats[you].second)
			sendStart(r, r.seats[you].id, (int)you);
	std::cout << "team: room " << r.id << " started (" << modeName(r.mode) << ", court " << r.settings.width
			  << ", touches " << r.settings.maxTouches << ")\n";
	sendRooms();
}

void TeamLobby::step(Room& r)
{
	Match& m = *r.match;
	const unsigned int f = m.state().frame + 1;
	Input in[MAX_SLOTS];
	for (size_t i = 0; i < r.seats.size(); ++i)
	{
		Seat& seat = r.seats[i];
		if (seat.kind == SEAT_BOT)
		{
			in[i] = seat.bot->think(m, (int)i);
			continue;
		}
		auto it = seat.inputs.find(f);
		if (it != seat.inputs.end())
			seat.last = it->second;
		// no input for this frame: the player's last one is held
		seat.inputs.erase(seat.inputs.begin(), seat.inputs.upper_bound(f));
		in[i] = Input::fromBits(seat.last);
	}
	m.step(in);
	m.takeEvents();

	for (auto& seat : r.seats)
	{
		if (seat.kind != SEAT_PLAYER || seat.second)
			continue;
		RakNet::BitStream s;
		header(s, TM_STATE);
		s.Write((char)std::max(-127, std::min(127, seat.lead)));
		writeState(s, m.state());
		send(s, seat.id, false);
	}
	if (!r.watchers.empty())
	{
		RakNet::BitStream s;
		header(s, TM_STATE);
		s.Write((char)0);
		writeState(s, m.state());
		for (auto& w : r.watchers)
			send(s, w, false);
	}

	if (m.state().winner >= 0)
		end(r, m.state().winner);
}

void TeamLobby::end(Room& r, int winner)
{
	RakNet::BitStream s;
	header(s, TM_END);
	s.Write((char)winner);
	for (auto& seat : r.seats)
		if (seat.kind == SEAT_PLAYER && !seat.second)
		{
			send(s, seat.id);
			auto c = mClients.find(seat.id);
			if (c != mClients.end())
				c->second.room = 0;
		}
	for (auto& w : r.watchers)
	{
		send(s, w);
		auto c = mClients.find(w);
		if (c != mClients.end()) { c->second.room = 0; c->second.watching = false; }
	}
	r.watchers.clear();
	r.done = true;
	std::cout << "team: room " << r.id << " over, winner side " << winner << "\n";
}
