// crashdump.h
// the unhandled exception filter: the minidump and the crash report (from routine's rapp.c)
//
// Copyright (c) 2012-2025 Henry++

#pragma once

#include "lib/routine.h"

EXTERN_C_START

ULONG NTAPI crashdump_exceptionfilter_callback (
	_In_ PEXCEPTION_POINTERS exception_ptr
);

VOID crashdump_initialize ();

EXTERN_C_END
