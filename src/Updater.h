/*=============================================================================
Blobby Volley 2 - in-game updates (community build)

The game asks a small text file on the website which build is current for its
channel (stable or nightly) and platform. If a newer one exists, the main menu
offers UPDATE: desktop builds download the package with the system's own curl
and tar, swap their files after the game quits and start again; Android
downloads the APK and opens the system installer.
=============================================================================*/
#pragma once

#include <string>

namespace Updater
{
	enum class Status { IDLE, CHECKING, UP_TO_DATE, AVAILABLE, WORKING, FAILED };

	/// "stable" or "nightly" (from data/channel.txt; stable when missing)
	const std::string& channel();
	bool nightly();
	/// e.g. "2.2.1" or "2.3 NIGHTLY 11"
	std::string versionName();

	/// look for a newer build in the background (once per run)
	void startCheck();
	Status status();
	/// version offered, or the error / progress text to show
	std::string message();

	/// download and install the offered build (background). On desktop the game quits by itself once
	/// the new files are ready; quitRequested() tells the main loop.
	void startUpdate();
	bool quitRequested();
}
