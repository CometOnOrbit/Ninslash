#include <engine/shared/config.h>
#include <generated/protocol.h>
#include <game/boss_v5.h>
#include <game/gamecore.h>
#include <game/server/gamecontext.h>
#include <game/server/gamecontroller.h>
#include <game/server/player.h>
#include <game/server/pve_director.h>
#include "character.h"
#include "laser.h"
#include "droid_tee.h"

static float TeeSaturatedAdd(float Min, float Max, float Current, float Modifier)
{
	if(Modifier < 0.0f)
	{
		if(Current < Min)
			return Current;
		Current += Modifier;
		if(Current < Min)
			Current = Min;
		return Current;
	}
	if(Current > Max)
		return Current;
	Current += Modifier;
	if(Current > Max)
		Current = Max;
	return Current;
}

CTeeEnemy::CTeeEnemy(CGameWorld *pGameWorld, vec2 Pos, int Type, int ForcedWeapon) :
	CDroid(pGameWorld, Pos, Type == DROIDTYPE_BOSSTEE ? DROIDTYPE_BOSSTEE : DROIDTYPE_TEE),
	m_ForcedWeapon(ForcedWeapon)
{
	for(auto &S : m_aShots)
		S.m_ID = -1;
	m_StartPos = Pos;
	Reset();
	GameWorld()->InsertEntity(this);
}

CTeeEnemy::~CTeeEnemy()
{
	ClearShots();
}

int CTeeEnemy::Phase() const
{
	if(!IsBoss() || m_MaxHealth <= 0)
		return 0;
	if(m_Health * 3 <= m_MaxHealth)
		return 2;
	if(m_Health * 3 <= m_MaxHealth * 2)
		return 1;
	return 0;
}

void CTeeEnemy::RemoveShot(int Index)
{
	if(m_aShots[Index].m_ID >= 0)
	{
		Server()->SnapFreeID(m_aShots[Index].m_ID);
		m_aShots[Index].m_ID = -1;
	}
}

void CTeeEnemy::ClearShots()
{
	for(int i = 0; i < MAX_SHOTS; i++)
		RemoveShot(i);
}

void CTeeEnemy::Reset()
{
	CDroid::Reset();
	ClearShots();

	const int Level = max(1, g_Config.m_SvMapGenLevel);
	m_Health = IsBoss() ? TeeBossHealthForLevel(Level) : TeeHealthForLevel(Level);
	if(GameServer()->m_pPveDirector)
		m_Health = (int)(m_Health * GameServer()->m_pPveDirector->EnemyHealthMultiplier() + 0.5f);
	if(IsBoss())
		m_Health = (int)(m_Health * BossV5DepthHealth(Level) + 0.5f);
	m_MaxHealth = max(1, m_Health);

	m_Center = vec2(0.0f, 0.0f);
	// Generous circular hit radius matching the Tee's visual body in Ninslash's world scale
	m_ProximityRadius = IsBoss() ? 48.0f : 32.0f;
	m_Pos = m_StartPos;
	m_Vel = vec2(0.0f, 0.0f);
	m_Dir = 1;
	m_Status = DROIDSTATUS_IDLE;
	m_Anim = DROIDANIM_IDLE;
	m_AimDir = vec2(1.0f, 0.0f);
	m_Grounded = false;
	m_AirJumpsUsed = 0;

	if(m_ForcedWeapon >= 0 && m_ForcedWeapon < NUM_TEE_WEAPONS)
		m_PrimaryWeapon = m_ForcedWeapon;
	else if(IsBoss())
		m_PrimaryWeapon = TEE_WEAPON_SHOTGUN;
	else
		m_PrimaryWeapon = TeePrimaryWeaponForLevel(Level, irandom(100));
	m_Weapon = m_PrimaryWeapon;
	m_Skin = IsBoss() ? TEE_SKIN_GOLD : irandom(NUM_TEE_SKINS);
	m_Emote = EMOTE_NORMAL;
	m_EmoteStopTick = 0;

	m_HookState = HOOK_IDLE;
	m_HookPos = m_Pos;
	m_HookDir = vec2(1.0f, 0.0f);
	m_HookTick = 0;
	m_HookedPlayer = -1;
	m_HookCooldown = 25;

	m_NinjaDashTicks = 0;
	m_NinjaCooldown = IsBoss() ? 65 : 20;
	m_NinjaComboLeft = 0;
	m_NinjaDashDir = vec2(1.0f, 0.0f);
	for(bool &Hit : m_aNinjaHit)
		Hit = false;

	m_WeaponSwitchTick = Server()->Tick() + 40;
	m_WeaponRoll = irandom(100);
	m_AttackTimer = 30;
	m_JumpCooldown = 0;
	m_StrafeDir = irandom(2) ? 1 : -1;
	m_StrafeSwitchTick = Server()->Tick() + 55;
	m_ReactionTicks = IsBoss() ? 14 : 24;
	m_ShockTimer = 0;
	m_BurstShotsLeft = IsBoss() ? 4 : (2 + irandom(2));
	m_LastPainSoundTick = -100;
	m_HadSight = false;
}

void CTeeEnemy::SetEmote(int Emote, int DurationTicks)
{
	m_Emote = clamp(Emote, (int)EMOTE_NORMAL, (int)EMOTE_BLINK);
	m_EmoteStopTick = Server()->Tick() + max(1, DurationTicks);
}

void CTeeEnemy::ReleaseHook()
{
	m_HookState = HOOK_IDLE;
	m_HookedPlayer = -1;
	m_HookTick = 0;
	m_HookPos = m_Pos;
}

void CTeeEnemy::LaunchHook(vec2 Dir)
{
	if(length(Dir) < 0.001f)
		return;
	const STeeProfile &P = Profile();
	m_HookDir = normalize(Dir);
	m_HookPos = m_Pos + m_HookDir * (P.m_PhysSize * 0.8f);
	m_HookState = HOOK_FLYING;
	m_HookTick = 0;
	m_HookedPlayer = -1;
	m_HookCooldown = max(22, P.m_HookCooldownTicks - Phase() * 8);
	SetEmote(EMOTE_SURPRISE, 16);
}

void CTeeEnemy::AddShot(vec2 Pos, vec2 Vel, int Kind, float Gravity, int Damage, int Life)
{
	for(int i = 0; i < MAX_SHOTS; i++)
	{
		if(m_aShots[i].m_ID >= 0)
			continue;
		const int ID = Server()->SnapNewID();
		if(ID < 0)
			return;
		m_aShots[i].m_ID = ID;
		m_aShots[i].m_Kind = Kind;
		m_aShots[i].m_Pos = Pos;
		m_aShots[i].m_Vel = Vel;
		m_aShots[i].m_Gravity = Gravity;
		m_aShots[i].m_Damage = Damage;
		m_aShots[i].m_Life = Life;
		return;
	}
}

