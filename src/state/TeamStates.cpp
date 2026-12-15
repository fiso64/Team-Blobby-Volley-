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
#include "FileSystem.h"
#include <cstring>

namespace
{
	const Color TEAM_COLOR[2][2] = { { Color(0, 0, 255), Color(80, 140, 255) },
	                                 { Color(255, 0, 0), Color(255, 120, 80) } };
	const int WIDTH_STEP = 50;
	const int TOUCH_INF = MatchSettings::MAX_TOUCH_SETTING + 1;   // slider position "no limit"

	std::string touchText(int t) { return t == 0 ? "INF" : std::to_string(t); }

	/// the dash part of a room's rules line: DASH SIDE/ALL (left/right), FAST, delay
	std::string dashLine(const team::Settings& s)
	{
		if (s.dashMode[0] == team::DASH_OFF && s.dashMode[1] == team::DASH_OFF)
			return "";
		auto m = [](int mode) { return mode == team::DASH_ALL ? "ALL" : mode == team::DASH_SIDEWAYS ? "SIDE" : "OFF"; };
		std::string t = std::string("   DASH ") + m(s.dashMode[0]);
		if (s.dashMode[1] != s.dashMode[0])
			t += std::string("/") + m(s.dashMode[1]);
		if (s.dashBoost) t += " FAST";
		if (s.dashDelay == team::DELAY_SHORT) t += " SHORT COOLDOWN";
		if (s.dashDelay == team::DELAY_BALL) t += " ONCE PER BALL";
		return t;
	}

	std::string rulesLine(team::Mode m, const team::Settings& s)
	{
		return std::string(team::modeName(m)) + "   COURT " + std::to_string((int)s.width) +
			"   TOUCHES " + touchText(s.maxTouches) + "   TO " + std::to_string(s.scoreToWin) +
			dashLine(s);
	}

	/// view of a team state, for the game and the previews
	CourtView viewOf(const team::State& st, float width, const std::vector<Color>& colors, const uint8_t* powers = nullptr)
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
			v.blobPower[i] = powers ? powers[i] : 0;
			v.blobPowerState[i] = st.blob[i].power;
			v.blobVel[i] = st.blob[i].vel;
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
	// the ways are kept while the dash is off
	dashWays = cfg->getInteger("dash_ways", team::DASH_SIDEWAYS) == team::DASH_ALL ? team::DASH_ALL : team::DASH_SIDEWAYS;
	setDashModes(std::max(0, std::min(2, cfg->getInteger("dash_mode_left", 0))),
	             std::max(0, std::min(2, cfg->getInteger("dash_mode_right", 0))));
	dashBoost = cfg->getBool("dash_boost", true);
	dashDelay = std::max(0, std::min(2, cfg->getInteger("dash_delay", team::DELAY_SHORT)));
	mShownWidth = mShownTouches = -1;
}

void RulesEditor::save() const
{
	UserConfig cfg;
	cfg.loadFile("config.xml");
	cfg.setInteger("court_width", width);
	cfg.setInteger("max_touches", touches);
	cfg.setInteger("dash_mode_left", dashMode(0));
	cfg.setInteger("dash_mode_right", dashMode(1));
	cfg.setInteger("dash_ways", dashWays);
	cfg.setBool("dash_boost", dashBoost);
	cfg.setInteger("dash_delay", dashDelay);
	cfg.saveFile("config.xml");
}

int RulesEditor::dashMode(int side) const
{
	const bool on = dashSides == SIDES_BOTH || dashSides == (side == 0 ? SIDES_LEFT : SIDES_RIGHT);
	return on ? dashWays : team::DASH_OFF;
}

void RulesEditor::setDashModes(int left, int right)
{
	dashSides = left && right ? SIDES_BOTH : left ? SIDES_LEFT : right ? SIDES_RIGHT : SIDES_OFF;
	if (left || right)
		dashWays = std::max(left, right) == team::DASH_ALL ? team::DASH_ALL : team::DASH_SIDEWAYS;
}

const char* RulesEditor::sidesText() const
{
	static const char* const NAMES[] = { "OFF", "BOTH", "LEFT", "RIGHT" };
	return NAMES[dashSides & 3];
}

bool RulesEditor::drawDash(IMGUI& imgui, bool back)
{
	imgui.doText(imgui.getNextId(), Vector2(40, 16), "DASH");
	const float x = 40, vx = 420;
	float y = 100;
	const float step = 60;
	imgui.doText(imgui.getNextId(), Vector2(x, y), "WHO DASHES");
	if (imgui.doButton(imgui.getNextId(), Vector2(vx, y), sidesText()))
		dashSides = (dashSides + 1) % 4;
	y += step;
	imgui.doText(imgui.getNextId(), Vector2(x, y), "DIRECTIONS");
	if (imgui.doButton(imgui.getNextId(), Vector2(vx, y), dashWays == team::DASH_ALL ? "ALL WAYS" : "SIDEWAYS"))
		dashWays = dashWays == team::DASH_ALL ? team::DASH_SIDEWAYS : team::DASH_ALL;
	imgui.doText(imgui.getNextId(), Vector2(x, y + 28), dashWays == team::DASH_ALL ?
		"also up (jump), down and diagonally" : "left and right", TF_SMALL_FONT);
	y += step;
	imgui.doText(imgui.getNextId(), Vector2(x, y), "DASH COOLDOWN");
	if (imgui.doButton(imgui.getNextId(), Vector2(vx, y), dashDelay == team::DELAY_BALL ? "ONCE PER BALL" :
			dashDelay == team::DELAY_SHORT ? "SHORT" : "LONG"))
		dashDelay = (dashDelay + 1) % 3;
	imgui.doText(imgui.getNextId(), Vector2(x, y + 28), dashDelay == team::DELAY_BALL ?
		"one dash per visit of the ball to your side" :
		dashDelay == team::DELAY_SHORT ? "a third of a second from one dash to the next" : "one second from one dash to the next",
		TF_SMALL_FONT);
	y += step;
	imgui.doText(imgui.getNextId(), Vector2(x, y), "FAST DASH HITS");
	if (imgui.doButton(imgui.getNextId(), Vector2(vx, y), dashBoost ? "ON" : "OFF"))
		dashBoost = !dashBoost;
	imgui.doText(imgui.getNextId(), Vector2(x, y + 28), "a hit while dashing sends the ball 1.25 times as fast", TF_SMALL_FONT);

	return imgui.doButton(imgui.getNextId(), Vector2(400, 556), TextManager::LBL_OK, TF_ALIGN_CENTER) || back;
}

