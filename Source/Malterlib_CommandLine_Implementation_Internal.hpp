// Copyright © Unbroken AB
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception

#pragma once

#include <Mib/Core/Core>
#include <Mib/Graphics/ColorR8G8B8>

namespace NMib::NCommandLine
{
	template <typename t_CCustomization>
	uint32 TCCommandLineSpecification<t_CCustomization>::CInternal::fs_ColorRGB(EColor _Color)
	{
		switch (_Color)
		{
		case EColor_Executable: return 0x00e4e6;
		case EColor_Command: return 0x1cb900;
		case EColor_Parameter: return 0xb8aaff;
		case EColor_GlobalOption: return 0xff7700;
		case EColor_SectionOption: return 0xffa600;
		case EColor_Option: return 0xffd700;
		case EColor_String: return 0x009eff;
		case EColor_Number: return 0xff0080;
		case EColor_Constant: return 0xff8ac5;
		case EColor_Date: return 0xff5bad;
		case EColor_Binary: return 0x808080;
		case EColor_Value: return 0xc0c0c0;
		case EColor_Error: return 0xff3f1c;
		case EColor_Default: return 0x909090;
		case EColor_Type: return 0xb8aaff;
		case EColor_BuiltInType: return 0xff5966;
		case EColor_ObjectName: return 0xffa600;
		case EColor_Heading1:
		case EColor_None:
		default:
			return 0;
		}
	}

	template <typename t_CCustomization>
	NStr::CStr TCCommandLineSpecification<t_CCustomization>::CInternal::fs_ColorCode(EColor _Color, NCommandLine::EAnsiEncodingFlag _AnsiFlags)
	{
		if (!(_AnsiFlags & EAnsiEncodingFlag_Color))
			return {};

		CAnsiEncoding AnsiEncoding(_AnsiFlags);

		if (_Color == EColor_Heading1)
			return AnsiEncoding.f_Bold();

		uint32 RGB = fs_ColorRGB(_Color);
		if (!RGB)
			return {};

		return AnsiEncoding.f_ForegroundRGB(RGB);
	}

	template <typename t_CCustomization>
	NStr::CStr TCCommandLineSpecification<t_CCustomization>::CInternal::fs_DullColorCode(EColor _Color, NCommandLine::EAnsiEncodingFlag _AnsiFlags)
	{
		if (!(_AnsiFlags & EAnsiEncodingFlag_Color))
			return {};

		uint32 RGB = fs_ColorRGB(_Color);
		if (!RGB)
			return fs_ColorCode(_Color, _AnsiFlags);

		NGraphics::CColorR8G8B8 Color{.m_Color = RGB};
		fp32 Red = fp32(1.0f / 255.0f) * Color.f_Red();
		fp32 Green = fp32(1.0f / 255.0f) * Color.f_Green();
		fp32 Blue = fp32(1.0f / 255.0f) * Color.f_Blue();

		// Convert RGB to HSV
		fp32 MaxComponent = fg_Max(Red, fg_Max(Green, Blue));
		fp32 MinComponent = fg_Min(Red, fg_Min(Green, Blue));
		fp32 Delta = MaxComponent - MinComponent;

		fp32 Hue = fp32(0.0f);
		if (Delta > fp32(0.0f))
		{
			if (MaxComponent == Red)
				Hue = fp32(60.0f) * ((Green - Blue) / Delta).f_Mod(fp32(6.0f));
			else if (MaxComponent == Green)
				Hue = fp32(60.0f) * ((Blue - Red) / Delta + fp32(2.0f));
			else
				Hue = fp32(60.0f) * ((Red - Green) / Delta + fp32(4.0f));
			if (Hue < fp32(0.0f))
				Hue += fp32(360.0f);
		}
		fp32 Saturation = (MaxComponent > fp32(0.0f)) ? (Delta / MaxComponent) : fp32(0.0f);
		fp32 Value = MaxComponent;

		// Decrease saturation, then solve for Value that preserves perceived brightness
		fp32 OriginalLuma = (fp32(0.299f) * Red + fp32(0.587f) * Green + fp32(0.114f) * Blue) * fp32(0.7f);
		Saturation *= fp32(0.7f);

		// Compute RGB at Value=1 to find the luminance scaling factor
		fp32 Chroma1 = Saturation;
		fp32 X1 = Chroma1 * (fp32(1.0f) - ((Hue / fp32(60.0f)).f_Mod(fp32(2.0f)) - fp32(1.0f)).f_Abs());
		fp32 M1 = fp32(1.0f) - Chroma1;

		fp32 R1, G1, B1;
		fp32 Hs = Hue / fp32(60.0f);
		if (Hs < fp32(1.0f))
		{
			R1 = Chroma1;
			G1 = X1;
			B1 = fp32(0.0f);
		}
		else if (Hs < fp32(2.0f))
		{
			R1 = X1;
			G1 = Chroma1;
			B1 = fp32(0.0f);
		}
		else if (Hs < fp32(3.0f))
		{
			R1 = fp32(0.0f);
			G1 = Chroma1;
			B1 = X1;
		}
		else if (Hs < fp32(4.0f))
		{
			R1 = fp32(0.0f);
			G1 = X1;
			B1 = Chroma1;
		}
		else if (Hs < fp32(5.0f))
		{
			R1 = X1;
			G1 = fp32(0.0f);
			B1 = Chroma1;
		}
		else
		{
			R1 = Chroma1;
			G1 = fp32(0.0f);
			B1 = X1;
		}

		R1 += M1;
		G1 += M1;
		B1 += M1;

		// All RGB components scale linearly with Value, so solve Value to match original luminance
		fp32 Y1 = fp32(0.299f) * R1 + fp32(0.587f) * G1 + fp32(0.114f) * B1;
		Value = ((Y1 > fp32(0.0f)) ? fg_Min(OriginalLuma / Y1, fp32(1.0f)) : fp32(0.0f));

		fp32 Rf = fg_Clamp(R1 * Value * fp32(255.0f), fp32(0.0f), fp32(255.0f));
		fp32 Gf = fg_Clamp(G1 * Value * fp32(255.0f), fp32(0.0f), fp32(255.0f));
		fp32 Bf = fg_Clamp(B1 * Value * fp32(255.0f), fp32(0.0f), fp32(255.0f));

		CAnsiEncoding AnsiEncoding(_AnsiFlags);
		return AnsiEncoding.f_ForegroundRGB(Rf.f_ToIntRound(), Gf.f_ToIntRound(), Bf.f_ToIntRound());
	}

