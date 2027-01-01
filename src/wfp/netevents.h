// Copyright (c) 2027 Bolle - https://github.com/Bolle1987
// simplewall: Copyright (c) 2016-2026 Henry++

#pragma once

#include "lib/routine.h"
#include "core/model.h"

// netevents_callback2..4 and netevents_callback run on WFP callback threads, any number in parallel,
// and only queue the event to g_log_queue. netevents_logthread, logfile_write and logview_write run on
// the 6 workers of g_log_queue, in parallel with themselves; logview_write only collects the events and
// posts WM_MODEL_LOG. logfile_init, logview_clear, logview_ontimer, netevents_subscribe and
// netevents_unsubscribe run on the ui thread or on g_wfp_queue; logfile_clear also on the workers.
// config.hlogfile is guarded by lock_logfile, g_log_table and the pending buffer of the filter log list
// by lock_loglist. logfile_postfilestate may be called from any thread, logfile_updatefilestate only on
// the ui thread.

// FwpmNetEventSubscribe4 (win10rs5+)
typedef ULONG (WINAPI *FWPMNES4)(
	_In_ HANDLE engine_handle,
	_In_ const FWPM_NET_EVENT_SUBSCRIPTION0 *subscription,
	_In_ FWPM_NET_EVENT_CALLBACK4 callback,
	_In_opt_ PVOID context,
	_Out_ PHANDLE events_handle
	);

// FwpmNetEventSubscribe3 (win10rs4+)
typedef ULONG (WINAPI *FWPMNES3)(
	_In_ HANDLE engine_handle,
	_In_ const FWPM_NET_EVENT_SUBSCRIPTION0 *subscription,
	_In_ FWPM_NET_EVENT_CALLBACK3 callback,
	_In_opt_ PVOID context,
	_Out_ PHANDLE events_handle
	);

// FwpmNetEventSubscribe2 (win10th1+)
typedef ULONG (WINAPI *FWPMNES2)(
	_In_ HANDLE engine_handle,
	_In_ const FWPM_NET_EVENT_SUBSCRIPTION0 *subscription,
	_In_ FWPM_NET_EVENT_CALLBACK2 callback,
	_In_opt_ PVOID context,
	_Out_ PHANDLE events_handle
	);

// hwnd: the main window, which reports a failure; NULL only logs it. On another thread the
// dialog goes to the ui thread (WM_NETEVENTS_SUBSCRIBEFAILED).
VOID netevents_subscribe (
	_In_opt_ HWND hwnd,
	_In_ HANDLE engine_handle
);

// kind of WM_NETEVENTS_SUBSCRIBEFAILED (wparam)
#define NETEVENTS_ERROR_LIBRARY 0 // fwpuclnt.dll did not load
#define NETEVENTS_ERROR_SUBSCRIBE 1

// ui thread
VOID netevents_showsubscribeerror (
	_In_ HWND hwnd,
	_In_ ULONG kind,
	_In_ NTSTATUS status
);

VOID netevents_unsubscribe (
	_In_ HANDLE engine_handle
);

VOID netevents_setoption (
	_In_ HANDLE engine_handle
);

VOID netevents_refreshconnectnotify (
	VOID
);

VOID CALLBACK netevents_callback (
	_In_ PITEM_LOG_CALLBACK log
);

// win10th1+ callback
VOID CALLBACK netevents_callback2 (
	_Inout_ PVOID context,
	_In_ const FWPM_NET_EVENT3* event_data
);

// win10rs4+ callback
VOID CALLBACK netevents_callback3 (
	_Inout_ PVOID context,
	_In_ const FWPM_NET_EVENT4* event_data
);

// win10rs5+ callback
VOID CALLBACK netevents_callback4 (
	_Inout_ PVOID context,
	_In_ const FWPM_NET_EVENT5* event_data
);

VOID NTAPI netevents_logthread (
	_In_ PVOID arglist
);
