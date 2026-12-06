#include <algorithm>
#include <math.h>
#include <memory>
#include <string.h>

#include <engine/editor.h>
#include <engine/engine.h>
#include <engine/friends.h>
#include <engine/graphics.h>
#include <engine/textrender.h>
#include <engine/demo.h>
#include <engine/map.h>
#include <engine/platform_services.h>
#include <engine/storage.h>
#include <engine/sound.h>
#include <engine/gamepad.h>
#include <engine/serverbrowser.h>
#include <engine/shared/demo.h>
#include <engine/shared/config.h>

#include <generated/protocol.h>
#include <generated/game_data.h>

#include <game/localization.h>
#include <game/challenge/challenge_variant.h>
#include <game/client/lineinput.h>
#include <game/version.h>
#include <game/npc.h>
#include <game/weapons/weapon_catalog.h>
#include <game/pve/pve_environment.h>
#include <game/weapons/weapon_packages.h>
#include <game/weapons/weapon_presentation_runtime.h>
#include <game/weapons/weapon_script_runtime.h>
#include <game/weapons/forge.h>
#include "render.h"

#include "gameclient.h"

#include "customstuff.h"
#include "skelebank.h"
#include "weapon_resources.h"

#include "components/block.h"
#include "components/binds.h"
#include "components/broadcast.h"
#include "components/gamevote.h"
#include "components/pve_roguelite.h"
#include "components/camera.h"
#include "components/chat.h"
#include "components/console.h"
#include "components/controls.h"
#include "components/countryflags.h"
#include "components/damageind.h"
#include "components/debughud.h"
#include "components/effects.h"
#include "components/picker.h"
#include "components/inventory.h"
#include "components/flow.h"
#include "components/hud.h"
#include "components/items.h"
#include "components/weapons.h"
#include "components/weapon_presentation.h"
#include "components/fluid.h"
#include "components/cbelt.h"
#include "components/buildings.h"
#include "components/buildings2.h"
#include "components/build_placement.h"
#include "components/droids.h"
#include "components/killmessages.h"
#include "components/mapimages.h"
#include "components/maplayers.h"
#include "components/menus.h"
#include "components/motd.h"
#include "components/particles.h"
#include "components/light.h"
#include "components/blood.h"
#include "components/guts.h"
#include "components/brains.h"

namespace
{
class CClientWeaponScriptHost final : public IWeaponScriptHost
{
	CGameClient::CPredictedScriptEntity *m_pEntities;
	int *m_pCount;
	int m_aState[8];
	uint32_t m_RandomState;
	CWeaponSpec m_Weapon;
	vec2 m_Pos;
	vec2 m_Direction;
	int m_TickSpeed;

  public:
	CClientWeaponScriptHost(CGameClient::CPredictedScriptEntity *pEntities,
							int *pCount,
							const CNetObj_WeaponRuntime &Runtime,
							CWeaponSpec Weapon,
							int TickSpeed)
		: m_pEntities(pEntities), m_pCount(pCount), m_RandomState((uint32_t)Runtime.m_RandomState), m_Weapon(Weapon),
		  m_Pos(0, 0), m_Direction(0, -1), m_TickSpeed(TickSpeed)
	{
		m_aState[0] = Runtime.m_State0;
		m_aState[1] = Runtime.m_State1;
		m_aState[2] = Runtime.m_State2;
		m_aState[3] = Runtime.m_State3;
		m_aState[4] = Runtime.m_State4;
		m_aState[5] = Runtime.m_State5;
		m_aState[6] = Runtime.m_State6;
		m_aState[7] = Runtime.m_State7;
	}

	void SetOrigin(vec2 Pos, vec2 Direction)
	{
		m_Pos = Pos;
		m_Direction = length(Direction) > 0.001f ? normalize(Direction) : vec2(0, -1);
	}
	const CWeaponSpec &Weapon() const { return m_Weapon; }
	int ScriptStateGet(int Index) const override { return m_aState[Index]; }
	void ScriptStateSet(int Index, int Value) override { m_aState[Index] = Value; }
	uint32_t ScriptRandom() override
	{
		uint32_t Value = m_RandomState ? m_RandomState : 0x6d2b79f5u;
		Value ^= Value << 13;
		Value ^= Value >> 17;
		Value ^= Value << 5;
		m_RandomState = Value;
		return Value;
	}
	bool ScriptCommand(const CWeaponScriptCommand &Command) override
	{
		// Prediction is intentionally unable to execute authoritative world,
		// inventory, controller, or bomb commands.
		if(Command.m_Kind == WEAPON_SCRIPT_COMMAND_VISUAL)
			return true;
		if(Command.m_Kind < WEAPON_SCRIPT_COMMAND_SPAWN_PROJECTILE ||
		   Command.m_Kind > WEAPON_SCRIPT_COMMAND_SPAWN_SUMMON)
			return false;
		CWeaponScriptSpawn Spawn{};
		Spawn.m_Kind = Command.m_Kind - WEAPON_SCRIPT_COMMAND_SPAWN_PROJECTILE;
		Spawn.m_Speed = Command.m_aArgs[0];
		Spawn.m_LifeTicks = Command.m_aArgs[1];
		Spawn.m_Damage = Command.m_aArgs[2];
		Spawn.m_Radius = Command.m_aArgs[3];
		Spawn.m_Bounces = Command.m_aArgs[4];
		Spawn.m_Gravity = Command.m_aArgs[5];
		Spawn.m_Count = Command.m_aArgs[6];
		if(*m_pCount + Spawn.m_Count > 64)
			return false;
		for(int i = 0; i < Spawn.m_Count; ++i)
		{
			CGameClient::CPredictedScriptEntity &Entity = m_pEntities[(*m_pCount)++];
			Entity.m_Active = true;
			Entity.m_Weapon = m_Weapon;
			Entity.m_Kind = Spawn.m_Kind;
			Entity.m_From = m_Pos;
			Entity.m_Pos = Spawn.m_Kind == WEAPON_SCRIPT_SPAWN_RAY ? m_Pos + m_Direction * Spawn.m_Speed : m_Pos;
			Entity.m_Velocity = Spawn.m_Kind == WEAPON_SCRIPT_SPAWN_RAY
									? vec2(0, 0)
									: m_Direction * (Spawn.m_Speed / (float)m_TickSpeed);
			Entity.m_Radius = Spawn.m_Radius;
			Entity.m_Life = Spawn.m_LifeTicks;
		}
		return true;
	}
};
} // namespace
#include "components/tracer.h"
#include "components/splatter.h"
#include "components/spark.h"
#include "components/radar.h"
#include "components/players.h"
#include "components/ball.h"
#include "components/nameplates.h"
#include "components/scoreboard.h"
#include "components/skins.h"
#include "components/sounds.h"
#include "components/spectator.h"
#include "components/voting.h"

CGameClient g_GameClient;

inline vec2 RandomDir()
{
	return normalize(vec2(frandom() - 0.5f, frandom() - 0.5f));
}

bool CGameClient::LoadChallengeScript(const CNetMsg_Sv_ChallengeInfo &Info)
{
	m_ChallengeScriptLoaded = false;
	m_ChallengeScript.Deactivate();
	m_ChallengeVariantMask = Info.m_VariantMask;
	m_ChallengeSeed = Info.m_FixedSeed;
	m_ChallengeInfoReceived = true;
	str_copy(m_aChallengeContentHash, Info.m_pContentHash, sizeof(m_aChallengeContentHash));
	EnsureDarkVisionRenderBuffers();
	if(!Info.m_Active)
		return true;
	if(!g_Config.m_ClChallengeScript[0])
	{
		Console()->Print(IConsole::OUTPUT_LEVEL_ADDINFO, "challenge", "challenge prediction script is not installed");
		return false;
	}
	if(g_Config.m_ClChallengeContentHash[0] && str_comp(Info.m_pContentHash, "none") != 0 &&
	   str_comp_nocase(g_Config.m_ClChallengeContentHash, Info.m_pContentHash) != 0)
	{
		Console()->Print(IConsole::OUTPUT_LEVEL_ADDINFO, "challenge", "challenge script content hash mismatch");
		return false;
	}
	char aPath[1024];
	IOHANDLE File = Storage()->OpenFile(g_Config.m_ClChallengeScript, IOFLAG_READ, IStorage::TYPE_ALL, aPath, sizeof(aPath));
	if(!File && (g_Config.m_ClChallengeScript[0] == '/' ||
				(g_Config.m_ClChallengeScript[0] && g_Config.m_ClChallengeScript[1] == ':')))
	{
		str_copy(aPath, g_Config.m_ClChallengeScript, sizeof(aPath));
		File = io_open(aPath, IOFLAG_READ);
	}
	if(!File)
		return false;
	const long Size = io_length(File);
	if(Size <= 0 || Size > 1024 * 1024)
	{
		io_close(File);
		return false;
	}
	char *pSource = (char *)mem_alloc((unsigned)Size, 1);
	const unsigned Read = io_read(File, pSource, (unsigned)Size);
	io_close(File);
	if(Read != (unsigned)Size)
	{
		mem_free(pSource);
		return false;
	}
	CModApiDescriptor Descriptor;
	Descriptor.m_ApiVersion = Info.m_ApiVersion;
	Descriptor.m_Capabilities = MOD_CAPABILITY_GAMEPLAY_RULES;
	char aError[256];
	const bool Loaded = m_ChallengeScript.Activate(Descriptor, (uint32_t)Info.m_FixedSeed, aError, sizeof(aError)) &&
		m_ChallengeScript.LoadScript(g_Config.m_ClChallengeScript, pSource, (int)Size, aError, sizeof(aError));
	mem_free(pSource);
	if(!Loaded)
	{
		Console()->Print(IConsole::OUTPUT_LEVEL_ADDINFO, "challenge", aError);
		m_ChallengeScript.Deactivate();
		return false;
	}
	m_ChallengeScriptLoaded = true;
	return true;
}

void CGameClient::EnsureDarkVisionRenderBuffers()
{
	if(!DarkVisionEnabled())
		return;

	// DarkVision is a server-authoritative visual rule. It cannot be disabled
	// by a local gfx_multibuffering preference because the light composition
	// pass requires these render targets. Keep the user's value so it can be
	// restored when this server session ends.
	if(!g_Config.m_GfxMultiBuffering)
	{
		if(!m_DarkVisionForcedMultiBuffering)
		{
			m_DarkVisionPreviousMultiBuffering = g_Config.m_GfxMultiBuffering != 0;
			m_DarkVisionForcedMultiBuffering = true;
		}
		g_Config.m_GfxMultiBuffering = 1;
	}

	if(!m_TextureBuffersCreated)
	{
		Graphics()->CreateTextureBuffer(Graphics()->ScreenWidth(), Graphics()->ScreenHeight());
		m_TextureBuffersCreated = true;
		Graphics()->ClearBufferTexture(LightingBrightness());
	}
}

void CGameClient::RefreshTextureBuffers()
{
	if(m_TextureBuffersCreated)
	{
		Graphics()->DestroyTextureBuffer();
		m_TextureBuffersCreated = false;
	}

	if(g_Config.m_GfxMultiBuffering)
	{
		Graphics()->CreateTextureBuffer(Graphics()->ScreenWidth(), Graphics()->ScreenHeight());
		m_TextureBuffersCreated = true;
		Graphics()->ClearBufferTexture(LightingBrightness());
	}
}

void CGameClient::ApplyMultiBuffering()
{
	RefreshTextureBuffers();
}

bool CGameClient::ApplyWindowSettings()
{
	IEngineGraphics *pEngineGraphics = Kernel()->RequestInterface<IEngineGraphics>();
	if(!pEngineGraphics)
		return false;

	const int PrevWidth = Graphics()->ScreenWidth();
	const int PrevHeight = Graphics()->ScreenHeight();
	int Width = g_Config.m_GfxScreenWidth;
	int Height = g_Config.m_GfxScreenHeight;
	if(!pEngineGraphics->ApplyWindowSettings(&Width,
		&Height,
		g_Config.m_GfxScreen,
		g_Config.m_GfxFullscreen != 0,
		g_Config.m_GfxBorderless != 0))
		return false;

	g_Config.m_GfxScreenWidth = Width;
	g_Config.m_GfxScreenHeight = Height;
	if(Graphics()->ScreenWidth() != PrevWidth || Graphics()->ScreenHeight() != PrevHeight)
		RefreshTextureBuffers();
	return true;
}

bool CGameClient::ApplyVSync()
{
	IEngineGraphics *pEngineGraphics = Kernel()->RequestInterface<IEngineGraphics>();
	return pEngineGraphics && pEngineGraphics->ApplyVSync(g_Config.m_GfxVsync != 0);
}

bool CGameClient::ApplyTextureSettings()
{
	return Graphics()->ReloadTextureSettings();
}

bool CGameClient::ApplySoundSettings()
{
	IEngineSound *pEngineSound = Kernel()->RequestInterface<IEngineSound>();
	if(!pEngineSound)
		return false;

	Sound()->StopAll();
	pEngineSound->Shutdown();
	if(pEngineSound->Init() != 0)
		return false;

	m_pSounds->ApplySettings();
	return true;
}

void CGameClient::UpdateLocalVisionStatus()
{
	m_LocalVisionOwner = m_Snap.m_LocalClientID;
	if(m_Snap.m_SpecInfo.m_Active && m_Snap.m_SpecInfo.m_SpectatorID >= 0 &&
		m_Snap.m_SpecInfo.m_SpectatorID < MAX_CLIENTS)
	{
		m_LocalVisionOwner = m_Snap.m_SpecInfo.m_SpectatorID;
	}
	else if(m_LocalVisionOwner < 0 || m_LocalVisionOwner >= MAX_CLIENTS)
	{
		m_LocalVisionOwner = -1;
	}

	m_LocalFlashStartTick = 0;
	m_LocalFlashEndTick = 0;
	m_LocalBlindEndTick = 0;
	m_LocalFlashAlpha = 0;
	m_LocalLightingTarget = 255;
	if(m_LocalVisionOwner >= 0 && m_LocalVisionOwner < MAX_CLIENTS)
	{
		const SVisionStatus &Status = m_aVisionStatus[m_LocalVisionOwner];
		m_LocalFlashStartTick = Status.m_FlashStartTick;
		m_LocalFlashEndTick = Status.m_FlashEndTick;
		m_LocalBlindEndTick = Status.m_BlindEndTick;
		m_LocalFlashAlpha = Status.m_FlashAlpha;
		m_LocalLightingTarget = clamp(Status.m_LightingBrightness, 0, 255);
	}
}

void CGameClient::UpdateVisionLighting()
{
	const bool ChallengeDark = m_ChallengeInfoReceived &&
		ChallengeVariantEnabled(m_ChallengeVariantMask, CHALLENGE_DARK);
	int EnvironmentBrightness = 255;
	if(m_PveEnvironmentBiome == PVE_BIOME_BLUE_PLANET)
	{
		switch(m_PveEnvironmentPhase)
		{
			case PVE_ENV_PHASE_WARNING: EnvironmentBrightness = 128; break;
			case PVE_ENV_PHASE_DARK: EnvironmentBrightness = 16; break;
			case PVE_ENV_PHASE_RECOVERY: EnvironmentBrightness = 192; break;
			default: break;
		}
	}
	const float Target = ChallengeDark ? 0.0f :
		min(clamp(m_LocalLightingTarget, 0, 255), EnvironmentBrightness) / 255.0f;
	if(!m_pClient || Client()->State() < IClient::STATE_ONLINE)
	{
		m_LocalLightingBrightness = Target;
		return;
	}

	// Exponential-style frame-rate independent easing. The target comes from the
	// server, while this interpolation keeps a grenade effect from popping the
	// entire light buffer on a snapshot boundary.
	const float Factor = clamp(Client()->RenderFrameTime() * 8.0f, 0.0f, 1.0f);
	m_LocalLightingBrightness += (Target - m_LocalLightingBrightness) * Factor;
	if(fabs(Target - m_LocalLightingBrightness) < 0.001f)
		m_LocalLightingBrightness = Target;
}

bool CGameClient::LocalZoomAllowed() const
{
	if(!m_pClient || (Client()->State() != IClient::STATE_ONLINE &&
		Client()->State() != IClient::STATE_DEMOPLAYBACK))
		return true;
	return !m_Snap.m_pLocalInfo || m_Snap.m_pLocalInfo->m_ZoomAllowed != 0;
}

int CGameClient::ServerZoom() const
{
	if(m_Snap.m_pLocalInfo)
		return clamp(m_Snap.m_pLocalInfo->m_Zoom, 1, 30);
	return clamp(g_Config.m_SvZoom, 1, 30);
}

float CGameClient::FlashOverlayAlpha() const
{
	if(!m_pClient || m_LocalFlashEndTick <= m_LocalFlashStartTick || m_LocalFlashAlpha <= 0)
		return 0.0f;

	const float Now = m_pClient->GameTick() + m_pClient->IntraGameTick();
	if(Now < m_LocalFlashStartTick || Now >= m_LocalFlashEndTick)
		return 0.0f;

	const float Duration = (float)(m_LocalFlashEndTick - m_LocalFlashStartTick);
	const float Elapsed = Now - m_LocalFlashStartTick;
	const float Progress = clamp(Elapsed / max(Duration, 1.0f), 0.0f, 1.0f);
	// A short attack followed by a long, smooth fade keeps the flash readable
	// without making the first frame pop harshly at low tick rates.
	const float FadeIn = clamp(Progress / 0.08f, 0.0f, 1.0f);
	const float FadeOut = clamp((1.0f - Progress) / 0.18f, 0.0f, 1.0f);
	return (m_LocalFlashAlpha / 255.0f) * min(FadeIn, FadeOut);
}