	template <typename t_CCustomization>
	NStr::CStr TCCommandLineSpecification<t_CCustomization>::CInternal::fs_Color(NStr::CStr const &_String, EColor _Color, NCommandLine::EAnsiEncodingFlag _AnsiFlags)
	{
		using namespace NStr;
		auto ColorCode = fs_ColorCode(_Color, _AnsiFlags);
		if (ColorCode.f_IsEmpty())
			return _String;

		CAnsiEncoding AnsiEncoding(_AnsiFlags);
		return "{}{}{}"_f << ColorCode << _String << AnsiEncoding.f_Default();
	}

	template <typename t_CCustomization>
	TCCommandLineSpecification<t_CCustomization>::CInternal::CValue::CValue(NStr::CStr const &_Identifier, bool _bOptional)
		: m_Identifier(_Identifier)
		, m_bOptional(_bOptional)
	{
	}

	template <typename t_CCustomization>
	void TCCommandLineSpecification<t_CCustomization>::CInternal::CValue::f_Parse(NEncoding::CEJsonOrdered &&_Value)
	{
		if (auto *pDefault = _Value.f_GetMember("Default"))
			m_Default = NEncoding::CEJsonSorted::fs_FromCompatible(fg_Move(*pDefault));
		if (auto *pType = _Value.f_GetMember("Type"))
			m_TypeTemplate = NEncoding::CEJsonSorted::fs_FromCompatible(fg_Move(*pType));

		if (!m_Default.f_IsValid() && !m_TypeTemplate.f_IsValid())
			DMibError("An option needs to specify at least 'Default' or 'Type'");
		else if (m_Default.f_IsValid() && !m_TypeTemplate.f_IsValid())
			m_TypeTemplate = m_Default;

		fp_ValidateTemplate(m_TypeTemplate, m_Identifier, false);

		if (m_Default.f_IsValid())
			m_Default = f_ConvertValue(m_Default, EColor_None, NCommandLine::EAnsiEncodingFlag_None); // This will do checking to make sure that the default value matches the template

		NPrivate::fg_ParseDescription(_Value, m_ShortDescription, m_LongDescription);
	}

	template <typename t_CCustomization>
	NEncoding::CEJsonSorted TCCommandLineSpecification<t_CCustomization>::CInternal::f_ValidateParams(CCommand const &_Command, NEncoding::CEJsonSorted const &_Params) const
	{
		NEncoding::CEJsonSorted Params;

		auto fCheckValue = [&](CValue const &_Value)
			{
				if (!_Params.f_GetMember(_Value.m_Identifier))
				{
					if (!_Value.m_bOptional || _Value.m_Default.f_IsValid())
						DMibError(fg_Format("Missing non-optional parameter: {}", _Value.m_Identifier));
				}
			}
		;

		for (auto &Option : m_GlobalOptions)
			fCheckValue(Option);
		for (auto &Option : _Command.m_pSection->m_SectionOptions)
			fCheckValue(Option);
		for (auto &Option : _Command.m_Options)
			fCheckValue(Option);
		for (auto &Parameter : _Command.m_Parameters)
			fCheckValue(Parameter);

		bool bFoundCommand = false;
		for (auto &Param : _Params.f_Object())
		{
			CValue *pValue = nullptr;
			NStr::CStr const &ParamName = Param.f_Name();
			if (ParamName == "Command")
			{
				if (!Param.f_Value().f_IsString())
					DMibError("'Command' needs to be string");
				Params[ParamName] = Param.f_Value().f_String();
				bFoundCommand = true;
			}
			else
			{
				if (auto pParameter = _Command.m_ParametersByIdentifier.f_FindEqual(ParamName))
					pValue = *pParameter;
				else if (auto pOption = _Command.m_OptionsByIdentifier.f_FindEqual(ParamName))
					pValue = *pOption;
				else if (auto pOption = _Command.m_pSection->m_SectionOptionsByIdentifier.f_FindEqual(ParamName))
					pValue = *pOption;
				else if (auto pOption = m_GlobalOptionsByIdentifier.f_FindEqual(ParamName))
					pValue = *pOption;
				if (!pValue)
					DMibError(fg_Format("Unexpected parameter '{}' in command params", ParamName));
				Params[ParamName] = pValue->f_ConvertValue(Param.f_Value(), EColor_None, NCommandLine::EAnsiEncodingFlag_None);
			}
		}

		if (!bFoundCommand)
			DMibError("'Command' missing in params");

		return Params;
	}

	template <typename t_CCustomization>
	auto TCCommandLineSpecification<t_CCustomization>::CInternal::CValue::f_ConvertValue
		(
			NEncoding::CEJsonSorted const &_Value
			, EColor _Color
			, NCommandLine::EAnsiEncodingFlag _AnsiFlags
		)
		const
		-> NEncoding::CEJsonSorted
	{
		return fp_ConvertValue(m_TypeTemplate, _Value, fs_Color(m_Identifier, _Color, _AnsiFlags), false, _AnsiFlags);
	}

	template <typename t_CCustomization>
	auto TCCommandLineSpecification<t_CCustomization>::CInternal::CValue::f_ConvertValue
		(
			NEncoding::CEJsonSorted const &_Value
			, NStr::CStr const &_Identifier
			, EColor _Color
			, NCommandLine::EAnsiEncodingFlag _AnsiFlags
		)
		const
		-> NEncoding::CEJsonSorted
	{
		return fp_ConvertValue(m_TypeTemplate, _Value, fs_Color(_Identifier, _Color, _AnsiFlags), false, _AnsiFlags);
	}

	template <typename t_CCustomization>
	NStr::CStr TCCommandLineSpecification<t_CCustomization>::CInternal::CValue::f_FormatValue(NEncoding::CEJsonSorted const &_Value, NCommandLine::EAnsiEncodingFlag _AnsiFlags) const
	{
		return fp_FormatValue(m_TypeTemplate, _Value, _AnsiFlags);
	}

	template <typename t_CCustomization>
	NStr::CStr TCCommandLineSpecification<t_CCustomization>::CInternal::CValue::f_FormatType(NCommandLine::EAnsiEncodingFlag _AnsiFlags) const
	{
		return fp_FormatType(m_TypeTemplate, true, _AnsiFlags);
	}

	template <typename t_CCustomization>
	void TCCommandLineSpecification<t_CCustomization>::CInternal::CValue::f_AppendConvertValue
		(
			NEncoding::CEJsonSorted &o_Value
			, NEncoding::CEJsonSorted const &_Value
			, EColor _Color
			, NCommandLine::EAnsiEncodingFlag _AnsiFlags
		)
		const
	{
		NEncoding::CEJsonSorted NewParams = fp_ConvertValue(m_TypeTemplate.f_Array()[0], _Value, fs_Color(m_Identifier, _Color, _AnsiFlags), false, _AnsiFlags);
		o_Value.f_Array().f_Insert(NewParams);
	}

