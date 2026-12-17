/*=============================================================================
Blobby Volley 2 - the dash planner of the CPU players, shared by the team bots
(team::Bot) and the Lua scripts of the classic engine (ScriptedInputSource).

No preset moves: each frame the planner tries every dash the blob may start now
(left, right, and with ALL WAYS up, down and the diagonals) and not dashing,
simulates the blob and the ball a short way ahead with the engines' own rules
(team/Dash.h, the blob's spheres, the hit), and scores what happens: a ball
reached in time, or a hit and where it then comes down (over the net, fast and
away from the opponent: good; in the own court with no touch left: bad). It
dashes when the best try clearly beats not dashing. Where the bot runs and
when it jumps stay the bot's own play: the planner only adds the dash, and sees
the ball as the bot does, its level's errors included. A blitz with its smash
ready also tries each dash with the smash pressed at once (the hit then at its
speed, against what spending it costs), so the two come together when that pays.
=============================================================================*/
#pragma once

#include <algorithm>
#include <cmath>

#include "Dash.h"
#include "Power.h"

namespace team
{

/// std::clamp (C++17) for the C++14 build
template <class T> inline T botClamp(T x, T lo, T hi) { return x < lo ? lo : x > hi ? hi : x; }

namespace botdash
{
	/// one frame of the ball (as Bot::landing and the engines: gravity, walls, net)
	inline void ballStep(Vector2& p, Vector2& v, float width, float net)
	{
		p += Vector2(0, 0.5f * BALL_GRAVITATION) + v;
		v.y += BALL_GRAVITATION;
		if (p.x - BALL_RADIUS < 0 && v.x < 0) { v.x = -v.x; p.x = BALL_RADIUS; }
		if (p.x + BALL_RADIUS > width && v.x > 0) { v.x = -v.x; p.x = width - BALL_RADIUS; }
		if (p.y > NET_SPHERE_POSITION && std::fabs(p.x - net) < BALL_RADIUS + NET_RADIUS)
		{
			v.x = -v.x;
			p.x = net + (p.x > net ? 1 : -1) * (BALL_RADIUS + NET_RADIUS);
		}
		else
		{
			// off the net's round top, damped (as PhysicWorld and team::Match)
			const Vector2 top(net, NET_SPHERE_POSITION);
			if ((p - top).length() < NET_RADIUS + BALL_RADIUS)
			{
				const Vector2 normal = Vector2(p, top).normalise();
				const float perp = normal.dotProduct(v);
				const float speed = std::sqrt(perp * perp * 0.7f + (v.lengthSQ() - perp * perp) * 0.9f);
				v = v.reflect(normal).normalise().scale(speed);
				p = top - normal * (NET_RADIUS + BALL_RADIUS);
			}
		}
	}
}

/// for the CPU players: where the ball, flying freely from p with speed v, comes down to height y on a court this
/// wide (off the walls and the net), and in how many frames (steps)
inline float ballLanding(Vector2 p, Vector2 v, float width, float y, int& steps)
{
	for (steps = 0; steps < 300; ++steps)
	{
		botdash::ballStep(p, v, width, width / 2);
		if (v.y > 0 && p.y >= y)
			return p.x;
	}
	return p.x;
}

/// the ball's height where a bot plans to meet it (ballLanding)
const float BOT_HIT_Y = 330;
/// and where a jump meets it, about
const float BOT_JUMP_HIT_Y = 220;

/// a dash hit on purpose: how likely a ball (each visit of it) may get one, by level (botlevel: beginner, easy,
/// medium, hard, expert); the weaker ones (almost) never
const float BOT_DASH_ATTACK[5] = {0.f, 0.f, 0.05f, 0.4f, 0.85f};

/// what the planner knows, as the bot sees it
struct DashView
{
	Vector2 me, meVel;       // the bot's blob
	Vector2 ball, ballVel;
	float oppX = 0;          // the nearest opponent's x
	Vector2 opp, oppVel;     // and where it is (a block at the net) and how it moves
	int oppPower = 0;
	bool oppDash = false;    // the opponents may dash
	float width = 800, net = 400;
	int dir = 1;             // towards the net: 1 if the bot's side is the left one
	int power = 0;           // its character (Power.h)
	int runDir = 0;          // the way it runs now (-1, 0, 1), as the bot itself decided
	bool jump = false;       // it holds jump
	int touches = 0;         // its side's touches of this ball so far
	int maxTouches = 3;      // 0: no limit
	int mode = DASH_OFF, delay = DELAY_SHORT;
	bool boost = false;      // dash hits are faster
	Dash dash;               // its dash state
	int level = 4;           // botlevel: 0 beginner ... 4 expert
	bool attacks = true;     // this ball may get a dash hit (rolled once per visit of the ball, BOT_DASH_ATTACK)
	int armed = 0;           // BLITZ: frames its smash stays armed (Power.h)
	bool smashReady = false; // BLITZ: a press of the power key now would arm the smash ...
	float smashBoost = SMASH_BOOST;   // ... that fast (its orbs)
	bool setUp = false;      // a set (a hit kept on this side) is worth the dash hit it sets up (botDash: expert)
};

/// the dash the planner chose (dash false: none)
struct DashChoice
{
	bool dash = false;
	int dx = 0, dy = 0;      // dy 1: down
	bool smash = false;      // BLITZ: press the power key with it
	float gain = 0;          // how much better than not dashing
};

// how much better than not dashing a dash must look, by level (beginner never dashes)
const float BOT_DASH_MARGIN[5] = {1e9f, 1.1f, 0.7f, 0.45f, 0.3f};
// what the bot's own play is worth when it reaches the ball: the planner trusts it (it cannot foresee a script's
// aim), so a dash hit must be clearly better than a good ordinary hit (BOT_DASH_MARGIN on top)
const float BOT_OWN_PLAY = 1.2f;
// up and down dashes leave the blob where its own play does not expect it (high up, or down early): they must
// look this much better again
const float BOT_VERTICAL_MARGIN = 0.4f;
// a set (expert, DashView::setUp) counts only for a follow-up dash hit worth this much (BOT_HIT_BEST at most)
const float BOT_SET_UP_MIN = 1.95f;
// what spending blitz's smash costs the planner (it is gone for a while)
const float BOT_SMASH_COST = 0.25f;
// what a hit the opponent cannot reach is worth (hitValue)
const float BOT_HIT_BEST = 2.2f;
// frames an opponent needs to see where a ball goes before it runs for it
const int BOT_OPP_REACT = 12;

/// a flat attack (what blitz's smash is for): a hit towards the opponents, at most about 35 degrees up
inline bool botFlat(const Vector2& out, int dir)
{
	const float len = out.length();
	return len > 0 && out.y >= -0.57f * len && out.x * dir >= 0.6f * len;
}

/// may a dash start this frame (as dashStep would let it)?
inline bool botCanDash(const DashView& v)
{
	const Dash& d = v.dash;
	if (v.mode == DASH_OFF || d.running() || !d.armed || d.age + 1 < dashDelayFrames(v.delay))
		return false;
	const bool here = (v.ball.x - v.net) * v.dir < 0;
	return v.delay != DELAY_BALL || (here && (d.charged || !d.ballWasHere));
}

namespace botdash
{
	const float BALL_GROUND = GROUND_PLANE_HEIGHT_MAX - BALL_RADIUS;

