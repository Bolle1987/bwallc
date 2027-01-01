// Copyright (c) 2027 Bolle - https://github.com/Bolle1987

#pragma once

#include "lib/routine.h"

#define HELP_CONTEXT_TAB 1
#define HELP_CONTEXT_DIALOG 2
#define HELP_CONTEXT_MENU 3

_Ret_maybenull_
LPCWSTR help_getanchor (
	_In_ ULONG kind,
	_In_ INT id
);

PR_STRING help_geturl (
	_In_ PR_STRING path,
	_In_opt_ LPCWSTR anchor
);

VOID help_openmanual (
	_In_opt_ LPCWSTR anchor
);

VOID help_opencontext (
	_In_ ULONG kind,
	_In_ INT id
);

VOID help_openactivetab (
	_In_ HWND hwnd
);
