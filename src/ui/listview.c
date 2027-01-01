// Copyright (c) 2027 Bolle - https://github.com/Bolle1987
// simplewall: Copyright (c) 2016-2026 Henry++

#include "lib/routine.h"
#include "ui/listview.h"
#include "res/resource.h"
#include "app/messages.h"
#include "core/apptimer.h"
#include "core/config_keys.h"
#include "core/events.h"
#include "core/model.h"
#include "core/rulesfile.h"
#include "core/state.h"
#include "ui/ctrlhelpers.h"
#include "ui/editor/autoruleui.h"
#include "ui/editor/editor.h"
#include "ui/imagelists.h"
#include "ui/listsort.h"
#include "ui/listwidth.h"
#include "ui/netmon.h"
#include "ui/search.h"
#include "ui/tabs.h"
#include "ui/toolbar.h"
#include "ui/trusted.h"
#include "ui/userrules.h"

_Ret_maybenull_
PITEM_TAB_CONTEXT listview_getcontext (
	_In_ HWND hwnd,
	_In_ INT tab_id
)
{
	if (tab_id == INT_ERROR)
	{
		tab_id = r_tab_getcurrentitem (hwnd, IDC_TAB);

		if (tab_id == INT_ERROR)
			tab_id = 0;
	}

	return (PITEM_TAB_CONTEXT)r_tab_getitemlparam (hwnd, IDC_TAB, tab_id);
}

_Success_ (return != 0)
INT listview_getbytype (
	_In_ ENUM_TYPE_DATA type
)
{
	switch (type)
	{
		case DATA_APP_REGULAR:
		case DATA_APP_DEVICE:
		case DATA_APP_NETWORK:
		case DATA_APP_PICO:
		{
			return IDC_APPS_PROGRAM;
		}

		case DATA_APP_SERVICE:
		{
			return IDC_APPS_SERVICE;
		}

		case DATA_APP_UWP:
		{
			return IDC_APPS_UWP;
		}

		case DATA_RULE_BLOCKLIST:
		{
			return IDC_RULES_BLOCKLIST;
		}

		case DATA_RULE_SYSTEM:
		{
			return IDC_RULES_SYSTEM;
		}

		case DATA_RULE_SYSTEM_USER:
		case DATA_RULE_USER:
		{
			return IDC_RULES_CUSTOM;
		}

		default:
		{
			return 0;
		}
	}
}

// taken with their g_rules_list index under the lock and inserted after it: the handlers of the
// listview take lock_rules shared once more
static VOID listview_addruleitems (
	_In_ HWND hwnd,
	_In_ ENUM_TYPE_DATA type
)
{
	PITEM_RULE ptr_rule;
	PR_ARRAY rules;
	PR_LIST rule_ptrs;
	ULONG_PTR rule_idx;

	rules = r_obj_createarray (sizeof (ULONG_PTR), 0x40, NULL);
	rule_ptrs = r_obj_createlist (0x40, &r_obj_dereference);

	r_queuedlock_acquireshared (&lock_rules);

	for (ULONG_PTR i = 0; i < r_obj_getlistsize (g_rules_list); i++)
	{
		ptr_rule = (PITEM_RULE)r_obj_getlistitem (g_rules_list, i);

		if (!ptr_rule || (type != DATA_UNKNOWN && ptr_rule->type != type))
			continue;

		r_obj_addarrayitem (rules, &i, NULL);
		r_obj_addlistitem (rule_ptrs, r_obj_reference (ptr_rule), NULL);
	}

	r_queuedlock_releaseshared (&lock_rules);

	for (ULONG_PTR i = 0; i < r_obj_getlistsize (rule_ptrs); i++)
	{
		ptr_rule = (PITEM_RULE)r_obj_getlistitem (rule_ptrs, i);
		rule_idx = *(PULONG_PTR)r_obj_getarrayitem (rules, i);

		if (ptr_rule)
			listview_addruleitem (hwnd, ptr_rule, rule_idx, FALSE);
	}

	r_obj_dereference (rule_ptrs);
	r_obj_dereference (rules);
}

VOID listview_additems (
	_In_ HWND hwnd
)
{
	PITEM_TAB_CONTEXT tab_context;
	PITEM_APP ptr_app = NULL;
	PR_LIST apps;
	ULONG_PTR enum_key = 0;

	// Snapshot the apps first and insert outside the lock. Inserting an item makes the
	// listview send LVN_GETDISPINFO/LVN_ITEMCHANGED synchronously, whose handlers call
	// rulesfile_getappitem and take lock_apps shared a second time on this thread. The queued lock
	// favours exclusive waiters (a nested shared acquire blocks once PR_QUEUED_LOCK_WAITERS is
	// set), so a FilesQueue worker asking for lock_apps exclusive in between (as
	// verify_getfilehashinfo does with IsHashesEnabled) would deadlock the ui thread.
	apps = r_obj_createlist (0x40, &r_obj_dereference);

	r_queuedlock_acquireshared (&lock_apps);

	while (r_obj_enumhashtablepointer (g_apps_table, (PVOID_PTR)&ptr_app, NULL, &enum_key))
	{
		r_obj_addlistitem (apps, r_obj_reference (ptr_app), NULL);
	}

	r_queuedlock_releaseshared (&lock_apps);

	for (ULONG_PTR i = 0; i < r_obj_getlistsize (apps); i++)
	{
		ptr_app = (PITEM_APP)r_obj_getlistitem (apps, i);

		// the timer first, the row shows its result
		apptimer_restore (ptr_app);

		listview_addappitem (hwnd, ptr_app);
	}

	r_obj_dereference (apps);

	listview_addruleitems (hwnd, DATA_UNKNOWN);

	trusted_refresh (hwnd);

	autoruleui_refresh (hwnd, 0);

	// the connections stay through a reload or an import, their apps' 'Hide in "Current" tab'
	// may not
	netmon_regroup (hwnd);

	// all rows are new (rules file loaded, imported or reset): the current tab's columns follow
	// them right away, the other tabs on their next tab change (mainwnd_ontabchange)
	tab_context = listview_getcontext (hwnd, INT_ERROR);

	if (tab_context)
		listview_resize (hwnd, tab_context->listview_id);
}

VOID listview_addappitem (
	_In_ HWND hwnd,
	_In_ PITEM_APP ptr_app
)
{
	INT item_id, listview_id;

	listview_id = listview_getbytype (ptr_app->type);

	if (!listview_id)
		return;

	item_id = r_listview_getitemcount (hwnd, listview_id);

	listview_lock (hwnd, listview_id);

	r_listview_additem (hwnd, listview_id, item_id, LPSTR_TEXTCALLBACK, I_IMAGECALLBACK, I_GROUPIDCALLBACK, listview_createcontext (ptr_app->app_hash));
	listview_setappiteminfo (hwnd, listview_id, item_id, ptr_app);

	listview_unlock (hwnd, listview_id);
}

_Ret_maybenull_
PITEM_APP listview_addapplication (
	_In_ HWND hwnd,
	_In_ PR_STRING path
)
{
	PITEM_APP ptr_app;
	BOOLEAN is_added = FALSE;

	ptr_app = rulesfile_addapplication_ex (DATA_UNKNOWN, path, NULL, NULL, NULL, FALSE, TRUE, &is_added);

	if (ptr_app && is_added)
		listview_addappitem (hwnd, ptr_app);

	return ptr_app;
}

VOID listview_deleteappitem (
	_In_ HWND hwnd,
	_In_ ENUM_TYPE_DATA type,
	_In_ ULONG_PTR id_code
)
{
	INT item_id, listview_id;
	BOOLEAN is_app;

	if (type == DATA_UNKNOWN)
	{
		for (listview_id = IDC_APPS_PROGRAM; listview_id <= IDC_APPS_UWP; listview_id++)
		{
			item_id = listview_finditem (hwnd, listview_id, id_code);

			if (item_id != INT_ERROR)
				r_listview_deleteitem (hwnd, listview_id, item_id);
		}

		is_app = TRUE;
	}
	else
	{
		listview_id = listview_getbytype (type);

		if (!listview_id)
			return;

		item_id = listview_finditem (hwnd, listview_id, id_code);

		if (item_id != INT_ERROR)
			r_listview_deleteitem (hwnd, listview_id, item_id);

		is_app = (listview_id >= IDC_APPS_PROGRAM && listview_id <= IDC_APPS_UWP);
	}

	if (is_app)
	{
		item_id = listview_finditem (hwnd, IDC_APPS_TRUSTED, id_code);

		if (item_id != INT_ERROR)
		{
			r_listview_deleteitem (hwnd, IDC_APPS_TRUSTED, item_id);

			// Post the visibility update because the app may still be in the model table here.
			PostMessageW (hwnd, WM_TRUSTED_UPDATETAB, 0, 0);
		}
	}
}

VOID listview_setappiteminfo (
	_In_ HWND hwnd,
	_In_ INT listview_id,
	_In_ INT item_id,
	_In_ PITEM_APP ptr_app
)
{
	r_listview_setitem (hwnd, listview_id, item_id, 0, LPSTR_TEXTCALLBACK, I_IMAGECALLBACK, I_GROUPIDCALLBACK, I_DEFAULT);

	r_listview_setitemcheck (hwnd, listview_id, item_id, !!ptr_app->is_enabled);
}

VOID listview_setruleiteminfo (
	_In_ HWND hwnd,
	_In_ INT listview_id,
	_In_ INT item_id,
	_In_ PITEM_RULE ptr_rule,
	_In_ BOOLEAN include_apps
)
{
	ULONG_PTR enum_key = 0;
	ULONG hash_code;

	r_listview_setitem (hwnd, listview_id, item_id, 0, LPSTR_TEXTCALLBACK, I_IMAGECALLBACK, I_GROUPIDCALLBACK, I_DEFAULT);

	r_listview_setitemcheck (hwnd, listview_id, item_id, !!ptr_rule->is_enabled);

	if (!include_apps)
		return;

	while (r_obj_enumhashtable (ptr_rule->apps, NULL, &hash_code, &enum_key))
	{
		if (hash_code != 0)
			listview_updateitemby_param (hwnd, hash_code, TRUE);
	}
}

VOID listview_refreshtype (
	_In_ HWND hwnd,
	_In_ ENUM_TYPE_DATA type
)
{
	PITEM_APP ptr_app = NULL;
	PR_LIST apps;
	ULONG_PTR enum_key = 0;
	INT listview_id;

	listview_id = listview_getbytype (type);

	if (!listview_id)
		return;

	r_listview_deleteallitems (hwnd, listview_id);

	if (type == DATA_RULE_BLOCKLIST || type == DATA_RULE_SYSTEM || type == DATA_RULE_USER)
	{
		// the rows keep the g_rules_list indices they are created with, so only this list is
		// refilled, every other rule tab stays as it is
		listview_addruleitems (hwnd, type);

		if (listview_id == IDC_RULES_CUSTOM)
			autoruleui_refresh (hwnd, 0);
	}
	else
	{
		// snapshot first, inserted outside the lock (see listview_additems)
		apps = r_obj_createlist (0x20, &r_obj_dereference);

		r_queuedlock_acquireshared (&lock_apps);

		while (r_obj_enumhashtablepointer (g_apps_table, (PVOID_PTR)&ptr_app, NULL, &enum_key))
		{
			if (ptr_app->type == type)
				r_obj_addlistitem (apps, r_obj_reference (ptr_app), NULL);
		}

		r_queuedlock_releaseshared (&lock_apps);

		for (ULONG_PTR i = 0; i < r_obj_getlistsize (apps); i++)
		{
			ptr_app = (PITEM_APP)r_obj_getlistitem (apps, i);

			// the timer first, the row shows its result
			apptimer_restore (ptr_app);

			listview_addappitem (hwnd, ptr_app);
		}

		r_obj_dereference (apps);
	}

	listview_queuegrouprefresh (hwnd, listview_id);

	// size the columns to the new rows now, otherwise "Name" keeps the width of the empty list
	// until the next tab change or window resize; dragged widths and hidden columns stay
	listview_resize (hwnd, listview_id);
}

// bit = listview id - IDC_APPS_PROGRAM; ui thread only
static ULONG s_listview_rowsadded_mask = 0;

static VOID listview_queuerowsadded (
	_In_ HWND hwnd,
	_In_ INT listview_id
)
{
	BOOLEAN is_posted;

	if (listview_id < IDC_APPS_PROGRAM || listview_id > IDC_APPS_UWP)
	{
		listview_updateby_id (hwnd, listview_id, 0);
		return;
	}

	is_posted = (s_listview_rowsadded_mask != 0);

	s_listview_rowsadded_mask |= (1UL << (listview_id - IDC_APPS_PROGRAM));

	if (!is_posted && !PostMessageW (hwnd, WM_LISTVIEW_ROWSADDED, 0, 0))
		listview_onrowsadded (hwnd);
}

VOID listview_onrowsadded (
	_In_ HWND hwnd
)
{
	ULONG mask;

	mask = s_listview_rowsadded_mask;
	s_listview_rowsadded_mask = 0;

	for (INT listview_id = IDC_APPS_PROGRAM; listview_id <= IDC_APPS_UWP; listview_id++)
	{
		if (mask & (1UL << (listview_id - IDC_APPS_PROGRAM)))
			listview_updateby_id (hwnd, listview_id, 0);
	}
}

