// Copyright © Unbroken AB
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception

#include "Malterlib_CommandLine_AnsiEncodingParseInput.h"

namespace NMib::NCommandLine
{
	using namespace NMib::NStr;

	// https://invisible-island.net/xterm/ctlseqs/ctlseqs.html
	// https://sw.kovidgoyal.net/kitty/keyboard-protocol/

	namespace
	{
		// Return no value for an empty field, a field containing nondigits or a value above 999999999.
		NStorage::TCOptional<int32> fg_ParseDecimalField(CStrPtr const &_Field)
		{
			constexpr int32 c_MaxValue = 999'999'999;

			umint nDigits = _Field.f_GetLen();
			if (!nDigits)
				return {};

			int32 Value = 0;
			for (umint iDigit = 0; iDigit < nDigits; ++iDigit)
			{
				ch8 Digit = _Field.f_GetStr()[iDigit];
				if (!fg_CharIsNumber(Digit))
					return {};

				if (Value > c_MaxValue / 10)
					return {};

				Value = Value * 10 + (Digit - '0');
			}

			return Value;
		}

		// Key codes must be Unicode scalar values, which exclude the surrogate range.
		NStorage::TCOptional<ch32> fg_ParseKeyCode(CStrPtr const &_Field)
		{
			NStorage::TCOptional<int32> Value = fg_ParseDecimalField(_Field);
			if (!Value || *Value > 0x10FFFF || (*Value >= 0xD800 && *Value <= 0xDFFF))
				return {};

			return ch32(*Value);
		}

		EKeyModifier fg_DecodeModifiers(int32 _Param)
		{
			if (_Param < 1)
				return EKeyModifier::mc_None;

			return EKeyModifier(uint8(_Param - 1));
		}

		ch32 fg_TildeKeyCode(int32 _Number)
		{
			switch (_Number)
			{
			case 1: return ch32(EKey::mc_Home); // Linux console and vt220 style Home
			case 2: return ch32(EKey::mc_Insert);
			case 3: return ch32(EKey::mc_Delete);
			case 4: return ch32(EKey::mc_End); // Linux console and vt220 style End
			case 5: return ch32(EKey::mc_PageUp);
			case 6: return ch32(EKey::mc_PageDown);
			case 7: return ch32(EKey::mc_Home);
			case 8: return ch32(EKey::mc_End);
			case 11: return ch32(EKey::mc_F1);
			case 12: return ch32(EKey::mc_F2);
			case 13: return ch32(EKey::mc_F3);
			case 14: return ch32(EKey::mc_F4);
			case 15: return ch32(EKey::mc_F5);
			case 17: return ch32(EKey::mc_F6);
			case 18: return ch32(EKey::mc_F7);
			case 19: return ch32(EKey::mc_F8);
			case 20: return ch32(EKey::mc_F9);
			case 21: return ch32(EKey::mc_F10);
			case 23: return ch32(EKey::mc_F11);
			case 24: return ch32(EKey::mc_F12);
			default: return 0;
			}
		}

		ch32 fg_LetterKeyCode(char _Final)
		{
			switch (_Final)
			{
			case 'A': return ch32(EKey::mc_Up);
			case 'B': return ch32(EKey::mc_Down);
			case 'C': return ch32(EKey::mc_Right);
			case 'D': return ch32(EKey::mc_Left);
			case 'H': return ch32(EKey::mc_Home);
			case 'F': return ch32(EKey::mc_End);
			case 'P': return ch32(EKey::mc_F1);
			case 'Q': return ch32(EKey::mc_F2);
			case 'R': return ch32(EKey::mc_F3);
			case 'S': return ch32(EKey::mc_F4);
			default: return 0;
			}
		}

		// Map application keypad SS3 sequences to the keys the keypad produces in numeric mode.
		ch32 fg_KeypadKeyCode(char _Final)
		{
			switch (_Final)
			{
			case ' ': return ch32(EKey::mc_Space);
			case 'M': return ch32(EKey::mc_Enter);
			case 'I': return ch32(EKey::mc_Tab);
			case 'X': return ch32('=');
			case 'j': return ch32('*');
			case 'k': return ch32('+');
			case 'l': return ch32(',');
			case 'm': return ch32('-');
			case 'n': return ch32('.');
			case 'o': return ch32('/');
			default:
				if (_Final >= 'p' && _Final <= 'y')
					return ch32('0' + (_Final - 'p'));

				return 0;
			}
		}

