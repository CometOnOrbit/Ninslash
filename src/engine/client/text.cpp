

#include <cstdint>
#include <base/system.h>
#include <base/math.h>
#include <engine/graphics.h>
#include <engine/textrender.h>

#ifdef CONF_FAMILY_WINDOWS
#include <windows.h>
#endif

// ft2 texture
#include <ft2build.h>
#include FT_FREETYPE_H
#include FT_STROKER_H

// TODO: Refactor: clean this up
enum
{
	MAX_CHARACTERS = 64,
	CHAR_HASH_SIZE = 8192, // power of two, >= 2 * MAX_CHARACTERS * MAX_CHARACTERS
	CHAR_HASH_MASK = CHAR_HASH_SIZE - 1,
};

static int aFontSizes[] = {8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 36, 64};
#define NUM_FONT_SIZES (sizeof(aFontSizes) / sizeof(int))

class CFont;

struct CFontChar
{
	int m_ID;
	CFont *m_pGlyphFont;

	// these values are scaled to the pFont size
	// width * font_size == real_size
	float m_Width;
	float m_Height;
	float m_OffsetX;
	float m_OffsetY;
	float m_AdvanceX;

	float m_aUvs[4];
	uint64_t m_TouchSeq;
	int64 m_UploadTime;
};

struct CFontSizeData
{
	int m_FontSize;
	FT_Face *m_pFace;

	int m_aTextures[2];
	int m_TextureWidth;
	int m_TextureHeight;

	int m_NumXChars;
	int m_NumYChars;

	int m_CharMaxWidth;
	int m_CharMaxHeight;

	CFontChar m_aCharacters[MAX_CHARACTERS * MAX_CHARACTERS];
	int m_aHashKeys[CHAR_HASH_SIZE];
	short m_aHashSlots[CHAR_HASH_SIZE];

	int m_CurrentCharacter;

	void ClearHash()
	{
		for(int i = 0; i < CHAR_HASH_SIZE; i++)
		{
			m_aHashKeys[i] = -1;
			m_aHashSlots[i] = -1;
		}
	}

	int FindSlot(int Chr) const
	{
		unsigned Idx = ((unsigned)Chr * 2654435761u) & CHAR_HASH_MASK;
		for(int Probe = 0; Probe < CHAR_HASH_SIZE; Probe++)
		{
			const int Key = m_aHashKeys[Idx];
			if(Key == Chr)
				return m_aHashSlots[Idx];
			if(Key == -1)
				return -1;
			Idx = (Idx + 1) & CHAR_HASH_MASK;
		}
		return -1;
	}

	void InsertSlot(int Chr, short SlotID)
	{
		unsigned Idx = ((unsigned)Chr * 2654435761u) & CHAR_HASH_MASK;
		int Tombstone = -1;
		for(int Probe = 0; Probe < CHAR_HASH_SIZE; Probe++)
		{
			const int Key = m_aHashKeys[Idx];
			if(Key == Chr)
			{
				m_aHashSlots[Idx] = SlotID;
				return;
			}
			if(Key == -2 && Tombstone == -1)
				Tombstone = (int)Idx;
			if(Key == -1)
			{
				const int Target = (Tombstone != -1) ? Tombstone : (int)Idx;
				m_aHashKeys[Target] = Chr;
				m_aHashSlots[Target] = SlotID;
				return;
			}
			Idx = (Idx + 1) & CHAR_HASH_MASK;
		}
		if(Tombstone != -1)
		{
			m_aHashKeys[Tombstone] = Chr;
			m_aHashSlots[Tombstone] = SlotID;
		}
	}

	void EraseSlot(int Chr)
	{
		if(Chr < 0)
			return;
		unsigned Idx = ((unsigned)Chr * 2654435761u) & CHAR_HASH_MASK;
		for(int Probe = 0; Probe < CHAR_HASH_SIZE; Probe++)
		{
			const int Key = m_aHashKeys[Idx];
			if(Key == Chr)
			{
				m_aHashKeys[Idx] = -2;
				m_aHashSlots[Idx] = -1;
				return;
			}
			if(Key == -1)
				return;
			Idx = (Idx + 1) & CHAR_HASH_MASK;
		}
	}
};

class CFont
{
  public:
	char m_aFilename[512];
	FT_Face m_FtFace;
	CFontSizeData m_aSizes[NUM_FONT_SIZES];
};

class CTextRender : public IEngineTextRender
{
	IGraphics *m_pGraphics;
	IGraphics *Graphics() { return m_pGraphics; }

	static bool IsCjk(int Chr)
	{
		return (Chr >= 0x2e80 && Chr <= 0x9fff) || (Chr >= 0xf900 && Chr <= 0xfaff) ||
			   (Chr >= 0x3040 && Chr <= 0x30ff) || (Chr >= 0xac00 && Chr <= 0xd7af) ||
			   (Chr >= 0x20000 && Chr <= 0x3134f);
	}

