#pragma once
// Bot mode: when config.xml sets "network_bot_script" (e.g. "reduced.lua"),
// the client plays online games with that CPU script, keeps an open game in
// the lobby, starts as soon as someone joins and goes back after each match.
#include <string>
#include "IUserConfigReader.h"

inline const std::string& botScript()
{
	static const std::string script = [] {
		try {
			auto c = IUserConfigReader::createUserConfigReader("config.xml");
			return c->getString("network_bot_script", "");
		} catch (...) { return std::string(); }
	}();
	return script;
}

inline bool isBot() { return !botScript().empty(); }

inline int botStrength()
{
	static const int s = [] {
		try { return IUserConfigReader::createUserConfigReader("config.xml")->getInteger("network_bot_strength"); }
		catch (...) { return 4; }
	}();
	return s;
}
