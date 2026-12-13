#pragma once

#include <cstdlib>

/// CPU strength levels for local games. A level is stored as the bot's reaction
/// delay in frames (config.xml left/right_script_strength, 0 = no delay). The
/// original game went up to 25; BEGINNER goes further, for new players.
namespace botlevel
{
	const int COUNT = 5;
	const int DELAY[COUNT] = { 40, 24, 15, 7, 0 };
	const char* const NAME[COUNT] = { "BEGINNER", "EASY", "MEDIUM", "HARD", "EXPERT" };

	/// the level closest to a stored delay
	inline int fromDelay(int delay)
	{
		int best = 0;
		for (int i = 1; i < COUNT; ++i)
			if (std::abs(DELAY[i] - delay) < std::abs(DELAY[best] - delay))
				best = i;
		return best;
	}
}
