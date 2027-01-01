// Copyright (c) 2027 Bolle - https://github.com/Bolle1987

#pragma once

#include "lib/routine.h"

VOID options_search_searchservices_fill (
	_In_ HWND hwnd
);

VOID options_search_searchservices_ontoggle (
	_In_ HWND hwnd,
	_In_ LPARAM index,
	_In_ BOOLEAN is_enabled
);

VOID options_search_searchservices_updatebuttons (
	_In_ HWND hwnd
);

VOID options_search_init (
	_In_ HWND hwnd
);

VOID options_search_searchservices_change (
	_In_ HWND hwnd,
	_In_ BOOLEAN is_edit,
	_In_ BOOLEAN is_remove
);

VOID options_search_searchservices_move (
	_In_ HWND hwnd,
	_In_ BOOLEAN is_down
);
