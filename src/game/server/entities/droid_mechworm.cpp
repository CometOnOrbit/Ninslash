#include <engine/shared/config.h>
#include <generated/protocol.h>
#include <game/boss_v5.h>
#include <game/server/gamecontext.h>
#include <game/server/player.h>
#include <game/server/pve_director.h>
#include "character.h"
#include "droid_mechworm.h"

CMechWorm::CMechWorm(CGameWorld *pGameWorld, vec2 Pos, int Type) :
	CDroid(pGameWorld, Pos, Type), m_Kind(MechWormKind(Type))
{
	m_StartPos = Pos;
	Reset();
	GameWorld()->InsertEntity(this);
}

void CMechWorm::Reset()
{
	const bool Boss = m_Type == DROIDTYPE_BOSSWORM;
	m_Center = vec2(0, 0);
	m_ProximityRadius = MechWormRadius(m_Kind);
	m_Health = m_Kind.m_Health;
	if(GameServer()->m_pPveDirector)
		m_Health = (int)(m_Health * GameServer()->m_pPveDirector->EnemyHealthMultiplier() + 0.5f);
	if(Boss)
		m_Health = (int)(m_Health * BossV5DepthHealth(g_Config.m_SvMapGenLevel) + 0.5f);
	m_MaxHealth = m_Health;
	m_Pos = m_StartPos;
	m_Vel = vec2(0, m_Kind.m_Speed);
	m_Status = DROIDSTATUS_IDLE;
	m_Anim = DROIDANIM_MOVE;
	m_Dir = 1;
	m_DeathTick = 0;
	m_DamageTakenTick = 0;
	m_AttackTick = 0;
	m_TargetIndex = -1;
	m_Target = vec2(0, 0);
	m_Trail.Reset(m_Pos, vec2(0, -1), MechWormPieceDist(m_Kind, m_Kind.m_NumBody) + 32.0f);
	m_Brain = CMechWormBrain();
	m_Alive = m_Kind.m_NumBody + 1;
	m_Underground = GameServer()->Collision()->CheckPoint(m_Pos);
	m_BiteTick = -1000;
	for(int &Tick : m_aHurtTick)
		Tick = -1000;
	Move(false);
}

int CMechWorm::Phase() const
{
	if(m_Type != DROIDTYPE_BOSSWORM)
		return 0;
	return m_Health * 3 <= m_MaxHealth ? 2 : (m_Health * 3 <= m_MaxHealth * 2 ? 1 : 0);
}

vec2 CMechWorm::Mouth() const
{
	const float Len = length(m_Vel);
	return m_Pos + (Len > 0.01f ? m_Vel / Len : vec2(1, 0)) * MechWormMouthDist(m_Kind);
}

CCharacter *CMechWorm::FindPrey()
{
	// It hears through the ground: no line of sight needed.
	CCharacter *pBest = 0;
	float Best = 1600.0f;
	const bool Coop = GameServer()->m_pController->IsCoop();
	const int MaxScan = Coop ? MAX_CLIENTS : MAX_CHARACTERS;
	for(int i = 0; i < MaxScan; i++)
	{
		CCharacter *pChr = GameServer()->GetPlayerChar(i);
		if(!pChr || !pChr->IsAlive() || pChr->Invisible())
			continue;
		if(Coop && pChr->m_IsBot)
			continue;
		const float d = distance(pChr->m_Pos, m_Pos);
		if(d < Best)
		{
			Best = d;
			pBest = pChr;
		}
	}
	return pBest;
}

