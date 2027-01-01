// Copyright (c) 2027 Bolle - https://github.com/Bolle1987

#pragma once

#include "lib/routine.h"

VOID options_general_updatebackupbuttons (
	_In_ HWND hwnd
);

VOID options_general_init (
	_In_ HWND hwnd
);

VOID options_general_fitdatalocation (
	_In_ HWND hwnd
);

VOID options_general_onbackup (
	_In_ HWND hwnd,
	_In_ INT ctrl_id,
	_In_ BOOLEAN is_postmessage
);

VOID options_general_openbackupfolder ();
