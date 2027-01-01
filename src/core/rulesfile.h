// Copyright (c) 2027 Bolle - https://github.com/Bolle1987
// simplewall: Copyright (c) 2016-2026 Henry++

#pragma once

#include "lib/routine.h"
#include "core/autorule.h"
#include "core/model.h"
#include "core/rules_xml.h"
#include "core/state.h"

FORCEINLINE BOOLEAN rulesfile_isdisabledremoval (
	_In_ ULONG app_hash
)
{
	if (app_hash == config.my_hash || app_hash == config.ntoskrnl_hash || app_hash == config.svchost_hash)
		return TRUE;

	return FALSE;
}

BOOLEAN rulesfile_getappinfo_isundeletable (
	_In_ PITEM_APP ptr_app
);

BOOLEAN rulesfile_getappinfo_issilent (
	_In_ PITEM_APP ptr_app
);

BOOLEAN rulesfile_getappinfo_islogexcluded (
	_In_ PITEM_APP ptr_app
);

BOOLEAN rulesfile_getappinfo_islockdownallowed (
	_In_ PITEM_APP ptr_app
);

BOOLEAN rulesfile_getappinfo_isnetworkhidden (
	_In_ PITEM_APP ptr_app
);

BOOLEAN rulesfile_getappinfo_isnotifyonconnect (
	_In_ PITEM_APP ptr_app
);

// referenced, the caller dereferences it
_Ret_maybenull_
PR_STRING rulesfile_getappinfobyhash_path (
	_In_ ULONG app_hash
);

_Success_ (return)
BOOLEAN rulesfile_getappinfobyhash_timestamp (
	_In_ ULONG app_hash,
	_Out_ PLONG64 timestamp
);

_Success_ (return)
BOOLEAN rulesfile_getappinfobyhash_lastconnect (
	_In_ ULONG app_hash,
	_Out_ PLONG64 last_connect
);

LONG64 rulesfile_getappinfobyhash_timer (
	_In_ ULONG app_hash
);

INT rulesfile_getappinfobyhash_listviewid (
	_In_ ULONG app_hash
);

BOOLEAN rulesfile_getappinfobyhash_isenabled (
	_In_ ULONG app_hash
);

// the setters for objects take over the caller's reference
VOID rulesfile_setappinfo_bytesdata (
	_In_ PITEM_APP ptr_app,
	_In_opt_ PR_BYTE bytes
);

VOID rulesfile_setappinfo_comment (
	_In_ PITEM_APP ptr_app,
	_In_opt_ PR_STRING comment
);

VOID rulesfile_setappinfo_hash (
	_In_ PITEM_APP ptr_app,
	_In_opt_ PR_STRING hash
);

VOID rulesfile_setappinfo_timestamp (
	_In_ PITEM_APP ptr_app,
	_In_ LONG64 timestamp
);

VOID rulesfile_setappinfo_lastconnect (
	_In_ PITEM_APP ptr_app,
	_In_ LONG64 last_connect
);

// a time in the past removes the app's filters and disables it
VOID rulesfile_setappinfo_timer (
	_In_ PITEM_APP ptr_app,
	_In_ LONG64 timestamp
);

VOID rulesfile_setappinfo_disable (
	_In_ PITEM_APP ptr_app
);

VOID rulesfile_setappinfo_isenabled (
	_In_ PITEM_APP ptr_app,
	_In_ BOOLEAN is_enabled
);

VOID rulesfile_setappinfo_issilent (
	_In_ PITEM_APP ptr_app,
	_In_ BOOLEAN is_silent
);

// Drops the queued alert of the app, from any thread. The alert window is left to the ui
// thread: WM_MODEL_NOTIFICATIONS moves it on or closes it when it shows this app
// (notifications_onmodelevent). Code on the ui thread that needs the window changed at once
// calls notifications_freeobject instead.
VOID rulesfile_freeappnotification (
	_Inout_ PITEM_APP ptr_app
);

VOID rulesfile_setappinfo_isundeletable (
	_In_ PITEM_APP ptr_app,
	_In_ BOOLEAN is_undeletable
);

VOID rulesfile_setappinfo_islogexcluded (
	_In_ PITEM_APP ptr_app,
	_In_ BOOLEAN is_logexcluded
);

VOID rulesfile_setappinfo_islockdownallowed (
	_In_ PITEM_APP ptr_app,
	_In_ BOOLEAN is_lockdownallowed
);

VOID rulesfile_setappinfo_isnetworkhidden (
	_In_ PITEM_APP ptr_app,
	_In_ BOOLEAN is_networkhidden
);