	static bool IsOpeningPunctuation(int Chr)
	{
		return Chr == '(' || Chr == '[' || Chr == '{' || Chr == '<' || Chr == 0x2018 || Chr == 0x201c ||
			   Chr == 0x3008 || Chr == 0x300a || Chr == 0x300c || Chr == 0x300e || Chr == 0x3010 || Chr == 0x3014 ||
			   Chr == 0x3016 || Chr == 0x3018 || Chr == 0x301a || Chr == 0xff08 || Chr == 0xff3b || Chr == 0xff5b;
	}

	static bool IsClosingPunctuation(int Chr)
	{
		return Chr == ')' || Chr == ']' || Chr == '}' || Chr == '>' || Chr == ',' || Chr == '.' || Chr == '!' ||
			   Chr == '?' || Chr == ':' || Chr == ';' || Chr == 0x2019 || Chr == 0x201d || Chr == 0x3001 ||
			   Chr == 0x3002 || Chr == 0x3009 || Chr == 0x300b || Chr == 0x300d || Chr == 0x300f || Chr == 0x3011 ||
			   Chr == 0x3015 || Chr == 0x3017 || Chr == 0x3019 || Chr == 0x301b || Chr == 0xff01 || Chr == 0xff09 ||
			   Chr == 0xff0c || Chr == 0xff0e || Chr == 0xff1a || Chr == 0xff1b || Chr == 0xff1f || Chr == 0xff3d ||
			   Chr == 0xff5d;
	}

	static bool IsBreakSpace(int Chr) { return Chr == ' ' || Chr == '\t' || Chr == 0x3000; }

	static bool IsLatinWordCharacter(int Chr)
	{
		return (Chr >= '0' && Chr <= '9') || (Chr >= 'A' && Chr <= 'Z') || (Chr >= 'a' && Chr <= 'z') ||
			   (Chr >= 0x00c0 && Chr <= 0x02af);
	}

	static bool IsInternalWordPunctuation(int Chr)
	{
		return Chr == '\'' || Chr == 0x2019 || Chr == '-' || Chr == '_' || Chr == '.' || Chr == ',' || Chr == ':' ||
			   Chr == ';' || Chr == '/' || Chr == '\\' || Chr == '@' || Chr == '#' || Chr == '%' || Chr == '&' ||
			   Chr == '=' || Chr == '+' || Chr == '?' || Chr == '~';
	}

	static bool IsLatinWordToken(int Chr) { return IsLatinWordCharacter(Chr) || IsInternalWordPunctuation(Chr); }

	static bool CanBreakBetween(int Left, int Right)
	{
		if(Left == '\n' || IsBreakSpace(Left))
			return true;
		if(IsOpeningPunctuation(Left) || IsClosingPunctuation(Right))
			return false;
		// Keep Latin words, numbers, decimals and URL-like punctuation in one
		// run. Over-wide runs are split by decoded code point later.
		if(IsLatinWordToken(Left) && IsLatinWordToken(Right))
			return false;
		return IsCjk(Left) || IsCjk(Right) || IsClosingPunctuation(Left) || IsOpeningPunctuation(Right);
	}

	// Return a UTF-8-safe run ending at the next legal line-break opportunity.
	static int TextRunLength(const char *pText, const char *pEnd)
	{
		if(pText >= pEnd)
			return 0;
		const char *p = pText;
		int Left = str_utf8_decode(&p);
		if(Left == '\n')
			return p - pText;
		while(p < pEnd)
		{
			const char *pNext = p;
			int Right = str_utf8_decode(&pNext);
			if(CanBreakBetween(Left, Right))
				return p - pText;
			Left = Right;
			p = pNext;
		}
		return pEnd - pText;
	}

	static int Utf8BytesForCharacters(const char *pText, const char *pEnd, int Characters)
	{
		const char *p = pText;
		while(p < pEnd && Characters-- > 0)
			str_utf8_decode(&p);
		return p - pText;
	}

	float m_TextR;
	float m_TextG;
	float m_TextB;
	float m_TextA;

	float m_TextOutlineR;
	float m_TextOutlineG;
	float m_TextOutlineB;
	float m_TextOutlineA;

	// int m_FontTextureFormat;

	CFont *m_pDefaultFont;
	CFont *m_pActiveCallbackFont;
	CFont *m_pCallbackFonts[32];
	char m_aCallbackFont[512];
	int m_CallbackFontNum;
	uint64_t m_TouchCounter;

	FT_Library m_FTLibrary;

	void RefreshActiveCallbackFont()
	{
		m_pActiveCallbackFont = 0;
		if(!m_aCallbackFont[0])
			return;
		for(int i = 0; i < m_CallbackFontNum; i++)
		{
			if(m_pCallbackFonts[i] && m_pCallbackFonts[i]->m_FtFace &&
			   m_pCallbackFonts[i]->m_FtFace->family_name &&
			   str_comp(m_aCallbackFont, m_pCallbackFonts[i]->m_FtFace->family_name) == 0)
			{
				m_pActiveCallbackFont = m_pCallbackFonts[i];
			}
		}
	}

	int GetFontSizeIndex(int Pixelsize)
	{
		for(unsigned i = 0; i < NUM_FONT_SIZES; i++)
		{
			if(aFontSizes[i] >= Pixelsize)
				return i;
		}

		return NUM_FONT_SIZES - 1;
	}

