

#include <engine/demo.h>
#include <engine/engine.h>
#include <engine/graphics.h>
#include <engine/gamepad.h>
#include <engine/shared/config.h>
#include <generated/protocol.h>
#include <generated/game_data.h>

#include <game/flail.h>
#include <game/scissors.h>
#include <game/special_weapons.h>
#include <game/gamecore.h> // get_angle
#include <game/npc.h>
#include <game/pve/pve_roguelite.h>
#include <game/weapons/weapon_catalog.h>
#include <game/client/gameclient.h>
#include <game/client/ui.h>
#include <game/client/render.h>
#include <game/client/animdata.h>

#include <game/client/customstuff.h>
#include <game/client/customstuff/playerinfo.h>

#include <game/client/components/flow.h>
#include <game/client/components/skins.h>
#include <game/client/components/effects.h>
#include <game/client/components/pve_roguelite.h>
#include <game/client/components/tracer.h>
#include <game/client/components/sounds.h>
#include <game/client/components/controls.h>
#include <game/client/weapon_resources.h>

#include "players.h"

namespace
{
struct CRenderCharacter : public CNetObj_Character
{
	CWeaponSpec m_WeaponSpec;

	CRenderCharacter &operator=(const CNetObj_Character &Other)
	{
		static_cast<CNetObj_Character &>(*this) = Other;
		if(!CWeaponCatalog::TryFromProtocol(Other.m_WeaponDefinitionId, Other.m_WeaponLevel, &m_WeaponSpec))
			m_WeaponSpec = {};
		return *this;
	}
};

float FireCameraImpulse(const CWeaponCombatProfile &Combat, const CWeaponVisualProfile &Visual)
{
	if(Combat.m_ProjectileDamage <= 0.0f && Combat.m_ExplosionDamage <= 0.0f)
		return 0.0f;
	float Impulse = clamp(Visual.m_RenderRecoil * 0.12f, 0.35f, 2.4f);
	if(Combat.m_ExplosiveProjectile)
		Impulse += 0.8f;
	else if(Combat.m_FiringType == WFT_MELEE)
		Impulse += 0.4f;
	else if(Combat.m_FlameAmount > 0.0f || Combat.m_ElectroAmount > 0.0f)
		Impulse *= 0.55f;
	return min(3.2f, Impulse);
}
} // namespace

void CPlayers::RenderHand(CTeeRenderInfo *pInfo, vec2 CenterPos, vec2 Dir, float AngleOffset, vec2 PostRotOffset)
{
	// for drawing hand
	// const skin *s = skin_get(skin_id);

	float BaseSize = 16.0f;
	// dir = normalize(hook_pos-pos);

	vec2 HandPos = CenterPos + Dir;
	float Angle = GetAngle(Dir);
	if(Dir.x < 0)
		Angle -= AngleOffset;
	else
		Angle += AngleOffset;

	vec2 DirX = Dir;
	vec2 DirY(-Dir.y, Dir.x);

	if(Dir.x < 0)
		DirY = -DirY;

	HandPos += DirX * PostRotOffset.x;
	HandPos += DirY * PostRotOffset.y;

	// Graphics()->TextureSet(data->m_aImages[IMAGE_CHAR_DEFAULT].id);
	Graphics()->TextureSet(pInfo->m_HandTexture);
	Graphics()->QuadsBegin();
	Graphics()->SetColor(pInfo->m_ColorSkin.r, pInfo->m_ColorSkin.g, pInfo->m_ColorSkin.b, pInfo->m_ColorSkin.a);

	// two passes
	// for (int i = 0; i < 2; i++)
	{
		// bool OutLine = i == 0;

		// RenderTools()->SelectSprite(OutLine?SPRITE_TEE_HAND_OUTLINE:SPRITE_TEE_HAND, 0, 0, 0);
		RenderTools()->SelectSprite(SPRITE_HAND1_4);
		Graphics()->QuadsSetRotation(Angle);
		IGraphics::CQuadItem QuadItem(HandPos.x, HandPos.y, 2 * BaseSize, 2 * BaseSize);
		Graphics()->QuadsDraw(&QuadItem, 1);
	}

	Graphics()->QuadsSetRotation(0);
	Graphics()->QuadsEnd();
}

inline float NormalizeAngular(float f)
{
	return fmod(f + pi * 2, pi * 2);
}

inline float AngularMixDirection(float Src, float Dst)
{
	return sinf(Dst - Src) > 0 ? 1 : -1;
}
inline float AngularDistance(float Src, float Dst)
{
	return asinf(sinf(Dst - Src));
}

inline float AngularApproach(float Src, float Dst, float Amount)
{
	float d = AngularMixDirection(Src, Dst);
	float n = Src + Amount * d;
	if(AngularMixDirection(n, Dst) != d)
		return Dst;
	return n;
}

void CPlayers::RenderHook(const CNetObj_Character *pPrevChar,
						  const CNetObj_Character *pPlayerChar,
						  const CNetObj_PlayerInfo *pPrevInfo,
						  const CNetObj_PlayerInfo *pPlayerInfo)
{
	CRenderCharacter Prev;
	CRenderCharacter Player;
	Prev = *pPrevChar;
	Player = *pPlayerChar;
	CNetObj_PlayerInfo pInfo = *pPlayerInfo;
	CPlayerInfo *pCustomPlayerInfo = &CustomStuff()->m_aPlayerInfo[pInfo.m_ClientID];

	float IntraTick = Client()->IntraGameTick();

	// use preditect players if needed
	if(pInfo.m_Local && g_Config.m_ClPredict && Client()->State() != IClient::STATE_DEMOPLAYBACK)
	{
		if(!m_pClient->m_Snap.m_pLocalCharacter ||
		   (m_pClient->m_Snap.m_pGameInfoObj &&
			m_pClient->m_Snap.m_pGameInfoObj->m_GameStateFlags & GAMESTATEFLAG_GAMEOVER))
		{
		}
		else if(m_pClient->m_PredictedChar.IsReady() && m_pClient->m_PredictedPrevChar.IsReady())
		{
			// apply predicted results
			m_pClient->m_PredictedChar.Write(&Player);
			m_pClient->m_PredictedPrevChar.Write(&Prev);
			IntraTick = Client()->PredIntraGameTick();
		}
	}

	vec2 Position = mix(vec2(Prev.m_X, Prev.m_Y), vec2(Player.m_X, Player.m_Y), IntraTick);

	// draw hook
	if(Prev.m_HookState > 0 && Player.m_HookState > 0)
	{
		Graphics()->TextureSet(g_pData->m_aImages[IMAGE_HOOK].m_Id);
		Graphics()->QuadsBegin();

		vec2 Pos = Position + vec2(0, -4);
		vec2 HookPos;

		if(Player.m_HookState == HOOK_GRABBEDBALL)
		{
			HookPos = mix(vec2(m_pClient->m_PredictedPrevBall.m_Pos.x, m_pClient->m_PredictedPrevBall.m_Pos.y),
						  vec2(m_pClient->m_PredictedBall.m_Pos.x, m_pClient->m_PredictedBall.m_Pos.y),
						  Client()->IntraGameTick());
		}
		else if(pPlayerChar->m_HookedPlayer != -1 && Player.m_HookState != HOOK_GRABBEDDROID)
		{
			if(m_pClient->m_Snap.m_pLocalInfo &&
			   pPlayerChar->m_HookedPlayer == m_pClient->m_Snap.m_pLocalInfo->m_ClientID)
			{
				if(Client()->State() == IClient::STATE_DEMOPLAYBACK) // only use prediction if needed
					HookPos = vec2(m_pClient->m_LocalCharacterPos.x, m_pClient->m_LocalCharacterPos.y);
				else
					HookPos = mix(vec2(m_pClient->m_PredictedPrevChar.m_Pos.x, m_pClient->m_PredictedPrevChar.m_Pos.y),
								  vec2(m_pClient->m_PredictedChar.m_Pos.x, m_pClient->m_PredictedChar.m_Pos.y),
								  Client()->PredIntraGameTick());
			}
			else if(pInfo.m_Local && pPlayerChar->m_HookedPlayer >= 0 &&
					pPlayerChar->m_HookedPlayer < MAX_CHARACTERS &&
					m_pClient->m_Snap.m_aCharacters[pPlayerChar->m_HookedPlayer].m_Active)
			{
				HookPos = mix(vec2(m_pClient->m_Snap.m_aCharacters[pPlayerChar->m_HookedPlayer].m_Prev.m_X,
								   m_pClient->m_Snap.m_aCharacters[pPlayerChar->m_HookedPlayer].m_Prev.m_Y),
							  vec2(m_pClient->m_Snap.m_aCharacters[pPlayerChar->m_HookedPlayer].m_Cur.m_X,
								   m_pClient->m_Snap.m_aCharacters[pPlayerChar->m_HookedPlayer].m_Cur.m_Y),
							  Client()->IntraGameTick());
			}
			else
				HookPos = mix(vec2(pPrevChar->m_HookX, pPrevChar->m_HookY),
							  vec2(pPlayerChar->m_HookX, pPlayerChar->m_HookY),
							  Client()->IntraGameTick());
		}
		else
			HookPos = mix(vec2(Prev.m_HookX, Prev.m_HookY), vec2(Player.m_HookX, Player.m_HookY), IntraTick);

		Pos -= normalize(Pos - HookPos) * 12;
		float d = distance(Pos, HookPos);
		vec2 Dir = normalize(Pos - HookPos);

		Graphics()->QuadsSetRotation(GetAngle(Dir) + pi);

		// render head
		Graphics()->QuadsSetSubset(1.0f / 4, 0, 1.0f / 4 + 0.5f, 1);
		IGraphics::CQuadItem QuadItem(HookPos.x, HookPos.y, 24, 16);
		Graphics()->QuadsDraw(&QuadItem, 1);

		// render chain
		Graphics()->QuadsSetSubset(0, 0, 1.0f / 4, 1);
		IGraphics::CQuadItem Array[1024];
		int i = 0;
		for(float f = 24; f < d && i < 1024; f += 24, i++)
		{
			float l = 24;
			vec2 p = HookPos + Dir * f;

			if(length(Dir * f) > d - 24)
			{
				l = 24 - (length(Dir * f) - (d - 24));
				p = HookPos + Dir * (f + (l - 24) / 2);
			}

			Array[i] = IGraphics::CQuadItem(p.x, p.y, l, 16);
		}

		Graphics()->QuadsDraw(Array, i);
		Graphics()->QuadsSetRotation(0);
		Graphics()->QuadsEnd();

		// RenderHand(&RenderInfo, Position, normalize(HookPos-Pos), -pi/2, vec2(20, 0));

		pCustomPlayerInfo->m_Hooking = true;
		pCustomPlayerInfo->m_HookDir = normalize(HookPos - Pos);
	}
	else
		pCustomPlayerInfo->m_Hooking = false;
}

