#include "TeamStates.h"

#include <algorithm>
#include <iostream>
#include <cctype>
#include <cmath>
#include <cstdlib>

#include "BlobbyApp.h"
#include "IMGUI.h"
#include "InputManager.h"
#include "LocalInputSource.h"
#include "MatchSettings.h"
#include "RenderManager.h"
#include "SoundManager.h"
#include "UserConfig.h"
#include "PlayerIdentity.h"
#include "InputDevice.h"
#include "GameConstants.h"
#include "Global.h"
#include "state/OptionsState.h"
#include "state/LocalGameState.h"
#include "state/LobbyStates.h"
#include "state/BotLevels.h"
#include "state/NetworkSearchState.h"
#include "NetworkMessage.h"
#include <cstring>

namespace
{
	const Color TEAM_COLOR[2][2] = { { Color(0, 0, 255), Color(80, 140, 255) },
	                                 { Color(255, 0, 0), Color(255, 120, 80) } };
	const int WIDTH_STEP = 50;
	const int TOUCH_INF = MatchSettings::MAX_TOUCH_SETTING + 1;   // slider position "no limit"

	std::string touchText(int t) { return t == 0 ? "INF" : std::to_string(t); }

	std::string rulesLine(team::Mode m, const team::Settings& s)
	{
		return std::string(team::modeName(m)) + "   COURT " + std::to_string((int)s.width) +
			"   TOUCHES " + touchText(s.maxTouches) + "   TO " + std::to_string(s.scoreToWin) +
			(m == team::Mode::ONE_VS_ONE && s.dash1v1 ? "   DASH" : "");
	}

	/// view of a team state, for the game and the previews
	CourtView viewOf(const team::State& st, float width, const std::vector<Color>& colors)
	{
		CourtView v;
		v.width = width;
		v.ball = st.ballPos;
		v.ballRot = st.ballRot;
		v.blobs = st.slots;
		for (int i = 0; i < st.slots && i < 4; ++i)
		{
			v.blobPos[i] = st.blob[i].pos;
			v.blobAnim[i] = st.blob[i].anim;
			v.blobColor[i] = i < (int)colors.size() ? colors[i] : Color(255, 255, 255);
		}
		return v;
	}

	std::vector<Color> previewColors(const std::vector<int>& sides)
	{
		std::vector<Color> c;
		int n[2] = {0, 0};
		for (int s : sides)
			c.push_back(TEAM_COLOR[s][std::min(n[s]++, 1)]);
		return c;
	}
}

// ---------------------------------------------------------------- RulesEditor

RulesEditor::RulesEditor()
{
	load();
}

void RulesEditor::load()
{
	auto cfg = IUserConfigReader::createUserConfigReader("config.xml");
	width = (int)cfg->getFloat("court_width", MatchSettings::DEFAULT_WIDTH);
	width = std::max((int)MatchSettings::MIN_WIDTH, std::min((int)MatchSettings::MAX_WIDTH, width));
	touches = std::max(0, cfg->getInteger("max_touches", MatchSettings::DEFAULT_TOUCHES));
	dash = cfg->getBool("dash_1v1", true);
	mShownWidth = mShownTouches = -1;
}

void RulesEditor::save() const
{
	UserConfig cfg;
	cfg.loadFile("config.xml");
	cfg.setInteger("court_width", width);
	cfg.setInteger("max_touches", touches);
	cfg.setBool("dash_1v1", dash);
	cfg.saveFile("config.xml");
}

