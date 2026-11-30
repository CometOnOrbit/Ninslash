#include "content_package_index.h"

#include "content_package.h"

#include <base/system.h>

#include <algorithm>
#include <string>
#include <vector>

namespace
{
bool Fail(char *pError, int ErrorSize, const char *pText)
{
	if(pError && ErrorSize > 0)
		str_copy(pError, pText, ErrorSize);
	return false;
}

int CollectDirectory(const char *pName, int IsDir, int DirType, void *pUser)
{
	(void)DirType;
	std::vector<std::string> *pvNames = static_cast<std::vector<std::string> *>(pUser);
	if(!IsDir || !pName || pName[0] == '.' || (int)pvNames->size() >= CContentPackageIndex::MAX_ENTRIES)
		return 0;
	pvNames->emplace_back(pName);
	return 0;
}
} // namespace

CContentPackageIndex::CContentPackageIndex() = default;

bool CContentPackageIndex::Scan(const char *pWorkshopRoot, const char *pProtocol, char *pError, int ErrorSize)
{
	m_vEntries.clear();
	if(pError && ErrorSize > 0)
		pError[0] = 0;
	if(!pWorkshopRoot || !pWorkshopRoot[0])
		return Fail(pError, ErrorSize, "invalid content package index root");

	std::vector<std::string> vNames;
	fs_listdir(pWorkshopRoot, CollectDirectory, 0, &vNames);
	std::sort(vNames.begin(), vNames.end(), [](const std::string &a, const std::string &b) {
		return str_comp_filenames(a.c_str(), b.c_str()) < 0;
	});

	m_vEntries.resize(vNames.size());
	for(size_t i = 0; i < vNames.size(); ++i)
	{
		CEntry &Entry = m_vEntries[i];
		mem_zero(&Entry, sizeof(Entry));
		str_copy(Entry.m_aDirectory, vNames[i].c_str(), sizeof(Entry.m_aDirectory));
		str_format(Entry.m_aRoot, sizeof(Entry.m_aRoot), "%s/%s", pWorkshopRoot, Entry.m_aDirectory);
		Entry.m_Valid = ContentPackageValidate(
			Entry.m_aRoot, 0, pProtocol, &Entry.m_Manifest, Entry.m_aError, sizeof(Entry.m_aError));
	}

	const int EntryCount = (int)m_vEntries.size();
	for(int i = 0; i < EntryCount; ++i)
	{
		if(!m_vEntries[i].m_Valid)
			continue;
		for(int j = i + 1; j < EntryCount; ++j)
		{
			if(!m_vEntries[j].m_Valid ||
			   str_comp(m_vEntries[i].m_Manifest.m_aPublishedFileID, m_vEntries[j].m_Manifest.m_aPublishedFileID) != 0)
				continue;
			m_vEntries[i].m_Valid = false;
			m_vEntries[j].m_Valid = false;
			str_copy(m_vEntries[i].m_aError,
					 "duplicate PublishedFileID in local content library",
					 sizeof(m_vEntries[i].m_aError));
			str_copy(m_vEntries[j].m_aError,
					 "duplicate PublishedFileID in local content library",
					 sizeof(m_vEntries[j].m_aError));
		}
	}
	return true;
}

const CContentPackageIndex::CEntry *CContentPackageIndex::Find(const char *pPublishedFileID) const
{
	for(const CEntry &Entry : m_vEntries)
		if(Entry.m_Valid && str_comp(Entry.m_Manifest.m_aPublishedFileID, pPublishedFileID) == 0)
			return &Entry;
	return 0;
}

bool CContentPackageIndex::AddRecursive(CContentCollection *pCollection,
										const char *pPublishedFileID,
										int RequiredContentType,
										char *pError,
										int ErrorSize) const
{
	if(!pCollection || !pPublishedFileID || !pPublishedFileID[0])
		return Fail(pError, ErrorSize, "invalid content package request");
	if(pCollection->FindIndex(pPublishedFileID) >= 0)
		return true;
	const CEntry *pEntry = Find(pPublishedFileID);
	if(!pEntry)
	{
		for(const CEntry &Entry : m_vEntries)
			if(Entry.m_Manifest.m_aPublishedFileID[0] &&
			   str_comp(Entry.m_Manifest.m_aPublishedFileID, pPublishedFileID) == 0)
				return Fail(pError,
							ErrorSize,
							Entry.m_aError[0] ? Entry.m_aError
											  : "requested content package is invalid");
		return Fail(pError, ErrorSize, "requested content is not installed");
	}
	if(RequiredContentType >= 0 && pEntry->m_Manifest.m_ContentType != RequiredContentType)
		return Fail(pError, ErrorSize, "content package has an incompatible content type");
	if(!pCollection->AddManifest(pEntry->m_Manifest, pEntry->m_aRoot, pError, ErrorSize))
		return false;
	for(int i = 0; i < pEntry->m_Manifest.m_DependencyCount; ++i)
		if(!AddRecursive(pCollection,
						 pEntry->m_Manifest.m_aDependencies[i].m_aPublishedFileID,
						 RequiredContentType,
						 pError,
						 ErrorSize))
			return false;
	return true;
}