void CPlayers::RenderPlayer(const CNetObj_Character *pPrevChar,
							const CNetObj_Character *pPlayerChar,
							const CNetObj_PlayerInfo *pPrevInfo,
							const CNetObj_PlayerInfo *pPlayerInfo)
{
	if(pPlayerChar->m_PlayerFlags & PLAYERFLAG_DROID)
	{
		if(pPlayerInfo->m_Local)
			CustomStuff()->m_LocalAlive = true;
		return;
	}

	CRenderCharacter Prev;
	CRenderCharacter Player;
	Prev = *pPrevChar;
	Player = *pPlayerChar;
	CResolvedWeaponProfile WeaponProfile{};
	const bool HasWeapon = CWeaponCatalog::TryResolve(Player.m_WeaponSpec, &WeaponProfile);
	const CWeaponDefinition &WeaponDefinition = WeaponProfile.m_Definition;
	const CWeaponCombatProfile &WeaponCombat = WeaponProfile.m_Combat;
	const CWeaponVisualProfile &WeaponVisual = WeaponProfile.m_Visual;
	const bool WeaponIsStatic = HasWeapon && WeaponDefinition.m_Kind == EWeaponDefinitionKind::Static;
	const bool IsCompactGun = HasWeapon && WeaponHasBehavior(WeaponDefinition, WEAPON_BEHAVIOR_COMPACT_GUN_HANDS);
	const bool IsTool = HasWeapon && WeaponHasBehavior(WeaponDefinition, WEAPON_BEHAVIOR_TOOL);
	const bool IsClaw = HasWeapon && WeaponHasBehavior(WeaponDefinition, WEAPON_BEHAVIOR_CLAW);
	const bool IsChainsaw = HasWeapon && WeaponHasBehavior(WeaponDefinition, WEAPON_BEHAVIOR_CHAINSAW);
	const bool IsFlamer = HasWeapon && WeaponHasBehavior(WeaponDefinition, WEAPON_BEHAVIOR_FLAMER);
	const bool IsSpinReflect = HasWeapon && WeaponHasBehavior(WeaponDefinition, WEAPON_BEHAVIOR_SPIN_REFLECT);
	const bool IsAreaShield = HasWeapon && WeaponHasBehavior(WeaponDefinition, WEAPON_BEHAVIOR_AREA_SHIELD);

	vec2 WeaponOffset = vec2(0, -11);

	CNetObj_PlayerInfo pInfo = *pPlayerInfo;
	CTeeRenderInfo RenderInfo = m_aRenderInfo[pInfo.m_ClientID];

	CPlayerInfo *pCustomPlayerInfo = &CustomStuff()->m_aPlayerInfo[pInfo.m_ClientID];
	const bool WeaponChanged = !(pCustomPlayerInfo->m_Weapon == Player.m_WeaponSpec);
	if(WeaponChanged)
	{
		// Recoil and movement springs belong to the old held attachment. Carrying
		// them across a confirmed slot change can draw the new weapon flying in
		// from an unrelated world-space offset for one frame.
		pCustomPlayerInfo->m_WeaponRecoil = vec2(0, 0);
		pCustomPlayerInfo->m_WeaponRecoilVel = vec2(0, 0);
		pCustomPlayerInfo->m_Weapon2Recoil = vec2(0, 0);
		pCustomPlayerInfo->m_Weapon2RecoilVel = vec2(0, 0);
		pCustomPlayerInfo->m_WeaponRecoilLoaded = false;
	}

	bool NewTick = m_pClient->m_NewTick;

	pCustomPlayerInfo->m_RenderInfo = RenderInfo;
	pCustomPlayerInfo->m_Weapon = Player.m_WeaponSpec;

	// set size
	RenderInfo.m_Size = 64.0f;

	float IntraTick = Client()->IntraGameTick();

	float Angle = mix((float)Prev.m_Angle, (float)Player.m_Angle, IntraTick) / 256.0f;

	// float angle = 0;

	if(pInfo.m_Local && Client()->State() != IClient::STATE_DEMOPLAYBACK)
	{
		// just use the direct input if it's local player we are rendering
		Angle = GetAngle(m_pClient->m_pControls->m_MousePos);
	}
	else
	{
		// If player move his weapon through top then change the end angle on 2*Pi.
		// So mix function will calculate offset angle by a short path, and not by long one.
		if(Player.m_Angle > (256.0f * pi) && Prev.m_Angle < 0)
		{
			Player.m_Angle -= 256.0f * 2 * pi;
			Angle = mix((float)Prev.m_Angle, (float)Player.m_Angle, IntraTick) / 256.0f;
		}
		else if(Player.m_Angle < 0 && Prev.m_Angle > (256.0f * pi))
		{
			Player.m_Angle += 256.0f * 2 * pi;
			Angle = mix((float)Prev.m_Angle, (float)Player.m_Angle, IntraTick) / 256.0f;
		}
	}

	pCustomPlayerInfo->m_Angle = Angle;

	// use preditect players if needed
	if(pInfo.m_Local && g_Config.m_ClPredict && Client()->State() != IClient::STATE_DEMOPLAYBACK)
	{
		if(!m_pClient->m_Snap.m_pLocalCharacter ||
		   (m_pClient->m_Snap.m_pGameInfoObj &&
			m_pClient->m_Snap.m_pGameInfoObj->m_GameStateFlags & GAMESTATEFLAG_GAMEOVER))
		{
		}
		else if(m_pClient->m_PredictedChar.IsReady() && m_pClient->m_PredictedPrevChar.IsReady())
		{
			// apply predicted results
			m_pClient->m_PredictedChar.Write(&Player);
			m_pClient->m_PredictedPrevChar.Write(&Prev);
			IntraTick = Client()->PredIntraGameTick();
			NewTick = m_pClient->m_NewPredictedTick;
		}
	}

	vec2 Direction = GetDirection((int)(Angle * 256.0f));
	vec2 Position = mix(vec2(Prev.m_X, Prev.m_Y), vec2(Player.m_X, Player.m_Y), IntraTick);
	vec2 Vel = mix(vec2(Prev.m_VelX / 256.0f, Prev.m_VelY / 256.0f),
				   vec2(Player.m_VelX / 256.0f, Player.m_VelY / 256.0f),
				   IntraTick);

	m_pClient->m_pFlow->Add(Position, Vel * 100.0f, 10.0f);

	// RenderInfo.m_GotAirJump = Player.m_Jumped&2?0:1;

	// detect events
	if(NewTick)
	{
		// detect air jump
		// if(!RenderInfo.m_GotAirJump && !(Prev.m_Jumped&2))
		//	m_pClient->m_pEffects->AirJump(Position);
	}

	// Player.IsOnForceTile()

	int ForceState = Collision()->IsForceTile(Player.m_X - 8, Player.m_X + 8, Player.m_Y + 18);

	ForceState *= 1024.0f;

	/*
	char aBuf[256];
	str_format(aBuf, sizeof(aBuf), "Vel.x = %d", int(Player.m_VelX));
	Console()->Print(IConsole::OUTPUT_LEVEL_STANDARD, "gameclient", aBuf);
	*/

	bool Stationary = Player.m_VelX <= 1 + ForceState && Player.m_VelX >= -1 + ForceState;
	bool InAir = !Collision()->CheckPoint(Player.m_X, Player.m_Y + 16, false, false);
	bool WantOtherDir = (Player.m_Direction == -1 && Vel.x > 0) || (Player.m_Direction == 1 && Vel.x < 0);

	// flip feet animation when needed
	if(!InAir || ((Direction.x < 0 && Player.m_VelX < 0) || (Direction.x > 0 && Player.m_VelX > 0)))
	{
		if(Direction.x > 0.0f)
		{
			CustomStuff()->m_aPlayerInfo[pInfo.m_ClientID].m_FlipFeet = true;
		}
		else
		{
			CustomStuff()->m_aPlayerInfo[pInfo.m_ClientID].m_FlipFeet = false;
		}
	}

	bool Paused = true;

	// static float s_LastGameTickTime = Client()->GameTickTime();
	if(m_pClient->m_Snap.m_pGameInfoObj && !(m_pClient->m_Snap.m_pGameInfoObj->m_GameStateFlags & GAMESTATEFLAG_PAUSED))
	{
		// s_LastGameTickTime = Client()->GameTickTime();
		Paused = false;
	}

	if(!Paused)
		m_pClient->AddFluidForce(Position + vec2(0, -12), Vel * 2);

	if(!Paused)
		pCustomPlayerInfo->UpdatePhysics(vec2(Player.m_VelX, Player.m_VelY), vec2(Prev.m_VelX, Prev.m_VelY));

	float AnimSpeed = abs(Vel.x) / 300.0f;

	float FlipRunAnim = false;

	if((Direction.x < 0 && Player.m_VelX > 0) || (Direction.x > 0 && Player.m_VelX < 0))
		FlipRunAnim = true;

	if(Direction.x > 0)
	{
		pCustomPlayerInfo->Animation()->m_Flip = false;
		pCustomPlayerInfo->Animation()->m_HeadTilt = GetAngle(Direction) / 3.0f;
	}

	if(Direction.x < 0)
	{
		pCustomPlayerInfo->Animation()->m_Flip = true;
		pCustomPlayerInfo->Animation()->m_HeadTilt = GetAngle(vec2(-Direction.x, Direction.y)) / 3.0f;
	}

	int WantedAnimation = -1;
	float AnimationSpeed = 0.0f;

	if(InAir)
	{
		if(Vel.y > 0 && pCustomPlayerInfo->Animation()->GetAnimation() == PANIM_AIRJUMP)
			pCustomPlayerInfo->m_AirJumpAnimLoaded = false;

		if(!RenderInfo.m_GotAirJump && Vel.y < 0 && pCustomPlayerInfo->m_AirJumpAnimLoaded)
		{
			// pCustomPlayerInfo->Animation()->SetAnimation(PANIM_AIRJUMP, 0.01f);
			WantedAnimation = PANIM_AIRJUMP;
			AnimationSpeed = 0.01f;
		}
		else
		{
			// pCustomPlayerInfo->Animation()->SetAnimation(PANIM_JUMP, 0.01f);
			WantedAnimation = PANIM_JUMP;
			AnimationSpeed = 0.01f;
		}
	}
	else
	{
		pCustomPlayerInfo->m_AirJumpAnimLoaded = true;
		if(Stationary)
		{
			// pCustomPlayerInfo->Animation()->SetAnimation(PANIM_IDLE, 0.01f);
			WantedAnimation = PANIM_IDLE;
			AnimationSpeed = 0.01f;
		}
		else
		{
			if(AnimSpeed > 0)
			{
				if(FlipRunAnim)
				{
					// pCustomPlayerInfo->Animation()->SetAnimation(PANIM_RUNBACK);
					// pCustomPlayerInfo->Animation()->SetSpeed(AnimSpeed);
					WantedAnimation = PANIM_RUNBACK;
					AnimationSpeed = AnimSpeed;
				}
				else
				{
					// pCustomPlayerInfo->Animation()->SetAnimation(PANIM_RUN);
					// pCustomPlayerInfo->Animation()->SetSpeed(AnimSpeed);
					WantedAnimation = PANIM_RUN;
					AnimationSpeed = AnimSpeed;
				}
			}
		}
	}

	pCustomPlayerInfo->m_WeaponCharge = 0;

	// recoil & muzzle to static weapons
	if(WeaponIsStatic)
	{
		int Phase1Tick = (Client()->GameTick() - Player.m_AttackTick);

		// if (Phase1Tick < 10 && pCustomPlayerInfo->m_RecoilTick < Player.m_AttackTick && !Paused)
		if(Player.m_AttackTick && pCustomPlayerInfo->m_RecoilTick < Player.m_AttackTick && !Paused)
		{
			pCustomPlayerInfo->m_RecoilTick = Player.m_AttackTick;
			pCustomPlayerInfo->m_WeaponRecoil -= Direction * WeaponVisual.m_RenderRecoil;
			if(pInfo.m_ClientID == m_pClient->m_Snap.m_LocalClientID)
			{
				const float Impulse = FireCameraImpulse(WeaponCombat, WeaponVisual);
				CustomStuff()->AddCameraImpulse(
					-Direction * Impulse, Impulse * 0.18f, g_Config.m_ClHitFeedback / 100.0f);
				if(g_Config.m_ClSteamRumble && Gamepad()->IsRumbleEnabled())
					Gamepad()->Rumble(0.08f, 35);
			}

			if(IsCompactGun)
			{
				vec2 Moff = WeaponVisual.m_MuzzleOffset;
				vec2 DirY(-pCustomPlayerInfo->m_MuzzleDir.y, pCustomPlayerInfo->m_MuzzleDir.x);

				if(pCustomPlayerInfo->m_MuzzleDir.x < 0)
					Moff.y *= -1;

				vec2 MuzzlePos =
					pCustomPlayerInfo->m_MuzzlePos + pCustomPlayerInfo->m_MuzzleDir * Moff.x + DirY * Moff.y;
				m_pClient->m_pEffects->Muzzle(MuzzlePos, pCustomPlayerInfo->m_MuzzleDir, Player.m_WeaponSpec);
			}

			if(WeaponCombat.m_FiringType == WFT_THROW)
			{
			}
		}

		if(Player.m_ChargeLevel > 0 && WeaponCombat.m_FiringType == WFT_THROW)
			pCustomPlayerInfo->m_WeaponCharge = Phase1Tick;

		/*
		if (Player.m_AttackTick != pCustomPlayerInfo->m_MuzzleTick)
		{
			vec2 MuzzlePos = p + Dir * 20;
			m_pClient->m_pEffects->Muzzle(MuzzlePos, Dir, Player.m_WeaponSpec);
			pCustomPlayerInfo->m_MuzzleTick = Player.m_AttackTick
		}
		*/

		// throwing
		// if (WeaponCombat.m_FiringType == WFT_THROW)
		//	pCustomPlayerInfo->m_WeaponRecoil -= Direction * Player.m_ChargeLevel * 0.12f;

		// if (Phase1Tick < 10)
	}

	if(WeaponCombat.m_FiringType == WFT_MELEE)
	{
		// melee attack effect
		if(pCustomPlayerInfo->m_MeleeTick < Player.m_AttackTick && !Paused)
		{
			pCustomPlayerInfo->m_MeleeTick = Player.m_AttackTick;

			float Charge = Player.m_WeaponSpec.m_Level / float(max(1, int(WeaponDefinition.m_MaxLevel)));
			bool Flip = false;

			if(pCustomPlayerInfo->m_MeleeState == MELEE_UP)
			{
				if(Direction.x < 0.0f)
					Flip = !Flip;

				pCustomPlayerInfo->m_MeleeAnimState = 1.0f;
				pCustomPlayerInfo->m_MeleeState = MELEE_DOWN;

				if(!IsTool && !IsClaw)
					m_pClient->m_pEffects->SwordHit(
						Position + vec2(0, -24) + Direction * 60, GetAngle(Direction), Flip, Charge);

				if(IsClaw)
					m_pClient->m_pEffects->ClawHit(
						Position + vec2(0, -24) + Direction * 50, GetAngle(Direction), Flip, Charge);
			}
			else
			{
				if(Direction.x < 0.0f)
					Flip = !Flip;

				pCustomPlayerInfo->m_MeleeAnimState = 1.0f;
				pCustomPlayerInfo->m_MeleeState = MELEE_UP;

				if(!IsTool && !IsClaw)
					m_pClient->m_pEffects->SwordHit(
						Position + vec2(0, -24) + Direction * 60, GetAngle(Direction), !Flip, Charge);

				if(IsClaw)
					m_pClient->m_pEffects->ClawHit(
						Position + vec2(0, -24) + Direction * 50, GetAngle(Direction), !Flip, Charge);
			}

			pCustomPlayerInfo->m_WeaponRecoil += Direction * 15;
			m_pClient->AddFluidForce(Position + vec2(0, -24) + Direction * 80,
									 vec2(frandom() - frandom(), frandom() - frandom()) * 30);
			m_pClient->AddFluidForce(Position + vec2(0, -24) + Direction * 95,
									 vec2(frandom() - frandom(), frandom() - frandom()) * 30);

			// impact to particles
			vec2 p = Position + vec2(0, -24) + Direction * 70;
			float r = 48;

			CustomStuff()->AddImpact(vec4(p.x - r, p.y - r, p.x + r, p.y + r),
									 CCustomStuff::IMPACT_HIT,
									 normalize(p - Position + vec2(0, -0.3f)));
		}
	}
	// spinning weapons / scythe
	else if(IsSpinReflect)
	{
		// melee attack effect
		if(pCustomPlayerInfo->m_MeleeTick < Player.m_AttackTick && !Paused)
		{
			pCustomPlayerInfo->m_MeleeTick = Player.m_AttackTick;
			pCustomPlayerInfo->FireMelee();
		}
	}
	else
	{
		pCustomPlayerInfo->m_MeleeTick = Player.m_AttackTick;
	}

	// do skidding
	if(!InAir && WantOtherDir && length(Vel * 50) > 350.0f) // from 500 to 350
	{
		static int64 SkidSoundTime = 0;
		if(time_get() - SkidSoundTime > time_freq() / 10)
		{
			m_pClient->m_pSounds->PlayAt(CSounds::CHN_WORLD, SOUND_PLAYER_SKID, 0.25f, Position);
			SkidSoundTime = time_get();
		}

		m_pClient->m_pEffects->SkidTrail(Position + vec2(-Player.m_Direction * 6, 12),
										 vec2(-Player.m_Direction * 100 * length(Vel), -50));
	}

	// dash effect
	if(Player.m_Movement)
	{
		if(pCustomPlayerInfo->m_EffectIntensity[EFFECT_INVISIBILITY] <= 0.0f)
			m_pClient->m_pTracers->Add(-2, pInfo.m_ClientID, Position + vec2(0, -6), Position + vec2(0, -6), 0, 0);

		if(pCustomPlayerInfo->m_EffectIntensity[EFFECT_DASH] < 0.5f)
			m_pClient->m_pEffects->DashEffect(Position + vec2(0, -6), Player.m_Movement1 >> 6);

		pCustomPlayerInfo->m_EffectIntensity[EFFECT_DASH] = 1.0f;
	}
	else
		m_pClient->m_pTracers->UpdatePos(pInfo.m_ClientID, Position + vec2(0, -6));

	// store some data to customstuff for easy access
	if(pInfo.m_Local)
	{
		// if (rand()%10 == 1)
		//	m_pClient->m_pEffects->Guts(Position);

		CustomStuff()->m_LocalAlive = true;
		CustomStuff()->m_LocalColor = RenderInfo.m_ColorBody;
		CustomStuff()->m_LocalWeapon = Player.m_WeaponSpec;
		CustomStuff()->m_LocalPos = Position;
		CustomStuff()->m_aPlayerInfo[pInfo.m_ClientID].SetLocal();

		CustomStuff()->m_SelectedWeapon = Player.m_WeaponSpec;
	}

	CustomStuff()->m_aPlayerInfo[pInfo.m_ClientID].m_Color = RenderInfo.m_ColorBody;

	// draw aim line
	if(!CustomStuff()->m_Inventory && pPlayerInfo->m_Local && WeaponCombat.m_Aimline &&
	   pCustomPlayerInfo->m_EffectIntensity[EFFECT_SPAWNING] < 0.9f)
	{
		// vec2 Pos = Position + Direction * 400; //Position + Direction * 500.0f;
		// vec2 Pos = Position + m_pClient->m_pControls->m_MousePos; //Position + Direction * 500.0f;
		vec2 Pos = Position + Direction * 1000.0f;
		vec2 From = Position + WeaponOffset;
		vec2 Dir = Direction;

		Collision()->IntersectLine(From, Pos, 0x0, &Pos);
		vec2 Out, Border;

		Graphics()->BlendNormal();
		Graphics()->TextureSet(-1);
		Graphics()->QuadsBegin();

		float a = 1.0f - pCustomPlayerInfo->m_EffectIntensity[EFFECT_INVISIBILITY];

		// do outline
		// Graphics()->SetColor(0.2f, 1.0f, 0.2f, 0.3f*a);
		Graphics()->SetColor(0.2f, 1.0f, 0.2f, 0.3f * a);

		Out = vec2(Dir.y, -Dir.x) * 1.0f;

		IGraphics::CFreeformItem Freeform2(From.x - Out.x,
										   From.y - Out.y,
										   From.x + Out.x,
										   From.y + Out.y,
										   Pos.x - Out.x,
										   Pos.y - Out.y,
										   Pos.x + Out.x,
										   Pos.y + Out.y);
		Graphics()->QuadsDrawFreeform(&Freeform2, 1);

		Graphics()->QuadsEnd();
	}

	CustomStuff()->m_aPlayerInfo[pInfo.m_ClientID].m_Weapon = Player.m_WeaponSpec;

	if(Player.m_DamageTick > pCustomPlayerInfo->m_DamageTick)
	{
		pCustomPlayerInfo->m_DamageTick = Player.m_DamageTick;
		pCustomPlayerInfo->m_EffectIntensity[EFFECT_DAMAGE] = 1.0f;
		if(pInfo.m_ClientID == m_pClient->m_Snap.m_LocalClientID && g_Config.m_ClSteamRumble && Gamepad()->IsRumbleEnabled())
			Gamepad()->Rumble(0.25f, 90);
	}

	pCustomPlayerInfo->ChargeIntensity(Player.m_ChargeLevel);

	const bool IsFlail = HasWeapon && WeaponHasBehavior(WeaponDefinition, WEAPON_BEHAVIOR_FLAIL);
	const bool IsScissors = HasWeapon && WeaponHasBehavior(WeaponDefinition, WEAPON_BEHAVIOR_SCISSORS);
	const bool IsParryBat = HasWeapon && WeaponHasBehavior(WeaponDefinition, WEAPON_BEHAVIOR_PARRY);
	const bool IsBoomerang = HasWeapon && WeaponHasBehavior(WeaponDefinition, WEAPON_BEHAVIOR_BOOMERANG);
	if(IsParryBat)
	{
		const float Age = Player.m_AttackTick > 0
			? (Client()->GameTick() - Player.m_AttackTick + IntraTick)
			: -1.0f;
		pCustomPlayerInfo->m_SpecialAttackAge = (Age >= 0.0f && Age < (float)BAT_SWING_TOTAL_TICKS) ? Age : -1.0f;
	}
	else
		pCustomPlayerInfo->m_SpecialAttackAge = -1.0f;
	pCustomPlayerInfo->m_SpecialWeaponHidden = false;
	pCustomPlayerInfo->m_HarpoonEmpty = false;
	const bool IsHarpoon = HasWeapon && WeaponHasBehavior(WeaponDefinition, WEAPON_BEHAVIOR_HARPOON);
	if(IsBoomerang || IsHarpoon)
	{
		if(IsBoomerang)
			pCustomPlayerInfo->m_HeldCharge = max(0, Player.m_ChargeLevel);
		const int NumShots = Client()->SnapNumItems(IClient::SNAP_CURRENT);
		for(int s = 0; s < NumShots; s++)
		{
			IClient::CSnapItem SItem;
			const void *pSData = Client()->SnapGetItem(IClient::SNAP_CURRENT, s, &SItem);
			if(SItem.m_Type == NETOBJTYPE_WEAPONSHOT)
			{
				const CNetObj_WeaponShot *pShot = (const CNetObj_WeaponShot *)pSData;
				if(pShot->m_Owner == pInfo.m_ClientID)
				{
					if(IsBoomerang && pShot->m_Kind == WEAPONSHOT_BOOMERANG)
						pCustomPlayerInfo->m_SpecialWeaponHidden = true;
					if(IsHarpoon && pShot->m_Kind == WEAPONSHOT_HARPOON)
						pCustomPlayerInfo->m_HarpoonEmpty = true;
				}
			}
		}
	}
	if(IsFlail || IsScissors)
	{
		if(IsFlail)
		{
			// ponytail: one probe under the wielder; a ball swung out over a ledge or slope uses this height too.
			vec2 Ground = Position + vec2(0.0f, 128.0f);
			Collision()->IntersectLine(Position, Ground, 0x0, &Ground);
			pCustomPlayerInfo->m_FlailFloor = Ground.y;
		}
		pCustomPlayerInfo->m_HeldCharge = max(0, Player.m_ChargeLevel);
		if(Player.m_ChargeLevel > 0)
			pCustomPlayerInfo->m_ReleasedCharge = Player.m_ChargeLevel;
		if(Player.m_AttackTick != pCustomPlayerInfo->m_SeenAttackTick)
		{
			pCustomPlayerInfo->m_SeenAttackTick = Player.m_AttackTick;
			const int Age = Client()->GameTick() - Player.m_AttackTick;
			if(Player.m_AttackTick && Age >= 0 && Age < FLAIL_STRIKE_TICKS)
			{
				if(IsFlail)
				{
					pCustomPlayerInfo->m_Flail.Strike(pCustomPlayerInfo->m_ReleasedCharge);
					pCustomPlayerInfo->m_Flail.m_StrikeAge = Age + IntraTick;
				}
				else
					pCustomPlayerInfo->m_Scissors.Snip(Age + IntraTick);
			}
		}
	}

	if(Player.m_ChargeLevel == 100)
	{
		if(!pCustomPlayerInfo->m_Charged)
		{
			pCustomPlayerInfo->m_Charged = true;
			// m_pClient->m_pSounds->PlayAt(CSounds::CHN_WORLD, SOUND_CHARGE_FULL, 1.0f, Position);
		}
	}
	else if(Player.m_ChargeLevel < 0)
	{
		if(!pCustomPlayerInfo->m_ChargeFailed)
		{
			pCustomPlayerInfo->m_ChargeFailed = true;
			// m_pClient->m_pSounds->PlayAt(CSounds::CHN_WORLD, SOUND_CHARGE_DOWN, 1.0f, Position);
		}
	}
	else
	{
		pCustomPlayerInfo->m_ChargeFailed = false;
		pCustomPlayerInfo->m_Charged = false;
	}

	// render chainsaw effect
	if(!Paused && IsChainsaw && Player.m_AttackTick > Client()->GameTick() - 500 * Client()->GameTickSpeed() / 1000)
	{
		RenderTools()->SetShadersForWeapon(pCustomPlayerInfo);
		Graphics()->TextureSet(g_pData->m_aImages[IMAGE_FX_CHAINSAW].m_Id);
		Graphics()->QuadsBegin();

		Graphics()->QuadsSetRotation(Angle);

		RenderTools()->SelectSprite(SPRITE_FX_CHAINSAW1 + rand() % 3, frandom() * 10 < 5.0f ? SPRITE_FLAG_FLIP_Y : 0);

		vec2 p = Position + Direction * g_pData->m_Weapons.m_aId[WEAPON_CHAINSAW].m_Offsetx +
				 CustomStuff()->m_aPlayerInfo[pInfo.m_ClientID].m_WeaponRecoil +
				 CustomStuff()->m_aPlayerInfo[pInfo.m_ClientID].m_Weapon2Recoil + WeaponOffset;

		p += Direction * 14.0f;

		Graphics()->SetColor(1.0f, 1.0f, 1.0f, 1.0f);

		float Charge = Player.m_WeaponSpec.m_Level / float(max(1, int(WeaponDefinition.m_MaxLevel)));
		float Size = 132 + Charge * 60.0f;

		RenderTools()->DrawSprite(p.x, p.y, Size);

		Graphics()->QuadsEnd();
		Graphics()->ShaderEnd();
	}

	pCustomPlayerInfo->m_WeaponColorSwap = 0.0f;

	vec2 p = Position;

	// render weapon
	if(HasWeapon && WeaponVisual.m_RenderType == WRT_WEAPON1)
	{
		RenderTools()->SetShadersForWeapon(pCustomPlayerInfo);

		const int CustomHeldTexture = g_WeaponResources.HeldTexture(Player.m_WeaponSpec);
		Graphics()->TextureSet(CustomHeldTexture >= 0 ? CustomHeldTexture : g_pData->m_aImages[IMAGE_WEAPONS].m_Id);
		Graphics()->QuadsBegin();
		Graphics()->QuadsSetRotation(Angle);

		// normal weapons
		// int iw = clamp(Player.m_Weapon, 0, NUM_WEAPONS-1);
		// RenderTools()->SelectSprite(g_pData->m_Weapons.m_aId[iw].m_pSpriteBody, Direction.x < 0 ? SPRITE_FLAG_FLIP_Y
		// : 0);

		vec2 Dir = Direction;

		{
			static float s_LastIntraTick = IntraTick;
			if(m_pClient->m_Snap.m_pGameInfoObj &&
			   !(m_pClient->m_Snap.m_pGameInfoObj->m_GameStateFlags & GAMESTATEFLAG_PAUSED))
				s_LastIntraTick = IntraTick;

			float a = (Client()->GameTick() - Player.m_AttackTick + s_LastIntraTick) / 5.0f;

			// recoil to modular
			if(Player.m_AttackTick && pCustomPlayerInfo->m_RecoilTick < Player.m_AttackTick && !Paused)
			{
				pCustomPlayerInfo->m_RecoilTick = Player.m_AttackTick;
				pCustomPlayerInfo->m_WeaponRecoil -= Direction * WeaponVisual.m_RenderRecoil;
				if(pInfo.m_ClientID == m_pClient->m_Snap.m_LocalClientID)
				{
					const float Impulse = FireCameraImpulse(WeaponCombat, WeaponVisual);
					CustomStuff()->AddCameraImpulse(
						-Direction * Impulse, Impulse * 0.18f, g_Config.m_ClHitFeedback / 100.0f);
				}
			}

			if(a < 1)
			{

				if(CustomStuff()->m_aPlayerInfo[pInfo.m_ClientID].m_WeaponRecoilLoaded)
				{
					CustomStuff()->m_aPlayerInfo[pInfo.m_ClientID].m_WeaponRecoilLoaded = false;

					if(IsChainsaw)
					{
						CustomStuff()->m_aPlayerInfo[pInfo.m_ClientID].m_WeaponRecoilVel -= Direction * 1.0f;
						pCustomPlayerInfo->m_LastChainsawSoundTick =
							Client()->GameTick() + 500 * Client()->GameTickSpeed() / 1000;

						m_pClient->AddFluidForce(Position + vec2(0, -24) + Direction * 80,
												 vec2(frandom() - frandom(), frandom() - frandom()) * 30);
					}
					// else if (Player.m_Weapon != WEAPON_FLAMER)
					//	CustomStuff()->m_aPlayerInfo[pInfo.m_ClientID].m_WeaponRecoilVel -= Direction * 12.0f;
				}
			}
			else
			{
				CustomStuff()->m_aPlayerInfo[pInfo.m_ClientID].m_WeaponRecoilLoaded = true;
			}

			vec2 Offset = WeaponVisual.m_RenderOffset;

			p = Position + Dir * Offset.x + CustomStuff()->m_aPlayerInfo[pInfo.m_ClientID].m_WeaponRecoil +
				CustomStuff()->m_aPlayerInfo[pInfo.m_ClientID].m_Weapon2Recoil + WeaponOffset;

			// chainsaw shaking
			if(!Paused && IsChainsaw &&
			   Player.m_AttackTick > Client()->GameTick() - 500 * Client()->GameTickSpeed() / 1000)
			{
				p = p + vec2(frandom() - frandom(), frandom() - frandom()) * 4.0f;

				p += Dir * 6.0f;

				Graphics()->QuadsSetRotation(Angle + (frandom() - frandom()) * 0.1f);

				// smoke
				m_pClient->m_pEffects->ChainsawSmoke(p);
				// A running chainsaw gives a small local glow. A confirmed enemy hit
				// adds the larger impact flash in CGameClient::ProcessEvents.
				m_pClient->m_pEffects->SimpleLight(
					p + Dir * 48.0f, vec4(1.0f, 0.58f, 0.16f, 0.42f), vec2(176.0f, 132.0f));

				// sparks to walls
				vec2 To = p + Dir * 32;

				if(Collision()->IntersectLine(p, To, 0x0, &To))
				{
					m_pClient->m_pEffects->Spark(To);
					m_pClient->m_pEffects->Spark(To);
				}
			}

			{
				p.y += Offset.y;
				const bool IsHarpoonW = WeaponHasBehavior(WeaponDefinition, WEAPON_BEHAVIOR_HARPOON);
				const bool IsSawW = WeaponHasBehavior(WeaponDefinition, WEAPON_BEHAVIOR_SAWBLADE);
				if(IsHarpoonW && pCustomPlayerInfo->m_HarpoonEmpty)
				{
					Graphics()->QuadsEnd();
					Graphics()->TextureSet(g_pData->m_aImages[IMAGE_WEAPONS2].m_Id);
					Graphics()->QuadsBegin();
					Graphics()->QuadsSetRotation(Angle);
					Graphics()->SetColor(1.0f, 1.0f, 1.0f, 1.0f);
					RenderTools()->SelectSprite(SPRITE_HARPOON_GUN_EMPTY, Dir.x < 0 ? SPRITE_FLAG_FLIP_Y : 0);
					const ivec2 WSz = WeaponVisual.m_VisualSize;
					IGraphics::CQuadItem Q(p.x, p.y, int(WEAPON_GAME_SIZE) * WSz.x, int(WEAPON_GAME_SIZE) * WSz.y);
					Graphics()->QuadsDraw(&Q, 1);
					Graphics()->QuadsEnd();
				}
				else
				{
					RenderTools()->RenderWeapon(Player.m_WeaponSpec, p, Dir, WEAPON_GAME_SIZE);
					Graphics()->QuadsEnd();
				}

				// Store exact world muzzle pos for harpoon rope & cryo nozzle
				{
					vec2 Moff = WeaponVisual.m_MuzzleOffset;
					vec2 DirY(-Dir.y, Dir.x);
					if(Dir.x < 0)
						Moff.y = -Moff.y;
					pCustomPlayerInfo->m_MuzzlePos = p + Dir * Moff.x + DirY * Moff.y;
					pCustomPlayerInfo->m_MuzzleDir = Dir;
				}

				RenderHand(&RenderInfo, p, Direction, -1.8f * pi / 4, WeaponVisual.m_HandOffset);

				// muzzle (skip generic gunpowder muzzle flash for harpoon and saw launcher)
				const bool SkipGunMuzzle = (WeaponCombat.m_FiringType == WFT_HOLD) || IsHarpoonW || IsSawW;

				if(Player.m_AttackTick && Player.m_AttackTick != pCustomPlayerInfo->m_MuzzleTick)
				{
					if(!SkipGunMuzzle)
					{
						vec2 Moff = WeaponVisual.m_MuzzleOffset;
						vec2 DirY(-Dir.y, Dir.x);
						vec2 MuzzlePos = p + Dir * Moff.x + DirY * Moff.y;
						m_pClient->m_pEffects->Muzzle(MuzzlePos, Dir, Player.m_WeaponSpec);
					}
				}

				if(!SkipGunMuzzle)
				{
					pCustomPlayerInfo->AddMuzzle(Player.m_AttackTick);

					// render muzzles
					for(int i = 0; i < 4; i++)
					{
						if(pCustomPlayerInfo->m_aMuzzleWeapon[i])
						{
							Graphics()->TextureSet(g_pData->m_aImages[IMAGE_MUZZLE].m_Id);
							Graphics()->QuadsBegin();
							Graphics()->QuadsSetRotation(Angle);

							vec2 Moff = WeaponVisual.m_MuzzleOffset;

							if(Dir.x < 0)
								Moff.y *= -1;

							RenderTools()->SelectSprite(SPRITE_MUZZLE1_1 + pCustomPlayerInfo->m_aMuzzleType[i] * 4 +
															pCustomPlayerInfo->m_aMuzzleTime[i] * 4,
														SPRITE_FLAG_FLIP_X);

							vec2 DirY(-Dir.y, Dir.x);
							vec2 MuzzlePos = p + Dir * Moff.x + DirY * Moff.y;

							RenderTools()->DrawSprite(MuzzlePos.x, MuzzlePos.y, 60);

							Graphics()->QuadsEnd();

							m_pClient->m_pEffects->SimpleLight(MuzzlePos, vec4(1.0f, 1.0f, 1.0f, 0.5f), 50);
						}
					}
				}
				else
					pCustomPlayerInfo->m_MuzzleTick = Player.m_AttackTick;

				/*

				if (WeaponCombat.m_FiringType != WFT_HOLD)
				{
					//float Alpha = 0.0f;
					//int Phase1Tick = (Client()->GameTick() - Player.m_AttackTick);

					//if (Phase1Tick < 10)
					{
						if (Player.m_AttackTick && Player.m_AttackTick != pCustomPlayerInfo->m_MuzzleTick)
						{
							vec2 Moff = WeaponVisual.m_MuzzleOffset;
							vec2 DirY(-Dir.y,Dir.x);
							vec2 MuzzlePos = p + Dir * Moff.x + DirY * Moff.y;
							m_pClient->m_pEffects->Muzzle(MuzzlePos, Dir, Player.m_WeaponSpec);
						}

						pCustomPlayerInfo->AddMuzzle(Player.m_AttackTick);

						pCustomPlayerInfo->m_MuzzleTick = Player.m_AttackTick;
					}


					// render muzzles
					for (int i = 0; i < 4; i++)
					{
						if (pCustomPlayerInfo->m_aMuzzleWeapon[i])
						{
							Graphics()->TextureSet(g_pData->m_aImages[IMAGE_MUZZLE].m_Id);
							Graphics()->QuadsBegin();
							Graphics()->QuadsSetRotation(Angle);

							vec2 Moff = WeaponVisual.m_MuzzleOffset;

							if (Dir.x < 0)
								Moff.y *= -1;

							RenderTools()->SelectSprite(SPRITE_MUZZLE1_1 + pCustomPlayerInfo->m_aMuzzleType[i]*4 +
				pCustomPlayerInfo->m_aMuzzleTime[i]*4, SPRITE_FLAG_FLIP_X);

							vec2 DirY(-Dir.y,Dir.x);
							vec2 MuzzlePos = p + Dir * Moff.x + DirY * Moff.y;

							RenderTools()->DrawSprite(MuzzlePos.x, MuzzlePos.y, 60);

							Graphics()->QuadsEnd();
						}
					}
				}
				*/
			}
		}

		// flamer
		if(IsFlamer)
		{
			// roll the animation
			if(Player.m_AttackTick > Client()->GameTick() - 220 * Client()->GameTickSpeed() / 1000)
			{
				if(pCustomPlayerInfo->m_FlameState == 0)
					pCustomPlayerInfo->m_FlameState++;

				if(pCustomPlayerInfo->m_FlameState > 9 * 4)
					pCustomPlayerInfo->m_FlameState = 5 * 4;

				CustomStuff()->m_aPlayerInfo[pInfo.m_ClientID].m_WeaponRecoilVel -= Direction * 0.8f;
			}
			else
			{
				if(pCustomPlayerInfo->m_FlameState > 0 && pCustomPlayerInfo->m_FlameState < 9 * 4)
					pCustomPlayerInfo->m_FlameState = 9 * 4;
			}

			// render the flame
			if(pCustomPlayerInfo->m_FlameState > 0)
			{
				int f = pCustomPlayerInfo->m_FlameState / 4;

				Graphics()->TextureSet(g_pData->m_aImages[IMAGE_FLAME].m_Id);
				Graphics()->QuadsBegin();

				bool Flip = Dir.x < 0 ? true : false;

				Graphics()->SetColor(1, 1, 1, 1);
				Graphics()->QuadsSetRotation(0);

				vec2 DirY(-Dir.y, Dir.x);
				float OffsetY = -20 * (Dir.x < 0 ? -1 : 1);

				int Slices = 9;

				vec2 PrevPos = vec2(0, 0);
				float PrevA = 0.0f;

				vec2 FPos = p + DirY * OffsetY;
				FPos += vec2(cos(Angle), sin(Angle)) * 16.0f;

				vec2 StartPos = FPos;
				vec2 FinalPos = FPos;

				int Flames = 0;

				for(int i = 0; i <= Slices; i++)
				{
					float fa = pCustomPlayerInfo->m_aFlameAngle[i];

					float x1 = (i - 1.0f) / float(Slices);
					float x2 = (i + 0.0f) / float(Slices);
					if(i > 0)
						RenderTools()->SelectSprite(SPRITE_FLAME1 + f, +(Flip ? SPRITE_FLAG_FLIP_Y : 0), 0, 0, x1, x2);

					FPos += vec2(cos(fa), sin(fa)) * (240.0f / Slices);

					if(PrevPos.x == 0.0f)
					{
						PrevPos = FPos;
						PrevA = fa;
						continue;
					}

					float a1 = PrevA - pi / 2.0f;
					float a2 = fa - pi / 2.0f;
					float a3 = PrevA + pi / 2.0f;
					float a4 = fa + pi / 2.0f;

					float s1 = 32.0f;

					vec2 p1 = PrevPos + vec2(cos(a1), sin(a1)) * s1;
					vec2 p2 = FPos + vec2(cos(a2), sin(a2)) * s1;
					vec2 p3 = PrevPos + vec2(cos(a3), sin(a3)) * s1;
					vec2 p4 = FPos + vec2(cos(a4), sin(a4)) * s1;

					if(!Flames && Collision()->IntersectLine(StartPos, PrevPos, 0x0, 0x0))
					{
						Flames++;
						m_pClient->m_pEffects->Flame(PrevPos +
														 vec2(frandom() - frandom(), frandom() - frandom()) * 12.0f,
													 vec2(frandom() - frandom(), frandom() - frandom()) * 200.0f,
													 0.5f,
													 true);
					}

					bool NoCol = true;
					if(Collision()->IntersectLine(StartPos, p1, 0x0, &p1))
						NoCol = false;
					if(Collision()->IntersectLine(StartPos, p3, 0x0, &p3))
						NoCol = false;
					if(Collision()->IntersectLine(StartPos, p2, 0x0, &p2))
						NoCol = false;
					if(Collision()->IntersectLine(StartPos, p4, 0x0, &p4))
						NoCol = false;

					if(NoCol)
					{
						const vec2 LightPos = (p1 + p2 + p3 + p4) / 4 + vec2(0, 8);
						const float LightWidth = 112.0f + i * 14.0f;
						m_pClient->m_pEffects->SimpleLight(
							LightPos,
							vec4(1.0f, 0.68f + i * 0.015f, 0.22f, 0.38f),
							vec2(LightWidth, LightWidth * 0.78f));
					}

					FinalPos = (p3 + p4) / 2;

					IGraphics::CFreeformItem FreeFormItem(p1.x, p1.y, p2.x, p2.y, p3.x, p3.y, p4.x, p4.y);

					Graphics()->QuadsDrawFreeform(&FreeFormItem, 1);

					PrevPos = FPos;
					PrevA = fa;
				}

				Graphics()->QuadsEnd();

				// m_pClient->m_pEffects->BoxLight((LightStartPos+FinalPos)/2-DirY*OffsetY*(Flip?1:0), vec4(1.0f, 0.75f,
				// 0.5f, 0.4f), vec2(80, length(LightStartPos-FinalPos)+20), atan2(Dir.y, Dir.x)+pi/2);

				OffsetY = -0 * (Dir.x < 0 ? -1 : 1);
				// FPos = p + Dir * 52 + DirY * OffsetY;

				if(Player.m_AttackTick > Client()->GameTick() - 240 * Client()->GameTickSpeed() / 1000)
				{
					// m_pClient->m_pEffects->Flame(FPos, Dir * (900.0f+frandom()*500.0f), 0.5f);

					FPos = p + Dir * 40 + DirY * OffsetY;

					if(frandom() * 10 < 4 && !Collision()->CheckPoint(FPos.x, FPos.y))
					{
						m_pClient->m_pEffects->SmokeTrail(FPos, Dir * (600.0f + frandom() * 500.0f));
					}
				}
			}
		}

		const int CustomMuzzleTexture = g_WeaponResources.MuzzleTexture(Player.m_WeaponSpec);
		const int MuzzleAge = Client()->GameTick() - Player.m_AttackTick;
		if(CustomMuzzleTexture >= 0 && MuzzleAge >= 0 && MuzzleAge < 5)
		{
			const float Alpha = 1.0f - (MuzzleAge + IntraTick) / 5.0f;
			const vec2 MuzzleOffset = WeaponVisual.m_MuzzleOffset;
			const vec2 DirY(-Dir.y, Dir.x);
			const vec2 MuzzlePos =
				p + Dir * MuzzleOffset.x + DirY * (Direction.x < 0 ? -MuzzleOffset.y : MuzzleOffset.y);
			Graphics()->TextureSet(CustomMuzzleTexture);
			Graphics()->QuadsBegin();
			Graphics()->QuadsSetRotation(Angle);
			Graphics()->QuadsSetSubset(0, 0, 1, 1);
			Graphics()->SetColor(1, 1, 1, clamp(Alpha, 0.0f, 1.0f));
			IGraphics::CQuadItem MuzzleQuad(MuzzlePos.x, MuzzlePos.y, 48.0f, 32.0f);
			Graphics()->QuadsDraw(&MuzzleQuad, 1);
			Graphics()->QuadsEnd();
		}

		Graphics()->ShaderEnd();
	}

	RenderInfo.m_Size = 64.0f; // force some settings
	RenderInfo.m_ColorBody.a = 1.0f;
	RenderInfo.m_ColorFeet.a = 1.0f;
	RenderInfo.m_ColorTopper.a = 1.0f;
	RenderInfo.m_ColorSkin.a = 1.0f;

	// jetpack effects
	if(Player.m_Jetpack == 1 && Player.m_JetpackPower > 0 && Player.m_Wallrun == 0)
	{
		/*
		m_pClient->m_pEffects->Triangle(Position + vec2(4, 8), vec2(Vel.x*-20, 600));
		m_pClient->m_pEffects->Triangle(Position + vec2(-4, 8), vec2(Vel.x*-20, 600));
		*/

		pCustomPlayerInfo->m_Jetpack = 1;

		if(!Paused && pCustomPlayerInfo->m_LastJetpackSoundTick <= Client()->GameTick())
		{
			pCustomPlayerInfo->m_LastJetpackSoundTick = Client()->GameTick() + 190 * Client()->GameTickSpeed() / 1000;

			m_pClient->m_pSounds->PlayAt(
				CSounds::CHN_WORLD, SOUND_JETPACK1 + pCustomPlayerInfo->m_LastJetpackSound, 1.0f, Position);

			if(++pCustomPlayerInfo->m_LastJetpackSound > 3)
				pCustomPlayerInfo->m_LastJetpackSound = 0;

			/*
			if (pCustomPlayerInfo->m_LastJetpackSound == 0)
			{
				pCustomPlayerInfo->m_LastJetpackSound = 1;
				m_pClient->m_pSounds->PlayAt(CSounds::CHN_WORLD, SOUND_JETPACK1, 1.0f, Position);
			}
			else
			{
				pCustomPlayerInfo->m_LastJetpackSound = 0;
				m_pClient->m_pSounds->PlayAt(CSounds::CHN_WORLD, SOUND_JETPACK2, 1.0f, Position);
			}
			*/
		}
	}
	else
		pCustomPlayerInfo->m_Jetpack = 0;

	// chainsaw sound
	if(IsChainsaw && !Paused)
	{
		if(pCustomPlayerInfo->m_LastChainsawSoundTick < Client()->GameTick())
		{
			pCustomPlayerInfo->m_LastChainsawSoundTick = Client()->GameTick() + 500 * Client()->GameTickSpeed() / 1000;
			m_pClient->m_pSounds->PlayAt(CSounds::CHN_WORLD, SOUND_CHAINSAW_IDLE, 1.0f, Position);
		}
	}

	// scythe sound & impact to particles
	if(IsSpinReflect && !Paused)
	{
		if(pCustomPlayerInfo->MeleeSound())
		{
			m_pClient->m_pSounds->PlayAt(CSounds::CHN_WORLD, SOUND_SCYTHE_FIRE, 1.0f, Position);
		}

		vec2 p = Position + pCustomPlayerInfo->MeleeOffset();
		float r = 70.0f;
		if(pCustomPlayerInfo->MeleeImpact() > 0)
		{
			CustomStuff()->AddImpact(vec4(p.x - r, p.y - r, p.x, p.y), CCustomStuff::IMPACT_SCYTHE, vec2(0.4f, -1.5f));
			CustomStuff()->AddImpact(vec4(p.x, p.y - r, p.x + r, p.y), CCustomStuff::IMPACT_SCYTHE, vec2(0.7f, -1.2f));
			CustomStuff()->AddImpact(
				vec4(p.x - r * 0.8f, p.y, p.x + r * 0.8f, p.y + r), CCustomStuff::IMPACT_SCYTHE, vec2(-0.4f, -1.0f));
		}
		else if(pCustomPlayerInfo->MeleeImpact() < 0)
		{
			CustomStuff()->AddImpact(vec4(p.x - r, p.y - r, p.x, p.y), CCustomStuff::IMPACT_SCYTHE, vec2(-0.4f, -1.5f));
			CustomStuff()->AddImpact(vec4(p.x, p.y - r, p.x + r, p.y), CCustomStuff::IMPACT_SCYTHE, vec2(-0.7f, -1.2f));
			CustomStuff()->AddImpact(
				vec4(p.x - r * 0.8f, p.y, p.x + r * 0.8f, p.y + r), CCustomStuff::IMPACT_SCYTHE, vec2(0.4f, -1.0f));
		}
	}

		// body on flame
		int s = Player.m_Status;
		if(s & (1 << STATUS_AFLAME))
		{
			m_pClient->m_pEffects->SimpleLight(
				Position + vec2(0, -10), vec4(1.0f, 0.35f, 0.08f, 0.3f), vec2(120.0f, 92.0f), false);
			m_pClient->m_pEffects->Flame(Position +
											 vec2((frandom() - frandom()) * 8.0f, (frandom() - frandom()) * 14.0f - 4.0f),
										 vec2(Vel.x * 50, Vel.y * 50 - 100),
										 0.7f);
		}

	pCustomPlayerInfo->Animation()->m_FlipBody = false;

	// set animation
	if(Player.m_Anim == 1)
	{
		WantedAnimation = PANIM_WALL;
		pCustomPlayerInfo->Animation()->m_Flip = false;
	}

	if(Player.m_Anim == -1)
	{
		WantedAnimation = PANIM_WALL;
		pCustomPlayerInfo->Animation()->m_Flip = true;
	}

	// sliding animation
	if(Player.m_Slope != 0)
	{
		if((Direction.x < 0.0f && Player.m_Slope < 0) || (Direction.x > 0.0f && Player.m_Slope > 0))
		{
			if(Player.m_Direction != Player.m_Slope && Player.m_Direction != 0)
			{
				WantedAnimation = PANIM_SLIDERUN_BACK;
				AnimationSpeed = 0.0275f;
			}
			else
				WantedAnimation = PANIM_SLIDE_FRONT;
		}
		else
		{
			if(Player.m_Direction != Player.m_Slope && Player.m_Direction != 0)
			{
				WantedAnimation = PANIM_SLIDERUN;
				AnimationSpeed = 0.0275f;
			}
			else
				WantedAnimation = PANIM_SLIDE_BACK;
		}
	}

	// roll animation
	if(Player.m_Anim == 2 && Player.m_Roll > 0)
	{
		WantedAnimation = PANIM_ROLL;
		pCustomPlayerInfo->Animation()->m_Flip = false;
		// AnimationSpeed = 0.022f;
		AnimationSpeed = 0.06f;

		// if (Direction.x < 0)
		//	pCustomPlayerInfo->Animation()->m_FlipBody = true;
	}

	if(Player.m_Anim == -2 && Player.m_Roll > 0)
	{
		WantedAnimation = PANIM_ROLL;
		pCustomPlayerInfo->Animation()->m_Flip = true;
		// AnimationSpeed = 0.022f;
		AnimationSpeed = 0.06f;

		// if (Direction.x > 0)
		//	pCustomPlayerInfo->Animation()->m_FlipBody = true;
	}

	// sliding
	if(Player.m_Anim == 3 && Player.m_Slide > 0)
	{
		if(Player.m_Slide > 4)
		{
			WantedAnimation = PANIM_SLIDE;
			// AnimationSpeed = 0.022f;
			AnimationSpeed = AnimSpeed;
		}
		else
		{
			WantedAnimation = PANIM_SLIDEDOWN;
			AnimationSpeed = 0.022f;
		}

		pCustomPlayerInfo->Animation()->m_Flip = false;
	}

	if(Player.m_Anim == -3 && Player.m_Slide > 0)
	{

		if(Player.m_Slide > 4)
		{
			WantedAnimation = PANIM_SLIDE;
			// AnimationSpeed = 0.022f;
			AnimationSpeed = AnimSpeed;
		}
		else
		{
			WantedAnimation = PANIM_SLIDEDOWN;
			AnimationSpeed = 0.022f;
		}

		pCustomPlayerInfo->Animation()->m_Flip = true;
	}

	if(Player.m_Anim == 4 && Player.m_Slide < 0)
	{
		WantedAnimation = PANIM_SLIDEUP;
		AnimationSpeed = 0.017f;
		// AnimationSpeed = AnimSpeed*0.3f;

		pCustomPlayerInfo->Animation()->m_Flip = false;
	}

	if(Player.m_Anim == -4 && Player.m_Slide < 0)
	{
		WantedAnimation = PANIM_SLIDEUP;
		AnimationSpeed = 0.017f;
		// AnimationSpeed = AnimSpeed*0.3f;

		pCustomPlayerInfo->Animation()->m_Flip = true;
	}

	if(Player.m_Action == COREACTION_HANG)
		pCustomPlayerInfo->m_Hang = true;
	else
		pCustomPlayerInfo->m_Hang = false;

	/* ugly
	if (Player.m_Anim == 5)
	{
		WantedAnimation = PANIM_JUMPGROUND;
		AnimationSpeed = 0.025f;
	}
	*/

	if(Player.m_Anim == -5)
	{
		WantedAnimation = PANIM_JUMPSLIDE;
		AnimationSpeed = 0.025f;
	}

	if(Player.m_Anim == 6)
	{
		WantedAnimation = PANIM_JUMPPAD;
		AnimationSpeed = 0.025f;
	}

	// wallrun animations
	if(Player.m_Wallrun > 0)
	{
		WantedAnimation = PANIM_WALLRUN;
		AnimationSpeed = 0.02f;

		pCustomPlayerInfo->Animation()->m_Flip = true;

		if(Player.m_Wallrun > 10)
		{
			WantedAnimation = PANIM_WALLJUMP;
		}
	}
	else if(Player.m_Wallrun < 0)
	{
		WantedAnimation = PANIM_WALLRUN;
		AnimationSpeed = 0.02f;

		pCustomPlayerInfo->Animation()->m_Flip = false;

		if(Player.m_Wallrun < -10)
		{
			WantedAnimation = PANIM_WALLJUMP;
		}
	}

	if(Player.m_Anim == 7 || Player.m_Anim == -7)
	{
		WantedAnimation = PANIM_SLIDEKICK;
		AnimationSpeed = 0.03f;

		if(pCustomPlayerInfo->Animation()->m_Time < 0.04f)
		{
			m_pClient->m_pSounds->PlayAt(CSounds::CHN_WORLD, SOUND_KICK, 1.0f, Position);
			// m_pClient->m_pEffects->Electrospark(Position+vec2(0, 18), 48);
			// m_pClient->m_pEffects->SpriteSheet(FX_FLAME1, Position+vec2(Player.m_Anim * 4, -18));
		}

		// m_pClient->m_pEffects->Electrospark(Position, 48);

		if(Player.m_Anim == 7)
			pCustomPlayerInfo->Animation()->m_Flip = false;
		else
			pCustomPlayerInfo->Animation()->m_Flip = true;
	}

	// set the animation
	if(WantedAnimation >= 0)
		pCustomPlayerInfo->Animation()->SetAnimation(WantedAnimation, AnimationSpeed);

	if(WantedAnimation == PANIM_JUMP)
		pCustomPlayerInfo->UnlockFeet(Vel);
	else
		pCustomPlayerInfo->m_AreFeetLocked = true;

	s = Player.m_Status;
	if(s & (1 << STATUS_DEATHRAY))
	{
		if(pCustomPlayerInfo->m_EffectIntensity[EFFECT_DEATHRAY] <= 0.0f)
			m_pClient->m_pSounds->PlayAt(CSounds::CHN_WORLD, SOUND_ELECTRODEATH, 1.0f, Position);
		pCustomPlayerInfo->m_EffectIntensity[EFFECT_DEATHRAY] = 1.0f;
	}

	if(s & (1 << STATUS_DASH))
	{
		if(pCustomPlayerInfo->m_EffectIntensity[EFFECT_DASH] <= 0.0f)
			m_pClient->m_pSounds->PlayAt(CSounds::CHN_WORLD, SOUND_ITEM_RAGE, 1.0f, Position);
		pCustomPlayerInfo->m_EffectIntensity[EFFECT_DASH] = 1.0f;
	}

	if(s & (1 << STATUS_BOMBCARRIER))
		pCustomPlayerInfo->m_BombCarrier = true;
	else
		pCustomPlayerInfo->m_BombCarrier = false;
	// get mask / gear (mask out CHILLED/FROZEN/DAZED bits above STATUS_MASK3)
	pCustomPlayerInfo->m_Mask = (s >> STATUS_MASK1) & 7;

	if(pCustomPlayerInfo->m_Mask < 0 || pCustomPlayerInfo->m_Mask > 5)
		pCustomPlayerInfo->m_Mask = 0;

	if(s & (1 << STATUS_SPAWNING))
	{
		pCustomPlayerInfo->m_EffectIntensity[EFFECT_SPAWNING] = 1.0f;
	}

	if(s & (1 << STATUS_ELECTRIC))
	{
		pCustomPlayerInfo->m_EffectIntensity[EFFECT_ELECTRODAMAGE] = 1.0f;
	}

	if(s & (1 << STATUS_INVISIBILITY))
	{
		if(!pCustomPlayerInfo->m_LoadInvisibility && pCustomPlayerInfo->m_EffectIntensity[EFFECT_INVISIBILITY] <= 0.0f)
			m_pClient->m_pSounds->PlayAt(CSounds::CHN_WORLD, SOUND_ITEM_INVISIBILITY, 1.0f, Position);
		pCustomPlayerInfo->m_LoadInvisibility = true;
	}
	else
		pCustomPlayerInfo->m_LoadInvisibility = false;

	// custom stuff
	pCustomPlayerInfo->Update(Position);
	// pCustomPlayerInfo->UpdatePhysics(vec2(Player.m_VelX, Player.m_VelY), vec2(Prev.m_VelX, Prev.m_VelY));

	const bool IsCryo = HasWeapon && WeaponHasBehavior(WeaponDefinition, WEAPON_BEHAVIOR_CRYO);
	if(!Paused && IsCryo && Player.m_AttackTick > Client()->GameTick() - 4)
	{
		const int CurT = Client()->GameTick();
		if(CurT != pCustomPlayerInfo->m_LastCryoEmitTick && (CurT % 2) == 0)
		{
			pCustomPlayerInfo->m_LastCryoEmitTick = CurT;
			const vec2 Muzzle = length(pCustomPlayerInfo->m_MuzzlePos) > 1.0f
				? pCustomPlayerInfo->m_MuzzlePos
				: (Position + vec2(0.0f, -16.0f) + Direction * 52.0f);
			AddFrostPuff(Muzzle, Direction);
		}
	}

	// set correct shader
	RenderTools()->SetShadersForPlayer(pCustomPlayerInfo);
	// STATUS_CHILLED (40%) / STATUS_FROZEN (75%) body ice tint
	const bool IsFrozen = (Player.m_Status & (1 << STATUS_FROZEN)) != 0;
	const bool IsChilled = (Player.m_Status & (1 << STATUS_CHILLED)) != 0;
	if(IsFrozen || IsChilled)
	{
		const vec4 IceCol(92.0f / 255.0f, 178.0f / 255.0f, 232.0f / 255.0f, 1.0f);
		const float Blend = IsFrozen ? 0.75f : 0.40f;
		RenderInfo.m_ColorBody = mix(RenderInfo.m_ColorBody, IceCol, Blend);
		RenderInfo.m_ColorSkin = mix(RenderInfo.m_ColorSkin, IceCol, Blend);
		RenderInfo.m_ColorFeet = mix(RenderInfo.m_ColorFeet, IceCol, Blend);
	}
	if(IsFrozen)
	{
		if(pCustomPlayerInfo->m_FrozenStartTick == 0)
			pCustomPlayerInfo->m_FrozenStartTick = Client()->GameTick();
	}
	else
		pCustomPlayerInfo->m_FrozenStartTick = 0;

	RenderTools()->RenderPlayer(
		&CustomStuff()->m_aPlayerInfo[pInfo.m_ClientID], &RenderInfo, Player.m_Emote, Direction, Position);

	if(IsFrozen)
	{
		const float FAge = max(0.0f, Client()->GameTick() - pCustomPlayerInfo->m_FrozenStartTick + IntraTick);
		const float PopScale = mix(1.3f, 1.0f, clamp(FAge / 4.0f, 0.0f, 1.0f));
		const float ShellSz = 90.0f * PopScale;
		Graphics()->TextureSet(g_pData->m_aImages[IMAGE_WEAPONS2].m_Id);
		Graphics()->QuadsBegin();
		Graphics()->SetColor(1.0f, 1.0f, 1.0f, 0.92f);
		Graphics()->QuadsSetRotation(0.0f);
		RenderTools()->SelectSprite(SPRITE_ICE_SHELL);
		IGraphics::CQuadItem Q(Position.x, Position.y - 16.0f, ShellSz, ShellSz);
		Graphics()->QuadsDraw(&Q, 1);
		Graphics()->QuadsEnd();
	}

	// STATUS_DAZED: 3 stun stars orbiting above head (HANDOFF Section 4)
	if(Player.m_Status & (1 << STATUS_DAZED))
	{
		const float BasePhase = (Client()->GameTick() + IntraTick) * (18.0f * pi / 180.0f);
		const vec2 Center = Position + vec2(0.0f, -54.0f);
		Graphics()->TextureSet(g_pData->m_aImages[IMAGE_WEAPONS2].m_Id);
		Graphics()->QuadsBegin();
		Graphics()->SetColor(1.0f, 1.0f, 1.0f, 1.0f);
		RenderTools()->SelectSprite(SPRITE_STUN_STAR);
		for(int s = 0; s < 3; s++)
		{
			const float ph = BasePhase + s * (2.0f * pi / 3.0f);
			const float sc = (1.0f + 0.2f * sinf(ph)) * 15.0f;
			const vec2 sp = Center + vec2(cosf(ph) * 18.0f, sinf(ph) * 5.0f);
			Graphics()->QuadsSetRotation(ph * 0.5f);
			IGraphics::CQuadItem Quad(sp.x, sp.y, sc, sc);
			Graphics()->QuadsDraw(&Quad, 1);
		}
		Graphics()->QuadsEnd();
	}

	// iron man jetpack
	if(Player.m_HandJetpack)
	{
		// sound
		if(!Paused && pCustomPlayerInfo->m_LastTurboSoundTick <= Client()->GameTick())
		{
			pCustomPlayerInfo->m_LastTurboSoundTick = Client()->GameTick() + 190 * Client()->GameTickSpeed() / 1000;

			m_pClient->m_pSounds->PlayAt(
				CSounds::CHN_WORLD, SOUND_TURBO1 + pCustomPlayerInfo->m_LastTurboSound, 1.0f, Position);

			if(++pCustomPlayerInfo->m_LastTurboSound > 3)
				pCustomPlayerInfo->m_LastTurboSound = 0;

			/*
			if (pCustomPlayerInfo->m_LastTurboSound == 0)
			{
				pCustomPlayerInfo->m_LastJetpackSound = 1;
				m_pClient->m_pSounds->PlayAt(CSounds::CHN_WORLD, SOUND_JETPACK1, 1.0f, Position);
			}
			else
			{
				pCustomPlayerInfo->m_LastJetpackSound = 0;
				m_pClient->m_pSounds->PlayAt(CSounds::CHN_WORLD, SOUND_JETPACK2, 1.0f, Position);
			}
			*/
		}

		// info to physics
		pCustomPlayerInfo->m_Turbo = true;
	}
	else
		pCustomPlayerInfo->m_Turbo = false;

	/*
		// iron man jetpack
		if (Player.m_HandJetpack)
		{
			vec2 HandPos = Position - Direction*10 + vec2(0, -10);

			RenderHand(&RenderInfo, HandPos, Direction, -pi/2, vec2(-8, 7));

			m_pClient->m_pEffects->Triangle(HandPos+vec2(0, +6), -Direction*600);
			m_pClient->m_pEffects->Triangle(HandPos+vec2(0, +6), -Direction*620);

			//m_pClient->m_pEffects->Triangle(Position + vec2(-4, 8), vec2(Vel.x*-20, 600));

			if (pCustomPlayerInfo->m_LastJetpackSoundTick <= Client()->GameTick())
			{
				pCustomPlayerInfo->m_LastJetpackSoundTick = Client()->GameTick() + 190 * Client()->GameTickSpeed()/1000;
				if (pCustomPlayerInfo->m_LastJetpackSound == 0)
				{
					pCustomPlayerInfo->m_LastJetpackSound = 1;
					m_pClient->m_pSounds->PlayAt(CSounds::CHN_WORLD, SOUND_JETPACK1, 1.0f, Position);
				}
				else
				{
					pCustomPlayerInfo->m_LastJetpackSound = 0;
					m_pClient->m_pSounds->PlayAt(CSounds::CHN_WORLD, SOUND_JETPACK2, 1.0f, Position);
				}
			}
		}
	*/

	Graphics()->ShaderEnd();

	int Phase1Tick = (Client()->GameTick() - Player.m_AttackTick);

	if(Phase1Tick > 0 && pCustomPlayerInfo->WeaponChargeProgress() > 0.0f && IsAreaShield)
	{
		float c = cos(CustomStuff()->m_SawbladeAngle * 0.25f) * 0.3f + 0.7f;

		Graphics()->TextureSet(g_pData->m_aImages[IMAGE_GENERATOR_SHIELD].m_Id);
		Graphics()->QuadsBegin();
		Graphics()->QuadsSetRotation(Angle);

		/*
		//team color
		if (m_pClient->m_Snap.m_pGameInfoObj)
		{
			int Flags = m_pClient->m_Snap.m_pGameInfoObj->m_GameFlags;
			int Team = pCurrent->m_Team;

			if ((Flags & GAMEFLAG_TEAMS) && !(Flags & GAMEFLAG_INFECTION))
			{
				if (Team == TEAM_RED)
					Graphics()->SetColor(1, 0.5f + c*0.5f, 0.5f, 0.5f);
				else if (Team == TEAM_BLUE)
					Graphics()->SetColor(0.5f, 0.5f + c*0.5f, 1, 0.5f);
			}
			else if (Team == TEAM_RED)
			{
				vec4 pc = CustomStuff()->m_LocalColor;
				Graphics()->SetColor(0.5f+pc.r*0.5f, 0.5f+pc.g*0.5f, 0.5f+pc.b*0.5f, 0.5f);
			}
			else
				Graphics()->SetColor(0.0f, 0.5f+c*0.5f, 1, 0.5f);
		}
		else
			*/

		float a = clamp((Phase1Tick + IntraTick) * 0.02f, 0.0f, 1.0f);
		Graphics()->SetColor(0.5f, 0.5f + c * 0.5f, 1, 0.5f * a * a);

		// Graphics()->SetColor(0, 0.5f+c*0.5f, 1, 0.5f);
		RenderTools()->SelectSprite(SPRITE_GENERATOR_SHIELD);
		RenderTools()->DrawSprite(Position.x, Position.y, (512 + 40.0f * c));
		Graphics()->QuadsEnd();
	}

	s = Player.m_Status;
	if(s & (1 << STATUS_SHIELD))
	{
		RenderTools()->RenderShield(Position + vec2(0, -30), vec2(128, 128), pCustomPlayerInfo->m_EffectState);

		if(!pCustomPlayerInfo->m_Shield)
			m_pClient->m_pSounds->PlayAt(CSounds::CHN_WORLD, SOUND_ITEM_SHIELD, 1.0f, Position);

		pCustomPlayerInfo->m_Shield = true;
	}
	else
		pCustomPlayerInfo->m_Shield = false;

	// if (pInfo.m_Local)
	//	m_pClient->m_pEffects->Light(Position+vec2(0, -32), 512+128);

	// electric sparks
	if(pCustomPlayerInfo->m_EffectIntensity[EFFECT_ELECTRODAMAGE] > 0.5f && Client()->GameTick() % 5 == 1)
		m_pClient->m_pEffects->Electrospark(Position + vec2((frandom() - frandom()) * 16.0f, -frandom() * 48.0f),
											30.0f);

	if(Player.m_PlayerFlags & PLAYERFLAG_CHATTING)
	{
		Graphics()->TextureSet(g_pData->m_aImages[IMAGE_EMOTICONS].m_Id);
		Graphics()->QuadsBegin();
		RenderTools()->SelectSprite(SPRITE_DOTDOT);
		IGraphics::CQuadItem QuadItem(Position.x + 24, Position.y - 84, 64, 64);
		Graphics()->QuadsDraw(&QuadItem, 1);
		Graphics()->QuadsEnd();
	}

	const CGameClient::CClientData *pEmote = m_pClient->ClientData(pInfo.m_ClientID);
	if(pEmote && pEmote->m_EmoticonStart != -1 &&
	   pEmote->m_EmoticonStart + 2 * Client()->GameTickSpeed() > Client()->GameTick())
	{
		Graphics()->TextureSet(g_pData->m_aImages[IMAGE_EMOTICONS].m_Id);
		Graphics()->QuadsBegin();

		int SinceStart = Client()->GameTick() - pEmote->m_EmoticonStart;
		int FromEnd = pEmote->m_EmoticonStart + 2 * Client()->GameTickSpeed() - Client()->GameTick();

		float a = 1;

		if(FromEnd < Client()->GameTickSpeed() / 5)
			a = FromEnd / (Client()->GameTickSpeed() / 5.0);

		float h = 1;
		if(SinceStart < Client()->GameTickSpeed() / 10)
			h = SinceStart / (Client()->GameTickSpeed() / 10.0);

		float Wiggle = 0;
		if(SinceStart < Client()->GameTickSpeed() / 5)
			Wiggle = SinceStart / (Client()->GameTickSpeed() / 5.0);

		float WiggleAngle = sinf(5 * Wiggle);

		Graphics()->QuadsSetRotation(pi / 6 * WiggleAngle);

		Graphics()->SetColor(1.0f, 1.0f, 1.0f, a);
		RenderTools()->SelectSprite(SPRITE_OOP + pEmote->m_Emoticon);
		IGraphics::CQuadItem QuadItem(Position.x, Position.y - 64 - 32 * h, 64, 64 * h);
		Graphics()->QuadsDraw(&QuadItem, 1);
		Graphics()->QuadsEnd();
	}
}

