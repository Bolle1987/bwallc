// Copyright (c) 2027 Bolle - https://github.com/Bolle1987
// simplewall: Copyright (c) 2016-2026 Henry++

#pragma once

#include "lib/routine.h"

VOID imagelists_init (
	_In_opt_ HWND hwnd,
	_In_ LONG dpi_value
);

VOID imagelists_syncmedium (
	_In_ LONG icon_id
);

LONG imagelists_geticonsize ();

VOID imagelists_checksizemenu (
	_In_ HMENU hmenu,
	_In_ LONG icon_size
);

_Ret_maybenull_
HIMAGELIST imagelists_getuserrules (
	_In_ LONG icon_size
);

VOID imagelists_destroyuserrules ();

_Ret_maybenull_
HBITMAP imagelists_getshieldlight (
	_In_ BOOLEAN is_enabled
);