bool RulesEditor::draw(IMGUI& imgui, float top, bool compact)
{
	bool changed = false;
	// keep the number boxes in sync unless the player is typing in them
	if (mShownWidth != width) { mWidthText = std::to_string(width); mWidthCursor = mWidthText.size(); mShownWidth = width; }
	if (mShownTouches != touches) { mTouchText = touchText(touches); mTouchCursor = mTouchText.size(); mShownTouches = touches; }

	const float x = 40, sw = 520, bx = 600;

	// --- court length
	imgui.doText(imgui.getNextId(), Vector2(x, top), "COURT LENGTH");
	imgui.doText(imgui.getNextId(), Vector2(bx + 100, top + 8), width == MatchSettings::DEFAULT_WIDTH ? "STANDARD" :
		(std::to_string(width * 100 / (int)MatchSettings::DEFAULT_WIDTH) + "%"), TF_SMALL_FONT);
	int wpos = (width - (int)MatchSettings::MIN_WIDTH + WIDTH_STEP / 2) / WIDTH_STEP;
	int wmax = ((int)MatchSettings::MAX_WIDTH - (int)MatchSettings::MIN_WIDTH) / WIDTH_STEP;
	if (imgui.doSlider(imgui.getNextId(), Vector2(x, top + 40), sw, wpos, 0, wmax))
	{
		width = (int)MatchSettings::MIN_WIDTH + wpos * WIDTH_STEP;
		changed = true;
	}
	if (imgui.doEditbox(imgui.getNextId(), Vector2(bx, top + 30), 4, mWidthText, mWidthCursor))
	{
		int v = std::atoi(mWidthText.c_str());
		if (v >= MatchSettings::MIN_WIDTH && v <= MatchSettings::MAX_WIDTH)
		{
			width = v;
			mShownWidth = v;   // keep what was typed
			changed = true;
		}
	}

	// --- touches
	float ty = top + 80;
	imgui.doText(imgui.getNextId(), Vector2(x, ty), "TOUCHES PER SIDE");
	imgui.doText(imgui.getNextId(), Vector2(bx + 100, ty + 8), touches == 0 ? "NO LIMIT" : touches == 1 ? "ONE" : "", TF_SMALL_FONT);
	int tpos = touches == 0 ? TOUCH_INF : std::min(touches, (int)MatchSettings::MAX_TOUCH_SETTING);
	if (imgui.doSlider(imgui.getNextId(), Vector2(x, ty + 40), sw, tpos, 1, TOUCH_INF))
	{
		touches = tpos == TOUCH_INF ? 0 : tpos;
		changed = true;
	}
	imgui.doText(imgui.getNextId(), Vector2(x, ty + 56), "1", TF_SMALL_FONT);
	imgui.doText(imgui.getNextId(), Vector2(x + sw - 24, ty + 56), "INF", TF_SMALL_FONT);
	if (imgui.doEditbox(imgui.getNextId(), Vector2(bx, ty + 30), 4, mTouchText, mTouchCursor))
	{
		std::string t = mTouchText;
		std::transform(t.begin(), t.end(), t.begin(), ::toupper);
		int v = std::atoi(t.c_str());
		if (t == "INF" || t == "0" || t == "-")
		{
			touches = 0; mShownTouches = 0; changed = true;
		}
		else if (v >= 1 && v <= 99)
		{
			touches = v; mShownTouches = v; changed = true;
		}
	}

	// --- preview
	float py = ty + 90;
	float ph = compact ? 150 : 210;
	float pw = ph * 4 / 3;
	float px = 400 - pw / 2;
	team::Mode modes[3] = { team::Mode::ONE_VS_ONE, team::Mode::TWO_VS_ONE, team::Mode::TWO_VS_TWO };
	if (!compact && showModes)
	{
		for (int i = 0; i < 3; ++i)
		{
			if (previewMode == (int)modes[i])
				imgui.doOverlay(imgui.getNextId(), Vector2(px - 160, py + 6 + i * 40), Vector2(px - 154, py + 34 + i * 40), Color(255, 214, 90), 1.0);
			if (imgui.doButton(imgui.getNextId(), Vector2(px - 150, py + 10 + i * 40), team::modeName(modes[i]),
					previewMode == (int)modes[i] ? TF_HIGHLIGHT : TF_NORMAL))
				previewMode = (int)modes[i];
		}
	}
	team::Settings s;
	s.width = width;
	s.maxTouches = touches;
	auto sides = team::seatSides((team::Mode)previewMode);
	team::Match m(sides, s);
	CourtView view = viewOf(m.state(), (float)width, previewColors(sides));
	view.ballMarker = false;
	imgui.doOverlay(imgui.getNextId(), Vector2(px - 2, py - 2), Vector2(px + pw + 2, py + ph + 2), Color(255, 255, 255), 0.25);
	imgui.doCourtPreview(imgui.getNextId(), Vector2(px, py), Vector2(px + pw, py + ph), view);
	return changed;
}

// ---------------------------------------------------------------- RulesState

// player 1's movement keys (inputconfig.xml), as shown on the rules screen
static std::string moveLayout()
{
	UserConfig c;
	c.loadFile("inputconfig.xml");
	std::string k = c.getString("left_blobby_keyboard_left");
	std::transform(k.begin(), k.end(), k.begin(), ::tolower);
	if (k == "a") return "WASD";
	if (k == "left") return "ARROWS";
	return "PLAYER 1 / 2 SWAPPED";
}

// swaps the keyboard keys of player 1 and player 2 (own keys from the input options stay, only swapped)
static void swapMoveKeys()
{
	UserConfig c;
	c.loadFile("inputconfig.xml");
	for (const char* a : { "left", "right", "jump" })
	{
		const std::string l = std::string("left_blobby_keyboard_") + a, r = std::string("right_blobby_keyboard_") + a;
		const std::string lv = c.getString(l), rv = c.getString(r);
		c.setString(l, rv);
		c.setString(r, lv);
	}
	c.saveFile("inputconfig.xml");
}