vec3 CPlayers::GetColorV3(int v)
{
	return HslToRgb(vec3(((v >> 16) & 0xff) / 255.0f, ((v >> 8) & 0xff) / 255.0f, 0.5f + (v & 0xff) / 255.0f * 0.5f));
}

static const float SEVERED_LIFE = 9.0f;

void CPlayers::OnReset()
{
	for(auto &Severed : m_aSevered)
		Severed.m_Part = -1;
}

void CPlayers::AddSevered(vec2 Pos, int ClientID, int Part, int Angle)
{
	const CTeeRenderInfo &Info = CustomStuff()->m_aPlayerInfo[ClientID].m_RenderInfo;
	if(Info.m_HeadTexture < 0 || Part < 0 || Part >= NUM_SEVER_PARTS)
		return;

	CSeveredPart &S = m_aSevered[m_NextSevered];
	m_NextSevered = (m_NextSevered + 1) % MAX_SEVERED;
	const vec2 Dir = GetDirection(Angle * pi / 180.0f);
	// Where the part sits on a standing tee (skeleton root at +16, scale 0.18; data/anim/player.json).
	const vec2 aOffset[NUM_SEVER_PARTS] = {vec2(0, -29), vec2(-Dir.x * 14, -2), vec2(-Dir.x * 9, 11), vec2(0, -38)};
	S.m_Info = Info;
	S.m_Part = Part;
	S.m_Pos = Pos + aOffset[Part];
	S.m_Vel = normalize(Dir + vec2(0, Part == SEVER_TOPPER ? -2.0f : -1.2f)) * (450.0f + frandom() * 250.0f);
	S.m_Rot = 0.0f;
	S.m_RotSpeed = (Dir.x < 0 ? -1.0f : 1.0f) * (7.0f + frandom() * 7.0f);
	S.m_Age = 0.0f;
	S.m_Flip = Dir.x > 0;
	S.m_Blood = CustomStuff()->BloodColor(ClientID);

	if(g_Config.m_GoreBlood > 0 && Part != SEVER_TOPPER)
		for(int i = 0; i < 14; i++)
			m_pClient->m_pEffects->Blood(S.m_Pos,
				normalize(vec2(frandom() - 0.5f, -frandom())) * (1.0f + frandom() * 2.0f) + Dir,
				S.m_Blood);
}

