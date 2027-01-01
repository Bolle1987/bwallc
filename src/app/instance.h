// instance.h
// the single instance: the mutant, an instance in another session, a running instance asked to
// show its window (from routine's rapp.c)
//
// Copyright (c) 2012-2025 Henry++

#pragma once

#include "lib/routine.h"

#define APP_COPYDATA_ACTIVATE 0x62774131 // 'bwA1'

EXTERN_C_START

LPWSTR instance_getmutexname ();

BOOLEAN instance_isownedbyadmins (
	_In_opt_ HANDLE hobject
);

BOOLEAN instance_isrunningwindow ();

// the handle needs SYNCHRONIZE
BOOLEAN instance_acquireorphaned (
	_In_ HANDLE hmutex
);

// held until instance_releaseadminmutex or the end of the process
NTSTATUS instance_acquireadminmutex (
	_Out_ PBOOLEAN is_running_ptr
);

VOID instance_releaseadminmutex ();

BOOLEAN instance_reportothersession (
	_In_ BOOLEAN is_verify
);

BOOLEAN instance_activaterunning ();

VOID instance_bringtofront ();

VOID instance_createfiltersevent ();

BOOLEAN instance_isfilterschanged ();

VOID instance_signalfilterschanged ();

BOOLEAN instance_isbackgroundstart ();

BOOLEAN instance_isrunningbeforeelevation ();

EXTERN_C_END