	inline float simulate(const DashView& v, bool dash, int dx, int dy, float landX, bool smash = false,
		Vector2* hit = nullptr, int* hitFrame = nullptr, int after = 2);

	/// one touch further: a set from p with speed vel, the blob at me (speed mv, dash d) just after it. As the ball
	/// flies on, the bot goes under it (its own play); is there a moment its next dash would make a strong hit of it
	/// (an up dash under a ball popped up at the net, then down on it...)? The best of those, a little less sure.
	/// A set that sets nothing up is just a pass (0.1)
	inline float setUpValue(const DashView& v, Vector2 p, Vector2 vel, Vector2 me, Vector2 mv, Dash d)
	{
		const float run = BLOBBY_SPEED * powerSpeed(v.power);
		float best = 0.1f;
		int f = 0;
		for (int k = 6; k <= 48; k += 6)
		{
			for (; f < k; ++f)
			{
				ballStep(p, vel, v.width, v.net);
				me.x += botClamp(p.x - me.x, -run, run);
				me += Vector2(0, 0.5f * GRAVITATION + mv.y);
				mv.y += GRAVITATION;
				if (me.y > GROUND_PLANE_HEIGHT) { me.y = GROUND_PLANE_HEIGHT; mv.y = 0; }
				if (d.age < 255) d.age++;
			}
			if (p.y >= BALL_GROUND || (p.x - v.net) * v.dir > 0)
				break;
			DashView w = v;
			w.me = me; w.meVel = mv; w.ball = p; w.ballVel = vel;
			w.touches = v.touches + 1;
			w.runDir = p.x > me.x + 3 ? 1 : p.x < me.x - 3 ? -1 : 0;
			w.jump = false;
			w.setUp = false;
			w.smashReady = false;
			w.dash = d;
			w.dash.frames = 0;
			w.dash.armed = true;
			w.dash.charged = true;
			if (!botCanDash(w))
				continue;
			int steps = 0;
			const float landX = ballLanding(p, vel, v.width, BOT_HIT_Y, steps);
			for (int dy = -1; dy <= 1; ++dy)
				for (int dx = -1; dx <= 1; ++dx)
					if ((dx != 0 || dy != 0) && (dy == 0 || v.mode == DASH_ALL))
						best = std::max(best, 0.95f * simulate(w, true, dx, dy, landX));
		}
		// the follow-up is planned from where the setting dash leaves the blob, so a vertical one pays no extra
		// margin for that (botDash)
		// and only a follow-up that is close to out of the opponent's reach makes the set worth it (a set gives the
		// script one more thing to get right)
		return best >= BOT_SET_UP_MIN ? best + BOT_VERTICAL_MARGIN : 0.1f;
	}

