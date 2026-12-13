/*=============================================================================
Match settings that the nightly lets players change: court length and the
number of touches per side, and the dash in 1 vs 1. Classic online games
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

	/// dash for both blobs (local 1 vs 1, nightly): see PhysicWorld::handleBlob
	bool dash();
	void setDash(bool on);

	/// read court_width / max_touches / dash_1v1 from config.xml (nightly), else defaults
	void loadForLocalGame(bool nightly);
	void reset();
}
