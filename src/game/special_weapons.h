#ifndef GAME_SPECIAL_WEAPONS_H
#define GAME_SPECIAL_WEAPONS_H

#include <base/math.h>
#include <base/vmath.h>
#include <math.h>

// Shared pure logic for the 5 special static weapons:
// Boomerang, Harpoon Gun, Frost Sprayer, Spiked Bat, Sawblade Launcher.

enum EWeaponShotKind
{
	WEAPONSHOT_BOOMERANG = 0,
	WEAPONSHOT_HARPOON = 1,
	WEAPONSHOT_SAWBLADE = 2,
};

enum EBoomerangState
{
	BOOMERANG_OUTBOUND = 0,
	BOOMERANG_RETURN = 1,
};

enum EHarpoonState
{
	HARPOON_FLYING = 0,
	HARPOON_HOOKED_CHAR = 1,
	HARPOON_ANCHORED_WALL = 2,
	HARPOON_RETRACTING = 3,
};

enum ESawBladeState
{
	SAWBLADE_FLYING = 0,
	SAWBLADE_EMBEDDED = 1,
};

// ============================================================================
// 1. Boomerang
// ============================================================================
constexpr float BOOMERANG_CHARGE_MIN = 0.6f;
constexpr float BOOMERANG_CHARGE_MAX = 2.0f;
constexpr float BOOMERANG_RANGE_MIN = 280.0f;
constexpr float BOOMERANG_RANGE_MAX = 520.0f;
constexpr float BOOMERANG_TIME_MIN = 0.7f;
constexpr float BOOMERANG_TIME_MAX = 1.1f;
constexpr float BOOMERANG_CATCH_RADIUS = 40.0f;
constexpr int BOOMERANG_MAX_LIFE_TICKS = 100; // 2.0s at 50 Hz

inline float BoomerangChargeFrac(float ChargePower)
{
	return clamp((ChargePower - BOOMERANG_CHARGE_MIN) / (BOOMERANG_CHARGE_MAX - BOOMERANG_CHARGE_MIN), 0.0f, 1.0f);
}

inline float BoomerangRange(float ChargePower)
{
	return mix(BOOMERANG_RANGE_MIN, BOOMERANG_RANGE_MAX, BoomerangChargeFrac(ChargePower));
}

inline float BoomerangFlightSeconds(float ChargePower)
{
	return mix(BOOMERANG_TIME_MIN, BOOMERANG_TIME_MAX, BoomerangChargeFrac(ChargePower));
}

inline int BoomerangDamage(float ChargePower)
{
	return (int)(26.0f + 10.0f * BoomerangChargeFrac(ChargePower) + 0.5f);
}

inline vec2 BoomerangUpNormal(vec2 AimDir)
{
	const vec2 A = length(AimDir) > 0.001f ? normalize(AimDir) : vec2(1.0f, 0.0f);
	// Rightward aim: N = (A.y, -A.x) points screen-up (negative Y); leftward aim flips sign
	return A.x >= 0.0f ? vec2(A.y, -A.x) : vec2(-A.y, A.x);
}

inline vec2 BoomerangPos(float t, vec2 Origin, vec2 AimDir, float Range, vec2 HandPos)
{
	t = clamp(t, 0.0f, 1.0f);
	const vec2 A = length(AimDir) > 0.001f ? normalize(AimDir) : vec2(1.0f, 0.0f);
	const vec2 N = BoomerangUpNormal(A);
	vec2 P = Origin + A * (Range * sinf(pi * t)) + N * (0.1f * Range * sinf(2.0f * pi * t));
	if(t > 0.5f)
	{
		const float u = clamp((t - 0.5f) / 0.5f, 0.0f, 1.0f);
		const float s = u * u * (3.0f - 2.0f * u);
		P = mix(P, HandPos, s * s);
	}
	return P;
}

// ============================================================================
// 2. Harpoon Gun
// ============================================================================
constexpr float HARPOON_SPEED_PER_TICK = 36.0f; // 1800 u/s at 50 Hz
constexpr float HARPOON_MAX_RANGE = 700.0f;
constexpr float HARPOON_BREAK_DIST = 900.0f;
constexpr float HARPOON_REEL_STEP = 18.0f;       // 900 u/s at 50 Hz
constexpr float HARPOON_REEL_STOP_DIST = 64.0f;
constexpr float HARPOON_WALL_PULL_SPEED = 22.0f; // 1100 u/s at 50 Hz
constexpr float HARPOON_WALL_STOP_DIST = 48.0f;
constexpr int HARPOON_WALL_MAX_TICKS = 125;      // 2.5s
constexpr int HARPOON_RETRACT_TICKS = 12;        // ~0.25s