		// rxvt uses 7 and 8 for Home and End. Accepting the alternate codes 1 and 4 would misread
		// mode queries such as CSI 4 $ p as keystrokes.
		ch32 fg_RxvtTildeKeyCode(CStrPtr const &_Params)
		{
			NStorage::TCOptional<int32> Number = fg_ParseDecimalField(_Params);

			if (!Number || *Number == 1 || *Number == 4)
				return 0;

			return fg_TildeKeyCode(*Number);
		}

		enum class ESS3Final : uint8
		{
			mc_NotSS3      // Reparse as Alt+O followed by ordinary input.
			, mc_NoKey     // Consume the sequence without emitting an event.
			, mc_Key
			, mc_Printable // A keypad key that can supply text.
		};

		struct CSS3Key
		{
			ESS3Final m_Final = ESS3Final::mc_NotSS3;
			ch32 m_ScanCode = 0;
			EKeyModifier m_Modifiers = EKeyModifier::mc_None; // Modifiers encoded in the final byte, in addition to the numeric parameter.
		};

		CSS3Key fg_DecodeSS3Final(ch8 _Final)
		{
			// Lowercase SS3 finals a through d encode Ctrl+arrow in rxvt.
			if (_Final >= 'a' && _Final <= 'd')
				return {ESS3Final::mc_Key, fg_LetterKeyCode(ch8(_Final - 'a' + 'A')), EKeyModifier::mc_Ctrl};

			// Keypad 5 with Num Lock off sends KP_Begin, which has no EKey equivalent.
			if (_Final == 'E')
				return {ESS3Final::mc_NoKey};

			if (ch32 ScanCode = fg_LetterKeyCode(_Final))
				return {ESS3Final::mc_Key, ScanCode};

			if (ch32 ScanCode = fg_KeypadKeyCode(_Final))
				return {ScanCode >= 0x20 && ScanCode < 0x7F ? ESS3Final::mc_Printable : ESS3Final::mc_Key, ScanCode};

			return {};
		}

		// Splits _Param into separator delimited views of the input bytes (empty pieces are kept,
		// matching the previous split based parsing); at most tf_MaxPieces are stored while the full
		// count is returned
		template <umint tf_MaxPieces>
		umint fg_SplitPieces(CStrPtr const &_Param, ch8 _Separator, CStrPtr (&o_Pieces)[tf_MaxPieces])
		{
			umint nPieces = 0;

			ch8 const *pPos = _Param.f_GetStr();
			ch8 const *pEnd = pPos + _Param.f_GetLen();
			for (;;)
			{
				ch8 const *pSeparator = pPos;
				while (pSeparator < pEnd && *pSeparator != _Separator)
					++pSeparator;

				if (nPieces < tf_MaxPieces)
					o_Pieces[nPieces] = CStrPtr(pPos, pSeparator - pPos);
				++nPieces;

				if (pSeparator == pEnd)
					break;

				pPos = pSeparator + 1;
			}

			return nPieces;
		}
	}

	CAnsiEncodingParseInput::CAnsiEncodingParseInput(CAnsiEncodingParseInputOptions &&_Options)
		: mp_Options(fg_Move(_Options))
	{
	}

	void CAnsiEncodingParseInput::fp_EmitKey(CKeyEvent &&_KeyEvent)
	{
		if (mp_Options.m_fOnKeyEvent)
			mp_Options.m_fOnKeyEvent(fg_Move(_KeyEvent));
	}

	void CAnsiEncodingParseInput::fp_EmitControl(ch8 _Char)
	{
		CKeyEvent Event;

		switch (_Char)
		{
		case 0x00:
			Event.m_ScanCode = ch32(EKey::mc_Space);
			Event.m_Modifiers = EKeyModifier::mc_Ctrl;
			break;

		case 0x08:
			Event.m_ScanCode = ch32(EKey::mc_Backspace);
			Event.m_Modifiers = EKeyModifier::mc_Ctrl;
			break;

		case 0x09: Event.m_ScanCode = ch32(EKey::mc_Tab); break;

		case 0x0A:
		case 0x0D:
			Event.m_ScanCode = ch32(EKey::mc_Enter);
			break;

		case 0x7F: Event.m_ScanCode = ch32(EKey::mc_Backspace); break;

		default:
			if (_Char >= 0x01 && _Char <= 0x1A)
			{
				Event.m_ScanCode = ch32('a' + _Char - 1);
				Event.m_Modifiers = EKeyModifier::mc_Ctrl;
			}
			else if (_Char >= 0x1C && _Char <= 0x1F)
			{
				// Traditional C0 controls for Ctrl with the printable characters \ ] ^ _
				Event.m_ScanCode = ch32('\\' + _Char - 0x1C);
				Event.m_Modifiers = EKeyModifier::mc_Ctrl;
			}
			else
			{
				Event.m_ScanCode = ch32(uch8(_Char));
				Event.m_Modifiers = EKeyModifier::mc_Ctrl;
			}
			break;
		}

		fp_EmitKey(fg_Move(Event));
	}

