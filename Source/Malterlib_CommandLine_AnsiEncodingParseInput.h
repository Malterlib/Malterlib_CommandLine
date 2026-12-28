// Copyright © Unbroken AB
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception

#pragma once

#include <Mib/Function/Function>

#include "Malterlib_CommandLine_Input.h"

namespace NMib::NCommandLine
{
	struct CAnsiEncodingParseInputOptions
	{
		NFunction::TCFunctionMovable<void (CKeyEvent &&_KeyEvent)> m_fOnKeyEvent;
		NFunction::TCFunctionMovable<void (CTerminalMouseEvent &&_MouseEvent)> m_fOnMouseEvent;

		NFunction::TCFunctionMovable<void (uint8 _Flags)> m_fOnComprehensiveKeySupport; // Active keyboard protocol flags from CSI ? flags u; unsupported terminals never reply.
		NFunction::TCFunctionMovable<void (NStr::CStr &&_Text)> m_fOnPaste;             // Receives the collected text once per paste. If unset, the parser ignores the markers.
	};

	// Decodes terminal input across reads. The caller supplies the timer for ambiguous escape sequences and unterminated pastes.
	struct CAnsiEncodingParseInput
	{
		CAnsiEncodingParseInput(CAnsiEncodingParseInputOptions &&_Options);

		void f_AddInput(NStr::CStr const &_Input);

		bool f_HasPendingInput() const;
		bool f_Flush();

		static constexpr umint mc_nPasteQuietFlushes = 200; // Consecutive quiet intervals before an unterminated paste is delivered.

	private:
		enum class ESequenceParse
		{
			mc_Complete
			, mc_Incomplete
			, mc_Interrupted // The next byte cannot continue this sequence and may start another.
		};

		void fp_Parse(NStr::CStr const &_Input);
		void fp_EmitKey(CKeyEvent &&_KeyEvent);
		void fp_EmitControl(ch8 _Char, EKeyModifier _Modifiers);
		void fp_EmitLegacyAlt(ch32 _Character);
		ESequenceParse fp_ParseCsi(ch8 const * &o_pParse, ch8 const *_pEnd);
		bool fp_ParsePaste(ch8 const * &o_pParse, ch8 const *_pEnd);
		void fp_EndPaste();
		void fp_DispatchCsi(NStr::CStrPtr const &_Params, char _Final);
		void fp_DispatchCsiMouse(NStr::CStrPtr const &_Params, char _Final);

		CAnsiEncodingParseInputOptions mp_Options;
		NStr::CStr mp_InputBuffer;
		NStr::CStr mp_PasteText;
		umint mp_nQuietFlushes = 0; // Calls to f_Flush with input pending since the last nonempty read.
		bool mp_bInPaste = false;
	};
}

#ifndef DMibPNoShortCuts
using namespace NMib::NCommandLine;
#endif
