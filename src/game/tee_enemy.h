#ifndef GAME_TEE_ENEMY_H
#define GAME_TEE_ENEMY_H

// Classic Teeworlds Tee enemy (DROIDTYPE_TEE) & Boss Tee (DROIDTYPE_BOSSTEE) for Invasion mode.
// Uses authentic Teeworlds 0.6/0.7 round-Tee physics, grappling hook,
// all 6 classic weapons (Hammer, Gun, Shotgun, Grenade, Rifle/Laser, Ninja Katana),
// Teeworlds keyframe animation (separate from Ninslash's human rig),
// and nheir/teeworlds-inspired predictive aiming, hook mobility, and dynamic weapon switching.

#include <base/math.h>
#include <base/vmath.h>
#include <generated/protocol.h>
#include <game/weapons/weapons.h>
#include <math.h>

enum ETeeWeapon
{
	TEE_WEAPON_HAMMER = 0,
	TEE_WEAPON_GUN,
	TEE_WEAPON_SHOTGUN,
	TEE_WEAPON_GRENADE,
	TEE_WEAPON_RIFLE,
	TEE_WEAPON_NINJA,
	NUM_TEE_WEAPONS
};

inline StaticWeaponType TeeWeaponToStaticType(int TeeWeapon)
{
	switch(clamp(TeeWeapon, 0, (int)NUM_TEE_WEAPONS - 1))
	{
		case TEE_WEAPON_HAMMER: return SW_TEE_HAMMER;
		case TEE_WEAPON_GUN: return SW_TEE_GUN;
		case TEE_WEAPON_SHOTGUN: return SW_TEE_SHOTGUN;
		case TEE_WEAPON_GRENADE: return SW_TEE_GRENADE;
		case TEE_WEAPON_RIFLE: return SW_TEE_RIFLE;
		case TEE_WEAPON_NINJA: return SW_TEE_NINJA;
		default: return SW_TEE_GUN;
	}
}

enum ETeeStateFlags
{
	TEE_FLAG_BOSS = 1 << 0,
	TEE_FLAG_NINJA_DASH = 1 << 1,
	TEE_FLAG_AIRJUMP_USED = 1 << 2,
};

enum ETeeShotKind
{
	TEE_SHOT_GUN = 13,
	TEE_SHOT_SHOTGUN = 14,
	TEE_SHOT_GRENADE = 15,
};

enum ETeeSkinPreset
{
	TEE_SKIN_DEFAULT = 0,
	TEE_SKIN_BLUEKITTY,
	TEE_SKIN_REDSTRIPE,
	TEE_SKIN_LIME,
	TEE_SKIN_GOLD,
	TEE_SKIN_PURPLE,
	TEE_SKIN_CAMMO,
	TEE_SKIN_PINK,
	NUM_TEE_SKINS
};

inline bool IsTeeDroid(int Type)
{
	return Type == DROIDTYPE_TEE || Type == DROIDTYPE_BOSSTEE;
}

// Classic Teeworlds physics tuning (50 Hz tickrate, matching Teeworlds tuning.h).
constexpr float TEE_PHYS_SIZE = 28.0f;
constexpr float TEE_VISUAL_SIZE = 64.0f;
constexpr float TEE_GRAVITY = 0.5f;
constexpr float TEE_GROUND_SPEED = 10.0f;
constexpr float TEE_GROUND_ACCEL = 2.0f;
constexpr float TEE_GROUND_FRICTION = 0.5f;
constexpr float TEE_AIR_SPEED = 5.0f;
constexpr float TEE_AIR_ACCEL = 1.5f;
constexpr float TEE_AIR_FRICTION = 0.95f;
constexpr float TEE_GROUND_JUMP_IMPULSE = 13.2f;
constexpr float TEE_AIR_JUMP_IMPULSE = 12.0f;
constexpr float TEE_HOOK_LENGTH = 380.0f;
constexpr float TEE_HOOK_FIRE_SPEED = 80.0f;
constexpr float TEE_HOOK_DRAG_ACCEL = 3.0f;
constexpr float TEE_HOOK_DRAG_SPEED = 15.0f;
constexpr int TEE_HOOK_MAX_TICKS = 62; // ~1.25 s at 50 Hz
constexpr float TEE_VELRAMP_START = 550.0f;
constexpr float TEE_VELRAMP_RANGE = 2000.0f;
constexpr float TEE_VELRAMP_CURVATURE = 1.4f;

