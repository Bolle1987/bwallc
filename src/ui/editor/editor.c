// Copyright (c) 2027 Bolle - https://github.com/Bolle1987
// simplewall: Copyright (c) 2016-2026 Henry++

#include "lib/routine.h"
#include "core/apptimer.h"
#include "ui/editor/editor.h"
#include "ui/editor/row_batch.h"
#include "res/resource.h"
#include "app/app_frame.h"
#include "app/messagebox.h"
#include "app/messages.h"
#include "core/appinfo.h"
#include "core/autorule.h"
#include "core/config_keys.h"
#include "core/model.h"
#include "core/ruleparse.h"
#include "core/rules_xml.h"
#include "core/rulesfile.h"
#include "core/state.h"
#include "core/verify.h"
#include "wfp/wfp.h"
#include "ui/colors.h"
#include "ui/ctrlhelpers.h"
#include "ui/editor/autoruleui.h"
#include "ui/help.h"
#include "ui/icons.h"
#include "ui/listview.h"
#include "ui/listsort.h"
#include "ui/listview_text.h"
#include "ui/options/options_blocklist.h"
#include "ui/options/options_scroll.h"
#include "ui/remoteguard.h"
#include "ui/search.h"
#include "ui/theme/theme.h"
#include "ui/tooltips.h"

#define EDITOR_APPS_TIMER 1
#define SZ_PROTOCOL_UNKNOWN L"<unknown protocol>"

_Ret_maybenull_
// one editor at a time: the main window stays usable, and a second editor would nest its modal
// loop inside the first, whose save would then wait until the second one closed
static HWND s_editor_hwnd = NULL;

BOOLEAN editor_isopen ()
{
	return s_editor_hwnd && IsWindow (s_editor_hwnd);
}

static BOOLEAN editor_activateopen ()
{
	FLASHWINFO flash = {0};

	if (!editor_isopen ())
		return FALSE;

	if (IsIconic (s_editor_hwnd))
		ShowWindow (s_editor_hwnd, SW_RESTORE);

	SetForegroundWindow (s_editor_hwnd);

	flash.cbSize = sizeof (flash);
	flash.hwnd = s_editor_hwnd;
	flash.dwFlags = FLASHW_CAPTION;
	flash.uCount = 3;

	FlashWindowEx (&flash);

	return TRUE;
}

static ULONG editor_openframe (
	_In_opt_ HWND hwnd,
	_In_ PEDITOR_CONTEXT context
)
{
	INT_PTR result;

	result = r_wnd_createmodalwindow (r_sys_getimagebase (), MAKEINTRESOURCE (IDD_EDITOR), hwnd, &editor_dlgproc, context);

	return (result == EDITOR_KIND_CONNECTION || result == EDITOR_KIND_APP) ? (ULONG)result : 0;
}

PEDITOR_CONTEXT editor_createwindow (
	_In_opt_ HWND hwnd,
	_In_ PVOID lparam,
	_In_ INT page_id,
	_In_ BOOLEAN is_settorules
)
{
	PEDITOR_CONTEXT context;

	if (editor_activateopen ())
		return NULL;

	context = (PEDITOR_CONTEXT)r_mem_allocate (sizeof (EDITOR_CONTEXT));

	if (is_settorules)
	{
		context->ptr_rule = (PITEM_RULE)lparam;
		context->kinds = EDITOR_KIND_CONNECTION;
	}
	else
	{
		context->ptr_app = (PITEM_APP)lparam;
		r_queuedlock_acquireshared (&lock_apps);
		context->original_hash = r_obj_referencesafe (context->ptr_app->hash);
		apptimer_snapshot (context->ptr_app, &context->original_enabled, &context->original_timer, &context->original_filechanged);
		r_queuedlock_releaseshared (&lock_apps);
	}

	context->kind = EDITOR_KIND_CONNECTION;
	context->page_id = page_id;
	context->is_settorules = is_settorules;

	if (editor_openframe (hwnd, context) == EDITOR_KIND_CONNECTION)
		return context;

	editor_deletewindow (context);

	return NULL;
}

PITEM_RULE editor_createemptyrule ()
{
	PITEM_RULE ptr_rule;

	ptr_rule = rulesfile_addrule (NULL, NULL, NULL, FWP_DIRECTION_OUTBOUND, FWP_ACTION_PERMIT, 0, 0);

	r_obj_movereference ((PVOID_PTR)&ptr_rule->name, r_obj_createstring (L""));

	rulesfile_ruleenable (ptr_rule, TRUE, FALSE);

	return ptr_rule;
}

static ULONG editor_getruleapp (
	_In_ PITEM_RULE ptr_rule
)
{
	ULONG_PTR enum_key = 0;
	ULONG hash_code;

	if (!ptr_rule->apps)
		return 0;

	while (r_obj_enumhashtable (ptr_rule->apps, NULL, &hash_code, &enum_key))
	{
		if (autoruleui_iscreatable ((ULONG)hash_code))
			return (ULONG)hash_code;
	}

	return 0;
}

// a reload of the blocklists replaces their rules while the editor is open: the new one of the same source
_Ret_maybenull_
static PITEM_RULE editor_getlistedrule_locked (
	_In_ PITEM_RULE ptr_rule
)
{
	PITEM_RULE ptr_other;
	PITEM_RULE ptr_found = NULL;

	for (ULONG_PTR i = 0; i < r_obj_getlistsize (g_rules_list); i++)
	{
		ptr_other = (PITEM_RULE)r_obj_getlistitem (g_rules_list, i);

		if (ptr_other == ptr_rule)
			return ptr_rule;

		if (!ptr_other || ptr_rule->type != DATA_RULE_BLOCKLIST || ptr_other->type != DATA_RULE_BLOCKLIST || !ptr_rule->zone || !ptr_other->zone)
			continue;

		if (r_str_isequal (&ptr_other->zone->sr, &ptr_rule->zone->sr, TRUE))
			ptr_found = ptr_other;
	}

	return ptr_found;
}

static BOOLEAN editor_isrulelisted (
	_In_ PITEM_RULE ptr_rule
)
{
	BOOLEAN is_listed;

	r_queuedlock_acquireshared (&lock_rules);

	is_listed = (editor_getlistedrule_locked (ptr_rule) != NULL);

	r_queuedlock_releaseshared (&lock_rules);

	return is_listed;
}

_Ret_maybenull_
static PITEM_RULE editor_savetolistedrule (
	_In_ PITEM_RULE ptr_rule
)
{
	PITEM_RULE ptr_listed;

	r_queuedlock_acquireexclusive (&lock_rules);

	ptr_listed = editor_getlistedrule_locked (ptr_rule);

	if (ptr_listed && ptr_listed != ptr_rule)
	{
		ptr_listed->is_enabled = ptr_rule->is_enabled;

		r_obj_movereference ((PVOID_PTR)&ptr_listed->apps, r_obj_reference (ptr_rule->apps));
		r_obj_movereference ((PVOID_PTR)&ptr_listed->apps_unresolved, r_obj_referencesafe (ptr_rule->apps_unresolved));
	}

	if (ptr_listed)
		r_obj_reference (ptr_listed);

	r_queuedlock_releaseexclusive (&lock_rules);

	return ptr_listed;
}

static VOID editor_addnewrule (
	_In_ PITEM_RULE ptr_rule
)
{
	HWND hmain;
	PR_LIST rules;
	ULONG_PTR rule_idx;
	ULONG_PTR enum_key = 0;
	ULONG hash_code;
	BOOLEAN is_installed;

	r_queuedlock_acquireexclusive (&lock_rules);
	r_obj_addlistitem (g_rules_list, r_obj_reference (ptr_rule), &rule_idx);
	r_queuedlock_releaseexclusive (&lock_rules);

	if (rule_idx == SIZE_MAX)
		return;

	rules = r_obj_createlist (1, NULL);

	r_obj_addlistitem (rules, ptr_rule, NULL);

	is_installed = wfp_isfiltersinstalled ();

	// only a listed rule gets filters
	if (is_installed)
		wfp_createrulefilters (wfp_getenginehandle (), rules, DBG_ARG, FALSE);

	hmain = app_frame_gethwnd ();

	if (!hmain)
	{
		r_obj_dereference (rules);

		return;
	}

	listview_addruleitem (hmain, ptr_rule, rule_idx, TRUE);

	if (ptr_rule->apps)
	{
		while (r_obj_enumhashtable (ptr_rule->apps, NULL, &hash_code, &enum_key))
			listview_updateitemby_param (hmain, (ULONG)hash_code, TRUE);
	}

	listview_updateby_id (hmain, DATA_LISTVIEW_CURRENT, PR_UPDATE_TYPE);

	if (is_installed)
		remoteguard_checkrules (hmain, rules);

	r_obj_dereference (rules);

	rulesfile_save (hmain);
}

ULONG editor_newrule (
	_In_ HWND hwnd,
	_In_opt_ PITEM_RULE ptr_rule,
	_In_ ULONG app_hash,
	_In_ BOOLEAN is_autorule
)
{
	PEDITOR_CONTEXT context;
	ULONG result;

	if (editor_activateopen ())
		return 0;

	context = (PEDITOR_CONTEXT)r_mem_allocate (sizeof (EDITOR_CONTEXT));

	context->ptr_rule = ptr_rule ? r_obj_reference (ptr_rule) : editor_createemptyrule ();

	if (app_hash && !autoruleui_iscreatable (app_hash))
		app_hash = 0;

	if (!app_hash)
		app_hash = editor_getruleapp (context->ptr_rule);

	context->autorule = autoruleui_createcontext (NULL, app_hash);

	context->kinds = EDITOR_KIND_CONNECTION | EDITOR_KIND_APP;
	context->kind = is_autorule ? EDITOR_KIND_APP : EDITOR_KIND_CONNECTION;
	context->is_settorules = TRUE;
	context->is_newrule = TRUE;

	result = editor_openframe (hwnd, context);

	if (context->autorule)
		autoruleui_destroycontext (hwnd, context->autorule, result == EDITOR_KIND_APP);

	if (result == EDITOR_KIND_CONNECTION)
		editor_addnewrule (context->ptr_rule);

	r_obj_dereference (context->ptr_rule);

	editor_deletewindow (context);

	return result;
}

VOID editor_editautorule (
	_In_ HWND hwnd,
	_In_ PITEM_AUTORULE ptr_rule,
	_In_ BOOLEAN repair_hash
)
{
	PEDITOR_CONTEXT context;
	ULONG result;

	if (editor_activateopen ())
		return;

	context = (PEDITOR_CONTEXT)r_mem_allocate (sizeof (EDITOR_CONTEXT));

	context->autorule = autoruleui_createcontext (ptr_rule, 0);
	context->page_id = repair_hash ? AUTORULE_TAB_HASH : AUTORULE_TAB_GENERAL;

	context->kinds = EDITOR_KIND_APP;
	context->kind = EDITOR_KIND_APP;
	context->is_settorules = TRUE;

	result = editor_openframe (hwnd, context);

	if (context->autorule)
		autoruleui_destroycontext (hwnd, context->autorule, result == EDITOR_KIND_APP);

	editor_deletewindow (context);
}

_Ret_maybenull_
PEDITOR_CONTEXT editor_getcontext (
	_In_ HWND hwnd
)
{
	return (PEDITOR_CONTEXT)r_wnd_getcontext (hwnd, SHORT_MAX);
}

VOID editor_setcontext (
	_In_ HWND hwnd,
	_In_opt_ PEDITOR_CONTEXT context
)
{
	// the window context lives in a global (hwnd, property_id) hashtable: every window procedure that
	// sets one must clear it in WM_DESTROY, or a recycled HWND finds a dangling pointer
	if (context)
	{
		r_wnd_replacecontext (hwnd, SHORT_MAX, context);
	}
	else
	{
		r_wnd_removecontext (hwnd, SHORT_MAX);
	}
}

// by a control only that page owns: a failed page creation shifts the index of every later page
_Ret_maybenull_
HWND editor_findtabpage (
	_In_ HWND hwnd,
	_In_ INT ctrl_id,
	_Out_opt_ PINT tab_id
)
{
	HWND hpage;
	INT item_count;

	if (tab_id)
		*tab_id = INT_ERROR;

	item_count = r_tab_getitemcount (hwnd, IDC_TAB);

	for (INT i = 0; i < item_count; i++)
	{
		hpage = (HWND)r_tab_getitemlparam (hwnd, IDC_TAB, i);

		if (hpage && GetDlgItem (hpage, ctrl_id))
		{
			if (tab_id)
				*tab_id = i;

			return hpage;
		}
	}

	return NULL;
}

HWND editor_addtabitem (
	_In_ HWND hwnd,
	_In_ LPWSTR locale_id,
	_In_ INT dlg_id,
	_In_ PEDITOR_CONTEXT context
)
{
	HWND htab;

	htab = r_wnd_createwindow (r_sys_getimagebase (), MAKEINTRESOURCE (dlg_id), hwnd, &editor_pages_dlgproc, context);

	if (!htab)
		return NULL;

	r_tab_additem (hwnd, IDC_TAB, INT_ERROR, r_locale_getstring (locale_id), I_DEFAULT, (LPARAM)htab);

	r_tab_adjustchild (hwnd, IDC_TAB, htab);

	r_wnd_sendmessage (htab, 0, RM_INITIALIZE, 0, 0);

	BringWindowToTop (htab);

	return htab;
}

static INT editor_checkedcount (
	_In_ HWND hwnd,
	_In_ INT listview_id
)
{
	PEDITOR_CONTEXT context = editor_getcontext (hwnd);

	if (listview_id == IDC_RULE_APPS_ID && context && context->pending_apps)
		return context->pending_checked;

	return r_listview_getitemcheckedcount (hwnd, listview_id);
}

VOID editor_settabtitle (
	_In_ HWND hwnd,
	_In_ INT listview_id
)
{
	WCHAR buffer[0x80];
	HWND hparent;
	LPWSTR locale_id;
	INT checked_count, tab_id;

	if (listview_id == IDC_RULE_APPS_ID)
	{
		locale_id = IDS_TAB_APPS;
	}
	else if (listview_id == IDC_APP_RULES_ID)
	{
		locale_id = IDS_RULES;
	}
	else
	{
		return;
	}

	hparent = GetParent (hwnd);

	if (!hparent)
		return;

	if (!editor_findtabpage (hparent, listview_id, &tab_id) || tab_id == INT_ERROR)
		return;

	checked_count = editor_checkedcount (hwnd, listview_id);

	if (listview_id == IDC_RULE_APPS_ID)
	{
		if (!checked_count)
			r_ctrl_checkbutton (hwnd, IDC_SHOW_SELECTION_ONLY, FALSE);

		r_ctrl_enable (hwnd, IDC_SHOW_SELECTION_ONLY, checked_count != 0);
	}

	r_str_printf (buffer, RTL_NUMBER_OF (buffer), L"%s (%d)", r_locale_getstring (locale_id), checked_count);

	r_tab_setitem (hparent, IDC_TAB, tab_id, buffer, I_DEFAULT, I_DEFAULT);
}

static BOOLEAN editor_isformatvalid (
	_In_opt_ LPCWSTR format,
	_In_ WCHAR type
)
{
	ULONG count = 0;

	if (!format)
		return FALSE;

	for (LPCWSTR ptr = format; *ptr; ptr++)
	{
		if (*ptr != L'%')
			continue;

		ptr += 1;

		if (*ptr == L'%')
			continue;

		if (*ptr != type || ++count > 1)
			return FALSE;
	}

	return (count == 1);
}

// the lparam of the address list items; the last item of an editable rule, "New row", has lparam 0
typedef struct _EDITOR_ADDRESS_ROW
{
	PR_STRING address; // NULL: all addresses
	PR_STRING port; // NULL: all ports
	PR_STRING raw;
	BOOLEAN is_invalid;
} EDITOR_ADDRESS_ROW, *PEDITOR_ADDRESS_ROW;

#define EDITOR_PORTS_MAX 64

// the item of editor_cell_begin for "New row", found once an open cell editor is closed
// (closing it can add or remove rows above)
#define EDITOR_CELL_NEWROW 0xFFFF

#define EDITOR_CELLEND_COMMIT 1
#define EDITOR_CELLEND_CANCEL 2
#define EDITOR_CELLEND_NEXT 3
#define EDITOR_CELLEND_PREV 4
#define EDITOR_CELLEND_FOCUSLOST 5 // committed when valid, dropped otherwise

#define EDITOR_CELL_SUBCLASS_ID 1

static struct
{
	HWND hedit;
	HWND hpage;
	INT listview_id;
	INT item_id;
	INT subitem_id;
	USHORT session;
	BOOLEAN is_invalid;
} editor_cell = {0};

static BOOLEAN editor_isaddresslist (
	_In_ UINT_PTR listview_id
)
{
	return (listview_id == IDC_RULE_REMOTE_ID || listview_id == IDC_RULE_LOCAL_ID);
}

_Ret_maybenull_
static PEDITOR_ADDRESS_ROW editor_getrow (
	_In_ HWND hwnd,
	_In_ INT listview_id,
	_In_ INT item_id
)
{
	if (item_id < 0 || item_id >= r_listview_getitemcount (hwnd, listview_id))
		return NULL;

	return (PEDITOR_ADDRESS_ROW)r_listview_getitemlparam (hwnd, listview_id, item_id);
}

static VOID editor_freerow (
	_In_ _Frees_ptr_ PEDITOR_ADDRESS_ROW row
)
{
	SAFE_DELETE_REFERENCE (row->address);
	SAFE_DELETE_REFERENCE (row->port);
	SAFE_DELETE_REFERENCE (row->raw);

	r_mem_free (row);
}

static BOOLEAN editor_isvalidport (
	_In_ PR_STRINGREF string
)
{
	ULONG value[2] = {0};
	ULONG_PTR length;
	ULONG digits = 0;
	ULONG part = 0;
	WCHAR chr;

	length = r_str_getlength2 (string);

	for (ULONG_PTR i = 0; i < length; i++)
	{
		chr = string->buffer[i];

		if (chr == DIVIDER_RULE_RANGE)
		{
			if (part != 0 || digits == 0)
				return FALSE;

			part = 1;
			digits = 0;

			continue;
		}

		if (!r_str_isdigit (chr) || ++digits > 5)
			return FALSE;

		value[part] = (value[part] * 10) + (chr - L'0');
	}

	if (digits == 0 || value[0] < 1 || value[0] > 65535)
		return FALSE;

	if (part == 1 && (value[1] > 65535 || value[0] >= value[1]))
		return FALSE;

	return TRUE;
}

static BOOLEAN editor_isvalidaddress (
	_In_ PR_STRINGREF string
)
{
	ITEM_ADDRESS address;

	if (r_obj_isstringempty2 (string))
		return FALSE;

	if (!ruleparse_parserulestring (string, &address))
		return FALSE;

	return (address.type == DATA_TYPE_IP && !address.port && !address.port_end);
}

static PR_STRING editor_composeentry (
	_In_opt_ PR_STRINGREF address,
	_In_opt_ PR_STRINGREF port
)
{
	static R_STRINGREF bracket_open_sr = PR_STRINGREF_INIT (L"[");
	static R_STRINGREF bracket_close_sr = PR_STRINGREF_INIT (L"]:");
	static R_STRINGREF colon_sr = PR_STRINGREF_INIT (L":");

	BOOLEAN has_address = (address && !r_obj_isstringempty2 (address));
	BOOLEAN has_port = (port && !r_obj_isstringempty2 (port));

	if (has_address && has_port)
	{
		if (r_str_findchar (address, L':', FALSE) != SIZE_MAX)
			return r_obj_concatstringrefs (4, &bracket_open_sr, address, &bracket_close_sr, port);

		return r_obj_concatstringrefs (3, address, &colon_sr, port);
	}

	if (has_address)
		return r_obj_createstring2 (address);

	if (has_port)
		return r_obj_createstring2 (port);

	return r_obj_referenceemptystring ();
}

static BOOLEAN editor_splitentry (
	_In_ PR_STRINGREF entry,
	_Out_ PR_STRING_PTR address_ptr,
	_Out_ PR_STRING_PTR port_ptr
)
{
	R_STRINGREF address_sr;
	R_STRINGREF port_sr;
	ULONG_PTR separator = SIZE_MAX;
	ULONG_PTR length;
	ULONG colons = 0;

	*address_ptr = NULL;
	*port_ptr = NULL;

	if (r_obj_isstringempty2 (entry))
		return FALSE;

	if (editor_isvalidport (entry))
	{
		*port_ptr = r_obj_createstring2 (entry);

		return TRUE;
	}

	if (editor_isvalidaddress (entry))
	{
		*address_ptr = r_obj_createstring2 (entry);

		return TRUE;
	}

	length = r_str_getlength2 (entry);

	for (ULONG_PTR i = 0; i < length; i++)
	{
		if (entry->buffer[i] == L':')
		{
			colons += 1;
			separator = i;
		}
	}

	if (!colons)
		return FALSE;

	if (entry->buffer[0] == L'[')
	{
		if (separator < 2 || entry->buffer[separator - 1] != L']')
			return FALSE;

		r_obj_initializestringref_ex (&address_sr, entry->buffer + 1, (separator - 2) * sizeof (WCHAR));
	}
	else
	{
		if (colons != 1)
			return FALSE;

		r_obj_initializestringref_ex (&address_sr, entry->buffer, separator * sizeof (WCHAR));
	}

	r_obj_initializestringref_ex (&port_sr, entry->buffer + separator + 1, (length - separator - 1) * sizeof (WCHAR));

	if (!editor_isvalidaddress (&address_sr) || !editor_isvalidport (&port_sr))
		return FALSE;

	*address_ptr = r_obj_createstring2 (&address_sr);
	*port_ptr = r_obj_createstring2 (&port_sr);

	return TRUE;
}

static BOOLEAN editor_splitaddressport (
	_In_ PR_STRINGREF text,
	_Out_ PR_STRING_PTR address_ptr,
	_Out_ PR_STRING_PTR port_ptr
)
{
	*address_ptr = NULL;
	*port_ptr = NULL;

	if (editor_isvalidaddress (text) || editor_isvalidport (text))
		return FALSE;

	if (!editor_splitentry (text, address_ptr, port_ptr))
		return FALSE;

	if (*address_ptr && *port_ptr)
		return TRUE;

	SAFE_DELETE_REFERENCE (*address_ptr);
	SAFE_DELETE_REFERENCE (*port_ptr);

	return FALSE;
}

_Ret_maybenull_
static LPWSTR editor_checkentry (
	_In_opt_ PR_STRINGREF address,
	_In_opt_ PR_STRINGREF port,
	_Out_ PBOOLEAN is_portfield
)
{
	ITEM_ADDRESS address_checker;
	PR_STRING entry;
	BOOLEAN has_address = (address && !r_obj_isstringempty2 (address));
	BOOLEAN has_port = (port && !r_obj_isstringempty2 (port));
	BOOLEAN is_valid;

	*is_portfield = FALSE;

	if (!has_address && !has_port)
		return IDS_STATUS_EMPTY;

	if (has_address)
	{
		if (r_str_findchar (address, L',', FALSE) != SIZE_MAX || r_str_findchar (address, DIVIDER_RULE[0], FALSE) != SIZE_MAX)
			return IDS_RULE_ADDRESS_ONE;

		if (!editor_isvalidaddress (address))
			return IDS_RULE_ADDRESS_INVALID;
	}

	if (has_port && !editor_isvalidport (port))
	{
		*is_portfield = TRUE;

		return IDS_RULE_PORT_INVALID;
	}

	// the parser of the filters has the last word (a network or an ipv6 range takes no port)
	entry = editor_composeentry (address, port);

	is_valid = ruleparse_parserulestring (&entry->sr, &address_checker);

	r_obj_dereference (entry);

	if (!is_valid)
		return (has_address && has_port) ? IDS_RULE_ADDRESS_NOPORT : IDS_STATUS_SYNTAX_ERROR;

	return NULL;
}

static ULONG editor_splitports (
	_In_opt_ PR_STRINGREF text,
	_Out_writes_ (EDITOR_PORTS_MAX) PR_STRINGREF parts
)
{
	R_STRINGREF part;
	ULONG_PTR length;
	ULONG_PTR start = 0;
	ULONG count = 0;

	if (!text || r_obj_isstringempty2 (text))
		return 0;

	length = r_str_getlength2 (text);

	for (ULONG_PTR i = 0; i <= length; i++)
	{
		if (i < length && text->buffer[i] != L',' && text->buffer[i] != DIVIDER_RULE[0])
			continue;

		r_obj_initializestringref_ex (&part, text->buffer + start, (i - start) * sizeof (WCHAR));
		r_str_trimstring2 (&part, DIVIDER_TRIM, 0);

		start = i + 1;

		if (r_obj_isstringempty2 (&part))
			continue;

		if (count >= EDITOR_PORTS_MAX)
			return ULONG_MAX;

		parts[count++] = part;
	}

	return count;
}

static VOID editor_setrow (
	_Inout_ PEDITOR_ADDRESS_ROW row,
	_In_opt_ PR_STRINGREF address,
	_In_opt_ PR_STRINGREF port
)
{
	PR_STRING new_address = NULL;
	PR_STRING new_port = NULL;
	PR_STRING new_raw;

	// all three are made before the old strings go, address or port may point into them
	if (address && !r_obj_isstringempty2 (address))
		new_address = r_obj_createstring2 (address);

	if (port && !r_obj_isstringempty2 (port))
		new_port = r_obj_createstring2 (port);

	new_raw = editor_composeentry (address, port);

	r_obj_movereference ((PVOID_PTR)&row->address, new_address);
	r_obj_movereference ((PVOID_PTR)&row->port, new_port);
	r_obj_movereference ((PVOID_PTR)&row->raw, new_raw);

	row->is_invalid = FALSE;
}

// the list owns the row afterwards
static INT editor_insertrow (
	_In_ HWND hwnd,
	_In_ INT listview_id,
	_In_ INT item_id,
	_In_opt_ PEDITOR_ADDRESS_ROW row
)
{
	item_id = r_listview_additem (hwnd, listview_id, item_id, LPSTR_TEXTCALLBACK, I_DEFAULT, I_DEFAULT, (LPARAM)row);

	if (item_id == INT_ERROR)
	{
		if (row)
			editor_freerow (row);

		return INT_ERROR;
	}

	r_listview_setitem (hwnd, listview_id, item_id, 1, LPSTR_TEXTCALLBACK, I_DEFAULT, I_DEFAULT, I_DEFAULT);

	return item_id;
}

static INT editor_getrowcount (
	_In_ HWND hwnd,
	_In_ INT listview_id
)
{
	INT item_count;
	INT count = 0;

	item_count = r_listview_getitemcount (hwnd, listview_id);

	for (INT i = 0; i < item_count; i++)
	{
		if (editor_getrow (hwnd, listview_id, i))
			count += 1;
	}

	return count;
}

static INT editor_getinsertindex (
	_In_ HWND hwnd,
	_In_ INT listview_id
)
{
	INT item_count;

	item_count = r_listview_getitemcount (hwnd, listview_id);

	if (item_count > 0 && !editor_getrow (hwnd, listview_id, item_count - 1))
		return item_count - 1;

	return item_count;
}

static INT editor_getselectedrow (
	_In_ HWND hwnd,
	_In_ INT listview_id
)
{
	INT item_id = INT_ERROR;

	while ((item_id = r_listview_getnextselected (hwnd, listview_id, item_id)) != INT_ERROR)
	{
		if (editor_getrow (hwnd, listview_id, item_id))
			return item_id;
	}

	return INT_ERROR;
}