bool RulesEditor::draw(IMGUI& imgui, float top, bool compact)
{
	bool changed = false;
	// keep the number boxes in sync unless the player is typing in them
	if (mShownWidth != width) { mWidthText = std::to_string(width); mWidthCursor = mWidthText.size(); mShownWidth = width; }
	if (mShownTouches != touches) { mTouchText = touchText(touches); mTouchCursor = mTouchText.size(); mShownTouches = touches; }

	const float x = 40, sw = 520, bx = 600, vx = 460;   // vx: the value in words, after the heading

	// --- court length
	imgui.doText(imgui.getNextId(), Vector2(x, top), "COURT LENGTH");
	imgui.doText(imgui.getNextId(), Vector2(vx, top), width == MatchSettings::DEFAULT_WIDTH ? "STANDARD" :
		(std::to_string(width * 100 / (int)MatchSettings::DEFAULT_WIDTH) + "%"));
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
	imgui.doText(imgui.getNextId(), Vector2(vx, ty), touches == 0 ? "NO LIMIT" : touches == 1 ? "ONE" : "");
	int tpos = touches == 0 ? TOUCH_INF : std::min(touches, (int)MatchSettings::MAX_TOUCH_SETTING);
	if (imgui.doSlider(imgui.getNextId(), Vector2(x, ty + 40), sw, tpos, 1, TOUCH_INF))
	{
		touches = tpos == TOUCH_INF ? 0 : tpos;
		changed = true;
	}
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
	float ph = 150;
	float pw = ph * 4 / 3;
	float px = 400 - pw / 2;
	team::Mode modes[3] = { team::Mode::ONE_VS_ONE, team::Mode::TWO_VS_ONE, team::Mode::TWO_VS_TWO };
	if (!compact && showModes)
	{
		for (int i = 0; i < 3; ++i)
		{
			if (previewMode == (int)modes[i])
				imgui.doOverlay(imgui.getNextId(), Vector2(px - 190, py + 26 + i * 40), Vector2(px - 184, py + 54 + i * 40), Color(255, 214, 90), 1.0);
			if (imgui.doButton(imgui.getNextId(), Vector2(px - 180, py + 30 + i * 40), team::modeName(modes[i]),
					previewMode == (int)modes[i] ? TF_HIGHLIGHT : TF_NORMAL))
				previewMode = (int)modes[i];
		}
	}
	team::Settings s;
	s.width = width;
	s.maxTouches = touches;
	auto sides = team::seatSides((team::Mode)previewMode);
	team::Match m(sides, s);
	CourtView view = viewOf(m.state(), (float)width, previewColors(sides), previewPowers);
	view.ballMarker = false;
	imgui.doOverlay(imgui.getNextId(), Vector2(px - 2, py - 2), Vector2(px + pw + 2, py + ph + 2), Color(255, 255, 255), 0.25);
	imgui.doCourtPreview(imgui.getNextId(), Vector2(px, py), Vector2(px + pw, py + ph), view);
	return changed;
}

// ---------------------------------------------------------------- BlobPicker

namespace
{
	// the color of each character on the selection screens
	Color powerColor(int p)
	{
		switch (p)
		{
			case team::POWER_SPRINGER: return Color(70, 220, 255);
			case team::POWER_KOLOSS: return Color(200, 150, 80);
			case team::POWER_BLITZ: return Color(255, 210, 40);
			default: return Color(170, 170, 170);
		}
	}

	/// how a player presses the power key: the key or button of the input options, or touch
	std::string powerKeyText(PlayerSide side)
	{
		UserConfig c;
		c.loadFile("inputconfig.xml");
		const std::string prefix = side == LEFT_PLAYER ? "left_blobby_" : "right_blobby_";
		const std::string dev = c.getString(prefix + "device");
		if (dev == "touch")
			return "POWER: 2ND FINGER ON THE JUMP SIDE";
		if (dev == "mouse")
			return "POWER KEY: ONLY WITH KEYS OR TOUCH";
		std::string key = InputManager::actionBinding(c, side, dev == "joystick" ? "joystick" : "keyboard", "power");
		for (auto& ch : key)
			ch = (char)std::toupper((unsigned char)ch);
		return "POWER KEY: " + key;
	}

	void savePowers(int left, int right)
	{
		UserConfig c;
		c.loadFile("config.xml");
		if (left >= 0) c.setInteger("power_left", left);
		if (right >= 0) c.setInteger("power_right", right);
		c.saveFile("config.xml");
	}
}

