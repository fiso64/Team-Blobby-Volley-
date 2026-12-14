/*=============================================================================
Nightly screens: game rules (court length, touches) and team / rollback games
online (rooms, seats, bots, the game itself).
=============================================================================*/
#pragma once

#include "Global.h"
#include <memory>
#include <string>

#include "State.h"
#include "team/TeamClient.h"
#include "team/TeamBot.h"
#include "Color.h"

class InputSource;
class LocalInputSource;
class IMGUI;

/// slider + number box + preview for court length and touches; used by the
/// rules screen and when a room is created
class RulesEditor
{
public:
	RulesEditor();
	/// returns true when a value changed
	bool draw(IMGUI& imgui, float top, bool compact);
	int width = 800;
	int touches = 3;          // 0 = no limit
	// the dash (local games and new rooms, every mode): which sides dash, and how
	enum { SIDES_OFF, SIDES_BOTH, SIDES_LEFT, SIDES_RIGHT };
	int dashSides = SIDES_OFF;
	int dashWays = 1;           // team::DASH_SIDEWAYS or DASH_ALL, for the sides that dash
	bool dashBoost = true;      // a hit during or just after a dash is faster
	int dashDelay = 1;          // team::DashDelay (SHORT)
	/// team::DashMode of a side (0 = left)
	int dashMode(int side) const;
	void setDashModes(int left, int right);
	/// dashSides as a word: OFF, BOTH, LEFT, RIGHT
	const char* sidesText() const;
	/// the DASH view (ways, delay, fast hits): returns true when it is closed (OK or back)
	bool drawDash(IMGUI& imgui, bool back);
	int previewMode = 3;      // team::Mode of the preview
	bool showModes = true;    // mode buttons next to the preview (not before a local 1 vs 1)
	void load();
	void save() const;
private:
	std::string mWidthText, mTouchText;
	unsigned mWidthCursor = 0, mTouchCursor = 0;
	int mShownWidth = -1, mShownTouches = -1;
};

/// one blob character (team/Power.h) with a live demo: a CPU plays with the power on a small court
class BlobPicker
{
public:
	/// channel: the renderer keeps the effects of each demo apart
	explicit BlobPicker(int channel) : mChannel(channel) {}
	/// x, y: top left; w: width (the demo is 3/4 as high). Returns true when the power changed.
	bool draw(IMGUI& imgui, float x, float y, float w, int& power, const std::string& title, const Color& color);
private:
	std::unique_ptr<team::Match> mDemo;
	team::Bot mBots[2] = {team::Bot(0), team::Bot(1)};
	int mPower = -1;
	int mChannel;
	int mFrames = 0;
};

/// nightly, before a local game: both sides choose their blob, then the game starts
class BlobSelectState : public State
{
public:
	BlobSelectState();
	void step_impl() override;
	const char* getStateName() const override { return "BlobSelectState"; }
private:
	int mPower[2] = {0, 0};
	bool mRightHuman = false;
	Color mColor[2];
	BlobPicker mPicker[2] = {BlobPicker(101), BlobPicker(102)};
};

class RulesState : public State
{
public:
	/// startGame: shown after a local game (PLAY AGAIN): START begins a new local game
	explicit RulesState(bool startGame = false);
	void step_impl() override;
	const char* getStateName() const override { return "RulesState"; }
private:
	RulesEditor mEditor;
	bool mStartGame = false;
	bool mOpponentCpu = true;   // before a local game: the right blob is a CPU or player 2
	int mCpuLevel = 2;          // botlevel index
	std::vector<std::string> mRuleSets;   // rules/*.lua without the extension
	int mRuleSet = 0;
	bool mDashView = false;     // the DASH view instead of the rules
};

class TeamOnlineState : public State
{
public:
	/// lan: reached from the LAN list (back goes there)
	/// rejoin: after a lost connection, go straight back into the old seat if a bot still holds it
	TeamOnlineState(const std::string& host, int port, bool lan = false, bool rejoin = false);
	~TeamOnlineState() override;
	void step_impl() override;
	const char* getStateName() const override { return "TeamOnlineState"; }
	bool showBackButton() const override;

private:
	void lobby();
	void createPanel();
	void room(const team::RoomInfo& r);
	void game();
	void playSounds();
	team::Input localInput();
	void makeInput(PlayerSide side);
	void chatStrip(bool canWrite);

	std::unique_ptr<team::Client> mClient;
	std::string mHost;   // the server, for its classic 1 vs 1 lobby
	int mPort = 0;
	bool mLan = false;
	void backToServerList();
	void openClassicLobby();
	std::shared_ptr<LocalInputSource> mInput;
	std::shared_ptr<LocalInputSource> mInput2;   // keyboard: the other key set works too
	int mInputSide = -1;
	// dash: the players' dash keys (input options), or a touch far from the blob
	int mPrevTarget = -1;
	// chat
	bool mChatActive = false;
	bool mChatTeam = false;   // the open line goes to the own team only
	std::string mChatText;
	unsigned mChatCursor = 0;
	// dash trail: recent positions of each dashing blob
	std::vector<Vector2> mTrail[4];
	unsigned mSelected = 0;
	unsigned short mTakeRoom = 0;     // a running room: choosing which bot's place to take
	unsigned short mRejoinSeen = 0;   // the room with the own old seat, selected once
	int mAutoRejoin = 0;              // frames left to take the own old seat as soon as the room list shows it
	                                  // (the server notices a lost connection only after some seconds)
	bool mWasPlaying = false;         // a game was on: a lost connection offers RECONNECT
	void takePanel();
	bool mCreating = false;
	bool mDashView = false;     // the DASH view of the new-room panel
	int mInputDelay = 1;        // frames (config.xml network_input_delay, default 1)
	bool mQuitAsked = false;
	int mCreateMode = 2;
	RulesEditor mEditor;
	int mLastScore[2] = {0, 0};
	// the own blob (team/Power.h; config.xml power_left)
	int mPower = 0;
	bool mBlobView = false;
	BlobPicker mPicker{103};
	void blobView();
};
