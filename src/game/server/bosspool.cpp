#include <base/system.h>
#include <base/math.h>
#include <engine/shared/config.h>

#include <game/collision.h>
#include <game/server/gamecontext.h>
#include <game/server/gameworld.h>
#include <game/server/entities/droid.h>
#include <game/server/entities/droid_walker.h>
#include <game/server/entities/droid_star.h>
#include <game/server/entities/droid_crawler.h>
#include <game/server/entities/droid_bosscrawler.h>
#include <game/server/entities/droid_bossstar.h>
#include <game/server/entities/droid_bosswalker.h>
#include <game/server/entities/droid_bosssplitter.h>
#include <game/server/entities/droid_foundrywarden.h>
#include <game/server/entities/droid_abyssangler.h>
#include <game/server/entities/droid_cyclonecrawler.h>
#include <game/server/entities/droid_kamikazestar.h>
#include <game/server/entities/droid_mendercrawler.h>
#include <game/server/entities/droid_railstar.h>
#include <game/server/entities/droid_siegebreakercrawler.h>
#include <game/server/entities/droid_splitcrawler.h>
#include <game/server/entities/droid_stalkercrawler.h>
#include <game/server/entities/droid_tempeststar.h>
#include <game/server/entities/droid_teslastar.h>

#include "bosspool.h"
#include <game/server/entities/droid_industrial.h>
#include <game/server/entities/droid_skittermatriarch.h>
#include <game/server/entities/droid_bastionstrider.h>
#include <game/server/entities/droid_stormseraph.h>
#include <game/server/entities/droid_siegemonolith.h>
#include <game/server/entities/droid_mechworm.h>
#include <game/server/entities/droid_tee.h>

namespace
{
// BossStar uses the largest live collision box. Keep a full tile of room
// around it so the boss can move after spawning without clipping the room.
const vec2 s_BossCollisionSize(160.0f, 160.0f);
const vec2 s_BossClearanceSize(192.0f, 192.0f);

bool TryBossLanding(CGameWorld *pWorld, vec2 Probe, vec2 *pOutPos)
{
	if(!pWorld || !pWorld->GameServer() || !pOutPos)
		return false;

	CCollision *pCollision = pWorld->GameServer()->Collision();
	const float WorldWidth = pCollision->GetWidth() * 32.0f;
	const float WorldHeight = pCollision->GetHeight() * 32.0f;
	if(Probe.x < 128.0f || Probe.x > WorldWidth - 128.0f || Probe.y < 32.0f || Probe.y > WorldHeight - 64.0f)
		return false;

	vec2 BeforeFloor;
	if(!pCollision->IntersectLine(Probe, Probe + vec2(0.0f, 448.0f), 0, &BeforeFloor, false, true))
		return false;

	const float HalfHeight = s_BossCollisionSize.y * 0.5f;
	const vec2 Landing(BeforeFloor.x, BeforeFloor.y - HalfHeight - 3.0f);
	const vec2 ClearanceOffset(0.0f, (s_BossCollisionSize.y - s_BossClearanceSize.y) * 0.5f);
	if(Landing.y + ClearanceOffset.y < s_BossClearanceSize.y * 0.5f ||
	   Landing.y + ClearanceOffset.y > WorldHeight - s_BossClearanceSize.y * 0.5f)
		return false;

	// The center and both side positions must fit. Together they reserve a
	// movement lane instead of accepting a body-sized pocket.
	static const float s_aMovementOffsets[] = {-64.0f, 0.0f, 64.0f};
	for(float Offset : s_aMovementOffsets)
	{
		const vec2 TestPos = Landing + vec2(Offset, 0.0f) + ClearanceOffset;
		if(pCollision->TestBox(TestPos, s_BossClearanceSize))
			return false;
		if(pCollision->IsInFluid(TestPos.x, TestPos.y) ||
		   pCollision->IsInFluid(TestPos.x, TestPos.y + HalfHeight - 4.0f))
			return false;
	}

	*pOutPos = Landing;
	return true;
}
} // namespace

int SelectBossType(int Depth)
{
	int Types[4];
	int Count = 0;
	Types[Count++] = DROIDTYPE_BOSSCRAWLER;
	if(Depth >= 5)
		Types[Count++] = DROIDTYPE_BOSSSTAR;
	if(Depth >= 8) // I like this one so... Uuu
		Types[Count++] = DROIDTYPE_BOSSSPLITTER;
	if(Depth >= 10)
		Types[Count++] = DROIDTYPE_BOSSWORM;
	return Types[irandom(Count)];
}

