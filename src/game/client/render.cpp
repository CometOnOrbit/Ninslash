#include <math.h>
#include <base/math.h>
#include <base/vmath.h>
#include <cstring>

#include <engine/shared/config.h>
#include <engine/graphics.h>
#include <engine/storage.h>
#include <engine/map.h>
#include <generated/game_data.h>
#include <generated/protocol.h>
#include <game/layers.h>
#include <game/pve/pve_roguelite.h>
#include "droid_visual.h"
#include <game/tee_enemy.h>
#include <game/special_weapons.h>
#include "render.h"
#include "weapon_resources.h"
#include "skelebank.h"
#include "animdata.h"

#include <game/client/customstuff.h>
#include <game/client/customstuff/playerinfo.h>
#include <game/client/customstuff/droidanim.h>
#include <game/foundry_warden.h>

static float gs_SpriteWScale;
static float gs_SpriteHScale;

#define RAD 0.017453292519943295769236907684886f

static mat33 CalcTransformationMatrix(vec2 Trans, vec2 Scale, float Rotation)
{
	float s = sin(Rotation);
	float c = cos(Rotation);

	return mat33(Scale.x * c, -Scale.x * s, Trans.x, Scale.y * s, Scale.y * c, Trans.y, 0.0f, 0.0f, 1.0f);
}

CAnimSkeletonInfo::~CAnimSkeletonInfo()
{
	m_lBones.delete_all();
	m_lSlots.delete_all();

	for(auto &SkinPair : m_lSkins)
	{
		for(auto &SlotPair : SkinPair.second)
		{
			for(auto &AttachmentPair : SlotPair.second)
				delete AttachmentPair.second;
		}
	}
	m_lSkins.clear();
}

void CAnimSkeletonInfo::UpdateBones(float Time,
									CSpineAnimation *pAnimation,
									CSkeletonAnimation *pAnimData,
									int WeaponAngle,
									CDroidAnim *pDroidAnim,
									CSpineAnimation *pBaseAnimation,
									float BaseTime)
{
	// we assume, that the bones are ordered by their place in the skeleton hierarchy, important!
	for(int i = 0; i < m_lBones.size(); i++)
	{
		CAnimBone *pBone = m_lBones[i];

		vec2 Position = vec2(0.0f, 0.0f);
		vec2 Scale = vec2(1.0f, 1.0f);
		float Rotation = 0.0f;

		auto ApplyAnimation = [&](CSpineAnimation *pSource, float SourceTime)
		{
			if(!pSource)
				return;
			CSpineBoneTimeline *pBoneTimeline = 0x0;
			{
				auto BoneTimelineIter = pSource->m_lBoneTimeline.find(pBone->m_Name);
				if(BoneTimelineIter != pSource->m_lBoneTimeline.end())
					pBoneTimeline = &BoneTimelineIter->second;
			}

			if(pBoneTimeline)
			{
				if(pBoneTimeline->m_lTranslations.size())
					CRenderTools::RenderEvalSkeletonAnim<CSpineBoneKeyframeTranslate>(
						pBoneTimeline->m_lTranslations.base_ptr(),
						pBoneTimeline->m_lTranslations.size(),
						SourceTime,
						(float *)&Position);
				if(pBoneTimeline->m_lScales.size())
					CRenderTools::RenderEvalSkeletonAnim<CSpineBoneKeyframeScale>(pBoneTimeline->m_lScales.base_ptr(),
																				  pBoneTimeline->m_lScales.size(),
																				  SourceTime,
																				  (float *)&Scale);
				if(pBoneTimeline->m_lRotations.size())
					CRenderTools::RenderEvalSkeletonAnim<CSpineBoneKeyframeRotate>(
						pBoneTimeline->m_lRotations.base_ptr(),
						pBoneTimeline->m_lRotations.size(),
						SourceTime,
						(float *)&Rotation);
			}
		};

		// Sparse action timelines are layered over locomotion so firing or taking
		// damage does not snap every leg back to its setup pose.
		ApplyAnimation(pBaseAnimation, BaseTime);
		ApplyAnimation(pAnimation, Time);

		if(pAnimation || pBaseAnimation)
		{
			// convert values
			Position.y *= -1.0f;
			Rotation = (360.0f - Rotation) * pi / 180.0f;

			if(pBone->m_SpecialType == BST_WEAPON || pBone->m_SpecialType == BST_WEAPON_TEAM)
			{
				if(WeaponAngle > 180)
				{
					Scale.x *= -1;
					WeaponAngle = 360 - WeaponAngle;
				}
				Rotation = WeaponAngle * pi / 180.0f;
			}

			// star droids
			if(pDroidAnim)
			{
				if(pBone->m_SpecialType == BST_THRUST1 || pBone->m_SpecialType == BST_THRUST2)
				{
					Rotation += pDroidAnim->m_aValue[CDroidAnim::VEL_X] - pDroidAnim->m_aValue[CDroidAnim::BODY_ANGLE];

					if(pBone->m_SpecialType == BST_THRUST1)
					{
						// pDroidAnim->m_aVectorValue[CDroidAnim::THRUST1_POS] = Position;
						pDroidAnim->m_aVectorValue[CDroidAnim::THRUST1_VEL] = vec2(sin(Rotation), cos(Rotation));
					}
					else if(pBone->m_SpecialType == BST_THRUST2)
					{
						// pDroidAnim->m_aVectorValue[CDroidAnim::THRUST2_POS] = Position;
						pDroidAnim->m_aVectorValue[CDroidAnim::THRUST2_VEL] = vec2(sin(Rotation), cos(Rotation));
					}
				}

				else if(pBone->m_SpecialType == BST_BODY)
					Rotation += pDroidAnim->m_aValue[CDroidAnim::BODY_ANGLE];

				else if(pBone->m_SpecialType == BST_WEAPON0 || pBone->m_SpecialType == BST_WEAPON1 ||
						pBone->m_SpecialType == BST_WEAPON2)
					Rotation = pDroidAnim->m_aValue[CDroidAnim::TURRET_ANGLE] * pi / 180.0f -
							   pDroidAnim->m_aValue[CDroidAnim::BODY_ANGLE];
			}
			else
				// walkers
				if(pBone->m_SpecialType == BST_WEAPON0 || pBone->m_SpecialType == BST_WEAPON1 ||
				   pBone->m_SpecialType == BST_WEAPON2)
				{
					Rotation = WeaponAngle * pi / 180.0f;
				}

			if(pAnimData)
			{
				if(pAnimData->m_Anim != PANIM_IDLE &&
				   (pBone->m_SpecialType == BST_FFOOT || pBone->m_SpecialType == BST_BFOOT))
				{
					Position += pAnimData->m_FeetDir;
				}

				if(pBone->m_SpecialType == BST_BODY)
				{
					Position += vec2(pAnimData->m_HeadOffset.y, pAnimData->m_HeadOffset.x) * 0.5f;
					Rotation += pAnimData->m_BodyTilt;
				}

				if(pBone->m_SpecialType == BST_HEAD)
				{
					Position += pAnimData->m_HeadOffset;
					Rotation += pAnimData->m_HeadTilt + pAnimData->m_HeadTiltCorrect;
					pAnimData->m_HeadTargetAngle =
						(pAnimData->m_HeadTilt + pAnimData->m_HeadTiltCorrect) * 0.5f; // - pBone->m_Rotation;
					pAnimData->UpdateHead();
					Rotation = Rotation + pAnimData->m_HeadAngle;
				}
			}
		}

		Position += pBone->m_Position;
		Scale *= pBone->m_Scale; // TODO: ?
		Rotation += pBone->m_Rotation;

		pBone->m_Transform = CalcTransformationMatrix(Position, Scale, Rotation);
		if(pBone->m_pParent != 0x0)
			pBone->m_Transform = pBone->m_pParent->m_Transform * pBone->m_Transform;
	}
}

void CRenderTools::LoadSkeletonFromSpine(CAnimSkeletonInfo *pSkeleton,
										 const array<CSpineBone> &lBones,
										 const array<CSpineSlot> &lSlots,
										 const SkinMap &mSkins,
										 const std::map<string, CSpineAnimation> &mAnimations)
{
	if(!pSkeleton)
		return;

	// create bones
	int NumBones = lBones.size();
	for(int i = 0; i < NumBones; i++)
	{
		const CSpineBone &rBone = lBones[i];
		CAnimBone *pBone = new CAnimBone;
		pBone->m_Name = rBone.m_Name;
		pBone->m_SpecialType = BST_NONE;

		if(strcmp(pBone->m_Name, "weapon") == 0)
			pBone->m_SpecialType = BST_WEAPON;

		else if(strcmp(pBone->m_Name, "weapon0") == 0)
			pBone->m_SpecialType = BST_WEAPON0;

		else if(strcmp(pBone->m_Name, "weapon1") == 0)
			pBone->m_SpecialType = BST_WEAPON1;

		else if(strcmp(pBone->m_Name, "weapon2") == 0)
			pBone->m_SpecialType = BST_WEAPON2;

		else if(strcmp(pBone->m_Name, "weapon_team") == 0)
			pBone->m_SpecialType = BST_WEAPON_TEAM;

		else if(strcmp(pBone->m_Name, "thrust1") == 0)
			pBone->m_SpecialType = BST_THRUST1;

		else if(strcmp(pBone->m_Name, "thrust2") == 0)
			pBone->m_SpecialType = BST_THRUST2;

		else if(strcmp(pBone->m_Name, "body") == 0)
			pBone->m_SpecialType = BST_BODY;

		else if(strcmp(pBone->m_Name, "ffoot") == 0)
			pBone->m_SpecialType = BST_FFOOT;

		else if(strcmp(pBone->m_Name, "bfoot") == 0)
			pBone->m_SpecialType = BST_BFOOT;

		else if(strcmp(pBone->m_Name, "head") == 0)
			pBone->m_SpecialType = BST_HEAD;

		pBone->m_pParent = 0x0;
		pBone->m_Position.x = rBone.m_X;
		pBone->m_Position.y = -rBone.m_Y;
		pBone->m_Scale.x = rBone.m_ScaleX;
		pBone->m_Scale.y = rBone.m_ScaleY;
		pBone->m_Rotation = (360.0f - rBone.m_Rotation) * pi / 180.0f;

		pBone->m_Length = rBone.m_Length;

		pSkeleton->m_lBones.add(pBone);
	}

	// create bone hierarchy
	// TODO: slow
	for(int i = 0; i < NumBones; i++)
	{
		const string &rParent = lBones[i].m_Parent;
		for(int j = 0; j < NumBones; j++)
		{
			if(rParent == lBones[j].m_Name)
			{
				pSkeleton->m_lBones[i]->m_pParent = pSkeleton->m_lBones[j];
				break;
			}
		}
	}

	pSkeleton->UpdateBones();

	// slots
	for(int i = 0; i < lSlots.size(); i++)
	{
		const CSpineSlot &rSlot = lSlots[i];
		CAnimAttachmentSlot *pSlot = new CAnimAttachmentSlot;

		// TODO: linear search
		for(int j = 0; j < lBones.size(); j++)
			if(lBones[j].m_Name == rSlot.m_Bone)
			{
				pSlot->m_pBone = pSkeleton->m_lBones[j];
				break;
			}

		pSlot->m_Name = rSlot.m_Name;
		pSlot->m_AttachmentSetup = rSlot.m_Attachment;
		pSkeleton->m_lSlots.add(pSlot);
	}

	// TODO: skins
	for(SkinMap::const_iterator IterSkin = mSkins.begin(); IterSkin != mSkins.end(); IterSkin++)
	{
		string SkinName = IterSkin->first;

		for(std::map<string, std::map<string, CSpineAttachment>>::const_iterator IterSlot = IterSkin->second.begin();
			IterSlot != IterSkin->second.end();
			IterSlot++)
		{
			string SlotName = IterSlot->first;

			for(std::map<string, CSpineAttachment>::const_iterator IterAttachment = IterSlot->second.begin();
				IterAttachment != IterSlot->second.end();
				IterAttachment++)
			{
				string AttachmentName = IterAttachment->first;
				CSpineAttachment Attachment = IterAttachment->second;

				switch(Attachment.m_Type)
				{
					case SPINE_ATTACHMENT_REGION:
					{
						CAnimAttachmentSprite *pAnimAttachment = new CAnimAttachmentSprite();
						pAnimAttachment->m_Name = Attachment.m_Name;

						if(strcmp(pAnimAttachment->m_Name, "mask") == 0)
							pAnimAttachment->m_SpecialType = AST_MASK;

						else if(strcmp(pAnimAttachment->m_Name, "1_team") == 0)
							pAnimAttachment->m_SpecialType = AST_1_TEAM;

						else if(strcmp(pAnimAttachment->m_Name, "2_team") == 0)
							pAnimAttachment->m_SpecialType = AST_2_TEAM;

						else if(strcmp(pAnimAttachment->m_Name, "3_team") == 0)
							pAnimAttachment->m_SpecialType = AST_3_TEAM;

						else if(strcmp(pAnimAttachment->m_Name, "4_team") == 0)
							pAnimAttachment->m_SpecialType = AST_4_TEAM;

						else if(strcmp(pAnimAttachment->m_Name, "weapon") == 0)
							pAnimAttachment->m_SpecialType = AST_WEAPON;

						else if(strcmp(pAnimAttachment->m_Name, "weapon_team") == 0)
							pAnimAttachment->m_SpecialType = AST_WEAPON_TEAM;

						else if(strcmp(pAnimAttachment->m_Name, "eye") == 0)
							pAnimAttachment->m_SpecialType = AST_EYE;

						else if(strcmp(pAnimAttachment->m_Name, "eyes") == 0)
							pAnimAttachment->m_SpecialType = AST_EYES;

						else if(strcmp(pAnimAttachment->m_Name, "hat") == 0)
							pAnimAttachment->m_SpecialType = AST_HAT;

						else if(strcmp(pAnimAttachment->m_Name, "body") == 0)
							pAnimAttachment->m_SpecialType = AST_BODY;

						else if(strcmp(pAnimAttachment->m_Name, "head") == 0)
							pAnimAttachment->m_SpecialType = AST_HEAD;

						else if(strcmp(pAnimAttachment->m_Name, "head_asset") == 0)
							pAnimAttachment->m_SpecialType = AST_HEAD_ASSET;

						else if(strcmp(pAnimAttachment->m_Name, "arm") == 0)
							pAnimAttachment->m_SpecialType = AST_ARM;

						else if(strcmp(pAnimAttachment->m_Name, "foot") == 0)
							pAnimAttachment->m_SpecialType = AST_FOOT;

						else if(strcmp(pAnimAttachment->m_Name, "hand") == 0)
							pAnimAttachment->m_SpecialType = AST_HAND;

						else if(strcmp(pAnimAttachment->m_Name, "splatter1") == 0)
							pAnimAttachment->m_SpecialType = AST_SPLATTER1;

						else if(strcmp(pAnimAttachment->m_Name, "splatter2") == 0)
							pAnimAttachment->m_SpecialType = AST_SPLATTER2;

						else if(strcmp(pAnimAttachment->m_Name, "splatter3") == 0)
							pAnimAttachment->m_SpecialType = AST_SPLATTER3;

						else if(strcmp(pAnimAttachment->m_Name, "splatter4") == 0)
							pAnimAttachment->m_SpecialType = AST_SPLATTER4;

						else if(strcmp(pAnimAttachment->m_Name, "splatter5") == 0)
							pAnimAttachment->m_SpecialType = AST_SPLATTER5;

						else if(strcmp(pAnimAttachment->m_Name, "splatter6") == 0)
							pAnimAttachment->m_SpecialType = AST_SPLATTER6;

						else if(strcmp(pAnimAttachment->m_Name, "splatter7") == 0)
							pAnimAttachment->m_SpecialType = AST_SPLATTER7;

						else if(strcmp(pAnimAttachment->m_Name, "splatter8") == 0)
							pAnimAttachment->m_SpecialType = AST_SPLATTER8;

						else if(strcmp(pAnimAttachment->m_Name, "team") == 0)
							pAnimAttachment->m_SpecialType = AST_TEAM;

						else if(strcmp(pAnimAttachment->m_Name, "jet") == 0)
							pAnimAttachment->m_SpecialType = AST_JET;

						else if(strcmp(pAnimAttachment->m_Name, "jet1") == 0)
							pAnimAttachment->m_SpecialType = AST_JET1;

						else if(strcmp(pAnimAttachment->m_Name, "jet2") == 0)
							pAnimAttachment->m_SpecialType = AST_JET2;

						pAnimAttachment->m_Position = vec2(Attachment.m_Region.m_X, -Attachment.m_Region.m_Y);
						pAnimAttachment->m_Scale = vec2(Attachment.m_Region.m_ScaleX, Attachment.m_Region.m_ScaleY);
						pAnimAttachment->m_Rotation = (360.0f - Attachment.m_Region.m_Rotation) * pi / 180.0f;
						pAnimAttachment->m_Width = Attachment.m_Region.m_Width;
						pAnimAttachment->m_Height = Attachment.m_Region.m_Height;

						pSkeleton->m_lSkins[SkinName][SlotName][AttachmentName] = pAnimAttachment;
					}
					break;

					case SPINE_ATTACHMENT_SKINNED_MESH:
					{
						CAnimAttachmentSkinnedMesh *pAnimAttachment = new CAnimAttachmentSkinnedMesh();
						pAnimAttachment->m_Name = Attachment.m_Name;

						pAnimAttachment->m_aTriangles = Attachment.m_SkinnedMesh.m_aTriangles;
						pAnimAttachment->m_aEdges = Attachment.m_SkinnedMesh.m_aEdges;

						for(int uv = 0; uv < Attachment.m_SkinnedMesh.m_aUV.size(); uv += 2)
						{
							pAnimAttachment->m_aUVs.add(
								vec2(Attachment.m_SkinnedMesh.m_aUV[uv], Attachment.m_SkinnedMesh.m_aUV[uv + 1]));
						}

						for(int v = 0; v < Attachment.m_SkinnedMesh.m_aVertices.size();)
						{
							int NumBones = Attachment.m_SkinnedMesh.m_aVertices[v++];
							CAnimAttachmentSkinnedMesh::SVertex Vertex;

							for(int vb = 0; vb < NumBones; vb++, v += 4)
							{
								Vertex.m_aBones.add(Attachment.m_SkinnedMesh.m_aVertices[v]);
								Vertex.m_aPoints.add(vec2(Attachment.m_SkinnedMesh.m_aVertices[v + 1],
														  -Attachment.m_SkinnedMesh.m_aVertices[v + 2]));
								Vertex.m_aWeights.add(Attachment.m_SkinnedMesh.m_aVertices[v + 3]);
							}

							pAnimAttachment->m_aVertices.add(Vertex);
						}

						pSkeleton->m_lSkins[SkinName][SlotName][AttachmentName] = pAnimAttachment;
					}
					break;

					default:
						dbg_msg("render", "Unkown spine attachment type (%d)", Attachment.m_Type);
						continue;
				}
			}
		}
	}

	// TODO: heavy operation?
	pSkeleton->m_lAnimations = mAnimations;
}

bool CRenderTools::LoadAtlasFromSpine(CTextureAtlas *pAtlas, const CSpineAtlas &rSpineAtlas)
{
	if(!pAtlas)
		return false;

	for(int i = 0; i < rSpineAtlas.m_lPages.size(); i++)
	{
		// add page
		CTextureAtlasPage Page;
		const CSpineAtlasPage &rSpinePage = rSpineAtlas.m_lPages[i];

		char aBuf[256];
		str_format(aBuf, sizeof(aBuf), "data/anim/%s", rSpinePage.m_Name.cstr());

		if(!Graphics()->LoadPNG(&Page, aBuf, IStorage::TYPE_ALL))
		{
			dbg_msg("render", "couldn't load texture: %s", aBuf);
			return false;
		}

		Page.m_TexId = Graphics()->LoadTextureRaw(
			Page.m_Width, Page.m_Height, Page.m_Format, Page.m_pData, CImageInfo::FORMAT_AUTO, 0);
		mem_free(Page.m_pData);
		Page.m_pData = 0;

		int PageIndex = pAtlas->m_lPages.add(Page);

		// add sprites
		for(int j = 0; j < rSpinePage.m_lRegions.size(); j++)
		{
			CSpineAtlasRegion const &rSpineRegion = rSpinePage.m_lRegions[j];

			CTextureAtlasSprite Sprite;
			Sprite.m_PageId = PageIndex;

			Sprite.m_Rotate = rSpineRegion.m_Rotate;
			Sprite.m_X = rSpineRegion.m_X;
			Sprite.m_Y = rSpineRegion.m_Y;
			Sprite.m_Width = rSpineRegion.m_Width;
			Sprite.m_Height = rSpineRegion.m_Height;

			pAtlas->m_lSprites[rSpineRegion.m_Name] = Sprite;
		}
	}

	return true;
}

void CRenderTools::SelectSprite(CDataSprite *pSpr, int Flags, int sx, int sy, float ox1, float ox2)
{
	int x = pSpr->m_X + sx;
	int y = pSpr->m_Y + sy;
	int w = pSpr->m_W;
	int h = pSpr->m_H;
	int cx = pSpr->m_pSet->m_Gridx;
	int cy = pSpr->m_pSet->m_Gridy;

	float f = sqrtf(h * h + w * w);
	gs_SpriteWScale = w / f;
	gs_SpriteHScale = h / f;

	float x1 = x / (float)cx;
	float x2 = (x + w) / (float)cx;
	float y1 = y / (float)cy;
	float y2 = (y + h) / (float)cy;
	float Temp = 0;

	if(ox1 > 0.0f || ox2 < 1.0f)
	{
		x1 += ox1 / (float)cx;
		x2 -= (1.0f - ox2) / (float)cx;
	}

	if(Flags & SPRITE_FLAG_FLIP_Y)
	{
		Temp = y1;
		y1 = y2;
		y2 = Temp;
	}

	if(Flags & SPRITE_FLAG_FLIP_X)
	{
		Temp = x1;
		x1 = x2;
		x2 = Temp;
	}

	if(ox1 > 0.0f || ox2 < 1.0f)
		Graphics()->QuadsSetSubset(x1, y1, x2, y2, true);
	else
		Graphics()->QuadsSetSubset(x1, y1, x2, y2);
}

void CRenderTools::SelectSprite(int Id, int Flags, int sx, int sy, float x1, float x2)
{
	if(Id < 0 || Id >= g_pData->m_NumSprites)
		return;
	SelectSprite(&g_pData->m_aSprites[Id], Flags, sx, sy, x1, x2);
}

void CRenderTools::DrawSprite(float x, float y, float Size)
{
	IGraphics::CQuadItem QuadItem(x, y, Size * gs_SpriteWScale, Size * gs_SpriteHScale);
	Graphics()->QuadsDraw(&QuadItem, 1);
}