	void CAnsiEncodingParseInput::fp_DispatchCsiMouse(CStrPtr const &_Params, char _Final)
	{
		// SGR mouse report: CSI < Btn ; X ; Y M (press/move) or m (release)
		CStrPtr Params[3];
		umint nParams = fg_SplitPieces(CStrPtr(_Params.f_GetStr() + 1, _Params.f_GetLen() - 1), ';', Params);
		if (nParams < 3)
			return;

		int32 ButtonBits = Params[0].f_ToInt(0);
		int32 CellX = Params[1].f_ToInt(1) - 1;
		int32 CellY = Params[2].f_ToInt(1) - 1;

		CTerminalMouseEvent Event;
		Event.m_CoordX = CellX;
		Event.m_CoordY = CellY;

		if (ButtonBits & 0x04)
			Event.m_Modifiers |= EKeyModifier::mc_Shift;
		if (ButtonBits & 0x08)
			Event.m_Modifiers |= EKeyModifier::mc_Alt;
		if (ButtonBits & 0x10)
			Event.m_Modifiers |= EKeyModifier::mc_Ctrl;

		if (ButtonBits & 0x40)
		{
			Event.m_EventType = EMouseEventType::mc_Wheel;

			// Wheel buttons: 64 up, 65 down, 66 left, 67 right
			switch (ButtonBits & 0x03)
			{
			case 0: Event.m_WheelDelta = 1.0; break;

			case 1: Event.m_WheelDelta = -1.0; break;

			case 2: Event.m_WheelDeltaX = 1.0; break;

			case 3: Event.m_WheelDeltaX = -1.0; break;
			}
		}
		else
		{
			switch (ButtonBits & 0x03)
			{
			case 0: Event.m_Button = EMouseButton::mc_Left; break;

			case 1: Event.m_Button = EMouseButton::mc_Middle; break;

			case 2: Event.m_Button = EMouseButton::mc_Right; break;

			default: Event.m_Button = EMouseButton::mc_None; break;
			}

			if (ButtonBits & 0x20)
				Event.m_EventType = EMouseEventType::mc_Move;
			else if (_Final == 'm')
				Event.m_EventType = EMouseEventType::mc_Up;
			else
				Event.m_EventType = EMouseEventType::mc_Down;
		}

		if (mp_Options.m_fOnMouseEvent)
			mp_Options.m_fOnMouseEvent(fg_Move(Event));
	}

