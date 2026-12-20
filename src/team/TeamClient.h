/*=============================================================================
Client side of the team / rollback games: connection, rooms, and the match
with rollback prediction. No drawing here, so headless tests use the same code.

Rollback: the client runs mPredFrame a few frames ahead of the newest server
state. Every new server state is taken as the truth, and the frames after it
are simulated again with the own recorded inputs and the other players' last
known inputs. What jumps because of that (a remote blob changed direction, it
hit the ball) is eased in with a decaying display offset.
=============================================================================*/
#pragma once

#include <chrono>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "TeamMatch.h"
#include "TeamProtocol.h"

class RakClient;

namespace team
{

class Client
{
public:
	enum class Status { CONNECTING, NO_TEAMS, OTHER_VERSION, FAILED, LOBBY, PLAYING, ENDED };

	Client();
	~Client();

	void connect(const std::string& host, int port, const std::string& name, unsigned int color);

	/// call once per frame (75 fps); `input` is the local player's input for this frame
	/// second: the input of the second player on this device (if there is one)
	void update(const Input& input, const Input& second = Input());

	Status status() const { return mStatus; }
	/// OTHER_VERSION: the server's team protocol is newer than this game's (else older)
	bool serverNewer() const { return mServerProtocol > PROTOCOL; }
	const std::vector<RoomInfo>& rooms() const { return mRooms; }
	unsigned short myRoom() const { return mMyRoom; }
	/// the own seat in the own room before its start (-1: none)
	int myRoomSeat() const { return mMyRoomSeat; }
	/// the seat of the second player on this device there (-1: none)
	int myRoomSeat2() const { return mMyRoomSeat2; }
	/// the server knows two players on one device (known once in a room)
	bool canPlayer2() const { return mCanPlayer2; }
	/// who the second player on this device is (sent with setPlayer2)
	void setPlayer2Identity(const std::string& name, unsigned int color, int power);
	/// the second player sits down on a free seat of the own room, or moves there; its own seat again: its blob
	/// changed; -1: leaves. In a running room: takes a bot's seat
	void setPlayer2(int seat);
	/// the own room's host: may change its rules and start it
	bool isRoomHost() const { const RoomInfo* r = myRoomInfo(); return r && r->hostSeat >= 0 && r->hostSeat == mMyRoomSeat; }
	/// the own room's mode and rules (host only, before the start)
	void setRoomSettings(Mode mode, const Settings& set);
	/// a bot's blob in the own room (host only, before the start)
	void setBotPower(int seat, int power);
	const RoomInfo* myRoomInfo() const;

	void create(Mode mode, const Settings& s);
	void join(unsigned short room);
	void moveSeat(int seat);
	void addBot(int seat = 255);
	/// start the own room's match (every seat must be taken)
	void begin();
	/// the own blob character (team::Power): sent with the hello, and right away when connected
	void setPower(int power);
	int power() const { return mPower; }
	/// the character of a seat in the running game
	int power(int seat) const { return mSettings.power[seat]; }
	void leave();
	/// watch a running room as a spectator
	void watch(unsigned short room);
	/// play in a running room: take the place of the bot in `seat` (also to come back after a lost connection)
	void take(unsigned short room, int seat);
	/// the name sent to the server; a bot that took a player's seat is called "NAME (BOT)"
	const std::string& myName() const { return mName; }
	/// spectator message to everyone in the room
	/// team: only the players of the own side (spectators: only the spectators)
	void chat(const std::string& text, bool team = false);
	bool spectating() const { return mSpectator; }
	struct ChatLine { std::string name, text; unsigned int at; bool team = false; };   // at: nowMs()
	static unsigned int nowMs()
	{
		return (unsigned int)std::chrono::duration_cast<std::chrono::milliseconds>(
			std::chrono::steady_clock::now().time_since_epoch()).count();
	}
	const std::vector<ChatLine>& chatLines() const { return mChat; }
	/// back to the room list after a game
	void backToLobby();

	// --- during a game
	const Settings& settings() const { return mSettings; }
	Mode mode() const { return mMode; }
	int seats() const { return (int)mSides.size(); }
	int mySeat() const { return mMySeat; }
	/// the second player's on this device (-1: none)
	int mySeat2() const { return mMySeat2; }
	int side(int seat) const { return mSides[seat]; }
	const std::string& name(int seat) const { return mNames[seat]; }
	unsigned int color(int seat) const { return mColors[seat]; }
	bool isBot(int seat) const { return mKinds[seat] == SEAT_BOT; }