	template <typename t_CCustomization>
	void TCCommandLineSpecification<t_CCustomization>::CInternal::CValue::f_AppendConvertValue
		(
			NEncoding::CEJsonSorted &o_Value
			, NEncoding::CEJsonSorted const &_Value
			, NStr::CStr const &_Identifier
			, EColor _Color
			, NCommandLine::EAnsiEncodingFlag _AnsiFlags
		)
		const
	{
		NEncoding::CEJsonSorted NewParams = fp_ConvertValue(m_TypeTemplate.f_Array()[0], _Value, fs_Color(_Identifier, _Color, _AnsiFlags), false, _AnsiFlags);
		o_Value.f_Array().f_Insert(NewParams);
	}

	template <typename t_CCustomization>
	NEncoding::CEJsonSorted TCCommandLineSpecification<t_CCustomization>::CInternal::CValue::fp_ParseEJson(NStr::CStr const &_Value, NStr::CStr const &_Error) const
	{
		try
		{
			return NEncoding::CEJsonSorted::fs_FromString(_Value);
		}
		catch (NException::CException const &_Exception)
		{
			DMibError(fg_Format("{}: {}", _Error, _Exception.f_GetErrorStr()));
		}
	}

	template <typename t_CCustomization>
	void TCCommandLineSpecification<t_CCustomization>::CInternal::CValue::fp_ValidateTemplate
		(
			NEncoding::CEJsonSorted const &_Template
			, NStr::CStr const &_Identifier
			, bool _bPrevIsSetOf
		)
		const
	{
		using namespace NEncoding;
		switch (_Template.f_EType())
		{
		case EEJsonType_String:
		case EEJsonType_Integer:
		case EEJsonType_Float:
		case EEJsonType_Boolean:
		case EEJsonType_Binary:
		case EEJsonType_Date:
			break;
		case EEJsonType_UserType:
			{
				auto &TemplateUserType = _Template.f_UserType();
				if (TemplateUserType.m_Type == "$OneOf" || TemplateUserType.m_Type == "$OneOfType" || TemplateUserType.m_Type == "$AnyType")
				{
					bool bIsType = TemplateUserType.m_Type != "$OneOf";
					NEncoding::CEJsonSorted TemplateSet = NEncoding::CEJsonSorted::fs_FromJson(TemplateUserType.m_Value);

					auto &Set = TemplateSet.f_Array();

					NStr::CStr::CFormat FormatIdentifier("{}.{{{}}");
					if (bIsType)
						FormatIdentifier.f_SetFormatStr("{}.({})");

					umint iSet = 0;
					FormatIdentifier << _Identifier << iSet;

					for (auto &PossibleMatch : Set)
					{
						fp_ValidateTemplate(PossibleMatch, FormatIdentifier, !bIsType);
						++iSet;
					}
				}
			}
			break;
		case EEJsonType_Object:
			{
				auto &TemplateObject = _Template.f_Object();

				NContainer::TCSet<NStr::CStr> TemplateMemberNames;

				for (auto &TemplateMember : TemplateObject)
				{
					bool bOptional = false;
					bool bVector = false;
					NStr::CStr Identifier = NPrivate::fg_ParseIdentifier(TemplateMember.f_Name(), bOptional, bVector);

					if (bVector)
						DMibError("... vector form is not supported supported for object members");

					if (!TemplateMemberNames(Identifier).f_WasCreated())
						DMibError(fg_Format("[{}] Duplicate member '{}' in template object", _Identifier, Identifier));

					fp_ValidateTemplate(TemplateMember.f_Value(), fg_Format("{}.{}", _Identifier, Identifier), false);
				}
			}
			break;
		case EEJsonType_Array:
			{
				auto &TemplateArray = _Template.f_Array();
				if (TemplateArray.f_IsEmpty())
					break;

				if (TemplateArray.f_GetLen() > 1)
					DMibError(fg_Format("[{}] Template array can only contain one value. Use COneOf or COneOfType to specify different options. Array: {}", _Identifier, TemplateArray));

				auto &Template = TemplateArray.f_GetFirst();
				fp_ValidateTemplate(Template, fg_Format("{}.[]", _Identifier), false);
			}
			break;
		case EEJsonType_Null:
			if (_bPrevIsSetOf)
				break;
			DMibError("null can only be used in COneOf statements");
			break;
		default: DMibError("Invalid template type"); break;
		}
	}

	DMibImpErrorClassDefine(CCommandLineConvertException, NMib::NException::CException);

#define DMibCommandLineConvertException(d_Description) DMibImpError(CCommandLineConvertException, d_Description)

