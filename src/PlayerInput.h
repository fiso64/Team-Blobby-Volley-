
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

#include <string>
#include <iosfwd>
#include "BlobbyDebug.h"
#include "Global.h"

class DuelMatch;

namespace RakNet
{
	class BitStream;
}

/*! \struct PlayerInput
	\brief struct for easy exchange of a single player input frame
*/
struct PlayerInput
{
	// constructors
	PlayerInput() : left(false), right(false), up(false), dash(false), down(false), power(false)
	{
	}

	PlayerInput(bool l, bool r, bool u, bool d = false, bool dn = false, bool p = false) : left(l), right(r), up(u), dash(d), down(dn), power(p)
	{
	}

	// set or get complete input as bits in a byte

	void setAll( unsigned char all );
	unsigned char getAll() const;

	bool operator==(const PlayerInput& other) const;

	// data
	bool left;
	bool right;
	bool up;
	/// dash (nightly local 1 vs 1 only): not in getAll(), so replays and the
	/// classic network never see it
	bool dash;
	/// down (for a dash in all directions; local games only, like dash)
	bool down;
	/// the power key of the blob character (team/Power.h; local games only, like dash)
	bool power;
};


class PlayerInputAbs
{
	public:
		PlayerInputAbs();
		explicit PlayerInputAbs(RakNet::BitStream& stream);
		PlayerInputAbs(bool l, bool r, bool j);


		// set input
		void setLeft( bool v );
		void setRight( bool v );
		void setJump( bool v);
		void setDash( bool v );
		void setDown( bool v );
		void setPower( bool v );

		void setTarget( short target, PlayerSide player );

		// read back (team games convert the input themselves)
		bool isRelative() const { return mFlags & 8; }
		bool wantsLeft() const { return mFlags & 1; }
		bool wantsRight() const { return mFlags & 2; }
		bool wantsJump() const { return mFlags & 4; }
		bool wantsDash() const { return mFlags & 16; }
		bool wantsDown() const { return mFlags & 32; }
		bool wantsPower() const { return mFlags & 64; }
		short getTarget() const { return mTarget; }
		/// the target on the court (mTarget is a screen position, the screen shows the whole court)
		float courtTarget() const;

		void swapSides();

		// we need some way of getting information about the game, for which we use the match
		// currently.
		PlayerInput toPlayerInput( const DuelMatch* match ) const;

		// send via network
		void writeTo(RakNet::BitStream& stream) const;


	private:
		enum Flags
		{
			F_LEFT = 1,
			F_RIGHT = 2,
			F_JUMP = 4,
			F_RELATIVE = 8,
			F_DASH = 16,
			F_DOWN = 32,
			F_POWER = 64
		};
		unsigned char mFlags;
		short mTarget;
};

// This operator converts a PlayerInput structure in a packed string
// suitable for saving

std::ostream& operator<< (std::ostream& out, const PlayerInput& input);