void CTeeEnemy::ExplodeGrenade(vec2 Pos, int Damage)
{
	GameServer()->CreateSound(Pos, SOUND_GRENADE_EXPLODE);
	GameServer()->CreateEffect(FX_EXPLOSION1, Pos);

	const float Radius = IsBoss() ? 130.0f : 115.0f;
	const CAttackSource Src = CAttackSource::Droid(NEUTRAL_BASE, m_Type);
	for(int i = 0; i < MAX_CLIENTS; i++)
	{
		CCharacter *pChr = GameServer()->GetPlayerChar(i);
		if(!pChr || !pChr->IsAlive() || pChr->m_IsBot)
			continue;
		const vec2 Diff = pChr->m_Pos - Pos;
		const float Dist = length(Diff);
		if(Dist >= Radius)
			continue;
		const float Falloff = 1.0f - (Dist / Radius) * 0.6f;
		const int Dmg = max(2, (int)(Damage * Falloff + 0.5f));
		const vec2 Dir = Dist > 0.01f ? Diff / Dist : vec2(0.0f, -1.0f);
		pChr->TakeDamage(Src, Dmg, Dir * (10.5f * Falloff) + vec2(0.0f, -3.0f), pChr->m_Pos);
	}
}

void CTeeEnemy::TickShots()
{
	const CAttackSource Src = CAttackSource::Droid(NEUTRAL_BASE, m_Type);
	CCollision *pCol = GameServer()->Collision();
	for(int i = 0; i < MAX_SHOTS; i++)
	{
		STeeShot &S = m_aShots[i];
		if(S.m_ID < 0)
			continue;

		S.m_Vel.y += S.m_Gravity;
		const vec2 PrevPos = S.m_Pos;
		const vec2 NextPos = PrevPos + S.m_Vel;
		S.m_Life--;

		vec2 HitPos = NextPos;
		const bool HitWall = pCol->IntersectLine(PrevPos, NextPos, &HitPos, 0) != 0;

		CCharacter *pHitChr = 0;
		float BestT = 2.0f;
		for(int c = 0; c < MAX_CLIENTS; c++)
		{
			CCharacter *pChr = GameServer()->GetPlayerChar(c);
			if(!pChr || !pChr->IsAlive() || pChr->m_IsBot)
				continue;
			const vec2 Center = pChr->m_Pos + vec2(0.0f, -12.0f);
			const vec2 Near = closest_point_on_line(PrevPos, HitWall ? HitPos : NextPos, Center);
			if(distance(Near, Center) < 22.0f)
			{
				const float SegLen = max(0.01f, distance(PrevPos, NextPos));
				const float t = distance(PrevPos, Near) / SegLen;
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
			if(S.m_Kind == TEE_SHOT_GRENADE)
				ExplodeGrenade(HitPos, S.m_Damage);
			else
			{
				const vec2 Force = length(S.m_Vel) > 0.01f ? normalize(S.m_Vel) * 4.5f : vec2(0.0f, -2.0f);
				pHitChr->TakeDamage(Src, S.m_Damage, Force, HitPos);
				SetEmote(EMOTE_HAPPY, 18);
			}
			RemoveShot(i);
			continue;
		}

		if(HitWall || S.m_Life <= 0)
		{
			if(S.m_Kind == TEE_SHOT_GRENADE)
				ExplodeGrenade(HitPos, S.m_Damage);
			RemoveShot(i);
			continue;
		}

		S.m_Pos = NextPos;
	}
}

CCharacter *CTeeEnemy::FindNearestPlayer(float MaxDist)
{
	CCharacter *pBest = 0;
	float Best = MaxDist;
	const bool Coop = GameServer()->m_pController->IsCoop();
	const int MaxScan = Coop ? MAX_CLIENTS : MAX_CHARACTERS;
	for(int i = 0; i < MaxScan; i++)
	{
		CCharacter *pChr = GameServer()->GetPlayerChar(i);
		if(!pChr || !pChr->IsAlive() || pChr->Invisible())
			continue;
		if(Coop && pChr->m_IsBot)
			continue;
		const float Dist = distance(pChr->m_Pos, m_Pos);
		if(Dist < Best)
		{
			Best = Dist;
			pBest = pChr;
		}
	}
	return pBest;
}

// nheir/teeworlds-inspired 1-bounce laser bank-shot finder
bool CTeeEnemy::FindLaserBounceAim(vec2 TargetPos, vec2 *pOutDir)
{
	CCollision *pCol = GameServer()->Collision();
	static const vec2 s_aProbes[8] = {
		vec2(0.0f, -1.0f), vec2(0.0f, 1.0f),
		vec2(-1.0f, 0.0f), vec2(1.0f, 0.0f),
		vec2(0.7f, -0.7f), vec2(-0.7f, -0.7f),
		vec2(0.7f, 0.7f), vec2(-0.7f, 0.7f),
	};
	for(const vec2 &Probe : s_aProbes)
	{
		vec2 BouncePt, BeforePt;
		if(!pCol->IntersectLine(m_Pos, m_Pos + Probe * 520.0f, &BouncePt, &BeforePt))
			continue;
		if(distance(m_Pos, BeforePt) + distance(BeforePt, TargetPos) > 740.0f)
			continue;
		if(!pCol->FastIntersectLine(BeforePt, TargetPos))
		{
			// Approximate reflection check: ensure incoming and outgoing rays share a surface normal
			const vec2 InDir = normalize(BeforePt - m_Pos);
			const vec2 OutDir = normalize(TargetPos - BeforePt);
			const bool HorizWall = pCol->CheckPoint(BeforePt.x, BeforePt.y + 8.0f) || pCol->CheckPoint(BeforePt.x, BeforePt.y - 8.0f);
			const bool VertWall = pCol->CheckPoint(BeforePt.x + 8.0f, BeforePt.y) || pCol->CheckPoint(BeforePt.x - 8.0f, BeforePt.y);
			vec2 Reflected = InDir;
			if(HorizWall)
				Reflected.y = -Reflected.y;
			if(VertWall)
				Reflected.x = -Reflected.x;
			if(dot(normalize(Reflected), OutDir) > 0.88f)
			{
				*pOutDir = InDir;
				return true;
			}
		}
	}
	return false;
}

// nheir/teeworlds-inspired multi-angle ceiling/wall hook-sling scanner
bool CTeeEnemy::FindHookSlingDir(vec2 TargetPos, int MoveDir, vec2 *pOutDir)
{
	CCollision *pCol = GameServer()->Collision();
	const STeeProfile &P = Profile();
	const float Facing = (float)(MoveDir != 0 ? MoveDir : m_Dir);
	static const float s_aAngles[4] = {-0.45f, -0.75f, -1.05f, -1.35f};

	vec2 BestDir(0.0f, 0.0f);
	float BestScore = -1e9f;
	for(float Ang : s_aAngles)
	{
		const vec2 Dir = normalize(vec2(cosf(Ang) * Facing, sinf(Ang)));
		vec2 Hit;
		const int Col = pCol->IntersectLine(m_Pos, m_Pos + Dir * (P.m_HookLength * 0.92f), &Hit, 0);
		if(!Col || (Col & (CCollision::COLFLAG_DEATH | CCollision::COLFLAG_INSTADEATH)))
			continue;
		const float Dist = distance(m_Pos, Hit);
		if(Dist < 75.0f)
			continue;
		// Prefer anchors that pull us upward and closer to the target
		const float Score = (m_Pos.y - Hit.y) * 1.4f - distance(Hit, TargetPos) * 0.4f;
		if(Score > BestScore)
		{
			BestScore = Score;
			BestDir = Dir;
		}
	}
	if(BestScore > -1e8f)
	{
		*pOutDir = BestDir;
		return true;
	}
	return false;
}

void CTeeEnemy::StartNinjaDash(vec2 Dir)
{
	const STeeProfile &P = Profile();
	ReleaseHook();
	m_Weapon = TEE_WEAPON_NINJA;
	m_NinjaDashDir = length(Dir) > 0.001f ? normalize(Dir) : vec2((float)m_Dir, 0.0f);
	m_AimDir = m_NinjaDashDir;
	m_Dir = m_NinjaDashDir.x >= 0.0f ? 1 : -1;
	m_NinjaDashTicks = P.m_NinjaDashTicks;
	m_Vel = m_NinjaDashDir * P.m_NinjaDashSpeed;
	m_AttackTick = Server()->Tick();
	for(bool &Hit : m_aNinjaHit)
		Hit = false;
	SetEmote(EMOTE_ANGRY, P.m_NinjaDashTicks + 14);
	GameServer()->CreateSound(m_Pos, SOUND_NINJA_FIRE);
}

void CTeeEnemy::TickNinjaDash()
{
	const STeeProfile &P = Profile();
	CCollision *pCol = GameServer()->Collision();

	m_Vel = m_NinjaDashDir * P.m_NinjaDashSpeed;
	const vec2 PrevPos = m_Pos;
	pCol->MoveBox(&m_Pos, &m_Vel, vec2(P.m_PhysSize, P.m_PhysSize), 0.0f);

	// Slice every player along the dash segment
	const CAttackSource Src = CAttackSource::Droid(NEUTRAL_BASE, m_Type);
	const int Dmg = (int)(TeeWeaponStats(TEE_WEAPON_NINJA).m_Damage * P.m_DamageScale + 0.5f);
	const float HitRadius = P.m_PhysSize * 0.85f + 18.0f;
	for(int i = 0; i < MAX_CLIENTS; i++)
	{
		if(m_aNinjaHit[i])
			continue;
		CCharacter *pChr = GameServer()->GetPlayerChar(i);
		if(!pChr || !pChr->IsAlive() || pChr->m_IsBot)
			continue;
		const vec2 Center = pChr->m_Pos + vec2(0.0f, -12.0f);
		const vec2 Near = closest_point_on_line(PrevPos, m_Pos, Center);
		if(distance(Near, Center) <= HitRadius)
		{
			m_aNinjaHit[i] = true;
			vec2 Force = m_NinjaDashDir * 12.0f + vec2(0.0f, -4.5f);
			pChr->TakeDamage(Src, Dmg, Force, Center);
			GameServer()->CreateSound(Center, SOUND_NINJA_HIT);
			SetEmote(EMOTE_HAPPY, 22);
		}
	}

	m_NinjaDashTicks--;
	if(m_NinjaDashTicks <= 0 || distance(PrevPos, m_Pos) < 4.0f)
	{
		m_NinjaDashTicks = 0;
		// Keep a nimble exit momentum like Teeworlds Ninja
		m_Vel = m_NinjaDashDir * min(12.0f, P.m_GroundSpeed);
		if(IsBoss() && m_NinjaComboLeft > 0)
		{
			m_NinjaComboLeft--;
			m_AttackTimer = 8;
			m_NinjaCooldown = 8;
		}
		else
		{
			m_NinjaCooldown = IsBoss() ? max(65, 115 - Phase() * 22) : 45;
			m_AttackTimer = (int)(20 * P.m_FireRateScale);
		}
	}
}

void CTeeEnemy::TickHook()
{
	const STeeProfile &P = Profile();
	if(m_HookCooldown > 0)
		m_HookCooldown--;

	if(m_HookState == HOOK_IDLE)
	{
		m_HookPos = m_Pos;
		return;
	}

	CCollision *pCol = GameServer()->Collision();

	if(m_HookState == HOOK_FLYING)
	{
		const vec2 NewPos = m_HookPos + m_HookDir * P.m_HookFireSpeed;
		if(distance(m_Pos, NewPos) > P.m_HookLength)
		{
			m_HookState = HOOK_RETRACTED;
			m_HookPos = m_Pos + normalize(NewPos - m_Pos) * P.m_HookLength;
			return;
		}

		// Check if hook catches a human player first
		for(int i = 0; i < MAX_CLIENTS; i++)
		{
			CCharacter *pChr = GameServer()->GetPlayerChar(i);
			if(!pChr || !pChr->IsAlive() || pChr->m_IsBot || pChr->Invisible())
				continue;
			const vec2 Center = pChr->m_Pos + vec2(0.0f, -12.0f);
			const vec2 Near = closest_point_on_line(m_HookPos, NewPos, Center);
			if(distance(Near, Center) < 28.0f && !pCol->FastIntersectLine(m_Pos, Center))
			{
				m_HookState = HOOK_GRABBED;
				m_HookedPlayer = i;
				m_HookPos = Center;
				m_HookTick = 0;
				GameServer()->CreateSound(m_HookPos, SOUND_HOOK_ATTACH_PLAYER);
				return;
			}
		}

		// Check terrain hit
		vec2 HitPos;
		const int Hit = pCol->IntersectLine(m_HookPos, NewPos, &HitPos, 0);
		if(Hit)
		{
			if(Hit & (CCollision::COLFLAG_DEATH | CCollision::COLFLAG_INSTADEATH))
			{
				m_HookState = HOOK_RETRACTED;
				m_HookPos = HitPos;
				GameServer()->CreateSound(HitPos, SOUND_HOOK_NOATTACH);
			}
			else
			{
				m_HookState = HOOK_GRABBED;
				m_HookedPlayer = -1;
				m_HookPos = HitPos;
				m_HookTick = 0;
				GameServer()->CreateSound(HitPos, SOUND_HOOK_ATTACH_GROUND);
			}
			return;
		}

		m_HookPos = NewPos;
		return;
	}

	if(m_HookState == HOOK_RETRACTED)
	{
		const vec2 Diff = m_Pos - m_HookPos;
		const float Dist = length(Diff);
		if(Dist <= P.m_HookFireSpeed * 1.2f)
		{
			ReleaseHook();
			return;
		}
		m_HookPos += (Diff / Dist) * P.m_HookFireSpeed;
		return;
	}

	if(m_HookState == HOOK_GRABBED)
	{
		m_HookTick++;
		if(m_HookTick >= P.m_HookMaxTicks)
		{
			m_HookState = HOOK_RETRACTED;
			m_HookedPlayer = -1;
			return;
		}

		if(m_HookedPlayer >= 0)
		{
			CCharacter *pChr = GameServer()->GetPlayerChar(m_HookedPlayer);
			if(!pChr || !pChr->IsAlive() || pChr->Invisible() || distance(m_Pos, pChr->m_Pos) > P.m_HookLength * 1.15f)
			{
				ReleaseHook();
				return;
			}
			m_HookPos = pChr->m_Pos + vec2(0.0f, -12.0f);
			const vec2 Diff = m_Pos - m_HookPos;
			const float Dist = length(Diff);
			if(Dist > P.m_PhysSize * 1.50f)
			{
				// Exact Teeworlds hook drag math (gamecore.cpp:337-343)
				const float Accel = P.m_HookDragAccel * (Dist / P.m_HookLength);
				const vec2 PullDir = Diff / Dist;
				pChr->AddRecoil(PullDir * Accel * 1.5f);
				m_Vel -= PullDir * Accel * 0.25f;
			}
			else
			{
				ReleaseHook();
			}
		}
		else
		{
			const vec2 Diff = m_HookPos - m_Pos;
			const float Dist = length(Diff);
			if(Dist > 46.0f + P.m_PhysSize * 0.35f)
			{
				vec2 HookVel = normalize(Diff) * P.m_HookDragAccel;
				if(HookVel.y > 0.0f)
					HookVel.y *= 0.3f;
				if((HookVel.x < 0.0f && m_Vel.x < 0.0f) || (HookVel.x > 0.0f && m_Vel.x > 0.0f))
					HookVel.x *= 0.95f;
				else
					HookVel.x *= 0.75f;

				const vec2 NewVel = m_Vel + HookVel;
				if(length(NewVel) < P.m_HookDragSpeed || length(NewVel) < length(m_Vel))
					m_Vel = NewVel;
			}
			else
			{
				// Sling release: preserve upward/forward momentum!
				ReleaseHook();
			}
		}
	}
}

void CTeeEnemy::TickPhysics(int InputDir, bool WantJump)
{
	const STeeProfile &P = Profile();
	CCollision *pCol = GameServer()->Collision();
	const vec2 Box(P.m_PhysSize, P.m_PhysSize);
	const bool WasGrounded = m_Grounded;

	m_Grounded = pCol->CheckPoint(m_Pos.x + P.m_PhysSize * 0.5f, m_Pos.y + P.m_PhysSize * 0.5f + 5.0f) ||
				 pCol->CheckPoint(m_Pos.x - P.m_PhysSize * 0.5f, m_Pos.y + P.m_PhysSize * 0.5f + 5.0f);

	if(m_Grounded)
	{
		if(!WasGrounded && m_Vel.y > 10.0f)
			GameServer()->CreateSound(m_Pos, SOUND_BODY_LAND);
		m_AirJumpsUsed = 0;
	}

	m_Vel.y += TEE_GRAVITY;

	const float MaxSpeed = m_Grounded ? P.m_GroundSpeed : P.m_AirSpeed;
	const float Accel = m_Grounded ? P.m_GroundAccel : P.m_AirAccel;
	const float Friction = m_Grounded ? TEE_GROUND_FRICTION : TEE_AIR_FRICTION;

	if(InputDir < 0)
		m_Vel.x = TeeSaturatedAdd(-MaxSpeed, MaxSpeed, m_Vel.x, -Accel);
	else if(InputDir > 0)
		m_Vel.x = TeeSaturatedAdd(-MaxSpeed, MaxSpeed, m_Vel.x, Accel);
	else
		m_Vel.x *= Friction;

	if(WantJump && m_JumpCooldown <= 0)
	{
		if(m_Grounded)
		{
			m_Vel.y = -P.m_GroundJump;
			m_JumpCooldown = IsBoss() ? 10 : 14;
			GameServer()->CreateSound(m_Pos, SOUND_PLAYER_JUMP);
		}
		else if(m_AirJumpsUsed < P.m_MaxAirJumps)
		{
			m_Vel.y = -P.m_AirJump;
			m_AirJumpsUsed++;
			m_JumpCooldown = IsBoss() ? 12 : 18;
			GameServer()->CreateSound(m_Pos, SOUND_PLAYER_AIRJUMP);
		}
	}

	if(m_JumpCooldown > 0)
		m_JumpCooldown--;

	// Exact Teeworlds player <-> player soft collision (gamecore.cpp:315-330)
	// Applied between Tee <-> Tee and Tee <-> Human Player
	for(CDroid *pDroid = (CDroid *)GameWorld()->FindFirst(CGameWorld::ENTTYPE_DROID); pDroid; pDroid = (CDroid *)pDroid->TypeNext())
	{
		if(pDroid == this || !IsTeeDroid(pDroid->m_Type) || pDroid->m_Health <= 0)
			continue;
		const CTeeEnemy *pOther = static_cast<const CTeeEnemy *>(pDroid);
		const float CombinedPhys = (P.m_PhysSize + pOther->Profile().m_PhysSize) * 0.5f;
		const float Distance = distance(m_Pos, pOther->m_Pos);
		if(Distance < CombinedPhys * 1.25f)
		{
			const vec2 Dir = Distance > 0.001f
				? (m_Pos - pOther->m_Pos) / Distance
				: vec2(this < pOther ? -1.0f : 1.0f, 0.0f);
			const float a = (CombinedPhys * 1.45f - Distance);
			float Velocity = 0.5f;
			if(length(m_Vel) > 0.0001f)
				Velocity = 1.0f - (dot(normalize(m_Vel), Dir) + 1.0f) / 2.0f;
			m_Vel += Dir * a * (Velocity * 0.75f);
			m_Vel *= 0.85f;
		}
	}
	for(int i = 0; i < MAX_CLIENTS; i++)
	{
		CCharacter *pChr = GameServer()->GetPlayerChar(i);
		if(!pChr || !pChr->IsAlive() || pChr->m_IsBot)
			continue;
		const vec2 ChrPos = pChr->m_Pos + vec2(0.0f, -12.0f);
		const float CombinedPhys = (P.m_PhysSize + 28.0f) * 0.5f;
		const float Distance = distance(m_Pos, ChrPos);
		if(Distance < CombinedPhys * 1.25f && Distance > 0.001f)
		{
			const vec2 Dir = (m_Pos - ChrPos) / Distance;
			const float a = (CombinedPhys * 1.45f - Distance);
			float Velocity = 0.5f;
			if(length(m_Vel) > 0.0001f)
				Velocity = 1.0f - (dot(normalize(m_Vel), Dir) + 1.0f) / 2.0f;
			m_Vel += Dir * a * (Velocity * 0.75f);
			m_Vel *= 0.85f;
		}
	}

	// Clamp velocity to Teeworlds sane bound
	if(length(m_Vel) > 6000.0f)
		m_Vel = normalize(m_Vel) * 6000.0f;

	// Exact Teeworlds VelocityRamp + MoveBox (gamecore.cpp:373-380)
	const float RampValue = TeeVelocityRamp(length(m_Vel) * 50.0f, TEE_VELRAMP_START, TEE_VELRAMP_RANGE, TEE_VELRAMP_CURVATURE);
	m_Vel.x *= RampValue;

	vec2 NewPos = m_Pos;
	pCol->MoveBox(&NewPos, &m_Vel, Box, 0.0f);

	m_Vel.x *= (1.0f / RampValue);

	// Exact Teeworlds swept hard collision between Tees (gamecore.cpp:382-411)
	const float MoveDist = distance(m_Pos, NewPos);
	if(MoveDist > 0.001f)
	{
		const int End = (int)MoveDist + 1;
		vec2 LastPos = m_Pos;
		bool Blocked = false;
		for(int s = 0; s < End && !Blocked; s++)
		{
			const float a = s / MoveDist;
			const vec2 Pos = mix(m_Pos, NewPos, a);
			for(CDroid *pDroid = (CDroid *)GameWorld()->FindFirst(CGameWorld::ENTTYPE_DROID); pDroid; pDroid = (CDroid *)pDroid->TypeNext())
			{
				if(pDroid == this || !IsTeeDroid(pDroid->m_Type) || pDroid->m_Health <= 0)
					continue;
				const CTeeEnemy *pOther = static_cast<const CTeeEnemy *>(pDroid);
				const float CombinedPhys = (P.m_PhysSize + pOther->Profile().m_PhysSize) * 0.5f;
				const float D = distance(Pos, pOther->m_Pos);
				if(D < CombinedPhys && D >= 0.0f)
				{
					if(a > 0.0f)
						m_Pos = LastPos;
					else if(distance(NewPos, pOther->m_Pos) > D)
						m_Pos = NewPos;
					Blocked = true;
					break;
				}
			}
			LastPos = Pos;
		}
		if(!Blocked)
			m_Pos = NewPos;
	}
	else
	{
		m_Pos = NewPos;
	}

	const float WorldW = pCol->GetWidth() * 32.0f - 32.0f;
	const float WorldH = pCol->GetHeight() * 32.0f - 32.0f;
	m_Pos.x = clamp(m_Pos.x, 32.0f, WorldW);
	m_Pos.y = clamp(m_Pos.y, 32.0f, WorldH);
}

void CTeeEnemy::FireActiveWeapon(CCharacter *pTarget, bool HasSight)
{
	if(!pTarget)
		return;

	const STeeProfile &P = Profile();
	const STeeWeaponStats Stats = TeeWeaponStats(m_Weapon);
	const CAttackSource Src = CAttackSource::Droid(NEUTRAL_BASE, m_Type);
	const vec2 TargetCenter = pTarget->m_Pos + vec2(0.0f, -12.0f);
	const vec2 TargetVel = pTarget->GetVel();

	const float PhaseSpeedup = IsBoss() ? (1.0f - Phase() * 0.14f) : 1.0f;
	const int Delay = max(8, (int)(Stats.m_FireDelayTicks * P.m_FireRateScale * PhaseSpeedup + 0.5f));
	const int Dmg = max(1, (int)(Stats.m_Damage * P.m_DamageScale + 0.5f));

	if(m_Weapon == TEE_WEAPON_NINJA)
	{
		// Boss uses partial lead; minion dashes with slight human-like aim jitter
		const vec2 TargetLeadVel = IsBoss() ? TargetVel * 0.55f : vec2(0.0f, 0.0f);
		vec2 DashDir = TeePredictLinearAim(m_Pos, TargetCenter, TargetLeadVel, P.m_NinjaDashSpeed);
		const float Jitter = (frandom() - frandom()) * (IsBoss() ? 0.07f : 0.14f);
		const float Ang = atan2f(DashDir.y, DashDir.x) + Jitter;
		DashDir = vec2(cosf(Ang), sinf(Ang));
		if(IsBoss() && Phase() >= 2 && m_NinjaComboLeft <= 0)
			m_NinjaComboLeft = 1; // Phase 2 Boss chains a double Ninja dash!
		StartNinjaDash(DashDir);
		return;
	}

	vec2 Dir = length(m_AimDir) > 0.001f ? normalize(m_AimDir) : vec2((float)m_Dir, 0.0f);
	if(m_Weapon == TEE_WEAPON_GUN || m_Weapon == TEE_WEAPON_SHOTGUN)
	{
		// CSTT/Ninslash style: minion aims directly with human-like spread; Boss uses gentle partial lead
		Dir = IsBoss()
			? TeePredictLinearAim(m_Pos, TargetCenter, TargetVel * 0.5f, Stats.m_ProjectileSpeed)
			: normalize(TargetCenter - m_Pos);
	}
	else if(m_Weapon == TEE_WEAPON_GRENADE)
	{
		Dir = TeeSolveGrenadeAim(m_Pos, TargetCenter, IsBoss() ? TargetVel * 0.5f : vec2(0.0f, 0.0f),
								 Stats.m_ProjectileSpeed, Stats.m_Gravity);
	}
	else if(m_Weapon == TEE_WEAPON_RIFLE && !HasSight)
	{
		if(!IsBoss())
			return;
		vec2 BounceDir;
		if(!FindLaserBounceAim(TargetCenter, &BounceDir))
			return;
		Dir = BounceDir;
	}

	// Realistic CSTT-style human aim inaccuracy (wider when target moves fast, tighter for Boss Tee)
	if(m_Weapon != TEE_WEAPON_HAMMER)
	{
		const float MoveSpread = clamp(length(TargetVel) * 0.012f, 0.0f, 0.10f);
		const float BaseJitter = IsBoss() ? 0.065f : 0.16f;
		const float Jitter = (frandom() - frandom()) * (BaseJitter + MoveSpread);
		const float Ang = atan2f(Dir.y, Dir.x) + Jitter;
		Dir = vec2(cosf(Ang), sinf(Ang));
	}

	m_AimDir = Dir;
	if(fabsf(Dir.x) > 0.05f)
		m_Dir = Dir.x >= 0.0f ? 1 : -1;

	const vec2 SpawnPos = m_Pos + Dir * (P.m_PhysSize * 0.78f);
	m_AttackTick = Server()->Tick();
	m_AttackTimer = Delay;
	// CSTT/Ninslash burst rhythm: after a short burst, pause briefly so players can dodge & counterattack
	if(--m_BurstShotsLeft <= 0)
	{
		m_BurstShotsLeft = IsBoss() ? (3 + irandom(3)) : (2 + irandom(2));
		m_AttackTimer += IsBoss() ? (16 + irandom(12)) : (32 + irandom(22));
	}
	SetEmote(EMOTE_ANGRY, 22);

	switch(m_Weapon)
	{
		case TEE_WEAPON_HAMMER:
		{
			GameServer()->CreateSound(m_Pos, SOUND_TOOL_FIRE);
			const vec2 HitCenter = m_Pos + Dir * (P.m_PhysSize * 1.1f);
			const float Reach = P.m_PhysSize * 1.6f + 22.0f;
			bool HitAny = false;
			for(int i = 0; i < MAX_CLIENTS; i++)
			{
				CCharacter *pChr = GameServer()->GetPlayerChar(i);
				if(!pChr || !pChr->IsAlive() || pChr->m_IsBot)
					continue;
				const vec2 ChrCenter = pChr->m_Pos + vec2(0.0f, -12.0f);
				if(distance(HitCenter, ChrCenter) > Reach)
					continue;
				vec2 Force = normalize(ChrCenter - m_Pos + vec2(0.0f, -8.0f)) * (IsBoss() ? 14.5f : 11.0f);
				Force.y -= 4.0f;
				pChr->TakeDamage(Src, Dmg, Force, ChrCenter);
				HitAny = true;
			}
			if(HitAny)
			{
				GameServer()->CreateSound(HitCenter, SOUND_TOOL_HIT);
				SetEmote(EMOTE_HAPPY, 22);
			}
			break;
		}
		case TEE_WEAPON_GUN:
		{
			GameServer()->CreateSound(m_Pos, SOUND_GUN_FIRE);
			AddShot(SpawnPos, Dir * Stats.m_ProjectileSpeed, TEE_SHOT_GUN, Stats.m_Gravity, Dmg, Stats.m_LifeTicks);
			break;
		}
		case TEE_WEAPON_SHOTGUN:
		{
			GameServer()->CreateSound(m_Pos, SOUND_SHOTGUN_FIRE);
			const int Count = IsBoss() ? 7 : 5;
			const float Step = 0.068f;
			const float BaseAngle = atan2f(Dir.y, Dir.x);
			const float Half = (Count - 1) * 0.5f;
			for(int k = 0; k < Count; k++)
			{
				const float Ang = BaseAngle + (k - Half) * Step;
				const vec2 PelDir(cosf(Ang), sinf(Ang));
				AddShot(SpawnPos, PelDir * Stats.m_ProjectileSpeed, TEE_SHOT_SHOTGUN, Stats.m_Gravity, Dmg, Stats.m_LifeTicks);
			}
			break;
		}
		case TEE_WEAPON_GRENADE:
		{
			GameServer()->CreateSound(m_Pos, SOUND_GRENADE_FIRE);
			AddShot(SpawnPos, Dir * Stats.m_ProjectileSpeed, TEE_SHOT_GRENADE, Stats.m_Gravity, Dmg, Stats.m_LifeTicks);
			break;
		}
		case TEE_WEAPON_RIFLE:
		{
			GameServer()->CreateSound(m_Pos, SOUND_RIFLE_FIRE);
			new CLaser(GameWorld(), m_Pos, Dir, IsBoss() ? 820.0f : 700.0f, Src, Dmg, 100);
			break;
		}
		default:
			break;
	}
}

void CTeeEnemy::TakeDamage(vec2 Force, int Dmg, const CAttackSource &Source, vec2 Pos)
{
	if(m_Health <= 0)
		return;
	CDroid::TakeDamage(Force, Dmg, Source, Pos);
	// Boss Tee resists excessive knockback and Ninja Dash stays on course
	if(m_NinjaDashTicks <= 0)
		m_Vel += Force * (IsBoss() ? 0.25f : 0.65f);
	m_DamageTakenTick = Server()->Tick();
	SetEmote(EMOTE_PAIN, 20);
	if(m_Health <= 0)
	{
		ReleaseHook();
		m_NinjaDashTicks = 0;
		GameServer()->CreateSound(m_Pos, SOUND_TEE_CRY);
		GameServer()->CreateSound(m_Pos, SOUND_PLAYER_DIE);
		if(GameServer()->m_pController)
		{
			if(IsBoss())
			{
				const StaticWeaponType SecondPool[3] = {SW_TEE_RIFLE, SW_TEE_GRENADE, SW_TEE_SHOTGUN};
				GameServer()->m_pController->DropWeapon(
					m_Pos, vec2(-4.5f, -7.5f), GameServer()->NewWeapon(CWeaponCatalog::Static(SW_TEE_NINJA)));
				GameServer()->m_pController->DropWeapon(
					m_Pos, vec2(4.5f, -7.5f), GameServer()->NewWeapon(CWeaponCatalog::Static(SecondPool[irandom(3)])));
			}
			else
			{
				const StaticWeaponType DropType = TeeWeaponToStaticType(m_PrimaryWeapon);
				GameServer()->m_pController->DropWeapon(
					m_Pos, vec2((frandom() - 0.5f) * 6.0f, -6.5f), GameServer()->NewWeapon(CWeaponCatalog::Static(DropType)));
			}
		}
	}
	else
	{
		// Authentic Teeworlds Tee pain voices (throttled to avoid audio spam on rapid hits)
		if(Server()->Tick() >= m_LastPainSoundTick + 10)
		{
			GameServer()->CreateSound(m_Pos, Dmg >= 28 ? SOUND_PLAYER_PAIN_LONG : SOUND_PLAYER_PAIN_SHORT);
			m_LastPainSoundTick = Server()->Tick();
		}
		// CSTT/InvasionAI-style damage flinch briefly disrupts minion Tee firing
		if(!IsBoss() && Dmg > 0 && frandom() < 0.45f)
			m_ShockTimer = max(m_ShockTimer, clamp(5 + Dmg / 4, 5, 16));
	}
}

void CTeeEnemy::Tick()
{
	if(DespawnIfUnsnapped())
		return;

	TickShots();

	if(m_Health <= 0)
	{
		ReleaseHook();
		m_NinjaDashTicks = 0;
		m_Status = DROIDSTATUS_TERMINATED;
		if(m_DeathTick == 0)
			m_DeathTick = Server()->Tick();
		bool AnyShot = false;
		for(const auto &S : m_aShots)
			if(S.m_ID >= 0)
				AnyShot = true;
		if(!AnyShot || Server()->Tick() > m_DeathTick + Server()->TickSpeed() * 2)
			GameServer()->m_World.DestroyEntity(this);
		return;
	}

	if(m_Status != DROIDSTATUS_IDLE && Server()->Tick() > m_DamageTakenTick + 10)
		m_Status = DROIDSTATUS_IDLE;

	if(m_NinjaCooldown > 0)
		m_NinjaCooldown--;

	if(m_EmoteStopTick && Server()->Tick() >= m_EmoteStopTick)
	{
		m_Emote = EMOTE_NORMAL;
		m_EmoteStopTick = 0;
	}
	else if(m_Emote == EMOTE_NORMAL && (Server()->Tick() + m_ID * 17) % 240 == 0)
	{
		SetEmote(EMOTE_BLINK, 6);
	}

	// Active Ninja Katana Dash takes full control of motion
	if(m_NinjaDashTicks > 0)
	{
		TickNinjaDash();
		m_Anim = DROIDANIM_CHARGE;
		return;
	}

	const STeeProfile &P = Profile();
	CCharacter *pTarget = FindNearestPlayer(IsBoss() ? 1800.0f : 1400.0f);
	int InputDir = 0;
	bool WantJump = false;

	if(pTarget)
	{
		const vec2 TargetCenter = pTarget->m_Pos + vec2(0.0f, -12.0f);
		const vec2 ToTarget = TargetCenter - m_Pos;
		const float Dist = length(ToTarget);
		if(Dist > 0.01f)
		{
			// Smooth human-like aim tracking instead of instant aimbot snapping
			const float CurAng = atan2f(m_AimDir.y, m_AimDir.x);
			const float WantAng = atan2f(ToTarget.y, ToTarget.x);
			float Diff = WantAng - CurAng;
			while(Diff > pi) Diff -= 2.0f * pi;
			while(Diff < -pi) Diff += 2.0f * pi;
			const float MaxTurn = IsBoss() ? 0.22f : 0.13f;
			const float NewAng = CurAng + clamp(Diff, -MaxTurn, MaxTurn);
			m_AimDir = vec2(cosf(NewAng), sinf(NewAng));
		}
		if(fabsf(ToTarget.x) > 8.0f)
			m_Dir = ToTarget.x >= 0.0f ? 1 : -1;

		CCollision *pCol = GameServer()->Collision();
		const bool HasSight = !pCol->FastIntersectLine(m_Pos, TargetCenter);
		if(HasSight && !m_HadSight)
			m_ReactionTicks = IsBoss() ? (10 + irandom(8)) : (18 + irandom(12));
		m_HadSight = HasSight;
		if(m_ReactionTicks > 0)
			m_ReactionTicks--;
		if(m_ShockTimer > 0)
			m_ShockTimer--;

		const bool HookedTarget = m_HookedPlayer == pTarget->GetPlayer()->GetCID();
		const bool NinjaReady = m_NinjaCooldown <= 0;

		// Dynamic weapon choice: Boss Tee switches fluidly across ALL 6 weapons; minion Tees use their variant + close Hammer
		if(IsBoss())
		{
			if(Server()->Tick() >= m_WeaponSwitchTick || HookedTarget || Dist < 95.0f || (NinjaReady && m_NinjaComboLeft > 0))
			{
				m_WeaponRoll++;
				const int NewWeapon = TeeBossChooseWeapon(Dist, HasSight, HookedTarget, NinjaReady, Phase(), m_WeaponRoll);
				if(NewWeapon != m_Weapon)
				{
					m_Weapon = NewWeapon;
					GameServer()->CreateSound(m_Pos, SOUND_WEAPON_SWITCH);
				}
				m_WeaponSwitchTick = Server()->Tick() + max(24, 54 - Phase() * 12) + irandom(24);
			}
		}
		else
		{
			if(m_PrimaryWeapon == TEE_WEAPON_NINJA)
				m_Weapon = (Dist < 85.0f && !NinjaReady) ? TEE_WEAPON_HAMMER : TEE_WEAPON_NINJA;
			else if(Dist < 85.0f || HookedTarget)
				m_Weapon = TEE_WEAPON_HAMMER;
			else
				m_Weapon = m_PrimaryWeapon;
		}

		const STeeWeaponStats Stats = TeeWeaponStats(m_Weapon);

		if(Server()->Tick() >= m_StrafeSwitchTick)
		{
			m_StrafeDir = -m_StrafeDir;
			m_StrafeSwitchTick = Server()->Tick() + (IsBoss() ? 36 : 52) + irandom(45);
		}

		// Agile positioning & strafing
		const bool Aggressive = (m_Weapon == TEE_WEAPON_HAMMER || m_Weapon == TEE_WEAPON_NINJA || m_Weapon == TEE_WEAPON_SHOTGUN);
		if(!HasSight || Dist > Stats.m_PreferredRange * (Aggressive ? 0.9f : 1.05f))
			InputDir = ToTarget.x >= 0.0f ? 1 : -1;
		else if(!Aggressive && Dist < Stats.m_PreferredRange * 0.48f)
			InputDir = ToTarget.x >= 0.0f ? -1 : 1;
		else
			InputDir = m_StrafeDir;

		// Obstacle / ledge / evasion jump
		const bool WallAhead = InputDir != 0 &&
			pCol->TestBox(m_Pos + vec2(InputDir * (P.m_PhysSize * 0.85f), -4.0f), vec2(P.m_PhysSize, P.m_PhysSize));
		const bool TargetAbove = ToTarget.y < -68.0f;
		const bool BossEvadeJump = IsBoss() && m_Grounded && (Server()->Tick() + m_ID * 13) % 85 == 0;
		if(WallAhead || BossEvadeJump || (TargetAbove && (m_Grounded || m_Vel.y > 1.2f)))
			WantJump = true;

		// Grappling hook: combat pull OR ceiling/wall hook-sling (less spammy on minion Tees)
		if(m_HookState == HOOK_IDLE && m_HookCooldown <= 0 && m_ReactionTicks <= 0)
		{
			if(HasSight && Dist > 125.0f && Dist < P.m_HookLength * 0.82f &&
			   (IsBoss() || ((m_PrimaryWeapon == TEE_WEAPON_HAMMER || m_PrimaryWeapon == TEE_WEAPON_SHOTGUN) && irandom(3) == 0)))
			{
				const vec2 HookDir = IsBoss()
					? TeePredictLinearAim(m_Pos, TargetCenter, pTarget->GetVel() * 0.45f, P.m_HookFireSpeed)
					: normalize(TargetCenter - m_Pos);
				LaunchHook(HookDir);
			}
			else if(TargetAbove || WallAhead || (IsBoss() && Dist > 340.0f))
			{
				vec2 SlingDir;
				if(FindHookSlingDir(TargetCenter, InputDir, &SlingDir))
					LaunchHook(SlingDir);
			}
		}

		if(m_AttackTimer > 0)
			m_AttackTimer--;
		else if(m_ReactionTicks <= 0 && m_ShockTimer <= 0)
		{
			const bool CanFireIndirect = (m_Weapon == TEE_WEAPON_GRENADE && Dist < 560.0f) || (IsBoss() && m_Weapon == TEE_WEAPON_RIFLE);
			const bool InRange = Dist <= max(Stats.m_PreferredRange * 1.25f, 115.0f);
			if(InRange && (HasSight || CanFireIndirect))
			{
				if(m_Weapon != TEE_WEAPON_NINJA || NinjaReady)
					FireActiveWeapon(pTarget, HasSight);
			}
		}
	}
	else
	{
		m_HadSight = false;
		if(m_AttackTimer > 0)
			m_AttackTimer--;
		if(m_HookState != HOOK_IDLE)
			ReleaseHook();
	}

	TickHook();
	TickPhysics(InputDir, WantJump);

	m_Anim = fabsf(m_Vel.x) > 0.6f ? DROIDANIM_MOVE : DROIDANIM_IDLE;
}

void CTeeEnemy::Snap(int SnappingClient)
{
	if(IsBoss())
	{
		if(SnappingClient >= 0)
		{
			CPlayer *pPlayer = GameServer()->m_apPlayers[SnappingClient];
			if(pPlayer && distance(pPlayer->m_ViewPos, m_Pos) > 2200.0f)
				return;
		}
	}
	else if(NetworkClipped(SnappingClient))
		return;
	m_SnapTick = Server()->Tick();

	for(const auto &S : m_aShots)
	{
		if(S.m_ID < 0)
			continue;
		CNetObj_BossShot *pShot = static_cast<CNetObj_BossShot *>(
			Server()->SnapNewItem(NETOBJTYPE_BOSSSHOT, S.m_ID, sizeof(CNetObj_BossShot)));
		if(!pShot)
			continue;
		pShot->m_X = (int)S.m_Pos.x;
		pShot->m_Y = (int)S.m_Pos.y;
		pShot->m_VelX = (int)(S.m_Vel.x * 100.0f);
		pShot->m_VelY = (int)(S.m_Vel.y * 100.0f);
		pShot->m_Kind = S.m_Kind;
	}

	if(m_Health <= 0)
		return;

	CNetObj_Droid *pDroid = static_cast<CNetObj_Droid *>(
		Server()->SnapNewItem(NETOBJTYPE_DROID, m_ID, sizeof(CNetObj_Droid)));
	if(!pDroid)
		return;
	pDroid->m_X = (int)m_Pos.x;
	pDroid->m_Y = (int)m_Pos.y;
	pDroid->m_Angle = (int)(atan2f(m_AimDir.y, m_AimDir.x) * 256.0f);
	pDroid->m_AttackTick = m_AttackTick;
	pDroid->m_Type = m_Type;
	pDroid->m_Status = m_Status;
	pDroid->m_Anim = m_Anim;
	pDroid->m_Dir = m_Dir;

	CNetObj_TeeState *pState = static_cast<CNetObj_TeeState *>(
		Server()->SnapNewItem(NETOBJTYPE_TEESTATE, m_ID, sizeof(CNetObj_TeeState)));
	if(!pState)
		return;
	pState->m_VelX = (int)(m_Vel.x * 256.0f);
	pState->m_VelY = (int)(m_Vel.y * 256.0f);
	pState->m_Weapon = m_Weapon;
	pState->m_Emote = m_Emote;
	pState->m_Skin = m_Skin;
	pState->m_HookState = m_HookState;
	pState->m_HookX = (int)m_HookPos.x;
	pState->m_HookY = (int)m_HookPos.y;
	pState->m_Grounded = m_Grounded ? 1 : 0;
	pState->m_Flags = (IsBoss() ? TEE_FLAG_BOSS : 0) |
					  (m_NinjaDashTicks > 0 ? TEE_FLAG_NINJA_DASH : 0) |
					  (m_AirJumpsUsed > 0 ? TEE_FLAG_AIRJUMP_USED : 0);

	if(!IsBoss())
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
	pStatus->m_ArmOut = m_HookState != HOOK_IDLE ? 1 : 0;
	pStatus->m_ArmX = (int)m_HookPos.x;
	pStatus->m_ArmY = (int)m_HookPos.y;
}

void CTeeEnemy::DebugState(char *pBuffer, int Size) const
{
	str_format(pBuffer, Size, "tee boss=%d phase=%d weapon=%d skin=%d emote=%d hook=%d dash=%d health=%d/%d pos=%.0f,%.0f vel=%.1f,%.1f",
		IsBoss() ? 1 : 0, Phase(), m_Weapon, m_Skin, m_Emote, m_HookState, m_NinjaDashTicks, m_Health, m_MaxHealth, m_Pos.x, m_Pos.y, m_Vel.x, m_Vel.y);
}