void CGameClient::RenderVisionOverlay()
{
	const float Alpha = FlashOverlayAlpha();
	if(Alpha <= 0.001f || !Graphics())
		return;

	float ScreenX = 0.0f;
	float ScreenY = 0.0f;
	float ScreenW = 0.0f;
	float ScreenH = 0.0f;
	Graphics()->GetScreen(&ScreenX, &ScreenY, &ScreenW, &ScreenH);
	Graphics()->MapScreen(0, 0, Graphics()->ScreenWidth(), Graphics()->ScreenHeight());
	Graphics()->TextureClear();
	Graphics()->BlendNormal();
	Graphics()->QuadsBegin();
	Graphics()->SetColor(1.0f, 1.0f, 1.0f, Alpha);
	IGraphics::CQuadItem Fullscreen(Graphics()->ScreenWidth() * 0.5f,
		Graphics()->ScreenHeight() * 0.5f,
		(float)Graphics()->ScreenWidth(),
		(float)Graphics()->ScreenHeight());
	Graphics()->QuadsDraw(&Fullscreen, 1);
	Graphics()->QuadsEnd();
	Graphics()->MapScreen(ScreenX, ScreenY, ScreenW, ScreenH);
}

void CGameClient::RestoreDarkVisionRenderBuffers()
{
	if(!m_DarkVisionForcedMultiBuffering)
		return;

	g_Config.m_GfxMultiBuffering = m_DarkVisionPreviousMultiBuffering ? 1 : 0;
	m_DarkVisionForcedMultiBuffering = false;
}

// instanciate all systems
static CKillMessages gs_KillMessages;
static CCamera gs_Camera;
static CChat gs_Chat;
static CMotd gs_Motd;
static CBroadcast gs_Broadcast;
static CGameVoteDisplay gs_GameVoteDisplay;
static CPveRoguelite gs_PveRoguelite;
static CGameConsole gs_GameConsole;
static CBinds gs_Binds;
static CBlocks gs_Blocks;
static CParticles gs_Particles;
static CBlood gs_Blood;
static CGuts gs_Guts;
static CBrains gs_Brains;
static CTracer gs_Tracers;
static CSplatter gs_Splatter;
static CSpark gs_Spark;
static CFluid gs_Fluid;
static CCBelt gs_CBelt;
static CLight gs_Light;
static CMenus gs_Menus;
static CSkins gs_Skins;
static CCountryFlags gs_CountryFlags;
static CFlow gs_Flow;
static CHud gs_Hud;
static CWeaponPresentation gs_WeaponPresentation;
static CDebugHud gs_DebugHud;
static CControls gs_Controls;
static CEffects gs_Effects;
static CScoreboard gs_Scoreboard;
static CSounds gs_Sounds;
static CPicker gs_Picker;
static CInventory gs_Inventory;
static CBuildPlacement gs_BuildPlacement;
static CDamageInd gsDamageInd;
static CVoting gs_Voting;
static CSpectator gs_Spectator;

static CDroids gs_Droids;
static CPlayers gs_Players;
static CBalls gs_Balls;
static CNamePlates gs_NamePlates;
static CItems gs_Items;
static CWeapons gs_Weapons;
static CBuildings gs_Buildings;
static CBuildings2 gs_Buildings2;
static CRadar gs_Radar;
static CMapImages gs_MapImages;

static CMapLayers gs_MapLayersBackGround(CMapLayers::TYPE_BACKGROUND);
static CMapLayers gs_MapLayersForeGround(CMapLayers::TYPE_FOREGROUND);

CGameClient::CStack::CStack()
{
	m_Num = 0;
}
void CGameClient::CStack::Add(class CComponent *pComponent)
{
	m_paComponents[m_Num++] = pComponent;
}

int CGameClient::RaceTime(int ClientID) const
{
	if(ClientID < 0 || ClientID >= MAX_CLIENTS || !m_Snap.m_pRaceInfo)
		return -1;
	const CNetObj_RacePlayer *pRace = m_Snap.m_apRacePlayers[ClientID];
	if(!pRace)
		return -1;
	if(pRace->m_Time >= 0)
		return pRace->m_Time;
	if(!m_pClient || m_pClient->GameTickSpeed() <= 0)
		return 0;
	return max(0, (m_pClient->GameTick() - pRace->m_StartTick) * 100 / m_pClient->GameTickSpeed());
}

void CGameClient::FormatRaceTime(int Time, char *pBuf, int BufSize)
{
	if(!pBuf || BufSize <= 0)
		return;
	if(Time < 0)
		str_copy(pBuf, "--:--.--", BufSize);
	else
		str_format(pBuf, BufSize, "%d:%02d.%02d", Time / 6000, (Time / 100) % 60, Time % 100);
}

const char *CGameClient::Version()
{
	return GAME_VERSION;
}
const char *CGameClient::NetVersion()
{
	return GAME_NETVERSION;
}
const char *CGameClient::GetItemName(int Type)
{
	return m_NetObjHandler.GetObjName(Type);
}

bool CGameClient::GameplayInputCaptured() const
{
	return GameplayInputFullyCaptured() || m_pInventory->IsVisible();
}

bool CGameClient::GameplayInputFullyCaptured() const
{
	return m_pGameConsole->IsActive() || m_pChat->IsActive() || m_pMotd->IsActive() ||
		   m_pPveRoguelite->ChoiceActive() || m_pMenus->IsActive() || m_pGameVoteDisplay->IsActive() ||
		   gs_Spectator.IsActive() || gs_Picker.IsActive() || m_pPveRoguelite->DroneWheelActive();
}

void CGameClient::ConWeaponReloadClient(IConsole::IResult *pResult, void *pUserData)
{
	(void)pResult;
	CGameClient *pSelf = static_cast<CGameClient *>(pUserData);
	if(pSelf->Client()->State() != IClient::STATE_OFFLINE)
	{
		pSelf->Console()->Print(
			IConsole::OUTPUT_LEVEL_STANDARD, "weapon-mod", "disconnect before reloading weapon definitions");
		return;
	}
	if(!pSelf->m_pGraphics)
	{
		pSelf->Console()->Print(IConsole::OUTPUT_LEVEL_STANDARD, "weapon-mod", "client initialization is not complete");
		return;
	}
	char aError[256];
	if(!pSelf->ReloadWeaponPackages(aError, sizeof(aError)))
		pSelf->Console()->Print(IConsole::OUTPUT_LEVEL_STANDARD, "weapon-mod", aError);
	else
		pSelf->Console()->Print(IConsole::OUTPUT_LEVEL_STANDARD, "weapon-mod", "weapon definitions reloaded");
}

bool CGameClient::ReloadWeaponPackages(char *pError, int ErrorSize)
{
	char aRoot[1024];
	Storage()->GetCompletePath(IStorage::TYPE_SAVE, "workshop", aRoot, sizeof(aRoot));
	if(!WeaponPackagesLoadCollection(aRoot, g_Config.m_ClModIds, NetVersion(), g_Config.m_ClModHash, pError, ErrorSize))
		return false;
	if(!g_WeaponResources.Load(
		   Graphics(), Sound(), Storage(), Console(), aRoot, g_Config.m_ClLanguagefile, pError, ErrorSize))
	{
		CWeaponCatalog::ResetCustomDefinitions();
		CWeaponScriptRuntime::Reset();
		CWeaponPresentationRuntime::Reset();
		return false;
	}
	return true;
}

void CGameClient::OnConsoleInit()
{
	m_pEngine = Kernel()->RequestInterface<IEngine>();
	m_pClient = Kernel()->RequestInterface<IClient>();
	m_pTextRender = Kernel()->RequestInterface<ITextRender>();
	m_pSound = Kernel()->RequestInterface<ISound>();
	m_pGamepad = Kernel()->RequestInterface<IGamepad>();
	m_pInput = Kernel()->RequestInterface<IInput>();
	m_pConsole = Kernel()->RequestInterface<IConsole>();
	m_pStorage = Kernel()->RequestInterface<IStorage>();
	m_pDemoPlayer = Kernel()->RequestInterface<IDemoPlayer>();
	m_pDemoRecorder = Kernel()->RequestInterface<IDemoRecorder>();
	m_pServerBrowser = Kernel()->RequestInterface<IServerBrowser>();
	m_pEditor = Kernel()->RequestInterface<IEditor>();
	m_pFriends = Kernel()->RequestInterface<IFriends>();

	// setup pointers
	m_pBinds = &::gs_Binds;
	m_pGameConsole = &::gs_GameConsole;
	m_pParticles = &::gs_Particles;
	m_pBlood = &::gs_Blood;
	m_pGuts = &::gs_Guts;
	m_pBrains = &::gs_Brains;
	m_pTracers = &::gs_Tracers;
	m_pSplatter = &::gs_Splatter;
	m_pSpark = &::gs_Spark;
	m_pFluid = &::gs_Fluid;
	m_pCBelt = &::gs_CBelt;
	m_pLight = &::gs_Light;
	m_pMenus = &::gs_Menus;
	m_pInventory = &::gs_Inventory;
	m_pBuildPlacement = &::gs_BuildPlacement;
	m_pSkins = &::gs_Skins;
	m_pCountryFlags = &::gs_CountryFlags;
	m_pChat = &::gs_Chat;
	m_pFlow = &::gs_Flow;
	m_pCamera = &::gs_Camera;
	m_pControls = &::gs_Controls;
	m_pEffects = &::gs_Effects;
	m_pSounds = &::gs_Sounds;
	m_pMotd = &::gs_Motd;
	m_pGameVoteDisplay = &::gs_GameVoteDisplay;
	m_pPveRoguelite = &::gs_PveRoguelite;
	m_pDamageind = &::gsDamageInd;
	m_pMapimages = &::gs_MapImages;
	m_pVoting = &::gs_Voting;
	m_pScoreboard = &::gs_Scoreboard;
	m_pHud = &::gs_Hud;
	m_pItems = &::gs_Items;
	m_pWeapons = &::gs_Weapons;
	m_pBuildings = &::gs_Buildings;
	m_pBuildings2 = &::gs_Buildings2;
	m_pBlocks = &::gs_Blocks;
	m_pDroids = &::gs_Droids;
	m_pRadar = &::gs_Radar;
	m_pMapLayersBackGround = &::gs_MapLayersBackGround;
	m_pMapLayersForeGround = &::gs_MapLayersForeGround;

	// make a list of all the systems, make sure to add them in the corrent render order
	m_All.Add(m_pSkins);
	m_All.Add(m_pCountryFlags);
	m_All.Add(m_pMapimages);
	m_All.Add(m_pEffects); // doesn't render anything, just updates effects
	m_All.Add(m_pTracers);
	m_All.Add(m_pBlood);
	m_All.Add(m_pGuts);
	m_All.Add(m_pBrains);
	m_All.Add(m_pSplatter);
	m_All.Add(m_pSpark);
	m_All.Add(m_pLight);
	m_All.Add(m_pBinds);
	m_All.Add(m_pControls);
	m_All.Add(m_pCamera);
	m_All.Add(m_pSounds);
	m_All.Add(m_pVoting);
	m_All.Add(m_pParticles); // doesn't render anything, just updates all the particles

	m_All.Add(&gs_MapLayersBackGround); // first to render
	m_All.Add(&m_pParticles->m_RenderSmoke1);
	m_All.Add(&m_pParticles->m_RenderMine1);
	m_All.Add(&m_pParticles->m_RenderTriangles);
	m_All.Add(&m_pParticles->m_RenderTrail);
	m_All.Add(&m_pParticles->m_RenderColorTrail);
	m_All.Add(&m_pParticles->m_RenderLazerload); // works
	m_All.Add(m_pBuildings);
	m_All.Add(&m_pTracers->m_RenderTracers);
	m_All.Add(&m_pTracers->m_RenderSpriteTracers);
	m_All.Add(&m_pGuts->m_RenderGuts);
	m_All.Add(&m_pBrains->m_RenderBrains);
	m_All.Add(&m_pParticles->m_RenderCrafting);
	m_All.Add(&gs_Droids);
	m_All.Add(m_pItems);
	m_All.Add(&m_pParticles->m_RenderPlayerSpawn);
	m_All.Add(&m_pParticles->m_RenderMonsterSpawn);
	m_All.Add(&m_pParticles->m_RenderTakeoff);
	m_All.Add(&gs_Players);
	m_All.Add(&m_pPveRoguelite->m_RenderWorld);
	m_All.Add(&gs_Balls);
	m_All.Add(m_pBuildings2);
	m_All.Add(m_pWeapons);
	m_All.Add(&m_pParticles->m_RenderMeat);
	m_All.Add(&m_pParticles->m_RenderLazer);
	m_All.Add(&m_pBlood->m_RenderBlood);
	m_All.Add(&m_pBlood->m_RenderAcid);
	m_All.Add(&m_pSplatter->m_RenderSplatter);
	m_All.Add(m_pBlocks);
	m_All.Add(&gs_MapLayersForeGround);
	m_All.Add(m_pCBelt);
	m_All.Add(&m_pParticles->m_RenderEffect1);
	m_All.Add(&m_pParticles->m_RenderSparks);
	m_All.Add(&m_pParticles->m_RenderDeath);
	m_All.Add(&m_pParticles->m_RenderHitEffects);
	m_All.Add(&m_pParticles->m_RenderExplosions);
	m_All.Add(&m_pParticles->m_RenderGreenExplosion);
	m_All.Add(&m_pParticles->m_RenderElectromine);
	m_All.Add(&m_pParticles->m_RenderElectric);
	m_All.Add(&m_pParticles->m_RenderMine2);
	m_All.Add(&m_pParticles->m_RenderFlames);
	m_All.Add(&m_pParticles->m_RenderFlame1);
	m_All.Add(&m_pParticles->m_RenderSwordHits);
	m_All.Add(&m_pParticles->m_RenderClawHits);
	m_All.Add(&m_pParticles->m_RenderBloodFX);
	m_All.Add(&m_pSpark->m_RenderSpark);
	m_All.Add(&m_pSpark->m_RenderArea1);
	m_All.Add(m_pFluid);
	m_All.Add(&m_pBlood->m_RenderAcidLayer);
	m_All.Add(&gs_NamePlates);
	m_All.Add(&m_pParticles->m_RenderGeneral);
	m_All.Add(&m_pParticles->m_RenderDamageInd);
	m_All.Add(m_pDamageind);
	m_All.Add(&m_pLight->m_RenderLight);
	m_All.Add(m_pRadar);
	m_All.Add(&gs_Hud);
	m_All.Add(m_pInventory);
	m_All.Add(&gs_WeaponPresentation);
	m_All.Add(m_pBuildPlacement);
	m_All.Add(&gs_Spectator);
	m_All.Add(&gs_Picker);
	m_All.Add(&gs_KillMessages);
	m_All.Add(m_pChat);
	m_All.Add(&gs_Broadcast);
	m_All.Add(&gs_DebugHud);
	m_All.Add(&gs_Scoreboard);
	m_All.Add(m_pMotd);
	m_All.Add(&gs_GameVoteDisplay);
	m_All.Add(m_pPveRoguelite);
	m_All.Add(m_pMenus);
	m_All.Add(m_pGameConsole);

	// build the input stack
	m_Input.Add(&m_pMenus->m_Binder); // this will take over all input when we want to bind a key
	m_Input.Add(&m_pBinds->m_SpecialBinds);
	m_Input.Add(m_pGameConsole);
	m_Input.Add(m_pChat); // chat has higher prio due to tha you can quit it by pressing esc
	m_Input.Add(m_pMotd); // for pressing esc to remove it
	m_Input.Add(m_pBuildPlacement);
	m_Input.Add(m_pPveRoguelite);
	m_Input.Add(m_pMenus);
	m_Input.Add(m_pGameVoteDisplay);
	m_Input.Add(&gs_Spectator);
	m_Input.Add(&gs_Picker);
	m_Input.Add(&gs_Inventory);
	m_Input.Add(m_pControls);
	m_Input.Add(m_pBinds);

	// add the some console commands
	Console()->Register("team", "i", CFGFLAG_CLIENT, ConTeam, this, "Switch team");
	Console()->Register("kill", "", CFGFLAG_CLIENT, ConKill, this, "Kill yourself");
	Console()->Register("ready_change", "", CFGFLAG_CLIENT, ConReadyChange, this, "Change ready state");
	Console()->Register("weapon_reload_client",
						"",
						CFGFLAG_CLIENT,
						ConWeaponReloadClient,
						this,
						"Reload data-only weapon Mods while offline");

	// register server dummy commands for tab completion
	Console()->Register("tune", "si", CFGFLAG_SERVER, 0, 0, "Tune variable to value");
	Console()->Register("tune_reset", "", CFGFLAG_SERVER, 0, 0, "Reset tuning");
	Console()->Register("tune_dump", "", CFGFLAG_SERVER, 0, 0, "Dump tuning");
	Console()->Register("change_map", "?r", CFGFLAG_SERVER, 0, 0, "Change map");
	Console()->Register("restart", "?i", CFGFLAG_SERVER, 0, 0, "Restart in x seconds");
	Console()->Register("broadcast", "r", CFGFLAG_SERVER, 0, 0, "Broadcast message");
	Console()->Register("say", "r", CFGFLAG_SERVER, 0, 0, "Say in chat");
	Console()->Register("set_team", "ii?i", CFGFLAG_SERVER, 0, 0, "Set team of player to team");
	Console()->Register("set_team_all", "i", CFGFLAG_SERVER, 0, 0, "Set team of all players to team");
	Console()->Register("add_vote", "sr", CFGFLAG_SERVER, 0, 0, "Add a voting option");
	Console()->Register("remove_vote", "s", CFGFLAG_SERVER, 0, 0, "remove a voting option");
	Console()->Register("force_vote", "ss?r", CFGFLAG_SERVER, 0, 0, "Force a voting option");
	Console()->Register("clear_votes", "", CFGFLAG_SERVER, 0, 0, "Clears the voting options");
	Console()->Register("vote", "r", CFGFLAG_SERVER, 0, 0, "Force a vote to yes/no");
	Console()->Register("swap_teams", "", CFGFLAG_SERVER, 0, 0, "Swap the current teams");
	Console()->Register("shuffle_teams", "", CFGFLAG_SERVER, 0, 0, "Shuffle the current teams");

	for(int i = 0; i < m_All.m_Num; i++)
		m_All.m_paComponents[i]->m_pClient = this;

	m_pCustomStuff = new CCustomStuff(this);

	// let all the other components register their console commands
	for(int i = 0; i < m_All.m_Num; i++)
		m_All.m_paComponents[i]->OnConsoleInit();

	//
	Console()->Chain("player_name", ConchainSpecialInfoupdate, this);
	Console()->Chain("player_clan", ConchainSpecialInfoupdate, this);
	Console()->Chain("player_country", ConchainSpecialInfoupdate, this);
	Console()->Chain("player_color_body", ConchainSpecialInfoupdate, this);
	Console()->Chain("player_color_feet", ConchainSpecialInfoupdate, this);

	m_pSkelebank = new CSkelebank(RenderTools());

	//
	m_SuppressEvents = false;
}