void CPlayers::RenderSevered()
{
	const float Dt = Client()->RenderFrameTime();
	// Collision box and draw size of each part, and how high its pivot sits above the box bottom.
	const vec2 aBox[NUM_SEVER_PARTS] = {vec2(30, 30), vec2(16, 16), vec2(20, 14), vec2(26, 18)};
	for(auto &S : m_aSevered)
	{
		if(S.m_Part < 0)
			continue;
		S.m_Age += Dt;
		if(S.m_Age > SEVERED_LIFE)
		{
			S.m_Part = -1;
			continue;
		}

		if(Dt > 0.0f)
		{
			S.m_Vel.y += 1600.0f * Dt;
			vec2 Move = S.m_Vel * Dt;
			Collision()->MoveBox(&S.m_Pos, &Move, aBox[S.m_Part], 0.35f);
			S.m_Vel = Move / Dt;
			const float Half = aBox[S.m_Part].y / 2 + 2;
			if(Collision()->CheckPoint(S.m_Pos.x, S.m_Pos.y + Half))
			{
				// Rolls to a stop on the ground instead of spinning in place.
				S.m_Vel.x *= powf(0.05f, Dt);
				S.m_RotSpeed = S.m_Vel.x / (aBox[S.m_Part].x / 2);
			}
			else if(S.m_Age < 0.8f && g_Config.m_GoreBlood > 0 && S.m_Part != SEVER_TOPPER && frandom() < 0.6f)
				m_pClient->m_pEffects->Blood(S.m_Pos, -normalize(S.m_Vel + vec2(0, 0.01f)) * 0.6f, S.m_Blood);
			S.m_Rot += S.m_RotSpeed * Dt;
		}

		const float Alpha = clamp(SEVERED_LIFE - S.m_Age, 0.0f, 1.0f);
		const float Mirror = S.m_Flip ? -1.0f : 1.0f;
		const vec2 X = GetDirection(S.m_Rot), Y(-X.y, X.x);
		// One layer of the part: texture, UV rect, tint, offset from the pivot (facing right) and size.
		auto Layer = [&](int Texture, float u0, float u1, vec4 Color, vec2 Offset, vec2 Size)
		{
			const vec2 P = S.m_Pos + X * (Offset.x * Mirror) + Y * Offset.y;
			Graphics()->TextureSet(Texture);
			Graphics()->QuadsBegin();
			Graphics()->SetColor(Color.r, Color.g, Color.b, Alpha);
			Graphics()->QuadsSetRotation(S.m_Rot);
			Graphics()->QuadsSetSubset(u0, 0, u1, 1);
			IGraphics::CQuadItem Quad(P.x, P.y, Size.x * Mirror, Size.y);
			Graphics()->QuadsDraw(&Quad, 1);
			Graphics()->QuadsEnd();
		};
		const CTeeRenderInfo &I = S.m_Info;
		const vec4 White(1, 1, 1, 1);
		// Head, eye and hat attachment sizes and offsets from data/anim/player.json at scale 0.18.
		switch(S.m_Part)
		{
		case SEVER_HEAD:
			Layer(I.m_HeadTexture, 0.0f, 0.5f, I.m_ColorSkin, vec2(0, 0), vec2(55, 55));
			Layer(I.m_HeadTexture, 0.5f, 1.0f, White, vec2(0, 0), vec2(55, 55));
			Layer(I.m_EyeTexture, 0.75f, 1.0f, White, vec2(4.6f, 2.3f), vec2(55, 28));
			if(I.m_TopperTexture >= 0)
				Layer(I.m_TopperTexture, 0.0f, 1.0f, I.m_ColorTopper, vec2(0, -8.6f), vec2(110, 110));
			break;
		case SEVER_HAND:
			Layer(I.m_HandTexture, 0.0f, 0.25f, I.m_ColorSkin, vec2(0, 0), vec2(32, 32));
			break;
		case SEVER_FOOT:
			Layer(I.m_FootTexture, 0.0f, 1.0f, I.m_ColorFeet, vec2(0, 0), vec2(28, 28));
			break;
		case SEVER_TOPPER:
			Layer(I.m_TopperTexture, 0.0f, 1.0f, I.m_ColorTopper, vec2(0, 8.6f), vec2(110, 110));
			break;
		}
	}
}

