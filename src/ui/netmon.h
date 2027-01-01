// Copyright (c) 2027 Bolle - https://github.com/Bolle1987
// simplewall: Copyright (c) 2019-2026 Henry++

#pragma once

#include "lib/routine.h"
#include "core/model.h"

#define NETWORK_STOP_TIMEOUT_MSEC 5000

#define NETWORK_STOP_POLL_MSEC 20

// how long the Connections table keeps being refreshed on another tab after the Connections tab
// was last open (bwall classic in the foreground only); after that only opening the tab starts it again
#define NETWORK_BACKGROUND_MSEC (5 * 60 * 1000)

typedef struct ITEM_NETWORK_CONTEXT
{
	HWND hwnd;

	HANDLE hthread;
	HANDLE stop_event;
	HANDLE wake_event;

	R_QUEUED_LOCK lock_network;
	R_QUEUED_LOCK lock_checker;

	PR_HASHTABLE network_ptr;
	PR_HASHTABLE checker_ptr;
} ITEM_NETWORK_CONTEXT, *PITEM_NETWORK_CONTEXT;

VOID netmon_initialize (
	_In_ HWND hwnd
);

VOID netmon_clearcache (
	VOID
);

VOID netmon_stop (
	VOID
);

VOID netmon_wake (
	VOID
);

VOID netmon_setenabled (
	_In_ HWND hwnd,
	_In_ BOOLEAN is_enabled
);

VOID netmon_uninitialize (
	_In_ PITEM_NETWORK_CONTEXT context
);

VOID netmon_generatetable (
	_Inout_ PITEM_NETWORK_CONTEXT context
);

_Ret_maybenull_
PITEM_NETWORK netmon_getitem (
	_In_ ULONG network_hash
);

_Success_ (return != 0)
ULONG netmon_getappitem (
	_In_ ULONG network_hash
);

ULONG netmon_gethash (
	_In_ ADDRESS_FAMILY af,
	_In_ ULONG pid,
	_In_opt_ LPCVOID remote_addr,
	_In_opt_ ULONG remote_port,
	_In_opt_ LPCVOID local_addr,
	_In_opt_ ULONG local_port,
	_In_ UINT8 proto,
	_In_opt_ ULONG state
);

BOOLEAN netmon_getpath (
	_Inout_ PITEM_NETWORK ptr_network,
	_In_ ULONG pid,
	_In_opt_ PULONG64 modules
);

_Ret_maybenull_
PR_STRING netmon_getservicebyport (
	_In_ UINT8 protocol,
	_In_ UINT16 local_port
);

BOOLEAN netmon_isapphaveconnection (
	_In_ ULONG app_hash
);

BOOLEAN netmon_isitemfound (
	_In_ ULONG network_hash
);

BOOLEAN netmon_isapphidden (
	_In_ ULONG app_hash
);

BOOLEAN netmon_isvalidconnection (
	_In_ ADDRESS_FAMILY af,
	_In_ LPCVOID address
);

// Measure fixed samples for address, port, protocol, state, and traffic columns.
// 0 for names and hosts: they are sized from their rows.
LONG netmon_getvaluewidth (
	_In_ HDC hdc,
	_In_ INT column_id
);

VOID netmon_printlistviewtable (
	_Inout_ PITEM_NETWORK_CONTEXT context
);

VOID netmon_onprune (
	_In_ HWND hwnd,
	_Out_ PBOOLEAN is_pruned
);

VOID netmon_removeitem (
	_In_ ULONG network_hash
);

VOID netmon_regroup (
	_In_ HWND hwnd
);

VOID netmon_showhiddengroup (
	_In_ HWND hwnd
);

BOOLEAN netmon_isinclosedgroup (
	_In_ HWND hwnd,
	_In_ INT item_id
);

NTSTATUS NTAPI netmon_threadproc (
	_In_ PVOID arglist
);
