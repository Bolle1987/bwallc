// Copyright (c) 2027 Bolle - https://github.com/Bolle1987
// simplewall: Copyright (c) 2016-2026 Henry++

#pragma once

#include "lib/routine.h"
#include "core/blocklist.h"

VOID options_blocklist_refresh (
	VOID
);

extern HWND hwnd_blocklist_page;

VOID options_blocklist_copyselected (
	_In_ HWND hwnd
);

BOOLEAN options_blocklist_switchsource (
	_In_ PBLOCKLIST_SOURCE source,
	_In_ BOOLEAN is_enabled
);

VOID options_blocklist_fetch (
	_In_ HWND hwnd
);

_Ret_maybenull_
PBLOCKLIST_SOURCE options_blocklist_getsource (
	_In_ LPARAM index
);

VOID options_blocklist_init (
	_In_ HWND hwnd
);

// point: the screen point of the menu, NULL for the cursor
VOID options_blocklist_showmenu (
	_In_ HWND hwnd,
	_In_ LPNMITEMACTIVATE lpnmia,
	_In_opt_ LPPOINT point
);

VOID options_blocklist_addsource (
	_In_ HWND hwnd
);

VOID options_blocklist_removesource (
	_In_ HWND hwnd
);

VOID options_blocklist_openfolder (
	VOID
);

BOOLEAN options_blocklist_reset (
	_In_ HWND hwnd,
	_In_ BOOLEAN is_resetall
);
