#ifndef GAME_SERVER_ENTITIES_DROID_TEE_H
#define GAME_SERVER_ENTITIES_DROID_TEE_H

#include <game/tee_enemy.h>
#include "droid.h"

class CCharacter;

// Classic Teeworlds Tee enemy (DROIDTYPE_TEE) & Boss Tee (DROIDTYPE_BOSSTEE) for Invasion mode.
class CTeeEnemy : public CDroid
{
  public:
	CTeeEnemy(CGameWorld *pGameWorld, vec2 Pos, int Type = DROIDTYPE_TEE, int ForcedWeapon = -1);
	virtual ~CTeeEnemy();

	virtual void Reset() override;
	virtual void Tick() override;
	virtual void Snap(int SnappingClient) override;
	virtual void TakeDamage(vec2 Force, int Dmg, const CAttackSource &Source, vec2 Pos) override;

	bool IsBoss() const { return m_Type == DROIDTYPE_BOSSTEE; }
	int Phase() const;
	void DebugState(char *pBuffer, int Size) const;

  private:
	static constexpr int MAX_SHOTS = 24;

	struct STeeShot
	{
		int m_ID;
		int m_Kind; // TEE_SHOT_GUN, TEE_SHOT_SHOTGUN, TEE_SHOT_GRENADE
		vec2 m_Pos;
		vec2 m_Vel;
		float m_Gravity;
		int m_Damage;
		int m_Life;
	};

	STeeShot m_aShots[MAX_SHOTS];
	int m_ForcedWeapon;
	int m_PrimaryWeapon;
	int m_Weapon;
	int m_Skin;
	int m_Emote;
	int m_EmoteStopTick;

	vec2 m_AimDir;
	bool m_Grounded;
	int m_AirJumpsUsed;

	// Grappling hook state
	int m_HookState;
	vec2 m_HookPos;
	vec2 m_HookDir;
	int m_HookTick;
	int m_HookedPlayer;
	int m_HookCooldown;

	// Ninja Katana dash state
	int m_NinjaDashTicks;
	int m_NinjaCooldown;
	int m_NinjaComboLeft;
	vec2 m_NinjaDashDir;
	bool m_aNinjaHit[MAX_CLIENTS];

	// CSTT / Ninslash-style fair AI state (reaction delay, burst pauses, hit shock, aim lag)
	int m_WeaponSwitchTick;
	int m_WeaponRoll;
	int m_JumpCooldown;
	int m_StrafeDir;
	int m_StrafeSwitchTick;
	int m_ReactionTicks;
	int m_ShockTimer;
	int m_BurstShotsLeft;
	int m_LastPainSoundTick;
	bool m_HadSight;

	const STeeProfile &Profile() const { return TeeProfile(IsBoss()); }

	void RemoveShot(int Index);
	void ClearShots();
	void AddShot(vec2 Pos, vec2 Vel, int Kind, float Gravity, int Damage, int Life);
	void TickShots();
	void ExplodeGrenade(vec2 Pos, int Damage);

	CCharacter *FindNearestPlayer(float MaxDist);
	bool FindLaserBounceAim(vec2 TargetPos, vec2 *pOutDir);
	bool FindHookSlingDir(vec2 TargetPos, int MoveDir, vec2 *pOutDir);
	void SetEmote(int Emote, int DurationTicks);
	void ReleaseHook();
	void LaunchHook(vec2 Dir);
	void TickHook();
	void StartNinjaDash(vec2 Dir);
	void TickNinjaDash();
	void TickPhysics(int InputDir, bool WantJump);
	void FireActiveWeapon(CCharacter *pTarget, bool HasSight);
};

#endif
