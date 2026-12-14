/*=============================================================================
Match settings that the nightly lets players change: court length and the
number of touches per side, which side may dash and fast dash hits. Classic online games
always use the defaults (no dash).
=============================================================================*/
#pragma once

namespace MatchSettings
{
	const float DEFAULT_WIDTH = 800;
	const float MIN_WIDTH = 600;
	const float MAX_WIDTH = 1400;
	const int DEFAULT_TOUCHES = 3;
	const int MAX_TOUCH_SETTING = 10;   // slider steps 1..10, one more step = infinite (0)

	/// court length used by the classic engine (PhysicWorld, bots, renderer)
	float courtWidth();
	void setCourtWidth(float w);
	inline float net() { return courtWidth() / 2; }

	/// most touches per side; 0 = no limit
	int maxTouches();
	void setMaxTouches(int n);

	/// true if n touches in a row break the limit
	inline bool tooMany(int n) { return maxTouches() > 0 && n > maxTouches(); }
	/// what a classic rules script sees from touches(): its own "> 3" check then
	/// enforces the setting
	inline int forRules(int n) { return tooMany(n) ? (n > 4 ? n : 4) : (n > 3 ? 3 : n); }

	/// how the blob of this side (0 = left, 1 = right) may dash (team::DashMode; local games,
	/// nightly): see PhysicWorld::handleBlob
	int dashMode(int side);
	void setDashMode(int side, int mode);
	/// either side may dash
	inline bool anyDash() { return dashMode(0) != 0 || dashMode(1) != 0; }
	/// a hit during or just after a dash is faster (team::DASH_HIT_BOOST)
	bool dashBoost();
	void setDashBoost(bool on);
	/// team::DashDelay before the next dash
	int dashDelay();
	void setDashDelay(int delay);

	/// the blob character of this side (team::Power, team/Power.h; local games, nightly)
	int power(int side);
	void setPower(int side, int power);
	inline bool anyPower() { return power(0) != 0 || power(1) != 0; }

	/// read court_width / max_touches / dash_mode_left / dash_mode_right / dash_boost /
	/// dash_delay / power_left / power_right from config.xml (nightly), else defaults
	void loadForLocalGame(bool nightly);
	void reset();
}