	void CAnsiEncodingParseInput::fp_DispatchCsi(CStrPtr const &_Params, char _Final)
	{
		if (_Params.f_StartsWith("<"))
		{
			if (_Final == 'M' || _Final == 'm')
				fp_DispatchCsiMouse(_Params, _Final);

			return;
		}

		if (_Params.f_StartsWith("?"))
		{
			// Reply to the comprehensive keyboard support query: CSI ? flags u
			if (_Final == 'u' && mp_Options.m_fOnComprehensiveKeySupport)
			{
				CStrPtr Flags(_Params.f_GetStr() + 1, _Params.f_GetLen() - 1);

				mp_Options.m_fOnComprehensiveKeySupport(uint8(Flags.f_ToInt(0)));
			}

			return;
		}

		constexpr umint c_MaxParams = 8;
		CStrPtr Params[c_MaxParams];
		umint nParams = fg_SplitPieces(_Params, ';', Params);
		auto fGetParam = [&](umint _iParam, int32 _Default) -> int32
			{
				if (_iParam >= nParams || _iParam >= c_MaxParams)
					return _Default;

				return Params[_iParam].f_ToInt(_Default, ":");
			}
		;

		// The modifiers[:event] field also applies to legacy final-letter key forms.
		auto fDecodeEventType = [&](CKeyEvent &_Event)
			{
				if (nParams < 2)
					return;

				CStrPtr ModifierParts[2];
				umint nModifierParts = fg_SplitPieces(Params[1], ':', ModifierParts);
				if (nModifierParts < 2)
					return;

				switch (ModifierParts[1].f_ToInt(1))
				{
				case 2: _Event.m_EventType = EKeyEventType::mc_Repeat; break;

				case 3: _Event.m_EventType = EKeyEventType::mc_Release; break;

				default: break;
				}
			}
		;

		switch (_Final)
		{
		case 'u':
			{
				// CSI unicode[:shifted[:base]] ; modifiers[:event] ; text [; report-id] u
				CStrPtr KeyParts[3];
				umint nKeyParts = fg_SplitPieces(Params[0], ':', KeyParts);

				NStorage::TCOptional<ch32> Key = fg_ParseKeyCode(KeyParts[0]);
				if (!Key)
					return;

				CKeyEvent Event;
				Event.m_ScanCode = *Key;
				Event.m_Modifiers = fg_DecodeModifiers(fGetParam(1, 1));
				Event.m_HandlingReportID = uint16(fGetParam(3, 0));

				if (nKeyParts == 3)
				{
					if (NStorage::TCOptional<ch32> BaseLayoutKey = fg_ParseKeyCode(KeyParts[2]))
						Event.m_BaseLayoutKey = *BaseLayoutKey;
				}

				// The handling extension maps legacy-only keys from U+F500 in EKey order: Insert through End, then F1 through F12.
				if (Event.m_ScanCode >= 0xF500 && Event.m_ScanCode <= 0xF515)
				{
					ch32 Offset = Event.m_ScanCode - 0xF500;
					Event.m_ScanCode = Offset < 10 ? ch32(EKey::mc_Insert) + Offset : ch32(EKey::mc_F1) + (Offset - 10);
				}

				fDecodeEventType(Event);

				// An empty text field before a report id counts as absent; text must be synthesized.
				if (nParams >= 3 && !Params[2].f_IsEmpty())
				{
					ch8 const *pPos = Params[2].f_GetStr();
					ch8 const *pEnd = pPos + Params[2].f_GetLen();
					for (;;)
					{
						ch8 const *pSeparator = pPos;
						while (pSeparator < pEnd && *pSeparator != ':')
							++pSeparator;

						Event.m_Text += fg_CharToString(ch32(CStrPtr(pPos, pSeparator - pPos).f_ToInt(0)));

						if (pSeparator == pEnd)
							break;

						pPos = pSeparator + 1;
					}
				}
				else if
				(
					Event.m_EventType != EKeyEventType::mc_Release
					&& Event.m_ScanCode >= 0x20
					&& Event.m_ScanCode != ch32(EKey::mc_Backspace)
					&& (Event.m_ScanCode < 57344 || Event.m_ScanCode > 63743) // Kitty functional key range
					&& !fg_IsSet(Event.m_Modifiers, (EKeyModifier::mc_Ctrl | EKeyModifier::mc_Alt | EKeyModifier::mc_Super | EKeyModifier::mc_Hyper | EKeyModifier::mc_Meta))
				)
				{
					// Infer no text for Alt shortcuts. Composed characters such as those entered with Option arrive with explicit text.
					// Prefer the reported shifted codepoint for shifted strokes.
					ch32 TextCode = Event.m_ScanCode;
					if (fg_IsSet(Event.m_Modifiers, EKeyModifier::mc_Shift))
					{
						if (nKeyParts >= 2 && !KeyParts[1].f_IsEmpty())
							TextCode = ch32(KeyParts[1].f_ToInt(0));
						else if (TextCode >= 'a' && TextCode <= 'z')
							TextCode = TextCode - 'a' + 'A';
					}
					Event.m_Text = fg_CharToString(TextCode);
				}

				fp_EmitKey(fg_Move(Event));

				break;
			}

		case '~':
			{
				if (_Params == CStrPtr("200", 3) && mp_Options.m_fOnPaste)
				{
					mp_bInPaste = true;

					break;
				}

				ch32 ScanCode = fg_TildeKeyCode(fGetParam(0, 0));
				if (!ScanCode)
					break;

				CKeyEvent Event;
				Event.m_ScanCode = ScanCode;
				Event.m_Modifiers = fg_DecodeModifiers(fGetParam(1, 1));

				fDecodeEventType(Event);

				fp_EmitKey(fg_Move(Event));

				break;
			}

		case '$':
		case '^':
		case '@':
			{
				// rxvt replaces the trailing '~' with '$', '^' or '@' to encode Shift, Ctrl or both.
				ch32 ScanCode = fg_RxvtTildeKeyCode(_Params);
				if (!ScanCode)
					break;

				CKeyEvent Event;
				Event.m_ScanCode = ScanCode;
				if (_Final == '$')
					Event.m_Modifiers = EKeyModifier::mc_Shift;
				else if (_Final == '^')
					Event.m_Modifiers = EKeyModifier::mc_Ctrl;
				else
					Event.m_Modifiers = EKeyModifier::mc_Ctrl | EKeyModifier::mc_Shift;

				fp_EmitKey(fg_Move(Event));

				break;
			}

		case 'a':
		case 'b':
		case 'c':
		case 'd':
			{
				// rxvt Shift+arrow sequences have no parameters. A device attributes reply can also end in 'c'.
				if (!_Params.f_IsEmpty())
					break;

				CKeyEvent Event;
				Event.m_ScanCode = fg_LetterKeyCode(char(_Final - 'a' + 'A'));
				Event.m_Modifiers = EKeyModifier::mc_Shift;

				fp_EmitKey(fg_Move(Event));

				break;
			}

		case 'Z':
			{
				CKeyEvent Event;
				Event.m_ScanCode = ch32(EKey::mc_Tab);
				Event.m_Modifiers = fg_DecodeModifiers(fGetParam(1, 1)) | EKeyModifier::mc_Shift;

				fDecodeEventType(Event);

				fp_EmitKey(fg_Move(Event));

				break;
			}

		default:
			{
				ch32 ScanCode = fg_LetterKeyCode(_Final);
				if (!ScanCode)
				{
					DMibLog(Debug, "Unknown CSI sequence: {} '{}'", _Params, fg_CharToString(_Final));

					break;
				}

				CKeyEvent Event;
				Event.m_ScanCode = ScanCode;
				Event.m_Modifiers = fg_DecodeModifiers(fGetParam(1, 1));

				fDecodeEventType(Event);

				fp_EmitKey(fg_Move(Event));

				break;
			}
		}
	}