	/// how good a ball hit from p with speed vel is for the side whose net direction is v.dir; me, mv, d (if
	/// given): the blob just after the hit, for a set (DashView::setUp)
	inline float hitValue(const DashView& v, Vector2 p, Vector2 vel, const Vector2* me = nullptr,
		const Vector2* mv = nullptr, const Dash* d = nullptr)
	{
		if (v.maxTouches > 0 && v.touches >= v.maxTouches)
			return -1.f;   // no touch left: any hit is a fault
		const Vector2 p0 = p, vel0 = vel;
		// the opponent as it moves now (up or falling in a jump, still sideways): a ball into its block comes back
		Vector2 o = v.opp, ov = v.oppVel;
		bool blocked = false;
		int f = 0;
		for (; f < 300 && p.y < BALL_GROUND; ++f)
		{
			ballStep(p, vel, v.width, v.net);
			if (blocked || f > 30)
				continue;
			if (o.y < GROUND_PLANE_HEIGHT)
			{
				o += Vector2(0, 0.5f * GRAVITATION) + Vector2(0, ov.y);
				ov.y += GRAVITATION;
				if (o.y > GROUND_PLANE_HEIGHT) o.y = GROUND_PLANE_HEIGHT;
			}
			for (const Vector2 c : {lowerSphere(o, v.oppPower), upperSphere(o, v.oppPower)})
				if (!blocked && (p - c).length() < BALL_RADIUS + (c.y > o.y ? lowerRadius(v.oppPower) : upperRadius(v.oppPower)))
				{
					// met by the opponent before it is past the net: a block (later it is just its play)
					if (std::fabs(p.x - v.net) > 90)
						return 1.f;   // over and taken: an ordinary ball
					vel = (p - c).normalise().scale(BALL_COLLISION_VELOCITY);
					blocked = true;
				}
		}
		if (blocked && (p.x - v.net) * v.dir < 0)
			return -0.8f;   // blocked back down on this side
		const bool over = (p.x - v.net) * v.dir > 0;
		if (!over)   // stays on the own side: a pass (or a set) if a touch is left, else a fault
		{
			if (v.maxTouches > 0 && v.touches + 1 >= v.maxTouches)
				return -1.f;
			return v.setUp && me && vel0.y < 0 ? setUpValue(v, p0, vel0, *me, *mv, *d) : 0.1f;
		}
		// over: how far the opponent is from getting under it in time (running, and a dash if it may), from an easy
		// ball (0.9, less than the bot's own play) to one it cannot reach (2.2)
		// (it starts BOT_OPP_REACT frames late: a fast ball leaves it less time)
		const float reach = BLOBBY_SPEED * std::max(0, f - BOT_OPP_REACT) + (v.oppDash ? dashSpeedX(v.width) * DASH_FRAMES * 0.6f : 0.f);
		const float miss = std::fabs(p.x - v.oppX) - 45 - reach;
		return 0.9f + (BOT_HIT_BEST - 0.9f) * botClamp((miss + 60.f) / 120.f, 0.f, 1.f);
	}

