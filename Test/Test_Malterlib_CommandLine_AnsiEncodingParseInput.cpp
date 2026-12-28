// Copyright © Unbroken AB
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception

#include <Mib/Core/Core>
#include <Mib/CommandLine/AnsiEncoding>
#include <Mib/CommandLine/AnsiEncodingParseInput>

using namespace NMib;
using namespace NMib::NCommandLine;
using namespace NMib::NConcurrency;
using namespace NMib::NContainer;

namespace
{
	struct CCollectingParser
	{
		CCollectingParser();

		CAnsiEncodingParseInput m_Parser;
		TCVector<CKeyEvent> m_KeyEvents;
		TCVector<CTerminalMouseEvent> m_MouseEvents;
		TCVector<uint8> m_SupportReplies;
		TCVector<NStr::CStr> m_Pastes;
		TCVector<umint> m_nKeysBeforePastes;
	};

	CCollectingParser::CCollectingParser()
		: m_Parser
		(
			CAnsiEncodingParseInputOptions
			{
				.m_fOnKeyEvent = [this](CKeyEvent &&_KeyEvent)
				{
					m_KeyEvents.f_InsertLast(fg_Move(_KeyEvent));
				}
				, .m_fOnMouseEvent = [this](CTerminalMouseEvent &&_MouseEvent)
				{
					m_MouseEvents.f_InsertLast(fg_Move(_MouseEvent));
				}
				, .m_fOnComprehensiveKeySupport = [this](uint8 _Flags)
				{
					m_SupportReplies.f_InsertLast(_Flags);
				}
				, .m_fOnPaste = [this](NStr::CStr &&_Text)
				{
					m_Pastes.f_InsertLast(fg_Move(_Text));
					m_nKeysBeforePastes.f_InsertLast(m_KeyEvents.f_GetLen());
				}
			}
		)
	{
	}
}

struct CAnsiEncodingParseInput_Tests : public NMib::NTest::CTest
{
	void f_DoTests();
};