	template <typename t_CCustomization>
	auto TCCommandLineSpecification<t_CCustomization>::CInternal::CValue::fp_ConvertValue
		(
			NEncoding::CEJsonSorted const &_Template
			, NEncoding::CEJsonSorted const &_Value
			, NStr::CStr const &_Identifier
			, bool _bStrict
			, NCommandLine::EAnsiEncodingFlag _AnsiFlags
		)
		const
		-> NEncoding::CEJsonSorted
	{
		using namespace NEncoding;
		using namespace NStr;
		CEJsonSorted Return;
		try
		{
			switch (_Template.f_EType())
			{
			case EEJsonType_String:
				{
					NPrivate::fg_CheckType(_Value, _Template.f_EType());
					Return = _Value.f_String();
				}
				break;
			case EEJsonType_Integer:
				{
					if (_bStrict)
					{
						NPrivate::fg_CheckType(_Value, _Template.f_EType());
						Return = _Value.f_Integer();
					}
					else if (_Value.f_IsString())
					{
						int64 Value = 0;
						auto Result = NPrivate::fg_ParseInt64(_Value.f_String(), Value);

						if (Result == NPrivate::EParseIntegerResult::mc_Invalid)
							DMibError(fg_Format("Expected an integer, got {}", fs_Color("\"{}\""_f << _Value.f_String(), EColor_String, _AnsiFlags)));
						else if (Result == NPrivate::EParseIntegerResult::mc_OutOfRange)
							DMibError(fg_Format("{} is outside the signed 64-bit integer range", fs_Color("\"{}\""_f << _Value.f_String(), EColor_String, _AnsiFlags)));

						Return = Value;
					}
					else if (_Value.f_IsFloat())
					{
						// Converting an out-of-range float to int64 is undefined. The maximum rounds up to 2^63 in fp64, so use an exclusive upper bound.
						fp64 Value = _Value.f_Float();
						fp64 Limit = -fp64(TCLimitsInt<int64>::mc_Min);
						if (!(Value >= -Limit && Value < Limit))
							DMibError(fg_Format("{} is outside the signed 64-bit integer range", fs_Color("{}"_f << Value, EColor_Number, _AnsiFlags)));

						Return = Value.f_ToIntRound();
					}
					else
						Return = _Value.f_AsInteger();
				}
				break;
			case EEJsonType_Float:
				{
					if (_bStrict)
					{
						NPrivate::fg_CheckType(_Value, _Template.f_EType());
						Return = _Value.f_Float();
					}
					else if (_Value.f_IsString())
					{
						fp64 Value = _Value.f_String().f_ToFloatExact(fp64::fs_Inf());
						if (Value == fp64::fs_Inf())
							DMibError(fg_Format("Failed to parse {} as a float value", fs_Color("\"{}\""_f << _Value.f_String(), EColor_String, _AnsiFlags)));
						Return = Value;
					}
					else
						Return = _Value.f_AsFloat();
				}
				break;
			case EEJsonType_Boolean:
				{
					if (_bStrict)
					{
						NPrivate::fg_CheckType(_Value, _Template.f_EType());
						Return = _Value.f_Boolean();
					}
					else if (_Value.f_IsString())
					{
						if (_Value.f_String() == "true")
							Return = true;
						else if (_Value.f_String() == "false")
							Return = false;
						else
						{
							int64 Value = -1;
							if (NPrivate::fg_ParseInt64(_Value.f_String(), Value) != NPrivate::EParseIntegerResult::mc_Parsed)
								Value = -1;

							if (Value == 1)
								Return = true;
							else if (Value == 0)
								Return = false;
							else
								DMibError(fg_Format("Failed to parse {} as a boolean value", fs_Color("\"{}\""_f << _Value.f_String(), EColor_String, _AnsiFlags)));
						}
					}
					else
						Return = _Value.f_AsBoolean();
				}
				break;
			case EEJsonType_Binary:
				{
					if (_Value.f_IsBinary())
						Return = _Value;
					else if (_Value.f_IsString())
					{
						NContainer::CByteVector Data;
						fg_Base64Decode(_Value.f_String(), Data);
						Return = Data;
					}
					else
						DMibError("Binary can only be converted from string");
				}
				break;
			case EEJsonType_Date:
				{
					if (_Value.f_IsDate())
					{
						Return = _Value;
						break;
					}
					if (!_Value.f_IsString())
						DMibError("Date can only be converted from string");

					auto fReportError = [&](CStr const &_Error)
						{
							DMibError
								(
									fg_Format
									(
										"Failed to parse {} as a date: {}. Date format is: Year-Month-Day [Hour[:Minute[:Second[.Fraction]]]]"
										, fs_Color("\"{}\""_f << _Value.f_String(), EColor_String, _AnsiFlags)
										, _Error
									)
								)
							;
						}
					;

					// Only the year can start with a sign. A second '-' before the month denotes an empty field.
					auto fParseInt = [&](ch8 const * &o_pParse, ch8 _Terminator, int64 _Min, int64 _Max, bool _bSigned = false) -> int64
						{
							bool bHasSign = *o_pParse == '+' || *o_pParse == '-';

							ch8 const *pFieldEnd = o_pParse;
							if (bHasSign && _bSigned)
								++pFieldEnd;

							while (*pFieldEnd && *pFieldEnd != _Terminator && !fg_CharIsWhiteSpace(*pFieldEnd))
								++pFieldEnd;

							// Include the rest of the input when the field is empty so the offending separator is visible.
							auto fField = [&]
								{
									CStr Field = pFieldEnd == o_pParse ? CStr(o_pParse) : CStr(o_pParse, pFieldEnd - o_pParse);

									return fs_Color("\"{}\""_f << Field, EColor_String, _AnsiFlags);
								}
							;

							ch8 const *pParse = o_pParse;
							int64 Value = 0;
							auto Result = NPrivate::fg_ParseInt64(pParse, Value);

							if (Result == NPrivate::EParseIntegerResult::mc_Invalid || pParse != pFieldEnd || (bHasSign && !_bSigned))
								fReportError(fg_Format("Expected an integer field, got {}", fField()));

							if (Result == NPrivate::EParseIntegerResult::mc_OutOfRange || Value < _Min || Value > _Max)
								fReportError(fg_Format("{} is out of range", fField()));

							o_pParse = pFieldEnd;
							if (*o_pParse == _Terminator)
								++o_pParse;

							return Value;
						}
					;

					// The field parser stops at the first NUL, but callers can supply a longer string.
					CStr const &RawString = _Value.f_String();
					for (umint iChar = 0; iChar < RawString.f_GetLen(); ++iChar)
					{
						if (!RawString.f_GetStr()[iChar])
							fReportError("Dates cannot contain a NUL character");
					}

					CStr DateString = RawString.f_Trim();

					if (DateString == "INVALID")
					{
						Return = NTime::CTime();
						break;
					}

					ch8 const *pParse = DateString.f_GetStr();

					if (!*pParse)
						fReportError("Missing year");

					// fParseInt consumes the separator. Once present, it makes even an optional field mandatory.
					auto fHasNextField = [&](ch8 _Separator, ch8 const *_pMissing, bool _bRequired = false) -> bool
						{
							if (!*pParse)
							{
								if (_bRequired || pParse[-1] == _Separator)
									fReportError(_pMissing);

								return false;
							}

							if (pParse[-1] != _Separator)
								fReportError(fg_Format("Unexpected text {}", fs_Color("\"{}\""_f << pParse, EColor_String, _AnsiFlags)));

							return true;
						}
					;

					using CTimeConst = NTime::NPrivate::CConst;

					int64 Year = fParseInt(pParse, '-', CTimeConst::mc_StartOfTimeYear, CTimeConst::mc_MaxYear, true);

					fHasNextField('-', "Missing month", true);
					uint32 Month = uint32(fParseInt(pParse, '-', 0, TCLimitsInt<uint32>::mc_Max));

					fHasNextField('-', "Missing day", true);
					uint32 Day = uint32(fParseInt(pParse, ' ', 0, TCLimitsInt<uint32>::mc_Max));

					uint32 Hour = 0;
					uint32 Minute = 0;
					uint32 Second = 0;
					fp64 Fraction = 0;

					if (fHasNextField(' ', "Missing hour"))
						Hour = uint32(fParseInt(pParse, ':', 0, TCLimitsInt<uint32>::mc_Max));
					if (fHasNextField(':', "Missing minute"))
						Minute = uint32(fParseInt(pParse, ':', 0, TCLimitsInt<uint32>::mc_Max));

					bool bHasFraction = false;

					if (fHasNextField(':', "Missing second"))
					{
						Second = uint32(fParseInt(pParse, '.', 0, TCLimitsInt<uint32>::mc_Max));
						bHasFraction = fHasNextField('.', "Expected digits after the decimal point");
					}

					if (bHasFraction)
					{
						// The fraction is a sequence of decimal digits. A floating-point parser would also accept an exponent.
						ch8 const *pDigits = pParse;
						while (*pParse >= '0' && *pParse <= '9')
							++pParse;

						if (pParse == pDigits)
							fReportError("Expected digits after the decimal point");

						Fraction = (CStr("0.") + CStr(pDigits, pParse - pDigits)).f_ToFloatExact(fp64(0.0));
					}

					if (*pParse)
						fReportError(fg_Format("Unexpected text {}", fs_Color("\"{}\""_f << pParse, EColor_String, _AnsiFlags)));

					if (fg_Clamp(Month, 1u, 12u) != Month)
						fReportError("Invalid month");
					if (fg_Clamp(Day, 1u, umint(NTime::CTimeConvert::fs_GetDaysInMonth(Year, Month - 1))) != Day)
						fReportError("Invalid day");
					if (fg_Clamp(Hour, 0u, 23u) != Hour)
						fReportError("Invalid hour");
					if (fg_Clamp(Minute, 0u, 59u) != Minute)
						fReportError("Invalid minute");
					if (fg_Clamp(Second, 0u, 59u) != Second)
						fReportError("Invalid second");
					// A decimal fraction just below one can round to 1.0, outside the range fs_CreateTime accepts.
					if (!(Fraction >= 0.0 && Fraction < 1.0))
						fReportError("Invalid fraction");

					// CTime covers only part of its first and last years. Check the full date and time before calling fs_CreateTime.
					int64 const DateTime[] = {Year, int64(Month) - 1, int64(Day) - 1, Hour, Minute, Second};
					int64 const StartOfTime[] = {CTimeConst::mc_StartOfTimeYear, CTimeConst::mc_StartOfTimeMonthIndex, CTimeConst::mc_StartOfTimeDayOfMonthIndex, 0, 0, 0};
					int64 const EndOfTime[] =
						{
							CTimeConst::mc_MaxYear
							, CTimeConst::mc_EndOfTimeMonthIndex
							, CTimeConst::mc_EndOfTimeDayOfMonthIndex
							, CTimeConst::mc_EndOfTimeHour
							, CTimeConst::mc_EndOfTimeMinute
							, CTimeConst::mc_EndOfTimeSecond
						}
					;

					auto fCompare = [&](int64 const (&_Left)[6], int64 const (&_Right)[6]) -> int64
						{
							for (umint iPart = 0; iPart < 6; ++iPart)
							{
								if (_Left[iPart] != _Right[iPart])
									return _Left[iPart] < _Right[iPart] ? -1 : 1;
							}

							return 0;
						}
					;

					if (fCompare(DateTime, StartOfTime) < 0 || fCompare(DateTime, EndOfTime) > 0)
						fReportError("Date is outside the supported range");

					Return = NTime::CTimeConvert::fs_CreateTime(Year, Month, Day, Hour, Minute, Second, Fraction);
				}
				break;
			case EEJsonType_UserType:
				{
					auto &TemplateUserType = _Template.f_UserType();
					if (TemplateUserType.m_Type == "$OneOf" || TemplateUserType.m_Type == "$OneOfType" || TemplateUserType.m_Type == "$AnyType")
					{
						bool bIsType = TemplateUserType.m_Type != "$OneOf";
						CEJsonSorted TemplateSet = CEJsonSorted::fs_FromJson(TemplateUserType.m_Value);

						auto &Set = TemplateSet.f_Array();

						CStr::CFormat FormatIdentifier("{}.{{{}}");
						if (bIsType)
							FormatIdentifier.f_SetFormatStr("{}.({})");

						umint iSet = 0;
						FormatIdentifier << _Identifier << iSet;

						{
							NException::CDisableExceptionTraceScope DisableExceptionTrace;
							for (auto &PossibleMatch : Set)
							{
								try
								{
									CEJsonSorted Value = fp_ConvertValue(PossibleMatch, _Value, FormatIdentifier, _bStrict, _AnsiFlags);
									if (bIsType)
										return Value;
									else if (Value == PossibleMatch)
										return Value;
								}
								catch (NException::CException const &)
								{
								}
								++iSet;
							}
						}

						DMibError(fg_Format("Could not match {} to any member in set: {}", fp_FormatValue(_Template, _Value, _AnsiFlags), fp_FormatType(TemplateSet, bIsType, _AnsiFlags)));

						break;
					}
					if (_Value.f_IsUserType())
					{
						auto &UserType = _Value.f_UserType();
						if (UserType.m_Type != TemplateUserType.m_Type)
							DMibError(fg_Format("Incorrect user type: '{}' != '{}'", UserType.m_Type, TemplateUserType.m_Type));
						Return = _Value;
						break;
					}
					DMibError("Converting to user type is not supported");
				}
				break;
			case EEJsonType_Object:
				{
					CEJsonSorted RawValue;
					if (_bStrict)
					{
						NPrivate::fg_CheckType(_Value, _Template.f_EType());
						RawValue = _Value.f_Object();
					}
					else if (_Value.f_IsObject())
						RawValue = _Value;
					else if (_Value.f_IsString())
					{
						RawValue = fp_ParseEJson(_Value.f_String(), "Error parsing object parameter");
						if (!RawValue.f_IsObject())
							DMibError("Expected object");
					}
					else
						DMibError("Object can only be converted from string");

					auto &TemplateObject = _Template.f_Object();

					if (!TemplateObject.f_OrderedIterator())
					{
						// Allow anything
						Return = RawValue;
					}
					else
					{
						auto &InputObject = RawValue.f_Object();
						auto &OutputObject = Return.f_Object();
						NContainer::TCSet<CStr> TemplateMemberNames;

						CEJsonSorted const *pWildcard = nullptr;

						for (auto &TemplateMember : TemplateObject)
						{
							bool bOptional = false;
							bool bVector = false;
							CStr Identifier = NPrivate::fg_ParseIdentifier(TemplateMember.f_Name(), bOptional, bVector);

							DMibCheck(!bVector);

							if (Identifier == "*")
							{
								DMibCheck(!pWildcard);
								pWildcard = &TemplateMember.f_Value();
								continue;
							}

							TemplateMemberNames[Identifier];

							auto *pInputMember = InputObject.f_GetMember(Identifier);
							if (!pInputMember)
							{
								if (!bOptional)
									DMibError(fg_Format("Missing required member '{}' in object", TemplateMember.f_Name()));
								continue;
							}

							OutputObject.f_CreateMember(Identifier) = fp_ConvertValue(TemplateMember.f_Value(), *pInputMember, fg_Format("{}.{}", _Identifier, Identifier), true, _AnsiFlags);
						}

						for (auto &InputMember : InputObject)
						{
							if (!TemplateMemberNames.f_FindEqual(InputMember.f_Name()))
							{
								if (!pWildcard)
									DMibError(fg_Format("Unexpected member '{}' in input object", InputMember.f_Name()));
								OutputObject.f_CreateMember(InputMember.f_Name())
									= fp_ConvertValue(*pWildcard, InputMember.f_Value(), fg_Format("{}.{}", _Identifier, InputMember.f_Name()), true, _AnsiFlags)
								;
							}
						}
					}
				}
				break;
			case EEJsonType_Array:
				{
					CEJsonSorted RawValue;
					if (_bStrict)
					{
						NPrivate::fg_CheckType(_Value, _Template.f_EType());
						RawValue = _Value.f_Array();
					}
					else if (_Value.f_IsArray())
						RawValue = _Value;
					else if (_Value.f_IsString())
					{
						CStr TrimmedValue = _Value.f_String().f_Trim();
						if (TrimmedValue.f_StartsWith("["))
						{
							RawValue = fp_ParseEJson(_Value.f_String(), "Error parsing array parameter");
							if (!RawValue.f_IsArray())
								DMibError("Expected array");
						}
						else
						{
							if (_Value.f_String().f_IsEmpty())
								RawValue = EEJsonType_Array;
							else
								RawValue = _Value.f_String().f_SplitEscaped(',');
						}
					}
					else
						DMibError("Array can only be converted from string");

					auto &TemplateArray = _Template.f_Array();
					if (TemplateArray.f_IsEmpty())
					{
						Return = RawValue;
						break;
					}

					DMibCheck(TemplateArray.f_GetLen() == 1);

					auto &OutputArray = Return.f_Array();
					auto &InputArray = RawValue.f_Array();
					if (TemplateArray.f_GetLen() == 1)
					{
						auto &Template = TemplateArray.f_GetFirst();
						CStr Identifier = fg_Format("{}.[]", _Identifier);
						for (auto &InputElement : InputArray)
							OutputArray.f_Insert() = fp_ConvertValue(Template, InputElement, Identifier, true, _AnsiFlags);
					}

					Return = RawValue;
				}
				break;
			case EEJsonType_Null:
				if (_bStrict)
				{
					NPrivate::fg_CheckType(_Value, _Template.f_EType());
					Return = nullptr;
					break;
				}
				else if (_Value.f_IsNull())
				{
					Return = _Value;
					break;
				}
				else if (_Value.f_IsString())
				{
					if (_Value.f_String() == "null")
					{
						Return = nullptr;
						break;
					}
					else
						DMibError(fg_Format("Failed to parse {} as a null value", fs_Color("\"{}\""_f << _Value.f_String(), EColor_String, _AnsiFlags)));
				}
				else
					DMibError("Null can only be converted from string");
				break;
			default: DMibError("Invalid template type"); break;
			}
		}
		catch (CCommandLineConvertException const &)
		{
			throw;
		}
		catch (NException::CException const &_Exception)
		{
			DMibCommandLineConvertException(fg_Format("{}: {}", _Identifier, _Exception.f_GetErrorStr()));
		}

		return Return;
	}

