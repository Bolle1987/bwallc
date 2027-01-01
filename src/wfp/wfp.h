// Copyright (c) 2027 Bolle - https://github.com/Bolle1987
// simplewall: Copyright (c) 2016-2026 Henry++

#pragma once

#include "lib/routine.h"
#include "core/model.h"
#include "core/zone.h"

#define DBG_ARG r_path_getbasename2 (TEXT (__FILE__)), __LINE__
#define DBG_ARG_VAR file_name, line

// cleanup finds persistent filters only by these keys: a changed key leaves its filters behind,
// and bwall uses keys of its own
DEFINE_GUID (GUID_WfpProvider, 0xDE5B0113, 0xB055, 0x5AFE, 0xC0, 0xDE, 0xDA, 0x7A, 0xBA, 0x5E, 0x00, 0xC2);
DEFINE_GUID (GUID_WfpSublayer, 0xDE5B0113, 0xB055, 0x5AFE, 0xC0, 0xDE, 0xDA, 0x7A, 0xBA, 0x5E, 0x00, 0xC3);

// The dynamic lockdown session uses a separate provider so a regular reapply leaves its filters in
// place. Closing the session removes those filters.
DEFINE_GUID (GUID_WfpProviderLockdown, 0xDE5B0113, 0xB055, 0x5AFE, 0xC0, 0xDE, 0xDA, 0x7A, 0xBA, 0x5E, 0x00, 0xC4);

#define FWN_BLOCK_CONNECTION L"BlockConnection"
#define FWN_BLOCK_RECVACCEPT L"BlockRecvAccept"
#define FWN_ICMP_ERROR L"BlockIcmpError"
#define FWN_TCP_RST_ONCLOSE L"BlockTcpRstOnClose"
#define FWN_BOOTTIME L"BlockBoottime"
#define FWN_LOOPBACK L"AllowLoopback"

#define FWW_SUBLAYER 0xFFFF // highest weight for UINT16

#define FWW_IMPORTANT 0x0F
#define FWW_HIGHEST 0x0E
#define FWW_RULE_BLOCKLIST 0x0D
#define FWW_RULE_USER_BLOCK 0x0C
#define FWW_RULE_USER 0x0B
#define FWW_RULE_SYSTEM 0x0A
#define FWW_APP 0x09
#define FWW_LOWEST 0x08

// Lockdown filter weights. An FWP_UINT8 weight above is only a range index
// (0..15): BFE turns it into range << 60 plus a specificity it computes from the
// conditions. An FWP_UINT64 weight is taken as is, which places the lockdown filters
// exactly between those ranges of bwall classic's own sublayer:
//
// - Block inbound/outbound/all: above FWW_IMPORTANT. The block skips traffic carrying
//   a loopback flag, including AppContainer loopback. Infrastructure permits rank above it.
// - Restricted: at the top of range 11 (FWW_RULE_USER), i.e. above the permits of apps,
//   system and user rules, but below user block rules, blocklists and the internal filters,
//   so a flagged app is still subject to every block rule it has in normal mode.
#define FWW64_LOCKDOWN_PERMIT 0xFFFFFFFFFFFFFFF0ULL
#define FWW64_LOCKDOWN_BLOCK 0xFFFFFFFFFFFFFFE0ULL
#define FWW64_RESTRICTED_PERMIT 0xBFFFFFFFFFFFFFF0ULL
#define FWW64_RESTRICTED_BLOCK 0xBFFFFFFFFFFFFFE0ULL

HANDLE wfp_getenginehandle ();

_Ret_maybenull_
HANDLE wfp_getenginehandle_ex (
	_In_ BOOLEAN is_fatal,
	_Out_opt_ PULONG status_ptr
);

HANDLE wfp_getfilterhandle (
	_In_ HANDLE engine_handle
);

BOOLEAN wfp_ispersistent ();

BOOLEAN wfp_isfiltersapplying ();

BOOLEAN wfp_isbusy ();

VOID wfp_setbusy (
	_In_ BOOLEAN is_busy
);

ULONG wfp_queryprovider (
	_In_ HANDLE engine_handle,
	_Out_ ENUM_INSTALL_TYPE *type
);

ENUM_INSTALL_TYPE wfp_isproviderinstalled (
	_In_ HANDLE engine_handle
);

