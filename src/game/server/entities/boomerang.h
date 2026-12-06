#ifndef GAME_SERVER_ENTITIES_BOOMERANG_H
#define GAME_SERVER_ENTITIES_BOOMERANG_H

#include <game/server/entity.h>
#include <game/weapons/weapon_catalog.h>

class CBoomerang : public CEntity
{
  public:
	CBoomerang(CGameWorld *pGameWorld, int Owner, vec2 Origin, vec2 AimDir, float ChargePower, const CWeaponSpec &Spec);

	virtual void Reset() override;
	virtual void Tick() override;
	virtual void Snap(int SnappingClient) override;

	int Owner() const { return m_Owner; }
	static bool OwnerHasActive(CGameWorld *pWorld, int Owner);

  private:
	int m_Owner;
	int m_Team;
	bool m_OwnerIsBot;
	CWeaponSpec m_Spec;
	vec2 m_Origin;
	vec2 m_AimDir;
	vec2 m_Vel;
	float m_Range;
	float m_TotalTicks;
	float m_ElapsedTicks;
	int m_Damage;
	int m_StartTick;
	int m_LifeTicks;
	bool m_Returning;
	uint64_t m_OutboundHitMask;
	uint64_t m_ReturnHitMask;
};

#endif
