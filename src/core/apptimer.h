// Copyright (c) 2027 Bolle - https://github.com/Bolle1987
// simplewall: Copyright (c) 2016-2026 Henry++

#pragma once

#include "lib/routine.h"
#include "core/model.h"

BOOLEAN apptimer_isanyactive ();

_Ret_maybenull_
PR_STRING apptimer_formatinterval (
	_In_ LONG64 seconds
);

BOOLEAN apptimer_isset (
	_In_ PITEM_APP ptr_app
);

// both change is_enabled of the entry; a caller on the ui thread refreshes its row afterwards
// (listview_updateitemby_param), the timer callback posts WM_MODEL_APPS for it
VOID apptimer_set (
	_Inout_ PITEM_APP ptr_app,
	_In_ LONG64 seconds
);

VOID apptimer_snapshot (
	_In_ PITEM_APP ptr_app,
	_Out_ PBOOLEAN enabled,
	_Out_ PLONG64 deadline,
	_Out_opt_ PLONG changed
);

VOID apptimer_edit (
	_Inout_ PITEM_APP ptr_app,
	_In_ BOOLEAN enabled,
	_In_ LONG64 deadline,
	_In_ LONG changed,
	_In_opt_ PR_STRING original_hash,
	_In_ BOOLEAN requested
);

VOID apptimer_restore (
	_Inout_ PITEM_APP ptr_app
);

VOID apptimer_reset (
	_Inout_ PITEM_APP ptr_app
);

// does not wait for a running callback
VOID apptimer_release (
	_Inout_ PITEM_APP ptr_app
);

VOID NTAPI apptimer_callback (
	_Inout_ PTP_CALLBACK_INSTANCE instance,
	_Inout_opt_ PVOID context,
	_Inout_ PTP_TIMER timer
);
