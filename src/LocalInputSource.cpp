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

#include <cmath>

/* implementation */

LocalInputSource::LocalInputSource(std::unique_ptr<InputDevice> device, PlayerSide side, const DuelMatch* match)
: mInputDevice(std::move(device)), mSide(side), mMatch(match)
{
}

LocalInputSource::~LocalInputSource() = default;


PlayerInputAbs LocalInputSource::getNextInput()
{
	PlayerInputAbs in = mInputDevice->transferInput( );
	mDashPressed = in.isRelative() && in.wantsDash();
	mDownPressed = in.isRelative() && in.wantsDown();
	mPowerPressed = in.wantsPower();
	// the power key only in a local game (never to the classic online server)
	in.setPower(mMatch != nullptr && mPowerPressed);
	// the dash only goes out in a local game with the dash on for this side, down only with the
	// dash in all directions (never to the classic online server)
	const int mode = mMatch ? MatchSettings::dashMode(mSide) : 0;
	const bool dash = mode != 0 && dashWanted(in);
	in.setDash(dash);
	in.setDown(mode == 2 && in.wantsDown());
	return in;
}

bool LocalInputSource::dashWanted(const PlayerInputAbs& in)
{
	if (in.isRelative())
	{
		mPrevTarget = -1;
		// keyboard or joystick: the dash key or button of this player (with a direction)
		return in.wantsDash();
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