VOID rulesfile_setappinfo_isnotifyonconnect (
	_In_ PITEM_APP ptr_app,
	_In_ BOOLEAN is_notifyonconnect
);

VOID rulesfile_setappinfo_autoruleid (
	_In_ PITEM_APP ptr_app,
	_In_ ULONG autorule_id
);

VOID rulesfile_setappinfo_autoruletime (
	_In_ PITEM_APP ptr_app,
	_In_ LONG64 autorule_time
);

VOID rulesfile_setappinfo_isautoruleoverride (
	_In_ PITEM_APP ptr_app,
	_In_ BOOLEAN is_autoruleoverride
);

VOID rulesfile_setappinfobyhash_isundeletable (
	_In_ ULONG app_hash
);

INT rulesfile_getruleinfobyid_listviewid (
	_In_ ULONG_PTR index
);

BOOLEAN rulesfile_getruleinfobyid_isreadonly (
	_In_ ULONG_PTR index
);

// a new entry posts WM_MODEL_APPS (MODEL_CHANGE_ADDED) for its row; the ui thread adds the row
// itself where it goes on to select it (listview_addapplication). NULL for an empty path, a
// folder, or a path whose hash belongs to an entry of another path (appinfo_isapppath).
_Ret_maybenull_
PITEM_APP rulesfile_addapplication (
	_In_ ENUM_TYPE_DATA type,
	_In_ PR_STRING path,
	_In_opt_ PR_STRING display_name,
	_In_opt_ PR_STRING real_path
);

// autorule_match: let the automatic rules decide a new entry before it is published (the
// caller frees the match with autorule_deletematch); with is_matchgiven it holds a decision
// made beforehand (autoruleui_ondecided) that is taken as it is. is_added_ptr: TRUE only when
// this call created the entry. is_storedcase: a new entry of a local path takes the case the file
// system stores (rulesfile_getstoredcasepath); a path from the network events is all lower case,
// while loading the rules file keeps the case it finds
_Ret_maybenull_
PITEM_APP rulesfile_addapplication_ex (
	_In_ ENUM_TYPE_DATA type,
	_In_ PR_STRING path,
	_In_opt_ PR_STRING display_name,
	_In_opt_ PR_STRING real_path,
	_Inout_opt_ PAUTORULE_MATCH autorule_match,
	_In_ BOOLEAN is_matchgiven,
	_In_ BOOLEAN is_storedcase,
	_Out_opt_ PBOOLEAN is_added_ptr
);

// Fails for shares, "\\?\", wildcards, "/", a missing part, and when the file system would
// change more than the case (trailing dots, short names): the hash of the path would differ.
NTSTATUS rulesfile_getstoredcasepath (
	_In_ PR_STRINGREF path,
	_Out_writes_ (buffer_length) LPWSTR buffer,
	_In_ SIZE_T buffer_length
);

BOOLEAN rulesfile_truncaterule (
	_Inout_ PR_STRING string
);

PITEM_RULE rulesfile_addrule (
	_In_opt_ PR_STRING name,
	_In_opt_ PR_STRING rule_remote,
	_In_opt_ PR_STRING rule_local,
	_In_ FWP_DIRECTION direction,
	_In_ FWP_ACTION_TYPE action,
	_In_ UINT8 protocol,
	_In_ ADDRESS_FAMILY af
);

_Ret_maybenull_
PITEM_RULE_CONFIG rulesfile_addruleconfigtable (
	_In_ PR_HASHTABLE hashtable,
	_In_ ULONG rule_hash,
	_In_ PR_STRING rule_name,
	_In_ BOOLEAN is_enabled
);

_Ret_maybenull_
PITEM_APP rulesfile_getappitem (
	_In_ ULONG app_hash
);

BOOLEAN rulesfile_isapplisted (
	_In_ PITEM_APP ptr_app
);

_Ret_maybenull_
PITEM_RULE rulesfile_getrulebyid (
	_In_ ULONG_PTR index
);

_Ret_maybenull_
PITEM_RULE rulesfile_getrulebyhash (
	_In_ ULONG rule_hash
);

_Ret_maybenull_
PITEM_LOG rulesfile_getlogitem (
	_In_ ULONG log_hash
);

_Success_ (return != 0)
VOID rulesfile_getappcolors (
	_In_ INT listview_id,
	_In_ ULONG app_hash,
	_In_ BOOLEAN is_systemapp,
	_In_ BOOLEAN is_validconnection,
	_Out_ LPCOLORREF row_clr,
	_Out_ LPCOLORREF stripe_clr
);