void CGameClient::AddFluidForce(vec2 Pos, vec2 Vel)
{
	m_pFluid->AddForce(Pos, Vel);
}

void CGameClient::OnInit()
{
	m_TextureBuffersCreated = false;
	m_DarkVisionForcedMultiBuffering = false;
	m_DarkVisionPreviousMultiBuffering = false;

	char aWorkshopRoot[1024], aWeaponError[256];
	Storage()->CreateFolder("workshop", IStorage::TYPE_SAVE);
	Storage()->GetCompletePath(IStorage::TYPE_SAVE, "workshop", aWorkshopRoot, sizeof(aWorkshopRoot));
	if(!WeaponPackagesLoadCollection(
		   aWorkshopRoot, g_Config.m_ClModIds, NetVersion(), g_Config.m_ClModHash, aWeaponError, sizeof(aWeaponError)))
	{
		dbg_msg("weapon-mod", "failed to load weapon definitions: %s", aWeaponError);
		g_Config.m_ClModHash[0] = 0;
		g_Config.m_ClModIds[0] = 0;
	}
	dbg_assert(CWeaponCatalog::Validate(), "weapon catalog validation failed");
	dbg_assert(CForge::Validate(), "forge recipe validation failed");
	m_pGraphics = Kernel()->RequestInterface<IGraphics>();

	// propagate pointers
	m_UI.SetGraphics(Graphics(), TextRender());
	m_UI.SetClient(Client());
	m_UI.SetInput(Input());
	m_RenderTools.m_pGraphics = Graphics();
	m_RenderTools.m_pUI = UI();
	m_UI.SetRenderTools(&m_RenderTools);
	CUIRect::Init(Graphics(), &m_RenderTools);
	CUIElementBase::Init(UI());
	CLineInput::Init(Input(), TextRender(), Graphics(), Client());

	int64 Start = time_get();

	// set the language
	g_Localization.Load(g_Config.m_ClLanguagefile, Storage(), Console());
	if(!g_WeaponResources.Load(Graphics(),
							   Sound(),
							   Storage(),
							   Console(),
							   aWorkshopRoot,
							   g_Config.m_ClLanguagefile,
							   aWeaponError,
							   sizeof(aWeaponError)))
	{
		dbg_msg("weapon-mod", "failed to load weapon resources: %s", aWeaponError);
		CWeaponCatalog::ResetCustomDefinitions();
		g_Config.m_ClModHash[0] = 0;
		g_Config.m_ClModIds[0] = 0;
	}

	// TODO: this should be different
	// setup item sizes
	for(int i = 0; i < NUM_NETOBJTYPES; i++)
		Client()->SnapSetStaticsize(i, m_NetObjHandler.GetObjSize(i));

	// load default font
	static CFont *pDefaultFont = 0;
	char aFilename[512];
	IOHANDLE File =
		Storage()->OpenFile("fonts/DejaVuSans.ttf", IOFLAG_READ, IStorage::TYPE_ALL, aFilename, sizeof(aFilename));
	if(File)
	{
		io_close(File);
		pDefaultFont = TextRender()->LoadFont(aFilename);
		TextRender()->SetDefaultFont(pDefaultFont);
	}
	if(!pDefaultFont)
		Console()->Print(
			IConsole::OUTPUT_LEVEL_STANDARD, "gameclient", "failed to load font. filename='fonts/DejaVuSans.ttf'");

	const char *pLanguageFont = "Source Han Sans";
	if(str_find(g_Config.m_ClLanguagefile, "traditional_chinese"))
		pLanguageFont = "Source Han Sans HC";
	else if(str_find(g_Config.m_ClLanguagefile, "chinese"))
		pLanguageFont = "Source Han Sans SC";

	File =
		Storage()->OpenFile("fonts/SourceHanSans.ttc", IOFLAG_READ, IStorage::TYPE_ALL, aFilename, sizeof(aFilename));
	if(File)
	{
		io_close(File);
		if(!TextRender()->LoadCallbackFont(aFilename))
			Console()->Print(IConsole::OUTPUT_LEVEL_STANDARD,
							 "gameclient",
							 "failed to load callback font. filename='fonts/SourceHanSans.ttc'");
		TextRender()->SetCallbackFont(pLanguageFont);
	}

	// init all components
	Console()->Print(IConsole::OUTPUT_LEVEL_STANDARD, "gameclient", "init all components");
	for(int i = m_All.m_Num - 1; i >= 0; --i)
		m_All.m_paComponents[i]->OnInit();

	// setup load amount// load textures
	Console()->Print(IConsole::OUTPUT_LEVEL_STANDARD, "gameclient", "load textures");
	for(int i = 0; i < g_pData->m_NumImages; i++)
	{
		g_pData->m_aImages[i].m_Id =
			Graphics()->LoadTexture(g_pData->m_aImages[i].m_pFilename, IStorage::TYPE_ALL, CImageInfo::FORMAT_AUTO, 0);
		g_GameClient.m_pMenus->RenderLoading();
	}

	Console()->Print(IConsole::OUTPUT_LEVEL_STANDARD, "gameclient", "reset components");
	for(int i = 0; i < m_All.m_Num; i++)
		m_All.m_paComponents[i]->OnReset();

	int64 End = time_get();
	char aBuf[256];
	str_format(aBuf, sizeof(aBuf), "initialisation finished after %.2fms", ((End - Start) * 1000) / (float)time_freq());
	Console()->Print(IConsole::OUTPUT_LEVEL_DEBUG, "gameclient", aBuf);

	m_ServerMode = SERVERMODE_PURE;

	Skelebank()->Init(Storage());
	RenderTools()->m_pSkelebank = Skelebank();

	Graphics()->LoadShaders();

	if(g_Config.m_GfxMultiBuffering)
	{
		Graphics()->CreateTextureBuffer(Graphics()->ScreenWidth(), Graphics()->ScreenHeight());
		m_TextureBuffersCreated = true;
		Graphics()->ClearBufferTexture(LightingBrightness());
	}

	Client()->LoadReady();
}

void CGameClient::DispatchInput()
{
	if(m_pMenus->IsActive())
		Input()->SetGamepadActionSet(PLATFORM_INPUT_MENU);
	else if(m_pBuildPlacement->WheelActive())
		Input()->SetGamepadActionSet(PLATFORM_INPUT_RADIAL_MENU);
	else if(m_pBuildPlacement->PlacementActive())
		Input()->SetGamepadActionSet(PLATFORM_INPUT_BUILD);
	else if(m_pInventory->IsVisible())
		Input()->SetGamepadActionSet(PLATFORM_INPUT_INVENTORY);
	else if(m_Snap.m_LocalClientID >= 0 && m_Snap.m_paPlayerInfos[m_Snap.m_LocalClientID] &&
			m_Snap.m_paPlayerInfos[m_Snap.m_LocalClientID]->m_Team == TEAM_SPECTATORS)
		Input()->SetGamepadActionSet(PLATFORM_INPUT_SPECTATOR);
	else if(Client()->State() == IClient::STATE_ONLINE)
		Input()->SetGamepadActionSet(PLATFORM_INPUT_GAME);

	// handle mouse movement
	float x = 0.0f, y = 0.0f;
	if(Input()->MouseMoved() || Input()->GamepadMoved())
	{
		Input()->GetMousePosition(&x, &y);
		for(int h = 0; h < m_Input.m_Num; h++)
		{
			if(m_Input.m_paComponents[h]->OnMouseMove(x, y))
				break;
		}
	}

	// handle key presses
	for(int i = 0; i < Input()->NumEvents(); i++)
	{
		IInput::CEvent e = Input()->GetEvent(i);
		const bool DebugWheel = g_Config.m_ClDebugWeaponWheel &&
			(e.m_Key == KEY_MOUSE_WHEEL_UP || e.m_Key == KEY_MOUSE_WHEEL_DOWN);
		if(DebugWheel)
		{
			char aBuf[320];
			str_format(aBuf,
					   sizeof(aBuf),
					   "dispatch begin event=%d/%d key=%s flags=%d slot=%d bind='%s' menu=%d captured=%d inventory=%d build_wheel=%d build_place=%d",
					   i + 1,
					   Input()->NumEvents(),
					   Input()->KeyName(e.m_Key),
					   e.m_Flags,
					   CustomStuff()->m_WeaponSlot,
					   m_pBinds->Get(e.m_Key),
					   m_pMenus->IsActive() ? 1 : 0,
					   GameplayInputFullyCaptured() ? 1 : 0,
					   m_pInventory->IsVisible() ? 1 : 0,
					   m_pBuildPlacement->WheelActive() ? 1 : 0,
					   m_pBuildPlacement->PlacementActive() ? 1 : 0);
			Console()->Print(IConsole::OUTPUT_LEVEL_STANDARD, "weapon-wheel", aBuf);
		}

		int Consumer = -1;
		for(int h = 0; h < m_Input.m_Num; h++)
		{
			if(m_Input.m_paComponents[h]->OnInput(e))
			{
				Consumer = h;
				// dbg_msg("", "%d char=%d key=%d flags=%d", h, e.ch, e.key, e.flags);
				break;
			}
		}
		if(DebugWheel)
		{
			char aBuf[192];
			str_format(aBuf,
					   sizeof(aBuf),
					   "dispatch end key=%s flags=%d slot=%d consumer=%d/%d",
					   Input()->KeyName(e.m_Key),
					   e.m_Flags,
					   CustomStuff()->m_WeaponSlot,
					   Consumer,
					   m_Input.m_Num);
			Console()->Print(IConsole::OUTPUT_LEVEL_STANDARD, "weapon-wheel", aBuf);
		}
	}

	// clear all events for this frame
	Input()->ClearEvents();
}

int CGameClient::OnSnapInput(int *pData)
{
	return m_pControls->SnapInput(pData);
}

void CGameClient::OnConnected()
{
	m_Layers.Init(Kernel());
	m_Collision.Init(Layers());

	RenderTools()->RenderTilemapGenerateSkip(Layers());

	for(int i = 0; i < m_All.m_Num; i++)
	{
		m_All.m_paComponents[i]->OnMapLoad();
		m_All.m_paComponents[i]->OnReset();
	}

	CServerInfo CurrentServerInfo;
	Client()->GetServerInfo(&CurrentServerInfo);

	m_pFluid->Generate();
	m_pCBelt->Generate();

	m_ServerMode = SERVERMODE_PURE;
	m_LastSendInfo = 0;

	// send the inital info
	SendInfo(true);
}

void CGameClient::OnReset()
{
	RestoreDarkVisionRenderBuffers();

	// clear out the invalid pointers
	m_PredictedTick = -1;
	m_LastNewPredictedTick = -1;
	m_NewPredictedTick = false;
	m_PredictedChar.Init(0, 0);
	m_PredictedChar.Reset();
	m_PredictedPrevChar.Init(0, 0);
	m_PredictedPrevChar.Reset();
	m_PredictedBall.Init(0, 0);
	m_PredictedBall.Reset();
	m_PredictedPrevBall.Init(0, 0);
	m_PredictedPrevBall.Reset();
	m_NumPredictedScriptEntities = 0;
	mem_zero(m_aPredictedScriptEntities, sizeof(m_aPredictedScriptEntities));
	m_ChallengeScript.Deactivate();
	m_ChallengeScriptLoaded = false;
	m_aChallengeContentHash[0] = 0;
	m_ChallengeVariantMask = 0;
	m_ChallengeSeed = 0;
	m_ChallengeInfoReceived = false;
	mem_zero(m_aVisionStatus, sizeof(m_aVisionStatus));
	m_LocalVisionOwner = -1;
	m_LocalFlashStartTick = 0;
	m_LocalFlashEndTick = 0;
	m_LocalBlindEndTick = 0;
	m_LocalFlashAlpha = 0;
	m_LocalLightingTarget = 255;
	m_LocalLightingBrightness = 1.0f;
	m_PveEnvironmentBiome = 0;
	m_PveEnvironmentPhase = 0;
	m_PveEnvironmentBossPhase = 0;
	m_PveEnvironmentLevel = 0;
	m_PveEnvironmentPhaseEndTick = 0;
	mem_zero(&g_GameClient.m_Snap, sizeof(g_GameClient.m_Snap));
	for(int i = 0; i < MAX_CLIENTS; ++i)
		m_aVisionStatus[i].m_LightingBrightness = 255;

	for(int i = 0; i < MAX_CLIENTS; i++)
		m_aClients[i].Reset();
	for(int i = 0; i < MAX_NPCS; i++)
		m_aNpcClients[i].Reset();

	for(int i = 0; i < m_All.m_Num; i++)
		m_All.m_paComponents[i]->OnReset();

	m_DemoSpecID = SPEC_FREEVIEW;
	m_FlagDropTick[TEAM_RED] = 0;
	m_FlagDropTick[TEAM_BLUE] = 0;
	m_Tuning = CTuningParams();

	CustomStuff()->Reset();
}

void CGameClient::UpdatePositions()
{
	// local character position
	const bool DroidPawn =
		m_Snap.m_pLocalCharacter && (m_Snap.m_pLocalCharacter->m_PlayerFlags & PLAYERFLAG_DROID);
	if(!DroidPawn && g_Config.m_ClPredict && Client()->State() != IClient::STATE_DEMOPLAYBACK &&
	   m_PredictedChar.IsReady() && m_PredictedPrevChar.IsReady())
	{
		if(!m_Snap.m_pLocalCharacter ||
		   (m_Snap.m_pGameInfoObj && m_Snap.m_pGameInfoObj->m_GameStateFlags & GAMESTATEFLAG_GAMEOVER))
		{
			// don't use predicted
		}
		else
			m_LocalCharacterPos = mix(m_PredictedPrevChar.m_Pos, m_PredictedChar.m_Pos, Client()->PredIntraGameTick());
	}
	else if(m_Snap.m_pLocalCharacter && m_Snap.m_pLocalPrevCharacter)
	{
		m_LocalCharacterPos = mix(vec2(m_Snap.m_pLocalPrevCharacter->m_X, m_Snap.m_pLocalPrevCharacter->m_Y),
								  vec2(m_Snap.m_pLocalCharacter->m_X, m_Snap.m_pLocalCharacter->m_Y),
								  Client()->IntraGameTick());
	}

	// spectator position
	if(m_Snap.m_SpecInfo.m_Active)
	{
		if(Client()->State() == IClient::STATE_DEMOPLAYBACK &&
		   DemoPlayer()->GetDemoType() == IDemoPlayer::DEMOTYPE_SERVER &&
		   m_Snap.m_SpecInfo.m_SpectatorID != SPEC_FREEVIEW)
		{
			m_Snap.m_SpecInfo.m_Position = mix(vec2(m_Snap.m_aCharacters[m_Snap.m_SpecInfo.m_SpectatorID].m_Prev.m_X,
													m_Snap.m_aCharacters[m_Snap.m_SpecInfo.m_SpectatorID].m_Prev.m_Y),
											   vec2(m_Snap.m_aCharacters[m_Snap.m_SpecInfo.m_SpectatorID].m_Cur.m_X,
													m_Snap.m_aCharacters[m_Snap.m_SpecInfo.m_SpectatorID].m_Cur.m_Y),
											   Client()->IntraGameTick());
			m_Snap.m_SpecInfo.m_UsePosition = true;
		}
		else if(m_Snap.m_pSpectatorInfo &&
				(Client()->State() == IClient::STATE_DEMOPLAYBACK || m_Snap.m_SpecInfo.m_SpectatorID != SPEC_FREEVIEW))
		{
			if(m_Snap.m_pPrevSpectatorInfo)
				m_Snap.m_SpecInfo.m_Position =
					mix(vec2(m_Snap.m_pPrevSpectatorInfo->m_X, m_Snap.m_pPrevSpectatorInfo->m_Y),
						vec2(m_Snap.m_pSpectatorInfo->m_X, m_Snap.m_pSpectatorInfo->m_Y),
						Client()->IntraGameTick());
			else
				m_Snap.m_SpecInfo.m_Position = vec2(m_Snap.m_pSpectatorInfo->m_X, m_Snap.m_pSpectatorInfo->m_Y);
			m_Snap.m_SpecInfo.m_UsePosition = true;
		}
	}

	bool Paused = false;
	if(m_Snap.m_pGameInfoObj && m_Snap.m_pGameInfoObj->m_GameStateFlags & GAMESTATEFLAG_PAUSED)
		Paused = true;

	CustomStuff()->Update(Paused);

	if(Collision())
		Collision()->m_GlobalAcid = SurvivalAcid();

	// global acid level timer
	if(m_Snap.m_pGameInfoObj)
	{
		if(m_Snap.m_pGameInfoObj->m_TimeLimit && !m_Snap.m_pGameInfoObj->m_WarmupTimer)
		{
			if(m_Snap.m_pGameInfoObj->m_TimeLimit != 0)
				Collision()->m_Time = m_Snap.m_pGameInfoObj->m_TimeLimit * 60 * Client()->GameTickSpeed() -
									  ((Client()->GameTick() - m_Snap.m_pGameInfoObj->m_RoundStartTick));
			else
				Collision()->m_GlobalAcid = false;
		}
		else
			Collision()->m_GlobalAcid = false;
	}
	else
		Collision()->m_GlobalAcid = false;
}

