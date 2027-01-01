// skipuac.h
// the Task Scheduler task "start without the UAC prompt" (from routine's rapp.h)
//
// Copyright (c) 2012-2025 Henry++

#pragma once

#include "lib/routine.h"

EXTERN_C_START

HRESULT skipuac_checkmodulepath (
	_In_ IRegisteredTaskPtr registered_task
);

BOOLEAN skipuac_isenabled ();

HRESULT skipuac_enable (
	_In_opt_ HWND hwnd,
	_In_ BOOLEAN is_enable
);

BOOLEAN skipuac_run ();

BOOLEAN skipuac_isstartedbytask ();

EXTERN_C_END