void CPlayers::AddParryFlash(vec2 Pos)
{
	SSpecialFx &Fx = m_aSpecialFx[m_NextSpecialFx++ % MAX_SPECIAL_FX];
	Fx = SSpecialFx{};
	Fx.m_Kind = 1;
	Fx.m_Pos = Pos;
	Fx.m_Age = 0.0f;
	Fx.m_Life = 3.0f / 50.0f; // 3 ticks
	Fx.m_RotSpeed = 20.0f * pi / 180.0f * 50.0f;
}

void CPlayers::AddShatter(vec2 Pos)
{
	// 10 ice shards flying upward (-160..-20 deg) + 1 large frost puff
	for(int i = 0; i < 10; i++)
	{
		SSpecialFx &Fx = m_aSpecialFx[m_NextSpecialFx++ % MAX_SPECIAL_FX];
		Fx = SSpecialFx{};
		Fx.m_Kind = 2;
		Fx.m_Pos = Pos + vec2((frandom() - 0.5f) * 20.0f, (frandom() - 0.5f) * 28.0f);
		const float Ang = (-160.0f + frandom() * 140.0f) * pi / 180.0f;
		const float Spd = (5.0f + frandom() * 4.0f) * 50.0f;
		Fx.m_Vel = vec2(cosf(Ang) * Spd, sinf(Ang) * Spd);
		Fx.m_Rot = frandom() * pi * 2.0f;
		Fx.m_RotSpeed = (25.0f * pi / 180.0f) * 50.0f * (i % 2 ? 1.0f : -1.0f);
		Fx.m_Age = 0.0f;
		Fx.m_Life = 1.2f;
		Fx.m_Variant = i & 1;
	}
	SSpecialFx &Puff = m_aSpecialFx[m_NextSpecialFx++ % MAX_SPECIAL_FX];
	Puff = SSpecialFx{};
	Puff.m_Kind = 3;
	Puff.m_Pos = Pos;
	Puff.m_Age = 0.0f;
	Puff.m_Life = 0.35f;
	Puff.m_Variant = 1; // big shatter puff
}