static void Evolve(CNetObj_Character *pCharacter, int Tick)
{
	CWorldCore TempWorld;
	CCharacterCore TempCore;
	TempCore.Init(&TempWorld, g_GameClient.Collision());
	TempCore.Read(pCharacter);

	while(pCharacter->m_Tick < Tick)
	{
		pCharacter->m_Tick++;
		TempCore.Tick(false);
		TempCore.Move();
		TempCore.Quantize();
	}

	TempCore.Write(pCharacter);
}

static void EvolveBall(CNetObj_Ball *pBall, int Tick)
{
	CWorldCore TempWorld;
	CBallCore TempCore;
	TempCore.Init(&TempWorld, g_GameClient.Collision());
	TempCore.Read(pBall);

	while(pBall->m_Tick < Tick)
	{
		pBall->m_Tick++;
		TempCore.Tick();
		TempCore.Move();
		TempCore.Quantize();
	}

	TempCore.Write(pBall);
}

void CGameClient::OnRender()
{
	/*Graphics()->Clear(1,0,0);

	menus->render_background();
	return;*/
	/*
	Graphics()->Clear(1,0,0);
	Graphics()->MapScreen(0,0,100,100);

	Graphics()->QuadsBegin();
		Graphics()->SetColor(1,1,1,1);
		Graphics()->QuadsDraw(50, 50, 30, 30);
	Graphics()->QuadsEnd();

	return;*/

	// update the local character and spectate position
	UpdatePositions();
	UpdateVisionLighting();
	if(!DarkVisionEnabled())
		RestoreDarkVisionRenderBuffers();

	// dispatch all input to systems
	DispatchInput();

	EnsureDarkVisionRenderBuffers();
	if(g_Config.m_GfxMultiBuffering && !m_TextureBuffersCreated)
	{
		Graphics()->CreateTextureBuffer(Graphics()->ScreenWidth(), Graphics()->ScreenHeight());
		m_TextureBuffersCreated = true;
		Graphics()->ClearBufferTexture(LightingBrightness());
	}
	Graphics()->ClearBufferTexture(LightingBrightness());
	// Graphics()->ShaderBegin(SHADER_TEST);

	// render all systems
	const bool ResearchPageActive = m_pMenus->IsResearchPageActive();
	for(int i = 0; i < m_All.m_Num; i++)
	{
		CComponent *pComponent = m_All.m_paComponents[i];
		if(ResearchPageActive &&
		   (pComponent == m_pRadar || pComponent == m_pInventory || pComponent == &gs_Hud ||
			pComponent == &gs_WeaponPresentation || pComponent == m_pBuildPlacement ||
			pComponent == &gs_Spectator || pComponent == &gs_Picker || pComponent == &gs_KillMessages ||
			pComponent == m_pChat || pComponent == &gs_Broadcast || pComponent == &gs_DebugHud ||
			pComponent == &gs_Scoreboard || pComponent == m_pMotd || pComponent == &gs_GameVoteDisplay))
			continue;
		pComponent->OnRender();
	}

	// This is intentionally after the world/light pass. The server-authoritative
	// flash must cover both the map and local HUD-independent world rendering,
	// and it must work even when cl_lighting is disabled.
	RenderVisionOverlay();

	// Graphics()->ShaderEnd();

	// render fullscreen layer
	// RenderTools()->RenderFullScreenLayer();

	// clear new tick flags
	m_NewTick = false;
	m_NewPredictedTick = false;

	// check if client info has to be resent
	if(m_LastSendInfo && Client()->State() == IClient::STATE_ONLINE && m_Snap.m_LocalClientID >= 0 &&
	   !m_pMenus->IsActive() && m_LastSendInfo + time_freq() * 3 < time_get())
	{
		// resend if client info differs
		if(str_comp(g_Config.m_PlayerName, m_aClients[m_Snap.m_LocalClientID].m_aName) ||
		   str_comp(g_Config.m_PlayerClan, m_aClients[m_Snap.m_LocalClientID].m_aClan) ||
		   g_Config.m_PlayerCountry != m_aClients[m_Snap.m_LocalClientID].m_Country ||
		   str_comp(g_Config.m_PlayerTopper, m_aClients[m_Snap.m_LocalClientID].m_aTopperName) ||
		   str_comp(g_Config.m_PlayerEye, m_aClients[m_Snap.m_LocalClientID].m_aEyeName) ||
		   str_comp(g_Config.m_PlayerHead, m_aClients[m_Snap.m_LocalClientID].m_aHeadName) ||
		   str_comp(g_Config.m_PlayerBody, m_aClients[m_Snap.m_LocalClientID].m_aBodyName) ||
		   str_comp(g_Config.m_PlayerHand, m_aClients[m_Snap.m_LocalClientID].m_aHandName) ||
		   str_comp(g_Config.m_PlayerFoot, m_aClients[m_Snap.m_LocalClientID].m_aFootName) ||
		   (m_Snap.m_pGameInfoObj && !(m_Snap.m_pGameInfoObj->m_GameFlags & GAMEFLAG_TEAMS) && // no teamgame?
			( // g_Config.m_PlayerBody != m_aClients[m_Snap.m_LocalClientID].m_Body ||
				g_Config.m_PlayerBloodColor != m_aClients[m_Snap.m_LocalClientID].m_BloodColor ||
				g_Config.m_PlayerColorBody != m_aClients[m_Snap.m_LocalClientID].m_ColorBody ||
				g_Config.m_PlayerColorFeet != m_aClients[m_Snap.m_LocalClientID].m_ColorFeet ||
				g_Config.m_PlayerColorSkin != m_aClients[m_Snap.m_LocalClientID].m_ColorSkin ||
				g_Config.m_PlayerColorTopper != m_aClients[m_Snap.m_LocalClientID].m_ColorTopper)))
		{
			SendInfo(false);
		}
		m_LastSendInfo = 0;
	}

	CLineInput::RenderCandidates();
}

void CGameClient::OnRelease()
{
	// release all systems
	for(int i = 0; i < m_All.m_Num; i++)
		m_All.m_paComponents[i]->OnRelease();
}

void CGameClient::OnMessage(int MsgId, CUnpacker *pUnpacker)
{
	// special messages
	if(MsgId == NETMSGTYPE_SV_EXTRAPROJECTILE)
	{
		int Num = pUnpacker->GetInt();

		for(int k = 0; k < Num; k++)
		{
			CNetObj_Projectile Proj;
			for(unsigned i = 0; i < sizeof(CNetObj_Projectile) / sizeof(int); i++)
				((int *)&Proj)[i] = pUnpacker->GetInt();

			if(pUnpacker->Error())
				return;

			g_GameClient.m_pItems->AddExtraProjectile(&Proj);
		}

		return;
	}
	else if(MsgId == NETMSGTYPE_SV_TUNEPARAMS)
	{
		// unpack the new tuning
		CTuningParams NewTuning;
		int *pParams = (int *)&NewTuning;
		for(unsigned i = 0; i < sizeof(CTuningParams) / sizeof(int); i++)
			pParams[i] = pUnpacker->GetInt();

		// check for unpacking errors
		if(pUnpacker->Error())
			return;

		m_ServerMode = SERVERMODE_PURE;

		// apply new tuning
		m_Tuning = NewTuning;
		return;
	}

	void *pRawMsg = m_NetObjHandler.SecureUnpackMsg(MsgId, pUnpacker);
	if(!pRawMsg)
	{
		char aBuf[256];
		str_format(aBuf,
				   sizeof(aBuf),
				   "dropped weird message '%s' (%d), failed on '%s'",
				   m_NetObjHandler.GetMsgName(MsgId),
				   MsgId,
				   m_NetObjHandler.FailedMsgOn());
		Console()->Print(IConsole::OUTPUT_LEVEL_ADDINFO, "client", aBuf);
		return;
	}

	// TODO: this should be done smarter
	for(int i = 0; i < m_All.m_Num; i++)
		m_All.m_paComponents[i]->OnMessage(MsgId, pRawMsg);
	if(MsgId == NETMSGTYPE_SV_KILLMSG)
		gs_Spectator.OnKillEvent(static_cast<const CNetMsg_Sv_KillMsg *>(pRawMsg));
	else if(MsgId == NETMSGTYPE_SV_CHALLENGEINFO)
	{
		const CNetMsg_Sv_ChallengeInfo *pMsg = static_cast<const CNetMsg_Sv_ChallengeInfo *>(pRawMsg);
		LoadChallengeScript(*pMsg);
	}
	else if(MsgId == NETMSGTYPE_SV_CHALLENGEEVENT && m_ChallengeScriptLoaded)
	{
		const CNetMsg_Sv_ChallengeEvent *pMsg = static_cast<const CNetMsg_Sv_ChallengeEvent *>(pRawMsg);
		char aError[128];
		if(!m_ChallengeScript.Dispatch(static_cast<EChallengeScriptEvent>(pMsg->m_Event),
			pMsg->m_ClientID,
			pMsg->m_Value,
			aError,
			sizeof(aError)))
		{
			Console()->Print(IConsole::OUTPUT_LEVEL_DEBUG, "challenge", aError);
			m_ChallengeScriptLoaded = false;
		}
	}

	if(MsgId == NETMSGTYPE_SV_READYTOENTER)
	{
		const CNetMsg_Sv_ReadyToEnter *pMsg = static_cast<const CNetMsg_Sv_ReadyToEnter *>(pRawMsg);
		if(str_comp_nocase(pMsg->m_pWeaponContentHash, CWeaponCatalog::OfficialContentHash()) != 0)
		{
			dbg_msg("weapon-debug", "%s %s", pMsg->m_pWeaponContentHash, CWeaponCatalog::OfficialContentHash());
			Console()->Print(IConsole::OUTPUT_LEVEL_STANDARD, "weapon", "official weapon content hash mismatch");
			Client()->Disconnect();
			return;
		}
		Client()->EnterGame();
	}
	else if(MsgId == NETMSGTYPE_SV_EMOTICON)
	{
		CNetMsg_Sv_Emoticon *pMsg = (CNetMsg_Sv_Emoticon *)pRawMsg;
		CClientData *pData = ClientData(pMsg->m_ClientID);
		if(pData)
		{
			pData->m_Emoticon = pMsg->m_Emoticon;
			pData->m_EmoticonStart = Client()->GameTick();
		}
	}
	else if(MsgId == NETMSGTYPE_SV_INVENTORY)
	{
		CNetMsg_Sv_Inventory *pMsg = (CNetMsg_Sv_Inventory *)pRawMsg;

		// apply
		auto ReadWeapon = [](int DefinitionId, int Level)
		{
			CWeaponSpec Spec;
			CWeaponCatalog::TryFromProtocol(DefinitionId, Level, &Spec);
			return Spec;
		};
		CustomStuff()->m_aItem[0] = ReadWeapon(pMsg->m_Item1DefinitionId, pMsg->m_Item1Level);
		CustomStuff()->m_aItem[1] = ReadWeapon(pMsg->m_Item2DefinitionId, pMsg->m_Item2Level);
		CustomStuff()->m_aItem[2] = ReadWeapon(pMsg->m_Item3DefinitionId, pMsg->m_Item3Level);
		CustomStuff()->m_aItem[3] = ReadWeapon(pMsg->m_Item4DefinitionId, pMsg->m_Item4Level);
		CustomStuff()->m_aItem[4] = ReadWeapon(pMsg->m_Item5DefinitionId, pMsg->m_Item5Level);
		CustomStuff()->m_aItem[5] = ReadWeapon(pMsg->m_Item6DefinitionId, pMsg->m_Item6Level);
		CustomStuff()->m_aItem[6] = ReadWeapon(pMsg->m_Item7DefinitionId, pMsg->m_Item7Level);
		CustomStuff()->m_aItem[7] = ReadWeapon(pMsg->m_Item8DefinitionId, pMsg->m_Item8Level);
		CustomStuff()->m_aItem[8] = ReadWeapon(pMsg->m_Item9DefinitionId, pMsg->m_Item9Level);
		CustomStuff()->m_aItem[9] = ReadWeapon(pMsg->m_Item10DefinitionId, pMsg->m_Item10Level);
		CustomStuff()->m_aItem[10] = ReadWeapon(pMsg->m_Item11DefinitionId, pMsg->m_Item11Level);
		CustomStuff()->m_aItem[11] = ReadWeapon(pMsg->m_Item12DefinitionId, pMsg->m_Item12Level);
		CustomStuff()->m_aItemAmmo[0] = pMsg->m_Item1Ammo;
		CustomStuff()->m_aItemAmmo[1] = pMsg->m_Item2Ammo;
		CustomStuff()->m_aItemAmmo[2] = pMsg->m_Item3Ammo;
		CustomStuff()->m_aItemAmmo[3] = pMsg->m_Item4Ammo;
		CustomStuff()->m_aItemAmmo[4] = pMsg->m_Item5Ammo;
		CustomStuff()->m_aItemAmmo[5] = pMsg->m_Item6Ammo;
		CustomStuff()->m_aItemAmmo[6] = pMsg->m_Item7Ammo;
		CustomStuff()->m_aItemAmmo[7] = pMsg->m_Item8Ammo;
		CustomStuff()->m_aItemAmmo[8] = pMsg->m_Item9Ammo;
		CustomStuff()->m_aItemAmmo[9] = pMsg->m_Item10Ammo;
		CustomStuff()->m_aItemAmmo[10] = pMsg->m_Item11Ammo;
		CustomStuff()->m_aItemAmmo[11] = pMsg->m_Item12Ammo;
		CustomStuff()->m_Gold = pMsg->m_Gold;
	}
	else if(MsgId == NETMSGTYPE_SV_SOUNDGLOBAL)
	{
		if(m_SuppressEvents)
			return;

		// don't enqueue pseudo-global sounds from demos (created by PlayAndRecord)
		CNetMsg_Sv_SoundGlobal *pMsg = (CNetMsg_Sv_SoundGlobal *)pRawMsg;
		if(pMsg->m_SoundID == SOUND_CTF_DROP || pMsg->m_SoundID == SOUND_CTF_RETURN ||
		   pMsg->m_SoundID == SOUND_CTF_CAPTURE || pMsg->m_SoundID == SOUND_CTF_GRAB_EN ||
		   pMsg->m_SoundID == SOUND_CTF_GRAB_PL)
			g_GameClient.m_pSounds->Enqueue(CSounds::CHN_GLOBAL, pMsg->m_SoundID);
		else
			g_GameClient.m_pSounds->Play(CSounds::CHN_GLOBAL, pMsg->m_SoundID, 1.0f);
	}
}

void CGameClient::OnPlatformPlayerIdentity(int ClientID, bool Present, unsigned long long UserID)
{
	if(ClientID < 0 || ClientID >= MAX_CLIENTS)
		return;
	CClientData &Data = m_aClients[ClientID];
	if(Present && Data.m_PlatformIdentityVerified && Data.m_PlatformUserID == UserID &&
	   Data.m_PlatformPlayedWithReported)
		return;
	Data.m_PlatformUserID = Present ? UserID : 0;
	Data.m_PlatformIdentityVerified = Present && UserID != 0;
	Data.m_PlatformPlayedWithReported = false;
	IPlatformServices *pPlatform = Kernel()->RequestInterface<IPlatformServices>();
	if(Data.m_PlatformIdentityVerified && pPlatform && pPlatform->Available() && UserID != pPlatform->LocalUserID())
	{
		pPlatform->SetPlayedWith(UserID);
		Data.m_PlatformPlayedWithReported = true;
	}
}

void CGameClient::OnStateChange(int NewState, int OldState)
{
	// reset everything when not already connected (to keep gathered stuff)
	if(NewState < IClient::STATE_ONLINE)
		OnReset();

	// then change the state
	for(int i = 0; i < m_All.m_Num; i++)
		m_All.m_paComponents[i]->OnStateChange(NewState, OldState);
}

void CGameClient::OnShutdown()
{
	RestoreDarkVisionRenderBuffers();
	if(m_pMenus)
		m_pMenus->ShutdownLocalServer();
}
void CGameClient::OnEnterGame()
{
	CustomStuff()->Reset();
}

void CGameClient::OnGameOver()
{
	if(m_pPveRoguelite)
		m_pPveRoguelite->OnGameOver();
	if(Client()->State() != IClient::STATE_DEMOPLAYBACK && g_Config.m_ClEditor == 0)
		Client()->AutoScreenshot_Start();
}

void CGameClient::OnStartGame()
{
	CustomStuff()->Reset();
	if(Client()->State() != IClient::STATE_DEMOPLAYBACK)
		Client()->DemoRecorder_HandleAutoStart();
}

void CGameClient::OnRconLine(const char *pLine)
{
	m_pGameConsole->PrintLine(CGameConsole::CONSOLETYPE_REMOTE, pLine);
}

void CGameClient::AddPlayerSplatter(vec2 Pos, vec4 Color)
{
	for(int c = 0; c < MAX_CHARACTERS; c++)
	{
		if(CustomStuff()->m_aPlayerInfo[c].m_InUse)
		{
			if(abs(CustomStuff()->m_aPlayerInfo[c].Pos().x - Pos.x) < 250 &&
			   abs(CustomStuff()->m_aPlayerInfo[c].Pos().y - Pos.y) < 250)
			{
				vec2 At;
				if(!Collision()->IntersectLine(CustomStuff()->m_aPlayerInfo[c].Pos(), Pos, 0x0, 0x0))
					CustomStuff()->m_aPlayerInfo[c].AddSplatter(Color);
			}
		}
	}
}