	template <typename t_CCustomization>
	auto TCCommandLineSpecification<t_CCustomization>::CInternal::CValue::fp_FormatType
		(
			NEncoding::CEJsonSorted const &_Template
			, bool _bType
			, NCommandLine::EAnsiEncodingFlag _AnsiFlags
		)
		const
		-> NStr::CStr
	{
		using namespace NEncoding;
		using namespace NStr;

		auto fToString = [&](CEJsonSorted const &_Value)
			{
				return _Value.f_ToStringColored(_AnsiFlags, "    ", EJsonDialectFlag_AllowUndefined | EJsonDialectFlag_AllowInvalidFloat | EJsonDialectFlag_TrimWhitespace);
			}
		;
		auto fColor = [&](CStr const &_Value, EColor _Color)
			{
				if (_AnsiFlags & NCommandLine::EAnsiEncodingFlag_Color)
					return fs_Color(_Value, _Color, _AnsiFlags);
				else
					return _Value;
			}
		;

		if (_Template.f_EType() == EEJsonType_UserType)
		{
			auto &UserType = _Template.f_UserType();
			if (UserType.m_Type == "$OneOf")
			{
				CStr Return;

				Return = fColor("one_of", EColor_Parameter);
				Return += " [\n";
				auto OneOfValue = CEJsonSorted::fs_FromJson(UserType.m_Value);
				for (auto &Entry : OneOfValue.f_Array())
					Return += "{}\n"_f << fp_FormatType(Entry, false, _AnsiFlags).f_Indent("    ");
				Return += "]";

				return Return;
			}
			else if (UserType.m_Type == "$OneOfType")
			{
				CStr Return;

				Return = fColor("one_of_type", EColor_Parameter);
				Return += " [\n";
				auto OneOfValue = CEJsonSorted::fs_FromJson(UserType.m_Value);
				for (auto &Entry : OneOfValue.f_Array())
					Return += "{}\n"_f << fp_FormatType(Entry, true, _AnsiFlags).f_Indent("    ");
				Return += "]";

				return Return;
			}
			else if (UserType.m_Type == "$AnyType")
				return fColor("any", EColor_Parameter);
		}

		if (_bType)
		{
			switch (_Template.f_EType())
			{
			case EEJsonType_String: return fColor("string", EColor_Parameter);
			case EEJsonType_Integer: return fColor("int64", EColor_BuiltInType);
			case EEJsonType_Float: return fColor("fp64", EColor_BuiltInType);
			case EEJsonType_Boolean: return fColor("bool", EColor_BuiltInType);
			case EEJsonType_Object:
				{
					CStr Return;

					Return = fColor("object", EColor_Parameter);
					Return += " {\n";
					CEJsonSorted const *pHasWildcard = nullptr;
					for (auto &Entry : _Template.f_Object())
					{
						if (Entry.f_Name() == "*")
						{
							pHasWildcard = &Entry.f_Value();
							continue;
						}

						CStr FormattedName;
						if (Entry.f_Name().f_EndsWith("?"))
							FormattedName = "{}?"_f << fColor(Entry.f_Name().f_RemoveSuffix("?"), EColor_ObjectName);
						else
							FormattedName = fColor(Entry.f_Name(), EColor_ObjectName);

						Return += "    {}: {}\n"_f << FormattedName << fp_FormatType(Entry.f_Value(), true, _AnsiFlags).f_Indent("    ", false);
					}
					if (pHasWildcard)
						Return += "    {}: {}\n"_f << "*" << fp_FormatType(*pHasWildcard, true, _AnsiFlags).f_Indent("    ", false);

					Return += "}";

					return Return;
				}
				break;
			case EEJsonType_Array:
				{
					CStr Return;

					Return = fColor("array", EColor_Parameter);
					Return += " [\n";
					for (auto &Entry : _Template.f_Array())
						Return += "    {}\n"_f << fp_FormatType(Entry, true, _AnsiFlags).f_Indent("    ", false);
					Return += "]";

					return Return;
				}
				break;
			case EEJsonType_Null: return fColor("null", EColor_BuiltInType);
			case EEJsonType_Binary: return fColor("binary", EColor_Parameter);
			case EEJsonType_Date: return fColor("date", EColor_Parameter);
			case EEJsonType_UserType:
				{
					CStr Return;

					auto &UserType = _Template.f_UserType();
					Return = fColor("user_type({}) "_f << UserType.m_Type, EColor_Parameter);
					Return += fp_FormatType(CEJsonSorted::fs_FromJson(UserType.m_Value), true, _AnsiFlags);

					return Return;
				}
				break;
			default: DMibError("Invalid template type"); break;
			}
			return {};
		}

		switch (_Template.f_EType())
		{
		case EEJsonType_String:
		case EEJsonType_Integer:
		case EEJsonType_Float:
		case EEJsonType_Boolean:
		case EEJsonType_Object:
		case EEJsonType_Array:
		case EEJsonType_Null:
			return fToString(_Template);
		case EEJsonType_Binary: return fColor(fg_Base64Encode(_Template.f_Binary()), EColor_Binary);
		case EEJsonType_Date: return fColor("{}"_f << _Template.f_Date(), EColor_Date);
		case EEJsonType_UserType: return fToString(_Template);
		default: DMibError("Invalid template type"); break;
		}

		return {};
	}

