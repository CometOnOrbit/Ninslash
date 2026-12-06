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

	struct SSpecialFx
	{
		int m_Kind = 0; // 1=parry_flash, 2=ice_shard, 3=frost_puff, 4=saw_spark
		vec2 m_Pos;
		vec2 m_Vel;
		float m_Rot = 0.0f;
		float m_RotSpeed = 0.0f;
		float m_Age = -1.0f;
		float m_Life = 0.0f;
		int m_Variant = 0;
	};
	enum { MAX_SPECIAL_FX = 128 };
	SSpecialFx m_aSpecialFx[MAX_SPECIAL_FX];
	int m_NextSpecialFx = 0;
	int m_LastSawSparkTick = -100;
	void RenderSpecialFx();
	void RenderWeaponShots();

  public:
	void AddSevered(vec2 Pos, int ClientID, int Part, int Angle);
	void AddParryFlash(vec2 Pos);
	void AddShatter(vec2 Pos);
	void AddFrostPuff(vec2 Pos, vec2 Dir);
	void AddSawSpark(vec2 Pos, vec2 Normal);
	virtual void OnReset();
	virtual void OnRender();
};

#endif