void CGameClient::ProcessEvents()
{
	if(m_SuppressEvents)
		return;

	int SnapType = IClient::SNAP_CURRENT;
	int Num = Client()->SnapNumItems(SnapType);
	for(int Index = 0; Index < Num; Index++)
	{
		IClient::CSnapItem Item;
		const void *pData = Client()->SnapGetItem(SnapType, Index, &Item);

		if(Item.m_Type == NETEVENTTYPE_BUILDINGHIT)
		{
			CNetEvent_BuildingHit *ev = (CNetEvent_BuildingHit *)pData;
			for(int i = 0; i < 19; i++)
				g_GameClient.m_pEffects->Spark(vec2(ev->m_X, ev->m_Y));

			m_pSounds->PlayAt(CSounds::CHN_WORLD, SOUND_METAL_HIT, 1.0f, vec2(ev->m_X, ev->m_Y));
		}
		else if(Item.m_Type == NETEVENTTYPE_VISIONBURST)
		{
			const CNetEvent_VisionBurst *pEvent = (const CNetEvent_VisionBurst *)pData;
			const vec2 Pos((float)pEvent->m_X, (float)pEvent->m_Y);
			const float Radius = clamp((float)pEvent->m_Radius, 64.0f, 1024.0f);
			if(pEvent->m_Kind == 0)
			{
				m_pEffects->SimpleLight(Pos,
					vec4(1.0f, 1.0f, 1.0f, 1.0f),
					vec2(Radius * 2.0f, Radius * 1.5f),
					true,
					true);
			}
			else
			{
				m_pEffects->SimpleLight(Pos,
					vec4(0.12f, 0.12f, 0.14f, 0.45f),
					vec2(Radius * 1.35f, Radius),
					true,
					true);
			}
		}
		else if(Item.m_Type == NETEVENTTYPE_FLAMEHIT)
		{
			CNetEvent_BuildingHit *ev = (CNetEvent_BuildingHit *)pData;
			for(int i = 0; i < 2; i++)
				g_GameClient.m_pEffects->Flame(
					vec2(ev->m_X, ev->m_Y), vec2(frandom() - frandom(), frandom() - frandom()), 0.7f);
		}
		else if(Item.m_Type == NETEVENTTYPE_HITCONFIRM)
		{
			CNetEvent_HitConfirm *pEvent = (CNetEvent_HitConfirm *)pData;
			CAttackSource Source;
			if(CWeaponCatalog::TryAttackSourceFromProtocol(pEvent->m_SourceKind,
														   pEvent->m_SourceType,
														   pEvent->m_WeaponDefinitionId,
															   pEvent->m_WeaponLevel,
															   &Source))
			{
				const vec2 HitPos(pEvent->m_X, pEvent->m_Y);
				m_pHud->OnHitConfirm(HitPos, pEvent->m_Damage, pEvent->m_TargetType, pEvent->m_Killed != 0);

				// HitConfirm is emitted only for actual positive damage, so melee
				// light is intentionally created here instead of on the swing
				// animation. Chainsaw contacts use a larger flash than ordinary
				// melee hits while the running glow is supplied by CPlayers.
				if(Source.m_Kind == EAttackSourceKind::PlayerWeapon)
				{
					CWeaponDefinition Definition{};
					CWeaponCombatProfile Combat{};
					if(CWeaponCatalog::TryGetDefinition(Source.m_Weapon.m_DefinitionId, &Definition) &&
						CWeaponCatalog::TryResolveAttack(Source, &Combat))
					{
						const bool IsChainsaw = WeaponHasBehavior(Definition, WEAPON_BEHAVIOR_CHAINSAW);
						const bool IsMelee = Combat.m_FiringType == WFT_MELEE ||
							WeaponHasBehavior(Definition, WEAPON_BEHAVIOR_MELEE) ||
							WeaponHasBehavior(Definition, WEAPON_BEHAVIOR_CLAW) || IsChainsaw;
						if(IsMelee)
						{
							const float LightWidth = IsChainsaw ? 360.0f : 240.0f;
							const vec4 LightColor = IsChainsaw ? vec4(1.0f, 0.55f, 0.12f, 0.72f) :
								vec4(0.72f, 1.0f, 0.42f, 0.65f);
							m_pEffects->SimpleLight(
								HitPos, LightColor, vec2(LightWidth, LightWidth * 0.78f));
						}
					}
				}
			}
		}
		else if(Item.m_Type == NETEVENTTYPE_DAMAGEIND)
		{
			CNetEvent_DamageInd *ev = (CNetEvent_DamageInd *)pData;

			// 0 - 200
			int BloodAmount = ev->m_Damage * g_Config.m_GoreBlood / 30.0f;

			if(ev->m_Damage > 0 && BloodAmount <= 0)
				BloodAmount = 1;

			if(BloodAmount > 0)
			{
				for(int i = 0; i < BloodAmount; i++)
					g_GameClient.m_pEffects->Blood(vec2(ev->m_X, ev->m_Y),
												   RandomDir() * 0.3f - GetDirection(ev->m_Angle) * 2.0f,
												   CustomStuff()->BloodColor(ev->m_ClientID));
			}

			g_GameClient.m_pEffects->DamageInd(vec2(ev->m_X, ev->m_Y),
											   RandomDir() * 0.3f - GetDirection(ev->m_Angle) * 2.0f,
											   abs(ev->m_Damage),
											   GetPlayerColor(ev->m_ClientID));

			if(BloodAmount > 0)
				AddPlayerSplatter(vec2(ev->m_X, ev->m_Y), CustomStuff()->BloodColor(ev->m_ClientID));
		}
		else if(Item.m_Type == NETEVENTTYPE_EXPLOSION)
		{
			CNetEvent_Explosion *ev = (CNetEvent_Explosion *)pData;
			CAttackSource Source;
			if(!CWeaponCatalog::TryAttackSourceFromProtocol(
				   ev->m_SourceKind, ev->m_SourceType, ev->m_WeaponDefinitionId, ev->m_WeaponLevel, &Source))
				continue;
			CWeaponCombatProfile Combat;
			CWeaponVisualProfile Visual;
			if(!CWeaponCatalog::TryResolveAttack(Source, &Combat, &Visual))
				continue;
			g_GameClient.m_pEffects->Explosion(vec2(ev->m_X, ev->m_Y), Source);

			const float d = distance(CustomStuff()->m_LocalPos, vec2(ev->m_X, ev->m_Y));
			const float s = Combat.m_ExplosionSize;

			if(d < s && s > 0.0f)
			{
				const float Falloff = 1.0f - d / s;
				if(Visual.m_ScreenshakeAmount > 0.0f)
					CustomStuff()->SetScreenshake(Visual.m_ScreenshakeAmount * Falloff,
												  g_Config.m_ClHitFeedback / 100.0f);
			}
		}
		else if(Item.m_Type == NETEVENTTYPE_REPAIR)
		{
			CNetEvent_Repair *ev = (CNetEvent_Repair *)pData;
			g_GameClient.m_pEffects->Repair(vec2(ev->m_X, ev->m_Y));
		}
		else if(Item.m_Type == NETEVENTTYPE_AMMOFILL)
		{
			CNetEvent_AmmoFill *ev = (CNetEvent_AmmoFill *)pData;
			g_GameClient.m_pEffects->AmmoFill(vec2(ev->m_X, ev->m_Y), ev->m_Weapon);
		}
		else if(Item.m_Type == NETEVENTTYPE_FLAMEEXPLOSION)
		{
			CNetEvent_FlameExplosion *ev = (CNetEvent_FlameExplosion *)pData;
			g_GameClient.m_pEffects->FlameExplosion(vec2(ev->m_X, ev->m_Y));
		}
		else if(Item.m_Type == NETEVENTTYPE_HAMMERHIT)
		{
			CNetEvent_HammerHit *ev = (CNetEvent_HammerHit *)pData;
			g_GameClient.m_pEffects->HammerHit(vec2(ev->m_X, ev->m_Y));
		}
		else if(Item.m_Type == NETEVENTTYPE_FX)
		{
			CNetEvent_FX *ev = (CNetEvent_FX *)pData;
			g_GameClient.m_pEffects->SpriteSheet(ev->m_FX, vec2(ev->m_X, ev->m_Y));
		}
		else if(Item.m_Type == NETEVENTTYPE_EFFECT)
		{
			// CNetEvent_Effect *ev = (CNetEvent_Effect *)pData;
			// CustomStuff()->m_aPlayerInfo[ev->m_ClientID].m_EffectIntensity[ev->m_EffectID] = 1.0f;
		}
		else if(Item.m_Type == NETEVENTTYPE_LAZER)
		{
			CNetEvent_Lazer *ev = (CNetEvent_Lazer *)pData;
			g_GameClient.m_pEffects->Lazer(vec2(ev->m_X, ev->m_Y), ev->m_Height);
		}
		else if(Item.m_Type == NETEVENTTYPE_SWORDTRACER)
		{
			// CNetEvent_Swordtracer *ev = (CNetEvent_Swordtracer *)pData;
			// g_GameClient.m_pEffects->SwordHit(vec2(ev->m_X, ev->m_Y), ev->m_Angle);
		}
		else if(Item.m_Type == NETEVENTTYPE_SPAWN)
		{
			CNetEvent_Spawn *ev = (CNetEvent_Spawn *)pData;
			g_GameClient.m_pEffects->PlayerSpawn(vec2(ev->m_X, ev->m_Y));
		}
		else if(Item.m_Type == NETEVENTTYPE_SEVER)
		{
			const CNetEvent_Sever *ev = (const CNetEvent_Sever *)pData;
			if(ev->m_ClientID >= 0 && ev->m_ClientID < MAX_CHARACTERS)
				gs_Players.AddSevered(vec2(ev->m_X, ev->m_Y), ev->m_ClientID, ev->m_Part, ev->m_Angle);
		}
		else if(Item.m_Type == NETEVENTTYPE_PARRY)
		{
			const CNetEvent_Parry *ev = (const CNetEvent_Parry *)pData;
			gs_Players.AddParryFlash(vec2(ev->m_X, ev->m_Y));
		}
		else if(Item.m_Type == NETEVENTTYPE_SHATTER)
		{
			const CNetEvent_Shatter *ev = (const CNetEvent_Shatter *)pData;
			gs_Players.AddShatter(vec2(ev->m_X, ev->m_Y));
		}
		else if(Item.m_Type == NETEVENTTYPE_DEATH)
		{
			CNetEvent_Death *ev = (CNetEvent_Death *)pData;
			if(ev->m_ClientID >= 0 && ev->m_ClientID < MAX_CHARACTERS)
			{
				g_GameClient.m_pEffects->PlayerDeath(vec2(ev->m_X, ev->m_Y), ev->m_ClientID);
				CustomStuff()->m_aPlayerInfo[ev->m_ClientID].Reset();
			}
		}
		else if(Item.m_Type == NETEVENTTYPE_SOUNDWORLD)
		{
			CNetEvent_SoundWorld *ev = (CNetEvent_SoundWorld *)pData;
			g_GameClient.m_pSounds->PlayAt(CSounds::CHN_WORLD, ev->m_SoundID, 1.0f, vec2(ev->m_X, ev->m_Y));
		}
		else if(Item.m_Type == NETEVENTTYPE_WEAPONSOUND)
		{
			CNetEvent_WeaponSound *pEvent = (CNetEvent_WeaponSound *)pData;
			CWeaponSpec Weapon;
			if(CWeaponCatalog::TryFromProtocol(pEvent->m_WeaponDefinitionId, pEvent->m_WeaponLevel, &Weapon))
			{
				const int Sample = g_WeaponResources.SoundSample(Weapon, pEvent->m_Slot);
				if(Sample >= 0)
					Sound()->PlayAt(CSounds::CHN_WORLD, Sample, ISound::FLAG_POS, pEvent->m_X, pEvent->m_Y);
			}
		}
	}
}

