#include <cstdio>
#include <game/flail.h>

static int Fail;
#define CHECK(x) \
	do \
	{ \
		if(!(x)) \
		{ \
			fprintf(stderr, "line %d: %s\n", __LINE__, #x); \
			++Fail; \
		} \
	} while(0)

int main()
{
	CHECK(FlailReach(0) == FLAIL_REACH_MIN && FlailReach(100) == FLAIL_REACH_MAX && FlailReach(500) == FLAIL_REACH_MAX);
	CHECK(FlailReach(30) < FlailReach(60));

	const vec2 Origin(100.0f, 50.0f), Anchor(120.0f, 40.0f), Right(1.0f, 0.0f);
	CFlailSim Sim;
	for(int i = 0; i < 300; ++i)
		Sim.Step(Origin, Anchor, Right, 0, 1.0f);
	// Hangs straight down on a slack-free chain once the swing has died out.
	CHECK(distance(Sim.m_Ball, Anchor + vec2(0.0f, FLAIL_CHAIN_LENGTH)) < 1.0f);

	// Whirls around the eyelet, over the top when facing right.
	float LastAngle = 0.0f, Turned = 0.0f;
	for(int i = 0; i < 100; ++i)
	{
		Sim.Step(Origin, Anchor, Right, 100, 1.0f);
		if(i > 0)
			Turned += Sim.m_Angle - LastAngle;
		LastAngle = Sim.m_Angle;
	}
	CHECK(absolute(distance(Sim.m_Ball, Anchor) - FLAIL_CHAIN_LENGTH * 1.3f) < 1.0f);
	CHECK(Turned > 2.0f * pi * 5.0f);

	// The ball is exactly where the server hits on the impact tick, and stays for the hold.
	Sim.Strike(100);
	const vec2 Tip = Origin + Right * FLAIL_REACH_MAX;
	float Peak = 0.0f;
	for(int i = 0; i < FLAIL_STRIKE_TICKS; ++i)
	{
		Sim.Step(Origin, Anchor, Right, 0, 1.0f);
		Peak = max(Peak, Anchor.y - Sim.m_Ball.y);
	}
	CHECK(distance(Sim.m_Ball, Tip) < 0.5f);
	CHECK(Peak > 20.0f);
	for(int i = 0; i < FLAIL_IMPACT_HOLD_TICKS - 1; ++i)
		Sim.Step(Origin, Anchor, Right, 0, 1.0f);
	CHECK(distance(Sim.m_Ball, Tip) < 0.5f && Sim.Striking());

	// Then reels back onto its normal chain, also with uneven frame steps.
	for(int i = 0; i < 200; ++i)
		Sim.Step(Origin, Anchor, Right, 0, i % 3 ? 0.4f : 1.3f);
	CHECK(!Sim.Striking() && Sim.m_StrikeAge < 0.0f);
	CHECK(distance(Sim.m_Ball, Anchor) <= FLAIL_CHAIN_LENGTH + 0.5f);

	// Facing left the same strike lands on the left.
	Sim.Strike(0);
	for(int i = 0; i < FLAIL_STRIKE_TICKS; ++i)
		Sim.Step(Origin, Anchor, vec2(-1.0f, 0.0f), 0, 1.0f);
	CHECK(distance(Sim.m_Ball, Origin - vec2(FLAIL_REACH_MIN, 0.0f)) < 0.5f);

	// A hand close to the ground leaves the ball resting on it instead of sinking in.
	CFlailSim Low;
	for(int i = 0; i < 300; ++i)
		Low.Step(Origin, Anchor, Right, 0, 1.0f, Anchor.y + 10.0f);
	CHECK(Low.m_Ball.y == Anchor.y + 10.0f && Low.m_Vel.y <= 0.0f);

	if(Fail)
		return 1;
	printf("flail: ok\n");
	return 0;
}