	// Legacy Alt shortcuts carry no text for the caller to insert.
	void CAnsiEncodingParseInput::fp_EmitLegacyAlt(ch32 _Character)
	{
		CKeyEvent Event;
		Event.m_ScanCode = _Character;
		Event.m_Modifiers = EKeyModifier::mc_Alt;

		fp_EmitKey(fg_Move(Event));
	}

	// Start just after ESC [. Advance o_pParse only on completion. On incomplete input the caller buffers
	// the sequence. On interruption it can reinterpret ESC [ as Alt+[ and parse the remaining bytes again.
	auto CAnsiEncodingParseInput::fp_ParseCsi(ch8 const * &o_pParse, ch8 const *_pEnd) -> ESequenceParse
	{
		ch8 const *pParse = o_pParse;

		auto fIsFinal = [](ch8 _Char)
			{
				return _Char >= 0x40 && _Char <= 0x7E;
			}
		;

		// The Linux console emits F1 to F5 as ESC [ [ A to ESC [ [ E
		if (pParse < _pEnd && *pParse == '[')
		{
			++pParse;
			if (pParse >= _pEnd)
				return ESequenceParse::mc_Incomplete;

			ch8 Letter = *pParse;
			if (!fIsFinal(Letter))
				return ESequenceParse::mc_Interrupted;

			++pParse;

			if (Letter >= 'A' && Letter <= 'E')
			{
				CKeyEvent Event;
				Event.m_ScanCode = ch32(EKey::mc_F1) + ch32(Letter - 'A');
				fp_EmitKey(fg_Move(Event));
			}

			o_pParse = pParse;

			return ESequenceParse::mc_Complete;
		}

		ch8 const *pParamsStart = pParse;
		while (pParse < _pEnd && *pParse >= 0x30 && *pParse <= 0x3F)
			++pParse;
		CStrPtr ParamsStr(pParamsStart, pParse - pParamsStart);

		// In rxvt, '$' ends a shifted key sequence. Elsewhere it can be an intermediate byte.
		if (pParse < _pEnd && *pParse == '$' && fg_RxvtTildeKeyCode(ParamsStr))
		{
			++pParse;

			fp_DispatchCsi(ParamsStr, '$');

			o_pParse = pParse;

			return ESequenceParse::mc_Complete;
		}

		ch8 const *pIntermediatesStart = pParse;
		while (pParse < _pEnd && *pParse >= 0x20 && *pParse <= 0x2F)
			++pParse;

		bool bHasIntermediates = pParse != pIntermediatesStart;

		if (pParse >= _pEnd)
			return ESequenceParse::mc_Incomplete;

		char Final = *pParse;
		if (!fIsFinal(Final))
			return ESequenceParse::mc_Interrupted;

		++pParse;

		if (bHasIntermediates)
			DMibLog(Debug, "Ignoring CSI with intermediate bytes (parameters '{}', final '{}')", ParamsStr, fg_CharToString(Final));
		else
			fp_DispatchCsi(ParamsStr, Final);

		o_pParse = pParse;

		return ESequenceParse::mc_Complete;
	}

	void CAnsiEncodingParseInput::fp_EndPaste()
	{
		mp_bInPaste = false;

		CStr Text = fg_Move(mp_PasteText);
		mp_PasteText.f_Clear();
		mp_Options.m_fOnPaste(fg_Move(Text));
	}

