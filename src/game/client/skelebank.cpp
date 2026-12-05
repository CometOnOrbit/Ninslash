#include "skelebank.h"
#include <engine/storage.h>

CSkelebank::CSkelebank(CRenderTools *pRenderTools)
{
	m_pRenderTools = pRenderTools;
}

void CSkelebank::Init(IStorage *pStorage)
{
	m_pStorage = pStorage;

	// mind the order! Matches SKELETON_* / ATLAS_* enums in skelebank.h.
	static const char *const s_apAssets[][2] = {
		{"data/anim/player.json", "data/anim/player.atlas"},
		{"data/anim/alien.json", "data/anim/alien.atlas"},
		{"data/anim/robo.json", "data/anim/robo.atlas"},
		{"data/anim/foxy.json", "data/anim/foxy.atlas"},
		{"data/anim/skele.json", "data/anim/skele.atlas"},
		{"data/anim/ears.json", "data/anim/ears.atlas"},
		{"data/anim/gasmask.json", "data/anim/gasmask.atlas"},
		{"data/anim/walker.json", "data/anim/walker.atlas"},
		{"data/anim/drone.json", "data/anim/drone.atlas"},
		{"data/anim/walker_bottom.json", "data/anim/walker_bottom.atlas"},
		{"data/anim/door1.json", "data/anim/door1.atlas"},
		{"data/anim/jumppad.json", "data/anim/jumppad.atlas"},
		{"data/anim/reactor.json", "data/anim/reactor.atlas"},
		{"data/anim/teslacoil.json", "data/anim/teslacoil.atlas"},
		{"data/anim/screen.json", "data/anim/screen.atlas"},
		{"data/anim/shop.json", "data/anim/shop.atlas"},
		{"data/anim/stardroid.json", "data/anim/stardroid.atlas"},
		{"data/anim/crawler.json", "data/anim/crawler.atlas"},
		{"data/anim/lost_protocol/pve_drone_assault.json", "data/anim/lost_protocol/pve_drone_assault.atlas"},
		{"data/anim/lost_protocol/pve_drone_guardian.json", "data/anim/lost_protocol/pve_drone_guardian.atlas"},
		{"data/anim/lost_protocol/pve_drone_repair.json", "data/anim/lost_protocol/pve_drone_repair.atlas"},
		{"data/anim/foundry_warden/warden-motion-v2.json", "data/anim/foundry_warden/warden-motion-v2.atlas"},
		{"data/anim/abyss_angler/abyss-angler.json", "data/anim/abyss_angler/abyss-angler.atlas"},
		{"data/anim/rail_reaper/rail-reaper.json", "data/anim/rail_reaper/rail-reaper.atlas"},
		{"data/anim/bastion_strider/bastion-strider.json", "data/anim/bastion_strider/bastion-strider.atlas"},
		{"data/anim/storm_seraph/storm-seraph.json", "data/anim/storm_seraph/storm-seraph.atlas"},
		{"data/anim/siege_monolith/siege-monolith.json", "data/anim/siege_monolith/siege-monolith.atlas"},
		{"data/anim/skitter_matriarch/skitter-matriarch.json", "data/anim/skitter_matriarch/skitter-matriarch.atlas"},
		{"data/anim/mech_worm/mech_worm.json", "data/anim/mech_worm/mech_worm.atlas"},
	};
	static_assert(sizeof(s_apAssets) / sizeof(s_apAssets[0]) == (unsigned)NUM_SKELETONS &&
					  (int)NUM_SKELETONS == (int)NUM_ATLASES,
				  "s_apAssets must match SKELETON_* and ATLAS_* enums");

	for(unsigned i = 0; i < sizeof(s_apAssets) / sizeof(s_apAssets[0]); ++i)
	{
		AddSkeleton(s_apAssets[i][0], IStorage::STORAGETYPE_CLIENT);
		AddAtlas(s_apAssets[i][1], IStorage::STORAGETYPE_CLIENT);
	}
}

CSkelebank::~CSkelebank()
{
	m_lSkeletons.delete_all();
	m_lAtlases.delete_all();
}

void CSkelebank::AddSkeleton(const char *pFilename, int StorageType)
{
	// check if we have that skeleton already
	char aBuf[128];
	ExtractName(pFilename, aBuf, sizeof(aBuf));
	for(int i = 0; i < m_lSkeletons.size(); ++i)
	{
		if(!str_comp(m_lSkeletons[i]->m_aName, aBuf))
			return;
	}

	// load spine data
	array<CSpineBone> lBones;
	array<CSpineSlot> lSlots;
	SkinMap mSkins;
	std::map<string, CSpineAnimation> mAnimations;

	if(!m_SpineReader.LoadFromFile(Storage(), pFilename, StorageType, &lBones, &lSlots, &mSkins, &mAnimations))
	{
		dbg_msg("spinebank", "FATAL: Unable to load spine skeleton: '%s', game will exit.", pFilename);
		dbg_break(); // game will crash without having the skeletons, so just exit it right away to avoid confusion
	}

	CSkelebankSkeleton *pSkeletonInfo = new CSkelebankSkeleton();
	RenderTools()->LoadSkeletonFromSpine(pSkeletonInfo, lBones, lSlots, mSkins, mAnimations);
	pSkeletonInfo->m_External = 1; // external by default;
	str_copy(pSkeletonInfo->m_aName, aBuf, sizeof(pSkeletonInfo->m_aName));

	m_lSkeletons.add(pSkeletonInfo);
}

void CSkelebank::AddAtlas(const char *pFilename, int StorageType)
{
	// check if we have that atlas already
	char aBuf[128];
	ExtractName(pFilename, aBuf, sizeof(aBuf));
	for(int i = 0; i < m_lAtlases.size(); ++i)
	{
		if(!str_comp(m_lAtlases[i]->m_aName, aBuf))
			return;
	}

	// load spine atlas
	CSpineAtlas SpineAtlas;
	if(!SpineReader()->LoadAtlasFromFile(Storage(), pFilename, StorageType, &SpineAtlas))
	{
		dbg_msg("spinebank", "Unable to load spine atlas: %s", pFilename);
		return;
	}

	// load atlas
	CSkelebankAtlas *pAtlas = new CSkelebankAtlas();
	if(!RenderTools()->LoadAtlasFromSpine(pAtlas, SpineAtlas))
	{
		dbg_msg("spinebank", "Unable to load atlas: %s", pFilename);
		delete pAtlas;
		return;
	}

	pAtlas->m_External = 1; // external by default;
	str_copy(pAtlas->m_aName, aBuf, sizeof(pAtlas->m_aName));

	m_lAtlases.add(pAtlas);
}