RulesState::RulesState(bool startGame) : mStartGame(startGame)
{
	UserConfig c;
	c.loadFile("config.xml");
	mDashKey = c.getString("dash_key");
	if (mStartGame)
	{
		// before a local game: it is a 1 vs 1
		mEditor.previewMode = (int)team::Mode::ONE_VS_ONE;
		mEditor.showModes = false;
		mOpponentCpu = !c.getBool("right_player_human");
		mCpuLevel = botlevel::fromDelay(c.getInteger("right_script_strength"));
	}
}

void RulesState::step_impl()
{
	IMGUI& imgui = getIMGUI();
	imgui.doCursor();
	imgui.doImage(GEN_ID, Vector2(400, 300), "background");
	imgui.doOverlay(GEN_ID, Vector2(0, 0), Vector2(800, 600));

	imgui.doText(GEN_ID, Vector2(40, 16), mStartGame ? "NEXT MATCH" : "GAME RULES");
	if (imgui.doButton(GEN_ID, Vector2(560, 16), "RESET"))
	{
		mEditor.width = MatchSettings::DEFAULT_WIDTH;
		mEditor.touches = MatchSettings::DEFAULT_TOUCHES;
		mEditor.dash = true;
	}
	mEditor.draw(imgui, 70, false);
	if (mStartGame)
	{
		// the opponent: a CPU with a strength, or a second player on this device
		if (imgui.doButton(GEN_ID, Vector2(40, 462), mOpponentCpu ? "OPPONENT: CPU" : "OPPONENT: PLAYER 2", TF_SMALL_FONT))
			mOpponentCpu = !mOpponentCpu;
		if (mOpponentCpu)
		{
			imgui.doSlider(GEN_ID, Vector2(330, 458), 200, mCpuLevel, 0, botlevel::COUNT - 1);
			imgui.doText(GEN_ID, Vector2(550, 462), botlevel::NAME[mCpuLevel], TF_SMALL_FONT);
		}
	}
	else
		imgui.doText(GEN_ID, Vector2(40, 470), "used for local games and new team rooms", TF_SMALL_FONT);

	// own dash key (the lone blob of a 2 vs 1)
	if (mWaitDashKey)
	{
		imgui.doText(GEN_ID, Vector2(40, 496), "DASH KEY: PRESS A KEY  (ESC = DEFAULT)", TF_SMALL_FONT);
		std::string k = getInputMgr().getLastActionKey();
		if (getInputMgr().exit())
		{
			mDashKey.clear();
			mWaitDashKey = false;
			return;
		}
		if (!k.empty() && k != "Escape")
		{
			mDashKey = k;
			mWaitDashKey = false;
		}
		return;
	}
	std::string shown = mDashKey.empty() ? std::string("DEFAULT") : mDashKey;
	for (auto& ch : shown) ch = (char)std::toupper((unsigned char)ch);
	if (imgui.doButton(GEN_ID, Vector2(40, 496), "DASH KEY: " + shown, TF_SMALL_FONT))
		mWaitDashKey = true;
	// dash in 1 vs 1 (local games and new 1 vs 1 rooms); the lone blob of a 2 vs 1 always dashes
	if (imgui.doButton(GEN_ID, Vector2(440, 496), std::string("DASH IN 1 VS 1: ") + (mEditor.dash ? "ON" : "OFF"), TF_SMALL_FONT))
		mEditor.dash = !mEditor.dash;

	// movement keys of a local game: player 1 on the arrows or on WASD (player 2 gets the other set)
	{
		std::string layout = moveLayout();
		if (imgui.doButton(GEN_ID, Vector2(40, 560), "MOVE: " + layout, TF_SMALL_FONT))
			swapMoveKeys();
	}

	const bool okHit = mStartGame ? imgui.doButton(GEN_ID, Vector2(224, 530), "START")
	                              : imgui.doButton(GEN_ID, Vector2(224, 530), TextManager::LBL_OK);
	if (okHit)
	{
		mEditor.save();
		UserConfig c;
		c.loadFile("config.xml");
		c.setString("dash_key", mDashKey);
		if (mStartGame)
		{
			c.setBool("right_player_human", !mOpponentCpu);
			if (mOpponentCpu)
			{
				c.setInteger("right_script_strength", botlevel::DELAY[mCpuLevel]);
				if (c.getString("right_script_name").empty())
					c.setString("right_script_name", "reduced");
			}
		}
		c.saveFile("config.xml");
		if (mStartGame)
		{
			try
			{
				switchState(new LocalGameState());
			}
			catch (const std::exception& e)
			{
				std::cerr << "could not start the game: " << e.what() << std::endl;
				switchState(new MainMenuState());
			}
			return;
		}
		switchState(new OptionState());
		return;
	}
	if (imgui.doButton(GEN_ID, Vector2(424, 530), TextManager::LBL_CANCEL) || getInputMgr().exit())
	{
		if (mStartGame)
			switchState(new MainMenuState());
		else
			switchState(new OptionState());
	}
}