void CRenderTools::DrawRoundRectExt(float x, float y, float w, float h, float r, int Corners)
{
	IGraphics::CFreeformItem ArrayF[32];
	int NumItems = 0;
	int Num = 8;
	for(int i = 0; i < Num; i += 2)
	{
		float a1 = i / (float)Num * pi / 2;
		float a2 = (i + 1) / (float)Num * pi / 2;
		float a3 = (i + 2) / (float)Num * pi / 2;
		float Ca1 = cosf(a1);
		float Ca2 = cosf(a2);
		float Ca3 = cosf(a3);
		float Sa1 = sinf(a1);
		float Sa2 = sinf(a2);
		float Sa3 = sinf(a3);

		if(Corners & 1) // TL
			ArrayF[NumItems++] = IGraphics::CFreeformItem(x + r,
														  y + r,
														  x + (1 - Ca1) * r,
														  y + (1 - Sa1) * r,
														  x + (1 - Ca3) * r,
														  y + (1 - Sa3) * r,
														  x + (1 - Ca2) * r,
														  y + (1 - Sa2) * r);

		if(Corners & 2) // TR
			ArrayF[NumItems++] = IGraphics::CFreeformItem(x + w - r,
														  y + r,
														  x + w - r + Ca1 * r,
														  y + (1 - Sa1) * r,
														  x + w - r + Ca3 * r,
														  y + (1 - Sa3) * r,
														  x + w - r + Ca2 * r,
														  y + (1 - Sa2) * r);

		if(Corners & 4) // BL
			ArrayF[NumItems++] = IGraphics::CFreeformItem(x + r,
														  y + h - r,
														  x + (1 - Ca1) * r,
														  y + h - r + Sa1 * r,
														  x + (1 - Ca3) * r,
														  y + h - r + Sa3 * r,
														  x + (1 - Ca2) * r,
														  y + h - r + Sa2 * r);

		if(Corners & 8) // BR
			ArrayF[NumItems++] = IGraphics::CFreeformItem(x + w - r,
														  y + h - r,
														  x + w - r + Ca1 * r,
														  y + h - r + Sa1 * r,
														  x + w - r + Ca3 * r,
														  y + h - r + Sa3 * r,
														  x + w - r + Ca2 * r,
														  y + h - r + Sa2 * r);
	}
	Graphics()->QuadsDrawFreeform(ArrayF, NumItems);

	IGraphics::CQuadItem ArrayQ[9];
	NumItems = 0;
	ArrayQ[NumItems++] = IGraphics::CQuadItem(x + r, y + r, w - r * 2, h - r * 2); // center
	ArrayQ[NumItems++] = IGraphics::CQuadItem(x + r, y, w - r * 2, r);			   // top
	ArrayQ[NumItems++] = IGraphics::CQuadItem(x + r, y + h - r, w - r * 2, r);	   // bottom
	ArrayQ[NumItems++] = IGraphics::CQuadItem(x, y + r, r, h - r * 2);			   // left
	ArrayQ[NumItems++] = IGraphics::CQuadItem(x + w - r, y + r, r, h - r * 2);	   // right

	if(!(Corners & 1))
		ArrayQ[NumItems++] = IGraphics::CQuadItem(x, y, r, r); // TL
	if(!(Corners & 2))
		ArrayQ[NumItems++] = IGraphics::CQuadItem(x + w, y, -r, r); // TR
	if(!(Corners & 4))
		ArrayQ[NumItems++] = IGraphics::CQuadItem(x, y + h, r, -r); // BL
	if(!(Corners & 8))
		ArrayQ[NumItems++] = IGraphics::CQuadItem(x + w, y + h, -r, -r); // BR

	Graphics()->QuadsDrawTL(ArrayQ, NumItems);
}

void CRenderTools::DrawRoundRect(float x, float y, float w, float h, float r)
{
	DrawRoundRectExt(x, y, w, h, r, 0xf);
}

void CRenderTools::DrawUIRect(const CUIRect *r, vec4 Color, int Corners, float Rounding)
{
	Graphics()->TextureSet(-1);

	// TODO: FIX US
	Graphics()->QuadsBegin();
	Graphics()->SetColor(Color.r, Color.g, Color.b, Color.a);
	DrawRoundRectExt(r->x, r->y, r->w, r->h, Rounding * UI()->Scale(), Corners);
	Graphics()->QuadsEnd();
}

void CRenderTools::RenderFullScreenLayer(vec2 Center)
{
	if(!g_Config.m_GfxMultiBuffering)
		return;

	Graphics()->MapScreen(0, 0, Graphics()->ScreenWidth(), Graphics()->ScreenHeight());

	// render blood splatter to tiles
	Graphics()->RenderToTexture(RENDERBUFFER_TILES);

	// test, embed image to texture buffer
	// Graphics()->ShaderBegin(SHADER_GROUND);
	/*
	vec2 s = vec2(Graphics()->ScreenWidth(), Graphics()->ScreenHeight());
	Graphics()->TextureSet(g_pData->m_aImages[IMAGE_METAL].m_Id);

	Graphics()->BlendBuffer();

	Graphics()->QuadsBegin();
	Graphics()->QuadsSetRotation(0);
	Graphics()->SetColor(0.25f, 0.25f, 0.25f, 0.5f);

	vec2 BGSize = vec2(s.x/2*Graphics()->ScreenAspect(), s.y/2*Graphics()->ScreenAspect());

	{
		vec2 Size = vec2(1, 1/Graphics()->ScreenAspect())*2.5f;
		BGSize /= Size;

		vec2 Scroll = Center/BGSize;

		Graphics()->QuadsSetSubsetFree(	0.0f+Scroll.x, 0.0f+Scroll.y,
										Size.x+Scroll.x, 0.0f+Scroll.y,
										0.0f+Scroll.x, Size.y+Scroll.y,
										Size.x+Scroll.x, Size.y+Scroll.y);

		IGraphics::CFreeformItem Freeform(0, 0, s.x, 0, 0, s.y, s.x, s.y);
		Graphics()->QuadsDrawFreeform(&Freeform, 1);
	}

	Graphics()->QuadsEnd();
	Graphics()->ShaderEnd();
	*/

	Graphics()->ShaderBegin(SHADER_BLOOD);
	Graphics()->TextureSet(-2, RENDERBUFFER_SPLATTER);

	Graphics()->BlendBuffer();

	Graphics()->QuadsBegin();
	Graphics()->QuadsSetRotation(0);
	// Graphics()->SetColor(0.6f, 0.0f, 0.0f, 0.8f);
	Graphics()->SetColor(1, 1, 1, 0.8f);

	{
		IGraphics::CQuadItem QuadItem(Graphics()->ScreenWidth() / 2,
									  Graphics()->ScreenHeight() / 2,
									  Graphics()->ScreenWidth(),
									  -Graphics()->ScreenHeight());
		Graphics()->QuadsDraw(&QuadItem, 1);
	}

	Graphics()->QuadsEnd();
	Graphics()->ShaderEnd();

	// render all to screen
	Graphics()->RenderToScreen();
	Graphics()->BlendNormal();

	// blood
	Graphics()->ShaderBegin(SHADER_BLOOD);
	Graphics()->TextureSet(-2, RENDERBUFFER_BLOOD);

	Graphics()->QuadsBegin();
	Graphics()->QuadsSetRotation(0);
	// Graphics()->SetColor(1.0f, 0, 0, 0.8f);
	Graphics()->SetColor(1, 1, 1, 0.8f);

	{
		IGraphics::CQuadItem QuadItem(Graphics()->ScreenWidth() / 2,
									  Graphics()->ScreenHeight() / 2,
									  Graphics()->ScreenWidth(),
									  -Graphics()->ScreenHeight());
		Graphics()->QuadsDraw(&QuadItem, 1);
	}

	Graphics()->QuadsEnd();
	Graphics()->ShaderEnd();

	// bloody tiles
	Graphics()->TextureSet(-2, RENDERBUFFER_TILES);

	Graphics()->QuadsBegin();
	Graphics()->QuadsSetRotation(0);
	Graphics()->SetColor(1.0f, 1.0f, 1.0f, 1.0f);

	{
		IGraphics::CQuadItem QuadItem(Graphics()->ScreenWidth() / 2,
									  Graphics()->ScreenHeight() / 2,
									  Graphics()->ScreenWidth(),
									  -Graphics()->ScreenHeight());
		Graphics()->QuadsDraw(&QuadItem, 1);
	}

	Graphics()->QuadsEnd();
}

vec3 CRenderTools::GetColorV3(int v)
{
	return HslToRgb(vec3(((v >> 16) & 0xff) / 255.0f, ((v >> 8) & 0xff) / 255.0f, 0.5f + (v & 0xff) / 255.0f * 0.5f));
}

void CRenderTools::RenderShield(vec2 Pos, vec2 Size, float State)
{
	Graphics()->TextureSet(g_pData->m_aImages[IMAGE_SHIELD].m_Id);

	Graphics()->QuadsBegin();
	Graphics()->QuadsSetRotation(0);
	Graphics()->SetColor(1, 1, 1, 0.5f);
	SelectSprite(SPRITE_SHIELD1 + State * 8, 0, 0, 0);
	IGraphics::CQuadItem QuadItem(Pos.x, Pos.y, Size.x, Size.y);
	Graphics()->QuadsDraw(&QuadItem, 1);
	Graphics()->QuadsEnd();
}

void CRenderTools::RenderHeal(vec2 Pos, vec2 Size, float State)
{
	Graphics()->TextureSet(g_pData->m_aImages[IMAGE_HEAL].m_Id);

	Graphics()->QuadsBegin();
	Graphics()->QuadsSetRotation(0);
	Graphics()->SetColor(1, 1, 1, 0.7f);
	SelectSprite(SPRITE_HEAL1 + State * 12, 0, 0, 0);
	IGraphics::CQuadItem QuadItem(Pos.x, Pos.y, Size.x, Size.y);
	Graphics()->QuadsDraw(&QuadItem, 1);
	Graphics()->QuadsEnd();
}

void CRenderTools::RenderTopper(CTeeRenderInfo *pInfo, vec2 Pos)
{
	Graphics()->TextureSet(pInfo->m_TopperTexture);
	Graphics()->QuadsBegin();
	Graphics()->SetColor(pInfo->m_ColorTopper.r, pInfo->m_ColorTopper.g, pInfo->m_ColorTopper.b, 1);

	Graphics()->QuadsSetRotation(0);

	Graphics()->QuadsSetSubset(0, 0, 1, 1);
	IGraphics::CQuadItem QuadItem(Pos.x, Pos.y, pInfo->m_Size, pInfo->m_Size);
	Graphics()->QuadsDraw(&QuadItem, 1);
	Graphics()->QuadsEnd();
}

void CRenderTools::RenderEye(CTeeRenderInfo *pInfo, vec2 Pos)
{
	Graphics()->TextureSet(pInfo->m_EyeTexture);
	Graphics()->QuadsBegin();
	Graphics()->SetColor(1, 1, 1, 1);

	Graphics()->QuadsSetRotation(0);
	Graphics()->QuadsSetSubset(0, 0, 1.0f / 4, 1);

	IGraphics::CQuadItem QuadItem(Pos.x, Pos.y, pInfo->m_Size, pInfo->m_Size / 2);
	Graphics()->QuadsDraw(&QuadItem, 1);
	Graphics()->QuadsEnd();
}

void CRenderTools::RenderHead(CTeeRenderInfo *pInfo, vec2 Pos)
{
	Graphics()->TextureSet(pInfo->m_HeadTexture);
	Graphics()->QuadsBegin();
	Graphics()->SetColor(1, 1, 1, 1);

	Graphics()->QuadsSetRotation(0);

	Graphics()->QuadsSetSubset(0, 0, 0.5f, 1);
	IGraphics::CQuadItem QuadItem(Pos.x, Pos.y, pInfo->m_Size / 2, pInfo->m_Size / 2);
	Graphics()->QuadsDraw(&QuadItem, 1);

	Graphics()->SetColor(1, 1, 1, 1);
	Graphics()->QuadsSetSubset(0.5f, 0, 1.0f, 1);
	IGraphics::CQuadItem QuadItem2(Pos.x, Pos.y, pInfo->m_Size / 2, pInfo->m_Size / 2);
	Graphics()->QuadsDraw(&QuadItem2, 1);
	Graphics()->QuadsEnd();
}

void CRenderTools::RenderBody(CTeeRenderInfo *pInfo, vec2 Pos)
{
	Graphics()->TextureSet(pInfo->m_BodyTexture);
	Graphics()->QuadsBegin();
	Graphics()->SetColor(pInfo->m_ColorBody.r, pInfo->m_ColorBody.g, pInfo->m_ColorBody.b, 1);

	Graphics()->QuadsSetRotation(0);

	Graphics()->QuadsSetSubset(0, 0, 0.5f, 1);
	IGraphics::CQuadItem QuadItem(Pos.x, Pos.y, pInfo->m_Size / 2, pInfo->m_Size / 2);
	Graphics()->QuadsDraw(&QuadItem, 1);

	Graphics()->SetColor(1, 1, 1, 1);
	Graphics()->QuadsSetSubset(0.5f, 0, 1.0f, 1);
	IGraphics::CQuadItem QuadItem2(Pos.x, Pos.y, pInfo->m_Size / 2, pInfo->m_Size / 2);
	Graphics()->QuadsDraw(&QuadItem2, 1);
	Graphics()->QuadsEnd();
}

void CRenderTools::RenderFoot(CTeeRenderInfo *pInfo, vec2 Pos)
{
	Graphics()->TextureSet(pInfo->m_FootTexture);
	Graphics()->QuadsBegin();
	Graphics()->SetColor(1, 1, 1, 1);

	Graphics()->QuadsSetRotation(0);

	IGraphics::CQuadItem QuadItem(Pos.x, Pos.y, pInfo->m_Size / 2, pInfo->m_Size / 2);
	Graphics()->QuadsDraw(&QuadItem, 1);
	Graphics()->QuadsEnd();
}

void CRenderTools::RenderHand(CTeeRenderInfo *pInfo, vec2 Pos)
{
	Graphics()->TextureSet(pInfo->m_HandTexture);
	Graphics()->QuadsBegin();
	Graphics()->SetColor(1, 1, 1, 1);

	Graphics()->QuadsSetRotation(0);
	Graphics()->QuadsSetSubset(0, 0, 1.0f / 4, 1);

	IGraphics::CQuadItem QuadItem(Pos.x, Pos.y, pInfo->m_Size / 2, pInfo->m_Size / 2);
	Graphics()->QuadsDraw(&QuadItem, 1);
	Graphics()->QuadsEnd();
}

static const std::map<string, std::map<string, CAnimAttachment *>> *FindDefaultSkin(const CAnimSkeletonInfo *pSkeleton)
{
	auto SkinIter = pSkeleton->m_lSkins.find("default");
	return SkinIter != pSkeleton->m_lSkins.end() ? &SkinIter->second : 0;
}

static CAnimAttachment *FindSlotAttachment(
	const std::map<string, std::map<string, CAnimAttachment *>> *pSkin, const CAnimAttachmentSlot *pSlot)
{
	if(!pSkin || !pSlot)
		return 0;
	auto SlotIter = pSkin->find(pSlot->m_Name);
	if(SlotIter == pSkin->end())
		return 0;
	auto AttachmentIter = SlotIter->second.find(pSlot->m_AttachmentSetup);
	return AttachmentIter != SlotIter->second.end() ? AttachmentIter->second : 0;
}

static const CTextureAtlasSprite *FindAtlasSpriteAndPage(
	const CTextureAtlas *pAtlas, const string &rName, const CTextureAtlasPage **ppPage)
{
	auto SpriteIter = pAtlas->m_lSprites.find(rName);
	if(SpriteIter == pAtlas->m_lSprites.end())
		return 0;
	const CTextureAtlasSprite &Sprite = SpriteIter->second;
	if(Sprite.m_PageId < 0 || Sprite.m_PageId >= pAtlas->m_lPages.size())
		return 0;
	*ppPage = &pAtlas->m_lPages[Sprite.m_PageId];
	return &Sprite;
}

void CRenderTools::RenderPortrait(CTeeRenderInfo *pInfo, vec2 Pos, int EyeType)
{
	vec2 Position = Pos;

	int Atlas = 0;

	CSkeletonAnimation *AnimData = CPlayerInfo::GetIdle()->Animation();
	CAnimSkeletonInfo *pSkeleton = Skelebank()->m_lSkeletons[Atlas];
	CTextureAtlas *pAtlas = Skelebank()->m_lAtlases[Atlas];

	dbg_assert(pSkeleton != 0x0, "missing skeleton information");

	// vec2 Scale = vec2(0.17f, 0.17f);
	vec2 Scale = vec2(1.0f, 1.0f) * pInfo->m_Size * 0.0032f;

	mat33 TransformationWorld = CalcTransformationMatrix(Position, Scale, 0.0f);

	float Time = 0.0f;

	CSpineAnimation *pAnimation = 0x0;

	{
		auto AnimIter = pSkeleton->m_lAnimations.find(Anim[AnimData->m_Anim]);
		if(AnimIter != pSkeleton->m_lAnimations.end())
			pAnimation = &AnimIter->second;
	}

	pSkeleton->UpdateBones(Time, pAnimation, AnimData);

	const auto *pDefaultSkin = pAtlas ? FindDefaultSkin(pSkeleton) : 0;
	if(pAtlas && pDefaultSkin)
	{
		int NumSlots = pSkeleton->m_lSlots.size();
		for(int i = 0; i < NumSlots; i++)
		{
			CAnimAttachmentSlot *pSlot = pSkeleton->m_lSlots[i];
			CAnimBone *pBone = pSlot->m_pBone;

			CAnimAttachment *pAttachmentBase = FindSlotAttachment(pDefaultSkin, pSlot);
			if(!pAttachmentBase)
				continue;

			switch(pAttachmentBase->m_Type)
			{
				case ATTACHMENT_SPRITE:
				{
					CAnimAttachmentSprite *pAttachment = (CAnimAttachmentSprite *)pAttachmentBase;

					if(pAttachment->m_SpecialType != AST_HEAD && pAttachment->m_SpecialType != AST_HEAD_ASSET &&
					   pAttachment->m_SpecialType != AST_HAT && pAttachment->m_SpecialType != AST_EYES)
						continue;

					const CTextureAtlasPage *pPage = 0;
					const CTextureAtlasSprite *pSprite = FindAtlasSpriteAndPage(pAtlas, pAttachment->m_Name, &pPage);
					if(!pSprite && pAttachment->m_SpecialType != AST_HAT)
						continue;

					mat33 AttachmentParent = CalcTransformationMatrix(
						pAttachment->m_Position, pAttachment->m_Scale, pAttachment->m_Rotation);

					const mat33 FullTransform = TransformationWorld * pBone->m_Transform * AttachmentParent;
					vec3 p0 = FullTransform * vec3(-pAttachment->m_Width / 2.0f, -pAttachment->m_Height / 2.0f, 1.0f);
					vec3 p1 = FullTransform * vec3(pAttachment->m_Width / 2.0f, -pAttachment->m_Height / 2.0f, 1.0f);
					vec3 p2 = FullTransform * vec3(-pAttachment->m_Width / 2.0f, pAttachment->m_Height / 2.0f, 1.0f);
					vec3 p3 = FullTransform * vec3(pAttachment->m_Width / 2.0f, pAttachment->m_Height / 2.0f, 1.0f);

					int SubsetType = 0;

					// render some slots with user selected texture with
					if(pAttachment->m_SpecialType == AST_HAT)
					{
						Graphics()->TextureSet(pInfo->m_TopperTexture);
						SubsetType = 1;
					}
					else if(pAttachment->m_SpecialType == AST_EYES)
					{
						Graphics()->TextureSet(pInfo->m_EyeTexture);
						SubsetType = 2;
					}
					else if(pAttachment->m_SpecialType == AST_HEAD)
					{
						Graphics()->TextureSet(pInfo->m_HeadTexture);
						SubsetType = 4;
					}
					else
						Graphics()->TextureSet(pPage->m_TexId);

					Graphics()->QuadsBegin();

					if(pAttachment->m_SpecialType == AST_HAT)
						Graphics()->SetColor(pInfo->m_ColorTopper.r, pInfo->m_ColorTopper.g, pInfo->m_ColorTopper.b, 1);

					if(pAttachment->m_SpecialType == AST_HEAD)
						Graphics()->SetColor(pInfo->m_ColorSkin.r, pInfo->m_ColorSkin.g, pInfo->m_ColorSkin.b, 1);

					if(SubsetType == 1)
						Graphics()->QuadsSetSubsetFree(0, 0, 1, 0, 0, 1, 1, 1);
					else if(SubsetType == 2)
					{
						float t0 = EyeType / 4.0f;
						float t1 = (EyeType + 1) / 4.0f;
						Graphics()->QuadsSetSubsetFree(t0, 0, t1, 0, t0, 1, t1, 1);
					}
					else if(SubsetType == 4) // head
					{
						Graphics()->QuadsSetSubsetFree(0, 0, 0.5f, 0, 0, 1, 0.5f, 1);
					}
					else
					{
						vec2 t0, t1, t2, t3;
						t0 = vec2(pSprite->m_X / pPage->m_Width, pSprite->m_Y / pPage->m_Height);
						t1 = vec2((pSprite->m_X + pSprite->m_Width) / pPage->m_Width, pSprite->m_Y / pPage->m_Height);
						t2 = vec2(pSprite->m_X / pPage->m_Width, (pSprite->m_Y + pSprite->m_Height) / pPage->m_Height);
						t3 = vec2((pSprite->m_X + pSprite->m_Width) / pPage->m_Width,
								  (pSprite->m_Y + pSprite->m_Height) / pPage->m_Height);

						if(pSprite->m_Rotate)
							Graphics()->QuadsSetSubsetFree(t2.x, t2.y, t0.x, t0.y, t3.x, t3.y, t1.x, t1.y);
						else
							Graphics()->QuadsSetSubsetFree(t0.x, t0.y, t1.x, t1.y, t2.x, t2.y, t3.x, t3.y);
					}

					IGraphics::CFreeformItem FreeFormItem(p0.x, p0.y, p1.x, p1.y, p2.x, p2.y, p3.x, p3.y);

					Graphics()->QuadsDrawFreeform(&FreeFormItem, 1);

					// double rendering for bodies
					if(SubsetType == 3 || SubsetType == 4)
					{
						Graphics()->SetColor(1, 1, 1, 1);
						Graphics()->QuadsSetSubsetFree(0.5f, 0, 1.0f, 0, 0.5f, 1, 1, 1);

						IGraphics::CFreeformItem FreeFormItem2(p0.x, p0.y, p1.x, p1.y, p2.x, p2.y, p3.x, p3.y);

						Graphics()->QuadsDrawFreeform(&FreeFormItem2, 1);
					}
					Graphics()->QuadsEnd();
				}
				break;
			}
		}
	}
}

static CAnimBone *FindAnimBone(CAnimSkeletonInfo *pSkeleton, const char *pName)
{
	for(int i = 0; i < pSkeleton->m_lBones.size(); i++)
		if(strcmp(pSkeleton->m_lBones[i]->m_Name, pName) == 0)
			return pSkeleton->m_lBones[i];
	return 0;
}

static vec2 BoneToParent(const mat33 &Parent, vec2 Point)
{
	const float x = Point.x - Parent.m02;
	const float y = Point.y - Parent.m12;
	const float Det = Parent.m00 * Parent.m11 - Parent.m01 * Parent.m10;
	if(Det > -0.0001f && Det < 0.0001f)
		return vec2(x, y);
	return vec2((Parent.m11 * x - Parent.m01 * y) / Det, (-Parent.m10 * x + Parent.m00 * y) / Det);
}

static void RebuildBone(CAnimBone *pBone, vec2 LocalPos, float LocalRot)
{
	pBone->m_Transform = CalcTransformationMatrix(LocalPos, vec2(1.0f, 1.0f), LocalRot);
	if(pBone->m_pParent)
		pBone->m_Transform = pBone->m_pParent->m_Transform * pBone->m_Transform;
}