static ULONG_PTR editor_getrulelength (
	_In_ HWND hwnd,
	_In_ INT listview_id,
	_In_ INT exclude_id
)
{
	PEDITOR_ADDRESS_ROW row;
	ULONG_PTR length = 0;
	INT item_count;

	item_count = r_listview_getitemcount (hwnd, listview_id);

	for (INT i = 0; i < item_count; i++)
	{
		if (i == exclude_id)
			continue;

		row = editor_getrow (hwnd, listview_id, i);

		if (row)
			length += r_str_getlength2 (&row->raw->sr) + 1;
	}

	return length;
}

static BOOLEAN editor_hasports (
	_In_ HWND hwnd,
	_In_ INT listview_id
)
{
	PEDITOR_ADDRESS_ROW row;
	INT item_count;

	item_count = r_listview_getitemcount (hwnd, listview_id);

	for (INT i = 0; i < item_count; i++)
	{
		row = editor_getrow (hwnd, listview_id, i);

		if (row && !row->is_invalid && row->port)
			return TRUE;
	}

	return FALSE;
}

_Ret_maybenull_
PR_STRING editor_getrulesfromlistview (
	_In_ HWND hwnd,
	_In_ INT ctrl_id,
	_In_ INT exclude_id
)
{
	R_STRINGREF divider_sr = PR_STRINGREF_INIT (DIVIDER_RULE);
	PEDITOR_ADDRESS_ROW row;
	R_STRINGBUILDER sb;
	PR_STRING string;
	INT item_count;

	item_count = r_listview_getitemcount (hwnd, ctrl_id);

	if (!item_count)
		return NULL;

	r_obj_initializestringbuilder (&sb, 0);

	for (INT i = 0; i < item_count; i++)
	{
		if (i == exclude_id)
			continue;

		row = editor_getrow (hwnd, ctrl_id, i);

		if (!row || r_obj_isstringempty (row->raw))
			continue;

		if ((r_str_getlength2 (&sb.string->sr) + r_str_getlength2 (&row->raw->sr)) > RULE_RULE_CCH_MAX)
			break;

		r_obj_appendstringbuilder2 (&sb, &row->raw->sr);
		r_obj_appendstringbuilder2 (&sb, &divider_sr);
	}

	string = r_obj_finalstringbuilder (&sb);

	r_str_trimstring (&string->sr, &divider_sr, PR_TRIM_END_ONLY);

	if (r_obj_isstringempty2 (string))
	{
		r_obj_dereference (string);

		return NULL;
	}

	return string;
}

VOID editor_setrulestolistview (
	_In_ HWND hwnd,
	_In_ INT ctrl_id,
	_In_opt_ PR_STRING rule
)
{
	R_STRINGREF first_part, remaining_part;
	ITEM_ADDRESS address_checker;
	PEDITOR_ADDRESS_ROW row;
	PR_STRING address;
	PR_STRING port;
	INT item_id = 0;

	if (r_obj_isstringempty (rule))
		return;

	r_obj_initializestringref2 (&remaining_part, &rule->sr);

	listview_lock (hwnd, ctrl_id);

	while (remaining_part.length != 0)
	{
		r_str_splitatchar (&remaining_part, DIVIDER_RULE[0], &first_part, &remaining_part);

		if (r_obj_isstringempty2 (&first_part))
			continue;

		row = r_mem_allocate (sizeof (EDITOR_ADDRESS_ROW));

		row->raw = r_obj_createstring2 (&first_part);

		if (!ruleparse_parserulestring (&first_part, &address_checker))
		{
			row->is_invalid = TRUE;
		}
		else if (editor_splitentry (&first_part, &address, &port))
		{
			row->address = address;
			row->port = port;
		}
		else
		{
			row->address = r_obj_createstring2 (&first_part);
		}

		if (editor_insertrow (hwnd, ctrl_id, item_id, row) != INT_ERROR)
			item_id += 1;
	}

	listview_unlock (hwnd, ctrl_id);
}

static VOID editor_sizeaddresscolumns (
	_In_ HWND hwnd,
	_In_ INT listview_id
)
{
	HWND hlistview;
	RECT rect;
	LONG width;

	hlistview = GetDlgItem (hwnd, listview_id);

	if (!hlistview || !GetClientRect (hlistview, &rect))
		return;

	width = (rect.right * 60) / 100;

	SendMessageW (hlistview, LVM_SETCOLUMNWIDTH, 0, MAKELPARAM (width, 0));

	listview_fitlastcolumn (hlistview);
}

static VOID editor_initaddresslist (
	_In_ HWND hwnd,
	_In_ INT listview_id,
	_In_opt_ PR_STRING rule,
	_In_ BOOLEAN is_readonly
)
{
	r_listview_setstyle (hwnd, listview_id, LVS_EX_FULLROWSELECT | LVS_EX_INFOTIP | LVS_EX_DOUBLEBUFFER | LVS_EX_LABELTIP, FALSE);

	r_listview_addcolumn (hwnd, listview_id, 0, r_locale_getstring (IDS_ADDRESS), -60, LVCFMT_LEFT);
	r_listview_addcolumn (hwnd, listview_id, 1, r_locale_getstring (IDS_PORT), -40, LVCFMT_LEFT);

	listview_setfitlastcolumn (hwnd, listview_id);

	editor_setrulestolistview (hwnd, listview_id, rule);

	if (!is_readonly)
		editor_insertrow (hwnd, listview_id, r_listview_getitemcount (hwnd, listview_id), NULL);

	editor_sizeaddresscolumns (hwnd, listview_id);
}

static UINT8 editor_getprotocol (
	_In_ HWND hpage
)
{
	PEDITOR_CONTEXT context;
	HWND hgeneral;
	INT item_id;

	hgeneral = editor_findtabpage (GetParent (hpage), IDC_RULE_PROTOCOL_ID, NULL);

	if (hgeneral)
	{
		item_id = r_combobox_getcurrentitem (hgeneral, IDC_RULE_PROTOCOL_ID);

		if (item_id != CB_ERR)
			return (UINT8)r_combobox_getitemlparam (hgeneral, IDC_RULE_PROTOCOL_ID, item_id);
	}

	context = editor_getcontext (hpage);

	return context ? context->ptr_rule->protocol : 0;
}

// "any" (0) keeps the ports for its tcp and udp traffic
static BOOLEAN editor_isportprotocol (
	_In_ UINT8 proto
)
{
	return (proto == 0 || proto == IPPROTO_TCP || proto == IPPROTO_UDP);
}

static VOID editor_getportshint (
	_In_ UINT8 proto,
	_Out_writes_ (buffer_length) LPWSTR buffer,
	_In_ ULONG_PTR buffer_length
)
{
	WCHAR proto_name[0x100];
	LPCWSTR format;

	editor_protocol_format (proto, proto_name, RTL_NUMBER_OF (proto_name));

	format = r_locale_getstring (IDS_RULE_PORT_NOTAPPLICABLE);

	if (!editor_isformatvalid (format, L's'))
		format = L"Ports only apply to TCP and UDP (protocol on the General tab: %s).";

	r_str_printf (buffer, buffer_length, format, proto_name);
}

static VOID editor_updateportshint (
	_In_ HWND hpage
)
{
	WCHAR buffer[0x200];
	HWND hctrl;
	UINT8 proto;
	BOOLEAN is_shown;

	hctrl = GetDlgItem (hpage, IDC_RULE_PORTS_HINT);

	if (!hctrl)
		return;

	proto = editor_getprotocol (hpage);

	is_shown = !editor_isportprotocol (proto) && (editor_hasports (hpage, IDC_RULE_REMOTE_ID) || editor_hasports (hpage, IDC_RULE_LOCAL_ID));

	if (is_shown)
	{
		editor_getportshint (proto, buffer, RTL_NUMBER_OF (buffer));

		r_ctrl_setstring (hpage, IDC_RULE_PORTS_HINT, buffer);
	}

	ShowWindow (hctrl, is_shown ? SW_SHOWNA : SW_HIDE);

	editor_fitpages (GetParent (hpage), FALSE);
}

static VOID editor_updateaddressbuttons (
	_In_ HWND hwnd,
	_In_ INT listview_id
)
{
	PEDITOR_CONTEXT context;
	BOOLEAN is_remote;
	BOOLEAN is_selected;

	context = editor_getcontext (hwnd);

	if (!context || context->ptr_rule->is_readonly)
		return;

	is_remote = (listview_id == IDC_RULE_REMOTE_ID);
	is_selected = (editor_getselectedrow (hwnd, listview_id) != INT_ERROR);

	editor_enablebuttonicon (hwnd, is_remote ? IDC_RULE_REMOTE_EDIT : IDC_RULE_LOCAL_EDIT, IDP_PENCIL, IDP_PENCIL_GREY, is_selected);
	editor_enablebuttonicon (hwnd, is_remote ? IDC_RULE_REMOTE_DELETE : IDC_RULE_LOCAL_DELETE, IDP_BLOCK, IDP_BLOCK_GREY, is_selected);
}

static VOID editor_afterrowschange (
	_In_ HWND hwnd,
	_In_ INT listview_id
)
{
	editor_sizeaddresscolumns (hwnd, listview_id);
	editor_updateaddressbuttons (hwnd, listview_id);
	editor_updateportshint (hwnd);
}

typedef struct _EDITOR_ROW_BATCH
{
	HWND hwnd;
	INT listview_id;
	INT item_id;
	PEDITOR_ADDRESS_ROW replaced;
	PR_STRINGREF address;
	PR_STRINGREF ports;
} EDITOR_ROW_BATCH;

static BOOLEAN editor_writebatchrow (PVOID context, ULONG index, EDITOR_ROW_ACTION action)
{
	EDITOR_ROW_BATCH *batch = context;
	INT item = batch->item_id + (INT)index;
	PR_STRINGREF port = batch->ports ? &batch->ports[index] : NULL;
	PEDITOR_ADDRESS_ROW row;

	if (action == EDITOR_ROW_REMOVE)
		return r_listview_deleteitem (batch->hwnd, batch->listview_id, item);

	if (action == EDITOR_ROW_REPLACE)
	{
		editor_setrow (batch->replaced, batch->address, port);
		SendMessageW (GetDlgItem (batch->hwnd, batch->listview_id), LVM_REDRAWITEMS, (WPARAM)item, (LPARAM)item);
		return TRUE;
	}

	row = r_mem_allocate (sizeof (EDITOR_ADDRESS_ROW));
	editor_setrow (row, batch->address, port);
	return editor_insertrow (batch->hwnd, batch->listview_id, item, row) != INT_ERROR;
}

_Ret_maybenull_
static LPWSTR editor_writerows (
	_In_ HWND hwnd,
	_In_ INT listview_id,
	_In_ INT item_id,
	_In_ BOOLEAN is_replace,
	_In_opt_ PR_STRINGREF address,
	_In_opt_ PR_STRINGREF ports_text,
	_In_ BOOLEAN is_check,
	_Out_ PBOOLEAN is_portfield,
	_Out_opt_ PINT count_ptr
)
{
	R_STRINGREF ports[EDITOR_PORTS_MAX];
	EDITOR_ROW_BATCH batch;
	PR_STRING address_copy = NULL;
	PR_STRING ports_copy = NULL;
	PR_STRING entry;
	PR_STRINGREF port;
	LPWSTR error_id = NULL;
	ULONG_PTR length;
	ULONG count;
	ULONG rows;

	*is_portfield = FALSE;

	if (count_ptr)
		*count_ptr = 0;

	// own copies, address or ports_text may be strings of the row that is replaced
	if (address && !r_obj_isstringempty2 (address))
		address_copy = r_obj_createstring2 (address);

	if (ports_text && !r_obj_isstringempty2 (ports_text))
		ports_copy = r_obj_createstring2 (ports_text);

	count = editor_splitports (ports_copy ? &ports_copy->sr : NULL, ports);

	if (count == ULONG_MAX)
	{
		*is_portfield = TRUE;
		error_id = IDS_LIMIT_REACHED;

		goto CleanupExit;
	}

	if (!count && ports_copy)
	{
		*is_portfield = TRUE;
		error_id = IDS_RULE_PORT_INVALID;

		goto CleanupExit;
	}

	rows = count ? count : 1;

	length = editor_getrulelength (hwnd, listview_id, is_replace ? item_id : INT_ERROR);

	for (ULONG i = 0; i < rows; i++)
	{
		port = count ? &ports[i] : NULL;

		error_id = editor_checkentry (address_copy ? &address_copy->sr : NULL, port, is_portfield);

		if (error_id)
			goto CleanupExit;

		entry = editor_composeentry (address_copy ? &address_copy->sr : NULL, port);

		length += r_str_getlength2 (&entry->sr) + 1;

		r_obj_dereference (entry);
	}

	// the joined rule string has one separator less than rows
	if (length - 1 > RULE_RULE_CCH_MAX)
	{
		error_id = IDS_LIMIT_REACHED;

		goto CleanupExit;
	}

	if (is_check)
		goto CleanupExit;

	batch.hwnd = hwnd;
	batch.listview_id = listview_id;
	batch.item_id = item_id;
	batch.replaced = is_replace ? editor_getrow (hwnd, listview_id, item_id) : NULL;
	batch.address = address_copy ? &address_copy->sr : NULL;
	batch.ports = count ? ports : NULL;

	if (!editor_applyrowbatch (rows, !!batch.replaced, &editor_writebatchrow, &batch))
	{
		error_id = IDS_RULE_ADD_ENTRY_FAILED;
		goto CleanupExit;
	}

	if (count_ptr)
		*count_ptr = (INT)rows;

CleanupExit:

	if (address_copy)
		r_obj_dereference (address_copy);

	if (ports_copy)
		r_obj_dereference (ports_copy);

	return error_id;
}

static VOID editor_cell_begin (
	_In_ HWND hpage,
	_In_ INT listview_id,
	_In_ INT item_id,
	_In_ INT subitem_id
);

static BOOLEAN editor_cell_apply (
	_In_ BOOLEAN is_check,
	_In_ ULONG how,
	_Out_ LPWSTR* error_id,
	_Out_opt_ PINT next_item,
	_Out_opt_ PINT next_subitem
)
{
	PEDITOR_ADDRESS_ROW row;
	PR_STRING current = NULL;
	PR_STRING split_address = NULL;
	PR_STRING split_port = NULL;
	PR_STRING text;
	PR_STRINGREF address = NULL;
	PR_STRINGREF ports = NULL;
	R_STRINGREF text_sr;
	HWND hpage = editor_cell.hpage;
	INT listview_id = editor_cell.listview_id;
	INT item_id = editor_cell.item_id;
	INT subitem_id = editor_cell.subitem_id;
	INT item_count;
	INT count = 0;
	BOOLEAN is_ports;
	BOOLEAN is_portfield;
	BOOLEAN is_unchanged;
	BOOLEAN is_deleted = FALSE;

	*error_id = NULL;

	if (next_item)
		*next_item = INT_ERROR;

	if (next_subitem)
		*next_subitem = 0;

	row = editor_getrow (hpage, listview_id, item_id);
	is_ports = editor_isportprotocol (editor_getprotocol (hpage));

	if (r_ctrl_getstringlength (editor_cell.hedit, 0) > RULE_RULE_CCH_MAX)
	{
		*error_id = IDS_LIMIT_REACHED;

		return FALSE;
	}

	text = r_ctrl_getstring (editor_cell.hedit, 0);

	if (text)
	{
		r_obj_initializestringref2 (&text_sr, &text->sr);
	}
	else
	{
		r_obj_initializestringrefempty (&text_sr);
	}

	r_str_trimstring2 (&text_sr, DIVIDER_TRIM, 0);

	if (row)
	{
		if (row->is_invalid)
		{
			current = (subitem_id == 0) ? row->raw : NULL;
		}
		else
		{
			current = (subitem_id == 0) ? row->address : row->port;
		}
	}

	is_unchanged = row && (current ? r_str_isequal (&current->sr, &text_sr, FALSE) : r_obj_isstringempty2 (&text_sr));

	if (subitem_id == 0)
	{
		if (editor_splitaddressport (&text_sr, &split_address, &split_port))
		{
			address = &split_address->sr;
			ports = &split_port->sr;
		}
		else if (editor_isvalidport (&text_sr) && (!row || row->is_invalid || !row->port))
		{
			ports = &text_sr;
		}
		else
		{
			address = &text_sr;

			if (row && !row->is_invalid && row->port)
				ports = &row->port->sr;
		}
	}
	else
	{
		if (row && !row->is_invalid && row->address)
			address = &row->address->sr;

		ports = &text_sr;
	}

	if (is_unchanged)
	{
		count = 1;
	}
	else if ((!address || r_obj_isstringempty2 (address)) && (!ports || r_obj_isstringempty2 (ports)))
	{
		if (row)
		{
			if (!is_check)
				r_listview_deleteitem (hpage, listview_id, item_id);

			is_deleted = TRUE;
		}
	}
	else
	{
		*error_id = editor_writerows (hpage, listview_id, item_id, (row != NULL), address, ports, is_check, &is_portfield, &count);
	}

	SAFE_DELETE_REFERENCE (split_address);
	SAFE_DELETE_REFERENCE (split_port);

	if (text)
		r_obj_dereference (text);

	if (*error_id)
		return FALSE;

	if (is_check || !next_item || !next_subitem)
		return TRUE;

	if (how == EDITOR_CELLEND_NEXT)
	{
		if (subitem_id == 0 && is_ports && !is_deleted && count)
		{
			*next_item = item_id;
			*next_subitem = 1;
		}
		else
		{
			*next_item = is_deleted ? item_id : item_id + max (count, 1);
		}
	}
	else if (how == EDITOR_CELLEND_PREV)
	{
		if (subitem_id == 1 && !is_deleted)
		{
			*next_item = item_id;
		}
		else
		{
			*next_item = item_id - 1;
			*next_subitem = is_ports ? 1 : 0;
		}
	}

	item_count = r_listview_getitemcount (hpage, listview_id);

	if (*next_item < 0 || *next_item >= item_count)
		*next_item = INT_ERROR;

	return TRUE;
}

static VOID editor_cell_validate ()
{
	LPWSTR error_id;
	BOOLEAN is_invalid;

	if (!editor_cell.hedit)
		return;

	is_invalid = !editor_cell_apply (TRUE, EDITOR_CELLEND_COMMIT, &error_id, NULL, NULL);

	if (is_invalid == editor_cell.is_invalid)
		return;

	editor_cell.is_invalid = is_invalid;

	RedrawWindow (editor_cell.hedit, NULL, NULL, RDW_FRAME | RDW_INVALIDATE);
}

static BOOLEAN editor_cell_end (
	_In_ ULONG how
)
{
	LPWSTR error_id = NULL;
	HWND hedit = editor_cell.hedit;
	HWND hpage = editor_cell.hpage;
	INT listview_id = editor_cell.listview_id;
	INT next_item = INT_ERROR;
	INT next_subitem = 0;
	BOOLEAN is_applied = FALSE;

	if (!hedit)
		return TRUE;

	if (how != EDITOR_CELLEND_CANCEL)
	{
		is_applied = editor_cell_apply (FALSE, how, &error_id, &next_item, &next_subitem);

		if (!is_applied && how != EDITOR_CELLEND_FOCUSLOST)
		{
			editor_cell.is_invalid = TRUE;

			RedrawWindow (hedit, NULL, NULL, RDW_FRAME | RDW_INVALIDATE);

			r_ctrl_showballoontip (hedit, 0, 0, NULL, r_locale_getstring (error_id));

			return FALSE;
		}
	}

	// a new session first, so the focus change below posts nothing for this editor
	editor_cell.hedit = NULL;
	editor_cell.session += 1;

	if (GetFocus () == hedit)
		SetFocus (GetDlgItem (hpage, listview_id));

	DestroyWindow (hedit);

	if (how == EDITOR_CELLEND_CANCEL)
		return TRUE;

	editor_afterrowschange (hpage, listview_id);

	if (is_applied && next_item != INT_ERROR)
		editor_cell_begin (hpage, listview_id, next_item, next_subitem);

	return TRUE;
}

static VOID editor_cell_postend (
	_In_ HWND hedit,
	_In_ ULONG how
)
{
	if (!editor_cell.hedit || editor_cell.hedit != hedit)
		return;

	PostMessageW (editor_cell.hpage, WM_EDITOR_CELLEND, MAKEWPARAM (how, editor_cell.session), 0);
}

static LRESULT CALLBACK editor_cell_subclassproc (
	_In_ HWND hwnd,
	_In_ UINT msg,
	_In_ WPARAM wparam,
	_In_ LPARAM lparam,
	_In_ UINT_PTR subclass_id,
	_In_ DWORD_PTR ref_data
)
{
	UNREFERENCED_PARAMETER (ref_data);

	switch (msg)
	{
		case WM_GETDLGCODE:
		{
			return DefSubclassProc (hwnd, msg, wparam, lparam) | DLGC_WANTALLKEYS | DLGC_WANTTAB;
		}

		case WM_KEYDOWN:
		{
			if (wparam == VK_RETURN)
			{
				editor_cell_postend (hwnd, EDITOR_CELLEND_COMMIT);
				return 0;
			}
			else if (wparam == VK_ESCAPE)
			{
				editor_cell_postend (hwnd, EDITOR_CELLEND_CANCEL);
				return 0;
			}
			else if (wparam == VK_TAB)
			{
				editor_cell_postend (hwnd, (GetKeyState (VK_SHIFT) < 0) ? EDITOR_CELLEND_PREV : EDITOR_CELLEND_NEXT);
				return 0;
			}

			break;
		}

		case WM_CHAR:
		{
			// no beep for the keys handled above
			if (wparam == L'\r' || wparam == L'\t' || wparam == 0x1B)
				return 0;

			break;
		}

		case WM_KILLFOCUS:
		{
			editor_cell_postend (hwnd, EDITOR_CELLEND_FOCUSLOST);
			break;
		}

		case WM_NCPAINT:
		{
			LRESULT result;
			HBRUSH hbrush;
			RECT rect;
			HDC hdc;

			result = DefSubclassProc (hwnd, msg, wparam, lparam);

			if (editor_cell.hedit != hwnd || !editor_cell.is_invalid)
				return result;

			hdc = GetWindowDC (hwnd);

			if (hdc)
			{
				GetWindowRect (hwnd, &rect);
				OffsetRect (&rect, -rect.left, -rect.top);

				hbrush = CreateSolidBrush (theme_getstatetextcolor ());

				if (hbrush)
				{
					FrameRect (hdc, &rect, hbrush);

					DeleteObject (hbrush);
				}

				ReleaseDC (hwnd, hdc);
			}

			return result;
		}

		case WM_NCDESTROY:
		{
			RemoveWindowSubclass (hwnd, &editor_cell_subclassproc, subclass_id);
			break;
		}
	}

	return DefSubclassProc (hwnd, msg, wparam, lparam);
}

static VOID editor_cell_begin (
	_In_ HWND hpage,
	_In_ INT listview_id,
	_In_ INT item_id,
	_In_ INT subitem_id
)
{
	PEDITOR_CONTEXT context;
	PEDITOR_ADDRESS_ROW row;
	PR_STRING text = NULL;
	HWND hlistview;
	HWND hedit;
	RECT client_rect;
	RECT rect;

	context = editor_getcontext (hpage);

	if (!context || context->ptr_rule->is_readonly)
		return;

	if (editor_cell.hedit)
		editor_cell_end (EDITOR_CELLEND_FOCUSLOST);

	if (item_id == EDITOR_CELL_NEWROW)
	{
		item_id = editor_getinsertindex (hpage, listview_id);

		if (editor_getrow (hpage, listview_id, item_id))
			return;
	}

	hlistview = GetDlgItem (hpage, listview_id);

	if (!hlistview || item_id < 0 || item_id >= r_listview_getitemcount (hpage, listview_id))
		return;

	if (subitem_id != 0 && !editor_isportprotocol (editor_getprotocol (hpage)))
		subitem_id = 0;

	SendMessageW (hlistview, LVM_ENSUREVISIBLE, (WPARAM)item_id, FALSE);

	rect.top = subitem_id;
	rect.left = (subitem_id == 0) ? LVIR_LABEL : LVIR_BOUNDS;

	if (!SendMessageW (hlistview, LVM_GETSUBITEMRECT, (WPARAM)item_id, (LPARAM)&rect))
		return;

	if (GetClientRect (hlistview, &client_rect))
		rect.right = min (rect.right, client_rect.right);

	MapWindowPoints (hlistview, hpage, (LPPOINT)&rect, 2);

	row = editor_getrow (hpage, listview_id, item_id);

	if (row)
	{
		if (row->is_invalid)
		{
			text = (subitem_id == 0) ? row->raw : NULL;
		}
		else
		{
			text = (subitem_id == 0) ? row->address : row->port;
		}
	}

	hedit = CreateWindowExW (
		0,
		WC_EDITW,
		text ? text->buffer : L"",
		WS_CHILD | WS_BORDER | ES_AUTOHSCROLL,
		rect.left,
		rect.top,
		rect.right - rect.left,
		rect.bottom - rect.top,
		hpage,
		(HMENU)(INT_PTR)IDC_RULE_CELLEDIT,
		r_sys_getimagebase (),
		NULL
	);

	if (!hedit)
		return;

	SendMessageW (hedit, WM_SETFONT, (WPARAM)SendMessageW (hlistview, WM_GETFONT, 0, 0), FALSE);

	theme_enumchildwindows (hedit, r_theme_isenabled ());

	SetWindowSubclass (hedit, &editor_cell_subclassproc, EDITOR_CELL_SUBCLASS_ID, 0);

	editor_cell.hedit = hedit;
	editor_cell.hpage = hpage;
	editor_cell.listview_id = listview_id;
	editor_cell.item_id = item_id;
	editor_cell.subitem_id = subitem_id;
	editor_cell.session += 1;
	editor_cell.is_invalid = FALSE;

	SetWindowPos (hedit, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW);

	SetFocus (hedit);

	SendMessageW (hedit, EM_SETSEL, 0, -1);
}

static BOOLEAN editor_cell_finish (
	_In_ HWND hwnd
)
{
	LPWSTR error_id;
	INT tab_id;

	if (!editor_cell.hedit)
		return TRUE;

	if (!editor_cell_apply (TRUE, EDITOR_CELLEND_COMMIT, &error_id, NULL, NULL))
	{
		if (editor_findtabpage (hwnd, IDC_RULE_REMOTE_ID, &tab_id))
			r_tab_selectitem (hwnd, IDC_TAB, tab_id);

		SetFocus (editor_cell.hedit);
	}

	return editor_cell_end (EDITOR_CELLEND_COMMIT);
}

static BOOLEAN editor_entry_overlimit (
	_In_ HWND hwnd
)
{
	return r_ctrl_getstringlength (hwnd, IDC_RULE_ADDRESS_ID) > RULE_RULE_CCH_MAX || r_ctrl_getstringlength (hwnd, IDC_RULE_PORT_ID) > RULE_RULE_CCH_MAX;
}

