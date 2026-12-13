/*=============================================================================
Blobby Volley 2
Copyright (C) 2006 Jonathan Sieber (jonathan_sieber@yahoo.de)
Copyright (C) 2006 Daniel Knobe (daniel-knobe@web.de)

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with this program; if not, write to the Free Software
Foundation, Inc., 59 Temple Place, Suite 330, Boston, MA  02111-1307  USA
=============================================================================*/

/* header include */
#include "LocalInputSource.h"

/* include  */
#include "InputManager.h"
#include "InputDevice.h"
#include "DuelMatch.h"
#include "MatchSettings.h"
#include "UserConfig.h"

#include <cctype>
#include <cmath>
#include <SDL.h>

/* implementation */

LocalInputSource::LocalInputSource(std::unique_ptr<InputDevice> device, PlayerSide side, const DuelMatch* match)
: mInputDevice(std::move(device)), mSide(side), mMatch(match)
{
	if (side == NO_PLAYER || !match)
		return;
	// dash keys follow the movement keys: on the arrows Down or Right Shift, on
	// A, D, W S or Left Shift; player 1 (left blob) also Space, or the own key from GAME RULES
	UserConfig input;
	input.loadFile("inputconfig.xml");
	std::string moveLeft = input.getString(std::string(side == LEFT_PLAYER ? "left" : "right") + "_blobby_keyboard_left");
	for (auto& ch : moveLeft) ch = (char)std::tolower((unsigned char)ch);
	const bool wasd = moveLeft == "a";
	mDashScan[0] = wasd ? SDL_SCANCODE_S : SDL_SCANCODE_DOWN;
	mDashScan[1] = wasd ? SDL_SCANCODE_LSHIFT : SDL_SCANCODE_RSHIFT;
	if (side == LEFT_PLAYER)
	{
		mDashScan[2] = SDL_SCANCODE_SPACE;
		UserConfig cfg;
		cfg.loadFile("config.xml");
		const std::string dk = cfg.getString("dash_key");
		SDL_Keycode key = dk.empty() ? SDLK_UNKNOWN : SDL_GetKeyFromName(dk.c_str());
		if (key != SDLK_UNKNOWN)
		{
			mDashScan[0] = SDL_GetScancodeFromKey(key);
			mDashScan[1] = mDashScan[2] = -1;
		}
	}
}

LocalInputSource::~LocalInputSource() = default;


PlayerInputAbs LocalInputSource::getNextInput()
{
	PlayerInputAbs in = mInputDevice->transferInput( );
	if (mMatch && MatchSettings::dash() && dashWanted(in))
		in.setDash(true);
	return in;
}

bool LocalInputSource::dashWanted(const PlayerInputAbs& in)
{
	if (in.isRelative())
	{
		mPrevTarget = -1;
		// keyboard (also a joystick with a keyboard dash key): the dash key with a direction
		const Uint8* k = SDL_GetKeyboardState(nullptr);
		for (int sc : mDashScan)
			if (sc >= 0 && k[sc])
				return true;
		return false;
	}
	// mouse / touch: the finger lands far from the blob (a new touch, not a
	// slide): dash there, like in team games
	const int t = in.getTarget();
	const float x = mMatch->getBlobPosition(mSide).x;
	const bool jump = mPrevTarget >= 0 && std::abs(t - mPrevTarget) > 100 &&
		std::fabs(in.courtTarget() - x) > MatchSettings::courtWidth() * 0.25f;
	mPrevTarget = t;
	return jump;
}