static void PlantWardenLegs(CAnimSkeletonInfo *pSkeleton, CDroidAnim *pAnim, vec2 Origin, vec2 Scale)
{
	if(!pAnim || pAnim->m_Status == DROIDSTATUS_TERMINATED || Scale.x == 0.0f || Scale.y == 0.0f)
		return;

	// Body ride: everything under the pelvis moves with it. Mirroring flips the rotation sense.
	CAnimBone *pPelvis = FindAnimBone(pSkeleton, "pelvis");
	if(pPelvis)
	{
		const vec2 Shake = vec2(frandom() - frandom(), frandom() - frandom()) * pAnim->m_Shake * 7.0f;
		const vec2 Offset((pAnim->m_BodyOffset.x + Shake.x) / Scale.x, (pAnim->m_BodyOffset.y + Shake.y) / Scale.y);
		const float Rot = pAnim->m_BodyTilt * (Scale.x < 0.0f ? -1.0f : 1.0f) + Shake.x * 0.004f;
		const vec2 Pivot(pPelvis->m_Transform.m02, pPelvis->m_Transform.m12);
		const mat33 Ride = CalcTransformationMatrix(Pivot + Offset, vec2(1.0f, 1.0f), Rot) *
						   CalcTransformationMatrix(-Pivot, vec2(1.0f, 1.0f), 0.0f);
		for(int i = 0; i < pSkeleton->m_lBones.size(); i++)
			if(pSkeleton->m_lBones[i]->m_pParent)
				pSkeleton->m_lBones[i]->m_Transform = Ride * pSkeleton->m_lBones[i]->m_Transform;
	}

	static const char *s_aapName[4][4] = {
		{"rear_l_hip", "rear_l_knee", "rear_l_foot", "rear_l_toe"},
		{"front_l_hip", "front_l_knee", "front_l_foot", "front_l_toe"},
		{"front_r_hip", "front_r_knee", "front_r_foot", "front_r_toe"},
		{"rear_r_hip", "rear_r_knee", "rear_r_foot", "rear_r_toe"},
	};

	for(int i = 0; i < 4; i++)
	{
		CAnimBone *pHip = FindAnimBone(pSkeleton, s_aapName[i][0]);
		CAnimBone *pKnee = FindAnimBone(pSkeleton, s_aapName[i][1]);
		CAnimBone *pFoot = FindAnimBone(pSkeleton, s_aapName[i][2]);
		CAnimBone *pToe = FindAnimBone(pSkeleton, s_aapName[i][3]);
		if(!pHip || !pKnee || !pFoot || !pHip->m_pParent || pHip->m_Length < 1.0f || pKnee->m_Length < 1.0f)
			continue;
		const vec2 Foot = pAnim->m_aLegPos[i];
		if(Foot.x == 0.0f && Foot.y == 0.0f)
			continue;

		const vec2 Skel((Foot.x - Origin.x) / Scale.x, (Foot.y - Origin.y) / Scale.y - WARDEN_FOOT_ABOVE_GROUND);
		const vec2 HipWorld(pHip->m_Transform.m02, pHip->m_Transform.m12);
		const vec2 HipLocal = BoneToParent(pHip->m_pParent->m_Transform, HipWorld);
		const vec2 Target = BoneToParent(pHip->m_pParent->m_Transform, Skel);
		float HipRot, KneeRot;
		WardenSolveLegUp(HipLocal.x, HipLocal.y, Target.x, Target.y, pHip->m_Length, pKnee->m_Length, &HipRot, &KneeRot);
		RebuildBone(pHip, HipLocal, HipRot);
		RebuildBone(pKnee, vec2(pHip->m_Length, 0.0f), KneeRot);
		// Setup feet are level; keep the heel flat on the floor whatever the shin angle.
		RebuildBone(pFoot, vec2(pKnee->m_Length, 0.0f), -atan2f(pKnee->m_Transform.m10, pKnee->m_Transform.m00));
		if(pToe)
			RebuildBone(pToe, pToe->m_Position, pToe->m_Rotation);
	}
}

void CRenderTools::RenderSkeleton(vec2 Pos,
								  int Atlas,
								  const char *Anim,
								  float Time,
								  vec2 Scale,
								  int Dir,
								  float Angle,
								  int Team,
								  const char *pBaseAnim,
								  float BaseTime,
								  CDroidAnim *pDroidAnim)
{
	vec2 Position = Pos;

	CAnimSkeletonInfo *pSkeleton = Skelebank()->m_lSkeletons[Atlas];
	CTextureAtlas *pAtlas = Skelebank()->m_lAtlases[Atlas];

	dbg_assert(pSkeleton != 0x0, "missing skeleton information");

	// vec2 Scale = vec2(1.0f, 1.0f) * 0.15f;

	if(Dir == 1)
		Scale.x *= -1;

	// The angler banks its whole body into the swim direction; the worm head points along its path.
	const int Draw = pDroidAnim ? DroidVisual(pDroidAnim->m_Type).m_Draw : DROID_DRAW_NONE;
	const bool Angler = Draw == DROID_DRAW_ANGLER || Draw == DROID_DRAW_WORM;
	mat33 TransformationWorld = CalcTransformationMatrix(Position, Scale, Angler ? pDroidAnim->m_BodyTilt : 0.0f);

	CSpineAnimation *pAnimation = 0x0;
	CSpineAnimation *pBaseAnimation = 0x0;

	{
		auto AnimIter = pSkeleton->m_lAnimations.find(Anim);
		if(AnimIter != pSkeleton->m_lAnimations.end())
			pAnimation = &AnimIter->second;
	}
	if(pBaseAnim)
	{
		auto AnimIter = pSkeleton->m_lAnimations.find(pBaseAnim);
		if(AnimIter != pSkeleton->m_lAnimations.end())
			pBaseAnimation = &AnimIter->second;
	}

	pSkeleton->UpdateBones(Time, pAnimation, 0, Angle, 0, pBaseAnimation, BaseTime);
	if(pDroidAnim && DroidVisual(pDroidAnim->m_Type).m_Draw == DROID_DRAW_WARDEN)
		PlantWardenLegs(pSkeleton, pDroidAnim, Position, Scale);

	const auto *pDefaultSkin = pAtlas ? FindDefaultSkin(pSkeleton) : 0;
	if(pAtlas && pDefaultSkin)
	{
		int NumSlots = pSkeleton->m_lSlots.size();
		for(int i = 0; i < NumSlots; i++)
		{
			CAnimAttachmentSlot *pSlot = pSkeleton->m_lSlots[i];
			CAnimBone *pBone = pSlot->m_pBone;

			CAnimAttachment *pAttachmentBase = FindSlotAttachment(pDefaultSkin, pSlot);
			if(!pAttachmentBase)
				continue;

			switch(pAttachmentBase->m_Type)
			{
				case ATTACHMENT_SPRITE:
				{
					CAnimAttachmentSprite *pAttachment = (CAnimAttachmentSprite *)pAttachmentBase;

					const CTextureAtlasPage *pPage = 0;
					const CTextureAtlasSprite *pSprite = FindAtlasSpriteAndPage(pAtlas, pAttachment->m_Name, &pPage);
					if(!pSprite)
						continue;

					mat33 AttachmentParent = CalcTransformationMatrix(
						pAttachment->m_Position, pAttachment->m_Scale, pAttachment->m_Rotation);

					const mat33 FullTransform = TransformationWorld * pBone->m_Transform * AttachmentParent;
					vec3 p0 = FullTransform * vec3(-pAttachment->m_Width / 2.0f, -pAttachment->m_Height / 2.0f, 1.0f);
					vec3 p1 = FullTransform * vec3(pAttachment->m_Width / 2.0f, -pAttachment->m_Height / 2.0f, 1.0f);
					vec3 p2 = FullTransform * vec3(-pAttachment->m_Width / 2.0f, pAttachment->m_Height / 2.0f, 1.0f);
					vec3 p3 = FullTransform * vec3(pAttachment->m_Width / 2.0f, pAttachment->m_Height / 2.0f, 1.0f);

					bool Screen = false;
					bool ScreenShader = false;

					if(strlen(pSlot->m_Name) > 3 && pSlot->m_Name[0] == '_' && pSlot->m_Name[1] == 's' &&
					   pSlot->m_Name[2] == 'c')
					{
						Screen = true;
					}
					else if(strlen(pSlot->m_Name) > 3 && pSlot->m_Name[0] == 's' && pSlot->m_Name[1] == 'c' &&
							pSlot->m_Name[2] == 'r')
					{
						Graphics()->ShaderBegin(SHADER_ELECTRIC, 1.0f);
						Screen = true;
						ScreenShader = true;
					}

					Graphics()->TextureSet(pPage->m_TexId);
					Graphics()->QuadsBegin();
					Graphics()->SetColor(1, 1, 1, 1);

					if(Screen)
					{
						switch(int(Pos.x / 32) % 4)
						{
							case 0:
								Graphics()->SetColor(0.5f, 0.7f, 1.0f, 1);
								break;
							case 1:
								Graphics()->SetColor(0.4f, 1.0f, 0.4f, 1);
								break;
							case 2:
								Graphics()->SetColor(1.0f, 0.5f, 0.5f, 1);
								break;
							case 3:
								Graphics()->SetColor(0.2f, 1.0f, 1.0f, 1);
								break;
							default:
								Graphics()->SetColor(0.5f, 0.7f, 1.0f, 1);
								break;
						}
					}
					else if(pAttachment->m_SpecialType == AST_TEAM)
					{
						if(Team == TEAM_RED)
							Graphics()->SetColor(1.0f, 0.3f, 0.0f, 1);
						else if(Team == TEAM_BLUE)
							Graphics()->SetColor(0.0f, 0.3f, 1.0f, 1);
					}

					{
						vec2 t0, t1, t2, t3;
						t0 = vec2(pSprite->m_X / pPage->m_Width, pSprite->m_Y / pPage->m_Height);
						t1 = vec2((pSprite->m_X + pSprite->m_Width) / pPage->m_Width, pSprite->m_Y / pPage->m_Height);
						t2 = vec2(pSprite->m_X / pPage->m_Width, (pSprite->m_Y + pSprite->m_Height) / pPage->m_Height);
						t3 = vec2((pSprite->m_X + pSprite->m_Width) / pPage->m_Width,
								  (pSprite->m_Y + pSprite->m_Height) / pPage->m_Height);

						if(pSprite->m_Rotate)
							Graphics()->QuadsSetSubsetFree(t2.x, t2.y, t0.x, t0.y, t3.x, t3.y, t1.x, t1.y);
						else
							Graphics()->QuadsSetSubsetFree(t0.x, t0.y, t1.x, t1.y, t2.x, t2.y, t3.x, t3.y);
					}

					IGraphics::CFreeformItem FreeFormItem(p0.x, p0.y, p1.x, p1.y, p2.x, p2.y, p3.x, p3.y);

					Graphics()->QuadsDrawFreeform(&FreeFormItem, 1);
					Graphics()->QuadsEnd();

					if(ScreenShader)
						Graphics()->ShaderEnd();
				}
				break;
			}
		}
	}
}

vec2 CRenderTools::SkeletonBonePos(int Atlas, const char *pBone, vec2 Pos, vec2 Scale, int Dir, float Rot)
{
	CAnimSkeletonInfo *pSkeleton = Skelebank()->m_lSkeletons[Atlas];
	CAnimBone *pFound = pSkeleton ? FindAnimBone(pSkeleton, pBone) : 0;
	if(!pFound)
		return Pos;
	if(Dir == 1)
		Scale.x *= -1;
	const vec3 p = CalcTransformationMatrix(Pos, Scale, Rot) * pFound->m_Transform * vec3(0.0f, 0.0f, 1.0f);
	return vec2(p.x, p.y);
}

void CRenderTools::RenderAtlasSprite(int Atlas, const char *pName, vec2 Pos, vec2 Size, float Angle)
{
	CTextureAtlas *pAtlas = Skelebank()->m_lAtlases[Atlas];
	if(!pAtlas)
		return;
	auto SpriteIter = pAtlas->m_lSprites.find(pName);
	if(SpriteIter == pAtlas->m_lSprites.end())
		return;
	const CTextureAtlasSprite &Sprite = SpriteIter->second;
	if(Sprite.m_PageId < 0 || Sprite.m_PageId >= pAtlas->m_lPages.size())
		return;
	const CTextureAtlasPage &Page = pAtlas->m_lPages[Sprite.m_PageId];
	float x0 = Sprite.m_X / Page.m_Width, x1 = (Sprite.m_X + Sprite.m_Width) / Page.m_Width;
	float y0 = Sprite.m_Y / Page.m_Height, y1 = (Sprite.m_Y + Sprite.m_Height) / Page.m_Height;
	// Keep the art upright when it points left.
	if(cosf(Angle) < 0.0f)
	{
		const float t = y0;
		y0 = y1;
		y1 = t;
	}
	Graphics()->TextureSet(Page.m_TexId);
	Graphics()->QuadsBegin();
	Graphics()->SetColor(1, 1, 1, 1);
	Graphics()->QuadsSetSubset(x0, y0, x1, y1);
	Graphics()->QuadsSetRotation(Angle);
	IGraphics::CQuadItem Quad(Pos.x, Pos.y, Size.x, Size.y);
	Graphics()->QuadsDraw(&Quad, 1);
	Graphics()->QuadsEnd();
}

void CRenderTools::RenderAtlasSpriteEx(int Atlas, const char *pName, vec2 Pos, vec2 Size, float Angle, bool FlipX, bool FlipY, vec4 Color)
{
	CTextureAtlas *pAtlas = Skelebank()->m_lAtlases[Atlas];
	if(!pAtlas)
		return;
	auto SpriteIter = pAtlas->m_lSprites.find(pName);
	if(SpriteIter == pAtlas->m_lSprites.end())
		return;
	const CTextureAtlasSprite &Sprite = SpriteIter->second;
	if(Sprite.m_PageId < 0 || Sprite.m_PageId >= pAtlas->m_lPages.size())
		return;
	const CTextureAtlasPage &Page = pAtlas->m_lPages[Sprite.m_PageId];
	float x0 = Sprite.m_X / Page.m_Width, x1 = (Sprite.m_X + Sprite.m_Width) / Page.m_Width;
	float y0 = Sprite.m_Y / Page.m_Height, y1 = (Sprite.m_Y + Sprite.m_Height) / Page.m_Height;
	if(FlipX)
	{
		const float t = x0;
		x0 = x1;
		x1 = t;
	}
	if(FlipY)
	{
		const float t = y0;
		y0 = y1;
		y1 = t;
	}
	Graphics()->TextureSet(Page.m_TexId);
	Graphics()->QuadsBegin();
	Graphics()->SetColor(Color.r, Color.g, Color.b, Color.a);
	Graphics()->QuadsSetSubset(x0, y0, x1, y1);
	Graphics()->QuadsSetRotation(Angle);
	IGraphics::CQuadItem Quad(Pos.x, Pos.y, Size.x, Size.y);
	Graphics()->QuadsDraw(&Quad, 1);
	Graphics()->QuadsEnd();
}

void CRenderTools::RenderWardenArm(vec2 From, vec2 To, float Scale)
{
	const vec2 Diff = To - From;
	const float Len = length(Diff);
	if(Len < 1.0f)
		return;
	const vec2 Dir = Diff / Len;
	const float Angle = atan2f(Dir.y, Dir.x);
	const float Step = 150.0f * Scale;
	for(float s = 0.0f; s < Len; s += Step)
	{
		const float Piece = min(Step, Len - s);
		RenderAtlasSprite(ATLAS_FOUNDRY_WARDEN, "upper_link", From + Dir * (s + Piece * 0.5f), vec2(Piece + 24.0f * Scale, 56.0f * Scale), Angle);
	}
	RenderAtlasSprite(ATLAS_FOUNDRY_WARDEN, "shoulder", From, vec2(90.0f, 90.0f) * Scale, Angle);
	RenderAtlasSprite(ATLAS_FOUNDRY_WARDEN, "crusher", To + Dir * 40.0f * Scale, vec2(228.0f, 118.0f) * Scale, Angle);
}

void CRenderTools::RenderWalker(vec2 Pos, int Anim, float Time, int Dir, float Angle, int Status, int Type)
{
	vec2 Position = Pos;
	int Atlas = ATLAS_DROID_WALKER;

	if(Anim > 2)
		Atlas = ATLAS_DRONE;

	if(Anim < 0)
		Atlas = ATLAS_WALKER_BOTTOM;

	CAnimSkeletonInfo *pSkeleton = Skelebank()->m_lSkeletons[Atlas];
	CTextureAtlas *pAtlas = Skelebank()->m_lAtlases[Atlas];

	dbg_assert(pSkeleton != 0x0, "missing skeleton information");

	vec2 Scale = vec2(1.0f, 1.0f) * 0.15f * DroidVisual(Type).m_Scale;

	if(Dir == 1)
		Scale.x *= -1;

	mat33 TransformationWorld = CalcTransformationMatrix(Position, Scale, 0.0f);

	CSpineAnimation *pAnimation = 0x0;

	if(Anim == 0 || Anim == 3)
	{
		auto AnimIter = pSkeleton->m_lAnimations.find("idle");
		if(AnimIter != pSkeleton->m_lAnimations.end())
			pAnimation = &AnimIter->second;
	}
	else if(Anim < 0)
	{
		auto AnimIter = pSkeleton->m_lAnimations.find("fall");
		if(AnimIter != pSkeleton->m_lAnimations.end())
			pAnimation = &AnimIter->second;
	}
	else if(Anim < 3)
	{
		auto AnimIter = pSkeleton->m_lAnimations.find("move");
		if(AnimIter != pSkeleton->m_lAnimations.end())
			pAnimation = &AnimIter->second;
	}

	pSkeleton->UpdateBones(Time, pAnimation, 0, Angle);

	const auto *pDefaultSkin = pAtlas ? FindDefaultSkin(pSkeleton) : 0;
	if(pAtlas && pDefaultSkin)
	{
		int NumSlots = pSkeleton->m_lSlots.size();
		for(int i = 0; i < NumSlots; i++)
		{
			CAnimAttachmentSlot *pSlot = pSkeleton->m_lSlots[i];
			CAnimBone *pBone = pSlot->m_pBone;

			CAnimAttachment *pAttachmentBase = FindSlotAttachment(pDefaultSkin, pSlot);
			if(!pAttachmentBase)
				continue;

			switch(pAttachmentBase->m_Type)
			{
				case ATTACHMENT_SPRITE:
				{
					CAnimAttachmentSprite *pAttachment = (CAnimAttachmentSprite *)pAttachmentBase;

					const CTextureAtlasPage *pPage = 0;
					const CTextureAtlasSprite *pSprite = FindAtlasSpriteAndPage(pAtlas, pAttachment->m_Name, &pPage);
					if(!pSprite)
						continue;

					mat33 AttachmentParent = CalcTransformationMatrix(
						pAttachment->m_Position, pAttachment->m_Scale, pAttachment->m_Rotation);

					const mat33 FullTransform = TransformationWorld * pBone->m_Transform * AttachmentParent;
					vec3 p0 = FullTransform * vec3(-pAttachment->m_Width / 2.0f, -pAttachment->m_Height / 2.0f, 1.0f);
					vec3 p1 = FullTransform * vec3(pAttachment->m_Width / 2.0f, -pAttachment->m_Height / 2.0f, 1.0f);
					vec3 p2 = FullTransform * vec3(-pAttachment->m_Width / 2.0f, pAttachment->m_Height / 2.0f, 1.0f);
					vec3 p3 = FullTransform * vec3(pAttachment->m_Width / 2.0f, pAttachment->m_Height / 2.0f, 1.0f);

					Graphics()->TextureSet(pPage->m_TexId);
					Graphics()->QuadsBegin();

					{
						vec2 t0, t1, t2, t3;
						t0 = vec2(pSprite->m_X / pPage->m_Width, pSprite->m_Y / pPage->m_Height);
						t1 = vec2((pSprite->m_X + pSprite->m_Width) / pPage->m_Width, pSprite->m_Y / pPage->m_Height);
						t2 = vec2(pSprite->m_X / pPage->m_Width, (pSprite->m_Y + pSprite->m_Height) / pPage->m_Height);
						t3 = vec2((pSprite->m_X + pSprite->m_Width) / pPage->m_Width,
								  (pSprite->m_Y + pSprite->m_Height) / pPage->m_Height);

						if(pSprite->m_Rotate)
							Graphics()->QuadsSetSubsetFree(t2.x, t2.y, t0.x, t0.y, t3.x, t3.y, t1.x, t1.y);
						else
							Graphics()->QuadsSetSubsetFree(t0.x, t0.y, t1.x, t1.y, t2.x, t2.y, t3.x, t3.y);
					}

					IGraphics::CFreeformItem FreeFormItem(p0.x, p0.y, p1.x, p1.y, p2.x, p2.y, p3.x, p3.y);

					Graphics()->QuadsDrawFreeform(&FreeFormItem, 1);
					Graphics()->QuadsEnd();
				}
				break;
			}
		}
	}
}

void CRenderTools::RenderStarDroid(
	vec2 Pos, int Anim, float Time, int Dir, float Angle, int Status, CDroidAnim *pDroidAnim)
{
	vec2 Position = Pos;
	int Atlas = ATLAS_DROID_STAR;

	CAnimSkeletonInfo *pSkeleton = Skelebank()->m_lSkeletons[Atlas];
	CTextureAtlas *pAtlas = Skelebank()->m_lAtlases[Atlas];

	dbg_assert(pSkeleton != 0x0, "missing skeleton information");

	const int Type = pDroidAnim ? pDroidAnim->m_Type : -1;
	vec2 Scale = vec2(1.0f, 1.0f) * 0.6f * DroidVisual(Type).m_Scale;

	if(Dir == 1)
		Scale.x *= -1;

	mat33 TransformationWorld = CalcTransformationMatrix(Position, Scale, 0.0f);

	CSpineAnimation *pAnimation = 0x0;

	if(Anim == 0)
	{
		auto AnimIter = pSkeleton->m_lAnimations.find("idle");
		if(AnimIter != pSkeleton->m_lAnimations.end())
			pAnimation = &AnimIter->second;
	}
	else if(Anim == 1)
	{
		auto AnimIter = pSkeleton->m_lAnimations.find("shoot");
		if(AnimIter != pSkeleton->m_lAnimations.end())
			pAnimation = &AnimIter->second;
	}

	pSkeleton->UpdateBones(Time, pAnimation, 0, Angle, pDroidAnim);

	const auto *pDefaultSkin = pAtlas ? FindDefaultSkin(pSkeleton) : 0;
	if(pAtlas && pDefaultSkin)
	{
		int NumSlots = pSkeleton->m_lSlots.size();
		for(int i = 0; i < NumSlots; i++)
		{
			CAnimAttachmentSlot *pSlot = pSkeleton->m_lSlots[i];
			CAnimBone *pBone = pSlot->m_pBone;

			CAnimAttachment *pAttachmentBase = FindSlotAttachment(pDefaultSkin, pSlot);
			if(!pAttachmentBase)
				continue;

			switch(pAttachmentBase->m_Type)
			{
				case ATTACHMENT_SPRITE:
				{
					CAnimAttachmentSprite *pAttachment = (CAnimAttachmentSprite *)pAttachmentBase;

					const CTextureAtlasPage *pPage = 0;
					const CTextureAtlasSprite *pSprite = FindAtlasSpriteAndPage(pAtlas, pAttachment->m_Name, &pPage);
					if(!pSprite)
						continue;

					mat33 AttachmentParent = CalcTransformationMatrix(
						pAttachment->m_Position, pAttachment->m_Scale, pAttachment->m_Rotation);

					const mat33 FullTransform = TransformationWorld * pBone->m_Transform * AttachmentParent;
					vec3 p0 = FullTransform * vec3(-pAttachment->m_Width / 2.0f, -pAttachment->m_Height / 2.0f, 1.0f);
					vec3 p1 = FullTransform * vec3(pAttachment->m_Width / 2.0f, -pAttachment->m_Height / 2.0f, 1.0f);
					vec3 p2 = FullTransform * vec3(-pAttachment->m_Width / 2.0f, pAttachment->m_Height / 2.0f, 1.0f);
					vec3 p3 = FullTransform * vec3(pAttachment->m_Width / 2.0f, pAttachment->m_Height / 2.0f, 1.0f);

					int SubsetType = 0;

					if(pAttachment->m_SpecialType == AST_JET1 || pAttachment->m_SpecialType == AST_JET2 ||
					   pAttachment->m_SpecialType == AST_JET)
					{
						if(Status != DROIDSTATUS_TERMINATED)
						{
							Graphics()->TextureSet(g_pData->m_aImages[IMAGE_JET].m_Id);
							SubsetType = 2;

							vec3 p = (p0 + p1 + p2 + p3) / 4.0f;

							if(pAttachment->m_SpecialType == AST_JET1)
							{
								pDroidAnim->m_aVectorValue[CDroidAnim::THRUST1_POS] = vec2(p.x, p.y);
								pDroidAnim->m_aVectorValue[CDroidAnim::THRUST1_VEL] =
									normalize(vec2(p1.x - p0.x, p1.y - p0.y));
							}
							else if(pAttachment->m_SpecialType == AST_JET2)
							{
								pDroidAnim->m_aVectorValue[CDroidAnim::THRUST2_POS] = vec2(p.x, p.y);
								pDroidAnim->m_aVectorValue[CDroidAnim::THRUST2_VEL] =
									normalize(vec2(p1.x - p0.x, p1.y - p0.y));
							}
						}
					}
					else
						Graphics()->TextureSet(pPage->m_TexId);

					Graphics()->QuadsBegin();

					if(SubsetType != 2)
					{
						const vec4 Color = DroidVisual(Type).m_Color;
						Graphics()->SetColor(Color.r, Color.g, Color.b, Color.a);
					}
					else
						Graphics()->SetColor(1, 1, 1, 1);

					if(SubsetType == 1)
					{
						Graphics()->QuadsSetSubsetFree(0, 0, 1, 0, 0, 1, 1, 1);
					}
					else if(SubsetType == 2)
					{
						int i = rand() % 3;
						float t0 = i / 4.0f;
						float t1 = (i + 1) / 4.0f;
						Graphics()->QuadsSetSubsetFree(t0, 0, t1, 0, t0, 1, t1, 1);
					}
					else
					{
						vec2 t0, t1, t2, t3;
						t0 = vec2(pSprite->m_X / pPage->m_Width, pSprite->m_Y / pPage->m_Height);
						t1 = vec2((pSprite->m_X + pSprite->m_Width) / pPage->m_Width, pSprite->m_Y / pPage->m_Height);
						t2 = vec2(pSprite->m_X / pPage->m_Width, (pSprite->m_Y + pSprite->m_Height) / pPage->m_Height);
						t3 = vec2((pSprite->m_X + pSprite->m_Width) / pPage->m_Width,
								  (pSprite->m_Y + pSprite->m_Height) / pPage->m_Height);

						if(pSprite->m_Rotate)
							Graphics()->QuadsSetSubsetFree(t2.x, t2.y, t0.x, t0.y, t3.x, t3.y, t1.x, t1.y);
						else
							Graphics()->QuadsSetSubsetFree(t0.x, t0.y, t1.x, t1.y, t2.x, t2.y, t3.x, t3.y);
					}

					IGraphics::CFreeformItem FreeFormItem(p0.x, p0.y, p1.x, p1.y, p2.x, p2.y, p3.x, p3.y);

					Graphics()->QuadsDrawFreeform(&FreeFormItem, 1);
					Graphics()->QuadsEnd();
				}
				break;
			}
		}
	}
}