	/// predicted state (what the local player sees, without smoothing)
	const State& predicted() const;
	/// predicted state with the eased-in corrections: draw this
	State display() const;
	/// newest state from the server (scores are taken from here)
	const State& confirmed() const { return mConfirmed; }
	/// events of newly predicted frames (for sounds); cleared by the call
	std::vector<Event> takeEvents();
	int winner() const { return mWinner; }

	// --- stats for tests and the debug line
	int framesAhead() const { return (int)mPredFrame - (int)mConfirmed.frame; }
	unsigned int predictedFrame() const { return mPredFrame; }
	/// input delay: the own input of now is used this many frames later, so the client needs to
	/// predict that much less (set before a game starts)
	void setInputDelay(int frames) { mInputDelay = std::max(0, std::min(8, frames)); }
	int lead() const { return mLead; }
	int ping() const;
	float lastCorrection() const { return mLastCorrection; }
	float ownCorrection() const { return mOwnCorrection; }
	const Match* predictedMatch() const { return mSim.get(); }

private:
	void receive();
	void handle(RakNet::BitStream& s, unsigned char sub);
	void sendInput();
	void startGame(RakNet::BitStream& s);
	Input inputFor(unsigned int frame, int seat, const State& base) const;
	void advance(int frames, const Input& local, const Input& second);
	/// sends through RakNet, or through the simulated link (BLOBBY_NET_SIM)
	void send(const RakNet::BitStream& s, bool reliable);
	void flushSimulated();

	std::unique_ptr<RakClient> mNet;
	int mPower = 0;

	// BLOBBY_NET_SIM="one-way ms,jitter ms,loss %": a bad link for testing. Every team message
	// waits one-way + up to jitter ms in each direction (so it can overtake another, as on the
	// internet); unreliable ones (inputs, states) are lost with the given chance
	struct SimPacket { double due; std::vector<unsigned char> data; bool reliable; };
	int mInputDelay = 0;
	// display smoothing: share of a correction kept each frame (BLOBBY_NET_SMOOTH="blob,ball" for tests)
	float mDecayBlob, mDecayBall;
	bool mSimOn = false;
	double mSimDelay = 0, mSimJitter = 0, mSimLoss = 0;
	std::vector<SimPacket> mSimOut, mSimIn;
	double simDue() const;
	Status mStatus = Status::CONNECTING;
	std::string mName;
	unsigned int mColor = 0;
	int mHelloTimer = 0;
	bool mHelloSent = false;
	unsigned char mServerProtocol = 0;   // told by a server with another one (TM_VERSION)

	std::vector<RoomInfo> mRooms;
	unsigned short mMyRoom = 0;
	int mMyRoomSeat = -1, mMyRoomSeat2 = -1;
	bool mCanPlayer2 = false;
	std::string mName2;
	unsigned int mColor2 = 0;
	int mPower2 = 0;

	// game
	Mode mMode = Mode::TWO_VS_TWO;
	Settings mSettings;
	std::vector<int> mSides;
	std::vector<unsigned char> mKinds;
	std::vector<std::string> mNames;
	std::vector<unsigned int> mColors;
	int mMySeat = -1, mMySeat2 = -1;
	int mWinner = -1;

	std::unique_ptr<Match> mSim;      // predicted match at mPredFrame
	State mConfirmed;
	bool mHaveConfirmed = false;
	bool mNewConfirmed = false;
	unsigned int mPredFrame = 0;
	std::map<unsigned int, unsigned char> mMyInputs, mMyInputs2;   // frame -> bits; the second player's
	int mLead = 0;
	std::vector<int> mLeadWindow;   // the leads of the last states, newest last
	bool mSpectator = false;
	std::vector<ChatLine> mChat;
	int mTick = 0;
	int mLeadTimer = 0;
	int mBurst = 1;
	int mBurstTimer = 0;
	bool mClockStarted = false;
	std::chrono::steady_clock::time_point mClockStart;
	long mClockFrames = 0;
	std::vector<Event> mEvents;

	// display smoothing
	Vector2 mBlobOffset[MAX_SLOTS];
	Vector2 mBallOffset;
	float mLastCorrection = 0;
	float mOwnCorrection = 0;
};

}
