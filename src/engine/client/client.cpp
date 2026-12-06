

#include <new>
#include <vector>

#include <stdlib.h> // qsort
#include <stdarg.h>

#include <base/math.h>
#include <base/system.h>

#include <engine/client.h>
#include <engine/config.h>
#include <engine/console.h>
#include <engine/editor.h>
#include <engine/engine.h>
#include <engine/graphics.h>
#include <engine/input.h>
#include <engine/keys.h>
#include <engine/listen_server.h>
#include <engine/map.h>
#include <engine/masterserver.h>
#include <engine/platform_services.h>
#include <engine/platform_auth.h>
#include <engine/platform_events.h>
#include <engine/serverbrowser.h>
#include <engine/sound.h>
#include <engine/gamepad.h>
#include <engine/storage.h>
#include <engine/textrender.h>

#include <engine/shared/config.h>
#include <engine/shared/compression.h>
#include <engine/shared/datafile.h>
#include <engine/shared/demo.h>
#include <engine/shared/filecollection.h>
#include <engine/shared/mapchecker.h>
#include <engine/shared/network.h>
#include <engine/shared/packer.h>
#include <engine/shared/protocol.h>
#include <engine/shared/ringbuffer.h>
#include <engine/shared/snapshot.h>

#include <game/version.h>

#include <mastersrv/mastersrv.h>
#include <versionsrv/versionsrv.h>

#include "friends.h"
#include "serverbrowser.h"
#include "video.h"
#include "client.h"

#if defined(CONF_FAMILY_WINDOWS)
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0601
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

#include <SDL3/SDL.h>
#if defined(CONF_FAMILY_WINDOWS)
#include <SDL3/SDL_main.h>
#endif

namespace
{
bool IsSafePlatformJoinAddress(const char *pAddress)
{
	const int Length = str_length(pAddress);
	if(Length <= 0 || Length >= 256)
		return false;
	for(int i = 0; i < Length; i++)
	{
		const char c = pAddress[i];
		if(!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '.' || c == '-' ||
			 c == '_' || c == ':' || c == '[' || c == ']'))
			return false;
	}
	return true;
}

bool IsLoopbackAddress(const NETADDR &Address)
{
	if((Address.type & NETTYPE_IPV4) && Address.ip[0] == 127)
		return true;
	if(Address.type & NETTYPE_IPV6)
	{
		for(int i = 0; i < 15; i++)
			if(Address.ip[i] != 0)
				return false;
		return Address.ip[15] == 1;
	}
	return false;
}
} // namespace

void CGraph::Init(float Min, float Max)
{
	m_Min = Min;
	m_Max = Max;
	m_Index = 0;
}

void CGraph::ScaleMax()
{
	int i = 0;
	m_Max = 0;
	for(i = 0; i < MAX_VALUES; i++)
	{
		if(m_aValues[i] > m_Max)
			m_Max = m_aValues[i];
	}
}

void CGraph::ScaleMin()
{
	int i = 0;
	m_Min = m_Max;
	for(i = 0; i < MAX_VALUES; i++)
	{
		if(m_aValues[i] < m_Min)
			m_Min = m_aValues[i];
	}
}

void CGraph::Add(float v, float r, float g, float b)
{
	m_Index = (m_Index + 1) & (MAX_VALUES - 1);
	m_aValues[m_Index] = v;
	m_aColors[m_Index][0] = r;
	m_aColors[m_Index][1] = g;
	m_aColors[m_Index][2] = b;
}

void CGraph::Render(IGraphics *pGraphics, int Font, float x, float y, float w, float h, const char *pDescription)
{
	// m_pGraphics->BlendNormal();

	pGraphics->TextureClear();

	pGraphics->QuadsBegin();
	pGraphics->SetColor(0, 0, 0, 0.75f);
	IGraphics::CQuadItem QuadItem(x, y, w, h);
	pGraphics->QuadsDrawTL(&QuadItem, 1);
	pGraphics->QuadsEnd();

	pGraphics->LinesBegin();
	pGraphics->SetColor(0.95f, 0.95f, 0.95f, 1.00f);
	IGraphics::CLineItem LineItem(x, y + h / 2, x + w, y + h / 2);
	pGraphics->LinesDraw(&LineItem, 1);
	pGraphics->SetColor(0.5f, 0.5f, 0.5f, 0.75f);
	IGraphics::CLineItem Array[2] = {IGraphics::CLineItem(x, y + (h * 3) / 4, x + w, y + (h * 3) / 4),
									 IGraphics::CLineItem(x, y + h / 4, x + w, y + h / 4)};
	pGraphics->LinesDraw(Array, 2);
	const float Range = (m_Max > m_Min) ? (m_Max - m_Min) : 1.0f;
	for(int i = 1; i < MAX_VALUES; i++)
	{
		float a0 = (i - 1) / (float)MAX_VALUES;
		float a1 = i / (float)MAX_VALUES;
		int i0 = (m_Index + i - 1) & (MAX_VALUES - 1);
		int i1 = (m_Index + i) & (MAX_VALUES - 1);

		float v0 = (m_aValues[i0] - m_Min) / Range;
		float v1 = (m_aValues[i1] - m_Min) / Range;

		IGraphics::CColorVertex Array[2] = {
			IGraphics::CColorVertex(0, m_aColors[i0][0], m_aColors[i0][1], m_aColors[i0][2], 0.75f),
			IGraphics::CColorVertex(1, m_aColors[i1][0], m_aColors[i1][1], m_aColors[i1][2], 0.75f)};
		pGraphics->SetColorVertex(Array, 2);
		IGraphics::CLineItem LineItem(x + a0 * w, y + h - v0 * h, x + a1 * w, y + h - v1 * h);
		pGraphics->LinesDraw(&LineItem, 1);
	}
	pGraphics->LinesEnd();

	pGraphics->TextureSet(Font);
	pGraphics->QuadsBegin();
	pGraphics->QuadsText(x + 2, y + h - 16, 16, pDescription);

	char aBuf[32];
	str_format(aBuf, sizeof(aBuf), "%.2f", m_Max);
	pGraphics->QuadsText(x + w - 8 * str_length(aBuf) - 8, y + 2, 16, aBuf);

	str_format(aBuf, sizeof(aBuf), "%.2f", m_Min);
	pGraphics->QuadsText(x + w - 8 * str_length(aBuf) - 8, y + h - 16, 16, aBuf);
	pGraphics->QuadsEnd();
}

void CSmoothTime::Init(int64 Target)
{
	m_Snap = time_get();
	m_Current = Target;
	m_Target = Target;
	m_aAdjustSpeed[0] = 0.3f;
	m_aAdjustSpeed[1] = 0.3f;
	m_Graph.Init(0.0f, 0.5f);
	m_SpikeCounter = 0;
	m_BadnessScore = -100;
}

void CSmoothTime::SetAdjustSpeed(int Direction, float Value)
{
	m_aAdjustSpeed[Direction] = Value;
}

int64 CSmoothTime::Get(int64 Now)
{
	int64 c = m_Current + (Now - m_Snap);
	int64 t = m_Target + (Now - m_Snap);

	// it's faster to adjust upward instead of downward
	// we might need to adjust these abit

	float AdjustSpeed = m_aAdjustSpeed[0];
	if(t > c)
		AdjustSpeed = m_aAdjustSpeed[1];

	float a = ((Now - m_Snap) / (float)time_freq()) * AdjustSpeed;
	if(a > 1.0f)
		a = 1.0f;

	int64 r = c + (int64)((t - c) * a);

	m_Graph.Add(a + 0.5f, 1, 1, 1);

	return r;
}

void CSmoothTime::UpdateInt(int64 Target)
{
	int64 Now = time_get();
	m_Current = Get(Now);
	m_Snap = Now;
	m_Target = Target;
}

void CSmoothTime::Update(CGraph *pGraph, int64 Target, int TimeLeft, int AdjustDirection)
{
	int UpdateTimer = 1;

	if(TimeLeft < 0)
	{
		int IsSpike = 0;
		if(TimeLeft < -50)
		{
			IsSpike = 1;

			m_SpikeCounter += 5;
			if(m_SpikeCounter > 50)
				m_SpikeCounter = 50;
		}

		if(IsSpike && m_SpikeCounter < 15)
		{
			// ignore this ping spike
			UpdateTimer = 0;
			pGraph->Add(TimeLeft, 1, 1, 0);
			m_BadnessScore += 10;
		}
		else
		{
			pGraph->Add(TimeLeft, 1, 0, 0);
			m_BadnessScore += 50;
			if(m_aAdjustSpeed[AdjustDirection] < 30.0f)
				m_aAdjustSpeed[AdjustDirection] *= 2.0f;
		}
	}
	else
	{
		if(m_SpikeCounter)
			m_SpikeCounter--;

		pGraph->Add(TimeLeft, 0, 1, 0);

		m_aAdjustSpeed[AdjustDirection] *= 0.95f;
		if(m_aAdjustSpeed[AdjustDirection] < 2.0f)
			m_aAdjustSpeed[AdjustDirection] = 2.0f;
	}

	if(UpdateTimer)
		UpdateInt(Target);

	m_BadnessScore -= 1 + m_BadnessScore / 100;
}

CClient::CClient() : m_DemoPlayer(&m_SnapshotDelta), m_DemoRecorder(&m_SnapshotDelta)
{
	m_Loaded = false;
	m_pEditor = 0;
	m_pInput = 0;
	m_pGraphics = 0;
	m_pSound = 0;
	m_pGamepad = 0;
	m_pGameClient = 0;
	m_pMap = 0;
	m_pConsole = 0;
	m_pPlatformServices = 0;
	m_PlatformAuthResponsePending = false;
	m_PlatformAuthPolicy = 0;
	m_PlatformAuthRelayRequired = false;
	m_NextPlatformPresenceUpdate = 0;
	m_pListenServer = 0;
	mem_zero(&m_SteamHostStatus, sizeof(m_SteamHostStatus));
	m_SteamHostStatusStartTime = 0;
	mem_zero(&m_ConnectionAsyncStatus, sizeof(m_ConnectionAsyncStatus));
#if defined(CONF_STEAM_LISTEN_SERVER)
	m_pListenServer = CreateListenServerRuntime();
#endif

	m_RenderFrameTime = 0.0001f;
	m_RenderFrameTimeLow = 1.0f;
	m_RenderFrameTimeHigh = 0.0f;
	m_RenderFrames = 0;
	m_LastRenderTime = time_get();

	m_GameTickSpeed = SERVER_TICK_SPEED;
	m_MouseIsFree = false;

	m_SnapCrcErrors = 0;
	m_AutoScreenshotRecycle = false;
	m_PendingScreenshotContextCount = 0;
	mem_zero(m_aPendingScreenshotContexts, sizeof(m_aPendingScreenshotContexts));
	m_EditorActive = false;
	m_VideoFps = 30;
	m_VideoFinished = false;

	m_AckGameTick = -1;
	m_CurrentRecvTick = 0;
	m_RconAuthed = 0;

	// version-checking
	m_aVersionStr[0] = '0';
	m_aVersionStr[1] = 0;

	// pinging
	m_PingStartTime = 0;

	//
	m_aCurrentMap[0] = 0;
	m_CurrentMapCrc = 0;

	//
	m_aCmdConnect[0] = 0;

	// map download
	m_aMapdownloadFilename[0] = 0;
	m_aMapdownloadName[0] = 0;
	m_MapdownloadFile = 0;
	m_MapdownloadChunk = 0;
	m_MapdownloadCrc = 0;
	m_MapdownloadAmount = -1;
	m_MapdownloadTotalsize = -1;

	m_CurrentServerInfoRequestTime = -1;

	m_CurrentInput = 0;

	m_State = IClient::STATE_OFFLINE;
	m_aServerAddressStr[0] = 0;

	mem_zero(m_aSnapshots, sizeof(m_aSnapshots));
	m_SnapshotStorage.Init();
	m_RecivedSnapshots = 0;

	m_VersionInfo.m_State = CVersionInfo::STATE_INIT;
}

// ----- send functions -----
int CClient::SendMsg(CMsgPacker *pMsg, int Flags)
{
	return SendMsgEx(pMsg, Flags, false);
}

int CClient::SendMsgEx(CMsgPacker *pMsg, int Flags, bool System)
{
	CNetChunk Packet;

	if(State() == IClient::STATE_OFFLINE)
		return 0;

	mem_zero(&Packet, sizeof(CNetChunk));

	// The system flag is part of the encoded message ID. Repack the complete
	// variable-length header instead of shifting its first byte in place: IDs
	// 32 and above need another varint byte and otherwise decode as negative.
	CMsgPacker WireMsg((pMsg->MsgID() << 1) | (System ? 1 : 0));
	const int HeaderSize = pMsg->HeaderSize();
	WireMsg.AddRaw(pMsg->Data() + HeaderSize, pMsg->Size() - HeaderSize);
	if(WireMsg.Error())
		return -1;

	Packet.m_ClientID = 0;
	Packet.m_pData = WireMsg.Data();
	Packet.m_DataSize = WireMsg.Size();

	if(Flags & MSGFLAG_VITAL)
		Packet.m_Flags |= NETSENDFLAG_VITAL;
	if(Flags & MSGFLAG_FLUSH)
		Packet.m_Flags |= NETSENDFLAG_FLUSH;

	if(Flags & MSGFLAG_RECORD)
	{
		if(m_DemoRecorder.IsRecording())
			m_DemoRecorder.RecordMessage(Packet.m_pData, Packet.m_DataSize);
	}

	if(!(Flags & MSGFLAG_NOSEND))
		m_NetClient.Send(&Packet);
	return 0;
}

void CClient::SendInfo()
{
	CMsgPacker Msg(NETMSG_INFO);
	Msg.AddString(GameClient()->NetVersion(), 128);
	Msg.AddString(g_Config.m_Password, 128);
	SendMsgEx(&Msg, MSGFLAG_VITAL | MSGFLAG_FLUSH);
}

void CClient::SendPlatformAuth(int Policy, bool RelayRequired)
{
	const bool SteamAvailable =
		m_pPlatformServices && m_pPlatformServices->Available() && m_pPlatformServices->LocalUserID() != 0;
	const bool Loopback = IsLoopbackAddress(m_ServerAddress);
	const bool LocalListenHost = PlatformClientUsesLocalHostIdentity(
		m_pListenServer && m_pListenServer->Running(), Loopback, SteamAvailable);
	const bool UseSteamIdentity =
		LocalListenHost || PlatformClientUsesSteamIdentity(Policy, RelayRequired, Loopback, SteamAvailable);
	if(!UseSteamIdentity && m_pPlatformServices)
		m_pPlatformServices->CancelAuthSessionTicket();
	unsigned char aTicket[2048];
	int TicketSize =
		UseSteamIdentity && !LocalListenHost ? m_pPlatformServices->GetAuthSessionTicket(aTicket, sizeof(aTicket)) : 0;
	if(TicketSize < 0)
	{
		m_PlatformAuthResponsePending = true;
		m_PlatformAuthPolicy = Policy;
		m_PlatformAuthRelayRequired = RelayRequired;
		return;
	}
	m_PlatformAuthResponsePending = false;
	if(TicketSize > (int)sizeof(aTicket))
		TicketSize = 0;
	CMsgPacker Auth(NETMSG_PLATFORM_AUTH);
	char aSteamID[32];
	Auth.AddInt(UseSteamIdentity ? PLATFORM_IDENTITY_STEAM : PLATFORM_IDENTITY_ANONYMOUS);
	str_format(aSteamID, sizeof(aSteamID), "%llu", UseSteamIdentity ? m_pPlatformServices->LocalUserID() : 0);
	Auth.AddString(aSteamID, sizeof(aSteamID));
	Auth.AddString(g_Config.m_ClModHash, sizeof(g_Config.m_ClModHash));
	Auth.AddString(g_Config.m_ClModIds, sizeof(g_Config.m_ClModIds));
	Auth.AddInt(TicketSize);
	if(TicketSize)
		Auth.AddRaw(aTicket, TicketSize);
	SendMsgEx(&Auth, MSGFLAG_VITAL | MSGFLAG_FLUSH);
	if(RelayRequired && !UseSteamIdentity)
		m_pConsole->Print(IConsole::OUTPUT_LEVEL_STANDARD, "steam", "This Relay room requires a Steam identity");
}

void CClient::SendEnterGame()
{
	CMsgPacker Msg(NETMSG_ENTERGAME);
	SendMsgEx(&Msg, MSGFLAG_VITAL | MSGFLAG_FLUSH);
}

void CClient::SendReady()
{
	CMsgPacker Msg(NETMSG_READY);
	SendMsgEx(&Msg, MSGFLAG_VITAL | MSGFLAG_FLUSH);
}

void CClient::RconAuth(const char *pName, const char *pPassword)
{
	if(RconAuthed())
		return;

	CMsgPacker Msg(NETMSG_RCON_AUTH);
	Msg.AddString(pName, 32);
	Msg.AddString(pPassword, 32);
	Msg.AddInt(1);
	SendMsgEx(&Msg, MSGFLAG_VITAL);
}

void CClient::Rcon(const char *pCmd)
{
	CMsgPacker Msg(NETMSG_RCON_CMD);
	Msg.AddString(pCmd, 256);
	SendMsgEx(&Msg, MSGFLAG_VITAL);
}

bool CClient::ConnectionProblems()
{
	return m_NetClient.GotProblems() != 0;
}

int CClient::GetInputtimeMarginStabilityScore()
{
	return m_PredictedTime.GetStabilityScore();
}

void CClient::DirectInput(int *pInput, int Size)
{
	int i;
	CMsgPacker Msg(NETMSG_INPUT);
	Msg.AddInt(m_AckGameTick);
	Msg.AddInt(m_PredTick);
	Msg.AddInt(Size);

	for(i = 0; i < Size / 4; i++)
		Msg.AddInt(pInput[i]);

	SendMsgEx(&Msg, 0);
}

void CClient::SendInput()
{
	int64 Now = time_get();

	if(m_PredTick <= 0)
		return;

	// fetch input
	int Size = GameClient()->OnSnapInput(m_aInputs[m_CurrentInput].m_aData);

	if(!Size)
		return;

	// pack input
	CMsgPacker Msg(NETMSG_INPUT);
	Msg.AddInt(m_AckGameTick);
	Msg.AddInt(m_PredTick);
	Msg.AddInt(Size);

	m_aInputs[m_CurrentInput].m_Tick = m_PredTick;
	m_aInputs[m_CurrentInput].m_PredictedTime = m_PredictedTime.Get(Now);
	m_aInputs[m_CurrentInput].m_Time = Now;

	// pack it
	for(int i = 0; i < Size / 4; i++)
		Msg.AddInt(m_aInputs[m_CurrentInput].m_aData[i]);

	m_CurrentInput++;
	m_CurrentInput %= 200;

	SendMsgEx(&Msg, MSGFLAG_FLUSH);
}

const char *CClient::LatestVersion()
{
	return m_aVersionStr;
}

// TODO: OPT: do this alot smarter!
int *CClient::GetInput(int Tick)
{
	int Best = -1;
	for(int i = 0; i < 200; i++)
	{
		if(m_aInputs[i].m_Tick <= Tick && (Best == -1 || m_aInputs[Best].m_Tick < m_aInputs[i].m_Tick))
			Best = i;
	}

	if(Best != -1)
		return (int *)m_aInputs[Best].m_aData;
	return 0;
}

