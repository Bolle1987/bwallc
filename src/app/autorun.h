// autorun.h
// autostart with the user's sign-in (from routine's rapp.h)
//
// Copyright (c) 2012-2025 Henry++

#pragma once

#include "lib/routine.h"

EXTERN_C_START

_Success_ (NT_SUCCESS (return))
NTSTATUS autorun_enable (
	_In_opt_ HWND hwnd,
	_In_ BOOLEAN is_enable
);

BOOLEAN autorun_isenabled ();

EXTERN_C_END