static VOID listview_onappsevent (
	_In_ HWND hwnd,
	_In_ ULONG_PTR change,
	_In_ ULONG app_hash
)
{
	PITEM_TAB_CONTEXT tab_context;
	PITEM_APP ptr_app;
	INT listview_id;

	switch (change)
	{
		case MODEL_CHANGE_ADDED:
		{
			ptr_app = rulesfile_getappitem (app_hash);

			if (!ptr_app)
				break;

			listview_id = listview_getbytype (ptr_app->type);

			// the ui thread may have added the row itself (listview_addapplication)
			if (listview_id && listview_finditem (hwnd, listview_id, app_hash) == INT_ERROR)
			{
				listview_addappitem (hwnd, ptr_app);

				listview_queuerowsadded (hwnd, listview_id);
			}

			r_obj_dereference (ptr_app);

			break;
		}

		case MODEL_CHANGE_CHANGED:
		{
			listview_updateitemby_param (hwnd, app_hash, TRUE);

			listview_id = rulesfile_getappinfobyhash_listviewid (app_hash);

			if (listview_id)
				listview_queuegrouprefresh (hwnd, listview_id);

			toolbar_status_queuerefresh (hwnd);

			break;
		}

		case MODEL_CHANGE_REMOVED:
		{
			listview_deleteappitem (hwnd, DATA_UNKNOWN, app_hash);
			break;
		}

		case MODEL_CHANGE_REDRAW:
		{
			events_acknowledge (WM_MODEL_APPS, change);

			if (!r_wnd_isvisible (hwnd, FALSE))
				break;

			tab_context = listview_getcontext (hwnd, INT_ERROR);

			if (tab_context)
				r_listview_redraw (hwnd, tab_context->listview_id);

			break;
		}
	}
}

VOID listview_onmodelevent (
	_In_ HWND hwnd,
	_In_ UINT msg,
	_In_ ULONG_PTR change,
	_In_ ULONG_PTR id
)
{
	switch (msg)
	{
		case WM_MODEL_APPS:
		{
			listview_onappsevent (hwnd, change, (ULONG)id);
			break;
		}

		case WM_MODEL_RULES:
		{
			// a rule switched off with its last app (rulesfile_freeapplicationrules); its row is looked
			// up by the g_rules_list index, which a reload in between replaced along with the rows
			if (change == MODEL_CHANGE_CHANGED)
				listview_updateitemby_param (hwnd, id, FALSE);

			break;
		}

		case WM_MODEL_PACKAGES:
		{
			if (change == MODEL_CHANGE_RESET)
				listview_refreshtype (hwnd, (ENUM_TYPE_DATA)id);

			break;
		}

		case WM_MODEL_NETWORK:
		{
			events_acknowledge (msg, change);

			if (change == MODEL_CHANGE_REDRAW)
				listview_refreshhosts (hwnd, IDC_NETWORK);

			break;
		}
	}
}

VOID listview_addruleitem (
	_In_ HWND hwnd,
	_In_ PITEM_RULE ptr_rule,
	_In_ ULONG_PTR rule_idx,
	_In_ BOOLEAN is_forapp
)
{
	INT item_id, listview_id;

	listview_id = listview_getbytype (ptr_rule->type);

	if (!listview_id)
		return;

	item_id = r_listview_getitemcount (hwnd, listview_id);

	listview_lock (hwnd, listview_id);

	r_listview_additem (hwnd, listview_id, item_id, LPSTR_TEXTCALLBACK, I_IMAGECALLBACK, I_GROUPIDCALLBACK, listview_createcontext (rule_idx));
	listview_setruleiteminfo (hwnd, listview_id, item_id, ptr_rule, is_forapp);

	listview_unlock (hwnd, listview_id);
}

VOID listview_addnetworkitem (
	_In_ HWND hwnd,
	_In_ ULONG network_hash
)
{
	// LVM_INSERTITEM needs a real, non-negative index; with INT_ERROR (-1) every insert into
	// this listview fails silently
	INT item_id = r_listview_getitemcount (hwnd, IDC_NETWORK);

	r_listview_additem (hwnd, IDC_NETWORK, item_id, LPSTR_TEXTCALLBACK, I_IMAGECALLBACK, I_GROUPIDCALLBACK, listview_createcontext (network_hash));
}

VOID listview_addlogitem (
	_In_ HWND hwnd,
	_In_ PITEM_LOG ptr_log,
	_In_ ULONG log_hash
)
{
	INT item_id;

	_InterlockedIncrement (&config.log_id);

	ptr_log->log_id = _InterlockedCompareExchange (&config.log_id, 0, 0);

	item_id = r_listview_getitemcount (hwnd, IDC_LOG);

	r_listview_additem (hwnd, IDC_LOG, item_id, LPSTR_TEXTCALLBACK, I_IMAGECALLBACK, 0, listview_createcontext (log_hash));
}

VOID listview_clearitems (
	_In_ HWND hwnd
)
{
	for (INT i = IDC_APPS_PROGRAM; i <= IDC_RULES_CUSTOM; i++)
	{
		r_listview_deleteallitems (hwnd, i);
	}

	r_listview_deleteallitems (hwnd, IDC_APPS_TRUSTED);
	r_listview_deleteallitems (hwnd, IDC_AUTORULES);
}

// While a listview is locked (a window property keyed by USHORT_MAX - ctrl_id), its
// LVN_ITEMCHANGED handlers ignore checkbox changes, so filling an item is not taken as a click.
BOOLEAN listview_islocked (
	_In_ HWND hwnd,
	_In_ INT ctrl_id
)
{
	return (r_wnd_getcontext (hwnd, (USHORT_MAX - ctrl_id)) != NULL);
}

// Count nested list-update locks so that one unlock cannot reenable checkbox handling
// while another update is active.
static R_QUEUED_LOCK lock_listviewlocks = PR_QUEUED_LOCK_INIT;

BOOLEAN listview_lock (
	_In_ HWND hwnd,
	_In_ INT ctrl_id
)
{
	ULONG_PTR count;
	BOOLEAN is_locked;

	r_queuedlock_acquireexclusive (&lock_listviewlocks);

	count = (ULONG_PTR)r_wnd_getcontext (hwnd, (USHORT_MAX - ctrl_id));

	is_locked = (count != 0);

	r_wnd_replacecontext (hwnd, (USHORT_MAX - ctrl_id), (PVOID)(count + 1));

	r_queuedlock_releaseexclusive (&lock_listviewlocks);

	return is_locked;
}

BOOLEAN listview_unlock (
	_In_ HWND hwnd,
	_In_ INT ctrl_id
)
{
	ULONG_PTR count;
	BOOLEAN is_success = TRUE;

	r_queuedlock_acquireexclusive (&lock_listviewlocks);

	count = (ULONG_PTR)r_wnd_getcontext (hwnd, (USHORT_MAX - ctrl_id));

	if (count > 1)
	{
		r_wnd_replacecontext (hwnd, (USHORT_MAX - ctrl_id), (PVOID)(count - 1));
	}
	else
	{
		is_success = r_wnd_removecontext (hwnd, (USHORT_MAX - ctrl_id));
	}

	r_queuedlock_releaseexclusive (&lock_listviewlocks);

	return is_success;
}

LONG_PTR listview_createcontext (
	_In_ ULONG_PTR id_code
)
{
	PITEM_LISTVIEW_CONTEXT context;

	context = (PITEM_LISTVIEW_CONTEXT)r_freelist_allocateitem (&g_listview_free_list);

	context->id_code = id_code;

	return (LONG_PTR)context;
}

VOID listview_destroycontext (
	_In_ PITEM_LISTVIEW_CONTEXT context
)
{
	r_freelist_deleteitem (&g_listview_free_list, context);
}

ULONG_PTR listview_getcontextcode (
	_In_ LONG_PTR lparam
)
{
	PITEM_LISTVIEW_CONTEXT context = (PITEM_LISTVIEW_CONTEXT)lparam;

	if (!context)
		return 0;

	return context->id_code;
}

_Success_ (return != 0)
ULONG listview_getappcontext (
	_In_ HWND hwnd,
	_In_ INT listview_id,
	_In_ INT item_id
)
{
	PITEM_NETWORK ptr_network;
	PITEM_LOG ptr_log;
	LPARAM lparam;
	ULONG app_hash = 0, context;

	lparam = r_listview_getitemlparam (hwnd, listview_id, item_id);

	if (lparam == 0)
		return 0;

	context = (ULONG)listview_getcontextcode (lparam);

	switch (listview_id)
	{
		case IDC_NETWORK:
		{
			ptr_network = netmon_getitem (context);

			if (ptr_network)
			{
				app_hash = ptr_network->app_hash;

				r_obj_dereference (ptr_network);
			}

			break;
		}

		case IDC_LOG:
		{
			ptr_log = rulesfile_getlogitem (context);

			if (ptr_log)
			{
				app_hash = ptr_log->app_hash;

				r_obj_dereference (ptr_log);
			}

			break;
		}

		default:
		{
			app_hash = context;
			break;
		}
	}

	return app_hash;
}

_Success_ (return != 0)
ULONG_PTR listview_getitemcontext (
	_In_ HWND hwnd,
	_In_ INT listview_id,
	_In_ INT item_id
)
{
	LONG_PTR lparam;

	lparam = r_listview_getitemlparam (hwnd, listview_id, item_id);

	return (!lparam) ? 0 : listview_getcontextcode (lparam);
}

BOOLEAN listview_isitemhidden (
	_In_ LPARAM lparam
)
{
	PITEM_LISTVIEW_CONTEXT context = (PITEM_LISTVIEW_CONTEXT)lparam;

	if (!context)
		return FALSE;

	return !!context->is_hidden;
}

_Success_ (return != INT_ERROR)
INT listview_finditem (
	_In_ HWND hwnd,
	_In_ INT listview_id,
	_In_ ULONG_PTR id_code
)
{
	ULONG_PTR current_code;
	INT total_count;

	if ((listview_id >= IDC_APPS_PROGRAM && listview_id <= IDC_LOG) || listview_id == IDC_APPS_TRUSTED || listview_id == IDC_AUTORULES || listview_id == IDC_RULE_APPS_ID || listview_id == IDC_APP_RULES_ID)
	{
		total_count = r_listview_getitemcount (hwnd, listview_id);

		for (INT i = 0; i < total_count; i++)
		{
			current_code = listview_getitemcontext (hwnd, listview_id, i);

			if (current_code == id_code)
				return i;
		}
	}
	else
	{
		return r_listview_finditem (hwnd, listview_id, INT_ERROR, id_code);
	}

	return INT_ERROR;
}

// the caller dereferences the array
static PR_ARRAY listview_getrowsinview (
	_In_ HWND hwnd,
	_In_ INT listview_id
)
{
	PR_ARRAY rows;
	PR_ARRAY shown_rows;
	INT item_id;

	rows = r_listview_getrowsinview (hwnd, listview_id);

	shown_rows = r_obj_createarray (sizeof (INT), max (r_obj_getarraysize (rows), 1), NULL);

	for (ULONG_PTR i = 0; i < r_obj_getarraysize (rows); i++)
	{
		item_id = *(PINT)r_obj_getarrayitem (rows, i);

		if (!listview_isitemhidden (r_listview_getitemlparam (hwnd, listview_id, item_id)))
			r_obj_addarrayitem (shown_rows, &item_id, NULL);
	}

	r_obj_dereference (rows);

	return shown_rows;
}

PR_ARRAY listview_getrowsbeforedelete (
	_In_ HWND hwnd,
	_In_ INT listview_id
)
{
	PR_ARRAY rows;
	PR_ARRAY id_codes;
	ULONG_PTR id_code;

	rows = listview_getrowsinview (hwnd, listview_id);

	id_codes = r_obj_createarray (sizeof (ULONG_PTR), max (r_obj_getarraysize (rows), 1), NULL);

	for (ULONG_PTR i = 0; i < r_obj_getarraysize (rows); i++)
	{
		id_code = listview_getitemcontext (hwnd, listview_id, *(PINT)r_obj_getarrayitem (rows, i));

		r_obj_addarrayitem (id_codes, &id_code, NULL);
	}

	r_obj_dereference (rows);

	return id_codes;
}

// no hashtable: it keeps only 31 bits of a key and would take a path rule row (USERRULES_PATHROW)
// for the rule with the same index
static BOOLEAN listview_iscodein (
	_In_ PR_ARRAY id_codes,
	_In_ ULONG_PTR id_code
)
{
	for (ULONG_PTR i = 0; i < r_obj_getarraysize (id_codes); i++)
	{
		if (*(PULONG_PTR)r_obj_getarrayitem (id_codes, i) == id_code)
			return TRUE;
	}

	return FALSE;
}

BOOLEAN listview_getafterdelete (
	_In_ PR_ARRAY rows,
	_In_ PR_ARRAY deleted_codes,
	_Out_ PLISTVIEW_AFTERDELETE after_delete
)
{
	PBOOLEAN is_deleted;
	ULONG_PTR count;
	INT position;
	BOOLEAN is_found;

	RtlZeroMemory (after_delete, sizeof (LISTVIEW_AFTERDELETE));

	count = r_obj_getarraysize (rows);

	if (!count)
		return FALSE;

	is_deleted = r_mem_allocate (count * sizeof (BOOLEAN));

	for (ULONG_PTR i = 0; i < count; i++)
		is_deleted[i] = listview_iscodein (deleted_codes, *(PULONG_PTR)r_obj_getarrayitem (rows, i));

	is_found = r_listview_getrowafterdelete (is_deleted, (INT)count, &position);

	if (is_found)
	{
		if (position == INT_ERROR)
		{
			after_delete->is_last = TRUE;
		}
		else
		{
			after_delete->id_code = *(PULONG_PTR)r_obj_getarrayitem (rows, position);
		}
	}

	r_mem_free (is_deleted);

	return is_found;
}