// ------ state handling -----
void CClient::SetState(int s)
{
	if(m_State == IClient::STATE_QUITING)
		return;

	int Old = m_State;
	if(g_Config.m_Debug)
	{
		char aBuf[128];
		str_format(aBuf, sizeof(aBuf), "state change. last=%d current=%d", m_State, s);
		m_pConsole->Print(IConsole::OUTPUT_LEVEL_DEBUG, "client", aBuf);
	}
	m_State = s;
	if(m_pInput)
		m_pInput->SetGamepadActionSet(
			s == IClient::STATE_ONLINE
				? PLATFORM_INPUT_GAME
				: (s == IClient::STATE_DEMOPLAYBACK ? PLATFORM_INPUT_SPECTATOR : PLATFORM_INPUT_MENU));
	if(m_pPlatformServices && m_pPlatformServices->Available())
	{
		CPlatformPresence Presence;
		mem_zero(&Presence, sizeof(Presence));
		Presence.m_State = PLATFORM_PRESENCE_MENU;
		if(s == IClient::STATE_CONNECTING || s == IClient::STATE_LOADING)
			Presence.m_State = PLATFORM_PRESENCE_LOADING;
		else if(s == IClient::STATE_ONLINE)
		{
			Presence.m_State = PLATFORM_PRESENCE_PLAYING;
			Presence.m_ConnectVerified = IsSafePlatformJoinAddress(m_aServerAddressStr);
			str_copy(Presence.m_aConnect, m_aServerAddressStr, sizeof(Presence.m_aConnect));
		}
		else if(s == IClient::STATE_DEMOPLAYBACK)
			Presence.m_State = PLATFORM_PRESENCE_REPLAY;
		m_pPlatformServices->SetRichPresence(Presence);
		m_pPlatformServices->SetTimelineMode(s == IClient::STATE_ONLINE			? PLATFORM_TIMELINE_PLAYING
											 : s == IClient::STATE_DEMOPLAYBACK ? PLATFORM_TIMELINE_REPLAY
											 : (s == IClient::STATE_CONNECTING || s == IClient::STATE_LOADING)
												 ? PLATFORM_TIMELINE_LOADING
												 : PLATFORM_TIMELINE_MENU,
											 "");
	}
	if(Old != s)
		GameClient()->OnStateChange(m_State, Old);
}

bool CClient::Loaded()
{
	return m_Loaded;
}

void CClient::LoadReady()
{
	m_Loaded = true;
}

// called when the map is loaded and we should init for a new round
void CClient::OnEnterGame()
{
	// reset input
	int i;
	for(i = 0; i < 200; i++)
		m_aInputs[i].m_Tick = -1;
	m_CurrentInput = 0;

	// reset snapshots
	m_aSnapshots[SNAP_CURRENT] = 0;
	m_aSnapshots[SNAP_PREV] = 0;
	m_SnapshotStorage.PurgeAll();
	m_RecivedSnapshots = 0;
	m_SnapshotParts = 0;
	m_PredTick = 0;
	m_CurrentRecvTick = 0;
	m_CurGameTick = 0;
	m_PrevGameTick = 0;
}

void CClient::EnterGame()
{
	if(State() == IClient::STATE_DEMOPLAYBACK)
		return;

	// now we will wait for two snapshots
	// to finish the connection
	SendEnterGame();
	OnEnterGame();
}

void CClient::Connect(const char *pAddress)
{
	char aConnectAddress[sizeof(m_aServerAddressStr)];
	str_copy(aConnectAddress, pAddress, sizeof(aConnectAddress));
	mem_zero(&m_ConnectionAsyncStatus, sizeof(m_ConnectionAsyncStatus));
	m_ConnectionAsyncStatus.m_State = CLIENT_ASYNC_WORKING;
	m_ConnectionAsyncStatus.m_Stage = CLIENT_STAGE_CONNECTING;
	char aBuf[512];
	int Port = 8303;

	// Joining a new endpoint may happen immediately after entering its Steam
	// game Lobby. Keep that Lobby while resetting the network connection.
	DisconnectWithReason(0);

	str_copy(m_aServerAddressStr, aConnectAddress, sizeof(m_aServerAddressStr));

	str_format(aBuf, sizeof(aBuf), "connecting to '%s'", m_aServerAddressStr);
	m_pConsole->Print(IConsole::OUTPUT_LEVEL_STANDARD, "client", aBuf);
	if(str_comp_num(m_aServerAddressStr, "steam:", 6) == 0)
	{
		NETADDR SteamAddr;
		unsigned long long SteamID = 0;
		if(net_addr_from_str(&SteamAddr, m_aServerAddressStr) == 0)
			for(int i = 0; i < 8; i++)
				SteamID |= (unsigned long long)SteamAddr.ip[i] << (i * 8);
		if(!SteamID || !m_pPlatformServices || !m_pPlatformServices->RelayTransport() ||
		   m_NetClient.ConnectSteam(SteamID, m_pPlatformServices->RelayTransport()) != 0)
		{
			m_pConsole->Print(IConsole::OUTPUT_LEVEL_STANDARD, "steam", "Unable to connect to Steam Relay host");
			SetState(IClient::STATE_OFFLINE);
			return;
		}
		mem_zero(&m_ServerAddress, sizeof(m_ServerAddress));
		m_ServerAddress.type = NETTYPE_STEAM;
		m_RconAuthed = 0;
		SetState(IClient::STATE_CONNECTING);
		return;
	}

	ServerInfoRequest();

	if(net_host_lookup(m_aServerAddressStr, &m_ServerAddress, m_NetClient.NetType()) != 0)
	{
		char aBufMsg[256];
		str_format(aBufMsg, sizeof(aBufMsg), "could not find the address of %s, connecting to localhost", aBuf);
		m_pConsole->Print(IConsole::OUTPUT_LEVEL_STANDARD, "client", aBufMsg);
		net_host_lookup("localhost", &m_ServerAddress, m_NetClient.NetType());
	}

	m_RconAuthed = 0;
	if(m_ServerAddress.port == 0)
		m_ServerAddress.port = Port;
	m_NetClient.Connect(&m_ServerAddress);
	SetState(IClient::STATE_CONNECTING);

	if(m_DemoRecorder.IsRecording())
		DemoRecorder_Stop();

	m_InputtimeMarginGraph.Init(-150.0f, 150.0f);
	m_GametimeMarginGraph.Init(-150.0f, 150.0f);
}

void CClient::DisconnectWithReason(const char *pReason)
{
	char aBuf[512];
	str_format(aBuf, sizeof(aBuf), "disconnecting. reason='%s'", pReason ? pReason : "unknown");
	m_pConsole->Print(IConsole::OUTPUT_LEVEL_STANDARD, "client", aBuf);

	// stop demo playback and recorder
	m_DemoPlayer.Stop();
	DemoRecorder_Stop();
	VideoStop();

	//
	m_RconAuthed = 0;
	m_PlatformAuthResponsePending = false;
	if(m_pPlatformServices)
		m_pPlatformServices->CancelAuthSessionTicket();
	m_UseTempRconCommands = 0;
	m_pConsole->DeregisterTempAll();
	m_NetClient.Disconnect(pReason);
	SetState(IClient::STATE_OFFLINE);
	m_pMap->Unload();

	// disable all downloads
	m_MapdownloadChunk = 0;
	if(m_MapdownloadFile)
		io_close(m_MapdownloadFile);
	m_MapdownloadFile = 0;
	m_MapdownloadCrc = 0;
	m_MapdownloadTotalsize = -1;
	m_MapdownloadAmount = 0;

	// clear the current server info
	mem_zero(&m_CurrentServerInfo, sizeof(m_CurrentServerInfo));
	mem_zero(&m_ServerAddress, sizeof(m_ServerAddress));

	// clear snapshots
	m_aSnapshots[SNAP_CURRENT] = 0;
	m_aSnapshots[SNAP_PREV] = 0;
	m_RecivedSnapshots = 0;
}

void CClient::Disconnect()
{
	DisconnectWithReason(0);
	// The persistent party is deliberately untouched.
	if(m_pPlatformServices)
		m_pPlatformServices->LeaveGameLobby();
}

void CClient::GetServerInfo(CServerInfo *pServerInfo)
{
	mem_copy(pServerInfo, &m_CurrentServerInfo, sizeof(m_CurrentServerInfo));
}

void CClient::GetServerAddress(NETADDR *pAddress) const
{
	mem_copy(pAddress, &m_ServerAddress, sizeof(m_ServerAddress));
}

const char *CClient::GetConnectAddress() const
{
	return m_aServerAddressStr;
}

void CClient::ServerInfoRequest()
{
	mem_zero(&m_CurrentServerInfo, sizeof(m_CurrentServerInfo));
	m_CurrentServerInfoRequestTime = 0;
}

int CClient::LoadData()
{
	m_DebugFont = Graphics()->LoadTexture(
		"debug_font.png", IStorage::TYPE_ALL, CImageInfo::FORMAT_AUTO, IGraphics::TEXLOAD_NORESAMPLE);
	if(m_DebugFont <= 0)
	{
		dbg_msg("startup", "required resource failed to load: debug_font.png");
		return 0;
	}
	return 1;
}

// ---

void *CClient::SnapGetItem(int SnapID, int Index, CSnapItem *pItem)
{
	CSnapshotItem *i;
	dbg_assert(SnapID >= 0 && SnapID < NUM_SNAPSHOT_TYPES, "invalid SnapID");
	i = m_aSnapshots[SnapID]->m_pAltSnap->GetItem(Index);
	pItem->m_DataSize = m_aSnapshots[SnapID]->m_pAltSnap->GetItemSize(Index);
	pItem->m_Type = i->Type();
	pItem->m_ID = i->ID();
	return (void *)i->Data();
}

void CClient::SnapInvalidateItem(int SnapID, int Index)
{
	CSnapshotItem *i;
	dbg_assert(SnapID >= 0 && SnapID < NUM_SNAPSHOT_TYPES, "invalid SnapID");
	i = m_aSnapshots[SnapID]->m_pAltSnap->GetItem(Index);
	if(i)
	{
		if((char *)i < (char *)m_aSnapshots[SnapID]->m_pAltSnap ||
		   (char *)i > (char *)m_aSnapshots[SnapID]->m_pAltSnap + m_aSnapshots[SnapID]->m_SnapSize)
			m_pConsole->Print(IConsole::OUTPUT_LEVEL_DEBUG, "client", "snap invalidate problem");
		if((char *)i >= (char *)m_aSnapshots[SnapID]->m_pSnap &&
		   (char *)i < (char *)m_aSnapshots[SnapID]->m_pSnap + m_aSnapshots[SnapID]->m_SnapSize)
			m_pConsole->Print(IConsole::OUTPUT_LEVEL_DEBUG, "client", "snap invalidate problem");
		i->m_TypeAndID = -1;
	}
}

void *CClient::SnapFindItem(int SnapID, int Type, int ID)
{
	// TODO: linear search. should be fixed.
	int i;

	if(!m_aSnapshots[SnapID])
		return 0x0;

	for(i = 0; i < m_aSnapshots[SnapID]->m_pSnap->NumItems(); i++)
	{
		CSnapshotItem *pItem = m_aSnapshots[SnapID]->m_pAltSnap->GetItem(i);
		if(pItem->Type() == Type && pItem->ID() == ID)
			return (void *)pItem->Data();
	}
	return 0x0;
}

int CClient::SnapNumItems(int SnapID)
{
	dbg_assert(SnapID >= 0 && SnapID < NUM_SNAPSHOT_TYPES, "invalid SnapID");
	if(!m_aSnapshots[SnapID])
		return 0;
	return m_aSnapshots[SnapID]->m_pSnap->NumItems();
}

void CClient::SnapSetStaticsize(int ItemType, int Size)
{
	m_SnapshotDelta.SetStaticsize(ItemType, Size);
}

void CClient::DebugRender()
{
	static NETSTATS Prev, Current;
	static int64 LastSnap = 0;
	static float FrameTimeAvg = 0;
	int64 Now = time_get();
	char aBuffer[512];

	if(!g_Config.m_Debug)
		return;

	// m_pGraphics->BlendNormal();
	Graphics()->TextureSet(m_DebugFont);
	Graphics()->MapScreen(0, 0, Graphics()->ScreenWidth(), Graphics()->ScreenHeight());
	Graphics()->QuadsBegin();

	if(time_get() - LastSnap > time_freq())
	{
		LastSnap = time_get();
		Prev = Current;
		net_stats(&Current);
	}

	/*
		eth = 14
		ip = 20
		udp = 8
		total = 42
	*/
	FrameTimeAvg = FrameTimeAvg * 0.9f + m_RenderFrameTime * 0.1f;
	str_format(aBuffer,
			   sizeof(aBuffer),
			   "ticks: %8d %8d mem %dk %d gfxmem: %dk fps: %3d",
			   m_CurGameTick,
			   m_PredTick,
			   mem_stats()->allocated / 1024,
			   mem_stats()->total_allocations,
			   Graphics()->MemoryUsage() / 1024,
			   (int)(1.0f / FrameTimeAvg + 0.5f));
	Graphics()->QuadsText(2, 2, 16, aBuffer);

	{
		int SendPackets = (Current.sent_packets - Prev.sent_packets);
		int SendBytes = (Current.sent_bytes - Prev.sent_bytes);
		int SendTotal = SendBytes + SendPackets * 42;
		int RecvPackets = (Current.recv_packets - Prev.recv_packets);
		int RecvBytes = (Current.recv_bytes - Prev.recv_bytes);
		int RecvTotal = RecvBytes + RecvPackets * 42;

		if(!SendPackets)
			SendPackets++;
		if(!RecvPackets)
			RecvPackets++;
		str_format(aBuffer,
				   sizeof(aBuffer),
				   "send: %3d %5d+%4d=%5d (%3d kbps) avg: %5d\nrecv: %3d %5d+%4d=%5d (%3d kbps) avg: %5d",
				   SendPackets,
				   SendBytes,
				   SendPackets * 42,
				   SendTotal,
				   (SendTotal * 8) / 1024,
				   SendBytes / SendPackets,
				   RecvPackets,
				   RecvBytes,
				   RecvPackets * 42,
				   RecvTotal,
				   (RecvTotal * 8) / 1024,
				   RecvBytes / RecvPackets);
		Graphics()->QuadsText(2, 14, 16, aBuffer);
	}

	// render rates
	{
		int y = 0;
		int i;
		for(i = 0; i < 256; i++)
		{
			if(m_SnapshotDelta.GetDataRate(i))
			{
				const int Updates = max(1, m_SnapshotDelta.GetDataUpdates(i));
				str_format(aBuffer,
						   sizeof(aBuffer),
						   "%4d %20s: %8d %8d %8d",
						   i,
						   GameClient()->GetItemName(i),
						   m_SnapshotDelta.GetDataRate(i) / 8,
						   m_SnapshotDelta.GetDataUpdates(i),
						   (m_SnapshotDelta.GetDataRate(i) / Updates) / 8);
				Graphics()->QuadsText(2, 100 + y * 12, 16, aBuffer);
				y++;
			}
		}
	}

	str_format(aBuffer,
			   sizeof(aBuffer),
			   "pred: %d ms",
			   (int)((m_PredictedTime.Get(Now) - m_GameTime.Get(Now)) * 1000 / (float)time_freq()));
	Graphics()->QuadsText(2, 70, 16, aBuffer);
	Graphics()->QuadsEnd();

	// render graphs
	if(g_Config.m_DbgGraphs)
	{
		// Graphics()->MapScreen(0,0,400.0f,300.0f);
		float w = Graphics()->ScreenWidth() / 4.0f;
		float h = Graphics()->ScreenHeight() / 6.0f;
		float sp = Graphics()->ScreenWidth() / 100.0f;
		float x = Graphics()->ScreenWidth() - w - sp;

		m_FpsGraph.ScaleMax();
		m_FpsGraph.ScaleMin();
		m_FpsGraph.Render(Graphics(), m_DebugFont, x, sp * 5, w, h, "FPS");
		m_InputtimeMarginGraph.Render(Graphics(), m_DebugFont, x, sp * 5 + h + sp, w, h, "Prediction Margin");
		m_GametimeMarginGraph.Render(Graphics(), m_DebugFont, x, sp * 5 + h + sp + h + sp, w, h, "Gametime Margin");
	}
}

void CClient::Quit()
{
	SetState(IClient::STATE_QUITING);
}

const char *CClient::ErrorString()
{
	return m_NetClient.ErrorString();
}

void CClient::Render()
{
	if(g_Config.m_GfxClear)
		Graphics()->Clear(1, 1, 0);

	GameClient()->OnRender();
	DebugRender();
}

const char *CClient::LoadMap(const char *pName, const char *pFilename, unsigned WantedCrc)
{
	static char aErrorMsg[128];

	SetState(IClient::STATE_LOADING);

	if(!m_pMap->Load(pFilename))
	{
		str_format(aErrorMsg, sizeof(aErrorMsg), "map '%s' not found", pFilename);
		return aErrorMsg;
	}

	// get the crc of the map
	if(m_pMap->Crc() != WantedCrc)
	{
		str_format(aErrorMsg, sizeof(aErrorMsg), "map differs from the server. %08x != %08x", m_pMap->Crc(), WantedCrc);
		m_pConsole->Print(IConsole::OUTPUT_LEVEL_ADDINFO, "client", aErrorMsg);
		m_pMap->Unload();

		return aErrorMsg;
	}

	// stop demo recording if we loaded a new map
	DemoRecorder_Stop();

	char aBuf[256];
	str_format(aBuf, sizeof(aBuf), "loaded map '%s'", pFilename);
	m_pConsole->Print(IConsole::OUTPUT_LEVEL_ADDINFO, "client", aBuf);
	m_RecivedSnapshots = 0;

	str_copy(m_aCurrentMap, pName, sizeof(m_aCurrentMap));
	m_CurrentMapCrc = m_pMap->Crc();

	return 0x0;
}

const char *CClient::LoadMapSearch(const char *pMapName, int WantedCrc)
{
	const char *pError = 0;
	char aBuf[512];
	str_format(aBuf, sizeof(aBuf), "loading map, map=%s wanted crc=%08x", pMapName, WantedCrc);
	m_pConsole->Print(IConsole::OUTPUT_LEVEL_ADDINFO, "client", aBuf);
	SetState(IClient::STATE_LOADING);

	// try the normal maps folder
	str_format(aBuf, sizeof(aBuf), "maps/%s.map", pMapName);
	pError = LoadMap(pMapName, aBuf, WantedCrc);
	if(!pError)
		return pError;

	// try the downloaded maps
	str_format(aBuf, sizeof(aBuf), "downloadedmaps/%s_%08x.map", pMapName, WantedCrc);
	pError = LoadMap(pMapName, aBuf, WantedCrc);
	if(!pError)
		return pError;

	// search for the map within subfolders
	char aFilename[128];
	str_format(aFilename, sizeof(aFilename), "%s.map", pMapName);
	if(Storage()->FindFile(aFilename, "maps", IStorage::TYPE_ALL, aBuf, sizeof(aBuf)))
		pError = LoadMap(pMapName, aBuf, WantedCrc);

	return pError;
}

int CClient::PlayerScoreComp(const void *a, const void *b)
{
	CServerInfo::CClient *p0 = (CServerInfo::CClient *)a;
	CServerInfo::CClient *p1 = (CServerInfo::CClient *)b;
	if(p0->m_Player && !p1->m_Player)
		return -1;
	if(!p0->m_Player && p1->m_Player)
		return 1;
	if(p0->m_Score == p1->m_Score)
		return 0;
	if(p0->m_Score < p1->m_Score)
		return 1;
	return -1;
}