	void Grow(unsigned char *pIn, unsigned char *pOut, int w, int h)
	{
		for(int y = 0; y < h; y++)
			for(int x = 0; x < w; x++)
			{
				int c = pIn[y * w + x];

				for(int sy = -1; sy <= 1; sy++)
					for(int sx = -1; sx <= 1; sx++)
					{
						int GetX = x + sx;
						int GetY = y + sy;
						if(GetX >= 0 && GetY >= 0 && GetX < w && GetY < h)
						{
							int Index = GetY * w + GetX;
							if(pIn[Index] > c)
								c = pIn[Index];
						}
					}

				pOut[y * w + x] = c;
			}
	}

	void InitTexture(CFontSizeData *pSizeData, int CharWidth, int CharHeight, int Xchars, int Ychars)
	{
		static int FontMemoryUsage = 0;
		int Width = CharWidth * Xchars;
		int Height = CharHeight * Ychars;
		void *pMem = mem_alloc(Width * Height, 1);
		mem_zero(pMem, Width * Height);

		for(int i = 0; i < 2; i++)
		{
			if(pSizeData->m_aTextures[i] != 0)
			{
				Graphics()->UnloadTexture(pSizeData->m_aTextures[i]);
				FontMemoryUsage -= pSizeData->m_TextureWidth * pSizeData->m_TextureHeight;
				pSizeData->m_aTextures[i] = 0;
			}

			pSizeData->m_aTextures[i] = Graphics()->LoadTextureRaw(
				Width, Height, CImageInfo::FORMAT_ALPHA, pMem, CImageInfo::FORMAT_ALPHA, IGraphics::TEXLOAD_NOMIPMAPS);
			FontMemoryUsage += Width * Height;
		}

		pSizeData->m_NumXChars = Xchars;
		pSizeData->m_NumYChars = Ychars;
		pSizeData->m_TextureWidth = Width;
		pSizeData->m_TextureHeight = Height;
		pSizeData->m_CurrentCharacter = 0;
		pSizeData->ClearHash();

		dbg_msg("", "pFont memory usage: %d", FontMemoryUsage);

		mem_free(pMem);
	}

	int AdjustOutlineThicknessToFontSize(int OutlineThickness, int FontSize)
	{
		if(FontSize > 36)
			OutlineThickness *= 4;
		else if(FontSize >= 18)
			OutlineThickness *= 2;
		return OutlineThickness;
	}

	void IncreaseTextureSize(CFontSizeData *pSizeData)
	{
		if(pSizeData->m_TextureWidth < pSizeData->m_TextureHeight)
			pSizeData->m_NumXChars <<= 1;
		else
			pSizeData->m_NumYChars <<= 1;
		InitTexture(pSizeData,
					pSizeData->m_CharMaxWidth,
					pSizeData->m_CharMaxHeight,
					pSizeData->m_NumXChars,
					pSizeData->m_NumYChars);
	}

	// TODO: Refactor: move this into a pFont class
	void InitIndex(CFont *pFont, int Index)
	{
		CFontSizeData *pSizeData = &pFont->m_aSizes[Index];

		pSizeData->m_FontSize = aFontSizes[Index];
		FT_Set_Pixel_Sizes(pFont->m_FtFace, 0, pSizeData->m_FontSize);

		int OutlineThickness = AdjustOutlineThicknessToFontSize(1, pSizeData->m_FontSize);

		{
			unsigned GlyphIndex;
			int MaxH = 0;
			int MaxW = 0;

			int Charcode = FT_Get_First_Char(pFont->m_FtFace, &GlyphIndex);
			while(GlyphIndex != 0)
			{
				// do stuff
				FT_Load_Glyph(pFont->m_FtFace, GlyphIndex, FT_LOAD_DEFAULT);

				if(pFont->m_FtFace->glyph->metrics.width > MaxW)
					MaxW = pFont->m_FtFace->glyph->metrics.width; // ignore_convention
				if(pFont->m_FtFace->glyph->metrics.height > MaxH)
					MaxH = pFont->m_FtFace->glyph->metrics.height; // ignore_convention
				Charcode = FT_Get_Next_Char(pFont->m_FtFace, Charcode, &GlyphIndex);
			}

			MaxW = (MaxW >> 6) + 2 + OutlineThickness * 2;
			MaxH = (MaxH >> 6) + 2 + OutlineThickness * 2;

			for(pSizeData->m_CharMaxWidth = 1; pSizeData->m_CharMaxWidth < MaxW; pSizeData->m_CharMaxWidth <<= 1)
				;
			for(pSizeData->m_CharMaxHeight = 1; pSizeData->m_CharMaxHeight < MaxH; pSizeData->m_CharMaxHeight <<= 1)
				;
		}

		// dbg_msg("pFont", "init size %d, texture size %d %d", pFont->sizes[index].font_size, w, h);
		// FT_New_Face(m_FTLibrary, "data/fonts/vera.ttf", 0, &pFont->ft_face);
		InitTexture(pSizeData, pSizeData->m_CharMaxWidth, pSizeData->m_CharMaxHeight, 8, 8);
	}