// Exact Teeworlds VelocityRamp
inline float TeeVelocityRamp(float Value, float Start, float Range, float Curvature)
{
	if(Value < Start)
		return 1.0f;
	return 1.0f / powf(Curvature, (Value - Start) / Range);
}

struct STeeProfile
{
	float m_PhysSize;
	float m_VisualSize;
	float m_GroundSpeed;
	float m_GroundAccel;
	float m_AirSpeed;
	float m_AirAccel;
	float m_GroundJump;
	float m_AirJump;
	int m_MaxAirJumps;
	float m_HookLength;
	float m_HookFireSpeed;
	float m_HookDragAccel;
	float m_HookDragSpeed;
	int m_HookMaxTicks;
	int m_HookCooldownTicks;
	float m_NinjaDashSpeed;
	int m_NinjaDashTicks;
	float m_DamageScale;
	float m_FireRateScale;
};

inline const STeeProfile &TeeProfile(bool Boss)
{
	// Authentic Teeworlds 0.6/0.7 physics tuning (tuning.h); only size differs between Minion & Boss Tee
	static const STeeProfile s_Minion = {
		36.0f, 80.0f,
		TEE_GROUND_SPEED, TEE_GROUND_ACCEL,
		TEE_AIR_SPEED, TEE_AIR_ACCEL,
		TEE_GROUND_JUMP_IMPULSE, TEE_AIR_JUMP_IMPULSE, 1,
		TEE_HOOK_LENGTH, TEE_HOOK_FIRE_SPEED, TEE_HOOK_DRAG_ACCEL, TEE_HOOK_DRAG_SPEED, TEE_HOOK_MAX_TICKS, 130,
		26.0f, 10, 1.0f, 1.0f};
	// Boss Tee: 1.6x larger scale, identical Teeworlds core physics, faster weapon/hook cadence
	static const STeeProfile s_Boss = {
		52.0f, 128.0f,
		TEE_GROUND_SPEED, TEE_GROUND_ACCEL,
		TEE_AIR_SPEED, TEE_AIR_ACCEL,
		TEE_GROUND_JUMP_IMPULSE, TEE_AIR_JUMP_IMPULSE, 1,
		TEE_HOOK_LENGTH, TEE_HOOK_FIRE_SPEED, TEE_HOOK_DRAG_ACCEL, TEE_HOOK_DRAG_SPEED, TEE_HOOK_MAX_TICKS, 65,
		32.0f, 10, 1.35f, 0.78f};
	return Boss ? s_Boss : s_Minion;
}

struct STeeSkinColor
{
	vec4 m_Body;
	vec4 m_Feet;
};

inline STeeSkinColor TeeSkinColors(int SkinIndex)
{
	static const STeeSkinColor s_aSkins[NUM_TEE_SKINS] = {
		// Default classic Teeworlds warm tan/cream
		{vec4(0.95f, 0.78f, 0.55f, 1.0f), vec4(0.76f, 0.58f, 0.36f, 1.0f)},
		// Bluekitty / classic sky blue
		{vec4(0.36f, 0.72f, 0.98f, 1.0f), vec4(0.20f, 0.48f, 0.82f, 1.0f)},
		// Redstripe / crimson
		{vec4(0.94f, 0.34f, 0.32f, 1.0f), vec4(0.68f, 0.18f, 0.18f, 1.0f)},
		// Lime
		{vec4(0.48f, 0.88f, 0.34f, 1.0f), vec4(0.26f, 0.62f, 0.18f, 1.0f)},
		// Gold / Twinbop
		{vec4(0.98f, 0.82f, 0.24f, 1.0f), vec4(0.80f, 0.54f, 0.12f, 1.0f)},
		// Purple
		{vec4(0.72f, 0.42f, 0.94f, 1.0f), vec4(0.46f, 0.22f, 0.72f, 1.0f)},
		// Cammo / Olive
		{vec4(0.46f, 0.62f, 0.38f, 1.0f), vec4(0.28f, 0.40f, 0.22f, 1.0f)},
		// Pink / Coala
		{vec4(0.96f, 0.56f, 0.76f, 1.0f), vec4(0.76f, 0.32f, 0.54f, 1.0f)},
	};
	return s_aSkins[clamp(SkinIndex, 0, (int)NUM_TEE_SKINS - 1)];
}