void CAnsiEncodingParseInput_Tests::f_DoTests()
{
	DMibTestSuite("Plain Text") -> TCFuture<void>
	{
		CCollectingParser Collector;
		Collector.m_Parser.f_AddInput("ab");

		DMibExpect(Collector.m_KeyEvents.f_GetLen(), ==, 2);
		DMibExpect(Collector.m_KeyEvents[0].m_ScanCode, ==, ch32('a'));
		DMibExpect(Collector.m_KeyEvents[0].m_Text, ==, NStr::CStr("a"));
		DMibExpect(Collector.m_KeyEvents[1].m_ScanCode, ==, ch32('b'));

		// UTF-8 multi-byte codepoint
		Collector.m_KeyEvents.f_Clear();
		Collector.m_Parser.f_AddInput("\xC3\xA5");

		DMibExpect(Collector.m_KeyEvents.f_GetLen(), ==, 1);
		DMibExpect(Collector.m_KeyEvents[0].m_ScanCode, ==, ch32(0xE5));

		co_return {};
	};

	DMibTestSuite("Control Keys") -> TCFuture<void>
	{
		CCollectingParser Collector;
		Collector.m_Parser.f_AddInput("\r\t\x7F\x11");

		DMibExpect(Collector.m_KeyEvents.f_GetLen(), ==, 4);
		DMibExpect(Collector.m_KeyEvents[0].f_Is(EKey::mc_Enter), ==, true);
		DMibExpect(Collector.m_KeyEvents[1].f_Is(EKey::mc_Tab), ==, true);
		DMibExpect(Collector.m_KeyEvents[2].f_Is(EKey::mc_Backspace), ==, true);
		DMibExpect(Collector.m_KeyEvents[3].m_ScanCode, ==, ch32('q'));
		DMibExpect(Collector.m_KeyEvents[3].m_Modifiers == EKeyModifier::mc_Ctrl, ==, true);

		co_return {};
	};

	DMibTestSuite("Escape Sequences") -> TCFuture<void>
	{
		{
			DMibTestPath("Arrows");

			CCollectingParser Collector;
			Collector.m_Parser.f_AddInput("\x1B[A\x1B[1;5C");

			DMibExpect(Collector.m_KeyEvents.f_GetLen(), ==, 2);
			DMibExpect(Collector.m_KeyEvents[0].f_Is(EKey::mc_Up, EKeyModifier::mc_None), ==, true);
			DMibExpect(Collector.m_KeyEvents[1].f_Is(EKey::mc_Right, EKeyModifier::mc_Ctrl), ==, true);
		}

		{
			DMibTestPath("Tilde Keys");

			CCollectingParser Collector;
			Collector.m_Parser.f_AddInput("\x1B[3~\x1B[5;2~");

			DMibExpect(Collector.m_KeyEvents.f_GetLen(), ==, 2);
			DMibExpect(Collector.m_KeyEvents[0].f_Is(EKey::mc_Delete, EKeyModifier::mc_None), ==, true);
			DMibExpect(Collector.m_KeyEvents[1].f_Is(EKey::mc_PageUp, EKeyModifier::mc_Shift), ==, true);
		}

		{
			DMibTestPath("Legacy Final Event Types");

			CCollectingParser Collector;
			Collector.m_Parser.f_AddInput("\x1B[1;1:3A\x1B[1;5:2C\x1B[5;2:3~\x1B[1;1:3Z");

			DMibExpect(Collector.m_KeyEvents.f_GetLen(), ==, 4);
			DMibExpect(Collector.m_KeyEvents[0].f_Is(EKey::mc_Up, EKeyModifier::mc_None), ==, true);
			DMibExpect(Collector.m_KeyEvents[0].m_EventType == EKeyEventType::mc_Release, ==, true);
			DMibExpect(Collector.m_KeyEvents[1].f_Is(EKey::mc_Right, EKeyModifier::mc_Ctrl), ==, true);
			DMibExpect(Collector.m_KeyEvents[1].m_EventType == EKeyEventType::mc_Repeat, ==, true);
			DMibExpect(Collector.m_KeyEvents[2].f_Is(EKey::mc_PageUp, EKeyModifier::mc_Shift), ==, true);
			DMibExpect(Collector.m_KeyEvents[2].m_EventType == EKeyEventType::mc_Release, ==, true);
			DMibExpect(Collector.m_KeyEvents[3].f_Is(EKey::mc_Tab, EKeyModifier::mc_Shift), ==, true);
			DMibExpect(Collector.m_KeyEvents[3].m_EventType == EKeyEventType::mc_Release, ==, true);
		}

		{
			DMibTestPath("SS3 And Shift Tab");

			CCollectingParser Collector;
			Collector.m_Parser.f_AddInput("\x1BOP\x1B[Z");

			DMibExpect(Collector.m_KeyEvents.f_GetLen(), ==, 2);
			DMibExpect(Collector.m_KeyEvents[0].f_Is(EKey::mc_F1), ==, true);
			DMibExpect(Collector.m_KeyEvents[1].f_Is(EKey::mc_Tab, EKeyModifier::mc_Shift), ==, true);
		}

		{
			DMibTestPath("Lone Escape");

			CCollectingParser Collector;
			Collector.m_Parser.f_AddInput("\x1B");

			// A trailing escape is buffered: it may be the start of a sequence split across reads
			DMibExpect(Collector.m_KeyEvents.f_GetLen(), ==, 0);
			DMibExpect(Collector.m_Parser.f_HasPendingInput(), ==, true);

			DMibExpect(Collector.m_Parser.f_Flush(), ==, false);

			DMibExpect(Collector.m_KeyEvents.f_GetLen(), ==, 1);
			DMibExpect(Collector.m_KeyEvents[0].f_Is(EKey::mc_Escape), ==, true);

			{
				DMibTestPath("Split Sequence");

				Collector.m_KeyEvents.f_Clear();
				Collector.m_Parser.f_AddInput("\x1B");
				Collector.m_Parser.f_AddInput("[A");

				DMibExpect(Collector.m_KeyEvents.f_GetLen(), ==, 1);
				DMibExpect(Collector.m_KeyEvents[0].f_Is(EKey::mc_Up, EKeyModifier::mc_None), ==, true);
			}

			{
				DMibTestPath("Alt Prefixed");

				Collector.m_KeyEvents.f_Clear();
				Collector.m_Parser.f_AddInput("\x1Bx");

				DMibAssert(Collector.m_KeyEvents.f_GetLen(), ==, 1);
				DMibExpect(Collector.m_KeyEvents[0].m_ScanCode, ==, ch32('x'));
				DMibExpect(Collector.m_KeyEvents[0].m_Modifiers == EKeyModifier::mc_Alt, ==, true);

				DMibExpect(Collector.m_KeyEvents[0].m_Text, ==, NStr::CStr());
			}
		}

		co_return {};
	};

	DMibTestSuite("Kitty Protocol") -> TCFuture<void>
	{
		CCollectingParser Collector;

		{
			DMibTestPath("Modifiers");

			Collector.m_Parser.f_AddInput("\x1B[113;5u");

			DMibExpect(Collector.m_KeyEvents.f_GetLen(), ==, 1);
			DMibExpect(Collector.m_KeyEvents[0].m_ScanCode, ==, ch32('q'));
			DMibExpect(Collector.m_KeyEvents[0].m_Modifiers == EKeyModifier::mc_Ctrl, ==, true);
		}

		{
			DMibTestPath("Base Layout Key");

			// On a Russian layout, Cyrillic с (1089) and С (1057) share the US C key (99).
			Collector.m_KeyEvents.f_Clear();

			Collector.m_Parser.f_AddInput("\x1B[1089::99;5u\x1B[1089:1057:99;6u\x1B[99;5u\x1B[97:65;2u");

			DMibAssert(Collector.m_KeyEvents.f_GetLen(), ==, 4);
			DMibExpect(Collector.m_KeyEvents[0].m_ScanCode, ==, ch32(1089));
			DMibExpect(Collector.m_KeyEvents[0].m_BaseLayoutKey, ==, ch32('c'));
			DMibExpect(Collector.m_KeyEvents[1].m_ScanCode, ==, ch32(1089));
			DMibExpect(Collector.m_KeyEvents[1].m_BaseLayoutKey, ==, ch32('c'));
			DMibExpect(Collector.m_KeyEvents[2].m_BaseLayoutKey, ==, ch32(0));
			DMibExpect(Collector.m_KeyEvents[3].m_BaseLayoutKey, ==, ch32(0));
			DMibExpect(Collector.m_KeyEvents[3].m_Text, ==, NStr::CStr("A"));

			// Shift+1 needs the reported symbol. Uppercasing a digit cannot produce '!'.
			Collector.m_KeyEvents.f_Clear();

			Collector.m_Parser.f_AddInput("\x1B[49:33;2u");

			DMibAssert(Collector.m_KeyEvents.f_GetLen(), ==, 1);
			DMibExpect(Collector.m_KeyEvents[0].m_Text, ==, NStr::CStr("!"));
		}

		{
			DMibTestPath("Malformed Base Layout Key");

			// The xterm exception for Backspace (8) does not apply to the base layout key.
			Collector.m_KeyEvents.f_Clear();

			Collector.m_Parser.f_AddInput("\x1B[1089::99?;5u\x1B[1089::1114112;5u\x1B[1089::99999999999999999999;5u\x1B[1089::8;5u");

			DMibAssert(Collector.m_KeyEvents.f_GetLen(), ==, 4);
			DMibExpect(Collector.m_KeyEvents[0].m_BaseLayoutKey, ==, ch32(0));
			DMibExpect(Collector.m_KeyEvents[1].m_BaseLayoutKey, ==, ch32(0));
			DMibExpect(Collector.m_KeyEvents[2].m_BaseLayoutKey, ==, ch32(0));
			DMibExpect(Collector.m_KeyEvents[3].m_BaseLayoutKey, ==, ch32(0));
		}

		{
			DMibTestPath("Key Codes");

			// 55296 is a surrogate. It invalidates the event only in the primary key field.
			Collector.m_KeyEvents.f_Clear();

			Collector.m_Parser.f_AddInput("\x1B[1089::55296;5u\x1B[1089?::99;5u\x1B[55296;5u\x1B[1089::0000000099;5u");

			DMibAssert(Collector.m_KeyEvents.f_GetLen(), ==, 2);
			DMibExpect(Collector.m_KeyEvents[0].m_BaseLayoutKey, ==, ch32(0));
			DMibExpect(Collector.m_KeyEvents[1].m_BaseLayoutKey, ==, ch32('c'));
		}

		{
			DMibTestPath("Malformed Fields");

			Collector.m_KeyEvents.f_Clear();

			Collector.m_Parser.f_AddInput("\x1B[97;261u\x1B[97;0u\x1B[97;1:4u\x1B[97;1;65?u\x1B[5;261~\x1B[1;261A");

			Collector.m_Parser.f_AddInput("\x1B[97;1:u\x1B[97;1;97;42;99u\x1B[97:65:97:1;2u\x1B[1;2;99;42;1A\x1B[1;2;99?A\x1B[99Z");
			Collector.m_Parser.f_AddInput("\x1B[5;2;99;42;1~\x1B[5;2;99?~\x1B[1?A\x1B[:R\x1B[99A\x1B[97;:3u\x1BO;2P");
			Collector.m_Parser.f_AddInput("\x1B[>A\x1B[>;2A\x1B[>1;A\x1B[>5~\x1B[>5;65~");

			DMibExpect(Collector.m_KeyEvents.f_GetLen(), ==, 0);

			Collector.m_Parser.f_AddInput("\x1B[97:33?;2u\x1B[97;1;10:98u");

			DMibAssert(Collector.m_KeyEvents.f_GetLen(), ==, 2);
			DMibExpect(Collector.m_KeyEvents[0].m_Text, ==, NStr::CStr("A"));
			DMibExpect(Collector.m_KeyEvents[1].m_Text, ==, NStr::CStr("b"));
		}

		{
			DMibTestPath("Caps Lock Text");

			Collector.m_KeyEvents.f_Clear();

			Collector.m_Parser.f_AddInput("\x1B[97;65u\x1B[97;66u\x1B[49;65u\x1B[97:65;66u");

			DMibAssert(Collector.m_KeyEvents.f_GetLen(), ==, 4);
			DMibExpect(Collector.m_KeyEvents[0].m_Text, ==, NStr::CStr("A"));
			DMibExpect(Collector.m_KeyEvents[1].m_Text, ==, NStr::CStr("a"));
			DMibExpect(Collector.m_KeyEvents[2].m_Text, ==, NStr::CStr("1"));

			// The supplied shifted character takes precedence over the Caps Lock fallback.
			DMibExpect(Collector.m_KeyEvents[3].m_Text, ==, NStr::CStr("A"));
		}

		{
			DMibTestPath("Control Codes Of Keys");

			// Both 8 and 127 can represent modified Backspace in CSI u reports.
			Collector.m_KeyEvents.f_Clear();

			Collector.m_Parser.f_AddInput("\x1B[8;2u\x1B[8;6u\x1B[9;5u\x1B[13;2u\x1B[27;5u\x1B[127;2u");

			// Bit 0x08 means Meta for code 8 and Super for code 127.
			Collector.m_Parser.f_AddInput("\x1B[8;9u\x1B[8;10u\x1B[127;9u\x1B[8;17u\x1B[08;33u");

			// CSI 8 requires a modifier parameter and no other fields for xterm Backspace.
			Collector.m_Parser.f_AddInput("\x1B[8;65u\x1B[8;2:3u\x1B[8;2;97u\x1B[8:8;2u\x1B[8u\x1B[8;u");

			TCVector<NStorage::TCTuple<ch32, EKeyModifier>> Keys;
			NStr::CStr Texts;
			for (CKeyEvent const &Event : Collector.m_KeyEvents)
			{
				Keys.f_InsertLast({Event.m_ScanCode, Event.m_Modifiers});
				Texts += Event.m_Text;
			}

			TCVector<NStorage::TCTuple<ch32, EKeyModifier>> Expected =
				{
					{ch32(EKey::mc_Backspace), EKeyModifier::mc_Shift}
					, {ch32(EKey::mc_Backspace), EKeyModifier::mc_Ctrl | EKeyModifier::mc_Shift}
					, {ch32(EKey::mc_Tab), EKeyModifier::mc_Ctrl}
					, {ch32(EKey::mc_Enter), EKeyModifier::mc_Shift}
					, {ch32(EKey::mc_Escape), EKeyModifier::mc_Ctrl}
					, {ch32(EKey::mc_Backspace), EKeyModifier::mc_Shift}
					, {ch32(EKey::mc_Backspace), EKeyModifier::mc_Meta}
					, {ch32(EKey::mc_Backspace), EKeyModifier::mc_Meta | EKeyModifier::mc_Shift}
					, {ch32(EKey::mc_Backspace), EKeyModifier::mc_Super}
					, {ch32(EKey::mc_Backspace), EKeyModifier::mc_Super}
					, {ch32(EKey::mc_Backspace), EKeyModifier::mc_Hyper}
				}
			;

			DMibExpectTrue(Keys == Expected);
			DMibExpect(Texts, ==, NStr::CStr());
		}

		{
			DMibTestPath("Caps Lock Text Of Latin-1");

			Collector.m_KeyEvents.f_Clear();

			Collector.m_Parser.f_AddInput("\x1B[246;65u\x1B[246:214;66u\x1B[246;2u\x1B[246;66u");

			DMibAssert(Collector.m_KeyEvents.f_GetLen(), ==, 4);
			DMibExpect(Collector.m_KeyEvents[2].m_Text, ==, NStr::CStr("Ö"));
			DMibExpect(Collector.m_KeyEvents[3].m_Text, ==, NStr::CStr("ö"));
			DMibExpect(Collector.m_KeyEvents[0].m_Text, ==, NStr::CStr("Ö"));
			DMibExpect(Collector.m_KeyEvents[1].m_Text, ==, NStr::CStr("Ö"));
		}

		{
			DMibTestPath("Control Characters Are No Text");

			Collector.m_KeyEvents.f_Clear();

			Collector.m_Parser.f_AddInput("\x1B[97;1;10u\x1B[155u\x1B[98:155:155;2u\x1B[99:10:7;2u\x1B[1u\x1B[100:57364;2u\x1B[101:57455;2u\x1B[102:62720;2u");

			DMibAssert(Collector.m_KeyEvents.f_GetLen(), ==, 6);
			DMibExpect(Collector.m_KeyEvents[0].m_ScanCode, ==, ch32('a'));
			DMibExpect(Collector.m_KeyEvents[0].m_Text, ==, NStr::CStr());
			DMibExpect(Collector.m_KeyEvents[1].m_ScanCode, ==, ch32('b'));
			DMibExpect(Collector.m_KeyEvents[1].m_Text, ==, NStr::CStr("B"));
			DMibExpect(Collector.m_KeyEvents[1].m_BaseLayoutKey, ==, ch32(0));
			DMibExpect(Collector.m_KeyEvents[2].m_Text, ==, NStr::CStr("C"));
			DMibExpect(Collector.m_KeyEvents[2].m_BaseLayoutKey, ==, ch32(0));
			DMibExpect(Collector.m_KeyEvents[3].m_Text, ==, NStr::CStr("D"));

			// 57455 and 62720 are private-use codes. Neither supplies shifted text.
			DMibExpect(Collector.m_KeyEvents[4].m_Text, ==, NStr::CStr("E"));
			DMibExpect(Collector.m_KeyEvents[5].m_Text, ==, NStr::CStr("F"));
		}

		{
			DMibTestPath("Malformed Reports");

			Collector.m_MouseEvents.f_Clear();

			Collector.m_Parser.f_AddInput("\x1B[<0;?;1M\x1B[<0;0;1M\x1B[<0;2147483648;1M\x1B[<:;1;1M");

			// Extra buttons and wheel releases have no corresponding event.
			Collector.m_Parser.f_AddInput("\x1B[<128;1;1M\x1B[<256;1;1M\x1B[<64;1;1m");

			// Motion cannot coincide with a wheel event or a release.
			Collector.m_Parser.f_AddInput("\x1B[<96;1;1M\x1B[<32;2;3m");

			// Button code 3 requires motion.
			Collector.m_Parser.f_AddInput("\x1B[<3;1;1M\x1B[<3;1;1m");

			DMibExpect(Collector.m_MouseEvents.f_GetLen(), ==, 0);

			umint nReplies = 0;
			CAnsiEncodingParseInput ReplyParser
				(
					{
						.m_fOnComprehensiveKeySupport = [&](uint8 _Flags)
						{
							++nReplies;
						}
					}
				)
			;

			ReplyParser.f_AddInput("\x1B[?257u\x1B[?1?u\x1B[?1;2u");

			DMibExpect(nReplies, ==, 0u);
		}

		{
			DMibTestPath("Release Event");

			Collector.m_KeyEvents.f_Clear();
			Collector.m_Parser.f_AddInput("\x1B[97;1:3u");

			DMibExpect(Collector.m_KeyEvents.f_GetLen(), ==, 1);
			DMibExpect(Collector.m_KeyEvents[0].m_ScanCode, ==, ch32('a'));
			DMibExpect(Collector.m_KeyEvents[0].m_EventType == EKeyEventType::mc_Release, ==, true);

			Collector.m_KeyEvents.f_Clear();

			Collector.m_Parser.f_AddInput("\x1B[97;1:3;97u\x1B[1;1:3;97A");

			DMibAssert(Collector.m_KeyEvents.f_GetLen(), ==, 2);
			DMibExpectTrue(Collector.m_KeyEvents[0].m_EventType == EKeyEventType::mc_Release);
			DMibExpect(Collector.m_KeyEvents[0].m_Text, ==, NStr::CStr());
			DMibExpectTrue(Collector.m_KeyEvents[1].m_EventType == EKeyEventType::mc_Release);
			DMibExpect(Collector.m_KeyEvents[1].m_Text, ==, NStr::CStr());
		}

		{
			DMibTestPath("Associated Text");

			Collector.m_KeyEvents.f_Clear();
			Collector.m_Parser.f_AddInput("\x1B[97;2;65u");

			DMibExpect(Collector.m_KeyEvents.f_GetLen(), ==, 1);
			DMibExpect(Collector.m_KeyEvents[0].m_ScanCode, ==, ch32('a'));
			DMibExpect(Collector.m_KeyEvents[0].m_Modifiers == EKeyModifier::mc_Shift, ==, true);
			DMibExpect(Collector.m_KeyEvents[0].m_Text, ==, NStr::CStr("A"));
		}

		{
			DMibTestPath("Alt Composed Text");

			// Option+B on a US Mac keyboard produces U+222B (8747).
			Collector.m_KeyEvents.f_Clear();

			Collector.m_Parser.f_AddInput("\x1B[98;3;8747u");

			DMibAssert(Collector.m_KeyEvents.f_GetLen(), ==, 1);
			DMibExpect(Collector.m_KeyEvents[0].m_ScanCode, ==, ch32('b'));
			DMibExpect(Collector.m_KeyEvents[0].m_Modifiers == EKeyModifier::mc_Alt, ==, true);
			DMibExpect(Collector.m_KeyEvents[0].m_Text, ==, NStr::CStr("\xE2\x88\xAB"));
		}

		{
			DMibTestPath("Alt Chord Without Text");

			Collector.m_KeyEvents.f_Clear();

			Collector.m_Parser.f_AddInput("\x1B[97;3u");

			DMibAssert(Collector.m_KeyEvents.f_GetLen(), ==, 1);
			DMibExpect(Collector.m_KeyEvents[0].m_ScanCode, ==, ch32('a'));
			DMibExpect(Collector.m_KeyEvents[0].m_Modifiers == EKeyModifier::mc_Alt, ==, true);
			DMibExpect(Collector.m_KeyEvents[0].m_Text, ==, NStr::CStr());
		}

		{
			DMibTestPath("Functional Key");

			Collector.m_KeyEvents.f_Clear();
			Collector.m_Parser.f_AddInput("\x1B[57364;1u");

			DMibExpect(Collector.m_KeyEvents.f_GetLen(), ==, 1);
			DMibExpect(Collector.m_KeyEvents[0].f_Is(EKey::mc_F1), ==, true);
		}

		{
			DMibTestPath("Text Synthesis");

			Collector.m_KeyEvents.f_Clear();
			Collector.m_Parser.f_AddInput("\x1B[116;1u\x1B[116;5u");

			DMibExpect(Collector.m_KeyEvents.f_GetLen(), ==, 2);
			DMibExpect(Collector.m_KeyEvents[0].m_Text, ==, NStr::CStr("t"));
			DMibExpect(Collector.m_KeyEvents[1].m_Text, ==, NStr::CStr());
		}

		{
			DMibTestPath("Super Modifier");

			Collector.m_KeyEvents.f_Clear();
			Collector.m_Parser.f_AddInput("\x1B[122;9u");

			DMibExpect(Collector.m_KeyEvents.f_GetLen(), ==, 1);
			DMibExpect(Collector.m_KeyEvents[0].m_ScanCode, ==, ch32('z'));
			DMibExpect(Collector.m_KeyEvents[0].m_Modifiers == EKeyModifier::mc_Super, ==, true);
		}

		{
			DMibTestPath("Handling Report ID");

			Collector.m_KeyEvents.f_Clear();
			Collector.m_Parser.f_AddInput("\x1B[99;9;;42u");

			DMibExpect(Collector.m_KeyEvents.f_GetLen(), ==, 1);
			DMibExpect(Collector.m_KeyEvents[0].m_ScanCode, ==, ch32('c'));
			DMibExpect(Collector.m_KeyEvents[0].m_Modifiers == EKeyModifier::mc_Super, ==, true);
			DMibExpect(Collector.m_KeyEvents[0].m_HandlingReportID, ==, uint16(42));

			{
				DMibTestPath("Absent");

				Collector.m_KeyEvents.f_Clear();
				Collector.m_Parser.f_AddInput("\x1B[99;9u");

				DMibExpect(Collector.m_KeyEvents.f_GetLen(), ==, 1);
				DMibExpect(Collector.m_KeyEvents[0].m_HandlingReportID, ==, uint16(0));
			}

			{
				DMibTestPath("Legacy Forms");

				Collector.m_KeyEvents.f_Clear();

				Collector.m_Parser.f_AddInput("\x1B[1;5;;42A\x1B[5;1:3;;43~\x1B[1;2;;44Z\x1B[1;5;97;45A\x1B[5;1;;42;1~\x1B[12;1;;42R");

				DMibAssert(Collector.m_KeyEvents.f_GetLen(), ==, 4);
				DMibExpect(Collector.m_KeyEvents[3].m_Text, ==, NStr::CStr("a"));
				DMibExpect(Collector.m_KeyEvents[3].m_HandlingReportID, ==, uint16(45));
				DMibExpect(Collector.m_KeyEvents[0].f_Is(EKey::mc_Up, EKeyModifier::mc_Ctrl), ==, true);
				DMibExpect(Collector.m_KeyEvents[0].m_HandlingReportID, ==, uint16(42));
				DMibExpect(Collector.m_KeyEvents[2].f_Is(EKey::mc_Tab, EKeyModifier::mc_Shift), ==, true);
				DMibExpect(Collector.m_KeyEvents[2].m_HandlingReportID, ==, uint16(44));
				DMibExpect(Collector.m_KeyEvents[1].m_ScanCode, ==, ch32(EKey::mc_PageUp));
				DMibExpect(Collector.m_KeyEvents[1].m_EventType == EKeyEventType::mc_Release, ==, true);
				DMibExpect(Collector.m_KeyEvents[1].m_HandlingReportID, ==, uint16(43));
			}
		}

		{
			DMibTestPath("Universal Key Block");

			Collector.m_KeyEvents.f_Clear();
			Collector.m_Parser.f_AddInput("\x1B[62722;9;;42u\x1B[62720;1u\x1B[62730;1u\x1B[62741;2u");

			DMibExpect(Collector.m_KeyEvents.f_GetLen(), ==, 4);
			DMibExpect(Collector.m_KeyEvents[0].f_Is(EKey::mc_Left, EKeyModifier::mc_Super), ==, true);
			DMibExpect(Collector.m_KeyEvents[0].m_HandlingReportID, ==, uint16(42));
			DMibExpect(Collector.m_KeyEvents[0].m_Text, ==, NStr::CStr());
			DMibExpect(Collector.m_KeyEvents[1].f_Is(EKey::mc_Insert), ==, true);
			DMibExpect(Collector.m_KeyEvents[2].f_Is(EKey::mc_F1), ==, true);
			DMibExpect(Collector.m_KeyEvents[3].f_Is(EKey::mc_F12, EKeyModifier::mc_Shift), ==, true);
		}

		{
			DMibTestPath("Support Query Reply");

			Collector.m_KeyEvents.f_Clear();
			Collector.m_Parser.f_AddInput("\x1B[?21u\x1B[?149u");

			DMibExpect(Collector.m_KeyEvents.f_GetLen(), ==, 0);
			DMibExpect(Collector.m_SupportReplies.f_GetLen(), ==, 2);
			DMibExpect(Collector.m_SupportReplies[0], ==, uint8(21));
			DMibExpect(Collector.m_SupportReplies[1] & uint8(CAnsiEncoding::EComprehensiveKeyFlags::mc_ReportKeyEventHandling), ==, uint8(128));
		}

		co_return {};
	};

	DMibTestSuite("Split Sequences") -> TCFuture<void>
	{
		CCollectingParser Collector;

		{
			DMibTestPath("Split Before Parameters");

			Collector.m_Parser.f_AddInput("\x1B[");

			DMibExpect(Collector.m_KeyEvents.f_GetLen(), ==, 0);

			Collector.m_Parser.f_AddInput("3~");

			DMibExpect(Collector.m_KeyEvents.f_GetLen(), ==, 1);
			DMibExpect(Collector.m_KeyEvents[0].f_Is(EKey::mc_Delete), ==, true);
		}

		{
			DMibTestPath("Split Inside Parameters");

			Collector.m_KeyEvents.f_Clear();
			Collector.m_Parser.f_AddInput("a\x1B[1;");

			DMibExpect(Collector.m_KeyEvents.f_GetLen(), ==, 1);
			DMibExpect(Collector.m_KeyEvents[0].m_ScanCode, ==, ch32('a'));

			Collector.m_Parser.f_AddInput("5C");

			DMibExpect(Collector.m_KeyEvents.f_GetLen(), ==, 2);
			DMibExpect(Collector.m_KeyEvents[1].f_Is(EKey::mc_Right, EKeyModifier::mc_Ctrl), ==, true);
		}

		{
			DMibTestPath("Escape Timeout Inside Sequence");

			Collector.m_KeyEvents.f_Clear();

			Collector.m_Parser.f_AddInput("\x1B[1;");

			DMibExpect(Collector.m_Parser.f_HasPendingInput(), ==, true);
			DMibExpect(Collector.m_Parser.f_Flush(), ==, true);

			DMibExpect(Collector.m_KeyEvents.f_GetLen(), ==, 0);

			Collector.m_Parser.f_AddInput("5A");

			DMibAssert(Collector.m_KeyEvents.f_GetLen(), ==, 1);
			DMibExpect(Collector.m_KeyEvents[0].f_Is(EKey::mc_Up, EKeyModifier::mc_Ctrl), ==, true);
		}

		{
			DMibTestPath("Escape Timeout Alt Prefix");

			auto fCheckAlt = [&](NStr::CStr const &_Name, NStr::CStr const &_Input, ch32 _Character)
				{
					DMibTestPath(_Name);

					Collector.m_KeyEvents.f_Clear();

					Collector.m_Parser.f_AddInput(_Input);

					// Each prefix can also be an Alt shortcut if no more bytes arrive.
					DMibExpect(Collector.m_KeyEvents.f_GetLen(), ==, 0);
					DMibExpect(Collector.m_Parser.f_HasPendingInput(), ==, true);
					DMibExpect(Collector.m_Parser.f_Flush(), ==, true);
					DMibExpect(Collector.m_KeyEvents.f_IsEmpty(), ==, true);
					DMibExpect(Collector.m_Parser.f_Flush(), ==, false);

					DMibAssert(Collector.m_KeyEvents.f_GetLen(), ==, 1);
					DMibExpect(Collector.m_KeyEvents[0].m_ScanCode, ==, _Character);
					DMibExpect(Collector.m_KeyEvents[0].m_Modifiers == EKeyModifier::mc_Alt, ==, true);
					DMibExpect(Collector.m_KeyEvents[0].m_Text, ==, NStr::CStr());
					DMibExpect(Collector.m_Parser.f_HasPendingInput(), ==, false);
				}
			;

			fCheckAlt("CSI", "\x1B[", ch32('['));
			fCheckAlt("SS3", "\x1BO", ch32('O'));
			fCheckAlt("OSC", "\x1B]", ch32(']'));
			fCheckAlt("DCS", "\x1BP", ch32('P'));
			fCheckAlt("SOS", "\x1BX", ch32('X'));
			fCheckAlt("PM", "\x1B^", ch32('^'));
			fCheckAlt("APC", "\x1B_", ch32('_'));
		}

		{
			DMibTestPath("Empty Input Is Quiet");

			CCollectingParser QuietCollector;

			QuietCollector.m_Parser.f_AddInput("\x1B[");

			DMibExpect(QuietCollector.m_Parser.f_Flush(), ==, true);

			QuietCollector.m_Parser.f_AddInput(NStr::CStr());

			DMibExpect(QuietCollector.m_Parser.f_Flush(), ==, false);
			DMibAssert(QuietCollector.m_KeyEvents.f_GetLen(), ==, 1);
			DMibExpect(QuietCollector.m_KeyEvents[0].m_ScanCode, ==, ch32('['));
		}

		{
			DMibTestPath("Split After Introducer");

			{
				DMibTestPath("Key");

				Collector.m_KeyEvents.f_Clear();

				Collector.m_Parser.f_AddInput("\x1B[");

				DMibExpect(Collector.m_Parser.f_Flush(), ==, true);

				Collector.m_Parser.f_AddInput("A");

				DMibAssert(Collector.m_KeyEvents.f_GetLen(), ==, 1);
				DMibExpect(Collector.m_KeyEvents[0].f_Is(EKey::mc_Up, EKeyModifier::mc_None), ==, true);
			}

			{
				DMibTestPath("Paste Start");

				Collector.m_KeyEvents.f_Clear();

				Collector.m_Parser.f_AddInput("\x1B[");

				DMibExpect(Collector.m_Parser.f_Flush(), ==, true);

				Collector.m_Parser.f_AddInput("200~ab\x1B[201~");

				DMibAssert(Collector.m_Pastes.f_GetLen(), ==, 1);
				DMibExpect(Collector.m_Pastes[0], ==, NStr::CStr("ab"));
				DMibExpect(Collector.m_KeyEvents.f_GetLen(), ==, 0);

				Collector.m_Pastes.f_Clear();
			}
		}

		{
			DMibTestPath("Escape Timeout Incomplete Alt Codepoint");

			Collector.m_KeyEvents.f_Clear();

			Collector.m_Parser.f_AddInput("\x1B\xC3");

			DMibExpect(Collector.m_Parser.f_Flush(), ==, true);

			Collector.m_Parser.f_AddInput("\xA5");

			DMibAssert(Collector.m_KeyEvents.f_GetLen(), ==, 1);
			DMibExpect(Collector.m_KeyEvents[0].m_ScanCode, ==, ch32(0xE5));
			DMibExpect(Collector.m_KeyEvents[0].m_Modifiers == EKeyModifier::mc_Alt, ==, true);
			DMibExpect(Collector.m_KeyEvents[0].m_Text, ==, NStr::CStr());
		}

		{
			DMibTestPath("Obsolete Encoding Split After Escape");

			Collector.m_KeyEvents.f_Clear();

			Collector.m_Parser.f_AddInput("\x1B\xF8");
			Collector.m_Parser.f_AddInput("\x88\x80\x80\x80x");

			DMibAssert(Collector.m_KeyEvents.f_GetLen(), ==, 1);
			DMibExpect(Collector.m_KeyEvents[0].m_ScanCode, ==, ch32('x'));
		}

		{
			DMibTestPath("Escape Timeout Latin-1 Alt");

			Collector.m_KeyEvents.f_Clear();

			Collector.m_Parser.f_AddInput("\x1B\xE9");

			// E9 alone can be Latin-1 é or the first byte of a three-byte UTF-8 sequence.
			DMibExpect(Collector.m_Parser.f_Flush(), ==, true);
			DMibExpect(Collector.m_Parser.f_Flush(), ==, false);

			DMibAssert(Collector.m_KeyEvents.f_GetLen(), ==, 1);
			DMibExpect(Collector.m_KeyEvents[0].m_ScanCode, ==, ch32(0xE9));
			DMibExpect(Collector.m_KeyEvents[0].m_Modifiers == EKeyModifier::mc_Alt, ==, true);
			DMibExpect(Collector.m_KeyEvents[0].m_Text, ==, NStr::CStr());
			DMibExpect(Collector.m_Parser.f_HasPendingInput(), ==, false);

			Collector.m_Parser.f_AddInput("x");

			DMibAssert(Collector.m_KeyEvents.f_GetLen(), ==, 2);
			DMibExpect(Collector.m_KeyEvents[1].m_ScanCode, ==, ch32('x'));
			DMibExpect(Collector.m_KeyEvents[1].m_Text, ==, NStr::CStr("x"));
		}

		{
			DMibTestPath("Escape Timeout Broken Three Byte Codepoint");

			Collector.m_KeyEvents.f_Clear();

			Collector.m_Parser.f_AddInput("\x1B\xE2\x82");

			// The continuation byte rules out Latin-1 even though the last UTF-8 byte is missing.
			bool bFirstFlushPending = Collector.m_Parser.f_Flush();
			bool bSecondFlushPending = Collector.m_Parser.f_Flush();

			DMibExpect(bFirstFlushPending, ==, true);
			DMibExpect(bSecondFlushPending, ==, false);

			Collector.m_Parser.f_AddInput("x");

			DMibAssert(Collector.m_KeyEvents.f_GetLen(), ==, 1);
			DMibExpect(Collector.m_KeyEvents[0].m_ScanCode, ==, ch32('x'));
		}

		{
			DMibTestPath("Late Codepoint Continuation");

			Collector.m_KeyEvents.f_Clear();

			Collector.m_Parser.f_AddInput("\xE2\x82");

			DMibExpect(Collector.m_Parser.f_HasPendingInput(), ==, false);

			bool bFlushPending = false;
			for (umint iFlush = 0; iFlush < 3; ++iFlush)
				bFlushPending = Collector.m_Parser.f_Flush() || bFlushPending;

			DMibExpect(bFlushPending, ==, false);
			DMibExpect(Collector.m_KeyEvents.f_GetLen(), ==, 0);

			Collector.m_Parser.f_AddInput("\xAC");

			DMibAssert(Collector.m_KeyEvents.f_GetLen(), ==, 1);
			DMibExpect(Collector.m_KeyEvents[0].m_ScanCode, ==, ch32(0x20AC));
		}

		{
			DMibTestPath("Escape Timeout Recovers");

			auto fCheckRecovers = [&](NStr::CStr const &_Name, NStr::CStr const &_Input, NStr::CStr const &_Keys)
				{
					DMibTestPath(_Name);

					Collector.m_KeyEvents.f_Clear();

					Collector.m_Parser.f_AddInput(_Input);

					DMibExpect(Collector.m_Parser.f_Flush(), ==, true);
					DMibExpect(Collector.m_KeyEvents.f_GetLen(), ==, 0);
					DMibExpect(Collector.m_Parser.f_Flush(), ==, false);

					DMibAssert(Collector.m_KeyEvents.f_GetLen(), ==, _Keys.f_GetLen());
					DMibExpect(Collector.m_KeyEvents[0].m_ScanCode, ==, ch32(_Input.f_GetStr()[1]));
					DMibExpect(Collector.m_KeyEvents[0].m_Modifiers == EKeyModifier::mc_Alt, ==, true);
					for (umint iKey = 1; iKey < _Keys.f_GetLen(); ++iKey)
					{
						DMibTestPath(NStr::fg_Format("{}", iKey));

						DMibExpect(Collector.m_KeyEvents[iKey].m_ScanCode, ==, ch32(_Keys.f_GetStr()[iKey]));
						DMibExpect(Collector.m_KeyEvents[iKey].m_Modifiers == EKeyModifier::mc_None, ==, true);
					}

					Collector.m_KeyEvents.f_Clear();

					Collector.m_Parser.f_AddInput("b");

					DMibAssert(Collector.m_KeyEvents.f_GetLen(), ==, 1);
					DMibExpect(Collector.m_KeyEvents[0].m_ScanCode, ==, ch32('b'));
				}
			;

			// Alt+] followed by 'a' is indistinguishable from the start of an OSC string.
			fCheckRecovers("OSC", "\x1B]a", "]a");
			fCheckRecovers("CSI", "\x1B[1", "[1");
			fCheckRecovers("DCS", "\x1BPxy", "Pxy");
		}

		{
			DMibTestPath("Paste After Interrupted Sequence");

			// The ESC that interrupts OSC also starts the paste, which must get its full timeout.
			Collector.m_KeyEvents.f_Clear();

			Collector.m_Parser.f_AddInput("\x1B]\x1B[200~ab");

			DMibAssert(Collector.m_KeyEvents.f_GetLen(), ==, 1);
			DMibExpect(Collector.m_KeyEvents[0].m_ScanCode, ==, ch32(']'));

			bool bPending = true;
			for (umint iFlush = 1; iFlush < CAnsiEncodingParseInput::mc_nPasteQuietFlushes && bPending; ++iFlush)
				bPending = Collector.m_Parser.f_Flush();

			DMibExpect(bPending, ==, true);
			DMibExpect(Collector.m_Pastes.f_GetLen(), ==, 0);
			DMibExpect(Collector.m_Parser.f_Flush(), ==, false);

			DMibAssert(Collector.m_Pastes.f_GetLen(), ==, 1);
			DMibExpect(Collector.m_Pastes[0], ==, NStr::CStr("ab"));
		}

		co_return {};
	};

	DMibTestSuite("Interrupted Sequences") -> TCFuture<void>
	{
		auto fCheck = [](NStr::CStr const &_Name, NStr::CStr const &_Input, TCVector<CKeyEvent> const &_Expected, TCVector<NStr::CStr> const &_ExpectedPastes)
			{
				DMibTestPath(_Name);

				CCollectingParser Collector;

				Collector.m_Parser.f_AddInput(_Input);

				DMibExpect(Collector.m_Parser.f_HasPendingInput(), ==, false);
				DMibExpect(Collector.m_Pastes, ==, _ExpectedPastes);

				// In these cases the paste callback must follow all key callbacks.
				TCVector<umint> nExpectedKeysBefore;
				for (umint iPaste = 0; iPaste < _ExpectedPastes.f_GetLen(); ++iPaste)
					nExpectedKeysBefore.f_InsertLast(_Expected.f_GetLen());

				DMibExpect(Collector.m_nKeysBeforePastes, ==, nExpectedKeysBefore);

				DMibAssert(Collector.m_KeyEvents.f_GetLen(), ==, _Expected.f_GetLen());
				for (umint iKey = 0; iKey < _Expected.f_GetLen(); ++iKey)
				{
					DMibTestPath(NStr::fg_Format("{}", iKey));

					auto &Event = Collector.m_KeyEvents[iKey];
					auto &Expected = _Expected[iKey];

					DMibExpect(Event.m_EventType == Expected.m_EventType, ==, true);
					DMibExpect(Event.m_ScanCode, ==, Expected.m_ScanCode);
					DMibExpect(Event.m_Modifiers == Expected.m_Modifiers, ==, true);
					DMibExpect(Event.m_Text, ==, Expected.m_Text);
				}
			}
		;

		auto fKey = [](ch32 _ScanCode, EKeyModifier _Modifiers = EKeyModifier::mc_None, NStr::CStr const &_Text = {})
			{
				CKeyEvent Event;
				Event.m_ScanCode = _ScanCode;
				Event.m_Modifiers = _Modifiers;
				Event.m_Text = _Text;

				return Event;
			}
		;

		auto Up = fKey(ch32(EKey::mc_Up));
		auto AltBracket = fKey(ch32('['), EKeyModifier::mc_Alt);

		fCheck("Alt+[ Then Up", "\x1B[\x1B[A", {AltBracket, Up}, {});
		fCheck("Alt+[ And Key Then Up", "\x1B[1\x1B[A", {AltBracket, fKey(ch32('1'), EKeyModifier::mc_None, "1"), Up}, {});
		fCheck("Alt+[ Then Linux Console Prefix", "\x1B[[\x1B[A", {AltBracket, fKey(ch32('['), EKeyModifier::mc_None, "["), Up}, {});
		fCheck("Alt+[ Then Paste", "\x1B[\x1B[200~a\tb\x1B[201~", {AltBracket}, {"a\tb"});
		fCheck("Alt+O Then Up", "\x1BO\x1B[A", {fKey(ch32('O'), EKeyModifier::mc_Alt), Up}, {});
		fCheck("Alt+O And Key Then Up", "\x1BO5\x1B[A", {fKey(ch32('O'), EKeyModifier::mc_Alt), fKey(ch32('5'), EKeyModifier::mc_None, "5"), Up}, {});
		fCheck
			(
				"Alt+O And Keys Without SS3 Key"
				, "\x1BO5z"
				, {fKey(ch32('O'), EKeyModifier::mc_Alt), fKey(ch32('5'), EKeyModifier::mc_None, "5"), fKey(ch32('z'), EKeyModifier::mc_None, "z")}
				, {}
			)
		;
		fCheck("Alt+O Then Key", "\x1BOz", {fKey(ch32('O'), EKeyModifier::mc_Alt), fKey(ch32('z'), EKeyModifier::mc_None, "z")}, {});

		fCheck("rxvt Ctrl+Up", "\x1BOa", {fKey(ch32(EKey::mc_Up), EKeyModifier::mc_Ctrl)}, {});
		fCheck("rxvt Ctrl+Down", "\x1BOb", {fKey(ch32(EKey::mc_Down), EKeyModifier::mc_Ctrl)}, {});
		fCheck("rxvt Ctrl+Right", "\x1BOc", {fKey(ch32(EKey::mc_Right), EKeyModifier::mc_Ctrl)}, {});
		fCheck("rxvt Ctrl+Left", "\x1BOd", {fKey(ch32(EKey::mc_Left), EKeyModifier::mc_Ctrl)}, {});

		fCheck("rxvt Shift+Up", "\x1B[a", {fKey(ch32(EKey::mc_Up), EKeyModifier::mc_Shift)}, {});
		fCheck("rxvt Shift+Left", "\x1B[d", {fKey(ch32(EKey::mc_Left), EKeyModifier::mc_Shift)}, {});

		fCheck("rxvt Shift+PageUp", "\x1B[5$x", {fKey(ch32(EKey::mc_PageUp), EKeyModifier::mc_Shift), fKey(ch32('x'), EKeyModifier::mc_None, "x")}, {});
		fCheck("rxvt Ctrl+Delete", "\x1B[3^", {fKey(ch32(EKey::mc_Delete), EKeyModifier::mc_Ctrl)}, {});
		fCheck("rxvt Ctrl+Shift+Home", "\x1B[7@", {fKey(ch32(EKey::mc_Home), EKeyModifier::mc_Ctrl | EKeyModifier::mc_Shift)}, {});

		// In a mode query, '$' is followed by 'p'. Treating '$' as a key terminator would type the 'p'.
		fCheck("Mode Request Then Key", "\x1B[200$px", {fKey(ch32('x'), EKeyModifier::mc_None, "x")}, {});
		fCheck("ANSI Mode Request Then Key", "\x1B[4$px", {fKey(ch32('x'), EKeyModifier::mc_None, "x")}, {});
		fCheck("rxvt Final With Sub Parameter Then Key", "\x1B[5:1^x", {fKey(ch32('x'), EKeyModifier::mc_None, "x")}, {});

		fCheck("CSI With Intermediate Then Key", "\x1B[ a\x1B[5 ^\x1B[ Ax", {fKey(ch32('x'), EKeyModifier::mc_None, "x")}, {});

		fCheck("Keypad Begin", "\x1BOEx", {fKey(ch32('x'), EKeyModifier::mc_None, "x")}, {});

		fCheck("Keypad Key", "\x1BOj", {fKey(ch32('*'), EKeyModifier::mc_None, "*")}, {});
		fCheck("Keypad Digit", "\x1BOp", {fKey(ch32('0'), EKeyModifier::mc_None, "0")}, {});
		fCheck("Keypad Enter", "\x1BOM", {fKey(ch32(EKey::mc_Enter))}, {});
		fCheck("Keypad Space", "\x1BO x", {fKey(ch32(EKey::mc_Space), EKeyModifier::mc_None, " "), fKey(ch32('x'), EKeyModifier::mc_None, "x")}, {});
		fCheck("Keypad Key With Modifier", "\x1BO5j", {fKey(ch32('*'), EKeyModifier::mc_Ctrl)}, {});
		fCheck("Keypad Enter With Modifier", "\x1BO2M", {fKey(ch32(EKey::mc_Enter), EKeyModifier::mc_Shift)}, {});

		fCheck("Alt+N", "\x1BN", {fKey(ch32('N'), EKeyModifier::mc_Alt)}, {});
		fCheck("Alt+Backslash", "\x1B\\", {fKey(ch32('\\'), EKeyModifier::mc_Alt)}, {});

		fCheck("SS3 With Modifier", "\x1BO5P", {fKey(ch32(EKey::mc_F1), EKeyModifier::mc_Ctrl)}, {});
		fCheck("SS3 With Parameters", "\x1BO1;2P", {fKey(ch32(EKey::mc_F1), EKeyModifier::mc_Shift)}, {});
		fCheck("SS3 With Too Many Parameters", "\x1BO1;2;3Px", {fKey(ch32('x'), EKeyModifier::mc_None, "x")}, {});
		fCheck("SS3 With Another First Parameter", "\x1BO9;2Px", {fKey(ch32('x'), EKeyModifier::mc_None, "x")}, {});
		fCheck("SS3 With Modifier Zero", "\x1BO0Px", {fKey(ch32('x'), EKeyModifier::mc_None, "x")}, {});
		fCheck("Cursor Position Report", "\x1B[12;3Rx", {fKey(ch32('x'), EKeyModifier::mc_None, "x")}, {});
		fCheck("Ctrl+Alt+Backspace", "\x1B\x08", {fKey(ch32(EKey::mc_Backspace), EKeyModifier::mc_Ctrl | EKeyModifier::mc_Alt)}, {});
		fCheck("Bell In A String", "\x1BXa\x07" "b\x1B\\x", {fKey(ch32('x'), EKeyModifier::mc_None, "x")}, {});
		fCheck("Zero Padded Prefixes", "\x1B[01;2A\x1BO01;2P", {fKey(ch32(EKey::mc_Up), EKeyModifier::mc_Shift), fKey(ch32(EKey::mc_F1), EKeyModifier::mc_Shift)}, {});
		fCheck("xterm Prefixed Modifiers", "\x1B[>1;2A", {fKey(ch32(EKey::mc_Up), EKeyModifier::mc_Shift)}, {});
		fCheck("xterm Prefixed Tilde Key", "\x1B[>5;2~", {fKey(ch32(EKey::mc_PageUp), EKeyModifier::mc_Shift)}, {});
		fCheck("Modifier Without Prefix", "\x1B[5A", {fKey(ch32(EKey::mc_Up), EKeyModifier::mc_Ctrl)}, {});
		fCheck("xterm Meta", "\x1B[9A\x1B[>5;9~", {fKey(ch32(EKey::mc_Up), EKeyModifier::mc_Meta), fKey(ch32(EKey::mc_PageUp), EKeyModifier::mc_Meta)}, {});
		fCheck("xterm Functional Key Code", "\x1B[57938;1u", {fKey(ch32(57938))}, {});
		fCheck
			(
				"xterm Other Keys"
				, "\x1B[27;5;9~\x1B[27;2;32~\x1B[27;6;65~\x1B[27;9;8~\x1B[27;1;57938~"
				,
				{
					fKey(ch32(EKey::mc_Tab), EKeyModifier::mc_Ctrl)
					, fKey(ch32(EKey::mc_Space), EKeyModifier::mc_Shift, " ")
					, fKey(ch32('A'), EKeyModifier::mc_Ctrl | EKeyModifier::mc_Shift)
					, fKey(ch32(EKey::mc_Backspace), EKeyModifier::mc_Meta)
					, fKey(ch32(57938))
				}
				, {}
			)
		;
		fCheck("xterm Other Keys Malformed", "\x1B[27;5~\x1B[27;;9~\x1B[27;5;0~\x1B[27;5;1~\x1B[27;5;9;1~x", {fKey(ch32('x'), EKeyModifier::mc_None, "x")}, {});
		fCheck
			(
				"Functional Keys With Text"
				, "\x1B[1;2;97A\x1B[1;2;233D\x1B[5;1;97:98~\x1B[1;2;99Z\x1B[1;5;97;42A\x1B[1;5;A"
				,
				{
					fKey(ch32(EKey::mc_Up), EKeyModifier::mc_Shift, "a")
					, fKey(ch32(EKey::mc_Left), EKeyModifier::mc_Shift, "\xC3\xA9")
					, fKey(ch32(EKey::mc_PageUp), EKeyModifier::mc_None, "ab")
					, fKey(ch32(EKey::mc_Tab), EKeyModifier::mc_Shift, "c")
					, fKey(ch32(EKey::mc_Up), EKeyModifier::mc_Ctrl, "a")
					, fKey(ch32(EKey::mc_Up), EKeyModifier::mc_Ctrl)
				}
				, {}
			)
		;
		fCheck("SS3 Meta", "\x1BO9A", {fKey(ch32(EKey::mc_Up), EKeyModifier::mc_Meta)}, {});
		fCheck("SS3 With Mintty Modifiers", "\x1BO17k\x1BO33k", {fKey(ch32('+'), EKeyModifier::mc_Super), fKey(ch32('+'), EKeyModifier::mc_Hyper)}, {});
		fCheck("SS3 With Modifiers No Terminal Sends", "\x1BO65Ax", {fKey(ch32('x'), EKeyModifier::mc_None, "x")}, {});
		fCheck("SS3 With An Empty Modifier", "\x1BO1;Px", {fKey(ch32('x'), EKeyModifier::mc_None, "x")}, {});
		fCheck("Broken Codepoint After Escape", "\x1B\xE0\x80x", {fKey(ch32('x'), EKeyModifier::mc_None, "x")}, {});
		fCheck("Obsolete Encoding After Escape", "\x1B\xF8\x88\x80\x80\x80x", {fKey(ch32('x'), EKeyModifier::mc_None, "x")}, {});
		fCheck("Encoded Control After Escape", "\x1B\xC2\x85x", {fKey(ch32('x'), EKeyModifier::mc_None, "x")}, {});
		fCheck("Invalid UTF-8", "\xED\xA0\x80\xE0\x81\xA1\xFF\xC3x", {fKey(ch32('x'), EKeyModifier::mc_None, "x")}, {});
		fCheck("Text Without Key Or Text", "\x1B[0u\x1B[0;1;10u\x1B[0;1:3;97ux", {fKey(ch32('x'), EKeyModifier::mc_None, "x")}, {});
		fCheck("Text Without Key", "\x1B[0;1;229u", {fKey(ch32(0), EKeyModifier::mc_None, "\xC3\xA5")}, {});
		fCheck("Character With The Code Of Up", "\xEE\x80\x88", {fKey(ch32(0), EKeyModifier::mc_None, "\xEE\x80\x88")}, {});
		fCheck("Private Use Character Before Insert", "\xEE\x80\x80", {fKey(ch32(0xE000), EKeyModifier::mc_None, "\xEE\x80\x80")}, {});
		fCheck("Private Use Character", "\xEF\xA3\xBF", {fKey(ch32(0xF8FF), EKeyModifier::mc_None, "\xEF\xA3\xBF")}, {});
		fCheck("Character With The Code Of Up After Escape", "\x1B\xEE\x80\x88x", {fKey(ch32('x'), EKeyModifier::mc_None, "x")}, {});
		fCheck("Overlong Character After Escape", "\x1B\xE0\x83\xA9x", {fKey(ch32('x'), EKeyModifier::mc_None, "x")}, {});
		fCheck("Encoded Control Characters", "\xC2\x85\xC0\x8Ax", {fKey(ch32('x'), EKeyModifier::mc_None, "x")}, {});
		fCheck("Overlong Control After Escape", "\x1B\xC0\x8Ax", {fKey(ch32('x'), EKeyModifier::mc_None, "x")}, {});
		fCheck("SS3 With Modifiers Out Of Range", "\x1BO257px", {fKey(ch32('x'), EKeyModifier::mc_None, "x")}, {});
		fCheck("SS3 Without Parameters", "\x1BOP", {fKey(ch32(EKey::mc_F1))}, {});
		fCheck
			(
				"Alt+O And Keys That Are No Parameters"
				, "\x1BO5?P"
				,
				{
					fKey(ch32('O'), EKeyModifier::mc_Alt)
					, fKey(ch32('5'), EKeyModifier::mc_None, "5")
					, fKey(ch32('?'), EKeyModifier::mc_None, "?")
					, fKey(ch32('P'), EKeyModifier::mc_None, "P")
				}
				, {}
			)
		;
		fCheck("Alt+O Then SS3 Down", "\x1BO\x1BOB", {fKey(ch32('O'), EKeyModifier::mc_Alt), fKey(ch32(EKey::mc_Down))}, {});
		fCheck("Alt+] Then Paste", "\x1B]\x1B[200~x\x1B[201~", {fKey(ch32(']'), EKeyModifier::mc_Alt)}, {"x"});
		fCheck
			(
				"Alt+] And Keys Then Up"
				, "\x1B]ab\x1B[A"
				, {fKey(ch32(']'), EKeyModifier::mc_Alt), fKey(ch32('a'), EKeyModifier::mc_None, "a"), fKey(ch32('b'), EKeyModifier::mc_None, "b"), Up}
				, {}
			)
		;

		{
			DMibTestPath("SS3 Split In Parameters");

			CCollectingParser Collector;

			Collector.m_Parser.f_AddInput("\x1BO5");

			DMibExpect(Collector.m_KeyEvents.f_IsEmpty(), ==, true);

			Collector.m_Parser.f_AddInput("P");

			DMibAssert(Collector.m_KeyEvents.f_GetLen(), ==, 1);
			DMibExpect(Collector.m_KeyEvents[0].f_Is(EKey::mc_F1, EKeyModifier::mc_Ctrl), ==, true);
		}

		// Only an isolated byte qualifies for the Latin-1 fallback.
		fCheck("Alt And Lead Byte Then Up", "\x1B\xC3\x1B[A", {fKey(ch32(0xC3), EKeyModifier::mc_Alt), Up}, {});
		fCheck("Escape And Broken Three Byte Codepoint Then Key", "\x1B\xE2\x82x", {fKey(ch32('x'), EKeyModifier::mc_None, "x")}, {});
		fCheck("Alt And Lead Byte Then Key", "\x1B\xE9x", {fKey(ch32(0xE9), EKeyModifier::mc_Alt), fKey(ch32('x'), EKeyModifier::mc_None, "x")}, {});
		fCheck("String Terminated By ST", "\x1B]0;Title\x1B\\x", {fKey(ch32('x'), EKeyModifier::mc_None, "x")}, {});

		co_return {};
	};

	DMibTestSuite("Bracketed Paste") -> TCFuture<void>
	{
		{
			DMibTestPath("Whole");

			CCollectingParser Collector;

			Collector.m_Parser.f_AddInput("x\x1B[200~a\tb\r\x1B[A\x1B[201~y");

			DMibAssert(Collector.m_Pastes.f_GetLen(), ==, 1);
			DMibExpect(Collector.m_Pastes[0], ==, NStr::CStr("a\tb\r\x1B[A"));
			DMibExpect(Collector.m_nKeysBeforePastes[0], ==, 1);

			DMibAssert(Collector.m_KeyEvents.f_GetLen(), ==, 2);
			DMibExpect(Collector.m_KeyEvents[0].m_ScanCode, ==, ch32('x'));
			DMibExpect(Collector.m_KeyEvents[1].m_ScanCode, ==, ch32('y'));
		}

		{
			DMibTestPath("Split");

			CCollectingParser Collector;

			Collector.m_Parser.f_AddInput("\x1B[20");
			Collector.m_Parser.f_AddInput("0~ab\x1B");

			// Inside a paste, a trailing ESC may begin the end marker even after a quiet interval.
			DMibExpect(Collector.m_Parser.f_HasPendingInput(), ==, true);
			DMibExpect(Collector.m_Parser.f_Flush(), ==, true);

			Collector.m_Parser.f_AddInput("[2");
			Collector.m_Parser.f_AddInput("0x\x1B[20");

			DMibExpect(Collector.m_Pastes.f_GetLen(), ==, 0);

			Collector.m_Parser.f_AddInput("1~z");

			DMibAssert(Collector.m_Pastes.f_GetLen(), ==, 1);
			DMibExpect(Collector.m_Pastes[0], ==, NStr::CStr("ab\x1B[20x"));

			DMibAssert(Collector.m_KeyEvents.f_GetLen(), ==, 1);
			DMibExpect(Collector.m_KeyEvents[0].m_ScanCode, ==, ch32('z'));
		}

		{
			DMibTestPath("Unterminated");

			CCollectingParser Collector;

			Collector.m_Parser.f_AddInput("\x1B[200~ab\x1B[20");

			bool bPending = true;
			for (umint iFlush = 1; iFlush < CAnsiEncodingParseInput::mc_nPasteQuietFlushes; ++iFlush)
				bPending = bPending && Collector.m_Parser.f_Flush();

			DMibExpectTrue(bPending);
			DMibExpect(Collector.m_Pastes.f_GetLen(), ==, 0);

			DMibExpect(Collector.m_Parser.f_Flush(), ==, false);

			DMibAssert(Collector.m_Pastes.f_GetLen(), ==, 1);
			DMibExpect(Collector.m_Pastes[0], ==, NStr::CStr("ab\x1B[20"));

			Collector.m_Parser.f_AddInput("z");

			DMibAssert(Collector.m_KeyEvents.f_GetLen(), ==, 1);
			DMibExpect(Collector.m_KeyEvents[0].m_ScanCode, ==, ch32('z'));
		}

		{
			DMibTestPath("Start Marker With Sub Parameter");

			CCollectingParser Collector;

			Collector.m_Parser.f_AddInput("\x1B[200:1~a");

			DMibExpect(Collector.m_Parser.f_HasPendingInput(), ==, false);
			DMibExpect(Collector.m_Pastes.f_GetLen(), ==, 0);
			DMibAssert(Collector.m_KeyEvents.f_GetLen(), ==, 1);
			DMibExpect(Collector.m_KeyEvents[0].m_ScanCode, ==, ch32('a'));
		}

		{
			DMibTestPath("Without Paste Handler");

			TCVector<CKeyEvent> KeyEvents;
			CAnsiEncodingParseInput Parser
				(
					CAnsiEncodingParseInputOptions
					{
						.m_fOnKeyEvent = [&](CKeyEvent &&_KeyEvent)
						{
							KeyEvents.f_InsertLast(fg_Move(_KeyEvent));
						}
					}
				)
			;

			Parser.f_AddInput("\x1B[200~a\x1B[201~");

			DMibAssert(KeyEvents.f_GetLen(), ==, 1);
			DMibExpect(KeyEvents[0].m_ScanCode, ==, ch32('a'));
		}

		co_return {};
	};

	DMibTestSuite("Mouse") -> TCFuture<void>
	{
		CCollectingParser Collector;

		{
			DMibTestPath("Press Release");

			Collector.m_Parser.f_AddInput("\x1B[<0;5;10M\x1B[<0;5;10m");

			DMibExpect(Collector.m_MouseEvents.f_GetLen(), ==, 2);
			DMibExpect(Collector.m_MouseEvents[0].m_EventType == EMouseEventType::mc_Down, ==, true);
			DMibExpect(Collector.m_MouseEvents[0].m_Button == EMouseButton::mc_Left, ==, true);
			DMibExpect(Collector.m_MouseEvents[0].m_CoordX, ==, 4);
			DMibExpect(Collector.m_MouseEvents[0].m_CoordY, ==, 9);
			DMibExpect(Collector.m_MouseEvents[1].m_EventType == EMouseEventType::mc_Up, ==, true);
		}

		{
			DMibTestPath("Wheel");

			Collector.m_MouseEvents.f_Clear();
			Collector.m_Parser.f_AddInput("\x1B[<64;1;1M\x1B[<65;1;1M");

			DMibExpect(Collector.m_MouseEvents.f_GetLen(), ==, 2);
			DMibExpect(Collector.m_MouseEvents[0].m_EventType == EMouseEventType::mc_Wheel, ==, true);
			DMibExpect(Collector.m_MouseEvents[0].m_WheelDelta, ==, 1.0);
			DMibExpect(Collector.m_MouseEvents[1].m_WheelDelta, ==, -1.0);
		}

		{
			DMibTestPath("Modifiers And Motion");

			Collector.m_MouseEvents.f_Clear();
			Collector.m_Parser.f_AddInput("\x1B[<16;2;2M\x1B[<32;3;3M");

			DMibExpect(Collector.m_MouseEvents.f_GetLen(), ==, 2);
			DMibExpect(Collector.m_MouseEvents[0].m_Modifiers == EKeyModifier::mc_Ctrl, ==, true);
			DMibExpect(Collector.m_MouseEvents[0].m_EventType == EMouseEventType::mc_Down, ==, true);
			DMibExpect(Collector.m_MouseEvents[1].m_EventType == EMouseEventType::mc_Move, ==, true);
		}

		co_return {};
	};
}

DMibTestRegister(CAnsiEncodingParseInput_Tests, Malterlib::CommandLine);