static VOID editor_entry_distribute (
	_In_ HWND hwnd
)
{
	R_STRINGREF text_sr;
	PR_STRING address;
	PR_STRING port;
	PR_STRING text;

	if (editor_entry_overlimit (hwnd))
		return;

	text = r_ctrl_getstring (hwnd, IDC_RULE_ADDRESS_ID);

	if (!text)
		return;

	r_obj_initializestringref2 (&text_sr, &text->sr);
	r_str_trimstring2 (&text_sr, DIVIDER_TRIM, 0);

	if (editor_splitaddressport (&text_sr, &address, &port))
	{
		r_ctrl_setstring (hwnd, IDC_RULE_ADDRESS_ID, address->buffer);
		r_ctrl_setstring (hwnd, IDC_RULE_PORT_ID, port->buffer);

		r_obj_dereference (address);
		r_obj_dereference (port);
	}

	r_obj_dereference (text);
}

static VOID editor_entry_enablesave (
	_In_ HWND hwnd
)
{
	BOOLEAN has_entry = r_ctrl_getstringlength (hwnd, IDC_RULE_ADDRESS_ID) != 0 || r_ctrl_getstringlength (hwnd, IDC_RULE_PORT_ID) != 0;

	r_ctrl_enable (hwnd, IDC_SAVE, has_entry && !editor_entry_overlimit (hwnd));
}

static BOOLEAN editor_entry_save (
	_In_ HWND hwnd,
	_In_ PEDITOR_CONTEXT context
)
{
	R_STRINGREF address_sr;
	R_STRINGREF port_sr;
	PR_STRING address;
	PR_STRING port;
	LPWSTR error_id;
	BOOLEAN is_portfield;
	BOOLEAN is_replace;
	INT item_id;

	editor_entry_distribute (hwnd);

	address = r_ctrl_getstring (hwnd, IDC_RULE_ADDRESS_ID);
	port = r_ctrl_getstring (hwnd, IDC_RULE_PORT_ID);

	r_obj_initializestringref2 (&address_sr, address ? &address->sr : NULL);
	r_obj_initializestringref2 (&port_sr, port ? &port->sr : NULL);

	r_str_trimstring2 (&address_sr, DIVIDER_TRIM, 0);
	r_str_trimstring2 (&port_sr, DIVIDER_TRIM, 0);

	is_replace = (context->item_id != INT_ERROR);
	item_id = is_replace ? context->item_id : editor_getinsertindex (context->hwnd, context->listview_id);

	error_id = editor_writerows (context->hwnd, context->listview_id, item_id, is_replace, &address_sr, &port_sr, FALSE, &is_portfield, NULL);

	if (error_id)
		r_ctrl_showballoontip (hwnd, is_portfield ? IDC_RULE_PORT_ID : IDC_RULE_ADDRESS_ID, 0, NULL, r_locale_getstring (error_id));

	if (address)
		r_obj_dereference (address);

	if (port)
		r_obj_dereference (port);

	return (error_id == NULL);
}

INT_PTR CALLBACK editor_rule_dlgproc (
	_In_ HWND hwnd,
	_In_ UINT msg,
	_In_ WPARAM wparam,
	_In_ LPARAM lparam
)
{
	PEDITOR_CONTEXT context;

	switch (msg)
	{
		case WM_INITDIALOG:
		{
			PEDITOR_ADDRESS_ROW row;
			WCHAR buffer[0x200];
			LPWSTR title_id;
			UINT8 proto;
			BOOLEAN is_remote;
			BOOLEAN is_edit;
			BOOLEAN is_ports;

			context = (PEDITOR_CONTEXT)lparam;

			editor_setcontext (hwnd, context);

			r_wnd_center (hwnd, GetParent (hwnd));

			is_remote = (context->listview_id == IDC_RULE_REMOTE_ID);
			is_edit = (context->item_id != INT_ERROR);

			if (is_edit)
			{
				title_id = is_remote ? IDS_RULE_ENTRY_EDIT_REMOTE : IDS_RULE_ENTRY_EDIT_LOCAL;
			}
			else
			{
				title_id = is_remote ? IDS_RULE_ENTRY_ADD_REMOTE : IDS_RULE_ENTRY_ADD_LOCAL;
			}

			r_ctrl_setstring (hwnd, 0, r_locale_getstring (title_id));

			r_ctrl_setstring (hwnd, IDC_RULE_ADDRESS_LABEL, r_locale_getstring (IDS_ADDRESS));
			r_ctrl_setstring (hwnd, IDC_RULE_PORT_LABEL, r_locale_getstring (IDS_PORT));

			r_ctrl_setstring (hwnd, IDC_RULE_ADDRESS_HINT, r_locale_getstring (IDS_RULE_ADDRESS_EXAMPLE));
			SetPropW (GetDlgItem (hwnd, IDC_RULE_ADDRESS_HINT), L"r_textstyle", (HANDLE)R_TEXTSTYLE_GRAY);

			proto = editor_getprotocol (context->hwnd);
			is_ports = editor_isportprotocol (proto);

			if (is_ports)
			{
				r_ctrl_setstring (hwnd, IDC_RULE_PORT_HINT, r_locale_getstring (IDS_RULE_PORT_EXAMPLE));
				SetPropW (GetDlgItem (hwnd, IDC_RULE_PORT_HINT), L"r_textstyle", (HANDLE)R_TEXTSTYLE_GRAY);
			}
			else
			{
				editor_getportshint (proto, buffer, RTL_NUMBER_OF (buffer));

				r_ctrl_setstring (hwnd, IDC_RULE_PORT_HINT, buffer);
				SetPropW (GetDlgItem (hwnd, IDC_RULE_PORT_HINT), L"r_textstyle", (HANDLE)R_TEXTSTYLE_HINT);
			}

			r_ctrl_enable (hwnd, IDC_RULE_PORT_ID, is_ports);

			if (is_edit)
			{
				row = editor_getrow (context->hwnd, context->listview_id, context->item_id);

				if (row)
				{
					if (row->is_invalid)
					{
						r_ctrl_setstring (hwnd, IDC_RULE_ADDRESS_ID, row->raw->buffer);
					}
					else
					{
						if (row->address)
							r_ctrl_setstring (hwnd, IDC_RULE_ADDRESS_ID, row->address->buffer);

						if (row->port)
							r_ctrl_setstring (hwnd, IDC_RULE_PORT_ID, row->port->buffer);
					}
				}
			}

			r_ctrl_setstring (hwnd, IDC_SAVE, r_locale_getstring (IDS_SAVE));
			r_ctrl_setstring (hwnd, IDC_CLOSE, r_locale_getstring (IDS_CANCEL));

			editor_entry_enablesave (hwnd);

			theme_initialize (hwnd, r_theme_isenabled ());

			SendMessageW (hwnd, WM_NEXTDLGCTL, (WPARAM)GetDlgItem (hwnd, IDC_RULE_ADDRESS_ID), TRUE);

			break;
		}

		case WM_CLOSE:
		{
			EndDialog (hwnd, 0);
			break;
		}

		case WM_DESTROY:
		{
			editor_setcontext (hwnd, NULL);
			break;
		}

		case WM_PAINT:
		{
			PAINTSTRUCT ps;
			HDC hdc;

			hdc = BeginPaint (hwnd, &ps);

			if (!hdc)
				break;

			r_dc_drawwindow (hdc, hwnd);

			EndPaint (hwnd, &ps);

			break;
		}

		case WM_DPICHANGED:
		{
			r_wnd_message_dpichanged (hwnd, wparam, lparam);
			break;
		}

		case WM_SETTINGCHANGE:
		{
			r_wnd_message_settingchange (hwnd, wparam, lparam);
			break;
		}

		case WM_HELP:
		{
			help_opencontext (HELP_CONTEXT_DIALOG, IDD_EDITOR_ADDRULE);

			SetWindowLongPtrW (hwnd, DWLP_MSGRESULT, TRUE);

			return TRUE;
		}

		case WM_COMMAND:
		{
			INT ctrl_id = LOWORD (wparam);
			INT notify_code = HIWORD (wparam);

			if (notify_code == EN_CHANGE)
			{
				editor_entry_enablesave (hwnd);

				if (r_ctrl_getstringlength (hwnd, ctrl_id) > RULE_RULE_CCH_MAX)
					r_ctrl_showballoontip (hwnd, ctrl_id, 0, NULL, r_locale_getstring (IDS_LIMIT_REACHED));

				return FALSE;
			}
			else if (notify_code == EN_KILLFOCUS)
			{
				if (ctrl_id == IDC_RULE_ADDRESS_ID)
					editor_entry_distribute (hwnd);

				return FALSE;
			}
			else if (notify_code == EN_MAXTEXT)
			{
				r_ctrl_showballoontip (hwnd, ctrl_id, 0, NULL, r_locale_getstring (IDS_LIMIT_REACHED));

				return FALSE;
			}

			switch (ctrl_id)
			{
				case IDOK:
				case IDC_SAVE:
				{
					if (!r_ctrl_isenabled (hwnd, IDC_SAVE))
						return FALSE;

					context = editor_getcontext (hwnd);

					if (!context)
						return FALSE;

					if (!editor_entry_save (hwnd, context))
						return FALSE;

					EndDialog (hwnd, 1);

					break;
				}

				case IDCANCEL:
				case IDC_CLOSE:
				{
					EndDialog (hwnd, 0);
					break;
				}
			}

			break;
		}
	}

	return FALSE;
}

// the IPv6 extension headers 43/44/60 and 59 (no next header) are left out: on the ALE layers they
// are never the protocol of a socket
static const UINT8 s_protocols_default[] = {
	IPPROTO_ICMP,
	IPPROTO_IGMP,
	IPPROTO_GGP,
	IPPROTO_IPV4,
	IPPROTO_ST,
	IPPROTO_TCP,
	IPPROTO_CBT,
	IPPROTO_EGP,
	IPPROTO_IGP,
	IPPROTO_PUP,
	IPPROTO_UDP,
	IPPROTO_IDP,
	IPPROTO_RDP,
	IPPROTO_DCCP,
	IPPROTO_IPV6,
	IPPROTO_RSVP,
	IPPROTO_GRE,
	IPPROTO_ESP,
	IPPROTO_AH,
	IPPROTO_ICMPV6,
	IPPROTO_ND,
	IPPROTO_ICLFXBM,
	IPPROTO_OSPF,
	IPPROTO_PIM,
	IPPROTO_IPCOMP,
	IPPROTO_VRRP,
	IPPROTO_PGM,
	IPPROTO_L2TP,
	IPPROTO_SCTP,
	IPPROTO_MOBILITY,
	IPPROTO_UDPLITE,
	IPPROTO_MPLS_IN_IP,
	IPPROTO_HIP,
	IPPROTO_SHIM6,
	IPPROTO_RAW,
};

// value of CFG_EDITOR_PROTOCOLS for an empty choice; not set means the default list above
#define PROTOCOLS_CONFIG_NONE L"none"

BOOLEAN editor_protocol_isextheader (
	_In_ UINT8 proto
)
{
	return (proto == IPPROTO_ROUTING || proto == IPPROTO_FRAGMENT || proto == IPPROTO_NONE || proto == IPPROTO_DSTOPTS);
}

VOID editor_protocol_format (
	_In_ UINT8 proto,
	_Out_writes_ (buffer_length) LPWSTR buffer,
	_In_ ULONG_PTR buffer_length
)
{
	LPCWSTR proto_name;
	LPCWSTR format;

	proto_name = rules_xml_getprotoname (proto, AF_UNSPEC, NULL);

	if (proto_name)
	{
		r_str_printf (buffer, buffer_length, L"%s (%" TEXT (PRIu8) L")", proto_name, proto);

		return;
	}

	format = r_locale_getstring (IDS_PROTOCOL_NUMBER);

	if (!editor_isformatvalid (format, L'd'))
		format = L"Protocol %d";

	r_str_printf (buffer, buffer_length, format, (INT)proto);
}

VOID editor_protocol_getdefault (
	_Out_writes_ (PROTOCOLS_COUNT) PBOOLEAN offered
)
{
	RtlZeroMemory (offered, PROTOCOLS_COUNT * sizeof (BOOLEAN));

	for (ULONG_PTR i = 0; i < RTL_NUMBER_OF (s_protocols_default); i++)
		offered[s_protocols_default[i]] = TRUE;
}

static BOOLEAN editor_protocol_parsenumber (
	_Inout_ LPCWSTR* ptr,
	_Out_ PULONG value
)
{
	ULONG number = 0;
	ULONG digits = 0;

	while (**ptr >= L'0' && **ptr <= L'9')
	{
		if (digits++ < 4)
			number = (number * 10) + (**ptr - L'0');

		*ptr += 1;
	}

	*value = number;

	return (digits != 0 && digits <= 3 && number >= 1 && number < PROTOCOLS_COUNT);
}

VOID editor_protocol_load (
	_Out_writes_ (PROTOCOLS_COUNT) PBOOLEAN offered
)
{
	PR_STRING string;
	LPCWSTR ptr;
	ULONG first, last;
	BOOLEAN is_valid = FALSE;

	RtlZeroMemory (offered, PROTOCOLS_COUNT * sizeof (BOOLEAN));

	string = r_config_getstring (CFG_EDITOR_PROTOCOLS, NULL, NULL);

	if (string)
	{
		if (r_str_isequal2 (&string->sr, PROTOCOLS_CONFIG_NONE, TRUE))
		{
			is_valid = TRUE;
		}
		else
		{
			ptr = string->buffer;

			while (*ptr)
			{
				if (*ptr == L',' || *ptr == L' ')
				{
					ptr += 1;
					continue;
				}

				if (editor_protocol_parsenumber (&ptr, &first))
				{
					last = first;

					if (*ptr == L'-')
					{
						ptr += 1;

						if (!editor_protocol_parsenumber (&ptr, &last))
							last = 0;
					}

					if (last >= first && (*ptr == L',' || *ptr == L' ' || *ptr == UNICODE_NULL))
					{
						for (ULONG i = first; i <= last; i++)
							offered[i] = TRUE;

						is_valid = TRUE;

						continue;
					}
				}

				while (*ptr && *ptr != L',')
					ptr += 1;
			}
		}

		r_obj_dereference (string);
	}

	if (!is_valid)
		editor_protocol_getdefault (offered);
}

VOID editor_protocol_save (
	_In_reads_ (PROTOCOLS_COUNT) PBOOLEAN offered
)
{
	BOOLEAN default_offered[PROTOCOLS_COUNT];
	R_STRINGBUILDER sb;
	PR_STRING string;
	ULONG first;
	ULONG i;

	editor_protocol_getdefault (default_offered);

	// "any" (0) is not part of the choice
	if (RtlEqualMemory (offered + 1, default_offered + 1, (PROTOCOLS_COUNT - 1) * sizeof (BOOLEAN)))
	{
		r_config_setstring (CFG_EDITOR_PROTOCOLS, NULL, NULL);

		return;
	}

	r_obj_initializestringbuilder (&sb, 256);

	for (i = 1; i < PROTOCOLS_COUNT; i++)
	{
		if (!offered[i])
			continue;

		first = i;

		while (i + 1 < PROTOCOLS_COUNT && offered[i + 1])
			i += 1;

		if (!r_obj_isstringempty (sb.string))
			r_obj_appendstringbuilder (&sb, L",");

		if (i == first)
		{
			r_obj_appendstringbuilderformat (&sb, L"%" TEXT (PR_ULONG), first);
		}
		else
		{
			r_obj_appendstringbuilderformat (&sb, L"%" TEXT (PR_ULONG) L"-%" TEXT (PR_ULONG), first, i);
		}
	}

	string = r_obj_finalstringbuilder (&sb);

	r_config_setstring (CFG_EDITOR_PROTOCOLS, r_obj_isstringempty (string) ? PROTOCOLS_CONFIG_NONE : string->buffer, NULL);

	r_obj_deletestringbuilder (&sb);
}

static VOID editor_initprotocols (
	_In_ HWND hwnd,
	_In_ PEDITOR_CONTEXT context
)
{
	BOOLEAN offered[PROTOCOLS_COUNT];
	WCHAR buffer[0x100];
	INT item_id = 1;

	editor_protocol_load (offered);

	r_ctrl_setstring (hwnd, IDC_RULE_PROTOCOL, r_locale_getstring (IDS_PROTOCOL));

	r_combobox_insertitem (hwnd, IDC_RULE_PROTOCOL_ID, 0, r_locale_getstring (IDS_ANY), 0);

	for (ULONG i = 1; i < PROTOCOLS_COUNT; i++)
	{
		if (!offered[i])
			continue;

		editor_protocol_format ((UINT8)i, buffer, RTL_NUMBER_OF (buffer));

		r_combobox_insertitem (hwnd, IDC_RULE_PROTOCOL_ID, item_id++, buffer, (LPARAM)i);
	}

	// a protocol that is not offered gets an entry of its own, or saving would change it
	if (!r_combobox_setcurrentitembylparam (hwnd, IDC_RULE_PROTOCOL_ID, (LPARAM)context->ptr_rule->protocol))
	{
		editor_protocol_format (context->ptr_rule->protocol, buffer, RTL_NUMBER_OF (buffer));

		r_combobox_insertitem (hwnd, IDC_RULE_PROTOCOL_ID, item_id, buffer, (LPARAM)context->ptr_rule->protocol);

		r_combobox_setcurrentitembylparam (hwnd, IDC_RULE_PROTOCOL_ID, (LPARAM)context->ptr_rule->protocol);
	}

	r_ctrl_enable (hwnd, IDC_RULE_PROTOCOL_ID, !context->ptr_rule->is_readonly);
}

static VOID editor_setruletips (
	_In_ HWND hwnd,
	_In_ INT add_id,
	_In_ INT edit_id,
	_In_ INT delete_id
)
{
	WCHAR buffer[128];
	HWND htip;
	INT ids[3];
	ULONG i;

	htip = r_ctrl_createtip (hwnd);

	if (!htip)
		return;

	ids[0] = add_id;
	ids[1] = edit_id;
	ids[2] = delete_id;

	for (i = 0; i < RTL_NUMBER_OF (ids); i++)
	{
		if (GetDlgItemTextW (hwnd, ids[i], buffer, RTL_NUMBER_OF (buffer)))
			r_ctrl_settiptext (htip, hwnd, ids[i], buffer);
	}
}

static VOID editor_redrawsegments (
	_In_ HWND hwnd,
	_In_ INT ctrl_id
)
{
	static const INT segments[][2] = {
		{IDC_RULE_DIRECTION_OUT, IDC_RULE_DIRECTION_ANY},
		{IDC_RULE_ACTION_BLOCK, IDC_RULE_ACTION_ALLOW},
		{IDC_RULE_VERSION_ANY, IDC_RULE_VERSION_V6},
	};

	for (ULONG_PTR i = 0; i < RTL_NUMBER_OF (segments); i++)
	{
		if (ctrl_id >= segments[i][0] && ctrl_id <= segments[i][1])
			ctrl_redrawsegments (hwnd, segments[i][0], segments[i][1]);
	}
}

static VOID editor_enablecontrols (
	_In_ HWND hwnd,
	_In_ INT first_id,
	_In_ INT last_id,
	_In_ BOOLEAN is_enable
)
{
	for (INT id = first_id; id <= last_id; id++)
		r_ctrl_enable (hwnd, id, is_enable);
}

static VOID editor_initrulecontrols (
	_In_ HWND hwnd,
	_In_ PEDITOR_CONTEXT context
)
{
	if (GetDlgItem (hwnd, IDC_RULE_NAME_ID))
	{
		r_ctrl_setstring (hwnd, IDC_RULE_TITLE_DESCRIPTION, r_locale_getstring (IDS_EDITOR_DESCRIPTION));
		r_ctrl_setstring (hwnd, IDC_RULE_NAME, r_locale_getstring (IDS_NAME));

		if (!r_obj_isstringempty (context->ptr_rule->name))
			r_ctrl_setstringlength (hwnd, IDC_RULE_NAME_ID, &context->ptr_rule->name->sr);

		r_ctrl_setreadonly (hwnd, IDC_RULE_NAME_ID, !!context->ptr_rule->is_readonly);
		r_ctrl_settextlimit (hwnd, IDC_RULE_NAME_ID, RULE_NAME_CCH_MAX - 1);
	}

	if (GetDlgItem (hwnd, IDC_RULE_COMMENT_ID))
	{
		r_ctrl_setstring (hwnd, IDC_RULE_COMMENT, r_locale_getstring (IDS_COMMENT));

		if (!r_obj_isstringempty (context->ptr_rule->comment))
			r_ctrl_setstringlength (hwnd, IDC_RULE_COMMENT_ID, &context->ptr_rule->comment->sr);

		r_ctrl_enable (hwnd, IDC_RULE_COMMENT_ID, !context->ptr_rule->is_readonly);
		r_ctrl_settextlimit (hwnd, IDC_RULE_COMMENT_ID, RULE_RULE_CCH_MAX - 1);
	}

	if (GetDlgItem (hwnd, IDC_RULE_DIRECTION))
	{
		r_ctrl_setstring (hwnd, IDC_RULE_DIRECTION, r_locale_getstring (IDS_DIRECTION));

		ctrl_setsegments (hwnd, IDC_RULE_DIRECTION_OUT, IDC_RULE_DIRECTION_ANY, R_SEGMENT_NEUTRAL, R_SEGMENT_NEUTRAL);

		r_ctrl_setstring (hwnd, IDC_RULE_DIRECTION_OUT, r_locale_getstring (IDS_DIRECTION_1));
		r_ctrl_setstring (hwnd, IDC_RULE_DIRECTION_IN, r_locale_getstring (IDS_DIRECTION_2));
		r_ctrl_setstring (hwnd, IDC_RULE_DIRECTION_ANY, r_locale_getstring (IDS_DIRECTION_3));

		ctrl_fitsegments (hwnd, IDC_RULE_DIRECTION_OUT, IDC_RULE_DIRECTION_ANY);

		r_ctrl_checkradio (
			hwnd,
			IDC_RULE_DIRECTION_OUT, IDC_RULE_DIRECTION_ANY,
			(context->ptr_rule->direction == FWP_DIRECTION_INBOUND) ? IDC_RULE_DIRECTION_IN :
			(context->ptr_rule->direction == FWP_DIRECTION_OUTBOUND) ? IDC_RULE_DIRECTION_OUT : IDC_RULE_DIRECTION_ANY
		);

		editor_enablecontrols (hwnd, IDC_RULE_DIRECTION_OUT, IDC_RULE_DIRECTION_ANY, !context->ptr_rule->is_readonly);
	}

	if (GetDlgItem (hwnd, IDC_RULE_ACTION))
	{
		r_ctrl_setstring (hwnd, IDC_RULE_ACTION, r_locale_getstring (IDS_ACTION));

		ctrl_setsegments (hwnd, IDC_RULE_ACTION_BLOCK, IDC_RULE_ACTION_ALLOW, R_SEGMENT_BLOCK, R_SEGMENT_ALLOW);

		r_ctrl_setstring (hwnd, IDC_RULE_ACTION_BLOCK, r_locale_getstring (IDS_ACTION_BLOCK));
		r_ctrl_setstring (hwnd, IDC_RULE_ACTION_ALLOW, r_locale_getstring (IDS_ACTION_ALLOW));

		ctrl_fitsegments (hwnd, IDC_RULE_ACTION_BLOCK, IDC_RULE_ACTION_ALLOW);

		r_ctrl_checkradio (
			hwnd,
			IDC_RULE_ACTION_BLOCK, IDC_RULE_ACTION_ALLOW,
			(context->ptr_rule->action == FWP_ACTION_PERMIT) ? IDC_RULE_ACTION_ALLOW : IDC_RULE_ACTION_BLOCK
		);

		editor_enablecontrols (hwnd, IDC_RULE_ACTION_BLOCK, IDC_RULE_ACTION_ALLOW, !context->ptr_rule->is_readonly);
	}

	if (GetDlgItem (hwnd, IDC_RULE_PROTOCOL_ID))
		editor_initprotocols (hwnd, context);

	if (GetDlgItem (hwnd, IDC_RULE_VERSION_ANY))
	{
		r_ctrl_setstring (hwnd, IDC_RULE_VERSION, r_locale_getstring (IDS_PORTVERSION));

		ctrl_setsegments (hwnd, IDC_RULE_VERSION_ANY, IDC_RULE_VERSION_V6, R_SEGMENT_NEUTRAL, R_SEGMENT_NEUTRAL);

		r_ctrl_setstring (hwnd, IDC_RULE_VERSION_ANY, r_locale_getstring (IDS_ANY));
		r_ctrl_setstring (hwnd, IDC_RULE_VERSION_V4, L"IPv4");
		r_ctrl_setstring (hwnd, IDC_RULE_VERSION_V6, L"IPv6");

		ctrl_fitsegments (hwnd, IDC_RULE_VERSION_ANY, IDC_RULE_VERSION_V6);

		r_ctrl_checkradio (
			hwnd,
			IDC_RULE_VERSION_ANY, IDC_RULE_VERSION_V6,
			(context->ptr_rule->af == AF_INET) ? IDC_RULE_VERSION_V4 :
			(context->ptr_rule->af == AF_INET6) ? IDC_RULE_VERSION_V6 : IDC_RULE_VERSION_ANY
		);

		editor_enablecontrols (hwnd, IDC_RULE_VERSION_ANY, IDC_RULE_VERSION_V6, !context->ptr_rule->is_readonly);
	}

	if (GetDlgItem (hwnd, IDC_RULE_REMOTE_ID))
	{
		r_ctrl_setstring (hwnd, IDC_RULE_REMOTE, r_locale_getstring (IDS_DIRECTION_REMOTE));

		editor_initaddresslist (hwnd, IDC_RULE_REMOTE_ID, context->ptr_rule->rule_remote, !!context->ptr_rule->is_readonly);

		r_ctrl_setstringformat (hwnd, IDC_RULE_REMOTE_ADD, L"%s\u2026", r_locale_getstring (IDS_ADD));
		r_ctrl_setstringformat (hwnd, IDC_RULE_REMOTE_EDIT, L"%s\u2026", r_locale_getstring (IDS_EDIT2));
		r_ctrl_setstringformat (hwnd, IDC_RULE_REMOTE_DELETE, L"%s\u2026", r_locale_getstring (IDS_DELETE));

		editor_enablebuttonicon (hwnd, IDC_RULE_REMOTE_ADD, IDP_ADD, IDP_ADD_GREY, !context->ptr_rule->is_readonly);
		editor_enablebuttonicon (hwnd, IDC_RULE_REMOTE_EDIT, IDP_PENCIL, IDP_PENCIL_GREY, FALSE);
		editor_enablebuttonicon (hwnd, IDC_RULE_REMOTE_DELETE, IDP_BLOCK, IDP_BLOCK_GREY, FALSE);

		editor_setruletips (hwnd, IDC_RULE_REMOTE_ADD, IDC_RULE_REMOTE_EDIT, IDC_RULE_REMOTE_DELETE);
	}

	if (GetDlgItem (hwnd, IDC_RULE_LOCAL_ID))
	{
		r_ctrl_setstring (hwnd, IDC_RULE_LOCAL, r_locale_getstring (IDS_DIRECTION_LOCAL));

		editor_initaddresslist (hwnd, IDC_RULE_LOCAL_ID, context->ptr_rule->rule_local, !!context->ptr_rule->is_readonly);

		r_ctrl_setstringformat (hwnd, IDC_RULE_LOCAL_ADD, L"%s\u2026", r_locale_getstring (IDS_ADD));
		r_ctrl_setstringformat (hwnd, IDC_RULE_LOCAL_EDIT, L"%s\u2026", r_locale_getstring (IDS_EDIT2));
		r_ctrl_setstringformat (hwnd, IDC_RULE_LOCAL_DELETE, L"%s\u2026", r_locale_getstring (IDS_DELETE));

		editor_enablebuttonicon (hwnd, IDC_RULE_LOCAL_ADD, IDP_ADD, IDP_ADD_GREY, !context->ptr_rule->is_readonly);
		editor_enablebuttonicon (hwnd, IDC_RULE_LOCAL_EDIT, IDP_PENCIL, IDP_PENCIL_GREY, FALSE);
		editor_enablebuttonicon (hwnd, IDC_RULE_LOCAL_DELETE, IDP_BLOCK, IDP_BLOCK_GREY, FALSE);

		editor_setruletips (hwnd, IDC_RULE_LOCAL_ADD, IDC_RULE_LOCAL_EDIT, IDC_RULE_LOCAL_DELETE);
	}
}

