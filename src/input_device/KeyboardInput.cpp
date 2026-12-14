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
#include "InputDevice.h"

/* other includes */
#include "InputManager.h"

#include <cstdio>
#include <cstdlib>
#include <SDL.h>

// ********************************************************************************************************
// 		Interface Definition
// ********************************************************************************************************

/*! \class KeyboardInputDevice
	\brief Ingame keyboard input
*/
class KeyboardInputDevice : public InputDevice
{
	private:
		SDL_Keycode mLeftKey;
		SDL_Keycode mRightKey;
		SDL_Keycode mJumpKey;
		SDL_Keycode mDashKey;
		SDL_Keycode mDownKey;
		SDL_Keycode mPowerKey;
		bool mDashWasDown = false;   // for the BLOBBY_DEBUG_DASH log
		SDL_Keymod mModsWere = KMOD_NONE;
	public:
		~KeyboardInputDevice() override = default;
		KeyboardInputDevice(InputManager* inputMgr, SDL_Keycode leftKey, SDL_Keycode rightKey, SDL_Keycode jumpKey, SDL_Keycode dashKey, SDL_Keycode downKey, SDL_Keycode powerKey);
		PlayerInputAbs transferInput() override;
};

// ********************************************************************************************************
// 		Class Implementation
// ********************************************************************************************************

// -------------------------------------------------------------------------------------------------
//		Creator Function
// -------------------------------------------------------------------------------------------------

std::unique_ptr<InputDevice> createKeyboardInput(InputManager* inputMgr, SDL_Keycode left, SDL_Keycode right, SDL_Keycode jump, SDL_Keycode dash, SDL_Keycode down, SDL_Keycode power)
{
	return std::unique_ptr<InputDevice>{new KeyboardInputDevice(inputMgr, left, right, jump, dash, down, power)};
}

// -------------------------------------------------------------------------------------------------
// 		Keyboard Input Device
// -------------------------------------------------------------------------------------------------

KeyboardInputDevice::KeyboardInputDevice(InputManager* inputMgr, SDL_Keycode leftKey, SDL_Keycode rightKey, SDL_Keycode jumpKey, SDL_Keycode dashKey, SDL_Keycode downKey, SDL_Keycode powerKey)
	: InputDevice(inputMgr), mLeftKey(leftKey), mRightKey(rightKey), mJumpKey(jumpKey), mDashKey(dashKey),
	  // the same key for down and dash (older settings: dash on Down or S): only the dash
	  mDownKey(downKey == dashKey ? SDLK_UNKNOWN : downKey), mPowerKey(powerKey)
{
	if (std::getenv("BLOBBY_DEBUG_DASH"))
		std::fprintf(stderr, "dash: keyboard device, dash key %s = keycode %d = scancode %d (%s), video driver %s, text input %s\n",
		             SDL_GetKeyName(dashKey), (int)dashKey, (int)SDL_GetScancodeFromKey(dashKey),
		             SDL_GetScancodeName(SDL_GetScancodeFromKey(dashKey)), SDL_GetCurrentVideoDriver(),
		             SDL_IsTextInputActive() ? "on" : "off");
}

PlayerInputAbs KeyboardInputDevice::transferInput()
{
	PlayerInputAbs in{mInputManager->isKeyPressed(mLeftKey),
		    mInputManager->isKeyPressed(mRightKey),
		    mInputManager->isKeyPressed(mJumpKey)};
	in.setDash(mDashKey != SDLK_UNKNOWN && mInputManager->isKeyPressed(mDashKey));
	in.setDown(mDownKey != SDLK_UNKNOWN && mInputManager->isKeyPressed(mDownKey));
	in.setPower(mPowerKey != SDLK_UNKNOWN && mInputManager->isKeyPressed(mPowerKey));
	// BLOBBY_DEBUG_DASH=1: log the dash key going down and up, with the direction keys
	static const bool debugDash = std::getenv("BLOBBY_DEBUG_DASH") != nullptr;
	if (debugDash && SDL_GetModState() != mModsWere)
	{
		// the modifier keys as SDL reports them, independent of the keyboard state array
		mModsWere = SDL_GetModState();
		std::fprintf(stderr, "dash: modifiers now 0x%x (left shift %d, right shift %d)\n", (unsigned)mModsWere,
		             (mModsWere & KMOD_LSHIFT) ? 1 : 0, (mModsWere & KMOD_RSHIFT) ? 1 : 0);
	}
	if (debugDash && in.wantsDash() != mDashWasDown)
	{
		mDashWasDown = in.wantsDash();
		std::fprintf(stderr, "dash: key %s %s, left %d right %d (ticks %u)\n", SDL_GetKeyName(mDashKey),
		             mDashWasDown ? "down" : "up", (int)in.wantsLeft(), (int)in.wantsRight(), SDL_GetTicks());
	}
	return in;
}


