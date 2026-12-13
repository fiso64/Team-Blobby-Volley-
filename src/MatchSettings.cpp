#include "MatchSettings.h"

#include <algorithm>
#include "IUserConfigReader.h"

namespace MatchSettings
{
	static float gWidth = DEFAULT_WIDTH;
	static int gTouches = DEFAULT_TOUCHES;
	static bool gDash[2] = {false, false};
	static bool gDashBoost = false;

	float courtWidth() { return gWidth; }
	void setCourtWidth(float w) { gWidth = std::max(MIN_WIDTH, std::min(MAX_WIDTH, w)); }
	int maxTouches() { return gTouches; }
	void setMaxTouches(int n) { gTouches = std::max(0, n); }
	bool dash(int side) { return side >= 0 && side < 2 && gDash[side]; }
	void setDash(int side, bool on) { if (side >= 0 && side < 2) gDash[side] = on; }
	bool dashBoost() { return gDashBoost; }
	void setDashBoost(bool on) { gDashBoost = on; }

	void reset()
	{
		gWidth = DEFAULT_WIDTH;
		gTouches = DEFAULT_TOUCHES;
		gDash[0] = gDash[1] = false;
		gDashBoost = false;
	}

	void loadForLocalGame(bool nightly)
	{
		reset();
		if (!nightly)
			return;
		auto cfg = IUserConfigReader::createUserConfigReader("config.xml");
		setCourtWidth(cfg->getFloat("court_width", DEFAULT_WIDTH));
		setMaxTouches(cfg->getInteger("max_touches", DEFAULT_TOUCHES));
		// dash_1v1: the single switch of earlier versions
		const bool old = cfg->getBool("dash_1v1", true);
		setDash(0, cfg->getBool("dash_left", old));
		setDash(1, cfg->getBool("dash_right", old));
		setDashBoost(cfg->getBool("dash_boost", true));
	}
}