	template <typename t_CCustomization>
	auto TCCommandLineSpecification<t_CCustomization>::CInternal::CValue::fp_FormatValue
		(
			NEncoding::CEJsonSorted const &_Template
			, NEncoding::CEJsonSorted const &_Value
			, NCommandLine::EAnsiEncodingFlag _AnsiFlags
		)
		const
		-> NStr::CStr
	{
		using namespace NEncoding;
		using namespace NStr;

		auto fToString = [&](CEJsonSorted const &_Value)
			{
				return _Value.f_ToStringColored(_AnsiFlags, "    ", EJsonDialectFlag_AllowUndefined | EJsonDialectFlag_AllowInvalidFloat | EJsonDialectFlag_TrimWhitespace);
			}
		;
		auto fColor = [&](CStr const &_Value, EColor _Color)
			{
				if (_AnsiFlags & NCommandLine::EAnsiEncodingFlag_Color)
					return fs_Color(_Value, _Color, _AnsiFlags);
				else
					return _Value;
			}
		;

		switch (_Template.f_EType())
		{
		case EEJsonType_String:
		case EEJsonType_Integer:
		case EEJsonType_Float:
		case EEJsonType_Boolean:
		case EEJsonType_Object:
		case EEJsonType_Array:
		case EEJsonType_Null:
			return fToString(_Value);
		case EEJsonType_Binary:
			{
				if (!_Value.f_IsBinary())
					return fToString(_Value);
				else
					return fColor(fg_Base64Encode(_Value.f_Binary()), EColor_Binary);
			}
			break;
		case EEJsonType_Date:
			{
				if (!_Value.f_IsDate())
					return fToString(_Value);

				return fColor("{}"_f << _Value.f_Date(), EColor_Date);
			}
			break;
		case EEJsonType_UserType:
			{
				if (_Value.f_IsBinary())
					return fColor(fg_Base64Encode(_Value.f_Binary()), EColor_Binary);
				else if (_Value.f_IsDate())
					return fColor("{}"_f << _Value.f_Date(), EColor_Date);
				else
					return fToString(_Value);
			}
			break;
		default: DMibError("Invalid template type"); break;
		}

		return {};
	}