	CFontSizeData *GetSize(CFont *pFont, int Pixelsize)
	{
		int Index = GetFontSizeIndex(Pixelsize);
		if(pFont->m_aSizes[Index].m_FontSize != aFontSizes[Index])
			InitIndex(pFont, Index);
		return &pFont->m_aSizes[Index];
	}

	void UploadGlyph(CFontSizeData *pSizeData, int Texnum, int SlotID, int Chr, const void *pData)
	{
		int x = (SlotID % pSizeData->m_NumXChars) * (pSizeData->m_TextureWidth / pSizeData->m_NumXChars);
		int y = (SlotID / pSizeData->m_NumXChars) * (pSizeData->m_TextureHeight / pSizeData->m_NumYChars);

		Graphics()->LoadTextureRawSub(pSizeData->m_aTextures[Texnum],
									  x,
									  y,
									  pSizeData->m_TextureWidth / pSizeData->m_NumXChars,
									  pSizeData->m_TextureHeight / pSizeData->m_NumYChars,
									  CImageInfo::FORMAT_ALPHA,
									  pData);
		/*
		glBindTexture(GL_TEXTURE_2D, pSizeData->m_aTextures[Texnum]);
		glTexSubImage2D(GL_TEXTURE_2D, 0, x, y,
			pSizeData->m_TextureWidth/pSizeData->m_NumXChars,
			pSizeData->m_TextureHeight/pSizeData->m_NumYChars,
			m_FontTextureFormat, GL_UNSIGNED_BYTE, pData);*/
	}

	// 32k of data used for rendering glyphs
	unsigned char ms_aGlyphData[(1024 / 8) * (1024 / 8)];
	unsigned char ms_aGlyphDataOutlined[(1024 / 8) * (1024 / 8)];

	int GetSlot(CFontSizeData *pSizeData)
	{
		int CharCount = pSizeData->m_NumXChars * pSizeData->m_NumYChars;
		if(pSizeData->m_CurrentCharacter < CharCount)
		{
			int i = pSizeData->m_CurrentCharacter;
			pSizeData->m_CurrentCharacter++;
			return i;
		}

		// kick out the oldest
		{
			int Oldest = 0;
			for(int i = 1; i < CharCount; i++)
			{
				if(pSizeData->m_aCharacters[i].m_TouchSeq < pSizeData->m_aCharacters[Oldest].m_TouchSeq)
					Oldest = i;
			}

			if(time_get() - pSizeData->m_aCharacters[Oldest].m_UploadTime < time_freq() &&
			   (pSizeData->m_NumXChars < MAX_CHARACTERS || pSizeData->m_NumYChars < MAX_CHARACTERS))
			{
				IncreaseTextureSize(pSizeData);
				return GetSlot(pSizeData);
			}

			pSizeData->EraseSlot(pSizeData->m_aCharacters[Oldest].m_ID);
			return Oldest;
		}
	}