VOID listview_selectafterdelete (
	_In_ HWND hwnd,
	_In_ INT listview_id,
	_In_ PLISTVIEW_AFTERDELETE after_delete
)
{
	WPARAM wparam;

	wparam = MAKEWPARAM (listview_id, after_delete->is_last);

	if (!PostMessageW (hwnd, WM_LISTVIEW_SELECTAFTERDELETE, wparam, (LPARAM)after_delete->id_code))
		listview_onselectafterdelete (hwnd, wparam, (LPARAM)after_delete->id_code);
}

VOID listview_onselectafterdelete (
	_In_ HWND hwnd,
	_In_ WPARAM wparam,
	_In_ LPARAM lparam
)
{
	PR_ARRAY rows;
	HWND hlistview;
	ULONG_PTR count;
	INT listview_id;
	INT item_id;

	listview_id = LOWORD (wparam);

	rows = listview_getrowsinview (hwnd, listview_id);

	count = r_obj_getarraysize (rows);

	if (count)
	{
		item_id = *(PINT)r_obj_getarrayitem (rows, count - 1);

		if (!HIWORD (wparam))
		{
			for (ULONG_PTR i = 0; i < count; i++)
			{
				if (listview_getitemcontext (hwnd, listview_id, *(PINT)r_obj_getarrayitem (rows, i)) == (ULONG_PTR)lparam)
				{
					item_id = *(PINT)r_obj_getarrayitem (rows, i);
					break;
				}
			}
		}

		r_listview_setitemvisible (hwnd, listview_id, item_id);

		hlistview = GetDlgItem (hwnd, listview_id);

		if (hlistview && IsWindowVisible (hlistview))
			SetFocus (hlistview);
	}

	r_obj_dereference (rows);
}

VOID listview_showitemby_id (
	_In_ HWND hwnd,
	_In_ INT listview_id,
	_In_ INT item_id,
	_In_opt_ LONG scroll_pos
)
{
	INT total_count;

	tabs_settabid (hwnd, listview_id);

	total_count = r_listview_getitemcount (hwnd, listview_id);

	if (!total_count)
		return;

	if (item_id != INT_ERROR)
	{
		item_id = r_calc_clamp (item_id, 0, total_count - 1);

		r_listview_setitemvisible (hwnd, listview_id, item_id);
	}

	if (scroll_pos > 0)
		r_listview_scroll (hwnd, listview_id, scroll_pos);
}

VOID listview_showitemby_param (
	_In_ HWND hwnd,
	_In_ ULONG_PTR lparam,
	_In_ BOOLEAN is_app
)
{
	PITEM_TAB_CONTEXT tab_context;
	INT item_id, listview_id = 0;

	listview_id = is_app ? rulesfile_getappinfobyhash_listviewid ((ULONG)lparam) : rulesfile_getruleinfobyid_listviewid (lparam);

	if (!listview_id)
		return;

	tab_context = listview_getcontext (hwnd, INT_ERROR);

	if (tab_context && listview_id != tab_context->listview_id)
	{
		listview_sort (hwnd, listview_id, INT_ERROR, FALSE);
		listview_resize (hwnd, listview_id);
	}

	item_id = listview_finditem (hwnd, listview_id, lparam);

	if (item_id != INT_ERROR)
	{
		listview_showitemby_id (hwnd, listview_id, item_id, INT_ERROR);

		r_wnd_toggle (hwnd, TRUE);
	}
}

VOID listview_updateby_id (
	_In_ HWND hwnd,
	_In_ INT lparam,
	_In_ ULONG flags
)
{
	PITEM_TAB_CONTEXT tab_context;
	ENUM_TYPE_DATA type;
	INT listview_id;

	tab_context = listview_getcontext (hwnd, INT_ERROR);

	if (!tab_context)
		return;

	if (flags & PR_UPDATE_TYPE)
	{
		type = (ENUM_TYPE_DATA)lparam;

		listview_id = (type == DATA_LISTVIEW_CURRENT) ? tab_context->listview_id : listview_getbytype (type);

		if (listview_id == 0)
			return;
	}
	else
	{
		listview_id = lparam;
	}

	if ((flags & PR_UPDATE_FORCE) || userrules_isshownwith (listview_id, tab_context->listview_id))
	{
		if (!(flags & PR_UPDATE_NOREDRAW))
			r_listview_redraw (hwnd, listview_id);

		if (!(flags & PR_UPDATE_NOSETVIEW))
		{
			listview_setfont (hwnd, listview_id);
			listview_setview (hwnd, listview_id);
		}

		if (!(flags & PR_UPDATE_NOREFRESH))
			listview_refreshgroups (hwnd, listview_id);

		if (!(flags & PR_UPDATE_NOSORT))
			listview_sort (hwnd, listview_id, INT_ERROR, FALSE);

		if (!(flags & PR_UPDATE_NORESIZE))
			listview_resize (hwnd, listview_id);
	}

	toolbar_status_queuerefresh (hwnd);
}

VOID listview_updateby_param (
	_In_ HWND hwnd,
	_In_ ULONG_PTR lparam,
	_In_ ULONG flags
)
{
	PITEM_TAB_CONTEXT tab_context;
	INT listview_id = 0;

	listview_id = rulesfile_getappinfobyhash_listviewid ((ULONG)lparam);

	if (!listview_id)
		return;

	if ((flags & PR_SETITEM_UPDATE))
		listview_updateby_id (hwnd, listview_id, 0);

	if ((flags & PR_SETITEM_REDRAW))
	{
		tab_context = listview_getcontext (hwnd, INT_ERROR);

		if (tab_context)
		{
			if (listview_id == tab_context->listview_id)
				r_listview_redraw (hwnd, listview_id);
		}
	}
}

VOID listview_updateitemby_param (
	_In_ HWND hwnd,
	_In_ ULONG_PTR lparam,
	_In_ BOOLEAN is_app
)
{
	PITEM_RULE ptr_rule;
	PITEM_APP ptr_app;
	INT item_id, listview_id = 0;

	listview_id = is_app ? rulesfile_getappinfobyhash_listviewid ((ULONG)lparam) : rulesfile_getruleinfobyid_listviewid (lparam);

	if (!listview_id)
		return;

	item_id = listview_finditem (hwnd, listview_id, lparam);

	if (item_id == INT_ERROR)
		return;

	if (is_app)
	{
		ptr_app = rulesfile_getappitem ((ULONG)lparam);

		if (!ptr_app)
			return;

		listview_lock (hwnd, listview_id);
		listview_setappiteminfo (hwnd, listview_id, item_id, ptr_app);
		listview_unlock (hwnd, listview_id);

		r_obj_dereference (ptr_app);
	}
	else
	{
		ptr_rule = rulesfile_getrulebyid (lparam);

		if (!ptr_rule)
			return;

		listview_lock (hwnd, listview_id);
		listview_setruleiteminfo (hwnd, listview_id, item_id, ptr_rule, FALSE);
		listview_unlock (hwnd, listview_id);

		r_obj_dereference (ptr_rule);
	}
}

VOID listview_updateitemby_id (
	_In_ HWND hwnd,
	_In_ INT listview_id,
	_In_ INT item_id
)
{
	r_listview_setitem (hwnd, listview_id, item_id, 0, LPSTR_TEXTCALLBACK, I_IMAGECALLBACK, I_GROUPIDCALLBACK, I_DEFAULT);
}

VOID listview_loadfont (
	_In_ LONG dpi_value
)
{
	LOGFONT logfont = {0};

	SAFE_DELETE_OBJECT (config.hfont);

	r_config_getfont (CFG_FONT, &logfont, dpi_value, NULL);

	config.hfont = ctrl_createfont (&logfont, 0, FALSE, 0);
}

VOID listview_refreshgroups (
	_In_ HWND hwnd,
	_In_ INT listview_id
)
{
	WCHAR buffer1[0x80], buffer2[0x80];
	LPWSTR group1_title = NULL, group2_title = NULL, group3_title = NULL, group4_title = NULL, group5_title = NULL;
	INT group1_count = 0, group2_count = 0, group3_count = 0, group4_count = 0, group5_count = 0, total_count, group_id;
	INT group_totals[3] = {0};
	INT missing_count = 0;
	INT shown_count;
	INT hidden_filtered = 0;
	BOOLEAN is_checklist;
	BOOLEAN is_network;
	BOOLEAN is_rules;

	if (!r_listview_isgroupviewenabled (hwnd, listview_id))
		return;

	if (listview_id == IDC_RULES_CUSTOM && userrules_getview () == USERRULES_VIEW_COMBINED)
	{
		userrules_refreshgroups (hwnd);

		return;
	}

	is_rules = (listview_id >= IDC_RULES_BLOCKLIST && listview_id <= IDC_RULES_CUSTOM);
	is_network = (listview_id == IDC_NETWORK);

	if (listview_id >= IDC_APPS_PROGRAM && listview_id <= IDC_APPS_UWP)
	{
		group1_title = IDS_GROUP_ALLOWED;
		group2_title = IDS_GROUP_TIMER;
		group3_title = IDS_GROUP_SPECIAL_APPS;
		group4_title = IDS_GROUP_BLOCKED;
		group5_title = IDS_GROUP_BLOCKED;
	}
	else if (is_rules)
	{
		group1_title = IDS_GROUP_ENABLED;
		group2_title = IDS_GROUP_ENABLED;
		group3_title = IDS_GROUP_DISABLED;
	}
	else if (listview_id == IDC_RULE_APPS_ID || listview_id == IDC_NETWORK)
	{
		group1_title = IDS_TAB_APPS_LONG;
		group2_title = IDS_TAB_PACKAGES_LONG;
		group3_title = IDS_TAB_SERVICES_LONG;

		if (is_network)
			group4_title = IDS_GROUP_NETWORKHIDDEN;
	}
	else if (listview_id == IDC_APP_RULES_ID)
	{
		group1_title = IDS_TAB_SYSTEMRULES_LONG;
		group2_title = IDS_TAB_USERRULES_LONG;
	}
	else if (listview_id == IDC_AUTORULES)
	{
		group1_title = IDS_GROUP_ENABLED;
		group2_title = IDS_GROUP_DISABLED;
	}
	else
	{
		return;
	}

	total_count = r_listview_getitemcount (hwnd, listview_id);

	is_checklist = (listview_id == IDC_RULE_APPS_ID || listview_id == IDC_APP_RULES_ID);

	for (INT i = 0; i < total_count; i++)
	{
		if (is_checklist)
		{
			group_id = r_listview_getitemgroup (hwnd, listview_id, i);

			if (group_id >= 0 && group_id < (INT)RTL_NUMBER_OF (group_totals))
				group_totals[group_id] += 1;

			if (group_id == EDITOR_MISSING_GROUP_ID && listview_id == IDC_RULE_APPS_ID)
				missing_count += 1;

			if (r_listview_isitemchecked (hwnd, listview_id, i))
			{
				if (group_id == 2)
				{
					group3_count += 1;
				}
				else if (group_id == 1)
				{
					group2_count += 1;
				}
				else if (group_id == 0)
				{
					group1_count += 1;
				}
			}
		}
		else
		{
			group_id = r_listview_getitemgroup (hwnd, listview_id, i);

			if (group_id == 4)
			{
				group5_count += 1;
			}
			else if (group_id == 3)
			{
				group4_count += 1;
			}
			else if (group_id == 2)
			{
				group3_count += 1;
			}
			else if (group_id == 1)
			{
				group2_count += 1;
			}
			else if (group_id == 0)
			{
				group1_count += 1;
			}
			else if (group_id == LV_HIDDEN_GROUP_ID && is_network)
			{
				// rows the search filters out: a row of a hidden app still counts with "Hidden" only
				if (netmon_isapphidden (listview_getappcontext (hwnd, listview_id, i)))
					hidden_filtered += 1;
			}
		}
	}

	shown_count = is_network ? (total_count - group4_count - hidden_filtered) : total_count;

	if (total_count)
	{
		if (is_rules && listview_id == IDC_RULES_CUSTOM)
		{
			// "Custom" leaves group 1 empty (userrules_getgroup): the column "Apps" tells whom a
			// rule is for, the headers name no scope
			r_str_printf (buffer1, RTL_NUMBER_OF (buffer1), L"%s (%d/%d)", r_locale_getstring (group1_title), group1_count, total_count);
			r_str_printf (buffer2, RTL_NUMBER_OF (buffer2), L"%s (%d/%d)", r_locale_getstring (group2_title), group2_count, total_count);
		}
		else if (is_rules)
		{
			r_str_printf (buffer1, RTL_NUMBER_OF (buffer1), L"%s (%d/%d) [%s]", r_locale_getstring (group1_title), group1_count, total_count, r_locale_getstring (IDS_RULE_FOR_ALL));
			// group id 1 holds the enabled rules limited to apps, services or drivers
			// (listview_text.c, LVN_GETDISPINFO)
			r_str_printf (buffer2, RTL_NUMBER_OF (buffer2), L"%s (%d/%d) [%s]", r_locale_getstring (group2_title), group2_count, total_count, r_locale_getstring (IDS_RULE_FOR_APPS));
		}
		else if (is_checklist)
		{
			r_str_printf (buffer1, RTL_NUMBER_OF (buffer1), L"%s (%d/%d)", r_locale_getstring (group1_title), group1_count, group_totals[0]);
			r_str_printf (buffer2, RTL_NUMBER_OF (buffer2), L"%s (%d/%d)", r_locale_getstring (group2_title), group2_count, group_totals[1]);
		}
		else
		{
			r_str_printf (buffer1, RTL_NUMBER_OF (buffer1), L"%s (%d/%d)", r_locale_getstring (group1_title), group1_count, shown_count);
			r_str_printf (buffer2, RTL_NUMBER_OF (buffer2), L"%s (%d/%d)", r_locale_getstring (group2_title), group2_count, shown_count);
		}

		r_listview_setgroup (hwnd, listview_id, 0, buffer1, 0, 0);
		r_listview_setgroup (hwnd, listview_id, 1, buffer2, 0, 0);

		if (group3_title)
		{
			r_str_printf (buffer1, RTL_NUMBER_OF (buffer1), L"%s (%d/%d)", r_locale_getstring (group3_title), group3_count, is_checklist ? group_totals[2] : shown_count);

			r_listview_setgroup (hwnd, listview_id, 2, buffer1, 0, 0);
		}

		// the group exists only while the rule has such paths or apps (editor_initruleapps)
		if (listview_id == IDC_RULE_APPS_ID)
		{
			r_str_printf (buffer1, RTL_NUMBER_OF (buffer1), L"%s (%d)", r_locale_getstring (IDS_RULE_APPS_MISSING), missing_count);

			r_listview_setgroup (hwnd, listview_id, EDITOR_MISSING_GROUP_ID, buffer1, missing_count ? 0 : LVGS_HIDDEN, LVGS_HIDDEN);

			for (INT i = 0; i < (INT)RTL_NUMBER_OF (group_totals); i++)
				r_listview_setgroup (hwnd, listview_id, i, NULL, group_totals[i] ? 0 : LVGS_HIDDEN, LVGS_HIDDEN);
		}

		if (group4_title && is_network)
		{
			r_str_printf (buffer1, RTL_NUMBER_OF (buffer1), L"%s (%d)", r_locale_getstring (group4_title), group4_count);

			r_listview_setgroup (hwnd, listview_id, 3, buffer1, 0, 0);
		}
		else if (group4_title)
		{
			r_str_printf (buffer1, RTL_NUMBER_OF (buffer1), L"%s (%d/%d)", r_locale_getstring (group4_title), group4_count, total_count);

			r_listview_setgroup (hwnd, listview_id, 3, buffer1, 0, 0);
		}

		if (group5_title)
		{
			r_str_printf (buffer1, RTL_NUMBER_OF (buffer1), L"%s (%d/%d) [silent]", r_locale_getstring (group5_title), group5_count, total_count);

			r_listview_setgroup (hwnd, listview_id, 4, buffer1, 0, 0);
		}
	}

	if (userrules_islistview (listview_id))
		userrules_update (hwnd);
}

