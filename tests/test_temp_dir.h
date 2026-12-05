#ifndef TESTS_TEST_TEMP_DIR_H
#define TESTS_TEST_TEMP_DIR_H

#include <base/system.h>
#include <assert.h>
#include <stdlib.h>

inline void MakeTestTempDir(char *pOut, int OutSize, const char *pPrefix, bool Create = true)
{
	const char *pBase = getenv("TMPDIR");
	if(!pBase || !pBase[0])
		pBase = getenv("TEMP");
	if(!pBase || !pBase[0])
		pBase = getenv("TMP");
	if(!pBase || !pBase[0])
		pBase = "/tmp";

	char aNormBase[256];
	str_copy(aNormBase, pBase, sizeof(aNormBase));
	for(int i = 0; aNormBase[i]; i++)
	{
		if(aNormBase[i] == '\\')
			aNormBase[i] = '/';
	}
	int BaseLen = str_length(aNormBase);
	while(BaseLen > 1 && aNormBase[BaseLen - 1] == '/')
		aNormBase[--BaseLen] = 0;

	static int s_Counter = 0;
	str_format(pOut, OutSize, "%s/%s-%lld-%d", aNormBase, pPrefix, (long long)time_get(), ++s_Counter);
	if(Create)
		assert(fs_makedir(pOut) == 0);
}

#endif