void CRenderTools::RenderCrawlerDroid(
	vec2 Pos, int Anim, float Time, int Dir, float Angle, int Status, CDroidAnim *pDroidAnim, bool Render)
{
	vec2 Position = Pos;
	int Atlas = ATLAS_DROID_CRAWLER;
	const int Type = pDroidAnim->m_Type;

	CAnimSkeletonInfo *pSkeleton = Skelebank()->m_lSkeletons[Atlas];
	CTextureAtlas *pAtlas = Skelebank()->m_lAtlases[Atlas];

	dbg_assert(pSkeleton != 0x0, "missing skeleton information");

	vec2 Scale = vec2(1.0f, 1.0f) * 0.4f * DroidVisual(Type).m_Scale;

	if(Dir == 1)
		Scale.x *= -1;

	mat33 TransformationWorld = CalcTransformationMatrix(Position, Scale, Angle);

	CSpineAnimation *pAnimation = 0x0;

	// ugly
	if(Anim == 0)
	{
		auto AnimIter = pSkeleton->m_lAnimations.find("idle");
		if(AnimIter != pSkeleton->m_lAnimations.end())
			pAnimation = &AnimIter->second;
	}

	pSkeleton->UpdateBones(Time, pAnimation, 0, Angle, pDroidAnim);

	const auto *pDefaultSkin = pAtlas ? FindDefaultSkin(pSkeleton) : 0;
	if(pAtlas && pDefaultSkin)
	{
		int NumSlots = pSkeleton->m_lSlots.size();
		for(int i = 0; i < NumSlots; i++)
		{
			CAnimAttachmentSlot *pSlot = pSkeleton->m_lSlots[i];
			CAnimBone *pBone = pSlot->m_pBone;

			CAnimAttachment *pAttachmentBase = FindSlotAttachment(pDefaultSkin, pSlot);
			if(!pAttachmentBase)
				continue;

			switch(pAttachmentBase->m_Type)
			{
				case ATTACHMENT_SPRITE:
				{
					CAnimAttachmentSprite *pAttachment = (CAnimAttachmentSprite *)pAttachmentBase;

					const CTextureAtlasPage *pPage = 0;
					const CTextureAtlasSprite *pSprite = FindAtlasSpriteAndPage(pAtlas, pAttachment->m_Name, &pPage);
					if(!pSprite)
						continue;

					mat33 AttachmentParent = CalcTransformationMatrix(
						pAttachment->m_Position, pAttachment->m_Scale, pAttachment->m_Rotation);

					const mat33 FullTransform = TransformationWorld * pBone->m_Transform * AttachmentParent;
					vec3 p0 = FullTransform * vec3(-pAttachment->m_Width / 2.0f, -pAttachment->m_Height / 2.0f, 1.0f);
					vec3 p1 = FullTransform * vec3(pAttachment->m_Width / 2.0f, -pAttachment->m_Height / 2.0f, 1.0f);
					vec3 p2 = FullTransform * vec3(-pAttachment->m_Width / 2.0f, pAttachment->m_Height / 2.0f, 1.0f);
					vec3 p3 = FullTransform * vec3(pAttachment->m_Width / 2.0f, pAttachment->m_Height / 2.0f, 1.0f);

					int SubsetType = 0;

					vec3 p = (p0 + p1 + p2 + p3) / 4.0f;

					if(strcmp(pSlot->m_Name, "body_attach_1") == 0)
						pDroidAnim->m_aVectorValue[CDroidAnim::ATTACH1_POS] = vec2(p.x, p.y);

					if(strcmp(pSlot->m_Name, "body_attach_2") == 0)
						pDroidAnim->m_aVectorValue[CDroidAnim::ATTACH2_POS] = vec2(p.x, p.y);

					if(Render)
					{
						Graphics()->TextureSet(pPage->m_TexId);
						Graphics()->QuadsBegin();

						const vec4 Color = DroidVisual(Type).m_Color;
						Graphics()->SetColor(Color.r, Color.g, Color.b, Color.a);

						if(pAttachment->m_SpecialType == AST_EYE)
							Graphics()->SetColor(1, 1, 1, 1);

						if(SubsetType == 1)
						{
							Graphics()->QuadsSetSubsetFree(0, 0, 1, 0, 0, 1, 1, 1);
						}
						else if(SubsetType == 2)
						{
							int i = rand() % 3;
							float t0 = i / 4.0f;
							float t1 = (i + 1) / 4.0f;
							Graphics()->QuadsSetSubsetFree(t0, 0, t1, 0, t0, 1, t1, 1);
						}
						else
						{
							vec2 t0, t1, t2, t3;
							t0 = vec2(pSprite->m_X / pPage->m_Width, pSprite->m_Y / pPage->m_Height);
							t1 = vec2((pSprite->m_X + pSprite->m_Width) / pPage->m_Width,
									  pSprite->m_Y / pPage->m_Height);
							t2 = vec2(pSprite->m_X / pPage->m_Width,
									  (pSprite->m_Y + pSprite->m_Height) / pPage->m_Height);
							t3 = vec2((pSprite->m_X + pSprite->m_Width) / pPage->m_Width,
									  (pSprite->m_Y + pSprite->m_Height) / pPage->m_Height);

							if(pSprite->m_Rotate)
								Graphics()->QuadsSetSubsetFree(t2.x, t2.y, t0.x, t0.y, t3.x, t3.y, t1.x, t1.y);
							else
								Graphics()->QuadsSetSubsetFree(t0.x, t0.y, t1.x, t1.y, t2.x, t2.y, t3.x, t3.y);
						}

						IGraphics::CFreeformItem FreeFormItem(p0.x, p0.y, p1.x, p1.y, p2.x, p2.y, p3.x, p3.y);

						Graphics()->QuadsDrawFreeform(&FreeFormItem, 1);
						Graphics()->QuadsEnd();
					}
				}
				break;
			}
		}
	}
}

void CRenderTools::RenderCrawlerLegs(CDroidAnim *pDroidAnim)
{
	// vec2 Pos = pDroidAnim->m_Pos;
	int Dir = pDroidAnim->m_Dir;

	const int Type = pDroidAnim->m_Type;
	const CDroidVisual &Visual = DroidVisual(Type);
	float Scale = Visual.m_Scale;
	const vec2 Offset = vec2(0, -32) * Scale * (0.8f + Scale * 0.2f);

	if(abs(pDroidAnim->m_aVectorValue[CDroidAnim::ATTACH1_POS].x - pDroidAnim->m_aLegPos[0].x) > 300 ||
	   abs(pDroidAnim->m_aVectorValue[CDroidAnim::ATTACH1_POS].y - pDroidAnim->m_aLegPos[0].y) > 300)
		return;

	Graphics()->TextureSet(g_pData->m_aImages[IMAGE_CRAWLER_LEG2].m_Id);
	Graphics()->QuadsBegin();

	Graphics()->SetColor(Visual.m_LegColor.r, Visual.m_LegColor.g, Visual.m_LegColor.b, Visual.m_LegColor.a);

	for(int i = 0; i < 4; i++)
	{
		vec2 LegPos = pDroidAnim->m_aLegPos[i] + Offset;

		vec2 p;

		if((i < 2 && Dir > 0) || (i >= 2 && Dir < 0))
			p = pDroidAnim->m_aVectorValue[CDroidAnim::ATTACH1_POS];
		else
			p = pDroidAnim->m_aVectorValue[CDroidAnim::ATTACH2_POS];

		float a = GetAngle(normalize(LegPos - p));

		float a1 = a - pi / 2.0f;
		float a2 = a - pi / 2.0f;
		float a3 = a + pi / 2.0f;
		float a4 = a + pi / 2.0f;

		float s1 = 4.0f * Scale;

		vec2 p1 = LegPos + vec2(cos(a1), sin(a1)) * s1;
		vec2 p2 = p + vec2(cos(a2), sin(a2)) * s1;
		vec2 p3 = LegPos + vec2(cos(a3), sin(a3)) * s1;
		vec2 p4 = p + vec2(cos(a4), sin(a4)) * s1;

		Graphics()->QuadsSetSubsetFree(0, 0, 1, 0, 0, 1, 1, 1);

		IGraphics::CFreeformItem FreeFormItem(p1.x, p1.y, p2.x, p2.y, p3.x, p3.y, p4.x, p4.y);

		Graphics()->QuadsDrawFreeform(&FreeFormItem, 1);
	}

	Graphics()->QuadsEnd();

	// render leg tips
	Graphics()->TextureSet(g_pData->m_aImages[IMAGE_CRAWLER_LEG1].m_Id);
	Graphics()->QuadsBegin();

	Graphics()->SetColor(Visual.m_LegColor.r, Visual.m_LegColor.g, Visual.m_LegColor.b, Visual.m_LegColor.a);

	vec2 Size = vec2(64, 256) * 0.5f * Scale;

	for(int i = 0; i < 4; i++)
	{
		/*
		if (i == 0 || i == 1)
		{
			if (pDroidAnim->m_Dir == 1 && pDroidAnim->m_Anim == DROIDANIM_JUMPATTACK)
				Graphics()->QuadsSetRotation(Angle+1.0f);
			else
				Graphics()->QuadsSetRotation(Angle-0.03f);
		}
		else
		{
			if (pDroidAnim->m_Dir == -1 && pDroidAnim->m_Anim == DROIDANIM_JUMPATTACK)
				Graphics()->QuadsSetRotation(Angle-1.0f);
			else
				Graphics()->QuadsSetRotation(Angle+0.03f);
		}
		*/

		Graphics()->QuadsSetRotation(pDroidAnim->m_aLegAngle[i]);

		SelectSprite(SPRITE_CRAWLER_LEG, i < 2 ? SPRITE_FLAG_FLIP_X : 0);

		vec2 p = pDroidAnim->m_aLegPos[i] + Offset;

		IGraphics::CQuadItem QuadItem(p.x, p.y, Size.x, Size.y);
		Graphics()->QuadsDraw(&QuadItem, 1);
	}

	Graphics()->QuadsEnd();
}

void CRenderTools::RenderStaticPlayer(CTeeRenderInfo *pInfo, vec2 Pos)
{
	vec2 Position = Pos;

	int Atlas = 0;

	RenderSkeleton(Position + vec2(0, 16),
				   pInfo,
				   CPlayerInfo::GetIdle()->Animation(),
				   0,
				   Skelebank()->m_lSkeletons[Atlas],
				   Skelebank()->m_lAtlases[Atlas],
				   CPlayerInfo::GetIdle());

	// render hand
	float HandBaseSize = 15.0f;

	Graphics()->TextureSet(pInfo->m_HandTexture);
	Graphics()->QuadsBegin();
	Graphics()->SetColor(pInfo->m_ColorSkin.r, pInfo->m_ColorSkin.g, pInfo->m_ColorSkin.b, 1);

	Graphics()->QuadsSetRotation(90);

	// two passes
	// for (int i = 0; i < 2; i++)
	{
		// bool OutLine = i == 0;

		// SelectSprite(OutLine?SPRITE_TEE_HAND_OUTLINE:SPRITE_TEE_HAND);
		SelectSprite(SPRITE_HAND1_1);
		Graphics()->QuadsSetSubset(0, 0, 1.0f / 4, 1);
		IGraphics::CQuadItem QuadItem(Pos.x - 10, Pos.y, HandBaseSize * 2, HandBaseSize * 2);
		Graphics()->QuadsDraw(&QuadItem, 1);
	}

	Graphics()->QuadsEnd();
}

void CRenderTools::RenderArm(CPlayerInfo *PlayerInfo, CTeeRenderInfo *pInfo, vec2 Pos, vec2 PlayerPos)
{
	// render arm
	Graphics()->TextureSet(-1);
	Graphics()->QuadsBegin();
	Graphics()->SetColor(0, 0, 0, 1);

	vec2 ArmPos = PlayerPos + PlayerInfo->m_ArmPos;

	vec2 p = Pos;

	float a = GetAngle(normalize(ArmPos - p));

	float a1 = a - pi / 2.0f;
	float a2 = a - pi / 2.0f;
	float a3 = a + pi / 2.0f;
	float a4 = a + pi / 2.0f;

	// outline
	{
		float s1 = 2.0f;

		vec2 p1 = ArmPos + vec2(cos(a1), sin(a1)) * s1;
		vec2 p2 = p + vec2(cos(a2), sin(a2)) * s1;
		vec2 p3 = ArmPos + vec2(cos(a3), sin(a3)) * s1;
		vec2 p4 = p + vec2(cos(a4), sin(a4)) * s1;

		IGraphics::CFreeformItem FreeFormItem(p1.x, p1.y, p2.x, p2.y, p3.x, p3.y, p4.x, p4.y);

		Graphics()->QuadsDrawFreeform(&FreeFormItem, 1);
	}

	// fill
	{
		if(pInfo->m_Body == 6)
			Graphics()->SetColor(pInfo->m_ColorBody.r / 2.5f,
								 pInfo->m_ColorBody.g / 2.5f,
								 pInfo->m_ColorBody.b / 2.5f,
								 pInfo->m_ColorBody.a);
		else
			Graphics()->SetColor(pInfo->m_ColorBody.r / 1.5f,
								 pInfo->m_ColorBody.g / 1.5f,
								 pInfo->m_ColorBody.b / 1.5f,
								 pInfo->m_ColorBody.a);

		float s1 = 1.0f;

		vec2 p1 = ArmPos + vec2(cos(a1), sin(a1)) * s1;
		vec2 p2 = p + vec2(cos(a2), sin(a2)) * s1;
		vec2 p3 = ArmPos + vec2(cos(a3), sin(a3)) * s1;
		vec2 p4 = p + vec2(cos(a4), sin(a4)) * s1;

		IGraphics::CFreeformItem FreeFormItem(p1.x, p1.y, p2.x, p2.y, p3.x, p3.y, p4.x, p4.y);

		Graphics()->QuadsDrawFreeform(&FreeFormItem, 1);
	}
	Graphics()->QuadsEnd();
}

void CRenderTools::RenderMelee(CPlayerInfo *PlayerInfo, CTeeRenderInfo *pInfo, vec2 Dir, vec2 Pos)
{
	if(PlayerInfo->WeaponRenderType() == WRT_SPIN)
	{
		float WeaponAngle = PlayerInfo->MeleeAngle();
		int WeaponDir = PlayerInfo->MeleeFlip() ? -1 : 1;
		bool FlipY = false;

		if(WeaponDir > 0)
			FlipY = PlayerInfo->MeleeEffectFlip();
		else
			FlipY = !PlayerInfo->MeleeEffectFlip();

		vec2 WeaponPos = Pos + PlayerInfo->m_Weapon2Recoil;
		vec2 Offset = vec2(0, 0) + PlayerInfo->MeleeOffset();

		vec2 p = vec2(WeaponPos.x + Offset.x, WeaponPos.y + Offset.y);

		RenderArm(PlayerInfo, pInfo, WeaponPos + Offset, Pos);

		float WAngle = WeaponAngle; //*WeaponDir;
		int Flags = 0;				//(FlipY ? SPRITE_FLAG_FLIP_Y : 0) + (WeaponDir < 0 ? SPRITE_FLAG_FLIP_X : 0);
		Flags = (FlipY ? SPRITE_FLAG_FLIP_Y : 0) ^ (WeaponDir < 0 ? SPRITE_FLAG_FLIP_Y : 0);

		float Alpha2 = 1.0f;

		SetShadersForWeapon(PlayerInfo);

		// "shadow"
		float Speed = PlayerInfo->MeleeSpeed();

		if(abs(Speed) > 0.3f)
		{
			float WAngle2 = WAngle - Speed * 0.8f;
			RenderWeapon(PlayerInfo->m_Weapon,
						 p,
						 vec2(cos(WAngle2), sin(WAngle2)) * WeaponDir,
						 WEAPON_GAME_SIZE,
						 true,
						 Flags,
						 0.25f);

			WAngle2 = WAngle - Speed * 0.4f;
			RenderWeapon(PlayerInfo->m_Weapon,
						 p,
						 vec2(cos(WAngle2), sin(WAngle2)) * WeaponDir,
						 WEAPON_GAME_SIZE,
						 true,
						 Flags,
						 0.5f);
		}

		RenderWeapon(
			PlayerInfo->m_Weapon, p, vec2(cos(WAngle), sin(WAngle)) * WeaponDir, WEAPON_GAME_SIZE, true, Flags, Alpha2);

		/*
		Graphics()->TextureSet(g_pData->m_aImages[IMAGE_SCYTHE].m_Id);
		int Sprite = SPRITE_SCYTHE1+PlayerInfo->MeleeFrame();

		Graphics()->QuadsBegin();
		Graphics()->SetColor(0.1f, 1.0f, 0.1f, 1);

		Graphics()->QuadsSetRotation(WeaponAngle);

		{
			SelectSprite(Sprite, (FlipY ? SPRITE_FLAG_FLIP_Y : 0) + (WeaponDir < 0 ? SPRITE_FLAG_FLIP_X : 0));
			IGraphics::CQuadItem QuadItem(WeaponPos.x + Offset.x, WeaponPos.y + Offset.y,
		Size.x*PlayerInfo->MeleeSize(), Size.y*PlayerInfo->MeleeSize()); Graphics()->QuadsDraw(&QuadItem, 1);
		}

		Graphics()->QuadsEnd();
		*/

		// render hand
		float HandBaseSize = 16.0f;

		SetShadersForPlayer(PlayerInfo);

		Graphics()->TextureSet(pInfo->m_HandTexture);
		Graphics()->QuadsBegin();
		Graphics()->SetColor(pInfo->m_ColorSkin.r, pInfo->m_ColorSkin.g, pInfo->m_ColorSkin.b, pInfo->m_ColorSkin.a);

		Graphics()->QuadsSetRotation(WeaponAngle - pi / 2);
		{
			SelectSprite(SPRITE_HAND1_1);
			IGraphics::CQuadItem QuadItem(
				WeaponPos.x + Offset.x, WeaponPos.y + Offset.y, 2 * HandBaseSize, 2 * HandBaseSize);
			Graphics()->QuadsDraw(&QuadItem, 1);
		}

		Graphics()->QuadsEnd();
	}

	else if(PlayerInfo->WeaponRenderType() == WRT_MELEE || PlayerInfo->WeaponRenderType() == WRT_MELEESMALL)
	{
		// Dedicated ninja stance & iaido dash-slash for the Teeworlds Ninja Katana (SW_TEE_NINJA)
		CWeaponDefinition TeeDef;
		if(CWeaponCatalog::TryGetDefinition(PlayerInfo->m_Weapon.m_DefinitionId, &TeeDef) &&
		   TeeDef.m_Kind == EWeaponDefinitionKind::Static && TeeDef.m_StaticType == SW_TEE_NINJA)
		{
			const vec2 AimDir = length(Dir) > 0.001f ? normalize(Dir) : vec2(1.0f, 0.0f);
			const int Facing = AimDir.x < 0.0f ? -1 : 1;
			const float AimAngle = atan2f(AimDir.y, AimDir.x);
			const float SlashAmt = clamp(PlayerInfo->m_MeleeAnimState, 0.0f, 1.0f);
			const bool Slashing = SlashAmt > 0.02f;

			vec2 GripPos;
			float BladeAngle;
			int FlipFlags = Facing < 0 ? SPRITE_FLAG_FLIP_Y : 0;

			if(Slashing)
			{
				// Fast iaido lunge forward along AimDir with a crisp diagonal slash sweep
				const float SweepSign = PlayerInfo->m_MeleeState == MELEE_UP ? 1.0f : -1.0f;
				const float Sweep = SweepSign * (-0.55f + (1.0f - SlashAmt) * 1.15f);
				BladeAngle = AimAngle + Sweep;
				const vec2 SlashDir(cosf(BladeAngle), sinf(BladeAngle));
				GripPos = Pos + vec2(0.0f, -10.0f) + AimDir * (14.0f + SlashAmt * 18.0f) + SlashDir * 10.0f;
				if(SweepSign < 0.0f)
					FlipFlags ^= SPRITE_FLAG_FLIP_Y;

				// 1. Authentic Teeworlds Ninja dash burst streaming behind the player
				Graphics()->TextureSet(g_pData->m_aImages[IMAGE_TEE_GAME].m_Id);
				Graphics()->QuadsBegin();
				Graphics()->QuadsSetRotation(AimAngle);
				Graphics()->SetColor(1.0f, 1.0f, 1.0f, SlashAmt * 0.90f);
				SelectSprite(SPRITE_TEE_NINJA_SLASH);
				const vec2 BurstPos = Pos + vec2(0.0f, -10.0f) - AimDir * 22.0f;
				IGraphics::CQuadItem Burst(BurstPos.x, BurstPos.y, 112.0f, 64.0f);
				Graphics()->QuadsDraw(&Burst, 1);
				Graphics()->QuadsEnd();
			}
			else
			{
				// Sleek shinobi low-crouch / trailing katana stance tucked back along the hip
				BladeAngle = Facing > 0 ? (pi - 0.34f) : 0.34f;
				GripPos = Pos + vec2(-Facing * 10.0f, -4.0f) + PlayerInfo->m_Weapon2Recoil * 0.4f;
				FlipFlags = Facing > 0 ? SPRITE_FLAG_FLIP_Y : 0;
			}

			RenderArm(PlayerInfo, pInfo, GripPos, Pos);
			SetShadersForWeapon(PlayerInfo);

			const vec2 BladeDir(cosf(BladeAngle), sinf(BladeAngle));
			const vec2 BladeCenter = GripPos + BladeDir * 22.0f;

			// 2. Motion-blur ghost blades during slash
			if(Slashing)
			{
				const float SweepSign = PlayerInfo->m_MeleeState == MELEE_UP ? 1.0f : -1.0f;
				for(int g = 2; g >= 1; g--)
				{
					const float GhostAng = BladeAngle - SweepSign * (0.26f * g);
					const vec2 GhostDir(cosf(GhostAng), sinf(GhostAng));
					const vec2 GhostCenter = GripPos + GhostDir * 22.0f;
					RenderWeapon(PlayerInfo->m_Weapon, GhostCenter, GhostDir, WEAPON_GAME_SIZE, true, FlipFlags, 1.0f,
								 false, true, false, SlashAmt * (g == 1 ? 0.45f : 0.22f));
				}
			}

			// 3. Main Katana
			RenderWeapon(PlayerInfo->m_Weapon, BladeCenter, BladeDir, WEAPON_GAME_SIZE, true, FlipFlags, 1.0f, false, true);

			// 4. Hand gripping the hilt
			SetShadersForPlayer(PlayerInfo);
			Graphics()->TextureSet(pInfo->m_HandTexture);
			Graphics()->QuadsBegin();
			Graphics()->SetColor(pInfo->m_ColorSkin.r, pInfo->m_ColorSkin.g, pInfo->m_ColorSkin.b, pInfo->m_ColorSkin.a);
			Graphics()->QuadsSetRotation(BladeAngle + pi * 0.5f);
			SelectSprite(SPRITE_HAND1_1);
			IGraphics::CQuadItem HandQuad(GripPos.x, GripPos.y, 15.0f, 15.0f);
			Graphics()->QuadsDraw(&HandQuad, 1);
			Graphics()->QuadsEnd();
			return;
		}

		float WeaponAngle = pi / 2.0f - abs(GetAngle(Dir) - pi / 2.0f);

		vec2 WeaponPos = Pos + PlayerInfo->m_WeaponRecoil + PlayerInfo->m_Weapon2Recoil;
		WeaponPos.y -= 10;

		int WeaponDir = Dir.x < 0 ? -1 : 1;
		bool FlipY = false;

		float BladeLen = -28;
		float Radius = 20.0f;

		WeaponAngle -= PlayerInfo->m_Weapon2Recoil.y * 0.05f;

		if(PlayerInfo->m_MeleeState == MELEE_UP)
		{
			if(PlayerInfo->m_MeleeAnimState > 0.0f)
			{
				WeaponAngle += 140 * RAD - min(140 * 2 * RAD, PlayerInfo->m_MeleeAnimState * 3.0f);
				FlipY = true;
			}
			else
			{
				WeaponAngle -= 140 * RAD;
				FlipY = false;
			}
		}
		else
		{
			if(PlayerInfo->m_MeleeAnimState > 0.0f)
			{
				WeaponAngle -= 140 * RAD - min(140 * 2 * RAD, PlayerInfo->m_MeleeAnimState * 3.0f);
				FlipY = false;
			}
			else
			{
				WeaponAngle += 140 * RAD;
				FlipY = true;
			}
		}

		vec2 Offset = vec2(0, 0);

		WeaponPos.x += sin(-WeaponAngle * WeaponDir + 90 * RAD) * Radius * WeaponDir;
		WeaponPos.y += cos(-WeaponAngle * WeaponDir + 90 * RAD) * Radius * WeaponDir;

		Offset.x = sin(-WeaponAngle * WeaponDir - 90 * RAD) * BladeLen * WeaponDir;
		Offset.y = cos(-WeaponAngle * WeaponDir - 90 * RAD) * BladeLen * WeaponDir;

		RenderArm(PlayerInfo, pInfo, WeaponPos, Pos);
		SetShadersForWeapon(PlayerInfo);

		vec2 p = vec2(WeaponPos.x + Offset.x, WeaponPos.y + Offset.y);

		// render hand
		float HandBaseSize = 15.0f;

		vec2 d = normalize(p - (Pos + PlayerInfo->m_ArmPos));

		vec2 DirX = d;
		vec2 DirY(-d.y, d.x);

		if(d.x < 0)
			DirY = -DirY;

		Offset = PlayerInfo->WeaponRenderOffset();

		vec2 HandPos = vec2(0, 0);
		HandPos += DirX * Offset.x;
		HandPos += DirY * Offset.y;

		int Flags = (FlipY ? SPRITE_FLAG_FLIP_Y : 0) ^ (WeaponDir < 0 ? SPRITE_FLAG_FLIP_Y : 0);

		float WAngle = WeaponAngle * WeaponDir;

		float Alpha2 = 1.0f;

		if(PlayerInfo->m_MeleeAnimState > 0.0f)
			Alpha2 = PlayerInfo->m_MeleeAnimState * 0.2f;

		SetShadersForWeapon(PlayerInfo);
		RenderWeapon(PlayerInfo->m_Weapon,
					 p + HandPos,
					 vec2(cos(WAngle), sin(WAngle)) * WeaponDir,
					 WEAPON_GAME_SIZE,
					 true,
					 Flags,
					 Alpha2);

		SetShadersForPlayer(PlayerInfo);
		Graphics()->TextureSet(pInfo->m_HandTexture);
		Graphics()->QuadsBegin();
		Graphics()->SetColor(pInfo->m_ColorSkin.r, pInfo->m_ColorSkin.g, pInfo->m_ColorSkin.b, pInfo->m_ColorSkin.a);

		float Angle = (WeaponAngle)*WeaponDir + pi / 2;

		Graphics()->QuadsSetRotation(Angle);

		int Frame = (FlipY ? 3 : 0);

		WeaponPos.x += -sin(-WeaponAngle * WeaponDir + 90 * RAD) * 2 * WeaponDir;
		WeaponPos.y += -cos(-WeaponAngle * WeaponDir + 90 * RAD) * 2 * WeaponDir;

		if(FlipY)
		{
			WeaponPos.x += -sin(-WeaponAngle * WeaponDir + 0 * RAD) * 2;
			WeaponPos.y += -cos(-WeaponAngle * WeaponDir + 0 * RAD) * 2;
		}

		{
			SelectSprite(SPRITE_HAND1_1 + Frame, (WeaponDir < 0 && FlipY) ? SPRITE_FLAG_FLIP_X : 0);
			IGraphics::CQuadItem QuadItem(WeaponPos.x, WeaponPos.y, 2 * HandBaseSize, 2 * HandBaseSize);
			Graphics()->QuadsDraw(&QuadItem, 1);
		}

		Graphics()->QuadsSetRotation(0);
		Graphics()->QuadsEnd();
	}
}