	// f_AddStr skips an entire chunk if its first byte is NUL, even with an explicit length.
	// For a partial end marker, return false and leave o_pParse at its first byte for the next read.
	bool CAnsiEncodingParseInput::fp_ParsePaste(ch8 const * &o_pParse, ch8 const *_pEnd)
	{
		constexpr ch8 c_EndMarker[] = "\x1B[201~";
		constexpr umint c_EndMarkerLen = sizeof(c_EndMarker) - 1;

		for (ch8 const *pSearch = o_pParse; pSearch < _pEnd; ++pSearch)
		{
			if (*pSearch != '\x1B')
				continue;

			umint nCompare = fg_Min(umint(_pEnd - pSearch), c_EndMarkerLen);
			if (CStrPtr(pSearch, nCompare) != CStrPtr(c_EndMarker, nCompare))
				continue;

			mp_PasteText.f_AddStr(o_pParse, pSearch - o_pParse);
			o_pParse = pSearch;

			if (nCompare < c_EndMarkerLen)
				return false;

			o_pParse += c_EndMarkerLen;
			fp_EndPaste();

			return true;
		}

		mp_PasteText.f_AddStr(o_pParse, _pEnd - o_pParse);
		o_pParse = _pEnd;

		return true;
	}

	// Callbacks run synchronously during parsing and must neither throw nor reenter the parser.
	// Only nonempty input restarts the timeout measured by f_Flush.
	void CAnsiEncodingParseInput::f_AddInput(CStr const &_Input)
	{
		if (!_Input.f_GetLen())
			return;

		mp_nQuietFlushes = 0;
		fp_Parse(_Input);
	}