struct STeeWeaponStats
{
	int m_FireDelayTicks;
	int m_Damage;
	float m_PreferredRange;
	float m_ProjectileSpeed; // px/tick
	float m_Gravity;         // px/tick^2
	int m_LifeTicks;
};

inline STeeWeaponStats TeeWeaponStats(int Weapon)
{
	static const STeeWeaponStats s_aStats[NUM_TEE_WEAPONS] = {
		// Hammer: close-quarters knockback swing
		{26, 8, 72.0f, 0.0f, 0.0f, 0},
		// Gun: classic Teeworlds pistol
		{28, 4, 420.0f, 16.5f, 0.04f, 75},
		// Shotgun: 5-pellet spread
		{58, 3, 270.0f, 17.5f, 0.03f, 20},
		// Grenade: arcing explosive
		{62, 10, 450.0f, 14.5f, 0.36f, 80},
		// Rifle / Laser: instant beam
		{75, 11, 540.0f, 0.0f, 0.0f, 0},
		// Ninja Katana: dash slash
		{65, 14, 300.0f, 24.0f, 0.0f, 0},
	};
	return s_aStats[clamp(Weapon, 0, (int)NUM_TEE_WEAPONS - 1)];
}

// Pick which primary Teeworlds weapon a minion Tee spawns with for a given Invasion floor.
// Unlocks Hammer -> Gun -> Shotgun -> Grenade -> Rifle -> Ninja Katana progressively.
inline int TeePrimaryWeaponForLevel(int Level, int Roll)
{
	const int MaxWeapon = Level <= 1 ? TEE_WEAPON_SHOTGUN :
		(Level <= 3 ? TEE_WEAPON_GRENADE : (Level <= 5 ? TEE_WEAPON_RIFLE : TEE_WEAPON_NINJA));
	const int Span = MaxWeapon + 1;
	int Index = Roll % Span;
	if(Index < 0)
		Index += Span;
	return Index;
}

inline int TeeHealthForLevel(int Level)
{
	return min(280, 75 + max(0, Level - 1) * 8);
}

inline int TeeBossHealthForLevel(int Level)
{
	return min(5200, 1450 + max(0, Level - 1) * 145);
}

// ============================================================================
// nheir/teeworlds-inspired AI aiming & dynamic weapon switching helpers
// ============================================================================

// Linear lead prediction for Gun / Shotgun / Ninja Dash.
inline vec2 TeePredictLinearAim(vec2 From, vec2 TargetPos, vec2 TargetVel, float ProjSpeed)
{
	vec2 Diff = TargetPos - From;
	const float Dist = length(Diff);
	if(Dist < 0.01f)
		return vec2(1.0f, 0.0f);
	if(ProjSpeed > 1.0f)
	{
		const float t = clamp(Dist / ProjSpeed, 0.0f, 28.0f);
		Diff = (TargetPos + TargetVel * t) - From;
		if(length(Diff) > 0.01f)
			return normalize(Diff);
	}
	return Diff / Dist;
}

// Ballistic arc solver for Teeworlds Grenade Launcher (accounts for target velocity & gravity).
inline vec2 TeeSolveGrenadeAim(vec2 From, vec2 TargetPos, vec2 TargetVel, float Speed, float Gravity)
{
	vec2 Diff = TargetPos - From;
	const float Dist = length(Diff);
	if(Dist < 0.01f || Speed < 1.0f)
		return vec2(1.0f, -0.25f);

	// 2-step iterative time-of-flight estimate with target lead
	float t = clamp(Dist / Speed, 2.0f, 52.0f);
	for(int Iter = 0; Iter < 2; Iter++)
	{
		const vec2 Pred = TargetPos + TargetVel * t;
		const float NewDist = length(Pred - From);
		t = clamp(NewDist / Speed, 2.0f, 52.0f);
	}

	const vec2 Pred = TargetPos + TargetVel * t;
	const vec2 Delta = Pred - From;
	// Required initial velocity: v = (Delta - 0.5*g*t^2) / t (screen +Y is down)
	vec2 LaunchVel(Delta.x / t, (Delta.y - 0.5f * Gravity * t * t) / t);
	if(length(LaunchVel) < 0.01f)
		return normalize(Diff);
	return normalize(LaunchVel);
}

