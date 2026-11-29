#ifndef GAME_SERVER_ENTITIES_DROID_MECHWORM_H
#define GAME_SERVER_ENTITIES_DROID_MECHWORM_H

#include <game/mech_worm.h>
#include "droid.h"

// Terraria-style digger: tunnels through solid ground toward its prey, bursts out at an angle, bites,
// falls back in and circles round. Only the head is simulated; the body follows the head's trail.
class CMechWorm : public CDroid
{
  public:
	CMechWorm(CGameWorld *pGameWorld, vec2 Pos, int Type);

	virtual void Reset();
	virtual void Tick();
	virtual void TickPaused();
	virtual void Snap(int SnappingClient);

	void TakeDamage(vec2 Force, int Dmg, const CAttackSource &Source, vec2 Pos) override;
	bool HitSegment(vec2 Pos0, vec2 Pos1, float Radius, vec2 *pAt) override;

	void DebugState(char *pBuffer, int Size);

  private:
	class CCharacter *FindPrey();
	void Move(bool Steer);
	void HurtContacts();
	void TickDeath();
	int Phase() const;
	vec2 Mouth() const;

	const CMechWormKind &m_Kind;
	CMechWormTrail m_Trail;
	CMechWormBrain m_Brain;
	vec2 m_aPiece[MECHWORM_MAX_PIECES]; // body segments, then the tail
	int m_Alive; // pieces still attached (tail first to go when it dies)
	bool m_Underground;
	int m_BiteTick;
	int m_aHurtTick[MAX_CHARACTERS];
};

#endif