void CClient::ProcessConnlessPacket(CNetChunk *pPacket)
{
	// version server
	if(m_VersionInfo.m_State == CVersionInfo::STATE_READY &&
	   net_addr_comp(&pPacket->m_Address, &m_VersionInfo.m_VersionServeraddr.m_Addr) == 0)
	{
		// version info
		if(pPacket->m_DataSize == (int)(sizeof(VERSIONSRV_VERSION) + sizeof(GAME_RELEASE_VERSION)) &&
		   mem_comp(pPacket->m_pData, VERSIONSRV_VERSION, sizeof(VERSIONSRV_VERSION)) == 0)

		{
			char *pVersionData = (char *)pPacket->m_pData + sizeof(VERSIONSRV_VERSION);
			int VersionMatch = !mem_comp(pVersionData, GAME_RELEASE_VERSION, sizeof(GAME_RELEASE_VERSION));

			char aVersion[sizeof(GAME_RELEASE_VERSION)];
			str_copy(aVersion, pVersionData, sizeof(aVersion));

			char aBuf[256];
			str_format(aBuf, sizeof(aBuf), "version does %s (%s)", VersionMatch ? "match" : "NOT match", aVersion);
			m_pConsole->Print(IConsole::OUTPUT_LEVEL_ADDINFO, "client/version", aBuf);

			// assume version is out of date when version-data doesn't match
			if(!VersionMatch)
			{
				str_copy(m_aVersionStr, aVersion, sizeof(m_aVersionStr));
			}

			// request the map version list now
			CNetChunk Packet;
			mem_zero(&Packet, sizeof(Packet));
			Packet.m_ClientID = -1;
			Packet.m_Address = m_VersionInfo.m_VersionServeraddr.m_Addr;
			Packet.m_pData = VERSIONSRV_GETMAPLIST;
			Packet.m_DataSize = sizeof(VERSIONSRV_GETMAPLIST);
			Packet.m_Flags = NETSENDFLAG_CONNLESS;
			m_NetClient.Send(&Packet);
		}

		// map version list
		if(pPacket->m_DataSize >= (int)sizeof(VERSIONSRV_MAPLIST) &&
		   mem_comp(pPacket->m_pData, VERSIONSRV_MAPLIST, sizeof(VERSIONSRV_MAPLIST)) == 0)
		{
			int Size = pPacket->m_DataSize - sizeof(VERSIONSRV_MAPLIST);
			int Num = Size / sizeof(CMapVersion);
			m_MapChecker.AddMaplist((CMapVersion *)((char *)pPacket->m_pData + sizeof(VERSIONSRV_MAPLIST)), Num);
		}
	}

	// server list from master server
	if(pPacket->m_DataSize >= (int)sizeof(SERVERBROWSE_LIST) &&
	   mem_comp(pPacket->m_pData, SERVERBROWSE_LIST, sizeof(SERVERBROWSE_LIST)) == 0)
	{
		// check for valid master server address
		bool Valid = false;
		for(int i = 0; i < IMasterServer::MAX_MASTERSERVERS; ++i)
		{
			if(m_pMasterServer->IsValid(i))
			{
				NETADDR Addr = m_pMasterServer->GetAddr(i);
				if(net_addr_comp(&pPacket->m_Address, &Addr) == 0)
				{
					Valid = true;
					break;
				}
			}
		}
		if(!Valid)
			return;

		int Size = pPacket->m_DataSize - sizeof(SERVERBROWSE_LIST);
		int Num = Size / sizeof(CMastersrvAddr);
		CMastersrvAddr *pAddrs = (CMastersrvAddr *)((char *)pPacket->m_pData + sizeof(SERVERBROWSE_LIST));
		for(int i = 0; i < Num; i++)
		{
			NETADDR Addr;

			static char IPV4Mapping[] = {
				0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, (char)0xFF, (char)0xFF};

			// copy address
			if(!mem_comp(IPV4Mapping, pAddrs[i].m_aIp, sizeof(IPV4Mapping)))
			{
				mem_zero(&Addr, sizeof(Addr));
				Addr.type = NETTYPE_IPV4;
				Addr.ip[0] = pAddrs[i].m_aIp[12];
				Addr.ip[1] = pAddrs[i].m_aIp[13];
				Addr.ip[2] = pAddrs[i].m_aIp[14];
				Addr.ip[3] = pAddrs[i].m_aIp[15];
			}
			else
			{
				Addr.type = NETTYPE_IPV6;
				mem_copy(Addr.ip, pAddrs[i].m_aIp, sizeof(Addr.ip));
			}
			Addr.port = (pAddrs[i].m_aPort[0] << 8) | pAddrs[i].m_aPort[1];

			m_ServerBrowser.Set(Addr, IServerBrowser::SET_MASTER_ADD, -1, 0x0);
		}
	}

	// server info
	if(pPacket->m_DataSize >= (int)sizeof(SERVERBROWSE_INFO) &&
	   mem_comp(pPacket->m_pData, SERVERBROWSE_INFO, sizeof(SERVERBROWSE_INFO)) == 0)
	{
		// we got ze info
		CUnpacker Up;
		CServerInfo Info = {0};

		Up.Reset((unsigned char *)pPacket->m_pData + sizeof(SERVERBROWSE_INFO),
				 pPacket->m_DataSize - sizeof(SERVERBROWSE_INFO));
		int Token = str_toint(Up.GetString());
		str_copy(Info.m_aVersion,
				 Up.GetString(CUnpacker::SANITIZE_CC | CUnpacker::SKIP_START_WHITESPACES),
				 sizeof(Info.m_aVersion));
		str_copy(Info.m_aName,
				 Up.GetString(CUnpacker::SANITIZE_CC | CUnpacker::SKIP_START_WHITESPACES),
				 sizeof(Info.m_aName));
		str_copy(
			Info.m_aMap, Up.GetString(CUnpacker::SANITIZE_CC | CUnpacker::SKIP_START_WHITESPACES), sizeof(Info.m_aMap));
		str_copy(Info.m_aGameType,
				 Up.GetString(CUnpacker::SANITIZE_CC | CUnpacker::SKIP_START_WHITESPACES),
				 sizeof(Info.m_aGameType));
		Info.m_Flags = str_toint(Up.GetString());
		Info.m_NumPlayers = str_toint(Up.GetString());
		Info.m_MaxPlayers = str_toint(Up.GetString());
		Info.m_NumClients = str_toint(Up.GetString());
		Info.m_MaxClients = str_toint(Up.GetString());

		// don't add invalid info to the server browser list
		if(Info.m_NumClients < 0 || Info.m_NumClients > MAX_CLIENTS || Info.m_MaxClients < 0 ||
		   Info.m_MaxClients > MAX_CLIENTS || Info.m_NumPlayers < 0 || Info.m_NumPlayers > Info.m_NumClients ||
		   Info.m_MaxPlayers < 0 || Info.m_MaxPlayers > Info.m_MaxClients)
			return;

		net_addr_str(&pPacket->m_Address, Info.m_aAddress, sizeof(Info.m_aAddress), true);

		for(int i = 0; i < Info.m_NumClients; i++)
		{
			str_copy(Info.m_aClients[i].m_aName,
					 Up.GetString(CUnpacker::SANITIZE_CC | CUnpacker::SKIP_START_WHITESPACES),
					 sizeof(Info.m_aClients[i].m_aName));
			str_copy(Info.m_aClients[i].m_aClan,
					 Up.GetString(CUnpacker::SANITIZE_CC | CUnpacker::SKIP_START_WHITESPACES),
					 sizeof(Info.m_aClients[i].m_aClan));
			Info.m_aClients[i].m_Country = str_toint(Up.GetString());
			Info.m_aClients[i].m_Score = str_toint(Up.GetString());
			Info.m_aClients[i].m_Player = str_toint(Up.GetString()) != 0 ? true : false;
		}
		if(Up.RemainingSize() > 0)
		{
			Info.m_AuthPolicy = str_toint(Up.GetString());
			Info.m_Official = str_toint(Up.GetString()) != 0;
			Info.m_Modded = str_toint(Up.GetString()) != 0;
			Info.m_HasPlatformMetadata = !Up.Error() && Info.m_AuthPolicy >= 0 && Info.m_AuthPolicy <= 2;
			if(!Info.m_HasPlatformMetadata)
				return;
		}

		if(!Up.Error())
		{
			// sort players
			qsort(Info.m_aClients, Info.m_NumClients, sizeof(*Info.m_aClients), PlayerScoreComp);

			if(net_addr_comp(&m_ServerAddress, &pPacket->m_Address) == 0)
			{
				mem_copy(&m_CurrentServerInfo, &Info, sizeof(m_CurrentServerInfo));
				m_CurrentServerInfo.m_NetAddr = m_ServerAddress;
				m_CurrentServerInfoRequestTime = -1;
			}
			else
				m_ServerBrowser.Set(pPacket->m_Address, IServerBrowser::SET_TOKEN, Token, &Info);
		}
	}
}

void CClient::ProcessServerPacket(CNetChunk *pPacket)
{
	CUnpacker Unpacker;
	Unpacker.Reset(pPacket->m_pData, pPacket->m_DataSize);

	// unpack msgid and system flag
	int Msg = Unpacker.GetInt();
	int Sys = Msg & 1;
	Msg >>= 1;

	if(Unpacker.Error())
		return;

	if(Sys)
	{
		// system message
		if(Msg == NETMSG_MAP_CHANGE)
		{
			const char *pMap = Unpacker.GetString(CUnpacker::SANITIZE_CC | CUnpacker::SKIP_START_WHITESPACES);
			int MapCrc = Unpacker.GetInt();
			int MapSize = Unpacker.GetInt();
			const char *pError = 0;

			if(Unpacker.Error())
				return;

			// check for valid standard map
			if(!m_MapChecker.IsMapValid(pMap, MapCrc, MapSize))
				pError = "invalid standard map";

			for(int i = 0; pMap[i]; i++) // protect the player from nasty map names
			{
				if(pMap[i] == '/' || pMap[i] == '\\')
					pError = "strange character in map name";
			}

			if(MapSize < 0)
				pError = "invalid map size";

			if(pError)
				DisconnectWithReason(pError);
			else
			{
				pError = LoadMapSearch(pMap, MapCrc);

				if(!pError)
				{
					m_pConsole->Print(IConsole::OUTPUT_LEVEL_ADDINFO, "client/network", "loading done");
					SendReady();
				}
				else
				{
					// don't flood downloadedmaps folder with generated maps
					if(str_comp(pMap, "generated") == 0 || str_comp(pMap, "elevator") == 0)
					{
						char aOld[256];
						str_format(aOld, sizeof(aOld), "downloadedmaps/%s.map", pMap);
						if(!m_DemoRecorder.IsRecording())
							m_pStorage->RemoveFile(aOld, IStorage::TYPE_SAVE);
						str_copy(m_aMapdownloadFilename, aOld, sizeof(m_aMapdownloadFilename));
					}
					else
						str_format(m_aMapdownloadFilename,
								   sizeof(m_aMapdownloadFilename),
								   "downloadedmaps/%s_%08x.map",
								   pMap,
								   MapCrc);

					char aBuf[256];
					str_format(aBuf, sizeof(aBuf), "starting to download map to '%s'", m_aMapdownloadFilename);
					m_pConsole->Print(IConsole::OUTPUT_LEVEL_ADDINFO, "client/network", aBuf);

					m_MapdownloadChunk = 0;
					str_copy(m_aMapdownloadName, pMap, sizeof(m_aMapdownloadName));
					if(m_MapdownloadFile)
						io_close(m_MapdownloadFile);
					m_MapdownloadFile = Storage()->OpenFile(m_aMapdownloadFilename, IOFLAG_WRITE, IStorage::TYPE_SAVE);
					m_MapdownloadCrc = MapCrc;
					m_MapdownloadTotalsize = MapSize;
					m_MapdownloadAmount = 0;

					CMsgPacker Msg(NETMSG_REQUEST_MAP_DATA);
					Msg.AddInt(m_MapdownloadChunk);
					SendMsgEx(&Msg, MSGFLAG_VITAL | MSGFLAG_FLUSH);

					if(g_Config.m_Debug)
					{
						str_format(aBuf, sizeof(aBuf), "requested chunk %d", m_MapdownloadChunk);
						m_pConsole->Print(IConsole::OUTPUT_LEVEL_DEBUG, "client/network", aBuf);
					}
				}
			}
		}
		else if(Msg == NETMSG_MAP_DATA)
		{
			int Last = Unpacker.GetInt();
			int MapCRC = Unpacker.GetInt();
			int Chunk = Unpacker.GetInt();
			int Size = Unpacker.GetInt();
			const unsigned char *pData = Unpacker.GetRaw(Size);

			// check fior errors
			if(Unpacker.Error() || Size <= 0 || MapCRC != m_MapdownloadCrc || Chunk != m_MapdownloadChunk ||
			   !m_MapdownloadFile)
				return;

			io_write(m_MapdownloadFile, pData, Size);

			m_MapdownloadAmount += Size;

			if(Last)
			{
				const char *pError;
				m_pConsole->Print(IConsole::OUTPUT_LEVEL_ADDINFO, "client/network", "download complete, loading map");

				if(m_MapdownloadFile)
					io_close(m_MapdownloadFile);
				m_MapdownloadFile = 0;
				m_MapdownloadAmount = 0;
				m_MapdownloadTotalsize = -1;

				// load map
				pError = LoadMap(m_aMapdownloadName, m_aMapdownloadFilename, m_MapdownloadCrc);
				if(!pError)
				{
					m_pConsole->Print(IConsole::OUTPUT_LEVEL_ADDINFO, "client/network", "loading done");
					SendReady();
				}
				else
					DisconnectWithReason(pError);
			}
			else
			{
				// request new chunk
				m_MapdownloadChunk++;

				CMsgPacker Msg(NETMSG_REQUEST_MAP_DATA);
				Msg.AddInt(m_MapdownloadChunk);
				SendMsgEx(&Msg, MSGFLAG_VITAL | MSGFLAG_FLUSH);

				if(g_Config.m_Debug)
				{
					char aBuf[256];
					str_format(aBuf, sizeof(aBuf), "requested chunk %d", m_MapdownloadChunk);
					m_pConsole->Print(IConsole::OUTPUT_LEVEL_DEBUG, "client/network", aBuf);
				}
			}
		}
		else if(Msg == NETMSG_CON_READY)
		{
			GameClient()->OnConnected();
		}
		else if(Msg == NETMSG_PING)
		{
			CMsgPacker Msg(NETMSG_PING_REPLY);
			SendMsgEx(&Msg, 0);
		}
		else if(Msg == NETMSG_PLATFORM_AUTH_REQUEST)
		{
			const int Policy = Unpacker.GetInt();
			const bool RelayRequired = Unpacker.GetInt() != 0;
			if(!Unpacker.Error() && Policy >= 0 && Policy <= 2)
				SendPlatformAuth(Policy, RelayRequired);
		}
		else if(Msg == NETMSG_PLATFORM_EVENT)
		{
			const int Event = Unpacker.GetInt();
			const int Value = Unpacker.GetInt();
			const bool LeaderboardEligible = Unpacker.GetInt() != 0;
			if(!Unpacker.Error() && Event >= 0 && Event < NUM_PLATFORM_SERVER_EVENTS && m_pPlatformServices)
				m_pPlatformServices->ProcessServerEvent(Event, Value, LeaderboardEligible);
		}
		else if(Msg == NETMSG_PLATFORM_PLAYER_IDENTITY)
		{
			const int ClientID = Unpacker.GetInt();
			const bool Present = Unpacker.GetInt() != 0;
			const char *pUserID = Unpacker.GetString(CUnpacker::SANITIZE_CC);
			unsigned long long UserID = 0;
			bool Valid = !Unpacker.Error() && ClientID >= 0 && ClientID < MAX_CLIENTS;
			if(Present)
			{
				Valid = Valid && pUserID[0] != 0;
				for(const char *p = pUserID; Valid && *p; ++p)
				{
					if(*p < '0' || *p > '9' || UserID > (~0ULL - (unsigned)(*p - '0')) / 10ULL)
						Valid = false;
					else
						UserID = UserID * 10ULL + (unsigned)(*p - '0');
				}
				Valid = Valid && UserID != 0;
			}
			if(Valid)
				GameClient()->OnPlatformPlayerIdentity(ClientID, Present, Present ? UserID : 0);
		}
		else if(Msg == NETMSG_RCON_CMD_ADD)
		{
			const char *pName = Unpacker.GetString(CUnpacker::SANITIZE_CC);
			const char *pHelp = Unpacker.GetString(CUnpacker::SANITIZE_CC);
			const char *pParams = Unpacker.GetString(CUnpacker::SANITIZE_CC);
			if(Unpacker.Error() == 0)
				m_pConsole->RegisterTemp(pName, pParams, CFGFLAG_SERVER, pHelp);
		}
		else if(Msg == NETMSG_RCON_CMD_REM)
		{
			const char *pName = Unpacker.GetString(CUnpacker::SANITIZE_CC);
			if(Unpacker.Error() == 0)
				m_pConsole->DeregisterTemp(pName);
		}
		else if(Msg == NETMSG_RCON_AUTH_STATUS)
		{
			int Result = Unpacker.GetInt();
			if(Unpacker.Error() == 0)
				m_RconAuthed = Result;
			int Old = m_UseTempRconCommands;
			m_UseTempRconCommands = Unpacker.GetInt();
			if(Unpacker.Error() != 0)
				m_UseTempRconCommands = 0;
			if(Old != 0 && m_UseTempRconCommands == 0)
				m_pConsole->DeregisterTempAll();
		}
		else if(Msg == NETMSG_RCON_LINE)
		{
			const char *pLine = Unpacker.GetString();
			if(Unpacker.Error() == 0)
				GameClient()->OnRconLine(pLine);
		}
		else if(Msg == NETMSG_PING_REPLY)
		{
			char aBuf[256];
			str_format(aBuf, sizeof(aBuf), "latency %.2f", (time_get() - m_PingStartTime) * 1000 / (float)time_freq());
			m_pConsole->Print(IConsole::OUTPUT_LEVEL_STANDARD, "client/network", aBuf);
		}
		else if(Msg == NETMSG_INPUTTIMING)
		{
			int InputPredTick = Unpacker.GetInt();
			int TimeLeft = Unpacker.GetInt();

			// adjust our prediction time
			int64 Target = 0;
			for(int k = 0; k < 200; k++)
			{
				if(m_aInputs[k].m_Tick == InputPredTick)
				{
					Target = m_aInputs[k].m_PredictedTime + (time_get() - m_aInputs[k].m_Time);
					Target = Target - (int64)(((TimeLeft - PREDICTION_MARGIN) / 1000.0f) * time_freq());
					break;
				}
			}

			if(Target)
				m_PredictedTime.Update(&m_InputtimeMarginGraph, Target, TimeLeft, 1);
		}
		else if(Msg == NETMSG_SNAP || Msg == NETMSG_SNAPSINGLE || Msg == NETMSG_SNAPEMPTY)
		{
			int NumParts = 1;
			int Part = 0;
			int GameTick = Unpacker.GetInt();
			int DeltaTick = GameTick - Unpacker.GetInt();
			int PartSize = 0;
			int Crc = 0;
			int CompleteSize = 0;
			const char *pData = 0;

			// we are not allowed to process snapshot yet
			if(State() < IClient::STATE_LOADING)
				return;

			if(Msg == NETMSG_SNAP)
			{
				NumParts = Unpacker.GetInt();
				Part = Unpacker.GetInt();
			}

			if(Msg != NETMSG_SNAPEMPTY)
			{
				Crc = Unpacker.GetInt();
				PartSize = Unpacker.GetInt();
			}

			pData = (const char *)Unpacker.GetRaw(PartSize);

			if(Unpacker.Error() || NumParts < 1 || NumParts > 32 ||
			   Part < 0 || Part >= NumParts || PartSize < 0 || PartSize > MAX_SNAPSHOT_PACKSIZE ||
			   Part * MAX_SNAPSHOT_PACKSIZE + PartSize > (int)sizeof(m_aSnapshotIncommingData))
				return;

			if(GameTick >= m_CurrentRecvTick)
			{
				if(GameTick != m_CurrentRecvTick)
				{
					m_SnapshotParts = 0;
					m_CurrentRecvTick = GameTick;
				}

				// TODO: clean this up abit
				mem_copy((char *)m_aSnapshotIncommingData + Part * MAX_SNAPSHOT_PACKSIZE, pData, PartSize);
				m_SnapshotParts |= 1u << Part;

				const unsigned ExpectedMask = (NumParts == 32) ? ~0u : ((1u << NumParts) - 1u);
				if(m_SnapshotParts == ExpectedMask)
				{
					static CSnapshot Emptysnap;
					CSnapshot *pDeltaShot = &Emptysnap;
					int PurgeTick;
					void *pDeltaData;
					int DeltaSize;
					unsigned char aTmpBuffer2[CSnapshot::MAX_SIZE];
					unsigned char aTmpBuffer3[CSnapshot::MAX_SIZE];
					CSnapshot *pTmpBuffer3 = (CSnapshot *)aTmpBuffer3; // Fix compiler warning for strict-aliasing
					int SnapSize;

					CompleteSize = (NumParts - 1) * MAX_SNAPSHOT_PACKSIZE + PartSize;

					// reset snapshoting
					m_SnapshotParts = 0;

					// find snapshot that we should use as delta
					Emptysnap.Clear();

					// find delta
					if(DeltaTick >= 0)
					{
						int DeltashotSize = m_SnapshotStorage.Get(DeltaTick, 0, &pDeltaShot, 0);

						if(DeltashotSize < 0)
						{
							// couldn't find the delta snapshots that the server used
							// to compress this snapshot. force the server to resync
							if(g_Config.m_Debug)
							{
								char aBuf[256];
								str_format(aBuf, sizeof(aBuf), "error, couldn't find the delta snapshot");
								m_pConsole->Print(IConsole::OUTPUT_LEVEL_DEBUG, "client", aBuf);
							}

							// ack snapshot
							// TODO: combine this with the input message
							m_AckGameTick = -1;
							return;
						}
					}

					// decompress snapshot
					pDeltaData = m_SnapshotDelta.EmptyDelta();
					DeltaSize = sizeof(int) * 3;

					if(CompleteSize)
					{
						int IntSize = CVariableInt::Decompress(m_aSnapshotIncommingData, CompleteSize, aTmpBuffer2);

						if(IntSize < 0) // failure during decompression, bail
							return;

						pDeltaData = aTmpBuffer2;
						DeltaSize = IntSize;
					}

					// unpack delta
					SnapSize = m_SnapshotDelta.UnpackDelta(pDeltaShot, pTmpBuffer3, pDeltaData, DeltaSize);
					if(SnapSize < 0)
					{
						m_pConsole->Print(IConsole::OUTPUT_LEVEL_DEBUG, "client", "delta unpack failed!");
						return;
					}

					if(Msg != NETMSG_SNAPEMPTY && pTmpBuffer3->Crc() != Crc)
					{
						if(g_Config.m_Debug)
						{
							char aBuf[256];
							str_format(aBuf,
									   sizeof(aBuf),
									   "snapshot crc error #%d - tick=%d wantedcrc=%d gotcrc=%d compressed_size=%d "
									   "delta_tick=%d",
									   m_SnapCrcErrors,
									   GameTick,
									   Crc,
									   pTmpBuffer3->Crc(),
									   CompleteSize,
									   DeltaTick);
							m_pConsole->Print(IConsole::OUTPUT_LEVEL_DEBUG, "client", aBuf);
						}

						m_SnapCrcErrors++;
						if(m_SnapCrcErrors > 10)
						{
							// to many errors, send reset
							m_AckGameTick = -1;
							SendInput();
							m_SnapCrcErrors = 0;
						}
						return;
					}
					else
					{
						if(m_SnapCrcErrors)
							m_SnapCrcErrors--;
					}

					// purge old snapshots
					PurgeTick = DeltaTick;
					if(m_aSnapshots[SNAP_PREV] && m_aSnapshots[SNAP_PREV]->m_Tick < PurgeTick)
						PurgeTick = m_aSnapshots[SNAP_PREV]->m_Tick;
					if(m_aSnapshots[SNAP_CURRENT] && m_aSnapshots[SNAP_CURRENT]->m_Tick < PurgeTick)
						PurgeTick = m_aSnapshots[SNAP_CURRENT]->m_Tick;
					m_SnapshotStorage.PurgeUntil(PurgeTick);

					// add new
					m_SnapshotStorage.Add(GameTick, time_get(), SnapSize, pTmpBuffer3, 1);

					// add snapshot to demo
					if(m_DemoRecorder.IsRecording())
					{
						// write snapshot
						m_DemoRecorder.RecordSnapshot(GameTick, pTmpBuffer3, SnapSize);
					}

					// apply snapshot, cycle pointers
					m_RecivedSnapshots++;

					m_CurrentRecvTick = GameTick;

					// we got two snapshots until we see us self as connected
					if(m_RecivedSnapshots == 2)
					{
						// start at 200ms and work from there
						m_PredictedTime.Init(GameTick * time_freq() / 50);
						m_PredictedTime.SetAdjustSpeed(1, 1000.0f);
						m_GameTime.Init((GameTick - 1) * time_freq() / 50);
						m_aSnapshots[SNAP_PREV] = m_SnapshotStorage.m_pFirst;
						m_aSnapshots[SNAP_CURRENT] = m_SnapshotStorage.m_pLast;
						m_LocalStartTime = time_get();
						SetState(IClient::STATE_ONLINE);
						DemoRecorder_HandleAutoStart();
					}

					// adjust game time
					if(m_RecivedSnapshots > 2)
					{
						int64 Now = m_GameTime.Get(time_get());
						int64 TickStart = GameTick * time_freq() / 50;
						int64 TimeLeft = (TickStart - Now) * 1000 / time_freq();
						m_GameTime.Update(&m_GametimeMarginGraph, (GameTick - 1) * time_freq() / 50, TimeLeft, 0);
					}

					// ack snapshot
					m_AckGameTick = GameTick;
				}
			}
		}
	}
	else
	{
		// game message
		if(m_DemoRecorder.IsRecording())
			m_DemoRecorder.RecordMessage(pPacket->m_pData, pPacket->m_DataSize);

		GameClient()->OnMessage(Msg, &Unpacker);
	}
}

