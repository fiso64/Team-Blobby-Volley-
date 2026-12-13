#include "MatchSettings.h"

#include <algorithm>
#include "IUserConfigReader.h"

namespace MatchSettings
{
	static float gWidth = DEFAULT_WIDTH;
	static int gTouches = DEFAULT_TOUCHES;
	static bool gDash = false;

	float courtWidth() { return gWidth; }
	void setCourtWidth(float w) { gWidth = std::max(MIN_WIDTH, std::min(MAX_WIDTH, w)); }
	int maxTouches() { return gTouches; }
	void setMaxTouches(int n) { gTouches = std::max(0, n); }
	bool dash() { return gDash; }
	void setDash(bool on) { gDash = on; }

	void reset()
	{
		gWidth = DEFAULT_WIDTH;
		gTouches = DEFAULT_TOUCHES;
		gDash = false;
	}

	void loadForLocalGame(bool nightly)
	{
		reset();
		if (!nightly)
			return;
		auto cfg = IUserConfigReader::createUserConfigReader("config.xml");
		setCourtWidth(cfg->getFloat("court_width", DEFAULT_WIDTH));
		setMaxTouches(cfg->getInteger("max_touches", DEFAULT_TOUCHES));
		setDash(cfg->getBool("dash_1v1", true));
	}
}