// ---------------------------------------------------------------- TeamOnlineState

TeamOnlineState::TeamOnlineState(const std::string& host, int port, bool lan) : mClient(new team::Client()), mHost(host), mPort(port), mLan(lan)
{
	UserConfig config;
	config.loadFile("config.xml");
	PlayerIdentity me = config.loadPlayerIdentity((PlayerSide)config.getInteger("network_side"), true);
	mClient->connect(host, port, me.getName(), me.getStaticColor().toInt());
	mEditor.previewMode = mCreateMode;
}

TeamOnlineState::~TeamOnlineState() = default;

void TeamOnlineState::openClassicLobby()
{
	ServerInfo info("Server");
	std::strncpy(info.hostname, mHost.c_str(), sizeof(info.hostname) - 1);
	std::strncpy(info.name, mHost.c_str(), sizeof(info.name) - 1);
	info.port = mPort;
	std::memset(info.description, 0, sizeof(info.description));
	switchState(new LobbyState(info, mLan ? PreviousState::LAN : PreviousState::ONLINE));
}

void TeamOnlineState::backToServerList()
{
	if (mLan)
		switchState(new LANSearchState());
	else
		switchState(new OnlineSearchState());
}

bool TeamOnlineState::showBackButton() const
{
	// during a game the pause button takes that place
	return mClient->status() != team::Client::Status::PLAYING;
}

// Team games use the player's own controls (player 1 in the input options) on
// whichever side the seat is; touch and mouse aim at the own half of that side.
// (The player 2 controls used before often did nothing: other keys, or a device
// missing from an older saved config.)
void TeamOnlineState::makeInput(PlayerSide side)
{
	InputManager* im = &getInputMgr();
	UserConfig c;
	c.loadFile("inputconfig.xml");
	const std::string dev = c.getString("left_blobby_device");
	std::unique_ptr<InputDevice> d;
	mInput2.reset();
	if (dev == "touch")
		d = createTouchInput(im, side, c.getInteger("blobby_touch_type"));
	else if (dev == "mouse")
		d = createMouseInput(im, side, c.getInteger("left_blobby_mouse_jumpbutton"), c.getFloat("left_blobby_mouse_sensitivity"));
	else
	{
		d = im->beginGame(LEFT_PLAYER);
		// keyboard: the player 2 keys (arrows by default) work as well
		if (dev == "keyboard" && c.getString("right_blobby_device") == "keyboard")
			mInput2 = std::make_shared<LocalInputSource>(im->beginGame(RIGHT_PLAYER));
	}
	if (!d)
		d = createKeyboardInput(im, SDLK_LEFT, SDLK_RIGHT, SDLK_UP);
	mInput = std::make_shared<LocalInputSource>(std::move(d));

	UserConfig cfg;
	cfg.loadFile("config.xml");
	const std::string dk = cfg.getString("dash_key");
	mDashScan = -1;
	if (!dk.empty())
	{
		SDL_Keycode key = SDL_GetKeyFromName(dk.c_str());
		if (key != SDLK_UNKNOWN)
			mDashScan = SDL_GetScancodeFromKey(key);
	}
}

