#ifndef GAME_SERVER_ENTITIES_WEAPON_H
#define GAME_SERVER_ENTITIES_WEAPON_H

#include <game/server/entity.h>
#include <game/weapons/weapon_catalog.h>
#include <game/weapons/weapon_script_runtime.h>

class CWeapon : public CEntity, public IWeaponScriptHost
{
	friend class CWeaponBehaviorExecutor;

  public:
	static const int ms_PhysSize = 14;
	CWeapon(CGameWorld *pGameWorld, const CWeaponSpec &Spec);

	virtual void Reset();
	virtual void Tick();
	virtual void TickPaused();
	virtual void Snap(int SnappingClient);
	virtual void CreateProjectile();

	virtual void SurvivalReset();

	const CWeaponSpec &GetWeaponSpec() const { return m_WeaponSpec; }
	const CResolvedWeaponProfile &GetWeaponProfile() const { return m_WeaponProfile; }
	const int GetPowerLevel() { return m_PowerLevel; }
	const int GetOwner() { return m_Owner; }

	void OnOwnerDeath(bool IsActive);

	void ReduceAmmo(int Amount);
	void IncreaseAmmo(int Amount);

	void Clear();

	bool Fire(float *pKnockback = 0);

	bool Activate();

	bool Throw();
	bool Charge();
	bool ReleaseCharge(float *pKnockback = 0);
	int GetCharge();

	bool Drop();
	bool CanSwitch();
	bool CanFireNow() const { return m_CanFire && m_ReloadTimer <= 0 && (!m_UseAmmo || m_Ammo > 0); }
	int ReloadTicksRemaining() const { return max(0, m_ReloadTimer); }
	bool AddClip();

	void UpdateStats();

	void SetOwner(int CID);

	void SetCharge(int Charge);
	void SetPos(vec2 Pos, vec2 Vel, vec2 Direction, float Radius);

	bool FullAuto() const { return m_FullAuto; }

	bool UsesAmmo() const { return m_MaxAmmo > 0 ? true : false; }
	int GetAmmo() const { return m_Ammo; }

	int Reflect();

	bool Overcharge();
	bool Supercharge();
	bool Upgrade();

	void SetTurret(bool TurretBit = true);

	int ScriptStateGet(int Index) const override;
	void ScriptStateSet(int Index, int Value) override;
	uint32_t ScriptRandom() override;
	bool ScriptCommand(const CWeaponScriptCommand &Command) override;
	uint32_t ScriptRandomState() const { return m_ScriptRandomState; }

	int m_Ammo;
	int m_MaxAmmo;
	int m_PowerLevel;
	bool m_Disabled; // for dropping shurikens safely

	void OnPlayerPick();
	void Deactivate();
	void ResetReloadTimer() { m_ReloadTimer = 0; }
	void SetReloadTimer(int Ticks) { m_ReloadTimer = max(0, Ticks); }
	void AddAmmo(int Amount)
	{
		if(m_MaxAmmo > 0)
			m_Ammo = clamp(m_Ammo + Amount, 0, m_MaxAmmo);
	}

	int m_DestructionTick;
	bool m_InfiniteAmmo;

  protected:
	vec2 m_Vel;
	vec2 m_Direction;

	int m_MaxLevel;

	bool m_Stuck;

	bool m_Released;

	void Move();

	bool m_IsTurret;

	int m_BurstCount;
	int m_BurstMax;

	CWeaponSpec m_WeaponSpec;
	CResolvedWeaponProfile m_WeaponProfile;
	int m_ReloadTimer;
	int m_BurstReloadTimer;
	float m_RogueliteCooldownCarry;
	bool m_FullAuto;
	int m_Owner;

	int m_AttackTick;
	int m_TriggerTick;
	int m_TriggerCount;
	int m_StrikeCharge;

	void Trigger();

	int m_Charge;
	bool m_ChargeLocked;

	int m_FireSound;
	int m_FireSound2;
	bool m_CanFire;
	float m_FireRate;
	float m_KnockBack;

	bool m_UseAmmo;

	int m_ChargeSoundTimer;

	// for rendering thrown weapon
	float m_Angle;
	float m_AngleForce;

  private:
	bool ScriptSpawn(const CWeaponScriptSpawn &Spawn);
	void ScriptVisual(int Kind, int Value);
	bool IsStatic() const { return m_WeaponProfile.m_Definition.m_Kind == EWeaponDefinitionKind::Static; }
	bool IsModular() const { return m_WeaponProfile.m_Definition.m_Kind == EWeaponDefinitionKind::Modular; }
	int StaticType() const { return IsStatic() ? m_WeaponProfile.m_Definition.m_StaticType : -1; }
	int Part1() const { return IsModular() ? m_WeaponProfile.m_Definition.m_Part1 : 0; }

	int m_LastNoAmmoSound;
	int m_aScriptState[8];
	uint32_t m_ScriptRandomState;

	void SelfDestruct();

	int m_BombDisarmCounter;
	int m_BombCounter;
	int m_BombResetTick;

	int m_SkipPickTick;
};

#endif