void CPlayers::AddFrostPuff(vec2 Pos, vec2 Dir)
{
	SSpecialFx &Fx = m_aSpecialFx[m_NextSpecialFx++ % MAX_SPECIAL_FX];
	Fx = SSpecialFx{};
	Fx.m_Kind = 3;
	Fx.m_Pos = Pos;
	const float Ang = atan2f(Dir.y, Dir.x) + (frandom() - 0.5f) * (24.0f * pi / 180.0f);
	Fx.m_Vel = vec2(cosf(Ang), sinf(Ang)) * 350.0f;
	Fx.m_Rot = frandom() * pi * 2.0f;
	Fx.m_RotSpeed = (9.0f * pi / 180.0f) * 50.0f;
	Fx.m_Age = 0.0f;
	Fx.m_Life = 16.0f / 50.0f;
	Fx.m_Variant = 0;
}

void CPlayers::AddSawSpark(vec2 Pos, vec2 Normal)
{
	SSpecialFx &Fx = m_aSpecialFx[m_NextSpecialFx++ % MAX_SPECIAL_FX];
	Fx = SSpecialFx{};
	Fx.m_Kind = 4;
	Fx.m_Pos = Pos;
	Fx.m_Rot = atan2f(Normal.y, Normal.x);
	Fx.m_Age = 0.0f;
	Fx.m_Life = 5.0f / 50.0f;
}

