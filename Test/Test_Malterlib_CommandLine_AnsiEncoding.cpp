// Copyright © Unbroken AB
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception

#include <Mib/Core/Core>
#include <Mib/Test/Test>

#include <Mib/CommandLine/AnsiEncoding>
#include <Mib/CommandLine/AnsiEncodingParse>

namespace NMib::NCommandLine
{
	using namespace NStr;

	struct CAnsiEncoding_Tests : public NMib::NTest::CTest
	{
		void f_DoTests();
	};

	void CAnsiEncoding_Tests::f_DoTests()
	{
		DMibTestSuite("StripEncoding")
		{
			DMibExpect
				(
					CAnsiEncodingParse::fs_StripEncoding("Timed out waiting for user\x1B[38;5;231m/\x1B[38;5;212mgroup change\x1B[0m")
					, ==
					, CStr("Timed out waiting for user/group change")
				)
			;
			DMibExpect(CAnsiEncodingParse::fs_StripEncoding("Text\x1B"), ==, CStr("Text"));

			// The bytes after the NUL make an overread visible in the stripped text.
			static constexpr ch8 c_CutOff[] = "Text\x1B[38;5;\0After";

			DMibExpect(CAnsiEncodingParse::fs_StripEncoding(CStr(CAllowNUL(), c_CutOff, sizeof(c_CutOff) - 1)), ==, CStr("Text"));

			static constexpr ch8 c_CutOffAfterBracket[] = "Text\x1B[\0After";

			DMibExpect(CAnsiEncodingParse::fs_StripEncoding(CStr(CAllowNUL(), c_CutOffAfterBracket, sizeof(c_CutOffAfterBracket) - 1)), ==, CStr("Text"));
		};

		DMibTestSuite("LineBreakParsed")
		{
			CAnsiEncodingParse::CParsedText Parsed;

			{
				DMibTestPath("Plain");

				// Plain text: one line, one run, no properties; the run views the source string
				CAnsiEncodingParse::fs_LineBreak("Hello", 10, CAnsiEncoding::EWordWrap_Word, Parsed);

				DMibExpect(Parsed.m_Lines.f_GetLen(), ==, 1);
				DMibExpect(Parsed.m_Lines[0].m_Width, ==, 5);
				DMibExpect(Parsed.m_Lines[0].m_nRuns, ==, 1);
				DMibExpect(Parsed.m_Runs[0].m_Text, ==, CStr("Hello"));
				DMibExpect(Parsed.m_Runs[0].m_Properties == CAnsiEncodingParse::CActiveProperties{}, ==, true);
				DMibExpect(Parsed.m_Source, ==, CStr("Hello"));
				DMibExpect(Parsed.m_Runs[0].m_Text.f_GetStr() == Parsed.m_Source.f_GetStr(), ==, true);
			}

			{
				DMibTestPath("Wrapped");

				// Word wrap produces one run per line for plain text
				CAnsiEncodingParse::fs_LineBreak("Test Testing", 7, CAnsiEncoding::EWordWrap_Word, Parsed);

				DMibExpect(Parsed.m_Lines.f_GetLen(), ==, 2);
				DMibExpect(Parsed.m_Runs[Parsed.m_Lines[0].m_iFirstRun].m_Text, ==, CStr("Test"));
				DMibExpect(Parsed.m_Lines[0].m_Width, ==, 4);
				DMibExpect(Parsed.m_Runs[Parsed.m_Lines[1].m_iFirstRun].m_Text, ==, CStr("Testing"));
				DMibExpect(Parsed.m_Lines[1].m_Width, ==, 7);
			}

			{
				DMibTestPath("Styled");

				// Styled text becomes separate runs carrying the active properties, with the
				// escape sequences stripped from the run text
				CAnsiEncodingParse::fs_LineBreak("A\x1B[1m\x1B[38;2;255;0;0mRed\x1B[0mB", 20, CAnsiEncoding::EWordWrap_Word, Parsed);

				DMibExpect(Parsed.m_Lines.f_GetLen(), ==, 1);
				DMibExpect(Parsed.m_Lines[0].m_Width, ==, 5);
				DMibExpect(Parsed.m_Lines[0].m_nRuns, ==, 3);
				DMibExpect(Parsed.m_Runs[0].m_Text, ==, CStr("A"));
				DMibExpect(Parsed.m_Runs[0].m_Properties == CAnsiEncodingParse::CActiveProperties{}, ==, true);
				DMibExpect(Parsed.m_Runs[1].m_Text, ==, CStr("Red"));
				DMibExpect(Parsed.m_Runs[1].m_Properties.m_Weight ? true : false, ==, true);
				DMibExpect(Parsed.m_Runs[1].m_Properties.m_Weight && Parsed.m_Runs[1].m_Properties.m_Weight->m_Weight == CAnsiEncoding::EWeight::mc_Bold, ==, true);
				DMibExpect(Parsed.m_Runs[1].m_Properties.m_ForegroundColor ? true : false, ==, true);
				DMibExpect(Parsed.m_Runs[1].m_Properties.m_ForegroundColor && Parsed.m_Runs[1].m_Properties.m_ForegroundColor->m_Red == 255, ==, true);
				DMibExpect(Parsed.m_Runs[2].m_Text, ==, CStr("B"));
				DMibExpect(Parsed.m_Runs[2].m_Properties == CAnsiEncodingParse::CActiveProperties{}, ==, true);

				// The source is the stripped text and the styled runs view into it
				DMibExpect(Parsed.m_Source, ==, CStr("ARedB"));
				DMibExpect(Parsed.m_Runs[1].m_Text.f_GetStr() == Parsed.m_Source.f_GetStr() + 1, ==, true);
			}

			{
				DMibTestPath("Ellipsis");

				// The trailing ellipsis is a run of its own viewing constant storage
				CAnsiEncodingParse::fs_LineBreak("Test Testing TestTestTestTest 22", 10, CAnsiEncoding::EWordWrap_Ellipsis, Parsed);

				DMibExpect(Parsed.m_Lines.f_GetLen(), ==, 1);
				DMibExpect(Parsed.m_Lines[0].m_Width, ==, 10);
				DMibExpect(Parsed.m_Lines[0].m_nRuns, ==, 2);
				DMibExpect(Parsed.m_Runs[0].m_Text, ==, CStr("Test Test"));
				DMibExpect(Parsed.m_Runs[1].m_Text, ==, CStr("…"));
			}

			{
				DMibTestPath("WordEllipsis");

				// Continuation lines lead with an ellipsis run before the source view
				CAnsiEncodingParse::fs_LineBreak("TestTestTestTest", 10, CAnsiEncoding::EWordWrap_WordEllipsis, Parsed);

				DMibExpect(Parsed.m_Lines.f_GetLen(), ==, 2);
				DMibExpect(Parsed.m_Lines[0].m_Width, ==, 10);
				DMibExpect(Parsed.m_Lines[0].m_nRuns, ==, 2);
				DMibExpect(Parsed.m_Runs[Parsed.m_Lines[0].m_iFirstRun].m_Text, ==, CStr("TestTestT"));
				DMibExpect(Parsed.m_Runs[Parsed.m_Lines[0].m_iFirstRun + 1].m_Text, ==, CStr("…"));
				DMibExpect(Parsed.m_Lines[1].m_Width, ==, 8);
				DMibExpect(Parsed.m_Lines[1].m_nRuns, ==, 2);
				DMibExpect(Parsed.m_Runs[Parsed.m_Lines[1].m_iFirstRun].m_Text, ==, CStr("…"));
				DMibExpect(Parsed.m_Runs[Parsed.m_Lines[1].m_iFirstRun + 1].m_Text, ==, CStr("estTest"));
			}

			{
				DMibTestPath("CJK");

				// CJK text keeps one cell per codepoint in the parsed widths as well
				CAnsiEncodingParse::fs_LineBreak("日本語のテキスト", 4, CAnsiEncoding::EWordWrap_Character, Parsed);

				DMibExpect(Parsed.m_Lines.f_GetLen(), ==, 2);
				DMibExpect(Parsed.m_Runs[Parsed.m_Lines[0].m_iFirstRun].m_Text, ==, CStr("日本語の"));
				DMibExpect(Parsed.m_Lines[0].m_Width, ==, 4);
				DMibExpect(Parsed.m_Runs[Parsed.m_Lines[1].m_iFirstRun].m_Text, ==, CStr("テキスト"));
				DMibExpect(Parsed.m_Lines[1].m_Width, ==, 4);
			}
		};

		DMibTestSuite("TrailingWhiteSpace")
		{
			struct CCase
			{
				ch8 const *m_pName;
				ch8 const *m_pText;
				ch8 const *m_pPlain;
			};

			for
			(
				CCase const &Case : std::initializer_list<CCase>
				{
					{"Plain", "abc  ", "abc"}
					, {"Split By A Reset", "abc \x1B[;m ", "abc"}
					, {"Weight", "abc\x1B[1m \x1B[;m ", "abc "}
					, {"Foreground", "X\x1B[31m \x1B[;m ", "X "}
					, {"Background", "x\x1B[41m \x1B[0m ", "x "}
					, {"Underline", "\x1B[4mabc \x1B[0m ", "abc "}
					, {"Styled To The End", "\x1B[4mabc  ", "abc  "}
					, {"Styled Tab", "\x1B[4mabc\t", "abc"}
					, {"Styled Tab After A Space", "\x1B[4mabc \t", "abc "}
					, {"Only White Space", "  \x1B[;m ", ""}
				}
			)
			{
				DMibTestPath(Case.m_pName);

				CAnsiEncodingParse::CParsedText Parsed;

				CAnsiEncodingParse::fs_LineBreak(Case.m_pText, 10, CAnsiEncoding::EWordWrap_Word, Parsed);

				auto Plain = CAnsiEncoding(EAnsiEncodingFlag_None).f_LineBreak(Case.m_pText, 10);
				auto Styled = CAnsiEncoding(EAnsiEncodingFlag_Color).f_LineBreak(Case.m_pText, 10);
				umint Width = CStr(Case.m_pPlain).f_GetLen();

				DMibAssert(Parsed.m_Lines.f_GetLen(), ==, 1u);

				CStr ParsedText;
				for (umint iRun = 0; iRun < Parsed.m_Lines[0].m_nRuns; ++iRun)
					ParsedText += Parsed.m_Runs[Parsed.m_Lines[0].m_iFirstRun + iRun].m_Text;

				DMibAssert(Plain.f_GetLen(), ==, 1u);
				DMibAssert(Styled.f_GetLen(), ==, 1u);
				DMibExpect(ParsedText, ==, CStr(Case.m_pPlain));
				DMibExpect(Parsed.m_Lines[0].m_Width, ==, Width);
				DMibExpect(Plain[0], ==, (CAnsiEncoding::CLine{CStr(Case.m_pPlain), Width}));
				DMibExpect(Styled[0].m_Width, ==, Width);
				DMibExpect(CAnsiEncodingParse::fs_StripEncoding(Styled[0].m_String), ==, CStr(Case.m_pPlain));
			}
		};

		DMibTestSuite("WhiteSpaceAtTheLimit")
		{
			using EWrap = CAnsiEncoding::EWordWrap;

			struct CCase
			{
				ch8 const *m_pName;
				ch8 const *m_pText;
				umint m_Length;
				EWrap m_WordWrap;
				NContainer::TCVector<CStr> m_Lines;
			};

			for
			(
				CCase const &Case : std::initializer_list<CCase>
				{
					{"Word At The End", "abc  ", 3, EWrap::EWordWrap_Word, {"abc"}}
					, {"Word Before A Line Break", "abc  \r\nde", 3, EWrap::EWordWrap_Word, {"abc", "de"}}
					, {"Word Before The Last Line Break", "abc \n", 3, EWrap::EWordWrap_Word, {"abc", ""}}
					, {"Word Between Words", "a   bc", 2, EWrap::EWordWrap_Word, {"a", "bc"}}
					, {"Character", "abc     \nde", 3, EWrap::EWordWrap_Character, {"abc", "de"}}
					, {"None", "abc \nde", 3, EWrap::EWordWrap_None, {"abc", "de"}}
					, {"Ellipsis", "abc \nde", 3, EWrap::EWordWrap_Ellipsis, {"abc", "de"}}
					, {"Word Ellipsis", "abc ", 3, EWrap::EWordWrap_WordEllipsis, {"abc"}}
					, {"Character Ellipsis", "abc ", 3, EWrap::EWordWrap_CharacterEllipsis, {"abc"}}
					, {"Ellipsis Before More Text", "abc d", 3, EWrap::EWordWrap_Ellipsis, {"ab…"}}
					, {"Word That Fits", "a bc def", 4, EWrap::EWordWrap_Word, {"a bc", "def"}}
					, {"Word Ellipsis After A Word That Fits", "abc   def", 3, EWrap::EWordWrap_WordEllipsis, {"abc", "def"}}
					, {"Word Ellipsis In A Word", "abcd", 3, EWrap::EWordWrap_WordEllipsis, {"ab…", "…cd"}}
					, {"Separator In The Last Cell", "a bc def", 5, EWrap::EWordWrap_Word, {"a bc", "def"}}
					, {"Character Ellipsis After A Word That Fits", "abc def", 3, EWrap::EWordWrap_CharacterEllipsis, {"abc", "def"}}
					, {"Word Ellipsis Before A Marked Space", "abc \u0301d", 3, EWrap::EWordWrap_WordEllipsis, {"abc", " \u0301d"}}
					, {"Word Ellipsis At A Marked Space", "ab \u0301cd", 3, EWrap::EWordWrap_WordEllipsis, {"ab", " \u0301cd"}}
					, {"Character Ellipsis At A Marked Space", "ab \u0301cd", 3, EWrap::EWordWrap_CharacterEllipsis, {"ab", " \u0301cd"}}
					, {"Word After A Marked Space", "ab \u0301cd", 4, EWrap::EWordWrap_Word, {"ab", " \u0301cd"}}
					, {"Separator Before A Marked Space", "a  \u0301bc", 4, EWrap::EWordWrap_WordEllipsis, {"a", " \u0301bc"}}
					, {"Adjacent Marked Spaces", "a \u0301 \u0301bc", 4, EWrap::EWordWrap_Word, {"a", " \u0301 \u0301bc"}}
					, {"Word Ellipsis Adjacent Marked Spaces", "a \u0301 \u0301bc", 4, EWrap::EWordWrap_WordEllipsis, {"a", " \u0301 \u0301bc"}}
					, {"Limit Between Marked Spaces", "aa \u0301 \u0301b", 3, EWrap::EWordWrap_Word, {"aa", " \u0301 \u0301b"}}
					, {"Marked Space After A Leading Mark", "\u0301 \u0301abc", 3, EWrap::EWordWrap_Word, {"\u0301 \u0301ab", "c"}}
					, {"Marked Space After Indentation", "   \u0301ab", 3, EWrap::EWordWrap_Word, {"", " \u0301ab"}}
					, {"Word Ellipsis Marked Space After Indentation", "  \u0301ab", 3, EWrap::EWordWrap_WordEllipsis, {"", " \u0301ab"}}
					, {"Character Ellipsis After A Marked Space", "ab \u0301cd", 4, EWrap::EWordWrap_CharacterEllipsis, {"ab", " \u0301cd"}}
					, {"Word Ellipsis After Indentation", "  AB", 3, EWrap::EWordWrap_WordEllipsis, {"  …", "…AB"}}
					, {"Character Ellipsis After Indentation", "  AB", 3, EWrap::EWordWrap_CharacterEllipsis, {"  …", "…AB"}}
					, {"Ellipsis After Indentation", "  AB", 3, EWrap::EWordWrap_Ellipsis, {"  …"}}
					, {"Ellipsis Within Indentation", "    AB", 3, EWrap::EWordWrap_Ellipsis, {"  …"}}
					, {"Character Ellipsis Between Words", "a bcd", 3, EWrap::EWordWrap_CharacterEllipsis, {"a", "bcd"}}
					, {"Indentation", "    abc", 3, EWrap::EWordWrap_Word, {"", " ab", "c"}}
					, {"Word Ellipsis Indentation", "    X", 3, EWrap::EWordWrap_WordEllipsis, {"", " X"}}
					, {"Character Ellipsis Indentation", "    X", 3, EWrap::EWordWrap_CharacterEllipsis, {"", " X"}}
					, {"Styled Word", "abc\x1B[41m \x1B[0m", 3, EWrap::EWordWrap_Word, {"abc", " "}}
					, {"Styled Separator", "abc\x1B[41m \x1B[0mdef", 3, EWrap::EWordWrap_Word, {"abc", "def"}}
					, {"Styled Character Ellipsis", "abc\x1B[41m  \x1B[0m", 3, EWrap::EWordWrap_CharacterEllipsis, {"abc", "  "}}
					, {"Styled In The Last Cells", "a\x1B[41m   \x1B[0mX", 3, EWrap::EWordWrap_CharacterEllipsis, {"a  ", " X"}}
					, {"Styled White Space Only", "\x1B[41m    \x1B[0m", 3, EWrap::EWordWrap_CharacterEllipsis, {"   ", " "}}
					, {"Styled Character", "abc\x1B[41m \x1B[0m", 3, EWrap::EWordWrap_Character, {"abc", " "}}
					, {"Styled Before Unstyled", "abc\x1B[41m \x1B[0m   ", 3, EWrap::EWordWrap_Character, {"abc", " "}}
					, {"Styled Ellipsis", "abc\x1B[41m \x1B[0m\nde", 3, EWrap::EWordWrap_Ellipsis, {"ab…", "de"}}
				}
			)
			{
				DMibTestPath(Case.m_pName);

				NContainer::TCVector<CAnsiEncoding::CLine> Expected;
				for (auto const &Line : Case.m_Lines)
				{
					// U+0301 is the only combining mark in these cases.
					umint Width = 0;
					for (ch32 Char : CUStr(Line))
						Width += Char != 0x301;

					Expected.f_InsertLast(CAnsiEncoding::CLine{Line, Width});
				}

				CAnsiEncodingParse::CParsedText Parsed;

				CAnsiEncodingParse::fs_LineBreak(Case.m_pText, Case.m_Length, Case.m_WordWrap, Parsed);

				NContainer::TCVector<CAnsiEncoding::CLine> ParsedLines;
				for (auto const &Line : Parsed.m_Lines)
				{
					CStr Text;
					for (umint iRun = 0; iRun < Line.m_nRuns; ++iRun)
						Text += Parsed.m_Runs[Line.m_iFirstRun + iRun].m_Text;

					ParsedLines.f_InsertLast(CAnsiEncoding::CLine{Text, Line.m_Width});
				}

				DMibExpect(CAnsiEncoding(EAnsiEncodingFlag_None).f_LineBreak(Case.m_pText, Case.m_Length, Case.m_WordWrap), ==, Expected);
				DMibExpect(ParsedLines, ==, Expected);
			}
		};

		DMibTestSuite("WrapKeepsWhatShows")
		{
			using EWrap = CAnsiEncoding::EWordWrap;

			// Word wrapping may discard styled separators. Character wrapping must preserve them.
			// Both must preserve every letter and every space carrying a combining mark.
			ch8 const *Pieces[] = {"a", " ", "\x1B[48;2;10;20;30m \x1B[0m", " \u0301"};
			constexpr umint c_nPieces = 4;
			constexpr umint c_MaxPieces = 6;

			auto fHasBackground = [](CAnsiEncodingParse::CActiveProperties const &_Properties) -> bool
				{
					auto const &Background = _Properties.m_BackgroundColor;

					if (!Background || !Background->m_bEnabled || _Properties.m_ForegroundColor)
						return false;

					return Background->m_Red == 10 && Background->m_Green == 20 && Background->m_Blue == 30;
				}
			;

			for (EWrap WordWrap : {EWrap::EWordWrap_Word, EWrap::EWordWrap_WordEllipsis, EWrap::EWordWrap_Character, EWrap::EWordWrap_CharacterEllipsis})
			{
				DMibTestPath("Mode {}"_f << umint(WordWrap));

				bool bKeepsStyled = WordWrap == EWrap::EWordWrap_Character || WordWrap == EWrap::EWordWrap_CharacterEllipsis;
				CStr FirstWrong;

				umint nTexts = 1;
				for (umint nInText = 1; nInText <= c_MaxPieces; ++nInText)
				{
					nTexts *= c_nPieces;

					for (umint iText = 0; iText < nTexts; ++iText)
					{
						CStr Text;
						umint nLetters = 0;
						umint nStyled = 0;
						umint nMarked = 0;

						for (umint iPiece = 0, Rest = iText; iPiece < nInText; ++iPiece, Rest /= c_nPieces)
						{
							umint Piece = Rest % c_nPieces;
							Text += Pieces[Piece];
							nLetters += Piece == 0;
							nStyled += Piece == 2;
							nMarked += Piece == 3;
						}

						CAnsiEncodingParse::CParsedText Parsed;

						CAnsiEncodingParse::fs_LineBreak(Text, 3, WordWrap, Parsed);

						// Count only runs referenced by a line. An unreferenced run never reaches the renderer.
						bool bFits = true;
						for (auto const &Line : Parsed.m_Lines)
						{
							umint nCells = 0;
							umint nAllRuns = Parsed.m_Runs.f_GetLen();

							if (Line.m_nRuns > nAllRuns || Line.m_iFirstRun > nAllRuns - Line.m_nRuns)
							{
								bFits = false;

								break;
							}

							for (umint iRun = 0; iRun < Line.m_nRuns; ++iRun)
							{
								auto const &Run = Parsed.m_Runs[Line.m_iFirstRun + iRun];
								bool bStyled = fHasBackground(Run.m_Properties);

								ch32 Previous = 0;
								for (ch32 Char : CUStr(CStr(Run.m_Text)))
								{
									nCells += Char != 0x301;
									nLetters -= Char == 'a';
									nMarked -= Char == 0x301 && Previous == ' ';
									nStyled -= bStyled && Char == ' ';
									Previous = Char;
								}
							}

							bFits = bFits && nCells <= 3 && Line.m_Width == nCells;
						}

						if ((!bFits || nLetters || nMarked || (bKeepsStyled && nStyled)) && FirstWrong.f_IsEmpty())
							FirstWrong = Text;
					}
				}

				DMibExpect(FirstWrong, ==, CStr());
			}
		};

		DMibTestSuite("LineBreak")
		{
			CAnsiEncoding AnsiEncoding(EAnsiEncodingFlag_Color | EAnsiEncodingFlag_BoxDrawing | EAnsiEncodingFlag_Color24Bit);

			DMibExpect(AnsiEncoding.f_LineBreak("\n\nTest\n", 10), ==, (NContainer::TCVector<CAnsiEncoding::CLine>{{"", 0}, {"", 0}, {"Test", 4}, {"", 0}}));

			// Multi byte UTF-8: every codepoint is one cell, so CJK text breaks per codepoint
			DMibExpect(AnsiEncoding.f_LineBreak("中文字符", 10), ==, (NContainer::TCVector<CAnsiEncoding::CLine>{{"中文字符", 4}}));
			DMibExpect(AnsiEncoding.f_LineBreak("日本語のテキスト", 4, CAnsiEncoding::EWordWrap_Character), ==, (NContainer::TCVector<CAnsiEncoding::CLine>{{"日本語の", 4}, {"テキスト", 4}}));

			// Combining characters attach to the preceding cell and do not add to the width
			DMibExpect(AnsiEncoding.f_LineBreak("xe\u0301y", 10), ==, (NContainer::TCVector<CAnsiEncoding::CLine>{{"xe\u0301y", 3}}));

			DMibExpect(AnsiEncoding.f_LineBreak("e\u0301", 1, CAnsiEncoding::EWordWrap_None), ==, (NContainer::TCVector<CAnsiEncoding::CLine>{{"e\u0301", 1}}));
			DMibExpect
				(
					AnsiEncoding.f_LineBreak("e\u0301a\u0308\u0301b", 1, CAnsiEncoding::EWordWrap_Character)
					, ==
					, (NContainer::TCVector<CAnsiEncoding::CLine>{{"e\u0301", 1}, {"a\u0308\u0301", 1}, {"b", 1}})
				)
			;
			DMibExpect(AnsiEncoding.f_LineBreak("e\u0301\nx", 10), ==, (NContainer::TCVector<CAnsiEncoding::CLine>{{"e\u0301", 1}, {"x", 1}}));

			for (auto WordWrap : {CAnsiEncoding::EWordWrap_Character, CAnsiEncoding::EWordWrap_Word, CAnsiEncoding::EWordWrap_Ellipsis, CAnsiEncoding::EWordWrap_CharacterEllipsis})
			{
				DMibTestPath("Full Line {}"_f << umint(WordWrap));

				DMibExpect(AnsiEncoding.f_LineBreak("abe\u0301\nx", 3, WordWrap), ==, (NContainer::TCVector<CAnsiEncoding::CLine>{{"abe\u0301", 3}, {"x", 1}}));
			}

			DMibExpect(AnsiEncoding.f_LineBreak("a\x1B[31\nb", 10), ==, (NContainer::TCVector<CAnsiEncoding::CLine>{{"a", 1}, {"b", 1}}));

			// The parser consumes Backspace with the malformed CSI. The '$' in the second sequence rules out SGR.
			DMibExpect(AnsiEncoding.f_LineBreak("a\x1B[31\bb", 10), ==, (NContainer::TCVector<CAnsiEncoding::CLine>{{"ab", 2}}));
			DMibExpect(CAnsiEncoding(EAnsiEncodingFlag_Color).f_LineBreak("a\x1B[31$mb", 10), ==, (NContainer::TCVector<CAnsiEncoding::CLine>{{"ab", 2}}));

			DMibExpect(CAnsiEncodingParse::fs_StripEncoding("a\x1B[31\x1B[32mb"), ==, NStr::CStr("ab"));
			DMibExpect(AnsiEncoding.f_LineBreak("a\x1B[31\xC3\xA9", 10), ==, (NContainer::TCVector<CAnsiEncoding::CLine>{{"a\xC3\xA9", 2}}));

			CAnsiEncoding ColorEncoding(EAnsiEncodingFlag_Color);

			DMibExpect(ColorEncoding.f_LineBreak("a\x1B[31\x1B[32mb", 10), ==, ColorEncoding.f_LineBreak("a\x1B[32mb", 10));

			DMibExpect(ColorEncoding.f_LineBreak("\x1B[31?mX", 10), ==, (NContainer::TCVector<CAnsiEncoding::CLine>{{"X", 1}}));
			DMibExpect(ColorEncoding.f_LineBreak("a\x1B[31;>4;2mb", 10), ==, (NContainer::TCVector<CAnsiEncoding::CLine>{{"ab", 2}}));

			// The empty fields here stand for SGR 0. An empty palette index in 38;5; leaves the style unchanged.
			DMibExpect(ColorEncoding.f_LineBreak("\x1B[1m\x1B[;31mB", 10), ==, ColorEncoding.f_LineBreak("\x1B[1m\x1B[0;31mB", 10));
			DMibExpect(ColorEncoding.f_LineBreak("\x1B[31ma\x1B[31;mb", 10), ==, ColorEncoding.f_LineBreak("\x1B[31ma\x1B[31;0mb", 10));
			DMibExpect(ColorEncoding.f_LineBreak("\x1B[31ma\x1B[mb\x1B[1mc", 10), ==, ColorEncoding.f_LineBreak("\x1B[31ma\x1B[0mb\x1B[1mc", 10));

			// After conversion to uint32, the parser ignores palette indices above 255 and caps RGB components at 255.
			DMibExpect(ColorEncoding.f_LineBreak("\x1B[38;5;257m\x1B[38:5:256mX", 10), ==, (NContainer::TCVector<CAnsiEncoding::CLine>{{"X", 1}}));
			DMibExpect(ColorEncoding.f_LineBreak("\x1B[38;2;256;0;0mX", 10), ==, ColorEncoding.f_LineBreak("\x1B[38;2;255;0;0mX", 10));

			CAnsiEncoding TrueColorEncoding(EAnsiEncodingFlag_Color | EAnsiEncodingFlag_Color24Bit);

			DMibExpect(TrueColorEncoding.f_LineBreak("\x1B[38:3::100:300:0:0mX", 10), ==, TrueColorEncoding.f_LineBreak("\x1B[38;2;0;255;255mX", 10));
			DMibExpect(TrueColorEncoding.f_LineBreak("\x1B[38:3::0:2:0:0mX", 10), ==, TrueColorEncoding.f_LineBreak("\x1B[38;2;0;255;255mX", 10));

			DMibExpect(ColorEncoding.f_LineBreak("\x1B[31m\x1B[38;5;mX", 10), ==, ColorEncoding.f_LineBreak("\x1B[31mX", 10));

			DMibExpect(ColorEncoding.f_LineBreak("\x1B[31m\x1B[38;5;:mX", 10), ==, ColorEncoding.f_LineBreak("\x1B[31mX", 10));
			DMibExpect(ColorEncoding.f_LineBreak("\x1B[31m\x1B[38;2;0;255;mX", 10), ==, ColorEncoding.f_LineBreak("\x1B[31mX", 10));

			DMibExpect(ColorEncoding.f_LineBreak("\x1B[31m\x1B[38;2;0;255;:mX", 10), ==, ColorEncoding.f_LineBreak("\x1B[31mX", 10));
			DMibExpect(ColorEncoding.f_LineBreak("\x1B[31m\x1B[38:2::0:255:mX", 10), ==, ColorEncoding.f_LineBreak("\x1B[31mX", 10));
			DMibExpect(ColorEncoding.f_LineBreak("\x1B[38;05;196mX", 10), ==, ColorEncoding.f_LineBreak("\x1B[38:5:196mX", 10));
			DMibExpect(TrueColorEncoding.f_LineBreak("\x1B[38;05;196mX", 10), ==, TrueColorEncoding.f_LineBreak("\x1B[38;2;255;0;0mX", 10));

			// The 9 here selects an unknown color type. As a separate SGR parameter it would enable strikeout.
			DMibExpect(ColorEncoding.f_LineBreak("\x1B[38;9mX", 10), ==, (NContainer::TCVector<CAnsiEncoding::CLine>{{"X", 1}}));

			// Only bold brightens a basic foreground. Dim and shadowed text use the original color.
			DMibExpect(ColorEncoding.f_LineBreak("\x1B[1;31mA", 10), ==, ColorEncoding.f_LineBreak("\x1B[1;91mA", 10));
			DMibExpect(ColorEncoding.f_LineBreak("\x1B[1;31mA\x1B[2mB", 10), ==, ColorEncoding.f_LineBreak("\x1B[1;91mA\x1B[2;31mB", 10));
			DMibExpect(ColorEncoding.f_LineBreak("\x1B[31;1:2mA", 10), ==, ColorEncoding.f_LineBreak("\x1B[1:2;31mA", 10));
			DMibExpect(ColorEncoding.f_LineBreak("\x1B[31;1:2mA", 10), ==, ColorEncoding.f_LineBreak("\x1B[31;1:02mA", 10));
			DMibExpect(ColorEncoding.f_LineBreak("\x1B[31;1:2mA", 10), !=, ColorEncoding.f_LineBreak("\x1B[1:2;91mA", 10));
			DMibExpect(ColorEncoding.f_LineBreak("\x1B[31;1:2mA", 10), !=, ColorEncoding.f_LineBreak("\x1B[1:2mA", 10));
			DMibExpect(ColorEncoding.f_LineBreak("\x1B[31;1:2mA", 10), !=, ColorEncoding.f_LineBreak("\x1B[31mA", 10));
			DMibExpect(ColorEncoding.f_LineBreak("\x1B[31;1:2mA", 10), !=, ColorEncoding.f_LineBreak("\x1B[31;2mA", 10));

			auto fParsedProperties = [](CStr const &_Text)
				{
					CAnsiEncodingParse::CParsedText Parsed;

					CAnsiEncodingParse::fs_LineBreak(_Text, 10, CAnsiEncoding::EWordWrap_Word, Parsed);

					return Parsed.m_Runs.f_GetLen() ? Parsed.m_Runs[0].m_Properties : CAnsiEncodingParse::CActiveProperties();
				}
			;

			CAnsiEncodingParse::CActiveProperties Shadowed = fParsedProperties("\x1B[31;1:02mA");
			CAnsiEncodingParse::CActiveProperties Red = fParsedProperties("\x1B[31mA");
			auto WrittenLines = TrueColorEncoding.f_LineBreak("\x1B[31;1:02mA", 10);

			DMibAssert(WrittenLines.f_GetLen(), ==, 1u);

			CAnsiEncodingParse::CActiveProperties Written = fParsedProperties(WrittenLines[0].m_String);

			DMibAssertTrue(bool(Shadowed.m_Weight));
			DMibExpectTrue(Shadowed.m_Weight->m_Weight == CAnsiEncoding::EWeight::mc_Shadowed);
			DMibExpectTrue(bool(Red.m_ForegroundColor));
			DMibExpectTrue(Shadowed.m_ForegroundColor == Red.m_ForegroundColor);
			DMibAssertTrue(bool(Written.m_Weight));
			DMibExpectTrue(Written.m_Weight->m_Weight == CAnsiEncoding::EWeight::mc_Shadowed);
			DMibExpectTrue(Written.m_ForegroundColor == Red.m_ForegroundColor);

			auto fEllipsisProperties = [](ch8 const *_pName, CStr const &_Text)
				{
					DMibTestPath(_pName);

					CAnsiEncodingParse::CParsedText Parsed;

					CAnsiEncodingParse::fs_LineBreak(_Text, 3, CAnsiEncoding::EWordWrap_Ellipsis, Parsed);

					DMibAssertTrue(!Parsed.m_Runs.f_IsEmpty());
					DMibAssert(CStr(Parsed.m_Runs.f_GetLast().m_Text), ==, CStr("…"));

					return Parsed.m_Runs.f_GetLast().m_Properties;
				}
			;

			DMibExpectTrue(fEllipsisProperties("Cut After A Space", "\x1B[31mA\x1B[0m bc") == CAnsiEncodingParse::CActiveProperties());
			DMibExpectTrue(fEllipsisProperties("Cut At A Reset", "\x1B[31mAB\x1B[0mCD") == CAnsiEncodingParse::CActiveProperties());

			CAnsiEncodingParse::CParsedText Continued;

			CAnsiEncodingParse::fs_LineBreak("\x1B[31mabcd", 3, CAnsiEncoding::EWordWrap_WordEllipsis, Continued);

			DMibAssert(Continued.m_Lines.f_GetLen(), ==, 2u);
			DMibAssertTrue(Continued.m_Lines[1].m_nRuns != 0);
			DMibExpect(CStr(Continued.m_Runs[Continued.m_Lines[1].m_iFirstRun].m_Text), ==, CStr("…"));
			DMibExpectTrue(Continued.m_Runs[Continued.m_Lines[1].m_iFirstRun].m_Properties == Red);

			DMibExpectTrue(fEllipsisProperties("Cut In Styled Text", "\x1B[31mABCD") == Red);
			DMibExpect(ColorEncoding.f_LineBreak("\x1B[1;31mA\x1B[22mB", 10), ==, ColorEncoding.f_LineBreak("\x1B[1;31mA\x1B[22;31mB", 10));
			DMibExpect(ColorEncoding.f_LineBreak("\x1B[31;44;1mX", 10), ==, ColorEncoding.f_LineBreak("\x1B[44;1;31mX", 10));

			// CSI > 4 ; 2 m sets xterm's modifyOtherKeys mode.
			DMibExpect(CAnsiEncoding(EAnsiEncodingFlag_Color).f_LineBreak("a\x1B[>4;2mb", 10), ==, (NContainer::TCVector<CAnsiEncoding::CLine>{{"ab", 2}}));

			DMibExpect(AnsiEncoding.f_LineBreak("a\nbc", 1, CAnsiEncoding::EWordWrap_Ellipsis), ==, (NContainer::TCVector<CAnsiEncoding::CLine>{{"a", 1}, {"…", 1}}));

			DMibExpect(AnsiEncoding.f_LineBreak("a  \u0301b", 3, CAnsiEncoding::EWordWrap_Word), ==, (NContainer::TCVector<CAnsiEncoding::CLine>{{"a", 1}, {" \u0301b", 2}}));
			DMibExpect(AnsiEncoding.f_LineBreak("\u0301x", 1, CAnsiEncoding::EWordWrap_None), ==, (NContainer::TCVector<CAnsiEncoding::CLine>{{"\u0301x", 1}}));

			// A leading mark has no base, so the next space still counts as indentation.
			DMibExpect(AnsiEncoding.f_LineBreak("\u0301 abc", 3, CAnsiEncoding::EWordWrap_Word), ==, (NContainer::TCVector<CAnsiEncoding::CLine>{{"\u0301 ab", 3}, {"c", 1}}));

			// A mark on a space makes it visible, so the following space separates words.
			DMibExpect(AnsiEncoding.f_LineBreak(" \u0301 abc", 3, CAnsiEncoding::EWordWrap_Word), ==, (NContainer::TCVector<CAnsiEncoding::CLine>{{" \u0301", 1}, {"abc", 3}}));

			// C0 8A is an overlong encoding of LF. Both bytes belong to the same line.
			auto OverlongLines = AnsiEncoding.f_LineBreak("a\xC0\x8A" "b", 10);

			DMibAssert(OverlongLines.f_GetLen(), ==, 1u);
			DMibExpect(OverlongLines[0].m_String, ==, CStr("a\xC0\x8A" "b"));

			DMibExpect
				(
					AnsiEncoding.f_LineBreak("\n\nTest Testing TestTestTestTest 22\n", 10, CAnsiEncoding::EWordWrap_Word)
					, ==
					, (NContainer::TCVector<CAnsiEncoding::CLine>{{"", 0}, {"", 0}, {"Test", 4}, {"Testing", 7}, {"TestTestTe", 10}, {"stTest 22", 9}, {"", 0}})
				)
			;
			DMibExpect
				(
					AnsiEncoding.f_LineBreak("\n\nTest Testing TestTestTestTest 22\n", 10, CAnsiEncoding::EWordWrap_Character)
					, ==
					, (NContainer::TCVector<CAnsiEncoding::CLine>{{"", 0}, {"", 0}, {"Test Testi", 10}, {"ng TestTes", 10}, {"tTestTest", 9}, {"22", 2}, {"", 0}})
				)
			;
			DMibExpect
				(
					AnsiEncoding.f_LineBreak("Test Testing TestTestTestTest 22", 10, CAnsiEncoding::EWordWrap_Ellipsis)
					, ==
					, (NContainer::TCVector<CAnsiEncoding::CLine>{{"Test Test…", 10}})
				)
			;
			DMibExpect(AnsiEncoding.f_LineBreak("Test Testing TestTestTestTest 22", 10, CAnsiEncoding::EWordWrap_None), ==, (NContainer::TCVector<CAnsiEncoding::CLine>{{"Test Testi", 10}}));
			DMibExpect
				(
					AnsiEncoding.f_LineBreak("\n\nTest Testing TestTestTestTest 22\n", 10, CAnsiEncoding::EWordWrap_WordEllipsis)
					, ==
					, (NContainer::TCVector<CAnsiEncoding::CLine>{{"", 0}, {"", 0}, {"Test", 4}, {"Testing", 7}, {"TestTestT…", 10}, {"…estTest", 8}, {"22", 2}, {"", 0}})
				)
			;
			DMibExpect
				(
					AnsiEncoding.f_LineBreak("Test\n{\n    TestValue \"Value\"\n}\n", 10, CAnsiEncoding::EWordWrap_WordEllipsis)
					, ==
					, (NContainer::TCVector<CAnsiEncoding::CLine>{{"Test", 4}, {"{", 1}, {"    TestV…", 10}, {"…alue", 5}, {"\"Value\"", 7}, {"}", 1}, {"", 0}})
				)
			;
			DMibExpect
				(
					AnsiEncoding.f_LineBreak("Test\n{\n    TestValue \"Value\"\n}\n", 10, CAnsiEncoding::EWordWrap_CharacterEllipsis)
					, ==
					, (NContainer::TCVector<CAnsiEncoding::CLine>{{"Test", 4}, {"{", 1}, {"    TestV…", 10}, {"…alue \"Va…", 10}, {"…lue\"", 5}, {"}", 1}, {"", 0}})
				)
			;
			DMibExpect
				(
					AnsiEncoding.f_LineBreak("Test\n{\n    TestValue \"Value\"\n}\n", 10, CAnsiEncoding::EWordWrap_Ellipsis)
					, ==
					, (NContainer::TCVector<CAnsiEncoding::CLine>{{"Test", 4}, {"{", 1}, {"    TestV…", 10}, {"}", 1}, {"", 0}})
				)
			;
			DMibExpect
				(
					AnsiEncoding.f_LineBreak("Test\n{\n    TestValue \"Value\"\n}\n", 10, CAnsiEncoding::EWordWrap_None)
					, ==
					, (NContainer::TCVector<CAnsiEncoding::CLine>{{"Test", 4}, {"{", 1}, {"    TestVa", 10}, {"}", 1}, {"", 0}})
				)
			;
		};
	}
	DMibTestRegister(CAnsiEncoding_Tests, Malterlib::CommandLine);
}