// messages: the newest two, on the sand strip under the court (the blobs never
// get there), gone after ten seconds. On a computer, Enter opens a line to write
// one; Tab switches between everyone and the own team. The own blob stands
// still while the line is open.
void TeamOnlineState::chatStrip(bool canWrite)
{
	IMGUI& imgui = getIMGUI();
	const unsigned now = team::Client::nowMs();
	std::vector<std::string> shown;
	for (const auto& l : mClient->chatLines())
		if (now - l.at < 10000)
			shown.push_back((l.team ? "TEAM " : "") + l.name + ": " + l.text);
	if (shown.size() > 2)
		shown.erase(shown.begin(), shown.end() - 2);

#if defined(__ANDROID__) || defined(__IPHONEOS__)
	canWrite = false;
#endif
	if (!canWrite)
		mChatActive = false;
	const std::string key = getInputMgr().getLastActionKey();
	if (canWrite && !mChatActive && !mQuitAsked && (key == "Return" || key == "Keypad Enter"))
	{
		mChatActive = true;
		mChatText.clear();
		mChatCursor = 0;
		return;   // this Return is not the one that sends
	}

	if (shown.empty() && !mChatActive)
	{
		if (canWrite)
			imgui.doText(GEN_ID, Vector2(796, 586), "ENTER: WRITE", TF_SMALL_FONT | TF_ALIGN_RIGHT);
		return;
	}
	imgui.doOverlay(GEN_ID, Vector2(0, mChatActive ? 554 : 568), Vector2(800, 600), Color(0, 0, 0), 0.35);
	if (mChatActive)
	{
		if (key == "Tab")
			mChatTeam = !mChatTeam;
		imgui.doText(GEN_ID, Vector2(8, 579), mChatTeam ? "TEAM" : "ALL", TF_SMALL_FONT);
		imgui.doEditbox(GEN_ID, Vector2(60, 572), 36, mChatText, mChatCursor, TF_SMALL_FONT, true);
		imgui.doText(GEN_ID, Vector2(796, 556), "TAB: ALL / TEAM", TF_SMALL_FONT | TF_ALIGN_RIGHT);
		if (key == "Return" || key == "Keypad Enter")
		{
			if (!mChatText.empty())
				mClient->chat(mChatText, mChatTeam);
			mChatActive = false;
		}
		else if (key == "Escape")
			mChatActive = false;
		if (!shown.empty())
			imgui.doText(GEN_ID, Vector2(8, 556), shown.back(), TF_SMALL_FONT);
		return;
	}
	for (size_t i = 0; i < shown.size(); ++i)
		imgui.doText(GEN_ID, Vector2(8, 571 + 14 * (int)(i + 2 - shown.size())), shown[i], TF_SMALL_FONT);
}

team::Input TeamOnlineState::localInput()
{
	team::Input in;
	if (mClient->status() != team::Client::Status::PLAYING || mClient->mySeat() < 0)
		return in;
	int side = mClient->side(mClient->mySeat());
	if (mInputSide != side)
	{
		makeInput(side == team::SIDE_LEFT ? LEFT_PLAYER : RIGHT_PLAYER);
		mInputSide = side;
	}
	if (mQuitAsked || mChatActive)
		return in;
	mInput->updateInput();
	PlayerInputAbs a = mInput->getRealInput();
	if (mInput2)
	{
		mInput2->updateInput();
		PlayerInputAbs b = mInput2->getRealInput();
		if (a.isRelative() && b.isRelative())
			a = PlayerInputAbs(a.wantsLeft() || b.wantsLeft(), a.wantsRight() || b.wantsRight(), a.wantsJump() || b.wantsJump());
	}
	in.up = a.wantsJump();
	// dash key: own key from GAME RULES, default Down, S, Space or Shift (with a direction)
	{
		const Uint8* k = SDL_GetKeyboardState(nullptr);
		bool down = mDashScan >= 0 ? k[mDashScan] : (k[SDL_SCANCODE_DOWN] || k[SDL_SCANCODE_S] || k[SDL_SCANCODE_SPACE] || k[SDL_SCANCODE_LSHIFT] || k[SDL_SCANCODE_RSHIFT]);
		if (!mChatActive && down)
			in.dash = true;
	}
	if (a.isRelative())
	{
		in.left = a.wantsLeft();
		in.right = a.wantsRight();
	}
	else
	{
		// mouse / touch: target in screen coordinates, the court is zoomed to the screen
		float target = a.getTarget() * mClient->settings().width / 800.f;
		float x = mClient->predicted().blob[mClient->mySeat()].pos.x;
		// a dead zone of one step, so a corrected position near the finger
		// does not flip the blob left and right
		if (target > x + BLOBBY_SPEED) in.right = true;
		else if (target < x - BLOBBY_SPEED) in.left = true;
		// the finger lands far from the blob (a new touch, not a slide): dash there
		const int t = a.getTarget();
		if (mPrevTarget >= 0 && std::abs(t - mPrevTarget) > 100 && std::abs(target - x) > mClient->settings().width * 0.25f)
			in.dash = true;
		mPrevTarget = t;
	}
	return in;
}

void TeamOnlineState::playSounds()
{
	for (const auto& e : mClient->takeEvents())
	{
		if (e.type == team::Event::HIT)
			playSound(SoundManager::IMPACT, e.intensity + BALL_HIT_PLAYER_SOUND_VOLUME);
	}
	const auto& c = mClient->confirmed();
	if (c.score[0] != mLastScore[0] || c.score[1] != mLastScore[1])
	{
		playSound(SoundManager::WHISTLE, ROUND_START_SOUND_VOLUME);
		mLastScore[0] = c.score[0];
		mLastScore[1] = c.score[1];
	}
}

