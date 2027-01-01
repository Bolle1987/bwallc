// messagebox.h
// the message boxes of the program: questions, information, errors (from routine's rapp.h)
//
// Copyright (c) 2012-2025 Henry++

#pragma once

#include "lib/routine.h"

EXTERN_C_START

VOID messagebox_reporterror (
	_In_opt_ LPCWSTR title,
	_In_opt_ LPCWSTR description,
	_In_ LONG status,
	_In_ R_ERROR_TYPE type
);

BOOLEAN messagebox_confirm (
	_In_opt_ HWND hwnd,
	_In_opt_ LPCWSTR title,
	_In_opt_ LPCWSTR content,
	_In_opt_ LPCWSTR config_key,
	_In_ BOOLEAN is_defaultno
);

VOID messagebox_info (
	_In_opt_ HWND hwnd,
	_In_opt_ LPCWSTR title,
	_In_ LPCWSTR content,
	_In_ LPCWSTR config_key
);

BOOLEAN messagebox_retryerror (
	_In_ HWND hwnd,
	_In_ LPCWSTR title,
	_In_ NTSTATUS status,
	_In_ LPCWSTR description
);

NTSTATUS messagebox_error (
	_In_opt_ HWND hwnd,
	_In_opt_ LPCWSTR title,
	_In_ LONG error_code,
	_In_opt_ LPCWSTR description,
	_In_ R_ERROR_TYPE type
);

NTSTATUS messagebox_errortext (
	_In_opt_ HWND hwnd,
	_In_opt_ LPCWSTR title,
	_In_ LONG error_code,
	_In_opt_ LPCWSTR note,
	_In_opt_ LPCWSTR description,
	_In_ R_ERROR_TYPE type
);

INT messagebox_show (
	_In_opt_ HWND hwnd,
	_In_ ULONG flags,
	_In_opt_ LPCWSTR title,
	_In_ LPCWSTR content
);

INT messagebox_askverbs (
	_In_ LPCWSTR title,
	_In_ LPCWSTR content,
	_In_ LPCWSTR yes_text,
	_In_ LPCWSTR no_text
);

// only its two buttons end it: IDYES for the first and default one, IDNO, or 0 when it could not be shown
INT messagebox_askdecision (
	_In_ LPCWSTR title,
	_In_ LPCWSTR content,
	_In_ LPCWSTR first_text,
	_In_ LPCWSTR second_text
);

PR_STRING messagebox_getdeletequestion (
	_In_ ULONG_PTR count
);

EXTERN_C_END