typedef struct EDITOR_RULE_APP
{
	ULONG_PTR id_code;
	PR_STRING name;
	BOOLEAN is_enabled;
	BOOLEAN is_listed;
} EDITOR_RULE_APP, *PEDITOR_RULE_APP;

C_ASSERT (sizeof (ULONG_PTR) > sizeof (ULONG)); // EDITOR_MISSINGROW lies above every app hash

_Ret_maybenull_
static PR_LIST editor_createmissingpaths (
	_In_ PITEM_RULE ptr_rule
)
{
	R_STRINGREF remaining_part, first_part;
	PR_LIST paths = NULL;

	if (r_obj_isstringempty (ptr_rule->apps_unresolved))
		return NULL;

	r_obj_initializestringref2 (&remaining_part, &ptr_rule->apps_unresolved->sr);

	while (remaining_part.length != 0)
	{
		r_str_splitatchar (&remaining_part, DIVIDER_APP[0], &first_part, &remaining_part);

		if (!first_part.length)
			continue;

		if (!paths)
			paths = r_obj_createlist (2, &r_obj_dereference);

		r_obj_addlistitem (paths, r_obj_createstring2 (&first_part), NULL);
	}

	return paths;
}

_Ret_maybenull_
PR_STRING editor_getmissingpath (
	_In_ HWND hwnd,
	_In_ ULONG_PTR id_code
)
{
	PEDITOR_CONTEXT context;
	PR_STRING path;
	PR_STRING string;

	if (!editor_ismissingrow (id_code))
		return NULL;

	context = editor_getcontext (hwnd);

	if (!context || !context->missing_paths || id_code - EDITOR_MISSINGROW >= r_obj_getlistsize (context->missing_paths))
		return NULL;

	path = (PR_STRING)r_obj_getlistitem (context->missing_paths, id_code - EDITOR_MISSINGROW);

	if (!path)
		return NULL;

	if (autorule_expandvariables (&path->sr, &string))
		return string;

	return r_obj_reference (path);
}

_Ret_maybenull_
PITEM_RULE editor_getapprule (
	_In_ HWND hwnd,
	_In_ ULONG_PTR rule_idx
)
{
	PEDITOR_CONTEXT context;
	PR_OBJECT_POINTER object_ptr;

	context = editor_getcontext (hwnd);

	if (!context || !context->app_rules)
		return NULL;

	object_ptr = r_obj_findhashtable (context->app_rules, rule_idx);

	if (!object_ptr)
		return NULL;

	return (PITEM_RULE)r_obj_referencesafe (object_ptr->object_body);
}

_Ret_maybenull_
static PR_STRING editor_getcheckedmissing (
	_In_ HWND hwnd,
	_In_ PEDITOR_CONTEXT context
)
{
	R_STRINGBUILDER sb;
	PR_STRING path;
	PR_STRING string;
	ULONG_PTR id_code;

	if (!context->missing_paths)
		return NULL;

	r_obj_initializestringbuilder (&sb, 0);

	for (INT i = 0; i < r_listview_getitemcount (hwnd, IDC_RULE_APPS_ID); i++)
	{
		id_code = listview_getitemcontext (hwnd, IDC_RULE_APPS_ID, i);

		if (!editor_ismissingrow (id_code) || !r_listview_isitemchecked (hwnd, IDC_RULE_APPS_ID, i))
			continue;

		path = (PR_STRING)r_obj_getlistitem (context->missing_paths, id_code - EDITOR_MISSINGROW);

		if (!path)
			continue;

		if (!r_obj_isstringempty2 (sb.string))
			r_obj_appendstringbuilder (&sb, DIVIDER_APP);

		r_obj_appendstringbuilder2 (&sb, &path->sr);
	}

	if (r_obj_isstringempty2 (sb.string))
	{
		r_obj_deletestringbuilder (&sb);

		return NULL;
	}

	string = r_obj_finalstringbuilder (&sb);

	return string;
}

static VOID editor_getmissingdispinfo (
	_In_ HWND hwnd,
	_In_ ULONG_PTR id_code,
	_Inout_ LPNMLVDISPINFOW lpnmlv
)
{
	PR_STRING path;

	if ((lpnmlv->item.mask & LVIF_TEXT) == LVIF_TEXT && lpnmlv->item.cchTextMax > 0)
	{
		path = editor_getmissingpath (hwnd, id_code);

		if (path)
		{
			r_str_copy (lpnmlv->item.pszText, lpnmlv->item.cchTextMax, r_path_getbasename (&path->sr));

			r_obj_dereference (path);
		}
	}

	if ((lpnmlv->item.mask & LVIF_IMAGE) == LVIF_IMAGE)
		lpnmlv->item.iImage = icons_getdefaultapp_id (DATA_APP_REGULAR);

	if ((lpnmlv->item.mask & LVIF_GROUPID) == LVIF_GROUPID)
		lpnmlv->item.iGroupId = listview_isitemhidden (lpnmlv->item.lParam) ? LV_HIDDEN_GROUP_ID : EDITOR_MISSING_GROUP_ID;
}

static BOOLEAN editor_ismissingitemdraw (
	_In_ LPNMLVCUSTOMDRAW lpnmlv
)
{
	if (lpnmlv->nmcd.dwDrawStage != CDDS_ITEMPREPAINT && lpnmlv->nmcd.dwDrawStage != CDDS_ITEMPOSTPAINT)
		return FALSE;

	if (lpnmlv->dwItemType != LVCDI_ITEM || !lpnmlv->nmcd.lItemlParam)
		return FALSE;

	return editor_ismissingrow (listview_getcontextcode (lpnmlv->nmcd.lItemlParam));
}

static LONG_PTR editor_drawmissingrow (
	_In_ HWND hwnd,
	_In_ LPNMLVCUSTOMDRAW lpnmlv
)
{
	PR_STRING directory;
	PR_STRING path;
	COLORREF new_clr = 0;
	RECT rect = {0};
	SIZE size = {0};
	LPCWSTR name;
	LONG dpi_value;

	if (!r_theme_ishighcontrast () && r_config_getboolean (CFG_HIGHLIGHT_INVALID, TRUE, CFG_SECTION_COLORS))
		new_clr = colors_getvalue (config.color_invalid);

	if (lpnmlv->nmcd.dwDrawStage == CDDS_ITEMPREPAINT)
	{
		if (!new_clr)
			return CDRF_NOTIFYPOSTPAINT;

		lpnmlv->clrText = r_dc_getcolorbrightness (new_clr);
		lpnmlv->clrTextBk = new_clr;

		r_dc_fillrect (lpnmlv->nmcd.hdc, &lpnmlv->nmcd.rc, new_clr);

		return CDRF_NEWFONT | CDRF_NOTIFYPOSTPAINT;
	}

	path = editor_getmissingpath (hwnd, listview_getcontextcode (lpnmlv->nmcd.lItemlParam));

	if (!path)
		return CDRF_DODEFAULT;

	directory = r_path_getbasedirectory (&path->sr);
	name = r_path_getbasename (&path->sr);

	rect.left = LVIR_LABEL;

	if (directory && SendMessageW (lpnmlv->nmcd.hdr.hwndFrom, LVM_GETITEMRECT, (WPARAM)lpnmlv->nmcd.dwItemSpec, (LPARAM)&rect))
	{
		dpi_value = r_dc_getwindowdpi (lpnmlv->nmcd.hdr.hwndFrom);

		GetTextExtentPoint32W (lpnmlv->nmcd.hdc, name, (INT)r_str_getlength (name), &size);

		rect.left += size.cx + r_dc_getdpi (16, dpi_value);
		rect.right -= r_dc_getdpi (6, dpi_value);

		if (rect.right > rect.left)
		{
			SetBkMode (lpnmlv->nmcd.hdc, TRANSPARENT);
			SetTextColor (lpnmlv->nmcd.hdc, new_clr ? r_dc_getcolorbrightness (new_clr) : (COLORREF)SendMessageW (lpnmlv->nmcd.hdr.hwndFrom, LVM_GETTEXTCOLOR, 0, 0));

			DrawTextW (lpnmlv->nmcd.hdc, directory->buffer, (INT)r_str_getlength2 (&directory->sr), &rect, DT_RIGHT | DT_SINGLELINE | DT_VCENTER | DT_PATH_ELLIPSIS | DT_NOPREFIX);
		}
	}

	if (directory)
		r_obj_dereference (directory);

	r_obj_dereference (path);

	return CDRF_DODEFAULT;
}

static BOOLEAN editor_hasmissinggroup (
	_In_ PEDITOR_CONTEXT context
)
{
	return context->missing_paths || (context->missing_apps && !r_obj_isempty (context->missing_apps));
}

static VOID editor_addmissinggroup (
	_In_ HWND hwnd
)
{
	LVGROUP lvg = {0};

	lvg.cbSize = sizeof (lvg);
	lvg.mask = LVGF_GROUPID | LVGF_HEADER | LVGF_STATE;
	lvg.iGroupId = EDITOR_MISSING_GROUP_ID;
	lvg.pszHeader = L"";
	lvg.state = LVGS_COLLAPSIBLE;
	lvg.stateMask = LVGS_COLLAPSIBLE;

	SendDlgItemMessageW (hwnd, IDC_RULE_APPS_ID, LVM_INSERTGROUP, 0, (LPARAM)&lvg);
}

static VOID editor_filterchecklist (_In_ HWND hwnd, _In_ INT listview_id);

static VOID editor_checkmissingapp (
	_In_ HWND hwnd,
	_In_ PEDITOR_CONTEXT context,
	_In_ ULONG app_hash
)
{
	PITEM_APP ptr_app = rulesfile_getappitem (app_hash);

	if (!ptr_app)
		return;

	if (!rulesfile_isappexists (ptr_app))
	{
		if (!editor_hasmissinggroup (context))
			editor_addmissinggroup (hwnd);

		if (!context->missing_apps)
			context->missing_apps = r_obj_createhashtable (sizeof (SHORT), 0x02, NULL);

		r_obj_addhashtableitem (context->missing_apps, app_hash, NULL);
	}

	r_obj_dereference (ptr_app);
}

static int __cdecl editor_compareapps (
	_In_ PVOID context,
	_In_ const void *first,
	_In_ const void *second
)
{
	const EDITOR_RULE_APP *a = first;
	const EDITOR_RULE_APP *b = second;
	LONG result;

	if (a->is_enabled != b->is_enabled)
		return a->is_enabled ? -1 : 1;

	result = listsort_comparetext (a->name ? a->name->buffer : NULL, b->name ? b->name->buffer : NULL);

	return listsort_compare (result, 0, (ULONG)a->id_code, (ULONG)b->id_code, *(PBOOLEAN)context, FALSE);
}

static VOID editor_sortapps (
	_In_ HWND hwnd,
	_In_ PR_ARRAY apps
)
{
	WCHAR section[0x80];
	ULONG_PTR count = r_obj_getarraysize (apps);
	PEDITOR_RULE_APP rows;
	BOOLEAN descending;

	r_str_printf (section, RTL_NUMBER_OF (section), CFG_SECTION_LISTVIEW_FORMAT, IDC_RULE_APPS_ID);
	descending = r_config_getboolean (CFG_SORT_IS_DESCENDING, FALSE, section);
	r_listview_setcolumnsortindex (hwnd, IDC_RULE_APPS_ID, 0, descending ? -1 : 1);

	if (count < 2)
		return;

	rows = r_obj_getarrayitem (apps, 0);

	for (ULONG_PTR i = 0; i < count; i++)
	{
		if (editor_ismissingrow (rows[i].id_code))
		{
			PR_STRING path = editor_getmissingpath (hwnd, rows[i].id_code);

			if (path)
			{
				rows[i].name = r_obj_createstring (r_path_getbasename (&path->sr));
				r_obj_dereference (path);
			}
		}
		else
		{
			PITEM_APP app = rulesfile_getappitem ((ULONG)rows[i].id_code);

			if (app)
			{
				rows[i].name = appinfo_getdisplayname (app);
				r_obj_dereference (app);
			}
		}
	}

	qsort_s (rows, count, sizeof (EDITOR_RULE_APP), &editor_compareapps, &descending);

	for (ULONG_PTR i = 0; i < count; i++)
		r_obj_clearreference ((PVOID_PTR)&rows[i].name);
}

static VOID editor_loadruleapps (
	_In_ HWND hwnd,
	_In_ PEDITOR_CONTEXT context,
	_In_ BOOLEAN timed
)
{
	LARGE_INTEGER frequency, start, now;
	PEDITOR_RULE_APP item;
	LPARAM row;
	INT index;

	QueryPerformanceFrequency (&frequency);
	QueryPerformanceCounter (&start);

	if (!context->next_app)
	{
		SendDlgItemMessageW (hwnd, IDC_RULE_APPS_ID, WM_SETREDRAW, FALSE, 0);
		editor_sortapps (hwnd, context->pending_apps);
	}

	while (context->next_app < r_obj_getarraysize (context->pending_apps))
	{
		item = r_obj_getarrayitem (context->pending_apps, context->next_app++);

		if (item->is_listed)
			editor_checkmissingapp (hwnd, context, (ULONG)item->id_code);

		listview_lock (hwnd, IDC_RULE_APPS_ID);

		row = listview_createcontext (item->id_code);
		index = r_listview_additem (hwnd, IDC_RULE_APPS_ID, (INT)context->next_app - 1, LPSTR_TEXTCALLBACK, I_IMAGECALLBACK, I_GROUPIDCALLBACK, row);

		if (index == INT_ERROR)
			listview_destroycontext ((PITEM_LISTVIEW_CONTEXT)row);

		if (index == INT_ERROR || (item->is_enabled && !r_listview_setitemcheck (hwnd, IDC_RULE_APPS_ID, index, TRUE)))
		{
			listview_unlock (hwnd, IDC_RULE_APPS_ID);
			KillTimer (hwnd, EDITOR_APPS_TIMER);
			SendDlgItemMessageW (hwnd, IDC_RULE_APPS_ID, WM_SETREDRAW, TRUE, 0);
			r_log (LOG_LEVEL_ERROR, NULL, TEXT (__FUNCTION__), STATUS_UNSUCCESSFUL, NULL);
			return;
		}

		listview_unlock (hwnd, IDC_RULE_APPS_ID);

		if (timed && context->next_app < r_obj_getarraysize (context->pending_apps) && QueryPerformanceCounter (&now) && (now.QuadPart - start.QuadPart) * 1000 >= frequency.QuadPart * 6)
			return;
	}

	KillTimer (hwnd, EDITOR_APPS_TIMER);

	r_obj_clearreference ((PVOID_PTR)&context->pending_apps);

	r_listview_setcolumn (hwnd, IDC_RULE_APPS_ID, 0, NULL, -100);

	if (r_ctrl_getstringlength (hwnd, IDC_SEARCH) || r_ctrl_isbuttonchecked (hwnd, IDC_SHOW_SELECTION_ONLY))
		editor_filterchecklist (hwnd, IDC_RULE_APPS_ID);
	else
		listview_refreshgroups (hwnd, IDC_RULE_APPS_ID);

	SendDlgItemMessageW (hwnd, IDC_RULE_APPS_ID, WM_SETREDRAW, TRUE, 0);
	r_ctrl_enable (hwnd, IDC_RULE_APPS_ID, TRUE);
}

static VOID editor_initruleapps (
	_In_ HWND hwnd,
	_In_ PEDITOR_CONTEXT context
)
{
	EDITOR_RULE_APP item = {0};
	PITEM_APP ptr_app = NULL;
	PR_ARRAY apps;
	ULONG_PTR enum_key = 0;

	r_ctrl_setstring (hwnd, IDC_SHOW_SELECTION_ONLY, r_locale_getstring (IDS_SHOW_SELECTION_ONLY));

	listview_setview (hwnd, IDC_RULE_APPS_ID);

	r_listview_setstyle (hwnd, IDC_RULE_APPS_ID, LVS_EX_CHECKBOXES | LVS_EX_FULLROWSELECT | LVS_EX_INFOTIP | LVS_EX_LABELTIP | LVS_EX_DOUBLEBUFFER, TRUE);

	r_listview_addcolumn (hwnd, IDC_RULE_APPS_ID, 0, r_locale_getstring (IDS_NAME), 100, LVCFMT_LEFT);

	r_listview_addgroup (hwnd, IDC_RULE_APPS_ID, 0, L"", 0, LVGS_COLLAPSIBLE, LVGS_COLLAPSIBLE);
	r_listview_addgroup (hwnd, IDC_RULE_APPS_ID, 1, L"", 0, LVGS_COLLAPSIBLE, LVGS_COLLAPSIBLE);
	r_listview_addgroup (hwnd, IDC_RULE_APPS_ID, 2, L"", 0, LVGS_COLLAPSIBLE, LVGS_COLLAPSIBLE);
	r_listview_addgroup (hwnd, IDC_RULE_APPS_ID, LV_HIDDEN_GROUP_ID, L"", 0, LVGS_COLLAPSED | LVGS_HIDDEN, LVGS_COLLAPSED | LVGS_HIDDEN);

	autoruleui_setopenstep (L"apps of the connection rule");

	// read under the lock, inserted after it: inserting makes the listview send LVN_GETDISPINFO and
	// LVN_ITEMCHANGED at once, whose handlers take lock_apps shared again on this thread; with an
	// exclusive waiter queued in between, that nested acquire would wait forever
	apps = r_obj_createarray (sizeof (EDITOR_RULE_APP), 0x40, NULL);

	r_queuedlock_acquireshared (&lock_rules);

	context->missing_paths = editor_createmissingpaths (context->ptr_rule);

	for (ULONG_PTR i = 0; context->missing_paths && i < r_obj_getlistsize (context->missing_paths); i++)
	{
		item.id_code = EDITOR_MISSINGROW + i;
		item.is_enabled = TRUE;
		context->pending_checked++;

		r_obj_addarrayitem (apps, &item, NULL);
	}

	r_queuedlock_acquireshared (&lock_apps);

	while (r_obj_enumhashtablepointer (g_apps_table, (PVOID_PTR)&ptr_app, NULL, &enum_key))
	{
		item.id_code = ptr_app->app_hash;
		item.is_listed = !!r_obj_findhashtable (context->ptr_rule->apps, ptr_app->app_hash);

		item.is_enabled = (item.is_listed || (context->ptr_rule->is_forservice && rulesfile_issystemhash (ptr_app->app_hash)));

		if (item.is_enabled)
			context->pending_checked++;

		r_obj_addarrayitem (apps, &item, NULL);
	}

	r_queuedlock_releaseshared (&lock_apps);

	r_queuedlock_releaseshared (&lock_rules);

	if (context->missing_paths)
		editor_addmissinggroup (hwnd);

	context->pending_apps = apps;

	r_ctrl_enable (hwnd, IDC_RULE_APPS_ID, FALSE);

	if (!SetTimer (hwnd, EDITOR_APPS_TIMER, 10, NULL))
		editor_loadruleapps (hwnd, context, FALSE);
}

// the control keeps the icon until the next call or editor_destroybuttonicon
VOID editor_setbuttonicon (
	_In_ HWND hwnd,
	_In_ INT ctrl_id,
	_In_ ULONG png_id,
	_In_ ULONG png_grey_id
)
{
	HBITMAP hbitmap = NULL;
	HICON hicon;
	HICON hicon_old;
	HWND hctrl;
	LONG icon_size;

	hctrl = GetDlgItem (hwnd, ctrl_id);

	if (!hctrl)
		return;

	if (!IsWindowEnabled (hctrl))
		png_id = png_grey_id;

	icon_size = r_dc_getsystemmetrics (SM_CXSMICON, r_dc_getwindowdpi (hwnd));

	if (!NT_SUCCESS (r_res_loadimage (r_sys_getimagebase (), L"PNG", MAKEINTRESOURCE (png_id), &GUID_ContainerFormatPng, icon_size, icon_size, &hbitmap)) || !hbitmap)
		return;

	hicon = r_dc_bitmaptoicon (hbitmap, icon_size, icon_size);

	DeleteObject (hbitmap);

	if (!hicon)
		return;

	hicon_old = (HICON)SendMessageW (hctrl, BM_GETIMAGE, IMAGE_ICON, 0);

	r_ctrl_seticon (hwnd, ctrl_id, hicon);

	if (hicon_old)
		DestroyIcon (hicon_old);
}

VOID editor_enablebuttonicon (
	_In_ HWND hwnd,
	_In_ INT ctrl_id,
	_In_ ULONG png_id,
	_In_ ULONG png_grey_id,
	_In_ BOOLEAN is_enable
)
{
	r_ctrl_enable (hwnd, ctrl_id, is_enable);

	editor_setbuttonicon (hwnd, ctrl_id, png_id, png_grey_id);
}

VOID editor_destroybuttonicon (
	_In_ HWND hwnd,
	_In_ INT ctrl_id
)
{
	HICON hicon;

	if (!GetDlgItem (hwnd, ctrl_id))
		return;

	hicon = (HICON)SendDlgItemMessageW (hwnd, ctrl_id, BM_GETIMAGE, IMAGE_ICON, 0);

	if (hicon)
		DestroyIcon (hicon);
}

static VOID editor_initappinfo (
	_In_ HWND hwnd,
	_In_ PEDITOR_CONTEXT context
)
{
	PR_STRING string;

	if (GetDlgItem (hwnd, IDC_APP_NAME))
		r_ctrl_setstring (hwnd, IDC_APP_NAME, r_locale_getstring (IDS_GENERAL));

	if (GetDlgItem (hwnd, IDC_APP_PATH))
		r_ctrl_setstring (hwnd, IDC_APP_PATH, r_locale_getstring (IDS_FILEPATH));

	if (GetDlgItem (hwnd, IDC_APP_COMMENT))
		r_ctrl_setstring (hwnd, IDC_APP_COMMENT, r_locale_getstring (IDS_COMMENT));

	if (GetDlgItem (hwnd, IDC_APP_ICON_ID))
	{
		context->hicon = icons_getsafeapp_hicon (context->ptr_app->app_hash);

		r_ctrl_seticon2 (hwnd, IDC_APP_ICON_ID, context->hicon);
	}

	if (GetDlgItem (hwnd, IDC_APP_NAME_ID))
	{
		string = appinfo_getdisplayname (context->ptr_app);

		if (string)
		{
			r_ctrl_setstringlength (hwnd, IDC_APP_NAME_ID, &string->sr);

			r_obj_dereference (string);
		}

		r_ctrl_settextmargin (hwnd, IDC_APP_NAME_ID, 0, 0);
	}

	if (GetDlgItem (hwnd, IDC_APP_COMMENT_ID))
	{
		r_ctrl_setstring (hwnd, IDC_APP_COMMENT_ID, r_obj_getstring (context->ptr_app->comment));

		r_ctrl_settextmargin (hwnd, IDC_APP_COMMENT_ID, 0, 0);
	}

	if (GetDlgItem (hwnd, IDC_APP_AUTORULE_ID))
	{
		string = autorule_getsourcetext (context->ptr_app);

		if (string)
		{
			r_ctrl_setstringlength (hwnd, IDC_APP_AUTORULE_ID, &string->sr);
			r_ctrl_settextmargin (hwnd, IDC_APP_AUTORULE_ID, 0, 0);

			r_obj_dereference (string);
		}
		else
		{
			ShowWindow (GetDlgItem (hwnd, IDC_APP_AUTORULE_ID), SW_HIDE);
		}
	}

	if (GetDlgItem (hwnd, IDC_APP_SIGNATURE_ID))
	{
		string = appinfo_getsignaturestring (context->ptr_app->app_hash);

		r_ctrl_setstringformat (
			hwnd,
			IDC_APP_SIGNATURE_ID,
			L"%s: %s",
			r_locale_getstring (IDS_SIGNATURE),
			r_obj_getstringordefault (string, r_locale_getstring (IDS_SIGN_UNSIGNED))
		);

		r_ctrl_settextmargin (hwnd, IDC_APP_NAME_ID, 0, 0);
		r_ctrl_settextmargin (hwnd, IDC_APP_SIGNATURE_ID, 0, 0);

		if (string)
			r_obj_dereference (string);
	}

	if (GetDlgItem (hwnd, IDC_APP_PATH_ID))
	{
		if (appinfo_isvalidpath (context->ptr_app->real_path))
		{
			r_ctrl_setstringlength (hwnd, IDC_APP_PATH_ID, &context->ptr_app->real_path->sr);
		}
		else
		{
			r_ctrl_enable (hwnd, IDC_APP_EXPLORE_ID, FALSE);
		}
	}

	if (GetDlgItem (hwnd, IDC_APP_HASH_ID))
	{
		r_ctrl_setstring (hwnd, IDC_APP_HASH_ID, r_obj_getstringordefault (context->ptr_app->hash, r_locale_getstring (IDS_APP_HASH_NOTCALCULATED)));
		r_ctrl_setstring (hwnd, IDC_APP_HASH_RECHECK_ID, r_locale_getstring (IDS_APP_HASH_CALCULATE));
		r_ctrl_enable (hwnd, IDC_APP_HASH_COPY_ID, !r_obj_isstringempty (context->ptr_app->hash));
	}

	if (GetDlgItem (hwnd, IDC_APP_EXPLORE_ID))
	{
		HWND htip = r_ctrl_createtip (hwnd);

		editor_setbuttonicon (hwnd, IDC_APP_EXPLORE_ID, IDP_FOLDER_GO, IDP_FOLDER_GO_GREY);

		if (GetDlgItem (hwnd, IDC_APP_HASH_COPY_ID))
			editor_setbuttonicon (hwnd, IDC_APP_HASH_COPY_ID, IDP_PAGE_COPY, IDP_PAGE_COPY_GREY);

		if (GetDlgItem (hwnd, IDC_APP_HASH_RECHECK_ID))
			editor_setbuttonicon (hwnd, IDC_APP_HASH_RECHECK_ID, IDP_CALCULATOR, IDP_CALCULATOR_GREY);

		if (htip)
		{
			r_ctrl_settiptext (htip, hwnd, IDC_APP_EXPLORE_ID, r_locale_getstring (IDS_EXPLORE));

			if (GetDlgItem (hwnd, IDC_APP_HASH_COPY_ID))
				r_ctrl_settiptext (htip, hwnd, IDC_APP_HASH_COPY_ID, r_locale_getstring (IDS_APP_HASH_COPY));

			if (GetDlgItem (hwnd, IDC_APP_HASH_RECHECK_ID))
				r_ctrl_settiptext (htip, hwnd, IDC_APP_HASH_RECHECK_ID, r_locale_getstring (IDS_APP_HASH_CALCULATE_TIP));
		}
	}
}

