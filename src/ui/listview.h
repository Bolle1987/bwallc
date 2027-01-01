// Copyright (c) 2027 Bolle - https://github.com/Bolle1987
// simplewall: Copyright (c) 2016-2026 Henry++

#pragma once

#include "lib/routine.h"
#include "res/resource.h"
#include "core/model.h"

// the listview ids are compared as ranges (IDC_APPS_PROGRAM .. IDC_APPS_UWP, .. IDC_RULES_CUSTOM,
// .. IDC_LOG) in many files: that holds only while resource.h keeps them contiguous and in this order
typedef char BWALLC_ASSERT_LISTVIEW_IDS_ARE_CONTIGUOUS[(
	IDC_APPS_SERVICE == IDC_APPS_PROGRAM + 1 &&
	IDC_APPS_UWP == IDC_APPS_PROGRAM + 2 &&
	IDC_RULES_BLOCKLIST == IDC_APPS_PROGRAM + 3 &&
	IDC_RULES_SYSTEM == IDC_APPS_PROGRAM + 4 &&
	IDC_RULES_CUSTOM == IDC_APPS_PROGRAM + 5 &&
	IDC_NETWORK == IDC_APPS_PROGRAM + 6 &&
	IDC_LOG == IDC_APPS_PROGRAM + 7 &&
	(IDC_APPS_TRUSTED < IDC_APPS_PROGRAM || IDC_APPS_TRUSTED > IDC_LOG)) ? 1 : -1]; // the "Trusted apps" tab stays out of every range

typedef struct ITEM_LISTVIEW_CONTEXT
{
	ULONG_PTR id_code;

	struct
	{
		ULONG is_hidden : 1;
		ULONG spare_bits : 31;
	} DUMMYSTRUCTNAME;
} ITEM_LISTVIEW_CONTEXT, *PITEM_LISTVIEW_CONTEXT;

typedef struct LISTVIEW_AFTERDELETE
{
	ULONG_PTR id_code;
	BOOLEAN is_last;
} LISTVIEW_AFTERDELETE, *PLISTVIEW_AFTERDELETE;

// HiddenColumns value for "every column visible": an empty value would read back as unset
// after a restart and bring the listview's default hidden columns back
#define LV_HIDDENCOLUMNS_NONE L"none"

// column indices are positional: they must match the order in which tabs.c calls
// r_listview_addcolumn for each listview

#define LV_COLUMN_NAME 0

#define LV_COLUMN_APPS_NAME 0
#define LV_COLUMN_APPS_TIMESTAMP 1
#define LV_COLUMN_APPS_LASTCONNECT 2
#define LV_COLUMN_APPS_COMMENT 3
// Folder and Start type share the logical index 4 on different lists.
#define LV_COLUMN_APPS_FOLDER 4 // IDC_APPS_PROGRAM only
#define LV_COLUMN_APPS_STARTTYPE 4 // IDC_APPS_SERVICE only
#define LV_COLUMN_APPS_PLACEHOLDER 5 // IDC_APPS_PROGRAM/IDC_APPS_SERVICE
#define LV_COLUMN_APPS_PLACEHOLDER_UWP 4 // IDC_APPS_UWP
#define LV_COLUMN_APPS_LOCKDOWN 6 // IDC_APPS_PROGRAM/IDC_APPS_SERVICE
#define LV_COLUMN_APPS_LOCKDOWN_UWP 5 // IDC_APPS_UWP

#define LV_COLUMN_RULES_NAME 0
#define LV_COLUMN_RULES_PROTOCOL 1
#define LV_COLUMN_RULES_DIRECTION 2
#define LV_COLUMN_RULES_APPS 3
#define LV_COLUMN_RULES_IPVERSION 4
#define LV_COLUMN_RULES_PLACEHOLDER 5
#define LV_COLUMN_RULES_REMOTE 6
#define LV_COLUMN_RULES_LOCAL 7
#define LV_COLUMN_RULES_PUBLISHER 8
#define LV_AUTOSIZE_MAX 158
// upper limit before dpi scaling for a content-sized column of the rule tabs; the name has none
#define LV_RULES_AUTOSIZE_MAX 300