ENUM_INSTALL_TYPE wfp_issublayerinstalled (
	_In_ HANDLE engine_handle
);

BOOLEAN wfp_isfiltersinstalled ();

BOOLEAN wfp_isinstallcommitted ();

ENUM_INSTALL_TYPE wfp_getinstalltype ();

VOID wfp_checkfiltersremoved ();

_Ret_maybenull_
PR_STRING wfp_getlayername (
	_In_ LPCGUID layer_guid
);

BOOLEAN wfp_initialize (
	_In_opt_ HWND hwnd,
	_In_ HANDLE engine_handle
);

BOOLEAN wfp_uninitialize (
	_In_ HANDLE engine_handle,
	_In_ BOOLEAN is_full
);

// FALSE only when the ruleset as a whole could not be applied; single apps or rules that
// cannot be installed are logged and highlighted, but do not count as a failure
BOOLEAN wfp_installfilters (
	_In_ HANDLE engine_handle
);

// Return TRUE when a new transaction starts. Set is_failed_ptr on any start failure.
// A caller that already owns a transaction passes is_intransact to its builders.
BOOLEAN wfp_transact_start_ex (
	_In_ HANDLE engine_handle,
	_In_ LPCWSTR file_name,
	_In_ ULONG line,
	_Out_ PBOOLEAN is_failed_ptr
);

BOOLEAN wfp_transact_start (
	_In_ HANDLE engine_handle,
	_In_ LPCWSTR file_name,
	_In_ ULONG line
);

BOOLEAN wfp_transact_commit (
	_In_ HANDLE engine_handle,
	_In_ LPCWSTR file_name,
	_In_ ULONG line
);

BOOLEAN wfp_removerulefilters (
	_In_ HANDLE engine_handle,
	_In_ PR_LIST rules
);

BOOLEAN wfp_deletefilter (
	_In_ HANDLE engine_handle,
	_In_ LPCGUID filter_id,
	_In_ LPCWSTR file_name,
	_In_ ULONG line
);

ULONG wfp_createfilter (
	_In_ HANDLE engine_handle,
	_In_ ENUM_TYPE_DATA type,
	_In_opt_ LPCWSTR filter_name,
	_In_reads_opt_ (count) FWPM_FILTER_CONDITION0 *lpcond,
	_In_ UINT32 count,
	_In_ LPCGUID layer_id,
	_In_opt_ LPCGUID callout_id,
	_In_ UINT8 weight,
	_In_ FWP_ACTION_TYPE action,
	_In_ UINT32 flags,
	_Inout_opt_ PR_ARRAY guids
);

VOID wfp_clearfilter_ids ();

BOOLEAN wfp_deletefilterbatch (
	_In_ HANDLE engine_handle,
	_Inout_ PR_ARRAY *pending,
	_Inout_ PR_ARRAY guids,
	_In_ LPCWSTR file_name,
	_In_ ULONG line
);

BOOLEAN wfp_destroyfilters (
	_In_ HANDLE engine_handle
);

// takes lock_apply, so the caller holds no lock the full apply takes (lock_apps, lock_rules,
// lock_rulesfile, lock_transaction, lock_lockdown)
VOID wfp_destroyfilters_array (
	_In_ HANDLE engine_handle,
	_Inout_ PR_ARRAY guids,
	_In_ LPCWSTR file_name,
	_In_ ULONG line
);

// A package that no account has only sets *is_packagemissing: its filters are left out, which is no
// failure of the apply.
BOOLEAN wfp_createzonefilter (
	_In_ HANDLE engine_handle,
	_In_ ENUM_TYPE_DATA filter_type,
	_In_opt_ LPCWSTR filter_name,
	_In_opt_ PR_HASHTABLE apps,
	_In_opt_ PITEM_FILTER_CONFIG filter_config,
	_In_ PITEM_ZONE ptr_zone,
	_In_ UINT8 weight,
	_In_ FWP_ACTION_TYPE action,
	_In_ UINT32 flags,
	_Inout_opt_ PR_ARRAY guids,
	_Inout_ PBOOLEAN is_packagemissing
);