	void CAnsiEncodingParseInput::fp_Parse(CStr const &_Input)
	{
		mp_InputBuffer += _Input;

		ch8 const *pStartParse = mp_InputBuffer.f_GetStr();
		ch8 const *pEnd = pStartParse + mp_InputBuffer.f_GetLen();
		ch8 const *pParse = pStartParse;
		ch8 const *pFinishedParse = pParse;

		while (pParse < pEnd)
		{
			if (mp_bInPaste)
			{
				if (!fp_ParsePaste(pParse, pEnd))
				{
					mp_InputBuffer = mp_InputBuffer.f_Extract(pParse - pStartParse);

					return;
				}

				pFinishedParse = pParse;

				continue;
			}

			ch8 Char = *pParse;

			if (Char == '\x1B')
			{
				ch8 const *pSequence = pParse + 1;

				if (pSequence >= pEnd)
				{
					// A trailing escape can be either the Escape key or a key sequence split
					// across reads; only more input or the caller's flush timeout can decide
					mp_InputBuffer = mp_InputBuffer.f_Extract(pParse - pStartParse);

					return;
				}

				switch (*pSequence)
				{
				case '[': // CSI
					{
						++pSequence;

						auto Result = fp_ParseCsi(pSequence, pEnd);
						if (Result == ESequenceParse::mc_Incomplete)
						{
							// Incomplete: keep from ESC and wait for more input
							mp_InputBuffer = mp_InputBuffer.f_Extract(pParse - pStartParse);

							return;
						}

						if (Result == ESequenceParse::mc_Interrupted)
						{
							fp_EmitLegacyAlt(ch32('['));
							pParse += 2;

							break;
						}

						pParse = pSequence;

						break;
					}

				case 'O': // SS3
					{
						++pSequence;

						ch8 const *pParamsStart = pSequence;
						while (pSequence < pEnd && (fg_CharIsNumber(*pSequence) || *pSequence == ';'))
							++pSequence;

						if (pSequence >= pEnd)
						{
							mp_InputBuffer = mp_InputBuffer.f_Extract(pParse - pStartParse);

							return;
						}

						CStrPtr Params(pParamsStart, pSequence - pParamsStart);
						// xterm sends ESC O SP for keypad Space, outside the usual range of final bytes.
						bool bIsFinal = (*pSequence >= 0x40 && *pSequence <= 0x7E) || *pSequence == ' ';

						CSS3Key Key = bIsFinal ? fg_DecodeSS3Final(*pSequence) : CSS3Key();

						if (Key.m_Final == ESS3Final::mc_NotSS3)
						{
							fp_EmitLegacyAlt(ch32('O'));
							pParse += 2;

							break;
						}

						++pSequence;

						if (Key.m_Final == ESS3Final::mc_NoKey)
						{
							pParse = pSequence;

							break;
						}

						// The last parameter encodes the eight modifier bits plus one. Some terminals prefix it with 1 and a semicolon.
						constexpr int32 c_MaxModifiers = 256;

						CStrPtr Pieces[2];
						umint nPieces = fg_SplitPieces(Params, ';', Pieces);

						NStorage::TCOptional<int32> Modifiers;
						if (nPieces <= 2)
							Modifiers = fg_ParseDecimalField(Pieces[nPieces - 1]);

						if (nPieces > 2 || (!Pieces[nPieces - 1].f_IsEmpty() && !Modifiers) || (Modifiers && *Modifiers > c_MaxModifiers))
						{
							pParse = pSequence;

							break;
						}

						CKeyEvent Event;
						Event.m_ScanCode = Key.m_ScanCode;
						Event.m_Modifiers = (Modifiers ? fg_DecodeModifiers(*Modifiers) : EKeyModifier::mc_None) | Key.m_Modifiers;

						constexpr EKeyModifier c_ChordModifiers = EKeyModifier::mc_Ctrl | EKeyModifier::mc_Alt | EKeyModifier::mc_Super | EKeyModifier::mc_Hyper | EKeyModifier::mc_Meta;
						if (Key.m_Final == ESS3Final::mc_Printable && !fg_IsSet(Event.m_Modifiers, c_ChordModifiers))
							Event.m_Text = fg_CharToString(Key.m_ScanCode);

						fp_EmitKey(fg_Move(Event));

						pParse = pSequence;

						break;
					}

				case ']': // OSC
				case 'P': // DCS
				case 'X': // SOS
				case '^': // PM
				case '_': // APC
					{
						// Treat BEL or ST (ESC followed by a backslash) as the terminator. Any other ESC can start a new sequence.
						ch8 Introducer = *pSequence;
						++pSequence;

						ESequenceParse Result = ESequenceParse::mc_Incomplete;
						while (pSequence < pEnd)
						{
							if (*pSequence == '\x07')
							{
								++pSequence;
								Result = ESequenceParse::mc_Complete;

								break;
							}

							if (*pSequence == '\x1B')
							{
								if (pSequence + 1 >= pEnd)
									break;

								if (*(pSequence + 1) == '\\')
								{
									pSequence += 2;
									Result = ESequenceParse::mc_Complete;
								}
								else
									Result = ESequenceParse::mc_Interrupted;

								break;
							}

							++pSequence;
						}

						if (Result == ESequenceParse::mc_Incomplete)
						{
							// Incomplete: keep from ESC so the remaining payload is not parsed as keystrokes
							mp_InputBuffer = mp_InputBuffer.f_Extract(pParse - pStartParse);

							return;
						}

						if (Result == ESequenceParse::mc_Interrupted)
						{
							fp_EmitLegacyAlt(ch32(Introducer));
							pParse += 2;

							break;
						}

						pParse = pSequence;

						break;
					}

				case '\x1B':
					{
						// ESC ESC: emit Escape, reparse the second ESC
						CKeyEvent Event;
						Event.m_ScanCode = ch32(EKey::mc_Escape);
						fp_EmitKey(fg_Move(Event));

						pParse = pSequence;

						break;
					}

				default:
					{
						// ESC prefixed printable: legacy Alt+key, which may be a multibyte UTF-8 codepoint
						umint SequenceLen = 1;
						uch8 Lead = uch8(*pSequence);
						if ((Lead & uch8(0xE0)) == uch8(0xC0))
							SequenceLen = 2;
						else if ((Lead & uch8(0xF0)) == uch8(0xE0))
							SequenceLen = 3;
						else if ((Lead & uch8(0xF8)) == uch8(0xF0))
							SequenceLen = 4;

						// If UTF-8 breaks off, use the lead byte as Latin-1 for Alt and discard only its continuation bytes.
						// The byte that interrupted it may start another key.
						umint nContinuation = 0;
						while (nContinuation + 1 < SequenceLen && pSequence + nContinuation + 1 < pEnd && (uch8(pSequence[nContinuation + 1]) & uch8(0xC0)) == uch8(0x80))
							++nContinuation;

						if (nContinuation + 1 < SequenceLen && pSequence + nContinuation + 1 < pEnd)
						{
							fp_EmitLegacyAlt(ch32(Lead));
							pParse = pSequence + nContinuation + 1;

							break;
						}

						if (umint(pEnd - pSequence) < SequenceLen)
						{
							// Incomplete: keep from ESC and wait for more input
							mp_InputBuffer = mp_InputBuffer.f_Extract(pParse - pStartParse);

							return;
						}

						ch32 Character = ch32(Lead);
						if (SequenceLen > 1)
						{
							if (auto iSequence = fg_GetUnicodeIterator(pSequence, SequenceLen))
								Character = *iSequence;
						}

						fp_EmitLegacyAlt(Character);

						pSequence += SequenceLen;
						pParse = pSequence;

						break;
					}
				}

				pFinishedParse = pParse;

				continue;
			}

			if (uch8(Char) < 0x20 || Char == 0x7F)
			{
				fp_EmitControl(Char);

				++pParse;
				pFinishedParse = pParse;

				continue;
			}

			// A run of printable input: emit one key event per codepoint
			ch8 const *pRunStart = pParse;
			while (pParse < pEnd && uch8(*pParse) >= 0x20 && *pParse != 0x7F)
				++pParse;

			bool bIncompleteCodepoint = false;
			if (pParse == pEnd)
			{
				// Keep an incomplete trailing UTF-8 codepoint buffered until its continuation bytes arrive
				ch8 const *pLead = pParse - 1;
				while (pLead > pRunStart && (uch8(*pLead) & uch8(0xC0)) == uch8(0x80) && pParse - pLead < 4)
					--pLead;

				umint ExpectedLen = 0;
				uch8 Lead = uch8(*pLead);
				if ((Lead & uch8(0xE0)) == uch8(0xC0))
					ExpectedLen = 2;
				else if ((Lead & uch8(0xF0)) == uch8(0xE0))
					ExpectedLen = 3;
				else if ((Lead & uch8(0xF8)) == uch8(0xF0))
					ExpectedLen = 4;

				if (ExpectedLen > umint(pParse - pLead))
				{
					pParse = pLead;
					bIncompleteCodepoint = true;
				}
			}

			for (auto iRun = fg_GetUnicodeIterator(pRunStart, umint(pParse - pRunStart)); iRun; ++iRun)
			{
				ch32 Codepoint = *iRun;
				CKeyEvent Event;
				Event.m_ScanCode = Codepoint;
				Event.m_Text = fg_CharToString(Codepoint);
				fp_EmitKey(fg_Move(Event));
			}

			pFinishedParse = pParse;

			if (bIncompleteCodepoint)
				break;
		}

		mp_InputBuffer = mp_InputBuffer.f_Extract(pFinishedParse - pStartParse);
	}