VOID listview_resetemptytext (
	_In_ HWND hwnd,
	_In_ INT listview_id
)
{
	HWND hlistview;

	hlistview = GetDlgItem (hwnd, listview_id);

	if (!hlistview)
		return;

	SendMessageW (hlistview, LVM_RESETEMPTYTEXT, 0, 0);

	InvalidateRect (hlistview, NULL, TRUE);
}

// one bit each in s_listview_grouprefresh_pending: two lists may be queued within one quiet period
static CONST INT s_listview_grouprefresh_ids[] = {
	IDC_APPS_PROGRAM,
	IDC_APPS_SERVICE,
	IDC_APPS_UWP,
	IDC_APPS_TRUSTED,
	IDC_RULES_SYSTEM,
	IDC_RULES_CUSTOM,
	IDC_AUTORULES,
	IDC_RULES_BLOCKLIST,
	IDC_LOG,
	IDC_NETWORK,
};

// debounce state shared between the queue/flush/timer entry points; accessed with
// interlocked operations because the pending lists are a claim ("who runs the refresh")
// and must not be lost or run twice
static volatile LONG s_listview_grouprefresh_pending = 0;

static LONG listview_getgrouprefreshbit (
	_In_ INT listview_id
)
{
	for (ULONG i = 0; i < RTL_NUMBER_OF (s_listview_grouprefresh_ids); i++)
	{
		if (s_listview_grouprefresh_ids[i] == listview_id)
			return 1L << i;
	}

	return 0;
}

static VOID listview_refreshgroupsbymask (
	_In_ HWND hwnd,
	_In_ LONG pending
)
{
	for (ULONG i = 0; i < RTL_NUMBER_OF (s_listview_grouprefresh_ids); i++)
	{
		if (pending & (1L << i))
			listview_refreshgroups (hwnd, s_listview_grouprefresh_ids[i]);
	}
}

VOID listview_queuegrouprefresh (
	_In_ HWND hwnd,
	_In_ INT listview_id
)
{
	LONG bit;

	bit = listview_getgrouprefreshbit (listview_id);

	if (!bit)
	{
		listview_refreshgroups (hwnd, listview_id);

		return;
	}

	_InterlockedOr (&s_listview_grouprefresh_pending, bit);

	// re-arming a running timer with the same id restarts its countdown, which is the debounce
	if (!SetTimer (hwnd, TIMERID_LISTVIEW_GROUPREFRESH, GROUP_REFRESH_DEBOUNCE_MSEC, NULL))
		listview_flushgrouprefresh (hwnd);
}

VOID listview_flushgrouprefresh (
	_In_ HWND hwnd
)
{
	LONG pending;

	pending = _InterlockedExchange (&s_listview_grouprefresh_pending, 0);

	if (!pending)
		return;

	KillTimer (hwnd, TIMERID_LISTVIEW_GROUPREFRESH);

	listview_refreshgroupsbymask (hwnd, pending);
}

BOOLEAN listview_ontimer (
	_In_ HWND hwnd,
	_In_ UINT_PTR timer_id
)
{
	LONG pending;

	if (timer_id != TIMERID_LISTVIEW_GROUPREFRESH)
		return FALSE;

	KillTimer (hwnd, TIMERID_LISTVIEW_GROUPREFRESH);

	pending = _InterlockedExchange (&s_listview_grouprefresh_pending, 0);

	if (pending)
		listview_refreshgroupsbymask (hwnd, pending);

	return TRUE;
}

_Success_ (return != INT_ERROR)
INT listview_getplaceholdercolumn (
	_In_ INT listview_id
)
{
	switch (listview_id)
	{
		case IDC_APPS_PROGRAM:
		case IDC_APPS_SERVICE:
		{
			return LV_COLUMN_APPS_PLACEHOLDER;
		}

		case IDC_APPS_UWP:
		{
			return LV_COLUMN_APPS_PLACEHOLDER_UWP;
		}

		case IDC_RULES_BLOCKLIST:
		case IDC_RULES_SYSTEM:
		case IDC_RULES_CUSTOM:
		{
			return LV_COLUMN_RULES_PLACEHOLDER;
		}

		case IDC_NETWORK:
		{
			return LV_COLUMN_NETWORK_PLACEHOLDER;
		}

		case IDC_LOG:
		{
			return LV_COLUMN_LOG_PLACEHOLDER;
		}

		case IDC_APPS_TRUSTED:
		{
			return LV_COLUMN_TRUSTED_PLACEHOLDER;
		}
	}

	return INT_ERROR;
}

_Success_ (return != INT_ERROR)
INT listview_getlockdowncolumn (
	_In_ INT listview_id
)
{
	switch (listview_id)
	{
		case IDC_APPS_PROGRAM:
		case IDC_APPS_SERVICE:
		{
			return LV_COLUMN_APPS_LOCKDOWN;
		}

		case IDC_APPS_UWP:
		{
			return LV_COLUMN_APPS_LOCKDOWN_UWP;
		}
	}

	return INT_ERROR;
}

static BOOLEAN listview_getdefaultorder (
	_In_ INT listview_id,
	_In_ INT column_count,
	_Out_writes_ (column_count) PINT order
)
{
	static CONST INT apps_order[] = {LV_COLUMN_APPS_NAME, LV_COLUMN_APPS_FOLDER, LV_COLUMN_APPS_LASTCONNECT, LV_COLUMN_APPS_TIMESTAMP, LV_COLUMN_APPS_LOCKDOWN, LV_COLUMN_APPS_COMMENT, LV_COLUMN_APPS_PLACEHOLDER};
	static CONST INT services_order[] = {LV_COLUMN_APPS_NAME, LV_COLUMN_APPS_STARTTYPE, LV_COLUMN_APPS_LASTCONNECT, LV_COLUMN_APPS_TIMESTAMP, LV_COLUMN_APPS_LOCKDOWN, LV_COLUMN_APPS_COMMENT, LV_COLUMN_APPS_PLACEHOLDER};
	static CONST INT uwp_order[] = {LV_COLUMN_APPS_NAME, LV_COLUMN_APPS_LASTCONNECT, LV_COLUMN_APPS_TIMESTAMP, LV_COLUMN_APPS_LOCKDOWN_UWP, LV_COLUMN_APPS_COMMENT, LV_COLUMN_APPS_PLACEHOLDER_UWP};
	static CONST INT rules_order[] = {LV_COLUMN_RULES_NAME, LV_COLUMN_RULES_REMOTE, LV_COLUMN_RULES_LOCAL, LV_COLUMN_RULES_APPS, LV_COLUMN_RULES_PROTOCOL, LV_COLUMN_RULES_IPVERSION, LV_COLUMN_RULES_DIRECTION, LV_COLUMN_RULES_PLACEHOLDER};
	static CONST INT custom_order[] = {LV_COLUMN_RULES_NAME, LV_COLUMN_RULES_APPS, LV_COLUMN_RULES_REMOTE, LV_COLUMN_RULES_LOCAL, LV_COLUMN_RULES_PROTOCOL, LV_COLUMN_RULES_IPVERSION, LV_COLUMN_RULES_DIRECTION, LV_COLUMN_RULES_PUBLISHER, LV_COLUMN_RULES_PLACEHOLDER};
	CONST INT* default_order = NULL;
	INT default_count = 0;

	for (INT i = 0; i < column_count; i++)
		order[i] = i;

	switch (listview_id)
	{
		case IDC_APPS_PROGRAM:
		{
			default_order = apps_order;
			default_count = RTL_NUMBER_OF (apps_order);

			break;
		}

		case IDC_APPS_SERVICE:
		{
			default_order = services_order;
			default_count = RTL_NUMBER_OF (services_order);

			break;
		}

		case IDC_APPS_UWP:
		{
			default_order = uwp_order;
			default_count = RTL_NUMBER_OF (uwp_order);

			break;
		}

		case IDC_RULES_BLOCKLIST:
		case IDC_RULES_SYSTEM:
		{
			default_order = rules_order;
			default_count = RTL_NUMBER_OF (rules_order);

			break;
		}

		case IDC_RULES_CUSTOM:
		{
			default_order = custom_order;
			default_count = RTL_NUMBER_OF (custom_order);

			break;
		}
	}

	if (!default_order || default_count != column_count)
		return FALSE;

	RtlCopyMemory (order, default_order, sizeof (INT) * (SIZE_T)column_count);

	return TRUE;
}

static VOID listview_writeorder (
	_In_ INT listview_id,
	_In_ INT column_count,
	_In_reads_ (column_count) PINT order
)
{
	WCHAR config_name[64];
	R_STRINGBUILDER sb;
	PR_STRING string;
	PINT default_order;
	BOOLEAN is_default;

	r_str_printf (config_name, RTL_NUMBER_OF (config_name), CFG_SECTION_LISTVIEW_FORMAT, listview_id);

	string = r_config_getstring (CFG_COLUMN_ORDER, NULL, config_name);

	if (string)
	{
		r_obj_dereference (string);
	}
	else
	{
		default_order = (PINT)r_mem_allocate (sizeof (INT) * (SIZE_T)column_count);

		listview_getdefaultorder (listview_id, column_count, default_order);

		is_default = (RtlCompareMemory (order, default_order, sizeof (INT) * (SIZE_T)column_count) == sizeof (INT) * (SIZE_T)column_count);

		r_mem_free (default_order);

		if (is_default)
			return;
	}

	r_obj_initializestringbuilder (&sb, 0x40);

	for (INT i = 0; i < column_count; i++)
		r_obj_appendstringbuilderformat (&sb, i ? L",%d" : L"%d", order[i]);

	string = r_obj_finalstringbuilder (&sb);

	r_config_setstring (CFG_COLUMN_ORDER, string->buffer, config_name);

	r_obj_deletestringbuilder (&sb);
}


VOID listview_saveorder (
	_In_ HWND hwnd,
	_In_ INT listview_id
)
{
	PINT order;
	INT column_count;

	if (!GetDlgItem (hwnd, listview_id))
		return;

	column_count = r_listview_getcolumncount (hwnd, listview_id);

	if (column_count <= 0)
		return;

	order = (PINT)r_mem_allocate (sizeof (INT) * (SIZE_T)column_count);

	// the arranged order with hidden columns at the slot they were hidden from, not the
	// on-screen order, which puts them behind the visible ones
	listview_getuserorder (hwnd, listview_id, column_count, order);
	listview_writeorder (listview_id, column_count, order);

	r_mem_free (order);
}