	template <typename t_CCustomization>
	TCCommandLineSpecification<t_CCustomization>::CInternal::COption::COption
		(
			NStr::CStr const &_Identifier
			, NContainer::TCVector<NStr::CStr> const &_Names
			, CCommandCommon *_pCommand
			, bool _bOptional
		)
		: CValue(_Identifier, _bOptional)
		, m_pCommand(_pCommand)
		, m_Names(_Names)
	{
	}

	template <typename t_CCustomization>
	bool TCCommandLineSpecification<t_CCustomization>::CInternal::COption::f_IsEnabled(COptionSet const &_OptionSet, bool _bIsDirect) const
	{
		if (_OptionSet.m_Disallowed.f_FindEqual(this->m_Identifier))
			return false;
		if (m_bDefaultEnabled)
		{
			if (_OptionSet.m_bAllowedSpecified && !_OptionSet.m_Allowed.f_FindEqual(this->m_Identifier))
				return false;
		}
		else
		{
			if (!_OptionSet.m_Allowed.f_FindEqual(this->m_Identifier))
				return false;
		}

		if (!m_bValidForDirectCommand && _bIsDirect)
			return false;

		return true;
	}

	template <typename t_CCustomization>
	void TCCommandLineSpecification<t_CCustomization>::CInternal::COption::f_ParseOption(NEncoding::CEJsonOrdered &&_Option)
	{
		fs_CheckValidObject(_Option, {"Type", "Default", "Names", "Description", "DefaultEnabled", "Hidden", "CanNegate", "DisablesAllErrors", "ValidForDirectCommand"});

		if (auto *pValue = _Option.f_GetMember("DefaultEnabled"))
			m_bDefaultEnabled = pValue->f_Boolean();
		if (auto *pValue = _Option.f_GetMember("Hidden"))
			m_bHidden = pValue->f_Boolean();
		if (auto *pValue = _Option.f_GetMember("CanNegate"))
			m_bCanNegate = pValue->f_Boolean();
		if (auto *pValue = _Option.f_GetMember("DisablesAllErrors"))
			m_bDisablesAllErrors = pValue->f_Boolean();
		if (auto *pValue = _Option.f_GetMember("ValidForDirectCommand"))
			m_bValidForDirectCommand = pValue->f_Boolean();

		CValue::f_Parse(fg_Move(_Option));
	}