void CRenderTools::SetShadersForPlayer(const CPlayerInfo *pCustomPlayerInfo)
{
	float Visibility = max(pCustomPlayerInfo->m_EffectIntensity[EFFECT_SPAWNING],
						   pCustomPlayerInfo->m_EffectIntensity[EFFECT_INVISIBILITY]);
	float Electro = pCustomPlayerInfo->m_EffectIntensity[EFFECT_ELECTRODAMAGE];
	float Damage = pCustomPlayerInfo->m_EffectIntensity[EFFECT_DAMAGE];
	float Deathray = pCustomPlayerInfo->m_EffectIntensity[EFFECT_DEATHRAY];

	Graphics()->PlayerShaderBegin(0.0f, 0.0f, 0.0f, 1.0f - Visibility, Electro, Damage, Deathray);
}

void CRenderTools::SetShadersForWeapon(CPlayerInfo *pCustomPlayerInfo)
{
	CResolvedWeaponProfile Profile;
	if(!CWeaponCatalog::TryResolve(pCustomPlayerInfo->m_Weapon, &Profile))
		return;
	float ChargeLevel = 0;
	if(Profile.m_Combat.m_FiringType == WFT_THROW)
		ChargeLevel = pCustomPlayerInfo->WeaponChargeProgress();
	else if(Profile.m_Combat.m_FiringType == WFT_CHARGE)
		ChargeLevel = pCustomPlayerInfo->ChargeIntensity();

	// Positive charge drives the weapon flash. Fall back to the level glow only
	// while the weapon is idle; otherwise modular charge weapons never flash.
	if(Profile.m_Definition.m_MaxLevel > 0 && ChargeLevel <= 0.0f)
		ChargeLevel = -pCustomPlayerInfo->m_Weapon.m_Level / float(Profile.m_Definition.m_MaxLevel);

	float Visibility = max(pCustomPlayerInfo->m_EffectIntensity[EFFECT_SPAWNING],
						   pCustomPlayerInfo->m_EffectIntensity[EFFECT_INVISIBILITY]);
	float Electro = pCustomPlayerInfo->m_EffectIntensity[EFFECT_ELECTRODAMAGE];
	float Damage = pCustomPlayerInfo->m_EffectIntensity[EFFECT_DAMAGE];
	float Deathray = pCustomPlayerInfo->m_EffectIntensity[EFFECT_DEATHRAY];

	// dont flash shuriken
	if(WeaponHasBehavior(Profile.m_Definition, WEAPON_BEHAVIOR_SHURIKEN))
		ChargeLevel = 0;

	SetShadersForWeapon(pCustomPlayerInfo->m_Weapon, ChargeLevel, 1.0f - Visibility, Electro, Damage, Deathray);
}

void CRenderTools::SetShadersForWeapon(
	const CWeaponSpec &Weapon, float Charge, float Visibility, float Electro, float Damage, float Deathray)
{
	CResolvedWeaponProfile Profile;
	if(!CWeaponCatalog::TryResolve(Weapon, &Profile))
		return;
	if(WeaponHasBehavior(Profile.m_Definition, WEAPON_BEHAVIOR_CLUSTER) &&
	   Weapon.m_Level == WEAPON_CLUSTER_FRAGMENT_LEVEL)
	{
		CWeaponSpec Base = Weapon;
		Base.m_Level = 0;
		CWeaponCatalog::TryResolve(Base, &Profile);
	}
	if(Profile.m_Definition.m_MaxLevel > 0 && Charge <= 0.0f)
		Charge = -Weapon.m_Level / float(Profile.m_Definition.m_MaxLevel);
	const float WeaponTint = static_cast<float>(Profile.m_Definition.m_VisionKind);
	Graphics()->PlayerShaderBegin(
		Profile.m_Visual.m_ColorSwap.x,
		Profile.m_Visual.m_ColorSwap.y,
		Charge,
		Visibility,
		Electro,
		Damage,
		Deathray,
		WeaponTint);
}

void CRenderTools::RenderForegroundHand(CPlayerInfo *PlayerInfo)
{
	if(!PlayerInfo->m_InUse || !PlayerInfo->m_Hang)
		return;

	bool FlipY = false;
	vec2 p = PlayerInfo->m_FGHandPos + PlayerInfo->HandOffset(HAND_FREE);

	// render hand
	float HandBaseSize = 16.0f;

	// vec2 d = normalize(p - (Pos+vec2(0, -8)));
	vec2 d = normalize(p - (PlayerInfo->m_FGHandPos + PlayerInfo->m_ArmPos));

	if(d.x < 0)
		FlipY = true;

	SetShadersForPlayer(PlayerInfo);

	// hand
	Graphics()->TextureSet(PlayerInfo->m_RenderInfo.m_HandTexture);
	Graphics()->QuadsBegin();
	Graphics()->SetColor(PlayerInfo->m_RenderInfo.m_ColorSkin.r,
						 PlayerInfo->m_RenderInfo.m_ColorSkin.g,
						 PlayerInfo->m_RenderInfo.m_ColorSkin.b,
						 PlayerInfo->m_RenderInfo.m_ColorSkin.a);

	Graphics()->QuadsSetRotation(GetAngle(d));
	{
		SelectSprite(SPRITE_HAND1_1, (FlipY ? SPRITE_FLAG_FLIP_Y : 0));
		IGraphics::CQuadItem QuadItem(p.x, p.y, 2 * HandBaseSize, 2 * HandBaseSize);
		Graphics()->QuadsDraw(&QuadItem, 1);
	}

	Graphics()->QuadsEnd();
	Graphics()->ShaderEnd();
}

void CRenderTools::RenderFreeHand(
	CPlayerInfo *PlayerInfo, CTeeRenderInfo *pInfo, int Hand, vec2 Dir, vec2 Pos, bool Behind)
{
	bool FlipY = false;
	vec2 p = Pos + PlayerInfo->HandOffset(Hand);

	// hax
	PlayerInfo->m_FGHandPos = Pos;

	// render hand
	float HandBaseSize = 15.0f;

	// vec2 d = normalize(p - (Pos+vec2(0, -8)));
	vec2 d = normalize(p - (Pos + PlayerInfo->m_ArmPos));

	if(d.x < 0)
		FlipY = true;

	// Graphics()->ShaderEnd();

	// render arm / RenderArm
	Graphics()->TextureSet(g_pData->m_aImages[IMAGE_PIXEL].m_Id);
	Graphics()->QuadsBegin();
	Graphics()->SetColor(0, 0, 0, 1);

	vec2 ArmPos = Pos + PlayerInfo->m_ArmPos;

	float a = GetAngle(normalize(ArmPos - p));

	float a1 = a - pi / 2.0f;
	float a2 = a - pi / 2.0f;
	float a3 = a + pi / 2.0f;
	float a4 = a + pi / 2.0f;

	// outline
	{
		float s1 = 4.0f;

		vec2 p1 = ArmPos + vec2(cos(a1), sin(a1)) * s1;
		vec2 p2 = p + vec2(cos(a2), sin(a2)) * s1;
		vec2 p3 = ArmPos + vec2(cos(a3), sin(a3)) * s1;
		vec2 p4 = p + vec2(cos(a4), sin(a4)) * s1;

		IGraphics::CFreeformItem FreeFormItem(p1.x, p1.y, p2.x, p2.y, p3.x, p3.y, p4.x, p4.y);

		Graphics()->QuadsDrawFreeform(&FreeFormItem, 1);
	}

	// fill
	{
		if(pInfo->m_Body == 6)
			Graphics()->SetColor(pInfo->m_ColorBody.r / 2.5f,
								 pInfo->m_ColorBody.g / 2.5f,
								 pInfo->m_ColorBody.b / 2.5f,
								 pInfo->m_ColorBody.a);
		else
			Graphics()->SetColor(pInfo->m_ColorBody.r / 1.5f,
								 pInfo->m_ColorBody.g / 1.5f,
								 pInfo->m_ColorBody.b / 1.5f,
								 pInfo->m_ColorBody.a);

		float s1 = 2.0f;

		vec2 p1 = ArmPos + vec2(cos(a1), sin(a1)) * s1;
		vec2 p2 = p + vec2(cos(a2), sin(a2)) * s1;
		vec2 p3 = ArmPos + vec2(cos(a3), sin(a3)) * s1;
		vec2 p4 = p + vec2(cos(a4), sin(a4)) * s1;

		IGraphics::CFreeformItem FreeFormItem(p1.x, p1.y, p2.x, p2.y, p3.x, p3.y, p4.x, p4.y);

		Graphics()->QuadsDrawFreeform(&FreeFormItem, 1);
	}
	Graphics()->QuadsEnd();

	// turbo effect to hand
	if(PlayerInfo->m_Turbo && Hand == HAND_FREE)
	{
		Graphics()->TextureSet(g_pData->m_aImages[IMAGE_JETPACK].m_Id);
		Graphics()->QuadsBegin();
		Graphics()->SetColor(1, 1, 1, 1);

		Graphics()->QuadsSetRotation(GetAngle(d));
		{
			float s = 3 * HandBaseSize / 2 + rand() % 8;
			SelectSprite(SPRITE_JETPACK1 + rand() % 2, (FlipY ? SPRITE_FLAG_FLIP_Y : 0));
			IGraphics::CQuadItem QuadItem(p.x + d.x * s, p.y + d.y * s, s * 2, s * 2);
			Graphics()->QuadsDraw(&QuadItem, 1);
		}

		Graphics()->QuadsEnd();
	}

	if(Hand == HAND_WEAPON &&
	   (PlayerInfo->WeaponRenderType() == WRT_SPIN || PlayerInfo->WeaponRenderType() == WRT_MELEESMALL ||
		PlayerInfo->WeaponRenderType() == WRT_MELEE || PlayerInfo->WeaponRenderType() == WRT_ITEM1 ||
		PlayerInfo->WeaponRenderType() == WRT_WEAPON2))
	{
		vec2 DirX = d;
		vec2 DirY(-d.y, d.x);

		if(d.x < 0)
			DirY = -DirY;

		vec2 Offset = PlayerInfo->WeaponRenderOffset();

		vec2 HandPos = vec2(0, 0);
		HandPos += DirX * Offset.x;
		HandPos += DirY * Offset.y;

		int Flags = 0;

		// if ((d.x < 0 && Dir.x > 0) || (d.x > 0 && Dir.x < 0))
		//	Flags = SPRITE_FLAG_FLIP_Y;

		PlayerInfo->m_MuzzlePos = p + HandPos;
		PlayerInfo->m_MuzzleDir = d;

		vec2 wd = d;

		// spinning effect for shuriken
		CResolvedWeaponProfile WeaponProfile;
		const bool Resolved = CWeaponCatalog::TryResolve(PlayerInfo->m_Weapon, &WeaponProfile);
		if(Resolved && WeaponHasBehavior(WeaponProfile.m_Definition, WEAPON_BEHAVIOR_SHURIKEN))
			wd = GetDirection(GetAngle(d) + PlayerInfo->m_SpinningAngle *
												(d.x > 0.0f ? -1 : 1)); //  * PlayerInfo->WeaponChargeProgress()

		SetShadersForWeapon(PlayerInfo);
		if(Resolved && WeaponHasBehavior(WeaponProfile.m_Definition, WEAPON_BEHAVIOR_FLAIL))
			RenderFlail(PlayerInfo, Pos, p + HandPos, d, Dir);
		else if(Resolved && WeaponHasBehavior(WeaponProfile.m_Definition, WEAPON_BEHAVIOR_SCISSORS))
			RenderScissors(PlayerInfo, p + HandPos, d);
		else if(Resolved && WeaponHasBehavior(WeaponProfile.m_Definition, WEAPON_BEHAVIOR_PARRY))
			RenderSpikedBat(PlayerInfo, p, length(Dir) > 0.01f ? normalize(Dir) : d);
		else if(Resolved && WeaponHasBehavior(WeaponProfile.m_Definition, WEAPON_BEHAVIOR_BOOMERANG))
		{
			if(!PlayerInfo->m_SpecialWeaponHidden)
				RenderBoomerang(PlayerInfo, Pos, p, length(Dir) > 0.01f ? normalize(Dir) : d);
		}
		else if(!PlayerInfo->m_SpecialWeaponHidden)
			RenderWeapon(PlayerInfo->m_Weapon, p + HandPos, wd, WEAPON_GAME_SIZE, true, Flags);
		SetShadersForPlayer(PlayerInfo);
	}

	// hand
	Graphics()->TextureSet(pInfo->m_HandTexture);
	Graphics()->QuadsBegin();
	Graphics()->SetColor(pInfo->m_ColorSkin.r, pInfo->m_ColorSkin.g, pInfo->m_ColorSkin.b, pInfo->m_ColorSkin.a);

	int Frame = SPRITE_HAND1_1 + PlayerInfo->HandFrame(Hand);

	if(Frame == SPRITE_HAND1_1 && Behind)
		Frame++;

	Graphics()->QuadsSetRotation(GetAngle(d));
	{
		SelectSprite(Frame, (FlipY ? SPRITE_FLAG_FLIP_Y : 0));
		IGraphics::CQuadItem QuadItem(p.x, p.y, 2 * HandBaseSize, 2 * HandBaseSize);
		Graphics()->QuadsDraw(&QuadItem, 1);
	}

	Graphics()->QuadsEnd();
}

// Server ticks since the held special weapon was last drawn, capped so a stall doesn't fast-forward it.
static float HeldAnimDt(CPlayerInfo *PlayerInfo)
{
	const int64 Now = time_get();
	const float Dt = PlayerInfo->m_HeldAnimTime ? (Now - PlayerInfo->m_HeldAnimTime) * 50.0f / time_freq() : 0.0f;
	PlayerInfo->m_HeldAnimTime = Now;
	return clamp(Dt, 0.0f, 5.0f);
}

void CRenderTools::RenderScissors(CPlayerInfo *PlayerInfo, vec2 Grip, vec2 HandDir)
{
	// Half sprite geometry (design/scissors/build_scissors.py), in atlas px: pivot 56 px from the left
	// edge, finger ring at 21 px, so the sprite centre sits 8 px ahead of the pivot.
	const float Scale = WEAPON_GAME_SIZE * 1.25f / 32.0f;
	CScissorsAnim &Anim = PlayerInfo->m_Scissors;
	Anim.Step(PlayerInfo->m_HeldCharge, HeldAnimDt(PlayerInfo));
	const float Aim = GetAngle(HandDir);
	const vec2 Pivot = Grip + HandDir * ((56 - 21) * Scale + Anim.Thrust() * 10.0f);

	Graphics()->TextureSet(g_pData->m_aImages[IMAGE_WEAPONS].m_Id);
	Graphics()->QuadsBegin();
	Graphics()->SetColor(1, 1, 1, 1);
	// The upper blade swings up and its ring down, the mirrored half the other way.
	for(int i = 0; i < 2; i++)
	{
		const float Angle = Aim + (i ? -Anim.m_Open : Anim.m_Open);
		const vec2 Centre = Pivot + GetDirection(Angle) * ((64 - 56) * Scale);
		Graphics()->QuadsSetRotation(Angle);
		SelectSprite(SPRITE_SCISSORS_HALF, i ? 0 : SPRITE_FLAG_FLIP_Y);
		IGraphics::CQuadItem Half(Centre.x, Centre.y, 128 * Scale, 64 * Scale);
		Graphics()->QuadsDraw(&Half, 1);
	}
	Graphics()->QuadsSetRotation(Aim);
	SelectSprite(SPRITE_SCISSORS_PIVOT);
	IGraphics::CQuadItem Screw(Pivot.x, Pivot.y, 32 * Scale, 32 * Scale);
	Graphics()->QuadsDraw(&Screw, 1);
	Graphics()->QuadsEnd();
}

void CRenderTools::RenderSpikedBat(CPlayerInfo *PlayerInfo, vec2 Grip, vec2 HandDir)
{
	// weapon_spiked_bat is 5x1 cells (160x32 px) at 0.47 u/px; grip at (22, 15) -> center is +58 px ahead
	const float Scale = 0.47f;
	const bool FlipY = HandDir.x < 0.0f;
	const float Aim = GetAngle(HandDir);
	const float Age = PlayerInfo->m_SpecialAttackAge;
	const float SwingOff = SpikedBatSwingOffsetRad(Age);
	const float Angle = Aim + (FlipY ? -SwingOff : SwingOff);
	const vec2 Dir = GetDirection(Angle);
	const vec2 Center = Grip + Dir * (58.0f * Scale);

	Graphics()->TextureSet(g_pData->m_aImages[IMAGE_WEAPONS2].m_Id);
	Graphics()->QuadsBegin();
	Graphics()->SetColor(1.0f, 1.0f, 1.0f, 1.0f);
	Graphics()->QuadsSetRotation(Angle);
	SelectSprite(SPRITE_WEAPON_SPIKED_BAT, FlipY ? SPRITE_FLAG_FLIP_Y : 0);
	IGraphics::CQuadItem Quad(Center.x, Center.y, 160.0f * Scale, 32.0f * Scale);
	Graphics()->QuadsDraw(&Quad, 1);
	Graphics()->QuadsEnd();

	// Thin white parry-window arc at radius 50 outside grip during ticks 3..5
	if(Age >= 3.0f && Age <= 5.5f)
	{
		const float Alpha = clamp(1.0f - (Age - 3.0f) / 3.0f, 0.25f, 0.9f);
		Graphics()->TextureSet(-1);
		Graphics()->LinesBegin();
		Graphics()->SetColor(1.0f, 1.0f, 1.0f, Alpha);
		const int Segs = 10;
		const float A0 = Aim - 0.9f;
		const float A1 = Aim + 0.9f;
		for(int i = 0; i < Segs; i++)
		{
			const float a = mix(A0, A1, i / (float)Segs);
			const float b = mix(A0, A1, (i + 1) / (float)Segs);
			IGraphics::CLineItem Line(
				Grip.x + cosf(a) * 50.0f, Grip.y + sinf(a) * 50.0f,
				Grip.x + cosf(b) * 50.0f, Grip.y + sinf(b) * 50.0f);
			Graphics()->LinesDraw(&Line, 1);
		}
		Graphics()->LinesEnd();
	}
}