bool FindBossSpawnPosition(
	CGameWorld *pWorld, const vec2 *pSpawnPoints, int NumSpawnPoints, int *pRotation, vec2 *pOutPos)
{
	if(!pWorld || !pSpawnPoints || NumSpawnPoints <= 0 || !pOutPos)
		return false;

	const int Start = pRotation ? (*pRotation + 1 + NumSpawnPoints) % NumSpawnPoints : 0;
	static const float s_aHorizontalOffsets[] = {0.0f, -64.0f, 64.0f, -128.0f, 128.0f, -192.0f, 192.0f};
	static const float s_aVerticalOffsets[] = {-100.0f, -36.0f, -164.0f};
	for(int Attempt = 0; Attempt < NumSpawnPoints; Attempt++)
	{
		const int Index = (Start + Attempt) % NumSpawnPoints;
		for(float VerticalOffset : s_aVerticalOffsets)
		{
			for(float HorizontalOffset : s_aHorizontalOffsets)
			{
				const vec2 Probe = pSpawnPoints[Index] + vec2(HorizontalOffset, VerticalOffset);
				if(!TryBossLanding(pWorld, Probe, pOutPos))
					continue;
				if(pRotation)
					*pRotation = Index;
				return true;
			}
		}
	}
	return false;
}

CDroid *SpawnDroid(CGameWorld *pWorld, vec2 Pos, int Type)
{
	switch(Type)
	{
		case DROIDTYPE_WALKER: return new CWalker(pWorld, Pos);
		case DROIDTYPE_STAR: return new CStar(pWorld, Pos);
		case DROIDTYPE_CRAWLER: return new CCrawler(pWorld, Pos);
		case DROIDTYPE_BOSSCRAWLER: return new CBossCrawler(pWorld, Pos);
		case DROIDTYPE_BOSSSTAR: return new CBossStar(pWorld, Pos);
		case DROIDTYPE_BOSSSPLITTER: return new CBossSplitter(pWorld, Pos);
		case DROIDTYPE_BOSSWARDEN: return new CFoundryWarden(pWorld, Pos);
		case DROIDTYPE_BOSSANGLER: return new CAbyssAngler(pWorld, Pos);
		case DROIDTYPE_BOSSRAIL: return new CSkitterMatriarch(pWorld, Pos);
		case DROIDTYPE_BOSSBULKHEAD: return new CBastionStrider(pWorld, Pos);
		case DROIDTYPE_BOSSARC: return new CStormSeraph(pWorld, Pos);
		case DROIDTYPE_BOSSVAULT: return new CSiegeMonolith(pWorld, Pos);
		case DROIDTYPE_SIEGEBREAKERCRAWLER: return new CSiegeBreakerCrawler(pWorld, Pos);
		case DROIDTYPE_TEMPESTSTAR: return new CTempestStar(pWorld, Pos);
		case DROIDTYPE_SPLITCRAWLER: return new CSplitCrawler(pWorld, Pos);
		case DROIDTYPE_KAMIKAZESTAR: return new CKamikazeStar(pWorld, Pos);
		case DROIDTYPE_RAILSTAR: return new CRailstar(pWorld, Pos);
		case DROIDTYPE_MENDERCRAWLER: return new CMenderCrawler(pWorld, Pos);
		case DROIDTYPE_STALKERCRAWLER: return new CStalkerCrawler(pWorld, Pos);
		case DROIDTYPE_TESLASTAR: return new CTeslaStar(pWorld, Pos);
		case DROIDTYPE_CYCLONECRAWLER: return new CCycloneCrawler(pWorld, Pos);
		case DROIDTYPE_MECHWORM:
		case DROIDTYPE_BOSSWORM: return new CMechWorm(pWorld, Pos, Type);
		case DROIDTYPE_TEE:
		case DROIDTYPE_BOSSTEE: return new CTeeEnemy(pWorld, Pos, Type);
		default: return 0;
	}
}

