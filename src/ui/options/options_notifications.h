// Copyright (c) 2027 Bolle - https://github.com/Bolle1987
// simplewall: Copyright (c) 2016-2026 Henry++

#pragma once

#include "lib/routine.h"

VOID options_notifications_fillposition (
	_In_ HWND hwnd
);

VOID options_notifications_init (
	_In_ HWND hwnd
);

VOID options_notifications_onenablenotifications (
	_In_ HWND hwnd,
	_In_ INT ctrl_id,
	_In_ BOOLEAN is_postmessage
);

VOID options_notifications_onnotificationsound (
	_In_ HWND hwnd,
	_In_ INT ctrl_id,
	_In_ BOOLEAN is_postmessage
);

VOID options_notifications_onnotificationposition (
	_In_ HWND hwnd
);

VOID options_notifications_onnotificationview (
	_In_ HWND hwnd
);

VOID options_notifications_syncview (
	VOID
);