// a row of the list "Rules" of the app properties, read under lock_rules
typedef struct EDITOR_APP_RULE
{
	ULONG_PTR rule_idx;
	BOOLEAN is_enabled;
} EDITOR_APP_RULE, *PEDITOR_APP_RULE;

static VOID editor_initapprules (
	_In_ HWND hwnd,
	_In_ PEDITOR_CONTEXT context
)
{
	EDITOR_APP_RULE item = {0};
	PEDITOR_APP_RULE rule_item;
	PITEM_RULE ptr_rule;
	PR_ARRAY rules;

	listview_setview (hwnd, IDC_APP_RULES_ID);

	r_listview_setstyle (hwnd, IDC_APP_RULES_ID, LVS_EX_CHECKBOXES | LVS_EX_FULLROWSELECT | LVS_EX_INFOTIP | LVS_EX_LABELTIP | LVS_EX_DOUBLEBUFFER, TRUE);

	r_listview_addcolumn (hwnd, IDC_APP_RULES_ID, 0, r_locale_getstring (IDS_NAME), 100, LVCFMT_LEFT);

	r_listview_addgroup (hwnd, IDC_APP_RULES_ID, 0, r_locale_getstring (IDS_TAB_SYSTEMRULES_LONG), 0, LVGS_COLLAPSIBLE, LVGS_COLLAPSIBLE);
	r_listview_addgroup (hwnd, IDC_APP_RULES_ID, 1, r_locale_getstring (IDS_TAB_USERRULES_LONG), 0, LVGS_COLLAPSIBLE, LVGS_COLLAPSIBLE);
	r_listview_addgroup (hwnd, IDC_APP_RULES_ID, LV_HIDDEN_GROUP_ID, L"", 0, LVGS_COLLAPSED | LVGS_HIDDEN, LVGS_COLLAPSED | LVGS_HIDDEN);

	// read under the lock, inserted after it: the handlers of the listview take lock_rules shared
	// once more (see editor_initruleapps)
	rules = r_obj_createarray (sizeof (EDITOR_APP_RULE), 0x20, NULL);

	if (!context->app_rules)
		context->app_rules = r_obj_createhashtablepointer (0x20);

	r_queuedlock_acquireshared (&lock_rules);

	for (ULONG_PTR i = 0; i < r_obj_getlistsize (g_rules_list); i++)
	{
		ptr_rule = (PITEM_RULE)r_obj_getlistitem (g_rules_list, i);

		if (!ptr_rule || ptr_rule->type != DATA_RULE_USER)
			continue;

		item.rule_idx = i;

		r_obj_addhashtablepointer (context->app_rules, i, r_obj_reference (ptr_rule));

		item.is_enabled = (((ptr_rule->is_fordriver || ptr_rule->is_forservice) && rulesfile_issystemhash (context->ptr_app->app_hash)) || r_obj_findhashtable (ptr_rule->apps, context->ptr_app->app_hash));

		r_obj_addarrayitem (rules, &item, NULL);
	}

	r_queuedlock_releaseshared (&lock_rules);

	listview_lock (hwnd, IDC_APP_RULES_ID);

	for (ULONG_PTR i = 0; i < r_obj_getarraysize (rules); i++)
	{
		rule_item = (PEDITOR_APP_RULE)r_obj_getarrayitem (rules, i);

		if (!rule_item)
			continue;

		r_listview_additem (hwnd, IDC_APP_RULES_ID, 0, LPSTR_TEXTCALLBACK, I_IMAGECALLBACK, I_GROUPIDCALLBACK, listview_createcontext ((ULONG)rule_item->rule_idx));
		r_listview_setitemcheck (hwnd, IDC_APP_RULES_ID, 0, rule_item->is_enabled);
	}

	listview_unlock (hwnd, IDC_APP_RULES_ID);

	r_obj_dereference (rules);

	r_listview_setcolumn (hwnd, IDC_APP_RULES_ID, 0, NULL, -100);

	listview_refreshgroups (hwnd, IDC_APP_RULES_ID);

	listview_sort (hwnd, IDC_APP_RULES_ID, INT_ERROR, FALSE);
}

static VOID editor_pages_oninitdialog (
	_In_ HWND hwnd,
	_In_ PEDITOR_CONTEXT context
)
{
	HWND hctrl;

	editor_setcontext (hwnd, context);

	EnableThemeDialogTexture (hwnd, ETDT_DISABLE);

	if (GetDlgItem (hwnd, IDC_RULE_TITLE_DESCRIPTION) || GetDlgItem (hwnd, IDC_RULE_REMOTE_ID) || GetDlgItem (hwnd, IDC_APP_NAME))
	{
		SetPropW (hwnd, L"r_cardpage", (HANDLE)1);

		options_scroll_remember (hwnd);
	}

	r_wnd_topzorder (hwnd, TRUE);

	editor_initrulecontrols (hwnd, context);

	hctrl = GetDlgItem (hwnd, IDC_SEARCH);

	if (hctrl)
	{
		search_create (hctrl);

		r_wnd_topzorder (hctrl, FALSE);
	}

	if (GetDlgItem (hwnd, IDC_RULE_APPS_ID))
		editor_initruleapps (hwnd, context);

	editor_initappinfo (hwnd, context);

	if (GetDlgItem (hwnd, IDC_APP_RULES_ID))
		editor_initapprules (hwnd, context);

	if (GetDlgItem (hwnd, IDC_RULE_APPS_HINT))
		r_ctrl_setstring (hwnd, IDC_RULE_APPS_HINT, r_locale_getstring (IDS_RULE_APPS_HINT));

	if (GetDlgItem (hwnd, IDC_RULE_HINT))
		r_ctrl_setstringformat (hwnd, IDC_RULE_HINT, L"%s %s", r_locale_getstring (IDS_RULE_HINT_ROWS), r_locale_getstring (IDS_RULE_HINT));

	if (GetDlgItem (hwnd, IDC_RULE_PORTS_HINT))
	{
		SetPropW (GetDlgItem (hwnd, IDC_RULE_PORTS_HINT), L"r_textstyle", (HANDLE)R_TEXTSTYLE_HINT);

		editor_updateportshint (hwnd);
	}

	if (GetDlgItem (hwnd, IDC_APP_HINT))
		r_ctrl_setstring (hwnd, IDC_APP_HINT, r_locale_getstring (IDS_APP_HINT));
}

static VOID editor_showlistmenu (
	_In_ HWND hwnd,
	_In_ LPNMITEMACTIVATE lpnmlv,
	_In_opt_ LPPOINT point
)
{
	PEDITOR_CONTEXT context;
	PR_STRING localized_string = NULL;
	HMENU hsubmenu;
	ULONG id_add, id_delete, id_edit;
	BOOLEAN is_remote, is_selected;

	if (lpnmlv->hdr.idFrom != IDC_RULE_REMOTE_ID && lpnmlv->hdr.idFrom != IDC_RULE_LOCAL_ID && lpnmlv->hdr.idFrom != IDC_RULE_APPS_ID && lpnmlv->hdr.idFrom != IDC_APP_RULES_ID)
		return;

	context = editor_getcontext (hwnd);

	if (!context)
		return;

	hsubmenu = CreatePopupMenu ();

	if (!hsubmenu)
		return;

	is_selected = r_listview_getselectedcount (hwnd, (INT)(INT_PTR)lpnmlv->hdr.idFrom) != 0;

	if (lpnmlv->hdr.idFrom == IDC_RULE_REMOTE_ID || lpnmlv->hdr.idFrom == IDC_RULE_LOCAL_ID)
	{
		is_remote = (lpnmlv->hdr.idFrom == IDC_RULE_REMOTE_ID);

		is_selected = (editor_getselectedrow (hwnd, (INT)(INT_PTR)lpnmlv->hdr.idFrom) != INT_ERROR);

		id_add = is_remote ? IDC_RULE_REMOTE_ADD : IDC_RULE_LOCAL_ADD;
		id_edit = is_remote ? IDC_RULE_REMOTE_EDIT : IDC_RULE_LOCAL_EDIT;
		id_delete = is_remote ? IDC_RULE_REMOTE_DELETE : IDC_RULE_LOCAL_DELETE;

		r_obj_movereference ((PVOID_PTR)&localized_string, r_obj_concatstrings (2, r_locale_getstring (IDS_ADD), L"\u2026"));
		r_menu_additem (hsubmenu, id_add, localized_string->buffer);

		r_obj_movereference ((PVOID_PTR)&localized_string, r_obj_concatstrings (2, r_locale_getstring (IDS_EDIT2), L"\u2026"));
		r_menu_additem (hsubmenu, id_edit, localized_string->buffer);

		r_obj_movereference ((PVOID_PTR)&localized_string, r_obj_concatstrings (2, r_locale_getstring (IDS_DELETE), L"\u2026"));
		r_menu_additem (hsubmenu, id_delete, localized_string->buffer);
		r_menu_addseparator (hsubmenu);
		r_menu_additem (hsubmenu, IDM_COPY, r_locale_getstring (IDS_COPY));

		if (context->ptr_rule->is_readonly)
		{
			r_menu_enableitem (hsubmenu, id_add, FALSE, FALSE);
			r_menu_enableitem (hsubmenu, id_edit, FALSE, FALSE);
			r_menu_enableitem (hsubmenu, id_delete, FALSE, FALSE);
		}

		if (!is_selected)
		{
			r_menu_enableitem (hsubmenu, id_edit, FALSE, FALSE);
			r_menu_enableitem (hsubmenu, id_delete, FALSE, FALSE);
			r_menu_enableitem (hsubmenu, IDM_COPY, FALSE, FALSE);
		}

		r_obj_dereference (localized_string);
	}
	else if (lpnmlv->hdr.idFrom == IDC_RULE_APPS_ID || lpnmlv->hdr.idFrom == IDC_APP_RULES_ID)
	{
		r_menu_additem (hsubmenu, IDM_CHECK, r_locale_getstring (IDS_CHECK));
		r_menu_additem (hsubmenu, IDM_UNCHECK, r_locale_getstring (IDS_UNCHECK));
		r_menu_addseparator (hsubmenu);
		r_menu_additem (hsubmenu, IDM_COPY, r_locale_getstring (IDS_COPY));

		if (context->is_settorules && !rulesfile_isruleappbound (context->ptr_rule))
		{
			r_menu_enableitem (hsubmenu, IDM_CHECK, FALSE, FALSE);
			r_menu_enableitem (hsubmenu, IDM_UNCHECK, FALSE, FALSE);
		}

		if (!is_selected)
		{
			r_menu_enableitem (hsubmenu, IDM_CHECK, FALSE, FALSE);
			r_menu_enableitem (hsubmenu, IDM_UNCHECK, FALSE, FALSE);
			r_menu_enableitem (hsubmenu, IDM_COPY, FALSE, FALSE);
		}
	}

	r_menu_popup (hsubmenu, hwnd, point, 0);

	DestroyMenu (hsubmenu);
}

static VOID editor_filterchecklist (
	_In_ HWND hwnd,
	_In_ INT listview_id
)
{
	PR_STRING string;
	PEDITOR_CONTEXT context = editor_getcontext (hwnd);

	if (listview_id == IDC_RULE_APPS_ID && context && context->pending_apps)
		return;

	string = r_ctrl_getstring (hwnd, IDC_SEARCH);

	search_applyfilter (hwnd, listview_id, string);

	if (string)
		r_obj_dereference (string);

	if (listview_id == IDC_RULE_APPS_ID)
		listview_refreshgroups (hwnd, listview_id);
}

static ULONG_PTR editor_nextcheckedapp (
	_In_ HWND hwnd,
	_In_ INT focused
)
{
	PR_ARRAY rows;
	ULONG_PTR next = 0;
	INT item_id;
	BOOLEAN after_focus = FALSE;

	rows = r_listview_getrowsinview (hwnd, IDC_RULE_APPS_ID);

	for (ULONG_PTR i = 0; i < r_obj_getarraysize (rows); i++)
	{
		item_id = *(PINT)r_obj_getarrayitem (rows, i);

		if (item_id == focused)
		{
			after_focus = TRUE;
			continue;
		}

		if (!r_listview_isitemchecked (hwnd, IDC_RULE_APPS_ID, item_id))
			continue;

		next = listview_getitemcontext (hwnd, IDC_RULE_APPS_ID, item_id);

		if (after_focus)
			break;
	}

	r_obj_dereference (rows);

	return next;
}

static VOID editor_updatechecks (
	_In_ HWND hwnd,
	_In_ INT listview_id
)
{
	ULONG_PTR next = 0;
	INT focused = INT_ERROR;
	BOOLEAN was_filtered;

	was_filtered = listview_id == IDC_RULE_APPS_ID && r_ctrl_isbuttonchecked (hwnd, IDC_SHOW_SELECTION_ONLY);

	if (was_filtered && GetFocus () == GetDlgItem (hwnd, listview_id))
	{
		focused = (INT)SendDlgItemMessageW (hwnd, listview_id, LVM_GETNEXTITEM, (WPARAM)-1, LVNI_FOCUSED);

		if (focused != INT_ERROR && !listview_isitemhidden (r_listview_getitemlparam (hwnd, listview_id, focused)) && !r_listview_isitemchecked (hwnd, listview_id, focused))
			next = editor_nextcheckedapp (hwnd, focused);
		else
			focused = INT_ERROR;
	}

	editor_settabtitle (hwnd, listview_id);

	if (was_filtered)
		editor_filterchecklist (hwnd, listview_id);
	else
		listview_refreshgroups (hwnd, listview_id);

	listview_sort (hwnd, listview_id, INT_ERROR, FALSE);

	if (focused != INT_ERROR)
	{
		focused = next ? listview_finditem (hwnd, listview_id, next) : INT_ERROR;

		if (focused != INT_ERROR)
			r_listview_setitemvisible (hwnd, listview_id, focused);
		else
			SetFocus (GetDlgItem (hwnd, IDC_SEARCH));
	}
}

static VOID editor_onitemchanged (
	_In_ HWND hwnd,
	_In_ LPNMLISTVIEW lpnmlv
)
{
	PEDITOR_CONTEXT context;

	context = editor_getcontext (hwnd);

	if (!context)
		return;

	if ((lpnmlv->uChanged & LVIF_STATE) == 0)
		return;

	if (lpnmlv->hdr.idFrom == IDC_RULE_APPS_ID || lpnmlv->hdr.idFrom == IDC_APP_RULES_ID)
	{
		if ((lpnmlv->uNewState & LVIS_STATEIMAGEMASK) == INDEXTOSTATEIMAGEMASK (1) || ((lpnmlv->uNewState & LVIS_STATEIMAGEMASK) == INDEXTOSTATEIMAGEMASK (2)))
		{
			if (!((lpnmlv->uNewState ^ lpnmlv->uOldState) & LVIS_STATEIMAGEMASK) || listview_islocked (hwnd, (INT)(INT_PTR)lpnmlv->hdr.idFrom))
				return;

			if (lpnmlv->hdr.idFrom == IDC_RULE_APPS_ID && r_ctrl_isbuttonchecked (hwnd, IDC_SHOW_SELECTION_ONLY))
			{
				if (context->app_checks_pending)
					return;

				if (PostMessageW (hwnd, WM_EDITOR_APP_CHECKS, 0, 0))
				{
					context->app_checks_pending = TRUE;
					return;
				}
			}

			editor_updatechecks (hwnd, (INT)(INT_PTR)lpnmlv->hdr.idFrom);
		}
	}
	else if (lpnmlv->hdr.idFrom == IDC_RULE_REMOTE_ID || lpnmlv->hdr.idFrom == IDC_RULE_LOCAL_ID)
	{
		if ((lpnmlv->uOldState & LVIS_SELECTED) != 0 || (lpnmlv->uNewState & LVIS_SELECTED) != 0)
			editor_updateaddressbuttons (hwnd, (INT)(INT_PTR)lpnmlv->hdr.idFrom);
	}
}

static LONG_PTR editor_drawaddresslist (
	_In_ LPNMLVCUSTOMDRAW lpnmlv
)
{
	R_THEME_DIALOGCOLORS colors;
	PEDITOR_ADDRESS_ROW row;
	BOOLEAN is_empty;

	switch (lpnmlv->nmcd.dwDrawStage)
	{
		case CDDS_PREPAINT:
		{
			return CDRF_NOTIFYITEMDRAW;
		}

		case CDDS_ITEMPREPAINT:
		{
			return CDRF_NOTIFYSUBITEMDRAW;
		}

		case CDDS_ITEMPREPAINT | CDDS_SUBITEM:
		{
			row = (PEDITOR_ADDRESS_ROW)lpnmlv->nmcd.lItemlParam;

			if (row && row->is_invalid)
			{
				lpnmlv->clrText = theme_getstatetextcolor ();

				return CDRF_NEWFONT;
			}

			is_empty = !row || ((lpnmlv->iSubItem == 0) ? !row->address : !row->port);

			if (is_empty)
			{
				theme_getdialogcolors (&colors);

				lpnmlv->clrText = colors.gray;
			}
			else
			{
				// every cell sets its color, a subitem keeps the one of the cell before it
				lpnmlv->clrText = (COLORREF)SendMessageW (lpnmlv->nmcd.hdr.hwndFrom, LVM_GETTEXTCOLOR, 0, 0);
			}

			return CDRF_NEWFONT;
		}
	}

	return CDRF_DODEFAULT;
}

static VOID editor_getaddressdispinfo (
	_Inout_ LPNMLVDISPINFOW lpnmlv
)
{
	PEDITOR_ADDRESS_ROW row;
	PR_STRING string;
	LPCWSTR text;

	if (!(lpnmlv->item.mask & LVIF_TEXT) || !lpnmlv->item.pszText || lpnmlv->item.cchTextMax <= 0)
		return;

	row = (PEDITOR_ADDRESS_ROW)lpnmlv->item.lParam;

	if (!row)
	{
		text = (lpnmlv->item.iSubItem == 0) ? r_locale_getstring (IDS_RULE_NEWROW) : L"";
	}
	else if (row->is_invalid)
	{
		text = (lpnmlv->item.iSubItem == 0) ? row->raw->buffer : L"";
	}
	else
	{
		string = (lpnmlv->item.iSubItem == 0) ? row->address : row->port;

		text = string ? string->buffer : r_locale_getstring (IDS_ANY);
	}

	r_str_copy (lpnmlv->item.pszText, lpnmlv->item.cchTextMax, text);
}

static INT_PTR editor_pages_onnotify (
	_In_ HWND hwnd,
	_In_ LPARAM lparam
)
{
	LPNMHDR nmlp = (LPNMHDR)lparam;

	switch (nmlp->code)
	{
		case NM_CUSTOMDRAW:
		{
			LONG_PTR result;

			if (editor_isaddresslist (nmlp->idFrom))
			{
				result = editor_drawaddresslist ((LPNMLVCUSTOMDRAW)lparam);
			}
			else if (nmlp->idFrom == IDC_RULE_APPS_ID && editor_ismissingitemdraw ((LPNMLVCUSTOMDRAW)lparam))
			{
				result = editor_drawmissingrow (hwnd, (LPNMLVCUSTOMDRAW)lparam);
			}
			else
			{
				result = listview_text_custdraw (hwnd, (LPNMLVCUSTOMDRAW)lparam);
			}

			if (nmlp->idFrom == IDC_RULE_APPS_ID || nmlp->idFrom == IDC_APP_RULES_ID)
				result = listview_text_hidecolumnend ((LPNMLVCUSTOMDRAW)lparam, result);

			SetWindowLongPtrW (hwnd, DWLP_MSGRESULT, result);

			return result;
		}

		case NM_CLICK:
		{
			LPNMITEMACTIVATE lpnmlv = (LPNMITEMACTIVATE)lparam;

			if (!editor_isaddresslist (lpnmlv->hdr.idFrom) || lpnmlv->iItem == INT_ERROR)
				break;

			if (!editor_getrow (hwnd, (INT)(INT_PTR)lpnmlv->hdr.idFrom, lpnmlv->iItem))
				PostMessageW (hwnd, WM_EDITOR_CELLBEGIN, MAKEWPARAM (EDITOR_CELL_NEWROW, max (lpnmlv->iSubItem, 0)), (LPARAM)lpnmlv->hdr.idFrom);

			break;
		}

		case NM_DBLCLK:
		{
			LPNMITEMACTIVATE lpnmlv = (LPNMITEMACTIVATE)lparam;
			INT listview_id = (INT)(INT_PTR)lpnmlv->hdr.idFrom;

			if (editor_isaddresslist (lpnmlv->hdr.idFrom))
			{
				if (lpnmlv->iItem == INT_ERROR || !editor_getrow (hwnd, listview_id, lpnmlv->iItem))
				{
					PostMessageW (hwnd, WM_EDITOR_CELLBEGIN, MAKEWPARAM (EDITOR_CELL_NEWROW, (lpnmlv->iItem == INT_ERROR) ? 0 : max (lpnmlv->iSubItem, 0)), (LPARAM)listview_id);
				}
				else
				{
					PostMessageW (hwnd, WM_EDITOR_CELLBEGIN, MAKEWPARAM (lpnmlv->iItem, max (lpnmlv->iSubItem, 0)), (LPARAM)listview_id);
				}

				break;
			}

			if (lpnmlv->iItem == INT_ERROR)
				break;

			if (lpnmlv->hdr.idFrom == IDC_RULE_APPS_ID || lpnmlv->hdr.idFrom == IDC_APP_RULES_ID)
				r_ctrl_sendcommand (hwnd, IDM_PROPERTIES, 0);

			break;
		}

		case NM_RCLICK:
		{
			editor_showlistmenu (hwnd, (LPNMITEMACTIVATE)lparam, NULL);
			break;
		}

		case LVN_KEYDOWN:
		{
			LPNMLVKEYDOWN lpnmlv = (LPNMLVKEYDOWN)lparam;
			INT listview_id = (INT)(INT_PTR)lpnmlv->hdr.idFrom;
			INT item_id;

			if (!editor_isaddresslist (lpnmlv->hdr.idFrom))
				break;

			if (lpnmlv->wVKey == VK_F2)
			{
				item_id = (INT)SendMessageW (lpnmlv->hdr.hwndFrom, LVM_GETNEXTITEM, (WPARAM)-1, LVNI_FOCUSED);

				if (item_id != INT_ERROR)
					editor_cell_begin (hwnd, listview_id, item_id, 0);
			}
			else if (lpnmlv->wVKey == VK_DELETE)
			{
				r_ctrl_sendcommand (hwnd, (listview_id == IDC_RULE_REMOTE_ID) ? IDC_RULE_REMOTE_DELETE : IDC_RULE_LOCAL_DELETE, 0);
			}
			else if (lpnmlv->wVKey == 'C' && GetKeyState (VK_CONTROL) < 0 && GetKeyState (VK_SHIFT) >= 0 && GetKeyState (VK_MENU) >= 0)
			{
				// the modal editor gets no accelerator table; "Copy" is fixed to Ctrl+C
				r_ctrl_sendcommand (hwnd, IDM_COPY, 0);
			}

			break;
		}

		case LVN_BEGINSCROLL:
		{
			// the cell editor does not scroll with the list
			if (editor_cell.hedit && editor_cell.hpage == hwnd)
				editor_cell_end (EDITOR_CELLEND_FOCUSLOST);

			break;
		}

		case LVN_DELETEITEM:
		{
			LPNMLISTVIEW lpnmlv = (LPNMLISTVIEW)lparam;
			PITEM_LISTVIEW_CONTEXT listview_context;

			if (editor_isaddresslist (lpnmlv->hdr.idFrom))
			{
				if (lpnmlv->lParam)
					editor_freerow ((PEDITOR_ADDRESS_ROW)lpnmlv->lParam);

				break;
			}

			if (!(lpnmlv->hdr.idFrom == IDC_RULE_APPS_ID || lpnmlv->hdr.idFrom == IDC_APP_RULES_ID))
				break;

			listview_context = (PITEM_LISTVIEW_CONTEXT)lpnmlv->lParam;

			if (listview_context)
				listview_destroycontext (listview_context);

			break;
		}

		case LVN_GETDISPINFO:
		{
			LPNMLVDISPINFOW lpnmlv = (LPNMLVDISPINFOW)lparam;

			if (editor_isaddresslist (lpnmlv->hdr.idFrom))
			{
				editor_getaddressdispinfo (lpnmlv);
				break;
			}

			if (lpnmlv->hdr.idFrom == IDC_RULE_APPS_ID)
			{
				ULONG_PTR id_code;

				id_code = listview_getitemcontext (hwnd, IDC_RULE_APPS_ID, lpnmlv->item.iItem);

				if (editor_ismissingrow (id_code))
				{
					editor_getmissingdispinfo (hwnd, id_code, lpnmlv);
					break;
				}

				listview_text_displayinfo (hwnd, IDC_RULE_APPS_ID, lpnmlv);

				if ((lpnmlv->item.mask & LVIF_GROUPID) == LVIF_GROUPID && lpnmlv->item.iGroupId != LV_HIDDEN_GROUP_ID)
				{
					PEDITOR_CONTEXT context;

					context = editor_getcontext (hwnd);

					if (context && context->missing_apps && r_obj_findhashtable (context->missing_apps, (ULONG)id_code))
						lpnmlv->item.iGroupId = EDITOR_MISSING_GROUP_ID;
				}

				break;
			}

			listview_text_displayinfo (hwnd, (INT)(INT_PTR)lpnmlv->hdr.idFrom, lpnmlv);

			break;
		}

		case LVN_COLUMNCLICK:
		{
			LPNMLISTVIEW lpnmlv = (LPNMLISTVIEW)lparam;

			// the order of the address rows is the order of the rule
			if (editor_isaddresslist (lpnmlv->hdr.idFrom))
				break;

			listview_sort (hwnd, (INT)(INT_PTR)lpnmlv->hdr.idFrom, lpnmlv->iSubItem, TRUE);

			break;
		}

		case LVN_ITEMCHANGING:
		{
			LPNMLISTVIEW lpnmlv = (LPNMLISTVIEW)lparam;
			PEDITOR_CONTEXT context;

			context = editor_getcontext (hwnd);

			if (!context)
				break;

			if (lpnmlv->hdr.idFrom != IDC_RULE_APPS_ID && lpnmlv->hdr.idFrom != IDC_APP_RULES_ID)
				break;

			if (!(lpnmlv->uChanged & LVIF_STATE) || !((lpnmlv->uNewState ^ lpnmlv->uOldState) & LVIS_STATEIMAGEMASK))
				break;

			if (listview_isitemhidden (lpnmlv->lParam) || (lpnmlv->hdr.idFrom == IDC_RULE_APPS_ID && !listview_islocked (hwnd, IDC_RULE_APPS_ID) && (context->pending_apps || !rulesfile_isruleappbound (context->ptr_rule))))
			{
				SetWindowLongPtrW (hwnd, DWLP_MSGRESULT, TRUE);

				return TRUE;
			}

			break;
		}

		case LVN_ITEMCHANGED:
		{
			editor_onitemchanged (hwnd, (LPNMLISTVIEW)lparam);
			break;
		}

		case LVN_GETINFOTIP:
		{
			LPNMLVGETINFOTIPW lpnmlv = (LPNMLVGETINFOTIPW)lparam;
			PEDITOR_ADDRESS_ROW row;
			PR_STRING string;
			ULONG_PTR context;

			if (editor_isaddresslist (lpnmlv->hdr.idFrom))
			{
				row = editor_getrow (hwnd, (INT)(INT_PTR)lpnmlv->hdr.idFrom, lpnmlv->iItem);

				if (row && row->is_invalid)
					r_str_printf (lpnmlv->pszText, (ULONG_PTR)lpnmlv->cchTextMax, L"%s %s", r_locale_getstring (IDS_RULE_UNREADABLE), row->raw->buffer);

				break;
			}

			if (lpnmlv->hdr.idFrom != IDC_RULE_APPS_ID && lpnmlv->hdr.idFrom != IDC_APP_RULES_ID)
				break;

			context = listview_getitemcontext (hwnd, (INT)(INT_PTR)lpnmlv->hdr.idFrom, lpnmlv->iItem);

			if (lpnmlv->hdr.idFrom == IDC_RULE_APPS_ID && editor_ismissingrow (context))
			{
				string = editor_getmissingpath (hwnd, context);
			}
			else
			{
				string = tooltips_getbylparam (hwnd, (INT)(INT_PTR)lpnmlv->hdr.idFrom, context, (ULONG_PTR)lpnmlv->cchTextMax);
			}

			if (!string)
				break;

			r_str_copy (lpnmlv->pszText, lpnmlv->cchTextMax, string->buffer);

			r_obj_dereference (string);

			break;
		}

		case LVN_GETEMPTYMARKUP:
		{
			NMLVEMPTYMARKUP* lpnmlv = (NMLVEMPTYMARKUP*)lparam;

			lpnmlv->dwFlags = EMF_CENTERED;

			r_str_copy (lpnmlv->szMarkup, RTL_NUMBER_OF (lpnmlv->szMarkup), r_locale_getstring (IDS_STATUS_NOENTRIES));

			SetWindowLongPtrW (hwnd, DWLP_MSGRESULT, TRUE);

			return TRUE;
		}
	}

	return FALSE;
}