void CGameClient::OnNewSnapshot()
{
	m_NewTick = true;

	// clear out the invalid pointers
	mem_zero(&g_GameClient.m_Snap, sizeof(g_GameClient.m_Snap));
	mem_zero(m_aVisionStatus, sizeof(m_aVisionStatus));
	for(int i = 0; i < MAX_CLIENTS; ++i)
		m_aVisionStatus[i].m_LightingBrightness = 255;
	m_PveEnvironmentBiome = 0;
	m_PveEnvironmentPhase = 0;
	m_PveEnvironmentBossPhase = 0;
	m_PveEnvironmentLevel = 0;
	m_PveEnvironmentPhaseEndTick = 0;
	m_Snap.m_LocalClientID = -1;

	// secure snapshot
	{
		int Num = Client()->SnapNumItems(IClient::SNAP_CURRENT);
		for(int Index = 0; Index < Num; Index++)
		{
			IClient::CSnapItem Item;
			void *pData = Client()->SnapGetItem(IClient::SNAP_CURRENT, Index, &Item);
			if(m_NetObjHandler.ValidateObj(Item.m_Type, pData, Item.m_DataSize) != 0)
			{
				if(g_Config.m_Debug)
				{
					char aBuf[256];
					str_format(aBuf,
							   sizeof(aBuf),
							   "invalidated index=%d type=%d (%s) size=%d id=%d",
							   Index,
							   Item.m_Type,
							   m_NetObjHandler.GetObjName(Item.m_Type),
							   Item.m_DataSize,
							   Item.m_ID);
					Console()->Print(IConsole::OUTPUT_LEVEL_DEBUG, "game", aBuf);
				}
				Client()->SnapInvalidateItem(IClient::SNAP_CURRENT, Index);
			}
		}
	}

	ProcessEvents();

	if(g_Config.m_DbgStress)
	{
		if((Client()->GameTick() % 100) == 0)
		{
			char aMessage[64];
			int MsgLen = rand() % (sizeof(aMessage) - 1);
			for(int i = 0; i < MsgLen; i++)
				aMessage[i] = 'a' + (rand() % ('z' - 'a'));
			aMessage[MsgLen] = 0;

			CNetMsg_Cl_Say Msg;
			Msg.m_Mode = rand() % 3;
			Msg.m_Target = -1;
			Msg.m_pMessage = aMessage;
			Client()->SendPackMsg(&Msg, MSGFLAG_VITAL);
		}
	}

	// go trough all the items in the snapshot and gather the info we want
	{
		m_Snap.m_aTeamSize[TEAM_RED] = m_Snap.m_aTeamSize[TEAM_BLUE] = 0;

		int Num = Client()->SnapNumItems(IClient::SNAP_CURRENT);
		for(int i = 0; i < Num; i++)
		{
			IClient::CSnapItem Item;
			const void *pData = Client()->SnapGetItem(IClient::SNAP_CURRENT, i, &Item);

			if(Item.m_Type == NETOBJTYPE_CLIENTINFO)
			{
				const CNetObj_ClientInfo *pInfo = (const CNetObj_ClientInfo *)pData;
				int ClientID = Item.m_ID;
				if(ClientID < 0 || ClientID >= MAX_CLIENTS)
					continue;
				IntsToStr(&pInfo->m_Name0, 4, m_aClients[ClientID].m_aName);
				IntsToStr(&pInfo->m_Clan0, 3, m_aClients[ClientID].m_aClan);
				m_aClients[ClientID].m_Country = pInfo->m_Country;
				IntsToStr(&pInfo->m_Topper0, 6, m_aClients[ClientID].m_aTopperName);
				IntsToStr(&pInfo->m_Eye0, 6, m_aClients[ClientID].m_aEyeName);
				IntsToStr(&pInfo->m_Head0, 6, m_aClients[ClientID].m_aHeadName);
				IntsToStr(&pInfo->m_Body0, 6, m_aClients[ClientID].m_aBodyName);
				IntsToStr(&pInfo->m_Hand0, 6, m_aClients[ClientID].m_aHandName);
				IntsToStr(&pInfo->m_Foot0, 6, m_aClients[ClientID].m_aFootName);

				m_aClients[ClientID].m_ColorBody = pInfo->m_ColorBody;
				m_aClients[ClientID].m_ColorFeet = pInfo->m_ColorFeet;
				m_aClients[ClientID].m_ColorTopper = pInfo->m_ColorTopper;
				m_aClients[ClientID].m_ColorSkin = pInfo->m_ColorSkin;
				m_aClients[ClientID].m_BloodColor = pInfo->m_BloodColor;
				m_aClients[ClientID].m_IsBot = pInfo->m_IsBot;
				m_aClients[ClientID].RefreshSkin();
			}
			else if(Item.m_Type == NETOBJTYPE_PLAYERINFO)
			{
				const CNetObj_PlayerInfo *pInfo = (const CNetObj_PlayerInfo *)pData;
				if(pInfo->m_ClientID < 0 || pInfo->m_ClientID >= MAX_CLIENTS)
					continue;

				m_aClients[pInfo->m_ClientID].m_Team = pInfo->m_Team;
				m_aClients[pInfo->m_ClientID].m_Active = true;
				m_Snap.m_paPlayerInfos[pInfo->m_ClientID] = pInfo;
				m_Snap.m_NumPlayers++;

				if(pInfo->m_Local)
				{
					m_Snap.m_LocalClientID = Item.m_ID;
					m_Snap.m_pLocalInfo = pInfo;

					if(pInfo->m_Team == TEAM_SPECTATORS || pInfo->m_Spectating)
					{
						m_Snap.m_SpecInfo.m_Active = true;
						m_Snap.m_SpecInfo.m_SpectatorID = SPEC_FREEVIEW;
					}
				}

				// calculate team-balance
				if(pInfo->m_Team != TEAM_SPECTATORS)
					m_Snap.m_aTeamSize[pInfo->m_Team]++;
			}
			else if(Item.m_Type == NETOBJTYPE_CHARACTER)
			{
				if(Item.m_ID < 0 || Item.m_ID >= MAX_CLIENTS)
					continue;
				const void *pOld = Client()->SnapFindItem(IClient::SNAP_PREV, NETOBJTYPE_CHARACTER, Item.m_ID);
				m_Snap.m_aCharacters[Item.m_ID].m_Cur = *((const CNetObj_Character *)pData);
				if(pOld)
				{
					m_Snap.m_aCharacters[Item.m_ID].m_Active = true;
					m_Snap.m_aCharacters[Item.m_ID].m_Prev = *((const CNetObj_Character *)pOld);

					if(m_Snap.m_aCharacters[Item.m_ID].m_Prev.m_Tick)
						Evolve(&m_Snap.m_aCharacters[Item.m_ID].m_Prev, Client()->PrevGameTick());
					if(m_Snap.m_aCharacters[Item.m_ID].m_Cur.m_Tick)
						Evolve(&m_Snap.m_aCharacters[Item.m_ID].m_Cur, Client()->GameTick());
				}
			}
			else if(Item.m_Type == NETOBJTYPE_NPC)
			{
				if(Item.m_ID < 0 || Item.m_ID >= MAX_NPCS)
					continue;
				const int Index = NpcCoreIndex(Item.m_ID);
				const CNetObj_Npc *pNpc = (const CNetObj_Npc *)pData;
				const void *pOld = Client()->SnapFindItem(IClient::SNAP_PREV, NETOBJTYPE_NPC, Item.m_ID);
				m_Snap.m_aCharacters[Index].m_Cur = *pNpc;
				if(pOld)
				{
					m_Snap.m_aCharacters[Index].m_Active = true;
					m_Snap.m_aCharacters[Index].m_Prev = *(const CNetObj_Character *)pOld;
					if(m_Snap.m_aCharacters[Index].m_Prev.m_Tick)
						Evolve(&m_Snap.m_aCharacters[Index].m_Prev, Client()->PrevGameTick());
					if(m_Snap.m_aCharacters[Index].m_Cur.m_Tick)
						Evolve(&m_Snap.m_aCharacters[Index].m_Cur, Client()->GameTick());
				}

				CClientData *pClient = &m_aNpcClients[Item.m_ID];
				IntsToStr(&pNpc->m_Topper0, 6, pClient->m_aTopperName);
				IntsToStr(&pNpc->m_Eye0, 6, pClient->m_aEyeName);
				IntsToStr(&pNpc->m_Head0, 6, pClient->m_aHeadName);
				IntsToStr(&pNpc->m_Body0, 6, pClient->m_aBodyName);
				IntsToStr(&pNpc->m_Hand0, 6, pClient->m_aHandName);
				IntsToStr(&pNpc->m_Foot0, 6, pClient->m_aFootName);
				pClient->m_ColorBody = pNpc->m_ColorBody;
				pClient->m_ColorFeet = pNpc->m_ColorFeet;
				pClient->m_ColorTopper = pNpc->m_ColorTopper;
				pClient->m_ColorSkin = pNpc->m_ColorSkin;
				pClient->m_BloodColor = pNpc->m_BloodColor;
				pClient->m_IsBot = true;
				pClient->m_Team = pNpc->m_Team;
				pClient->m_Active = true;
				pClient->RefreshSkin();
			}
			else if(Item.m_Type == NETOBJTYPE_NPCINFO)
			{
				if(Item.m_ID < 0 || Item.m_ID >= MAX_NPCS)
					continue;
				const CNetObj_NpcInfo *pInfo = (const CNetObj_NpcInfo *)pData;
				CClientData *pClient = &m_aNpcClients[Item.m_ID];
				IntsToStr(&pInfo->m_Name0, 4, pClient->m_aName);
				pClient->m_Team = pInfo->m_Team;
				pClient->m_IsBot = true;
				pClient->m_Active = true;
				pClient->m_aClan[0] = 0;

				CNetObj_PlayerInfo *pSynthetic = &m_Snap.m_aNpcPlayerInfos[Item.m_ID];
				mem_zero(pSynthetic, sizeof(*pSynthetic));
				pSynthetic->m_ClientID = NpcCoreIndex(Item.m_ID);
				pSynthetic->m_Team = pInfo->m_Team;
				pSynthetic->m_Score = pInfo->m_Score;
				m_Snap.m_paPlayerInfos[NpcCoreIndex(Item.m_ID)] = pSynthetic;
			}
			else if(Item.m_Type == NETOBJTYPE_WEAPONRUNTIME)
			{
				const CNetObj_WeaponRuntime *pRuntime = static_cast<const CNetObj_WeaponRuntime *>(pData);
				if(pRuntime->m_Owner >= 0 && pRuntime->m_Owner < MAX_CLIENTS)
					m_Snap.m_apWeaponRuntimes[pRuntime->m_Owner] = pRuntime;
			}
			else if(Item.m_Type == NETOBJTYPE_CHALLENGERUNTIME)
			{
				const CNetObj_ChallengeRuntime *pRuntime = static_cast<const CNetObj_ChallengeRuntime *>(pData);
				if(pRuntime->m_Owner >= 0 && pRuntime->m_Owner < MAX_CLIENTS)
					m_Snap.m_apChallengeRuntimes[pRuntime->m_Owner] = pRuntime;
			}
			else if(Item.m_Type == NETOBJTYPE_VISIONSTATUS)
			{
				const CNetObj_VisionStatus *pStatus = (const CNetObj_VisionStatus *)pData;
				if(pStatus->m_Owner >= 0 && pStatus->m_Owner < MAX_CLIENTS)
				{
					SVisionStatus &Status = m_aVisionStatus[pStatus->m_Owner];
					Status.m_FlashStartTick = pStatus->m_FlashStartTick;
					Status.m_FlashEndTick = pStatus->m_FlashEndTick;
					Status.m_BlindEndTick = pStatus->m_BlindEndTick;
					Status.m_FlashAlpha = pStatus->m_FlashAlpha;
					Status.m_LightingBrightness = pStatus->m_LightingBrightness;
				}
			}
			else if(Item.m_Type == NETOBJTYPE_PVEENVIRONMENTSTATUS)
			{
				const CNetObj_PveEnvironmentStatus *pEnvironment = (const CNetObj_PveEnvironmentStatus *)pData;
				m_PveEnvironmentBiome = pEnvironment->m_Biome;
				m_PveEnvironmentPhase = pEnvironment->m_Phase;
				m_PveEnvironmentBossPhase = pEnvironment->m_BossPhase;
				m_PveEnvironmentLevel = pEnvironment->m_Level;
				m_PveEnvironmentPhaseEndTick = pEnvironment->m_PhaseEndTick;
			}
			else if(Item.m_Type == NETOBJTYPE_BALL)
			{
				const void *pOld = Client()->SnapFindItem(IClient::SNAP_PREV, NETOBJTYPE_BALL, 0);
				m_Snap.m_Ball.m_Cur = *((const CNetObj_Ball *)pData);
				if(pOld)
				{
					m_Snap.m_Ball.m_Active = true;
					m_Snap.m_Ball.m_Prev = *((const CNetObj_Ball *)pOld);

					if(m_Snap.m_Ball.m_Prev.m_Tick)
						EvolveBall(&m_Snap.m_Ball.m_Prev, Client()->PrevGameTick());
					if(m_Snap.m_Ball.m_Cur.m_Tick)
						EvolveBall(&m_Snap.m_Ball.m_Cur, Client()->GameTick());
				}
			}
			else if(Item.m_Type == NETOBJTYPE_SPECTATORINFO)
			{
				m_Snap.m_pSpectatorInfo = (const CNetObj_SpectatorInfo *)pData;
				m_Snap.m_pPrevSpectatorInfo = (const CNetObj_SpectatorInfo *)Client()->SnapFindItem(
					IClient::SNAP_PREV, NETOBJTYPE_SPECTATORINFO, Item.m_ID);

				m_Snap.m_SpecInfo.m_SpectatorID = m_Snap.m_pSpectatorInfo->m_SpectatorID;
			}
			else if(Item.m_Type == NETOBJTYPE_GAMEINFO)
			{
				static bool s_GameOver = 0;
				m_Snap.m_pGameInfoObj = (const CNetObj_GameInfo *)pData;
				const int GameStateFlags = m_Snap.m_pGameInfoObj->m_GameStateFlags;
				if(!s_GameOver && (GameStateFlags & GAMESTATEFLAG_GAMEOVER))
					OnGameOver();
				else if(s_GameOver && !(GameStateFlags & GAMESTATEFLAG_GAMEOVER))
					OnStartGame();
				s_GameOver = GameStateFlags & GAMESTATEFLAG_GAMEOVER;
				// OnGameOver may disconnect (tutorial chapter complete) and OnReset
				// the snap. Do not keep walking this snapshot.
				if(!m_Snap.m_pGameInfoObj)
					return;
			}
			else if(Item.m_Type == NETOBJTYPE_RACEINFO)
				m_Snap.m_pRaceInfo = (const CNetObj_RaceInfo *)pData;
			else if(Item.m_Type == NETOBJTYPE_RACEPLAYER)
			{
				const CNetObj_RacePlayer *pRacePlayer = (const CNetObj_RacePlayer *)pData;
				if(pRacePlayer->m_ClientID >= 0 && pRacePlayer->m_ClientID < MAX_CLIENTS)
					m_Snap.m_apRacePlayers[pRacePlayer->m_ClientID] = pRacePlayer;
			}
			else if(Item.m_Type == NETOBJTYPE_GAMEDATA)
			{
				m_Snap.m_pGameDataObj = (const CNetObj_GameData *)pData;
				m_Snap.m_GameDataSnapID = Item.m_ID;
				if(m_Snap.m_pGameDataObj->m_FlagCarrierRed == FLAG_TAKEN)
				{
					if(m_FlagDropTick[TEAM_RED] == 0)
						m_FlagDropTick[TEAM_RED] = Client()->GameTick();
				}
				else if(m_FlagDropTick[TEAM_RED] != 0)
					m_FlagDropTick[TEAM_RED] = 0;
				if(m_Snap.m_pGameDataObj->m_FlagCarrierBlue == FLAG_TAKEN)
				{
					if(m_FlagDropTick[TEAM_BLUE] == 0)
						m_FlagDropTick[TEAM_BLUE] = Client()->GameTick();
				}
				else if(m_FlagDropTick[TEAM_BLUE] != 0)
					m_FlagDropTick[TEAM_BLUE] = 0;
			}
			else if(Item.m_Type == NETOBJTYPE_FLAG)
			{
				if(Item.m_ID >= 0)
					m_Snap.m_paFlags[Item.m_ID % 2] = (const CNetObj_Flag *)pData;
			}
			else if(Item.m_Type == NETOBJTYPE_DROID)
			{
			}
			else if(Item.m_Type == NETOBJTYPE_BUILDING)
			{
				const CNetObj_Building *pBuilding = (const CNetObj_Building *)pData;

				if(pBuilding->m_Type == BUILDING_JUMPPAD)
				{
					if(m_Snap.m_ImpactCount < MAX_IMPACTS)
					{
						vec2 p = vec2(pBuilding->m_X, pBuilding->m_Y);
						m_Snap.m_aImpactPos[m_Snap.m_ImpactCount] =
							vec4(p.x - 64, p.y - 8 - 16, p.x + 64, p.y - 8 + 16);
					}

					m_Snap.m_ImpactCount++;
				}
			}
		}
	}

	// Apply the most recent authoritative challenge state after all owner
	// objects have been collected. The global slots are duplicated in each
	// object; per-player slots are taken from their corresponding owner.
	if(m_ChallengeScriptLoaded)
	{
		const CNetObj_ChallengeRuntime *pFirst = 0;
		for(int Owner = 0; Owner < MAX_CLIENTS && !pFirst; ++Owner)
			pFirst = m_Snap.m_apChallengeRuntimes[Owner];
		if(pFirst)
		{
			CChallengeScriptState State = m_ChallengeScript.State();
			State.m_Tick = pFirst->m_Tick;
			State.m_RandomState = (uint32_t)pFirst->m_RandomState;
			State.m_aGlobal[0] = pFirst->m_State0;
			State.m_aGlobal[1] = pFirst->m_State1;
			State.m_aGlobal[2] = pFirst->m_State2;
			State.m_aGlobal[3] = pFirst->m_State3;
			State.m_aGlobal[4] = pFirst->m_State4;
			State.m_aGlobal[5] = pFirst->m_State5;
			State.m_aGlobal[6] = pFirst->m_State6;
			State.m_aGlobal[7] = pFirst->m_State7;
			for(int Owner = 0; Owner < MAX_CLIENTS; ++Owner)
			{
				const CNetObj_ChallengeRuntime *pRuntime = m_Snap.m_apChallengeRuntimes[Owner];
				if(!pRuntime)
					continue;
				State.m_aPlayer[Owner][0] = pRuntime->m_PlayerState0;
				State.m_aPlayer[Owner][1] = pRuntime->m_PlayerState1;
				State.m_aPlayer[Owner][2] = pRuntime->m_PlayerState2;
				State.m_aPlayer[Owner][3] = pRuntime->m_PlayerState3;
				State.m_Checksum = (uint32_t)pRuntime->m_Checksum;
			}
			m_ChallengeScript.ApplyAuthoritativeState(State);
		}
	}

	// setup local pointers
	if(m_Snap.m_LocalClientID >= 0)
	{
		CSnapState::CCharacterInfo *c = &m_Snap.m_aCharacters[m_Snap.m_LocalClientID];
		if(c->m_Active)
		{
			m_Snap.m_pLocalCharacter = &c->m_Cur;
			m_Snap.m_pLocalPrevCharacter = &c->m_Prev;
			m_LocalCharacterPos = vec2(m_Snap.m_pLocalCharacter->m_X, m_Snap.m_pLocalCharacter->m_Y);
		}
		else if(Client()->SnapFindItem(IClient::SNAP_PREV, NETOBJTYPE_CHARACTER, m_Snap.m_LocalClientID))
		{
			// player died
			m_pControls->OnPlayerDeath();
		}
	}
	else
	{
		m_Snap.m_SpecInfo.m_Active = true;
		if(Client()->State() == IClient::STATE_DEMOPLAYBACK &&
		   DemoPlayer()->GetDemoType() == IDemoPlayer::DEMOTYPE_SERVER && m_DemoSpecID != SPEC_FREEVIEW &&
		   m_Snap.m_aCharacters[m_DemoSpecID].m_Active)
			m_Snap.m_SpecInfo.m_SpectatorID = m_DemoSpecID;
		else
			m_Snap.m_SpecInfo.m_SpectatorID = SPEC_FREEVIEW;
	}

	UpdateLocalVisionStatus();

	// clear out unneeded client data
	for(int i = 0; i < MAX_CLIENTS; ++i)
	{
		if(!m_Snap.m_paPlayerInfos[i] && m_aClients[i].m_Active)
			m_aClients[i].Reset();
	}
	for(int i = 0; i < MAX_NPCS; ++i)
	{
		if(!m_Snap.m_paPlayerInfos[NpcCoreIndex(i)] && m_aNpcClients[i].m_Active)
			m_aNpcClients[i].Reset();
	}

	// update friend state
	for(int i = 0; i < MAX_CLIENTS; ++i)
	{
		if(i == m_Snap.m_LocalClientID || !m_Snap.m_paPlayerInfos[i] ||
		   !Friends()->IsFriend(m_aClients[i].m_aName, m_aClients[i].m_aClan, true))
			m_aClients[i].m_Friend = false;
		else
			m_aClients[i].m_Friend = true;
	}

	// sort player infos by score
	int NumPlayerInfos = 0;
	for(int i = 0; i < MAX_CHARACTERS; i++)
	{
		if(m_Snap.m_paPlayerInfos[i])
			m_Snap.m_paInfoByScore[NumPlayerInfos++] = m_Snap.m_paPlayerInfos[i];
	}
	std::sort(m_Snap.m_paInfoByScore,
			  m_Snap.m_paInfoByScore + NumPlayerInfos,
			  [this](const CNetObj_PlayerInfo *pLeft, const CNetObj_PlayerInfo *pRight)
			  {
				  if(m_Snap.m_pRaceInfo)
				  {
					  const CNetObj_RacePlayer *pLeftRace =
						  (pLeft->m_ClientID >= 0 && pLeft->m_ClientID < MAX_CLIENTS) ?
							  m_Snap.m_apRacePlayers[pLeft->m_ClientID] :
							  0;
					  const CNetObj_RacePlayer *pRightRace =
						  (pRight->m_ClientID >= 0 && pRight->m_ClientID < MAX_CLIENTS) ?
							  m_Snap.m_apRacePlayers[pRight->m_ClientID] :
							  0;
					  const bool LeftFinished = pLeftRace && pLeftRace->m_Time >= 0;
					  const bool RightFinished = pRightRace && pRightRace->m_Time >= 0;
					  if(LeftFinished != RightFinished)
						  return LeftFinished;
					  if(LeftFinished && pLeftRace->m_Time != pRightRace->m_Time)
						  return pLeftRace->m_Time < pRightRace->m_Time;
					  const int LeftCheckpoint = pLeftRace ? pLeftRace->m_Checkpoint : -1;
					  const int RightCheckpoint = pRightRace ? pRightRace->m_Checkpoint : -1;
					  if(LeftCheckpoint != RightCheckpoint)
						  return LeftCheckpoint > RightCheckpoint;
				  }
				  if(pLeft->m_Score != pRight->m_Score)
					  return pLeft->m_Score > pRight->m_Score;
				  return pLeft->m_ClientID < pRight->m_ClientID;
			  });
	mem_zero(m_Snap.m_paInfoByScore + NumPlayerInfos,
			 (MAX_CHARACTERS - NumPlayerInfos) * sizeof(m_Snap.m_paInfoByScore[0]));
	// sort player infos by team
	int Teams[3] = {TEAM_RED, TEAM_BLUE, TEAM_SPECTATORS};
	int Index = 0;
	for(int Team = 0; Team < 3; ++Team)
	{
		for(int i = 0; i < MAX_CLIENTS && Index < MAX_CLIENTS; ++i)
		{
			if(m_Snap.m_paPlayerInfos[i] && m_Snap.m_paPlayerInfos[i]->m_Team == Teams[Team])
				m_Snap.m_paInfoByTeam[Index++] = m_Snap.m_paPlayerInfos[i];
		}
	}

	CTuningParams StandardTuning;
	CServerInfo CurrentServerInfo;
	Client()->GetServerInfo(&CurrentServerInfo);
	if(CurrentServerInfo.m_aGameType[0] != '0')
	{
		m_ServerMode = SERVERMODE_MOD;
		/*
		if(str_comp(CurrentServerInfo.m_aGameType, "INF") != 0 && str_comp(CurrentServerInfo.m_aGameType, "DEF") != 0 &&
		str_comp(CurrentServerInfo.m_aGameType, "GUN") != 0 && str_comp(CurrentServerInfo.m_aGameType, "DM") != 0 &&
		str_comp(CurrentServerInfo.m_aGameType, "TDM") != 0 && str_comp(CurrentServerInfo.m_aGameType, "CTF") != 0)
			m_ServerMode = SERVERMODE_MOD;
		else if(mem_comp(&StandardTuning, &m_Tuning, sizeof(CTuningParams)) == 0)
			m_ServerMode = SERVERMODE_PURE;
		else
			m_ServerMode = SERVERMODE_PUREMOD;
		*/
	}

	// add tuning to demo
	if(DemoRecorder()->IsRecording() && mem_comp(&StandardTuning, &m_Tuning, sizeof(CTuningParams)) != 0)
	{
		CMsgPacker Msg(NETMSGTYPE_SV_TUNEPARAMS);
		int *pParams = (int *)&m_Tuning;
		for(unsigned i = 0; i < sizeof(m_Tuning) / sizeof(int); i++)
			Msg.AddInt(pParams[i]);
		Client()->SendMsg(&Msg, MSGFLAG_RECORD | MSGFLAG_NOSEND);
	}
}