static VOID listview_parsefixedwidths (
	_In_ INT listview_id,
	_In_ INT column_count,
	_Out_writes_ (column_count) PBOOLEAN is_fixed,
	_Out_writes_ (column_count) PLONG widths
)
{
	WCHAR config_name[64];
	PR_STRING string;
	R_STRINGREF remaining, item, idx_part, width_part;
	LONG64 idx_value, width_value;

	RtlZeroMemory (is_fixed, sizeof (BOOLEAN) * (SIZE_T)column_count);
	RtlZeroMemory (widths, sizeof (LONG) * (SIZE_T)column_count);

	r_str_printf (config_name, RTL_NUMBER_OF (config_name), CFG_SECTION_LISTVIEW_FORMAT, listview_id);

	string = r_config_getstring (CFG_COLUMN_WIDTHS, NULL, config_name);

	if (!string)
		return;

	remaining = string->sr;

	// r_str_splitatchar returns FALSE for the last (or only) entry but still fills "item"
	// with it, so loop on the remaining length instead of the return value.
	while (remaining.length)
	{
		r_str_splitatchar (&remaining, L',', &item, &remaining);

		if (r_str_splitatchar (&item, L':', &idx_part, &width_part) &&
			r_str_tointeger64 (&idx_part, 10, NULL, &idx_value) && idx_value >= 0 && idx_value < column_count &&
			r_str_tointeger64 (&width_part, 10, NULL, &width_value) && width_value > 0)
		{
			is_fixed[(INT)idx_value] = TRUE;
			widths[(INT)idx_value] = (LONG)width_value;
		}
	}

	r_obj_dereference (string);
}

static VOID listview_setdefaulthiddencolumns (
	_In_ INT listview_id,
	_In_ INT column_count,
	_Inout_updates_ (column_count) PBOOLEAN is_hidden
)
{
	switch (listview_id)
	{
		case IDC_NETWORK:
		{
			if (LV_COLUMN_NETWORK_LOCALPORT < column_count)
			{
				is_hidden[LV_COLUMN_NETWORK_LOCALADDRESS] = TRUE;
				is_hidden[LV_COLUMN_NETWORK_LOCALHOST] = TRUE;
				is_hidden[LV_COLUMN_NETWORK_LOCALPORT] = TRUE;
			}

			break;
		}

		case IDC_LOG:
		{
			if (LV_COLUMN_LOG_LOCALHOST < column_count)
			{
				is_hidden[LV_COLUMN_LOG_LOCALADDRESS] = TRUE;
				is_hidden[LV_COLUMN_LOG_LOCALHOST] = TRUE;
			}

			break;
		}

		case IDC_RULES_CUSTOM:
		{
			if (LV_COLUMN_RULES_IPVERSION < column_count)
				is_hidden[LV_COLUMN_RULES_IPVERSION] = TRUE;

			break;
		}
	}
}

BOOLEAN listview_iscolumnunused (
	_In_ INT listview_id,
	_In_ INT column_index
)
{
	return (listview_id == IDC_RULES_CUSTOM && column_index == LV_COLUMN_RULES_PUBLISHER && userrules_getview () == USERRULES_VIEW_SEPARATE);
}

static VOID listview_parsehiddencolumns_ex (
	_In_ INT listview_id,
	_In_ INT column_count,
	_Out_writes_ (column_count) PBOOLEAN is_hidden,
	_In_ BOOLEAN is_stored
)
{
	WCHAR config_name[64];
	PR_STRING string;
	R_STRINGREF remaining, part;
	LONG64 value;
	INT placeholder_column, lockdown_column;

	RtlZeroMemory (is_hidden, sizeof (BOOLEAN) * (SIZE_T)column_count);

	r_str_printf (config_name, RTL_NUMBER_OF (config_name), CFG_SECTION_LISTVIEW_FORMAT, listview_id);

	string = r_config_getstring (CFG_HIDDEN_COLUMNS, NULL, config_name);

	if (string)
	{
		remaining = string->sr;

		// LV_HIDDENCOLUMNS_NONE is not a number and falls through here, leaving everything visible
		while (remaining.length)
		{
			r_str_splitatchar (&remaining, L',', &part, &remaining);

			if (r_str_tointeger64 (&part, 10, NULL, &value) && value >= 0 && value < column_count)
				is_hidden[(INT)value] = TRUE;
		}

		r_obj_dereference (string);
	}
	else
	{
		listview_setdefaulthiddencolumns (listview_id, column_count, is_hidden);
	}

	placeholder_column = listview_getplaceholdercolumn (listview_id);

	if (placeholder_column != INT_ERROR && placeholder_column < column_count)
		is_hidden[placeholder_column] = !r_config_getboolean (CFG_PLACEHOLDER_VISIBLE, FALSE, config_name);

	lockdown_column = listview_getlockdowncolumn (listview_id);

	if (lockdown_column != INT_ERROR && lockdown_column < column_count)
		is_hidden[lockdown_column] = !r_config_getboolean (CFG_LOCKDOWN_VISIBLE, TRUE, config_name);

	if (is_stored)
		return;

	for (INT i = 0; i < column_count; i++)
	{
		if (listview_iscolumnunused (listview_id, i))
			is_hidden[i] = TRUE;
	}
}

static VOID listview_parsehiddencolumns (
	_In_ INT listview_id,
	_In_ INT column_count,
	_Out_writes_ (column_count) PBOOLEAN is_hidden
)
{
	listview_parsehiddencolumns_ex (listview_id, column_count, is_hidden, FALSE);
}

static BOOLEAN listview_readorder (
	_In_ INT listview_id,
	_In_ INT column_count,
	_Out_writes_ (column_count) PINT order
)
{
	WCHAR config_name[64];
	PR_STRING string;
	R_STRINGREF remaining, part;
	PBOOLEAN seen;
	LONG64 value;
	INT index;
	BOOLEAN is_valid, is_applied = FALSE;

	r_str_printf (config_name, RTL_NUMBER_OF (config_name), CFG_SECTION_LISTVIEW_FORMAT, listview_id);

	string = r_config_getstring (CFG_COLUMN_ORDER, NULL, config_name);

	if (string)
	{
		seen = (PBOOLEAN)r_mem_allocate (sizeof (BOOLEAN) * (SIZE_T)column_count);

		remaining = string->sr;
		index = 0;
		is_valid = TRUE;

		// loop on the remaining length, not the return value (see listview_parsefixedwidths)
		while (remaining.length)
		{
			r_str_splitatchar (&remaining, L',', &part, &remaining);

			// ListView_SetColumnOrderArray is undefined unless the array is a permutation of
			// 0..column_count-1, so duplicates such as "0,1,1" are rejected as well
			if (index >= column_count || !r_str_tointeger64 (&part, 10, NULL, &value) || value < 0 || value >= column_count || seen[(INT)value])
			{
				is_valid = FALSE;
				break;
			}

			seen[(INT)value] = TRUE;
			order[index] = (INT)value;

			index += 1;
		}

		if (is_valid && index == column_count)
			is_applied = TRUE;

		r_mem_free (seen);

		r_obj_dereference (string);
	}

	if (!is_applied)
		listview_getdefaultorder (listview_id, column_count, order);

	return is_applied;
}

static VOID listview_movetoend (
	_In_ INT column_count,
	_Inout_updates_ (column_count) PINT order,
	_In_ INT column_index
)
{
	for (INT i = 0; i < column_count - 1; i++)
	{
		if (order[i] != column_index)
			continue;

		RtlMoveMemory (&order[i], &order[i + 1], sizeof (INT) * (SIZE_T)(column_count - 1 - i));

		order[column_count - 1] = column_index;

		break;
	}
}

// a hidden column is 0 wide but still draws its grid line and header divider, so between two
// visible columns it doubles that border: on screen every hidden column sits behind the visible
// ones (listview_applyorder), while this arranged order keeps each at the slot it was hidden from
VOID listview_getuserorder (
	_In_ HWND hwnd,
	_In_ INT listview_id,
	_In_ INT column_count,
	_Out_writes_ (column_count) PINT order
)
{
	HWND hlistview;
	PBOOLEAN is_hidden;
	PINT saved, display;
	INT count = 0, placeholder_column;

	is_hidden = (PBOOLEAN)r_mem_allocate (sizeof (BOOLEAN) * (SIZE_T)column_count);
	saved = (PINT)r_mem_allocate (sizeof (INT) * (SIZE_T)column_count);
	display = (PINT)r_mem_allocate (sizeof (INT) * (SIZE_T)column_count);

	listview_parsehiddencolumns (listview_id, column_count, is_hidden);
	listview_readorder (listview_id, column_count, saved);

	hlistview = GetDlgItem (hwnd, listview_id);

	if (hlistview && ListView_GetColumnOrderArray (hlistview, column_count, display))
	{
		for (INT i = 0; i < column_count && is_hidden[saved[i]]; i++)
			order[count++] = saved[i];

		for (INT i = 0; i < column_count; i++)
		{
			if (display[i] < 0 || display[i] >= column_count || is_hidden[display[i]])
				continue;

			order[count++] = display[i];

			for (INT j = 0; j < column_count; j++)
			{
				if (saved[j] != display[i])
					continue;

				for (INT k = j + 1; k < column_count && is_hidden[saved[k]]; k++)
					order[count++] = saved[k];

				break;
			}
		}
	}

	if (count != column_count)
		RtlCopyMemory (order, saved, sizeof (INT) * (SIZE_T)column_count);

	placeholder_column = listview_getplaceholdercolumn (listview_id);

	if (placeholder_column != INT_ERROR && placeholder_column < column_count && is_hidden[placeholder_column])
		listview_movetoend (column_count, order, placeholder_column);

	r_mem_free (is_hidden);
	r_mem_free (saved);
	r_mem_free (display);
}

static VOID listview_applyorder (
	_In_ HWND hwnd,
	_In_ INT listview_id,
	_In_ INT column_count,
	_In_reads_ (column_count) PINT order
)
{
	HWND hlistview;
	PBOOLEAN is_hidden;
	PINT display;
	INT count = 0;

	hlistview = GetDlgItem (hwnd, listview_id);

	if (!hlistview)
		return;

	is_hidden = (PBOOLEAN)r_mem_allocate (sizeof (BOOLEAN) * (SIZE_T)column_count);
	display = (PINT)r_mem_allocate (sizeof (INT) * (SIZE_T)column_count);

	listview_parsehiddencolumns (listview_id, column_count, is_hidden);

	for (INT i = 0; i < column_count; i++)
	{
		if (!is_hidden[order[i]])
			display[count++] = order[i];
	}

	for (INT i = 0; i < column_count; i++)
	{
		if (is_hidden[order[i]])
			display[count++] = order[i];
	}

	ListView_SetColumnOrderArray (hlistview, column_count, display);

	r_mem_free (is_hidden);
	r_mem_free (display);
}

VOID listview_normalizeorder (
	_In_ HWND hwnd,
	_In_ INT listview_id
)
{
	PINT order;
	INT column_count;

	if (!GetDlgItem (hwnd, listview_id))
		return;

	column_count = r_listview_getcolumncount (hwnd, listview_id);

	if (column_count <= 0)
		return;

	order = (PINT)r_mem_allocate (sizeof (INT) * (SIZE_T)column_count);

	listview_getuserorder (hwnd, listview_id, column_count, order);
	listview_writeorder (listview_id, column_count, order);
	listview_applyorder (hwnd, listview_id, column_count, order);

	r_mem_free (order);
}

BOOLEAN listview_iscolumnhidden (
	_In_ HWND hwnd,
	_In_ INT listview_id,
	_In_ INT column_index
)
{
	PBOOLEAN is_hidden;
	INT column_count;
	BOOLEAN result;

	column_count = r_listview_getcolumncount (hwnd, listview_id);

	if (column_count <= 0 || column_index < 0 || column_index >= column_count)
		return FALSE;

	is_hidden = (PBOOLEAN)r_mem_allocate (sizeof (BOOLEAN) * (SIZE_T)column_count);

	listview_parsehiddencolumns (listview_id, column_count, is_hidden);

	result = is_hidden[column_index];

	r_mem_free (is_hidden);

	return result;
}