void CClient::PumpNetwork()
{
	m_NetClient.Update();

	if(State() != IClient::STATE_DEMOPLAYBACK)
	{
		// check for errors
		if(State() != IClient::STATE_OFFLINE && State() != IClient::STATE_QUITING &&
		   m_NetClient.State() == NETSTATE_OFFLINE)
		{
			SetState(IClient::STATE_OFFLINE);
			Disconnect();
			char aBuf[256];
			str_format(aBuf, sizeof(aBuf), "offline error='%s'", m_NetClient.ErrorString());
			m_pConsole->Print(IConsole::OUTPUT_LEVEL_STANDARD, "client", aBuf);
		}

		//
		if(State() == IClient::STATE_CONNECTING && m_NetClient.State() == NETSTATE_ONLINE)
		{
			// we switched to online
			m_pConsole->Print(IConsole::OUTPUT_LEVEL_STANDARD, "client", "connected, sending info");
			SetState(IClient::STATE_LOADING);
			SendInfo();
		}
	}

	// process packets
	CNetChunk Packet;
	while(m_NetClient.Recv(&Packet))
	{
		if(Packet.m_ClientID == -1)
			ProcessConnlessPacket(&Packet);
		else
			ProcessServerPacket(&Packet);
	}
}

void CClient::OnDemoPlayerSnapshot(void *pData, int Size)
{
	// update ticks, they could have changed
	const CDemoPlayer::CPlaybackInfo *pInfo = m_DemoPlayer.Info();
	CSnapshotStorage::CHolder *pTemp;
	m_CurGameTick = pInfo->m_Info.m_CurrentTick;
	m_PrevGameTick = pInfo->m_PreviousTick;

	// handle snapshots
	pTemp = m_aSnapshots[SNAP_PREV];
	m_aSnapshots[SNAP_PREV] = m_aSnapshots[SNAP_CURRENT];
	m_aSnapshots[SNAP_CURRENT] = pTemp;

	mem_copy(m_aSnapshots[SNAP_CURRENT]->m_pSnap, pData, Size);
	mem_copy(m_aSnapshots[SNAP_CURRENT]->m_pAltSnap, pData, Size);
	m_aSnapshots[SNAP_CURRENT]->m_SnapSize = Size;
	m_aSnapshots[SNAP_CURRENT]->m_Tick = m_CurGameTick;

	GameClient()->OnNewSnapshot();
}

void CClient::OnDemoPlayerMessage(void *pData, int Size)
{
	CUnpacker Unpacker;
	Unpacker.Reset(pData, Size);

	// unpack msgid and system flag
	int Msg = Unpacker.GetInt();
	int Sys = Msg & 1;
	Msg >>= 1;

	if(Unpacker.Error())
		return;

	if(!Sys)
		GameClient()->OnMessage(Msg, &Unpacker);
}
/*
const IDemoPlayer::CInfo *client_demoplayer_getinfo()
{
	static DEMOPLAYBACK_INFO ret;
	const DEMOREC_PLAYBACKINFO *info = m_DemoPlayer.Info();
	ret.first_tick = info->first_tick;
	ret.last_tick = info->last_tick;
	ret.current_tick = info->current_tick;
	ret.paused = info->paused;
	ret.speed = info->speed;
	return &ret;
}*/

/*
void DemoPlayer()->SetPos(float percent)
{
	demorec_playback_set(percent);
}

void DemoPlayer()->SetSpeed(float speed)
{
	demorec_playback_setspeed(speed);
}

void DemoPlayer()->SetPause(int paused)
{
	if(paused)
		demorec_playback_pause();
	else
		demorec_playback_unpause();
}*/

void CClient::Update()
{
	if(State() == IClient::STATE_DEMOPLAYBACK)
	{
		if(m_Video.IsRecording())
		{
			// video recording drives demo time after each captured frame;
			// demo player pauses (keeps file open) when it hits EOF
			if(m_DemoPlayer.IsPlaying() && !m_DemoPlayer.BaseInfo()->m_Paused)
			{
				const CDemoPlayer::CPlaybackInfo *pInfo = m_DemoPlayer.Info();
				m_CurGameTick = pInfo->m_Info.m_CurrentTick;
				m_PrevGameTick = pInfo->m_PreviousTick;
				m_GameIntraTick = pInfo->m_IntraTick;
				m_GameTickTime = pInfo->m_TickTime;
			}
			else
			{
				m_VideoFinished = true;
				VideoStop();
				Disconnect();
			}
		}
		else
		{
			m_DemoPlayer.Update();
			if(m_DemoPlayer.IsPlaying())
			{
				// update timers
				const CDemoPlayer::CPlaybackInfo *pInfo = m_DemoPlayer.Info();
				m_CurGameTick = pInfo->m_Info.m_CurrentTick;
				m_PrevGameTick = pInfo->m_PreviousTick;
				m_GameIntraTick = pInfo->m_IntraTick;
				m_GameTickTime = pInfo->m_TickTime;
			}
			else
			{
				// disconnect on error
				Disconnect();
			}
		}
	}
	else if(State() == IClient::STATE_ONLINE && m_RecivedSnapshots >= 3)
	{
		// switch snapshot
		int Repredict = 0;
		int64 Freq = time_freq();
		int64 Now = m_GameTime.Get(time_get());
		int64 PredNow = m_PredictedTime.Get(time_get());

		while(1)
		{
			CSnapshotStorage::CHolder *pCur = m_aSnapshots[SNAP_CURRENT];
			int64 TickStart = (pCur->m_Tick) * time_freq() / 50;

			if(TickStart < Now)
			{
				CSnapshotStorage::CHolder *pNext = m_aSnapshots[SNAP_CURRENT]->m_pNext;
				if(pNext)
				{
					m_aSnapshots[SNAP_PREV] = m_aSnapshots[SNAP_CURRENT];
					m_aSnapshots[SNAP_CURRENT] = pNext;

					// set ticks
					m_CurGameTick = m_aSnapshots[SNAP_CURRENT]->m_Tick;
					m_PrevGameTick = m_aSnapshots[SNAP_PREV]->m_Tick;

					if(m_aSnapshots[SNAP_CURRENT] && m_aSnapshots[SNAP_PREV])
					{
						GameClient()->OnNewSnapshot();
						Repredict = 1;
					}
				}
				else
					break;
			}
			else
				break;
		}

		if(m_aSnapshots[SNAP_CURRENT] && m_aSnapshots[SNAP_PREV])
		{
			int64 CurtickStart = (m_aSnapshots[SNAP_CURRENT]->m_Tick) * time_freq() / 50;
			int64 PrevtickStart = (m_aSnapshots[SNAP_PREV]->m_Tick) * time_freq() / 50;
			int PrevPredTick = (int)(PredNow * 50 / time_freq());
			int NewPredTick = PrevPredTick + 1;

			m_GameIntraTick = (Now - PrevtickStart) / (float)(CurtickStart - PrevtickStart);
			m_GameTickTime = (Now - PrevtickStart) / (float)Freq; //(float)SERVER_TICK_SPEED);

			CurtickStart = NewPredTick * time_freq() / 50;
			PrevtickStart = PrevPredTick * time_freq() / 50;
			m_PredIntraTick = (PredNow - PrevtickStart) / (float)(CurtickStart - PrevtickStart);

			if(NewPredTick < m_aSnapshots[SNAP_PREV]->m_Tick - SERVER_TICK_SPEED ||
			   NewPredTick > m_aSnapshots[SNAP_PREV]->m_Tick + SERVER_TICK_SPEED)
			{
				m_pConsole->Print(IConsole::OUTPUT_LEVEL_ADDINFO, "client", "prediction time reset!");
				m_PredictedTime.Init(m_aSnapshots[SNAP_CURRENT]->m_Tick * time_freq() / 50);
			}

			if(NewPredTick > m_PredTick)
			{
				m_PredTick = NewPredTick;
				Repredict = 1;

				// send input
				SendInput();
			}
		}

		// only do sane predictions
		if(Repredict)
		{
			if(m_PredTick > m_CurGameTick && m_PredTick < m_CurGameTick + 50)
				GameClient()->OnPredict();
		}

		// fetch server info if we don't have it
		if(State() >= IClient::STATE_LOADING && m_CurrentServerInfoRequestTime >= 0 &&
		   time_get() > m_CurrentServerInfoRequestTime)
		{
			m_ServerBrowser.Request(m_ServerAddress);
			m_CurrentServerInfoRequestTime = time_get() + time_freq() * 2;
		}
	}

	// STRESS TEST: join the server again
	if(g_Config.m_DbgStress)
	{
		static int64 ActionTaken = 0;
		int64 Now = time_get();
		if(State() == IClient::STATE_OFFLINE)
		{
			if(Now > ActionTaken + time_freq() * 2)
			{
				m_pConsole->Print(IConsole::OUTPUT_LEVEL_DEBUG, "stress", "reconnecting!");
				Connect(g_Config.m_DbgStressServer);
				ActionTaken = Now;
			}
		}
		else
		{
			if(Now > ActionTaken + time_freq() * (10 + g_Config.m_DbgStress))
			{
				m_pConsole->Print(IConsole::OUTPUT_LEVEL_DEBUG, "stress", "disconnecting!");
				Disconnect();
				ActionTaken = Now;
			}
		}
	}

	// pump the network
	PumpNetwork();

	// update the maser server registry
	MasterServer()->Update();

	// update the server browser
	m_ServerBrowser.Update(m_ResortServerBrowser);
	m_ResortServerBrowser = false;
}

void CClient::VersionUpdate()
{
	if(m_VersionInfo.m_State == CVersionInfo::STATE_INIT)
	{
		Engine()->HostLookup(&m_VersionInfo.m_VersionServeraddr, g_Config.m_ClVersionServer, m_NetClient.NetType());
		m_VersionInfo.m_State = CVersionInfo::STATE_START;
	}
	else if(m_VersionInfo.m_State == CVersionInfo::STATE_START)
	{
		if(m_VersionInfo.m_VersionServeraddr.m_Job.Status() == CJob::STATE_DONE)
		{
			CNetChunk Packet;

			mem_zero(&Packet, sizeof(Packet));

			m_VersionInfo.m_VersionServeraddr.m_Addr.port = VERSIONSRV_PORT;

			Packet.m_ClientID = -1;
			Packet.m_Address = m_VersionInfo.m_VersionServeraddr.m_Addr;
			Packet.m_pData = VERSIONSRV_GETVERSION;
			Packet.m_DataSize = sizeof(VERSIONSRV_GETVERSION);
			Packet.m_Flags = NETSENDFLAG_CONNLESS;

			m_NetClient.Send(&Packet);
			m_VersionInfo.m_State = CVersionInfo::STATE_READY;
		}
	}
}

void CClient::RegisterInterfaces()
{
	Kernel()->RegisterInterface(static_cast<IDemoRecorder *>(&m_DemoRecorder));
	Kernel()->RegisterInterface(static_cast<IDemoPlayer *>(&m_DemoPlayer));
	Kernel()->RegisterInterface(static_cast<IServerBrowser *>(&m_ServerBrowser));
	Kernel()->RegisterInterface(static_cast<IFriends *>(&m_Friends));
}

void CClient::InitInterfaces()
{
	// fetch interfaces
	m_pEngine = Kernel()->RequestInterface<IEngine>();
	m_pEditor = Kernel()->RequestInterface<IEditor>();
	// m_pGraphics = Kernel()->RequestInterface<IEngineGraphics>();
	m_pSound = Kernel()->RequestInterface<IEngineSound>();
	m_pGamepad = Kernel()->RequestInterface<IEngineGamepad>();
	m_pGameClient = Kernel()->RequestInterface<IGameClient>();
	m_pInput = Kernel()->RequestInterface<IEngineInput>();
	m_pMap = Kernel()->RequestInterface<IEngineMap>();
	m_pMasterServer = Kernel()->RequestInterface<IEngineMasterServer>();
	m_pStorage = Kernel()->RequestInterface<IStorage>();
	m_pPlatformServices = Kernel()->RequestInterface<IPlatformServices>();

	//
	m_ServerBrowser.SetBaseInfo(&m_NetClient, m_pGameClient->NetVersion());
	m_Friends.Init();
}

