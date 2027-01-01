// Copyright (c) 2027 Bolle - https://github.com/Bolle1987
// simplewall: Copyright (c) 2016-2026 Henry++

#pragma once

#include "lib/routine.h"
#include "core/model.h"

VOID logview_clear (
	_In_ HWND hwnd
);

VOID logview_resetemptytext (
	_In_ HWND hwnd
);

// log workers
VOID logview_write (
	_In_ PITEM_LOG ptr_log
);

VOID logview_onmodelevent (
	_In_ HWND hwnd,
	_In_ ULONG_PTR change
);

BOOLEAN logview_ontimer (
	_In_ HWND hwnd,
	_In_ ULONG_PTR timer_id
);

VOID logview_notifyconnect (
	_In_opt_ HWND hwnd,
	_In_ PITEM_APP ptr_app,
	_In_ PITEM_LOG ptr_log
);