VOID listview_togglecolumn (
	_In_ HWND hwnd,
	_In_ INT listview_id,
	_In_ INT column_index
)
{
	WCHAR config_name[64];
	R_STRINGBUILDER sb;
	PR_STRING string;
	HWND hlistview;
	PBOOLEAN is_hidden, is_fixed, is_stored;
	PLONG fixed_widths;
	PINT order;
	INT column_count, visible_count, placeholder_column, lockdown_column;
	BOOLEAN is_first, is_now_hidden;

	hlistview = GetDlgItem (hwnd, listview_id);

	if (!hlistview)
		return;

	column_count = r_listview_getcolumncount (hwnd, listview_id);

	if (column_count <= 0 || column_index < 0 || column_index >= column_count || listview_iscolumnunused (listview_id, column_index))
		return;

	is_hidden = (PBOOLEAN)r_mem_allocate (sizeof (BOOLEAN) * (SIZE_T)column_count);

	listview_parsehiddencolumns (listview_id, column_count, is_hidden);

	if (!is_hidden[column_index])
	{
		if (column_index == 0)
		{
			r_mem_free (is_hidden);

			return;
		}

		visible_count = 0;

		for (INT i = 0; i < column_count; i++)
		{
			if (!is_hidden[i])
				visible_count += 1;
		}

		if (visible_count <= 1)
		{
			r_mem_free (is_hidden);

			return;
		}

		listview_savewidths (hwnd, listview_id, column_index);
	}

	// the arrangement before the change: a column about to be hidden keeps its slot in it,
	// one about to be shown comes back to the slot it was hidden from
	order = (PINT)r_mem_allocate (sizeof (INT) * (SIZE_T)column_count);

	listview_getuserorder (hwnd, listview_id, column_count, order);

	is_now_hidden = !is_hidden[column_index];
	is_hidden[column_index] = is_now_hidden;

	placeholder_column = listview_getplaceholdercolumn (listview_id);
	lockdown_column = listview_getlockdowncolumn (listview_id);

	r_str_printf (config_name, RTL_NUMBER_OF (config_name), CFG_SECTION_LISTVIEW_FORMAT, listview_id);

	if (column_index == placeholder_column)
	{
		r_config_setboolean (CFG_PLACEHOLDER_VISIBLE, !is_now_hidden, config_name);
	}
	else if (column_index == lockdown_column)
	{
		r_config_setboolean (CFG_LOCKDOWN_VISIBLE, !is_now_hidden, config_name);
	}
	else
	{
		r_obj_initializestringbuilder (&sb, 0x40);

		is_stored = (PBOOLEAN)r_mem_allocate (sizeof (BOOLEAN) * (SIZE_T)column_count);

		listview_parsehiddencolumns_ex (listview_id, column_count, is_stored, TRUE);

		for (INT i = 0; i < column_count; i++)
		{
			if (listview_iscolumnunused (listview_id, i))
				is_hidden[i] = is_stored[i];
		}

		r_mem_free (is_stored);

		is_first = TRUE;

		for (INT i = 0; i < column_count; i++)
		{
			if (!is_hidden[i] || i == placeholder_column || i == lockdown_column)
				continue;

			r_obj_appendstringbuilderformat (&sb, is_first ? L"%d" : L",%d", i);

			is_first = FALSE;
		}

		string = r_obj_finalstringbuilder (&sb);

		r_config_setstring (CFG_HIDDEN_COLUMNS, is_first ? LV_HIDDENCOLUMNS_NONE : string->buffer, config_name);

		r_obj_deletestringbuilder (&sb);
	}

	r_mem_free (is_hidden);

	// the hidden columns move behind the visible ones before a shown column gets its width back:
	// LVSCW_AUTOSIZE_USEHEADER stretches whichever column is last on screen
	if (is_now_hidden && column_index == placeholder_column)
		listview_movetoend (column_count, order, placeholder_column);

	listview_writeorder (listview_id, column_count, order);
	listview_applyorder (hwnd, listview_id, column_count, order);

	r_mem_free (order);

	if (is_now_hidden)
	{
		ListView_SetColumnWidth (hlistview, column_index, 0);
	}
	else
	{
		is_fixed = (PBOOLEAN)r_mem_allocate (sizeof (BOOLEAN) * (SIZE_T)column_count);
		fixed_widths = (PLONG)r_mem_allocate (sizeof (LONG) * (SIZE_T)column_count);

		listview_parsefixedwidths (listview_id, column_count, is_fixed, fixed_widths);

		if (is_fixed[column_index])
		{
			ListView_SetColumnWidth (hlistview, column_index, fixed_widths[column_index]);
		}
		else if (column_index == placeholder_column)
		{
			ListView_SetColumnWidth (hlistview, column_index, r_dc_getdpi (LV_PLACEHOLDER_WIDTH, r_dc_getwindowdpi (hwnd)));
		}
		else
		{
			ListView_SetColumnWidth (hlistview, column_index, LVSCW_AUTOSIZE_USEHEADER);
		}

		r_mem_free (is_fixed);
		r_mem_free (fixed_widths);
	}

	listview_resize (hwnd, listview_id);
}

VOID listview_savewidths (
	_In_ HWND hwnd,
	_In_ INT listview_id,
	_In_ INT changed_column
)
{
	WCHAR config_name[64];
	R_STRINGBUILDER sb;
	PR_STRING string;
	HWND hlistview;
	PBOOLEAN is_fixed;
	PLONG widths;
	INT column_count;
	BOOLEAN is_first;

	hlistview = GetDlgItem (hwnd, listview_id);

	if (!hlistview)
		return;

	column_count = r_listview_getcolumncount (hwnd, listview_id);

	if (column_count <= 0 || changed_column < 0 || changed_column >= column_count)
		return;

	is_fixed = (PBOOLEAN)r_mem_allocate (sizeof (BOOLEAN) * (SIZE_T)column_count);
	widths = (PLONG)r_mem_allocate (sizeof (LONG) * (SIZE_T)column_count);

	listview_parsefixedwidths (listview_id, column_count, is_fixed, widths);

	is_fixed[changed_column] = TRUE;
	widths[changed_column] = ListView_GetColumnWidth (hlistview, changed_column);

	r_str_printf (config_name, RTL_NUMBER_OF (config_name), CFG_SECTION_LISTVIEW_FORMAT, listview_id);

	r_obj_initializestringbuilder (&sb, 0x40);

	is_first = TRUE;

	for (INT i = 0; i < column_count; i++)
	{
		if (!is_fixed[i])
			continue;

		r_obj_appendstringbuilderformat (&sb, is_first ? L"%d:%d" : L",%d:%d", i, widths[i]);

		is_first = FALSE;
	}

	string = r_obj_finalstringbuilder (&sb);

	r_config_setstring (CFG_COLUMN_WIDTHS, string->buffer, config_name);

	r_obj_deletestringbuilder (&sb);

	r_mem_free (is_fixed);
	r_mem_free (widths);
}

_Success_ (return != INT_ERROR)
INT listview_findbyheader (
	_In_ HWND hwnd,
	_In_ HWND header
)
{
	PITEM_TAB_CONTEXT tab_context;
	INT tab_count;

	tab_count = r_tab_getitemcount (hwnd, IDC_TAB);

	for (INT tab_index = 0; tab_index < tab_count; tab_index++)
	{
		tab_context = listview_getcontext (hwnd, tab_index);

		if (!tab_context)
			continue;

		if (r_listview_getheader (hwnd, tab_context->listview_id) == header)
			return tab_context->listview_id;

		// "Separate" shows both lists of the custom rules tab, the context names only the one
		// with the focus
		if (userrules_islistview (tab_context->listview_id) && r_listview_getheader (hwnd, userrules_getotherlist (tab_context->listview_id)) == header)
			return userrules_getotherlist (tab_context->listview_id);
	}

	return INT_ERROR;
}

VOID listview_restorecolumns (
	_In_ HWND hwnd,
	_In_ INT listview_id
)
{
	HWND hlistview;
	PINT order;
	INT column_count, placeholder_column;

	hlistview = GetDlgItem (hwnd, listview_id);

	if (!hlistview)
		return;

	column_count = r_listview_getcolumncount (hwnd, listview_id);

	if (column_count <= 0)
		return;

	{
		PBOOLEAN is_fixed;
		PLONG widths;

		is_fixed = (PBOOLEAN)r_mem_allocate (sizeof (BOOLEAN) * (SIZE_T)column_count);
		widths = (PLONG)r_mem_allocate (sizeof (LONG) * (SIZE_T)column_count);

		listview_parsefixedwidths (listview_id, column_count, is_fixed, widths);

		// only fixed columns get their width here; the others get theirs from the
		// listview_resize call that follows tab creation/restore (see mainwnd.c)
		for (INT i = 0; i < column_count; i++)
		{
			if (is_fixed[i])
				ListView_SetColumnWidth (hlistview, i, (INT)widths[i]);
		}

		r_mem_free (is_fixed);
		r_mem_free (widths);
	}

	{
		PBOOLEAN is_hidden;

		is_hidden = (PBOOLEAN)r_mem_allocate (sizeof (BOOLEAN) * (SIZE_T)column_count);

		listview_parsehiddencolumns (listview_id, column_count, is_hidden);

		// applied after the fixed-width restore above so a column that is both fixed and
		// hidden still ends up at 0 width, not its stored fixed width
		for (INT i = 0; i < column_count; i++)
		{
			if (is_hidden[i])
				ListView_SetColumnWidth (hlistview, i, 0);
		}

		r_mem_free (is_hidden);
	}

	order = (PINT)r_mem_allocate (sizeof (INT) * (SIZE_T)column_count);

	listview_readorder (listview_id, column_count, order);

	placeholder_column = listview_getplaceholdercolumn (listview_id);

	if (placeholder_column != INT_ERROR && listview_iscolumnhidden (hwnd, listview_id, placeholder_column))
		listview_movetoend (column_count, order, placeholder_column);

	listview_applyorder (hwnd, listview_id, column_count, order);

	r_mem_free (order);
}

static BOOLEAN listview_isruletab (
	_In_ INT listview_id
)
{
	return (listview_id >= IDC_RULES_BLOCKLIST && listview_id <= IDC_RULES_CUSTOM);
}

// the caption margin of the Windows header (three edges on either side, see theme_header_drawitem)
// and a little air, so the caption gets no "..."
static LONG listview_gettightmargin (
	_In_ LONG dpi_value
)
{
	return r_dc_getsystemmetrics (SM_CXEDGE, dpi_value) * 6 + r_dc_getdpi (2, dpi_value);
}

LONG listview_getcaptiongap (
	_In_ HWND hwnd,
	_In_ INT listview_id,
	_In_ INT column_id,
	_In_ LONG dpi_value
)
{
	LVCOLUMNW lvc = {0};

	lvc.mask = LVCF_FMT;

	if (!r_wnd_sendmessage (hwnd, listview_id, LVM_GETCOLUMNW, (WPARAM)column_id, (LPARAM)&lvc))
		return 0;

	if ((lvc.fmt & LVCFMT_JUSTIFYMASK) != LVCFMT_RIGHT)
		return 0;

	// the same as theme_header_getgap
	return r_dc_getsystemmetrics (SM_CXSMICON, dpi_value) / 2;
}

static INT listview_getlastcolumn (
	_In_ HWND hlistview
)
{
	INT order[16];
	INT count;

	count = Header_GetItemCount (ListView_GetHeader (hlistview));

	if (count < 1 || count > RTL_NUMBER_OF (order) || !ListView_GetColumnOrderArray (hlistview, count, order))
		return -1;

	return order[count - 1];
}

static VOID listview_fitlastcolumn_ex (
	_In_ HWND hlistview,
	_In_ INT changing_column,
	_In_ INT changing_width,
	_In_ BOOLEAN is_narrower
)
{
	LVCOLUMNW lvc = {0};
	RECT rect;
	INT current;
	INT last;
	INT width;
	INT count;

	last = listview_getlastcolumn (hlistview);

	if (last < 0 || !GetClientRect (hlistview, &rect))
		return;

	count = Header_GetItemCount (ListView_GetHeader (hlistview));
	width = rect.right;

	for (INT i = 0; i < count; i++)
	{
		if (i == changing_column)
		{
			width -= changing_width;
		}
		else if (i != last)
		{
			width -= ListView_GetColumnWidth (hlistview, i);
		}
	}

	width = max (width, r_dc_getdpi (40, r_dc_getwindowdpi (hlistview)));
	current = ListView_GetColumnWidth (hlistview, last);

	if (is_narrower ? (current <= width) : (current == width))
		return;

	// LVM_SETCOLUMN, as LVM_SETCOLUMNWIDTH leaves a column of LVCFMT_FIXED_WIDTH as it is
	lvc.mask = LVCF_WIDTH;
	lvc.cx = width;

	ListView_SetColumn (hlistview, last, &lvc);
}

VOID listview_fitlastcolumn (
	_In_ HWND hlistview
)
{
	listview_fitlastcolumn_ex (hlistview, INT_ERROR, 0, FALSE);
}

// the notifications of the own header reach the listview before its dialog. A column that gets
// wider makes the last one narrower before it changes (HDN_ITEMCHANGING): done afterwards, the sum
// would stand over the edge for a moment and the horizontal scrollbar would stay
static LRESULT CALLBACK listview_fitlastcolumn_subclassproc (
	_In_ HWND hwnd,
	_In_ UINT msg,
	_In_ WPARAM wparam,
	_In_ LPARAM lparam,
	_In_ UINT_PTR subclass_id,
	_In_ DWORD_PTR ref_data
)
{
	LRESULT result;

	UNREFERENCED_PARAMETER (ref_data);

	switch (msg)
	{
		case WM_SIZE:
		{
			result = DefSubclassProc (hwnd, msg, wparam, lparam);

			listview_fitlastcolumn (hwnd);

			return result;
		}

		case WM_NOTIFY:
		{
			LPNMHEADERW lpnmh = (LPNMHEADERW)lparam;

			if (lpnmh->hdr.hwndFrom != ListView_GetHeader (hwnd))
				break;

			if (lpnmh->hdr.code == HDN_BEGINTRACKW || lpnmh->hdr.code == HDN_BEGINTRACKA || lpnmh->hdr.code == HDN_DIVIDERDBLCLICKW || lpnmh->hdr.code == HDN_DIVIDERDBLCLICKA)
			{
				if (lpnmh->iItem == listview_getlastcolumn (hwnd))
					return TRUE;

				break;
			}

			if (lpnmh->hdr.code == HDN_ITEMCHANGINGW || lpnmh->hdr.code == HDN_ITEMCHANGINGA)
			{
				if (lpnmh->pitem && (lpnmh->pitem->mask & HDI_WIDTH) && lpnmh->iItem != listview_getlastcolumn (hwnd))
					listview_fitlastcolumn_ex (hwnd, lpnmh->iItem, lpnmh->pitem->cxy, TRUE);

				break;
			}

			if (lpnmh->hdr.code == HDN_ITEMCHANGEDW || lpnmh->hdr.code == HDN_ITEMCHANGEDA)
			{
				result = DefSubclassProc (hwnd, msg, wparam, lparam);

				if (lpnmh->iItem != listview_getlastcolumn (hwnd))
					listview_fitlastcolumn (hwnd);

				return result;
			}

			break;
		}

		case WM_NCDESTROY:
		{
			RemoveWindowSubclass (hwnd, &listview_fitlastcolumn_subclassproc, subclass_id);
			break;
		}
	}

	return DefSubclassProc (hwnd, msg, wparam, lparam);
}