#define LV_COLUMN_LOG_NAME 0
#define LV_COLUMN_LOG_TIMESTAMP 1
#define LV_COLUMN_LOG_LOCALADDRESS 2
#define LV_COLUMN_LOG_LOCALHOST 3
#define LV_COLUMN_LOG_LOCALPORT 4
#define LV_COLUMN_LOG_REMOTEADDRESS 5
#define LV_COLUMN_LOG_REMOTEHOST 6
#define LV_COLUMN_LOG_REMOTEPORT 7
#define LV_COLUMN_LOG_PROTOCOL 8
#define LV_COLUMN_LOG_DIRECTION 9
#define LV_COLUMN_LOG_FILTER 10
#define LV_COLUMN_LOG_PLACEHOLDER 11

#define LV_COLUMN_NETWORK_NAME 0
#define LV_COLUMN_NETWORK_LOCALADDRESS 1
#define LV_COLUMN_NETWORK_LOCALHOST 2
#define LV_COLUMN_NETWORK_LOCALPORT 3
#define LV_COLUMN_NETWORK_REMOTEADDRESS 4
#define LV_COLUMN_NETWORK_REMOTEHOST 5
#define LV_COLUMN_NETWORK_REMOTEPORT 6
#define LV_COLUMN_NETWORK_PROTOCOL 7
#define LV_COLUMN_NETWORK_STATE 8
#define LV_COLUMN_NETWORK_DOWNLOADSPEED 9
#define LV_COLUMN_NETWORK_UPLOADSPEED 10
#define LV_COLUMN_NETWORK_PLACEHOLDER 11

#define LV_COLUMN_TRUSTED_NAME 0
#define LV_COLUMN_TRUSTED_TYPE 1
#define LV_COLUMN_TRUSTED_STATE 2
#define LV_COLUMN_TRUSTED_PLACEHOLDER 3

#define LV_COLUMN_AUTORULES_NAME 0
#define LV_COLUMN_AUTORULES_ACTION 1
#define LV_COLUMN_AUTORULES_PATTERN 2
#define LV_COLUMN_AUTORULES_PUBLISHER 3
#define LV_COLUMN_AUTORULES_MATCHES 4

#define LV_PLACEHOLDER_WIDTH 32 // default width once shown, before DPI scaling

#define LV_LOCKDOWN_CHECKMARK L"\x2713"

#define LV_COLUMN_BLOCKLISTSOURCES_NAME 0
#define LV_COLUMN_BLOCKLISTSOURCES_COUNT 1
#define LV_COLUMN_BLOCKLISTSOURCES_URL 2

#define LV_COLUMN_COLORS_NAME 0

#define PR_SETITEM_REDRAW 0x0001
#define PR_SETITEM_UPDATE 0x0002

#define PR_UPDATE_TYPE 0x0001
#define PR_UPDATE_FORCE 0x0002
#define PR_UPDATE_NOREFRESH 0x0004
#define PR_UPDATE_NOSORT 0x0008
#define PR_UPDATE_NORESIZE 0x0010
#define PR_UPDATE_NOREDRAW 0x0020
#define PR_UPDATE_NOSETVIEW 0x0040

_Ret_maybenull_
PITEM_TAB_CONTEXT listview_getcontext (
	_In_ HWND hwnd,
	_In_ INT tab_id
);

_Success_ (return != 0)
INT listview_getbytype (
	_In_ ENUM_TYPE_DATA type
);

VOID listview_additems (
	_In_ HWND hwnd
);

VOID listview_addappitem (
	_In_ HWND hwnd,
	_In_ PITEM_APP ptr_app
);

// rulesfile_addapplication for the ui thread: a new entry gets its row at once, so the caller can
// select it; the WM_MODEL_APPS the entry posts then finds the row and leaves it alone
_Ret_maybenull_
PITEM_APP listview_addapplication (
	_In_ HWND hwnd,
	_In_ PR_STRING path
);