static INT editor_getchecklistid (
	_In_ HWND hwnd
)
{
	if (GetDlgItem (hwnd, IDC_RULE_APPS_ID))
		return IDC_RULE_APPS_ID;

	if (GetDlgItem (hwnd, IDC_APP_RULES_ID))
		return IDC_APP_RULES_ID;

	return 0;
}

static VOID editor_openaddressdialog (
	_In_ HWND hwnd,
	_In_ INT ctrl_id
)
{
	PEDITOR_CONTEXT context;
	ULONG_PTR length;
	INT item_id, listview_id;

	if (!r_ctrl_isenabled (hwnd, ctrl_id))
		return;

	if (editor_cell.hedit && editor_cell.hpage == hwnd)
		editor_cell_end (EDITOR_CELLEND_FOCUSLOST);

	listview_id = (ctrl_id == IDC_RULE_REMOTE_ADD || ctrl_id == IDC_RULE_REMOTE_EDIT) ? IDC_RULE_REMOTE_ID : IDC_RULE_LOCAL_ID;

	if (ctrl_id == IDC_RULE_REMOTE_EDIT || ctrl_id == IDC_RULE_LOCAL_EDIT)
	{
		item_id = editor_getselectedrow (hwnd, listview_id);

		if (item_id == INT_ERROR)
			return;
	}
	else
	{
		item_id = INT_ERROR;

		length = editor_getrulelength (hwnd, listview_id, INT_ERROR);

		if (length && length - 1 >= RULE_RULE_CCH_MAX)
		{
			messagebox_show (hwnd, MB_OK | MB_ICONWARNING, r_locale_getstring (IDS_RULE_FULL), r_locale_getstring (IDS_RULE_FULL_TEXT));

			return;
		}
	}

	context = editor_getcontext (hwnd);

	if (!context)
		return;

	context->hwnd = hwnd;
	context->listview_id = listview_id;
	context->item_id = item_id;

	r_wnd_createmodalwindow (r_sys_getimagebase (), MAKEINTRESOURCE (IDD_EDITOR_ADDRULE), hwnd, &editor_rule_dlgproc, context);

	editor_afterrowschange (hwnd, listview_id);
}

static VOID editor_deleteaddresses (
	_In_ HWND hwnd,
	_In_ INT ctrl_id
)
{
	PR_STRING question;
	ULONG selected_count = 0;
	INT item_count, listview_id;
	INT answer;

	if (!r_ctrl_isenabled (hwnd, ctrl_id))
		return;

	listview_id = ((ctrl_id == IDC_RULE_REMOTE_DELETE) ? IDC_RULE_REMOTE_ID : IDC_RULE_LOCAL_ID);

	if (editor_getselectedrow (hwnd, listview_id) == INT_ERROR)
		return;

	item_count = r_listview_getitemcount (hwnd, listview_id) - 1;

	for (INT i = item_count; i != INT_ERROR; i--)
	{
		if (r_listview_isitemselected (hwnd, listview_id, i) && editor_getrow (hwnd, listview_id, i))
			selected_count += 1;
	}

	question = messagebox_getdeletequestion (selected_count);

	answer = messagebox_show (hwnd, MB_YESNO | MB_DEFBUTTON2 | MB_ICONEXCLAMATION, NULL, question->buffer);

	r_obj_dereference (question);

	if (answer != IDYES)
		return;

	for (INT i = item_count; i != INT_ERROR; i--)
	{
		if (r_listview_isitemselected (hwnd, listview_id, i) && editor_getrow (hwnd, listview_id, i))
			r_listview_deleteitem (hwnd, listview_id, i);
	}

	editor_afterrowschange (hwnd, listview_id);
}

static VOID editor_checkselected (
	_In_ HWND hwnd,
	_In_ BOOLEAN new_val
)
{
	INT item_id = INT_ERROR, listview_id;

	listview_id = editor_getchecklistid (hwnd);

	if (!listview_id)
		return;

	listview_lock (hwnd, listview_id);

	while ((item_id = r_listview_getnextselected (hwnd, listview_id, item_id)) != INT_ERROR)
	{
		if (listview_isitemhidden (r_listview_getitemlparam (hwnd, listview_id, item_id)))
			continue;

		r_listview_setitemcheck (hwnd, listview_id, item_id, new_val);
	}

	listview_unlock (hwnd, listview_id);

	editor_updatechecks (hwnd, listview_id);
}

static VOID editor_recheckhash (
	_In_ HWND hwnd
)
{
	PEDITOR_CONTEXT context;
	PR_STRING string;
	HANDLE hfile;
	NTSTATUS status;

	context = editor_getcontext (hwnd);

	if (!context)
		return;

	if (!appinfo_isvalidpath (context->ptr_app->real_path))
		return;

	status = r_fs_openfile (&context->ptr_app->real_path->sr, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE | FILE_SHARE_WRITE, 0, FALSE, &hfile);

	if (NT_SUCCESS (status))
	{
		// returns an own reference, since the file monitor thread can replace the
		// hash in the app entry at any time
		status = verify_getfilehashinfo (hfile, context->ptr_app->app_hash, &string);

		if (!NT_SUCCESS (status))
			r_log (LOG_LEVEL_ERROR, NULL, L"verify_getfilehashinfo", status, context->ptr_app->real_path->buffer);

		r_ctrl_setstring (hwnd, IDC_APP_HASH_ID, r_obj_getstringordefault (string, r_locale_getstring (IDS_APP_HASH_NOTCALCULATED)));
		editor_enablebuttonicon (hwnd, IDC_APP_HASH_COPY_ID, IDP_PAGE_COPY, IDP_PAGE_COPY_GREY, !r_obj_isstringempty (string));

		if (string)
			r_obj_clearreference ((PVOID_PTR)&string);

		NtClose (hfile);
	}
	else
	{
		messagebox_error (hwnd, r_locale_getstring (IDS_FILE_OPEN_FAILED), status, context->ptr_app->real_path->buffer, ET_NATIVE);
	}
}

static VOID editor_showselected (
	_In_ HWND hwnd
)
{
	PITEM_RULE ptr_rule;
	HWND hmain;
	ULONG_PTR index;
	INT item_id, listview_id;
	BOOLEAN is_listed;

	listview_id = editor_getchecklistid (hwnd);

	if (!listview_id)
		return;

	item_id = r_listview_getnextselected (hwnd, listview_id, INT_ERROR);

	if (item_id != INT_ERROR)
	{
		index = listview_getitemcontext (hwnd, listview_id, item_id);

		if (listview_id == IDC_RULE_APPS_ID && editor_ismissingrow (index))
			return;

		// a rule deleted or replaced by a reload meanwhile has no entry either; a listed one keeps
		// its index, since deleting a rule only empties its slot
		if (listview_id == IDC_APP_RULES_ID)
		{
			ptr_rule = editor_getapprule (hwnd, index);

			if (!ptr_rule)
				return;

			is_listed = editor_isrulelisted (ptr_rule);

			r_obj_dereference (ptr_rule);

			if (!is_listed)
				return;
		}

		hmain = app_frame_gethwnd ();

		if (hmain)
			listview_showitemby_param (hmain, index, (listview_id == IDC_RULE_APPS_ID));
	}
}

static VOID editor_copyselected (
	_In_ HWND hwnd
)
{
	PEDITOR_ADDRESS_ROW row;
	R_STRINGBUILDER sb;
	PR_STRING string;
	HWND hlistview;
	INT item_id = INT_ERROR, listview_id;

	hlistview = GetFocus ();

	if (!hlistview)
		return;

	listview_id = GetDlgCtrlID (hlistview);

	if (!listview_id || !r_listview_getitemcount (hwnd, listview_id))
		return;

	r_obj_initializestringbuilder (&sb, 0);

	while ((item_id = r_listview_getnextselected (hwnd, listview_id, item_id)) != INT_ERROR)
	{
		if (editor_isaddresslist (listview_id))
		{
			row = editor_getrow (hwnd, listview_id, item_id);

			if (row)
			{
				r_obj_appendstringbuilder2 (&sb, &row->raw->sr);
				r_obj_appendstringbuilder (&sb, SZ_CRLF);
			}

			continue;
		}

		string = (listview_id == IDC_RULE_APPS_ID) ? editor_getmissingpath (hwnd, listview_getitemcontext (hwnd, listview_id, item_id)) : NULL;

		if (!string)
			string = r_listview_getitemtext (hwnd, listview_id, item_id, 0);

		if (string)
		{
			r_obj_appendstringbuilder2 (&sb, &string->sr);
			r_obj_appendstringbuilder (&sb, SZ_CRLF);

			r_obj_dereference (string);
		}
	}

	string = r_obj_finalstringbuilder (&sb);

	r_str_trimstring2 (&string->sr, DIVIDER_TRIM, 0);

	r_clipboard_set (hwnd, &string->sr);

	r_obj_deletestringbuilder (&sb);
}

static VOID editor_updatesave (
	_In_ HWND hwnd,
	_In_ PEDITOR_CONTEXT context
)
{
	BOOLEAN is_enabled = TRUE;

	if (context->is_settorules && context->kind == EDITOR_KIND_CONNECTION && context->hrulepages[0])
		is_enabled = (r_ctrl_getstringlength (context->hrulepages[0], IDC_RULE_NAME_ID) != 0);
	else if (context->is_settorules && context->kind == EDITOR_KIND_APP && context->autorule)
		is_enabled = autoruleui_iscomplete (context->autorule);

	r_ctrl_enable (hwnd, IDC_SAVE, is_enabled);
}

static VOID editor_pages_oncommand (
	_In_ HWND hwnd,
	_In_ INT ctrl_id,
	_In_ INT notify_code
)
{
	if (ctrl_id == IDC_RULE_CELLEDIT)
	{
		if (notify_code == EN_CHANGE)
			editor_cell_validate ();

		if (notify_code == EN_MAXTEXT || (notify_code == EN_CHANGE && r_ctrl_getstringlength (hwnd, ctrl_id) > RULE_RULE_CCH_MAX))
			r_ctrl_showballoontip (hwnd, ctrl_id, 0, NULL, r_locale_getstring (IDS_LIMIT_REACHED));

		return;
	}

	if (notify_code == BN_CLICKED)
		editor_redrawsegments (hwnd, ctrl_id);

	if (notify_code == CBN_SELCHANGE && ctrl_id == IDC_RULE_PROTOCOL_ID)
	{
		HWND hpage_rule = editor_findtabpage (GetParent (hwnd), IDC_RULE_REMOTE_ID, NULL);

		if (hpage_rule)
			editor_updateportshint (hpage_rule);

		return;
	}

	if (ctrl_id == IDC_SHOW_SELECTION_ONLY && notify_code == BN_CLICKED)
	{
		editor_filterchecklist (hwnd, IDC_RULE_APPS_ID);

		return;
	}

	if (notify_code == EN_CHANGE)
	{
		INT listview_id;

		if (ctrl_id == IDC_RULE_NAME_ID)
		{
			PEDITOR_CONTEXT context = editor_getcontext (hwnd);

			if (context)
				editor_updatesave (GetParent (hwnd), context);

			return;
		}

		if (ctrl_id != IDC_SEARCH)
			return;

		listview_id = editor_getchecklistid (hwnd);

		if (!listview_id)
			return;

		editor_filterchecklist (hwnd, listview_id);

		return;
	}
	else if (notify_code == EN_MAXTEXT)
	{
		r_ctrl_showballoontip (hwnd, ctrl_id, 0, NULL, r_locale_getstring (IDS_LIMIT_REACHED));

		return;
	}

	switch (ctrl_id)
	{
		case IDC_RULE_REMOTE_ADD:
		case IDC_RULE_LOCAL_ADD:
		case IDC_RULE_REMOTE_EDIT:
		case IDC_RULE_LOCAL_EDIT:
		{
			editor_openaddressdialog (hwnd, ctrl_id);
			break;
		}

		case IDC_RULE_REMOTE_DELETE:
		case IDC_RULE_LOCAL_DELETE:
		{
			editor_deleteaddresses (hwnd, ctrl_id);
			break;
		}

		case IDM_CHECK:
		case IDM_UNCHECK:
		{
			editor_checkselected (hwnd, (ctrl_id == IDM_CHECK));
			break;
		}

		case IDC_APP_EXPLORE_ID:
		{
			PEDITOR_CONTEXT context = editor_getcontext (hwnd);

			if (context && appinfo_isvalidpath (context->ptr_app->real_path))
				r_shell_showfile (&context->ptr_app->real_path->sr);

			break;
		}

		case IDC_APP_HASH_RECHECK_ID:
		{
			editor_recheckhash (hwnd);
			break;
		}

		case IDC_APP_HASH_COPY_ID:
		{
			PR_STRING string = r_ctrl_getstring (hwnd, IDC_APP_HASH_ID);

			if (string)
			{
				r_clipboard_set (hwnd, &string->sr);

				r_obj_dereference (string);
			}

			break;
		}

		case IDM_PROPERTIES:
		{
			editor_showselected (hwnd);
			break;
		}

		case IDM_COPY:
		{
			editor_copyselected (hwnd);
			break;
		}
	}
}

INT_PTR CALLBACK editor_pages_dlgproc (
	_In_ HWND hwnd,
	_In_ UINT msg,
	_In_ WPARAM wparam,
	_In_ LPARAM lparam
)
{
	PEDITOR_CONTEXT context;

	if (options_scroll_onmessage (hwnd, msg, wparam, lparam))
		return TRUE;

	switch (msg)
	{
		case WM_INITDIALOG:
		{
			editor_pages_oninitdialog (hwnd, (PEDITOR_CONTEXT)lparam);
			break;
		}

		case RM_INITIALIZE:
		{
			if (GetDlgItem (hwnd, IDC_RULE_APPS_ID))
				editor_settabtitle (hwnd, IDC_RULE_APPS_ID);

			if (GetDlgItem (hwnd, IDC_APP_RULES_ID))
				editor_settabtitle (hwnd, IDC_APP_RULES_ID);

			break;
		}

		case WM_TIMER:
		{
			context = editor_getcontext (hwnd);

			if (wparam == EDITOR_APPS_TIMER && context && context->pending_apps && GetDlgItem (hwnd, IDC_RULE_APPS_ID))
				editor_loadruleapps (hwnd, context, TRUE);

			break;
		}

		case WM_DESTROY:
		{
			if (GetDlgItem (hwnd, IDC_RULE_APPS_ID))
				KillTimer (hwnd, EDITOR_APPS_TIMER);

			RemovePropW (hwnd, L"r_cardpage");

			options_scroll_forget (hwnd);

			if (editor_cell.hedit && editor_cell.hpage == hwnd)
				editor_cell_end (EDITOR_CELLEND_CANCEL);

			// frees the rows of the address lists
			if (GetDlgItem (hwnd, IDC_RULE_REMOTE_ID))
				r_listview_deleteallitems (hwnd, IDC_RULE_REMOTE_ID);

			if (GetDlgItem (hwnd, IDC_RULE_LOCAL_ID))
				r_listview_deleteallitems (hwnd, IDC_RULE_LOCAL_ID);

			if (GetDlgItem (hwnd, IDC_RULE_APPS_ID))
				r_listview_deleteallitems (hwnd, IDC_RULE_APPS_ID);

			if (GetDlgItem (hwnd, IDC_APP_RULES_ID))
				r_listview_deleteallitems (hwnd, IDC_APP_RULES_ID);

			editor_destroybuttonicon (hwnd, IDC_APP_EXPLORE_ID);
			editor_destroybuttonicon (hwnd, IDC_APP_HASH_COPY_ID);
			editor_destroybuttonicon (hwnd, IDC_APP_HASH_RECHECK_ID);
			editor_destroybuttonicon (hwnd, IDC_RULE_REMOTE_ADD);
			editor_destroybuttonicon (hwnd, IDC_RULE_REMOTE_EDIT);
			editor_destroybuttonicon (hwnd, IDC_RULE_REMOTE_DELETE);
			editor_destroybuttonicon (hwnd, IDC_RULE_LOCAL_ADD);
			editor_destroybuttonicon (hwnd, IDC_RULE_LOCAL_EDIT);
			editor_destroybuttonicon (hwnd, IDC_RULE_LOCAL_DELETE);

			context = editor_getcontext (hwnd);

			if (context && context->hicon)
			{
				DestroyIcon (context->hicon);

				context->hicon = NULL;
			}

			editor_setcontext (hwnd, NULL);

			break;
		}

		case WM_SIZE:
		{
			HWND hlistview;
			INT listview_ids[] = {IDC_RULE_APPS_ID, IDC_APP_RULES_ID};

			for (ULONG_PTR i = 0; i < RTL_NUMBER_OF (listview_ids); i++)
			{
				hlistview = GetDlgItem (hwnd, listview_ids[i]);

				if (hlistview)
					r_listview_setcolumn (hwnd, listview_ids[i], 0, NULL, -100);
			}

			if (GetDlgItem (hwnd, IDC_RULE_REMOTE_ID))
			{
				// the cell editor would stay where the cell was
				if (editor_cell.hedit && editor_cell.hpage == hwnd)
					editor_cell_end (EDITOR_CELLEND_FOCUSLOST);

				editor_sizeaddresscolumns (hwnd, IDC_RULE_REMOTE_ID);
				editor_sizeaddresscolumns (hwnd, IDC_RULE_LOCAL_ID);
			}

			break;
		}

		case WM_EDITOR_APP_CHECKS:
		{
			context = editor_getcontext (hwnd);

			if (context && context->app_checks_pending && GetDlgItem (hwnd, IDC_RULE_APPS_ID))
			{
				context->app_checks_pending = FALSE;
				editor_updatechecks (hwnd, IDC_RULE_APPS_ID);
			}

			break;
		}

		case WM_EDITOR_CELLBEGIN:
		{
			if (editor_isaddresslist ((UINT_PTR)lparam))
				editor_cell_begin (hwnd, (INT)lparam, (INT)LOWORD (wparam), (INT)HIWORD (wparam));

			break;
		}

		case WM_EDITOR_CELLEND:
		{
			// posted by the cell editor; a later session or the focus back in it make it stale
			if (!editor_cell.hedit || editor_cell.hpage != hwnd || HIWORD (wparam) != editor_cell.session)
				break;

			if (LOWORD (wparam) == EDITOR_CELLEND_FOCUSLOST &&
				(GetFocus () == editor_cell.hedit || r_ctrl_getstringlength (editor_cell.hedit, 0) > RULE_RULE_CCH_MAX))
				break;

			editor_cell_end (LOWORD (wparam));

			break;
		}

		case WM_NOTIFY:
		{
			return editor_pages_onnotify (hwnd, lparam);
		}

		// a list sends NM_RCLICK only for the mouse, not for the context menu key or Shift+F10
		case WM_CONTEXTMENU:
		{
			NMITEMACTIVATE nmia = {0};
			POINT point;

			if (GET_X_LPARAM (lparam) != -1 || GET_Y_LPARAM (lparam) != -1 || !wparam || GetParent ((HWND)wparam) != hwnd)
				break;

			nmia.hdr.idFrom = (UINT_PTR)GetDlgCtrlID ((HWND)wparam);

			if (nmia.hdr.idFrom != IDC_RULE_REMOTE_ID && nmia.hdr.idFrom != IDC_RULE_LOCAL_ID && nmia.hdr.idFrom != IDC_RULE_APPS_ID && nmia.hdr.idFrom != IDC_APP_RULES_ID)
				break;

			nmia.hdr.hwndFrom = (HWND)wparam;
			nmia.hdr.code = NM_RCLICK;
			nmia.iItem = r_listview_getkeyboardmenuitem ((HWND)wparam, &point);
			nmia.iSubItem = INT_ERROR;

			editor_showlistmenu (hwnd, &nmia, &point);

			return TRUE;
		}

		case WM_COMMAND:
		{
			editor_pages_oncommand (hwnd, LOWORD (wparam), HIWORD (wparam));
			break;
		}
	}

	return FALSE;
}

static BOOLEAN editor_isruleunrestricted (
	_In_ PEDITOR_CONTEXT context,
	_In_ HWND hpage_general,
	_In_opt_ HWND hpage_rule,
	_In_opt_ HWND hpage_apps
)
{
	INT item_id;

	item_id = r_combobox_getcurrentitem (hpage_general, IDC_RULE_PROTOCOL_ID);

	if (item_id != CB_ERR ? (r_combobox_getitemlparam (hpage_general, IDC_RULE_PROTOCOL_ID, item_id) != 0) : (context->ptr_rule->protocol != 0))
		return FALSE;

	if (hpage_rule)
	{
		if (editor_getrowcount (hpage_rule, IDC_RULE_REMOTE_ID) || editor_getrowcount (hpage_rule, IDC_RULE_LOCAL_ID))
			return FALSE;
	}
	else if (!r_obj_isstringempty (context->ptr_rule->rule_remote) || !r_obj_isstringempty (context->ptr_rule->rule_local))
	{
		return FALSE;
	}

	if (hpage_apps)
	{
		if (editor_checkedcount (hpage_apps, IDC_RULE_APPS_ID))
			return FALSE;
	}
	else if (!r_obj_isempty (context->ptr_rule->apps))
	{
		return FALSE;
	}

	return TRUE;
}

static CONST LPCWSTR s_editor_rulepage_titles[] = {IDS_GENERAL, IDS_ADDRESSES_PORTS, IDS_TAB_APPS};

static CONST ULONG s_editor_kind_pngs[] = {IDP_USERRULES_ADDRESS, IDP_USERRULES_PATH};
static CONST ULONG s_editor_kind_greypngs[] = {IDP_USERRULES_ADDRESS_GREY, IDP_USERRULES_PATH_GREY};

static VOID editor_settitle (
	_In_ HWND hwnd,
	_In_ PEDITOR_CONTEXT context
)
{
	PR_STRING name;
	LPCWSTR title = L"";

	// the name in full: the title bar shortens it with an ellipsis itself
	if (context->kind == EDITOR_KIND_APP)
	{
		name = context->autorule ? autoruleui_getrulename (context->autorule) : NULL;

		title = name ? name->buffer : r_locale_getstring (IDS_ADD_APPRULE);
	}
	else if (context->ptr_rule)
	{
		title = r_obj_isstringempty (context->ptr_rule->name) ? r_locale_getstring (IDS_ADD_CONNECTIONRULE) : context->ptr_rule->name->buffer;

		if (context->ptr_rule->is_readonly)
		{
			r_ctrl_setstringformat (hwnd, 0, L"%s (%s)", title, r_locale_getstring (IDS_INTERNAL_RULE));

			return;
		}
	}

	r_ctrl_setstring (hwnd, 0, title);
}

static VOID editor_placekindswitch (
	_In_ HWND hwnd
)
{
	RECT tab_rect;
	RECT block_rect;
	RECT rect;
	HWND htab;
	HWND hfirst;
	HWND hlast;
	LONG height;

	htab = GetDlgItem (hwnd, IDC_TAB);
	hfirst = GetDlgItem (hwnd, IDC_EDITOR_KIND_CONNECTION);
	hlast = GetDlgItem (hwnd, IDC_EDITOR_KIND_APP);

	// the style, not IsWindowVisible: the frame itself is not shown yet in WM_INITDIALOG
	if (!htab || !hfirst || !hlast || !(r_wnd_getstyle (hfirst, GWL_STYLE) & WS_VISIBLE))
		return;

	if (!GetWindowRect (htab, &tab_rect) || !theme_gettabnavblock (htab, &block_rect) || !GetWindowRect (hlast, &rect))
		return;

	MapWindowPoints (HWND_DESKTOP, hwnd, (PPOINT)&tab_rect, 2);

	height = r_calc_rectheight (&block_rect);

	SetWindowPos (hlast, NULL, tab_rect.right - block_rect.left - r_calc_rectwidth (&rect), tab_rect.top + block_rect.top, r_calc_rectwidth (&rect), height, SWP_NOZORDER | SWP_NOACTIVATE);
	SetWindowPos (hfirst, NULL, tab_rect.right - block_rect.left - 2 * r_calc_rectwidth (&rect), tab_rect.top + block_rect.top, r_calc_rectwidth (&rect), height, SWP_NOZORDER | SWP_NOACTIVATE);

	ctrl_fitsegments (hwnd, IDC_EDITOR_KIND_CONNECTION, IDC_EDITOR_KIND_APP);
}

#define EDITOR_KIND_INDEX(kind) (((kind) == EDITOR_KIND_APP) ? 1 : 0)
#define EDITOR_KIND_KEY(kind) (((kind) == EDITOR_KIND_APP) ? CFG_SECTION_AUTORULE_EDITOR : CFG_SECTION_EDITOR)

static VOID editor_setminsize (
	_In_ PEDITOR_CONTEXT context
)
{
	r_layout_setoriginalsize (&context->layout_manager, context->minwidth, context->kind_minheight[EDITOR_KIND_INDEX (context->kind)]);
}

static VOID editor_limitminheight (
	_In_ HWND hwnd,
	_Inout_ PMINMAXINFO minmax
)
{
	MONITORINFO monitor_info = {0};

	monitor_info.cbSize = sizeof (monitor_info);

	if (GetMonitorInfoW (MonitorFromWindow (hwnd, MONITOR_DEFAULTTONEAREST), &monitor_info))
		minmax->ptMinTrackSize.y = min (minmax->ptMinTrackSize.y, r_calc_rectheight (&monitor_info.rcWork));
}

