#include <assert.h>
#include <math.h>
#include <stdio.h>

#include <game/special_weapons.h>

int main()
{
	// 1. Boomerang: BoomerangPos(0)==O, |BoomerangPos(0.5)-O|~R, BoomerangPos(1)==O, outbound apex on N side
	{
		const vec2 O(100.0f, 200.0f);
		const vec2 Aim(1.0f, 0.0f);
		const float R = BoomerangRange(1.3f);
		const vec2 N = BoomerangUpNormal(Aim);
		assert(N.y < -0.9f);
		const vec2 P0 = BoomerangPos(0.0f, O, Aim, R, O);
		const vec2 P25 = BoomerangPos(0.25f, O, Aim, R, O);
		const vec2 P50 = BoomerangPos(0.5f, O, Aim, R, O);
		const vec2 P100 = BoomerangPos(1.0f, O, Aim, R, O);
		assert(distance(P0, O) < 1e-4f);
		assert(fabsf(distance(P50, O) - R) < 1e-3f);
		assert(distance(P100, O) < 1e-4f);
		assert(dot(P25 - O, N) > 0.0f);
	}

	// 2. HarpoonReelStep: target at 400 units stops at >= 64 after ceil((400-64)/18) ticks without overshooting
	{
		const vec2 Owner(0.0f, 0.0f);
		vec2 Target(400.0f, 0.0f);
		const int ExpectedTicks = (int)ceilf((400.0f - HARPOON_REEL_STOP_DIST) / HARPOON_REEL_STEP);
		bool Reached = false;
		for(int t = 0; t < ExpectedTicks; t++)
		{
			Target = HarpoonReelStep(Target, Owner, &Reached);
			assert(Target.x >= HARPOON_REEL_STOP_DIST - 1e-3f);
		}
		assert(Reached);
		assert(fabsf(Target.x - HARPOON_REEL_STOP_DIST) < 1e-3f);
	}

	// 3. FrostTick: freezes after ceil(100/2.2) ticks in cone; thaws after 1.6s with frost==0 and immunity
	{
		SFrostState S;
		const int TicksToFreeze = (int)ceilf(100.0f / FROST_BUILD_PER_TICK);
		for(int t = 0; t < TicksToFreeze; t++)
			FrostTick(&S, true);
		assert(S.m_FrozenTicks == FROST_FREEZE_TICKS);
		for(int t = 0; t < FROST_FREEZE_TICKS; t++)
			FrostTick(&S, false);
		assert(S.m_FrozenTicks == 0);
		assert(S.m_Frost == 0.0f);
		assert(S.m_ImmuneTicks == FROST_IMMUNE_TICKS);
	}

	// 4. ParryWindow: ticks 0..6 true, tick 7 false, already parried false
	{
		for(int t = 0; t <= 6; t++)
			assert(ParryWindow(t, false));
		assert(!ParryWindow(7, false));
		assert(!ParryWindow(-1, false));
		assert(!ParryWindow(3, true));
	}

	// 5. SawBounce: bounces twice inside a box, embeds 6 units into wall on 3rd impact
	{
		auto BoxSolid = [](vec2 p) { return p.x <= 0.0f || p.x >= 100.0f || p.y <= 0.0f || p.y >= 100.0f; };
		vec2 Pos(88.0f, 50.0f);
		vec2 Vel(20.0f, 0.0f);
		int Bounces = 0;

		// 1st impact: right wall -> bounce left
		SSawStepResult R = SawBounceStep(Pos, Vel, Bounces, BoxSolid);
		assert(R.m_Bounced && !R.m_Embedded && R.m_Bounces == 1 && R.m_Vel.x < 0.0f);
		Pos = R.m_Pos;
		Vel = R.m_Vel;
		Bounces = R.m_Bounces;

		// Travel to left wall -> 2nd impact: bounce right
		while(Bounces == 1)
		{
			R = SawBounceStep(Pos, Vel, Bounces, BoxSolid);
			Pos = R.m_Pos;
			Vel = R.m_Vel;
			Bounces = R.m_Bounces;
		}
		assert(R.m_Bounced && !R.m_Embedded && Bounces == 2 && Vel.x > 0.0f);

		// Travel to right wall -> 3rd impact: embed 6 units into wall
		bool Embedded = false;
		vec2 PreEmbedPos = Pos;
		for(int s = 0; s < 20 && !Embedded; s++)
		{
			PreEmbedPos = Pos;
			R = SawBounceStep(Pos, Vel, Bounces, BoxSolid);
			Pos = R.m_Pos;
			Vel = R.m_Vel;
			Embedded = R.m_Embedded;
		}
		assert(Embedded);
		assert(fabsf(Pos.x - (PreEmbedPos.x + SAW_EMBED_DEPTH)) < 1e-3f);
	}

	printf("special_weapons: ok\n");
	return 0;
}
