// Copyright © Unbroken AB
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception

#include "Malterlib_CommandLine.h"
#include "Malterlib_CommandLine_Implementation_Internal.h"

namespace NMib::NCommandLine::NPrivate
{
	NStr::CStr fg_ParseIdentifier(NStr::CStr const &_Name, bool &o_bIsOptional, bool &o_bIsVector)
	{
		if (_Name.f_IsEmpty())
			DMibError("The declaration name cannot be empty. Use '*' in an object template to match any remaining key.");

		if (_Name == "*")
		{
			o_bIsOptional = false;
			o_bIsVector = false;

			return _Name;
		}

		NStr::CStr Identifier = _Name;
		o_bIsOptional = false;
		if (Identifier[Identifier.f_GetLen() - 1] == '?')
		{
			o_bIsOptional = true;
			Identifier = Identifier.f_Left(Identifier.f_GetLen() - 1);
		}

		o_bIsVector = false;
		if (Identifier.f_GetLen() >= 3 && Identifier.f_FindReverse("...") == Identifier.f_GetLen() - 3)
		{
			o_bIsVector = true;
			Identifier = Identifier.f_Left(Identifier.f_GetLen() - 3);
		}

		return Identifier;
	}

	void fg_ParseDescription(NEncoding::CEJsonOrdered const &_Object, NStr::CStr &o_Short, NStr::CStr &o_Long)
	{
		NStr::CStr Description = _Object["Description"].f_String();
		o_Short = fg_GetStrLineSep(Description).f_Trim();
		o_Long = Description.f_Trim();
	}

	void fg_CheckType(NEncoding::CEJsonSorted const &_Value, NEncoding::EEJsonType _Type)
	{
		if (_Value.f_EType() != _Type)
			DMibError(fg_Format("Expected '{}', got '{}' for value {}", NEncoding::fg_EJsonTypeToString(_Type), NEncoding::fg_EJsonTypeToString(_Value.f_EType()), _Value).f_TrimRight());
	}

	// Read an optional sign and digits from a NUL-terminated string. The default base is decimal.
	// The case-insensitive prefixes 0x, 0b and 0o select hexadecimal, binary and octal.
	// With no digits, o_pParse stays unchanged. Otherwise it advances past all digits, even on overflow.
	// Only mc_Parsed sets o_Value.
	EParseIntegerResult fg_ParseInt64(ch8 const * &o_pParse, int64 &o_Value)
	{
		ch8 const *pParse = o_pParse;

		bool bNegative = false;
		if (*pParse == '+' || *pParse == '-')
		{
			bNegative = *pParse == '-';
			++pParse;
		}

		uint64 Base = 10;
		if (pParse[0] == '0')
		{
			if (pParse[1] == 'x' || pParse[1] == 'X')
				Base = 16;
			else if (pParse[1] == 'b' || pParse[1] == 'B')
				Base = 2;
			else if (pParse[1] == 'o' || pParse[1] == 'O')
				Base = 8;

			if (Base != 10)
				pParse += 2;
		}

		ch8 const *pDigits = pParse;
		uint64 Magnitude = 0;
		bool bOutOfRange = false;
		for (;; ++pParse)
		{
			ch8 Character = *pParse;
			uint64 Digit;
			if (Character >= '0' && Character <= '9')
				Digit = uint64(Character - '0');
			else if (Character >= 'a' && Character <= 'z')
				Digit = uint64(Character - 'a') + 10;
			else if (Character >= 'A' && Character <= 'Z')
				Digit = uint64(Character - 'A') + 10;
			else
				break;

			if (Digit >= Base)
				break;

			if (fg_MultiplyOverflow(Magnitude, Base, Magnitude) || Magnitude > TCLimitsInt<uint64>::mc_Max - Digit)
				bOutOfRange = true;
			else
				Magnitude += Digit;
		}

		if (pParse == pDigits)
			return EParseIntegerResult::mc_Invalid;

		o_pParse = pParse;

		uint64 Limit = uint64(TCLimitsInt<int64>::mc_Max) + (bNegative ? 1 : 0);
		if (bOutOfRange || Magnitude > Limit)
			return EParseIntegerResult::mc_OutOfRange;

		o_Value = bNegative ? int64(0 - Magnitude) : int64(Magnitude);

		return EParseIntegerResult::mc_Parsed;
	}

	// Only characters accepted by fg_CharIsWhiteSpace, including backspace, may follow the digits.
	// Check the stored length so an embedded NUL cannot hide a suffix. Use o_Value only on mc_Parsed.
	EParseIntegerResult fg_ParseInt64(NStr::CStr const &_String, int64 &o_Value)
	{
		ch8 const *pParse = _String.f_GetStr();
		ch8 const *pEnd = pParse + _String.f_GetLen();

		auto Result = fg_ParseInt64(pParse, o_Value);
		if (Result == EParseIntegerResult::mc_Invalid)
			return Result;

		while (pParse < pEnd && NStr::fg_CharIsWhiteSpace(*pParse))
			++pParse;

		if (pParse != pEnd)
			return EParseIntegerResult::mc_Invalid;

		return Result;
	}
}
