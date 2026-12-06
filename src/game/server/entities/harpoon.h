#ifndef GAME_SERVER_ENTITIES_HARPOON_H
#define GAME_SERVER_ENTITIES_HARPOON_H

#include <game/server/entity.h>
#include <game/weapons/weapon_catalog.h>

class CHarpoonBolt : public CEntity
{
  public:
	CHarpoonBolt(CGameWorld *pGameWorld, int Owner, vec2 Origin, vec2 Dir, const CWeaponSpec &Spec);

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
	vec2 m_Dir;
	int m_State;
	int m_HookedCharID;
	int m_StartTick;
	int m_AnchorTicks;
	int m_RetractTicks;
	vec2 m_RetractStartPos;

	void BeginRetract();
};

#endif