BOOLEAN wfp_createrulefilter (
	_In_ HANDLE engine_handle,
	_In_ ENUM_TYPE_DATA filter_type,
	_In_opt_ LPCWSTR filter_name,
	_In_opt_ ULONG app_hash,
	_In_opt_ PITEM_FILTER_CONFIG filter_config,
	_In_opt_ PR_STRINGREF rule_remote,
	_In_opt_ PR_STRINGREF rule_local,
	_In_ UINT8 weight,
	_In_ FWP_ACTION_TYPE action,
	_In_ UINT32 flags,
	_Inout_opt_ PR_ARRAY guids,
	_Inout_ PBOOLEAN is_packagemissing
);

BOOLEAN wfp_createrulefilters (
	_In_ HANDLE engine_handle,
	_In_ PR_LIST rules,
	_In_ LPCWSTR file_name,
	_In_ ULONG line,
	_In_ BOOLEAN is_intransact
);

BOOLEAN wfp_createappfilters (
	_In_ HANDLE engine_handle,
	_In_ PR_LIST rules,
	_In_ LPCWSTR file_name,
	_In_ ULONG line,
	_In_ BOOLEAN is_intransact
);

FORCEINLINE ULONG wfp_getretrydelay (
	_In_ ULONG failed_rounds
)
{
	return (failed_rounds > WFP_FILTER_RETRY_QUICK) ? WFP_FILTER_RETRY_SLOW_MSEC : WFP_FILTER_RETRY_MSEC;
}

// a failure outside the repetitions starts a new row, or a change would wait as long as the entries
// that have been failing for a while
FORCEINLINE ULONG wfp_getfailedrounds (
	_In_ ULONG failed_rounds,
	_In_ BOOLEAN is_retryround
)
{
	return is_retryround ? failed_rounds + 1 : 1;
}

VOID wfp_queueappfilters (
	_In_ PITEM_APP ptr_app
);

VOID wfp_queuerulefilters (
	_In_ PITEM_RULE ptr_rule
);

// the queued filters without the quiet period, still on the thread pool (never on the caller's
// thread: a caller on the ui thread must not wait for lock_apply while an install holds it)
VOID wfp_flushqueuedfilters_soon ();

VOID wfp_flushqueuedfilters ();

VOID wfp_destroyfilterqueuetimer (); // call once at process shutdown

BOOLEAN wfp_createglobalfilters (
	_In_ HANDLE engine_handle,
	_In_ LPCWSTR file_name,
	_In_ ULONG line,
	_In_ BOOLEAN is_intransact
);

_Success_ (return == ERROR_SUCCESS)
ULONG wfp_dumpcallouts (
	_In_ HANDLE engine_handle,
	_In_ LPCGUID provider_id,
	_Outptr_ PR_ARRAY_PTR out_buffer
);

_Success_ (return == ERROR_SUCCESS)
ULONG wfp_dumpfilters (
	_In_ HANDLE engine_handle,
	_In_ LPCGUID provider_id,
	_Outptr_ PR_ARRAY_PTR out_buffer
);

// LOCKDOWN_NORMAL closes the lockdown session and resets the scope to LOCKDOWN_SCOPE_ALL;
// FALSE leaves the previous filters in place
BOOLEAN wfp_lockdown_apply (
	_In_ ENUM_LOCKDOWN_MODE mode,
	_In_ ENUM_LOCKDOWN_SCOPE scope
);

VOID wfp_lockdown_refresh ();

VOID wfp_lockdown_close ();

VOID NTAPI wfp_applythread (
	_In_ PVOID arglist
);

// Deletes the filters of apps and rules that left the table, on the apply worker behind the
// full applies queued before: a full apply writes new filter ids into the items it took from
// the table, so their ids are taken only once it is through. The caller does not wait. The lists
// hold references to the items (r_obj_dereference as cleanup callback).
VOID wfp_removeitems (
	_In_opt_ PR_LIST apps,
	_In_opt_ PR_LIST rules
);

VOID wfp_firewallenable (
	_In_ BOOLEAN is_enable
);

_Success_ (NT_SUCCESS (return))
NTSTATUS wfp_getappidfromfilename (
	_Out_ PVOID_PTR byte_blob,
	_In_ PR_STRING path,
	_In_ ENUM_TYPE_DATA type
);

VOID wfp_byteblob_alloc (
	_Out_ PVOID_PTR byte_blob,
	_In_ LPCVOID data,
	_In_ ULONG_PTR bytes_count
);

VOID wfp_byteblob_free (
	_Inout_ PVOID_PTR byte_blob
);
