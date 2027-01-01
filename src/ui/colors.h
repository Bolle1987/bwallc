// Copyright (c) 2027 Bolle - https://github.com/Bolle1987
// simplewall: Copyright (c) 2016-2026 Henry++

#pragma once

#include "lib/routine.h"

ULONG colors_add (
	_In_ LPWSTR locale_id,
	_In_ LPCWSTR config_name,
	_In_ LPCWSTR config_value,
	_In_ COLORREF default_clr
);

VOID colors_setdefault (
	_In_ ULONG color_hash,
	_In_ COLORREF default_clr
);

BOOLEAN colors_isstripe (
	_In_ ULONG color_hash
);

COLORREF colors_getstripe (
	_In_ ULONG color_hash
);

COLORREF colors_getvalue (
	_In_ ULONG color_hash
);