void CClient::Run()
{
	m_LocalStartTime = time_get();
	m_SnapshotParts = 0;

	// init SDL
	{
		if(!SDL_Init(0))
		{
			dbg_msg("client", "unable to init SDL base: %s", SDL_GetError());
#if defined(CONF_FAMILY_WINDOWS)
			char aMessage[1400];
			str_format(aMessage,
					   sizeof(aMessage),
					   "Ninslash could not initialize SDL.\n\n%s\n\nStartup log:\n%s",
					   SDL_GetError(),
					   windows_startup_log_path());
			if(!SDL_getenv("NINSLASH_TEST_NO_MESSAGEBOX"))
				gui_messagebox("Ninslash startup failed", aMessage);
#endif
			return;
		}

		atexit(SDL_Quit); // ignore_convention
	}

	if(m_pPlatformServices)
	{
		if(!m_pPlatformServices->Init())
		{
			if(m_pPlatformServices->ExitRequested())
			{
#if defined(CONF_FAMILY_WINDOWS)
				windows_mark_startup_ready();
#endif
				return;
			}
			dbg_msg("steam", "continuing with standalone networking after Steam initialization failure");
		}
		CPlatformPresence Presence;
		mem_zero(&Presence, sizeof(Presence));
		Presence.m_State = PLATFORM_PRESENCE_MENU;
		m_pPlatformServices->SetRichPresence(Presence);
	}
#if defined(CONF_FAMILY_WINDOWS)
	// Steam may install its own top-level filter, so restore startup diagnostics.
	windows_refresh_crash_handler();
#endif

	// init graphics
	{
#if defined(CONF_FAMILY_WINDOWS)
		windows_mark_graphics_starting();
#endif

		m_pGraphics = CreateEngineGraphicsThreaded();

		bool RegisterFail = false;
		RegisterFail = RegisterFail || !Kernel()->RegisterInterface(
										   static_cast<IEngineGraphics *>(m_pGraphics)); // register graphics as both
		RegisterFail = RegisterFail || !Kernel()->RegisterInterface(static_cast<IGraphics *>(m_pGraphics));

		if(RegisterFail || m_pGraphics->Init() != 0)
		{
			dbg_msg("client", "couldn't init graphics");
#if defined(CONF_FAMILY_WINDOWS)
			char aMessage[1400];
			str_format(aMessage,
					   sizeof(aMessage),
					   "Ninslash could not create a working OpenGL window, including safe mode.\n\nLast SDL error: "
					   "%s\n\nStartup log:\n%s",
					   SDL_GetError(),
					   windows_startup_log_path());
			if(!SDL_getenv("NINSLASH_TEST_NO_MESSAGEBOX"))
				gui_messagebox("Ninslash graphics startup failed", aMessage);
#endif
			return;
		}
#if defined(CONF_FAMILY_WINDOWS)
		windows_mark_graphics_ready();
#endif
	}

	// init sound, allowed to fail
	m_SoundInitFailed = Sound()->Init() != 0;

	// init gamepad, allowed to fail
	m_GamepadInitFailed = Gamepad()->Init() != 0;

	// open socket
	{
		NETADDR BindAddr;
		if(g_Config.m_Bindaddr[0] && net_host_lookup(g_Config.m_Bindaddr, &BindAddr, NETTYPE_ALL) == 0)
		{
			// Preserve the address family returned by lookup. Forcing an IPv4
			// bind address to NETTYPE_ALL causes a spurious IPv6 bind failure.
		}
		else
		{
			mem_zero(&BindAddr, sizeof(BindAddr));
			BindAddr.type = NETTYPE_ALL;
		}
		if(!m_NetClient.Open(BindAddr, 0))
		{
			dbg_msg("client", "couldn't open socket");
#if defined(CONF_FAMILY_WINDOWS)
			char aMessage[1400];
			str_format(aMessage,
					   sizeof(aMessage),
					   "Ninslash could not open its network socket.\n\nCheck firewall, VPN, and any configured bind "
					   "address.\n\nStartup log:\n%s",
					   windows_startup_log_path());
			if(!SDL_getenv("NINSLASH_TEST_NO_MESSAGEBOX"))
				gui_messagebox("Ninslash network startup failed", aMessage);
#endif
			return;
		}
	}

	// init font rendering
	if(Kernel()->RequestInterface<IEngineTextRender>()->Init() != 0)
	{
#if defined(CONF_FAMILY_WINDOWS)
		char aMessage[1400];
		str_format(aMessage,
				   sizeof(aMessage),
				   "Ninslash could not initialize its font renderer.\n\nStartup log:\n%s",
				   windows_startup_log_path());
		if(!SDL_getenv("NINSLASH_TEST_NO_MESSAGEBOX"))
			gui_messagebox("Ninslash font startup failed", aMessage);
#endif
		return;
	}

	// init the input
	Input()->Init();

	// start refreshing addresses while we load
	MasterServer()->RefreshAddresses(m_NetClient.NetType());

	// init the editor
	m_pEditor->Init();

	// load data
	if(!LoadData())
	{
#if defined(CONF_FAMILY_WINDOWS)
		char aMessage[1400];
		str_format(aMessage,
				   sizeof(aMessage),
				   "Ninslash could not load required game resources.\n\nCheck that the data directory is installed "
				   "next to the executable.\n\nStartup log:\n%s",
				   windows_startup_log_path());
		if(!SDL_getenv("NINSLASH_TEST_NO_MESSAGEBOX"))
			gui_messagebox("Ninslash resource startup failed", aMessage);
#endif
		return;
	}

	GameClient()->OnInit();
#if defined(CONF_FAMILY_WINDOWS)
	windows_mark_startup_ready();
#endif

	char aBuf[256];
	str_format(aBuf, sizeof(aBuf), "version %s", GameClient()->NetVersion());
	m_pConsole->Print(IConsole::OUTPUT_LEVEL_STANDARD, "client", aBuf);

	// connect to the server if wanted
	/*
	if(config.cl_connect[0] != 0)
		Connect(config.cl_connect);
	config.cl_connect[0] = 0;
	*/

	//
	m_FpsGraph.Init(0.0f, 200.0f);

	// never start with the editor
	g_Config.m_ClEditor = 0;

	g_Config.m_InpHWCursor = 0;
	Input()->ShowCursor(g_Config.m_InpHWCursor);

	// process pending commands
	m_pConsole->StoreCommands(false);

	while(1)
	{
		if(m_pPlatformServices)
		{
			m_pPlatformServices->RunCallbacks();
			if(m_SteamHostStatus.m_State == CLIENT_ASYNC_WORKING &&
				m_SteamHostStatus.m_Stage == CLIENT_STAGE_CREATING_ROOM && m_SteamHostStatusStartTime &&
				time_get() - m_SteamHostStatusStartTime > time_freq() * 20)
			{
				dbg_msg("steam", "room creation timed out; stopping listen server");
				StopSteamHostedGame();
				m_SteamHostStatus.m_State = CLIENT_ASYNC_FAILED;
				str_copy(m_SteamHostStatus.m_aErrorKey,
						 "Steam room creation timed out. Check Steam connection and retry.",
						 sizeof(m_SteamHostStatus.m_aErrorKey));
			}
			for(int i = 0; i < m_PendingScreenshotContextCount;)
			{
				IGraphics::CScreenshotResult Screenshot;
				const CPlatformScreenshotContext Context = m_aPendingScreenshotContexts[i];
				if(!Graphics()->ConsumeScreenshotResult(&Screenshot, Context.m_RequestID))
				{
					i++;
					continue;
				}
				for(int j = i + 1; j < m_PendingScreenshotContextCount; j++)
					m_aPendingScreenshotContexts[j - 1] = m_aPendingScreenshotContexts[j];
				m_PendingScreenshotContextCount--;
				if(Screenshot.m_Success && Context.m_SyncToSteam &&
				   !m_pPlatformServices->RegisterScreenshot(
					   Screenshot.m_aAbsolutePath, Screenshot.m_Width, Screenshot.m_Height, Context))
					m_pConsole->Print(IConsole::OUTPUT_LEVEL_STANDARD,
									  "steam",
									  "Screenshot saved locally; Steam library registration was unavailable");
			}
			CPlatformPartyLaunch PartyLaunch;
			if(m_pPlatformServices->ConsumePartyLaunch(&PartyLaunch))
			{
				if(PartyLaunch.m_TargetType == PLATFORM_PARTY_TARGET_GAME_LOBBY)
				{
					if(!PartyLaunch.m_TargetLobbyID || !m_pPlatformServices->JoinLobby(PartyLaunch.m_TargetLobbyID))
					{
						m_ConnectionAsyncStatus.m_State = CLIENT_ASYNC_FAILED;
						m_ConnectionAsyncStatus.m_Stage = CLIENT_STAGE_JOINING_ROOM;
						str_copy(m_ConnectionAsyncStatus.m_aErrorKey,
								 "The party game room is no longer available.",
								 sizeof(m_ConnectionAsyncStatus.m_aErrorKey));
					}
				}
				else if(PartyLaunch.m_TargetType == PLATFORM_PARTY_TARGET_ADDRESS)
				{
					if(IsSafePlatformJoinAddress(PartyLaunch.m_aTargetAddress))
					{
						m_pPlatformServices->LeaveGameLobby();
						Connect(PartyLaunch.m_aTargetAddress);
					}
					else
						dbg_msg("platform", "ignored unsafe party join request");
				}
			}
			if(m_SteamHostStatus.m_State == CLIENT_ASYNC_WORKING &&
			   m_SteamHostStatus.m_Stage == CLIENT_STAGE_CREATING_ROOM && m_pPlatformServices->CurrentLobbyID())
			{
				m_SteamHostStatus.m_State = CLIENT_ASYNC_SUCCEEDED;
				m_SteamHostStatus.m_Progress = 1.0f;
			}
			if(m_PlatformAuthResponsePending)
				SendPlatformAuth(m_PlatformAuthPolicy, m_PlatformAuthRelayRequired);
			if(m_pPlatformServices->Available() && time_get() >= m_NextPlatformPresenceUpdate)
			{
				m_NextPlatformPresenceUpdate = time_get() + time_freq() * 5;
				CPlatformPresence Presence;
				mem_zero(&Presence, sizeof(Presence));
				Presence.m_State = PLATFORM_PRESENCE_MENU;
				if(State() == IClient::STATE_ONLINE)
				{
					Presence.m_State = PLATFORM_PRESENCE_PLAYING;
					str_copy(Presence.m_aMode, m_CurrentServerInfo.m_aGameType, sizeof(Presence.m_aMode));
					str_copy(Presence.m_aMap,
							 m_CurrentServerInfo.m_aMap[0] ? m_CurrentServerInfo.m_aMap : m_aCurrentMap,
							 sizeof(Presence.m_aMap));
					Presence.m_RoomPlayers = m_CurrentServerInfo.m_NumClients;
					Presence.m_RoomCapacity = m_CurrentServerInfo.m_MaxClients;
					Presence.m_ConnectVerified = IsSafePlatformJoinAddress(m_aServerAddressStr);
					str_copy(Presence.m_aConnect, m_aServerAddressStr, sizeof(Presence.m_aConnect));
				}
				else if(State() == IClient::STATE_CONNECTING || State() == IClient::STATE_LOADING)
					Presence.m_State = PLATFORM_PRESENCE_LOADING;
				else if(State() == IClient::STATE_DEMOPLAYBACK)
					Presence.m_State = PLATFORM_PRESENCE_REPLAY;
				m_pPlatformServices->SetRichPresence(Presence);
				if(State() == IClient::STATE_ONLINE)
				{
					CPlatformScreenshotContext Context;
					mem_zero(&Context, sizeof(Context));
					str_copy(Context.m_aLocation, Presence.m_aMap, sizeof(Context.m_aLocation));
					for(int i = 0; i < m_pPlatformServices->LobbyMemberCount() && Context.m_UserCount < 32; i++)
					{
						CPlatformUserInfo Info;
						if(m_pPlatformServices->LobbyMemberInfo(i, &Info))
							Context.m_aUsers[Context.m_UserCount++] = Info.m_UserID;
					}
					const char *pID = g_Config.m_ClModIds;
					while(*pID && Context.m_PublishedFileCount < 32)
					{
						unsigned long long ID = 0;
						int Length = 0;
						if(sscanf(pID, "%llu%n", &ID, &Length) != 1 || Length <= 0)
							break;
						Context.m_aPublishedFiles[Context.m_PublishedFileCount++] = ID;
						pID += Length;
						if(*pID == ',')
							pID++;
						else if(*pID)
							break;
					}
					m_pPlatformServices->SetScreenshotContext(Context);
				}
			}
			if(m_pPlatformServices->ConsumeListenServerStopRequest() && m_pListenServer)
			{
				CPlatformOperationStatus LobbyFailure;
				m_pPlatformServices->LobbyOperationStatus(&LobbyFailure);
				m_pPlatformServices->LeaveLobby();
				m_pListenServer->Stop();
				if(m_SteamHostStatus.m_State == CLIENT_ASYNC_WORKING)
				{
					m_SteamHostStatus.m_State = CLIENT_ASYNC_FAILED;
					str_copy(m_SteamHostStatus.m_aErrorKey,
							 LobbyFailure.m_State == CLIENT_ASYNC_FAILED && LobbyFailure.m_aErrorKey[0]
								 ? LobbyFailure.m_aErrorKey
								 : "Steam rejected room creation. Check your connection and retry.",
							 sizeof(m_SteamHostStatus.m_aErrorKey));
				}
				dbg_msg("steam", "room creation failed; Listen Server stopped");
			}
			char aJoinAddress[256];
			if(m_pPlatformServices->ConsumeJoinRequest(aJoinAddress, sizeof(aJoinAddress)))
			{
				if(IsSafePlatformJoinAddress(aJoinAddress))
					Connect(aJoinAddress);
				else
					dbg_msg("platform", "ignored unsafe join request");
			}
			char aJoinFailure[256];
			if(m_pPlatformServices->ConsumeJoinFailure(aJoinFailure, sizeof(aJoinFailure)))
			{
				m_ConnectionAsyncStatus.m_State = CLIENT_ASYNC_FAILED;
				m_ConnectionAsyncStatus.m_Stage = str_find(aJoinFailure, "Workshop") || str_find(aJoinFailure, "Mod")
													  ? CLIENT_STAGE_SYNCING_MODS
													  : CLIENT_STAGE_JOINING_ROOM;
				str_copy(
					m_ConnectionAsyncStatus.m_aErrorKey, aJoinFailure, sizeof(m_ConnectionAsyncStatus.m_aErrorKey));
				m_pConsole->Print(IConsole::OUTPUT_LEVEL_STANDARD, "steam", aJoinFailure);
			}
		}
		//
		VersionUpdate();

		// handle pending connects
		if(m_aCmdConnect[0])
		{
			str_copy(g_Config.m_UiServerAddress, m_aCmdConnect, sizeof(g_Config.m_UiServerAddress));
			Connect(m_aCmdConnect);
			m_aCmdConnect[0] = 0;
		}

		// handle pending headless/CLI demo video renders
		if(m_aCmdVideoDemo[0])
		{
			char aDemoPath[256];
			char aOutName[128];
			str_copy(aDemoPath, m_aCmdVideoDemo, sizeof(aDemoPath));
			str_copy(aOutName, m_aCmdVideoName, sizeof(aOutName));
			int Fps = m_CmdVideoFps > 0 ? m_CmdVideoFps : 30;
			m_aCmdVideoDemo[0] = 0;
			m_aCmdVideoName[0] = 0;
			m_CmdVideoFps = 0;
			const char *pErr = DemoPlayer_Play(aDemoPath, IStorage::TYPE_ALL);
			if(pErr || !VideoStart(aOutName, Fps))
			{
				m_pConsole->Print(IConsole::OUTPUT_LEVEL_STANDARD, "video", pErr ? pErr : "demo_render failed");
				if(m_CmdVideoQuitOnFinish)
					Quit();
			}
		}
		if(m_CmdVideoQuitOnFinish && ConsumeVideoFinished())
			Quit();

		// handle pending live OpenGL video capture once online
		if(m_aCmdLiveVideoName[0] && State() == IClient::STATE_ONLINE)
		{
			char aOutName[128];
			str_copy(aOutName, m_aCmdLiveVideoName, sizeof(aOutName));
			int Fps = m_CmdLiveVideoFps > 0 ? m_CmdLiveVideoFps : 30;
			m_aCmdLiveVideoName[0] = 0;
			m_CmdLiveVideoFps = 0;
			m_LiveVideoNextFrame = 0;
			if(!VideoStart(aOutName, Fps))
				m_pConsole->Print(IConsole::OUTPUT_LEVEL_STANDARD, "video", "live_video failed to start");
		}
		if(m_Video.IsRecording() && State() != IClient::STATE_DEMOPLAYBACK && State() != IClient::STATE_ONLINE)
		{
			m_VideoFinished = true;
			VideoStop();
			if(m_CmdVideoQuitOnFinish)
				Quit();
		}

		if(m_MouseIsFree)
			Input()->SetMouseModes(0);

		// update input
		if(Input()->Update())
			break; // SDL_QUIT

		// update sound
		Sound()->Update();

		// release focus
		if(!m_MouseIsFree && (Input()->MouseLeft() || (g_Config.m_DbgFocus && Input()->KeyPressed(KEY_ESCAPE))))
		{
			m_MouseModes = Input()->GetMouseModes();
			Input()->SetMouseModes(0);
			m_MouseIsFree = true;
		}
		// The editor reads an absolute cursor. Restoring the gameplay grab here
		// warps that cursor to the center, so only the middle of the view hits.
		if(m_MouseIsFree && !g_Config.m_ClEditor && (Input()->MouseEntered() || Input()->KeyPressed(KEY_MOUSE_1)))
		{
			Input()->SetMouseModes(m_MouseModes);
			m_MouseIsFree = false;
		}

		// panic quit button
		if(Input()->KeyPressed(KEY_LCTRL) && Input()->KeyPressed(KEY_LSHIFT) && Input()->KeyPressed(KEY_Q))
		{
			Quit();
			break;
		}

		if(Input()->KeyPressed(KEY_LCTRL) && Input()->KeyPressed(KEY_LSHIFT) && Input()->KeyDown(KEY_D))
			g_Config.m_Debug ^= 1;

		if(Input()->KeyPressed(KEY_LCTRL) && Input()->KeyPressed(KEY_LSHIFT) && Input()->KeyDown(KEY_G))
			g_Config.m_DbgGraphs ^= 1;

		if(Input()->KeyPressed(KEY_LCTRL) && Input()->KeyPressed(KEY_LSHIFT) && Input()->KeyDown(KEY_E))
			g_Config.m_ClEditor = g_Config.m_ClEditor ^ 1;

		/*
		if(!gfx_window_open())
			break;
		*/

		// render
		{
			if(g_Config.m_ClEditor)
			{
				if(!m_EditorActive)
				{
					GameClient()->OnActivateEditor();
					m_MouseModes = Input()->GetMouseModes();
					m_ShowCursor = Input()->ShowCursor(0);
					Input()->ShowCursor(0);
					m_EditorActive = true;
				}
				Input()->SetMouseModes(0);
			}
			else if(m_EditorActive)
			{
				Input()->SetMouseModes(m_MouseModes);
				Input()->ShowCursor(m_ShowCursor);
				m_EditorActive = false;
			}

			Update();

			if(!g_Config.m_GfxAsyncRender || m_pGraphics->IsIdle() || m_Video.IsRecording())
			{
				m_RenderFrames++;

				// update frametime
				int64 Now = time_get();
				m_RenderFrameTime = (Now - m_LastRenderTime) / (float)time_freq();
				if(m_RenderFrameTime < m_RenderFrameTimeLow)
					m_RenderFrameTimeLow = m_RenderFrameTime;
				if(m_RenderFrameTime > m_RenderFrameTimeHigh)
					m_RenderFrameTimeHigh = m_RenderFrameTime;
				m_FpsGraph.Add(1.0f / m_RenderFrameTime, 1, 1, 1);

				m_LastRenderTime = Now;

				// when we are stress testing only render every 10th frame
				if(m_Video.IsRecording() || !g_Config.m_DbgStress || (m_RenderFrames % 10) == 0)
				{
					if(!m_EditorActive)
						Render();
					else
					{
						m_pEditor->UpdateAndRender();
						DebugRender();
					}
					if(m_Video.IsRecording())
						VideoRecordFrame();
					// All request owners have now had a chance to consume results
					// from the previous swap. Discard completions for local-only
					// screenshots so the bounded result queue cannot fill up.
					IGraphics::CScreenshotResult UnclaimedScreenshot;
					while(Graphics()->ConsumeScreenshotResult(&UnclaimedScreenshot))
					{
					}
					m_pGraphics->Swap();
				}
			}
		}

		AutoScreenshot_Cleanup();

		// check conditions
		if(State() == IClient::STATE_QUITING)
			break;

		// beNice
		if(g_Config.m_ClCpuThrottle)
			thread_sleep(g_Config.m_ClCpuThrottle);
		else if(g_Config.m_DbgStress || !m_pGraphics->WindowActive())
			thread_sleep(5);

		if(g_Config.m_DbgHitch)
		{
			thread_sleep(g_Config.m_DbgHitch);
			g_Config.m_DbgHitch = 0;
		}

		/*
		if(ReportTime < time_get())
		{
			if(0 && g_Config.m_Debug)
			{
				dbg_msg("client/report", "fps=%.02f (%.02f %.02f) netstate=%d",
					m_Frames/(float)(ReportInterval/time_freq()),
					1.0f/m_RenderFrameTimeHigh,
					1.0f/m_RenderFrameTimeLow,
					m_NetClient.State());
			}
			m_RenderFrameTimeLow = 1;
			m_RenderFrameTimeHigh = 0;
			m_RenderFrames = 0;
			ReportTime += ReportInterval;
		}*/

		// update local time
		m_LocalTime = (time_get() - m_LocalStartTime) / (float)time_freq();
	}

	GameClient()->OnShutdown();
	Disconnect();
	if(m_pPlatformServices)
		m_pPlatformServices->LeaveLobby();
	if(m_pListenServer)
	{
		m_pListenServer->Stop();
		delete m_pListenServer;
		m_pListenServer = 0;
	}
	m_NetClient.Close();

	m_pGraphics->Shutdown();
	m_pSound->Shutdown();
	m_pGamepad->Shutdown();
	if(m_pPlatformServices)
		m_pPlatformServices->Shutdown();

	// shutdown SDL
	{
		SDL_Quit();
	}
}

