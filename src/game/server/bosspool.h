#include <game/industrial_boss.h>
#ifndef GAME_SERVER_BOSSPOOL_H
#define GAME_SERVER_BOSSPOOL_H

#include <base/vmath.h>
#include <generated/protocol.h>
#include <game/weapons/weapon_catalog.h>

class CGameWorld;
class CDroid;

inline bool IsBossDroidType(int Type)
{
	return Type == DROIDTYPE_BOSSCRAWLER || Type == DROIDTYPE_BOSSSTAR || Type == DROIDTYPE_BOSSWALKER ||
		   Type == DROIDTYPE_BOSSSPLITTER || Type == DROIDTYPE_BOSSWARDEN || Type == DROIDTYPE_BOSSANGLER || Type == DROIDTYPE_BOSSWORM || Type == DROIDTYPE_BOSSTEE || IsIndustrialBoss(Type);
}

// Saws, barrels, mines and acid are map props. Turret shots stay Building-kind too, so those types are not listed.
inline bool BossIgnoresMapObject(int DroidType, const CAttackSource &Source)
{
	if(!IsBossDroidType(DroidType))
		return false;
	if(Source.m_Kind == EAttackSourceKind::World)
		return Source.m_Type == DAMAGETYPE_FLUID || Source.m_Type == WEAPON_ACID;
	if(Source.m_Kind != EAttackSourceKind::Building)
		return false;
	switch(Source.m_Type)
	{
	case BUILDING_SAWBLADE:
	case BUILDING_MINE1:
	case BUILDING_MINE2:
	case BUILDING_BARREL:
	case BUILDING_BARREL2:
	case BUILDING_BARREL3:
	case BUILDING_POWERBARREL:
	case BUILDING_POWERBARREL2:
	case BUILDING_FLAMETRAP:
	case BUILDING_LAZER:
	case BUILDING_LIGHTNINGWALL:
	case BUILDING_LIGHTNINGWALL2:
	case BUILDING_REACTOR:
	case BUILDING_REACTOR_DESTROYED:
		return true;
	default:
		return false;
	}
}

// Depth unlocks more boss kinds (Invasion level / Horde wave).
int SelectBossType(int Depth);

// Pick a settled boss position from regular enemy spawn markers. The selected
// position has room for the largest boss body and a short movement lane.
bool FindBossSpawnPosition(
	CGameWorld *pWorld, const vec2 *pSpawnPoints, int NumSpawnPoints, int *pRotation, vec2 *pOutPos);

// Construct one droid. Unknown types, including BossWalker, return 0.
CDroid *SpawnDroid(CGameWorld *pWorld, vec2 Pos, int Type);

// Spawn one boss at Pos. TypeHint < 0 => random from pool.
CDroid *SpawnBoss(CGameWorld *pWorld, vec2 Pos, int Depth = 1, int TypeHint = -1);
CDroid *SpawnSpecialist(CGameWorld *pWorld, vec2 Pos, int Type);

// Shared threat accounting. Boss values are exposed for threat budgets,
// but bosses are never selected by ordinary-batch replacement.
int DroidThreatCost(int Type);

// Music-threat weight of a droid type for the dynamic music system. Kept
// separate from DroidThreatCost (spawn budget); audio feedback uses its own
// scale.
float DroidSoundThreat(int Type);

struct SThreatBudgetResult
{
	int m_ThreatSpent;
	int m_EntitiesSpawned;
};

// Replaces part of an ordinary-enemy batch with specialists. One ordinary
// enemy is one threat point; specialists cost 2 to 4 points but occupy only
// one of the batch's original concurrent slots.
// ThreatDivisor: spend OrdinaryThreat/ThreatDivisor on specialists (default 4 => ~25%).
// Small batches that cannot afford the specialist cost spawn none.
SThreatBudgetResult SpawnThreatBudgetSpecialists(CGameWorld *pWorld,
												 const vec2 *pSpawnPoints,
												 int NumSpawnPoints,
												 int *pRotation,
												 int Depth,
												 int OrdinaryThreat,
												 int MaxEntities,
												 int ThreatDivisor = 4);

int CountAliveSpecialists(CGameWorld *pWorld);

int CountAliveBosses(CGameWorld *pWorld);

#endif
