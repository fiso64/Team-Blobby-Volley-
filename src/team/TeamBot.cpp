#include "TeamBot.h"

#include <cmath>

#include "GameConstants.h"

namespace team
{

static const float KOLOSS_SPIKE_BEHIND = 55.f;   // a koloss spike: this far behind the ball,
static const float KOLOSS_SPIKE_Y = 170.f;       // the ball at this height,
static const int KOLOSS_SPIKE_JUMP = 18;         // jump this many frames before

float Bot::landing(const State& s, float width, float y, int& steps) const
{
	Vector2 p = s.ballPos, v = s.ballVel;
	const float net = width / 2;
	for (steps = 0; steps < 300; ++steps)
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
		if (v.y > 0 && p.y >= y)
			return p.x;
	}
	return p.x;
}

Input Bot::think(const Match& m, int slot)
{
	const State& s = m.state();
	const float width = m.settings().width;
	const float net = width / 2;
	const Blob& me = s.blob[slot];
	const int side = me.side;
	const bool left = side == SIDE_LEFT;
	const float dir = left ? 1 : -1;          // towards the net
	Input in;
	mTick++;

	auto onMySide = [&](float x) { return left ? x < net : x > net; };

	// where would the ball meet a blob's head?
	int steps = 0;
	const float hitY = 330;
	float land = s.running ? landing(s, width, hitY, steps) : s.ballPos.x;
	// a koloss spike: where the ball comes down to the head near the top of a jump
	const bool kolossSpike = m.settings().power[slot] == POWER_KOLOSS && s.running;
	int stepsHigh = 0;
	const float landHigh = kolossSpike ? landing(s, width, KOLOSS_SPIKE_Y, stepsHigh) : land;

	// who of my team goes for it?
	int mate = -1;
	for (int i = 0; i < s.slots; ++i)
		if (i != slot && s.blob[i].side == side)
			mate = i;
	bool mine = onMySide(land) || !s.running;
	bool iGo = mine;
	if (mine && mate >= 0)
	{
		bool iTouchedLast = s.lastTouch == slot && s.touches[side] > 0;
		bool mateTouchedLast = s.lastTouch == mate && s.touches[side] > 0;
		float dMe = std::fabs(me.pos.x - land), dMate = std::fabs(s.blob[mate].pos.x - land);
		if (iTouchedLast) iGo = false;
		else if (mateTouchedLast) iGo = true;
		else iGo = dMe <= dMate + 1;
		if (!s.running)   // serve: the server blob goes
			iGo = m.slotOf(side, s.server[side]) == slot;
	}

	float target;
	bool attack = false;
	if (!iGo)
	{
		// wait in the half of the own court the ball is not coming down in
		float back = left ? width * 0.13f : width * 0.87f;
		float front = left ? width * 0.37f : width * 0.63f;
		float ref = s.running ? land : s.ballPos.x;
		bool ballInBack = std::fabs(ref - back) < std::fabs(ref - front);
		target = ballInBack ? front : back;
		if (mate < 0) target = m.homeX(slot);
	}
	else
	{
		// how many touches are left for my team?
		int limit = m.settings().maxTouches;
		int used = s.touches[side];
		// play it over with the last allowed touch, and anyway with the third
		bool over = (limit > 0 && used + 1 >= limit) || used >= 2 || mate < 0;
		bool pass = mate >= 0 && !over && used == 0;
		// stand behind the ball (seen from the net): the further the blob is behind it,
		// the flatter and longer the ball flies, so aim by the distance to the net
		float toNet = std::fabs(net - (s.running ? land : s.ballPos.x));
		float longShot = std::fmax(12.f, std::fmin(34.f, 10 + toNet * 0.045f));
		float behind = over ? longShot : (pass ? 6 : 10);
		int key = s.lastTouch * 8 + s.touches[0] * 64 + s.touches[1] * 1024 + (s.score[0] + s.score[1]) * 16384;
		if (key != mFlightKey)
		{
			mFlightKey = key;
			mSeed = mSeed * 1103515245u + 12345u + (unsigned)slot;
			float range = 5.f + 6.f * mLevel;
			mErr = ((mSeed >> 16) % 1000 / 999.f * 2 - 1) * range;
		}
		behind += over ? mErr : mErr * 0.4f;
		target = land - dir * behind;
		// near the net: attack, jump early and hit the ball high and hard
		attack = over && s.running && toNet < width * 0.18f && mLevel <= 2 && ((mFlightKey >> 3) + slot) % 3 != 0;
		if (attack && kolossSpike)   // a koloss meets the ball high in its jump, from behind it, so it leaves flat (a heavy spike, Power.h)
			target = landHigh - dir * (KOLOSS_SPIKE_BEHIND + mErr * 0.2f);
		else if (attack)
			target = land - dir * (4 + mErr * 0.2f);
		if (!s.running)
			target = s.ballPos.x - dir * longShot;
	}
	// stay on my side
	float lo = left ? 0 : net + NET_RADIUS + BLOBBY_LOWER_RADIUS;
	float hi = left ? net - NET_RADIUS - BLOBBY_LOWER_RADIUS : width;
	target = std::fmax(lo, std::fmin(hi, target));

	const float slack = 3 + mLevel;
	if (me.pos.x < target - slack) in.right = true;
	if (me.pos.x > target + slack) in.left = true;
	// far from where the ball comes down: dash (the engine lets it only if its side may dash)
	if (s.running && std::fabs(me.pos.x - target) > 160) in.dash = true;

	if (iGo)
	{
		float dx = std::fabs(me.pos.x - s.ballPos.x);
		if (!s.running)
		{
			if (std::fabs(me.pos.x - target) < 6 && dx < 45 && (mTick % 20) < 2) in.up = true;   // serve: jump at the hanging ball
		}
		else if (attack && kolossSpike)
			in.up = onMySide(s.ballPos.x) && std::fabs(me.pos.x - target) < 30 && (stepsHigh < KOLOSS_SPIKE_JUMP || me.pos.y < GROUND_PLANE_HEIGHT);
		else if (attack && onMySide(s.ballPos.x) && dx < 60 && steps > 12 && steps < 32)
			in.up = true;
		else if (!attack && onMySide(s.ballPos.x) && s.ballVel.y > 0 && dx < 70 && s.ballPos.y > 180 && s.ballPos.y < 360)
			in.up = true;
	}
	// the character's power (Power.h): air jump, smash
	const int p = m.settings().power[slot];
	if (p != POWER_NONE)
	{
		const bool want = powerBot(me.power, p, me.pos, me.vel, me.pos.y >= GROUND_PLANE_HEIGHT, s.ballPos, s.ballVel,
			onMySide(s.ballPos.x), s.running, left ? 1 : -1);
		// a springer's air jump is a press of jump
		in.up = botJump(me.power, p, in.up, want);
		in.power = p != POWER_SPRINGER && want;
	}
	return in;
}

}