CDroid *SpawnBoss(CGameWorld *pWorld, vec2 Pos, int Depth, int TypeHint)
{
	// Never allow a legacy fallback point to put a boss inside map geometry.
	vec2 SafePos;
	if(!TryBossLanding(pWorld, Pos, &SafePos))
	{
		dbg_msg("boss", "refused unsafe spawn at (%.0f,%.0f)", Pos.x, Pos.y);
		return 0;
	}
	Pos = SafePos;

	int Type = TypeHint;
	if(Type < 0 || !IsBossDroidType(Type))
		Type = SelectBossType(Depth);

	if(Type != DROIDTYPE_BOSSSTAR && Type != DROIDTYPE_BOSSSPLITTER && Type != DROIDTYPE_BOSSWARDEN &&
	   Type != DROIDTYPE_BOSSANGLER && Type != DROIDTYPE_BOSSWORM && Type != DROIDTYPE_BOSSTEE && !IsIndustrialBoss(Type))
		Type = DROIDTYPE_BOSSCRAWLER;
	return SpawnDroid(pWorld, Pos, Type);
}

CDroid *SpawnSpecialist(CGameWorld *pWorld, vec2 Pos, int Type)
{
	switch(Type)
	{
		case DROIDTYPE_SIEGEBREAKERCRAWLER:
		case DROIDTYPE_TEMPESTSTAR:
		case DROIDTYPE_SPLITCRAWLER:
		case DROIDTYPE_KAMIKAZESTAR:
		case DROIDTYPE_RAILSTAR:
		case DROIDTYPE_MENDERCRAWLER:
		case DROIDTYPE_STALKERCRAWLER:
		case DROIDTYPE_TESLASTAR:
		case DROIDTYPE_CYCLONECRAWLER:
		case DROIDTYPE_MECHWORM:
		case DROIDTYPE_TEE:
			return SpawnDroid(pWorld, Pos, Type);
		default: return 0;
	}
}

int DroidThreatCost(int Type)
{
	switch(Type)
	{
		case DROIDTYPE_SPLITCRAWLER:
		case DROIDTYPE_KAMIKAZESTAR:
		case DROIDTYPE_TEE:
			return 2;
		case DROIDTYPE_SIEGEBREAKERCRAWLER:
		case DROIDTYPE_TEMPESTSTAR:
		case DROIDTYPE_MENDERCRAWLER:
		case DROIDTYPE_STALKERCRAWLER:
			return 3;
		case DROIDTYPE_RAILSTAR:
		case DROIDTYPE_TESLASTAR:
		case DROIDTYPE_CYCLONECRAWLER:
		case DROIDTYPE_MECHWORM:
			return 4;
		default:
			return 1;
	}
}

float DroidSoundThreat(int Type)
{
	switch(Type)
	{
		case DROIDTYPE_WALKER: return 2.5f;
		case DROIDTYPE_STAR: return 2.0f;
		case DROIDTYPE_CRAWLER: return 1.5f;
		case DROIDTYPE_BOSSCRAWLER: return 6.0f;
		case DROIDTYPE_BOSSSTAR: return 7.5f;
		case DROIDTYPE_BOSSWALKER: return 7.5f;
		case DROIDTYPE_BOSSSPLITTER: return 8.0f;
		case DROIDTYPE_BOSSWARDEN: return 8.5f;
		case DROIDTYPE_BOSSANGLER: return 8.5f;
        case DROIDTYPE_BOSSRAIL: case DROIDTYPE_BOSSBULKHEAD: case DROIDTYPE_BOSSARC: case DROIDTYPE_BOSSVAULT: return 9.0f;
		case DROIDTYPE_SPLITCRAWLER:
		case DROIDTYPE_KAMIKAZESTAR:
			return 2.0f;
		case DROIDTYPE_SIEGEBREAKERCRAWLER:
		case DROIDTYPE_TEMPESTSTAR:
		case DROIDTYPE_MENDERCRAWLER:
		case DROIDTYPE_STALKERCRAWLER:
		case DROIDTYPE_TEE:
			return 2.5f;
		case DROIDTYPE_RAILSTAR:
		case DROIDTYPE_TESLASTAR:
		case DROIDTYPE_CYCLONECRAWLER:
		case DROIDTYPE_MECHWORM:
			return 3.0f;
		case DROIDTYPE_BOSSWORM: return 9.0f;
		case DROIDTYPE_BOSSTEE: return 8.5f;
		default: return 1.0f;
	}
}