	// Returns whether a timeout can resolve the buffered input. An incomplete UTF-8 character without
	// an ESC prefix can only be resolved by more input.
	bool CAnsiEncodingParseInput::f_HasPendingInput() const
	{
		return mp_bInPaste || (!mp_InputBuffer.f_IsEmpty() && *mp_InputBuffer.f_GetStr() == '\x1B');
	}

	// Call once per quiet interval while f_HasPendingInput() is true. A true return requests another call.
	// At end of input, call repeatedly until false. Callbacks have the same restrictions as in f_AddInput.
	// Outside a paste, the first call emits a lone ESC as Escape. On the second call, interpret an
	// unfinished escape sequence as an Alt shortcut and parse the remaining input again.
	// Use the byte after ESC as the Alt key's character, interpreting a UTF-8 lead byte as Latin-1
	// and discarding any continuation bytes.
	// After mc_nPasteQuietFlushes calls without input, deliver an unterminated paste including any partial end marker.
	bool CAnsiEncodingParseInput::f_Flush()
	{
		if (!f_HasPendingInput())
			return false;

		++mp_nQuietFlushes;

		if (mp_bInPaste)
		{
			if (mp_nQuietFlushes < mc_nPasteQuietFlushes)
				return true;

			mp_PasteText += mp_InputBuffer;
			mp_InputBuffer.f_Clear();
			fp_EndPaste();

			return f_HasPendingInput();
		}

		if (mp_InputBuffer.f_GetLen() == 1)
		{
			mp_InputBuffer.f_Clear();

			CKeyEvent Event;
			Event.m_ScanCode = ch32(EKey::mc_Escape);

			fp_EmitKey(fg_Move(Event));

			return f_HasPendingInput();
		}

		if (mp_nQuietFlushes < 2)
			return true;

		ch8 const *pBuffer = mp_InputBuffer.f_GetStr();
		umint BufferLen = mp_InputBuffer.f_GetLen();

		umint nResolved = 2;
		if (uch8(pBuffer[1]) >= 0x80)
		{
			while (nResolved < BufferLen && (uch8(pBuffer[nResolved]) & uch8(0xC0)) == uch8(0x80))
				++nResolved;
		}

		ch32 AltCharacter = ch32(uch8(pBuffer[1]));
		CStr Remaining = mp_InputBuffer.f_Extract(nResolved);
		mp_InputBuffer.f_Clear();

		fp_EmitLegacyAlt(AltCharacter);

		fp_Parse(Remaining);

		return f_HasPendingInput();
	}
}