void CGameClient::OnPredict()
{
	// store the previous values so we can detect prediction errors
	const bool HadCharacterPrediction = m_PredictedChar.IsReady() && m_PredictedPrevChar.IsReady();
	CCharacterCore BeforePrevChar = m_PredictedPrevChar;
	CCharacterCore BeforeChar = m_PredictedChar;

	// we can't predict without our own id or own character
	/*
	if(m_Snap.m_LocalClientID == -1 || !m_Snap.m_aCharacters[m_Snap.m_LocalClientID].m_Active)
	{
		CWorldCore World;
		World.m_Tuning = m_Tuning;

		// predict only ball
		if (m_Snap.m_Ball.m_Active)
		{
			g_GameClient.m_PredictedBall.Init(&World, Collision());
			World.m_pBall = &g_GameClient.m_PredictedBall;
			g_GameClient.m_PredictedBall.Read(&m_Snap.m_Ball.m_Cur);
		}

		for(int Tick = Client()->GameTick()+1; Tick <= Client()->PredGameTick(); Tick++)
		{
			m_LastNewPredictedTick = Tick;
			m_NewPredictedTick = true;

			if (World.m_pBall)
			{
				if(Tick == Client()->PredGameTick())
					m_PredictedPrevBall = *World.m_pBall;

				World.m_pBall->Tick();
			}

			if (World.m_pBall)
			{
				World.m_pBall->Move();
				World.m_pBall->Quantize();
			}

			// check if we want to trigger effects
			if(Tick > m_LastNewPredictedTick)
			{
				// ball events
				if (World.m_pBall)
				{
					vec2 Pos = World.m_pBall->m_Pos;
					int Events = World.m_pBall->m_TriggeredEvents;

					if(Events&COREEVENT_BALL_BOUNCE)
						g_GameClient.m_pSounds->PlayAndRecord(CSounds::CHN_WORLD, SOUND_PLAYER_JUMP, 1.0f, Pos);
				}
			}
		}
		m_PredictedTick = Client()->PredGameTick();

		return;
	}
	*/

	// don't predict tee physics while the local pawn is a droid
	if(m_Snap.m_pLocalCharacter && (m_Snap.m_pLocalCharacter->m_PlayerFlags & PLAYERFLAG_DROID))
	{
		m_PredictedChar.Init(0, Collision());
		m_PredictedChar.Read(m_Snap.m_pLocalCharacter);
		if(m_Snap.m_pLocalPrevCharacter)
		{
			m_PredictedPrevChar.Init(0, Collision());
			m_PredictedPrevChar.Read(m_Snap.m_pLocalPrevCharacter);
		}
		return;
	}

	// don't predict anything if we are paused
	if(m_Snap.m_pGameInfoObj && m_Snap.m_pGameInfoObj->m_GameStateFlags & GAMESTATEFLAG_PAUSED)
	{
		if(m_Snap.m_LocalClientID == -1 || !m_Snap.m_aCharacters[m_Snap.m_LocalClientID].m_Active)
			return;

		if(m_Snap.m_pLocalCharacter)
		{
			m_PredictedChar.Init(0, Collision());
			m_PredictedChar.Read(m_Snap.m_pLocalCharacter);
		}
		if(m_Snap.m_pLocalPrevCharacter)
		{
			m_PredictedPrevChar.Init(0, Collision());
			m_PredictedPrevChar.Read(m_Snap.m_pLocalPrevCharacter);
		}
		return;
	}

	// repredict character
	CWorldCore World;
	World.m_Tuning = m_Tuning;

	// search for characters
	for(int i = 0; i < MAX_CHARACTERS; i++)
	{
		if(!m_Snap.m_aCharacters[i].m_Active)
			continue;
		CClientData *pData = ClientData(i);
		if(!pData)
			continue;
		pData->m_Predicted.Init(&World, Collision());
		World.m_apCharacters[i] = &pData->m_Predicted;
		pData->m_Predicted.Read(&m_Snap.m_aCharacters[i].m_Cur);
	}

	// search for jumppads
	for(int i = 0; i < MAX_IMPACTS; i++)
	{
		if(m_Snap.m_aImpactPos[i].x == 0)
			continue;

		World.m_aImpactPos[i] = m_Snap.m_aImpactPos[i];
	}

	// search for the ball
	if(m_Snap.m_Ball.m_Active)
	{
		g_GameClient.m_PredictedBall.Init(&World, Collision());
		World.m_pBall = &g_GameClient.m_PredictedBall;
		g_GameClient.m_PredictedBall.Read(&m_Snap.m_Ball.m_Cur);
	}

	// predict
	int PredGameTick = Client()->PredGameTick();
	const int LocalClientID = m_Snap.m_LocalClientID;
	const bool HasLocalClient = LocalClientID >= 0 && LocalClientID < MAX_CLIENTS;
	m_NumPredictedScriptEntities = 0;
	std::unique_ptr<CClientWeaponScriptHost> pScriptHost;
	if(HasLocalClient && m_Snap.m_apWeaponRuntimes[LocalClientID])
	{
		const CNetObj_WeaponRuntime &Runtime = *m_Snap.m_apWeaponRuntimes[LocalClientID];
		CWeaponSpec Weapon;
		if(CWeaponCatalog::TryFromProtocol(Runtime.m_WeaponDefinitionId, Runtime.m_WeaponLevel, &Weapon) &&
		   CWeaponScriptRuntime::HasHandler(CWeaponCatalog::StableId(Weapon), EWeaponScriptEvent::Fire))
			pScriptHost.reset(new CClientWeaponScriptHost(
				m_aPredictedScriptEntities, &m_NumPredictedScriptEntities, Runtime, Weapon, Client()->GameTickSpeed()));
	}

	// AntiPing prediction margin: add extra prediction ticks for smoother visuals
	if(g_Config.m_ClAntiPing && g_Config.m_ClPredictionMargin > 0)
	{
		int ExtraTicks = (g_Config.m_ClPredictionMargin * Client()->GameTickSpeed()) / 1000;
		if(ExtraTicks > 0)
			PredGameTick += ExtraTicks;
	}

	for(int Tick = Client()->GameTick() + 1; Tick <= PredGameTick; Tick++)
	{
		if(m_ChallengeScriptLoaded)
		{
			char aChallengeError[128];
			if(!m_ChallengeScript.Dispatch(EChallengeScriptEvent::Tick, -1, 0, aChallengeError, sizeof(aChallengeError)))
			{
				Console()->Print(IConsole::OUTPUT_LEVEL_DEBUG, "challenge", aChallengeError);
				m_ChallengeScriptLoaded = false;
			}
		}
		// Keep the interpolation pair adjacent even when AntiPing extends the
		// prediction horizon. Pairing an old state with the extended final state
		// amplifies landing corrections into visible backwards movement.
		if(Tick == PredGameTick && HasLocalClient && World.m_apCharacters[LocalClientID])
			m_PredictedPrevChar = *World.m_apCharacters[LocalClientID];

		// first calculate where everyone should move
		for(int c = 0; c < MAX_CLIENTS; c++)
		{
			if(!World.m_apCharacters[c])
				continue;

			mem_zero(&World.m_apCharacters[c]->m_Input, sizeof(World.m_apCharacters[c]->m_Input));
			if(HasLocalClient && LocalClientID == c)
			{
				// apply player input
				int *pInput = Client()->GetInput(Tick);
				if(pInput)
					World.m_apCharacters[c]->m_Input = *((CNetObj_PlayerInput *)pInput);
				World.m_apCharacters[c]->Tick(true);
			}
			else
				World.m_apCharacters[c]->Tick(false);
		}

		if(pScriptHost && World.m_apCharacters[LocalClientID])
		{
			const CNetObj_PlayerInput *pInput = reinterpret_cast<const CNetObj_PlayerInput *>(Client()->GetInput(Tick));
			const CNetObj_PlayerInput *pPreviousInput =
				reinterpret_cast<const CNetObj_PlayerInput *>(Client()->GetInput(Tick - 1));
			if(pInput && (!pPreviousInput || pInput->m_Fire != pPreviousInput->m_Fire))
			{
				pScriptHost->SetOrigin(World.m_apCharacters[LocalClientID]->m_Pos,
									   vec2((float)pInput->m_TargetX, (float)pInput->m_TargetY));
				char aError[128];
				if(!CWeaponScriptRuntime::Dispatch(CWeaponCatalog::StableId(pScriptHost->Weapon()),
												   EWeaponScriptEvent::Fire,
												   pScriptHost.get(),
												   aError,
												   sizeof(aError)))
					Console()->Print(IConsole::OUTPUT_LEVEL_DEBUG, "weapon-script", aError);
			}
			char aTickError[128];
			CWeaponScriptRuntime::Dispatch(CWeaponCatalog::StableId(pScriptHost->Weapon()),
										   EWeaponScriptEvent::Tick,
										   pScriptHost.get(),
										   aTickError,
										   sizeof(aTickError));
		}
		for(int i = 0; i < m_NumPredictedScriptEntities; ++i)
		{
			CPredictedScriptEntity &Entity = m_aPredictedScriptEntities[i];
			if(!Entity.m_Active || --Entity.m_Life < 0)
			{
				Entity.m_Active = false;
				continue;
			}
			if(Entity.m_Kind != WEAPON_SCRIPT_SPAWN_RAY && Entity.m_Kind != WEAPON_SCRIPT_SPAWN_AREA)
				Entity.m_Pos += Entity.m_Velocity;
		}

		if(World.m_pBall)
		{
			if(Tick == PredGameTick)
				m_PredictedPrevBall = *World.m_pBall;

			World.m_pBall->Tick();
		}

		// move all players and quantize their data
		for(int c = 0; c < MAX_CLIENTS; c++)
		{
			if(!World.m_apCharacters[c])
				continue;

			World.m_apCharacters[c]->Move();
			World.m_apCharacters[c]->Quantize();
		}

		// move ball
		if(World.m_pBall)
		{
			World.m_pBall->Move();
			World.m_pBall->Quantize();
		}

		// check if we want to trigger effects
		if(Tick > m_LastNewPredictedTick)
		{
			m_LastNewPredictedTick = Tick;
			m_NewPredictedTick = true;

			// ball events
			if(World.m_pBall)
			{
				vec2 Pos = World.m_pBall->m_Pos;
				int Events = World.m_pBall->m_TriggeredEvents;

				if(Events & COREEVENT_BALL_BOUNCE)
					g_GameClient.m_pSounds->PlayAndRecord(CSounds::CHN_WORLD, SOUND_BALL_BOUNCE, 1.0f, Pos);
			}

			// player events
			if(HasLocalClient && World.m_apCharacters[LocalClientID])
			{
				CCharacterCore *pCore = World.m_apCharacters[LocalClientID];
				vec2 Pos = pCore->m_Pos;
				int Events = pCore->m_TriggeredEvents;
				if(Events & COREEVENT_GROUND_JUMP)
					g_GameClient.m_pSounds->PlayAndRecord(CSounds::CHN_WORLD, SOUND_PLAYER_JUMP, 1.0f, Pos);

				if(Events & COREEVENT_HOOK_ATTACH_GROUND)
					g_GameClient.m_pSounds->PlayAndRecord(CSounds::CHN_WORLD, SOUND_HOOK_ATTACH_GROUND, 1.0f, Pos);
				if(Events & COREEVENT_HOOK_ATTACH_PLAYER)
					g_GameClient.m_pSounds->PlayAndRecord(CSounds::CHN_WORLD, SOUND_HOOK_ATTACH_PLAYER, 1.0f, Pos);
				if(Events & COREEVENT_HOOK_HIT_NOHOOK)
					g_GameClient.m_pSounds->PlayAndRecord(CSounds::CHN_WORLD, SOUND_HOOK_NOATTACH, 1.0f, Pos);

				const float Feedback = g_Config.m_ClMovementFeedback / 100.0f;
				if(Feedback > 0.0f)
				{
					if(Events & COREEVENT_GROUND_JUMP)
					{
						g_GameClient.m_pEffects->MovementDust(
							Pos + vec2(0, 18), vec2(-pCore->m_Vel.x * 8.0f, 0), Feedback);
						CustomStuff()->AddCameraImpulse(vec2(0, 0.65f), 0.0f, Feedback);
					}
					if(Events & COREEVENT_WALL_JUMP)
					{
						g_GameClient.m_pSounds->PlayAndRecord(
							CSounds::CHN_WORLD, SOUND_PLAYER_JUMP, 0.7f * Feedback, Pos);
						g_GameClient.m_pEffects->MovementDust(Pos + vec2(0, 8), -pCore->m_Vel * 5.0f, Feedback);
						CustomStuff()->AddCameraImpulse(-normalize(pCore->m_Vel) * 0.8f, 0.0f, Feedback);
					}
					if(Events & COREEVENT_LAND)
					{
						g_GameClient.m_pSounds->PlayAndRecord(
							CSounds::CHN_WORLD, SOUND_BODY_LAND, (0.35f + 0.45f * Feedback) * Feedback, Pos);
						g_GameClient.m_pEffects->MovementDust(
							Pos + vec2(0, 18), vec2(-pCore->m_Vel.x * 5.0f, 0), Feedback);
						if(pCore->m_LandingVelocity > 8.0f)
						{
							const float LandingKick = min(2.5f, (pCore->m_LandingVelocity - 8.0f) * 0.45f);
							CustomStuff()->AddCameraImpulse(vec2(0, -LandingKick), LandingKick * 0.08f, Feedback);
						}
					}
					if(Events & (COREEVENT_SLIDE_START | COREEVENT_ROLL_START))
					{
						const float RollScale = Events & COREEVENT_ROLL_START ? 0.9f : 1.2f;
						const float Direction = pCore->m_Vel.x < 0.0f ? -1.0f : 1.0f;
						g_GameClient.m_pSounds->PlayAndRecord(
							CSounds::CHN_WORLD, SOUND_PLAYER_SKID, 0.45f * Feedback, Pos);
						g_GameClient.m_pEffects->MovementDust(
							Pos + vec2(-Direction * 8.0f, 18), vec2(-pCore->m_Vel.x * 9.0f, 0), Feedback);
						CustomStuff()->AddCameraImpulse(vec2(-Direction * RollScale, 0), 0.0f, Feedback);
					}
					if(Events & COREEVENT_HOOK_HIT)
					{
						const int SparkCount = Feedback >= 0.8f ? 2 : 1;
						for(int i = 0; i < SparkCount; i++)
							g_GameClient.m_pEffects->HitSpark(pCore->m_HookPos, vec4(0.72f, 0.82f, 0.88f, 0.8f));
					}
				}

				/*if(events&COREEVENT_AIR_JUMP)
				{
					GameClient.effects->air_jump(pos);
					GameClient.sounds->play_and_record(SOUNDS::CHN_WORLD, SOUND_PLAYER_AIRJUMP, 1.0f, pos);
				}*/
			}
		}

		if(Tick == PredGameTick && HasLocalClient && World.m_apCharacters[LocalClientID])
			m_PredictedChar = *World.m_apCharacters[LocalClientID];
	}

	if(g_Config.m_Debug && g_Config.m_ClPredict && HadCharacterPrediction &&
	   m_PredictedTick == Client()->PredGameTick())
	{
		CNetObj_CharacterCore Before = {0}, Now = {0}, BeforePrev = {0}, NowPrev = {0};
		BeforeChar.Write(&Before);
		BeforePrevChar.Write(&BeforePrev);
		m_PredictedChar.Write(&Now);
		m_PredictedPrevChar.Write(&NowPrev);

		if(mem_comp(&Before, &Now, sizeof(CNetObj_CharacterCore)) != 0)
		{
			Console()->Print(IConsole::OUTPUT_LEVEL_DEBUG, "client", "prediction error");
			for(unsigned i = 0; i < sizeof(CNetObj_CharacterCore) / sizeof(int); i++)
				if(((int *)&Before)[i] != ((int *)&Now)[i])
				{
					char aBuf[256];
					str_format(aBuf,
							   sizeof(aBuf),
							   "	%d %d %d (%d %d)",
							   i,
							   ((int *)&Before)[i],
							   ((int *)&Now)[i],
							   ((int *)&BeforePrev)[i],
							   ((int *)&NowPrev)[i]);
					Console()->Print(IConsole::OUTPUT_LEVEL_DEBUG, "client", aBuf);
				}
		}
	}

	m_PredictedTick = Client()->PredGameTick();
}

