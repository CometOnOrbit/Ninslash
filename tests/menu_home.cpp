#include <engine/platform_services.h>
#include <game/client/menu_home.h>
#include <game/client/party_skin.h>

#include <cstdio>
#include <cstring>

static bool Expect(bool Condition, const char *pMessage)
{
	if(!Condition)
		std::fprintf(stderr, "menu home: %s\n", pMessage);
	return Condition;
}

int main()
{
	bool Ok = true;
	Ok &= Expect(ResolveMenuHomePrimary({false, true, false, true, 3}).m_Action == MENU_HOME_JOIN_LOCAL,
				 "running server wins over tutorial");
	Ok &= Expect(ResolveMenuHomePrimary({false, true, true, true, 3}).m_Action == MENU_HOME_SHOW_LOCAL,
				 "connected server continues");
	Ok &= Expect(ResolveMenuHomePrimary({true, false, false, true, 2}).m_Action == MENU_HOME_SHOW_LOCAL,
				 "starting server wins over tutorial");
	const CMenuHomePrimary Tutorial = ResolveMenuHomePrimary({false, false, false, true, 9});
	Ok &= Expect(Tutorial.m_Action == MENU_HOME_CONTINUE_TUTORIAL && Tutorial.m_Chapter == 6,
				 "tutorial chapter is sanitized");
	Ok &= Expect(ResolveMenuHomePrimary({false, false, false, false, 0}).m_Action == MENU_HOME_EXPEDITION,
				 "idle state opens expedition");
	Ok &= Expect(ResolveMenuHomePrimary({true, true, false, false, 0}).m_Action == MENU_HOME_JOIN_LOCAL,
				 "running state is stable during exceptional transition");

	// Party skin packet round-trip & sanitization tests
	CPartySkinDesc SrcSkin;
	InitDefaultPartySkin(&SrcSkin);
	std::snprintf(SrcSkin.m_aBody, sizeof(SrcSkin.m_aBody), "cyber|ninja");
	std::snprintf(SrcSkin.m_aHead, sizeof(SrcSkin.m_aHead), "ronin");
	std::snprintf(SrcSkin.m_aTopper, sizeof(SrcSkin.m_aTopper), "kabuto");
	std::snprintf(SrcSkin.m_aEye, sizeof(SrcSkin.m_aEye), "visor");
	std::snprintf(SrcSkin.m_aHand, sizeof(SrcSkin.m_aHand), "claw");
	std::snprintf(SrcSkin.m_aFoot, sizeof(SrcSkin.m_aFoot), "");
	SrcSkin.m_ColorBody = 0x12AB34;
	SrcSkin.m_ColorFeet = -50;
	SrcSkin.m_ColorTopper = 0x1FFFFFF;
	SrcSkin.m_ColorSkin = 0xABCDEF;

	char aSkinWire[224];
	Ok &= Expect(FormatPartySkinData(SrcSkin, aSkinWire, sizeof(aSkinWire)), "party skin formats cleanly");

	CPartySkinDesc ParsedSkin;
	Ok &= Expect(ParsePartySkinData(aSkinWire, &ParsedSkin), "party skin parses cleanly");
	Ok &= Expect(std::strcmp(ParsedSkin.m_aBody, "cyberninja") == 0, "delimiter stripped from skin part");
	Ok &= Expect(std::strcmp(ParsedSkin.m_aHead, "ronin") == 0, "head preserved");
	Ok &= Expect(std::strcmp(ParsedSkin.m_aTopper, "kabuto") == 0, "topper preserved");
	Ok &= Expect(std::strcmp(ParsedSkin.m_aFoot, "default") == 0, "empty skin part falls back to default");
	Ok &= Expect(ParsedSkin.m_ColorBody == 0x12AB34, "body hex color round-trips");
	Ok &= Expect(ParsedSkin.m_ColorFeet == 0, "negative color clamped to 0");
	Ok &= Expect(ParsedSkin.m_ColorTopper == 0xFFFFFF, "overflow color clamped to 0xFFFFFF");
	Ok &= Expect(ParsedSkin.m_ColorSkin == 0xABCDEF, "skin hex color round-trips");

	Ok &= Expect(!ParsePartySkinData("v2|bad|packet", &ParsedSkin), "unknown version rejected");
	Ok &= Expect(std::strcmp(ParsedSkin.m_aBody, "default") == 0, "rejected packet resets to safe default");
	Ok &= Expect(!ParsePartySkinData("v1|only_two", &ParsedSkin), "truncated packet rejected");

	// UTF-8 party chat sanitizer tests
	char aChatOut[16];
	Ok &= Expect(!SanitizePartyChatText("   \t\r\n  ", aChatOut, sizeof(aChatOut)), "blank chat rejected");
	Ok &= Expect(SanitizePartyChatText("  准备好了！\n来打远征  ", aChatOut, sizeof(aChatOut)),
				 "UTF-8 Chinese chat sanitized and truncated cleanly");
	// 16-byte buffer fits at most 5 3-byte Chinese chars (15 bytes + NUL), never splitting a 3-byte codepoint
	Ok &= Expect(std::strcmp(aChatOut, "准备好了！") == 0, "UTF-8 boundary preserved on truncation");

	// Party chat ring buffer wrap-around tests
	CPlatformPartyChatLog ChatLog;
	for(int i = 0; i < CPlatformPartyChatLog::MAX_ENTRIES + 5; ++i)
	{
		char aMsg[32];
		std::snprintf(aMsg, sizeof(aMsg), "msg-%d", i);
		ChatLog.Push(100ULL + (unsigned long long)i, false, i == 0, "Alice", aMsg);
	}
	Ok &= Expect(ChatLog.Count() == CPlatformPartyChatLog::MAX_ENTRIES, "ring buffer caps at MAX_ENTRIES");
	CPlatformPartyChatEntry FirstKept, LastKept;
	Ok &= Expect(ChatLog.Get(0, &FirstKept) && std::strcmp(FirstKept.m_aText, "msg-5") == 0,
				 "oldest overwritten entry evicted cleanly");
	Ok &= Expect(ChatLog.Get(CPlatformPartyChatLog::MAX_ENTRIES - 1, &LastKept) &&
					 std::strcmp(LastKept.m_aText, "msg-68") == 0,
				 "latest entry preserved at tail");

	return Ok ? 0 : 1;
}
