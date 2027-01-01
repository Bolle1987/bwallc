// Copyright (c) 2027 Bolle - https://github.com/Bolle1987

#pragma once

#include "lib/routine.h"
#include "core/model.h"

#define BLOCKLIST_UPDATE_INTERVAL_MANUAL 0
#define BLOCKLIST_UPDATE_INTERVAL_STARTUP 1
#define BLOCKLIST_UPDATE_INTERVAL_WEEKLY 3

// a WM_MODEL_BLOCKLIST reset arriving while filters are being (re)applied is retried after this
#define BLOCKLIST_RELOAD_RETRY_MSEC (5 * 1000)

// presets + custom entries; the options listview and the config keys are sized for this
#define BLOCKLIST_MAX_SOURCES 32

#define BLOCKLISTSOURCES_GROUP_BUILTIN 0
#define BLOCKLISTSOURCES_GROUP_CUSTOM 1

// reference counted: a listview or a worker thread can keep an entry after the presets/custom
// table changed underneath
typedef struct BLOCKLIST_SOURCE
{
	PR_STRING code; // stable id, used as config key and cache file name
	PR_STRING name;
	PR_STRING url;

	BOOLEAN is_enabled;
	BOOLEAN is_enabled_default;
	BOOLEAN is_custom;
	BOOLEAN is_local; // a local file: "url" is its original path, the list is the copy made when it was added
	LONG rule_count; // Accepted address entries at the last load, before merging spans.
	LONG skipped_count; // dropped lines (no address, reserved ranges, ports, bad ranges)
	LONG truncated_count; // valid addresses dropped because the zone was full (ZONE_ENTRIES_MAX)
	LONG64 last_success; // unix seconds, 0 = never downloaded
} BLOCKLIST_SOURCE, *PBLOCKLIST_SOURCE;

// loads disabled sources too, so their rules remain visible
VOID blocklist_load (
	VOID
);

// the caller refreshes the tab
VOID blocklist_reload (
	VOID
);

// presets first, then custom urls in the order they were added; the caller dereferences the list.
// The options listview stores the position per row, so it must stay stable between two calls
// unless a source was added or removed in between.
_Ret_maybenull_
PR_LIST blocklist_getsources (
	VOID
);

// the one switch of a source: its checkbox in the options and its rule's checkbox in the
// blocklist tab (rulesfile_ruleenable writes it for a blocklist rule)
VOID blocklist_setsourceenabled (
	_In_ PR_STRINGREF code,
	_In_ BOOLEAN is_enabled
);

// a new url source is enabled but has no cache file yet, the caller starts an update to fetch it.
// A local file is copied into the blocklist folder right away (replacing an earlier copy), the
// caller reloads the blocklist rules.
BOOLEAN blocklist_addcustom (
	_In_ PR_STRINGREF name,
	_In_ PR_STRINGREF url
);

// presets are refused. The rules already loaded from the source stay until the caller sends
// WM_MODEL_BLOCKLIST with MODEL_CHANGE_RESET.
BOOLEAN blocklist_removecustom (
	_In_ PR_STRINGREF code
);

// the caller dereferences the result
_Ret_maybenull_
PR_STRING blocklist_getfolder (
	_In_ BOOLEAN is_ensurecreated
);

// referenced; the stored custom file name, or <name-short>-<code>.txt by default
_Ret_maybenull_
PR_STRING blocklist_getsourcepath (
	_In_ LPCWSTR code
);

// a full path (drive or share); an update reads the copy in the blocklist folder again, not the
// original file
BOOLEAN blocklist_islocal (
	_In_ PR_STRINGREF url
);

// does nothing while a worker runs; posts WM_MODEL_BLOCKLIST before the start and a reset when the
// worker finishes without being cancelled
VOID blocklist_updateasync (
	VOID
);

VOID blocklist_cancelupdate (
	VOID
);

ULONG_PTR blocklist_claimreload (
	_In_ ULONG_PTR generation
);

ULONG_PTR blocklist_finishupdate (
	_In_ BOOLEAN is_anysuccess
);

_Success_ (NT_SUCCESS (return))
NTSTATUS blocklist_stagedownload (
	_In_ PR_STRING path,
	_In_ PR_STRING content,
	_Out_ PHANDLE out_file
);

NTSTATUS blocklist_commitdownload (
	_In_ PBLOCKLIST_SOURCE source,
	_In_ PR_STRING path,
	_In_ HANDLE hfile
);

BOOLEAN blocklist_parseentry (
	_In_ PR_STRINGREF line,
	_Out_ PITEM_ADDRESS parsed_address
);

BOOLEAN blocklist_isskippedaddress (
	_In_ PR_STRINGREF line
);

BOOLEAN blocklist_isreservedrange (
	_In_ PITEM_ADDRESS address
);

VOID blocklist_startschedule (
	_In_ HWND hwnd
);

VOID blocklist_checkschedule (
	_In_ BOOLEAN is_startup
);

BOOLEAN blocklist_ontimer (
	_In_ HWND hwnd,
	_In_ ULONG_PTR timer_id
);

// the source's rule stays in the tab until the next blocklist_reload
VOID blocklist_clearsource (
	_In_ PR_STRINGREF code
);

// called after options_frame.c has moved the ini to its backup, so the custom sources are only in
// memory; writes their codes, urls and names into the fresh ini. The caller resets their switch and
// cache as for a new source.
VOID blocklist_keepcustom (
	VOID
);

VOID blocklist_finishreset (
	VOID
);

BOOLEAN blocklist_isupdating (
	VOID
);

// the rule's zone is the source code; NULL while the source has no cache file yet. The caller
// dereferences the rule.
_Ret_maybenull_
PITEM_RULE blocklist_getsourcerule (
	_In_ PR_STRINGREF code,
	_Out_opt_ PULONG_PTR rule_idx_ptr
);

// the caller dereferences the result
_Ret_maybenull_
PR_STRING blocklist_getsourceurl (
	_In_ PR_STRINGREF code
);

BOOLEAN blocklist_isanyenabled (
	VOID
);
