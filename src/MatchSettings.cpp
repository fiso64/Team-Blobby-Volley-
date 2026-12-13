#include "MatchSettings.h"

#include <algorithm>
#include "IUserConfigReader.h"

namespace MatchSettings
{
	static float gWidth = DEFAULT_WIDTH;
	static int gTouches = DEFAULT_TOUCHES;

	float courtWidth() { return gWidth; }
	void setCourtWidth(float w) { gWidth = std::max(MIN_WIDTH, std::min(MAX_WIDTH, w)); }
	int maxTouches() { return gTouches; }
	void setMaxTouches(int n) { gTouches = std::max(0, n); }

	void reset()
	{
		gWidth = DEFAULT_WIDTH;
		gTouches = DEFAULT_TOUCHES;
	}

	void loadForLocalGame(bool nightly)
	{
		reset();
		if (!nightly)
			return;
		auto cfg = IUserConfigReader::createUserConfigReader("config.xml");
		setCourtWidth(cfg->getFloat("court_width", DEFAULT_WIDTH));
		setMaxTouches(cfg->getInteger("max_touches", DEFAULT_TOUCHES));
	}
}