void CMechWorm::Move(bool Steer)
{
	CCollision *pCol = GameServer()->Collision();
	m_Underground = pCol->CheckPoint(m_Pos);
	if(Steer)
	{
		CCharacter *pPrey = FindPrey();
		const vec2 Prey = pPrey ? pPrey->m_Pos : m_StartPos;
		m_Target = Prey - m_Pos;
		vec2 Goal;
		float Speed;
		m_Brain.Think(m_Pos, Prey, m_Underground, MechWormSize(m_Kind), m_Kind.m_Speed * (1.0f + 0.12f * Phase()), &Goal, &Speed);
		m_Vel = MechWormSteer(m_Vel, m_Pos, Goal, Speed, m_Underground);
	}
	else if(m_Underground)
		m_Vel *= 0.9f;
	else
		m_Vel.y = min(m_Vel.y + MECHWORM_GRAVITY, MECHWORM_MAX_FALL);

	m_Pos += m_Vel;
	// Stay inside the map; the edge tiles are solid, so it just digs along them.
	const vec2 Max(pCol->GetWidth() * 32.0f - 16.0f, pCol->GetHeight() * 32.0f - 16.0f);
	if(m_Pos.x < 16.0f || m_Pos.x > Max.x)
		m_Vel.x = -m_Vel.x;
	if(m_Pos.y < 16.0f || m_Pos.y > Max.y)
		m_Vel.y = -m_Vel.y;
	m_Pos = vec2(clamp(m_Pos.x, 16.0f, Max.x), clamp(m_Pos.y, 16.0f, Max.y));

	m_Trail.Push(m_Pos);
	float aDist[MECHWORM_MAX_PIECES];
	for(int i = 0; i <= m_Kind.m_NumBody; i++)
		aDist[i] = MechWormPieceDist(m_Kind, i);
	m_Trail.Sample(aDist, m_Kind.m_NumBody + 1, m_aPiece);
	if(m_Vel.x != 0.0f)
		m_Dir = m_Vel.x > 0.0f ? 1 : -1;
}

void CMechWorm::HurtContacts()
{
	const float Size = MechWormSize(m_Kind);
	const float Radius = MechWormRadius(m_Kind);
	const vec2 Mouth = CMechWorm::Mouth();
	const float DamageScale = m_Type == DROIDTYPE_BOSSWORM ?
		BossV5DepthDamage(g_Config.m_SvMapGenLevel) * BossV5PhaseDamage(Phase()) : 1.0f;
	for(int i = 0; i < MAX_CLIENTS; i++)
	{
		CCharacter *pChr = GameServer()->GetPlayerChar(i);
		if(!pChr || !pChr->IsAlive() || pChr->m_IsBot)
			continue;
		if(Server()->Tick() < m_aHurtTick[i] + MECHWORM_HURT_COOLDOWN)
			continue;

		// Start the bite clip when the prey is close, hurt on contact with the head or any piece.
		if(distance(pChr->m_Pos, Mouth) < MECHWORM_BITE_RANGE * Size && Server()->Tick() > m_BiteTick + MechWormTicks(MECHWORM_BITE_TIME))
			m_BiteTick = m_AttackTick = Server()->Tick();
		int Dmg = 0;
		vec2 From = Mouth;
		if(distance(pChr->m_Pos, Mouth) < Radius + 28.0f || distance(pChr->m_Pos, m_Pos) < Radius + 28.0f)
			Dmg = m_Kind.m_BiteDamage;
		else
			for(int k = 0; k < m_Alive; k++)
				if(distance(pChr->m_Pos, m_aPiece[k]) < Radius + 20.0f)
				{
					Dmg = m_Kind.m_BodyDamage;
					From = m_aPiece[k];
					break;
				}
		if(!Dmg)
			continue;
		vec2 Push = pChr->m_Pos - From;
		Push = length(Push) > 0.01f ? normalize(Push) : vec2(0, -1);
		pChr->TakeDamage(CAttackSource::Droid(NEUTRAL_BASE, m_Type), max(1, (int)(Dmg * DamageScale + 0.5f)),
			Push * 9.0f * Size + vec2(0, -4.0f), pChr->m_Pos);
		m_aHurtTick[i] = Server()->Tick();
	}
}

void CMechWorm::Tick()
{
	if(m_Health <= 0)
	{
		TickDeath();
		return;
	}
	if(DespawnIfUnsnapped())
		return;

	Move(true);
	HurtContacts();
	const bool Biting = Server()->Tick() < m_BiteTick + MechWormTicks(MECHWORM_BITE_TIME);
	m_Anim = Biting ? DROIDANIM_ATTACK : (m_Underground ? DROIDANIM_MOVE : DROIDANIM_IDLE);
	if(Server()->Tick() > m_DamageTakenTick + 15)
		m_Status = DROIDSTATUS_IDLE;
}