static VOID editor_fittabrow (
	_In_ HWND hwnd,
	_In_ PEDITOR_CONTEXT context
)
{
	RECT block_rect;
	RECT tab_rect;
	RECT first_rect;
	RECT last_rect;
	RECT window_rect;
	R_SIZE size;
	HWND htab;
	LONG dpi_value;
	LONG needed;

	if (!context->kinds || !context->layout_manager.list)
		return;

	htab = GetDlgItem (hwnd, IDC_TAB);

	if (!htab || !theme_gettabnavblock (htab, &block_rect))
		return;

	if (!GetClientRect (htab, &tab_rect) || !GetWindowRect (GetDlgItem (hwnd, IDC_EDITOR_KIND_CONNECTION), &first_rect) || !GetWindowRect (GetDlgItem (hwnd, IDC_EDITOR_KIND_APP), &last_rect) || !GetWindowRect (hwnd, &window_rect))
		return;

	dpi_value = r_dc_getwindowdpi (hwnd);

	needed = block_rect.right + r_dc_getdpi (12, dpi_value) + (last_rect.right - first_rect.left) + block_rect.left;

	if (needed <= tab_rect.right)
		return;

	window_rect.right += needed - tab_rect.right;

	SetWindowPos (hwnd, NULL, 0, 0, r_calc_rectwidth (&window_rect), r_calc_rectheight (&window_rect), SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);

	size.cx = r_calc_rectwidth (&window_rect);
	size.cy = r_calc_rectheight (&window_rect);

	r_dc_getsizedpivalue (&size, dpi_value, FALSE);

	context->minwidth = max (context->minwidth, size.cx);

	editor_setminsize (context);
}

static VOID editor_applykindsize (
	_In_ HWND hwnd,
	_In_ PEDITOR_CONTEXT context
)
{
	R_RECTANGLE rectangle;
	R_SIZE size;
	RECT rect;
	ULONG index;

	index = EDITOR_KIND_INDEX (context->kind);

	editor_setminsize (context);

	if (IsZoomed (hwnd) || !GetWindowRect (hwnd, &rect))
		return;

	size.cx = max (context->kind_size[index].cx, context->minwidth);
	size.cy = max (context->kind_size[index].cy, context->kind_minheight[index]);

	r_dc_getsizedpivalue (&size, r_dc_getwindowdpi (hwnd), TRUE);

	r_wnd_recttorectangle (&rectangle, &rect);

	rectangle.width = size.cx;
	rectangle.height = size.cy;

	r_wnd_adjustrectangletoworkingarea (&rectangle, NULL);

	r_wnd_setposition (hwnd, &rectangle.position, &rectangle.size);
}

static VOID editor_initkindsizes (
	_In_ HWND hwnd,
	_In_ PEDITOR_CONTEXT context
)
{
	RECT extra_rect = {0, 0, 0, 114}; // IDD_AUTORULE_GENERAL minus IDD_EDITOR_GENERAL, DLU
	R_SIZE extra;
	R_SIZE min_size;
	LONG dpi_value;

	dpi_value = r_dc_getwindowdpi (hwnd);

	context->minwidth = max (context->minwidth, context->layout_manager.original_size.cx);

	extra.cx = 0;
	extra.cy = MapDialogRect (hwnd, &extra_rect) ? extra_rect.bottom : 0;

	r_dc_getsizedpivalue (&extra, dpi_value, FALSE);

	context->kind_minheight[0] = context->layout_manager.original_size.cy;
	context->kind_minheight[1] = context->layout_manager.original_size.cy + extra.cy;

	for (ULONG i = 0; i < RTL_NUMBER_OF (context->kind_size); i++)
	{
		min_size.cx = context->minwidth;
		min_size.cy = context->kind_minheight[i];

		r_config_getsize (CFG_SIZE, &context->kind_size[i], &min_size, (i == 1) ? EDITOR_KIND_KEY (EDITOR_KIND_APP) : EDITOR_KIND_KEY (EDITOR_KIND_CONNECTION));
	}
}

static VOID editor_initkindswitch (
	_In_ HWND hwnd,
	_In_ PEDITOR_CONTEXT context
)
{
	HWND htip;
	BOOLEAN is_free;

	if (!context->kinds)
	{
		ShowWindow (GetDlgItem (hwnd, IDC_EDITOR_KIND_CONNECTION), SW_HIDE);
		ShowWindow (GetDlgItem (hwnd, IDC_EDITOR_KIND_APP), SW_HIDE);

		return;
	}

	ctrl_setsegments (hwnd, IDC_EDITOR_KIND_CONNECTION, IDC_EDITOR_KIND_APP, R_SEGMENT_NEUTRAL | R_SEGMENT_ALIGNRIGHT | R_SEGMENT_ICONONLY, R_SEGMENT_NEUTRAL | R_SEGMENT_ICONONLY);

	r_ctrl_setstring (hwnd, IDC_EDITOR_KIND_CONNECTION, r_locale_getstring (IDS_RULEKIND_CONNECTION));
	r_ctrl_setstring (hwnd, IDC_EDITOR_KIND_APP, r_locale_getstring (IDS_RULEKIND_APP));

	ctrl_setsegmenticons (hwnd, IDC_EDITOR_KIND_CONNECTION, IDC_EDITOR_KIND_APP, s_editor_kind_pngs, s_editor_kind_greypngs);

	htip = r_ctrl_createtip (hwnd);

	if (htip)
	{
		r_ctrl_settiptext (htip, hwnd, IDC_EDITOR_KIND_CONNECTION, r_locale_getstring (IDS_RULEKIND_CONNECTION));
		r_ctrl_settiptext (htip, hwnd, IDC_EDITOR_KIND_APP, r_locale_getstring (IDS_RULEKIND_APP));
	}

	r_ctrl_checkradio (hwnd, IDC_EDITOR_KIND_CONNECTION, IDC_EDITOR_KIND_APP, (context->kind == EDITOR_KIND_APP) ? IDC_EDITOR_KIND_APP : IDC_EDITOR_KIND_CONNECTION);

	is_free = (context->kinds == (EDITOR_KIND_CONNECTION | EDITOR_KIND_APP));

	r_ctrl_enable (hwnd, IDC_EDITOR_KIND_CONNECTION, is_free);
	r_ctrl_enable (hwnd, IDC_EDITOR_KIND_APP, is_free);
}

static VOID editor_carrydescription (
	_In_ PEDITOR_CONTEXT context,
	_In_ ULONG kind
)
{
	static CONST INT rule_ids[] = {IDC_RULE_NAME_ID, IDC_RULE_COMMENT_ID};
	static CONST INT autorule_ids[] = {IDC_AUTORULE_NAME, IDC_AUTORULE_COMMENT};

	PR_STRING string;
	HWND hrule;
	HWND hautorule;

	hrule = context->hrulepages[0];
	hautorule = context->autorule ? autoruleui_getpage (context->autorule, 0) : NULL;

	if (!hrule || !hautorule)
		return;

	for (ULONG_PTR i = 0; i < RTL_NUMBER_OF (rule_ids); i++)
	{
		string = r_ctrl_getstring ((kind == EDITOR_KIND_APP) ? hrule : hautorule, (kind == EDITOR_KIND_APP) ? rule_ids[i] : autorule_ids[i]);

		r_ctrl_setstring ((kind == EDITOR_KIND_APP) ? hautorule : hrule, (kind == EDITOR_KIND_APP) ? autorule_ids[i] : rule_ids[i], string ? string->buffer : L"");

		if (string)
			r_obj_dereference (string);
	}
}

static VOID editor_showkind (
	_In_ HWND hwnd,
	_In_ PEDITOR_CONTEXT context,
	_In_ ULONG kind
)
{
	HWND htab;
	HWND hpage;

	htab = GetDlgItem (hwnd, IDC_TAB);

	hpage = (HWND)r_tab_getitemlparam (hwnd, IDC_TAB, r_tab_getcurrentitem (hwnd, IDC_TAB));

	if (hpage)
		ShowWindow (hpage, SW_HIDE);

	if (context->autorule)
		autoruleui_setshown (context->autorule, FALSE);

	SendMessageW (htab, TCM_DELETEALLITEMS, 0, 0);

	// the locks of "Signature" and "File hash" belong to the tabs of an app rule
	RemovePropW (htab, L"r_tabdisabled");

	context->kind = kind;

	if (kind == EDITOR_KIND_APP)
	{
		r_tab_additem (hwnd, IDC_TAB, INT_ERROR, r_locale_getstring (IDS_GENERAL), I_DEFAULT, (LPARAM)autoruleui_getpage (context->autorule, AUTORULE_TAB_GENERAL));
		r_tab_additem (hwnd, IDC_TAB, INT_ERROR, r_locale_getstring (IDS_AUTORULE_CHECK_SIGNATURE), I_DEFAULT, (LPARAM)autoruleui_getpage (context->autorule, AUTORULE_TAB_SIGNATURE));
		r_tab_additem (hwnd, IDC_TAB, INT_ERROR, r_locale_getstring (IDS_AUTORULE_CHECK_HASH), I_DEFAULT, (LPARAM)autoruleui_getpage (context->autorule, AUTORULE_TAB_HASH));

		autoruleui_setshown (context->autorule, TRUE);
	}
	else
	{
		for (ULONG_PTR i = 0; i < EDITOR_RULEPAGES_COUNT; i++)
		{
			if (context->hrulepages[i])
				r_tab_additem (hwnd, IDC_TAB, INT_ERROR, r_locale_getstring ((LPWSTR)s_editor_rulepage_titles[i]), I_DEFAULT, (LPARAM)context->hrulepages[i]);
		}

		if (context->hrulepages[2])
			editor_settabtitle (context->hrulepages[2], IDC_RULE_APPS_ID);
	}

	InvalidateRect (htab, NULL, TRUE);

	editor_settitle (hwnd, context);

	editor_updatesave (hwnd, context);
}

static VOID editor_fitsegments (
	_In_ HWND hwnd,
	_In_ PEDITOR_CONTEXT context
)
{
	ctrl_fitallsegments (hwnd);

	if (context->hrulepages[0])
		ctrl_fitallsegments (context->hrulepages[0]);

	if (context->autorule)
	{
		ctrl_fitallsegments (autoruleui_getpage (context->autorule, 0));
		autoruleui_onsize (context->autorule);
	}
}

static LONG editor_getcontentheight (
	_In_ HWND hpage,
	_Out_ PLONG right
)
{
	RECT rect;
	LONG bottom = 0;

	*right = 0;

	for (HWND hctrl = GetWindow (hpage, GW_CHILD); hctrl; hctrl = GetWindow (hctrl, GW_HWNDNEXT))
	{
		// the style, not IsWindowVisible: the page of another tab is hidden
		if (!(r_wnd_getstyle (hctrl, GWL_STYLE) & WS_VISIBLE) || !GetWindowRect (hctrl, &rect))
			continue;

		MapWindowPoints (HWND_DESKTOP, hpage, (PPOINT)&rect, 2);

		bottom = max (bottom, rect.bottom);
		*right = max (*right, rect.right);
	}

	return bottom + options_scroll_getposition (hpage);
}

static VOID editor_resizepages (
	_In_ HWND hwnd,
	_In_ PEDITOR_CONTEXT context
)
{
	HWND hcurrent;

	r_layout_resize (&context->layout_manager, SIZE_RESTORED);

	hcurrent = (HWND)r_tab_getitemlparam (hwnd, IDC_TAB, r_tab_getcurrentitem (hwnd, IDC_TAB));

	for (HWND hpage = GetWindow (hwnd, GW_CHILD); hpage; hpage = GetWindow (hpage, GW_HWNDNEXT))
	{
		if (hpage == hcurrent || GetPropW (hpage, L"r_cardpage"))
			r_tab_adjustchild (hwnd, IDC_TAB, hpage);
	}

	// the layout sets every part of a segment switch where it was, rounded: side by side again
	editor_fitsegments (hwnd, context);
}

VOID editor_fitpages (
	_In_ HWND hwnd,
	_In_ BOOLEAN is_layoutdone
)
{
	PEDITOR_CONTEXT context;
	RECT page_rect;
	RECT margin_rect = {0, 0, 0, 4};
	LONG dpi_value;
	LONG content;
	LONG inset;
	LONG right;
	LONG bar;
	BOOLEAN is_changed = FALSE;
	BOOLEAN is_scrolling;

	context = editor_getcontext (hwnd);

	if (!context || !context->layout_manager.list || IsIconic (hwnd))
		return;

	dpi_value = r_dc_getwindowdpi (hwnd);
	bar = r_dc_getsystemmetrics (SM_CXVSCROLL, dpi_value);

	MapDialogRect (hwnd, &margin_rect);

	for (HWND hpage = GetWindow (hwnd, GW_CHILD); hpage; hpage = GetWindow (hpage, GW_HWNDNEXT))
	{
		if (!GetPropW (hpage, L"r_cardpage") || !GetWindowRect (hpage, &page_rect))
			continue;

		is_scrolling = !is_layoutdone && options_scroll_isscrolling (hpage);
		content = editor_getcontentheight (hpage, &right);

		if ((content > r_calc_rectheight (&page_rect)) == is_scrolling)
			continue;

		// the bar takes the margin at the right first, the cards give way for the rest
		inset = is_scrolling ? 0 : r_calc_clamp (bar + r_dc_getdpi (4, dpi_value) - (r_calc_rectwidth (&page_rect) - right), 0, bar);

		r_layout_setrightinset (&context->layout_manager, hpage, MulDiv (inset, USER_DEFAULT_SCREEN_DPI, dpi_value));

		is_changed = TRUE;
	}

	if (is_changed)
		editor_resizepages (hwnd, context);

	for (HWND hpage = GetWindow (hwnd, GW_CHILD); hpage; hpage = GetWindow (hpage, GW_HWNDNEXT))
	{
		if (!GetPropW (hpage, L"r_cardpage") || !GetWindowRect (hpage, &page_rect))
			continue;

		content = editor_getcontentheight (hpage, &right);

		if (content > r_calc_rectheight (&page_rect))
			content += margin_rect.bottom;

		options_scroll_setrange (hpage, content, r_calc_rectheight (&page_rect));
	}
}

static INT editor_getpagedialogid (
	_In_ HWND hwnd,
	_In_ PEDITOR_CONTEXT context
)
{
	static CONST INT autorule_pages[] = {IDD_AUTORULE_GENERAL, IDD_AUTORULE_PUBLISHER, IDD_AUTORULE_HASH};

	HWND hpage;
	INT tab_id;

	tab_id = r_tab_getcurrentitem (hwnd, IDC_TAB);

	if (!context->is_settorules)
		return (tab_id == 1) ? IDD_EDITOR_APPRULES : IDD_EDITOR_APPINFO;

	if (context->kind == EDITOR_KIND_APP)
		return (tab_id >= 0 && tab_id < (INT)RTL_NUMBER_OF (autorule_pages)) ? autorule_pages[tab_id] : IDD_AUTORULE_GENERAL;

	hpage = (tab_id != INT_ERROR) ? (HWND)r_tab_getitemlparam (hwnd, IDC_TAB, tab_id) : NULL;

	if (hpage && hpage == context->hrulepages[1])
		return IDD_EDITOR_RULE;

	if (hpage && hpage == context->hrulepages[2])
		return IDD_EDITOR_APPS;

	return IDD_EDITOR_GENERAL;
}