bool BlobPicker::draw(IMGUI& imgui, float x, float y, float w, int& power, const std::string& title, const Color& color)
{
	bool changed = false;
	const float h = w * 0.75f;
	// a fresh demo for a new choice, and every 40 seconds
	if (!mDemo || mPower != power || mDemo->state().winner >= 0 || mFrames > 75 * 40)
	{
		team::Settings s;
		s.width = 800;
		s.scoreToWin = 99;
		s.power[0] = (uint8_t)power;
		mDemo.reset(new team::Match({team::SIDE_LEFT, team::SIDE_RIGHT}, s));
		mDemo->takeEvents();
		mPower = power;
		mFrames = 0;
		mBots[0] = team::Bot(0);
		mBots[1] = team::Bot(1);
	}
	team::Input in[team::MAX_SLOTS];
	for (int i = 0; i < 2; ++i)
		in[i] = mBots[i].think(*mDemo, i);
	mDemo->step(in);
	mDemo->takeEvents();
	mFrames++;

	const Color accent = powerColor(power);
	imgui.doText(imgui.getNextId(), Vector2(x + w / 2, y), title, TF_SMALL_FONT | TF_ALIGN_CENTER);
	const float py = y + 22;
	CourtView view = viewOf(mDemo->state(), 800, {color, Color(160, 160, 160)}, mDemo->settings().power);
	view.ballMarker = false;
	view.fxChannel = mChannel;
	imgui.doOverlay(imgui.getNextId(), Vector2(x - 3, py - 3), Vector2(x + w + 3, py + h + 3), accent, 0.9);
	imgui.doCourtPreview(imgui.getNextId(), Vector2(x, py), Vector2(x + w, py + h), view);

	// < NAME >
	const float ny = py + h + 14;
	imgui.doOverlay(imgui.getNextId(), Vector2(x, ny - 4), Vector2(x + w, ny + 34), Color(20, 24, 32), 0.85);
	imgui.doOverlay(imgui.getNextId(), Vector2(x, ny + 30), Vector2(x + w, ny + 34), accent, 1.0);
	if (imgui.doImageButton(imgui.getNextId(), Vector2(x + 22, ny + 14), Vector2(36, 36), "gfx/pfeil_links.bmp", true))
	{
		power = (power + team::POWER_COUNT - 1) % team::POWER_COUNT;
		changed = true;
	}
	if (imgui.doImageButton(imgui.getNextId(), Vector2(x + w - 22, ny + 14), Vector2(36, 36), "gfx/pfeil_rechts.bmp", true))
	{
		power = (power + 1) % team::POWER_COUNT;
		changed = true;
	}
	imgui.doText(imgui.getNextId(), Vector2(x + w / 2, ny + 2), team::powerName(power), TF_ALIGN_CENTER);
	imgui.doText(imgui.getNextId(), Vector2(x + w / 2, ny + 46), team::powerInfo(power, 0), TF_SMALL_FONT | TF_ALIGN_CENTER);
	imgui.doText(imgui.getNextId(), Vector2(x + w / 2, ny + 64), team::powerInfo(power, 1), TF_SMALL_FONT | TF_ALIGN_CENTER);
	if (*team::powerCost(power))
	{
		imgui.doOverlay(imgui.getNextId(), Vector2(x + w / 2 - 6 * std::strlen(team::powerCost(power)) - 8, ny + 84),
			Vector2(x + w / 2 + 6 * std::strlen(team::powerCost(power)) + 8, ny + 102), Color(120, 30, 30), 0.7);
		imgui.doText(imgui.getNextId(), Vector2(x + w / 2, ny + 86), team::powerCost(power), TF_SMALL_FONT | TF_ALIGN_CENTER);
	}
	return changed;
}

// ---------------------------------------------------------------- RulesState

// a rule script's file name as shown: "one_hit_wonder" -> "ONE HIT WONDER"
static std::string ruleSetName(std::string n)
{
	for (auto& ch : n)
		ch = ch == '_' ? ' ' : (char)std::toupper((unsigned char)ch);
	return n;
}

/// the rule scripts of local 1 vs 1 games (rules/*.lua, sorted) and the index of the saved one
static std::vector<std::string> ruleSets(int& current)
{
	std::vector<std::string> sets = FileSystem::getSingleton().enumerateFiles("rules", ".lua", false);
	std::sort(sets.begin(), sets.end());
	UserConfig c;
	c.loadFile("config.xml");
	std::string cur = c.getString("rules", "default.lua");
	if (cur.size() > 4 && cur.compare(cur.size() - 4, 4, ".lua") == 0)
		cur.resize(cur.size() - 4);
	auto it = std::find(sets.begin(), sets.end(), cur);
	if (it == sets.end())
		it = std::find(sets.begin(), sets.end(), std::string("default"));
	current = it == sets.end() ? 0 : (int)(it - sets.begin());
	return sets;
}

RulesState::RulesState()
{
	mRuleSets = ruleSets(mRuleSet);
}

