#ifndef ENGINE_SHARED_CONTENT_PACKAGE_INDEX_H
#define ENGINE_SHARED_CONTENT_PACKAGE_INDEX_H

#include "content_collection.h"
#include "content_manifest.h"

#include <vector>

class CContentPackageIndex
{
  public:
	enum
	{
		MAX_ENTRIES = 256
	};
	struct CEntry
	{
		CContentManifest m_Manifest;
		char m_aDirectory[256];
		char m_aRoot[1024];
		char m_aError[256];
		bool m_Valid;
	};

  private:
	std::vector<CEntry> m_vEntries;

  public:
	CContentPackageIndex();
	bool Scan(const char *pWorkshopRoot, const char *pProtocol, char *pError, int ErrorSize);
	int Count() const { return (int)m_vEntries.size(); }
	const CEntry *Get(int Index) const { return Index >= 0 && Index < (int)m_vEntries.size() ? &m_vEntries[Index] : 0; }
	const CEntry *Find(const char *pPublishedFileID) const;
	bool AddRecursive(CContentCollection *pCollection,
					  const char *pPublishedFileID,
					  int RequiredContentType,
					  char *pError,
					  int ErrorSize) const;
};

#endif