void CRenderTools::RenderBoomerang(CPlayerInfo *PlayerInfo, vec2 BodyPos, vec2 Grip, vec2 HandDir)
{
	// weapon_boomerang is 3x3 cells (96x96 px) at 0.47 u/px; grip at (6, 68) -> center offset (+42, -20)
	const float Scale = 0.47f;
	const bool FlipY = HandDir.x < 0.0f;
	const float Aim = GetAngle(HandDir);
	const float ChargeFrac = clamp(PlayerInfo->m_HeldCharge, 0, 100) / 100.0f;
	const float PullRad = ChargeFrac * (-120.0f * pi / 180.0f);
	const float Angle = Aim + (FlipY ? -PullRad : PullRad);
	const vec2 Dir = GetDirection(Angle);
	const vec2 Perp(-Dir.y, Dir.x);
	const vec2 Center = Grip + Dir * (42.0f * Scale) + Perp * ((FlipY ? 20.0f : -20.0f) * Scale);

	Graphics()->TextureSet(g_pData->m_aImages[IMAGE_WEAPONS2].m_Id);
	Graphics()->QuadsBegin();
	Graphics()->SetColor(1.0f, 1.0f, 1.0f, 1.0f);
	Graphics()->QuadsSetRotation(Angle);
	SelectSprite(SPRITE_WEAPON_BOOMERANG, FlipY ? SPRITE_FLAG_FLIP_Y : 0);
	IGraphics::CQuadItem Quad(Center.x, Center.y, 96.0f * Scale, 96.0f * Scale);
	Graphics()->QuadsDraw(&Quad, 1);
	Graphics()->QuadsEnd();

	// Orange charge arc around body while charging
	if(ChargeFrac > 0.02f)
	{
		Graphics()->TextureSet(-1);
		Graphics()->LinesBegin();
		Graphics()->SetColor(1.0f, 0.65f, 0.2f, 0.85f);
		const int Segs = max(3, (int)(24 * ChargeFrac));
		const float MaxA = ChargeFrac * pi * 2.0f;
		for(int i = 0; i < Segs; i++)
		{
			const float a = -pi * 0.5f + MaxA * (i / (float)Segs);
			const float b = -pi * 0.5f + MaxA * ((i + 1) / (float)Segs);
			IGraphics::CLineItem Line(
				BodyPos.x + cosf(a) * 32.0f, BodyPos.y + sinf(a) * 32.0f,
				BodyPos.x + cosf(b) * 32.0f, BodyPos.y + sinf(b) * 32.0f);
			Graphics()->LinesDraw(&Line, 1);
		}
		Graphics()->LinesEnd();
	}
}

void CRenderTools::RenderFlail(CPlayerInfo *PlayerInfo, vec2 Origin, vec2 Grip, vec2 HandDir, vec2 Aim)
{
	// Handle sprite geometry (design/flail/build_flail.py): the grip wrap sits 7 px behind the sprite
	// centre and the chain eyelet 19 px ahead of it; the ball's own eyelet is 13 px off its centre and
	// its spikes reach about 14 px.
	const float BallSize = WEAPON_GAME_SIZE * 2.6f, LinkSize = WEAPON_GAME_SIZE * 1.15f, BallRadius = 14.0f;
	const vec2 Centre = Grip + HandDir * 7.0f;
	const vec2 Eyelet = Centre + HandDir * 19.0f;
	CFlailSim &Sim = PlayerInfo->m_Flail;

	float Dt = HeldAnimDt(PlayerInfo);
	const vec2 AimDir = length(Aim) > 0.0f ? normalize(Aim) : HandDir;
	do
	{
		const float Step = min(Dt, 1.0f);
		Sim.Step(Origin, Eyelet, AimDir, PlayerInfo->m_HeldCharge, Step, PlayerInfo->m_FlailFloor - BallRadius);
		Dt -= Step;
	} while(Dt > 0.0f);

	const vec2 Ball = Sim.m_Ball;
	const vec2 BallDir = distance(Ball, Eyelet) > 0.01f ? normalize(Ball - Eyelet) : vec2(0, 1);
	const vec2 ChainEnd = Ball - BallDir * 13.0f;
	const float Span = distance(Eyelet, ChainEnd);
	const float Slack = max(Sim.m_Length - 13.0f, Span);
	const vec2 Control = (Eyelet + ChainEnd) * 0.5f + vec2(0.0f, sqrtf(Slack * Slack - Span * Span) * 0.5f);

	Graphics()->TextureSet(g_pData->m_aImages[IMAGE_WEAPONS].m_Id);
	Graphics()->QuadsBegin();
	Graphics()->SetColor(1, 1, 1, 1);

	const int Links = max(2, round_to_int((Span + (Slack - Span) * 0.6f) / 8.0f));
	for(int i = 0; i < Links; i++)
	{
		const float t = (i + 0.5f) / Links;
		const vec2 Pos = mix(mix(Eyelet, Control, t), mix(Control, ChainEnd, t), t);
		const vec2 Tangent = mix(Control - Eyelet, ChainEnd - Control, t);
		Graphics()->QuadsSetRotation(length(Tangent) > 0.0f ? GetAngle(normalize(Tangent)) : GetAngle(BallDir));
		SelectSprite(i % 2 ? SPRITE_FLAIL_LINK_SIDE : SPRITE_FLAIL_LINK);
		IGraphics::CQuadItem Link(Pos.x, Pos.y, LinkSize, LinkSize);
		Graphics()->QuadsDraw(&Link, 1);
	}

	Graphics()->QuadsSetRotation(GetAngle(BallDir));
	SelectSprite(SPRITE_FLAIL_BALL);
	IGraphics::CQuadItem BallQuad(Ball.x, Ball.y, BallSize, BallSize);
	Graphics()->QuadsDraw(&BallQuad, 1);

	Graphics()->QuadsSetRotation(GetAngle(HandDir));
	SelectSprite(SPRITE_FLAIL_HANDLE, HandDir.x < 0 ? SPRITE_FLAG_FLIP_Y : 0);
	IGraphics::CQuadItem Handle(Centre.x, Centre.y, WEAPON_GAME_SIZE * 3, WEAPON_GAME_SIZE);
	Graphics()->QuadsDraw(&Handle, 1);
	Graphics()->QuadsEnd();
}

void CRenderTools::RenderWeapon(const CWeaponSpec &Weapon,
								vec2 Pos,
								vec2 Dir,
								float Size,
								bool BeginQuads,
								int Flags,
								float Alpha2,
								bool KillMessage,
								bool NoFlags,
								bool Turret,
								float OverallAlpha)
{
	// Pos.x -= Size / 4;
	CResolvedWeaponProfile Profile;
	if(!CWeaponCatalog::TryResolve(Weapon, &Profile))
		return;

	const CWeaponDefinition &Definition = Profile.m_Definition;
	if(KillMessage && WeaponHasBehavior(Definition, WEAPON_BEHAVIOR_TOOL))
		return;

	ivec2 WSize = Profile.m_Visual.m_VisualSize;
	const int CustomTexture = g_WeaponResources.HeldTexture(Weapon);
	if(CustomTexture >= 0)
	{
		if(BeginQuads)
		{
			Graphics()->TextureSet(CustomTexture);
			Graphics()->QuadsBegin();
			Graphics()->QuadsSetRotation(GetAngle(Dir));
			Graphics()->SetColor(1, 1, 1, OverallAlpha);
		}
		const int EffectiveFlags = NoFlags ? Flags : ((Dir.x < 0 ? SPRITE_FLAG_FLIP_Y : 0) ^ Flags);
		if(EffectiveFlags & SPRITE_FLAG_FLIP_Y)
			Graphics()->QuadsSetSubset(0, 1, 1, 0);
		else
			Graphics()->QuadsSetSubset(0, 0, 1, 1);
		IGraphics::CQuadItem QuadItem(Pos.x, Pos.y, int(Size) * WSize.x, int(Size) * WSize.y);
		Graphics()->QuadsDraw(&QuadItem, 1);
		if(BeginQuads)
			Graphics()->QuadsEnd();
		return;
	}

	Size = int(Size);

	// static / non-modular weapons
	if(Definition.m_Kind == EWeaponDefinitionKind::Static)
	{
		if(Definition.m_StaticType >= SW_TEE_HAMMER && Definition.m_StaticType <= SW_TEE_NINJA)
		{
			static const int s_aTeeWeaponSprites[6] = {
				SPRITE_TEE_WEAPON_HAMMER,
				SPRITE_TEE_WEAPON_GUN,
				SPRITE_TEE_WEAPON_SHOTGUN,
				SPRITE_TEE_WEAPON_GRENADE,
				SPRITE_TEE_WEAPON_RIFLE,
				SPRITE_TEE_WEAPON_NINJA,
			};
			const int TeeSprite = s_aTeeWeaponSprites[Definition.m_StaticType - SW_TEE_HAMMER];
			if(!BeginQuads)
				Graphics()->QuadsEnd();
			Graphics()->TextureSet(g_pData->m_aImages[IMAGE_TEE_GAME].m_Id);
			Graphics()->QuadsBegin();
			Graphics()->QuadsSetRotation(GetAngle(Dir));
			Graphics()->SetColor(1, 1, 1, OverallAlpha);
			SelectSprite(TeeSprite, NoFlags ? Flags : ((Dir.x < 0 ? SPRITE_FLAG_FLIP_Y : 0) ^ Flags));
			const float TeeWeaponScale = 0.62f;
			IGraphics::CQuadItem QuadItem(Pos.x, Pos.y, Size * WSize.x * TeeWeaponScale, Size * WSize.y * TeeWeaponScale);
			Graphics()->QuadsDraw(&QuadItem, 1);
			Graphics()->QuadsEnd();
			if(!BeginQuads)
			{
				Graphics()->TextureSet(g_pData->m_aImages[IMAGE_WEAPONS].m_Id);
				Graphics()->QuadsBegin();
			}
			return;
		}

		if(Definition.m_StaticType >= SW_BOOMERANG && Definition.m_StaticType <= SW_SAW_LAUNCHER)
		{
			int StaticSpriteType = Definition.m_StaticType;
			if(Profile.m_Visual.m_StaticSprite >= 0)
				StaticSpriteType = Profile.m_Visual.m_StaticSprite;
			if(!BeginQuads)
				Graphics()->QuadsEnd();
			Graphics()->TextureSet(g_pData->m_aImages[IMAGE_WEAPONS2].m_Id);
			Graphics()->QuadsBegin();
			Graphics()->QuadsSetRotation(GetAngle(Dir));
			Graphics()->SetColor(1, 1, 1, OverallAlpha);
			SelectSprite(SPRITE_WEAPON_STATIC1 + StaticSpriteType,
						 NoFlags ? Flags : ((Dir.x < 0 ? SPRITE_FLAG_FLIP_Y : 0) ^ Flags));
			IGraphics::CQuadItem QuadItem(Pos.x, Pos.y, Size * WSize.x, Size * WSize.y);
			Graphics()->QuadsDraw(&QuadItem, 1);
			Graphics()->QuadsEnd();
			if(!BeginQuads)
			{
				Graphics()->TextureSet(g_pData->m_aImages[IMAGE_WEAPONS].m_Id);
				Graphics()->QuadsBegin();
			}
			return;
		}

		if(BeginQuads)
		{
			Graphics()->TextureSet(g_pData->m_aImages[IMAGE_WEAPONS].m_Id);
			Graphics()->QuadsBegin();
			Graphics()->QuadsSetRotation(GetAngle(Dir));
			Graphics()->SetColor(1, 1, 1, OverallAlpha);
		}

		// A definition may explicitly reuse a legacy atlas sprite. The vision
		// grenades use this path because the atlas has no dedicated entries;
		// their Lua vision kind drives the white/dark shader tint.
		int StaticSpriteType = Definition.m_StaticType;
		if(Profile.m_Visual.m_StaticSprite >= 0)
			StaticSpriteType = Profile.m_Visual.m_StaticSprite;
		SelectSprite(SPRITE_WEAPON_STATIC1 + StaticSpriteType,
					 NoFlags ? Flags : ((Dir.x < 0 ? SPRITE_FLAG_FLIP_Y : 0) ^ Flags));
		// DrawSprite(Pos.x, Pos.y, Size);
		IGraphics::CQuadItem QuadItem(Pos.x, Pos.y, Size * WSize.x, Size * WSize.y);
		Graphics()->QuadsDraw(&QuadItem, 1);

		if(BeginQuads)
			Graphics()->QuadsEnd();

		return;
	}

	// modular weapons
	const int Part1SpriteIndex = Definition.m_Part1 - PART1_BASE1;
	const int Part2SpriteIndex = Definition.m_Part2 - PART2_BARREL1;

	ivec2 WSize2 = Profile.m_Visual.m_VisualSize2;

	if(BeginQuads)
	{
		Graphics()->TextureSet(g_pData->m_aImages[IMAGE_WEAPONS].m_Id);
		Graphics()->QuadsBegin();
		Graphics()->QuadsSetRotation(GetAngle(Dir));
		Graphics()->SetColor(1, 1, 1, OverallAlpha);
	}

	if(Profile.m_Visual.m_RenderType == WRT_SPIN || Profile.m_Visual.m_RenderType == WRT_MELEE)
	{
		if(Profile.m_Visual.m_RenderType == WRT_MELEE)
			Pos -= Dir * Size * (WSize.x) / 2;

		// back outlines
		if(Part1SpriteIndex >= 0)
		{
			Graphics()->SetColor(1, 1, 1, OverallAlpha);
			SelectSprite(SPRITE_WEAPON_PART1_BG_0 + Part1SpriteIndex, Flags);
			// DrawSprite(Pos.x, Pos.y, Size);
			IGraphics::CQuadItem QuadItem(Pos.x, Pos.y, Size * WSize.x, Size * WSize.y);
			Graphics()->QuadsDraw(&QuadItem, 1);
		}

		// back blade
		if(WeaponHasBehavior(Definition, WEAPON_BEHAVIOR_SPIN_REFLECT))
		{
			Graphics()->QuadsSetRotation(GetAngle(Dir) + pi);
			Graphics()->SetColor(1, 1, 1, Alpha2 * OverallAlpha);
			SelectSprite(SPRITE_WEAPON_PART2_0 + Part2SpriteIndex, Flags);
			IGraphics::CQuadItem QuadItem2(
				Pos.x - Dir.x * Size * 7 / 2, Pos.y - Dir.y * Size * 7 / 2, Size * WSize2.x, Size * WSize2.y);
			Graphics()->QuadsDraw(&QuadItem2, 1);
			Graphics()->QuadsSetRotation(GetAngle(Dir));
		}

		// front / blade
		if(Part2SpriteIndex >= 0)
		{
			Graphics()->SetColor(1, 1, 1, Alpha2 * OverallAlpha);
			SelectSprite(SPRITE_WEAPON_PART2_0 + Part2SpriteIndex, Flags);
			IGraphics::CQuadItem QuadItem2(
				Pos.x + Dir.x * Size * 7 / 2, Pos.y + Dir.y * Size * 7 / 2, Size * WSize2.x, Size * WSize2.y);
			Graphics()->QuadsDraw(&QuadItem2, 1);
		}

		// back
		if(Part1SpriteIndex >= 0)
		{
			Graphics()->SetColor(1, 1, 1, OverallAlpha);
			SelectSprite(SPRITE_WEAPON_PART1_0 + Part1SpriteIndex, Flags);
			// DrawSprite(Pos.x, Pos.y, Size);
			IGraphics::CQuadItem QuadItem3(Pos.x, Pos.y, Size * WSize.x, Size * WSize.y);
			Graphics()->QuadsDraw(&QuadItem3, 1);
		}
	}
	else
	{
		Pos -= Dir * Size * (WSize.x) / 4;

		// back outlines
		if(Part1SpriteIndex >= 0)
		{
			SelectSprite(SPRITE_WEAPON_PART1_BG_0 + Part1SpriteIndex,
						 NoFlags ? Flags : (Dir.x < 0 ? SPRITE_FLAG_FLIP_Y : 0));
			// DrawSprite(Pos.x, Pos.y, Size);
			IGraphics::CQuadItem QuadItem(Pos.x, Pos.y, Size * WSize.x, Size * WSize.y);
			Graphics()->QuadsDraw(&QuadItem, 1);
		}

		// front
		if(Part2SpriteIndex >= 0)
		{
			SelectSprite(SPRITE_WEAPON_PART2_0 + Part2SpriteIndex,
						 NoFlags ? Flags : (Dir.x < 0 ? SPRITE_FLAG_FLIP_Y : 0));
			IGraphics::CQuadItem QuadItem2(Pos.x + Dir.x * Size * (WSize.x - 1),
										   Pos.y + Dir.y * Size * (WSize.x - 1),
										   Size * WSize2.x,
										   Size * WSize2.y);
			Graphics()->QuadsDraw(&QuadItem2, 1);
		}

		// back
		if(Part1SpriteIndex >= 0)
		{
			SelectSprite(SPRITE_WEAPON_PART1_0 + Part1SpriteIndex,
						 NoFlags ? Flags : (Dir.x < 0 ? SPRITE_FLAG_FLIP_Y : 0));
			// DrawSprite(Pos.x, Pos.y, Size);
			IGraphics::CQuadItem QuadItem3(Pos.x, Pos.y, Size * WSize.x, Size * WSize.y);
			Graphics()->QuadsDraw(&QuadItem3, 1);
		}
	}

	if(BeginQuads)
		Graphics()->QuadsEnd();

	if(BeginQuads && KillMessage && Turret)
	{
		Graphics()->ShaderEnd();
		Graphics()->QuadsBegin();
		Graphics()->QuadsSetRotation(GetAngle(Dir));
		Graphics()->SetColor(1, 1, 1, OverallAlpha);

		SelectSprite(SPRITE_WEAPON_TURRET, Dir.x < 0 ? SPRITE_FLAG_FLIP_Y : 0);
		IGraphics::CQuadItem QuadItem3(Pos.x, Pos.y, Size * WSize.x, Size * WSize.y);
		Graphics()->QuadsDraw(&QuadItem3, 1);
		Graphics()->QuadsEnd();
	}
}

void CRenderTools::RenderPlayer(CPlayerInfo *PlayerInfo, CTeeRenderInfo *pInfo, int Emote, vec2 Dir, vec2 Pos)
{
	if(!PlayerInfo)
		return;

	vec2 Position = Pos;

	PlayerInfo->Animation()->m_ColorBody = pInfo->m_ColorBody;
	PlayerInfo->Animation()->m_ColorFeet = pInfo->m_ColorFeet;

	switch(Emote)
	{
		case EMOTE_PAIN:
			PlayerInfo->Animation()->m_Eyes = 3;
			break;
		case EMOTE_HAPPY:
			PlayerInfo->Animation()->m_Eyes = 1;
			break;
		case EMOTE_ANGRY:
			PlayerInfo->Animation()->m_Eyes = 2;
			break;
		case EMOTE_BLINK:
			PlayerInfo->Animation()->m_Eyes = 4;
			break;
		default:
			PlayerInfo->Animation()->m_Eyes = 0;
			break;
	}

	int Atlas = pInfo->m_Body;
	if(Atlas < 0)
		Atlas = 0;

	if(Atlas > NUM_BODIES - 1)
		Atlas = NUM_BODIES - 1;

	SetShadersForPlayer(PlayerInfo);

	if(PlayerInfo->WeaponRenderType() == WRT_SPIN)
	{
		if(PlayerInfo->m_Hang || PlayerInfo->m_Hooking || !PlayerInfo->MeleeFront())
			RenderMelee(PlayerInfo, pInfo, Dir, Position);
		else
			RenderFreeHand(PlayerInfo, pInfo, HAND_FREE, Dir, Position, true);
	}
	else if(PlayerInfo->WeaponRenderType() == WRT_MELEE || PlayerInfo->WeaponRenderType() == WRT_MELEESMALL)
	{
		if(PlayerInfo->m_Hang)
			RenderMelee(PlayerInfo, pInfo, Dir, Position);
		else
			RenderFreeHand(PlayerInfo, pInfo, HAND_FREE, Dir, Position, true);
	}
	else if(PlayerInfo->WeaponRenderType() == WRT_ITEM1 || PlayerInfo->WeaponRenderType() == WRT_WEAPON2)
	{
		if(PlayerInfo->m_Hang)
			RenderFreeHand(PlayerInfo, pInfo, HAND_WEAPON, Dir, Position, true);
		else
			RenderFreeHand(PlayerInfo, pInfo, HAND_FREE, Dir, Position, true);
	}
	else if(!PlayerInfo->m_Weapon.IsValid())
	{
		RenderFreeHand(PlayerInfo, pInfo, HAND_FREE, Dir, Position, true);
	}
	else
		RenderFreeHand(PlayerInfo, pInfo, HAND_FREE, Dir, Position, true);

	// main body
	SetShadersForPlayer(PlayerInfo);
	RenderSkeleton(Position + vec2(0, 16),
				   pInfo,
				   PlayerInfo->Animation(),
				   0,
				   Skelebank()->m_lSkeletons[Atlas],
				   Skelebank()->m_lAtlases[Atlas],
				   PlayerInfo);
	SetShadersForPlayer(PlayerInfo);

	if(PlayerInfo->WeaponRenderType() == WRT_SPIN)
	{
		if(!PlayerInfo->m_Hang && !PlayerInfo->m_Hooking && PlayerInfo->MeleeFront())
			RenderMelee(PlayerInfo, pInfo, Dir, Position);
		else
			RenderFreeHand(PlayerInfo, pInfo, HAND_FREE, Dir, Position, false);
	}
	else if(PlayerInfo->WeaponRenderType() == WRT_MELEE || PlayerInfo->WeaponRenderType() == WRT_MELEESMALL)
	{
		if(!PlayerInfo->m_Hang)
			RenderMelee(PlayerInfo, pInfo, Dir, Position);
		else
			RenderFreeHand(PlayerInfo, pInfo, HAND_FREE, Dir, Position);
	}
	else if(PlayerInfo->WeaponRenderType() == WRT_ITEM1 || PlayerInfo->WeaponRenderType() == WRT_WEAPON2)
	{
		if(!PlayerInfo->m_Hang)
			RenderFreeHand(PlayerInfo, pInfo, HAND_WEAPON, Dir, Position);
		else
			RenderFreeHand(PlayerInfo, pInfo, HAND_FREE, Dir, Position);
	}
	else if(!PlayerInfo->m_Weapon.IsValid())
	{
		RenderFreeHand(PlayerInfo, pInfo, HAND_FREE, Dir, Position);
	}
	else
		RenderFreeHand(PlayerInfo, pInfo, HAND_FREE, Dir, Position);
}