// Dynamic weapon selection for Boss Tee (uses all 6 Teeworlds weapons fluidly by situation).
inline int TeeBossChooseWeapon(float Dist, bool HasSight, bool HookedTarget, bool NinjaReady, int Phase, int Roll)
{
	if(HookedTarget && Dist < 135.0f)
		return (Roll & 1) ? TEE_WEAPON_HAMMER : TEE_WEAPON_SHOTGUN;
	if(Dist < 95.0f)
		return TEE_WEAPON_HAMMER;
	if(NinjaReady && HasSight && Dist >= 110.0f && Dist <= (Phase >= 2 ? 460.0f : 360.0f))
		return TEE_WEAPON_NINJA;
	if(!HasSight)
	{
		// Indirect fire: lob grenades over cover or prepare laser bounce
		return Dist < 580.0f ? TEE_WEAPON_GRENADE : TEE_WEAPON_RIFLE;
	}
	if(Dist < 260.0f)
		return (Roll % 3 == 0) ? TEE_WEAPON_GUN : TEE_WEAPON_SHOTGUN;
	if(Dist < 480.0f)
		return (Roll % 3 == 0) ? TEE_WEAPON_RIFLE : ((Roll % 3 == 1) ? TEE_WEAPON_GRENADE : TEE_WEAPON_SHOTGUN);
	return (Roll % 3 == 0) ? TEE_WEAPON_GRENADE : ((Roll % 3 == 1) ? TEE_WEAPON_RIFLE : TEE_WEAPON_GUN);
}

// ============================================================================
// Classic Teeworlds Tee keyframe animation (ported from Teeworlds animdata)
// ============================================================================
struct STeeAnimKeyframe
{
	float m_Time;
	float m_X;
	float m_Y;
	float m_Angle;
};

struct STeeAnimState
{
	STeeAnimKeyframe m_Body;
	STeeAnimKeyframe m_BackFoot;
	STeeAnimKeyframe m_FrontFoot;
	STeeAnimKeyframe m_Attach;

	static STeeAnimKeyframe EvalTrack(const STeeAnimKeyframe *pKeys, int Count, float Time)
	{
		if(Count <= 0)
			return {0.0f, 0.0f, 0.0f, 0.0f};
		if(Count == 1 || Time <= pKeys[0].m_Time)
			return pKeys[0];
		if(Time >= pKeys[Count - 1].m_Time)
			return pKeys[Count - 1];
		for(int i = 0; i < Count - 1; i++)
		{
			if(Time >= pKeys[i].m_Time && Time <= pKeys[i + 1].m_Time)
			{
				const float Span = pKeys[i + 1].m_Time - pKeys[i].m_Time;
				const float t = Span > 0.0001f ? (Time - pKeys[i].m_Time) / Span : 0.0f;
				STeeAnimKeyframe Out;
				Out.m_Time = Time;
				Out.m_X = mix(pKeys[i].m_X, pKeys[i + 1].m_X, t);
				Out.m_Y = mix(pKeys[i].m_Y, pKeys[i + 1].m_Y, t);
				Out.m_Angle = mix(pKeys[i].m_Angle, pKeys[i + 1].m_Angle, t);
				return Out;
			}
		}
		return pKeys[Count - 1];
	}

	static void AddKeyframe(STeeAnimKeyframe &Dst, const STeeAnimKeyframe &Src, float Weight)
	{
		Dst.m_X += Src.m_X * Weight;
		Dst.m_Y += Src.m_Y * Weight;
		Dst.m_Angle += Src.m_Angle * Weight;
	}

	// Exact Teeworlds datasrc/content.py ANIM_BASE
	void SetBase()
	{
		m_Body = {0.0f, 0.0f, -4.0f, 0.0f};
		m_BackFoot = {0.0f, 0.0f, 10.0f, 0.0f};
		m_FrontFoot = {0.0f, 0.0f, 10.0f, 0.0f};
		m_Attach = {0.0f, 0.0f, 0.0f, 0.0f};
	}

