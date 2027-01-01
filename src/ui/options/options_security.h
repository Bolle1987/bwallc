// Copyright (c) 2027 Bolle - https://github.com/Bolle1987

#pragma once

#include "lib/routine.h"

VOID options_security_refreshpage (
	_In_ HWND hwnd
);

VOID options_security_refreshall ();

VOID options_security_set (
	_In_ HWND hwnd,
	_In_ INT ctrl_id,
	_In_ BOOLEAN new_val
);

VOID options_security_placewarnings (
	_In_ HWND hwnd
);

VOID options_security_placeintro (
	_In_ HWND hwnd
);

VOID options_security_placerestarthint (
	_In_ HWND hwnd
);

VOID options_security_destroywarnings (
	_In_ HWND hwnd
);

VOID options_security_init (
	_In_ HWND hwnd
);