	int RenderGlyph(CFont *pFont, CFontSizeData *pSizeData, int Chr)
	{
		FT_Bitmap *pBitmap;
		int SlotID = 0;
		int SlotW = pSizeData->m_TextureWidth / pSizeData->m_NumXChars;
		int SlotH = pSizeData->m_TextureHeight / pSizeData->m_NumYChars;
		int SlotSize = SlotW * SlotH;
		int x = 1;
		int y = 1;
		int px, py;

		FT_Set_Pixel_Sizes(pFont->m_FtFace, 0, pSizeData->m_FontSize);

		if(FT_Load_Char(pFont->m_FtFace, Chr, FT_LOAD_RENDER | FT_LOAD_NO_BITMAP))
		{
			dbg_msg("pFont", "error loading glyph %d", Chr);
			return -1;
		}

		pBitmap = &pFont->m_FtFace->glyph->bitmap; // ignore_convention

		// fetch slot
		SlotID = GetSlot(pSizeData);
		if(SlotID < 0)
			return -1;

		// GetSlot may grow the atlas texture, so re-read dimensions after GetSlot.
		SlotW = pSizeData->m_TextureWidth / pSizeData->m_NumXChars;
		SlotH = pSizeData->m_TextureHeight / pSizeData->m_NumYChars;
		SlotSize = SlotW * SlotH;

		// adjust spacing
		int OutlineThickness = AdjustOutlineThicknessToFontSize(1, pSizeData->m_FontSize);
		x += OutlineThickness;
		y += OutlineThickness;

		// prepare glyph data
		mem_zero(ms_aGlyphData, SlotSize);

		if(pBitmap->pixel_mode == FT_PIXEL_MODE_GRAY) // ignore_convention
		{
			for(py = 0; (unsigned int)py < pBitmap->rows; py++)		 // ignore_convention
				for(px = 0; (unsigned int)px < pBitmap->width; px++) // ignore_convention
					ms_aGlyphData[(py + y) * SlotW + px + x] =
						pBitmap->buffer[py * pBitmap->pitch + px]; // ignore_convention
		}
		else if(pBitmap->pixel_mode == FT_PIXEL_MODE_MONO) // ignore_convention
		{
			for(py = 0; (unsigned int)py < pBitmap->rows; py++)		 // ignore_convention
				for(px = 0; (unsigned int)px < pBitmap->width; px++) // ignore_convention
				{
					if(pBitmap->buffer[py * pBitmap->pitch + px / 8] & (1 << (7 - (px % 8)))) // ignore_convention
						ms_aGlyphData[(py + y) * SlotW + px + x] = 255;
				}
		}

		// upload the glyph
		UploadGlyph(pSizeData, 0, SlotID, Chr, ms_aGlyphData);

		if(OutlineThickness == 1)
		{
			Grow(ms_aGlyphData, ms_aGlyphDataOutlined, SlotW, SlotH);
			UploadGlyph(pSizeData, 1, SlotID, Chr, ms_aGlyphDataOutlined);
		}
		else
		{
			for(int i = OutlineThickness; i > 0; i -= 2)
			{
				Grow(ms_aGlyphData, ms_aGlyphDataOutlined, SlotW, SlotH);
				Grow(ms_aGlyphDataOutlined, ms_aGlyphData, SlotW, SlotH);
			}
			UploadGlyph(pSizeData, 1, SlotID, Chr, ms_aGlyphData);
		}

		// set char info
		{
			CFontChar *pFontchr = &pSizeData->m_aCharacters[SlotID];
			float Scale = 1.0f / pSizeData->m_FontSize;
			float Uscale = 1.0f / pSizeData->m_TextureWidth;
			float Vscale = 1.0f / pSizeData->m_TextureHeight;
			int Height = pBitmap->rows + OutlineThickness * 2 + 2; // ignore_convention
			int Width = pBitmap->width + OutlineThickness * 2 + 2; // ignore_convention

			pFontchr->m_ID = Chr;
			pFontchr->m_pGlyphFont = pFont;
			pFontchr->m_Height = Height * Scale;
			pFontchr->m_Width = Width * Scale;
			pFontchr->m_OffsetX = (pFont->m_FtFace->glyph->bitmap_left - 1) * Scale; // ignore_convention
			pFontchr->m_OffsetY =
				(pSizeData->m_FontSize - pFont->m_FtFace->glyph->bitmap_top) * Scale; // ignore_convention
			pFontchr->m_AdvanceX = (pFont->m_FtFace->glyph->advance.x >> 6) * Scale;  // ignore_convention

			pFontchr->m_aUvs[0] = (SlotID % pSizeData->m_NumXChars) / (float)(pSizeData->m_NumXChars);
			pFontchr->m_aUvs[1] = (SlotID / pSizeData->m_NumXChars) / (float)(pSizeData->m_NumYChars);
			pFontchr->m_aUvs[2] = pFontchr->m_aUvs[0] + Width * Uscale;
			pFontchr->m_aUvs[3] = pFontchr->m_aUvs[1] + Height * Vscale;
			pFontchr->m_UploadTime = time_get();
			pSizeData->InsertSlot(Chr, (short)SlotID);
		}

		return SlotID;
	}

	CFontChar *GetChar(CFont *pFont, CFontSizeData *pSizeData, int Chr)
	{
		if(Chr < 0)
			return 0;

		const int CachedSlot = pSizeData->FindSlot(Chr);
		if(CachedSlot >= 0)
		{
			CFontChar *pFontchr = &pSizeData->m_aCharacters[CachedSlot];
			pFontchr->m_TouchSeq = ++m_TouchCounter;
			return pFontchr;
		}

		if(!FT_Get_Char_Index(pFont->m_FtFace, (FT_ULong)Chr))
		{
			if(!m_pActiveCallbackFont || !FT_Get_Char_Index(m_pActiveCallbackFont->m_FtFace, (FT_ULong)Chr))
				return 0;
			pFont = m_pActiveCallbackFont;
		}

		int Index = RenderGlyph(pFont, pSizeData, Chr);
		if(Index < 0)
			return 0;

		CFontChar *pFontchr = &pSizeData->m_aCharacters[Index];
		pFontchr->m_TouchSeq = ++m_TouchCounter;
		return pFontchr;
	}

	// must only be called from the rendering function as the pFont must be set to the correct size
	void RenderSetup(CFont *pFont, int size) { FT_Set_Pixel_Sizes(pFont->m_FtFace, 0, size); }

	float Kerning(CFont *pFont, int Left, int Right)
	{
		if(!pFont || !pFont->m_FtFace || !FT_HAS_KERNING(pFont->m_FtFace) || Left <= 0 || Right <= 0)
			return 0.0f;
		FT_Vector Kerning = {0, 0};
		FT_Get_Kerning(pFont->m_FtFace, Left, Right, FT_KERNING_DEFAULT, &Kerning);
		return (Kerning.x >> 6);
	}

  public:
	CTextRender()
	{
		m_pGraphics = 0;
		m_FTLibrary = 0;

		m_TextR = 1.0f;
		m_TextG = 1.0f;
		m_TextB = 1.0f;
		m_TextA = 1.0f;
		m_TextOutlineR = 0.0f;
		m_TextOutlineG = 0.0f;
		m_TextOutlineB = 0.0f;
		m_TextOutlineA = 0.3f;

		m_pDefaultFont = 0;
		m_pActiveCallbackFont = 0;
		m_aCallbackFont[0] = 0;
		m_CallbackFontNum = 0;
		m_TouchCounter = 0;

		mem_zero(m_pCallbackFonts, sizeof(m_pCallbackFonts));
	}