VOID listview_setfitlastcolumn (
	_In_ HWND hwnd,
	_In_ INT listview_id
)
{
	LVCOLUMNW lvc = {0};
	HWND hlistview;
	INT last;

	hlistview = GetDlgItem (hwnd, listview_id);

	if (!hlistview)
		return;

	last = listview_getlastcolumn (hlistview);

	if (last < 0)
		return;

	lvc.mask = LVCF_FMT;

	if (ListView_GetColumn (hlistview, last, &lvc))
	{
		lvc.fmt |= LVCFMT_FIXED_WIDTH;

		ListView_SetColumn (hlistview, last, &lvc);
	}

	SetWindowSubclass (hlistview, &listview_fitlastcolumn_subclassproc, 0, 0);

	listview_fitlastcolumn (hlistview);
}

static BOOLEAN listview_iswholecolumn (
	_In_ INT listview_id,
	_In_ INT column_id
)
{
	if (!listview_isruletab (listview_id))
		return FALSE;

	if (column_id == LV_COLUMN_RULES_PROTOCOL || column_id == LV_COLUMN_RULES_DIRECTION || column_id == LV_COLUMN_RULES_IPVERSION)
		return TRUE;

	return (listview_id == IDC_RULES_BLOCKLIST && column_id == LV_COLUMN_RULES_REMOTE);
}

static LONG listview_getcellwidth (
	_In_ HWND hwnd,
	_In_ INT listview_id,
	_In_ HDC hdc_listview,
	_In_ INT column_id
)
{
	PR_STRING string;
	LONG item_count, text_width;
	LONG width = 0;

	item_count = r_listview_getitemcount (hwnd, listview_id);

	for (INT i = 0; i < item_count; i++)
	{
		string = r_listview_getitemtext (hwnd, listview_id, i, column_id);

		if (!string)
			continue;

		text_width = r_dc_getfontwidth (hdc_listview, &string->sr, NULL);

		r_obj_dereference (string);

		width = max (width, text_width);
	}

	return width;
}

static LONG listview_getdatewidth (
	_In_ HDC hdc_listview
)
{
	PR_STRING string;
	LONG width = 0;

	// 2026-12-28 22:58:58 UTC: two digits in day, month and hour in every time zone near it
	string = r_format_unixtime (1798498738, FDTF_SHORTDATE | FDTF_LONGTIME);

	if (string)
	{
		width = r_dc_getfontwidth (hdc_listview, &string->sr, NULL);

		r_obj_dereference (string);
	}

	return width;
}

static LONG listview_getpathcolumn (
	_In_ INT listview_id
)
{
	switch (listview_id)
	{
		case IDC_APPS_PROGRAM:
			return LV_COLUMN_APPS_FOLDER;

		case IDC_RULES_BLOCKLIST:
			return LV_COLUMN_RULES_LOCAL;

		case IDC_AUTORULES:
			return LV_COLUMN_AUTORULES_PATTERN;
	}

	return INT_ERROR;
}

static BOOLEAN listview_islongcolumn (
	_In_ INT listview_id,
	_In_ INT column_id
)
{
	if (!listview_isruletab (listview_id))
		return FALSE;

	return (column_id == LV_COLUMN_RULES_APPS || column_id == LV_COLUMN_RULES_REMOTE || column_id == LV_COLUMN_RULES_LOCAL);
}

// A hidden column stays at 0. is_sized marks the columns a resize sets: all
// but the dragged and hidden ones, and the rest column.
static BOOLEAN listview_getrow (
	_In_ HWND hwnd,
	_In_ INT listview_id,
	_Out_ PLONG column_count_ptr,
	_Out_ PLISTWIDTH_COLUMN* columns_ptr,
	_Out_ PBOOLEAN* is_sized_ptr,
	_Out_ PLONG rest_column_ptr
)
{
	HDC hdc_listview = NULL, hdc_header = NULL;
	HWND header = NULL, hlistview;
	PR_STRING string;
	PLISTWIDTH_COLUMN columns = NULL;
	PBOOLEAN is_fixed = NULL, is_hidden = NULL, is_sized = NULL;
	PLONG fixed_widths = NULL;
	LONG column_count, item_count, dpi_value, max_width, icon_size, spacing, tight_margin;
	LONG caption_width, header_width, least_width, width, column_max, column_extra, text_width;
	LONG rest_column;
	INT placeholder_column;
	BOOLEAN has_checkboxes;
	BOOLEAN is_success = FALSE;

	*column_count_ptr = 0;
	*columns_ptr = NULL;
	*is_sized_ptr = NULL;
	*rest_column_ptr = INT_ERROR;

	hlistview = GetDlgItem (hwnd, listview_id);

	if (!hlistview)
		return FALSE;

	column_count = r_listview_getcolumncount (hwnd, listview_id);

	if (column_count <= 0)
		return FALSE;

	is_fixed = (PBOOLEAN)r_mem_allocate (sizeof (BOOLEAN) * (SIZE_T)column_count);
	is_hidden = (PBOOLEAN)r_mem_allocate (sizeof (BOOLEAN) * (SIZE_T)column_count);
	is_sized = (PBOOLEAN)r_mem_allocate (sizeof (BOOLEAN) * (SIZE_T)column_count);
	fixed_widths = (PLONG)r_mem_allocate (sizeof (LONG) * (SIZE_T)column_count);
	columns = (PLISTWIDTH_COLUMN)r_mem_allocate (sizeof (LISTWIDTH_COLUMN) * (SIZE_T)column_count);

	RtlZeroMemory (is_fixed, sizeof (BOOLEAN) * (SIZE_T)column_count);
	RtlZeroMemory (is_sized, sizeof (BOOLEAN) * (SIZE_T)column_count);
	RtlZeroMemory (fixed_widths, sizeof (LONG) * (SIZE_T)column_count);
	RtlZeroMemory (columns, sizeof (LISTWIDTH_COLUMN) * (SIZE_T)column_count);

	listview_parsefixedwidths (listview_id, column_count, is_fixed, fixed_widths);

	listview_parsehiddencolumns (listview_id, column_count, is_hidden);

	for (LONG i = 0; i < column_count; i++)
	{
		if (is_hidden[i])
		{
			is_fixed[i] = TRUE;
			fixed_widths[i] = 0;
		}
	}

	placeholder_column = listview_getplaceholdercolumn (listview_id);
	rest_column = listwidth_getrestcolumn (column_count, listview_getpathcolumn (listview_id), is_fixed, is_hidden, placeholder_column);

	hdc_listview = GetDC (hlistview);
	header = r_listview_getheader (hwnd, listview_id);

	if (!hdc_listview || !header)
		goto CleanupExit;

	hdc_header = GetDC (header);

	if (!hdc_header)
		goto CleanupExit;

	r_dc_fixfont (hdc_listview, hwnd, listview_id);
	r_dc_fixfont (hdc_header, header, 0);

	dpi_value = r_dc_getwindowdpi (hwnd);
	max_width = r_dc_getdpi (LV_AUTOSIZE_MAX, dpi_value);
	icon_size = r_dc_getsystemmetrics (SM_CXSMICON, dpi_value);
	// room around a cell's text: the list draws only a few pixels of margin on either side
	spacing = icon_size + icon_size / 2;
	tight_margin = listview_gettightmargin (dpi_value);
	has_checkboxes = (r_listview_getstyle_ex (hwnd, listview_id) & LVS_EX_CHECKBOXES) != 0;
	item_count = r_listview_getitemcount (hwnd, listview_id);

	for (LONG i = 0; i < column_count; i++)
	{
		if (is_fixed[i])
		{
			// every visible column dragged: the rest still fills the gap
			is_sized[i] = (i == rest_column && !is_hidden[i]);

			columns[i].wanted = columns[i].whole = columns[i].header = columns[i].least = fixed_widths[i];

			continue;
		}

		is_sized[i] = TRUE;

		if (i == placeholder_column)
		{
			columns[i].wanted = columns[i].whole = columns[i].header = columns[i].least = r_dc_getdpi (LV_PLACEHOLDER_WIDTH, dpi_value);

			continue;
		}

		string = r_listview_getcolumntext (hwnd, listview_id, i);
		caption_width = 0;

		if (string)
		{
			caption_width = r_dc_getfontwidth (hdc_header, &string->sr, NULL);

			r_obj_dereference (string);
		}

		header_width = caption_width + spacing;
		least_width = caption_width + tight_margin + listview_getcaptiongap (hwnd, listview_id, i, dpi_value);
		width = header_width;

		column_max = listview_isruletab (listview_id) ? r_dc_getdpi (LV_RULES_AUTOSIZE_MAX, dpi_value) : max_width;
		column_extra = 0;

		if (i == 0)
		{
			column_max = MAXLONG;
			column_extra = has_checkboxes ? 2 * icon_size : icon_size;

			if (userrules_islistview (listview_id))
				column_extra += icon_size + icon_size / 4;
		}

		if (listview_id == IDC_APPS_TRUSTED)
		{
			text_width = trusted_getvaluewidth (hdc_listview, i);

			if (text_width)
			{
				column_max = MAXLONG;
				width = max (width, text_width + spacing);
			}
		}

		// rows come and go without a resize, so the widths come from the widest possible value
		if (listview_id == IDC_NETWORK && i != LV_COLUMN_NETWORK_NAME)
		{
			text_width = netmon_getvaluewidth (hdc_listview, i);

			if (text_width && (i == LV_COLUMN_NETWORK_LOCALADDRESS || i == LV_COLUMN_NETWORK_REMOTEADDRESS || i == LV_COLUMN_NETWORK_LOCALPORT || i == LV_COLUMN_NETWORK_REMOTEPORT))
			{
				width = max (least_width, text_width + tight_margin);
			}
			else if (text_width)
			{
				width = max (width, text_width + spacing);
			}
			else
			{
				width = max (width, max_width);
			}

			column_max = width;
		}

		if ((listview_id >= IDC_APPS_PROGRAM && listview_id <= IDC_APPS_UWP) && (i == LV_COLUMN_APPS_TIMESTAMP || i == LV_COLUMN_APPS_LASTCONNECT))
		{
			text_width = listview_getdatewidth (hdc_listview);

			if (text_width)
			{
				width = max (width, text_width + spacing);
				column_max = width;
			}
		}

		column_max = max (column_max, width);

		if (width >= column_max)
		{
			width = column_max;
		}
		else
		{
			for (INT j = 0; j < item_count; j++)
			{
				string = r_listview_getitemtext (hwnd, listview_id, j, i);

				if (!string)
					continue;

				text_width = r_dc_getfontwidth (hdc_listview, &string->sr, NULL);

				r_obj_dereference (string);

				if (!text_width)
					continue;

				text_width += spacing + column_extra;

				if (text_width >= column_max)
				{
					width = column_max;
					break;
				}

				width = max (width, text_width);
			}
		}

		if (i == 0)
		{
			header_width = width;
			least_width = width;
		}
		else if (listview_iswholecolumn (listview_id, i))
		{
			text_width = listview_getcellwidth (hwnd, listview_id, hdc_listview, i) + tight_margin;

			width = max (width, text_width);
			header_width = max (header_width, text_width);
			least_width = max (least_width, text_width);
		}

		if (i == rest_column)
			width = max ((i == 0) ? width : header_width, max_width);

		columns[i].wanted = width;
		columns[i].header = max (header_width, least_width);
		columns[i].whole = columns[i].header;
		columns[i].least = least_width;

		if (listview_islongcolumn (listview_id, i))
		{
			text_width = (i == LV_COLUMN_RULES_APPS) ? width - spacing + tight_margin : min (width, max_width);

			columns[i].whole = max (columns[i].header, text_width);
		}
	}

	is_success = TRUE;

CleanupExit:

	if (hdc_listview)
		ReleaseDC (hlistview, hdc_listview);

	if (hdc_header)
		ReleaseDC (header, hdc_header);

	r_mem_free (is_fixed);
	r_mem_free (is_hidden);
	r_mem_free (fixed_widths);

	if (!is_success)
	{
		r_mem_free (columns);
		r_mem_free (is_sized);

		return FALSE;
	}

	*column_count_ptr = column_count;
	*columns_ptr = columns;
	*is_sized_ptr = is_sized;
	*rest_column_ptr = rest_column;

	return TRUE;
}

LONG listview_getminrowwidth (
	_In_ HWND hwnd,
	_In_ INT listview_id
)
{
	PLISTWIDTH_COLUMN columns;
	PBOOLEAN is_sized;
	LONG column_count, rest_column;
	LONG column_width, max_width;
	LONG row_width = 0;

	if (!listview_isruletab (listview_id) && listview_id != IDC_APPS_PROGRAM && listview_id != IDC_APPS_SERVICE && listview_id != IDC_APPS_UWP && listview_id != IDC_NETWORK)
		return 0;

	if (!listview_getrow (hwnd, listview_id, &column_count, &columns, &is_sized, &rest_column))
		return 0;

	max_width = r_dc_getdpi (LV_AUTOSIZE_MAX, r_dc_getwindowdpi (hwnd));

	for (LONG i = 0; i < column_count; i++)
	{
		column_width = columns[i].wanted;

		if (listview_islongcolumn (listview_id, i))
			column_width = min (column_width, max (columns[i].header, max_width));

		row_width += column_width;
	}

	r_mem_free (columns);
	r_mem_free (is_sized);

	return row_width;
}