	template <typename t_CCustomization>
	TCCommandLineSpecification<t_CCustomization>::CInternal::CParameter::CParameter(NStr::CStr const &_Identifier, bool _bOptional, bool _bVector)
		: CValue(_Identifier, _bOptional)
		, m_bVector(_bVector)
	{
	}

	template <typename t_CCustomization>
	void TCCommandLineSpecification<t_CCustomization>::CInternal::CParameter::f_ParseParameter(NEncoding::CEJsonOrdered &&_Parameter)
	{
		fs_CheckValidObject(_Parameter, {"Type", "Default", "Description"});
		CValue::f_Parse(fg_Move(_Parameter));

		if (m_bVector)
		{
			if (!this->m_TypeTemplate.f_IsArray())
				DMibError("A ... parameter needs to have an array type");

			if (this->m_TypeTemplate.f_Array().f_GetLen() != 1)
				DMibError("A ... parameter needs to have a specified type in the array");
		}
	}

	template <typename t_CCustomization>
	void TCCommandLineSpecification<t_CCustomization>::CInternal::fs_CheckValidObject(NEncoding::CEJsonOrdered const &_ToCheck, NContainer::TCSet<NStr::CStr> const &_AllowedKeys)
	{
		if (!_ToCheck.f_IsObject())
			DMibError("Command line description is not an object");

		for (auto &Member : _ToCheck.f_Object())
		{
			if (!_AllowedKeys.f_FindEqual(Member.f_Name()))
				DMibError(fg_Format("Unexpected member '{}'", Member.f_Name()));
		}
	}

	template <typename t_CCustomization>
	void TCCommandLineSpecification<t_CCustomization>::CInternal::f_CheckName(NStr::CStr const &_Name)
	{
		if (_Name.f_StartsWith("--no-"))
		{
			DMibError
				(
					"An option or command name cannot start with --no- as this is reserved for negating a boolean option."
					" If this is what you are trying to achieve, rather use then non-negative form and set the default to true."
				)
			;
		}

		if (_Name.f_StartsWith("+"))
			DMibError("An option or command name cannot start with + as this is reserved for negating a short boolean option.");

		if (_Name.f_FindChar('=') > 0)
			DMibError("An option or command name cannot contain '=' as this can be used to specify the value for an option.");
	}

	template <typename t_CCustomization>
	TCCommandLineSpecification<t_CCustomization>::CInternal::CCommandCommon::CCommandCommon(CSection *_pSection, NContainer::TCVector<NStr::CStr> const &_Names)
		: m_pSection(_pSection)
		, m_Names(_Names)
	{
	}

	template <typename t_CCustomization>
	void TCCommandLineSpecification<t_CCustomization>::CInternal::CCommandCommon::f_RegisterOptions(CInternal &_Internal, NEncoding::CEJsonOrdered &&_Options)
	{
		auto &Internal = _Internal;

		for (auto &OptionMutable : _Options.f_Object())
		{
			auto &Option = fg_Const(OptionMutable);

			bool bOptional = false;
			bool bVector = false;
			NStr::CStr Identifier = NPrivate::fg_ParseIdentifier(Option.f_Name(), bOptional, bVector);

			if (bVector)
				DMibError("... vector form is not supported for options");
			if (Identifier == "Command")
				DMibError("Option cannot by identified as 'Command'. This is reserved for name of command in params");
			if (Internal.m_GlobalOptionsByIdentifier.f_FindEqual(Identifier))
				DMibError(fg_Format("Option with same identifier '{}' already exists in global options", Identifier));
			if (m_pSection->m_SectionOptionsByIdentifier.f_FindEqual(Identifier))
				DMibError(fg_Format("Option with same identifier '{}' already exists in section options", Identifier));
			if (m_OptionsByIdentifier.f_FindEqual(Identifier))
				DMibError(fg_Format("Option with identifier '{}' already exists on command", Identifier));
			if (m_ParametersByIdentifier.f_FindEqual(Identifier))
				DMibError(fg_Format("Parameter with identifier '{}' already exists on command", Identifier));

			auto &NameArray = Option.f_Value()["Names"].f_Array();

			NContainer::TCVector<NStr::CStr> Names;
			for (auto &NameJson : NameArray)
			{
				auto &Name = NameJson.f_String();
				Internal.f_CheckName(Name);
				if (Internal.m_CommandByName.f_FindEqual(Name))
					DMibError(fg_Format("Name is already used as a command '{}'", Name));
				if (m_pSection->m_SectionOptionsByName.f_FindEqual(Name))
					DMibError(fg_Format("Option with same name '{}' already exists in section options", Name));
				if (Internal.m_GlobalOptionsByName.f_FindEqual(Name))
					DMibError(fg_Format("Option with same name '{}' already exists in global options", Name));
				if (m_OptionsByName.f_FindEqual(Name))
					DMibError(fg_Format("Option with name '{}' already exists on command", Name));
				Names.f_Insert(Name);
			}

			auto &NewOption = m_Options.f_Insert(fg_Construct(Identifier, Names, this, bOptional));
			m_OptionsByIdentifier[Identifier] = &NewOption;
			Internal.m_CommandOptionsIdentifiers[Identifier].f_Insert(m_Names.f_GetFirst());
			m_pSection->m_CommandOptionsIdentifiers[Identifier].f_Insert(m_Names.f_GetFirst());

			for (auto &NameJson : NameArray)
			{
				auto &Name = NameJson.f_String();
				Internal.m_CommandOptionsNames[Name].f_Insert(m_Names.f_GetFirst());
				m_OptionsByName[Name] = &NewOption;
			}

			NewOption.f_ParseOption(fg_Move(OptionMutable.f_Value()));

			if (NameArray.f_IsEmpty() && !NewOption.m_bHidden)
				DMibError("You need to specify at least one name for option");

			if (!NameArray.f_IsEmpty() && NewOption.m_bHidden)
				DMibError("Hidden options cannot specify names");

			if (!NewOption.m_bDefaultEnabled)
				DMibError("Default enabled can only be disabled on section options");
		}
	}
}
