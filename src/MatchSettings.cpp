#include "MatchSettings.h"

#include <algorithm>
#include "IUserConfigReader.h"

namespace MatchSettings
{
	static float gWidth = DEFAULT_WIDTH;
	static int gTouches = DEFAULT_TOUCHES;
	static int gDashMode[2] = {0, 0};
	static bool gDashBoost = false;
	static int gDashDelay = 1;   // team::DELAY_SHORT
	static int gPower[2] = {0, 0};
	int power(int side) { return side >= 0 && side < 2 ? gPower[side] : 0; }
	void setPower(int side, int p) { if (side >= 0 && side < 2) gPower[side] = p >= 0 && p < 4 ? p : 0; }

	float courtWidth() { return gWidth; }
	void setCourtWidth(float w) { gWidth = std::max(MIN_WIDTH, std::min(MAX_WIDTH, w)); }
	int maxTouches() { return gTouches; }
	void setMaxTouches(int n) { gTouches = std::max(0, n); }
	int dashMode(int side) { return side >= 0 && side < 2 ? gDashMode[side] : 0; }
	void setDashMode(int side, int mode) { if (side >= 0 && side < 2) gDashMode[side] = std::max(0, std::min(2, mode)); }
	int dashDelay() { return gDashDelay; }
	void setDashDelay(int delay) { gDashDelay = std::max(0, std::min(2, delay)); }
	bool dashBoost() { return gDashBoost; }
	void setDashBoost(bool on) { gDashBoost = on; }

	void reset()
	{
		gWidth = DEFAULT_WIDTH;
		gTouches = DEFAULT_TOUCHES;
		gDashMode[0] = gDashMode[1] = 0;
		gDashBoost = false;
		gDashDelay = 1;
		gPower[0] = gPower[1] = 0;
	}

	void loadForLocalGame(bool nightly)
	{
		reset();
		if (!nightly)
			return;
		auto cfg = IUserConfigReader::createUserConfigReader("config.xml");
		setCourtWidth(cfg->getFloat("court_width", DEFAULT_WIDTH));
		setMaxTouches(cfg->getInteger("max_touches", DEFAULT_TOUCHES));
		setDashMode(0, cfg->getInteger("dash_mode_left", 0));
		setDashMode(1, cfg->getInteger("dash_mode_right", 0));
		setDashBoost(cfg->getBool("dash_boost", true));
		setDashDelay(cfg->getInteger("dash_delay", 1));
		setPower(0, cfg->getInteger("power_left", 0));
		setPower(1, cfg->getInteger("power_right", 0));
	}
}