// render player character
void CRenderTools::RenderSkeleton(vec2 Position,
								  const CTeeRenderInfo *pInfo,
								  CSkeletonAnimation *AnimData,
								  float Rotation,
								  CAnimSkeletonInfo *pSkeleton,
								  CTextureAtlas *pAtlas,
								  CPlayerInfo *PlayerInfo)
{
	dbg_assert(pSkeleton != 0x0, "missing skeleton information");

	vec2 Scale = AnimData->m_Scale;

	if(AnimData->m_Flip)
		Scale.x *= -1;

	int Foot = 0;

	mat33 TransformationWorld = CalcTransformationMatrix(Position, Scale, Rotation);

	// float Time = pfnEval(0.0f, pUser);
	float Time = AnimData->m_Time;

	CSpineAnimation *pAnimation = 0x0;

	{
		auto AnimIter = pSkeleton->m_lAnimations.find(Anim[AnimData->m_Anim]);
		if(AnimIter != pSkeleton->m_lAnimations.end())
			pAnimation = &AnimIter->second;
	}

	pSkeleton->UpdateBones(Time, pAnimation, AnimData);

	const auto *pDefaultSkin = pAtlas ? FindDefaultSkin(pSkeleton) : 0;
	if(pAtlas && pDefaultSkin)
	{
		int NumSlots = pSkeleton->m_lSlots.size();
		for(int i = 0; i < NumSlots; i++)
		{
			CAnimAttachmentSlot *pSlot = pSkeleton->m_lSlots[i];
			CAnimBone *pBone = pSlot->m_pBone;

			CAnimAttachment *pAttachmentBase = FindSlotAttachment(pDefaultSkin, pSlot);
			if(!pAttachmentBase)
				continue;

			switch(pAttachmentBase->m_Type)
			{
				case ATTACHMENT_SPRITE:
				{
					CAnimAttachmentSprite *pAttachment = (CAnimAttachmentSprite *)pAttachmentBase;

					const CTextureAtlasPage *pPage = 0;
					const CTextureAtlasSprite *pSprite = FindAtlasSpriteAndPage(pAtlas, pAttachment->m_Name, &pPage);
					if(!pSprite && pAttachment->m_SpecialType != AST_HAT)
						continue;

					mat33 AttachmentParent = CalcTransformationMatrix(
						pAttachment->m_Position, pAttachment->m_Scale, pAttachment->m_Rotation);

					// for blinking eyes without changing sprite
					float HeightScale = 1.0f;
					if(AnimData->m_Eyes == 4 && pAttachment->m_SpecialType == AST_EYES)
						HeightScale = 0.4f;

					vec3 p0, p1, p2, p3;
					p0 = TransformationWorld * pBone->m_Transform * AttachmentParent *
						 vec3(-pAttachment->m_Width / 2.0f, -pAttachment->m_Height / 2.0f * HeightScale, 1.0f);
					p1 = TransformationWorld * pBone->m_Transform * AttachmentParent *
						 vec3(pAttachment->m_Width / 2.0f, -pAttachment->m_Height / 2.0f * HeightScale, 1.0f);
					p2 = TransformationWorld * pBone->m_Transform * AttachmentParent *
						 vec3(-pAttachment->m_Width / 2.0f, pAttachment->m_Height / 2.0f * HeightScale, 1.0f);
					p3 = TransformationWorld * pBone->m_Transform * AttachmentParent *
						 vec3(pAttachment->m_Width / 2.0f, pAttachment->m_Height / 2.0f * HeightScale, 1.0f);

					bool Render = true;

					// TODO: slow! batch!
					int SubsetType = 0;

					// render some slots with user selected texture
					if(pAttachment->m_SpecialType == AST_HAT)
					{
						Graphics()->TextureSet(pInfo->m_TopperTexture);
						SubsetType = 1;
					}
					else if(pAttachment->m_SpecialType == AST_MASK)
					{
						Graphics()->TextureSet(g_pData->m_aImages[IMAGE_MASK1 + PlayerInfo->m_Mask - 1].m_Id);
						SubsetType = 1;

						if(PlayerInfo && PlayerInfo->m_Mask > 0)
							Render = true;
						else
							Render = false;
					}
					else if(pAttachment->m_SpecialType == AST_EYES)
					{
						Graphics()->TextureSet(pInfo->m_EyeTexture);
						SubsetType = 2;
					}
					else if(pAttachment->m_SpecialType == AST_HEAD)
					{
						Graphics()->TextureSet(pInfo->m_HeadTexture);
						SubsetType = 4;
					}
					else if(pAttachment->m_SpecialType == AST_BODY)
					{
						Graphics()->TextureSet(pInfo->m_BodyTexture);
						SubsetType = 3;
					}
					else if(pAttachment->m_SpecialType == AST_FOOT)
					{
						Graphics()->TextureSet(pInfo->m_FootTexture);
						SubsetType = 1;

						if(Foot < 2)
						{
							if(PlayerInfo->m_AreFeetLocked)
							{
								vec3 p = (p0 + p1 + p2 + p3) / 4.0f - vec3(Position.x, Position.y, 0);
								if(PlayerInfo)
								{
									// PlayerInfo->m_aFootPos[Foot] = vec2(p0.x, p0.y)-Position;
									PlayerInfo->m_aFootPos[Foot] = vec2(p.x, p.y);
									PlayerInfo->m_aFootDir[Foot] = normalize(vec2(p0.x, p0.y) - vec2(p1.x, p1.y));
									PlayerInfo->m_aFootDir[Foot].x *= AnimData->m_Flip ? 1 : -1;
									PlayerInfo->m_aFootDir[Foot].y *= AnimData->m_Flip ? 1 : -1;
									PlayerInfo->m_aFootFlip[Foot] = AnimData->m_Flip ? -1 : 1;
									// PlayerInfo->m_aFootDir[Foot].y *= AnimData->m_Flip?1:-1;
								}
							}
							else
							{
								const vec2 d0 = PlayerInfo->m_aFootDir[Foot];
								const vec2 d1 = vec2(-PlayerInfo->m_aFootDir[Foot].y, PlayerInfo->m_aFootDir[Foot].x);

								float l0 = distance(p0, p1) * PlayerInfo->m_aFootFlip[Foot];
								float l1 = distance(p0, p2);

								const vec2 p = PlayerInfo->m_aFootPos[Foot] + Position;
								/*const vec2 pp0 = PlayerInfo->m_aFootPos[Foot] + Position;
								const vec2 pp1 = pp0 + d0*l0;
								const vec2 pp2 = pp0 + d1*l1;
								const vec2 pp3 = pp0 + d0*l0 + d1*l1;*/

								const vec2 pp0 = p - d0 * l0 / 2 - d1 * l1 / 2;
								const vec2 pp1 = p + d0 * l0 / 2 - d1 * l1 / 2;
								const vec2 pp2 = p - d0 * l0 / 2 + d1 * l1 / 2;
								const vec2 pp3 = p + d0 * l0 / 2 + d1 * l1 / 2;

								p0 = vec3(pp0.x, pp0.y, 1);
								p1 = vec3(pp1.x, pp1.y, 1);
								p2 = vec3(pp2.x, pp2.y, 1);
								p3 = vec3(pp3.x, pp3.y, 1);
								// p2 = pp0 + d1*l1;
								// p3 = pp0 + d0*l0 + d1*l1;
							}
						}

						Foot++;
					}
					else
						Graphics()->TextureSet(pPage->m_TexId);

					// turbo effect to feet
					if(((PlayerInfo && PlayerInfo->m_Jetpack) || AnimData->GetAnimation() == PANIM_SLIDEKICK) &&
					   pAttachment->m_SpecialType == AST_FOOT)
					{
						bool Kicking = AnimData->GetAnimation() == PANIM_SLIDEKICK;

						Graphics()->TextureSet(g_pData->m_aImages[IMAGE_JETPACK].m_Id);
						Graphics()->QuadsBegin();
						Graphics()->SetColor(1, 1, 1, 1);

						vec2 di = normalize(vec2(p2.x, p2.y) - vec2(p0.x, p0.y));
						vec3 tp = (p0 + p1 + p2 + p3) / 4.0f;
						vec2 p = vec2(tp.x, tp.y);

						Graphics()->QuadsSetRotation(GetAngle(di));
						{
							float s = 3 * 16 / 2 + rand() % 8;
							if(Kicking)
								s *= 1.1f;
							SelectSprite(SPRITE_JETPACK1 + rand() % 2);
							IGraphics::CQuadItem QuadItem(p.x + di.x * s, p.y + di.y * s, s * 2, s * 2);
							Graphics()->QuadsDraw(&QuadItem, 1);
						}

						Graphics()->QuadsEnd();

						// m_pClient->m_pEffects->SimpleLight(p, vec4(1.0f, 1.0f, 1.0f, 0.5f), 50);

						// Graphics()->TextureSet(pPage->m_TexId);
						Graphics()->TextureSet(pInfo->m_FootTexture);
					}

					if(pAttachment->m_SpecialType == AST_BODY)
					{
						// bomb for cs / reactor defense
						if(PlayerInfo && PlayerInfo->m_BombCarrier)
						{
							Graphics()->TextureSet(g_pData->m_aImages[IMAGE_BACKBOMB].m_Id);
							Graphics()->QuadsBegin();
							Graphics()->SetColor(1, 1, 1, 1);
							// SelectSprite(-1);

							vec2 di = normalize(vec2(p0.x, p0.y) - vec2(p2.x, p2.y));

							di /= 2;
							vec3 tp = (p0 + p1 + p2 + p3) / 4.0f;
							vec2 p = vec2(tp.x, tp.y);

							Graphics()->QuadsSetRotation(GetAngle(di) + pi / 2);
							{
								float s = 32;
								IGraphics::CQuadItem QuadItem(
									p.x + di.x * s, p.y + di.y * s, s * 2 * (AnimData->m_Flip ? -1 : 1), s * 2);
								Graphics()->QuadsDraw(&QuadItem, 1);
							}

							Graphics()->QuadsEnd();

							Graphics()->TextureSet(pInfo->m_BodyTexture);
						}
					}

					Graphics()->QuadsBegin();

					if(pAttachment->m_SpecialType == AST_BODY)
						Graphics()->SetColor(pInfo->m_ColorBody.r, pInfo->m_ColorBody.g, pInfo->m_ColorBody.b, 1);

					else if(pAttachment->m_SpecialType == AST_HAT)
					{
						Graphics()->SetColor(pInfo->m_ColorTopper.r, pInfo->m_ColorTopper.g, pInfo->m_ColorTopper.b, 1);
					}

					else if(pAttachment->m_SpecialType == AST_HEAD)
					{
						Graphics()->SetColor(pInfo->m_ColorSkin.r, pInfo->m_ColorSkin.g, pInfo->m_ColorSkin.b, 1);
					}

					else if(pAttachment->m_SpecialType == AST_ARM)
					{
						vec3 p = (p0 + p1 + p2 + p3) / 4.0f - vec3(Position.x, Position.y, 0);
						if(PlayerInfo)
							PlayerInfo->m_ArmPos = vec2(p.x, p.y + 18);
					}

					else if(pAttachment->m_SpecialType == AST_FOOT)
					{
						Graphics()->SetColor(pInfo->m_ColorFeet.r, pInfo->m_ColorFeet.g, pInfo->m_ColorFeet.b, 1);
					}

					else if(pAttachment->m_SpecialType == AST_HAND)
					{
						if(PlayerInfo)
						{
							// PlayerInfo->SetHandTarget(HAND_FREE, (p0+p1+p2+p3) / 4.0f - vec3(Position.x, Position.y,
							// 0)); PlayerInfo->SetHandTarget(HAND_WEAPON, vec3(0, -4, 0) + (p0+p1+p2+p3) / 4.0f -
							// vec3(Position.x, Position.y, 0));
						}

						Graphics()->SetColor(pInfo->m_ColorSkin.r, pInfo->m_ColorSkin.g, pInfo->m_ColorSkin.b, 0);
					}

					/*
					if (PlayerInfo)
					{
						if (pAttachment->m_SpecialType == AST_SPLATTER1)
							Graphics()->SetColor(PlayerInfo->m_aSplatterColor[0].r, PlayerInfo->m_aSplatterColor[0].g,
					PlayerInfo->m_aSplatterColor[0].b, PlayerInfo->m_aSplatter[0]); if (pAttachment->m_SpecialType ==
					AST_SPLATTER2) Graphics()->SetColor(PlayerInfo->m_aSplatterColor[1].r,
					PlayerInfo->m_aSplatterColor[1].g, PlayerInfo->m_aSplatterColor[1].b, PlayerInfo->m_aSplatter[1]);
						if (pAttachment->m_SpecialType == AST_SPLATTER3)
							Graphics()->SetColor(PlayerInfo->m_aSplatterColor[2].r, PlayerInfo->m_aSplatterColor[2].g,
					PlayerInfo->m_aSplatterColor[2].b, PlayerInfo->m_aSplatter[2]); if (pAttachment->m_SpecialType ==
					AST_SPLATTER4) Graphics()->SetColor(PlayerInfo->m_aSplatterColor[3].r,
					PlayerInfo->m_aSplatterColor[3].g, PlayerInfo->m_aSplatterColor[3].b, PlayerInfo->m_aSplatter[3]);
						if (pAttachment->m_SpecialType == AST_SPLATTER5)
							Graphics()->SetColor(PlayerInfo->m_aSplatterColor[4].r, PlayerInfo->m_aSplatterColor[4].g,
					PlayerInfo->m_aSplatterColor[4].b, PlayerInfo->m_aSplatter[4]); if (pAttachment->m_SpecialType ==
					AST_SPLATTER6) Graphics()->SetColor(PlayerInfo->m_aSplatterColor[5].r,
					PlayerInfo->m_aSplatterColor[5].g, PlayerInfo->m_aSplatterColor[5].b, PlayerInfo->m_aSplatter[5]);
						if (pAttachment->m_SpecialType == AST_SPLATTER7)
							Graphics()->SetColor(PlayerInfo->m_aSplatterColor[6].r, PlayerInfo->m_aSplatterColor[6].g,
					PlayerInfo->m_aSplatterColor[6].b, PlayerInfo->m_aSplatter[6]); if (pAttachment->m_SpecialType ==
					AST_SPLATTER8) Graphics()->SetColor(PlayerInfo->m_aSplatterColor[7].r,
					PlayerInfo->m_aSplatterColor[7].g, PlayerInfo->m_aSplatterColor[7].b, PlayerInfo->m_aSplatter[7]);
					}
					*/

					if(SubsetType == 1)
					{
						Graphics()->QuadsSetSubsetFree(0, 0, 1, 0, 0, 1, 1, 1);
					}
					else if(SubsetType == 2) // eyes
					{
						float t0 = AnimData->m_Eyes / 4.0f;
						float t1 = (AnimData->m_Eyes + 1) / 4.0f;
						Graphics()->QuadsSetSubsetFree(t0, 0, t1, 0, t0, 1, t1, 1);
					}
					else if(SubsetType == 3) // body
					{
						Graphics()->QuadsSetSubsetFree(0, 0, 0.5f, 0, 0, 1, 0.5f, 1);
					}
					else if(SubsetType == 4) // head
					{
						Graphics()->QuadsSetSubsetFree(0, 0, 0.5f, 0, 0, 1, 0.5f, 1);
					}
					else
					{
						vec2 t0, t1, t2, t3;
						t0 = vec2(pSprite->m_X / pPage->m_Width, pSprite->m_Y / pPage->m_Height);
						t1 = vec2((pSprite->m_X + pSprite->m_Width) / pPage->m_Width, pSprite->m_Y / pPage->m_Height);
						t2 = vec2(pSprite->m_X / pPage->m_Width, (pSprite->m_Y + pSprite->m_Height) / pPage->m_Height);
						t3 = vec2((pSprite->m_X + pSprite->m_Width) / pPage->m_Width,
								  (pSprite->m_Y + pSprite->m_Height) / pPage->m_Height);

						if(pSprite->m_Rotate)
							Graphics()->QuadsSetSubsetFree(t2.x, t2.y, t0.x, t0.y, t3.x, t3.y, t1.x, t1.y);
						else
							Graphics()->QuadsSetSubsetFree(t0.x, t0.y, t1.x, t1.y, t2.x, t2.y, t3.x, t3.y);
					}

					IGraphics::CFreeformItem FreeFormItem(p0.x, p0.y, p1.x, p1.y, p2.x, p2.y, p3.x, p3.y);

					if(Render)
						Graphics()->QuadsDrawFreeform(&FreeFormItem, 1);

					// double rendering for bodies
					if(SubsetType == 3 || SubsetType == 4)
					{
						Graphics()->SetColor(1, 1, 1, 1);
						Graphics()->QuadsSetSubsetFree(0.5f, 0, 1.0f, 0, 0.5f, 1, 1, 1);

						IGraphics::CFreeformItem FreeFormItem2(p0.x, p0.y, p1.x, p1.y, p2.x, p2.y, p3.x, p3.y);

						Graphics()->QuadsDrawFreeform(&FreeFormItem2, 1);
					}

					Graphics()->QuadsEnd();
				}
				break;

				case ATTACHMENT_SKINNED_MESH:
				{
					CAnimAttachmentSkinnedMesh *pAttachment = (CAnimAttachmentSkinnedMesh *)pAttachmentBase;
					const CTextureAtlasPage *pPage = 0;
					const CTextureAtlasSprite *pSprite = FindAtlasSpriteAndPage(pAtlas, pAttachment->m_Name, &pPage);
					if(!pSprite)
						continue;

					const int NumVerts = pAttachment->m_aVertices.size();
					const int NumUVs = pAttachment->m_aUVs.size();
					if(NumVerts <= 0 || NumUVs < NumVerts)
						continue;

					vec2 aStackVerts[256];
					vec2 aStackUVs[256];
					array<vec2> aHeapVerts;
					array<vec2> aHeapUVs;
					vec2 *pVerts = aStackVerts;
					vec2 *pUVs = aStackUVs;
					if(NumVerts > 256)
					{
						aHeapVerts.set_size(NumVerts);
						pVerts = aHeapVerts.base_ptr();
					}
					if(NumUVs > 256)
					{
						aHeapUVs.set_size(NumUVs);
						pUVs = aHeapUVs.base_ptr();
					}

					const int NumBones = pSkeleton->m_lBones.size();
					for(int v = 0; v < NumVerts; v++)
					{
						const CAnimAttachmentSkinnedMesh::SVertex &rVertex = pAttachment->m_aVertices[v];
						vec2 p(0.0f, 0.0f);
						for(int b = 0; b < rVertex.m_aBones.size(); b++)
						{
							const int BoneIdx = rVertex.m_aBones[b];
							if(BoneIdx < 0 || BoneIdx >= NumBones)
								continue;
							const CAnimBone *pLocalBone = pSkeleton->m_lBones[BoneIdx];
							const float Weight = rVertex.m_aWeights[b];
							const vec3 vp =
								pLocalBone->m_Transform * vec3(rVertex.m_aPoints[b].x, rVertex.m_aPoints[b].y, 1.0f);
							p.x += vp.x * Weight;
							p.y += vp.y * Weight;
						}
						const vec3 WorldPt = TransformationWorld * vec3(p.x, p.y, 1.0f);
						pVerts[v] = vec2(WorldPt.x, WorldPt.y);
					}

					const float InvPageW = 1.0f / pPage->m_Width;
					const float InvPageH = 1.0f / pPage->m_Height;
					for(int v = 0; v < NumUVs; v++)
					{
						if(!pSprite->m_Rotate)
						{
							pUVs[v] = vec2((pSprite->m_X + pSprite->m_Width * pAttachment->m_aUVs[v].x) * InvPageW,
										   (pSprite->m_Y + pSprite->m_Height * pAttachment->m_aUVs[v].y) * InvPageH);
						}
						else
						{
							pUVs[v] = vec2((pSprite->m_X + pSprite->m_Width * pAttachment->m_aUVs[v].y) * InvPageW,
										   (pSprite->m_Y + pSprite->m_Height * (1.0f - pAttachment->m_aUVs[v].x)) *
											   InvPageH);
						}
					}

					Graphics()->TextureSet(pPage->m_TexId);
					Graphics()->TrianglesBegin();

					for(int t = 0; t + 2 < pAttachment->m_aTriangles.size(); t += 3)
					{
						const int i0 = pAttachment->m_aTriangles[t];
						const int i1 = pAttachment->m_aTriangles[t + 1];
						const int i2 = pAttachment->m_aTriangles[t + 2];
						if(i0 < 0 || i0 >= NumVerts || i1 < 0 || i1 >= NumVerts || i2 < 0 || i2 >= NumVerts)
							continue;

						IGraphics::CTriangleItem TriangleItem(
							pVerts[i0].x, pVerts[i0].y, pVerts[i1].x, pVerts[i1].y, pVerts[i2].x, pVerts[i2].y);

						Graphics()->QuadsSetSubsetFree(
							pUVs[i0].x, pUVs[i0].y, pUVs[i1].x, pUVs[i1].y, pUVs[i2].x, pUVs[i2].y, 0.0f, 0.0f);

						Graphics()->TrianglesDraw(&TriangleItem, 1);
					}

					Graphics()->TrianglesEnd();
				}
				break;
			}
		}
	}
}

void CRenderTools::RenderBuilding(
	vec2 Position, CAnimSkeletonInfo *pSkeleton, CTextureAtlas *pAtlas, int Team, int WeaponAngle)
{
	vec4 TeamColor = vec4(1.0f, 1.0f, 1.0f, 1);

	if(Team == TEAM_RED)
		TeamColor = vec4(1.0f, 0.3f, 0.0f, 1);
	else if(Team == TEAM_BLUE)
		TeamColor = vec4(0.0f, 0.3f, 1.0f, 1);

	dbg_assert(pSkeleton != 0x0, "missing skeleton information");

	vec2 Scale = vec2(1.0f, 1.0f) * 0.15f;

	mat33 TransformationWorld = CalcTransformationMatrix(Position, Scale, 0.0f);

	float Time = 1.0f;

	CSpineAnimation *pAnimation = 0x0;

	{
		auto AnimIter = pSkeleton->m_lAnimations.find("idle");
		if(AnimIter != pSkeleton->m_lAnimations.end())
			pAnimation = &AnimIter->second;
	}

	pSkeleton->UpdateBones(Time, pAnimation, 0, WeaponAngle);

	const auto *pDefaultSkin = pAtlas ? FindDefaultSkin(pSkeleton) : 0;
	if(pAtlas && pDefaultSkin)
	{
		int NumSlots = pSkeleton->m_lSlots.size();
		for(int i = 0; i < NumSlots; i++)
		{
			CAnimAttachmentSlot *pSlot = pSkeleton->m_lSlots[i];
			CAnimBone *pBone = pSlot->m_pBone;

			CAnimAttachment *pAttachmentBase = FindSlotAttachment(pDefaultSkin, pSlot);
			if(!pAttachmentBase)
				continue;

			switch(pAttachmentBase->m_Type)
			{
				case ATTACHMENT_SPRITE:
				{
					CAnimAttachmentSprite *pAttachment = (CAnimAttachmentSprite *)pAttachmentBase;

					const CTextureAtlasPage *pPage = 0;
					const CTextureAtlasSprite *pSprite = FindAtlasSpriteAndPage(pAtlas, pAttachment->m_Name, &pPage);
					if(!pSprite)
						continue;

					mat33 AttachmentParent = CalcTransformationMatrix(
						pAttachment->m_Position, pAttachment->m_Scale, pAttachment->m_Rotation);

					const mat33 FullTransform = TransformationWorld * pBone->m_Transform * AttachmentParent;
					vec3 p0 = FullTransform * vec3(-pAttachment->m_Width / 2.0f, -pAttachment->m_Height / 2.0f, 1.0f);
					vec3 p1 = FullTransform * vec3(pAttachment->m_Width / 2.0f, -pAttachment->m_Height / 2.0f, 1.0f);
					vec3 p2 = FullTransform * vec3(-pAttachment->m_Width / 2.0f, pAttachment->m_Height / 2.0f, 1.0f);
					vec3 p3 = FullTransform * vec3(pAttachment->m_Width / 2.0f, pAttachment->m_Height / 2.0f, 1.0f);

					Graphics()->TextureSet(pPage->m_TexId);
					Graphics()->QuadsBegin();

					if(pAttachment->m_SpecialType == AST_1_TEAM || pAttachment->m_SpecialType == AST_2_TEAM ||
					   pAttachment->m_SpecialType == AST_3_TEAM || pAttachment->m_SpecialType == AST_4_TEAM ||
					   pAttachment->m_SpecialType == AST_WEAPON_TEAM)
						Graphics()->SetColor(TeamColor.r, TeamColor.g, TeamColor.b, TeamColor.a);

					vec2 t0, t1, t2, t3;
					t0 = vec2(pSprite->m_X / pPage->m_Width, pSprite->m_Y / pPage->m_Height);
					t1 = vec2((pSprite->m_X + pSprite->m_Width) / pPage->m_Width, pSprite->m_Y / pPage->m_Height);
					t2 = vec2(pSprite->m_X / pPage->m_Width, (pSprite->m_Y + pSprite->m_Height) / pPage->m_Height);
					t3 = vec2((pSprite->m_X + pSprite->m_Width) / pPage->m_Width,
							  (pSprite->m_Y + pSprite->m_Height) / pPage->m_Height);

					if(pSprite->m_Rotate)
						Graphics()->QuadsSetSubsetFree(t2.x, t2.y, t0.x, t0.y, t3.x, t3.y, t1.x, t1.y);
					else
						Graphics()->QuadsSetSubsetFree(t0.x, t0.y, t1.x, t1.y, t2.x, t2.y, t3.x, t3.y);

					IGraphics::CFreeformItem FreeFormItem(p0.x, p0.y, p1.x, p1.y, p2.x, p2.y, p3.x, p3.y);

					Graphics()->QuadsDrawFreeform(&FreeFormItem, 1);
					Graphics()->QuadsEnd();
				}
				break;

				case ATTACHMENT_SKINNED_MESH:
				{
					CAnimAttachmentSkinnedMesh *pAttachment = (CAnimAttachmentSkinnedMesh *)pAttachmentBase;
					const CTextureAtlasPage *pPage = 0;
					const CTextureAtlasSprite *pSprite = FindAtlasSpriteAndPage(pAtlas, pAttachment->m_Name, &pPage);
					if(!pSprite)
						continue;

					const int NumVerts = pAttachment->m_aVertices.size();
					const int NumUVs = pAttachment->m_aUVs.size();
					if(NumVerts <= 0 || NumUVs < NumVerts)
						continue;

					vec2 aStackVerts[256];
					vec2 aStackUVs[256];
					array<vec2> aHeapVerts;
					array<vec2> aHeapUVs;
					vec2 *pVerts = aStackVerts;
					vec2 *pUVs = aStackUVs;
					if(NumVerts > 256)
					{
						aHeapVerts.set_size(NumVerts);
						pVerts = aHeapVerts.base_ptr();
					}
					if(NumUVs > 256)
					{
						aHeapUVs.set_size(NumUVs);
						pUVs = aHeapUVs.base_ptr();
					}

					const int NumBones = pSkeleton->m_lBones.size();
					for(int v = 0; v < NumVerts; v++)
					{
						const CAnimAttachmentSkinnedMesh::SVertex &rVertex = pAttachment->m_aVertices[v];
						vec2 p(0.0f, 0.0f);
						for(int b = 0; b < rVertex.m_aBones.size(); b++)
						{
							const int BoneIdx = rVertex.m_aBones[b];
							if(BoneIdx < 0 || BoneIdx >= NumBones)
								continue;
							const CAnimBone *pLocalBone = pSkeleton->m_lBones[BoneIdx];
							const float Weight = rVertex.m_aWeights[b];
							const vec3 vp =
								pLocalBone->m_Transform * vec3(rVertex.m_aPoints[b].x, rVertex.m_aPoints[b].y, 1.0f);
							p.x += vp.x * Weight;
							p.y += vp.y * Weight;
						}
						const vec3 WorldPt = TransformationWorld * vec3(p.x, p.y, 1.0f);
						pVerts[v] = vec2(WorldPt.x, WorldPt.y);
					}

					const float InvPageW = 1.0f / pPage->m_Width;
					const float InvPageH = 1.0f / pPage->m_Height;
					for(int v = 0; v < NumUVs; v++)
					{
						if(!pSprite->m_Rotate)
						{
							pUVs[v] = vec2((pSprite->m_X + pSprite->m_Width * pAttachment->m_aUVs[v].x) * InvPageW,
										   (pSprite->m_Y + pSprite->m_Height * pAttachment->m_aUVs[v].y) * InvPageH);
						}
						else
						{
							pUVs[v] = vec2((pSprite->m_X + pSprite->m_Width * pAttachment->m_aUVs[v].y) * InvPageW,
										   (pSprite->m_Y + pSprite->m_Height * (1.0f - pAttachment->m_aUVs[v].x)) *
											   InvPageH);
						}
					}

					Graphics()->TextureSet(pPage->m_TexId);
					Graphics()->TrianglesBegin();

					for(int t = 0; t + 2 < pAttachment->m_aTriangles.size(); t += 3)
					{
						const int i0 = pAttachment->m_aTriangles[t];
						const int i1 = pAttachment->m_aTriangles[t + 1];
						const int i2 = pAttachment->m_aTriangles[t + 2];
						if(i0 < 0 || i0 >= NumVerts || i1 < 0 || i1 >= NumVerts || i2 < 0 || i2 >= NumVerts)
							continue;

						IGraphics::CTriangleItem TriangleItem(
							pVerts[i0].x, pVerts[i0].y, pVerts[i1].x, pVerts[i1].y, pVerts[i2].x, pVerts[i2].y);

						Graphics()->QuadsSetSubsetFree(
							pUVs[i0].x, pUVs[i0].y, pUVs[i1].x, pUVs[i1].y, pUVs[i2].x, pUVs[i2].y, 0.0f, 0.0f);

						Graphics()->TrianglesDraw(&TriangleItem, 1);
					}

					Graphics()->TrianglesEnd();
				}
				break;
			}
		}
	}
}

