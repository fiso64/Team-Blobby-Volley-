/*=============================================================================
Blobby Volley 2 - blob characters with a special power (nightly), shared by the
team engine (team::Match) and the classic engine (PhysicWorld), so a power works
the same in local games, team games and online.

  NORMAL    no power; dashes if the room or the settings allow it
  SPRINGER  jumps higher and can jump once more in the air (the power key);
            recharged on landing. Runs a bit slower.
  KOLOSS    a quarter bigger: blocks and reaches more. Runs and jumps less.
  BLITZ     press the power key just before a hit: the ball leaves much
            faster. Once per rally: a press arms it for SMASH_WINDOW frames, the
            hit uses it, a press without a hit wastes it. Recharged for each serve.

The power key is a key of its own (input options), apart from jump and dash;
every character may dash when the rules let its side dash.
Everything here is deterministic and part of the simulated state (PowerState),
so the rollback netcode predicts and corrects it like the rest of the match.
=============================================================================*/
#pragma once

#include <cstdint>

#include "Vector.h"
#include "GameConstants.h"

namespace team
{

enum Power : uint8_t { POWER_NONE = 0, POWER_SPRINGER = 1, POWER_KOLOSS = 2, POWER_BLITZ = 3, POWER_COUNT = 4 };

inline int clampPower(int p) { return p >= 0 && p < POWER_COUNT ? p : POWER_NONE; }

inline const char* powerName(int p)
{
	switch (clampPower(p))
	{
		case POWER_SPRINGER: return "SPRINGER";
		case POWER_KOLOSS: return "KOLOSS";
		case POWER_BLITZ: return "BLITZ";
		default: return "NORMAL";
	}
}

/// the selection screen: two lines about the power (at most 28 characters each) ...
inline const char* powerInfo(int p, int line)
{
	static const char* text[POWER_COUNT][2] = {
		{"THE CLASSIC BLOB", "NO SPECIAL POWER"},
		{"JUMPS 15 % HIGHER", "POWER KEY: JUMP IN THE AIR"},
		{"A QUARTER BIGGER", "BLOCKS AND REACHES MORE"},
		{"POWER KEY JUST BEFORE A HIT", "THE BALL FLIES MUCH FASTER"},
	};
	return text[clampPower(p)][line ? 1 : 0];
}
/// ... and its price
inline const char* powerCost(int p)
{
	switch (clampPower(p))
	{
		case POWER_SPRINGER: return "RUNS SLOWER";
		case POWER_KOLOSS: return "RUNS SLOWER, JUMPS LESS";
		case POWER_BLITZ: return "ONE SMASH PER RALLY";
		default: return "";
	}
}

// running speed (times BLOBBY_SPEED) and jump start speed (times BLOBBY_JUMP_ACCELERATION:
// 1.072 = 15 % higher, 0.97 = 6 % lower). Only in a rally: while the ball waits for the serve
// every blob moves like a normal one (the CPU scripts line up for the serve in normal steps)
inline float powerSpeed(int p, bool rally = true) { return !rally ? 1.f : p == POWER_SPRINGER ? 0.9f : p == POWER_KOLOSS ? 0.85f : 1.f; }
inline float powerJump(int p, bool rally = true) { return !rally ? 1.f : p == POWER_SPRINGER ? 1.072f : p == POWER_KOLOSS ? 0.97f : 1.f; }
// body size (collision spheres and picture)
inline float powerSize(int p) { return p == POWER_KOLOSS ? 1.25f : 1.f; }

const float AIR_JUMP = 0.7f;        // the air jump starts at this share of a jump's speed
const float SMASH_BOOST = 1.35f;    // ball speed of a smash (times the normal hit)
const int SMASH_WINDOW = 16;        // frames a press of the power key stays armed

/// the feet stay on the ground: a bigger blob's middle is higher by this
inline float powerLift(int p) { return (BLOBBY_HEIGHT / 2) * (powerSize(p) - 1); }
inline Vector2 lowerSphere(const Vector2& pos, int p)
{
	return Vector2(pos.x, pos.y - powerLift(p) + BLOBBY_LOWER_SPHERE * powerSize(p));
}
inline Vector2 upperSphere(const Vector2& pos, int p)
{
	return Vector2(pos.x, pos.y - powerLift(p) - BLOBBY_UPPER_SPHERE * powerSize(p));
}
inline float lowerRadius(int p) { return BLOBBY_LOWER_RADIUS * powerSize(p); }
inline float upperRadius(int p) { return BLOBBY_UPPER_RADIUS * powerSize(p); }

/// effects the renderer shows (also on other players' screens: they are part of the state)
enum PowerFx : uint8_t { FX_NONE = 0, FX_AIRJUMP = 1, FX_SMASH = 2, FX_ARM = 3, FX_FIZZLE = 4, FX_LAND = 5 };

struct PowerState
{
	bool upHeld = false;     // jump key in the last frame
	bool keyHeld = false;    // power key in the last frame
	bool airJump = true;     // SPRINGER: the air jump is left
	bool charged = true;     // BLITZ: the smash of this rally is left
	bool inAir = false;      // KOLOSS: in the air in the last frame (its landing shakes the court)
	uint8_t armed = 0;       // BLITZ: frames the smash stays armed
	uint8_t fx = FX_NONE;    // the last effect ...
	uint8_t fxAge = 255;     // ... and frames since it, up to 255