void CGameClient::OnActivateEditor()
{
	OnRelease();
}

void CGameClient::CClientData::UpdateRenderInfo()
{
	m_RenderInfo = m_SkinInfo;

	m_RenderInfo.m_Mask = 0;

	// force team colors
	if(g_GameClient.m_Snap.m_pGameInfoObj && g_GameClient.m_Snap.m_pGameInfoObj->m_GameFlags & GAMEFLAG_TEAMS)
	{
		const int TeamColors[2] = {2555648, 8912640};
		const int TeamFeetColors[2] = {65280, 10354432};
		if(g_GameClient.m_Snap.m_pGameInfoObj->m_GameFlags & GAMEFLAG_INFECTION)
		{
			if(m_Team == TEAM_BLUE)
			{
				// m_RenderInfo.m_ColorBody = g_GameClient.m_pSkins->GetColorV4(0);
				// m_RenderInfo.m_ColorFeet = g_GameClient.m_pSkins->GetColorV4(0);
				m_RenderInfo.m_Mask = 1;
			}
		}
		else if(m_Team >= TEAM_RED && m_Team <= TEAM_BLUE)
		{
			m_RenderInfo.m_ColorBody = g_GameClient.m_pSkins->GetColorV4(TeamColors[m_Team]);
			m_RenderInfo.m_ColorFeet = g_GameClient.m_pSkins->GetColorV4(TeamFeetColors[m_Team]);
		}
		else
		{
			m_RenderInfo.m_ColorBody = g_GameClient.m_pSkins->GetColorV4(12895054);
			m_RenderInfo.m_ColorFeet = g_GameClient.m_pSkins->GetColorV4(12895054);
		}
	}
}

void CGameClient::CClientData::RefreshSkin()
{
	if(m_aTopperName[0] == 'x' || m_aTopperName[1] == '_')
		str_copy(m_aTopperName, "default", 64);
	if(m_aEyeName[0] == 'x' || m_aEyeName[1] == '_')
		str_copy(m_aEyeName, "default", 64);
	if(m_aHeadName[0] == 'x' || m_aHeadName[1] == '_')
		str_copy(m_aHeadName, "default", 64);
	if(m_aBodyName[0] == 'x' || m_aBodyName[1] == '_')
		str_copy(m_aBodyName, "default", 64);
	if(m_aFootName[0] == 'x' || m_aFootName[1] == '_')
		str_copy(m_aFootName, "default", 64);
	if(m_aHandName[0] == 'x' || m_aHandName[1] == '_')
		str_copy(m_aHandName, "default", 64);

	m_SkinInfo.m_ColorBody = g_GameClient.m_pSkins->GetColorV4(m_ColorBody);
	m_SkinInfo.m_ColorFeet = g_GameClient.m_pSkins->GetColorV4(m_ColorFeet);
	m_SkinInfo.m_ColorTopper = g_GameClient.m_pSkins->GetColorV4(m_ColorTopper);
	m_SkinInfo.m_ColorSkin = g_GameClient.m_pSkins->GetColorV4(m_ColorSkin);
	m_SkinInfo.m_IsBot = m_IsBot;
	m_SkinInfo.m_BloodColor = m_BloodColor;
	m_SkinInfo.m_Size = 64;

	m_TopperID = g_GameClient.m_pSkins->FindTopper(m_aTopperName);
	if(m_TopperID < 0)
	{
		m_TopperID = g_GameClient.m_pSkins->FindTopper("default");
		if(m_TopperID < 0)
			m_TopperID = 0;
	}

	m_EyeID = g_GameClient.m_pSkins->FindEye(m_aEyeName);
	if(m_EyeID < 0)
	{
		m_EyeID = g_GameClient.m_pSkins->FindEye("default");
		if(m_EyeID < 0)
			m_EyeID = 0;
	}

	m_HeadID = g_GameClient.m_pSkins->FindHead(m_aHeadName);
	if(m_HeadID < 0)
	{
		m_HeadID = g_GameClient.m_pSkins->FindHead("default");
		if(m_HeadID < 0)
			m_HeadID = 0;
	}

	m_BodyID = g_GameClient.m_pSkins->FindBody(m_aBodyName);
	if(m_BodyID < 0)
	{
		m_BodyID = g_GameClient.m_pSkins->FindBody("default");
		if(m_BodyID < 0)
			m_BodyID = 0;
	}

	m_FootID = g_GameClient.m_pSkins->FindFoot(m_aFootName);
	if(m_FootID < 0)
	{
		m_FootID = g_GameClient.m_pSkins->FindFoot("default");
		if(m_FootID < 0)
			m_FootID = 0;
	}

	m_HandID = g_GameClient.m_pSkins->FindHand(m_aHandName);
	if(m_HandID < 0)
	{
		m_HandID = g_GameClient.m_pSkins->FindHand("default");
		if(m_HandID < 0)
			m_HandID = 0;
	}

	m_SkinInfo.m_TopperTexture = g_GameClient.m_pSkins->GetTopper(m_TopperID)->m_Texture;
	m_SkinInfo.m_EyeTexture = g_GameClient.m_pSkins->GetEye(m_EyeID)->m_Texture;
	m_SkinInfo.m_HeadTexture = g_GameClient.m_pSkins->GetHead(m_HeadID)->m_Texture;
	m_SkinInfo.m_BodyTexture = g_GameClient.m_pSkins->GetBody(m_BodyID)->m_Texture;
	m_SkinInfo.m_HandTexture = g_GameClient.m_pSkins->GetHand(m_HandID)->m_Texture;
	m_SkinInfo.m_FootTexture = g_GameClient.m_pSkins->GetFoot(m_FootID)->m_Texture;
	UpdateRenderInfo();
}

void CGameClient::CClientData::Reset()
{
	m_PlatformUserID = 0;
	m_PlatformIdentityVerified = false;
	m_PlatformPlayedWithReported = false;
	m_aName[0] = 0;
	m_aClan[0] = 0;
	m_Country = -1;
	m_TopperID = 0;
	m_EyeID = 0;
	m_HeadID = 0;
	m_BodyID = 0;
	m_FootID = 0;
	m_HandID = 0;
	m_Team = 0;
	m_Angle = 0;
	m_Emoticon = 0;
	m_EmoticonStart = -1;
	m_Active = false;
	m_ChatIgnore = false;
	m_SkinInfo.m_TopperTexture = g_GameClient.m_pSkins->GetTopper(0)->m_Texture;
	m_SkinInfo.m_EyeTexture = g_GameClient.m_pSkins->GetEye(0)->m_Texture;
	m_SkinInfo.m_HeadTexture = g_GameClient.m_pSkins->GetHead(0)->m_Texture;
	m_SkinInfo.m_BodyTexture = g_GameClient.m_pSkins->GetBody(0)->m_Texture;
	m_SkinInfo.m_HandTexture = g_GameClient.m_pSkins->GetHand(0)->m_Texture;
	m_SkinInfo.m_FootTexture = g_GameClient.m_pSkins->GetFoot(0)->m_Texture;
	m_SkinInfo.m_ColorBody = vec4(1, 1, 1, 1);
	m_SkinInfo.m_ColorFeet = vec4(1, 1, 1, 1);
	m_SkinInfo.m_ColorTopper = vec4(1, 1, 1, 1);
	m_SkinInfo.m_ColorSkin = vec4(1, 1, 1, 1);
	m_SkinInfo.m_IsBot = false;
	m_SkinInfo.m_BloodColor = 0;
	UpdateRenderInfo();
}

void CGameClient::SendSwitchTeam(int Team)
{
	CNetMsg_Cl_SetTeam Msg;
	Msg.m_Team = Team;
	Client()->SendPackMsg(&Msg, MSGFLAG_VITAL);
}

void CGameClient::SendInfo(bool Start)
{
	if(Start)
	{
		CNetMsg_Cl_StartInfo Msg;
		Msg.m_IsBot = 0;
		Msg.m_pName = g_Config.m_PlayerName;
		Msg.m_pClan = g_Config.m_PlayerClan;
		Msg.m_Country = g_Config.m_PlayerCountry;
		Msg.m_pTopper = g_Config.m_PlayerTopper;
		Msg.m_pEye = g_Config.m_PlayerEye;
		Msg.m_pHead = g_Config.m_PlayerHead;
		Msg.m_pBody = g_Config.m_PlayerBody;
		Msg.m_pHand = g_Config.m_PlayerHand;
		Msg.m_pFoot = g_Config.m_PlayerFoot;
		Msg.m_ColorBody = g_Config.m_PlayerColorBody;
		Msg.m_ColorFeet = g_Config.m_PlayerColorFeet;
		Msg.m_ColorTopper = g_Config.m_PlayerColorTopper;
		Msg.m_ColorSkin = g_Config.m_PlayerColorSkin;
		Msg.m_BloodColor = g_Config.m_PlayerBloodColor;
		Msg.m_IsBot = 0;
		Msg.m_Language = g_Config.m_ClLanguagecode;
		Client()->SendPackMsg(&Msg, MSGFLAG_VITAL);
	}
	else
	{
		CNetMsg_Cl_ChangeInfo Msg;
		Msg.m_pName = g_Config.m_PlayerName;
		Msg.m_pClan = g_Config.m_PlayerClan;
		Msg.m_Country = g_Config.m_PlayerCountry;
		Msg.m_pTopper = g_Config.m_PlayerTopper;
		Msg.m_pEye = g_Config.m_PlayerEye;
		Msg.m_pHead = g_Config.m_PlayerHead;
		Msg.m_pBody = g_Config.m_PlayerBody;
		Msg.m_pHand = g_Config.m_PlayerHand;
		Msg.m_pFoot = g_Config.m_PlayerFoot;
		Msg.m_ColorBody = g_Config.m_PlayerColorBody;
		Msg.m_ColorFeet = g_Config.m_PlayerColorFeet;
		Msg.m_ColorTopper = g_Config.m_PlayerColorTopper;
		Msg.m_ColorSkin = g_Config.m_PlayerColorSkin;
		Msg.m_BloodColor = g_Config.m_PlayerBloodColor;
		Msg.m_IsBot = 0;
		Msg.m_Language = g_Config.m_ClLanguagecode;
		Client()->SendPackMsg(&Msg, MSGFLAG_VITAL);

		// activate timer to resend the info if it gets filtered
		if(!m_LastSendInfo || m_LastSendInfo + time_freq() * 5 < time_get())
			m_LastSendInfo = time_get();
	}
}

void CGameClient::SendKill(int ClientID)
{
	CNetMsg_Cl_Kill Msg;
	Client()->SendPackMsg(&Msg, MSGFLAG_VITAL);
}

void CGameClient::ConTeam(IConsole::IResult *pResult, void *pUserData)
{
	((CGameClient *)pUserData)->SendSwitchTeam(pResult->GetInteger(0));
}

void CGameClient::ConKill(IConsole::IResult *pResult, void *pUserData)
{
	((CGameClient *)pUserData)->SendKill(-1);
}

void CGameClient::ConReadyChange(IConsole::IResult *pResult, void *pUserData)
{
	CGameClient *pClient = (CGameClient *)pUserData;
	if(pClient->Client()->State() == IClient::STATE_ONLINE)
		pClient->m_pControls->m_Ready ^= 1;
}

void CGameClient::ConchainSpecialInfoupdate(IConsole::IResult *pResult,
											void *pUserData,
											IConsole::FCommandCallback pfnCallback,
											void *pCallbackUserData)
{
	pfnCallback(pResult, pCallbackUserData);
	if(pResult->NumArguments())
		((CGameClient *)pUserData)->SendInfo(false);
}

IGameClient *CreateGameClient()
{
	return &g_GameClient;
}

bool CGameClient::BuildingEnabled()
{
	if(m_Snap.m_pGameInfoObj)
	{
		int Flags = m_Snap.m_pGameInfoObj->m_GameFlags;

		if(Flags & GAMEFLAG_BUILD)
			return true;
	}

	return false;
}

bool CGameClient::Survival()
{
	if(m_Snap.m_pGameInfoObj)
	{
		int Flags = m_Snap.m_pGameInfoObj->m_GameFlags;

		if(Flags & GAMEFLAG_SURVIVAL)
			return true;
	}

	return false;
}

bool CGameClient::SurvivalAcid()
{
	if(m_Snap.m_pGameInfoObj)
	{
		int Flags = m_Snap.m_pGameInfoObj->m_GameFlags;

		if(m_Snap.m_pGameInfoObj->m_TimeLimit == 0)
			return false;

		if(Flags & GAMEFLAG_ACID)
			return true;
	}

	return false;
}

bool CGameClient::IsCoop()
{
	if(m_Snap.m_pGameInfoObj)
	{
		int Flags = m_Snap.m_pGameInfoObj->m_GameFlags;

		if(Flags & GAMEFLAG_COOP)
			return true;
	}

	return false;
}

bool CGameClient::IsLocalUndead()
{
	if(m_Snap.m_pGameInfoObj)
	{
		int Flags = m_Snap.m_pGameInfoObj->m_GameFlags;

		if(Flags & GAMEFLAG_INFECTION && CustomStuff()->m_LocalTeam == TEAM_BLUE)
			return true;
	}

	return false;
}

vec4 CGameClient::GetBloodColor(int ClientID)
{
	if(ClientID < 0 || ClientID >= MAX_CLIENTS)
		return vec4(1, 0, 0, 1);

	// return CustomStuff()->m_aPlayerInfo[ClientID].m_Color;
	return vec4(1, 0, 0, 1);
}

vec4 CGameClient::GetPlayerColor(int ClientID)
{
	if(ClientID < 0 || ClientID >= MAX_CHARACTERS)
		return vec4(1, 1, 1, 1);

	return CustomStuff()->m_aPlayerInfo[ClientID].m_Color;
}

const char *CGameClient::GetPlayerLabel(int ClientID, char *pBuf, int BufSize) const
{
	const char *pName = 0;
	if(ClientID >= 0 && ClientID < MAX_CLIENTS)
		pName = m_aClients[ClientID].m_aName;
	else if(ClientID >= MAX_CLIENTS && ClientID < MAX_CHARACTERS)
		pName = m_aNpcClients[ClientID - MAX_CLIENTS].m_aName;

	if(!pName || !pName[0])
	{
		if(BufSize > 0)
			pBuf[0] = 0;
		return pBuf;
	}

	if(g_Config.m_ClShowsocial || ClientID >= MAX_CLIENTS)
		return pName;

	str_format(pBuf, BufSize, "%d", ClientID);
	return pBuf;
}

void CGameClient::SanitizeSocialString(const char *pSrc, char *pDst, int DstSize) const
{
	if(!pSrc || DstSize <= 0)
		return;

	if(g_Config.m_ClShowsocial || !pSrc[0])
	{
		str_copy(pDst, pSrc ? pSrc : "", DstSize);
		return;
	}

	str_copy(pDst, pSrc, DstSize);
	for(int i = 0; i < MAX_CLIENTS; i++)
	{
		if(!m_aClients[i].m_aName[0])
			continue;

		char aLabel[32];
		GetPlayerLabel(i, aLabel, sizeof(aLabel));
		if(!aLabel[0])
			continue;

		const char *pFound = str_find(pDst, m_aClients[i].m_aName);
		while(pFound)
		{
			int Offset = (int)(pFound - pDst);
			int NameLen = str_length(m_aClients[i].m_aName);
			char aBuf[512];
			str_format(aBuf, sizeof(aBuf), "%.*s%s%s", Offset, pDst, aLabel, pDst + Offset + NameLen);
			str_copy(pDst, aBuf, DstSize);
			pFound = str_find(pDst, m_aClients[i].m_aName);
		}
	}
}

int CGameClient::EffectiveFilterChat() const
{
	if(g_Config.m_ClFilterchat == 0 && g_Config.m_ClShowChatFriends)
		return 1;
	return g_Config.m_ClFilterchat;
}

bool CGameClient::BuildingNear(vec2 Pos, float Range)
{
	if(!Client()->IsGameWorldActive())
		return true;

	int Num = Client()->SnapNumItems(IClient::SNAP_CURRENT);
	for(int i = 0; i < Num; i++)
	{
		IClient::CSnapItem Item;
		const void *pData = Client()->SnapGetItem(IClient::SNAP_CURRENT, i, &Item);

		if(Item.m_Type == NETOBJTYPE_BUILDING)
		{
			const struct CNetObj_Building *pBuilding = (const CNetObj_Building *)pData;
			vec2 Pos2 = vec2(pBuilding->m_X, pBuilding->m_Y);

			if(distance(Pos2, Pos) < Range)
				return true;
		}
		else if(Item.m_Type == NETOBJTYPE_TURRET)
		{
			const struct CNetObj_Turret *pBuilding = (const CNetObj_Turret *)pData;
			vec2 Pos2 = vec2(pBuilding->m_X, pBuilding->m_Y);

			if(distance(Pos2, Pos) < Range)
				return true;
		}
		else if(Item.m_Type == NETOBJTYPE_POWERUPPER)
		{
			const struct CNetObj_Powerupper *pBuilding = (const CNetObj_Powerupper *)pData;
			vec2 Pos2 = vec2(pBuilding->m_X, pBuilding->m_Y);

			if(distance(Pos2, Pos) < Range)
				return true;
		}
		else if(Item.m_Type == NETOBJTYPE_SHOP)
		{
			const struct CNetObj_Shop *pBuilding = (const CNetObj_Shop *)pData;
			vec2 Pos2 = vec2(pBuilding->m_X, pBuilding->m_Y);

			if(distance(Pos2, Pos) < Range)
				return true;
		}
	}

	return false;
}
