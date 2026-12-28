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

		// Zero identifies text without a physical key. Other control codes are valid only for keys named in EKey.
		NStorage::TCOptional<ch32> fg_ParseKey(CStrPtr const &_Field)
		{
			NStorage::TCOptional<ch32> Key = fg_ParseKeyCode(_Field);
			if (!Key)
				return {};

			switch (*Key)
			{
			case ch32(EKey::mc_None):
			case ch32(EKey::mc_Tab):
			case ch32(EKey::mc_Enter):
			case ch32(EKey::mc_Escape):
			case ch32(EKey::mc_Backspace):
				return Key;
			}

			if (*Key < 0x20 || (*Key >= 0x80 && *Key <= 0x9F))
				return {};

			return Key;
		}

		// An empty first parameter in a sequence such as CSI ; 5 A stands for 1.
		bool fg_IsKeyPrefix(CStrPtr const &_Field)
		{
			if (_Field.f_IsEmpty())
				return true;

			NStorage::TCOptional<int32> Value = fg_ParseDecimalField(_Field);

			return Value && *Value == 1;
		}

		bool fg_IsControlCharacter(ch32 _Character)
		{
			return _Character < 0x20 || (_Character >= 0x7F && _Character <= 0x9F);
		}

		// Plain text in the range from Insert through ISO_LEVEL5_SHIFT would collide with functional keys.
		// Other private-use characters can keep their scan codes.
		bool fg_TypesText(ch32 _Character)
		{
			return !fg_IsControlCharacter(_Character) && (_Character < ch32(EKey::mc_Insert) || _Character > 57454);
		}

		// When inferring text from a key report, reserve the entire BMP private-use area for functional keys.
		bool fg_IsFunctionalKeyCode(ch32 _Code)
		{
			return _Code >= 0xE000 && _Code <= 0xF8FF;
		}

		// This check applies only to inferred text. A terminal-specific key code outside U+E000–U+F8FF can pass as a character.
		bool fg_KeyTypesItsCode(ch32 _ScanCode, EKeyModifier _Modifiers)
		{
			constexpr EKeyModifier c_ChordModifiers = EKeyModifier::mc_Ctrl | EKeyModifier::mc_Alt | EKeyModifier::mc_Super | EKeyModifier::mc_Hyper | EKeyModifier::mc_Meta;

			return !fg_IsControlCharacter(_ScanCode) && !fg_IsFunctionalKeyCode(_ScanCode) && !fg_IsSet(_Modifiers, c_ChordModifiers);
		}

		// The protocol sends the eight-bit modifier mask plus one. An empty field means no modifiers.
		NStorage::TCOptional<EKeyModifier> fg_ParseModifiers(CStrPtr const &_Field)
		{
			constexpr int32 c_MaxValue = 256;

			if (_Field.f_IsEmpty())
				return EKeyModifier::mc_None;

			NStorage::TCOptional<int32> Value = fg_ParseDecimalField(_Field);
			if (!Value || *Value < 1 || *Value > c_MaxValue)
				return {};

			return EKeyModifier(uint8(*Value - 1));
		}

		// xterm's Meta and Mintty's Windows key both use bit 0x08. Report both as Meta.
		// Mintty uses the next two bits for Super and Hyper.
		NStorage::TCOptional<EKeyModifier> fg_ParseXtermModifiers(CStrPtr const &_Field)
		{
			NStorage::TCOptional<EKeyModifier> Modifiers = fg_ParseModifiers(_Field);
			if (!Modifiers || uint8(*Modifiers) > 0x3F)
				return {};

			uint8 Mask = uint8(*Modifiers);
			EKeyModifier Result = EKeyModifier(Mask & 0x07);

			if (Mask & 0x08)
				Result |= EKeyModifier::mc_Meta;
			if (Mask & 0x10)
				Result |= EKeyModifier::mc_Super;
			if (Mask & 0x20)
				Result |= EKeyModifier::mc_Hyper;

			return Result;
		}

		// Infer the byte count from the lead bits only. A length of one also covers invalid lead bytes.
		umint fg_UTF8SequenceLen(uch8 _Lead)
		{
			if ((_Lead & uch8(0xE0)) == uch8(0xC0))
				return 2;
			else if ((_Lead & uch8(0xF0)) == uch8(0xE0))
				return 3;
			else if ((_Lead & uch8(0xF8)) == uch8(0xF0))
				return 4;

			return 1;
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

	// Preserve modifiers implied by the control byte when an ESC prefix adds Alt.
	void CAnsiEncodingParseInput::fp_EmitControl(ch8 _Char, EKeyModifier _Modifiers)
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

		Event.m_Modifiers |= _Modifiers;

		fp_EmitKey(fg_Move(Event));
	}

	void CAnsiEncodingParseInput::fp_DispatchCsiMouse(CStrPtr const &_Params, char _Final)
	{
		// SGR mouse report: CSI < Btn ; X ; Y M (press/move) or m (release)
		CStrPtr Params[3];
		umint nParams = fg_SplitPieces(CStrPtr(_Params.f_GetStr() + 1, _Params.f_GetLen() - 1), ';', Params);
		if (nParams != 3)
			return;

		NStorage::TCOptional<int32> Button = fg_ParseDecimalField(Params[0]);
		NStorage::TCOptional<int32> CellX = fg_ParseDecimalField(Params[1]);
		NStorage::TCOptional<int32> CellY = fg_ParseDecimalField(Params[2]);

		// SGR coordinates start at 1. Button codes from 128 identify extra buttons that EMouseButton cannot represent.
		if (!Button || !CellX || !CellY || *Button >= 128 || *CellX < 1 || *CellY < 1)
			return;

		int32 ButtonBits = *Button;

		// Motion (0x20), wheel (0x40) and release ('m') are mutually exclusive.
		if (((ButtonBits & 0x60) && _Final == 'm') || (ButtonBits & 0x60) == 0x60)
			return;

		// Outside wheel reports, button code 3 means no button is held and requires the motion bit (0x20).
		if ((ButtonBits & 0x63) == 0x03)
			return;

		CTerminalMouseEvent Event;
		Event.m_CoordX = *CellX - 1;
		Event.m_CoordY = *CellY - 1;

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
				NStorage::TCOptional<int32> Flags = fg_ParseDecimalField(CStrPtr(_Params.f_GetStr() + 1, _Params.f_GetLen() - 1));

				if (Flags && *Flags <= TCLimitsInt<uint8>::mc_Max)
					mp_Options.m_fOnComprehensiveKeySupport(uint8(*Flags));
			}

			return;
		}

		constexpr umint c_MaxParams = 8;
		CStrPtr Params[c_MaxParams];
		umint nParams = fg_SplitPieces(_Params, ';', Params);

		// The modifiers[:event] field also applies to keys with a letter as the final byte.
		auto fDecodeModifiers = [&](CKeyEvent &o_Event) -> bool
			{
				if (nParams < 2)
					return true;

				CStrPtr ModifierParts[2];
				umint nModifierParts = fg_SplitPieces(Params[1], ':', ModifierParts);

				NStorage::TCOptional<EKeyModifier> Modifiers = fg_ParseModifiers(ModifierParts[0]);
				if (nModifierParts > 2 || !Modifiers)
					return false;

				// An explicit event type requires an explicit modifier value, even for an unmodified key.
				if (nModifierParts == 2 && ModifierParts[0].f_IsEmpty())
					return false;

				o_Event.m_Modifiers = *Modifiers;

				if (nModifierParts < 2)
					return true;

				NStorage::TCOptional<int32> EventType = fg_ParseDecimalField(ModifierParts[1]);
				if (!EventType || *EventType < 1 || *EventType > 3)
					return false;

				if (*EventType == 2)
					o_Event.m_EventType = EKeyEventType::mc_Repeat;
				else if (*EventType == 3)
					o_Event.m_EventType = EKeyEventType::mc_Release;

				return true;
			}
		;

		// An invalid handling report ID suppresses the reply request but leaves the key event intact.
		auto fDecodeReportID = [&](CKeyEvent &o_Event)
			{
				if (nParams < 4)
					return;

				NStorage::TCOptional<int32> ReportID = fg_ParseDecimalField(Params[3]);
				if (ReportID && *ReportID <= TCLimitsInt<uint16>::mc_Max)
					o_Event.m_HandlingReportID = uint16(*ReportID);
			}
		;

		// Each entry in a nonempty text field must be a decimal Unicode scalar value, even on release.
		// An invalid entry rejects the event. Control characters are valid scalars but contribute no text.
		auto fDecodeText = [&](CKeyEvent &o_Event) -> bool
			{
				if (nParams < 3 || Params[2].f_IsEmpty())
					return true;

				ch8 const *pPos = Params[2].f_GetStr();
				ch8 const *pEnd = pPos + Params[2].f_GetLen();
				for (;;)
				{
					ch8 const *pSeparator = pPos;
					while (pSeparator < pEnd && *pSeparator != ':')
						++pSeparator;

					NStorage::TCOptional<ch32> TextCode = fg_ParseKeyCode(CStrPtr(pPos, pSeparator - pPos));
					if (!TextCode)
						return false;

					if (!fg_IsControlCharacter(*TextCode) && o_Event.m_EventType != EKeyEventType::mc_Release)
						o_Event.m_Text += fg_CharToString(*TextCode);

					if (pSeparator == pEnd)
						break;

					pPos = pSeparator + 1;
				}

				return true;
			}
		;

		// Modifiers, text and the handling report ID can also follow the first parameter of a key sequence ending in a letter or tilde.
		auto fDecodeFields = [&](CKeyEvent &o_Event) -> bool
			{
				if (nParams > 4 || !fDecodeModifiers(o_Event) || !fDecodeText(o_Event))
					return false;

				fDecodeReportID(o_Event);

				return true;
			}
		;

		auto fEmitXtermKey = [&](ch32 _ScanCode, CStrPtr const &_Modifiers)
			{
				NStorage::TCOptional<EKeyModifier> Modifiers = fg_ParseXtermModifiers(_Modifiers);
				if (!Modifiers)
					return;

				CKeyEvent Event;
				Event.m_ScanCode = _ScanCode;
				Event.m_Modifiers = *Modifiers;

				if (fg_KeyTypesItsCode(_ScanCode, *Modifiers))
					Event.m_Text = fg_CharToString(_ScanCode);

				fp_EmitKey(fg_Move(Event));
			}
		;

		// xterm prefixes the parameter list with '>' when modifyCursorKeys or modifyFunctionKeys is 3.
		bool bXtermPrivate = Params[0].f_StartsWith(">") && (_Final == '~' || fg_LetterKeyCode(_Final));
		if (bXtermPrivate)
		{
			Params[0] = CStrPtr(Params[0].f_GetStr() + 1, Params[0].f_GetLen() - 1);

			if (nParams != 2 || Params[0].f_IsEmpty() || Params[1].f_IsEmpty())
				return;
		}

		switch (_Final)
		{
		case 'u':
			{
				// xterm and Mintty can send 8 or 127 for modified Backspace. Only 8 distinguishes this form from kitty Backspace (127).
				NStorage::TCOptional<int32> Code = fg_ParseDecimalField(Params[0]);
				if (Code && *Code == 8 && nParams == 2 && !Params[1].f_IsEmpty())
				{
					fEmitXtermKey(ch32(EKey::mc_Backspace), Params[1]);

					break;
				}

				// CSI unicode[:shifted[:base]] ; modifiers[:event] ; text [; report-id] u
				CStrPtr KeyParts[3];
				umint nKeyParts = fg_SplitPieces(Params[0], ':', KeyParts);

				NStorage::TCOptional<ch32> Key = fg_ParseKey(KeyParts[0]);
				if (!Key || nKeyParts > 3)
					return;

				CKeyEvent Event;
				Event.m_ScanCode = *Key;

				if (!fDecodeFields(Event))
					return;

				if (nKeyParts == 3)
				{
					if (NStorage::TCOptional<ch32> BaseLayoutKey = fg_ParseKey(KeyParts[2]))
						Event.m_BaseLayoutKey = *BaseLayoutKey;
				}

				// The handling extension maps legacy-only keys from U+F500 in EKey order: Insert through End, then F1 through F12.
				if (Event.m_ScanCode >= 0xF500 && Event.m_ScanCode <= 0xF515)
				{
					ch32 Offset = Event.m_ScanCode - 0xF500;
					Event.m_ScanCode = Offset < 10 ? ch32(EKey::mc_Insert) + Offset : ch32(EKey::mc_F1) + (Offset - 10);
				}

				// An empty text field before a report ID still allows the parser to infer text.
				bool bHasTextField = nParams >= 3 && !Params[2].f_IsEmpty();
				if (!bHasTextField && Event.m_EventType != EKeyEventType::mc_Release && fg_KeyTypesItsCode(Event.m_ScanCode, Event.m_Modifiers))
				{
					// Infer no text for Alt shortcuts. Composed characters such as those entered with Option arrive with explicit text.
					// Use a valid shifted character as supplied. The Caps Lock fallback covers ASCII letters and part of Latin-1.
					ch32 TextCode = Event.m_ScanCode;
					bool bReportedText = false;
					if (fg_IsSet(Event.m_Modifiers, EKeyModifier::mc_Shift))
					{
						NStorage::TCOptional<ch32> ShiftedKey;
						if (nKeyParts >= 2)
							ShiftedKey = fg_ParseKeyCode(KeyParts[1]);

						if (ShiftedKey && !fg_IsControlCharacter(*ShiftedKey) && !fg_IsFunctionalKeyCode(*ShiftedKey))
						{
							TextCode = *ShiftedKey;
							bReportedText = true;
						}
						else
							TextCode = fg_CharUpperCase(TextCode);
					}

					if (!bReportedText && fg_IsSet(Event.m_Modifiers, EKeyModifier::mc_CapsLock))
					{
						ch32 UpperCase = fg_CharUpperCase(TextCode);
						TextCode = TextCode == UpperCase ? fg_CharLowerCase(TextCode) : UpperCase;
					}

					if (!fg_IsControlCharacter(TextCode))
						Event.m_Text = fg_CharToString(TextCode);
				}

				if (Event.m_ScanCode != ch32(EKey::mc_None) || !Event.m_Text.f_IsEmpty())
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

				NStorage::TCOptional<int32> Number = fg_ParseDecimalField(Params[0]);

				// The default xterm modifyOtherKeys form is CSI 27 ; modifiers ; character ~.
				// Use the reported character directly without applying Shift or Caps Lock. Both 8 and 127 represent Backspace.
				if (Number && *Number == 27 && nParams == 3)
				{
					NStorage::TCOptional<int32> Code = fg_ParseDecimalField(Params[2]);
					NStorage::TCOptional<ch32> Key = fg_ParseKey(Params[2]);
					if (Code && *Code == 8)
						Key = ch32(EKey::mc_Backspace);

					if (Key && *Key != ch32(EKey::mc_None) && !Params[1].f_IsEmpty())
						fEmitXtermKey(*Key, Params[1]);

					break;
				}

				ch32 ScanCode = Number ? fg_TildeKeyCode(*Number) : 0;
				if (!ScanCode)
					break;

				if (bXtermPrivate)
				{
					fEmitXtermKey(ScanCode, Params[1]);

					break;
				}

				CKeyEvent Event;
				Event.m_ScanCode = ScanCode;

				if (fDecodeFields(Event))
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

				if (!fg_IsKeyPrefix(Params[0]) || !fDecodeFields(Event))
					break;

				Event.m_Modifiers |= EKeyModifier::mc_Shift;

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

				// Both F3 and cursor position reports end in 'R'. Requiring the default key prefix excludes
				// reports for rows other than 1. A report for row 1 can still look like F3.
				if (nParams >= 2 && !fg_IsKeyPrefix(Params[0]))
					break;

				if (bXtermPrivate)
				{
					fEmitXtermKey(ScanCode, Params[1]);

					break;
				}

				// With modifyCursorKeys set to 0, xterm sends just the modifier parameter.
				if (nParams == 1)
				{
					fEmitXtermKey(ScanCode, Params[0]);

					break;
				}

				CKeyEvent Event;
				Event.m_ScanCode = ScanCode;

				if (fDecodeFields(Event))
					fp_EmitKey(fg_Move(Event));

				break;
			}
		}
	}

	// Legacy Alt shortcuts carry no text for the caller to insert.
	void CAnsiEncodingParseInput::fp_EmitLegacyAlt(ch32 _Character)
	{
		if (_Character < 0x20 || _Character == 0x7F)
		{
			fp_EmitControl(ch8(_Character), EKeyModifier::mc_Alt);

			return;
		}

		if (!fg_TypesText(_Character))
			return;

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

						// SS3 accepts a modifier alone or after an explicit 1, as in ESC O 5 P and ESC O 1 ; 5 P.
						CStrPtr Pieces[2];
						umint nPieces = fg_SplitPieces(Params, ';', Pieces);

						NStorage::TCOptional<EKeyModifier> Modifiers;
						if (nPieces == 1 || (nPieces == 2 && !Pieces[0].f_IsEmpty() && !Pieces[1].f_IsEmpty() && fg_IsKeyPrefix(Pieces[0])))
							Modifiers = fg_ParseXtermModifiers(Pieces[nPieces - 1]);

						if (!Modifiers)
						{
							pParse = pSequence;

							break;
						}

						CKeyEvent Event;
						Event.m_ScanCode = Key.m_ScanCode;
						Event.m_Modifiers = *Modifiers | Key.m_Modifiers;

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
						// ST (ESC followed by a backslash) ends every string type. Only OSC also accepts BEL.
						// Any other ESC can start the next sequence.
						ch8 Introducer = *pSequence;
						++pSequence;

						ESequenceParse Result = ESequenceParse::mc_Incomplete;
						while (pSequence < pEnd)
						{
							if (*pSequence == '\x07' && Introducer == ']')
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
						uch8 Lead = uch8(*pSequence);
						umint SequenceLen = fg_UTF8SequenceLen(Lead);

						// Allow Latin-1 after ESC only for an isolated byte. A continuation byte rules out that fallback
						// even when the UTF-8 sequence never completes.
						umint nContinuation = 0;
						while (nContinuation + 1 < SequenceLen && pSequence + nContinuation + 1 < pEnd && (uch8(pSequence[nContinuation + 1]) & uch8(0xC0)) == uch8(0x80))
							++nContinuation;

						bool bLoneByte = pSequence + 1 >= pEnd || (uch8(pSequence[1]) & uch8(0xC0)) != uch8(0x80);

						if (nContinuation + 1 < SequenceLen && pSequence + nContinuation + 1 < pEnd)
						{
							if (bLoneByte)
								fp_EmitLegacyAlt(ch32(Lead));

							pParse = pSequence + nContinuation + 1;

							break;
						}

						if (umint(pEnd - pSequence) < SequenceLen || (Lead >= 0x80 && pSequence + 1 >= pEnd))
						{
							mp_InputBuffer = mp_InputBuffer.f_Extract(pParse - pStartParse);

							return;
						}

						ch32 Character = ch32(Lead);
						if (SequenceLen > 1)
						{
							if (auto iSequence = fg_GetUnicodeIterator(pSequence, SequenceLen))
								Character = *iSequence;
						}

						// The iterator can decode an overlong sequence as a control key. Validate before emitting the event.
						if (SequenceLen == 1 ? Lead < 0x80 || bLoneByte : fg_IsValidUTF8(pSequence, SequenceLen))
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
				fp_EmitControl(Char, EKeyModifier::mc_None);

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

				if (fg_UTF8SequenceLen(uch8(*pLead)) > umint(pParse - pLead))
				{
					pParse = pLead;
					bIncompleteCodepoint = true;
				}
			}

			for (ch8 const *pCodepoint = pRunStart; pCodepoint < pParse;)
			{
				umint SequenceLen = fg_UTF8SequenceLen(uch8(*pCodepoint));

				// The Unicode iterator accepts malformed input. Skip one invalid byte at a time to preserve the next key.
				if (SequenceLen > umint(pParse - pCodepoint) || !fg_IsValidUTF8(pCodepoint, SequenceLen))
				{
					++pCodepoint;

					continue;
				}

				ch32 Codepoint = *fg_GetUnicodeIterator(pCodepoint, SequenceLen);
				pCodepoint += SequenceLen;

				if (fg_IsControlCharacter(Codepoint))
					continue;

				// For literal UTF-8 in U+E004–U+E06E, omit the scan code so the character cannot trigger a key binding.
				CKeyEvent Event;
				Event.m_ScanCode = fg_TypesText(Codepoint) ? Codepoint : ch32(EKey::mc_None);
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
	// The byte after ESC identifies the key. Treat an isolated non-ASCII byte as Latin-1
	// except for C1 controls. Discard incomplete UTF-8 if a continuation byte has arrived.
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

		if (nResolved == 2)
			fp_EmitLegacyAlt(AltCharacter);

		fp_Parse(Remaining);

		return f_HasPendingInput();
	}
}