	virtual ~CTextRender()
	{
		for(int i = 0; i < m_CallbackFontNum; i++)
		{
			if(m_pCallbackFonts[i])
			{
				if(m_pCallbackFonts[i]->m_FtFace)
					FT_Done_Face(m_pCallbackFonts[i]->m_FtFace);
				mem_free(m_pCallbackFonts[i]);
				m_pCallbackFonts[i] = 0;
			}
		}
		m_CallbackFontNum = 0;
		m_pActiveCallbackFont = 0;
		if(m_FTLibrary)
		{
			FT_Done_FreeType(m_FTLibrary);
			m_FTLibrary = 0;
		}
	}

	virtual int Init()
	{
		m_pGraphics = Kernel()->RequestInterface<IGraphics>();
		const FT_Error Error = FT_Init_FreeType(&m_FTLibrary);
		if(Error)
		{
			dbg_msg("startup", "FreeType initialization failed with error %d", (int)Error);
			return -1;
		}
		dbg_msg("startup", "FreeType initialized successfully");
		return 0;
	}

	virtual CFont *LoadFont(const char *pFilename)
	{
		CFont *pFont = (CFont *)mem_alloc(sizeof(CFont), 1);

		mem_zero(pFont, sizeof(*pFont));
		str_copy(pFont->m_aFilename, pFilename, sizeof(pFont->m_aFilename));

		if(FT_New_Face(m_FTLibrary, pFont->m_aFilename, 0, &pFont->m_FtFace))
		{
			mem_free(pFont);
			return 0;
		}

		for(unsigned i = 0; i < NUM_FONT_SIZES; i++)
			pFont->m_aSizes[i].m_FontSize = -1;

		dbg_msg("textrender", "loaded pFont from '%s'", pFilename);
		return pFont;
	};

	virtual bool LoadCallbackFont(const char *pFilename)
	{
		FT_Face ProbeFace = 0;
		if(FT_New_Face(m_FTLibrary, pFilename, 0, &ProbeFace))
			return false;

		int FaceNum = ProbeFace->num_faces;
		FT_Done_Face(ProbeFace);

		for(int i = 0; i < m_CallbackFontNum; i++)
		{
			if(m_pCallbackFonts[i])
			{
				DestroyFont(m_pCallbackFonts[i]);
				m_pCallbackFonts[i] = 0;
			}
		}
		m_CallbackFontNum = 0;

		int Index = 0;
		for(int i = 0; i < FaceNum && Index < 32; i++)
		{
			CFont *pFont = (CFont *)mem_alloc(sizeof(CFont), 1);
			mem_zero(pFont, sizeof(*pFont));
			str_copy(pFont->m_aFilename, pFilename, sizeof(pFont->m_aFilename));
			if(FT_New_Face(m_FTLibrary, pFont->m_aFilename, i, &pFont->m_FtFace))
			{
				mem_free(pFont);
				continue;
			}

			for(unsigned j = 0; j < NUM_FONT_SIZES; j++)
				pFont->m_aSizes[j].m_FontSize = -1;

			m_pCallbackFonts[Index] = pFont;
			Index++;

			dbg_msg("textrender", "loaded callback font '%s' from '%s'", pFont->m_FtFace->family_name, pFilename);
		}

		m_CallbackFontNum = Index;
		RefreshActiveCallbackFont();

		return Index > 0;
	};

	virtual void DestroyFont(CFont *pFont)
	{
		if(!pFont)
			return;
		if(m_pGraphics)
		{
			for(unsigned i = 0; i < NUM_FONT_SIZES; i++)
			{
				for(int t = 0; t < 2; t++)
				{
					if(pFont->m_aSizes[i].m_aTextures[t] != 0)
					{
						Graphics()->UnloadTexture(pFont->m_aSizes[i].m_aTextures[t]);
						pFont->m_aSizes[i].m_aTextures[t] = 0;
					}
				}
			}
		}
		if(pFont->m_FtFace)
		{
			FT_Done_Face(pFont->m_FtFace);
			pFont->m_FtFace = 0;
		}
		if(m_pDefaultFont == pFont)
			m_pDefaultFont = 0;
		mem_free(pFont);
	}

	virtual void SetDefaultFont(CFont *pFont)
	{
		dbg_msg("textrender", "default pFont set %p", pFont);
		m_pDefaultFont = pFont;
	}

