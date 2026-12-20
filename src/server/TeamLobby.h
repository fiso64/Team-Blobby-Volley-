/*=============================================================================
Server side of the team / rollback games (protocol in team/TeamProtocol.h):
rooms with seats, bots on demand, and the running games. Runs its own thread
at 75 fps; the network thread only hands packets in through inject().
Nothing here touches the classic 1 vs 1 match maker.
=============================================================================*/

#pragma once

#include <atomic>
#include <deque>
#include <list>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "raknet/NetworkTypes.h"
#include "team/TeamMatch.h"
#include "team/TeamBot.h"
#include "team/TeamProtocol.h"

class RakServer;

class TeamLobby
{
public:
	explicit TeamLobby(RakServer& server, int fps = 75);
	~TeamLobby();

	/// ID_TEAM packets, called from the network thread
	void inject(const packet_ptr& packet);
	/// a connection closed, called from the network thread
	void playerLeft(PlayerID id);

	int roomCount() const;
	int runningGames() const;

private:
	struct Client
	{
		std::string name;
		unsigned int color = 0;
		unsigned char power = 0;   // team::Power
		unsigned short room = 0;
		bool watching = false;   // in `room` as a spectator
	};
	struct Seat
	{
		team::SeatKind kind = team::SEAT_FREE;
		PlayerID id;
		bool second = false;   // the second player of that connection (two on one device)
		std::string name;
		unsigned int color = 0;
		unsigned char power = 0;
		std::unique_ptr<team::Bot> bot;
		std::map<unsigned int, unsigned char> inputs;   // frame -> bits
		unsigned char last = 0;
		int lead = 0;
	};
	struct Room
	{
		unsigned short id = 0;
		team::Mode mode = team::Mode::TWO_VS_TWO;
		team::Settings settings;
		std::vector<Seat> seats;
		std::unique_ptr<team::Match> match;
		std::vector<PlayerID> watchers;
		bool done = false;
		PlayerID host;          // decides the rules and starts; passes on when they leave
		int countdown = 0;      // frames until the start (0: not starting)
		bool hasHost = false;
		int orphanFrames = 0;   // frames without any human player: the game waits for one to come back
	};

	void loop();
	void handle(const packet_ptr& packet);
	void leave(PlayerID id, bool disconnected);
	Room* room(unsigned short id);
	team::RoomInfo info(const Room& r) const;
	void sendRooms(const PlayerID* only = nullptr);
	void sendInRoom(PlayerID id, unsigned short room);
	void sendSeats(Room& r);
	void tryStart(Room& r);
	void sendStart(Room& r, PlayerID to, int you);
	template <class F> void forEveryone(Room& r, F f);
	void step(Room& r);
	void end(Room& r, int winner);
	void send(const RakNet::BitStream& s, PlayerID to, bool reliable = true);
	int humans(const Room& r) const;
	/// the seat of a connection's player (second: of the second player on that device), or -1
	static int seatOf(const Room& r, PlayerID id, bool second = false);

	RakServer& mServer;
	int mFps;
	std::atomic<bool> mRun{true};
	std::thread mThread;

	std::mutex mInboxMutex;
	std::deque<packet_ptr> mInbox;
	std::deque<PlayerID> mLeftInbox;

	mutable std::mutex mStateMutex;
	std::map<PlayerID, Client> mClients;
	std::list<Room> mRooms;
	unsigned short mNextRoom = 1;
	int mBotCounter = 0;
};