SThreatBudgetResult SpawnThreatBudgetSpecialists(CGameWorld *pWorld,
												 const vec2 *pSpawnPoints,
												 int NumSpawnPoints,
												 int *pRotation,
												 int Depth,
												 int OrdinaryThreat,
												 int MaxEntities,
												 int ThreatDivisor)
{
	SThreatBudgetResult Result = {0, 0};
	if(!pWorld || !pSpawnPoints || NumSpawnPoints <= 0 || OrdinaryThreat < 2 || MaxEntities <= 0 || Depth <= 10)
		return Result;

	ThreatDivisor = max(1, ThreatDivisor);
	// Gradual Tee introduction after floor 10 (1 Tee on floors 11-14, up to 2 on floors 15-20),
	// then standard specialist budget from floor 21+.
	const int SpendLimit = Depth < 21
		? min(OrdinaryThreat, Depth < 15 ? 2 : 4)
		: min(OrdinaryThreat, max(2, OrdinaryThreat / ThreatDivisor));
	while(Result.m_EntitiesSpawned < MaxEntities && Result.m_ThreatSpent + 2 <= SpendLimit)
	{
		int aTypes[12];
		int NumTypes = 0;
		aTypes[NumTypes++] = DROIDTYPE_TEE;
		if(Depth >= 21)
		{
			aTypes[NumTypes++] = DROIDTYPE_SIEGEBREAKERCRAWLER;
			aTypes[NumTypes++] = DROIDTYPE_SPLITCRAWLER;
		}
		if(Depth >= 23)
		{
			aTypes[NumTypes++] = DROIDTYPE_TEMPESTSTAR;
			aTypes[NumTypes++] = DROIDTYPE_MENDERCRAWLER;
		}
		if(Depth >= 25)
		{
			aTypes[NumTypes++] = DROIDTYPE_KAMIKAZESTAR;
			aTypes[NumTypes++] = DROIDTYPE_STALKERCRAWLER;
			aTypes[NumTypes++] = DROIDTYPE_MECHWORM;
		}
		if(Depth >= 27)
		{
			aTypes[NumTypes++] = DROIDTYPE_RAILSTAR;
			aTypes[NumTypes++] = DROIDTYPE_TESLASTAR;
			aTypes[NumTypes++] = DROIDTYPE_CYCLONECRAWLER;
		}

		const int Type = aTypes[irandom(NumTypes)];
		const int Cost = DroidThreatCost(Type);
		if(Result.m_ThreatSpent + Cost > SpendLimit)
			break;

		const int Index = pRotation ? (*pRotation + 1 + NumSpawnPoints) % NumSpawnPoints :
			Result.m_EntitiesSpawned % NumSpawnPoints;
		if(pRotation)
			*pRotation = Index;
		if(!SpawnSpecialist(pWorld, pSpawnPoints[Index] + vec2(0.0f, -100.0f), Type))
			break;
		Result.m_ThreatSpent += Cost;
		Result.m_EntitiesSpawned++;
	}
	return Result;
}

int CountAliveSpecialists(CGameWorld *pWorld)
{
	if(!pWorld)
		return 0;
	int Specialists = 0;
	for(CEntity *pEnt = pWorld->FindFirst(CGameWorld::ENTTYPE_DROID); pEnt; pEnt = pEnt->TypeNext())
	{
		CDroid *pDroid = static_cast<CDroid *>(pEnt);
		if(pDroid->m_Health > 0 && DroidThreatCost(pDroid->m_Type) >= 2)
			Specialists++;
	}
	return Specialists;
}

int CountAliveBosses(CGameWorld *pWorld)
{
	if(!pWorld)
		return 0;
	// Industrial corpses remain encounter participants until their death animation
	// and loot release finish. Do not advance the objective on the lethal hit.
	int Bosses = 0;
	for(CEntity *pEnt = pWorld->FindFirst(CGameWorld::ENTTYPE_DROID); pEnt; pEnt = pEnt->TypeNext())
	{
		CDroid *pDroid = static_cast<CDroid *>(pEnt);
		if(IsBossDroidType(pDroid->m_Type) && (pDroid->m_Health > 0 || IsIndustrialBoss(pDroid->m_Type)))
			Bosses++;
	}
	return Bosses;
}