	virtual void SetCallbackFont(const char *pFontname)
	{
		dbg_msg("textrender", "callback pFont set '%s'", pFontname);
		CFont *pPrevCallback = m_pActiveCallbackFont;
		str_copy(m_aCallbackFont, pFontname, sizeof(m_aCallbackFont));
		RefreshActiveCallbackFont();
		if(pPrevCallback != m_pActiveCallbackFont && m_pDefaultFont)
		{
			for(unsigned s = 0; s < NUM_FONT_SIZES; ++s)
			{
				CFontSizeData *pSizeData = &m_pDefaultFont->m_aSizes[s];
				if(pSizeData->m_FontSize <= 0)
					continue;
				for(int i = 0; i < pSizeData->m_CurrentCharacter; ++i)
				{
					CFontChar &Chr = pSizeData->m_aCharacters[i];
					if(Chr.m_pGlyphFont != m_pDefaultFont && Chr.m_ID >= 0)
					{
						pSizeData->EraseSlot(Chr.m_ID);
						Chr.m_ID = -1;
						Chr.m_TouchSeq = 0;
						Chr.m_UploadTime = 0;
					}
				}
			}
		}
	}

	virtual void SetCursor(CTextCursor *pCursor, float x, float y, float FontSize, int Flags)
	{
		mem_zero(pCursor, sizeof(*pCursor));
		pCursor->m_FontSize = FontSize;
		pCursor->m_StartX = x;
		pCursor->m_StartY = y;
		pCursor->m_X = x;
		pCursor->m_Y = y;
		pCursor->m_LineCount = 1;
		pCursor->m_LineWidth = -1;
		pCursor->m_Flags = Flags;
		pCursor->m_CharCount = 0;
	}

	virtual void Text(void *pFontSetV, float x, float y, float Size, const char *pText, int MaxWidth)
	{
		CTextCursor Cursor;
		SetCursor(&Cursor, x, y, Size, TEXTFLAG_RENDER);
		Cursor.m_LineWidth = MaxWidth;
		TextEx(&Cursor, pText, -1);
	}

	virtual float TextWidth(void *pFontSetV, float Size, const char *pText, int Length)
	{
		CTextCursor Cursor;
		SetCursor(&Cursor, 0, 0, Size, 0);
		TextEx(&Cursor, pText, Length);
		return Cursor.m_X;
	}

	virtual int TextLineCount(void *pFontSetV, float Size, const char *pText, float LineWidth)
	{
		CTextCursor Cursor;
		SetCursor(&Cursor, 0, 0, Size, 0);
		Cursor.m_LineWidth = LineWidth;
		TextEx(&Cursor, pText, -1);
		return Cursor.m_LineCount;
	}

	virtual void TextColor(float r, float g, float b, float a)
	{
		m_TextR = r;
		m_TextG = g;
		m_TextB = b;
		m_TextA = a;
	}

	virtual void TextOutlineColor(float r, float g, float b, float a)
	{
		m_TextOutlineR = r;
		m_TextOutlineG = g;
		m_TextOutlineB = b;
		m_TextOutlineA = a;
	}