void TeamOnlineState::step_impl()
{
	IMGUI& imgui = getIMGUI();
	mClient->update(localInput());
	using S = team::Client::Status;
	S st = mClient->status();

	if (st == S::PLAYING || st == S::ENDED)
	{
		game();
		return;
	}
	mInputSide = -1;
	mQuitAsked = false;

	imgui.doCursor();
	imgui.doImage(GEN_ID, Vector2(400, 300), "background");
	imgui.doOverlay(GEN_ID, Vector2(0, 0), Vector2(800, 600));

	bool back = getInputMgr().exit();
	if (st == S::CONNECTING || st == S::FAILED || st == S::NO_TEAMS)
	{
		const char* msg = st == S::CONNECTING ? "CONNECTING..." : st == S::FAILED ? "COULD NOT CONNECT" : "THIS SERVER HAS NO TEAM GAMES";
		imgui.doText(GEN_ID, Vector2(400, 250), msg, TF_ALIGN_CENTER);
		if (st == S::NO_TEAMS)
		{
			// a classic server: its normal 1 vs 1 lobby
			openClassicLobby();
			return;
		}
		if (imgui.doButton(GEN_ID, Vector2(400, 400), TextManager::LBL_CANCEL, TF_ALIGN_CENTER) || back)
			backToServerList();
		return;
	}

	if (const team::RoomInfo* r = mClient->myRoomInfo())
	{
		mCreating = false;
		room(*r);
		if (back)
			mClient->leave();
		return;
	}
	if (mCreating)
	{
		createPanel();
		if (back)
			mCreating = false;
		return;
	}
	lobby();
	if (back)
		switchState(new MainMenuState());
}

void TeamOnlineState::lobby()
{
	IMGUI& imgui = getIMGUI();
	imgui.doText(GEN_ID, Vector2(40, 16), mLan ? "LAN GAMES" : "ONLINE GAMES");

	const auto& rooms = mClient->rooms();
	std::vector<std::string> entries;
	for (const auto& r : rooms)
	{
		std::string who;
		for (std::size_t i = 0; i < r.name.size(); ++i)
			if (r.kind[i] == team::SEAT_PLAYER)
				who += (who.empty() ? "" : ", ") + r.name[i];
		std::string e = rulesLine(r.mode, r.settings);
		e += r.running ? "   PLAYING" : "   " + std::to_string(r.freeSeats()) + " FREE";
		e += "   " + who;
		entries.push_back(e);
	}
	if (entries.empty())
		imgui.doText(GEN_ID, Vector2(400, 200), "no rooms yet - create one", TF_SMALL_FONT | TF_ALIGN_CENTER);
	if (mSelected >= entries.size())
		mSelected = entries.empty() ? 0 : entries.size() - 1;
	bool enter = false;
	if (!entries.empty())
		enter = imgui.doSelectbox(GEN_ID, Vector2(25, 60), Vector2(775, 400), entries, mSelected, TF_SMALL_FONT) == SBA_DBL_CLICK;

	bool canJoin = !rooms.empty() && !rooms[mSelected].running && rooms[mSelected].freeSeats() > 0;
	if ((imgui.doButton(GEN_ID, Vector2(40, 430), "JOIN", canJoin ? TF_NORMAL : TF_NORMAL) || enter) && canJoin)
		mClient->join(rooms[mSelected].id);
	bool canWatch = !rooms.empty() && rooms[mSelected].running;
	if (canWatch && imgui.doButton(GEN_ID, Vector2(520, 430), "WATCH"))
		mClient->watch(rooms[mSelected].id);
	if (imgui.doButton(GEN_ID, Vector2(200, 430), "NEW ROOM"))
	{
		mCreating = true;
		mEditor.load();
		mEditor.previewMode = mCreateMode;
	}
	// the classic 1 vs 1 lobby of this server: standard rules, for players of
	// older versions (they do not see the rooms)
	if (imgui.doButton(GEN_ID, Vector2(40, 530), "CLASSIC 1 VS 1"))
	{
		openClassicLobby();
		return;
	}
	if (imgui.doButton(GEN_ID, Vector2(480, 530), TextManager::LBL_CANCEL))
		backToServerList();
}

void TeamOnlineState::createPanel()
{
	IMGUI& imgui = getIMGUI();
	imgui.doText(GEN_ID, Vector2(40, 16), "NEW ROOM");
	team::Mode modes[3] = { team::Mode::ONE_VS_ONE, team::Mode::TWO_VS_ONE, team::Mode::TWO_VS_TWO };
	for (int i = 0; i < 3; ++i)
	{
		if (imgui.doButton(GEN_ID, Vector2(300 + i * 160, 16), team::modeName(modes[i]),
				mCreateMode == (int)modes[i] ? TF_HIGHLIGHT : TF_NORMAL))
			mCreateMode = (int)modes[i];
	}
	mEditor.previewMode = mCreateMode;
	mEditor.draw(imgui, 64, true);
	if (mCreateMode == (int)team::Mode::ONE_VS_ONE &&
		imgui.doButton(GEN_ID, Vector2(40, 430), std::string("DASH IN 1 VS 1: ") + (mEditor.dash ? "ON" : "OFF"), TF_SMALL_FONT))
		mEditor.dash = !mEditor.dash;

	if (imgui.doButton(GEN_ID, Vector2(40, 470), "CREATE"))
	{
		team::Settings s;
		s.width = mEditor.width;
		s.maxTouches = mEditor.touches;
		s.dash1v1 = mEditor.dash;
		mEditor.save();
		mClient->create((team::Mode)mCreateMode, s);
		mCreating = false;
	}
	if (imgui.doButton(GEN_ID, Vector2(480, 530), TextManager::LBL_CANCEL))
		mCreating = false;
}

