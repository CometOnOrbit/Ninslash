#include <generated/protocol.h>
#include <game/special_weapons.h>
#include <game/server/gamecontext.h>
#include <game/server/gamecontroller.h>
#include "boomerang.h"
#include "character.h"
#include "droid.h"
#include "weapon.h"

CBoomerang::CBoomerang(CGameWorld *pGameWorld, int Owner, vec2 Origin, vec2 AimDir, float ChargePower, const CWeaponSpec &Spec) :
	CEntity(pGameWorld, CGameWorld::ENTTYPE_WEAPONSHOT),
	m_Owner(Owner),
	m_Team(0),
	m_OwnerIsBot(false),
	m_Spec(Spec),
	m_Origin(Origin),
	m_AimDir(length(AimDir) > 0.001f ? normalize(AimDir) : vec2(1.0f, 0.0f)),
	m_Vel(0.0f, 0.0f),
	m_Range(BoomerangRange(ChargePower)),
	m_TotalTicks(max(10.0f, BoomerangFlightSeconds(ChargePower) * Server()->TickSpeed())),
	m_ElapsedTicks(0.0f),
	m_Damage(BoomerangDamage(ChargePower)),
	m_StartTick(Server()->Tick()),
	m_LifeTicks(BOOMERANG_MAX_LIFE_TICKS),
	m_Returning(false),
	m_OutboundHitMask(0),
	m_ReturnHitMask(0)
{
	m_Pos = Origin;
	if(CCharacter *pChr = GameServer()->GetPlayerChar(Owner))
	{
		m_Team = pChr->GetTeam();
		m_OwnerIsBot = pChr->m_IsBot;
	}
	GameWorld()->InsertEntity(this);
}

bool CBoomerang::OwnerHasActive(CGameWorld *pWorld, int Owner)
{
	for(CEntity *pEnt = pWorld->FindFirst(CGameWorld::ENTTYPE_WEAPONSHOT); pEnt; pEnt = pEnt->TypeNext())
	{
		CBoomerang *pB = dynamic_cast<CBoomerang *>(pEnt);
		if(pB && pB->Owner() == Owner)
			return true;
	}
	return false;
}

void CBoomerang::Reset()
{
	GameServer()->m_World.DestroyEntity(this);
}

void CBoomerang::Tick()
{
	CCharacter *pOwner = GameServer()->GetPlayerChar(m_Owner);
	if(!pOwner || !pOwner->IsAlive() || --m_LifeTicks <= 0)
	{
		Reset();
		return;
	}

	const vec2 HandPos = pOwner->m_Pos + vec2(0.0f, -16.0f);
	const vec2 PrevPos = m_Pos;
	m_ElapsedTicks += 1.0f;
	float t = clamp(m_ElapsedTicks / m_TotalTicks, 0.0f, 1.0f);
	if(t > 0.5f)
		m_Returning = true;

	vec2 NextPos = BoomerangPos(t, m_Origin, m_AimDir, m_Range, HandPos);

	// Outbound wall hit immediately flips to return (t = 1 - t); return passes through walls
	if(!m_Returning)
	{
		vec2 HitPos;
		if(GameServer()->Collision()->IntersectLine(PrevPos, NextPos, &HitPos, 0))
		{
			m_Returning = true;
			t = 1.0f - t;
			m_ElapsedTicks = t * m_TotalTicks;
			NextPos = HitPos;
			GameServer()->CreateSound(HitPos, SOUND_TOOL_HIT);
		}
	}

	m_Vel = NextPos - PrevPos;
	m_Pos = NextPos;

	// Piercing hit: max 1 hit outbound, max 1 hit on return per target
	const CAttackSource Src = CAttackSource::PlayerWeapon(m_Owner, m_Spec);
	const vec2 KnockDir = length(m_Vel) > 0.01f ? normalize(m_Vel) : m_AimDir;
	uint64_t &HitMask = m_Returning ? m_ReturnHitMask : m_OutboundHitMask;

	for(CCharacter *pChr = (CCharacter *)GameWorld()->FindFirst(CGameWorld::ENTTYPE_CHARACTER);
		pChr;
		pChr = (CCharacter *)pChr->TypeNext())
	{
		if(!pChr->IsAlive() || pChr->IgnoreCollision() || pChr->CoreIndex() == m_Owner)
			continue;
		if(GameServer()->m_pController->IsCoop() && pChr->m_IsBot == m_OwnerIsBot)
			continue;
		if(GameServer()->m_pController->IsTeamplay() && pChr->GetTeam() == m_Team)
			continue;
		const int Idx = pChr->CoreIndex();
		if(Idx >= 0 && Idx < 64 && (HitMask & (1ull << Idx)))
			continue;
		const vec2 Center = pChr->m_Pos + vec2(0.0f, -16.0f);
		const vec2 Near = closest_point_on_line(PrevPos, m_Pos, Center);
		if(distance(Near, Center) <= 32.0f)
		{
			if(Idx >= 0 && Idx < 64)
				HitMask |= (1ull << Idx);
			pChr->TakeDamage(Src, m_Damage, KnockDir * 6.0f, Near);
		}
	}
	if(!m_OwnerIsBot)
	{
		for(CDroid *pDroid = (CDroid *)GameWorld()->FindFirst(CGameWorld::ENTTYPE_DROID);
			pDroid;
			pDroid = (CDroid *)pDroid->TypeNext())
		{
			if(pDroid->m_Health <= 0)
				continue;
			const vec2 Near = closest_point_on_line(PrevPos, m_Pos, pDroid->m_Pos);
			if(distance(Near, pDroid->m_Pos) <= 22.0f + pDroid->m_ProximityRadius)
				pDroid->TakeDamage(KnockDir * 6.0f, m_Damage, Src, Near);
		}
	}

	// End of flight -> catch if within 40 units of owner's hand
	if(t >= 1.0f)
	{
		if(distance(m_Pos, HandPos) < BOOMERANG_CATCH_RADIUS)
		{
			if(CWeapon *pW = pOwner->GetWeapon())
				if(WeaponHasBehavior(pW->GetWeaponProfile().m_Definition, WEAPON_BEHAVIOR_BOOMERANG))
					pW->ResetReloadTimer();
			GameServer()->CreateSound(HandPos, SOUND_PICKUP_ARMOR);
		}
		Reset();
	}
}

void CBoomerang::Snap(int SnappingClient)
{
	if(NetworkClipped(SnappingClient))
		return;
	CNetObj_WeaponShot *pObj = static_cast<CNetObj_WeaponShot *>(
		Server()->SnapNewItem(NETOBJTYPE_WEAPONSHOT, m_ID, sizeof(CNetObj_WeaponShot)));
	if(!pObj)
		return;
	pObj->m_X = (int)m_Pos.x;
	pObj->m_Y = (int)m_Pos.y;
	pObj->m_VelX = (int)(m_Vel.x * 100.0f);
	pObj->m_VelY = (int)(m_Vel.y * 100.0f);
	pObj->m_Kind = WEAPONSHOT_BOOMERANG;
	pObj->m_State = m_Returning ? BOOMERANG_RETURN : BOOMERANG_OUTBOUND;
	pObj->m_Owner = clamp(m_Owner, -1, MAX_CHARACTERS - 1);
	pObj->m_StartTick = m_StartTick;
}