inline vec2 HarpoonReelStep(vec2 TargetPos, vec2 OwnerPos, bool *pReachedStop = 0)
{
	const vec2 Diff = OwnerPos - TargetPos;
	const float Dist = length(Diff);
	if(Dist <= HARPOON_REEL_STOP_DIST)
	{
		if(pReachedStop)
			*pReachedStop = true;
		return TargetPos;
	}
	const float MaxMove = Dist - HARPOON_REEL_STOP_DIST;
	const float Move = min(HARPOON_REEL_STEP, MaxMove);
	const vec2 NewPos = TargetPos + (Diff / Dist) * Move;
	if(pReachedStop)
		*pReachedStop = (Dist - Move) <= HARPOON_REEL_STOP_DIST + 1e-3f;
	return NewPos;
}

// ============================================================================
// 3. Frost Sprayer
// ============================================================================
constexpr float FROST_CONE_LENGTH = 260.0f;
constexpr float FROST_CONE_HALF_ANGLE = 12.0f * 3.14159265358979323846f / 180.0f;
constexpr float FROST_BUILD_PER_TICK = 2.2f;
constexpr float FROST_DECAY_PER_TICK = 1.5f;
constexpr int FROST_DECAY_DELAY_TICKS = 25; // 0.5s
constexpr int FROST_FREEZE_TICKS = 80;      // 1.6s
constexpr int FROST_IMMUNE_TICKS = 50;      // 1.0s

struct SFrostState
{
	float m_Frost = 0.0f;
	int m_SinceHitTicks = 0;
	int m_FrozenTicks = 0;
	int m_ImmuneTicks = 0;
};

inline void FrostTick(SFrostState *pState, bool InCone)
{
	if(!pState)
		return;
	if(pState->m_FrozenTicks > 0)
	{
		pState->m_FrozenTicks--;
		if(pState->m_FrozenTicks == 0)
		{
			pState->m_Frost = 0.0f;
			pState->m_ImmuneTicks = FROST_IMMUNE_TICKS;
		}
		return;
	}
	if(pState->m_ImmuneTicks > 0)
	{
		pState->m_ImmuneTicks--;
		return;
	}
	if(InCone)
	{
		pState->m_SinceHitTicks = 0;
		pState->m_Frost = min(100.0f, pState->m_Frost + FROST_BUILD_PER_TICK);
		if(pState->m_Frost >= 100.0f)
		{
			pState->m_Frost = 100.0f;
			pState->m_FrozenTicks = FROST_FREEZE_TICKS;
		}
	}
	else
	{
		pState->m_SinceHitTicks++;
		if(pState->m_SinceHitTicks > FROST_DECAY_DELAY_TICKS)
			pState->m_Frost = max(0.0f, pState->m_Frost - FROST_DECAY_PER_TICK);
	}
}

// ============================================================================
// 4. Spiked Bat (Parry + Swing + Dazed)
// ============================================================================
constexpr int BAT_SWING_TOTAL_TICKS = 14;
constexpr int BAT_HIT_START_TICK = 3;
constexpr int BAT_HIT_END_TICK = 7;
constexpr int BAT_PARRY_END_TICK = 6; // 0..6 inclusive (120 ms)
constexpr float BAT_HIT_OFFSET = 48.0f;
constexpr float BAT_HIT_RADIUS = 46.0f;
constexpr float BAT_PARRY_OFFSET = 52.0f;
constexpr float BAT_PARRY_RADIUS = 40.0f;
constexpr int BAT_DAZE_TICKS = 40; // 0.8s at 50 Hz

inline bool ParryWindow(int SwingTick, bool AlreadyParried)
{
	return !AlreadyParried && SwingTick >= 0 && SwingTick <= BAT_PARRY_END_TICK;
}