void RulesState::step_impl()
{
	IMGUI& imgui = getIMGUI();
	imgui.doCursor();
	imgui.doImage(GEN_ID, Vector2(400, 300), "background");
	imgui.doOverlay(GEN_ID, Vector2(0, 0), Vector2(800, 600));

	// the dash settings: a view of their own (the cog next to DASH), back here with OK
	if (mDashView)
	{
		if (mEditor.drawDash(imgui, getInputMgr().exit()))
		{
			mDashView = false;
			imgui.resetSelection();
		}
		return;
	}

	imgui.doText(GEN_ID, Vector2(40, 16), "GAME RULES");
	if (imgui.doButton(GEN_ID, Vector2(616, 16), "RESET"))
	{
		mEditor.width = MatchSettings::DEFAULT_WIDTH;
		mEditor.touches = MatchSettings::DEFAULT_TOUCHES;
		mEditor.dashSides = RulesEditor::SIDES_OFF;
		mEditor.dashWays = team::DASH_SIDEWAYS;
		mEditor.dashBoost = true;
		mEditor.dashDelay = team::DELAY_SHORT;
		auto it = std::find(mRuleSets.begin(), mRuleSets.end(), std::string("default"));
		if (it != mRuleSets.end())
			mRuleSet = (int)(it - mRuleSets.begin());
	}
	// court length, touches and the preview (y 64 to 384)
	mEditor.draw(imgui, 64, false);

	// one row each from here, all in the normal font: the name, then the value at vx
	const float x = 40, vx = 420;
	float y = 400;
	const float step = 36;

	// rule script of local 1 vs 1 games: arrow, NAME (click: next), arrow
	if (!mRuleSets.empty())
	{
		const int n = (int)mRuleSets.size();
		imgui.doText(GEN_ID, Vector2(x, y), "RULE SET");
		// the font has no < >: the arrow pictures
		if (imgui.doImageButton(GEN_ID, Vector2(vx - 22, y + 12), Vector2(24, 24), "gfx/pfeil_links.bmp"))
			mRuleSet = (mRuleSet + n - 1) % n;
		if (imgui.doButton(GEN_ID, Vector2(vx, y), ruleSetName(mRuleSets[mRuleSet])))
			mRuleSet = (mRuleSet + 1) % n;
		if (imgui.doImageButton(GEN_ID, Vector2(772, y + 12), Vector2(24, 24), "gfx/pfeil_rechts.bmp"))
			mRuleSet = (mRuleSet + 1) % n;
		y += step;
	}

	// which sides dash (local games and new rooms, in every mode); the cog: the DASH view
	imgui.doText(GEN_ID, Vector2(x, y), "DASH");
	if (imgui.doButton(GEN_ID, Vector2(vx, y), mEditor.sidesText()))
		mEditor.dashSides = (mEditor.dashSides + 1) % 4;
	if (imgui.doImageButton(GEN_ID, Vector2(vx + 172, y + 12), Vector2(28, 28), "gfx/zahnrad.bmp", true))
	{
		mDashView = true;
		imgui.resetSelection();
		return;
	}

	if (imgui.doButton(GEN_ID, Vector2(224, 556), TextManager::LBL_OK))
	{
		mEditor.save();
		if (!mRuleSets.empty())
		{
			UserConfig c;
			c.loadFile("config.xml");
			c.setString("rules", mRuleSets[mRuleSet] + ".lua");
			c.saveFile("config.xml");
		}
		switchState(new OptionState());
		return;
	}
	if (imgui.doButton(GEN_ID, Vector2(424, 556), TextManager::LBL_CANCEL) || getInputMgr().exit())
		switchState(new OptionState());
}

// ---------------------------------------------------------------- MatchSetupState

MatchSetupState::MatchSetupState()
{
	mRuleSets = ruleSets(mRuleSet);
	UserConfig c;
	c.loadFile("config.xml");
	mOpponentCpu = !c.getBool("right_player_human");
	mCpuLevel = botlevel::fromDelay(c.getInteger("right_script_strength"));
	for (int i = 0; i < 2; ++i)
	{
		mPower[i] = (uint8_t)team::clampPower(c.getInteger(i == 0 ? "power_left" : "power_right", 0));
		mColor[i] = c.loadPlayerIdentity((PlayerSide)i, false).getStaticColor();
		mPowerKey[i] = powerKeyText((PlayerSide)i);
	}
}

int MatchSetupState::stepper(float x, float y, float w, const std::string& text)
{
	IMGUI& imgui = getIMGUI();
	int d = 0;
	if (imgui.doImageButton(GEN_ID, Vector2(x + 11, y + 12), Vector2(22, 24), "gfx/pfeil_links.bmp", true))
		d = -1;
	if (imgui.doButton(GEN_ID, Vector2(x + w / 2, y), text, TF_ALIGN_CENTER))
		d = 1;
	if (imgui.doImageButton(GEN_ID, Vector2(x + w - 11, y + 12), Vector2(22, 24), "gfx/pfeil_rechts.bmp", true))
		d = 1;
	return d;
}

void MatchSetupState::panel(float x, float y, float w, float h, const Color& stripe)
{
	IMGUI& imgui = getIMGUI();
	imgui.doOverlay(GEN_ID, Vector2(x, y), Vector2(x + w, y + h), Color(16, 20, 30), 0.78);
	imgui.doOverlay(GEN_ID, Vector2(x, y), Vector2(x + w, y + 3), stripe, 1.0);
}

