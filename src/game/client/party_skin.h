#ifndef GAME_CLIENT_PARTY_SKIN_H
#define GAME_CLIENT_PARTY_SKIN_H

#include <cstdio>
#include <cstdlib>
#include <cstring>

struct CPartySkinDesc
{
	char m_aBody[24];
	char m_aHead[24];
	char m_aTopper[24];
	char m_aEye[24];
	char m_aHand[24];
	char m_aFoot[24];
	int m_ColorBody;
	int m_ColorFeet;
	int m_ColorTopper;
	int m_ColorSkin;
};

inline void InitDefaultPartySkin(CPartySkinDesc *pOut)
{
	if(!pOut)
		return;
	std::memset(pOut, 0, sizeof(*pOut));
	std::snprintf(pOut->m_aBody, sizeof(pOut->m_aBody), "default");
	std::snprintf(pOut->m_aHead, sizeof(pOut->m_aHead), "default");
	std::snprintf(pOut->m_aTopper, sizeof(pOut->m_aTopper), "default");
	std::snprintf(pOut->m_aEye, sizeof(pOut->m_aEye), "default");
	std::snprintf(pOut->m_aHand, sizeof(pOut->m_aHand), "default");
	std::snprintf(pOut->m_aFoot, sizeof(pOut->m_aFoot), "default");
	pOut->m_ColorBody = 0;
	pOut->m_ColorFeet = 0;
	pOut->m_ColorTopper = 65535;
	pOut->m_ColorSkin = 65535;
}

inline void SanitizePartySkinPart(const char *pSrc, char *pDst, int DstSize)
{
	if(!pDst || DstSize <= 0)
		return;
	int Out = 0;
	if(pSrc)
	{
		for(int i = 0; pSrc[i] && Out < DstSize - 1; ++i)
		{
			const unsigned char Ch = (unsigned char)pSrc[i];
			if(Ch < 32 || Ch == '|' || Ch == ';' || Ch == 127)
				continue;
			pDst[Out++] = (char)Ch;
		}
	}
	pDst[Out] = 0;
	if(Out == 0)
		std::snprintf(pDst, (size_t)DstSize, "default");
}

inline int ClampPartySkinColor(int Value)
{
	if(Value < 0)
		return 0;
	if(Value > 0xFFFFFF)
		return 0xFFFFFF;
	return Value;
}

inline bool FormatPartySkinData(const CPartySkinDesc &Desc, char *pOut, int OutSize)
{
	if(!pOut || OutSize <= 0)
		return false;
	char aBody[24], aHead[24], aTopper[24], aEye[24], aHand[24], aFoot[24];
	SanitizePartySkinPart(Desc.m_aBody, aBody, sizeof(aBody));
	SanitizePartySkinPart(Desc.m_aHead, aHead, sizeof(aHead));
	SanitizePartySkinPart(Desc.m_aTopper, aTopper, sizeof(aTopper));
	SanitizePartySkinPart(Desc.m_aEye, aEye, sizeof(aEye));
	SanitizePartySkinPart(Desc.m_aHand, aHand, sizeof(aHand));
	SanitizePartySkinPart(Desc.m_aFoot, aFoot, sizeof(aFoot));
	const int Written = std::snprintf(pOut,
									  (size_t)OutSize,
									  "v1|%s|%s|%s|%s|%s|%s|%X|%X|%X|%X",
									  aBody,
									  aHead,
									  aTopper,
									  aEye,
									  aHand,
									  aFoot,
									  (unsigned)ClampPartySkinColor(Desc.m_ColorBody),
									  (unsigned)ClampPartySkinColor(Desc.m_ColorFeet),
									  (unsigned)ClampPartySkinColor(Desc.m_ColorTopper),
									  (unsigned)ClampPartySkinColor(Desc.m_ColorSkin));
	if(Written < 0 || Written >= OutSize)
	{
		pOut[0] = 0;
		return false;
	}
	return true;
}

inline bool NextPartySkinToken(const char **ppCursor, char *pToken, int TokenSize)
{
	if(!ppCursor || !*ppCursor || !pToken || TokenSize <= 0)
		return false;
	const char *pStart = *ppCursor;
	if(*pStart == 0)
		return false;
	const char *pEnd = pStart;
	while(*pEnd && *pEnd != '|')
		++pEnd;
	const int Len = (int)(pEnd - pStart);
	const int CopyLen = Len < TokenSize - 1 ? Len : TokenSize - 1;
	if(CopyLen > 0)
		std::memcpy(pToken, pStart, (size_t)CopyLen);
	pToken[CopyLen] = 0;
	*ppCursor = (*pEnd == '|') ? (pEnd + 1) : pEnd;
	return true;
}

