/*=============================================================================
Blobby Volley 2 - the dash, shared by the team engine (team::Match) and the
classic engine (PhysicWorld), so a dash is the same in both.

A press of the dash key starts a short fast move in the last direction pressed
(before any: towards the net). SIDEWAYS dashes left or right only; ALL WAYS also
up (jump), down and diagonally. A held key dashes once. The next dash may start
after a cooldown counted from the start of the last one, or (ONCE PER BALL) once
while the ball is on the blob's side, again after it has been over the net.
=============================================================================*/
#pragma once

#include <algorithm>
#include <cstdint>

#include "Vector.h"

namespace team
{

const int DASH_FRAMES = 10;
const float DASH_SPEED = 4.5f * 2.6f;   // sideways: 2.6 times BLOBBY_SPEED
// up (ALL WAYS): faster than a jump starts (15.1), so an up dash is a burst of its own
const float DASH_SPEED_Y = 20.f;
// down: a falling blob already reaches 15 to 20 near the ground, so a slam needs much more
const float DASH_SPEED_DOWN = 35.f;
// an up dash leaves the blob rising at this speed (not DASH_SPEED_Y, which would throw it far off
// the screen): jump + up dash then peaks about 150 px above a jump
const float DASH_UP_EXIT = 13.5f;

/// which way the blobs of a side may dash (room flag / config.xml)
enum DashMode : uint8_t { DASH_OFF = 0, DASH_SIDEWAYS = 1, DASH_ALL = 2 };
/// the cooldown before the next dash (room flag / config.xml): one second, a third of one,
/// or one dash each time the ball comes to the blob's side (only while it is there)
enum DashDelay : uint8_t { DELAY_NORMAL = 0, DELAY_SHORT = 1, DELAY_BALL = 2 };

/// frames from the start of one dash to the earliest start of the next
inline int dashDelayFrames(int delay)
{
	return delay == DELAY_BALL ? DASH_FRAMES : delay == DELAY_SHORT ? 25 : 75;
}

// a hit during a dash, or up to DASH_HIT_GRACE frames after it, sends the ball halfway
// towards the dash direction (dashHitDirection) and, if the room or config.xml asks for it,
// DASH_HIT_BOOST times as fast; the serve too
const float DASH_HIT_BOOST = 1.25f;
const int DASH_HIT_GRACE = 6;

struct Dash
{
	int frames = 0;            // frames of the running dash left
	int age = 255;             // frames since the last dash started, up to 255
	int dx = 0, dy = 0;        // direction of the running dash (-1, 0, 1; dy 1 = down)
	int lastX = 0, lastY = 0;  // the last direction pressed (0, 0: none yet)
	bool armed = true;         // the key was up since the last dash: a held key dashes once
	bool charged = true;       // DELAY_BALL: no dash yet since the ball came to this side
	bool ballWasHere = false;  // the ball was on this blob's side in the last frame

	bool running() const { return frames > 0; }

	/// the mirrored state (bots see their side as the left one)
	void swapSides() { dx = -dx; lastX = -lastX; }

	/// four bytes for the network
	void pack(uint8_t out[4]) const
	{
		out[3] = (uint8_t)((charged ? 1 : 0) | (ballWasHere ? 2 : 0));
		out[0] = (uint8_t)((frames & 0x7f) | (armed ? 0x80 : 0));
		out[1] = (uint8_t)(age < 255 ? age : 255);
		out[2] = (uint8_t)((dx + 1) | ((dy + 1) << 2) | ((lastX + 1) << 4) | ((lastY + 1) << 6));
	}
	void unpack(const uint8_t in[4])
	{
		charged = in[3] & 1;
		ballWasHere = in[3] & 2;
		frames = in[0] & 0x7f;
		armed = in[0] & 0x80;
		age = in[1];
		dx = (in[2] & 3) - 1;
		dy = ((in[2] >> 2) & 3) - 1;
		lastX = ((in[2] >> 4) & 3) - 1;
		lastY = ((in[2] >> 6) & 3) - 1;
	}
};

/// a springer's air jump: a running dash ends (the air jump's speed counts, not the dash's), and the next may start at
/// once: the cooldown is over and, once per ball, this ball's dash is back (with the short cooldown it is back soon
/// anyway: the reset matters with the long one and once per ball)
inline void dashRecharge(Dash& d)
{
	d.frames = 0;
	d.age = 255;
	d.charged = true;
}

/// one frame: remember the direction pressed and start a dash if the key asks for one
/// and the cooldown is over. towardsNet: 1 for the left side, -1 for the right; ballHere:
/// the ball is on the blob's side. Returns true when a dash starts.
inline bool dashStep(Dash& d, bool left, bool right, bool up, bool down, bool key, int mode, int delay, int towardsNet,
	bool ballHere)
{
	if (d.age < 255)
		d.age++;
	// ONCE PER BALL: the ball coming over recharges the dash
	if (ballHere && !d.ballWasHere)
		d.charged = true;
	d.ballWasHere = ballHere;
	const int x = (right ? 1 : 0) - (left ? 1 : 0);
	const int y = mode == DASH_ALL ? (down ? 1 : 0) - (up ? 1 : 0) : 0;
	if (x != 0 || y != 0)
	{
		d.lastX = x;
		d.lastY = y;
	}
	if (!key)
		d.armed = true;
	if (mode == DASH_OFF || !key || !d.armed || d.running() || d.age < dashDelayFrames(delay))
		return false;
	if (delay == DELAY_BALL && !(ballHere && d.charged))
		return false;
	d.dx = d.lastX;
	d.dy = mode == DASH_ALL ? d.lastY : 0;
	if (d.dx == 0 && d.dy == 0)
		d.dx = towardsNet;
	d.frames = DASH_FRAMES;
	d.age = 0;
	d.armed = false;
	d.charged = false;
	return true;
}

/// one frame of the running dash (it counts the dash down): returns the blob's movement and
/// sets its velocity (the blob moves without gravity while dashing). speedX scales with the
/// court length; up goes at DASH_SPEED_Y, down at DASH_SPEED_DOWN; a diagonal is as fast as a straight dash.
/// A sideways dash ends at rest in height, an up dash rising at DASH_UP_EXIT, a down dash at full speed
inline Vector2 dashMove(Dash& d, Vector2& vel, float speedX)
{
	d.frames--;
	const float f = d.dx != 0 && d.dy != 0 ? 0.70710678f : 1.f;
	const Vector2 move(d.dx * speedX * f, d.dy * (d.dy > 0 ? DASH_SPEED_DOWN : DASH_SPEED_Y) * f);
	vel = move;
	if (d.frames == 0 && d.dy < 0)
		vel.y = -DASH_UP_EXIT * f;
	return move;
}

/// a hit now gets the dash boost
inline bool dashHit(const Dash& d)
{
	return d.running() || d.age < DASH_FRAMES + DASH_HIT_GRACE;
}

/// the direction of a hit (dir: unit vector from the contact point to the ball): during or
/// just after a dash, halfway between it and the dash direction, so a dash pushes the ball
/// its way
inline Vector2 dashHitDirection(const Dash& d, Vector2 dir)
{
	if (!dashHit(d) || (d.dx == 0 && d.dy == 0))
		return dir;
	Vector2 sum = dir + Vector2((float)d.dx, (float)d.dy).normalise();
	if (sum.length() < 0.1f)   // straight against the dash: keep the hit's own direction
		return dir;
	return sum.normalise();
}

/// the sideways speed of a dash on a court this wide (as the engines move it)
inline float dashSpeedX(float width) { return DASH_SPEED * std::max(0.75f, width / 800.f); }

}
