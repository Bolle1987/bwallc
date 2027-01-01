// Copyright (c) 2027 Bolle - https://github.com/Bolle1987
// simplewall: Copyright (c) 2016-2026 Henry++

#pragma once

#include "lib/routine.h"

VOID config_set (
	_In_ HWND hwnd,
	_In_opt_ HWND hoptions,
	_In_ INT ctrl_id,
	_In_ BOOLEAN new_val
);

VOID config_apply (
	_In_ HWND hwnd,
	_In_opt_ HWND hoptions,
	_In_ INT ctrl_id
);

// ui thread, whenever the filter state is shown (toolbar_setinterfacestate)
VOID config_onfiltersstate (
	_In_ BOOLEAN is_installed
);