void TeamOnlineState::room(const team::RoomInfo& r)
{
	IMGUI& imgui = getIMGUI();
	imgui.doText(GEN_ID, Vector2(40, 16), "ROOM " + std::to_string(r.id));
	imgui.doText(GEN_ID, Vector2(40, 52), rulesLine(r.mode, r.settings), TF_SMALL_FONT);

	auto sides = team::seatSides(r.mode);
	imgui.doText(GEN_ID, Vector2(40, 100), "LEFT");
	imgui.doText(GEN_ID, Vector2(420, 100), "RIGHT");
	int row[2] = {0, 0};
	for (std::size_t i = 0; i < r.kind.size() && i < sides.size(); ++i)
	{
		int sd = sides[i];
		float x = sd == team::SIDE_LEFT ? 40 : 420;
		float y = 150 + row[sd] * 70;
		imgui.doOverlay(GEN_ID, Vector2(x, y - 6), Vector2(x + 340, y + 48), Color(20, 24, 32), 0.85);
		imgui.doOverlay(GEN_ID, Vector2(x, y - 6), Vector2(x + 6, y + 48), TEAM_COLOR[sd][std::min(row[sd], 1)], 1.0);
		row[sd]++;
		if (r.kind[i] == team::SEAT_FREE)
		{
			if (imgui.doButton(GEN_ID, Vector2(x + 20, y), "FREE"))
				mClient->moveSeat((int)i);
			if (imgui.doButton(GEN_ID, Vector2(x + 180, y), "ADD BOT"))
				mClient->addBot((int)i);
		}
		else
		{
			imgui.doText(GEN_ID, Vector2(x + 20, y), r.name[i]);
			imgui.doText(GEN_ID, Vector2(x + 20, y + 30), r.kind[i] == team::SEAT_BOT ? "bot" : "player", TF_SMALL_FONT);
		}
	}
	if (r.freeSeats() > 0)
	{
		imgui.doText(GEN_ID, Vector2(40, 330), "starts when every seat is taken", TF_SMALL_FONT);
		if (imgui.doButton(GEN_ID, Vector2(40, 370), "FILL WITH BOTS"))
		{
			for (std::size_t i = 0; i < r.kind.size(); ++i)
				if (r.kind[i] == team::SEAT_FREE)
					mClient->addBot((int)i);
		}
	}
	else
	{
		imgui.doText(GEN_ID, Vector2(40, 330), "starting...", TF_SMALL_FONT);
	}
	if (imgui.doButton(GEN_ID, Vector2(480, 530), "LEAVE"))
		mClient->leave();
}