void CPlayers::RenderSpecialFx()
{
	const float Dt = Client()->RenderFrameTime();
	Graphics()->TextureSet(g_pData->m_aImages[IMAGE_WEAPONS2].m_Id);
	Graphics()->QuadsBegin();
	for(auto &Fx : m_aSpecialFx)
	{
		if(Fx.m_Age < 0.0f || Fx.m_Life <= 0.0f)
			continue;
		Fx.m_Age += Dt;
		if(Fx.m_Age >= Fx.m_Life)
		{
			Fx.m_Age = -1.0f;
			continue;
		}
		const float t = clamp(Fx.m_Age / Fx.m_Life, 0.0f, 1.0f);
		if(Fx.m_Kind == 1) // parry_flash
		{
			const float Sc = mix(0.8f, 1.2f, t) * 64.0f * 0.47f;
			Fx.m_Rot += Fx.m_RotSpeed * Dt;
			Graphics()->SetColor(1.0f, 1.0f, 1.0f, 1.0f - t);
			Graphics()->QuadsSetRotation(Fx.m_Rot);
			RenderTools()->SelectSprite(SPRITE_PARRY_FLASH);
			IGraphics::CQuadItem Q(Fx.m_Pos.x, Fx.m_Pos.y, Sc, Sc);
			Graphics()->QuadsDraw(&Q, 1);
		}
		else if(Fx.m_Kind == 2) // ice_shard
		{
			Fx.m_Vel.y += 0.5f * 50.0f * 50.0f * Dt;
			vec2 Next = Fx.m_Pos + Fx.m_Vel * Dt;
			if(Collision()->CheckPoint(Next))
				Fx.m_Vel = vec2(0.0f, 0.0f);
			else
			{
				Fx.m_Pos = Next;
				Fx.m_Rot += Fx.m_RotSpeed * Dt;
			}
			const float Sz = 15.0f;
			Graphics()->SetColor(1.0f, 1.0f, 1.0f, clamp(1.2f - t, 0.0f, 1.0f));
			Graphics()->QuadsSetRotation(Fx.m_Rot);
			RenderTools()->SelectSprite(Fx.m_Variant ? SPRITE_ICE_SHARD_1 : SPRITE_ICE_SHARD_0);
			IGraphics::CQuadItem Q(Fx.m_Pos.x, Fx.m_Pos.y, Sz, Sz);
			Graphics()->QuadsDraw(&Q, 1);
		}
		else if(Fx.m_Kind == 3) // frost_puff
		{
			Fx.m_Pos += Fx.m_Vel * Dt;
			Fx.m_Rot += Fx.m_RotSpeed * Dt;
			const int Frame = Fx.m_Variant ? 3 : clamp((int)(t * 4.0f), 0, 3);
			const float Sc = (Fx.m_Variant ? 3.0f : mix(1.2f, 3.0f, t)) * 15.0f;
			Graphics()->SetColor(1.0f, 1.0f, 1.0f, Fx.m_Variant ? (1.0f - t) : 1.0f);
			Graphics()->QuadsSetRotation(Fx.m_Rot);
			RenderTools()->SelectSprite(SPRITE_FROST_PUFF_0 + Frame);
			IGraphics::CQuadItem Q(Fx.m_Pos.x, Fx.m_Pos.y, Sc, Sc);
			Graphics()->QuadsDraw(&Q, 1);
		}
		else if(Fx.m_Kind == 4) // saw_spark
		{
			const float Sz = 15.0f * 1.6f;
			Graphics()->SetColor(1.0f, 1.0f, 1.0f, 1.0f - t);
			Graphics()->QuadsSetRotation(Fx.m_Rot);
			RenderTools()->SelectSprite(SPRITE_SAW_SPARK);
			IGraphics::CQuadItem Q(Fx.m_Pos.x, Fx.m_Pos.y, Sz, Sz);
			Graphics()->QuadsDraw(&Q, 1);
		}
	}
	Graphics()->QuadsEnd();
}

