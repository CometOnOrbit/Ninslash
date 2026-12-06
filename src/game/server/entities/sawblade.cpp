#include <generated/protocol.h>
#include <game/special_weapons.h>
#include <game/server/gamecontext.h>
#include <game/server/gamecontroller.h>
#include "character.h"
#include "droid.h"
#include "sawblade.h"
#include "weapon.h"

CSawBlade::CSawBlade(CGameWorld *pGameWorld, int Owner, vec2 Pos, vec2 Dir, const CWeaponSpec &Spec) :
	CEntity(pGameWorld, CGameWorld::ENTTYPE_WEAPONSHOT),
	m_Owner(Owner),
	m_Team(0),
	m_OwnerIsBot(false),
	m_Spec(Spec),
	m_Bounces(0),
	m_Embedded(false),
	m_StartTick(Server()->Tick()),
	m_EmbedTick(0),
	m_LifeTicks(Server()->TickSpeed() * 4),
	m_EmbedDamageTimer(0),
	m_HitCharMask(0)
{
	m_Pos = Pos;
	m_Vel = (length(Dir) > 0.001f ? normalize(Dir) : vec2(1.0f, 0.0f)) * SAW_SPEED_PER_TICK;
	if(CCharacter *pChr = GameServer()->GetPlayerChar(Owner))
	{
		m_Team = pChr->GetTeam();
		m_OwnerIsBot = pChr->m_IsBot;
	}
	GameWorld()->InsertEntity(this);
}

void CSawBlade::Reset()
{
	GameServer()->m_World.DestroyEntity(this);
}

void CSawBlade::EnforceEmbeddedLimit()
{
	int Count = 0;
	CSawBlade *pOldest = 0;
	for(CEntity *pEnt = GameWorld()->FindFirst(CGameWorld::ENTTYPE_WEAPONSHOT); pEnt; pEnt = pEnt->TypeNext())
	{
		CSawBlade *pSaw = dynamic_cast<CSawBlade *>(pEnt);
		if(!pSaw || pSaw == this || pSaw->Owner() != m_Owner || !pSaw->IsEmbedded())
			continue;
		Count++;
		if(!pOldest || pSaw->EmbedTick() < pOldest->EmbedTick())
			pOldest = pSaw;
	}
	if(Count >= SAW_MAX_EMBEDDED_PER_OWNER && pOldest)
		pOldest->Reset();
}

void CSawBlade::Tick()
{
	const CAttackSource Src = CAttackSource::PlayerWeapon(m_Owner, m_Spec);

	if(m_Embedded)
	{
		if(--m_LifeTicks <= 0)
		{
			Reset();
			return;
		}

		// Owner touching own embedded saw -> recover +1 ammo
		if(CCharacter *pOwner = GameServer()->GetPlayerChar(m_Owner))
		{
			if(pOwner->IsAlive() && distance(pOwner->m_Pos + vec2(0, -16), m_Pos) < SAW_PICKUP_RADIUS)
			{
				if(CWeapon *pW = pOwner->GetWeapon())
				{
					if(WeaponHasBehavior(pW->GetWeaponProfile().m_Definition, WEAPON_BEHAVIOR_SAWBLADE))
						pW->AddAmmo(1);
				}
				GameServer()->CreateSound(m_Pos, SOUND_PICKUP_ARMOR);
				Reset();
				return;
			}
		}

		// Embedded trap ticks every 5 ticks: 6 damage within radius 22 (owner & allies immune)
		if(++m_EmbedDamageTimer >= 5)
		{
			m_EmbedDamageTimer = 0;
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
				if(distance(pChr->m_Pos + vec2(0, -16), m_Pos) <= SAW_EMBED_RADIUS + 16.0f)
					pChr->TakeDamage(Src, 6, vec2(0, -1.5f), m_Pos);
			}
			if(!m_OwnerIsBot)
			{
				for(CDroid *pDroid = (CDroid *)GameWorld()->FindFirst(CGameWorld::ENTTYPE_DROID);
					pDroid;
					pDroid = (CDroid *)pDroid->TypeNext())
				{
					if(pDroid->m_Health <= 0)
						continue;
					if(distance(pDroid->m_Pos, m_Pos) <= SAW_EMBED_RADIUS + pDroid->m_ProximityRadius)
						pDroid->TakeDamage(vec2(0, -1.5f), 6, Src, m_Pos);
				}
			}
		}
		return;
	}

	if(--m_LifeTicks <= 0)
	{
		Reset();
		return;
	}

	// Flying step with x/y separated wall bounce and 3rd-impact embed
	CCollision *pCol = GameServer()->Collision();
	auto IsSolid = [pCol](vec2 P)
	{
		return pCol->CheckPoint(P.x + SAW_RADIUS, P.y) || pCol->CheckPoint(P.x - SAW_RADIUS, P.y) ||
			   pCol->CheckPoint(P.x, P.y + SAW_RADIUS) || pCol->CheckPoint(P.x, P.y - SAW_RADIUS);
	};

	const vec2 PrevPos = m_Pos;
	const SSawStepResult Step = SawBounceStep(m_Pos, m_Vel, m_Bounces, IsSolid);
	m_Pos = Step.m_Pos;
	m_Vel = Step.m_Vel;
	m_Bounces = Step.m_Bounces;

	if(Step.m_Bounced)
		GameServer()->CreateSound(m_Pos, SOUND_TOOL_HIT);
	else if(Step.m_Embedded)
	{
		m_Embedded = true;
		m_EmbedTick = Server()->Tick();
		m_LifeTicks = SAW_EMBED_LIFE_TICKS;
		m_EmbedDamageTimer = 0;
		EnforceEmbeddedLimit();
		GameServer()->CreateSound(m_Pos, SOUND_TOOL_HIT);
		return;
	}

	// Flying penetration: hit each character once per flight, -15% speed per hit
	const vec2 Dir = length(m_Vel) > 0.001f ? normalize(m_Vel) : vec2(1.0f, 0.0f);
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
		if(Idx >= 0 && Idx < 64 && (m_HitCharMask & (1ull << Idx)))
			continue;
		const vec2 Center = pChr->m_Pos + vec2(0, -16);
		const vec2 Near = closest_point_on_line(PrevPos, m_Pos, Center);
		if(distance(Near, Center) <= SAW_RADIUS + 20.0f)
		{
			if(Idx >= 0 && Idx < 64)
				m_HitCharMask |= (1ull << Idx);
			pChr->TakeDamage(Src, 22, Dir * 3.0f, Near);
			m_Vel *= 0.85f;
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
			if(distance(Near, pDroid->m_Pos) <= SAW_RADIUS + pDroid->m_ProximityRadius)
			{
				pDroid->TakeDamage(Dir * 3.0f, 22, Src, Near);
				m_Vel *= 0.85f;
			}
		}
	}
}

void CSawBlade::Snap(int SnappingClient)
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
	pObj->m_Kind = WEAPONSHOT_SAWBLADE;
	pObj->m_State = m_Embedded ? SAWBLADE_EMBEDDED : SAWBLADE_FLYING;
	pObj->m_Owner = clamp(m_Owner, -1, MAX_CHARACTERS - 1);
	pObj->m_StartTick = m_StartTick;
}
