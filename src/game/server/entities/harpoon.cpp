#include <generated/protocol.h>
#include <game/special_weapons.h>
#include <game/server/gamecontext.h>
#include <game/server/gamecontroller.h>
#include "character.h"
#include "droid.h"
#include "harpoon.h"
#include "weapon.h"

CHarpoonBolt::CHarpoonBolt(CGameWorld *pGameWorld, int Owner, vec2 Origin, vec2 Dir, const CWeaponSpec &Spec) :
	CEntity(pGameWorld, CGameWorld::ENTTYPE_WEAPONSHOT),
	m_Owner(Owner),
	m_Team(0),
	m_OwnerIsBot(false),
	m_Spec(Spec),
	m_Origin(Origin),
	m_Dir(length(Dir) > 0.001f ? normalize(Dir) : vec2(1.0f, 0.0f)),
	m_State(HARPOON_FLYING),
	m_HookedCharID(-1),
	m_StartTick(Server()->Tick()),
	m_AnchorTicks(0),
	m_RetractTicks(0),
	m_RetractStartPos(Origin)
{
	m_Pos = Origin;
	if(CCharacter *pChr = GameServer()->GetPlayerChar(Owner))
	{
		m_Team = pChr->GetTeam();
		m_OwnerIsBot = pChr->m_IsBot;
	}
	GameWorld()->InsertEntity(this);
}

bool CHarpoonBolt::OwnerHasActive(CGameWorld *pWorld, int Owner)
{
	for(CEntity *pEnt = pWorld->FindFirst(CGameWorld::ENTTYPE_WEAPONSHOT); pEnt; pEnt = pEnt->TypeNext())
	{
		CHarpoonBolt *pH = dynamic_cast<CHarpoonBolt *>(pEnt);
		if(pH && pH->Owner() == Owner)
			return true;
	}
	return false;
}

void CHarpoonBolt::Reset()
{
	GameServer()->m_World.DestroyEntity(this);
}

void CHarpoonBolt::BeginRetract()
{
	if(m_State == HARPOON_RETRACTING)
		return;
	m_State = HARPOON_RETRACTING;
	m_HookedCharID = -1;
	m_RetractTicks = 0;
	m_RetractStartPos = m_Pos;
	if(CCharacter *pOwner = GameServer()->GetPlayerChar(m_Owner))
	{
		if(CWeapon *pW = pOwner->GetWeapon())
			if(WeaponHasBehavior(pW->GetWeaponProfile().m_Definition, WEAPON_BEHAVIOR_HARPOON))
				pW->SetReloadTimer(45); // 900 ms cooldown after rope detaches
	}
}

