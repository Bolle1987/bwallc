// Copyright (c) 2027 Bolle - https://github.com/Bolle1987
// simplewall: Copyright (c) 2016-2026 Henry++

#pragma once

#include "lib/routine.h"

VOID options_interface_colorstyle_checkmenu (
	_In_opt_ HMENU hmenu
);

VOID options_interface_colorstyle_set (
	_In_ BOOLEAN is_stripes
);

VOID options_interface_filltheme (
	_In_ HWND hwnd
);

VOID options_interface_filluserrulesview (
	_In_ HWND hwnd
);

VOID options_interface_refreshuserrulesview ();

VOID options_interface_init (
	_In_ HWND hwnd
);

VOID options_interface_fithighlighting (
	_In_ HWND hwnd
);

VOID options_interface_showhighcontrasthint (
	_In_ HWND hwnd
);

VOID options_interface_fillcolorstyle (
	_In_ HWND hwnd
);

VOID options_interface_placecolorstyle (
	_In_ HWND hwnd
);

VOID options_interface_inithighlighting (
	_In_ HWND hwnd
);

VOID options_interface_redrawmainlist ();

VOID options_interface_choosecolor (
	_In_ HWND hwnd,
	_In_ LPNMITEMACTIVATE lpnmlv
);

BOOLEAN options_interface_showcolorsmenu (
	_In_ HWND hwnd,
	_In_ HWND hlist,
	_In_ LPARAM lparam
);

VOID options_interface_ontrayicon (
	_In_ HWND hwnd,
	_In_ INT ctrl_id
);