void CPlayers::RenderWeaponShots()
{
	const float IntraTick = Client()->IntraGameTick();
	const int CurTick = Client()->GameTick();
	const int Num = Client()->SnapNumItems(IClient::SNAP_CURRENT);

	for(int i = 0; i < Num; i++)
	{
		IClient::CSnapItem Item;
		const void *pData = Client()->SnapGetItem(IClient::SNAP_CURRENT, i, &Item);
		if(Item.m_Type != NETOBJTYPE_WEAPONSHOT)
			continue;

		const CNetObj_WeaponShot *pCur = (const CNetObj_WeaponShot *)pData;
		const CNetObj_WeaponShot *pPrev = (const CNetObj_WeaponShot *)Client()->SnapFindItem(
			IClient::SNAP_PREV, NETOBJTYPE_WEAPONSHOT, Item.m_ID);

		const vec2 Pos = pPrev
			? mix(vec2((float)pPrev->m_X, (float)pPrev->m_Y), vec2((float)pCur->m_X, (float)pCur->m_Y), IntraTick)
			: vec2((float)pCur->m_X, (float)pCur->m_Y);

		if(pCur->m_Kind == WEAPONSHOT_BOOMERANG)
		{
			const vec2 Vel(pCur->m_VelX / 100.0f, pCur->m_VelY / 100.0f);
			const float Spin = (CurTick - pCur->m_StartTick + IntraTick) * (18.0f * pi / 180.0f);
			const float Sz = 96.0f * 0.47f;
			static const float s_aGhostAlpha[3] = {0.38f, 0.22f, 0.12f};

			Graphics()->TextureSet(g_pData->m_aImages[IMAGE_WEAPONS2].m_Id);
			Graphics()->QuadsBegin();
			RenderTools()->SelectSprite(SPRITE_WEAPON_BOOMERANG);
			for(int g = 3; g >= 1; g--)
			{
				const vec2 GPos = Pos - Vel * (float)g;
				Graphics()->SetColor(1.0f, 0.85f, 0.65f, s_aGhostAlpha[g - 1]);
				Graphics()->QuadsSetRotation(Spin - g * (18.0f * pi / 180.0f));
				IGraphics::CQuadItem GQ(GPos.x, GPos.y, Sz, Sz);
				Graphics()->QuadsDraw(&GQ, 1);
			}
			Graphics()->SetColor(1.0f, 1.0f, 1.0f, 1.0f);
			Graphics()->QuadsSetRotation(Spin);
			IGraphics::CQuadItem Q(Pos.x, Pos.y, Sz, Sz);
			Graphics()->QuadsDraw(&Q, 1);
			Graphics()->QuadsEnd();
		}
		else if(pCur->m_Kind == WEAPONSHOT_HARPOON)
		{
			const vec2 BoltDir = length(vec2((float)pCur->m_VelX, (float)pCur->m_VelY)) > 0.1f
				? normalize(vec2((float)pCur->m_VelX, (float)pCur->m_VelY))
				: vec2(1.0f, 0.0f);
			const float BoltAngle = atan2f(BoltDir.y, BoltDir.x);
			const float Scale = 0.47f;
			const vec2 EyePos = Pos - BoltDir * (92.0f * Scale);

			// Emit spark on wall anchor transition
			if(pPrev && pPrev->m_State == HARPOON_FLYING && pCur->m_State == HARPOON_ANCHORED_WALL)
				AddSawSpark(Pos, -BoltDir);

			// Rope from owner's muzzle to bolt eye
			if(pCur->m_Owner >= 0 && pCur->m_Owner < MAX_CHARACTERS &&
			   m_pClient->m_Snap.m_aCharacters[pCur->m_Owner].m_Active)
			{
				const CNetObj_Character &OCur = m_pClient->m_Snap.m_aCharacters[pCur->m_Owner].m_Cur;
				const CNetObj_Character &OPrev = m_pClient->m_Snap.m_aCharacters[pCur->m_Owner].m_Prev;
				const vec2 OPos = mix(vec2((float)OPrev.m_X, (float)OPrev.m_Y), vec2((float)OCur.m_X, (float)OCur.m_Y), IntraTick);
				const float OAng = OCur.m_Angle / 256.0f;
				const vec2 StoredMuzzle = CustomStuff()->m_aPlayerInfo[pCur->m_Owner].m_MuzzlePos;
				const vec2 Muzzle = (length(StoredMuzzle) > 1.0f && distance(StoredMuzzle, OPos) < 120.0f)
					? StoredMuzzle
					: (OPos + vec2(0.0f, -16.0f) + vec2(cosf(OAng), sinf(OAng)) * 44.0f);
				const bool Taut = (pCur->m_State == HARPOON_HOOKED_CHAR || pCur->m_State == HARPOON_ANCHORED_WALL);
				const float Sag = Taut ? 0.0f : 20.0f;
				const vec2 Mid = (Muzzle + EyePos) * 0.5f + vec2(0.0f, Sag);
				const float RopeLen = max(1.0f, distance(Muzzle, EyePos));
				const int Segs = clamp((int)ceilf(RopeLen / 15.0f), 1, 64);

				Graphics()->TextureSet(g_pData->m_aImages[IMAGE_WEAPONS2].m_Id);
				Graphics()->QuadsBegin();
				Graphics()->SetColor(1.0f, 1.0f, 1.0f, 1.0f);
				RenderTools()->SelectSprite(SPRITE_HARPOON_ROPE);
				for(int s = 0; s < Segs; s++)
				{
					const float t0 = s / (float)Segs;
					const float t1 = (s + 1) / (float)Segs;
					const vec2 P0 = Muzzle * ((1.0f - t0) * (1.0f - t0)) + Mid * (2.0f * (1.0f - t0) * t0) + EyePos * (t0 * t0);
					const vec2 P1 = Muzzle * ((1.0f - t1) * (1.0f - t1)) + Mid * (2.0f * (1.0f - t1) * t1) + EyePos * (t1 * t1);
					const vec2 D = P1 - P0;
					const float L = max(1.0f, length(D));
					const vec2 C = (P0 + P1) * 0.5f;
					Graphics()->QuadsSetRotation(atan2f(D.y, D.x));
					IGraphics::CQuadItem RQ(C.x, C.y, L, 15.0f);
					Graphics()->QuadsDraw(&RQ, 1);
				}
				Graphics()->QuadsEnd();
			}

			// Bolt sprite (pivot at tip (95,16) -> center sits 48*Scale behind Pos)
			const vec2 BoltCenter = Pos - BoltDir * (48.0f * Scale);
			Graphics()->TextureSet(g_pData->m_aImages[IMAGE_WEAPONS2].m_Id);
			Graphics()->QuadsBegin();
			Graphics()->SetColor(1.0f, 1.0f, 1.0f, 1.0f);
			Graphics()->QuadsSetRotation(BoltAngle);
			RenderTools()->SelectSprite(SPRITE_HARPOON_BOLT);
			IGraphics::CQuadItem BQ(BoltCenter.x, BoltCenter.y, 96.0f * Scale, 32.0f * Scale);
			Graphics()->QuadsDraw(&BQ, 1);
			Graphics()->QuadsEnd();
		}
		else if(pCur->m_Kind == WEAPONSHOT_SAWBLADE)
		{
			const bool Embedded = pCur->m_State == SAWBLADE_EMBEDDED;
			const float Spin = (CurTick - pCur->m_StartTick + IntraTick) * (50.0f * pi / 180.0f);
			const int Sprite = Embedded ? SPRITE_SAW_BLUR : ((CurTick & 1) ? SPRITE_SAW_BLUR : SPRITE_SAW_BLADE);
			const float Sz = 64.0f * 0.47f;

			// Emit bounce sparks on velocity flip or periodic embedded edge sparks every 3 ticks
			if(pPrev && !Embedded)
			{
				const vec2 PrevV((float)pPrev->m_VelX, (float)pPrev->m_VelY);
				const vec2 CurV((float)pCur->m_VelX, (float)pCur->m_VelY);
				if(dot(PrevV, CurV) < 0.0f)
					AddSawSpark(Pos, length(CurV) > 1.0f ? normalize(CurV) : vec2(0.0f, -1.0f));
			}
			else if(Embedded && (CurTick % 3) == 0 && m_LastSawSparkTick != CurTick)
			{
				const float Side = ((CurTick / 3) & 1) ? 1.0f : -1.0f;
				AddSawSpark(Pos + vec2(Side * 8.0f, -6.0f), vec2(Side, -1.0f));
			}

			Graphics()->TextureSet(g_pData->m_aImages[IMAGE_WEAPONS2].m_Id);
			Graphics()->QuadsBegin();
			Graphics()->SetColor(1.0f, 1.0f, 1.0f, 1.0f);
			Graphics()->QuadsSetRotation(Spin);
			RenderTools()->SelectSprite(Sprite);
			IGraphics::CQuadItem Q(Pos.x, Pos.y, Sz, Sz);
			Graphics()->QuadsDraw(&Q, 1);
			Graphics()->QuadsEnd();
		}
	}
	if((CurTick % 3) == 0)
		m_LastSawSparkTick = CurTick;
}

void CPlayers::OnRender()
{
	CustomStuff()->ClearImpacts();
	RenderSevered();

	// const int aTeamColors[2] = {2555648, 8912640};
	// const int aTeamFeetColors[2] = {65280, 10354432};

	// update RenderInfo for ninja
	for(int i = 0; i < MAX_CLIENTS; ++i)
	{
		m_aRenderInfo[i] = m_pClient->m_aClients[i].m_RenderInfo;
	}
	for(int i = 0; i < MAX_NPCS; ++i)
		m_aRenderInfo[NpcCoreIndex(i)] = m_pClient->m_aNpcClients[i].m_RenderInfo;

	CustomStuff()->m_LocalAlive = false;

	// render other players in two passes, first pass we render the other, second pass we render our self
	for(int p = 0; p < 4; p++)
	{
		for(int i = 0; i < MAX_CLIENTS; i++)
		{
			// only render active characters
			if(!m_pClient->m_Snap.m_aCharacters[i].m_Active)
				continue;

			const void *pPrevInfo = Client()->SnapFindItem(IClient::SNAP_PREV, NETOBJTYPE_PLAYERINFO, i);
			const void *pInfo = Client()->SnapFindItem(IClient::SNAP_CURRENT, NETOBJTYPE_PLAYERINFO, i);

			if(pInfo)
			{
				const CNetObj_PlayerInfo *pPrevPlayerInfo =
					pPrevInfo ? (const CNetObj_PlayerInfo *)pPrevInfo : (const CNetObj_PlayerInfo *)pInfo;
				//
				bool Local = ((const CNetObj_PlayerInfo *)pInfo)->m_Local != 0;
				if((p % 2) == 0 && Local)
					continue;
				if((p % 2) == 1 && !Local)
					continue;

				CNetObj_Character PrevChar = m_pClient->m_Snap.m_aCharacters[i].m_Prev;
				CNetObj_Character CurChar = m_pClient->m_Snap.m_aCharacters[i].m_Cur;

				CPlayerInfo *pCustomPlayerInfo = &CustomStuff()->m_aPlayerInfo[i];

				if((p < 2 && pCustomPlayerInfo->BackHook()) || (p >= 2 && !pCustomPlayerInfo->BackHook()))
					RenderHook(&PrevChar, &CurChar, pPrevPlayerInfo, (const CNetObj_PlayerInfo *)pInfo);
				else
					RenderPlayer(&PrevChar, &CurChar, pPrevPlayerInfo, (const CNetObj_PlayerInfo *)pInfo);
			}
		}

		if((p % 2) == 1)
			continue;
		for(int Slot = 0; Slot < MAX_NPCS; Slot++)
		{
			const int i = NpcCoreIndex(Slot);
			if(!m_pClient->m_Snap.m_aCharacters[i].m_Active)
				continue;

			CNetObj_PlayerInfo Info;
			mem_zero(&Info, sizeof(Info));
			Info.m_ClientID = i;
			Info.m_Local = 0;
			Info.m_Team = m_pClient->m_aNpcClients[Slot].m_Team;

			CNetObj_Character PrevChar = m_pClient->m_Snap.m_aCharacters[i].m_Prev;
			CNetObj_Character CurChar = m_pClient->m_Snap.m_aCharacters[i].m_Cur;
			CPlayerInfo *pCustomPlayerInfo = &CustomStuff()->m_aPlayerInfo[i];
			if((p < 2 && pCustomPlayerInfo->BackHook()) || (p >= 2 && !pCustomPlayerInfo->BackHook()))
				RenderHook(&PrevChar, &CurChar, &Info, &Info);
			else
				RenderPlayer(&PrevChar, &CurChar, &Info, &Info);
		}
	}

	RenderWeaponShots();
	RenderSpecialFx();

	// get weapons and kits
	for(int i = 0; i < MAX_CLIENTS; i++)
	{
		const void *pInfo = Client()->SnapFindItem(IClient::SNAP_CURRENT, NETOBJTYPE_PLAYERINFO, i);

		if(pInfo)
		{
			bool Local = ((const CNetObj_PlayerInfo *)pInfo)->m_Local != 0;

			if(Local)
			{
				CustomStuff()->m_LocalKits = ((const CNetObj_PlayerInfo *)pInfo)->m_Kits;

				CustomStuff()->m_WeaponSlot = ((const CNetObj_PlayerInfo *)pInfo)->m_WeaponSlot;

				const CNetObj_PlayerInfo *pPlayerInfo = (const CNetObj_PlayerInfo *)pInfo;
				const int aDefinitionIds[] = {pPlayerInfo->m_Weapon1DefinitionId,
											  pPlayerInfo->m_Weapon2DefinitionId,
											  pPlayerInfo->m_Weapon3DefinitionId,
											  pPlayerInfo->m_Weapon4DefinitionId};
				const int aLevels[] = {pPlayerInfo->m_Weapon1Level,
									   pPlayerInfo->m_Weapon2Level,
									   pPlayerInfo->m_Weapon3Level,
									   pPlayerInfo->m_Weapon4Level};
				for(int Slot = 0; Slot < 4; ++Slot)
					if(!CWeaponCatalog::TryFromProtocol(
						   aDefinitionIds[Slot], aLevels[Slot], &CustomStuff()->m_aSnapWeapon[Slot]))
						CustomStuff()->m_aSnapWeapon[Slot] = {};
			}
		}
	}
}
