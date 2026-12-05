#ifndef GAME_SERVER_ENTITIES_BUILDING_H
#define GAME_SERVER_ENTITIES_BUILDING_H

#include <game/server/entity.h>
#include <game/weapons/weapon_catalog.h>

const int BuildingPhysSize = 32;
const int TurretPhysSize = 32;
const int TeslacoilPhysSize = 36;
const int SawbladePhysSize = 32;
const int MinePhysSize = 6;
const int BarrelPhysSize = 28;
const int LazerPhysSize = 10;
const int PowerupperPhysSize = 10;
const int BasePhysSize = 10;
const int StandPhysSize = 20;
const int LightningWallPhysSize = 20;
const int FlametrapPhysSize = 20;
const int SwitchPhysSize = 10;
const int DoorPhysSize = 40;
const int ReactorPhysSize = 50;
const int JumppadPhysSize = 60;
const int GeneratorPhysSize = 50;

class CBuilding : public CEntity
{
  public:
	CBuilding(CGameWorld *pGameWorld, vec2 Pos, int Type, int Team);

	virtual void Reset();
	virtual void Tick();
	virtual void SurvivalReset();
	virtual void TickPaused();
	virtual void Snap(int SnappingClient);

	virtual CWeaponSpec GetItem(int Slot) { return {}; }

	virtual void ClearItem(int Slot) {}

	int m_Type;
	int m_Team;
	int m_Life;
	int m_MaxLife;

	bool Repair(int Amount = 10);

	int m_aStatus[NUM_BSTATUS];
	int m_Status;

	bool m_Collision;
	// Runtime-generated Roam traps hurt players but must never become a solid
	// plug in a narrow race corridor. Persisted through block unload/reload.
	bool m_NonBlockingHazard;

	vec2 m_Center;

	bool m_Mirror;

	bool m_CanMove;
	bool m_Moving;
	vec2 m_Vel;

	void Move();
	void DoFallCheck();

	int m_DamageOwner;
	int m_DeathTimer;
	int m_PveBuilder;
	int m_PveKitCost;
	bool m_PveRefunded;
	bool m_PveSwitchActive;
	bool m_PveReactorObjective;
	bool m_PveTransient;
	int m_SwitchHoldTicks;

	bool m_DestructionTriggered;

	bool Jumppad();
	void Trigger();
	void SetPveSwitchActive(bool Active);
	void SetPveReactorObjective(bool Active, int MaxLife = 0);
	void SetPveTransient(bool Transient) { m_PveTransient = Transient; }
	using CEntity::TakeDamage;
	virtual void TakeDamage(int Damage, const CAttackSource &Source, vec2 Force = vec2(0, 0));
	virtual void TriggerDestroy();
	void RefundPveKit();

	vec2 m_DamagePos;

  protected:
	void UpdateStatus();
	float m_Bounciness;
	bool m_AttachOnFall;
	bool m_DestroyOnFall;

	int m_TriggerTimer;
	vec2 m_BoxSize;

  private:
	int m_SetTimer;

	// lightning wall
	void CreateLightningWallTop();
	int m_Height;
	int m_LightningBlockCheckTick;
};

#endif