INT_PTR CALLBACK editor_dlgproc (
	_In_ HWND hwnd,
	_In_ UINT msg,
	_In_ WPARAM wparam,
	_In_ LPARAM lparam
)
{
	PEDITOR_CONTEXT context;

	switch (msg)
	{
		case WM_INITDIALOG:
		{
			PR_STRING string;

			context = (PEDITOR_CONTEXT)lparam;

			editor_setcontext (hwnd, context);

			s_editor_hwnd = hwnd;

			theme_settabnav (GetDlgItem (hwnd, IDC_TAB));

			if (context->is_settorules)
			{
				if (context->ptr_rule)
				{
					for (ULONG_PTR i = 0; i < EDITOR_RULEPAGES_COUNT; i++)
						context->hrulepages[i] = editor_addtabitem (hwnd, (LPWSTR)s_editor_rulepage_titles[i], (i == 0) ? IDD_EDITOR_GENERAL : (i == 1) ? IDD_EDITOR_RULE : IDD_EDITOR_APPS, context);
				}

				if (context->autorule && !autoruleui_createpages (hwnd, context->autorule))
					context->kinds &= ~EDITOR_KIND_APP;

				if (!context->hrulepages[0])
					context->kinds &= ~EDITOR_KIND_CONNECTION;

				if (!(context->kinds & context->kind))
					context->kind = (context->kinds & EDITOR_KIND_APP) ? EDITOR_KIND_APP : EDITOR_KIND_CONNECTION;

				editor_showkind (hwnd, context, context->kind);

				r_ctrl_setstring (hwnd, IDC_ENABLE_CHK, r_locale_getstring (IDS_ENABLE_CHK));

				if (context->kind == EDITOR_KIND_APP)
				{
					r_ctrl_checkbutton (hwnd, IDC_ENABLE_CHK, autoruleui_isenabled (context->autorule));
				}
				else if (context->ptr_rule)
				{
					r_ctrl_checkbutton (hwnd, IDC_ENABLE_CHK, !!(context->ptr_rule->is_enabled));
				}
			}
			else
			{
				editor_addtabitem (hwnd, IDS_GENERAL, IDD_EDITOR_APPINFO, context);
				editor_addtabitem (hwnd, IDS_RULES, IDD_EDITOR_APPRULES, context);

				r_ctrl_setstring (hwnd, IDC_ENABLE_CHK, r_locale_getstring (IDS_ENABLE_APP_CHK));

				r_ctrl_checkbutton (hwnd, IDC_ENABLE_CHK, context->original_enabled);

				// the name in full: the title bar shortens it with an ellipsis itself
				string = appinfo_getdisplayname (context->ptr_app);

				r_ctrl_setstring (hwnd, 0, r_obj_getstringordefault (string, L"<noname>"));

				if (string)
					r_obj_dereference (string);
			}

			editor_initkindswitch (hwnd, context);
			editor_placekindswitch (hwnd);

			r_layout_initializemanager (&context->layout_manager, hwnd);

			r_layout_setwindowanchor (&context->layout_manager, GetDlgItem (hwnd, IDC_EDITOR_KIND_CONNECTION), PR_LAYOUT_ANCHOR_TOP | PR_LAYOUT_ANCHOR_RIGHT);
			r_layout_setwindowanchor (&context->layout_manager, GetDlgItem (hwnd, IDC_EDITOR_KIND_APP), PR_LAYOUT_ANCHOR_TOP | PR_LAYOUT_ANCHOR_RIGHT);

			if (context->autorule)
				autoruleui_setanchors (&context->layout_manager, context->autorule);

			// the automatic anchors (r_layout_setitemanchor) would pin the lowest card, the action, to the
			// bottom and stretch it and its segment switch: the cards keep their height at the top
			for (HWND hpage = GetWindow (hwnd, GW_CHILD); hpage; hpage = GetWindow (hpage, GW_HWNDNEXT))
			{
				if (GetDlgItem (hpage, IDC_RULE_ACTION))
				{
					r_layout_setwindowanchor (&context->layout_manager, GetDlgItem (hpage, IDC_RULE_ACTION), PR_LAYOUT_ANCHOR_LEFT | PR_LAYOUT_ANCHOR_TOP | PR_LAYOUT_ANCHOR_RIGHT);
					r_layout_setwindowanchor (&context->layout_manager, GetDlgItem (hpage, IDC_RULE_ACTION_BLOCK), PR_LAYOUT_ANCHOR_LEFT | PR_LAYOUT_ANCHOR_TOP);
					r_layout_setwindowanchor (&context->layout_manager, GetDlgItem (hpage, IDC_RULE_ACTION_ALLOW), PR_LAYOUT_ANCHOR_LEFT | PR_LAYOUT_ANCHOR_TOP);

					// the segment switches keep their width at the left of their card (the automatic
					// anchors stretched "Incoming" and moved "Any"); the IP version moves with its card
					r_layout_setwindowanchor (&context->layout_manager, GetDlgItem (hpage, IDC_RULE_DIRECTION_OUT), PR_LAYOUT_ANCHOR_LEFT | PR_LAYOUT_ANCHOR_TOP);
					r_layout_setwindowanchor (&context->layout_manager, GetDlgItem (hpage, IDC_RULE_DIRECTION_IN), PR_LAYOUT_ANCHOR_LEFT | PR_LAYOUT_ANCHOR_TOP);
					r_layout_setwindowanchor (&context->layout_manager, GetDlgItem (hpage, IDC_RULE_DIRECTION_ANY), PR_LAYOUT_ANCHOR_LEFT | PR_LAYOUT_ANCHOR_TOP);
					r_layout_setwindowanchor (&context->layout_manager, GetDlgItem (hpage, IDC_RULE_VERSION_ANY), PR_LAYOUT_ANCHOR_TOP | PR_LAYOUT_ANCHOR_RIGHT);
					r_layout_setwindowanchor (&context->layout_manager, GetDlgItem (hpage, IDC_RULE_VERSION_V4), PR_LAYOUT_ANCHOR_TOP | PR_LAYOUT_ANCHOR_RIGHT);
					r_layout_setwindowanchor (&context->layout_manager, GetDlgItem (hpage, IDC_RULE_VERSION_V6), PR_LAYOUT_ANCHOR_TOP | PR_LAYOUT_ANCHOR_RIGHT);
					r_layout_setwindowanchor (&context->layout_manager, GetDlgItem (hpage, IDC_RULE_VERSION), PR_LAYOUT_ANCHOR_TOP | PR_LAYOUT_ANCHOR_RIGHT);
					r_layout_setwindowanchor (&context->layout_manager, GetDlgItem (hpage, IDC_RULE_PROTOCOL), PR_LAYOUT_ANCHOR_LEFT | PR_LAYOUT_ANCHOR_TOP | PR_LAYOUT_ANCHOR_RIGHT);
					r_layout_setwindowanchor (&context->layout_manager, GetDlgItem (hpage, IDC_RULE_PROTOCOL_ID), PR_LAYOUT_ANCHOR_LEFT | PR_LAYOUT_ANCHOR_TOP | PR_LAYOUT_ANCHOR_RIGHT);
					r_layout_setwindowanchor (&context->layout_manager, GetDlgItem (hpage, IDC_RULE_DIRECTION), PR_LAYOUT_ANCHOR_LEFT | PR_LAYOUT_ANCHOR_TOP | PR_LAYOUT_ANCHOR_RIGHT);
					r_layout_setwindowanchor (&context->layout_manager, GetDlgItem (hpage, IDC_RULE_TITLE_DESCRIPTION), PR_LAYOUT_ANCHOR_LEFT | PR_LAYOUT_ANCHOR_TOP | PR_LAYOUT_ANCHOR_RIGHT);
				}

				if (GetDlgItem (hpage, IDC_APP_NAME))
				{
					static CONST INT stretch_ids[] = {IDC_APP_NAME, IDC_APP_NAME_ID, IDC_APP_SIGNATURE_ID, IDC_APP_PATH, IDC_APP_PATH_ID, IDC_APP_HASH, IDC_APP_HASH_ID, IDC_APP_COMMENT, IDC_APP_COMMENT_ID, IDC_APP_AUTORULE_ID};
					static CONST INT right_ids[] = {IDC_APP_EXPLORE_ID, IDC_APP_HASH_COPY_ID, IDC_APP_HASH_RECHECK_ID};

					for (ULONG_PTR i = 0; i < RTL_NUMBER_OF (stretch_ids); i++)
						r_layout_setwindowanchor (&context->layout_manager, GetDlgItem (hpage, stretch_ids[i]), PR_LAYOUT_ANCHOR_LEFT | PR_LAYOUT_ANCHOR_TOP | PR_LAYOUT_ANCHOR_RIGHT);

					for (ULONG_PTR i = 0; i < RTL_NUMBER_OF (right_ids); i++)
						r_layout_setwindowanchor (&context->layout_manager, GetDlgItem (hpage, right_ids[i]), PR_LAYOUT_ANCHOR_TOP | PR_LAYOUT_ANCHOR_RIGHT);

					r_layout_setwindowanchor (&context->layout_manager, GetDlgItem (hpage, IDC_APP_ICON_ID), PR_LAYOUT_ANCHOR_LEFT | PR_LAYOUT_ANCHOR_TOP);
				}

				// the four anchors, not PR_LAYOUT_ANCHOR_ALL: that holds the DOCK bits too and lays the card over
				// the page
				if (GetDlgItem (hpage, IDC_RULE_LOCAL_ID))
				{
					r_layout_setwindowanchor (&context->layout_manager, GetDlgItem (hpage, IDC_RULE_LOCAL), PR_LAYOUT_ANCHOR_LEFT | PR_LAYOUT_ANCHOR_TOP | PR_LAYOUT_ANCHOR_RIGHT | PR_LAYOUT_ANCHOR_BOTTOM);
					r_layout_setwindowanchor (&context->layout_manager, GetDlgItem (hpage, IDC_RULE_LOCAL_ID), PR_LAYOUT_ANCHOR_LEFT | PR_LAYOUT_ANCHOR_TOP | PR_LAYOUT_ANCHOR_RIGHT | PR_LAYOUT_ANCHOR_BOTTOM);
					r_layout_setwindowanchor (&context->layout_manager, GetDlgItem (hpage, IDC_RULE_HINT), PR_LAYOUT_ANCHOR_LEFT | PR_LAYOUT_ANCHOR_RIGHT | PR_LAYOUT_ANCHOR_BOTTOM);
					r_layout_setwindowanchor (&context->layout_manager, GetDlgItem (hpage, IDC_RULE_PORTS_HINT), PR_LAYOUT_ANCHOR_LEFT | PR_LAYOUT_ANCHOR_RIGHT | PR_LAYOUT_ANCHOR_BOTTOM);
				}
			}

			for (HWND hpage = GetWindow (hwnd, GW_CHILD); hpage; hpage = GetWindow (hpage, GW_HWNDNEXT))
			{
				if (GetPropW (hpage, L"r_cardpage"))
					r_layout_setminheight (&context->layout_manager, hpage);
			}

			// owned by the main window, so above it anyway; topmost only with "Always on top" or while a
			// notification is shown, which is topmost itself and would cover the editor
			{
				HWND hnotify;

				hnotify = (HWND)_InterlockedCompareExchangePointer ((volatile PVOID_PTR)&config.hnotification, NULL, NULL);

				r_wnd_top (hwnd, r_config_getboolean (CFG_ALWAYS_ON_TOP, FALSE, NULL) || (hnotify && IsWindowVisible (hnotify)));
			}

			r_wnd_center (hwnd, GetParent (hwnd));

			r_ctrl_setstring (hwnd, IDC_SAVE, r_locale_getstring (IDS_SAVE));
			r_ctrl_setstring (hwnd, IDC_CLOSE, r_locale_getstring (IDS_CANCEL));

			SendMessageW (hwnd, DM_SETDEFID, IDC_SAVE, 0);

			r_tab_selectitem (hwnd, IDC_TAB, r_calc_clamp (context->page_id, 0, r_tab_getitemcount (hwnd, IDC_TAB)));

			autoruleui_setopenstep (L"theme and size of the editor");

			theme_initialize (hwnd, r_theme_isenabled ());

			// the widths after the theme set the fonts
			editor_fitsegments (hwnd, context);

			if (context->kinds)
			{
				// while the frame still has the size of a connection rule
				editor_initkindsizes (hwnd, context);

				if (context->kinds == (EDITOR_KIND_CONNECTION | EDITOR_KIND_APP))
				{
					ULONG kind = context->kind;

					editor_showkind (hwnd, context, (kind == EDITOR_KIND_APP) ? EDITOR_KIND_CONNECTION : EDITOR_KIND_APP);
					editor_fittabrow (hwnd, context);
					editor_showkind (hwnd, context, kind);
					editor_fittabrow (hwnd, context);

					r_tab_selectitem (hwnd, IDC_TAB, (kind == EDITOR_KIND_APP) ? 0 : r_calc_clamp (context->page_id, 0, r_tab_getitemcount (hwnd, IDC_TAB)));
				}
				else
				{
					editor_fittabrow (hwnd, context);
				}

				r_window_restoreposition (hwnd, EDITOR_KIND_KEY (context->kind));

				editor_applykindsize (hwnd, context);
			}
			else
			{
				r_window_restoreposition (hwnd, CFG_SECTION_EDITOR);
			}

			editor_fitpages (hwnd, FALSE);

			options_scroll_watchfocus (TRUE);

			// the main window stays usable; saving an app rule checks that it was not changed there meanwhile
			EnableWindow (GetParent (hwnd), TRUE);

			// posted, so it comes after the focus the tab switch sets on IDC_TAB; the comment field is disabled
			// on a read-only rule, so the focus goes to "Close" there
			if (context->page_id == 0)
			{
				HWND hpage;
				HWND hctrl = NULL;
				INT field_id;

				if (context->is_settorules && context->kind == EDITOR_KIND_APP)
				{
					hctrl = autoruleui_getfocus (context->autorule);
				}
				else
				{
					if (context->is_settorules)
						field_id = r_obj_isstringempty (context->ptr_rule->name) ? IDC_RULE_NAME_ID : IDC_RULE_COMMENT_ID;
					else
						field_id = IDC_APP_COMMENT_ID;

					hpage = editor_findtabpage (hwnd, field_id, NULL);

					if (hpage)
						hctrl = GetDlgItem (hpage, field_id);
				}

				if (!hctrl || !IsWindowEnabled (hctrl))
					hctrl = GetDlgItem (hwnd, IDC_CLOSE);

				if (hctrl)
					PostMessageW (hwnd, WM_NEXTDLGCTL, (WPARAM)hctrl, TRUE);
			}

			break;
		}

		case WM_DESTROY:
		{
			options_scroll_watchfocus (FALSE);

			context = editor_getcontext (hwnd);

			r_window_saveposition (hwnd, (context && context->kinds) ? EDITOR_KIND_KEY (context->kind) : CFG_SECTION_EDITOR);

			ctrl_destroysegmenticons (hwnd, IDC_EDITOR_KIND_CONNECTION, IDC_EDITOR_KIND_APP);

			if (context)
				r_layout_destroymanager (&context->layout_manager);

			editor_setcontext (hwnd, NULL);

			if (s_editor_hwnd == hwnd)
				s_editor_hwnd = NULL;

			break;
		}

		case WM_CLOSE:
		{
			EndDialog (hwnd, 0);
			break;
		}

		case WM_PAINT:
		{
			PAINTSTRUCT ps;
			HDC hdc;

			hdc = BeginPaint (hwnd, &ps);

			if (!hdc)
				break;

			r_dc_drawwindow (hdc, hwnd);

			EndPaint (hwnd, &ps);

			break;
		}

		case WM_DPICHANGED:
		{
			r_wnd_message_dpichanged (hwnd, wparam, lparam);

			context = editor_getcontext (hwnd);

			if (context && context->kinds)
			{
				ctrl_setsegmenticons (hwnd, IDC_EDITOR_KIND_CONNECTION, IDC_EDITOR_KIND_APP, s_editor_kind_pngs, s_editor_kind_greypngs);

				editor_fitsegments (hwnd, context);
				editor_fitpages (hwnd, FALSE);
			}

			break;
		}

		case WM_MOUSEWHEEL:
		{
			HWND hpage;

			hpage = (HWND)r_tab_getitemlparam (hwnd, IDC_TAB, r_tab_getcurrentitem (hwnd, IDC_TAB));

			if (!hpage || !options_scroll_onwheel (hpage, wparam))
				break;

			SetWindowLongPtrW (hwnd, DWLP_MSGRESULT, 0);

			return TRUE;
		}

		case WM_SETTINGCHANGE:
		{
			r_wnd_message_settingchange (hwnd, wparam, lparam);
			break;
		}

		case WM_SIZE:
		{
			context = editor_getcontext (hwnd);

			if (!context || !context->layout_manager.list || (wparam != SIZE_RESTORED && wparam != SIZE_MAXIMIZED))
				break;

			// first without scroll bars, editor_fitpages adds them where a page needs one
			for (HWND hpage = GetWindow (hwnd, GW_CHILD); hpage; hpage = GetWindow (hpage, GW_HWNDNEXT))
			{
				if (GetPropW (hpage, L"r_cardpage"))
					r_layout_setrightinset (&context->layout_manager, hpage, 0);
			}

			editor_resizepages (hwnd, context);
			editor_fitpages (hwnd, TRUE);

			break;
		}

		case WM_ENTERSIZEMOVE:
		case WM_SIZING:
		case WM_EXITSIZEMOVE:
		{
			PR_SIZE kind_size;

			context = editor_getcontext (hwnd);

			if (!context)
				break;

			if (context->kinds)
			{
				kind_size = &context->kind_size[EDITOR_KIND_INDEX (context->kind)];

				if (r_window_savesize (hwnd, msg, EDITOR_KIND_KEY (context->kind), kind_size))
					r_config_getsize (CFG_SIZE, kind_size, NULL, EDITOR_KIND_KEY (context->kind));
			}
			else
			{
				r_window_savesize (hwnd, msg, CFG_SECTION_EDITOR, &context->layout_manager.original_size);
			}

			break;
		}

		case WM_GETMINMAXINFO:
		{
			context = editor_getcontext (hwnd);

			if (!context)
				break;

			r_layout_resizeminimumsize (&context->layout_manager, lparam);

			// a higher minimum would keep "Save" below the edge of a small screen
			editor_limitminheight (hwnd, (PMINMAXINFO)lparam);

			break;
		}

		case WM_NOTIFY:
		{
			LPNMHDR nmlp = (LPNMHDR)lparam;

			switch (nmlp->code)
			{
				case TCN_SELCHANGING:
				{
					HWND hpage;
					INT item_id;

					item_id = r_tab_getcurrentitem (hwnd, IDC_TAB);
					hpage = (HWND)r_tab_getitemlparam (hwnd, IDC_TAB, item_id);

					context = editor_getcontext (hwnd);

					if (context)
						context->tab_previous = item_id;

					if (hpage)
						ShowWindow (hpage, SW_HIDE);

					break;
				}

				case TCN_SELCHANGE:
				{
					ULONG_PTR locked;
					HWND hpage;
					INT item_id;

					item_id = r_tab_getcurrentitem (hwnd, IDC_TAB);

					locked = (ULONG_PTR)GetPropW (nmlp->hwndFrom, L"r_tabdisabled");

					// a locked tab is reached only by keyboard or by code, a click never gets here (theme_tabs.c)
					if (item_id >= 0 && item_id < 32 && ((locked >> item_id) & 1))
					{
						INT count;
						INT previous;
						INT step;
						INT target;
						INT index;

						context = editor_getcontext (hwnd);

						count = r_tab_getitemcount (hwnd, IDC_TAB);
						previous = context ? r_calc_clamp (context->tab_previous, 0, max (count - 1, 0)) : 0;
						target = previous;

						step = (item_id > previous) ? 1 : -1;

						// past the end and around (Ctrl+Tab on the last tab): the other way round
						if (abs (item_id - previous) > 1)
							step = -step;

						for (INT i = 1; i < count; i++)
						{
							index = ((item_id + step * i) % count + count) % count;

							if (index == previous)
								break;

							if (index >= 32 || !((locked >> index) & 1))
							{
								target = index;
								break;
							}
						}

						if (target == item_id || ((locked >> target) & 1))
							target = 0;

						r_tab_selectitem (hwnd, IDC_TAB, target);

						break;
					}

					hpage = (HWND)r_tab_getitemlparam (hwnd, IDC_TAB, item_id);

					if (!hpage)
						break;

					r_tab_adjustchild (hwnd, IDC_TAB, hpage);

					ShowWindow (hpage, SW_SHOWNA);

					// keep the focus inside the editor, without it Esc does not reach IDCANCEL
					SendMessageW (hwnd, WM_NEXTDLGCTL, (WPARAM)GetDlgItem (hwnd, IDC_TAB), TRUE);
					SendMessageW (hwnd, DM_SETDEFID, IDC_SAVE, 0);

					break;
				}
			}

			break;
		}

		case WM_HELP:
		{
			context = editor_getcontext (hwnd);

			help_opencontext (HELP_CONTEXT_DIALOG, context ? editor_getpagedialogid (hwnd, context) : 0);

			SetWindowLongPtrW (hwnd, DWLP_MSGRESULT, TRUE);

			return TRUE;
		}

		case WM_COMMAND:
		{
			INT ctrl_id = LOWORD (wparam);

			switch (ctrl_id)
			{
				case IDC_EDITOR_KIND_CONNECTION:
				case IDC_EDITOR_KIND_APP:
				{
					ULONG kind;

					if (HIWORD (wparam) != BN_CLICKED)
						break;

					context = editor_getcontext (hwnd);

					if (!context)
						break;

					ctrl_redrawsegments (hwnd, IDC_EDITOR_KIND_CONNECTION, IDC_EDITOR_KIND_APP);

					kind = (ctrl_id == IDC_EDITOR_KIND_APP) ? EDITOR_KIND_APP : EDITOR_KIND_CONNECTION;

					if (kind == context->kind || !(context->kinds & kind))
						break;

					if (context->kind == EDITOR_KIND_CONNECTION)
						editor_cell_end (EDITOR_CELLEND_FOCUSLOST);

					editor_carrydescription (context, kind);
					editor_showkind (hwnd, context, kind);
					editor_applykindsize (hwnd, context);
					editor_fittabrow (hwnd, context);

					r_tab_selectitem (hwnd, IDC_TAB, 0);

					SendMessageW (hwnd, WM_NEXTDLGCTL, (WPARAM)GetDlgItem (hwnd, ctrl_id), TRUE);

					break;
				}

				case IDC_ENABLE_CHK:
				{
					context = editor_getcontext (hwnd);

					if (context && context->kind == EDITOR_KIND_APP && context->is_settorules && HIWORD (wparam) == BN_CLICKED)
						autoruleui_onenable (context->autorule);

					break;
				}

				case IDOK:
				case IDC_SAVE:
				{

					HWND hmain, hpage_apps, hpage_general, hpage_rule;
					PR_LIST rules = NULL;
					PR_LIST changed_rules = NULL;
					PR_OBJECT_POINTER object_ptr;
					PITEM_APP ptr_app = NULL;
					PITEM_RULE ptr_rule;
					PR_STRING string;
					WCHAR buffer[0x80];
					ULONG_PTR rule_idx;
					ULONG app_hash;
					INT item_id, listview_id;

					context = editor_getcontext (hwnd);

					if (!context)
						break;

					if (context->is_settorules && context->kind == EDITOR_KIND_APP)
					{
						if (context->autorule && autoruleui_savepages (context->autorule))
							EndDialog (hwnd, EDITOR_KIND_APP);

						break;
					}

					if (context->is_settorules)
					{
						hpage_general = editor_findtabpage (hwnd, IDC_RULE_NAME_ID, NULL);
						hpage_rule = editor_findtabpage (hwnd, IDC_RULE_REMOTE_ID, NULL);
						hpage_apps = editor_findtabpage (hwnd, IDC_RULE_APPS_ID, NULL);
					}
					else
					{
						hpage_general = editor_findtabpage (hwnd, IDC_APP_COMMENT_ID, NULL);
						hpage_rule = editor_findtabpage (hwnd, IDC_APP_RULES_ID, NULL);
						hpage_apps = NULL;
					}

					if (context->is_settorules)
					{
						// a listed rule that was deleted in the main window meanwhile, or replaced by a
						// reload of the rules file: filters built for it now would belong to no rule, so
						// it is not saved
						if (!context->is_newrule && !editor_isrulelisted (context->ptr_rule))
						{
							messagebox_show (hwnd, MB_OK | MB_ICONWARNING, NULL, r_locale_getstring (IDS_RULE_CHANGED));

							return FALSE;
						}

						if (!editor_cell_finish (hwnd))
							return FALSE;

						if (!hpage_general || !r_ctrl_getstringlength (hpage_general, IDC_RULE_NAME_ID))
							return FALSE;

						// the rows of "Not found" all unchecked and no other app checked: the rule
						// would apply to every app from now on
						if (hpage_apps && editor_hasmissinggroup (context) && rulesfile_isruleappbound (context->ptr_rule) && !editor_checkedcount (hpage_apps, IDC_RULE_APPS_ID))
						{
							INT tab_id;

							if (editor_findtabpage (hwnd, IDC_RULE_APPS_ID, &tab_id))
								r_tab_selectitem (hwnd, IDC_TAB, tab_id);

							if (messagebox_show (hwnd, MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2, NULL, r_locale_getstring (IDS_QUESTION_RULE_APPS_MISSING)) != IDYES)
								return FALSE;
						}

						if (context->ptr_rule->type == DATA_RULE_USER && !context->ptr_rule->is_readonly && editor_isruleunrestricted (context, hpage_general, hpage_rule, hpage_apps))
						{
							if (r_ctrl_isradiochecked (hpage_general, IDC_RULE_ACTION_BLOCK, IDC_RULE_ACTION_ALLOW) == IDC_RULE_ACTION_ALLOW)
							{
								INT tab_id;

								if (editor_findtabpage (hwnd, IDC_RULE_REMOTE_ID, &tab_id))
									r_tab_selectitem (hwnd, IDC_TAB, tab_id);

								messagebox_show (hwnd, MB_OK | MB_ICONWARNING, NULL, r_locale_getstring (IDS_RULE_ALLOW_UNRESTRICTED));

								return FALSE;
							}

							if (messagebox_show (hwnd, MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2, NULL, r_locale_getstring (IDS_QUESTION_RULE_BLOCK_UNRESTRICTED)) != IDYES)
								return FALSE;
						}

						if (!context->ptr_rule->is_readonly && hpage_rule && !editor_isportprotocol (editor_getprotocol (hpage_rule)))
						{
							if (editor_hasports (hpage_rule, IDC_RULE_REMOTE_ID) || editor_hasports (hpage_rule, IDC_RULE_LOCAL_ID))
							{
								INT tab_id;

								if (editor_findtabpage (hwnd, IDC_RULE_REMOTE_ID, &tab_id))
									r_tab_selectitem (hwnd, IDC_TAB, tab_id);

								if (messagebox_show (hwnd, MB_YESNO | MB_ICONWARNING, NULL, r_locale_getstring (IDS_QUESTION_RULE_PORTS_IGNORED)) != IDYES)
									return FALSE;
							}
						}

						context->ptr_rule->is_haveerrors = FALSE;

						if (!context->ptr_rule->is_readonly)
						{
							string = r_ctrl_getstring (hpage_general, IDC_RULE_NAME_ID);

							if (!string)
								return FALSE;

							r_str_trimstring2 (&string->sr, DIVIDER_TRIM DIVIDER_RULE, 0);

							if (r_obj_isstringempty2 (string))
							{
								r_ctrl_showballoontip (hpage_general, IDC_RULE_NAME_ID, 0, NULL, r_locale_getstring (IDS_STATUS_EMPTY));

								r_obj_dereference (string);

								return FALSE;
							}

							{
								PR_STRING comment;
								PR_STRING rule_remote = NULL;
								PR_STRING rule_local = NULL;
								PR_STRING protocol_str;
								ULONG rule_hash;
								UINT8 protocol;
								ADDRESS_FAMILY af;
								FWP_DIRECTION direction;
								FWP_ACTION_TYPE action;
								INT checked_id;

								rule_hash = r_str_gethash2 (&string->sr, TRUE);

								comment = r_ctrl_getstring (hpage_general, IDC_RULE_COMMENT_ID);

								if (comment)
									r_str_trimstring2 (&comment->sr, DIVIDER_TRIM DIVIDER_RULE, 0);

								if (hpage_rule)
								{
									rule_remote = editor_getrulesfromlistview (hpage_rule, IDC_RULE_REMOTE_ID, INT_ERROR);
									rule_local = editor_getrulesfromlistview (hpage_rule, IDC_RULE_LOCAL_ID, INT_ERROR);
								}

								// CB_ERR would become protocol 255
								protocol = context->ptr_rule->protocol;

								item_id = r_combobox_getcurrentitem (hpage_general, IDC_RULE_PROTOCOL_ID);

								if (item_id != CB_ERR)
									protocol = (UINT8)r_combobox_getitemlparam (hpage_general, IDC_RULE_PROTOCOL_ID, item_id);

								af = context->ptr_rule->af;

								item_id = r_ctrl_isradiochecked (hpage_general, IDC_RULE_VERSION_ANY, IDC_RULE_VERSION_V6);

								if (item_id >= IDC_RULE_VERSION_ANY && item_id <= IDC_RULE_VERSION_V6)
									af = (item_id == IDC_RULE_VERSION_V4) ? AF_INET : (item_id == IDC_RULE_VERSION_V6) ? AF_INET6 : AF_UNSPEC;

								r_str_printf (buffer, RTL_NUMBER_OF (buffer), SZ_PROTOCOL_UNKNOWN L" (%" TEXT (PRIu8) L")", protocol);

								// 0 (any) has no text, as after loading the rules file
								protocol_str = protocol ? r_obj_createstring (rules_xml_getprotoname (protocol, af, buffer)) : NULL;

								checked_id = r_ctrl_isradiochecked (hpage_general, IDC_RULE_DIRECTION_OUT, IDC_RULE_DIRECTION_ANY);

								direction = (checked_id == IDC_RULE_DIRECTION_IN) ? FWP_DIRECTION_INBOUND :
									(checked_id == IDC_RULE_DIRECTION_OUT) ? FWP_DIRECTION_OUTBOUND : FWP_DIRECTION_MAX;

								checked_id = r_ctrl_isradiochecked (hpage_general, IDC_RULE_ACTION_BLOCK, IDC_RULE_ACTION_ALLOW);

								action = (checked_id == IDC_RULE_ACTION_ALLOW) ? FWP_ACTION_PERMIT : FWP_ACTION_BLOCK;

								// a filter build on the apply worker and the debounced save read these
								// strings under lock_rules shared; the old ones are freed right here
								r_queuedlock_acquireexclusive (&lock_rules);

								r_obj_movereference ((PVOID_PTR)&context->ptr_rule->name, string);
								r_obj_movereference ((PVOID_PTR)&context->ptr_rule->comment, comment);

								if (hpage_rule)
								{
									r_obj_movereference ((PVOID_PTR)&context->ptr_rule->rule_remote, rule_remote);
									r_obj_movereference ((PVOID_PTR)&context->ptr_rule->rule_local, rule_local);
								}

								r_obj_movereference ((PVOID_PTR)&context->ptr_rule->protocol_str, protocol_str);

								context->ptr_rule->rule_hash = rule_hash;
								context->ptr_rule->protocol = protocol;
								context->ptr_rule->af = af;
								context->ptr_rule->direction = direction;
								context->ptr_rule->action = action;

								if (context->ptr_rule->type == DATA_RULE_USER)
									context->ptr_rule->weight = (action == FWP_ACTION_BLOCK) ? FWW_RULE_USER_BLOCK : FWW_RULE_USER;

								r_queuedlock_releaseexclusive (&lock_rules);
							}
						}

						if (hpage_apps && !context->pending_apps && rulesfile_isruleappbound (context->ptr_rule))
						{
							PR_STRING apps_unresolved;
							PR_ARRAY app_hashes;

							apps_unresolved = editor_getcheckedmissing (hpage_apps, context);
							app_hashes = r_obj_createarray (sizeof (ULONG), 0x10, NULL);

							for (INT i = 0; i < r_listview_getitemcount (hpage_apps, IDC_RULE_APPS_ID); i++)
							{
								if (!r_listview_isitemchecked (hpage_apps, IDC_RULE_APPS_ID, i))
									continue;

								if (editor_ismissingrow (listview_getitemcontext (hpage_apps, IDC_RULE_APPS_ID, i)))
									continue;

								app_hash = (ULONG)listview_getitemcontext (hpage_apps, IDC_RULE_APPS_ID, i);

								if ((context->ptr_rule->is_fordriver || context->ptr_rule->is_forservice) && rulesfile_issystemhash (app_hash))
									continue;

								if (rulesfile_isappfound (app_hash))
									r_obj_addarrayitem (app_hashes, &app_hash, NULL);
							}

							// the filter build copies the app set under lock_rules shared
							r_queuedlock_acquireexclusive (&lock_rules);

							r_obj_clearhashtable (context->ptr_rule->apps);
							r_obj_movereference ((PVOID_PTR)&context->ptr_rule->apps_unresolved, apps_unresolved);

							for (ULONG_PTR i = 0; i < r_obj_getarraysize (app_hashes); i++)
								r_obj_addhashtableitem (context->ptr_rule->apps, *(PULONG)r_obj_getarrayitem (app_hashes, i), NULL);

							r_queuedlock_releaseexclusive (&lock_rules);

							r_obj_dereference (app_hashes);
						}

						rulesfile_ruleenable (context->ptr_rule, r_ctrl_isbuttonchecked (hwnd, IDC_ENABLE_CHK), TRUE);

						if (hpage_apps && context->ptr_rule->type == DATA_RULE_BLOCKLIST && rulesfile_isruleappbound (context->ptr_rule))
							rulesfile_ruleconfig_setapps (context->ptr_rule);

						// the source's checkbox in the options is the same switch as the rule's
						if (context->ptr_rule->type == DATA_RULE_BLOCKLIST)
							options_blocklist_refresh ();

						ptr_rule = context->is_newrule ? NULL : editor_savetolistedrule (context->ptr_rule);

						if (ptr_rule)
						{
							rules = r_obj_createlist (1, &r_obj_dereference);

							r_obj_addlistitem (rules, ptr_rule, NULL);
						}
					}
					else
					{
						// the entry the app has now: a reload of the rules file in the main window
						// replaces every app entry, deleting the app removes it (nothing to save then)
						ptr_app = rulesfile_getappitem (context->ptr_app->app_hash);

						if (!ptr_app)
							break;

						if (ptr_app->type != context->ptr_app->type || !ptr_app->original_path || !context->ptr_app->original_path ||
							!r_str_isequal (&ptr_app->original_path->sr, &context->ptr_app->original_path->sr, TRUE))
						{
							r_obj_dereference (ptr_app);
							break;
						}

						apptimer_edit (ptr_app, context->original_enabled, context->original_timer, context->original_filechanged,
							context->original_hash, r_ctrl_isbuttonchecked (hwnd, IDC_ENABLE_CHK));

						rules = r_obj_createlist (1, NULL);

						r_obj_addlistitem (rules, ptr_app, NULL);

						if (hpage_general)
						{
							string = r_ctrl_getstring (hpage_general, IDC_APP_COMMENT_ID);

							if (string)
								r_str_trimstring2 (&string->sr, DIVIDER_TRIM DIVIDER_RULE, 0);

							rulesfile_setappinfo_comment (ptr_app, string);
						}

						if (hpage_rule && context->app_rules)
						{
							INT touched_listviews[8];
							INT touched_count = 0;
							BOOLEAN is_anychanged = FALSE;
							BOOLEAN is_checked;
							BOOLEAN is_changed;

							for (INT i = 0; i < r_listview_getitemcount (hpage_rule, IDC_APP_RULES_ID); i++)
							{
								rule_idx = listview_getitemcontext (hpage_rule, IDC_APP_RULES_ID, i);
								object_ptr = r_obj_findhashtable (context->app_rules, rule_idx);

								if (!object_ptr)
									continue;

								ptr_rule = (PITEM_RULE)object_ptr->object_body;

								if (!ptr_rule)
									continue;

								// read before the lock: the handlers of this list take lock_rules shared
								is_checked = r_listview_isitemchecked (hpage_rule, IDC_APP_RULES_ID, i);

								// exclusive: the filter build copies the app set under lock_rules shared.
								// A rule deleted in the main window meanwhile, or replaced by a reload of
								// the rules file, is skipped; the others are found by themselves, not by
								// the index the row was filled with
								r_queuedlock_acquireexclusive (&lock_rules);

								ptr_rule = editor_getlistedrule_locked (ptr_rule);

								is_changed = ptr_rule && rulesfile_setruletoapp (ptr_rule, ptr_app, is_checked);

								if (is_changed)
									r_obj_reference (ptr_rule);

								r_queuedlock_releaseexclusive (&lock_rules);

								if (!is_changed)
									continue;

								is_anychanged = TRUE;

								if (!changed_rules)
									changed_rules = r_obj_createlist (0x04, &r_obj_dereference);

								r_obj_addlistitem (changed_rules, ptr_rule, NULL);

								listview_id = listview_getbytype (ptr_rule->type);

								if (listview_id == 0)
									continue;

								for (INT k = 0; k < touched_count; k++)
								{
									if (touched_listviews[k] == listview_id)
									{
										listview_id = 0;
										break;
									}
								}

								if (listview_id != 0 && touched_count < RTL_NUMBER_OF (touched_listviews))
									touched_listviews[touched_count++] = listview_id;
							}

							if (is_anychanged)
							{
								hmain = app_frame_gethwnd ();

								if (hmain)
								{
									for (INT k = 0; k < touched_count; k++)
										listview_updateby_id (hmain, touched_listviews[k], 0);

									listview_updateitemby_param (hmain, ptr_app->app_hash, TRUE);
								}
							}
						}
					}

					if (rules)
					{
						if (!r_obj_isempty2 (rules) && wfp_isfiltersinstalled ())
						{
							if (context->is_settorules)
							{
								wfp_createrulefilters (wfp_getenginehandle (), rules, DBG_ARG, FALSE);

								hmain = app_frame_gethwnd ();

								if (hmain)
									remoteguard_checkrules (hmain, rules);
							}
							else
							{
								wfp_createappfilters (wfp_getenginehandle (), rules, DBG_ARG, FALSE);
							}
						}

						r_obj_dereference (rules);
					}

					if (changed_rules)
					{
						if (wfp_isfiltersinstalled ())
						{
							wfp_createrulefilters (wfp_getenginehandle (), changed_rules, DBG_ARG, FALSE);

							hmain = app_frame_gethwnd ();

							if (hmain)
								remoteguard_checkrules (hmain, changed_rules);
						}

						r_obj_dereference (changed_rules);
					}

					if (ptr_app)
						r_obj_dereference (ptr_app);

					EndDialog (hwnd, 1);

					break;
				}

				case IDCANCEL:
				{
					HWND hpage, hsearch;
					INT item_id;

					item_id = r_tab_getcurrentitem (hwnd, IDC_TAB);

					hpage = (HWND)r_tab_getitemlparam (hwnd, IDC_TAB, item_id);

					if (hpage)
					{
						hsearch = GetDlgItem (hpage, IDC_SEARCH);

						if (hsearch)
						{
							if (GetFocus () == hsearch && r_ctrl_getstringlength (hsearch, 0))
							{
								r_ctrl_setstring (hsearch, 0, L"");

								SetFocus (hwnd);

								break;
							}
						}
					}

					FALLTHROUGH;
				}

				case IDC_CLOSE:
				{
					EndDialog (hwnd, 0);
					break;
				}
			}

			break;
		}
	}

	return FALSE;
}
