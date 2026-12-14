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

#pragma once

#include "InputSource.h"
#include "Global.h"

class InputDevice;
class DuelMatch;

class LocalInputSource : public InputSource
{
	public:
		/// with a side and a match the source also sends the dash (local 1 vs 1,
		/// when MatchSettings::dash(side) is on); without, it never does (online)
		explicit LocalInputSource(std::unique_ptr<InputDevice> device, PlayerSide side = NO_PLAYER,
		                          const DuelMatch* match = nullptr);
		~LocalInputSource() override;

		PlayerInputAbs getNextInput() override;

		/// the dash key or button of the device was held in the last input (team games
		/// read it here, the input itself only carries the dash in local 1 vs 1)
		bool dashPressed() const { return mDashPressed; }
		/// the same for the down key or button
		bool downPressed() const { return mDownPressed; }
		/// the power key of the blob character (any device; touch: a second finger on the jump side)
		bool powerPressed() const { return mPowerPressed; }

	private:
		bool dashWanted(const PlayerInputAbs& in);

		std::unique_ptr<InputDevice> mInputDevice;
		PlayerSide mSide;
		const DuelMatch* mMatch;
		bool mDashPressed = false;
		bool mDownPressed = false;
		bool mPowerPressed = false;
		int mPrevTarget = -1;              // touch / mouse: target of the last frame
};