static void CalcScreenParams(float Amount, float WMax, float HMax, float Aspect, float *w, float *h)
{
	float f = sqrtf(Amount) / sqrtf(Aspect);
	*w = f * Aspect;
	*h = f;

	// limit the view
	if(*w > WMax)
	{
		*w = WMax;
		*h = *w / Aspect;
	}

	if(*h > HMax)
	{
		*h = HMax;
		*w = *h * Aspect;
	}
}

void CRenderTools::MapscreenToWorld(float CenterX,
									float CenterY,
									float ParallaxX,
									float ParallaxY,
									float OffsetX,
									float OffsetY,
									float Aspect,
									float Zoom,
									float *pPoints)
{
	float Width, Height;
	CalcScreenParams(1150 * 1000, 1500, 1050, Aspect, &Width, &Height);
	CenterX *= ParallaxX;
	CenterY *= ParallaxY;
	Width *= Zoom;
	Height *= Zoom;
	pPoints[0] = OffsetX + CenterX - Width / 2;
	pPoints[1] = OffsetY + CenterY - Height / 2;
	pPoints[2] = pPoints[0] + Width;
	pPoints[3] = pPoints[1] + Height;
}

void CRenderTools::RenderTilemapGenerateSkip(class CLayers *pLayers)
{
	if(pLayers->GetMapChunk())
		return;

	for(int g = 0; g < pLayers->NumGroups(); g++)
	{
		CMapItemGroup *pGroup = pLayers->GetGroup(g);

		for(int l = 0; l < pGroup->m_NumLayers; l++)
		{
			CMapItemLayer *pLayer = pLayers->GetLayer(pGroup->m_StartLayer + l);

			if(pLayer->m_Type == LAYERTYPE_TILES)
			{
				CMapItemLayerTilemap *pTmap = (CMapItemLayerTilemap *)pLayer;
				CTile *pTiles = (CTile *)pLayers->Map()->GetData(pTmap->m_Data);
				for(int y = 0; y < pTmap->m_Height; y++)
				{
					for(int x = 1; x < pTmap->m_Width;)
					{
						int sx;
						for(sx = 1; x + sx < pTmap->m_Width && sx < 255; sx++)
						{
							if(pTiles[y * pTmap->m_Width + x + sx].m_Index)
								break;
						}

						pTiles[y * pTmap->m_Width + x].m_Skip = sx - 1;
						x += sx;
					}
				}
			}
		}
	}
}

void CRenderTools::RenderLine(vec2 p1, vec2 p2, float Size, vec4 Color)
{
	// Graphics()->BlendNormal();
	// Graphics()->TextureSet(-1);
	// Graphics()->QuadsBegin();

	Graphics()->SetColor(Color.r, Color.g, Color.b, Color.a);

	vec2 t = normalize(p2 - p1);
	t = vec2(t.y, -t.x) * Size;

	IGraphics::CFreeformItem Freeform(
		p1.x - t.x, p1.y - t.y, p1.x + t.x, p1.y + t.y, p2.x - t.x, p2.y - t.y, p2.x + t.x, p2.y + t.y);
	Graphics()->QuadsDrawFreeform(&Freeform, 1);

	// Graphics()->QuadsEnd();
}

void CRenderTools::RenderTeeworldsTeeHand(const CClassicTeeRenderInfo *pInfo, vec2 CenterPos, vec2 Dir, float AngleOffset, vec2 PostRotOffset)
{
	if(!pInfo)
		return;
	const float Scale = pInfo->m_Size / 64.0f;
	const float HandBaseSize = 15.0f * Scale;
	const vec2 Direction = length(Dir) > 0.001f ? normalize(Dir) : vec2(1.0f, 0.0f);
	float HandAngle = atan2f(Direction.y, Direction.x) + (Direction.x < 0.0f ? -AngleOffset : AngleOffset);
	vec2 DirX = Direction;
	vec2 DirY(-Direction.y, Direction.x);
	if(Direction.x < 0.0f)
		DirY = -DirY;
	vec2 HandPos = CenterPos + Direction + DirX * PostRotOffset.x + DirY * PostRotOffset.y;

	const int SkinTex = pInfo->m_Texture >= 0 ? pInfo->m_Texture : g_pData->m_aImages[IMAGE_TEE_SKIN].m_Id;
	Graphics()->TextureSet(SkinTex);
	for(int Pass = 0; Pass < 2; Pass++)
	{
		Graphics()->QuadsBegin();
		Graphics()->QuadsSetRotation(HandAngle);
		SelectSprite(Pass == 0 ? SPRITE_TEE_HAND_OUTLINE : SPRITE_TEE_HAND);
		if(Pass == 0)
			Graphics()->SetColor(1.0f, 1.0f, 1.0f, 1.0f);
		else
			Graphics()->SetColor(pInfo->m_ColorBody.r, pInfo->m_ColorBody.g, pInfo->m_ColorBody.b, pInfo->m_ColorBody.a);
		IGraphics::CQuadItem Quad(HandPos.x, HandPos.y, 2.0f * HandBaseSize, 2.0f * HandBaseSize);
		Graphics()->QuadsDraw(&Quad, 1);
		Graphics()->QuadsEnd();
	}
}

void CRenderTools::RenderTeeworldsTeeHook(const CClassicTeeRenderInfo *pInfo, vec2 Pos, vec2 HookPos)
{
	const vec2 Diff = Pos - HookPos;
	const float Dist = length(Diff);
	if(Dist < 4.0f)
		return;

	const float Scale = pInfo ? (pInfo->m_Size / 64.0f) : 1.0f;
	const vec2 Dir = Diff / Dist;
	const float Angle = atan2f(Dir.y, Dir.x) + pi;

	// Exact Teeworlds players.cpp RenderHook using vanilla tee_game.png
	Graphics()->TextureSet(g_pData->m_aImages[IMAGE_TEE_GAME].m_Id);
	Graphics()->QuadsBegin();
	Graphics()->QuadsSetRotation(Angle);
	Graphics()->SetColor(1.0f, 1.0f, 1.0f, 1.0f);

	// Hook head at HookPos
	SelectSprite(SPRITE_TEE_HOOK_HEAD);
	IGraphics::CQuadItem Head(HookPos.x, HookPos.y, 24.0f * Scale, 16.0f * Scale);
	Graphics()->QuadsDraw(&Head, 1);

	// Hook chain links from HookPos toward Pos
	SelectSprite(SPRITE_TEE_HOOK_CHAIN);
	const float Step = 16.0f * Scale;
	for(float f = Step; f < Dist; f += Step)
	{
		const vec2 p = HookPos + Dir * f;
		IGraphics::CQuadItem Quad(p.x, p.y, 16.0f * Scale, 16.0f * Scale);
		Graphics()->QuadsDraw(&Quad, 1);
	}
	Graphics()->QuadsSetRotation(0.0f);
	Graphics()->QuadsEnd();

	// Exact Teeworlds hook hand
	if(pInfo)
		RenderTeeworldsTeeHand(pInfo, Pos, -Dir, -pi * 0.5f, vec2(20.0f, 0.0f) * Scale);
}

void CRenderTools::RenderTeeworldsTee(const STeeAnimState *pAnim, const CClassicTeeRenderInfo *pInfo, int Emote, vec2 Dir, vec2 Pos)
{
	if(!pAnim || !pInfo)
		return;

	const float BaseSize = pInfo->m_Size;
	const float AnimScale = BaseSize / 64.0f;
	const vec2 BodyPos = Pos + vec2(pAnim->m_Body.m_X, pAnim->m_Body.m_Y) * AnimScale;
	const vec2 LookDir = length(Dir) > 0.001f ? normalize(Dir) : vec2(1.0f, 0.0f);
	const int SkinTex = pInfo->m_Texture >= 0 ? pInfo->m_Texture : g_pData->m_aImages[IMAGE_TEE_SKIN].m_Id;

	Graphics()->TextureSet(SkinTex);

	// Exact Teeworlds RenderTee two-pass loop:
	// Pass 0 = outlines (back foot -> body -> front foot)
	// Pass 1 = fills (back foot -> body + eyes -> front foot)
	for(int Pass = 0; Pass < 2; Pass++)
	{
		const bool OutLine = (Pass == 0);
		for(int f = 0; f < 2; f++)
		{
			if(f == 1)
			{
				// Body
				Graphics()->QuadsBegin();
				Graphics()->QuadsSetRotation(pAnim->m_Body.m_Angle * pi * 2.0f);
				if(OutLine)
				{
					Graphics()->SetColor(1.0f, 1.0f, 1.0f, 1.0f);
					SelectSprite(SPRITE_TEE_BODY_OUTLINE);
				}
				else
				{
					Graphics()->SetColor(pInfo->m_ColorBody.r, pInfo->m_ColorBody.g, pInfo->m_ColorBody.b, pInfo->m_ColorBody.a);
					SelectSprite(SPRITE_TEE_BODY);
				}
				{
					IGraphics::CQuadItem BodyItem(BodyPos.x, BodyPos.y, BaseSize, BaseSize);
					Graphics()->QuadsDraw(&BodyItem, 1);
				}
				Graphics()->QuadsEnd();

				// Eyes (drawn on pass 1 right on top of body, before front foot — exact Teeworlds order)
				if(!OutLine)
				{
					int EyeSprite = SPRITE_TEE_EYE_NORMAL;
					switch(Emote)
					{
						case EMOTE_PAIN: EyeSprite = SPRITE_TEE_EYE_PAIN; break;
						case EMOTE_HAPPY: EyeSprite = SPRITE_TEE_EYE_HAPPY; break;
						case EMOTE_SURPRISE: EyeSprite = SPRITE_TEE_EYE_SURPRISE; break;
						case EMOTE_ANGRY: EyeSprite = SPRITE_TEE_EYE_ANGRY; break;
						default: EyeSprite = SPRITE_TEE_EYE_NORMAL; break;
					}

					const float EyeScale = BaseSize * 0.40f;
					const float h = Emote == EMOTE_BLINK ? BaseSize * 0.15f : EyeScale;
					const float EyeSep = BaseSize * 0.075f;
					const vec2 EyeOffset = vec2(LookDir.x * 0.125f, -0.05f + LookDir.y * 0.10f) * BaseSize;

					Graphics()->QuadsBegin();
					Graphics()->QuadsSetRotation(pAnim->m_Body.m_Angle * pi * 2.0f);
					Graphics()->SetColor(1.0f, 1.0f, 1.0f, 1.0f);
					SelectSprite(EyeSprite);
					{
						IGraphics::CQuadItem LeftEye(BodyPos.x + EyeOffset.x - EyeSep, BodyPos.y + EyeOffset.y, EyeScale, h);
						Graphics()->QuadsDraw(&LeftEye, 1);
					}
					SelectSprite(EyeSprite, SPRITE_FLAG_FLIP_X);
					{
						IGraphics::CQuadItem RightEye(BodyPos.x + EyeOffset.x + EyeSep, BodyPos.y + EyeOffset.y, EyeScale, h);
						Graphics()->QuadsDraw(&RightEye, 1);
					}
					Graphics()->QuadsEnd();
				}
			}

			// Foot (f == 0 back foot, f == 1 front foot)
			const STeeAnimKeyframe &Foot = f ? pAnim->m_FrontFoot : pAnim->m_BackFoot;
			Graphics()->QuadsBegin();
			Graphics()->QuadsSetRotation(Foot.m_Angle * pi * 2.0f);
			if(OutLine)
			{
				Graphics()->SetColor(1.0f, 1.0f, 1.0f, 1.0f);
				SelectSprite(SPRITE_TEE_FOOT_OUTLINE);
			}
			else
			{
				const float cs = pInfo->m_GotAirJump ? 1.0f : 0.5f;
				Graphics()->SetColor(pInfo->m_ColorFeet.r * cs, pInfo->m_ColorFeet.g * cs, pInfo->m_ColorFeet.b * cs, pInfo->m_ColorFeet.a);
				SelectSprite(SPRITE_TEE_FOOT);
			}
			{
				IGraphics::CQuadItem FootItem(Pos.x + Foot.m_X * AnimScale, Pos.y + Foot.m_Y * AnimScale, BaseSize, BaseSize * 0.5f);
				Graphics()->QuadsDraw(&FootItem, 1);
			}
			Graphics()->QuadsEnd();
		}
	}
}

void CRenderTools::RenderTeeworldsTeeWeapon(const STeeAnimState *pAnim, const CClassicTeeRenderInfo *pInfo, int Weapon, vec2 Dir, vec2 Pos, float AttackTime)
{
	if(!pAnim || !pInfo)
		return;

	const vec2 Direction = length(Dir) > 0.001f ? normalize(Dir) : vec2(1.0f, 0.0f);
	const float Angle = atan2f(Direction.y, Direction.x);
	const float Scale = pInfo->m_Size / 64.0f;

	// Teeworlds weapon visual sizes & offsets (compensated for Ninslash's diagonal DrawSprite scaling)
	int Sprite = SPRITE_TEE_WEAPON_GUN;
	float VisualSize = 86.0f * Scale;
	float OffsetX = 32.0f * Scale;
	float OffsetY = 0.0f;
	if(Weapon == TEE_WEAPON_HAMMER)
	{
		Sprite = SPRITE_TEE_WEAPON_HAMMER;
		VisualSize = 124.0f * Scale;
		OffsetX = 4.0f * Scale;
		OffsetY = -20.0f * Scale;
	}
	else if(Weapon == TEE_WEAPON_SHOTGUN)
	{
		Sprite = SPRITE_TEE_WEAPON_SHOTGUN;
		VisualSize = 128.0f * Scale;
		OffsetX = 24.0f * Scale;
		OffsetY = -2.0f * Scale;
	}
	else if(Weapon == TEE_WEAPON_GRENADE)
	{
		Sprite = SPRITE_TEE_WEAPON_GRENADE;
		VisualSize = 124.0f * Scale;
		OffsetX = 24.0f * Scale;
		OffsetY = -2.0f * Scale;
	}
	else if(Weapon == TEE_WEAPON_RIFLE)
	{
		Sprite = SPRITE_TEE_WEAPON_RIFLE;
		VisualSize = 118.0f * Scale;
		OffsetX = 24.0f * Scale;
		OffsetY = -2.0f * Scale;
	}
	else if(Weapon == TEE_WEAPON_NINJA)
	{
		Sprite = SPRITE_TEE_WEAPON_NINJA;
		VisualSize = 128.0f * Scale;
		OffsetX = 0.0f;
		OffsetY = 0.0f;
	}

	Graphics()->TextureSet(g_pData->m_aImages[IMAGE_TEE_GAME].m_Id);
	Graphics()->QuadsBegin();
	Graphics()->SetColor(1.0f, 1.0f, 1.0f, 1.0f);
	Graphics()->QuadsSetRotation(pAnim->m_Attach.m_Angle * pi * 2.0f + Angle);
	SelectSprite(Sprite, Direction.x < 0.0f ? SPRITE_FLAG_FLIP_Y : 0);

	vec2 WeaponPos;
	if(Weapon == TEE_WEAPON_HAMMER)
	{
		// Exact Teeworlds players.cpp Hammer positioning & swing
		WeaponPos = Pos + vec2(pAnim->m_Attach.m_X, pAnim->m_Attach.m_Y) * Scale;
		WeaponPos.y += OffsetY;
		if(Direction.x < 0.0f)
		{
			Graphics()->QuadsSetRotation(-pi * 0.5f - pAnim->m_Attach.m_Angle * pi * 2.0f);
			WeaponPos.x -= OffsetX;
		}
		else
		{
			Graphics()->QuadsSetRotation(-pi * 0.5f + pAnim->m_Attach.m_Angle * pi * 2.0f);
		}
		DrawSprite(WeaponPos.x, WeaponPos.y, VisualSize);
	}
	else if(Weapon == TEE_WEAPON_NINJA)
	{
		// Exact Teeworlds players.cpp Ninja katana positioning & swing + Hadoken dash burst
		WeaponPos = Pos;
		WeaponPos.y += OffsetY;
		if(Direction.x < 0.0f)
		{
			Graphics()->QuadsSetRotation(-pi * 0.5f - pAnim->m_Attach.m_Angle * pi * 2.0f);
			WeaponPos.x -= OffsetX;
		}
		else
		{
			Graphics()->QuadsSetRotation(-pi * 0.5f + pAnim->m_Attach.m_Angle * pi * 2.0f);
		}
		DrawSprite(WeaponPos.x, WeaponPos.y, VisualSize);

		if(pInfo->m_NinjaDash || (AttackTime >= 0.0f && AttackTime <= 0.18f))
		{
			static const int s_aNinjaMuzzles[3] = {SPRITE_TEE_NINJA_SLASH, SPRITE_TEE_NINJA_MUZZLE2, SPRITE_TEE_NINJA_MUZZLE3};
			const int Frame = ((int)(max(0.0f, AttackTime) * 30.0f)) % 3;
			const vec2 BurstPos = Pos - Direction * (40.0f * Scale);
			Graphics()->QuadsSetRotation(Angle);
			SelectSprite(s_aNinjaMuzzles[Frame], 0);
			DrawSprite(BurstPos.x, BurstPos.y, 160.0f * Scale);
		}
	}
	else
	{
		// Exact Teeworlds players.cpp Gun / Shotgun / Grenade / Laser recoil
		const float RecoilTick = AttackTime >= 0.0f ? (AttackTime * 50.0f) / 5.0f : 2.0f;
		const float Recoil = RecoilTick < 1.0f ? sinf(RecoilTick * pi) : 0.0f;
		WeaponPos = Pos + Direction * (OffsetX - Recoil * 10.0f * Scale);
		WeaponPos.y += OffsetY;
		DrawSprite(WeaponPos.x, WeaponPos.y, VisualSize);

		// Exact Teeworlds Gun / Shotgun muzzle flash (players.cpp:276-296)
		if((Weapon == TEE_WEAPON_GUN || Weapon == TEE_WEAPON_SHOTGUN) && AttackTime >= 0.0f && (AttackTime * 50.0f) < 3.0f)
		{
			static const int s_aGunMuzzles[3] = {SPRITE_TEE_GUN_MUZZLE1, SPRITE_TEE_GUN_MUZZLE2, SPRITE_TEE_GUN_MUZZLE3};
			static const int s_aShotgunMuzzles[3] = {SPRITE_TEE_SHOTGUN_MUZZLE1, SPRITE_TEE_SHOTGUN_MUZZLE2, SPRITE_TEE_SHOTGUN_MUZZLE3};
			const int MuzzleFrame = clamp((int)(AttackTime * 50.0f), 0, 2);
			const bool FlipY = Direction.x < 0.0f;
			const float MuzzleOffsetX = (Weapon == TEE_WEAPON_SHOTGUN ? 70.0f : 50.0f) * Scale;
			const float MuzzleOffsetY = 6.0f * Scale * (FlipY ? 1.0f : -1.0f);
			const vec2 MuzzlePos = WeaponPos + Direction * MuzzleOffsetX + vec2(-Direction.y, Direction.x) * MuzzleOffsetY;
			SelectSprite(Weapon == TEE_WEAPON_SHOTGUN ? s_aShotgunMuzzles[MuzzleFrame] : s_aGunMuzzles[MuzzleFrame],
						 FlipY ? SPRITE_FLAG_FLIP_Y : 0);
			DrawSprite(MuzzlePos.x, MuzzlePos.y, VisualSize);
		}
	}
	Graphics()->QuadsEnd();

	// Exact Teeworlds RenderTeeHand: only drawn for Gun, Shotgun, Grenade!
	if(Weapon == TEE_WEAPON_GUN)
		RenderTeeworldsTeeHand(pInfo, WeaponPos, Direction, -3.0f * pi / 4.0f, vec2(-15.0f, 4.0f) * Scale);
	else if(Weapon == TEE_WEAPON_SHOTGUN)
		RenderTeeworldsTeeHand(pInfo, WeaponPos, Direction, -pi / 2.0f, vec2(-5.0f, 4.0f) * Scale);
	else if(Weapon == TEE_WEAPON_GRENADE)
		RenderTeeworldsTeeHand(pInfo, WeaponPos, Direction, -pi / 2.0f, vec2(-4.0f, 7.0f) * Scale);
}