void CClient::Con_Connect(IConsole::IResult *pResult, void *pUserData)
{
	CClient *pSelf = (CClient *)pUserData;
	str_copy(pSelf->m_aCmdConnect, pResult->GetString(0), sizeof(pSelf->m_aCmdConnect));
}

void CClient::Con_Disconnect(IConsole::IResult *pResult, void *pUserData)
{
	CClient *pSelf = (CClient *)pUserData;
	pSelf->Disconnect();
}

void CClient::Con_Quit(IConsole::IResult *pResult, void *pUserData)
{
	CClient *pSelf = (CClient *)pUserData;
	pSelf->Quit();
}

void CClient::Con_Minimize(IConsole::IResult *pResult, void *pUserData)
{
	CClient *pSelf = (CClient *)pUserData;
	pSelf->Graphics()->Minimize();
}

void CClient::Con_Ping(IConsole::IResult *pResult, void *pUserData)
{
	CClient *pSelf = (CClient *)pUserData;

	CMsgPacker Msg(NETMSG_PING);
	pSelf->SendMsgEx(&Msg, 0);
	pSelf->m_PingStartTime = time_get();
}

void CClient::AutoScreenshot_Start()
{
	if(g_Config.m_ClAutoScreenshot)
	{
		CPlatformScreenshotContext Context;
		mem_zero(&Context, sizeof(Context));
		Context.m_RequestID = Graphics()->TakeScreenshot("auto/autoscreen");
		Context.m_SyncToSteam = g_Config.m_ClAutoScreenshotSteam != 0;
		str_copy(Context.m_aLocation,
				 m_CurrentServerInfo.m_aMap[0] ? m_CurrentServerInfo.m_aMap : m_aCurrentMap,
				 sizeof(Context.m_aLocation));
		QueueScreenshotContext(Context);
		m_AutoScreenshotRecycle = true;
	}
}

void CClient::QueueScreenshotContext(const CPlatformScreenshotContext &Context)
{
	if(!Context.m_RequestID)
		return;
	if(m_PendingScreenshotContextCount >=
	   (int)(sizeof(m_aPendingScreenshotContexts) / sizeof(m_aPendingScreenshotContexts[0])))
	{
		for(int i = 1; i < m_PendingScreenshotContextCount; i++)
			m_aPendingScreenshotContexts[i - 1] = m_aPendingScreenshotContexts[i];
		m_PendingScreenshotContextCount--;
	}
	m_aPendingScreenshotContexts[m_PendingScreenshotContextCount++] = Context;
	if(m_pPlatformServices)
		m_pPlatformServices->SetScreenshotContext(Context);
}

void CClient::AutoScreenshot_Cleanup()
{
	if(m_AutoScreenshotRecycle)
	{
		if(g_Config.m_ClAutoScreenshotMax)
		{
			// clean up auto taken screens
			CFileCollection AutoScreens;
			AutoScreens.Init(Storage(), "screenshots/auto", "autoscreen", ".png", g_Config.m_ClAutoScreenshotMax);
		}
		m_AutoScreenshotRecycle = false;
	}
}

void CClient::Con_Screenshot(IConsole::IResult *pResult, void *pUserData)
{
	CClient *pSelf = (CClient *)pUserData;
	CPlatformScreenshotContext Context;
	mem_zero(&Context, sizeof(Context));
	Context.m_RequestID = pSelf->Graphics()->TakeScreenshot(0);
	Context.m_SyncToSteam = true;
	str_copy(Context.m_aLocation,
			 pSelf->m_CurrentServerInfo.m_aMap[0] ? pSelf->m_CurrentServerInfo.m_aMap : pSelf->m_aCurrentMap,
			 sizeof(Context.m_aLocation));
	if(pSelf->m_pPlatformServices)
	{
		for(int i = 0; i < pSelf->m_pPlatformServices->LobbyMemberCount() && i < 32; i++)
		{
			CPlatformUserInfo Info;
			if(pSelf->m_pPlatformServices->LobbyMemberInfo(i, &Info))
				Context.m_aUsers[Context.m_UserCount++] = Info.m_UserID;
		}
		const char *pID = g_Config.m_ClModIds;
		while(*pID && Context.m_PublishedFileCount < 32)
		{
			unsigned long long ID = 0;
			int Length = 0;
			if(sscanf(pID, "%llu%n", &ID, &Length) != 1 || Length <= 0)
				break;
			Context.m_aPublishedFiles[Context.m_PublishedFileCount++] = ID;
			pID += Length;
			if(*pID == ',')
				pID++;
			else if(*pID)
				break;
		}
	}
	pSelf->QueueScreenshotContext(Context);
}

void CClient::Con_Rcon(IConsole::IResult *pResult, void *pUserData)
{
	CClient *pSelf = (CClient *)pUserData;
	pSelf->Rcon(pResult->GetString(0));
}

void CClient::Con_RconAuth(IConsole::IResult *pResult, void *pUserData)
{
	CClient *pSelf = (CClient *)pUserData;
	pSelf->RconAuth("", pResult->GetString(0));
}

void CClient::Con_AddFavorite(IConsole::IResult *pResult, void *pUserData)
{
	CClient *pSelf = (CClient *)pUserData;
	NETADDR Addr;
	if(net_addr_from_str(&Addr, pResult->GetString(0)) == 0)
		pSelf->m_ServerBrowser.AddFavorite(Addr);
}

void CClient::Con_RemoveFavorite(IConsole::IResult *pResult, void *pUserData)
{
	CClient *pSelf = (CClient *)pUserData;
	NETADDR Addr;
	if(net_addr_from_str(&Addr, pResult->GetString(0)) == 0)
		pSelf->m_ServerBrowser.RemoveFavorite(Addr);
}

const char *CClient::DemoPlayer_Play(const char *pFilename, int StorageType)
{
	int Crc;
	const char *pError;
	Disconnect();
	m_NetClient.ResetErrorString();

	// try to start playback
	m_DemoPlayer.SetListner(this);

	if(m_DemoPlayer.Load(Storage(), m_pConsole, pFilename, StorageType))
		return "error loading demo";

	// load map
	Crc = (m_DemoPlayer.Info()->m_Header.m_aMapCrc[0] << 24) | (m_DemoPlayer.Info()->m_Header.m_aMapCrc[1] << 16) |
		  (m_DemoPlayer.Info()->m_Header.m_aMapCrc[2] << 8) | (m_DemoPlayer.Info()->m_Header.m_aMapCrc[3]);
	pError = LoadMapSearch(m_DemoPlayer.Info()->m_Header.m_aMapName, Crc);
	if(pError)
	{
		DisconnectWithReason(pError);
		return pError;
	}

	GameClient()->OnConnected();

	// setup buffers
	mem_zero(m_aDemorecSnapshotData, sizeof(m_aDemorecSnapshotData));

	m_aSnapshots[SNAP_CURRENT] = &m_aDemorecSnapshotHolders[SNAP_CURRENT];
	m_aSnapshots[SNAP_PREV] = &m_aDemorecSnapshotHolders[SNAP_PREV];

	m_aSnapshots[SNAP_CURRENT]->m_pSnap = (CSnapshot *)m_aDemorecSnapshotData[SNAP_CURRENT][0];
	m_aSnapshots[SNAP_CURRENT]->m_pAltSnap = (CSnapshot *)m_aDemorecSnapshotData[SNAP_CURRENT][1];
	m_aSnapshots[SNAP_CURRENT]->m_SnapSize = 0;
	m_aSnapshots[SNAP_CURRENT]->m_Tick = -1;

	m_aSnapshots[SNAP_PREV]->m_pSnap = (CSnapshot *)m_aDemorecSnapshotData[SNAP_PREV][0];
	m_aSnapshots[SNAP_PREV]->m_pAltSnap = (CSnapshot *)m_aDemorecSnapshotData[SNAP_PREV][1];
	m_aSnapshots[SNAP_PREV]->m_SnapSize = 0;
	m_aSnapshots[SNAP_PREV]->m_Tick = -1;

	// enter demo playback state
	SetState(IClient::STATE_DEMOPLAYBACK);

	m_DemoPlayer.Play();
	GameClient()->OnEnterGame();

	return 0;
}

void CClient::Con_Play(IConsole::IResult *pResult, void *pUserData)
{
	CClient *pSelf = (CClient *)pUserData;
	pSelf->DemoPlayer_Play(pResult->GetString(0), IStorage::TYPE_ALL);
}

void CClient::DemoRecorder_Start(const char *pFilename, bool WithTimestamp)
{
	if(State() != IClient::STATE_ONLINE)
	{
		m_pConsole->Print(IConsole::OUTPUT_LEVEL_STANDARD, "demorec/record", "client is not online");
		return;
	}

	char aFilename[128];
	if(WithTimestamp)
	{
		char aDate[20];
		str_timestamp(aDate, sizeof(aDate));
		str_format(aFilename, sizeof(aFilename), "demos/%s_%s.demo", pFilename, aDate);
	}
	else
		str_format(aFilename, sizeof(aFilename), "demos/%s.demo", pFilename);

	char aFolder[128];
	str_copy(aFolder, aFilename, sizeof(aFolder));
	for(int i = str_length(aFolder) - 1; i >= 0; i--)
	{
		if(aFolder[i] == '/')
		{
			aFolder[i] = 0;
			for(int k = 1; aFolder[k]; k++)
			{
				if(aFolder[k] == '/')
				{
					aFolder[k] = 0;
					Storage()->CreateFolder(aFolder, IStorage::TYPE_SAVE);
					aFolder[k] = '/';
				}
			}
			Storage()->CreateFolder(aFolder, IStorage::TYPE_SAVE);
			break;
		}
	}

	if(m_DemoRecorder.Start(
		   Storage(), m_pConsole, aFilename, GameClient()->NetVersion(), m_aCurrentMap, m_CurrentMapCrc, "client") < 0)
		m_pConsole->Print(IConsole::OUTPUT_LEVEL_STANDARD, "demorec/record", "recording failed");
	else
	{
		char aBuf[256];
		if(g_Config.m_ClStreamerMode)
			str_format(aBuf, sizeof(aBuf), "recording to 'demos/***.demo'");
		else
			str_format(aBuf, sizeof(aBuf), "recording to '%s'", aFilename);
		m_pConsole->Print(IConsole::OUTPUT_LEVEL_STANDARD, "demorec/record", aBuf);
	}
}

void CClient::DemoRecorder_HandleAutoStart()
{
	if(g_Config.m_ClAutoDemoRecord)
	{
		DemoRecorder_Stop();
		DemoRecorder_Start("auto/autorecord", true);
		if(g_Config.m_ClAutoDemoMax)
		{
			// clean up auto recorded demos
			CFileCollection AutoDemos;
			AutoDemos.Init(Storage(), "demos/auto", "autorecord", ".demo", g_Config.m_ClAutoDemoMax);
		}
	}
}

void CClient::DemoRecorder_Stop()
{
	m_DemoRecorder.Stop();
}

void CClient::DemoRecorder_AddDemoMarker()
{
	m_DemoRecorder.AddDemoMarker();
}

void CClient::Con_Record(IConsole::IResult *pResult, void *pUserData)
{
	CClient *pSelf = (CClient *)pUserData;
	if(pResult->NumArguments())
		pSelf->DemoRecorder_Start(pResult->GetString(0), false);
	else
		pSelf->DemoRecorder_Start("demo", true);
}

void CClient::Con_StopRecord(IConsole::IResult *pResult, void *pUserData)
{
	CClient *pSelf = (CClient *)pUserData;
	pSelf->DemoRecorder_Stop();
}

void CClient::Con_AddDemoMarker(IConsole::IResult *pResult, void *pUserData)
{
	CClient *pSelf = (CClient *)pUserData;
	pSelf->DemoRecorder_AddDemoMarker();
}

void CClient::Con_DemoRender(IConsole::IResult *pResult, void *pUserData)
{
	CClient *pSelf = (CClient *)pUserData;
	str_copy(pSelf->m_aCmdVideoDemo, pResult->GetString(0), sizeof(pSelf->m_aCmdVideoDemo));
	str_copy(pSelf->m_aCmdVideoName, pResult->GetString(1), sizeof(pSelf->m_aCmdVideoName));
	pSelf->m_CmdVideoFps = pResult->NumArguments() >= 3 ? pResult->GetInteger(2) : 30;
	pSelf->m_CmdVideoQuitOnFinish = true;
}

void CClient::Con_LiveVideo(IConsole::IResult *pResult, void *pUserData)
{
	CClient *pSelf = (CClient *)pUserData;
	str_copy(pSelf->m_aCmdLiveVideoName, pResult->GetString(0), sizeof(pSelf->m_aCmdLiveVideoName));
	pSelf->m_CmdLiveVideoFps = pResult->NumArguments() >= 2 ? pResult->GetInteger(1) : 30;
	pSelf->m_CmdVideoQuitOnFinish = true;
}

void CClient::Con_SteamLobbyCreate(IConsole::IResult *pResult, void *pUserData)
{
	CClient *pClient = static_cast<CClient *>(pUserData);
	EPlatformLobbyVisibility Visibility = PLATFORM_LOBBY_FRIENDS;
	if(pResult->NumArguments() > 0)
	{
		const char *pVisibility = pResult->GetString(0);
		if(str_comp_nocase(pVisibility, "private") == 0)
			Visibility = PLATFORM_LOBBY_INVITE_ONLY;
		else if(str_comp_nocase(pVisibility, "public") == 0)
			Visibility = PLATFORM_LOBBY_PUBLIC;
	}
	CHostGameSettings Settings;
	mem_zero(&Settings, sizeof(Settings));
	Settings.m_Visibility = Visibility;
	Settings.m_MaxClients = clamp(g_Config.m_ClLocalServerMaxClients, 1, (int)MAX_CLIENTS);
	str_copy(Settings.m_aName,
			 g_Config.m_ClLocalServerName[0] ? g_Config.m_ClLocalServerName : "Steam room",
			 sizeof(Settings.m_aName));
	str_copy(Settings.m_aPassword, g_Config.m_ClLocalServerPassword, sizeof(Settings.m_aPassword));
	str_copy(Settings.m_aMap, g_Config.m_SvMap, sizeof(Settings.m_aMap));
	str_copy(Settings.m_aGameType, g_Config.m_SvGametype, sizeof(Settings.m_aGameType));
	str_copy(Settings.m_aModHash, g_Config.m_ClModHash, sizeof(Settings.m_aModHash));
	str_copy(Settings.m_aModIDs, g_Config.m_ClModIds, sizeof(Settings.m_aModIDs));
	str_copy(Settings.m_aChallengeScript, g_Config.m_ClChallengeScript, sizeof(Settings.m_aChallengeScript));
	str_copy(Settings.m_aChallengeContentHash,
		g_Config.m_ClChallengeContentHash,
		sizeof(Settings.m_aChallengeContentHash));
	if(pClient->StartSteamHostedGame(Settings))
		pClient->m_pConsole->Print(IConsole::OUTPUT_LEVEL_STANDARD, "steam", "Creating Steam Lobby...");
	else
		pClient->m_pConsole->Print(IConsole::OUTPUT_LEVEL_STANDARD, "steam", pClient->m_SteamHostStatus.m_aErrorKey);
}