	virtual void TextEx(CTextCursor *pCursor, const char *pText, int Length)
	{
		CFont *pFont = pCursor->m_pFont;
		CFontSizeData *pSizeData = 0;

		// dbg_msg("textrender", "rendering text '%s'", text);

		float ScreenX0, ScreenY0, ScreenX1, ScreenY1;
		float FakeToScreenX, FakeToScreenY;
		int ActualX, ActualY;

		int ActualSize;
		int i;
		int GotNewLine = 0;
		float DrawX = 0.0f, DrawY = 0.0f;
		int LineCount = 0;
		float CursorX, CursorY;

		float Size = pCursor->m_FontSize;
		const float WidthTolerance = 0.001f;

		// to correct coords, convert to screen coords, round, and convert back
		Graphics()->GetScreen(&ScreenX0, &ScreenY0, &ScreenX1, &ScreenY1);

		FakeToScreenX = (Graphics()->ScreenWidth() / (ScreenX1 - ScreenX0));
		FakeToScreenY = (Graphics()->ScreenHeight() / (ScreenY1 - ScreenY0));
		ActualX = (int)(pCursor->m_X * FakeToScreenX);
		ActualY = (int)(pCursor->m_Y * FakeToScreenY);

		CursorX = ActualX / FakeToScreenX;
		CursorY = ActualY / FakeToScreenY;

		// same with size
		ActualSize = (int)(Size * FakeToScreenY);
		Size = ActualSize / FakeToScreenY;

		// fetch pFont data
		if(!pFont)
			pFont = m_pDefaultFont;

		if(!pFont)
			return;

		pSizeData = GetSize(pFont, ActualSize);
		RenderSetup(pFont, ActualSize);

		float Scale = 1 / pSizeData->m_FontSize;

		// set length
		if(Length < 0)
			Length = str_length(pText);

		// if we don't want to render, we can just skip the first outline pass
		i = 1;
		if(pCursor->m_Flags & TEXTFLAG_RENDER)
			i = 0;

		const int InitialCharCount = pCursor->m_CharCount;
		for(; i < 2; i++)
		{
			const char *pCurrent = (char *)pText;
			const char *pEnd = pCurrent + Length;
			DrawX = CursorX;
			DrawY = CursorY;
			LineCount = pCursor->m_LineCount;
			pCursor->m_CharCount = InitialCharCount;

			if(pCursor->m_Flags & TEXTFLAG_RENDER)
			{
				// TODO: Make this better
				if(i == 0)
					Graphics()->TextureSet(pSizeData->m_aTextures[1]);
				else
					Graphics()->TextureSet(pSizeData->m_aTextures[0]);

				Graphics()->QuadsBegin();
				if(i == 0)
					Graphics()->SetColor(m_TextOutlineR, m_TextOutlineG, m_TextOutlineB, m_TextOutlineA * m_TextA);
				else
					Graphics()->SetColor(m_TextR, m_TextG, m_TextB, m_TextA);
			}

			while(pCurrent < pEnd && (pCursor->m_MaxLines < 1 || LineCount <= pCursor->m_MaxLines))
			{
				int NewLine = 0;
				const char *pBatchEnd = pEnd;
				if(pCursor->m_LineWidth > 0 && !(pCursor->m_Flags & TEXTFLAG_STOP_AT_END))
				{
					int Wlen = TextRunLength(pCurrent, pEnd);
					CTextCursor Compare = *pCursor;
					Compare.m_X = DrawX;
					Compare.m_Y = DrawY;
					Compare.m_Flags &= ~TEXTFLAG_RENDER;
					Compare.m_LineWidth = -1;
					TextEx(&Compare, pCurrent, Wlen);

					if(Compare.m_X - DrawX > pCursor->m_LineWidth + WidthTolerance)
					{
						// word can't be fitted in one line, cut it
						CTextCursor Cutter = *pCursor;
						Cutter.m_CharCount = 0;
						Cutter.m_X = DrawX;
						Cutter.m_Y = DrawY;
						Cutter.m_Flags &= ~TEXTFLAG_RENDER;
						Cutter.m_Flags |= TEXTFLAG_STOP_AT_END;

						TextEx(&Cutter, (const char *)pCurrent, Wlen);
						const int RunLength = Wlen;
						Wlen = Utf8BytesForCharacters(pCurrent, pCurrent + RunLength, Cutter.m_CharCount);
						NewLine = 1;

						if(Wlen == 0) // an over-wide glyph on an empty line must still make progress
							Wlen = Utf8BytesForCharacters(pCurrent, pCurrent + RunLength, 1);
					}
					else if(Compare.m_X - pCursor->m_StartX > pCursor->m_LineWidth + WidthTolerance)
					{
						NewLine = 1;
						Wlen = 0;
					}

					pBatchEnd = pCurrent + Wlen;
				}

				const char *pTmp = pCurrent;
				int NextCharacter = str_utf8_decode(&pTmp);
				while(pCurrent < pBatchEnd)
				{
					int Character = NextCharacter;
					pCurrent = pTmp;
					NextCharacter = str_utf8_decode(&pTmp);

					if(Character == '\n')
					{
						DrawX = pCursor->m_StartX;
						DrawY += Size;
						DrawX = (int)(DrawX * FakeToScreenX) / FakeToScreenX; // realign
						DrawY = (int)(DrawY * FakeToScreenY) / FakeToScreenY;
						++LineCount;
						GotNewLine = 1;
						if(pCursor->m_MaxLines > 0 && LineCount > pCursor->m_MaxLines)
							break;
						continue;
					}

					CFontChar *pChr = GetChar(pFont, pSizeData, Character);
					if(pChr)
					{
						float Advance = pChr->m_AdvanceX +
										Kerning(pChr->m_pGlyphFont ? pChr->m_pGlyphFont : pFont, Character, NextCharacter) * Scale;
						if((pCursor->m_Flags & TEXTFLAG_STOP_AT_END) && pCursor->m_LineWidth > 0 &&
						   DrawX + Advance * Size - pCursor->m_StartX > pCursor->m_LineWidth + WidthTolerance)
						{
							// we hit the end of the line, no more to render or count
							pCurrent = pEnd;
							break;
						}

						if(pCursor->m_Flags & TEXTFLAG_RENDER)
						{
							Graphics()->QuadsSetSubset(
								pChr->m_aUvs[0], pChr->m_aUvs[1], pChr->m_aUvs[2], pChr->m_aUvs[3]);
							IGraphics::CQuadItem QuadItem(DrawX + pChr->m_OffsetX * Size,
														  DrawY + pChr->m_OffsetY * Size,
														  pChr->m_Width * Size,
														  pChr->m_Height * Size);
							Graphics()->QuadsDrawTL(&QuadItem, 1);
						}

						DrawX += Advance * Size;
						pCursor->m_CharCount++;
					}
				}

				if(NewLine)
				{
					DrawX = pCursor->m_StartX;
					DrawY += Size;
					GotNewLine = 1;
					DrawX = (int)(DrawX * FakeToScreenX) / FakeToScreenX; // realign
					DrawY = (int)(DrawY * FakeToScreenY) / FakeToScreenY;
					++LineCount;
				}
			}

			if(pCursor->m_Flags & TEXTFLAG_RENDER)
				Graphics()->QuadsEnd();
		}

		pCursor->m_X = DrawX;
		pCursor->m_LineCount = LineCount;

		if(GotNewLine)
			pCursor->m_Y = DrawY;
	}
};

IEngineTextRender *CreateEngineTextRender()
{
	return new CTextRender;
}
