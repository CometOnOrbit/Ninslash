#include <assert.h>
#include <math.h>
#include <stdio.h>

#include <generated/protocol.h>
#include <game/client/droid_visual.h>
#include <game/pve/invasion_rules.h>
#include <game/tee_enemy.h>

int main()
{
	// 1. Protocol & visual mapping alignment (minion Tee + Boss Tee)
	assert(DROIDTYPE_TEE == 25);
	assert(DROIDTYPE_BOSSTEE == 26);
	assert(IsTeeDroid(DROIDTYPE_TEE) && IsTeeDroid(DROIDTYPE_BOSSTEE) && !IsTeeDroid(DROIDTYPE_WALKER));
	assert(DroidVisual(DROIDTYPE_TEE).m_Draw == DROID_DRAW_TEE);
	assert(DroidVisual(DROIDTYPE_BOSSTEE).m_Draw == DROID_DRAW_TEE);
	assert(DroidVisual(DROIDTYPE_BOSSTEE).m_Scale > DroidVisual(DROIDTYPE_TEE).m_Scale);
	assert(NETOBJTYPE_TEESTATE > 0);

	// 2. Both Minion & Boss Tee use authentic Teeworlds physics tuning (only size differs)
	const STeeProfile &Minion = TeeProfile(false);
	const STeeProfile &Boss = TeeProfile(true);
	assert(Boss.m_PhysSize > Minion.m_PhysSize);
	assert(Boss.m_VisualSize > Minion.m_VisualSize);
	assert(Minion.m_GroundSpeed == TEE_GROUND_SPEED && Boss.m_GroundSpeed == TEE_GROUND_SPEED);
	assert(Minion.m_AirSpeed == TEE_AIR_SPEED && Boss.m_AirSpeed == TEE_AIR_SPEED);
	assert(Minion.m_MaxAirJumps == 1 && Boss.m_MaxAirJumps == 1);
	assert(Minion.m_HookLength == TEE_HOOK_LENGTH && Boss.m_HookLength == TEE_HOOK_LENGTH);
	assert(TeeVelocityRamp(400.0f, TEE_VELRAMP_START, TEE_VELRAMP_RANGE, TEE_VELRAMP_CURVATURE) == 1.0f);
	assert(TeeVelocityRamp(1550.0f, TEE_VELRAMP_START, TEE_VELRAMP_RANGE, TEE_VELRAMP_CURVATURE) < 1.0f);

	// 3. All 6 Teeworlds weapons (Hammer -> Ninja Katana)
	assert(NUM_TEE_WEAPONS == 6);
	for(int w = 0; w < NUM_TEE_WEAPONS; w++)
	{
		const STeeWeaponStats s = TeeWeaponStats(w);
		assert(s.m_FireDelayTicks > 0 && s.m_Damage > 0 && s.m_PreferredRange > 0.0f);
	}
	assert(TeePrimaryWeaponForLevel(6, 5) == TEE_WEAPON_NINJA);
	assert(TeeWeaponToStaticType(TEE_WEAPON_HAMMER) == SW_TEE_HAMMER);
	assert(TeeWeaponToStaticType(TEE_WEAPON_GUN) == SW_TEE_GUN);
	assert(TeeWeaponToStaticType(TEE_WEAPON_SHOTGUN) == SW_TEE_SHOTGUN);
	assert(TeeWeaponToStaticType(TEE_WEAPON_GRENADE) == SW_TEE_GRENADE);
	assert(TeeWeaponToStaticType(TEE_WEAPON_RIFLE) == SW_TEE_RIFLE);
	assert(TeeWeaponToStaticType(TEE_WEAPON_NINJA) == SW_TEE_NINJA);
	assert(TeeBossHealthForLevel(1) > TeeHealthForLevel(1) * 10);

	// 4. nheir/teeworlds-inspired AI math: predictive lead & grenade arc
	const vec2 LeadDir = TeePredictLinearAim(vec2(0.0f, 0.0f), vec2(300.0f, 0.0f), vec2(0.0f, -8.0f), 18.0f);
	assert(LeadDir.y < -0.1f && LeadDir.x > 0.5f); // leads upward moving target

	const vec2 GrenadeDir = TeeSolveGrenadeAim(vec2(0.0f, 0.0f), vec2(360.0f, 0.0f), vec2(0.0f, 0.0f), 15.5f, 0.36f);
	assert(GrenadeDir.y < -0.15f && GrenadeDir.x > 0.5f); // arcs upward against gravity

	// 5. Boss Tee dynamic weapon switching covers all 6 Teeworlds weapons
	assert(TeeBossChooseWeapon(70.0f, true, false, true, 0, 0) == TEE_WEAPON_HAMMER);
	assert(TeeBossChooseWeapon(220.0f, true, false, true, 0, 0) == TEE_WEAPON_NINJA);
	assert(TeeBossChooseWeapon(200.0f, true, false, false, 0, 1) == TEE_WEAPON_SHOTGUN);
	assert(TeeBossChooseWeapon(200.0f, true, false, false, 0, 0) == TEE_WEAPON_GUN);
	assert(TeeBossChooseWeapon(420.0f, false, false, false, 0, 0) == TEE_WEAPON_GRENADE);
	assert(TeeBossChooseWeapon(540.0f, true, false, false, 0, 1) == TEE_WEAPON_RIFLE);

	// 6. Exact Teeworlds animation keyframes (ANIM_BASE + WALK / HAMMER_SWING / NINJA_SWING)
	STeeAnimState Idle;
	Idle.SetIdle();
	assert(Idle.m_Body.m_Y == -4.0f);
	assert(Idle.m_BackFoot.m_X < 0.0f && Idle.m_FrontFoot.m_X > 0.0f);
	STeeAnimState Walk;
	Walk.SetBase();
	Walk.AddWalk(0.2f, 1.0f);
	assert(Walk.m_Body.m_Y < -4.0f);
	STeeAnimState Swing;
	Swing.SetBase();
	Swing.AddHammerSwing(0.4f, 1.0f);
	assert(Swing.m_Attach.m_Angle > 0.2f);
	STeeAnimState Ninja;
	Ninja.SetBase();
	Ninja.AddNinjaSwing(0.42f, 1.0f);
	assert(Ninja.m_Attach.m_Angle >= 0.39f);

	// 7. Standalone random "Purge the Tees" Invasion quest rules (after floor 20)
	assert(QUEST_PURGE_TEES == 14);
	assert(InvasionEnemyBudget(INV_BUDGET_PURGE_TEES, 21, 1, INVASION_THEME_STANDARD_WAVE, 1.0f) >= 6);
	assert(!InvasionAllowsPurgeTees(10, INVASION_THEME_STANDARD_WAVE));
	assert(!InvasionAllowsPurgeTees(20, INVASION_THEME_STANDARD_WAVE));
	assert(InvasionAllowsPurgeTees(21, INVASION_THEME_STANDARD_WAVE));
	assert(!InvasionAllowsPurgeTees(20, INVASION_THEME_BOSS_ASSAULT));
	assert(!InvasionAllowsPurgeTees(30, INVASION_THEME_PURGE));

	printf("tee_enemy & boss_tee tests passed\n");
	return 0;
}