VOID listview_resize (
	_In_ HWND hwnd,
	_In_ INT listview_id
)
{
	PLISTWIDTH_COLUMN columns;
	PBOOLEAN is_sized;
	PLONG widths;
	HWND hlistview;
	LONG column_count, rest_column, total_width;

	if (!listview_getrow (hwnd, listview_id, &column_count, &columns, &is_sized, &rest_column))
		return;

	hlistview = GetDlgItem (hwnd, listview_id);
	total_width = r_ctrl_getwidth (hwnd, listview_id);

	// "Active connections" gets its rows without a resize (netmon_printlistviewtable): the
	// room of a vertical scrollbar stays free, so its coming does not push the row past the edge
	if (listview_id == IDC_NETWORK && hlistview && !(GetWindowLongPtrW (hlistview, GWL_STYLE) & WS_VSCROLL))
		total_width -= r_dc_getsystemmetrics (SM_CXVSCROLL, r_dc_getwindowdpi (hwnd));

	widths = (PLONG)r_mem_allocate (sizeof (LONG) * (SIZE_T)column_count);

	listwidth_distribute (column_count, columns, rest_column, total_width, widths);

	for (LONG i = 0; i < column_count; i++)
	{
		if (is_sized[i])
			r_listview_setcolumn (hwnd, listview_id, i, NULL, widths[i]);
	}

	r_mem_free (widths);
	r_mem_free (columns);
	r_mem_free (is_sized);
}

VOID listview_setfont (
	_In_ HWND hwnd,
	_In_ INT listview_id
)
{
	if (config.hfont)
		r_ctrl_setfont (hwnd, listview_id, config.hfont);
}

VOID listview_setview (
	_In_ HWND hwnd,
	_In_ INT listview_id
)
{
	HIMAGELIST himg = NULL;
	LONG icons_size;
	BOOLEAN is_mainview;

	is_mainview = (listview_id >= IDC_APPS_PROGRAM && listview_id <= IDC_RULES_CUSTOM) || listview_id == IDC_AUTORULES;

	icons_size = is_mainview ? imagelists_geticonsize () : SHIL_SMALL;

	if (userrules_islistview (listview_id))
	{
		himg = imagelists_getuserrules (icons_size);
	}
	else if ((listview_id >= IDC_RULES_BLOCKLIST && listview_id <= IDC_RULES_SYSTEM) || listview_id == IDC_APP_RULES_ID)
	{
		if (icons_size == ICON_SIZE_MEDIUM)
		{
			himg = config.himg_rules_medium;
		}
		else
		{
			himg = (icons_size == SHIL_SMALL || icons_size == SHIL_SYSSMALL) ? config.himg_rules_small : config.himg_rules_large;
		}
	}
	else if (icons_size == ICON_SIZE_MEDIUM)
	{
		himg = config.himg_apps_medium;
	}
	else
	{
		r_imagelist_getsystem (icons_size, &himg);
	}

	if (himg)
		r_listview_setimagelist (hwnd, listview_id, himg);

	r_listview_setview (hwnd, listview_id, LV_VIEW_DETAILS);
}

INT CALLBACK listview_compare_callback (
	_In_ LPARAM lparam1,
	_In_ LPARAM lparam2,
	_In_ LPARAM lparam
)
{
	PR_STRING item_text_1, item_text_2;
	PITEM_APP ptr_app1, ptr_app2;
	PITEM_LOG ptr_log1, ptr_log2;
	PITEM_NETWORK ptr_network1, ptr_network2;
	WCHAR section_name[0x80];
	HWND hwnd;
	LONG64 timestamp1 = 0, timestamp2 = 0;
	LONG64 value1 = 0, value2 = 0;
	ULONG context1, context2;
	LONG column_id;
	INT item_id1, item_id2, listview_id, result = 0;
	LONG name_result = 0;
	BOOLEAN is_checked1, is_checked2, is_descend, is_namedirected;

	hwnd = GetParent ((HWND)lparam);

	if (!hwnd)
		return 0;

	listview_id = GetDlgCtrlID ((HWND)lparam);

	if (!listview_id)
		return 0;

	item_id1 = (INT)(INT_PTR)lparam1;
	item_id2 = (INT)(INT_PTR)lparam2;

	r_str_printf (section_name, RTL_NUMBER_OF (section_name), CFG_SECTION_LISTVIEW_FORMAT, listview_id);

	is_descend = r_config_getboolean (CFG_SORT_IS_DESCENDING, FALSE, section_name);
	column_id = r_config_getlong (CFG_SORT_COLUMN, 0, section_name);

	if ((r_listview_getstyle_ex (hwnd, listview_id) & LVS_EX_CHECKBOXES) != 0)
	{
		is_checked1 = r_listview_isitemchecked (hwnd, listview_id, item_id1);
		is_checked2 = r_listview_isitemchecked (hwnd, listview_id, item_id2);

		if (is_checked1 != is_checked2)
		{
			if (is_checked1 && !is_checked2)
			{
				result = is_descend ? 1 : -1;
			}
			else if (!is_checked1 && is_checked2)
			{
				result = is_descend ? -1 : 1;
			}
		}
	}

	context1 = (ULONG)listview_getitemcontext (hwnd, listview_id, item_id1);
	context2 = (ULONG)listview_getitemcontext (hwnd, listview_id, item_id2);

	if (!result)
	{
		if ((listview_id >= IDC_APPS_PROGRAM && listview_id <= IDC_APPS_UWP) && column_id == LV_COLUMN_APPS_TIMESTAMP)
		{
			if (rulesfile_getappinfobyhash_timestamp (context1, &timestamp1) &&
				rulesfile_getappinfobyhash_timestamp (context2, &timestamp2))
			{
				if (timestamp1 < timestamp2)
				{
					result = -1;
				}
				else if (timestamp1 > timestamp2)
				{
					result = 1;
				}
			}
		}
		else if ((listview_id >= IDC_APPS_PROGRAM && listview_id <= IDC_APPS_UWP) && column_id == LV_COLUMN_APPS_LASTCONNECT)
		{
			if (rulesfile_getappinfobyhash_lastconnect (context1, &timestamp1) &&
				rulesfile_getappinfobyhash_lastconnect (context2, &timestamp2))
			{
				if (timestamp1 < timestamp2)
				{
					result = -1;
				}
				else if (timestamp1 > timestamp2)
				{
					result = 1;
				}
			}
		}
		else if (listview_id == IDC_APPS_SERVICE && column_id == LV_COLUMN_APPS_STARTTYPE)
		{
			ptr_app1 = rulesfile_getappitem (context1);
			ptr_app2 = rulesfile_getappitem (context2);

			if (ptr_app1 && ptr_app2)
			{
				if (ptr_app1->service_starttype < ptr_app2->service_starttype)
				{
					result = -1;
				}
				else if (ptr_app1->service_starttype > ptr_app2->service_starttype)
				{
					result = 1;
				}
			}

			if (ptr_app1)
				r_obj_dereference (ptr_app1);

			if (ptr_app2)
				r_obj_dereference (ptr_app2);
		}
		else if ((listview_id >= IDC_APPS_PROGRAM && listview_id <= IDC_APPS_UWP) && column_id == listview_getlockdowncolumn (listview_id))
		{
			ptr_app1 = rulesfile_getappitem (context1);
			ptr_app2 = rulesfile_getappitem (context2);

			if (ptr_app1 && ptr_app2 && ptr_app1->is_lockdownallowed != ptr_app2->is_lockdownallowed)
				result = ptr_app1->is_lockdownallowed ? -1 : 1;

			if (ptr_app1)
				r_obj_dereference (ptr_app1);

			if (ptr_app2)
				r_obj_dereference (ptr_app2);
		}
		else if (listview_id == IDC_LOG && column_id == LV_COLUMN_LOG_TIMESTAMP)
		{
			ptr_log1 = rulesfile_getlogitem (context1);
			ptr_log2 = rulesfile_getlogitem (context2);

			if (ptr_log1 && ptr_log2)
			{
				if (ptr_log1->timestamp < ptr_log2->timestamp)
				{
					result = -1;
				}
				else if (ptr_log1->timestamp > ptr_log2->timestamp)
				{
					result = 1;
				}
			}

			if (ptr_log1)
				r_obj_dereference (ptr_log1);

			if (ptr_log2)
				r_obj_dereference (ptr_log2);
		}
		else if (listview_id == IDC_NETWORK && column_id >= LV_COLUMN_NETWORK_DOWNLOADSPEED && column_id <= LV_COLUMN_NETWORK_UPLOADSPEED)
		{
			ptr_network1 = netmon_getitem (context1);
			ptr_network2 = netmon_getitem (context2);

			if (ptr_network1 && ptr_network2)
			{
				if (column_id == LV_COLUMN_NETWORK_DOWNLOADSPEED)
				{
					value1 = _InterlockedCompareExchange64 (&ptr_network1->download_speed, 0, 0);
					value2 = _InterlockedCompareExchange64 (&ptr_network2->download_speed, 0, 0);
				}
				else
				{
					value1 = _InterlockedCompareExchange64 (&ptr_network1->upload_speed, 0, 0);
					value2 = _InterlockedCompareExchange64 (&ptr_network2->upload_speed, 0, 0);
				}

				if (value1 < value2)
					result = -1;
				else if (value1 > value2)
					result = 1;
			}

			if (ptr_network1)
				r_obj_dereference (ptr_network1);

			if (ptr_network2)
				r_obj_dereference (ptr_network2);
		}
	}

	if (!result)
	{
		item_text_1 = r_listview_getitemtext (hwnd, listview_id, item_id1, column_id);
		item_text_2 = r_listview_getitemtext (hwnd, listview_id, item_id2, column_id);

		result = listsort_comparetext (item_text_1 ? item_text_1->buffer : NULL, item_text_2 ? item_text_2->buffer : NULL);

		if (item_text_1)
			r_obj_dereference (item_text_1);

		if (item_text_2)
			r_obj_dereference (item_text_2);
	}

	if (!result && column_id != LV_COLUMN_NAME)
	{
		item_text_1 = r_listview_getitemtext (hwnd, listview_id, item_id1, LV_COLUMN_NAME);
		item_text_2 = r_listview_getitemtext (hwnd, listview_id, item_id2, LV_COLUMN_NAME);

		name_result = listsort_comparetext (item_text_1 ? item_text_1->buffer : NULL, item_text_2 ? item_text_2->buffer : NULL);

		if (item_text_1)
			r_obj_dereference (item_text_1);

		if (item_text_2)
			r_obj_dereference (item_text_2);
	}

	// the names of the log start with the arrival number, so events of the same second follow
	// the direction of the time column
	is_namedirected = (listview_id == IDC_LOG && column_id == LV_COLUMN_LOG_TIMESTAMP);

	return listsort_compare (result, name_result, context1, context2, is_descend, is_namedirected);
}

VOID listview_refreshhosts (
	_In_ HWND hwnd,
	_In_ INT listview_id
)
{
	WCHAR section[0x80];
	LONG column_id;

	if (!r_obj_isstringempty (config.search_string))
		search_applyfilter (hwnd, listview_id, config.search_string);

	r_str_printf (section, RTL_NUMBER_OF (section), CFG_SECTION_LISTVIEW_FORMAT, listview_id);
	column_id = r_config_getlong (CFG_SORT_COLUMN, 0, section);

	if ((listview_id == IDC_NETWORK && (column_id == LV_COLUMN_NETWORK_LOCALHOST || column_id == LV_COLUMN_NETWORK_REMOTEHOST)) ||
		(listview_id == IDC_LOG && (column_id == LV_COLUMN_LOG_LOCALHOST || column_id == LV_COLUMN_LOG_REMOTEHOST)))
		listview_sort (hwnd, listview_id, column_id, FALSE);

	if (r_wnd_isvisible (hwnd, FALSE))
		r_listview_redraw (hwnd, listview_id);
}

VOID listview_sort (
	_In_ HWND hwnd,
	_In_ INT listview_id,
	_In_ LONG column_id,
	_In_ BOOLEAN is_notifycode
)
{
	WCHAR config_name[0x80];
	HWND hlistview;
	LONG stored_column_id;
	INT column_count;
	BOOLEAN is_descend, is_fromconfig;

	hlistview = GetDlgItem (hwnd, listview_id);

	if (!hlistview || (r_wnd_getstyle (hlistview, GWL_STYLE) & (LVS_NOSORTHEADER | LVS_OWNERDATA)) != 0)
		return;

	column_count = r_listview_getcolumncount (hwnd, listview_id);

	if (!column_count)
		return;

	if (is_notifycode && column_id == listview_getplaceholdercolumn (listview_id))
		return;

	r_str_printf (config_name, RTL_NUMBER_OF (config_name), CFG_SECTION_LISTVIEW_FORMAT, listview_id);

	is_descend = r_config_getboolean (CFG_SORT_IS_DESCENDING, FALSE, config_name);

	if (is_notifycode)
		is_descend = !is_descend;

	is_fromconfig = (column_id == INT_ERROR);

	if (is_fromconfig)
		column_id = r_config_getlong (CFG_SORT_COLUMN, 0, config_name);

	stored_column_id = column_id;

	column_id = r_calc_clamp (column_id, 0, column_count - 1);

	if (is_notifycode)
	{
		r_config_setboolean (CFG_SORT_IS_DESCENDING, is_descend, config_name);
		r_config_setlong (CFG_SORT_COLUMN, column_id, config_name);
	}
	else if (is_fromconfig && column_id != stored_column_id)
	{
		// listview_compare_callback reads the raw config value: write the clamped column back
		r_config_setlong (CFG_SORT_COLUMN, column_id, config_name);
	}

	for (INT i = 0; i < column_count; i++)
	{
		r_listview_setcolumnsortindex (hwnd, listview_id, i, 0);
	}

	r_listview_setcolumnsortindex (hwnd, listview_id, column_id, is_descend ? -1 : 1);

	r_listview_sort (hwnd, listview_id, &listview_compare_callback, (WPARAM)hlistview);
}
