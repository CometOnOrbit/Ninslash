

#include <math.h>

#include <base/system.h>
#include <base/math.h>

#include <engine/graphics.h>
#include <engine/storage.h>
#include <engine/shared/config.h>

#include "skins.h"

namespace
{
struct SSkinScanContext
{
	CSkins *m_pSelf;
	sorted_array<CSkins::CSkinPart> *m_pParts;
	const char *m_pFolder;
	const char *m_pLabel;
};

const CSkins::CSkinPart *GetSkinPartSafe(const sorted_array<CSkins::CSkinPart> &rParts, int Index)
{
	static const CSkins::CSkinPart s_EmptyPart = {-1, "dummy"};
	const int Count = rParts.size();
	if(Count <= 0)
		return &s_EmptyPart;
	return &rParts[max(0, Index % Count)];
}

int FindSkinPartSorted(const sorted_array<CSkins::CSkinPart> &rParts, const char *pName)
{
	if(!pName)
		return -1;
	int Low = 0;
	int High = rParts.size() - 1;
	while(Low <= High)
	{
		const int Mid = Low + ((High - Low) >> 1);
		const int Cmp = str_comp(rParts[Mid].m_aName, pName);
		if(Cmp == 0)
			return Mid;
		if(Cmp < 0)
			Low = Mid + 1;
		else
			High = Mid - 1;
	}
	return -1;
}
} // namespace

int CSkins::ScanSkinPart(const char *pName, int IsDir, int DirType, void *pUser)
{
	SSkinScanContext *pCtx = static_cast<SSkinScanContext *>(pUser);
	CSkins *pSelf = pCtx->m_pSelf;
	const int l = str_length(pName);
	if(l < 4 || IsDir || str_comp(pName + l - 4, ".png") != 0)
		return 0;

	char aBuf[512];
	str_format(aBuf, sizeof(aBuf), "%s/%s", pCtx->m_pFolder, pName);
	CImageInfo Info;
	if(!pSelf->Graphics()->LoadPNG(&Info, aBuf, DirType))
	{
		str_format(aBuf, sizeof(aBuf), "failed to load %s from %s", pCtx->m_pLabel, pName);
		pSelf->Console()->Print(IConsole::OUTPUT_LEVEL_ADDINFO, "game", aBuf);
		return 0;
	}

	CSkinPart Part;
	Part.m_Texture =
		pSelf->Graphics()->LoadTextureRaw(Info.m_Width, Info.m_Height, Info.m_Format, Info.m_pData, Info.m_Format, 0);
	mem_free(Info.m_pData);

	str_copy(Part.m_aName, pName, min((int)sizeof(Part.m_aName), l - 3));
	if(g_Config.m_Debug)
	{
		str_format(aBuf, sizeof(aBuf), "load %s %s", pCtx->m_pLabel, Part.m_aName);
		pSelf->Console()->Print(IConsole::OUTPUT_LEVEL_ADDINFO, "game", aBuf);
	}
	pCtx->m_pParts->add(Part);
	return 0;
}

void CSkins::LoadSkinPartList(sorted_array<CSkinPart> *pParts,
							  const char *pFolder,
							  const char *pLabel,
							  bool AddDummyFallback)
{
	for(int i = 0; i < pParts->size(); i++)
	{
		if((*pParts)[i].m_Texture >= 0)
			Graphics()->UnloadTexture((*pParts)[i].m_Texture);
	}
	pParts->clear();
	SSkinScanContext Ctx = {this, pParts, pFolder, pLabel};
	Storage()->ListDirectory(IStorage::TYPE_ALL, pFolder, ScanSkinPart, &Ctx);
	if(!pParts->size() && AddDummyFallback)
	{
		char aBuf[128];
		str_format(aBuf, sizeof(aBuf), "failed to load %ss. folder='%s/'", pLabel, pFolder);
		Console()->Print(IConsole::OUTPUT_LEVEL_STANDARD, "gameclient", aBuf);
		CSkinPart DummySkin;
		DummySkin.m_Texture = -1;
		str_copy(DummySkin.m_aName, "dummy", sizeof(DummySkin.m_aName));
		pParts->add(DummySkin);
	}
}

void CSkins::OnInit()
{
	LoadSkinPartList(&m_aToppers, "skins/toppers", "topper", true);
	LoadSkinPartList(&m_aEyes, "skins/eyes", "eye", true);
	LoadSkinPartList(&m_aHeads, "skins/heads", "skin", true);
	LoadSkinPartList(&m_aBodies, "skins/bodies", "skin", true);
	LoadSkinPartList(&m_aHands, "skins/hands", "skin", true);
	LoadSkinPartList(&m_aFeet, "skins/feet", "skin", true);
	LoadSkinPartList(&m_aGameVote, "gamevotes", "gamevote pic", false);
}

int CSkins::NumToppers() { return m_aToppers.size(); }
int CSkins::NumEyes() { return m_aEyes.size(); }
int CSkins::NumBodies() { return m_aBodies.size(); }
int CSkins::NumHeads() { return m_aHeads.size(); }
int CSkins::NumHands() { return m_aHands.size(); }
int CSkins::NumFeet() { return m_aFeet.size(); }
int CSkins::NumGameVotes() { return m_aGameVote.size(); }

const CSkins::CSkinPart *CSkins::GetTopper(int Index) { return GetSkinPartSafe(m_aToppers, Index); }
const CSkins::CSkinPart *CSkins::GetEye(int Index) { return GetSkinPartSafe(m_aEyes, Index); }
const CSkins::CSkinPart *CSkins::GetHead(int Index) { return GetSkinPartSafe(m_aHeads, Index); }
const CSkins::CSkinPart *CSkins::GetBody(int Index) { return GetSkinPartSafe(m_aBodies, Index); }
const CSkins::CSkinPart *CSkins::GetHand(int Index) { return GetSkinPartSafe(m_aHands, Index); }
const CSkins::CSkinPart *CSkins::GetFoot(int Index) { return GetSkinPartSafe(m_aFeet, Index); }
const CSkins::CSkinPart *CSkins::GetGameVote(int Index) { return GetSkinPartSafe(m_aGameVote, Index); }

int CSkins::FindTopper(const char *pName) { return FindSkinPartSorted(m_aToppers, pName); }
int CSkins::FindEye(const char *pName) { return FindSkinPartSorted(m_aEyes, pName); }
int CSkins::FindHead(const char *pName) { return FindSkinPartSorted(m_aHeads, pName); }
int CSkins::FindBody(const char *pName) { return FindSkinPartSorted(m_aBodies, pName); }
int CSkins::FindHand(const char *pName) { return FindSkinPartSorted(m_aHands, pName); }
int CSkins::FindFoot(const char *pName) { return FindSkinPartSorted(m_aFeet, pName); }
int CSkins::FindGameVote(const char *pName) { return FindSkinPartSorted(m_aGameVote, pName); }

vec3 CSkins::GetColorV3(int v)
{
	return HslToRgb(vec3(((v >> 16) & 0xff) / 255.0f, ((v >> 8) & 0xff) / 255.0f, 0.5f + (v & 0xff) / 255.0f * 0.5f));
}

vec4 CSkins::GetColorV4(int v)
{
	vec3 r = GetColorV3(v);
	return vec4(r.r, r.g, r.b, 1.0f);
}