// Swing angle offset in radians relative to aim angle (matches HANDOFF Section 4)
inline float SpikedBatSwingOffsetRad(float TickAge)
{
	const float Deg = pi / 180.0f;
	if(TickAge < 0.0f || TickAge >= (float)BAT_SWING_TOTAL_TICKS)
		return 0.0f;
	if(TickAge < 3.0f)
	{
		const float u = TickAge / 3.0f;
		const float easeOut = 1.0f - (1.0f - u) * (1.0f - u);
		return mix(0.0f, -110.0f * Deg, easeOut);
	}
	if(TickAge < 8.0f)
	{
		const float u = (TickAge - 3.0f) / 5.0f;
		return mix(-110.0f * Deg, 55.0f * Deg, u);
	}
	const float u = clamp((TickAge - 8.0f) / 6.0f, 0.0f, 1.0f);
	const float easeInOut = u * u * (3.0f - 2.0f * u);
	return mix(55.0f * Deg, 0.0f, easeInOut);
}

// ============================================================================
// 5. Sawblade Launcher
// ============================================================================
constexpr float SAW_SPEED_PER_TICK = 20.0f; // 1000 u/s at 50 Hz
constexpr float SAW_RADIUS = 12.0f;
constexpr float SAW_EMBED_DEPTH = 6.0f;
constexpr int SAW_MAX_BOUNCES = 2;
constexpr int SAW_EMBED_LIFE_TICKS = 250; // 5.0s
constexpr float SAW_EMBED_RADIUS = 22.0f;
constexpr float SAW_PICKUP_RADIUS = 28.0f;
constexpr int SAW_MAX_EMBEDDED_PER_OWNER = 3;

struct SSawStepResult
{
	vec2 m_Pos;
	vec2 m_Vel;
	vec2 m_HitNormal;
	int m_Bounces;
	bool m_Bounced;
	bool m_Embedded;
};

// Pure bounce/embed helper tested against an axis-aligned solid test callback or box
template<typename SolidFn>
inline SSawStepResult SawBounceStep(vec2 Pos, vec2 Vel, int Bounces, SolidFn IsSolid)
{
	SSawStepResult R{Pos, Vel, vec2(0.0f, 0.0f), Bounces, false, false};
	vec2 NextX(Pos.x + Vel.x, Pos.y);
	vec2 NextY(Pos.x, Pos.y + Vel.y);
	const bool HitX = IsSolid(NextX);
	const bool HitY = IsSolid(NextY);

	if(!HitX && !HitY)
	{
		vec2 NextXY = Pos + Vel;
		if(!IsSolid(NextXY))
		{
			R.m_Pos = NextXY;
			return R;
		}
		// Corner hit: reflect both
		R.m_HitNormal = normalize(vec2(Vel.x > 0.0f ? -1.0f : 1.0f, Vel.y > 0.0f ? -1.0f : 1.0f));
		if(Bounces >= SAW_MAX_BOUNCES)
		{
			R.m_Embedded = true;
			R.m_Pos = Pos + normalize(Vel) * SAW_EMBED_DEPTH;
			R.m_Vel = vec2(0.0f, 0.0f);
			return R;
		}
		R.m_Bounced = true;
		R.m_Bounces = Bounces + 1;
		R.m_Vel = -Vel;
		return R;
	}

	vec2 Normal(0.0f, 0.0f);
	if(HitX)
		Normal.x = Vel.x > 0.0f ? -1.0f : 1.0f;
	if(HitY)
		Normal.y = Vel.y > 0.0f ? -1.0f : 1.0f;
	R.m_HitNormal = length(Normal) > 0.001f ? normalize(Normal) : vec2(0.0f, -1.0f);

	if(Bounces >= SAW_MAX_BOUNCES)
	{
		R.m_Embedded = true;
		// Embed 6 units into the impacted wall along the wall's inward normal (-Normal)
		R.m_Pos = Pos - R.m_HitNormal * SAW_EMBED_DEPTH;
		R.m_Vel = vec2(0.0f, 0.0f);
		return R;
	}

	R.m_Bounced = true;
	R.m_Bounces = Bounces + 1;
	if(HitX)
		R.m_Vel.x = -Vel.x;
	else
		R.m_Pos.x += Vel.x;
	if(HitY)
		R.m_Vel.y = -Vel.y;
	else
		R.m_Pos.y += Vel.y;
	return R;
}

#endif