void TeamOnlineState::game()
{
	IMGUI& imgui = getIMGUI();
	bool ended = mClient->status() == team::Client::Status::ENDED;
	if (!ended)
		playSounds();

	// court
	team::State st = mClient->display();
	std::vector<Color> colors;
	int nth[2] = {0, 0};
	for (int i = 0; i < mClient->seats(); ++i)
	{
		int sd = mClient->side(i);
		Color team = TEAM_COLOR[sd][std::min(nth[sd]++, 1)];
		colors.push_back(mClient->isBot(i) ? team : Color(mClient->color(i)));
	}
	CourtView view = viewOf(st, mClient->settings().width, colors);
	for (int i = 0; i < view.blobs; ++i)
		view.label[i] = i == mClient->mySeat() ? std::string("YOU") : mClient->name(i);
	const bool spectator = mClient->spectating();
	// dash trail: positions while dashing, fading out afterwards
	for (int i = 0; i < st.slots && i < 4; ++i)
	{
		auto& t = mTrail[i];
		if (st.blob[i].dash != 0)
		{
			t.push_back(st.blob[i].pos);
			if (t.size() > 12) t.erase(t.begin());
		}
		else if (!t.empty())
			t.erase(t.begin(), t.begin() + std::min<size_t>(2, t.size()));
		for (size_t k = 0; k < t.size(); k += 2)
			view.ghosts.push_back({t[k], i, st.blob[i].anim, 0.08f + 0.42f * (k + 1) / t.size()});
	}
	getApp().getRenderManager().drawCourt(view);

	// score
	const auto& c = mClient->confirmed();
	imgui.doOverlay(GEN_ID, Vector2(320, 4), Vector2(480, 50), Color(0, 0, 0), 0.45);
	imgui.doText(GEN_ID, Vector2(390, 9), std::to_string(c.score[0]), TF_ALIGN_RIGHT);
	imgui.doText(GEN_ID, Vector2(400, 9), ":", TF_ALIGN_CENTER);
	imgui.doText(GEN_ID, Vector2(410, 9), std::to_string(c.score[1]));
	imgui.doOverlay(GEN_ID, c.servingSide == team::SIDE_LEFT ? Vector2(330, 16) : Vector2(460, 16),
		c.servingSide == team::SIDE_LEFT ? Vector2(340, 26) : Vector2(470, 26), Color(255, 214, 90), 1.0);
	if (std::getenv("BLOBBY_TEAM_DEBUG"))
		imgui.doText(GEN_ID, Vector2(8, 584), "ahead " + std::to_string(mClient->framesAhead()) + " lead " +
			std::to_string(mClient->lead()) + " ping " + std::to_string(mClient->ping()), TF_SMALL_FONT);

	const bool chatWasOpen = mChatActive;
	chatStrip(!ended);

	if (ended)
	{
		int w = mClient->winner();
		bool mine = mClient->mySeat() >= 0 && w == mClient->side(mClient->mySeat());
		imgui.doOverlay(GEN_ID, Vector2(200, 200), Vector2(600, 380), Color(20, 24, 32), 0.9);
		imgui.doText(GEN_ID, Vector2(400, 240), mine ? "YOUR TEAM WINS" : w == team::SIDE_LEFT ? "LEFT TEAM WINS" : "RIGHT TEAM WINS", TF_ALIGN_CENTER);
		imgui.doText(GEN_ID, Vector2(400, 280), std::to_string(c.score[0]) + " : " + std::to_string(c.score[1]), TF_ALIGN_CENTER);
		if (imgui.doButton(GEN_ID, Vector2(300, 330), TextManager::LBL_OK, TF_ALIGN_CENTER) || getInputMgr().exit())
		{
			mClient->backToLobby();
			mLastScore[0] = mLastScore[1] = 0;
		}
		// play again: the new-room screen with this match's mode and rules
		if (imgui.doButton(GEN_ID, Vector2(500, 330), "PLAY AGAIN", TF_ALIGN_CENTER))
		{
			mCreateMode = (int)mClient->mode();
			mEditor.width = (int)mClient->settings().width;
			mEditor.touches = mClient->settings().maxTouches;
			mEditor.dash = mClient->settings().dash1v1;
			mEditor.previewMode = mCreateMode;
			mClient->backToLobby();
			mLastScore[0] = mLastScore[1] = 0;
			mCreating = true;
		}
		imgui.doCursor();
		return;
	}

	// pause / leave: a visible box under the score, the same place as in the
	// other game modes; hit-tested with a generous area for fingers
	if (!mQuitAsked)
	{
		imgui.doOverlay(GEN_ID, Vector2(364, 56), Vector2(436, 90), Color(0, 0, 0), 0.45);
		imgui.doText(GEN_ID, Vector2(400, 61), "II", TF_ALIGN_CENTER);
	}
	InputManager& im = getInputMgr();
	Vector2 p = im.position();
	bool pauseHit = !mQuitAsked && im.click() && p.x > 344 && p.x < 456 && p.y > 40 && p.y < 110;
	if (pauseHit)
		im.swallowClick();
	if (pauseHit || (im.exit() && !chatWasOpen))
		mQuitAsked = !mQuitAsked;
	if (mQuitAsked)
	{
		imgui.doCursor();
		imgui.doOverlay(GEN_ID, Vector2(180, 200), Vector2(620, 380), Color(20, 24, 32), 0.9);
		imgui.doText(GEN_ID, Vector2(400, 230), spectator ? "STOP WATCHING?" : "LEAVE THE GAME?", TF_ALIGN_CENTER);
		if (!spectator)
			imgui.doText(GEN_ID, Vector2(400, 268), "a bot takes your place", TF_SMALL_FONT | TF_ALIGN_CENTER);
		if (imgui.doButton(GEN_ID, Vector2(300, 320), TextManager::LBL_YES, TF_ALIGN_CENTER))
		{
			mClient->leave();
			mQuitAsked = false;
			mLastScore[0] = mLastScore[1] = 0;
		}
		if (imgui.doButton(GEN_ID, Vector2(500, 320), TextManager::LBL_NO, TF_ALIGN_CENTER))
			mQuitAsked = false;
	}
}
