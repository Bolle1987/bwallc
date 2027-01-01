// Copyright (c) 2027 Bolle - https://github.com/Bolle1987
// simplewall: Copyright (c) 2016-2026 Henry++

#pragma once

#include "lib/routine.h"
#include "core/model.h"

// INI key IsDarkThemeEnabled: unset follows Windows ("System"), true/false fix it; the modes match
// IDM_THEME_SYSTEM/LIGHT/DARK
#define THEME_MODE_SYSTEM 0
#define THEME_MODE_LIGHT 1
#define THEME_MODE_DARK 2

INT mainwnd_theme_getmode ();

VOID mainwnd_theme_checkmenu (
	_In_opt_ HMENU hmenu
);

VOID mainwnd_theme_apply (
	_In_ HWND hwnd
);

VOID mainwnd_theme_setmode (
	_In_ HWND hwnd,
	_In_ INT mode
);

VOID mainwnd_theme_onsettingchange (
	_In_ HWND hwnd,
	_In_ WPARAM wparam,
	_In_ LPARAM lparam
);

VOID mainwnd_refreshrules (
	_In_ HWND hwnd
);

NTSTATUS mainwnd_loadrulesfile (
	_In_ HWND hwnd,
	_In_opt_ PR_STRING path_custom
);

VOID mainwnd_setruleenabled (
	_In_ HWND hwnd,
	_In_ INT listview_id,
	_In_ INT item_id,
	_In_ PITEM_RULE ptr_rule,
	_In_ BOOLEAN is_enabled
);

INT_PTR CALLBACK mainwnd_dlgproc (
	_In_ HWND hwnd,
	_In_ UINT msg,
	_In_ WPARAM wparam,
	_In_ LPARAM lparam
);

VOID mainwnd_ondpichanged (
	_In_ HWND hwnd,
	_In_ LONG dpi_value
);

VOID mainwnd_resize (
	_In_ HWND hwnd,
	_In_ LPCRECT rect,
	_In_ LONG dpi_value
);
