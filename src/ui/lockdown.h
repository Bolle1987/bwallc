// Copyright (c) 2027 Bolle - https://github.com/Bolle1987

#pragma once

#include "lib/routine.h"
#include "core/model.h"

#define LOCKDOWN_TRIAL_TIMEOUT_MS (10 * 1000)

#define LOCKDOWN_AUTOREVERT_MAX_MINUTES (24 * 60)

ENUM_LOCKDOWN_MODE lockdown_getmode ();

// LOCKDOWN_SCOPE_ALL in Normal
ENUM_LOCKDOWN_SCOPE lockdown_getscope ();

// IDM_LOCKDOWN_WAN..IDM_LOCKDOWN_WANLAN
ENUM_LOCKDOWN_SCOPE lockdown_getscopebyid (
	_In_ UINT item_id
);

LPWSTR lockdown_getmodename (
	_In_ ENUM_LOCKDOWN_MODE mode
);

// dereference required
PR_STRING lockdown_getfullname (
	_In_ ENUM_LOCKDOWN_MODE mode,
	_In_ ENUM_LOCKDOWN_SCOPE scope
);

// dereference required
PR_STRING lockdown_getstatetext (
	_In_ ENUM_LOCKDOWN_MODE mode
);

LONG lockdown_getimageid (
	_In_ ENUM_LOCKDOWN_MODE mode
);

VOID lockdown_loadimages (
	_In_ LONG dpi_value
);

HBITMAP lockdown_getbitmap (
	_In_ ENUM_LOCKDOWN_MODE mode
);

VOID lockdown_destroyimages ();

VOID lockdown_preparemenu (
	_In_ HMENU hsubmenu
);

VOID lockdown_showmenu (
	_In_ HWND hwnd
);

VOID lockdown_setmode (
	_In_ HWND hwnd,
	_In_ ENUM_LOCKDOWN_MODE mode
);

VOID lockdown_setscope (
	_In_ HWND hwnd,
	_In_ ENUM_LOCKDOWN_SCOPE scope
);

VOID lockdown_showconfirm (
	_In_ HWND hwnd
);

VOID lockdown_ontrialdone (
	_In_ HWND hwnd,
	_In_ BOOLEAN is_reverted
);

// WM_WTSSESSION_CHANGE with WTS_REMOTE_DISCONNECT
VOID lockdown_ondisconnect (
	_In_ HWND hwnd
);

// on exit, before the lockdown session closes: the safety net must not fire afterwards
VOID lockdown_canceltrial ();

// the time limit of the emergency modes in minutes, 0 = never
LONG lockdown_getautorevert ();

VOID lockdown_restartautorevert (
	_In_ HWND hwnd
);

// IDM_LOCKDOWN_AUTOREVERT_NEVER..IDM_LOCKDOWN_AUTOREVERT_1HOUR
VOID lockdown_setautorevert (
	_In_ HWND hwnd,
	_In_ UINT item_id
);

// WM_TIMER: TRUE when it was TIMERID_LOCKDOWN_AUTOREVERT
BOOLEAN lockdown_ontimer (
	_In_ HWND hwnd,
	_In_ WPARAM timer_id
);

VOID lockdown_updateinterface (
	_In_ HWND hwnd
);

_Ret_maybenull_
HICON lockdown_createicon (
	_In_ HICON hbase,
	_In_ LONG icon_size,
	_In_ ENUM_LOCKDOWN_MODE mode
);
