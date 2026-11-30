#ifndef GAME_CLIENT_COMPONENTS_PLAYERS_H
#define GAME_CLIENT_COMPONENTS_PLAYERS_H
#include <game/client/component.h>

class CPlayers : public CComponent
{
	CTeeRenderInfo m_aRenderInfo[MAX_CHARACTERS];
	void RenderHand(class CTeeRenderInfo *pInfo, vec2 CenterPos, vec2 Dir, float AngleOffset, vec2 PostRotOffset);
	void RenderPlayer(const CNetObj_Character *pPrevChar,
					  const CNetObj_Character *pPlayerChar,
					  const CNetObj_PlayerInfo *pPrevInfo,
					  const CNetObj_PlayerInfo *pPlayerInfo);
	void RenderHook(const CNetObj_Character *pPrevChar,
					const CNetObj_Character *pPlayerChar,
					const CNetObj_PlayerInfo *pPrevInfo,
					const CNetObj_PlayerInfo *pPlayerInfo);

	vec3 GetColorV3(int v);

	// Parts cut off by scissors kills (ESeverPart), drawn with the victim's skin until they fade.
	struct CSeveredPart
	{
		CTeeRenderInfo m_Info;
		int m_Part = -1;
		vec2 m_Pos;
		vec2 m_Vel;
		float m_Rot;
		float m_RotSpeed;
		float m_Age;
		bool m_Flip;
		vec4 m_Blood;
	};
	enum
	{
		MAX_SEVERED = 16
	};
	CSeveredPart m_aSevered[MAX_SEVERED];
	int m_NextSevered = 0;
	void RenderSevered();

  public:
	void AddSevered(vec2 Pos, int ClientID, int Part, int Angle);
	virtual void OnReset();
	virtual void OnRender();
};

#endif