void MatchSetupState::blobCard(float x, float y, float w, int side)
{
	IMGUI& imgui = getIMGUI();
	panel(x, y, w, 146, mColor[side]);
	// who plays: player 1, or the opponent (PLAYER 2 or a CPU of a strength, one list)
	if (side == 0)
		imgui.doText(GEN_ID, Vector2(x + w / 2, y + 10), "PLAYER 1", TF_ALIGN_CENTER);
	else
	{
		const int n = 1 + botlevel::COUNT;
		int o = mOpponentCpu ? 1 + mCpuLevel : 0;
		const int d = stepper(x, y + 10, w, o == 0 ? std::string("PLAYER 2") : std::string("CPU ") + botlevel::NAME[o - 1]);
		if (d)
		{
			o = (o + n + d) % n;
			mOpponentCpu = o > 0;
			if (o > 0)
				mCpuLevel = o - 1;
		}
	}
	// the blob: < NAME >, underlined in its colour; what it does, what it costs, the key
	int power = mPower[side];
	const int d = stepper(x, y + 42, w, team::powerName(power));
	if (d)
		power = (power + team::POWER_COUNT + d) % team::POWER_COUNT;
	mPower[side] = (uint8_t)power;
	const float nw = std::strlen(team::powerName(power)) * FONT_WIDTH_NORMAL;
	imgui.doOverlay(GEN_ID, Vector2(x + w / 2 - nw / 2, y + 69), Vector2(x + w / 2 + nw / 2, y + 72), powerColor(power), 1.0);
	imgui.doText(GEN_ID, Vector2(x + w / 2, y + 80), team::powerInfo(power, 0), TF_SMALL_FONT | TF_ALIGN_CENTER);
	imgui.doText(GEN_ID, Vector2(x + w / 2, y + 96), team::powerInfo(power, 1), TF_SMALL_FONT | TF_ALIGN_CENTER);
	if (*team::powerCost(power))
		imgui.doText(GEN_ID, Vector2(x + w / 2, y + 112), team::powerCost(power), TF_SMALL_FONT | TF_ALIGN_CENTER);
	if (power != team::POWER_NONE && (side == 0 || !mOpponentCpu))   // players only: the CPU presses it itself
		imgui.doText(GEN_ID, Vector2(x + w / 2, y + 128), mPowerKey[side], TF_SMALL_FONT | TF_ALIGN_CENTER);
}

void MatchSetupState::step_impl()
{
	IMGUI& imgui = getIMGUI();
	imgui.doCursor();
	imgui.doImage(GEN_ID, Vector2(400, 300), "background");
	imgui.doOverlay(GEN_ID, Vector2(0, 0), Vector2(800, 600), Color(0, 0, 0), 0.82);

	if (mDashView)
	{
		if (mEditor.drawDash(imgui, getInputMgr().exit()))
		{
			mDashView = false;
			imgui.resetSelection();
		}
		return;
	}

	// the match as it will be: two CPUs play it with these blobs, on this court, with this dash
	team::Settings s;
	s.width = (float)mEditor.width;
	s.maxTouches = mEditor.touches;
	s.scoreToWin = 99;
	s.dashMode[0] = (uint8_t)mEditor.dashMode(0);
	s.dashMode[1] = (uint8_t)mEditor.dashMode(1);
	s.dashBoost = mEditor.dashBoost;
	s.dashDelay = (uint8_t)mEditor.dashDelay;
	s.power[0] = mPower[0];
	s.power[1] = mPower[1];
	const int key = (int)s.width * 1000 + s.maxTouches * 50 + s.flags() * 7 + mPower[0] * 3 + mPower[1];
	if (!mDemo || key != mDemoKey || mDemo->state().winner >= 0 || mDemoFrames > 75 * 60)
	{
		mDemo.reset(new team::Match({team::SIDE_LEFT, team::SIDE_RIGHT}, s));
		mDemo->takeEvents();
		mBots[0] = team::Bot(1);
		mBots[1] = team::Bot(1);
		mDemoKey = key;
		mDemoFrames = 0;
	}
	team::Input in[team::MAX_SLOTS];
	for (int i = 0; i < 2; ++i)
		in[i] = mBots[i].think(*mDemo, i);
	mDemo->step(in);
	mDemo->takeEvents();
	mDemoFrames++;

	imgui.doText(GEN_ID, Vector2(400, 8), "NEXT MATCH", TF_ALIGN_CENTER);
	const float pw = 320, ph = 240, px = 400 - pw / 2, py = 40;
	CourtView view = viewOf(mDemo->state(), s.width, {mColor[0], mColor[1]}, s.power);
	view.ballMarker = false;
	view.fxChannel = 104;
	imgui.doOverlay(GEN_ID, Vector2(px - 3, py - 3), Vector2(px + pw + 3, py + ph + 3), Color(255, 255, 255), 0.3);
	imgui.doCourtPreview(GEN_ID, Vector2(px, py), Vector2(px + pw, py + ph), view);

	// the two players, under their halves of the court
	const float lx = 16, rx = 402, cw = 382;
	blobCard(lx, 292, cw, 0);
	blobCard(rx, 292, cw, 1);

	// the rules of the match: four cells, a small heading and the value
	const float r1 = 446, r2 = 500, chh = 48;
	panel(lx, r1, cw, chh, Color(90, 100, 120));
	imgui.doText(GEN_ID, Vector2(lx + cw / 2, r1 + 5), "COURT LENGTH", TF_SMALL_FONT | TF_ALIGN_CENTER);
	{
		const int d = stepper(lx, r1 + 20, cw, std::to_string(mEditor.width));
		if (d)
		{
			// in steps of 100 (the exact length: Options, GAME RULES)
			int w = d > 0 ? (mEditor.width / 100 + 1) * 100 : ((mEditor.width + 99) / 100 - 1) * 100;
			mEditor.width = std::max((int)MatchSettings::MIN_WIDTH, std::min((int)MatchSettings::MAX_WIDTH, w));
		}
	}
	panel(rx, r1, cw, chh, Color(90, 100, 120));
	imgui.doText(GEN_ID, Vector2(rx + cw / 2, r1 + 5), "TOUCHES PER SIDE", TF_SMALL_FONT | TF_ALIGN_CENTER);
	{
		const int d = stepper(rx, r1 + 20, cw, mEditor.touches == 0 ? std::string("NO LIMIT") : std::to_string(mEditor.touches));
		if (d)
		{
			// 1 .. 10, then no limit
			int t = mEditor.touches == 0 ? MatchSettings::MAX_TOUCH_SETTING + 1 : mEditor.touches;
			t = (t - 1 + d + MatchSettings::MAX_TOUCH_SETTING + 1) % (MatchSettings::MAX_TOUCH_SETTING + 1) + 1;
			mEditor.touches = t > MatchSettings::MAX_TOUCH_SETTING ? 0 : t;
		}
	}
	panel(lx, r2, cw, chh, Color(90, 100, 120));
	imgui.doText(GEN_ID, Vector2(lx + cw / 2, r2 + 5), "RULE SET", TF_SMALL_FONT | TF_ALIGN_CENTER);
	if (!mRuleSets.empty())
	{
		const int n = (int)mRuleSets.size();
		const int d = stepper(lx, r2 + 20, cw, ruleSetName(mRuleSets[mRuleSet]));
		if (d)
			mRuleSet = (mRuleSet + n + d) % n;
	}
	panel(rx, r2, cw, chh, Color(90, 100, 120));
	imgui.doText(GEN_ID, Vector2(rx + cw / 2, r2 + 5), "DASH", TF_SMALL_FONT | TF_ALIGN_CENTER);
	{
		const int d = stepper(rx, r2 + 20, cw, mEditor.sidesText());
		if (d)
			mEditor.dashSides = (mEditor.dashSides + 4 + d) % 4;
		// its details (directions, cooldown, fast hits): the cog in the cell's corner
		if (imgui.doImageButton(GEN_ID, Vector2(rx + cw / 2 + 46, r2 + 11), Vector2(22, 22), "gfx/zahnrad.bmp", true))
		{
			mDashView = true;
			imgui.resetSelection();
			return;
		}
	}

	const bool start = imgui.doButton(GEN_ID, Vector2(300, 562), "START", TF_ALIGN_CENTER);
	const bool cancel = imgui.doButton(GEN_ID, Vector2(500, 562), TextManager::LBL_CANCEL, TF_ALIGN_CENTER) || getInputMgr().exit();
	if (start || cancel)
	{
		// everything chosen here is kept for next time (START in the main menu plays with it)
		mEditor.save();
		UserConfig c;
		c.loadFile("config.xml");
		if (!mRuleSets.empty())
			c.setString("rules", mRuleSets[mRuleSet] + ".lua");
		c.setBool("right_player_human", !mOpponentCpu);
		if (mOpponentCpu)
		{
			c.setInteger("right_script_strength", botlevel::DELAY[mCpuLevel]);
			if (c.getString("right_script_name").empty())
				c.setString("right_script_name", "reduced");
		}
		c.setInteger("power_left", mPower[0]);
		c.setInteger("power_right", mPower[1]);
		c.saveFile("config.xml");
		if (start)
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
		}
		else
			switchState(new MainMenuState());
	}
}

