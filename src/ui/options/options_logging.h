// Copyright (c) 2027 Bolle - https://github.com/Bolle1987
// simplewall: Copyright (c) 2016-2026 Henry++

#pragma once

#include "lib/routine.h"

VOID options_logging_updatecrashdumpsbuttons (
	_In_ HWND hwnd
);

VOID options_logging_init (
	_In_ HWND hwnd
);

VOID options_logging_placechoices (
	_In_ HWND hwnd
);

VOID options_logging_browselogpath (
	_In_ HWND hwnd,
	_In_ INT ctrl_id
);

VOID options_logging_savepath (
	_In_ HWND hwnd,
	_In_ INT ctrl_id
);

VOID options_logging_onenablelog (
	_In_ HWND hwnd,
	_In_ INT ctrl_id,
	_In_ BOOLEAN is_postmessage
);

VOID options_logging_onloglevel (
	_In_ HWND hwnd,
	_In_ INT ctrl_id,
	_In_ BOOLEAN is_postmessage
);