bool CClient::StartSteamHostedGame(const CHostGameSettings &Host)
{
	mem_zero(&m_SteamHostStatus, sizeof(m_SteamHostStatus));
	m_SteamHostStatusStartTime = 0;
	if(!m_pPlatformServices || !m_pPlatformServices->Available() || !m_pListenServer ||
	   !m_pPlatformServices->RelayListenTransport())
	{
		m_SteamHostStatus.m_State = CLIENT_ASYNC_FAILED;
		str_copy(m_SteamHostStatus.m_aErrorKey,
				 "Steam hosting is unavailable. Start Steam and try again.",
				 sizeof(m_SteamHostStatus.m_aErrorKey));
		return false;
	}
	if(m_pListenServer->Running())
		StopSteamHostedGame();
	m_SteamHostStatus.m_State = CLIENT_ASYNC_WORKING;
	m_SteamHostStatus.m_Stage = CLIENT_STAGE_STARTING_SERVER;

	CListenServerSettings Settings;
	mem_zero(&Settings, sizeof(Settings));
	const int PreferredPort = clamp(g_Config.m_ClLocalServerPort, 1024, 65535);
	Settings.m_Port = -1;
	for(int Offset = 0; Offset < 10; Offset++)
	{
		const int Candidate =
			PreferredPort + Offset <= 65535 ? PreferredPort + Offset : 1024 + PreferredPort + Offset - 65536;
		NETADDR BindAddress;
		mem_zero(&BindAddress, sizeof(BindAddress));
		BindAddress.type = NETTYPE_IPV4;
		BindAddress.ip[0] = 127;
		BindAddress.ip[3] = 1;
		BindAddress.port = Candidate;
		NETSOCKET Probe = net_udp_create(BindAddress);
		if(Probe.type == NETTYPE_INVALID)
			continue;
		net_udp_close(Probe);
		Settings.m_Port = Candidate;
		break;
	}
	if(Settings.m_Port < 0)
	{
		m_SteamHostStatus.m_State = CLIENT_ASYNC_FAILED;
		str_copy(m_SteamHostStatus.m_aErrorKey,
				 "The preferred port and the next nine ports are already in use.",
				 sizeof(m_SteamHostStatus.m_aErrorKey));
		return false;
	}
	if(Settings.m_Port != PreferredPort)
		dbg_msg("steam", "preferred room port %d is busy; using %d", PreferredPort, Settings.m_Port);
	Settings.m_MaxClients = clamp(Host.m_MaxClients, 1, (int)MAX_CLIENTS);
	Settings.m_SteamAuth = 1;
	Settings.m_MapGen = Host.m_MapGen;
	Settings.m_MapGenLevel = max(1, Host.m_Difficulty);
	Settings.m_MapGenSeed = clamp(Host.m_Seed, 0, 0x7FFFFFFF);
	Settings.m_MapGenRandomSeed = Host.m_RandomSeed;
	// Bots occupy logical high client IDs and do not consume Relay connection
	// slots. sv_bots is a population target, not a count bounded by human slots.
	Settings.m_Bots = clamp(Host.m_Bots, 0, 30);
	Settings.m_BotLevel = clamp(Host.m_BotLevel, 1, 30);
	const bool Extraction = str_comp(Host.m_aGameType, "extract") == 0;
	const bool Roam = str_comp(Host.m_aGameType, "roam") == 0;
	const int ModeRule = Roam && Host.m_ModeRule <= 0 ? g_Config.m_ClLocalServerRoamCheckpoints : Host.m_ModeRule;
	Settings.m_ScoreLimit = Extraction || Roam ? 0 : ModeRule;
	Settings.m_TimeLimit = Extraction ? ModeRule : 0;
	Settings.m_RoamCheckpoints = Roam ? clamp(ModeRule, 3, 63) : 23;
	Settings.m_PveRoguelite = Host.m_Roguelite;
	Settings.m_PveContracts = Host.m_Contracts;
	Settings.m_InvasionUseCheckpoint = Host.m_UseCheckpoint;
	Settings.m_ExpeditionSlot = Host.m_ExpeditionSlot;
	str_copy(Settings.m_aBindAddress, "127.0.0.1", sizeof(Settings.m_aBindAddress));
	str_copy(Settings.m_aName, Host.m_aName, sizeof(Settings.m_aName));
	str_copy(Settings.m_aPassword, Host.m_aPassword, sizeof(Settings.m_aPassword));
	str_copy(Settings.m_aMap, Host.m_aMap, sizeof(Settings.m_aMap));
	str_copy(Settings.m_aGameType, Host.m_aGameType, sizeof(Settings.m_aGameType));
	str_copy(Settings.m_aConfig, Host.m_aConfig, sizeof(Settings.m_aConfig));
	str_copy(Settings.m_aModHash, Host.m_aModHash, sizeof(Settings.m_aModHash));
	str_copy(Settings.m_aModIDs, Host.m_aModIDs, sizeof(Settings.m_aModIDs));
	str_copy(Settings.m_aChallengeScript, Host.m_aChallengeScript, sizeof(Settings.m_aChallengeScript));
	str_copy(Settings.m_aChallengeContentHash,
		Host.m_aChallengeContentHash,
		sizeof(Settings.m_aChallengeContentHash));
	if(!m_pListenServer->Start(m_pPlatformServices->RelayListenTransport(), Settings))
	{
		m_SteamHostStatus.m_State = CLIENT_ASYNC_FAILED;
		str_copy(m_SteamHostStatus.m_aErrorKey,
				 "The Steam room server could not start. Check the log and retry.",
				 sizeof(m_SteamHostStatus.m_aErrorKey));
		return false;
	}
	for(int Attempt = 0; Attempt < 200 && m_pListenServer->Running() && !m_pListenServer->Ready(); Attempt++)
		thread_sleep(5);
	if(!m_pListenServer->Ready())
	{
		m_pListenServer->Stop();
		m_SteamHostStatus.m_State = CLIENT_ASYNC_FAILED;
		str_copy(m_SteamHostStatus.m_aErrorKey,
				 "The Steam room server did not become ready. Retry or create a LAN game.",
				 sizeof(m_SteamHostStatus.m_aErrorKey));
		return false;
	}
	m_SteamHostStatus.m_Progress = 0.65f;
	m_SteamHostStatus.m_Stage = CLIENT_STAGE_CREATING_ROOM;
	m_SteamHostStatusStartTime = time_get();
	if(!m_pPlatformServices->CreateLobby((EPlatformLobbyVisibility)clamp(Host.m_Visibility,
																		 (int)PLATFORM_LOBBY_INVITE_ONLY,
																		 (int)PLATFORM_LOBBY_PUBLIC),
										 Settings.m_MaxClients,
										 Settings.m_Port))
	{
		CPlatformOperationStatus LobbyFailure;
		m_pPlatformServices->LobbyOperationStatus(&LobbyFailure);
		m_pListenServer->Stop();
		m_SteamHostStatusStartTime = 0;
		m_SteamHostStatus.m_State = CLIENT_ASYNC_FAILED;
		str_copy(m_SteamHostStatus.m_aErrorKey,
				 LobbyFailure.m_State == CLIENT_ASYNC_FAILED && LobbyFailure.m_aErrorKey[0]
					 ? LobbyFailure.m_aErrorKey
					 : "Steam rejected room creation. Check your connection and retry.",
				 sizeof(m_SteamHostStatus.m_aErrorKey));
		return false;
	}
	return true;
}

void CClient::StopSteamHostedGame()
{
	if(m_pPlatformServices)
	{
		m_pPlatformServices->LeaveLobby();
		CPlatformPartyState Party;
		if(m_pPlatformServices->PartyState(&Party) && Party.m_LocalOwner)
			m_pPlatformServices->ClearPartyTarget();
	}
	if(m_pListenServer)
		m_pListenServer->Stop();
	mem_zero(&m_SteamHostStatus, sizeof(m_SteamHostStatus));
	m_SteamHostStatusStartTime = 0;
}

void CClient::SteamHostedGameStatus(CClientAsyncStatus *pStatus) const
{
	if(pStatus)
		*pStatus = m_SteamHostStatus;
}

void CClient::ConnectionStatus(CClientAsyncStatus *pStatus) const
{
	if(!pStatus)
		return;
	mem_zero(pStatus, sizeof(*pStatus));
	if(m_ConnectionAsyncStatus.m_State == CLIENT_ASYNC_FAILED)
	{
		*pStatus = m_ConnectionAsyncStatus;
		return;
	}
	if(State() == STATE_CONNECTING)
	{
		pStatus->m_State = CLIENT_ASYNC_WORKING;
		pStatus->m_Stage = CLIENT_STAGE_CONNECTING;
	}
	else if(State() == STATE_LOADING)
	{
		pStatus->m_State = CLIENT_ASYNC_WORKING;
		pStatus->m_Stage = CLIENT_STAGE_LOADING_MAP;
		pStatus->m_Progress =
			m_MapdownloadTotalsize > 0 ? clamp(m_MapdownloadAmount / (float)m_MapdownloadTotalsize, 0.0f, 1.0f) : 0.0f;
	}
	else if(State() == STATE_ONLINE)
	{
		pStatus->m_State = CLIENT_ASYNC_SUCCEEDED;
		pStatus->m_Progress = 1.0f;
	}
}

void CClient::Con_SteamLobbyInvite(IConsole::IResult *pResult, void *pUserData)
{
	CClient *pClient = static_cast<CClient *>(pUserData);
	if(!pClient->m_pPlatformServices || !pClient->m_pPlatformServices->OpenLobbyInviteDialog())
		pClient->m_pConsole->Print(
			IConsole::OUTPUT_LEVEL_STANDARD, "steam", "Create or join a Steam Lobby before inviting friends");
}

void CClient::Con_SteamLobbyLeave(IConsole::IResult *pResult, void *pUserData)
{
	CClient *pClient = static_cast<CClient *>(pUserData);
	pClient->StopSteamHostedGame();
}

void CClient::Con_SteamLobbyStatus(IConsole::IResult *pResult, void *pUserData)
{
	CClient *pClient = static_cast<CClient *>(pUserData);
	char aBuffer[128];
	str_format(aBuffer,
			   sizeof(aBuffer),
			   "Steam Lobby: %llu",
			   pClient->m_pPlatformServices ? pClient->m_pPlatformServices->CurrentLobbyID() : 0);
	pClient->m_pConsole->Print(IConsole::OUTPUT_LEVEL_STANDARD, "steam", aBuffer);
}

void CClient::Con_SteamLobbyRefresh(IConsole::IResult *pResult, void *pUserData)
{
	CClient *p = static_cast<CClient *>(pUserData);
	if(!p->m_pPlatformServices || !p->m_pPlatformServices->RefreshLobbyList())
		p->m_pConsole->Print(IConsole::OUTPUT_LEVEL_STANDARD, "steam", "Unable to request Steam Lobby list");
}

void CClient::Con_SteamLobbyList(IConsole::IResult *pResult, void *pUserData)
{
	CClient *p = static_cast<CClient *>(pUserData);
	if(!p->m_pPlatformServices)
		return;
	for(int i = 0; i < p->m_pPlatformServices->LobbyCount(); i++)
	{
		CPlatformLobbyInfo Info;
		if(!p->m_pPlatformServices->LobbyInfo(i, &Info))
			continue;
		char aBuf[512];
		str_format(aBuf,
				   sizeof(aBuf),
				   "%llu host='%s' steamid=%llu mode=%s map=%s region=%s players=%d/%d password=%d modded=%d friend=%d",
				   Info.m_LobbyID,
				   Info.m_aHostName,
				   Info.m_HostSteamID,
				   Info.m_aGameType,
				   Info.m_aMap,
				   Info.m_aRegion,
				   Info.m_Members,
				   Info.m_MaxMembers,
				   Info.m_Password ? 1 : 0,
				   Info.m_Modded ? 1 : 0,
				   Info.m_FriendHosted ? 1 : 0);
		p->m_pConsole->Print(IConsole::OUTPUT_LEVEL_STANDARD, "steam-lobby", aBuf);
	}
}

void CClient::Con_SteamLobbyJoin(IConsole::IResult *pResult, void *pUserData)
{
	CClient *p = static_cast<CClient *>(pUserData);
	unsigned long long ID = 0;
	char Trailing = 0;
	if(!p->m_pPlatformServices || sscanf(pResult->GetString(0), "%llu%c", &ID, &Trailing) != 1 || !ID ||
	   !p->m_pPlatformServices->JoinLobby(ID))
		p->m_pConsole->Print(IConsole::OUTPUT_LEVEL_STANDARD, "steam", "Unable to join Steam Lobby");
}

void CClient::Con_SteamWorkshopRefresh(IConsole::IResult *pResult, void *pUserData)
{
	CClient *pClient = static_cast<CClient *>(pUserData);
	const int Count = pClient->m_pPlatformServices ? pClient->m_pPlatformServices->RefreshWorkshopItems() : 0;
	char aBuf[128];
	str_format(aBuf,
			   sizeof(aBuf),
			   "Workshop items refreshed: %d, collection hash: %s",
			   Count,
			   g_Config.m_ClModHash[0] ? g_Config.m_ClModHash : "none");
	pClient->m_pConsole->Print(IConsole::OUTPUT_LEVEL_STANDARD, "steam", aBuf);
}

void CClient::Con_SteamWorkshopList(IConsole::IResult *pResult, void *pUserData)
{
	CClient *pClient = static_cast<CClient *>(pUserData);
	if(!pClient->m_pPlatformServices)
		return;
	pClient->m_pPlatformServices->RefreshWorkshopItems();
	for(int i = 0; i < pClient->m_pPlatformServices->WorkshopItemCount(); i++)
	{
		CPlatformWorkshopItem Item;
		if(!pClient->m_pPlatformServices->WorkshopItem(i, &Item))
			continue;
		char aBuf[512];
		str_format(aBuf,
				   sizeof(aBuf),
				   "%llu state=0x%x valid=%d download=%llu/%llu name='%s' version='%s' error='%s'",
				   Item.m_PublishedFileID,
				   Item.m_State,
				   Item.m_Valid ? 1 : 0,
				   Item.m_Downloaded,
				   Item.m_Total,
				   Item.m_aName,
				   Item.m_aVersion,
				   Item.m_aError);
		pClient->m_pConsole->Print(IConsole::OUTPUT_LEVEL_STANDARD, "workshop", aBuf);
	}
}

static bool ParseWorkshopID(const char *pText, unsigned long long *pID)
{
	char Trailing = 0;
	return pText && pID && sscanf(pText, "%llu%c", pID, &Trailing) == 1 && *pID != 0;
}
void CClient::Con_SteamWorkshopDisable(IConsole::IResult *pResult, void *pUserData)
{
	CClient *p = static_cast<CClient *>(pUserData);
	unsigned long long ID = 0;
	if(!ParseWorkshopID(pResult->GetString(0), &ID) || !p->m_pPlatformServices ||
	   !p->m_pPlatformServices->SetWorkshopItemDisabled(ID, true))
		p->m_pConsole->Print(IConsole::OUTPUT_LEVEL_STANDARD, "workshop", "Unable to disable Workshop item");
}
void CClient::Con_SteamWorkshopEnable(IConsole::IResult *pResult, void *pUserData)
{
	CClient *p = static_cast<CClient *>(pUserData);
	unsigned long long ID = 0;
	if(!ParseWorkshopID(pResult->GetString(0), &ID) || !p->m_pPlatformServices ||
	   !p->m_pPlatformServices->SetWorkshopItemDisabled(ID, false))
		p->m_pConsole->Print(IConsole::OUTPUT_LEVEL_STANDARD, "workshop", "Unable to enable Workshop item");
}
void CClient::Con_SteamWorkshopUnsubscribe(IConsole::IResult *pResult, void *pUserData)
{
	CClient *p = static_cast<CClient *>(pUserData);
	unsigned long long ID = 0;
	if(!ParseWorkshopID(pResult->GetString(0), &ID) || !p->m_pPlatformServices ||
	   !p->m_pPlatformServices->UnsubscribeWorkshopItem(ID))
		p->m_pConsole->Print(IConsole::OUTPUT_LEVEL_STANDARD, "workshop", "Unable to unsubscribe Workshop item");
}
void CClient::Con_SteamWorkshopOpen(IConsole::IResult *pResult, void *pUserData)
{
	CClient *p = static_cast<CClient *>(pUserData);
	unsigned long long ID = 0;
	if(!ParseWorkshopID(pResult->GetString(0), &ID) || !p->m_pPlatformServices ||
	   !p->m_pPlatformServices->OpenWorkshopItemPage(ID))
		p->m_pConsole->Print(IConsole::OUTPUT_LEVEL_STANDARD, "workshop", "Unable to open Workshop community page");
}
void CClient::Con_SteamWorkshopSelect(IConsole::IResult *pResult, void *pUserData)
{
	str_copy(g_Config.m_ClModIds, pResult->GetString(0), sizeof(g_Config.m_ClModIds));
	Con_SteamWorkshopRefresh(pResult, pUserData);
}
void CClient::Con_SteamWorkshopCreate(IConsole::IResult *pResult, void *pUserData)
{
	CClient *p = static_cast<CClient *>(pUserData);
	if(!p->m_pPlatformServices || !p->m_pPlatformServices->CreateWorkshopItem())
		p->m_pConsole->Print(IConsole::OUTPUT_LEVEL_STANDARD, "workshop", "Unable to create Workshop item");
}
void CClient::Con_SteamWorkshopPublish(IConsole::IResult *pResult, void *pUserData)
{
	CClient *p = static_cast<CClient *>(pUserData);
	unsigned long long ID = 0;
	if(!ParseWorkshopID(pResult->GetString(0), &ID) || !p->m_pPlatformServices ||
	   !p->m_pPlatformServices->UpdateWorkshopItem(
		   ID, pResult->GetString(1), pResult->NumArguments() > 2 ? pResult->GetString(2) : ""))
		p->m_pConsole->Print(IConsole::OUTPUT_LEVEL_STANDARD,
							 "workshop",
							 "Unable to publish: package must validate and its manifest ID/protocol/hash must match");
}
void CClient::Con_SteamWorkshopPublishStatus(IConsole::IResult *pResult, void *pUserData)
{
	CClient *p = static_cast<CClient *>(pUserData);
	if(!p->m_pPlatformServices)
		return;
	CPlatformWorkshopPublishStatus Status;
	p->m_pPlatformServices->WorkshopPublishStatus(&Status);
	char aBuf[512];
	str_format(aBuf,
			   sizeof(aBuf),
			   "active=%d id=%llu progress=%llu/%llu legal_agreement=%d status='%s'",
			   Status.m_Active ? 1 : 0,
			   Status.m_PublishedFileID,
			   Status.m_Processed,
			   Status.m_Total,
			   Status.m_NeedsLegalAgreement ? 1 : 0,
			   Status.m_aStatus);
	p->m_pConsole->Print(IConsole::OUTPUT_LEVEL_STANDARD, "workshop", aBuf);
}

void CClient::DemoSlice(const char *pDstPath)
{
	// Get the current demo path
	char aCurrentDemo[256];
	m_DemoPlayer.GetDemoName(aCurrentDemo, sizeof(aCurrentDemo));
	if(!aCurrentDemo[0])
	{
		m_pConsole->Print(IConsole::OUTPUT_LEVEL_STANDARD, "demo_slice", "no demo is currently playing");
		return;
	}

	// Simplified implementation: copy the entire demo file
	char aFullSrcPath[512];
	char aFullDstPath[512];
	str_format(aFullSrcPath, sizeof(aFullSrcPath), "demos/%s", aCurrentDemo);
	str_format(aFullDstPath, sizeof(aFullDstPath), "demos/%s", pDstPath);

	// Ensure destination has .demo extension
	int DstLen = str_length(aFullDstPath);
	if(DstLen <= 5 || str_comp_nocase(aFullDstPath + DstLen - 5, ".demo"))
		str_format(aFullDstPath, sizeof(aFullDstPath), "demos/%s.demo", pDstPath);

	IOHANDLE SrcFile = m_pStorage->OpenFile(aFullSrcPath, IOFLAG_READ, IStorage::TYPE_ALL);
	if(!SrcFile)
	{
		char aBuf[512];
		str_format(aBuf, sizeof(aBuf), "failed to open source demo '%s'", aFullSrcPath);
		m_pConsole->Print(IConsole::OUTPUT_LEVEL_STANDARD, "demo_slice", aBuf);
		return;
	}

	IOHANDLE DstFile = m_pStorage->OpenFile(aFullDstPath, IOFLAG_WRITE, IStorage::TYPE_SAVE);
	if(!DstFile)
	{
		char aBuf[512];
		str_format(aBuf, sizeof(aBuf), "failed to create destination demo '%s'", aFullDstPath);
		m_pConsole->Print(IConsole::OUTPUT_LEVEL_STANDARD, "demo_slice", aBuf);
		io_close(SrcFile);
		return;
	}

	// Copy the entire demo file
	char aBuffer[64 * 1024];
	while(1)
	{
		int Bytes = io_read(SrcFile, aBuffer, sizeof(aBuffer));
		if(Bytes <= 0)
			break;
		io_write(DstFile, aBuffer, Bytes);
	}

	io_close(SrcFile);
	io_close(DstFile);

	char aBuf[512];
	str_format(aBuf, sizeof(aBuf), "sliced demo saved to '%s'", aFullDstPath);
	m_pConsole->Print(IConsole::OUTPUT_LEVEL_STANDARD, "demo_slice", aBuf);
}