// ---------------------------------------------------------------- TeamOnlineState

TeamOnlineState::TeamOnlineState(const std::string& host, int port, bool lan, bool rejoin)
	: mClient(new team::Client()), mHost(host), mPort(port), mLan(lan), mAutoRejoin(rejoin ? 75 * 30 : 0)
{
	UserConfig config;
	config.loadFile("config.xml");
	PlayerIdentity me = config.loadPlayerIdentity((PlayerSide)config.getInteger("network_side"), true);
	mPower = team::clampPower(config.getInteger("power_left", 0));
	mClient->setPower(mPower);
	mClient->connect(host, port, me.getName(), me.getStaticColor().toInt());
	// input delay (config.xml network_input_delay, frames): the own blob reacts later, the others and the
	// ball need less prediction, so they jump less
	mInputDelay = std::max(0, std::min(3, config.getInteger("network_input_delay", 1)));
	mClient->setInputDelay(mInputDelay);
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
		d = createKeyboardInput(im, SDLK_LEFT, SDLK_RIGHT, SDLK_UP, SDLK_DOWN);
	mInput = std::make_shared<LocalInputSource>(std::move(d));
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
	// dash: the dash key or button of either player's controls (input options), with a direction
	if (mInput->dashPressed() || (mInput2 && mInput2->dashPressed()))
		in.dash = true;
	// down: only for a dash in all directions
	if (mInput->downPressed() || (mInput2 && mInput2->downPressed()))
		in.down = true;
	// the power key of the blob character (input options)
	if (mInput->powerPressed() || (mInput2 && mInput2->powerPressed()))
		in.power = true;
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

void TeamOnlineState::blobView()
{
	IMGUI& imgui = getIMGUI();
	imgui.doText(GEN_ID, Vector2(400, 12), "CHOOSE YOUR BLOB", TF_ALIGN_CENTER);
	UserConfig c;
	c.loadFile("config.xml");
	const Color color = c.loadPlayerIdentity((PlayerSide)c.getInteger("network_side"), true).getStaticColor();
	mPicker.draw(imgui, 220, 56, 360, mPower, "YOU", color);
	imgui.doText(GEN_ID, Vector2(400, 506), powerKeyText((PlayerSide)c.getInteger("network_side")), TF_SMALL_FONT | TF_ALIGN_CENTER);
	imgui.doText(GEN_ID, Vector2(400, 528), "KEYS: OPTIONS, INPUT", TF_SMALL_FONT | TF_ALIGN_CENTER);
	if (imgui.doButton(GEN_ID, Vector2(400, 556), TextManager::LBL_OK, TF_ALIGN_CENTER))
	{
		c.setInteger("power_left", mPower);
		c.saveFile("config.xml");
		mClient->setPower(mPower);
		mBlobView = false;
		imgui.resetSelection();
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
		mWasPlaying = st == S::PLAYING;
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
		const char* msg = st == S::CONNECTING ? "CONNECTING..." : st == S::FAILED ? (mWasPlaying ? "CONNECTION LOST" : "COULD NOT CONNECT")
			: "THIS SERVER HAS NO TEAM GAMES";
		imgui.doText(GEN_ID, Vector2(400, 250), msg, TF_ALIGN_CENTER);
		if (st == S::NO_TEAMS)
		{
			// a classic server: its normal 1 vs 1 lobby
			openClassicLobby();
			return;
		}
		if (st == S::FAILED && mWasPlaying)
		{
			// the connection broke during a game: a bot plays the seat until this player takes it back
			imgui.doText(GEN_ID, Vector2(400, 290), "a bot plays for you until you are back", TF_SMALL_FONT | TF_ALIGN_CENTER);
			if (imgui.doButton(GEN_ID, Vector2(400, 340), "RECONNECT", TF_ALIGN_CENTER))
			{
				switchState(new TeamOnlineState(mHost, mPort, mLan, true));
				return;
			}
		}
		if (imgui.doButton(GEN_ID, Vector2(400, 400), TextManager::LBL_CANCEL, TF_ALIGN_CENTER) || back)
			backToServerList();
		return;
	}

	if (mBlobView)
	{
		blobView();
		if (back)
			mBlobView = false;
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
		if (mDashView)
		{
			if (mEditor.drawDash(getIMGUI(), back))
			{
				mDashView = false;
				getIMGUI().resetSelection();
			}
			return;
		}
		createPanel();
		if (back)
			mCreating = false;
		return;
	}
	if (mTakeRoom)
	{
		takePanel();
		if (back)
			mTakeRoom = 0;
		return;
	}
	lobby();
	if (back)
		switchState(new MainMenuState());
}

namespace
{
	int botSeats(const team::RoomInfo& r)
	{
		return (int)std::count(r.kind.begin(), r.kind.end(), (unsigned char)team::SEAT_BOT);
	}
	/// the seat a bot took over from this player (who lost the connection or left), or -1
	int oldSeat(const team::RoomInfo& r, const std::string& me)
	{
		const std::string mine = me.substr(0, 25) + " (BOT)";
		for (size_t i = 0; i < r.kind.size(); ++i)
			if (r.running && r.kind[i] == team::SEAT_BOT && r.name[i] == mine)
				return (int)i;
		return -1;
	}
}

// a running room with bots: which bot's place to take (each seat keeps its blob character)
void TeamOnlineState::takePanel()
{
	IMGUI& imgui = getIMGUI();
	const team::RoomInfo* r = nullptr;
	for (const auto& x : mClient->rooms())
		if (x.id == mTakeRoom)
			r = &x;
	if (!r || !r->running || botSeats(*r) == 0)
	{
		mTakeRoom = 0;
		return;
	}
	imgui.doText(GEN_ID, Vector2(400, 40), "PLAY INSTEAD OF A BOT", TF_ALIGN_CENTER);
	imgui.doText(GEN_ID, Vector2(400, 84), rulesLine(r->mode, r->settings), TF_SMALL_FONT | TF_ALIGN_CENTER);
	imgui.doText(GEN_ID, Vector2(400, 104), "you play on with the score and the blob of that seat", TF_SMALL_FONT | TF_ALIGN_CENTER);
	const std::vector<int> sides = team::seatSides(r->mode);
	float y = 150;
	for (size_t i = 0; i < r->kind.size(); ++i)
	{
		const bool bot = r->kind[i] == team::SEAT_BOT;
		std::string line = std::string(sides[i] == team::SIDE_LEFT ? "LEFT   " : "RIGHT  ") + r->name[i] + "  " + team::powerName(r->power[i]);
		if (bot)
		{
			if (imgui.doButton(GEN_ID, Vector2(60, y), line, TF_SMALL_FONT))
			{
				mClient->take(r->id, (int)i);
				mTakeRoom = 0;
				return;
			}
		}
		else
			imgui.doText(GEN_ID, Vector2(60, y), line + "  (PLAYER)", TF_SMALL_FONT);
		y += 40;
	}
	if (imgui.doButton(GEN_ID, Vector2(400, 530), TextManager::LBL_CANCEL, TF_ALIGN_CENTER))
		mTakeRoom = 0;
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
		const int bots = botSeats(r);
		e += r.running ? std::string("   PLAYING") + (bots ? ", " + std::to_string(bots) + (bots == 1 ? " BOT" : " BOTS") : "")
			: "   " + std::to_string(r.freeSeats()) + " FREE";
		e += "   " + who;
		entries.push_back(e);
	}
	if (entries.empty())
		imgui.doText(GEN_ID, Vector2(400, 200), "no rooms yet - create one", TF_SMALL_FONT | TF_ALIGN_CENTER);
	// a game that this player lost the connection to: selected once, its button says REJOIN
	if (mAutoRejoin > 0)
		--mAutoRejoin;
	for (size_t i = 0; i < rooms.size(); ++i)
		if (mAutoRejoin > 0 && oldSeat(rooms[i], mClient->myName()) >= 0)
		{
			// back after a lost connection: straight into the old seat
			mAutoRejoin = 0;
			mClient->take(rooms[i].id, oldSeat(rooms[i], mClient->myName()));
			return;
		}
	for (size_t i = 0; i < rooms.size(); ++i)
		if (oldSeat(rooms[i], mClient->myName()) >= 0 && mRejoinSeen != rooms[i].id)
		{
			mRejoinSeen = rooms[i].id;
			mSelected = (unsigned)i;
		}
	if (mSelected >= entries.size())
		mSelected = entries.empty() ? 0 : entries.size() - 1;
	bool enter = false;
	if (!entries.empty())
		enter = imgui.doSelectbox(GEN_ID, Vector2(25, 60), Vector2(775, 370), entries, mSelected, TF_SMALL_FONT) == SBA_DBL_CLICK;
	if (imgui.doButton(GEN_ID, Vector2(40, 384), std::string("YOUR BLOB: ") + team::powerName(mPower)))
	{
		mBlobView = true;
		imgui.resetSelection();
		return;
	}

	bool canJoin = !rooms.empty() && !rooms[mSelected].running && rooms[mSelected].freeSeats() > 0;
	// a running game with bots: PLAY takes a bot's place (REJOIN: the own old one)
	const bool canTake = !rooms.empty() && rooms[mSelected].running && botSeats(rooms[mSelected]) > 0;
	if (canTake)
	{
		const team::RoomInfo& r = rooms[mSelected];
		const int mine = oldSeat(r, mClient->myName());
		if (imgui.doButton(GEN_ID, Vector2(40, 430), mine >= 0 ? "REJOIN" : "PLAY"))
		{
			if (mine >= 0)
				mClient->take(r.id, mine);
			else
			{
				mTakeRoom = r.id;
				imgui.resetSelection();
			}
			return;
		}
	}
	else if ((imgui.doButton(GEN_ID, Vector2(40, 430), "JOIN", canJoin ? TF_NORMAL : TF_NORMAL) || enter) && canJoin)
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
	// input delay, for the next game: 0 to 3 frames
	if (imgui.doButton(GEN_ID, Vector2(40, 480), "INPUT DELAY: " + std::to_string(mInputDelay) + (mInputDelay == 1 ? " FRAME" : " FRAMES")))
	{
		mInputDelay = (mInputDelay + 1) % 4;
		mClient->setInputDelay(mInputDelay);
		UserConfig c;
		c.loadFile("config.xml");
		c.setInteger("network_input_delay", mInputDelay);
		c.saveFile("config.xml");
	}
	imgui.doText(GEN_ID, Vector2(560, 486), mInputDelay == 0 ? "most direct" : "others jump less", TF_SMALL_FONT);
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
	// which sides dash; the cog: the DASH view
	if (imgui.doButton(GEN_ID, Vector2(40, 430), std::string("DASH: ") + mEditor.sidesText()))
		mEditor.dashSides = (mEditor.dashSides + 1) % 4;
	if (imgui.doImageButton(GEN_ID, Vector2(340, 442), Vector2(28, 28), "gfx/zahnrad.bmp", true))
	{
		mDashView = true;
		imgui.resetSelection();
		return;
	}

	if (imgui.doButton(GEN_ID, Vector2(40, 490), "CREATE"))
	{
		team::Settings s;
		s.width = mEditor.width;
		s.maxTouches = mEditor.touches;
		s.dashMode[0] = (uint8_t)mEditor.dashMode(0);
		s.dashMode[1] = (uint8_t)mEditor.dashMode(1);
		s.dashBoost = mEditor.dashBoost;
		s.dashDelay = (uint8_t)mEditor.dashDelay;
		mEditor.save();
		mClient->create((team::Mode)mCreateMode, s);
		mCreating = false;
	}
	if (imgui.doButton(GEN_ID, Vector2(480, 490), TextManager::LBL_CANCEL))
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
			std::string what = r.kind[i] == team::SEAT_BOT ? "bot" : "player";
			if (i < r.power.size())
				what += std::string(" - ") + team::powerName(r.power[i]);
			imgui.doText(GEN_ID, Vector2(x + 20, y + 30), what, TF_SMALL_FONT);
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
	if (imgui.doButton(GEN_ID, Vector2(40, 430), std::string("YOUR BLOB: ") + team::powerName(mPower)))
	{
		mBlobView = true;
		imgui.resetSelection();
		return;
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
	CourtView view = viewOf(st, mClient->settings().width, colors, mClient->settings().power);
	for (int i = 0; i < view.blobs; ++i)
		view.label[i] = i == mClient->mySeat() ? std::string("YOU") : mClient->name(i);
	const bool spectator = mClient->spectating();
	// dash trail: positions while dashing, fading out afterwards
	for (int i = 0; i < st.slots && i < 4; ++i)
	{
		auto& t = mTrail[i];
		if (st.blob[i].dash.running())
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
			mEditor.setDashModes(mClient->settings().dashMode[0], mClient->settings().dashMode[1]);
			mEditor.dashBoost = mClient->settings().dashBoost;
			mEditor.dashDelay = mClient->settings().dashDelay;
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
	// the Escape that opens the box must not also press its NO (buttons labelled NO take Escape as a click)
	const bool toggled = pauseHit || (im.exit() && !chatWasOpen);
	if (toggled)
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
		if (imgui.doButton(GEN_ID, Vector2(500, 320), TextManager::LBL_NO, TF_ALIGN_CENTER) && !toggled)
			mQuitAsked = false;
	}
}