// DATA_UNKNOWN looks through every app list, for an entry no longer in g_apps_table
VOID listview_deleteappitem (
	_In_ HWND hwnd,
	_In_ ENUM_TYPE_DATA type,
	_In_ ULONG_PTR id_code
);

VOID listview_setappiteminfo (
	_In_ HWND hwnd,
	_In_ INT listview_id,
	_In_ INT item_id,
	_In_ PITEM_APP ptr_app
);

VOID listview_setruleiteminfo (
	_In_ HWND hwnd,
	_In_ INT listview_id,
	_In_ INT item_id,
	_In_ PITEM_RULE ptr_rule,
	_In_ BOOLEAN include_apps
);

VOID listview_refreshtype (
	_In_ HWND hwnd,
	_In_ ENUM_TYPE_DATA type
);

VOID listview_onmodelevent (
	_In_ HWND hwnd,
	_In_ UINT msg,
	_In_ ULONG_PTR change,
	_In_ ULONG_PTR id
);

VOID listview_onrowsadded (
	_In_ HWND hwnd
);

VOID listview_addruleitem (
	_In_ HWND hwnd,
	_In_ PITEM_RULE ptr_rule,
	_In_ ULONG_PTR rule_idx,
	_In_ BOOLEAN is_forapp
);

VOID listview_addnetworkitem (
	_In_ HWND hwnd,
	_In_ ULONG network_hash
);

VOID listview_addlogitem (
	_In_ HWND hwnd,
	_In_ PITEM_LOG ptr_log,
	_In_ ULONG log_hash
);

VOID listview_clearitems (
	_In_ HWND hwnd
);

BOOLEAN listview_islocked (
	_In_ HWND hwnd,
	_In_ INT ctrl_id
);

BOOLEAN listview_lock (
	_In_ HWND hwnd,
	_In_ INT ctrl_id
);

BOOLEAN listview_unlock (
	_In_ HWND hwnd,
	_In_ INT ctrl_id
);

LONG_PTR listview_createcontext (
	_In_ ULONG_PTR id_code
);

VOID listview_destroycontext (
	_In_ PITEM_LISTVIEW_CONTEXT context
);

ULONG_PTR listview_getcontextcode (
	_In_ LONG_PTR lparam
);

_Success_ (return != 0)
ULONG listview_getappcontext (
	_In_ HWND hwnd,
	_In_ INT listview_id,
	_In_ INT item_id
);

_Success_ (return != 0)
ULONG_PTR listview_getitemcontext (
	_In_ HWND hwnd,
	_In_ INT listview_id,
	_In_ INT item_id
);

BOOLEAN listview_isitemhidden (
	_In_ LPARAM lparam
);

_Success_ (return != INT_ERROR)
INT listview_finditem (
	_In_ HWND hwnd,
	_In_ INT listview_id,
	_In_ ULONG_PTR id_code
);

// the caller dereferences the array
PR_ARRAY listview_getrowsbeforedelete (
	_In_ HWND hwnd,
	_In_ INT listview_id
);

BOOLEAN listview_getafterdelete (
	_In_ PR_ARRAY rows,
	_In_ PR_ARRAY deleted_codes,
	_Out_ PLISTVIEW_AFTERDELETE after_delete
);

VOID listview_selectafterdelete (
	_In_ HWND hwnd,
	_In_ INT listview_id,
	_In_ PLISTVIEW_AFTERDELETE after_delete
);

VOID listview_onselectafterdelete (
	_In_ HWND hwnd,
	_In_ WPARAM wparam,
	_In_ LPARAM lparam
);

VOID listview_showitemby_id (
	_In_ HWND hwnd,
	_In_ INT listview_id,
	_In_ INT item_id,
	_In_opt_ LONG scroll_pos
);

VOID listview_showitemby_param (
	_In_ HWND hwnd,
	_In_ ULONG_PTR lparam,
	_In_ BOOLEAN is_app
);