void CHarpoonBolt::Tick()
{
	CCharacter *pOwner = GameServer()->GetPlayerChar(m_Owner);
	if(!pOwner || !pOwner->IsAlive())
	{
		Reset();
		return;
	}

	const vec2 OwnerPos = pOwner->m_Pos + vec2(0.0f, -16.0f);
	const CAttackSource Src = CAttackSource::PlayerWeapon(m_Owner, m_Spec);
	CCollision *pCol = GameServer()->Collision();

	if(m_State == HARPOON_RETRACTING)
	{
		m_RetractTicks++;
		const float t = clamp(m_RetractTicks / (float)HARPOON_RETRACT_TICKS, 0.0f, 1.0f);
		m_Pos = mix(m_RetractStartPos, OwnerPos, t);
		if(m_RetractTicks >= HARPOON_RETRACT_TICKS)
			Reset();
		return;
	}

	// Rope snap check: distance > 900 or solid wall blocks line between muzzle and bolt
	if(m_State != HARPOON_FLYING)
	{
		const float RopeDist = distance(OwnerPos, m_Pos);
		vec2 ProbeEnd = m_Pos - m_Dir * 6.0f;
		if(RopeDist > HARPOON_BREAK_DIST || pCol->FastIntersectLine(OwnerPos, ProbeEnd))
		{
			BeginRetract();
			return;
		}
	}

	if(m_State == HARPOON_FLYING)
	{
		const vec2 PrevPos = m_Pos;
		vec2 NextPos = PrevPos + m_Dir * HARPOON_SPEED_PER_TICK;

		vec2 WallHit;
		const bool HitWall = pCol->IntersectLine(PrevPos, NextPos, &WallHit, 0) != 0;
		const vec2 SegEnd = HitWall ? WallHit : NextPos;

		// Check enemy character hit first
		CCharacter *pHitChr = 0;
		float BestT = 2.0f;
		vec2 HitPos = SegEnd;
		for(CCharacter *pChr = (CCharacter *)GameWorld()->FindFirst(CGameWorld::ENTTYPE_CHARACTER);
			pChr;
			pChr = (CCharacter *)pChr->TypeNext())
		{
			if(pChr == pOwner || !pChr->IsAlive() || pChr->IgnoreCollision())
				continue;
			if(GameServer()->m_pController->IsCoop() && pChr->m_IsBot == m_OwnerIsBot)
				continue;
			if(GameServer()->m_pController->IsTeamplay() && pChr->GetTeam() == m_Team)
				continue;
			const vec2 Center = pChr->m_Pos + vec2(0.0f, -16.0f);
			const vec2 Near = closest_point_on_line(PrevPos, SegEnd, Center);
			if(distance(Near, Center) <= 24.0f)
			{
				const float t = distance(PrevPos, Near) / max(0.01f, distance(PrevPos, SegEnd));
				if(t < BestT)
				{
					BestT = t;
					pHitChr = pChr;
					HitPos = Near;
				}
			}
		}

		if(pHitChr)
		{
			m_Pos = pHitChr->m_Pos + vec2(0.0f, -16.0f);
			m_State = HARPOON_HOOKED_CHAR;
			m_HookedCharID = pHitChr->CoreIndex();
			pHitChr->TakeDamage(Src, 18, vec2(0.0f, 0.0f), HitPos);
			GameServer()->CreateSound(HitPos, SOUND_HOOK_ATTACH_PLAYER);
			return;
		}

		// Heavy target (CDroid): deals 18 damage and anchors so owner pulls themselves toward the droid
		if(!m_OwnerIsBot)
		{
			for(CDroid *pDroid = (CDroid *)GameWorld()->FindFirst(CGameWorld::ENTTYPE_DROID);
				pDroid;
				pDroid = (CDroid *)pDroid->TypeNext())
			{
				if(pDroid->m_Health <= 0)
					continue;
				const vec2 Near = closest_point_on_line(PrevPos, SegEnd, pDroid->m_Pos);
				if(distance(Near, pDroid->m_Pos) <= pDroid->m_ProximityRadius + 10.0f)
				{
					m_Pos = Near;
					m_State = HARPOON_ANCHORED_WALL;
					m_AnchorTicks = 0;
					pDroid->TakeDamage(m_Dir * 2.0f, 18, Src, Near);
					GameServer()->CreateSound(Near, SOUND_HOOK_ATTACH_GROUND);
					return;
				}
			}
		}

		if(HitWall)
		{
			m_Pos = WallHit;
			m_State = HARPOON_ANCHORED_WALL;
			m_AnchorTicks = 0;
			GameServer()->CreateSound(WallHit, SOUND_HOOK_ATTACH_GROUND);
			return;
		}

		m_Pos = NextPos;
		if(distance(m_Origin, m_Pos) >= HARPOON_MAX_RANGE)
			BeginRetract();
		return;
	}

	if(m_State == HARPOON_HOOKED_CHAR)
	{
		CCharacter *pTarget = GameServer()->GetPlayerChar(m_HookedCharID);
		if(!pTarget || !pTarget->IsAlive() || !pOwner->IsHoldingFire())
		{
			BeginRetract();
			return;
		}
		bool Reached = false;
		const vec2 TargetPos = pTarget->m_Pos;
		const vec2 NextTarget = HarpoonReelStep(TargetPos, pOwner->m_Pos, &Reached);
		if(!pCol->TestBox(NextTarget, vec2(28.0f, 56.0f)))
			pTarget->MoveHarpoonTarget(NextTarget);
		m_Pos = pTarget->m_Pos + vec2(0.0f, -16.0f);
		if(Reached || distance(pTarget->m_Pos, pOwner->m_Pos) < HARPOON_REEL_STOP_DIST)
		{
			const vec2 SlamDir = length(pTarget->m_Pos - pOwner->m_Pos) > 0.1f
				? normalize(pTarget->m_Pos - pOwner->m_Pos)
				: m_Dir;
			pTarget->TakeDamage(Src, 12, SlamDir * 4.0f + vec2(0.0f, -2.5f), m_Pos);
			GameServer()->CreateSound(m_Pos, SOUND_TOOL_HIT);
			BeginRetract();
		}
		return;
	}

	if(m_State == HARPOON_ANCHORED_WALL)
	{
		// Bots do not grapple-pull to walls (HANDOFF Section 2)
		if(m_OwnerIsBot || !pOwner->IsHoldingFire() || ++m_AnchorTicks > HARPOON_WALL_MAX_TICKS)
		{
			BeginRetract();
			return;
		}
		const vec2 Diff = m_Pos - OwnerPos;
		const float Dist = length(Diff);
		if(Dist < HARPOON_WALL_STOP_DIST)
		{
			BeginRetract();
			return;
		}
		// Pull owner at 1100 u/s (22 u/tick), counteracting gravity
		pOwner->SetHarpoonVel((Diff / Dist) * HARPOON_WALL_PULL_SPEED + vec2(0.0f, -0.5f));
	}
}

void CHarpoonBolt::Snap(int SnappingClient)
{
	if(NetworkClipped(SnappingClient))
		return;
	CNetObj_WeaponShot *pObj = static_cast<CNetObj_WeaponShot *>(
		Server()->SnapNewItem(NETOBJTYPE_WEAPONSHOT, m_ID, sizeof(CNetObj_WeaponShot)));
	if(!pObj)
		return;
	pObj->m_X = (int)m_Pos.x;
	pObj->m_Y = (int)m_Pos.y;
	pObj->m_VelX = (int)(m_Dir.x * 100.0f);
	pObj->m_VelY = (int)(m_Dir.y * 100.0f);
	pObj->m_Kind = WEAPONSHOT_HARPOON;
	pObj->m_State = m_State;
	pObj->m_Owner = clamp(m_Owner, -1, MAX_CHARACTERS - 1);
	pObj->m_StartTick = m_StartTick;
}
