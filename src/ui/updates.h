// Copyright (c) 2027 Bolle - https://github.com/Bolle1987

#pragma once

#include "lib/routine.h"

EXTERN_C_START

VOID updates_check (
	_In_ HWND hwnd
);

VOID updates_startschedule (
	_In_ HWND hwnd
);

VOID updates_setautomatic (
	_In_ HWND hwnd,
	_In_ BOOLEAN is_enabled
);

BOOLEAN updates_ontimer (
	_In_ HWND hwnd,
	_In_ ULONG_PTR timer_id
);

VOID updates_queuequestion (
	_In_ HWND hwnd
);

VOID updates_ask (
	_In_ HWND hwnd
);

// WM_UPDATECHECK_DONE, frees the context in lparam
VOID updates_onfinished (
	_In_ HWND hwnd,
	_In_ LPARAM lparam
);

VOID updates_showpending (
	_In_ HWND hwnd
);

VOID updates_closepopup (
	_In_ HWND hwnd
);

VOID updates_restorepopup (
	_In_ HWND hwnd
);

VOID updates_onpopupclick (
	_In_ HWND hwnd
);

EXTERN_C_END
