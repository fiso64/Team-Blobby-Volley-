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
#include "RenderManager.h"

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
	const uint8_t* previewPowers = nullptr;   // the blobs' powers in the preview (none: normal blobs)
	bool showModes = true;    // mode buttons next to the preview (not before a local 1 vs 1)
	void load();
	void save() const;
private:
	std::string mWidthText, mTouchText;
	unsigned mWidthCursor = 0, mTouchCursor = 0;
	int mShownWidth = -1, mShownTouches = -1;
};

/// Options, GAME RULES: court length, touches, rule set and dash
class RulesState : public State
{
public:
	RulesState();
	void step_impl() override;
	const char* getStateName() const override { return "RulesState"; }
private:
	RulesEditor mEditor;
	std::vector<std::string> mRuleSets;   // rules/*.lua without the extension
	int mRuleSet = 0;
	bool mDashView = false;     // the DASH view instead of the rules
};

/// nightly, before a local match (the cog next to START or PLAY AGAIN): the one screen for it. A live
/// preview of the match as set up (two CPUs play it), the two players with their blobs under their halves
/// of the court, the match rules under them
class MatchSetupState : public State
{
public:
	MatchSetupState();
	void step_impl() override;
	const char* getStateName() const override { return "MatchSetupState"; }
private:
	/// < TEXT > in a box of width w: -1 / +1 for the arrows, +1 for a click on the text, else 0
	int stepper(float x, float y, float w, const std::string& text);
	void blobCard(float x, float y, float w, int side);
	void panel(float x, float y, float w, float h, const Color& stripe);
	RulesEditor mEditor;
	std::vector<std::string> mRuleSets;
	int mRuleSet = 0;
	bool mDashView = false;
	bool mOpponentCpu = true;
	int mCpuLevel = 2;
	uint8_t mPower[2] = {0, 0};
	Color mColor[2];
	std::unique_ptr<team::Match> mDemo;
	team::Bot mBots[2] = {team::Bot(1), team::Bot(1)};
	int mDemoKey = -1;
	int mDemoFrames = 0;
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
	void room(const team::RoomInfo& r);
	void seatLabel(const team::RoomInfo& r, int seat, float cx, float y, float w, int infoLines, bool locked);
	// the room's show: who sits where since when, the room filling, the countdown
	struct SeatShow
	{
		std::string who;          // kind and name: someone else here starts an entrance
		bool bot = false;
		float enter = -100;       // when its entrance starts (seconds, SDL ticks)
		bool started = false, landed = false;
		int power = -1;
		float burst = -100;       // when it changed its power
	};
	SeatShow mShow[4];
	unsigned short mShowRoom = 0;
	bool mIntroPlayed = false;   // this match's entrances
	std::vector<std::pair<float, CourtView::StageEvent>> mRecent;   // the last second's, with their time
	bool mShowFull = false;
	float mSlamTime = -100;
	int mShowCount = -1;
	float mCountTime = -100;
	void openRoom(team::Mode mode, const team::Settings& set);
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
	bool mDashView = false;     // the host's DASH view of the room
	int mRoomPage = 0;          // the page of the room list
	int mInputDelay = 1;        // frames (config.xml network_input_delay, default 1)
	bool mQuitAsked = false;
	RulesEditor mEditor;
	int mLastScore[2] = {0, 0};
	// the own blob (team/Power.h; config.xml power_left)
	int mPower = 0;

};
