// Copyright (c) 2027 Bolle - https://github.com/Bolle1987

#pragma once

#include "lib/routine.h"
#include "ui/editor/editor.h"

extern BOOLEAN protocols_offered[PROTOCOLS_COUNT];

extern INT protocols_sort_column;

extern BOOLEAN protocols_sort_descend;

VOID options_protocols_sort (
	_In_ HWND hwnd
);

VOID options_protocols_fill (
	_In_ HWND hwnd
);

VOID options_protocols_ontoggle (
	_In_ HWND hwnd,
	_In_ INT item_id,
	_In_ LPARAM proto,
	_In_ BOOLEAN is_enabled
);

VOID options_protocols_init (
	_In_ HWND hwnd
);