	void AddIdle(float Weight = 1.0f)
	{
		AddKeyframe(m_BackFoot, {0.0f, -7.0f, 0.0f, 0.0f}, Weight);
		AddKeyframe(m_FrontFoot, {0.0f, 7.0f, 0.0f, 0.0f}, Weight);
	}

	void AddInAir(float Weight = 1.0f)
	{
		AddKeyframe(m_BackFoot, {0.0f, -3.0f, 0.0f, -0.1f}, Weight);
		AddKeyframe(m_FrontFoot, {0.0f, 3.0f, 0.0f, -0.1f}, Weight);
	}

	void SetIdle()
	{
		SetBase();
		AddIdle(1.0f);
	}

	void SetInAir()
	{
		SetBase();
		AddInAir(1.0f);
	}

	// Exact Teeworlds datasrc/content.py ANIM_WALK (time in [0, 1])
	void AddWalk(float Time, float Weight)
	{
		Time = fmodf(Time, 1.0f);
		if(Time < 0.0f)
			Time += 1.0f;

		static const STeeAnimKeyframe s_aBody[] = {
			{0.0f, 0.0f, 0.0f, 0.0f},
			{0.2f, 0.0f, -1.0f, 0.0f},
			{0.4f, 0.0f, 0.0f, 0.0f},
			{0.6f, 0.0f, 0.0f, 0.0f},
			{0.8f, 0.0f, -1.0f, 0.0f},
			{1.0f, 0.0f, 0.0f, 0.0f},
		};
		static const STeeAnimKeyframe s_aBackFoot[] = {
			{0.0f, 8.0f, 0.0f, 0.0f},
			{0.2f, -8.0f, 0.0f, 0.0f},
			{0.4f, -10.0f, -4.0f, 0.2f},
			{0.6f, -8.0f, -8.0f, 0.3f},
			{0.8f, 4.0f, -4.0f, -0.2f},
			{1.0f, 8.0f, 0.0f, 0.0f},
		};
		static const STeeAnimKeyframe s_aFrontFoot[] = {
			{0.0f, -10.0f, -4.0f, 0.2f},
			{0.2f, -8.0f, -8.0f, 0.3f},
			{0.4f, 4.0f, -4.0f, -0.2f},
			{0.6f, 8.0f, 0.0f, 0.0f},
			{0.8f, 8.0f, 0.0f, 0.0f},
			{1.0f, -10.0f, -4.0f, 0.2f},
		};

		AddKeyframe(m_Body, EvalTrack(s_aBody, 6, Time), Weight);
		AddKeyframe(m_BackFoot, EvalTrack(s_aBackFoot, 6, Time), Weight);
		AddKeyframe(m_FrontFoot, EvalTrack(s_aFrontFoot, 6, Time), Weight);
	}

	// Exact Teeworlds datasrc/content.py ANIM_HAMMER_SWING (time in [0, 1])
	void AddHammerSwing(float Time, float Weight)
	{
		Time = clamp(Time, 0.0f, 1.0f);
		static const STeeAnimKeyframe s_aAttach[] = {
			{0.0f, 0.0f, 0.0f, -0.10f},
			{0.3f, 0.0f, 0.0f, 0.25f},
			{0.4f, 0.0f, 0.0f, 0.30f},
			{0.5f, 0.0f, 0.0f, 0.25f},
			{1.0f, 0.0f, 0.0f, -0.10f},
		};
		AddKeyframe(m_Attach, EvalTrack(s_aAttach, 5, Time), Weight);
	}

	// Exact Teeworlds datasrc/content.py ANIM_NINJA_SWING (time in [0, 1])
	void AddNinjaSwing(float Time, float Weight)
	{
		Time = clamp(Time, 0.0f, 1.0f);
		static const STeeAnimKeyframe s_aAttach[] = {
			{0.00f, 0.0f, 0.0f, -0.25f},
			{0.10f, 0.0f, 0.0f, -0.05f},
			{0.15f, 0.0f, 0.0f, 0.35f},
			{0.42f, 0.0f, 0.0f, 0.40f},
			{0.50f, 0.0f, 0.0f, 0.35f},
			{1.00f, 0.0f, 0.0f, -0.25f},
		};
		AddKeyframe(m_Attach, EvalTrack(s_aAttach, 6, Time), Weight);
	}
};

#endif