inline bool ParsePartySkinHex(const char *pToken, int *pOutColor)
{
	if(!pToken || !pToken[0] || !pOutColor)
		return false;
	char *pEnd = 0;
	const unsigned long Val = std::strtoul(pToken, &pEnd, 16);
	if(!pEnd || *pEnd != 0)
		return false;
	*pOutColor = ClampPartySkinColor((int)(Val > 0xFFFFFFul ? 0xFFFFFFul : Val));
	return true;
}

inline bool ParsePartySkinData(const char *pData, CPartySkinDesc *pOut)
{
	if(!pOut)
		return false;
	InitDefaultPartySkin(pOut);
	if(!pData || !pData[0])
		return false;

	const char *pCursor = pData;
	char aVer[8];
	if(!NextPartySkinToken(&pCursor, aVer, sizeof(aVer)) || std::strcmp(aVer, "v1") != 0)
		return false;

	char aRaw[32];
	char *apParts[6] = {pOut->m_aBody, pOut->m_aHead, pOut->m_aTopper, pOut->m_aEye, pOut->m_aHand, pOut->m_aFoot};
	for(int i = 0; i < 6; ++i)
	{
		if(!NextPartySkinToken(&pCursor, aRaw, sizeof(aRaw)))
		{
			InitDefaultPartySkin(pOut);
			return false;
		}
		SanitizePartySkinPart(aRaw, apParts[i], 24);
	}

	int *apColors[4] = {&pOut->m_ColorBody, &pOut->m_ColorFeet, &pOut->m_ColorTopper, &pOut->m_ColorSkin};
	for(int i = 0; i < 4; ++i)
	{
		if(!NextPartySkinToken(&pCursor, aRaw, sizeof(aRaw)) || !ParsePartySkinHex(aRaw, apColors[i]))
		{
			InitDefaultPartySkin(pOut);
			return false;
		}
	}
	return true;
}

inline bool SanitizePartyChatText(const char *pInput, char *pOut, int OutSize)
{
	if(!pOut || OutSize <= 1)
	{
		if(pOut && OutSize > 0)
			pOut[0] = 0;
		return false;
	}
	pOut[0] = 0;
	if(!pInput)
		return false;

	int Out = 0;
	bool PrevSpace = true;
	const unsigned char *pBytes = (const unsigned char *)pInput;
	for(int i = 0; pBytes[i] != 0;)
	{
		const unsigned char b0 = pBytes[i];
		if(b0 < 32 || b0 == 127)
		{
			if((b0 == '\t' || b0 == '\n' || b0 == '\r') && !PrevSpace && Out < OutSize - 1)
			{
				pOut[Out++] = ' ';
				PrevSpace = true;
			}
			++i;
			continue;
		}
		if(b0 == ' ')
		{
			if(!PrevSpace && Out < OutSize - 1)
			{
				pOut[Out++] = ' ';
				PrevSpace = true;
			}
			++i;
			continue;
		}

		int SeqLen = 1;
		if((b0 & 0x80) == 0)
			SeqLen = 1;
		else if((b0 & 0xE0) == 0xC0)
			SeqLen = 2;
		else if((b0 & 0xF0) == 0xE0)
			SeqLen = 3;
		else if((b0 & 0xF8) == 0xF0)
			SeqLen = 4;
		else
		{
			++i;
			continue;
		}

		bool ValidUtf8 = true;
		for(int k = 1; k < SeqLen; ++k)
		{
			if((pBytes[i + k] & 0xC0) != 0x80)
			{
				ValidUtf8 = false;
				break;
			}
		}
		if(!ValidUtf8)
		{
			++i;
			continue;
		}
		if(Out + SeqLen >= OutSize)
			break;
		for(int k = 0; k < SeqLen; ++k)
			pOut[Out++] = (char)pBytes[i + k];
		PrevSpace = false;
		i += SeqLen;
	}

	while(Out > 0 && pOut[Out - 1] == ' ')
		--Out;
	pOut[Out] = 0;
	return Out > 0;
}

#endif
