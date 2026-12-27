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

			// An invalid base key leaves the primary key intact.
			Collector.m_KeyEvents.f_Clear();
			Collector.m_Parser.f_AddInput("\x1B[1089::99?;5u\x1B[1089::1114112;5u\x1B[1089::99999999999999999999;5u");

			DMibAssert(Collector.m_KeyEvents.f_GetLen(), ==, 3);
			DMibExpect(Collector.m_KeyEvents[0].m_BaseLayoutKey, ==, ch32(0));
			DMibExpect(Collector.m_KeyEvents[1].m_BaseLayoutKey, ==, ch32(0));
			DMibExpect(Collector.m_KeyEvents[2].m_BaseLayoutKey, ==, ch32(0));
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
			DMibTestPath("Release Event");

			Collector.m_KeyEvents.f_Clear();
			Collector.m_Parser.f_AddInput("\x1B[97;1:3u");

			DMibExpect(Collector.m_KeyEvents.f_GetLen(), ==, 1);
			DMibExpect(Collector.m_KeyEvents[0].m_ScanCode, ==, ch32('a'));
			DMibExpect(Collector.m_KeyEvents[0].m_EventType == EKeyEventType::mc_Release, ==, true);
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

			auto fCheckAlt = [&](NStr::CStr const &_Input, ch32 _Character)
				{
					DMibTestPath(_Input.f_Extract(1));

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

			fCheckAlt("\x1B[", ch32('['));
			fCheckAlt("\x1BO", ch32('O'));
			fCheckAlt("\x1B]", ch32(']'));
			fCheckAlt("\x1BP", ch32('P'));
			fCheckAlt("\x1BX", ch32('X'));
			fCheckAlt("\x1B^", ch32('^'));
			fCheckAlt("\x1B_", ch32('_'));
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

			// E2 82 lacks its final byte. Only E2 contributes to the Alt shortcut.
			bool bFirstFlushPending = Collector.m_Parser.f_Flush();
			bool bSecondFlushPending = Collector.m_Parser.f_Flush();

			DMibExpect(bFirstFlushPending, ==, true);
			DMibExpect(bSecondFlushPending, ==, false);

			Collector.m_Parser.f_AddInput("x");

			DMibAssert(Collector.m_KeyEvents.f_GetLen(), ==, 2);
			DMibExpect(Collector.m_KeyEvents[0].m_ScanCode, ==, ch32(0xE2));
			DMibExpect(Collector.m_KeyEvents[0].m_Modifiers == EKeyModifier::mc_Alt, ==, true);
			DMibExpect(Collector.m_KeyEvents[1].m_ScanCode, ==, ch32('x'));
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

			auto fCheckRecovers = [&](NStr::CStr const &_Input, NStr::CStr const &_Keys)
				{
					DMibTestPath(_Input.f_Extract(1));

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
			fCheckRecovers("\x1B]a", "]a");
			fCheckRecovers("\x1B[1", "[1");
			fCheckRecovers("\x1BPxy", "Pxy");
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

		// The byte that interrupts UTF-8 can itself start an arrow key.
		fCheck("Alt And Lead Byte Then Up", "\x1B\xC3\x1B[A", {fKey(ch32(0xC3), EKeyModifier::mc_Alt), Up}, {});
		fCheck("Alt And Broken Three Byte Codepoint Then Key", "\x1B\xE2\x82x", {fKey(ch32(0xE2), EKeyModifier::mc_Alt), fKey(ch32('x'), EKeyModifier::mc_None, "x")}, {});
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

			for (umint iFlush = 1; iFlush < CAnsiEncodingParseInput::mc_nPasteQuietFlushes; ++iFlush)
			{
				if (!Collector.m_Parser.f_Flush())
					break;
			}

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