COLORREF rulesfile_getappcolor (
	_In_ INT listview_id,
	_In_ ULONG app_hash,
	_In_ BOOLEAN is_systemapp,
	_In_ BOOLEAN is_validconnection
);

// removes the entry from g_apps_table; its row is the caller's business (the ui thread deletes it
// at once, listview_deleteappitem), its rules are cleaned by rulesfile_freeapplicationrules
VOID rulesfile_freeapplication (
	_In_ ULONG app_hash
);

// rulesfile_takeappfilters for a caller that holds lock_apply (wfp_removethread)
VOID rulesfile_takeappfilters_locked (
	_In_ PITEM_APP ptr_app,
	_Inout_ PR_ARRAY guids
);

// takes lock_apply: the caller must hold none of the locks a full apply takes (lock_apps, lock_rules,
// lock_rulesfile, lock_transaction, lock_lockdown)
VOID rulesfile_takeappfilters (
	_In_ PITEM_APP ptr_app,
	_Inout_ PR_ARRAY guids
);

// the returned rules (referenced, NULL for none) still hold filters for the removed apps
_Ret_maybenull_
PR_LIST rulesfile_removeappsfromrules (
	_In_ PR_ARRAY app_hashes,
	_Outptr_result_maybenull_ PR_ARRAY *switched_off_ptr
);

VOID rulesfile_freeapplicationrules (
	_In_ PR_ARRAY app_hashes
);

BOOLEAN rulesfile_isappfromsystem (
	_In_opt_ PR_STRING path,
	_In_ ULONG app_hash
);

BOOLEAN rulesfile_isapphavedrive (
	_In_ INT letter
);

BOOLEAN rulesfile_isapphaverule (
	_In_ ULONG app_hash,
	_In_ BOOLEAN is_countdisabled
);

PR_HASHTABLE rulesfile_createappswithrules ();

BOOLEAN rulesfile_isappexists (
	_In_ PITEM_APP ptr_app
);

BOOLEAN rulesfile_isappfound (
	_In_ ULONG app_hash
);

// apps_with_rules: the snapshot of rulesfile_createappswithrules, built before lock_apps is taken
BOOLEAN rulesfile_isappunused (
	_In_ PITEM_APP ptr_app,
	_In_ PR_HASHTABLE apps_with_rules
);

BOOLEAN rulesfile_isappused (
	_In_ PITEM_APP ptr_app
);

BOOLEAN rulesfile_issystemhash (
	_In_ ULONG app_hash
);

VOID rulesfile_getcount (
	_Out_ PITEM_STATUS status
);

BOOLEAN rulesfile_isanyappnotifyonconnect (
	VOID
);

_Success_ (return != 0)
COLORREF rulesfile_getrulecolor (
	_In_ ULONG_PTR rule_idx
);

_Success_ (return != 0)
COLORREF rulesfile_getrulecolor_ex (
	_In_ PITEM_RULE ptr_rule
);

VOID rulesfile_ruleenable (
	_Inout_ PITEM_RULE ptr_rule,
	_In_ BOOLEAN is_enable,
	_In_ BOOLEAN is_createconfig
);

BOOLEAN rulesfile_isruleappbound (
	_In_ PITEM_RULE ptr_rule
);

VOID rulesfile_ruleconfig_setapps (
	_In_ PITEM_RULE ptr_rule
);

VOID rulesfile_ruleremoveapp (
	_In_ PITEM_RULE ptr_rule,
	_In_ ULONG app_hash
);

_Ret_maybenull_
PR_STRING rulesfile_appexpandrules (
	_In_ ULONG app_hash,
	_In_ LPCWSTR delimeter
);

BOOLEAN rulesfile_hasstoredapps (
	_In_ PITEM_RULE ptr_rule
);

BOOLEAN rulesfile_isforallapps (
	_In_ PITEM_RULE ptr_rule
);

BOOLEAN rulesfile_hasonlyunresolvedapps (
	_In_ PITEM_RULE ptr_rule
);

_Ret_maybenull_
PR_STRING rulesfile_rulesexpandapps (
	_In_ PITEM_RULE ptr_rule,
	_In_ LPCWSTR delimeter
);

_Ret_maybenull_
PR_STRING rulesfile_rulesexpandapps_ex (
	_In_ PITEM_RULE ptr_rule,
	_In_ BOOLEAN is_fordisplay,
	_In_ LPCWSTR delimeter,
	_In_ ULONG_PTR max_count,
	_Out_opt_ PULONG_PTR out_count,
	_Out_opt_ PULONG_PTR out_rest
);

_Ret_maybenull_
PR_STRING rulesfile_rulesexpandrules (
	_In_opt_ PR_STRING rule
);