VOID listview_updateby_id (
	_In_ HWND hwnd,
	_In_ INT lparam,
	_In_ ULONG flags
);

// the list view asks for its empty text (LVN_GETEMPTYMARKUP) only once and keeps the
// answer, so call this whenever a state the empty text depends on has changed
VOID listview_resetemptytext (
	_In_ HWND hwnd,
	_In_ INT listview_id
);

VOID listview_queuegrouprefresh (
	_In_ HWND hwnd,
	_In_ INT listview_id
);

VOID listview_flushgrouprefresh (
	_In_ HWND hwnd
);

VOID listview_saveorder (
	_In_ HWND hwnd,
	_In_ INT listview_id
);

VOID listview_savewidths (
	_In_ HWND hwnd,
	_In_ INT listview_id,
	_In_ INT changed_column
);

VOID listview_restorecolumns (
	_In_ HWND hwnd,
	_In_ INT listview_id
);

VOID listview_getuserorder (
	_In_ HWND hwnd,
	_In_ INT listview_id,
	_In_ INT column_count,
	_Out_writes_ (column_count) PINT order
);

VOID listview_normalizeorder (
	_In_ HWND hwnd,
	_In_ INT listview_id
);

_Success_ (return != INT_ERROR)
INT listview_getplaceholdercolumn (
	_In_ INT listview_id
);

_Success_ (return != INT_ERROR)
INT listview_getlockdowncolumn (
	_In_ INT listview_id
);

BOOLEAN listview_iscolumnunused (
	_In_ INT listview_id,
	_In_ INT column_index
);

BOOLEAN listview_iscolumnhidden (
	_In_ HWND hwnd,
	_In_ INT listview_id,
	_In_ INT column_index
);

VOID listview_togglecolumn (
	_In_ HWND hwnd,
	_In_ INT listview_id,
	_In_ INT column_index
);

INT listview_findbyheader (
	_In_ HWND hwnd,
	_In_ HWND header
);

BOOLEAN listview_ontimer (
	_In_ HWND hwnd,
	_In_ UINT_PTR timer_id
);

VOID listview_updateby_param (
	_In_ HWND hwnd,
	_In_ ULONG_PTR lparam,
	_In_ ULONG flags
);

VOID listview_updateitemby_param (
	_In_ HWND hwnd,
	_In_ ULONG_PTR lparam,
	_In_ BOOLEAN is_app
);

VOID listview_updateitemby_id (
	_In_ HWND hwnd,
	_In_ INT listview_id,
	_In_ INT item_id
);

VOID listview_loadfont (
	_In_ LONG dpi_value
);

VOID listview_refreshgroups (
	_In_ HWND hwnd,
	_In_ INT listview_id
);

VOID listview_resize (
	_In_ HWND hwnd,
	_In_ INT listview_id
);

LONG listview_getcaptiongap (
	_In_ HWND hwnd,
	_In_ INT listview_id,
	_In_ INT column_id,
	_In_ LONG dpi_value
);

VOID listview_setfitlastcolumn (
	_In_ HWND hwnd,
	_In_ INT listview_id
);

VOID listview_fitlastcolumn (
	_In_ HWND hlistview
);

// 0 for other lists or when measuring fails
LONG listview_getminrowwidth (
	_In_ HWND hwnd,
	_In_ INT listview_id
);

VOID listview_setfont (
	_In_ HWND hwnd,
	_In_ INT listview_id
);

VOID listview_setview (
	_In_ HWND hwnd,
	_In_ INT listview_id
);

INT CALLBACK listview_compare_callback (
	_In_ LPARAM lparam1,
	_In_ LPARAM lparam2,
	_In_ LPARAM lparam
);

VOID listview_refreshhosts (
	_In_ HWND hwnd,
	_In_ INT listview_id
);

VOID listview_sort (
	_In_ HWND hwnd,
	_In_ INT listview_id,
	_In_ LONG column_id,
	_In_ BOOLEAN is_notifycode
);
