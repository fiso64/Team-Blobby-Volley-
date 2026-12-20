#include "TeamClient.h"
#include "Global.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cmath>

#include "raknet/RakClient.h"
#include "raknet/PacketEnumerations.h"

namespace team
{

namespace
{
	// inputs should reach the server just before they are needed: the smallest lead of the last
	// second (so the jitter of the link is in it) is kept between these
	const int TARGET_LEAD_MIN = 1;
	const int TARGET_LEAD_MAX = 2;
	const size_t LEAD_WINDOW = 75;   // states (one second) the smallest lead is taken over
	const float DECAY_BLOB = 0.85f;
	const float DECAY_BALL = 0.80f;
	const float SNAP = 150.f;
}

Client::Client() : mNet(new RakClient()), mDecayBlob(DECAY_BLOB), mDecayBall(DECAY_BALL)
{
	if (const char* smooth = std::getenv("BLOBBY_NET_SMOOTH"))
		std::sscanf(smooth, "%f,%f", &mDecayBlob, &mDecayBall);
	if (const char* sim = std::getenv("BLOBBY_NET_SIM"))
	{
		mSimOn = std::sscanf(sim, "%lf,%lf,%lf", &mSimDelay, &mSimJitter, &mSimLoss) >= 1;
		if (mSimOn)
			std::fprintf(stderr, "team: simulated link %.0f ms one way, %.0f ms jitter, %.1f%% loss\n", mSimDelay, mSimJitter, mSimLoss);
	}
}

double Client::simDue() const
{
	const double now = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count();
	return now + mSimDelay + mSimJitter * (std::rand() / (double)RAND_MAX);
}

void Client::send(const RakNet::BitStream& s, bool reliable)
{
	if (!mSimOn)
	{
		mNet->Send(&s, HIGH_PRIORITY, reliable ? RELIABLE_ORDERED : UNRELIABLE_SEQUENCED, 0);
		return;
	}
	if (!reliable && std::rand() / (double)RAND_MAX * 100 < mSimLoss)
		return;
	const unsigned char* d = s.GetData();
	mSimOut.push_back({simDue(), std::vector<unsigned char>(d, d + s.GetNumberOfBytesUsed()), reliable});
	flushSimulated();
}

void Client::flushSimulated()
{
	const double now = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count();
	// reliable messages keep their order (RakNet orders them); unreliable ones go when due
	for (size_t i = 0; i < mSimOut.size();)
	{
		SimPacket& p = mSimOut[i];
		bool blocked = false;
		if (p.reliable)
			for (size_t j = 0; j < i; ++j) blocked |= mSimOut[j].reliable;
		if (p.due <= now && !blocked)
		{
			RakNet::BitStream s(p.data.data(), (unsigned)p.data.size(), false);
			mNet->Send(&s, HIGH_PRIORITY, p.reliable ? RELIABLE_ORDERED : UNRELIABLE_SEQUENCED, 0);
			mSimOut.erase(mSimOut.begin() + i);
		}
		else
			++i;
	}
}

Client::~Client()
{
	if (mNet)
		mNet->Disconnect(50);
}

void Client::connect(const std::string& host, int port, const std::string& name, unsigned int color)
{
	mName = name;
	mColor = color;
	mStatus = Status::CONNECTING;
	mHelloTimer = 0;
	mHelloSent = false;
	// RakNet's thread sends and receives once per cycle: sleep 1 ms (not 10), so nothing waits there
	if (!mNet->Connect(host.c_str(), port, 0, 0, RAKNET_THREAD_SLEEP_TIME))
		mStatus = Status::FAILED;
}

int Client::ping() const
{
	// with the simulated link, its round trip on top of the real one
	return mNet->GetLastPing() + (mSimOn ? (int)(2 * mSimDelay + mSimJitter) : 0);
}

const RoomInfo* Client::myRoomInfo() const
{
	for (auto& r : mRooms)
		if (r.id == mMyRoom)
			return &r;
	return nullptr;
}

void Client::create(Mode mode, const Settings& set)
{
	RakNet::BitStream s;
	header(s, TM_CREATE);
	s.Write((unsigned char)mode);
	s.Write((unsigned short)set.width);
	s.Write((unsigned char)set.maxTouches);
	s.Write((unsigned char)set.scoreToWin);
	s.Write(set.flags());
	send(s, true);
}

void Client::join(unsigned short room)
{
	RakNet::BitStream s;
	header(s, TM_JOIN);
	s.Write(room);
	send(s, true);
}

void Client::moveSeat(int seat)
{
	RakNet::BitStream s;
	header(s, TM_SEAT);
	s.Write((unsigned char)seat);
	send(s, true);
}

void Client::setPlayer2Identity(const std::string& name, unsigned int color, int power)
{
	mName2 = name;
	mColor2 = color;
	mPower2 = clampPower(power);
}

void Client::setPlayer2(int seat)
{
	RakNet::BitStream s;
	header(s, TM_PLAYER2);
	s.Write((unsigned char)(seat < 0 ? 255 : seat));
	writeStr(s, mName2);
	s.Write(mColor2);
	s.Write((unsigned char)mPower2);
	send(s, true);
}

void Client::addBot(int seat)
{
	RakNet::BitStream s;
	header(s, TM_ADDBOT);
	s.Write((unsigned char)seat);
	send(s, true);
}

void Client::setRoomSettings(Mode mode, const Settings& set)
{
	RakNet::BitStream s;
	header(s, TM_SETTINGS);
	s.Write((unsigned char)mode);
	s.Write((unsigned short)set.width);
	s.Write((unsigned char)set.maxTouches);
	s.Write((unsigned char)set.scoreToWin);
	s.Write(set.flags());
	send(s, true);
}

void Client::setBotPower(int seat, int power)
{
	RakNet::BitStream s;
	header(s, TM_BOTPOWER);
	s.Write((unsigned char)seat);
	s.Write((unsigned char)clampPower(power));
	send(s, true);
}

void Client::begin()
{
	RakNet::BitStream s;
	header(s, TM_BEGIN);
	send(s, true);
}

void Client::leave()
{
	RakNet::BitStream s;
	header(s, TM_LEAVE);
	send(s, true);
	mMyRoom = 0;
	mMyRoomSeat = mMyRoomSeat2 = -1;
	if (mStatus == Status::PLAYING || mStatus == Status::ENDED)
		mStatus = Status::LOBBY;
}

void Client::watch(unsigned short room)
{
	RakNet::BitStream s;
	header(s, TM_WATCH);
	s.Write(room);
	send(s, true);
}

void Client::take(unsigned short room, int seat)
{
	RakNet::BitStream s;
	header(s, TM_TAKE);
	s.Write(room);
	s.Write((unsigned char)seat);
	send(s, true);
}

void Client::chat(const std::string& text, bool team)
{
	RakNet::BitStream s;
	header(s, TM_CHAT);
	writeStr(s, text, CHAT_MAX);
	s.Write((unsigned char)(team ? 1 : 0));
	send(s, true);
}

void Client::backToLobby()
{
	if (mStatus == Status::ENDED)
		mStatus = Status::LOBBY;
}

const State& Client::predicted() const
{
	static State empty;
	return mSim ? mSim->state() : empty;
}

State Client::display() const
{
	State s = predicted();
	for (int i = 0; i < s.slots; ++i)
		s.blob[i].pos += mBlobOffset[i];
	s.ballPos += mBallOffset;
	return s;
}

std::vector<Event> Client::takeEvents()
{
	std::vector<Event> e;
	e.swap(mEvents);
	return e;
}

void Client::receive()
{
	if (mSimOn)
		flushSimulated();
	while (packet_ptr p = mNet->Receive())
	{
		if (mSimOn && p->data[0] == ID_TEAM && p->length > 1)
		{
			// the simulated link: states may be lost, everything waits
			const bool reliable = p->data[1] != TM_STATE;
			if (reliable || std::rand() / (double)RAND_MAX * 100 >= mSimLoss)
				mSimIn.push_back({simDue(), std::vector<unsigned char>(p->data, p->data + p->length), reliable});
			continue;
		}
		switch (p->data[0])
		{
			case ID_CONNECTION_REQUEST_ACCEPTED:
			{
				RakNet::BitStream s;
				header(s, TM_HELLO);
				s.Write(PROTOCOL);
				writeStr(s, mName);
				s.Write(mColor);
				s.Write((unsigned char)mPower);
				send(s, true);
				mHelloSent = true;
				mHelloTimer = 0;
				break;
			}
			case ID_CONNECTION_ATTEMPT_FAILED:
			case ID_NO_FREE_INCOMING_CONNECTIONS:
			case ID_DISCONNECTION_NOTIFICATION:
			case ID_CONNECTION_LOST:
				mStatus = Status::FAILED;
				break;
			case ID_TEAM:
				if (p->length > 1)
				{
					RakNet::BitStream s(p->data, p->length, false);
					s.IgnoreBytes(2);
					handle(s, p->data[1]);
				}
				break;
			default:
				break;
		}
	}
	if (mSimOn)
	{
		const double now = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count();
		for (size_t i = 0; i < mSimIn.size();)
		{
			SimPacket& p = mSimIn[i];
			bool blocked = false;
			if (p.reliable)
				for (size_t j = 0; j < i; ++j) blocked |= mSimIn[j].reliable;
			if (p.due <= now && !blocked)
			{
				std::vector<unsigned char> data;
				data.swap(p.data);
				mSimIn.erase(mSimIn.begin() + i);
				RakNet::BitStream s(data.data(), (unsigned)data.size(), false);
				s.IgnoreBytes(2);
				handle(s, data[1]);
			}
			else
				++i;
		}
	}
}

void Client::handle(RakNet::BitStream& s, unsigned char sub)
{
	switch (sub)
	{
		case TM_ROOMS:
		{
			unsigned char n = 0;
			if (!s.Read(n)) return;
			std::vector<RoomInfo> rooms(n);
			for (auto& r : rooms)
				if (!readRoom(s, r)) return;
			mRooms = rooms;
			if (mStatus == Status::CONNECTING)
				mStatus = Status::LOBBY;
			break;
		}
		case TM_INROOM:
		{
			unsigned char seat = 255;
			s.Read(mMyRoom);
			s.Read(seat);
			mMyRoomSeat = mMyRoom && seat != 255 ? seat : -1;
			seat = 255;
			mCanPlayer2 = s.Read(seat);     // an older server does not send it
			mMyRoomSeat2 = mCanPlayer2 && mMyRoom && seat != 255 ? seat : -1;
			break;
		}
		case TM_VERSION:
			if (mStatus == Status::CONNECTING && s.Read(mServerProtocol))
				mStatus = Status::OTHER_VERSION;
			break;
		case TM_START:
			startGame(s);
			break;
		case TM_STATE:
		{
			if (mStatus != Status::PLAYING) return;
			unsigned char lead = 0;   // a signed byte: read unsigned, cast back (plain char is unsigned on ARM)
			State st = mConfirmed;
			if (!s.Read(lead) || !readState(s, st)) return;
			if (mHaveConfirmed && st.frame <= mConfirmed.frame) return;
			for (int i = 0; i < st.slots; ++i)
				st.blob[i].side = mSides[i];
			mConfirmed = st;
			mHaveConfirmed = true;
			mNewConfirmed = true;
			mLead = (signed char)lead;
			mLeadWindow.push_back(mLead);
			if (mLeadWindow.size() > LEAD_WINDOW)
				mLeadWindow.erase(mLeadWindow.begin());
			break;
		}
		case TM_SEATS:
		{
			unsigned char n = 0;
			if (!s.Read(n) || n != mKinds.size()) return;
			for (int i = 0; i < n; ++i)
			{
				if (!s.Read(mKinds[i]) || !readStr(s, mNames[i]) || !s.Read(mColors[i])) return;
			}
			break;
		}
		case TM_CHAT:
		{
			ChatLine l;
			unsigned char team = 0;
			if (!readStr(s, l.name) || !readStr(s, l.text, CHAT_MAX) || !s.Read(team)) return;
			l.team = team != 0;
			l.at = nowMs();
			mChat.push_back(l);
			if (mChat.size() > 20) mChat.erase(mChat.begin());
			break;
		}
		case TM_END:
		{
			unsigned char w = 255;
			s.Read(w);
			mWinner = (signed char)w;
			mStatus = Status::ENDED;
			mMyRoom = 0;
			mMyRoomSeat = mMyRoomSeat2 = -1;
			break;
		}
		default:
			break;
	}
}

void Client::setPower(int power)
{
	mPower = clampPower(power);
	if (mHelloSent && mStatus != Status::FAILED)
	{
		RakNet::BitStream s;
		header(s, TM_POWER);
		s.Write((unsigned char)mPower);
		send(s, true);
	}
}

void Client::startGame(RakNet::BitStream& s)
{
	for (auto& p : mSettings.power) p = POWER_NONE;
	unsigned short room;
	unsigned char mode, touches, stw, flags, n, you;
	unsigned short width;
	if (!s.Read(room) || !s.Read(mode) || !s.Read(width) || !s.Read(touches) || !s.Read(stw) || !s.Read(flags) || !s.Read(n) || !s.Read(you) || n > MAX_SLOTS
		|| (you >= n && you != 255))
		return;
	mSpectator = you == 255;
	mChat.clear();
	mMode = (Mode)mode;
	mSettings.width = width;
	mSettings.maxTouches = touches;
	mSettings.scoreToWin = stw;
	mSettings.setFlags(flags);
	mSides.assign(n, 0);
	mKinds.assign(n, 0);
	mNames.assign(n, "");
	mColors.assign(n, 0);
	for (int i = 0; i < n; ++i)
	{
		unsigned char side, kind;
		unsigned char power = 0;
		if (!s.Read(side) || !s.Read(kind) || !readStr(s, mNames[i]) || !s.Read(mColors[i]) || !s.Read(power))
			return;
		mSettings.power[i] = (uint8_t)clampPower(power);
		mSides[i] = side;
		mKinds[i] = kind;
	}
	mMySeat = mSpectator ? -1 : you;
	unsigned char second = 255;
	mMySeat2 = !mSpectator && s.Read(second) && second < n ? second : -1;
	mWinner = -1;
	mSim.reset(new Match(mSides, mSettings));
	mSim->takeEvents();
	mConfirmed = mSim->state();
	mHaveConfirmed = false;
	mNewConfirmed = false;
	mMyInputs.clear();
	mMyInputs2.clear();
	mEvents.clear();
	for (auto& o : mBlobOffset) o = Vector2();
	mBallOffset = Vector2();
	// start ahead of the server by about the round trip plus the target lead
	mPredFrame = (unsigned)std::max(4, ping() * 75 / 1000 + TARGET_LEAD_MIN + 2 - mInputDelay);
	for (unsigned f = 1; f <= mPredFrame + mInputDelay; ++f)
		mMyInputs[f] = mMyInputs2[f] = 0;
	{
		Input none[MAX_SLOTS];
		for (unsigned f = 1; f <= mPredFrame; ++f)
			mSim->step(none);
		mSim->takeEvents();
	}
	mClockStarted = false;
	mLeadTimer = 0;
	mLeadWindow.clear();
	mStatus = Status::PLAYING;
}

Input Client::inputFor(unsigned int frame, int seat, const State& base) const
{
	if (seat == mMySeat || seat == mMySeat2)
	{
		const auto& mine = seat == mMySeat ? mMyInputs : mMyInputs2;
		auto it = mine.upper_bound(frame);
		if (it != mine.begin())
		{
			--it;
			return Input::fromBits(it->second);
		}
		return Input();
	}
	// other players: assume they keep doing what they did in the newest server state
	return Input::fromBits(base.input[seat]);
}

void Client::advance(int frames, const Input& local, const Input& second)
{
	// record and send the own input for the new frames
	// (with an input delay, the input of now is for a later frame; the frames until then already
	// have theirs from earlier calls)
	for (int k = 0; k < frames; ++k)
	{
		mMyInputs[mPredFrame + 1 + k + mInputDelay] = local.bits();
		mMyInputs2[mPredFrame + 1 + k + mInputDelay] = second.bits();
	}
	const unsigned int newFrame = mPredFrame + frames;

	// 1. the old prediction, continued with the same assumptions
	std::unique_ptr<Match> old(new Match(*mSim));
	const State base = mHaveConfirmed ? mConfirmed : mSim->state();
	for (unsigned f = mPredFrame + 1; f <= newFrame; ++f)
	{
		Input in[MAX_SLOTS];
		for (int i = 0; i < old->state().slots; ++i)
			in[i] = inputFor(f, i, base);
		old->step(in);
		auto ev = old->takeEvents();
		if (!mNewConfirmed)
			mEvents.insert(mEvents.end(), ev.begin(), ev.end());
	}

	if (mNewConfirmed && mHaveConfirmed && mConfirmed.frame < newFrame)
	{
		// 2. rollback: start from the server state and replay up to the new frame
		std::unique_ptr<Match> fresh(new Match(mSides, mSettings));
		fresh->setState(mConfirmed);
		for (unsigned f = mConfirmed.frame + 1; f <= newFrame; ++f)
		{
			Input in[MAX_SLOTS];
			for (int i = 0; i < mConfirmed.slots; ++i)
				in[i] = inputFor(f, i, mConfirmed);
			fresh->step(in);
			auto ev = fresh->takeEvents();
			if (f > mPredFrame)
				mEvents.insert(mEvents.end(), ev.begin(), ev.end());
		}
		// 3. ease in whatever moved
		const State& a = old->state();
		const State& b = fresh->state();
		float worst = 0;
		for (int i = 0; i < b.slots; ++i)
		{
			Vector2 d = a.blob[i].pos - b.blob[i].pos;
			mBlobOffset[i] += d;
			worst = std::max(worst, d.length());
			if (i == mMySeat) mOwnCorrection = d.length();
			if (i == mMySeat && d.length() > 0 && std::getenv("TEAM_TRACE"))
			{
				auto it = mMyInputs.find(mConfirmed.frame);
				std::fprintf(stderr, "own corr %.1f pred %u conf %u lead %d srvin %d mine %d\n", d.length(), mPredFrame, mConfirmed.frame, mLead,
					(int)mConfirmed.input[i], it == mMyInputs.end() ? -1 : (int)it->second);
			}
		}
		Vector2 db = a.ballPos - b.ballPos;
		// a ball that was just served or reset jumps on purpose
		if (a.ballValid == b.ballValid && a.running == b.running)
			mBallOffset += db;
		worst = std::max(worst, db.length());
		mLastCorrection = worst;
		mSim = std::move(fresh);
	}
	else if (mNewConfirmed && mHaveConfirmed)
	{
		// server already ahead of us (we fell behind): jump to it
		mSim.reset(new Match(mSides, mSettings));
		mSim->setState(mConfirmed);
		mPredFrame = mConfirmed.frame;
		mNewConfirmed = false;
		return;
	}
	else
	{
		mSim = std::move(old);
	}
	mNewConfirmed = false;
	mPredFrame = newFrame;

	// forget inputs the server has used
	if (mHaveConfirmed)
		for (auto* mine : {&mMyInputs, &mMyInputs2})
			mine->erase(mine->begin(), mine->lower_bound(mConfirmed.frame > 64 ? mConfirmed.frame - 64 : 0));

	for (int i = 0; i < MAX_SLOTS; ++i)
	{
		mBlobOffset[i] = mBlobOffset[i] * mDecayBlob;
		if (mBlobOffset[i].length() > SNAP) mBlobOffset[i] = Vector2();
	}
	mBallOffset = mBallOffset * mDecayBall;
	if (mBallOffset.length() > SNAP) mBallOffset = Vector2();
}

void Client::sendInput()
{
	RakNet::BitStream s;
	header(s, TM_INPUT);
	// the newest input known is for mPredFrame + the input delay; the server's lead counts it,
	// so the client then keeps that many frames less ahead of the server
	const unsigned int newest = mPredFrame + mInputDelay;
	s.Write(newest);
	int n = std::min<int>(INPUT_REDUNDANCY, (int)newest);
	s.Write((unsigned char)n);
	for (const auto* mine : {&mMyInputs, &mMyInputs2})
	{
		if (mine == &mMyInputs2 && mMySeat2 < 0)
			break;
		for (int i = n - 1; i >= 0; --i)
		{
			auto it = mine->find(newest - i);
			s.Write((unsigned char)(it == mine->end() ? 0 : it->second));
		}
	}
	send(s, false);
}

void Client::update(const Input& input, const Input& second)
{
	receive();
	mTick++;

	if (mStatus == Status::CONNECTING && mHelloSent && ++mHelloTimer > 75 * 3)
		mStatus = Status::NO_TEAMS;     // connected, but the server never answered the team hello

	if (mStatus != Status::PLAYING || !mSim)
		return;

	if (mSpectator)
	{
		// spectators show the server's states as they come: nothing to predict
		if (mNewConfirmed)
		{
			mSim.reset(new Match(mSides, mSettings));
			mSim->setState(mConfirmed);
			mPredFrame = mConfirmed.frame;
			mNewConfirmed = false;
		}
		return;
	}

	// run the simulation by the clock, not by drawn frames: a phone that draws
	// 60 or fewer frames a second must still run 75 game frames a second, or
	// its inputs reach the server late and the server has to guess them
	const auto now = std::chrono::steady_clock::now();
	if (!mClockStarted)
	{
		mClockStarted = true;
		mClockStart = now;
		mClockFrames = 0;
	}
	const double elapsed = std::chrono::duration<double>(now - mClockStart).count();
	long due = (long)(elapsed * 75.0) - mClockFrames;
	if (due > 8)
	{
		// a long stall (app in background): do not try to catch up in one go
		mClockFrames += due - 8;
		due = 8;
	}
	int frames = (int)std::max(0L, due);
	mClockFrames += frames;

	// a slow device sends its frames in bursts; the oldest frame of a burst
	// must still be early enough, so the wanted lead grows with the burst size
	if (frames > mBurst) mBurst = frames;
	if (++mBurstTimer >= 150)
	{
		mBurstTimer = 0;
		mBurst = std::max(1, frames);
	}
	const int extra = std::min(mBurst, 4) - 1;

	// keep the inputs arriving just early enough: the smallest lead of the last second between
	// TARGET_LEAD_MIN and MAX, one frame more or less at a time (inputs already late: catch up
	// faster). After a change the window starts over, and only a full one may take a frame away,
	// so the leads from before the change do not count
	if (mHaveConfirmed && ++mLeadTimer >= (mLead < 0 ? 6 : 18))
	{
		mLeadTimer = 0;
		const int minLead = mLeadWindow.empty() ? mLead : *std::min_element(mLeadWindow.begin(), mLeadWindow.end());
		int change = 0;
		if (mLead < 0) change = std::min(3, TARGET_LEAD_MIN + extra - mLead);
		else if (mLeadWindow.size() >= 10 && minLead < TARGET_LEAD_MIN + extra) change = 1;
		else if (mLeadWindow.size() >= LEAD_WINDOW && minLead > TARGET_LEAD_MAX + extra && frames > 0) change = -1;
		if (change != 0)
		{
			frames += change;
			mLeadWindow.clear();
		}
	}
	if (frames > 0)
	{
		advance(frames, input, second);
		sendInput();
	}
	else if (mNewConfirmed)
	{
		advance(0, input, second);
	}
}

}