	/// the blob and the ball from now on, with a dash (dx, dy) starting now or none (dash false): the value of
	/// what comes of it
	/// smash: the power key is pressed now (BLITZ: armed for SMASH_WINDOW frames)
	/// hit (if not null): the ball's speed right after the hit, hitFrame: in how many frames it comes (-1: none)
	/// after: once the dash is over (without one: from now), the bot runs this way (-1, 0, 1), or (2) its own way
	/// towards where the ball comes down; it may change its mind, so a hit is judged by the worst of them
	inline float simulate(const DashView& v, bool dash, int dx, int dy, float landX, bool smash,
		Vector2* hit, int* hitFrame, int after)
	{
		if (hitFrame) *hitFrame = -1;
		const int armed = smash ? SMASH_WINDOW : v.armed;
		Dash d = v.dash;
		if (dash)
		{
			d.dx = dx; d.dy = dy; d.frames = DASH_FRAMES; d.age = 0;
		}
		Vector2 me = v.me, mv = v.meVel, b = v.ball, bv = v.ballVel;
		const float dsx = dashSpeedX(v.width);
		const float run = BLOBBY_SPEED * powerSpeed(v.power);
		const float lo = v.dir > 0 ? lowerRadius(v.power) : v.net + NET_RADIUS + lowerRadius(v.power);
		const float hi = v.dir > 0 ? v.net - NET_RADIUS - lowerRadius(v.power) : v.width - lowerRadius(v.power);
		// one frame of the blob: its dash, or the bot's own run (on the way it chose, as far as where the ball comes
		// down) and jump
		auto blobStep = [&](int f)
		{
			if (d.age < 255 && !(dash && f == 0)) d.age++;
			if (d.running())
				me += dashMove(d, mv, dsx);
			else
			{
				mv.x = 0;
				if (after != 2)
					mv.x = after * run;
				else if (v.runDir != 0 && (landX - me.x) * v.runDir > 0)
					mv.x = v.runDir * std::min(run, std::fabs(landX - me.x));
				float g = GRAVITATION;
				if (v.jump)
				{
					if (me.y >= GROUND_PLANE_HEIGHT) mv.y = BLOBBY_JUMP_ACCELERATION * powerJump(v.power);
					g -= BLOBBY_JUMP_BUFFER;
				}
				me += Vector2(0, 0.5f * g) + mv;
				mv.y += g;
			}
			if (me.y > GROUND_PLANE_HEIGHT) { me.y = GROUND_PLANE_HEIGHT; mv.y = 0; }
			me.x = botClamp(me.x, lo, hi);
		};
		// a hit, as the engines resolve it (lower sphere first): the ball's new speed, or false
		auto contact = [&](bool smashNow, Vector2& out)
		{
			Vector2 c;
			if ((b - lowerSphere(me, v.power)).length() < BALL_RADIUS + lowerRadius(v.power)) c = lowerSphere(me, v.power);
			else if ((b - upperSphere(me, v.power)).length() < BALL_RADIUS + upperRadius(v.power)) c = upperSphere(me, v.power);
			else return false;
			const float speed = BALL_COLLISION_VELOCITY * (v.boost && dashHit(d) ? DASH_HIT_BOOST : 1.f) *
				(smashNow ? v.smashBoost : 1.f);
			out = dashHitDirection(d, (b - c).normalise()).scale(speed);
			return true;
		};
		for (int f = 0; f < 120; ++f)
		{
			blobStep(f);
			ballStep(b, bv, v.width, v.net);
			Vector2 out;
			if (!contact(f < armed, out))
			{
				// it comes down untouched: fine on the other side, a point lost on this one
				if (b.y >= BALL_GROUND)
					return (b.x - v.net) * v.dir > 0 ? 0.f : -1.f;
				continue;
			}
			if (hit) *hit = out;
			if (hitFrame) *hitFrame = f;
			const bool dashed = dashHit(d);
			// a dash hit while this ball gets none (the bot's level): not this one
			if (dash && dashed && !v.attacks) return -2.f;
			// the dash only got it there: the hit is the bot's own play
			if (dash && !dashed)
				return (v.maxTouches > 0 && v.touches >= v.maxTouches ? -1.f : BOT_OWN_PLAY) - (smash ? BOT_SMASH_COST : 0.f);
			// follow the blob on: still dashing (an up dash is faster than the ball it hit) it may catch the ball
			// again, and the engines hit it again
			bv = out;
			for (int g = f + 1; g < f + 1 + DASH_FRAMES + DASH_HIT_GRACE && b.y < BALL_GROUND; ++g)
			{
				blobStep(g);
				ballStep(b, bv, v.width, v.net);
				if (contact(false, out)) bv = out;
			}
			// a smash pressed now and not used (no hit in time) is wasted
			return hitValue(v, b, bv, &me, &mv, &d) - (smash ? BOT_SMASH_COST : 0.f);
		}
		return smash ? -BOT_SMASH_COST : 0.f;
	}
}

/// the planner: the best dash now, if it beats not dashing by the level's margin
inline DashChoice botDash(const DashView& in)
{
	// an expert, on a ball it may attack, also looks one touch further: a set is worth what it sets up
	DashView v = in;
	v.setUp = in.level >= 4 && in.attacks;
	DashChoice best;
	if (v.level <= 0 || !botCanDash(v))
		return best;
	int steps = 0;
	const float landX = ballLanding(v.ball, v.ballVel, v.width, BOT_HIT_Y, steps);
	// not dashing: the bot's own play, if it meets the ball, or running gets it under it in time (at head height,
	// or at jump height: the bot may jump for it later), or a jump now would meet it; else the point is lost
	const float run = BLOBBY_SPEED * powerSpeed(v.power);
	int highSteps = 0, lowSteps = 0;
	const float highX = ballLanding(v.ball, v.ballVel, v.width, BOT_JUMP_HIT_Y, highSteps);
	// or low: a ball still met at the body before it comes down
	const float lowX = ballLanding(v.ball, v.ballVel, v.width, GROUND_PLANE_HEIGHT - 20, lowSteps);
	DashView jumping = v;
	jumping.jump = true;
	const bool playable = std::fabs(landX - v.me.x) - 30 <= run * steps ||
		std::fabs(highX - v.me.x) - 30 <= run * highSteps || std::fabs(lowX - v.me.x) - 30 <= run * lowSteps ||
		botdash::simulate(v, false, 0, 0, landX) > -1.f || botdash::simulate(jumping, false, 0, 0, landX) > -1.f;
	const float stay = playable && !(v.maxTouches > 0 && v.touches >= v.maxTouches) ? BOT_OWN_PLAY : -1.f;
	float top = stay;
	for (int dy = -1; dy <= 1; ++dy)
		for (int dx = -1; dx <= 1; ++dx)
		{
			if ((dx == 0 && dy == 0) || (dy != 0 && v.mode != DASH_ALL))
				continue;
			if (dy > 0 && v.me.y >= GROUND_PLANE_HEIGHT)
				continue;   // down from the ground: only a slower sideways dash
			for (int sm = 0; sm <= (v.smashReady ? 1 : 0); ++sm)
			{
				Vector2 out;
				int hf = -1;
				float val = botdash::simulate(v, true, dx, dy, landX, sm == 1, &out, &hf) - (dy != 0 ? BOT_VERTICAL_MARGIN : 0.f);
				// blitz's smash is for flat attacks: with a dash too, only a hit that goes over flat or down, and within
				// the smash's window
				if (sm == 1 && (hf < 0 || hf >= SMASH_WINDOW || !botFlat(out, v.dir)))
					continue;
				// a dash hit must work whichever way the bot moves once the dash is over (a dash that only gets it
				// there is worth the bot's own play, and that play is the bot's)
				if (val > BOT_OWN_PLAY + 0.01f - (dy != 0 ? BOT_VERTICAL_MARGIN : 0.f))
					for (int a = -1; a <= 1 && val > top; ++a)
						val = std::min(val, botdash::simulate(v, true, dx, dy, landX, sm == 1, nullptr, nullptr, a) -
							(dy != 0 ? BOT_VERTICAL_MARGIN : 0.f));
				if (val > top)
				{
					top = val;
					best.dx = dx;
					best.dy = dy;
					best.smash = sm == 1;
				}
			}
		}
	best.gain = top - stay;
	best.dash = best.gain > BOT_DASH_MARGIN[botClamp(v.level, 0, 4)];
	return best;
}

/// a blitz bot of a high level (hard, expert): press the smash now, without a dash? Only when its own coming hit
/// (in a few frames, as the planner foresees it) sends the ball over flat or downwards, where the smash's speed
/// makes it hard to take; a ball it would send up steeply only flies higher and further with it (the weaker bots
/// smash on any hit near the net, powerBot)
/// weigh: also only if the smash makes the ball harder to take (for the Lua scripts, whose aim is made for the
/// normal speed: a faster ball from it may only fly too far); without, any flat coming hit (the team bots)
inline bool botSmash(const DashView& v, bool weigh = true)
{
	if (!v.smashReady || v.dash.running())
		return false;
	int steps = 0;
	const float landX = ballLanding(v.ball, v.ballVel, v.width, BOT_HIT_Y, steps);
	// whether it jumps in these last frames or not: the hit comes soon and goes over flat or down, and the smash
	// makes it harder to take (or it is as good as it gets anyway: the planner cannot tell more there)
	float plain = 0, smashed = 0;
	for (int jump = 0; jump <= 1; ++jump)
	{
		DashView w = v;
		w.jump = jump == 1;
		Vector2 out;
		int f = -1;
		plain += botdash::simulate(w, false, 0, 0, landX, false, &out, &f);
		if (f < 2 || f > 6 || !botFlat(out, v.dir))
			return false;
		smashed += botdash::simulate(w, false, 0, 0, landX, true);
	}
	return !weigh || smashed > plain || plain >= 2 * (BOT_HIT_BEST - 0.01f);   // smashed already pays BOT_SMASH_COST
}

}