BOOLEAN rulesfile_isrulesupportedbyos (
	_In_ PR_STRINGREF os_version
);

VOID rulesfile_initialize ();

BOOLEAN rulesfile_ispurgemissingapp (
	_In_ PITEM_APP ptr_app,
	_In_ BOOLEAN is_forced,
	_In_opt_ PR_HASHTABLE apps_with_rules
);

VOID rulesfile_purgemissingapps (
	_In_opt_ HWND hwnd
);

VOID rulesfile_removeunusedapps (
	_In_opt_ HWND hwnd
);

NTSTATUS rulesfile_load_fromresource (
	_Out_ PDB_INFORMATION db_info,
	_In_ LPCWSTR resource_name
);

// IsInternalRulesDisabled as it was when first asked; the switch takes effect on the next start
BOOLEAN rulesfile_isinternalrulesdisabled ();

VOID rulesfile_load_fallback ();

VOID rulesfile_load_internal (
	_In_opt_ HWND hwnd,
	_In_ LPCWSTR resource_name
);

// hwnd: the parent of the error messages, NULL logs them (command line). is_rebuilt_ptr: TRUE
// when the tables were cleared and read again, so the caller fills the lists anew
// (mainwnd_loadrulesfile); FALSE leaves the tables and the lists as they were.
NTSTATUS rulesfile_load (
	_In_opt_ HWND hwnd,
	_In_opt_ PR_STRING path_custom,
	_Out_opt_ PBOOLEAN is_rebuilt_ptr
);

NTSTATUS rulesfile_save (
	_In_opt_ HWND hwnd
);

#define APP_RULESFILE_BACKUP_STAMP_LENGTH 15 // "YYYYMMDD-HHMMSS"

NTSTATUS rulesfile_savearchive (
	_In_ PR_STRINGREF directory,
	_In_ LPCWSTR name,
	_In_ LPCWSTR stamp,
	_In_ PR_STRINGREF rules,
	_In_opt_ PR_STRINGREF config_path
);

NTSTATUS rulesfile_keepcopy (
	_In_ NTSTATUS status,
	_In_ LPCWSTR reason
);

LONG64 rulesfile_parsebackupstamp (
	_In_reads_ (APP_RULESFILE_BACKUP_STAMP_LENGTH) LPCWSTR buffer
);

// also due when last lies in the future (the clock was set back)
BOOLEAN rulesfile_isbackupdue (
	_In_ LONG64 now,
	_In_ LONG64 last
);

NTSTATUS rulesfile_purgebackupsindir (
	_In_ PR_STRINGREF dir,
	_In_ LPCWSTR name_short,
	_In_ ULONG max_entries,
	_Out_ PULONG out_purged_count
);

// compares the rules without the timestamp of the document, the settings without the window
// section and BackupTimestamp
BOOLEAN rulesfile_issameasnewestbackup (
	_In_ PR_STRINGREF dir,
	_In_ LPCWSTR name_short,
	_In_ PR_STRING rules_path,
	_In_opt_ PR_STRING config_path
);

VOID rulesfile_backupatstart ();

VOID rulesfile_save_queue (
	_In_opt_ HWND hwnd
);

// the status of rulesfile_save, which already showed or logged a failure
NTSTATUS rulesfile_save_flush (
	_In_opt_ HWND hwnd
);

VOID rulesfile_saveonsessionend (
	_In_ HWND hwnd
);

BOOLEAN rulesfile_saveonexit (
	_In_ HWND hwnd
);

NTSTATUS rulesfile_backupnow (
	_In_opt_ HWND hwnd
);

VOID rulesfile_destroysavetimer ();

VOID NTAPI rulesfile_dereferenceapp (
	_In_ PVOID entry
);

VOID NTAPI rulesfile_dereferenceappinfo (
	_In_ PVOID entry
);

VOID NTAPI rulesfile_dereferenceruleconfig (
	_In_ PVOID entry
);

VOID NTAPI rulesfile_dereferencenetwork (
	_In_ PVOID entry
);

VOID NTAPI rulesfile_dereferencelog (
	_In_ PVOID entry
);

VOID NTAPI rulesfile_dereferencerule (
	_In_ PVOID entry
);

VOID NTAPI rulesfile_dereferenceautorule (
	_In_ PVOID entry
);

// taking out the last app switches the rule off; the caller refreshes its lists
BOOLEAN rulesfile_setruletoapp (
	_Inout_ PITEM_RULE ptr_rule,
	_In_ PITEM_APP ptr_app,
	_In_ BOOLEAN is_enable
);
