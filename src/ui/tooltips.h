// Copyright (c) 2027 Bolle - https://github.com/Bolle1987
// simplewall: Copyright (c) 2016-2026 Henry++

#pragma once

#include "lib/routine.h"

_Ret_maybenull_
PR_STRING tooltips_getbylparam (
	_In_ HWND hwnd,
	_In_ INT listview_id,
	_In_ LONG_PTR lparam,
	_In_ ULONG_PTR max_length // Target length in characters including the terminator. Limits the app list only. 0 disables the limit.
);