bool CClient::VideoStart(const char *pName, int Fps)
{
	if(State() != IClient::STATE_DEMOPLAYBACK && State() != IClient::STATE_ONLINE)
	{
		m_pConsole->Print(IConsole::OUTPUT_LEVEL_STANDARD, "video", "demo playback or online game required");
		return false;
	}

	if(m_Video.IsRecording())
		VideoStop();

	m_VideoFinished = false;
	m_VideoFps = Fps > 0 ? Fps : 30;
	if(m_VideoFps > 120)
		m_VideoFps = 120;
	if(m_VideoFps < 1)
		m_VideoFps = 1;

	Storage()->CreateFolder("videos", IStorage::TYPE_SAVE);

	char aSafe[128];
	str_copy(aSafe, pName && pName[0] ? pName : "demo", sizeof(aSafe));
	// strip extension and path separators
	for(int i = 0; aSafe[i]; i++)
	{
		if(aSafe[i] == '/' || aSafe[i] == '\\' || aSafe[i] == ':')
			aSafe[i] = '_';
	}
	int Len = str_length(aSafe);
	if(Len > 4 && str_comp_nocase(aSafe + Len - 4, ".mp4") == 0)
		aSafe[Len - 4] = 0;
	else if(Len > 5 && str_comp_nocase(aSafe + Len - 5, ".demo") == 0)
		aSafe[Len - 5] = 0;

	char aFilename[256];
	str_format(aFilename, sizeof(aFilename), "videos/%s.mp4", aSafe);

	int Width = Graphics()->ScreenWidth();
	int Height = Graphics()->ScreenHeight();
	if(!m_Video.Start(Storage(), m_pConsole, aFilename, Width, Height, m_VideoFps))
		return false;

	if(State() == IClient::STATE_DEMOPLAYBACK)
	{
		m_DemoPlayer.SetSpeed(1.0f);
		m_DemoPlayer.Unpause();
	}
	return true;
}

void CClient::VideoStop()
{
	if(m_Video.IsRecording())
		m_Video.Stop();
}

bool CClient::IsRecordingVideo() const
{
	return m_Video.IsRecording();
}

float CClient::VideoProgress() const
{
	if(!m_Video.IsRecording() || !m_DemoPlayer.IsPlaying())
		return 0.0f;

	const IDemoPlayer::CInfo *pInfo = m_DemoPlayer.BaseInfo();
	int Total = pInfo->m_LastTick - pInfo->m_FirstTick;
	if(Total <= 0)
		return 0.0f;
	float Progress = (pInfo->m_CurrentTick - pInfo->m_FirstTick) / (float)Total;
	if(Progress < 0.0f)
		return 0.0f;
	if(Progress > 1.0f)
		return 1.0f;
	return Progress;
}

bool CClient::ConsumeVideoFinished()
{
	if(!m_VideoFinished)
		return false;
	m_VideoFinished = false;
	return true;
}

void CClient::VideoRecordFrame()
{
	if(!m_Video.IsRecording())
		return;

	if(State() == IClient::STATE_ONLINE)
	{
		int64 Now = time_get();
		int64 Step = time_freq() / m_VideoFps;
		if(Step < 1)
			Step = 1;
		if(m_LiveVideoNextFrame != 0 && Now < m_LiveVideoNextFrame)
			return;
		m_LiveVideoNextFrame = Now + Step;
	}

	CImageInfo Image;
	if(!Graphics()->CaptureFrame(&Image) || !Image.m_pData)
	{
		m_pConsole->Print(IConsole::OUTPUT_LEVEL_STANDARD, "video", "frame capture failed");
		m_VideoFinished = false;
		VideoStop();
		Disconnect();
		return;
	}

	if(Image.m_Width != m_Video.Width() || Image.m_Height != m_Video.Height())
	{
		mem_free(Image.m_pData);
		m_pConsole->Print(IConsole::OUTPUT_LEVEL_STANDARD, "video", "frame size mismatch");
		VideoStop();
		Disconnect();
		return;
	}

	unsigned Size = (unsigned)Image.m_Width * (unsigned)Image.m_Height * 3;
	bool Ok = m_Video.WriteFrame(Image.m_pData, Size);
	mem_free(Image.m_pData);
	if(!Ok)
	{
		Disconnect();
		return;
	}

	if(State() == IClient::STATE_ONLINE)
		return;

	int64 Step = time_freq() / m_VideoFps;
	if(Step < 1)
		Step = 1;
	m_DemoPlayer.UpdateTime(Step);

	// EOF pauses the demo instead of closing it — treat that as render complete
	if(m_DemoPlayer.IsPlaying() && !m_DemoPlayer.BaseInfo()->m_Paused)
	{
		const CDemoPlayer::CPlaybackInfo *pInfo = m_DemoPlayer.Info();
		m_CurGameTick = pInfo->m_Info.m_CurrentTick;
		m_PrevGameTick = pInfo->m_PreviousTick;
		m_GameIntraTick = pInfo->m_IntraTick;
		m_GameTickTime = pInfo->m_TickTime;
	}
	else
	{
		m_VideoFinished = true;
		VideoStop();
		Disconnect();
	}
}

void CClient::ServerBrowserUpdate()
{
	m_ResortServerBrowser = true;
}

void CClient::ConchainServerBrowserUpdate(IConsole::IResult *pResult,
										  void *pUserData,
										  IConsole::FCommandCallback pfnCallback,
										  void *pCallbackUserData)
{
	pfnCallback(pResult, pCallbackUserData);
	if(pResult->NumArguments())
		((CClient *)pUserData)->ServerBrowserUpdate();
}

void CClient::RegisterCommands()
{
	m_pConsole = Kernel()->RequestInterface<IConsole>();
	// register server dummy commands for tab completion
	m_pConsole->Register("kick", "i?r", CFGFLAG_SERVER, 0, 0, "Kick player with specified id for any reason");
	m_pConsole->Register("ban", "s?ir", CFGFLAG_SERVER, 0, 0, "Ban player with ip/id for x minutes for any reason");
	m_pConsole->Register("unban", "s", CFGFLAG_SERVER, 0, 0, "Unban ip");
	m_pConsole->Register("bans", "", CFGFLAG_SERVER, 0, 0, "Show banlist");
	m_pConsole->Register("status", "", CFGFLAG_SERVER, 0, 0, "List players");
	m_pConsole->Register("shutdown", "", CFGFLAG_SERVER, 0, 0, "Shut down");
	m_pConsole->Register("record", "?s", CFGFLAG_SERVER, 0, 0, "Record to a file");
	m_pConsole->Register("stoprecord", "", CFGFLAG_SERVER, 0, 0, "Stop recording");
	m_pConsole->Register("reload", "", CFGFLAG_SERVER, 0, 0, "Reload the map");

	m_pConsole->Register("quit", "", CFGFLAG_CLIENT | CFGFLAG_STORE, Con_Quit, this, "Quit Ninslash");
	m_pConsole->Register("exit", "", CFGFLAG_CLIENT | CFGFLAG_STORE, Con_Quit, this, "Quit Ninslash");
	m_pConsole->Register("minimize", "", CFGFLAG_CLIENT | CFGFLAG_STORE, Con_Minimize, this, "Minimize Ninslash");
	m_pConsole->Register("connect", "s", CFGFLAG_CLIENT, Con_Connect, this, "Connect to the specified host/ip");
	m_pConsole->Register("disconnect", "", CFGFLAG_CLIENT, Con_Disconnect, this, "Disconnect from the server");
	m_pConsole->Register("ping", "", CFGFLAG_CLIENT, Con_Ping, this, "Ping the current server");
	m_pConsole->Register("screenshot", "", CFGFLAG_CLIENT, Con_Screenshot, this, "Take a screenshot");
	m_pConsole->Register("rcon", "r", CFGFLAG_CLIENT, Con_Rcon, this, "Send specified command to rcon");
	m_pConsole->Register("rcon_auth", "s", CFGFLAG_CLIENT, Con_RconAuth, this, "Authenticate to rcon");
	m_pConsole->Register("play", "r", CFGFLAG_CLIENT | CFGFLAG_STORE, Con_Play, this, "Play the file specified");
	m_pConsole->Register("record", "?s", CFGFLAG_CLIENT, Con_Record, this, "Record to the file");
	m_pConsole->Register("stoprecord", "", CFGFLAG_CLIENT, Con_StopRecord, this, "Stop recording");
	m_pConsole->Register("add_demomarker", "", CFGFLAG_CLIENT, Con_AddDemoMarker, this, "Add demo timeline marker");
	m_pConsole->Register(
		"demo_render", "ss?i", CFGFLAG_CLIENT, Con_DemoRender, this, "Render a demo file to MP4 video and quit");
	m_pConsole->Register(
		"live_video", "s?i", CFGFLAG_CLIENT, Con_LiveVideo, this, "Record live OpenGL gameplay directly to MP4");
	m_pConsole->Register("add_favorite", "s", CFGFLAG_CLIENT, Con_AddFavorite, this, "Add a server as a favorite");
	m_pConsole->Register(
		"remove_favorite", "s", CFGFLAG_CLIENT, Con_RemoveFavorite, this, "Remove a server from favorites");
	m_pConsole->Register("steam_lobby_create",
						 "?s",
						 CFGFLAG_CLIENT,
						 Con_SteamLobbyCreate,
						 this,
						 "Create Steam Lobby: private, friends (default), or public");
	m_pConsole->Register("steam_lobby_invite",
						 "",
						 CFGFLAG_CLIENT,
						 Con_SteamLobbyInvite,
						 this,
						 "Open Steam Overlay friend invite dialog for current Lobby");
	m_pConsole->Register(
		"steam_lobby_leave", "", CFGFLAG_CLIENT, Con_SteamLobbyLeave, this, "Leave current Steam Lobby");
	m_pConsole->Register(
		"steam_lobby_status", "", CFGFLAG_CLIENT, Con_SteamLobbyStatus, this, "Show current Steam Lobby ID");
	m_pConsole->Register("steam_lobby_refresh",
						 "",
						 CFGFLAG_CLIENT,
						 Con_SteamLobbyRefresh,
						 this,
						 "Refresh public Steam Listen Server Lobbies");
	m_pConsole->Register(
		"steam_lobby_list", "", CFGFLAG_CLIENT, Con_SteamLobbyList, this, "List validated Steam Listen Server Lobbies");
	m_pConsole->Register(
		"steam_lobby_join", "s", CFGFLAG_CLIENT, Con_SteamLobbyJoin, this, "Join a Steam Lobby by LobbyID");
	m_pConsole->Register("steam_workshop_refresh",
						 "",
						 CFGFLAG_CLIENT,
						 Con_SteamWorkshopRefresh,
						 this,
						 "Refresh subscribed Workshop content and validate the selected Mod collection");
	m_pConsole->Register("steam_workshop_list",
						 "",
						 CFGFLAG_CLIENT,
						 Con_SteamWorkshopList,
						 this,
						 "List Workshop install, download, and validation status");
	m_pConsole->Register("steam_workshop_disable",
						 "s",
						 CFGFLAG_CLIENT,
						 Con_SteamWorkshopDisable,
						 this,
						 "Disable a Workshop PublishedFileID locally");
	m_pConsole->Register("steam_workshop_enable",
						 "s",
						 CFGFLAG_CLIENT,
						 Con_SteamWorkshopEnable,
						 this,
						 "Enable a Workshop PublishedFileID locally");
	m_pConsole->Register("steam_workshop_unsubscribe",
						 "s",
						 CFGFLAG_CLIENT,
						 Con_SteamWorkshopUnsubscribe,
						 this,
						 "Unsubscribe a Workshop item; staged content is not loaded unless selected");
	m_pConsole->Register("steam_workshop_open",
						 "s",
						 CFGFLAG_CLIENT,
						 Con_SteamWorkshopOpen,
						 this,
						 "Open a Workshop item community page for reporting or legal information");
	m_pConsole->Register("steam_workshop_select",
						 "r",
						 CFGFLAG_CLIENT,
						 Con_SteamWorkshopSelect,
						 this,
						 "Select comma-separated root PublishedFileIDs for the active Mod collection");
	m_pConsole->Register("steam_workshop_create",
						 "",
						 CFGFLAG_CLIENT,
						 Con_SteamWorkshopCreate,
						 this,
						 "Create an empty Workshop item and return its PublishedFileID");
	m_pConsole->Register("steam_workshop_publish",
						 "ss?s",
						 CFGFLAG_CLIENT,
						 Con_SteamWorkshopPublish,
						 this,
						 "Publish validated content: ID content-directory [preview-file]");
	m_pConsole->Register("steam_workshop_publish_status",
						 "",
						 CFGFLAG_CLIENT,
						 Con_SteamWorkshopPublishStatus,
						 this,
						 "Show Workshop creation/upload progress and legal agreement state");

	// used for server browser update
	m_pConsole->Chain("br_filter_string", ConchainServerBrowserUpdate, this);
	m_pConsole->Chain("br_filter_gametype", ConchainServerBrowserUpdate, this);
	m_pConsole->Chain("br_filter_serveraddress", ConchainServerBrowserUpdate, this);
}

static CClient *CreateClient()
{
	CClient *pClient = static_cast<CClient *>(mem_alloc(sizeof(CClient), 1));
	mem_zero(pClient, sizeof(CClient));
	return new(pClient) CClient;
}

/*
	Server Time
	Client Mirror Time
	Client Predicted Time

	Snapshot Latency
		Downstream latency

	Prediction Latency
		Upstream latency
*/

int main(int argc, char **argv) // ignore_convention
{
	std::vector<const char *> Arguments(argv, argv + argc);
	const char **ppArguments = Arguments.data();

	// A launcher can provide an empty or stale working directory. Release assets,
	// cfg files and legacy direct file loads expect data beside the client, so use
	// the executable directory whenever it contains the staged data directory.
	char aExecutable[1024];
	if(fs_executable_path(aExecutable, sizeof(aExecutable)) == 0)
	{
		char *pSlash = strrchr(aExecutable, '/');
		char *pBackslash = strrchr(aExecutable, '\\');
		if(!pSlash || (pBackslash && pBackslash > pSlash))
			pSlash = pBackslash;
		if(pSlash)
		{
			*pSlash = 0;
			char aDataDirectory[1200], aConfigDirectory[1200];
			str_format(aDataDirectory, sizeof(aDataDirectory), "%s/data", aExecutable);
			str_format(aConfigDirectory, sizeof(aConfigDirectory), "%s/cfg", aExecutable);
			if(fs_is_dir(aDataDirectory) && fs_is_dir(aConfigDirectory))
				fs_chdir(aExecutable);
		}
	}
#if defined(CONF_FAMILY_WINDOWS)
	windows_init_startup_diagnostics("Ninslash");
	char aWorkingDirectory[1024];
	if(fs_getcwd(aWorkingDirectory, sizeof(aWorkingDirectory)))
		dbg_msg("startup", "working directory: %s", aWorkingDirectory);
	for(int i = 1; i < argc; i++) // ignore_convention
	{
		if(str_comp("-s", ppArguments[i]) == 0 || str_comp("--silent", ppArguments[i]) == 0) // ignore_convention
		{
			FreeConsole();
			break;
		}
	}
#endif

	CClient *pClient = CreateClient();
	IKernel *pKernel = IKernel::Create();
	pKernel->RegisterInterface(pClient);
	pClient->RegisterInterfaces();

	// create the components
	IEngine *pEngine = CreateEngine("Ninslash");
	IConsole *pConsole = CreateConsole(CFGFLAG_CLIENT);
	IStorage *pStorage =
		CreateStorage("Ninslash", IStorage::STORAGETYPE_CLIENT, argc, ppArguments); // ignore_convention
	IConfig *pConfig = CreateConfig();
	IEngineSound *pEngineSound = CreateEngineSound();
	IEngineGamepad *pEngineGamepad = CreateEngineGamepad();
	IEngineInput *pEngineInput = CreateEngineInput();
	IEngineTextRender *pEngineTextRender = CreateEngineTextRender();
	IEngineMap *pEngineMap = CreateEngineMap();
	IEngineMasterServer *pEngineMasterServer = CreateEngineMasterServer();
	IPlatformServices *pPlatformServices = CreatePlatformServices();

	{
		bool RegisterFail = false;

		RegisterFail = RegisterFail || !pKernel->RegisterInterface(pEngine);
		RegisterFail = RegisterFail || !pKernel->RegisterInterface(pConsole);
		RegisterFail = RegisterFail || !pKernel->RegisterInterface(pConfig);
		RegisterFail = RegisterFail || !pKernel->RegisterInterface(pPlatformServices);

		RegisterFail =
			RegisterFail || !pKernel->RegisterInterface(static_cast<IEngineSound *>(pEngineSound)); // register as both
		RegisterFail = RegisterFail || !pKernel->RegisterInterface(static_cast<ISound *>(pEngineSound));

		RegisterFail = RegisterFail ||
					   !pKernel->RegisterInterface(static_cast<IEngineGamepad *>(pEngineGamepad)); // register as both
		RegisterFail = RegisterFail || !pKernel->RegisterInterface(static_cast<IGamepad *>(pEngineGamepad));

		RegisterFail =
			RegisterFail || !pKernel->RegisterInterface(static_cast<IEngineInput *>(pEngineInput)); // register as both
		RegisterFail = RegisterFail || !pKernel->RegisterInterface(static_cast<IInput *>(pEngineInput));

		RegisterFail = RegisterFail || !pKernel->RegisterInterface(
										   static_cast<IEngineTextRender *>(pEngineTextRender)); // register as both
		RegisterFail = RegisterFail || !pKernel->RegisterInterface(static_cast<ITextRender *>(pEngineTextRender));

		RegisterFail =
			RegisterFail || !pKernel->RegisterInterface(static_cast<IEngineMap *>(pEngineMap)); // register as both
		RegisterFail = RegisterFail || !pKernel->RegisterInterface(static_cast<IMap *>(pEngineMap));

		RegisterFail = RegisterFail || !pKernel->RegisterInterface(
										   static_cast<IEngineMasterServer *>(pEngineMasterServer)); // register as both
		RegisterFail = RegisterFail || !pKernel->RegisterInterface(static_cast<IMasterServer *>(pEngineMasterServer));

		RegisterFail = RegisterFail || !pKernel->RegisterInterface(CreateEditor());
		RegisterFail = RegisterFail || !pKernel->RegisterInterface(CreateGameClient());
		RegisterFail = RegisterFail || !pKernel->RegisterInterface(pStorage);

		if(RegisterFail)
			return -1;
	}

	pEngine->Init();
	pConfig->Init();
	pEngineMasterServer->Init();
	pEngineMasterServer->Load();

	// register all console commands
	pClient->RegisterCommands();

	pKernel->RequestInterface<IGameClient>()->OnConsoleInit();

	// init client's interfaces
	pClient->InitInterfaces();

	// execute config file
	pConsole->ExecuteFile("settings.cfg");

	// autoexec.cfg contains the defaults for the bundled dedicated/listen server.
	// Loading it in the client produces a page of unknown server commands and can
	// accidentally apply future commands whose names overlap client settings.
	pConsole->ExecuteFile("autoexec_client.cfg");

	// parse the command line arguments
	if(argc > 1)											 // ignore_convention
		pConsole->ParseArguments(argc - 1, &ppArguments[1]); // ignore_convention

	// restore empty config strings to their defaults
	pConfig->RestoreStrings();

	pClient->Engine()->InitLogfile();

	// run the client
	dbg_msg("client", "starting...");
	pClient->Run();

	// write down the config and quit
	pConfig->Save();

	return 0;
}