	/// three bytes for the network
	void pack(uint8_t out[3]) const
	{
		out[0] = (uint8_t)((upHeld ? 1 : 0) | (keyHeld ? 2 : 0) | (airJump ? 4 : 0) | (charged ? 8 : 0) | ((fx & 7) << 4) | (inAir ? 128 : 0));
		out[1] = armed;
		out[2] = fxAge;
	}
	void unpack(const uint8_t in[3])
	{
		upHeld = in[0] & 1;
		keyHeld = in[0] & 2;
		airJump = in[0] & 4;
		charged = in[0] & 8;
		fx = (in[0] >> 4) & 7;
		inAir = in[0] & 128;
		armed = in[1];
		fxAge = in[2];
	}
	void effect(PowerFx f) { fx = f; fxAge = 0; }
};

/// one frame, before the blob moves: the air jump (sets vel.y) and arming the smash.
/// rally: the ball is in play (not hanging for the serve).
inline void powerStep(PowerState& s, int p, bool up, bool key, bool onGround, bool rally, Vector2& vel)
{
	if (s.fxAge < 255)
		s.fxAge++;
	if (p == POWER_SPRINGER)
	{
		if (onGround)
			s.airJump = true;
		else if (key && !s.keyHeld && s.airJump)
		{
			vel.y = BLOBBY_JUMP_ACCELERATION * powerJump(p) * AIR_JUMP;
			s.airJump = false;
			s.effect(FX_AIRJUMP);
		}
	}
	else if (p == POWER_KOLOSS)
	{
		if (onGround && s.inAir)
			s.effect(FX_LAND);
		s.inAir = !onGround;
	}
	else if (p == POWER_BLITZ)
	{
		if (!rally)
		{
			s.charged = true;
			s.armed = 0;
		}
		else
		{
			if (s.armed > 0 && --s.armed == 0)
			{
				s.charged = false;   // pressed, but no hit in time: wasted
				s.effect(FX_FIZZLE);
			}
			if (key && !s.keyHeld && s.charged && s.armed == 0)
			{
				s.armed = SMASH_WINDOW;
				s.effect(FX_ARM);
			}
		}
	}
	s.upHeld = up;
	s.keyHeld = key;
}

/// a hit: the factor for the ball speed (SMASH_BOOST if an armed smash is used now)
inline float powerHit(PowerState& s, int p, bool rally)
{
	if (p != POWER_BLITZ || !rally || s.armed == 0)
		return 1.f;
	s.armed = 0;
	s.charged = false;
	s.effect(FX_SMASH);
	return SMASH_BOOST;
}

/// for the renderer: 0 no glow, 1 charged, 2 armed
inline int powerGlow(const PowerState& s, int p)
{
	if (p != POWER_BLITZ) return 0;
	return s.armed > 0 ? 2 : s.charged ? 1 : 0;
}

/// CPU players: whether a bot presses its power key now. me: blob position and
/// velocity, ball: position and velocity, ballHere: the ball is on the bot's side,
/// towardsNet: 1 for the left side, -1 for the right.
inline bool powerBot(const PowerState& s, int p, const Vector2& me, const Vector2& meVel, bool onGround,
	const Vector2& ball, const Vector2& ballVel, bool ballHere, bool rally, int towardsNet)
{
	if (!rally || !ballHere)
		return false;
	if (p == POWER_SPRINGER && !onGround && s.airJump && meVel.y > -3)
	{
		// near the top of a jump, the ball above and out of reach: jump again
		const Vector2 top = upperSphere(me, p);
		const Vector2 next = ball + ballVel * 6.f;
		const float dx = next.x - me.x;
		if (next.y < top.y - 15 && next.y > top.y - 200 && dx * dx < 80 * 80)
			return !s.keyHeld;
	}
	else if (p == POWER_BLITZ && s.charged && s.armed == 0)
	{
		// the ball a few frames from the head: arm the smash
		const Vector2 head = upperSphere(me, p);
		const Vector2 next = ball + ballVel * 5.f;
		const float r = upperRadius(p) + BALL_RADIUS + 12;
		// only a hit that sends the ball towards the net: the ball meets the head on its net side
		if ((next - head).lengthSQ() < r * r && next.y < head.y + 10 && (next.x - head.x) * towardsNet > 4)
			return !s.keyHeld;
	}
	return false;
}

}