void CMechWorm::TickDeath()
{
	// Blow apart from the tail to the head, then go.
	m_Status = DROIDSTATUS_TERMINATED;
	Move(false);
	if((Server()->Tick() - m_DeathTick) % 4)
		return;
	const vec2 At = m_Alive > 0 ? m_aPiece[m_Alive - 1] : m_Pos;
	GameServer()->CreateExplosion(At, CAttackSource::Droid(TEAM_NEUTRAL, m_Type, true));
	if(m_Alive-- <= 0)
		GameServer()->m_World.DestroyEntity(this);
}

void CMechWorm::TickPaused()
{
	m_DeathTick++;
	m_BiteTick++;
	m_AttackTick++;
}

void CMechWorm::TakeDamage(vec2 Force, int Dmg, const CAttackSource &Source, vec2 Pos)
{
	// Knockback would bend the dig path; the worm shrugs it off.
	const vec2 Vel = m_Vel;
	CDroid::TakeDamage(Force, Dmg, Source, Pos);
	m_Vel = Vel;
	m_DamageTakenTick = Server()->Tick();
}

bool CMechWorm::HitSegment(vec2 Pos0, vec2 Pos1, float Radius, vec2 *pAt)
{
	// Any piece can be hit; report the one nearest the shooter.
	const float Range = MechWormRadius(m_Kind) + Radius;
	bool Hit = false;
	float Best = 0.0f;
	for(int k = -1; k < m_Alive; k++)
	{
		const vec2 c = k < 0 ? m_Pos : m_aPiece[k];
		const vec2 p = closest_point_on_line(Pos0, Pos1, c);
		if(distance(p, c) >= Range)
			continue;
		const float d = distance(Pos0, p);
		if(!Hit || d < Best)
		{
			Hit = true;
			Best = d;
			*pAt = p;
		}
	}
	return Hit;
}

void CMechWorm::Snap(int SnappingClient)
{
	// The body reaches far from the head, so it travels with the boss-bar range.
	if(SnappingClient >= 0)
	{
		CPlayer *pPlayer = GameServer()->m_apPlayers[SnappingClient];
		if(pPlayer && distance(pPlayer->m_ViewPos, m_Pos) > 2200.0f)
			return;
	}
	m_SnapTick = Server()->Tick();

	CNetObj_Droid *pP = static_cast<CNetObj_Droid *>(Server()->SnapNewItem(NETOBJTYPE_DROID, m_ID, sizeof(CNetObj_Droid)));
	if(!pP)
		return;
	pP->m_X = (int)m_Pos.x;
	pP->m_Y = (int)m_Pos.y;
	pP->m_Type = m_Type;
	pP->m_Status = m_Status;
	pP->m_AttackTick = m_Health <= 0 ? m_DeathTick : m_AttackTick;
	pP->m_Anim = m_Anim;
	pP->m_Dir = m_Dir;
	pP->m_Angle = max(m_Alive, 0); // worms carry their attached piece count here

	if(m_Type != DROIDTYPE_BOSSWORM)
		return;
	CNetObj_BossStatus *pStatus = static_cast<CNetObj_BossStatus *>(
		Server()->SnapNewItem(NETOBJTYPE_BOSSSTATUS, m_ID, sizeof(CNetObj_BossStatus)));
	if(!pStatus)
		return;
	pStatus->m_Health = max(0, m_Health);
	pStatus->m_MaxHealth = m_MaxHealth;
	pStatus->m_Phase = Phase();
	pStatus->m_Part0 = m_MaxHealth > 0 ? clamp(m_Health * 100 / m_MaxHealth, 0, 100) : 0;
	pStatus->m_Part1 = pStatus->m_Part2 = pStatus->m_Part3 = 0;
	pStatus->m_ArmOut = 0;
	pStatus->m_ArmX = (int)Mouth().x;
	pStatus->m_ArmY = (int)Mouth().y;
}

void CMechWorm::DebugState(char *pBuffer, int Size)
{
	str_format(pBuffer, Size, "mechworm type=%d phase=%d brain=%d under=%d health=%d/%d pos=%.0f,%.0f vel=%.1f,%.1f",
		m_Type, Phase(), m_Brain.m_Phase, m_Underground, m_Health, m_MaxHealth, m_Pos.x, m_Pos.y, m_Vel.x, m_Vel.y);
}
