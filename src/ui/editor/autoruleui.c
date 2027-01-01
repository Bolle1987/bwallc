// Copyright (c) 2027 Bolle - https://github.com/Bolle1987

#include "lib/routine.h"
#include "ui/editor/autoruleui.h"
#include "res/resource.h"
#include "app/messagebox.h"
#include "app/messages.h"
#include "core/appinfo.h"
#include "core/apptimer.h"
#include "core/autorule.h"
#include "core/config_keys.h"
#include "core/model.h"
#include "core/rulesfile.h"
#include "core/state.h"
#include "core/verify.h"
#include "wfp/wfp.h"
#include "ui/ctrlhelpers.h"
#include "ui/editor/editor.h"
#include "ui/listview.h"
#include "ui/menus.h"
#include "ui/notifications.h"
#include "ui/options/options_scroll.h"
#include "ui/search.h"
#include "ui/tabs.h"
#include "ui/theme/theme.h"
#include "ui/trusted.h"
#include "ui/userrules.h"

#include <oleacc.h>

// Path-rule rows use IDC_AUTORULES in the Separate view and USERRULES_PATHROW
// inside IDC_RULES_CUSTOM in the other views.

static ULONG autoruleui_getrowid (
	_In_ HWND hwnd,
	_In_ INT listview_id,
	_In_ INT item_id
)
{
	ULONG_PTR id_code;

	id_code = listview_getitemcontext (hwnd, listview_id, item_id);

	if (listview_id == IDC_AUTORULES)
		return (ULONG)id_code;

	if (listview_id == IDC_RULES_CUSTOM && userrules_ispathrow (id_code))
		return (ULONG)(id_code & ~USERRULES_PATHROW);

	return 0;
}

static ULONG_PTR autoruleui_getrowcode (
	_In_ INT listview_id,
	_In_ ULONG rule_id
)
{
	return (listview_id == IDC_AUTORULES) ? rule_id : (rule_id | USERRULES_PATHROW);
}

static VOID autoruleui_getpublishertext (
	_In_ PITEM_AUTORULE ptr_rule,
	_Out_writes_ (buffer_size) LPWSTR buffer,
	_In_ ULONG_PTR buffer_size
)
{
	WCHAR count_string[16];
	PR_STRING publisher_name;

	if (ptr_rule->is_hash && !ptr_rule->is_publisher)
	{
		if (ptr_rule->hash_entries)
		{
			r_str_fromulong (count_string, RTL_NUMBER_OF (count_string), (ULONG)r_obj_getarraysize (ptr_rule->hash_entries));

			r_str_printf (buffer, buffer_size, menus_getsafenameformat (r_locale_getstring (IDS_AUTORULE_COLUMN_HASHCOUNT)), count_string);
		}
		else
		{
			r_str_copy (buffer, buffer_size, r_locale_getstring (IDS_AUTORULE_COLUMN_HASHDAMAGED));
		}

		return;
	}

	if (ptr_rule->rule_status == AUTORULE_STATUS_USERWRITABLE)
	{
		r_str_copy (buffer, buffer_size, r_locale_getstring (IDS_AUTORULE_COLUMN_NEEDSCHECK));

		return;
	}

	publisher_name = autorule_getsubjectname (ptr_rule->publisher.subject);

	if (publisher_name)
	{
		r_str_copy (buffer, buffer_size, publisher_name->buffer);

		r_obj_dereference (publisher_name);
	}
	else
	{
		r_str_copy (buffer, buffer_size, r_obj_getstringordefault (ptr_rule->publisher.subject, L"-"));
	}
}

static VOID autoruleui_getappcounttext (
	_In_ PITEM_AUTORULE ptr_rule,
	_Out_writes_ (buffer_size) LPWSTR buffer,
	_In_ ULONG_PTR buffer_size
)
{
	WCHAR count_string[16];
	ULONG count;

	count = autorule_countapps (ptr_rule);

	if (count == 1)
	{
		r_str_copy (buffer, buffer_size, r_locale_getstring (IDS_AUTORULE_APPCOUNT_ONE));
	}
	else
	{
		r_str_fromulong (count_string, RTL_NUMBER_OF (count_string), count);

		r_str_printf (buffer, buffer_size, menus_getsafenameformat (r_locale_getstring (IDS_AUTORULE_APPCOUNT)), count_string);
	}
}

VOID autoruleui_initlistview (
	_In_ HWND hwnd,
	_In_ ULONG ex_style
)
{
	HWND hlistview;

	hlistview = GetDlgItem (hwnd, IDC_AUTORULES);

	if (!hlistview)
		return;

	r_tab_adjustchild (hwnd, IDC_TAB, hlistview);

	r_listview_setstyle (hwnd, IDC_AUTORULES, ex_style | LVS_EX_CHECKBOXES, TRUE);

	r_listview_addcolumn (hwnd, IDC_AUTORULES, LV_COLUMN_AUTORULES_NAME, L"", -25, LVCFMT_LEFT);
	r_listview_addcolumn (hwnd, IDC_AUTORULES, LV_COLUMN_AUTORULES_ACTION, L"", -10, LVCFMT_LEFT);
	r_listview_addcolumn (hwnd, IDC_AUTORULES, LV_COLUMN_AUTORULES_PATTERN, L"", -45, LVCFMT_LEFT);
	r_listview_addcolumn (hwnd, IDC_AUTORULES, LV_COLUMN_AUTORULES_PUBLISHER, L"", -10, LVCFMT_LEFT);
	r_listview_addcolumn (hwnd, IDC_AUTORULES, LV_COLUMN_AUTORULES_MATCHES, L"", -10, LVCFMT_LEFT);

	r_listview_addgroup (hwnd, IDC_AUTORULES, 0, L"", 0, LVGS_COLLAPSIBLE, LVGS_COLLAPSIBLE);
	r_listview_addgroup (hwnd, IDC_AUTORULES, 1, L"", 0, LVGS_COLLAPSIBLE, LVGS_COLLAPSIBLE);

	r_listview_addgroup (hwnd, IDC_AUTORULES, LV_HIDDEN_GROUP_ID, L"", 0, LVGS_COLLAPSED | LVGS_HIDDEN | LVGS_NOHEADER, LVGS_COLLAPSED | LVGS_HIDDEN | LVGS_NOHEADER);

	listview_setfont (hwnd, IDC_AUTORULES);

	listview_restorecolumns (hwnd, IDC_AUTORULES);

	BringWindowToTop (hlistview);
}

VOID autoruleui_localize (
	_In_ HWND hwnd
)
{
	r_listview_setcolumn (hwnd, IDC_AUTORULES, LV_COLUMN_AUTORULES_NAME, r_locale_getstring (IDS_NAME), 0);
	r_listview_setcolumn (hwnd, IDC_AUTORULES, LV_COLUMN_AUTORULES_ACTION, r_locale_getstring (IDS_ACTION), 0);
	r_listview_setcolumn (hwnd, IDC_AUTORULES, LV_COLUMN_AUTORULES_PATTERN, r_locale_getstring (IDS_AUTORULE_COLUMN_PATTERN), 0);
	r_listview_setcolumn (hwnd, IDC_AUTORULES, LV_COLUMN_AUTORULES_PUBLISHER, r_locale_getstring (IDS_AUTORULE_COLUMN_PUBLISHER), 0);
	r_listview_setcolumn (hwnd, IDC_AUTORULES, LV_COLUMN_AUTORULES_MATCHES, r_locale_getstring (IDS_AUTORULE_COLUMN_MATCHES), 0);

	userrules_update (hwnd);
}

static VOID autoruleui_showdamaged (
	_In_ HWND hwnd,
	_In_ ULONG rule_id
)
{
	INT listview_id = userrules_getpathlist ();
	ULONG_PTR code = autoruleui_getrowcode (listview_id, rule_id);
	INT item_id;

	tabs_settabid (hwnd, listview_id);
	search_flushfilter (hwnd);
	item_id = listview_finditem (hwnd, listview_id, code);

	if (item_id == INT_ERROR)
		return;

	if (config.hsearchbar && listview_isitemhidden (r_listview_getitemlparam (hwnd, listview_id, item_id)))
	{
		r_ctrl_setstring (config.hsearchbar, 0, L"");
		search_flushfilter (hwnd);
		listview_sort (hwnd, listview_id, INT_ERROR, FALSE);
		item_id = listview_finditem (hwnd, listview_id, code);

		if (item_id == INT_ERROR)
			return;
	}

	r_listview_setgroup (hwnd, listview_id, r_listview_getitemgroup (hwnd, listview_id, item_id), NULL, 0, LVGS_COLLAPSED);
	r_listview_setitemvisible (hwnd, listview_id, item_id);
	r_wnd_toggle (hwnd, TRUE);
	SetFocus (GetDlgItem (hwnd, listview_id));
}

VOID autoruleui_warnhashes (
	_In_ HWND hwnd
)
{
	TASKDIALOGCONFIG tdc = {0};
	TASKDIALOG_BUTTON buttons[2] = {0};
	R_STRINGBUILDER sb;
	PITEM_AUTORULE damaged[7];
	PITEM_AUTORULE rule;
	PR_LIST rules = autorule_getsnapshot ();
	ULONG count = 0;
	PITEM_AUTORULE first;
	BOOLEAN can_edit;
	INT answer;

	for (ULONG_PTR i = 0; i < r_obj_getlistsize (rules) && count < RTL_NUMBER_OF (damaged); i++)
	{
		rule = (PITEM_AUTORULE)r_obj_getlistitem (rules, i);

		if (rule && autorule_needshashrepair (rule))
			damaged[count++] = rule;
	}

	if (!count)
	{
		r_obj_dereference (rules);
		return;
	}

	first = r_obj_reference (damaged[0]);
	r_obj_initializestringbuilder (&sb, 0x100);

	for (ULONG i = 0; i < count; i++)
	{
		WCHAR fallback[16];
		PR_STRING name;

		if (i)
			r_obj_appendstringbuilder (&sb, SZ_CRLF);

		if (i == RTL_NUMBER_OF (damaged) - 1)
		{
			r_obj_appendstringbuilder (&sb, L"\x2026");
			break;
		}

		rule = damaged[i];
		name = r_obj_createstring (r_obj_getstringorempty (rule->name));
		r_str_trimstring2 (&name->sr, L" \t\r\n", 0);
		r_str_replacechar (&name->sr, L'\r', L' ');
		r_str_replacechar (&name->sr, L'\n', L' ');
		r_str_replacechar (&name->sr, L'\t', L' ');

		r_str_printf (fallback, RTL_NUMBER_OF (fallback), L"#%" TEXT (PR_ULONG), rule->rule_id);
		r_obj_appendstringbuilderformat (&sb, count == 1 ? menus_getsafenameformat (r_locale_getstring (IDS_HASH_WARNING_RULE)) : L"%s", r_obj_getstringordefault (name, fallback));
		r_obj_dereference (name);
	}

	r_obj_dereference (rules);
	r_obj_appendstringbuilderformat (&sb, L"\r\n\r\n%s", r_locale_getstring (IDS_HASH_WARNING_HELP));

	can_edit = count == 1 && !editor_isopen ();
	buttons[0].nButtonID = IDYES;
	buttons[0].pszButtonText = r_locale_getstring (can_edit ? IDS_HASH_WARNING_EDIT : IDS_HASH_WARNING_SHOW);
	buttons[1].nButtonID = IDCANCEL;
	buttons[1].pszButtonText = r_locale_getstring (IDS_HASH_WARNING_LATER);

	tdc.cbSize = sizeof (tdc);
	tdc.dwFlags = TDF_ALLOW_DIALOG_CANCELLATION | TDF_SIZE_TO_CONTENT;
	tdc.hwndParent = hwnd;
	tdc.hInstance = r_sys_getimagebase ();
	tdc.pfCallback = &r_msg_callback;
	tdc.pszWindowTitle = r_app_getname ();
	tdc.pszMainIcon = TD_WARNING_ICON;
	tdc.pszMainInstruction = r_locale_getstring (count == 1 ? IDS_HASH_WARNING_TITLE : IDS_HASH_WARNING_MANY);
	tdc.pszContent = sb.string->buffer;
	tdc.pButtons = buttons;
	tdc.cButtons = RTL_NUMBER_OF (buttons);
	tdc.nDefaultButton = IDYES;
	tdc.cxWidth = taskdialog_fitwidth (&tdc);

	if (SUCCEEDED (taskdialog_show (&tdc, &answer, NULL)) && answer == IDYES)
	{
		rule = autorule_getbyid (first->rule_id);

		if (rule)
		{
			if (rule == first)
			{
				if (can_edit && !editor_isopen ())
					editor_editautorule (hwnd, rule, TRUE);
				else
					autoruleui_showdamaged (hwnd, first->rule_id);
			}

			r_obj_dereference (rule);
		}
	}

	r_obj_dereference (first);
	r_obj_deletestringbuilder (&sb);
}

VOID autoruleui_refresh (
	_In_ HWND hwnd,
	_In_ ULONG select_id
)
{
	PITEM_AUTORULE ptr_rule;
	PR_LIST rules;
	INT listview_id;
	INT item_id;

	if (!GetDlgItem (hwnd, IDC_AUTORULES) || !GetDlgItem (hwnd, IDC_RULES_CUSTOM))
		return;

	listview_id = userrules_getpathlist ();

	rules = autorule_getsnapshot ();

	// locked: filling the checkboxes is not a click (mainwnd_onitemchanged); the contexts of
	// the old rows go with LVN_DELETEITEM. The rows leave both lists and come back into the one
	// of the view.
	listview_lock (hwnd, IDC_AUTORULES);

	r_listview_deleteallitems (hwnd, IDC_AUTORULES);

	listview_unlock (hwnd, IDC_AUTORULES);

	listview_lock (hwnd, IDC_RULES_CUSTOM);

	for (item_id = r_listview_getitemcount (hwnd, IDC_RULES_CUSTOM) - 1; item_id >= 0; item_id--)
	{
		if (userrules_ispathrow (listview_getitemcontext (hwnd, IDC_RULES_CUSTOM, item_id)))
			r_listview_deleteitem (hwnd, IDC_RULES_CUSTOM, item_id);
	}

	listview_unlock (hwnd, IDC_RULES_CUSTOM);

	listview_lock (hwnd, listview_id);

	for (ULONG_PTR i = 0; i < r_obj_getlistsize (rules); i++)
	{
		ptr_rule = (PITEM_AUTORULE)r_obj_getlistitem (rules, i);

		if (!ptr_rule)
			continue;

		item_id = r_listview_getitemcount (hwnd, listview_id);

		item_id = r_listview_additem (hwnd, listview_id, item_id, LPSTR_TEXTCALLBACK, I_IMAGECALLBACK, I_GROUPIDCALLBACK, listview_createcontext (autoruleui_getrowcode (listview_id, ptr_rule->rule_id)));

		if (item_id != INT_ERROR)
			r_listview_setitemcheck (hwnd, listview_id, item_id, !!ptr_rule->is_enabled);
	}

	listview_unlock (hwnd, listview_id);

	r_obj_dereference (rules);

	listview_updateby_id (hwnd, listview_id, 0);

	if (select_id)
	{
		item_id = listview_finditem (hwnd, listview_id, autoruleui_getrowcode (listview_id, select_id));

		if (item_id != INT_ERROR)
			r_listview_setitemvisible (hwnd, listview_id, item_id);
	}

	userrules_update (hwnd);
}

VOID autoruleui_displayinfo (
	_In_ HWND hwnd,
	_In_ INT listview_id,
	_Inout_ LPNMLVDISPINFOW lpnmlv
)
{
	PITEM_AUTORULE ptr_rule;
	LPWSTR text;
	INT column_id;

	ptr_rule = autorule_getbyid (autoruleui_getrowid (hwnd, listview_id, lpnmlv->item.iItem));

	if (!ptr_rule)
	{
		if ((lpnmlv->item.mask & LVIF_TEXT) == LVIF_TEXT && lpnmlv->item.cchTextMax > 0)
			lpnmlv->item.pszText[0] = UNICODE_NULL;

		return;
	}

	if ((lpnmlv->item.mask & LVIF_TEXT) == LVIF_TEXT)
	{
		text = lpnmlv->item.pszText;

		column_id = lpnmlv->item.iSubItem;

		if (listview_id == IDC_RULES_CUSTOM)
		{
			switch (column_id)
			{
				case LV_COLUMN_RULES_NAME:
				{
					column_id = LV_COLUMN_AUTORULES_NAME;
					break;
				}

				case LV_COLUMN_RULES_APPS:
				{
					column_id = LV_COLUMN_AUTORULES_PATTERN;
					break;
				}

				case LV_COLUMN_RULES_PUBLISHER:
				{
					column_id = LV_COLUMN_AUTORULES_PUBLISHER;
					break;
				}

				default:
				{
					column_id = INT_ERROR;
					break;
				}
			}
		}

		switch (column_id)
		{
			case LV_COLUMN_AUTORULES_NAME:
			{
				r_str_copy (text, lpnmlv->item.cchTextMax, ptr_rule->name->buffer);
				break;
			}

			case LV_COLUMN_AUTORULES_ACTION:
			{
				r_str_copy (text, lpnmlv->item.cchTextMax, r_locale_getstring (ptr_rule->is_block ? IDS_ACTION_BLOCK : IDS_ACTION_ALLOW));
				break;
			}

			case LV_COLUMN_AUTORULES_PATTERN:
			{
				r_str_copy (text, lpnmlv->item.cchTextMax, r_obj_getstringordefault (ptr_rule->path_pattern, (listview_id == IDC_RULES_CUSTOM) ? L"-" : L""));
				break;
			}

			case LV_COLUMN_AUTORULES_PUBLISHER:
			{
				autoruleui_getpublishertext (ptr_rule, text, lpnmlv->item.cchTextMax);
				break;
			}

			case LV_COLUMN_AUTORULES_MATCHES:
			{
				autoruleui_getappcounttext (ptr_rule, text, lpnmlv->item.cchTextMax);
				break;
			}

			default:
			{
				r_str_copy (text, lpnmlv->item.cchTextMax, L"-");
				break;
			}
		}
	}

	if ((lpnmlv->item.mask & LVIF_IMAGE) == LVIF_IMAGE)
		lpnmlv->item.iImage = ptr_rule->is_block ? USERRULES_IMAGE_PATH_BLOCK : USERRULES_IMAGE_PATH_ALLOW;

	if ((lpnmlv->item.mask & LVIF_GROUPID) == LVIF_GROUPID)
	{
		if (listview_isitemhidden (lpnmlv->item.lParam))
		{
			lpnmlv->item.iGroupId = LV_HIDDEN_GROUP_ID;
		}
		else if (listview_id == IDC_AUTORULES)
		{
			lpnmlv->item.iGroupId = ptr_rule->is_enabled ? 0 : 1;
		}
		else
		{
			lpnmlv->item.iGroupId = userrules_getgroup (TRUE, !!ptr_rule->is_enabled);
		}
	}

	r_obj_dereference (ptr_rule);
}

_Ret_maybenull_
PR_STRING autoruleui_gettooltip (
	_In_ ULONG rule_id
)
{
	WCHAR buffer[0x200];
	R_STRINGBUILDER sb;
	PITEM_AUTORULE ptr_rule;
	PR_STRING string;

	ptr_rule = autorule_getbyid (rule_id);

	if (!ptr_rule)
		return NULL;

	r_obj_initializestringbuilder (&sb, 0x100);

	r_obj_appendstringbuilder (&sb, r_obj_getstringordefault (ptr_rule->name, r_locale_getstring (IDS_STATUS_EMPTY)));

	r_obj_appendstringbuilderformat (&sb, L"\r\n%s:\r\n" SZ_TAB L"%s", r_locale_getstring (IDS_AUTORULE_COLUMN_PATTERN), r_obj_getstringordefault (ptr_rule->path_pattern, r_locale_getstring (IDS_STATUS_EMPTY)));

	autoruleui_getpublishertext (ptr_rule, buffer, RTL_NUMBER_OF (buffer));

	r_obj_appendstringbuilderformat (&sb, L"\r\n%s:\r\n" SZ_TAB L"%s", r_locale_getstring (IDS_AUTORULE_COLUMN_PUBLISHER), buffer);

	autoruleui_getappcounttext (ptr_rule, buffer, RTL_NUMBER_OF (buffer));

	r_obj_appendstringbuilderformat (&sb, L"\r\n%s:\r\n" SZ_TAB L"%s", r_locale_getstring (IDS_AUTORULE_COLUMN_MATCHES), buffer);

	if (!r_obj_isstringempty (ptr_rule->comment))
		r_obj_appendstringbuilderformat (&sb, L"\r\n%s:\r\n" SZ_TAB L"%s", r_locale_getstring (IDS_COMMENT), ptr_rule->comment->buffer);

	r_obj_dereference (ptr_rule);

	string = r_obj_finalstringbuilder (&sb);

	return string;
}

// a listed rule is never changed: the switched one takes its place
static BOOLEAN autoruleui_switchrule (
	_In_ HWND hwnd,
	_In_ INT listview_id,
	_In_ INT item_id,
	_In_ BOOLEAN is_enabled
)
{
	PITEM_AUTORULE ptr_rule;
	PITEM_AUTORULE new_rule;
	BOOLEAN is_changed = FALSE;

	ptr_rule = autorule_getbyid (autoruleui_getrowid (hwnd, listview_id, item_id));

	if (!ptr_rule)
		return FALSE;

	if (!!ptr_rule->is_enabled != is_enabled)
	{
		new_rule = autorule_createcopy (ptr_rule, is_enabled);

		autorule_replace (new_rule);

		r_obj_dereference (new_rule);

		listview_lock (hwnd, listview_id);

		r_listview_setitem (hwnd, listview_id, item_id, 0, LPSTR_TEXTCALLBACK, I_IMAGECALLBACK, I_GROUPIDCALLBACK, I_DEFAULT);
		r_listview_setitemcheck (hwnd, listview_id, item_id, is_enabled);

		listview_unlock (hwnd, listview_id);

		is_changed = TRUE;
	}

	r_obj_dereference (ptr_rule);

	return is_changed;
}

VOID autoruleui_oncheck (
	_In_ HWND hwnd,
	_In_ LPNMLISTVIEW lpnmlv
)
{
	INT listview_id;
	BOOLEAN is_enabled;

	listview_id = (INT)(INT_PTR)lpnmlv->hdr.idFrom;

	is_enabled = (lpnmlv->uNewState & LVIS_STATEIMAGEMASK) == INDEXTOSTATEIMAGEMASK (LV_CHECKSTATE_CHECKED);

	if (!autoruleui_switchrule (hwnd, listview_id, lpnmlv->iItem, is_enabled))
		return;

	listview_queuegrouprefresh (hwnd, listview_id);

	userrules_update (hwnd);

	rulesfile_save_queue (hwnd);
}

BOOLEAN autoruleui_setenabled (
	_In_ HWND hwnd,
	_In_ INT listview_id,
	_In_ BOOLEAN is_enabled
)
{
	INT item_id = INT_ERROR;
	BOOLEAN is_changed = FALSE;

	while ((item_id = r_listview_getnextselected (hwnd, listview_id, item_id)) != INT_ERROR)
	{
		if (autoruleui_switchrule (hwnd, listview_id, item_id, is_enabled))
			is_changed = TRUE;
	}

	if (!is_changed)
		return FALSE;

	listview_updateby_id (hwnd, listview_id, PR_UPDATE_FORCE);

	userrules_update (hwnd);

	rulesfile_save (hwnd);

	return TRUE;
}

static VOID autoruleui_removeapps (
	_In_ HWND hwnd,
	_In_ PR_ARRAY app_hashes
)
{
	PITEM_APP ptr_app;
	PR_ARRAY freed_hashes;
	PR_LIST removed_apps;
	ULONG app_hash;

	freed_hashes = r_obj_createarray (sizeof (ULONG), 0x10, NULL);
	removed_apps = r_obj_createlist (0x10, &r_obj_dereference);

	for (ULONG_PTR i = 0; i < r_obj_getarraysize (app_hashes); i++)
	{
		app_hash = *(PULONG)r_obj_getarrayitem (app_hashes, i);

		ptr_app = rulesfile_getappitem (app_hash);

		if (!ptr_app)
			continue;

		if (!ptr_app->is_undeletable)
		{
			listview_deleteappitem (hwnd, ptr_app->type, app_hash);
			notifications_freeobject (NULL, ptr_app);
			apptimer_reset (ptr_app);

			// unchecked, so a queued build of the app adds nothing afterwards; the filters go on
			// the apply worker behind a full apply that may run right now
			ptr_app->is_enabled = FALSE;

			rulesfile_freeapplication (app_hash);

			r_obj_addlistitem (removed_apps, r_obj_reference (ptr_app), NULL);
			r_obj_addarrayitem (freed_hashes, &app_hash, NULL);
		}

		r_obj_dereference (ptr_app);
	}

	rulesfile_freeapplicationrules (freed_hashes);

	// the filters, and the "Trusted apps only" permit of a removed app, go on the worker
	wfp_removeitems (removed_apps, NULL);

	trusted_refresh (hwnd);

	r_obj_dereference (removed_apps);
	r_obj_dereference (freed_hashes);
}

BOOLEAN autoruleui_deleteselected (
	_In_ HWND hwnd,
	_In_ INT listview_id,
	_Inout_opt_ PR_ARRAY removed_codes
)
{
	R_STRINGREF crlf = PR_STRINGREF_INIT (SZ_CRLF);
	TASKDIALOGCONFIG tdc = {0};
	TASKDIALOG_BUTTON td_buttons[2] = {0};
	R_STRINGBUILDER sb;
	PR_STRING question;
	PR_STRING string;
	PR_ARRAY rule_ids;
	PR_ARRAY app_hashes;
	ULONG_PTR id_code;
	ULONG shown_count = 0;
	ULONG rule_id;
	INT item_id = INT_ERROR;
	INT command_id = 0;
	INT number = 1;
	BOOL is_flagchecked = FALSE;
	BOOLEAN is_confirmed = FALSE;

	rule_ids = r_obj_createarray (sizeof (ULONG), 0x04, NULL);

	r_obj_initializestringbuilder (&sb, 0x80);

	while ((item_id = r_listview_getnextselected (hwnd, listview_id, item_id)) != INT_ERROR)
	{
		if (!listview_isitemhidden (r_listview_getitemlparam (hwnd, listview_id, item_id)))
			shown_count += 1;
	}

	item_id = INT_ERROR;

	question = messagebox_getdeletequestion (shown_count);

	r_obj_appendstringbuilder2 (&sb, &question->sr);
	r_obj_appendstringbuilder2 (&sb, &crlf);
	r_obj_appendstringbuilder2 (&sb, &crlf);

	r_obj_dereference (question);

	while ((item_id = r_listview_getnextselected (hwnd, listview_id, item_id)) != INT_ERROR)
	{
		if (listview_isitemhidden (r_listview_getitemlparam (hwnd, listview_id, item_id)))
			continue;

		rule_id = autoruleui_getrowid (hwnd, listview_id, item_id);

		if (rule_id)
			r_obj_addarrayitem (rule_ids, &rule_id, NULL);

		string = r_listview_getitemtext (hwnd, listview_id, item_id, 0);

		r_obj_appendstringbuilderformat (&sb, L"%" TEXT (PRId32) L". %s", number, string ? string->buffer : L"");
		r_obj_appendstringbuilder2 (&sb, &crlf);

		if (string)
			r_obj_dereference (string);

		number += 1;
	}

	if (!r_obj_getarraysize (rule_ids))
		goto CleanupExit;

	string = r_obj_finalstringbuilder (&sb);

	r_str_trimstring (&string->sr, &crlf, PR_TRIM_END_ONLY);

	tdc.cbSize = sizeof (tdc);
	tdc.dwFlags = TDF_ALLOW_DIALOG_CANCELLATION | TDF_SIZE_TO_CONTENT;
	tdc.hwndParent = hwnd;
	tdc.hInstance = r_sys_getimagebase ();
	tdc.pfCallback = &r_msg_callback;
	tdc.pszWindowTitle = r_app_getname ();
	tdc.pszMainIcon = TD_WARNING_ICON;
	tdc.pszContent = string->buffer;
	td_buttons[0].nButtonID = IDYES;
	td_buttons[0].pszButtonText = r_locale_getstring (IDS_YES);
	td_buttons[1].nButtonID = IDNO;
	td_buttons[1].pszButtonText = r_locale_getstring (IDS_NO);
	tdc.pButtons = td_buttons;
	tdc.cButtons = RTL_NUMBER_OF (td_buttons);
	tdc.nDefaultButton = IDNO;
	tdc.pszVerificationText = r_locale_getstring (IDS_AUTORULE_DELETE_CHK);
	tdc.cxWidth = taskdialog_fitwidth (&tdc);

	if (FAILED (taskdialog_show (&tdc, &command_id, &is_flagchecked)) || command_id != IDYES)
		goto CleanupExit;

	is_confirmed = TRUE;

	app_hashes = r_obj_createarray (sizeof (ULONG), 0x10, NULL);

	for (ULONG_PTR i = 0; i < r_obj_getarraysize (rule_ids); i++)
	{
		rule_id = *(PULONG)r_obj_getarrayitem (rule_ids, i);

		// taken before the rule goes: an entry whose rule is gone would count as changed by hand
		if (is_flagchecked)
			autorule_getruleapps (rule_id, app_hashes);

		autorule_remove (rule_id);

		if (removed_codes)
		{
			id_code = autoruleui_getrowcode (listview_id, rule_id);

			r_obj_addarrayitem (removed_codes, &id_code, NULL);
		}
	}

	if (r_obj_getarraysize (app_hashes))
		autoruleui_removeapps (hwnd, app_hashes);

	r_obj_dereference (app_hashes);

	autoruleui_refresh (hwnd, 0);

	listview_updateby_id (hwnd, DATA_LISTVIEW_CURRENT, PR_UPDATE_TYPE | PR_UPDATE_FORCE);

	rulesfile_save (hwnd);

CleanupExit:

	r_obj_deletestringbuilder (&sb);

	r_obj_dereference (rule_ids);

	return is_confirmed;
}


#define AUTORULE_EDIT_TIMER 1
#define AUTORULE_EDIT_TIMER_MSEC 300
#define AUTORULE_VERIFY_TIMER 2 // the signature checks of the preview start after a pause
#define AUTORULE_VERIFY_TIMER_MSEC 400
#define AUTORULE_FILES_SHOWN_MAX 20

#define AUTORULE_LEVEL_PUBLISHER 0
#define AUTORULE_LEVEL_PRODUCT 1
#define AUTORULE_LEVEL_FILENAME 2
#define AUTORULE_LEVEL_VERSION 3
#define AUTORULE_LEVEL_COUNT 4

typedef struct AUTORULE_EDIT_FILE
{
	PR_STRING path; // referenced
	AUTORULE_SIGNATURE signature;
} AUTORULE_EDIT_FILE, *PAUTORULE_EDIT_FILE;

// Shared by the frame and its pages (each page its own dialog with its own procedure); the frame
// is the rule editor (editor.c), which shows these pages or the ones of a connection rule. Ui
// thread only.
typedef struct AUTORULE_EDIT_CONTEXT
{
	HWND hwnd; // the frame (IDD_EDITOR)
	HWND hgeneral;
	HWND hpublisher; // the page "Signature" (IDD_AUTORULE_PUBLISHER)
	HWND hhash;
	PITEM_AUTORULE rule; // the rule edited, referenced; NULL for a new one
	PITEM_AUTORULE result; // the saved rule, referenced
	PR_STRING name;
	PR_STRING pattern;
	PR_STRING comment;
	PR_LIST segments; // the path of the reference app, one string per segment; NULL without one
	PR_LIST files;
	PR_STRING reference; // the reference file of the publisher part (full path), NULL without one
	PR_ARRAY checked_files; // AUTORULE_EDIT_FILE
	PR_ARRAY hashed_files; // AUTORULE_EDIT_FILE with the hash check only, for the preview of a hash rule
	PR_LIST verify_paths; // found files without a signature check (hash check with is_verifyhash) yet, for the next background check
	PR_ARRAY hashes; // AUTORULE_HASHENTRY, the list of the page "File hash"
	AUTORULE_SIGNATURE reference_signature;
	AUTORULE_PUBLISHER publisher; // the values of the publisher part: the rule's or the reference file's
	ENUM_AUTORULE_BINDING binding;
	INT focused_link; // the link of the folder chain to give the focus back to, INT_ERROR none
	LONG chain_height; // the height of the folder chain in the template, at chain_dpi
	LONG chain_offset; // from the top of the folder chain to the line below it in the template, at chain_dpi
	LONG chain_dpi; // 0 while the template is not measured yet
	LONG note_height; // the height of the note of "Check additionally" in the template, at note_dpi
	LONG note_dpi; // 0 while the template is not measured yet
	PR_STRING version_text;
	INT level; // the step of "How narrow?", AUTORULE_LEVEL_*
	BOOLEAN is_levelnote; // the saved rule leaves out a step above the one shown
	BOOLEAN is_versionedit;
	BOOLEAN is_referencechosen; // the reference came from "Choose reference file..."
	BOOLEAN is_storedvalues; // the publisher part shows the values the saved rule has (not checked again)
	BOOLEAN is_referencemissing;
	BOOLEAN is_referencechecking;
	WCHAR tip_text[1024]; // the text of a tooltip of the page "Signature" (TTN_GETDISPINFO)
	BOOLEAN is_capped;
	BOOLEAN is_verifying;
	BOOLEAN is_verifyhash; // verify_paths wait for a hash check, not a signature check
	BOOLEAN is_hashing;
	LPWSTR hash_repair_hint;
	BOOLEAN is_block;
	BOOLEAN is_enabled;
	BOOLEAN is_lockdownallowed;
	BOOLEAN is_shown;
	// the first state of the check box of the path and of "Check additionally"
	BOOLEAN is_pattern;
	BOOLEAN is_publisher;
	BOOLEAN is_hashcheck;
	PR_STRING hash_file; // a file for the list of a hash rule once its page exists (a new version), NULL none
	ULONG open_rule_id; // the rule to edit once the frame is closed ("Open existing rule"), 0 none
} AUTORULE_EDIT_CONTEXT;

// a selected level includes the available higher ones; the thumb skips levels that are not there

#define AUTORULE_LEVEL_CLASS L"BwallLevelSlider"

#define LSN_CHANGED 1 // WM_COMMAND to the parent: the user moved the thumb

// dialog units; the control spans the rows of the page
#define AUTORULE_LEVEL_ROW_DLU 12
#define AUTORULE_LEVEL_STEP_DLU 18
#define AUTORULE_LEVEL_HEIGHT_DLU (AUTORULE_LEVEL_ROW_DLU + (AUTORULE_LEVEL_COUNT - 1) * AUTORULE_LEVEL_STEP_DLU)

typedef struct AUTORULE_LEVEL_SLIDER
{
	IAccPropServices *accprops;
	ULONG available;
	INT level;
	BOOLEAN is_tracking;
} AUTORULE_LEVEL_SLIDER, *PAUTORULE_LEVEL_SLIDER;

static LPWSTR autoruleui_levelslider_getname (
	_In_ INT level
)
{
	static LPWSTR names[AUTORULE_LEVEL_COUNT] = {IDS_AUTORULE_LEVEL_PUBLISHER, IDS_AUTORULE_LEVEL_PRODUCT, IDS_AUTORULE_LEVEL_FILENAME, IDS_AUTORULE_LEVEL_VERSION};

	if (level < 0 || level >= AUTORULE_LEVEL_COUNT)
		return L"";

	return r_locale_getstring (names[level]);
}

// the middle of a step, client pixels
static LONG autoruleui_levelslider_gety (
	_In_ LONG height,
	_In_ INT level
)
{
	return MulDiv (AUTORULE_LEVEL_ROW_DLU / 2 + level * AUTORULE_LEVEL_STEP_DLU, height, AUTORULE_LEVEL_HEIGHT_DLU);
}

static INT autoruleui_levelslider_fromy (
	_In_ PAUTORULE_LEVEL_SLIDER slider,
	_In_ LONG height,
	_In_ LONG y
)
{
	INT level;

	level = MulDiv (y, AUTORULE_LEVEL_HEIGHT_DLU, max (height, 1)) / AUTORULE_LEVEL_STEP_DLU;
	level = r_calc_clamp (level, 0, AUTORULE_LEVEL_COUNT - 1);

	for (INT i = level; i < AUTORULE_LEVEL_COUNT; i++)
	{
		if (slider->available & (1UL << i))
			return i;
	}

	for (INT i = level - 1; i >= 0; i--)
	{
		if (slider->available & (1UL << i))
			return i;
	}

	return -1;
}

// direction: +1 down, -1 up; the current step when there is no next one
static INT autoruleui_levelslider_next (
	_In_ PAUTORULE_LEVEL_SLIDER slider,
	_In_ INT direction
)
{
	for (INT i = slider->level + direction; i >= 0 && i < AUTORULE_LEVEL_COUNT; i += direction)
	{
		if (slider->available & (1UL << i))
			return i;
	}

	return slider->level;
}

static VOID autoruleui_levelslider_setaccvalue (
	_In_ HWND hwnd,
	_In_ PAUTORULE_LEVEL_SLIDER slider
)
{
	if (slider->accprops)
		IAccPropServices_SetHwndPropStr (slider->accprops, hwnd, (DWORD)OBJID_CLIENT, CHILDID_SELF, PROPID_ACC_VALUE, autoruleui_levelslider_getname (slider->level));
}

static VOID autoruleui_levelslider_setlevel (
	_In_ HWND hwnd,
	_In_ PAUTORULE_LEVEL_SLIDER slider,
	_In_ INT level
)
{
	if (level < 0 || level == slider->level)
		return;

	slider->level = level;

	InvalidateRect (hwnd, NULL, FALSE);

	autoruleui_levelslider_setaccvalue (hwnd, slider);

	NotifyWinEvent (EVENT_OBJECT_VALUECHANGE, hwnd, OBJID_CLIENT, CHILDID_SELF);

	SendMessageW (GetParent (hwnd), WM_COMMAND, MAKEWPARAM (GetDlgCtrlID (hwnd), LSN_CHANGED), (LPARAM)hwnd);
}

static VOID autoruleui_levelslider_paint (
	_In_ HWND hwnd,
	_In_ PAUTORULE_LEVEL_SLIDER slider,
	_In_ HDC hdc
)
{
	POINT points[5];
	RECT rect;
	RECT focus_rect;
	HBRUSH hbrush;
	HBRUSH hbrush_thumb;
	HGDIOBJ hold_brush;
	HGDIOBJ hold_pen;
	HPEN hpen;
	HPEN hpen_off;
	COLORREF track_clr;
	COLORREF off_clr;
	COLORREF thumb_clr;
	LONG dpi_value;
	LONG track_x;
	LONG tick;
	LONG half;
	LONG line;
	LONG y;
	BOOLEAN is_enabled;
	BOOLEAN is_focus;

	GetClientRect (hwnd, &rect);

	dpi_value = r_dc_getwindowdpi (hwnd);

	is_enabled = !!IsWindowEnabled (hwnd);
	is_focus = (GetFocus () == hwnd) && !(SendMessageW (hwnd, WM_QUERYUISTATE, 0, 0) & UISF_HIDEFOCUS);

	// the card behind it, as the parent gives it to its statics
	hbrush = (HBRUSH)SendMessageW (GetParent (hwnd), WM_CTLCOLORSTATIC, (WPARAM)hdc, (LPARAM)hwnd);

	FillRect (hdc, &rect, hbrush ? hbrush : GetSysColorBrush (COLOR_BTNFACE));

	if (r_theme_ishighcontrast ())
	{
		track_clr = GetSysColor (COLOR_WINDOWTEXT);
		off_clr = GetSysColor (COLOR_GRAYTEXT);
		thumb_clr = is_enabled ? GetSysColor (COLOR_HIGHLIGHT) : GetSysColor (COLOR_GRAYTEXT);
	}
	else if (r_theme_isenabled ())
	{
		track_clr = RGB (0xA8, 0xA8, 0xA8);
		off_clr = RGB (0x5A, 0x5A, 0x5A);
		thumb_clr = is_enabled ? WND_ACCENT_CLR : RGB (0x6A, 0x6A, 0x6A);
	}
	else
	{
		track_clr = RGB (0x80, 0x80, 0x80);
		off_clr = RGB (0xC8, 0xC8, 0xC8);
		thumb_clr = is_enabled ? WND_ACCENT_CLR : RGB (0xB0, 0xB0, 0xB0);
	}

	if (!is_enabled)
		track_clr = off_clr;

	line = max (r_dc_getdpi (1, dpi_value), 1);
	half = r_dc_getdpi (5, dpi_value);
	tick = r_dc_getdpi (5, dpi_value);
	track_x = rect.right - tick - r_dc_getdpi (2, dpi_value);

	hpen = CreatePen (PS_SOLID, line * 2, track_clr);
	hpen_off = CreatePen (PS_SOLID, line * 2, off_clr);

	hold_pen = SelectObject (hdc, hpen);

	MoveToEx (hdc, track_x, autoruleui_levelslider_gety (rect.bottom, 0), NULL);
	LineTo (hdc, track_x, autoruleui_levelslider_gety (rect.bottom, AUTORULE_LEVEL_COUNT - 1));

	for (INT i = 0; i < AUTORULE_LEVEL_COUNT; i++)
	{
		SelectObject (hdc, (slider->available & (1UL << i)) ? hpen : hpen_off);

		y = autoruleui_levelslider_gety (rect.bottom, i);

		MoveToEx (hdc, track_x, y, NULL);
		LineTo (hdc, track_x + tick, y);
	}

	SelectObject (hdc, hold_pen);

	if (slider->level >= 0)
	{
		y = autoruleui_levelslider_gety (rect.bottom, slider->level);

		points[0].x = rect.left + line;
		points[0].y = y - half;
		points[1].x = track_x - half + line;
		points[1].y = y - half;
		points[2].x = track_x + half;
		points[2].y = y;
		points[3].x = track_x - half + line;
		points[3].y = y + half;
		points[4].x = rect.left + line;
		points[4].y = y + half;

		hbrush_thumb = CreateSolidBrush (thumb_clr);

		hold_brush = SelectObject (hdc, hbrush_thumb);
		hold_pen = SelectObject (hdc, GetStockObject (NULL_PEN));

		Polygon (hdc, points, RTL_NUMBER_OF (points));

		SelectObject (hdc, hold_brush);
		SelectObject (hdc, hold_pen);

		DeleteObject (hbrush_thumb);

		if (is_focus)
		{
			SetRect (&focus_rect, rect.left, y - half - line * 2, rect.right, y + half + line * 3);

			SetTextColor (hdc, r_theme_isenabled () ? RGB (0xFF, 0xFF, 0xFF) : RGB (0, 0, 0));
			SetBkColor (hdc, r_theme_isenabled () ? RGB (0, 0, 0) : RGB (0xFF, 0xFF, 0xFF));

			DrawFocusRect (hdc, &focus_rect);
		}
	}

	DeleteObject (hpen);
	DeleteObject (hpen_off);
}

static LRESULT CALLBACK autoruleui_levelslider_wndproc (
	_In_ HWND hwnd,
	_In_ UINT msg,
	_In_ WPARAM wparam,
	_In_ LPARAM lparam
)
{
	PAUTORULE_LEVEL_SLIDER slider;

	slider = (PAUTORULE_LEVEL_SLIDER)GetWindowLongPtrW (hwnd, 0);

	switch (msg)
	{
		case WM_NCCREATE:
		{
			VARIANT role;

			slider = (PAUTORULE_LEVEL_SLIDER)r_mem_allocate (sizeof (AUTORULE_LEVEL_SLIDER));

			slider->level = -1;

			SetWindowLongPtrW (hwnd, 0, (LONG_PTR)slider);

			if (FAILED (CoCreateInstance (&CLSID_AccPropServices, NULL, CLSCTX_INPROC_SERVER, &IID_IAccPropServices, (PVOID*)&slider->accprops)))
				slider->accprops = NULL;

			if (slider->accprops)
			{
				VariantInit (&role);

				role.vt = VT_I4;
				role.lVal = ROLE_SYSTEM_SLIDER;

				IAccPropServices_SetHwndProp (slider->accprops, hwnd, (DWORD)OBJID_CLIENT, CHILDID_SELF, PROPID_ACC_ROLE, role);
			}

			break;
		}

		case WM_NCDESTROY:
		{
			MSAAPROPID props[] = {PROPID_ACC_ROLE, PROPID_ACC_NAME, PROPID_ACC_VALUE};

			if (!slider)
				break;

			if (slider->accprops)
			{
				IAccPropServices_ClearHwndProps (slider->accprops, hwnd, (DWORD)OBJID_CLIENT, CHILDID_SELF, props, RTL_NUMBER_OF (props));
				IAccPropServices_Release (slider->accprops);
			}

			SetWindowLongPtrW (hwnd, 0, 0);

			r_mem_free (slider);

			break;
		}

		case WM_SETTEXT:
		{
			LRESULT result;

			result = DefWindowProcW (hwnd, msg, wparam, lparam);

			if (slider && slider->accprops && lparam)
				IAccPropServices_SetHwndPropStr (slider->accprops, hwnd, (DWORD)OBJID_CLIENT, CHILDID_SELF, PROPID_ACC_NAME, (LPCWSTR)lparam);

			return result;
		}

		case LSM_SETSTATE:
		{
			if (!slider)
				break;

			slider->available = (ULONG)lparam;
			slider->level = (INT)wparam;

			InvalidateRect (hwnd, NULL, FALSE);

			autoruleui_levelslider_setaccvalue (hwnd, slider);

			return TRUE;
		}

		case LSM_GETLEVEL:
		{
			return slider ? slider->level : -1;
		}

		case WM_GETDLGCODE:
		{
			return DLGC_WANTARROWS;
		}

		case WM_ERASEBKGND:
		{
			return TRUE;
		}

		case WM_PAINT:
		{
			PAINTSTRUCT ps;
			R_DC_BUFFER buffer;
			RECT rect;
			HDC hdc_mem;
			HDC hdc;

			hdc = BeginPaint (hwnd, &ps);

			if (!hdc)
				break;

			if (slider)
			{
				GetClientRect (hwnd, &rect);

				hdc_mem = r_dc_beginbuffer (&buffer, hdc, &rect);

				autoruleui_levelslider_paint (hwnd, slider, hdc_mem ? hdc_mem : hdc);

				r_dc_endbuffer (&buffer);
			}

			EndPaint (hwnd, &ps);

			return 0;
		}

		case WM_SETFOCUS:
		case WM_KILLFOCUS:
		case WM_ENABLE:
		case WM_UPDATEUISTATE:
		case WM_THEMECHANGED:
		case WM_SYSCOLORCHANGE:
		{
			InvalidateRect (hwnd, NULL, FALSE);
			break;
		}

		case WM_KEYDOWN:
		{
			if (!slider)
				break;

			switch (wparam)
			{
				case VK_UP:
				case VK_LEFT:
				{
					autoruleui_levelslider_setlevel (hwnd, slider, autoruleui_levelslider_next (slider, -1));
					return 0;
				}

				case VK_DOWN:
				case VK_RIGHT:
				{
					autoruleui_levelslider_setlevel (hwnd, slider, autoruleui_levelslider_next (slider, 1));
					return 0;
				}

				case VK_HOME:
				case VK_PRIOR:
				{
					for (INT i = 0; i < AUTORULE_LEVEL_COUNT; i++)
					{
						if (slider->available & (1UL << i))
						{
							autoruleui_levelslider_setlevel (hwnd, slider, i);
							break;
						}
					}

					return 0;
				}

				case VK_END:
				case VK_NEXT:
				{
					for (INT i = AUTORULE_LEVEL_COUNT - 1; i >= 0; i--)
					{
						if (slider->available & (1UL << i))
						{
							autoruleui_levelslider_setlevel (hwnd, slider, i);
							break;
						}
					}

					return 0;
				}
			}

			break;
		}

		case WM_LBUTTONDOWN:
		{
			RECT rect;

			if (!slider)
				break;

			SetFocus (hwnd);
			SetCapture (hwnd);

			slider->is_tracking = TRUE;

			GetClientRect (hwnd, &rect);

			autoruleui_levelslider_setlevel (hwnd, slider, autoruleui_levelslider_fromy (slider, rect.bottom, GET_Y_LPARAM (lparam)));

			return 0;
		}

		case WM_MOUSEMOVE:
		{
			RECT rect;

			if (!slider || !slider->is_tracking)
				break;

			GetClientRect (hwnd, &rect);

			autoruleui_levelslider_setlevel (hwnd, slider, autoruleui_levelslider_fromy (slider, rect.bottom, GET_Y_LPARAM (lparam)));

			return 0;
		}

		case WM_LBUTTONUP:
		{
			if (slider && slider->is_tracking)
			{
				slider->is_tracking = FALSE;

				ReleaseCapture ();
			}

			return 0;
		}

		case WM_CAPTURECHANGED:
		{
			if (slider)
				slider->is_tracking = FALSE;

			break;
		}
	}

	return DefWindowProcW (hwnd, msg, wparam, lparam);
}

// before the first editor: the page "Signature" names this class in its resource
static VOID autoruleui_levelslider_register ()
{
	static BOOLEAN is_registered = FALSE;

	WNDCLASSEXW wcx = {0};

	if (is_registered)
		return;

	wcx.cbSize = sizeof (wcx);
	wcx.style = CS_DBLCLKS;
	wcx.lpfnWndProc = &autoruleui_levelslider_wndproc;
	wcx.cbWndExtra = sizeof (PVOID);
	wcx.hInstance = r_sys_getimagebase ();
	wcx.hCursor = LoadCursorW (NULL, IDC_ARROW);
	wcx.lpszClassName = AUTORULE_LEVEL_CLASS;

	if (RegisterClassExW (&wcx) || GetLastError () == ERROR_CLASS_ALREADY_EXISTS)
		is_registered = TRUE;
}


static PR_STRING autoruleui_unexpandpath (
	_In_ PR_STRING path
)
{
	return autorule_unexpandpath (path);
}

static PR_LIST autoruleui_splitpath (
	_In_ PR_STRINGREF path
)
{
	R_STRINGREF remaining_sr;
	R_STRINGREF segment_sr;
	R_STRINGREF rest_sr;
	PR_LIST segments;

	segments = r_obj_createlist (0x08, &r_obj_dereference);

	remaining_sr = *path;

	while (remaining_sr.length)
	{
		if (r_str_splitatchar (&remaining_sr, OBJ_NAME_PATH_SEPARATOR, &segment_sr, &rest_sr))
		{
			remaining_sr = rest_sr;
		}
		else
		{
			segment_sr = remaining_sr;
			remaining_sr.length = 0;
		}

		r_obj_addlistitem (segments, r_obj_createstring2 (&segment_sr), NULL);
	}

	return segments;
}

static PR_STRING autoruleui_joinpath (
	_In_ PR_LIST segments
)
{
	R_STRINGBUILDER sb;
	PR_STRING segment;
	PR_STRING string;

	r_obj_initializestringbuilder (&sb, 0x80);

	for (ULONG_PTR i = 0; i < r_obj_getlistsize (segments); i++)
	{
		segment = (PR_STRING)r_obj_getlistitem (segments, i);

		if (i)
			r_obj_appendstringbuilder (&sb, L"\\");

		if (segment)
			r_obj_appendstringbuilder2 (&sb, &segment->sr);
	}

	string = r_obj_createstring2 (&sb.string->sr);

	r_obj_deletestringbuilder (&sb);

	return string;
}

// the folders a click may turn into "*": not the drive or a variable in front, not the first
// folder after a drive (the pattern needs it literal) and not the file name
static BOOLEAN autoruleui_isclickable (
	_In_ PR_LIST segments,
	_In_ ULONG_PTR index
)
{
	PR_STRING first;
	PR_STRING segment;

	if (index == 0 || index + 1 >= r_obj_getlistsize (segments))
		return FALSE;

	first = (PR_STRING)r_obj_getlistitem (segments, 0);
	segment = (PR_STRING)r_obj_getlistitem (segments, index);

	if (!first || !segment || r_obj_isstringempty (segment) || segment->buffer[0] == L'%')
		return FALSE;

	if (index == 1 && r_str_getlength2 (&first->sr) == 2 && first->buffer[1] == L':')
		return FALSE;

	return TRUE;
}

static PR_STRING autoruleui_nextsegment (
	_In_ PR_STRING current,
	_In_ PR_STRING reference
)
{
	R_STRINGREF prefix_sr;
	R_STRINGREF star_sr = PR_STRINGREF_INIT (L"*");
	ULONG_PTR length;
	ULONG_PTR prefix_length = 0;

	length = r_str_getlength2 (&reference->sr);

	if (r_str_isequal (&current->sr, &reference->sr, TRUE))
	{
		while (prefix_length < length && (reference->buffer[prefix_length] < L'0' || reference->buffer[prefix_length] > L'9'))
			prefix_length += 1;

		if (!prefix_length || prefix_length == length)
			return r_obj_createstring (L"*");

		prefix_sr.buffer = reference->buffer;
		prefix_sr.length = prefix_length * sizeof (WCHAR);

		return r_obj_concatstringrefs (2, &prefix_sr, &star_sr);
	}

	length = r_str_getlength2 (&current->sr);

	if (length > 1 && current->buffer[length - 1] == L'*')
		return r_obj_createstring (L"*");

	return r_obj_reference (reference);
}

static PR_LIST autoruleui_getshownsegments (
	_In_ HWND hwnd,
	_In_ PAUTORULE_EDIT_CONTEXT context
)
{
	PR_STRING pattern;
	PR_LIST segments = NULL;

	pattern = r_ctrl_getstring (hwnd, IDC_AUTORULE_PATTERN);

	if (pattern)
	{
		r_str_trimstring2 (&pattern->sr, L" \t\r\n", 0);

		segments = autoruleui_splitpath (&pattern->sr);

		r_obj_dereference (pattern);

		if (r_obj_getlistsize (segments) == r_obj_getlistsize (context->segments))
			return segments;

		r_obj_dereference (segments);
	}

	segments = r_obj_createlist (0x08, &r_obj_dereference);

	for (ULONG_PTR i = 0; i < r_obj_getlistsize (context->segments); i++)
		r_obj_addlistitem (segments, r_obj_reference (r_obj_getlistitem (context->segments, i)), NULL);

	return segments;
}

// The current offset is measured, so it does not matter whether a layout pass has put the
// controls back where the template has them.
static VOID autoruleui_fitsegments (
	_In_ HWND hwnd,
	_In_ PAUTORULE_EDIT_CONTEXT context
)
{
	static const INT below_ids[] = {
		IDC_AUTORULE_WILDCARD_HINT,
		IDC_AUTORULE_STATUS,
		IDC_AUTORULE_MATCHES,
		IDC_AUTORULE_TITLE_CHECK,
		IDC_AUTORULE_CHECK_NONE,
		IDC_AUTORULE_CHECK_SIGNATURE,
		IDC_AUTORULE_CHECK_HASH,
		IDC_AUTORULE_CHECK_NOTE,
		IDC_AUTORULE_TITLE_ACTION,
		IDC_AUTORULE_ACTION_BLOCK,
		IDC_AUTORULE_ACTION_ALLOW,
		IDC_AUTORULE_LOCKDOWN_CHK,
	};

	SIZE size = {0};
	RECT chain_rect;
	RECT below_rect;
	RECT rect;
	HWND hchain;
	HWND hbelow;
	HWND hctrl;
	LONG dpi_value;
	LONG template_height;
	LONG template_offset;
	LONG height;
	LONG delta;

	hchain = GetDlgItem (hwnd, IDC_AUTORULE_SEGMENTS);
	hbelow = GetDlgItem (hwnd, IDC_AUTORULE_WILDCARD_HINT);

	if (!hchain || !hbelow || !GetWindowRect (hchain, &chain_rect) || !GetWindowRect (hbelow, &below_rect))
		return;

	MapWindowPoints (HWND_DESKTOP, hwnd, (PPOINT)&chain_rect, 2);
	MapWindowPoints (HWND_DESKTOP, hwnd, (PPOINT)&below_rect, 2);

	dpi_value = r_dc_getwindowdpi (hwnd);

	if (!context->chain_dpi)
	{
		context->chain_height = chain_rect.bottom - chain_rect.top;
		context->chain_offset = below_rect.top - chain_rect.top;
		context->chain_dpi = dpi_value;
	}

	template_height = MulDiv (context->chain_height, dpi_value, context->chain_dpi);
	template_offset = MulDiv (context->chain_offset, dpi_value, context->chain_dpi);

	height = template_height;

	if (context->segments && SendMessageW (hchain, LM_GETIDEALSIZE, (WPARAM)(chain_rect.right - chain_rect.left), (LPARAM)&size))
		height = max (height, size.cy);

	if (height != chain_rect.bottom - chain_rect.top)
		SetWindowPos (hchain, NULL, 0, 0, chain_rect.right - chain_rect.left, height, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);

	delta = (height - template_height) - (below_rect.top - chain_rect.top - template_offset);

	if (!delta)
		return;

	hctrl = GetDlgItem (hwnd, IDC_AUTORULE_TITLE_PATH);

	if (hctrl && GetWindowRect (hctrl, &rect))
	{
		MapWindowPoints (HWND_DESKTOP, hwnd, (PPOINT)&rect, 2);

		SetWindowPos (hctrl, NULL, 0, 0, rect.right - rect.left, rect.bottom - rect.top + delta, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
	}

	for (ULONG_PTR i = 0; i < RTL_NUMBER_OF (below_ids); i++)
	{
		hctrl = GetDlgItem (hwnd, below_ids[i]);

		if (!hctrl || !GetWindowRect (hctrl, &rect))
			continue;

		MapWindowPoints (HWND_DESKTOP, hwnd, (PPOINT)&rect, 2);

		SetWindowPos (hctrl, NULL, rect.left, rect.top + delta, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
	}

	InvalidateRect (hwnd, NULL, TRUE);
}

// The current offset is measured, so this holds after a layout pass as well.
static VOID autoruleui_fitchecknote (
	_In_ HWND hwnd,
	_In_ PAUTORULE_EDIT_CONTEXT context
)
{
	static const INT below_ids[] = {
		IDC_AUTORULE_TITLE_ACTION,
		IDC_AUTORULE_ACTION_BLOCK,
		IDC_AUTORULE_ACTION_ALLOW,
		IDC_AUTORULE_LOCKDOWN_CHK,
	};

	RECT gap_rect = {0};
	RECT note_rect;
	RECT switch_rect;
	RECT card_rect;
	RECT rect;
	HWND hnote;
	HWND hswitch;
	HWND hcard;
	HWND hctrl;
	LONG dpi_value;
	LONG height;
	LONG bottom;
	LONG delta;

	hnote = GetDlgItem (hwnd, IDC_AUTORULE_CHECK_NOTE);
	hswitch = GetDlgItem (hwnd, IDC_AUTORULE_CHECK_NONE);
	hcard = GetDlgItem (hwnd, IDC_AUTORULE_TITLE_CHECK);

	if (!hnote || !hswitch || !hcard || !GetWindowRect (hnote, &note_rect) || !GetWindowRect (hswitch, &switch_rect) || !GetWindowRect (hcard, &card_rect))
		return;

	MapWindowPoints (HWND_DESKTOP, hwnd, (PPOINT)&note_rect, 2);
	MapWindowPoints (HWND_DESKTOP, hwnd, (PPOINT)&switch_rect, 2);
	MapWindowPoints (HWND_DESKTOP, hwnd, (PPOINT)&card_rect, 2);

	dpi_value = r_dc_getwindowdpi (hwnd);

	if (!context->note_dpi)
	{
		context->note_height = note_rect.bottom - note_rect.top;
		context->note_dpi = dpi_value;
	}

	height = GetWindowTextLengthW (hnote) ? MulDiv (context->note_height, dpi_value, context->note_dpi) : 0;

	if (height != note_rect.bottom - note_rect.top)
		SetWindowPos (hnote, NULL, 0, 0, note_rect.right - note_rect.left, height, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);

	// The edge of the card is set from the template's dialog units (2 below the note, 5 below
	// the switch) rather than from the card's own rect: the layout manager rounds the position
	// and size of every control apart, so card and switch drift a few pixels from each other.
	gap_rect.bottom = height ? 2 : 5;
	MapDialogRect (hwnd, &gap_rect);

	bottom = (height ? note_rect.top + height : switch_rect.bottom) + gap_rect.bottom;
	delta = bottom - card_rect.bottom;

	if (!delta)
		return;

	SetWindowPos (hcard, NULL, 0, 0, card_rect.right - card_rect.left, card_rect.bottom - card_rect.top + delta, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);

	for (ULONG_PTR i = 0; i < RTL_NUMBER_OF (below_ids); i++)
	{
		hctrl = GetDlgItem (hwnd, below_ids[i]);

		if (!hctrl || !GetWindowRect (hctrl, &rect))
			continue;

		MapWindowPoints (HWND_DESKTOP, hwnd, (PPOINT)&rect, 2);

		SetWindowPos (hctrl, NULL, rect.left, rect.top + delta, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
	}

	InvalidateRect (hwnd, NULL, TRUE);
}

// one SysLink link per clickable folder, the folder's index as its id
static VOID autoruleui_setsegments (
	_In_ HWND hwnd,
	_In_ PAUTORULE_EDIT_CONTEXT context
)
{
	LITEM item = {0};
	R_STRINGBUILDER sb;
	PR_STRING segment;
	PR_LIST segments;

	if (!context->segments)
		return;

	segments = autoruleui_getshownsegments (hwnd, context);

	r_obj_initializestringbuilder (&sb, 0x100);

	for (ULONG_PTR i = 0; i < r_obj_getlistsize (segments); i++)
	{
		segment = (PR_STRING)r_obj_getlistitem (segments, i);

		if (!segment)
			continue;

		if (i)
			r_obj_appendstringbuilder (&sb, L"\\");

		if (autoruleui_isclickable (context->segments, i))
		{
			r_obj_appendstringbuilderformat (&sb, L"<a id=\"%" TEXT (PR_ULONG_PTR) L"\">%s</a>", i, segment->buffer);
		}
		else
		{
			r_obj_appendstringbuilder2 (&sb, &segment->sr);
		}
	}

	r_ctrl_setstring (hwnd, IDC_AUTORULE_SEGMENTS, sb.string->buffer);

	r_obj_deletestringbuilder (&sb);

	r_obj_dereference (segments);

	// a new text puts the focus of the control on its first link
	if (context->focused_link != INT_ERROR)
	{
		item.mask = LIF_ITEMINDEX | LIF_STATE;
		item.iLink = context->focused_link;
		item.state = LIS_FOCUSED;
		item.stateMask = LIS_FOCUSED;

		SendDlgItemMessageW (hwnd, IDC_AUTORULE_SEGMENTS, LM_SETITEM, 0, (LPARAM)&item);
	}

	autoruleui_fitsegments (hwnd, context);

	editor_fitpages (context->hwnd, FALSE);
}

static LPWSTR autoruleui_getstatustext (
	_In_ ENUM_AUTORULE_PATTERN status
)
{
	switch (status)
	{
		case AUTORULE_PATTERN_EMPTY:
		{
			return IDS_AUTORULE_PATTERN_EMPTY;
		}

		case AUTORULE_PATTERN_ENVIRONMENT:
		{
			return IDS_AUTORULE_PATTERN_ENVIRONMENT;
		}

		case AUTORULE_PATTERN_RELATIVE:
		{
			return IDS_AUTORULE_PATTERN_RELATIVE;
		}

		case AUTORULE_PATTERN_DOTSEGMENT:
		{
			return IDS_AUTORULE_PATTERN_DOTSEGMENT;
		}

		case AUTORULE_PATTERN_INVALIDCHAR:
		{
			return IDS_AUTORULE_PATTERN_INVALIDCHAR;
		}

		case AUTORULE_PATTERN_TRAILING:
		{
			return IDS_AUTORULE_PATTERN_TRAILING;
		}

		case AUTORULE_PATTERN_EXTENSION:
		{
			return IDS_AUTORULE_PATTERN_EXTENSION;
		}

		case AUTORULE_PATTERN_WILDCARD:
		{
			return IDS_AUTORULE_PATTERN_WILDCARD;
		}

		case AUTORULE_PATTERN_TOOLONG:
		{
			return IDS_AUTORULE_PATTERN_TOOLONG;
		}
	}

	return IDS_AUTORULE_PATTERN_EMPTY;
}

static PR_STRING autoruleui_getpattern (
	_In_ HWND hwnd
)
{
	PR_STRING pattern;

	pattern = r_ctrl_getstring (hwnd, IDC_AUTORULE_PATTERN);

	if (pattern)
		r_str_trimstring2 (&pattern->sr, L" \t\r\n", 0);

	return pattern;
}

_Ret_maybenull_
static LPWSTR autoruleui_hashhint (
	_In_ PAUTORULE_EDIT_CONTEXT context
)
{
	if (context->is_hashing)
		return IDS_AUTORULE_HASH_CALCULATING;

	if (context->hash_repair_hint && (!r_ctrl_isbuttonchecked (context->hgeneral, IDC_AUTORULE_CHECK_HASH) || !r_obj_getarraysize (context->hashes)))
		return context->hash_repair_hint;

	return NULL;
}

BOOLEAN autoruleui_iscomplete (
	_In_ PAUTORULE_EDIT_CONTEXT context
)
{
	PR_STRING name;
	PR_STRING pattern;
	BOOLEAN is_complete;

	if (!context->hgeneral || autoruleui_hashhint (context))
		return FALSE;

	name = r_ctrl_getstring (context->hgeneral, IDC_AUTORULE_NAME);

	if (name)
		r_str_trimstring2 (&name->sr, L" \t\r\n", 0);

	is_complete = !r_obj_isstringempty (name);

	if (name)
		r_obj_dereference (name);

	if (is_complete && r_ctrl_isbuttonchecked (context->hgeneral, IDC_AUTORULE_PATTERN_CHK))
	{
		pattern = autoruleui_getpattern (context->hgeneral);

		is_complete = !r_obj_isstringempty (pattern);

		if (pattern)
			r_obj_dereference (pattern);
	}

	return is_complete;
}

static VOID autoruleui_updatesave (
	_In_ PAUTORULE_EDIT_CONTEXT context
)
{
	if (context->is_shown && context->hwnd)
		r_ctrl_enable (context->hwnd, IDC_SAVE, autoruleui_iscomplete (context));
}

static BOOLEAN autoruleui_isblockselected (
	_In_ HWND hwnd
)
{
	return (r_ctrl_isradiochecked (hwnd, IDC_AUTORULE_ACTION_BLOCK, IDC_AUTORULE_ACTION_ALLOW) == IDC_AUTORULE_ACTION_BLOCK);
}

static PR_STRING autoruleui_getmatchestext (
	_In_ PAUTORULE_EDIT_CONTEXT context
)
{
	WCHAR count_string[16];
	ULONG_PTR count;

	count = r_obj_getlistsize (context->files);

	if (count == 1)
		return r_obj_createstring (r_locale_getstring (IDS_AUTORULE_MATCHES_ONE));

	r_str_printf (count_string, RTL_NUMBER_OF (count_string), context->is_capped ? L"%" TEXT (PR_ULONG_PTR) L"+" : L"%" TEXT (PR_ULONG_PTR), count);

	return r_format_string (menus_getsafenameformat (r_locale_getstring (IDS_AUTORULE_MATCHES)), count_string);
}

static VOID autoruleui_setpublisher (
	_Inout_ PAUTORULE_EDIT_CONTEXT context,
	_In_ PAUTORULE_SIGNATURE signature
)
{
	autorule_deletepublisher (&context->publisher);

	context->publisher.subject = r_obj_reference (signature->subject);
	context->publisher.issuer_thumbprint = r_obj_reference (signature->issuer_thumbprint);
	context->publisher.signer_thumbprint = r_obj_reference (signature->signer_thumbprint);

	if (signature->issuer_name)
		context->publisher.issuer_name = r_obj_reference (signature->issuer_name);

	if (signature->issuer_org)
		context->publisher.issuer_org = r_obj_reference (signature->issuer_org);

	if (signature->pca_key)
		context->publisher.pca_key = r_obj_reference (signature->pca_key);

	if (signature->pca_name)
		context->publisher.pca_name = r_obj_reference (signature->pca_name);

	if (signature->original_filename)
		context->publisher.original_filename = r_obj_reference (signature->original_filename);

	if (signature->product_name)
		context->publisher.product_name = r_obj_reference (signature->product_name);

	if (signature->is_versioninfo)
		context->publisher.version_min = autorule_formatversion (signature->file_version);
}

static VOID autoruleui_showpublisher (
	_In_ PAUTORULE_EDIT_CONTEXT context
)
{
	LPWSTR signature_text;
	PR_STRING path;
	HWND hpage;

	hpage = context->hpublisher;

	path = context->reference ? autoruleui_unexpandpath (context->reference) : NULL;

	if (path && context->is_referencemissing)
		r_obj_movereference ((PVOID_PTR)&path, r_format_string (L"%s %s", path->buffer, r_locale_getstring (IDS_AUTORULE_REFERENCE_MISSING)));

	r_ctrl_setstring (hpage, IDC_AUTORULE_REFERENCE_PATH, path ? path->buffer : L"");

	if (path)
		r_obj_dereference (path);

	if (context->is_referencechecking)
	{
		r_ctrl_setstring (hpage, IDC_AUTORULE_SIGNATURE, L"");

		signature_text = NULL;
	}
	else if (context->is_storedvalues)
	{
		// a saved rule: its values as saved, the file is not checked again on opening
		PR_STRING date_string;

		date_string = (context->rule && context->rule->timestamp) ? r_format_unixtime (context->rule->timestamp, FDTF_SHORTDATE) : NULL;

		r_ctrl_setstringformat (hpage, IDC_AUTORULE_SIGNATURE, menus_getsafenameformat (r_locale_getstring (IDS_AUTORULE_SIGNATURE_STORED)), date_string ? date_string->buffer : L"-");

		if (date_string)
			r_obj_dereference (date_string);

		signature_text = NULL;
	}
	else if (!context->reference_signature.is_checked)
	{
		signature_text = IDS_AUTORULE_SIGNATURE_UNKNOWN;
	}
	else if (context->reference_signature.status == ERROR_SUCCESS)
	{
		signature_text = IDS_AUTORULE_SIGNATURE_VALID;
	}
	else if (context->reference_signature.status == TRUST_E_NOSIGNATURE)
	{
		signature_text = IDS_AUTORULE_SIGNATURE_NONE;
	}
	else
	{
		signature_text = IDS_AUTORULE_SIGNATURE_INVALID;
	}

	if (signature_text)
		r_ctrl_setstring (hpage, IDC_AUTORULE_SIGNATURE, r_locale_getstring (signature_text));

	r_obj_movereference ((PVOID_PTR)&context->version_text, context->publisher.version_min ? r_obj_reference (context->publisher.version_min) : NULL);
}

static ULONG autoruleui_getlevels (
	_In_ PAUTORULE_EDIT_CONTEXT context
)
{
	ULONG available = 0;

	if (context->publisher.subject)
		available |= (1UL << AUTORULE_LEVEL_PUBLISHER);

	if (context->publisher.product_name)
		available |= (1UL << AUTORULE_LEVEL_PRODUCT);

	if (context->publisher.original_filename)
		available |= (1UL << AUTORULE_LEVEL_FILENAME);

	if (context->publisher.version_min)
		available |= (1UL << AUTORULE_LEVEL_VERSION);

	return available;
}

static INT autoruleui_getdefaultlevel (
	_In_ ULONG available
)
{
	if (available & (1UL << AUTORULE_LEVEL_VERSION))
		return AUTORULE_LEVEL_VERSION;

	if (available & (1UL << AUTORULE_LEVEL_FILENAME))
		return AUTORULE_LEVEL_FILENAME;

	for (INT i = AUTORULE_LEVEL_COUNT - 1; i > 0; i--)
	{
		if (available & (1UL << i))
			return i;
	}

	return AUTORULE_LEVEL_PUBLISHER;
}

static INT autoruleui_getrulelevel (
	_In_ PITEM_AUTORULE ptr_rule,
	_In_ ULONG available,
	_Out_ PBOOLEAN is_note
)
{
	ULONG used = (1UL << AUTORULE_LEVEL_PUBLISHER);
	INT level = AUTORULE_LEVEL_PUBLISHER;

	*is_note = FALSE;

	if (ptr_rule->publisher.product_name)
		used |= (1UL << AUTORULE_LEVEL_PRODUCT);

	if (ptr_rule->publisher.original_filename)
		used |= (1UL << AUTORULE_LEVEL_FILENAME);

	if (ptr_rule->publisher.version_min)
		used |= (1UL << AUTORULE_LEVEL_VERSION);

	for (INT i = AUTORULE_LEVEL_COUNT - 1; i > 0; i--)
	{
		if (used & (1UL << i))
		{
			level = i;
			break;
		}
	}

	for (INT i = 1; i < level; i++)
	{
		if ((available & (1UL << i)) && !(used & (1UL << i)))
			*is_note = TRUE;
	}

	return level;
}

static BOOLEAN autoruleui_issignature (
	_In_ PAUTORULE_EDIT_CONTEXT context
)
{
	return context->hgeneral && r_ctrl_isbuttonchecked (context->hgeneral, IDC_AUTORULE_CHECK_SIGNATURE);
}

static BOOLEAN autoruleui_ishash (
	_In_ PAUTORULE_EDIT_CONTEXT context
)
{
	return context->hgeneral && r_ctrl_isbuttonchecked (context->hgeneral, IDC_AUTORULE_CHECK_HASH);
}

// a locked tab is gray in the strip, without hover and click (theme_tabs.c, property r_tabdisabled
// with a bit per item); a switch to one by keyboard goes on or back (editor_dlgproc)
static VOID autoruleui_settabstate (
	_In_ PAUTORULE_EDIT_CONTEXT context
)
{
	ULONG_PTR locked = 0;
	HWND htab;
	INT current;

	if (!context->is_shown)
		return;

	htab = GetDlgItem (context->hwnd, IDC_TAB);

	if (!htab || r_tab_getitemcount (context->hwnd, IDC_TAB) < AUTORULE_TAB_COUNT)
		return;

	if (!autoruleui_issignature (context))
		locked |= (1UL << AUTORULE_TAB_SIGNATURE);

	if (!autoruleui_ishash (context))
		locked |= (1UL << AUTORULE_TAB_HASH);

	if ((ULONG_PTR)GetPropW (htab, L"r_tabdisabled") != locked)
	{
		SetPropW (htab, L"r_tabdisabled", (HANDLE)locked);

		InvalidateRect (htab, NULL, FALSE);
	}

	current = r_tab_getcurrentitem (context->hwnd, IDC_TAB);

	if (current > AUTORULE_TAB_GENERAL && current < AUTORULE_TAB_COUNT && ((locked >> current) & 1))
		r_tab_selectitem (context->hwnd, IDC_TAB, AUTORULE_TAB_GENERAL);
}

static PR_STRING autoruleui_shortissuer (
	_In_ PR_STRING issuer_name
)
{
	PR_STRING prefix;
	PR_STRING result;
	ULONG_PTR length;
	ULONG_PTR first_space = SIZE_MAX;
	ULONG_PTR tail_start = 0;
	ULONG_PTR last_space = SIZE_MAX;
	ULONG words = 1;

	length = r_str_getlength2 (&issuer_name->sr);

	for (ULONG_PTR i = 0; i < length; i++)
	{
		if (issuer_name->buffer[i] != L' ')
			continue;

		words += 1;

		if (first_space == SIZE_MAX)
			first_space = i;

		if (last_space != SIZE_MAX)
			tail_start = last_space + 1;

		last_space = i;
	}

	if (words <= 4 || first_space == SIZE_MAX || tail_start <= first_space)
		return r_obj_reference (issuer_name);

	prefix = r_obj_createstring_ex (issuer_name->buffer, first_space * sizeof (WCHAR));

	result = r_obj_concatstrings (3, prefix->buffer, L"\u2026 ", issuer_name->buffer + tail_start);

	r_obj_dereference (prefix);

	return result;
}

static VOID autoruleui_showlevels (
	_Inout_ PAUTORULE_EDIT_CONTEXT context
)
{
	static const INT label_ids[AUTORULE_LEVEL_COUNT] = {IDC_AUTORULE_LEVEL_PUBLISHER, IDC_AUTORULE_LEVEL_PRODUCT, IDC_AUTORULE_LEVEL_FILENAME, IDC_AUTORULE_LEVEL_VERSION};
	static const INT value_ids[AUTORULE_LEVEL_COUNT] = {IDC_AUTORULE_LEVEL_PUBLISHER_VALUE, IDC_AUTORULE_LEVEL_PRODUCT_VALUE, IDC_AUTORULE_LEVEL_FILENAME_VALUE, IDC_AUTORULE_VERSION};

	PR_STRING values[AUTORULE_LEVEL_COUNT] = {0};
	PR_STRING anchor_name;
	PR_STRING name;
	PR_STRING issuer;
	PR_STRING version;
	HWND hpage;
	ULONG available;
	BOOLEAN is_publisher;
	BOOLEAN is_taken;

	hpage = context->hpublisher;

	if (!hpage)
		return;

	available = autoruleui_getlevels (context);
	is_publisher = autoruleui_issignature (context);

	// the minimum version typed so far, before the field shows something else
	if (context->is_versionedit)
	{
		version = r_ctrl_getstring (hpage, IDC_AUTORULE_VERSION);

		r_obj_movereference ((PVOID_PTR)&context->version_text, version);
	}

	if (context->publisher.subject)
	{
		name = autorule_getsubjectname (context->publisher.subject);

		if (!name)
			name = r_obj_reference (context->publisher.subject);

		if (r_combobox_getcurrentitem (hpage, IDC_AUTORULE_BINDING) == 1)
		{
			anchor_name = r_obj_isstringempty (context->publisher.issuer_name) ? NULL : context->publisher.issuer_name;
		}
		else
		{
			anchor_name = autorule_getanchorname (&context->publisher);
		}

		if (anchor_name)
		{
			issuer = autoruleui_shortissuer (anchor_name);

			values[AUTORULE_LEVEL_PUBLISHER] = r_format_string (L"%s (%s)", name->buffer, issuer->buffer);

			r_obj_dereference (issuer);
		}
		else
		{
			values[AUTORULE_LEVEL_PUBLISHER] = r_obj_reference (name);
		}

		r_obj_dereference (name);
	}

	if (context->publisher.product_name)
		values[AUTORULE_LEVEL_PRODUCT] = r_obj_reference (context->publisher.product_name);

	if (context->publisher.original_filename)
		values[AUTORULE_LEVEL_FILENAME] = r_obj_reference (context->publisher.original_filename);

	if (context->publisher.version_min)
		values[AUTORULE_LEVEL_VERSION] = r_obj_reference (context->version_text ? context->version_text : context->publisher.version_min);

	for (INT i = 0; i < AUTORULE_LEVEL_COUNT; i++)
	{
		is_taken = (i <= context->level) && (available & (1UL << i));

		if (!(available & (1UL << i)))
		{
			r_ctrl_setstring (hpage, value_ids[i], r_locale_getstring (IDS_AUTORULE_LEVEL_NONE));
		}
		else if (!is_taken)
		{
			r_ctrl_setstring (hpage, value_ids[i], L"*");
		}
		else
		{
			r_ctrl_setstring (hpage, value_ids[i], values[i] ? values[i]->buffer : L"");
		}

		r_ctrl_enable (hpage, label_ids[i], is_publisher && is_taken);

		// the read-only fields only look grayed out, the version can be typed on its step
		r_ctrl_enable (hpage, value_ids[i], is_publisher && is_taken);

		if (values[i])
			r_obj_dereference (values[i]);
	}

	context->is_versionedit = is_publisher && context->level == AUTORULE_LEVEL_VERSION && (available & (1UL << AUTORULE_LEVEL_VERSION));

	r_ctrl_enable (hpage, IDC_AUTORULE_LEVEL_ORHIGHER, context->is_versionedit);

	SendDlgItemMessageW (hpage, IDC_AUTORULE_LEVEL, LSM_SETSTATE, (WPARAM)context->level, (LPARAM)available);

	r_ctrl_enable (hpage, IDC_AUTORULE_LEVEL, is_publisher && available);

	r_ctrl_enable (hpage, IDC_AUTORULE_BINDING, is_publisher);

	ShowWindow (GetDlgItem (hpage, IDC_AUTORULE_LEVEL_NOTE), (is_publisher && context->is_levelnote) ? SW_SHOWNA : SW_HIDE);
}

static VOID autoruleui_updatecontrols (
	_In_ PAUTORULE_EDIT_CONTEXT context
)
{
	HWND hpage;
	ULONG available;
	INT checked_id;
	BOOLEAN is_pattern;
	BOOLEAN is_publisher;
	BOOLEAN was_noneenabled;

	hpage = context->hgeneral;

	is_pattern = r_ctrl_isbuttonchecked (hpage, IDC_AUTORULE_PATTERN_CHK);

	r_ctrl_enable (hpage, IDC_AUTORULE_PATTERN, is_pattern);
	r_ctrl_enable (hpage, IDC_AUTORULE_SEGMENTS, is_pattern);

	r_ctrl_enable (hpage, IDC_AUTORULE_LOCKDOWN_CHK, !autoruleui_isblockselected (hpage));

	// "Nothing" only with a pattern (a rule without any condition does not exist)
	was_noneenabled = r_ctrl_isenabled (hpage, IDC_AUTORULE_CHECK_NONE);
	checked_id = r_ctrl_isradiochecked (hpage, IDC_AUTORULE_CHECK_NONE, IDC_AUTORULE_CHECK_HASH);

	r_ctrl_enable (hpage, IDC_AUTORULE_CHECK_NONE, is_pattern);

	if (!is_pattern && (checked_id == IDC_AUTORULE_CHECK_NONE || !checked_id))
		r_ctrl_checkradio (hpage, IDC_AUTORULE_CHECK_NONE, IDC_AUTORULE_CHECK_HASH, IDC_AUTORULE_CHECK_SIGNATURE);

	if (was_noneenabled != is_pattern || checked_id != r_ctrl_isradiochecked (hpage, IDC_AUTORULE_CHECK_NONE, IDC_AUTORULE_CHECK_HASH))
		ctrl_redrawsegments (hpage, IDC_AUTORULE_CHECK_NONE, IDC_AUTORULE_CHECK_HASH);

	// Tab reaches both switches on the part chosen: "Nothing" (the first part) is disabled without
	// a pattern and would take the tab stop of the whole group with it
	ctrl_settabstopsegments (hpage, IDC_AUTORULE_CHECK_NONE, IDC_AUTORULE_CHECK_HASH);
	ctrl_settabstopsegments (hpage, IDC_AUTORULE_ACTION_BLOCK, IDC_AUTORULE_ACTION_ALLOW);

	is_publisher = autoruleui_issignature (context);

	autoruleui_settabstate (context);

	hpage = context->hpublisher;

	r_ctrl_enable (hpage, IDC_AUTORULE_BINDING, is_publisher);

	// a step without a value is never taken (a new reference may have fewer)
	available = autoruleui_getlevels (context);

	if (!(available & (1UL << context->level)))
	{
		while (context->level > AUTORULE_LEVEL_PUBLISHER && !(available & (1UL << context->level)))
			context->level -= 1;
	}

	autoruleui_showlevels (context);
}

static PITEM_AUTORULE autoruleui_createrule (
	_In_ PAUTORULE_EDIT_CONTEXT context,
	_In_opt_ PR_STRING name,
	_In_opt_ PR_STRING comment,
	_Out_ PBOOLEAN is_versionvalid
)
{
	AUTORULE_PUBLISHER publisher = {0};
	PITEM_AUTORULE ptr_rule;
	PR_STRING pattern = NULL;
	PR_STRING version;
	ULONG64 version_value;
	HWND hgeneral;
	HWND hpublisher;
	BOOLEAN is_signature;
	BOOLEAN is_hash;
	BOOLEAN is_block;

	*is_versionvalid = TRUE;

	hgeneral = context->hgeneral;
	hpublisher = context->hpublisher;

	is_block = autoruleui_isblockselected (hgeneral);

	if (r_ctrl_isbuttonchecked (hgeneral, IDC_AUTORULE_PATTERN_CHK))
		pattern = autoruleui_getpattern (hgeneral);

	// "signature" without a signed reference makes AUTORULE_STATUS_CHECK, "hash" with an empty list
	// AUTORULE_STATUS_HASH
	is_signature = autoruleui_issignature (context);
	is_hash = autoruleui_ishash (context);

	publisher.check = r_obj_createstring (is_hash ? L"hash" : (is_signature ? L"signature" : L"path"));

	if (is_hash)
	{
		publisher.hashes = autorule_formathashes (context->hashes);
	}
	else if (is_signature && context->publisher.subject)
	{
		if (context->reference)
			publisher.reference = autoruleui_unexpandpath (context->reference);

		publisher.subject = context->publisher.subject;
		publisher.issuer_name = context->publisher.issuer_name;
		publisher.issuer_thumbprint = context->publisher.issuer_thumbprint;
		publisher.issuer_org = context->publisher.issuer_org;
		publisher.pca_key = context->publisher.pca_key;
		publisher.pca_name = context->publisher.pca_name;
		publisher.signer_thumbprint = context->publisher.signer_thumbprint;

		publisher.binding = r_obj_createstring ((r_combobox_getcurrentitem (hpublisher, IDC_AUTORULE_BINDING) == 1) ? L"certificate" : L"publisher");

		if (context->level >= AUTORULE_LEVEL_PRODUCT)
			publisher.product_name = context->publisher.product_name;

		if (context->level >= AUTORULE_LEVEL_FILENAME)
			publisher.original_filename = context->publisher.original_filename;

		if (context->level >= AUTORULE_LEVEL_VERSION && context->publisher.version_min)
		{
			version = r_ctrl_getstring (hpublisher, IDC_AUTORULE_VERSION);

			if (version)
				r_str_trimstring2 (&version->sr, SZ_WHITESPACE, 0);

			if (version && autorule_parseversion (&version->sr, &version_value))
			{
				publisher.version_min = autorule_formatversion (version_value);
			}
			else
			{
				*is_versionvalid = FALSE;
			}

			if (version)
				r_obj_dereference (version);
		}
	}

	ptr_rule = autorule_create (
		name,
		comment,
		pattern,
		&publisher,
		context->rule ? context->rule->rule_id : 0,
		context->rule ? context->rule->timestamp : 0,
		r_ctrl_isbuttonchecked (context->hwnd, IDC_ENABLE_CHK),
		is_block,
		!is_block && r_ctrl_isbuttonchecked (hgeneral, IDC_AUTORULE_LOCKDOWN_CHK)
	);

	// the strings of the context are only borrowed
	if (publisher.binding)
		r_obj_dereference (publisher.binding);

	if (publisher.reference)
		r_obj_dereference (publisher.reference);

	if (publisher.hashes)
		r_obj_dereference (publisher.hashes);

	r_obj_dereference (publisher.check);

	if (publisher.version_min)
		r_obj_dereference (publisher.version_min);

	if (pattern)
		r_obj_dereference (pattern);

	return ptr_rule;
}

static PR_STRING autoruleui_getwritabletext (
	_In_ BOOLEAN is_optionoff
)
{
	return r_obj_concatstrings (
		is_optionoff ? 7 : 5,
		r_locale_getstring (IDS_AUTORULE_WRITABLE),
		L" ",
		r_locale_getstring (IDS_AUTORULE_WRITABLE_RISK),
		L" ",
		r_locale_getstring (IDS_AUTORULE_WRITABLE_PUBLISHER),
		L" ",
		r_locale_getstring (IDS_AUTORULE_WRITABLE_OPTIONOFF)
	);
}

_Ret_maybenull_
static PR_STRING autoruleui_geterror (
	_In_ PAUTORULE_EDIT_CONTEXT context,
	_In_ PITEM_AUTORULE ptr_rule,
	_In_ BOOLEAN is_versionvalid
)
{
	WCHAR tool_name[64];
	LPWSTR hash_hint = autoruleui_hashhint (context);

	if (r_ctrl_isbuttonchecked (context->hgeneral, IDC_AUTORULE_PATTERN_CHK) && !ptr_rule->path_pattern)
		return r_obj_createstring (r_locale_getstring (IDS_AUTORULE_PATTERN_EMPTY));

	if (hash_hint)
		return r_obj_createstring (r_locale_getstring (hash_hint));

	if (!is_versionvalid)
		return r_obj_createstring (r_locale_getstring (IDS_AUTORULE_VERSION_INVALID));

	switch (ptr_rule->rule_status)
	{
		case AUTORULE_STATUS_PATTERN:
		{
			return r_obj_createstring (r_locale_getstring (autoruleui_getstatustext (ptr_rule->pattern_status)));
		}

		case AUTORULE_STATUS_PUBLISHER:
		case AUTORULE_STATUS_NOCONDITION:
		{
			return r_obj_createstring (r_locale_getstring (IDS_AUTORULE_NOCONDITION));
		}

		case AUTORULE_STATUS_FILEWILDCARD:
		{
			return r_obj_createstring (r_locale_getstring (IDS_AUTORULE_FILEWILDCARD_PUBLISHER));
		}

		case AUTORULE_STATUS_CHECK:
		{
			return r_obj_createstring (r_locale_getstring (IDS_AUTORULE_CHECK_NOSIGNATURE));
		}

		case AUTORULE_STATUS_HASH:
		{
			return r_obj_createstring (r_locale_getstring (IDS_AUTORULE_HASH_EMPTY));
		}

		case AUTORULE_STATUS_USERWRITABLE:
		{
			return autoruleui_getwritabletext (FALSE);
		}

		case AUTORULE_STATUS_OK:
		{
			break;
		}
	}

	// an allow rule with a publisher alone: only in a protected place and never for a blocked tool;
	// a block rule may block anywhere, tools as well
	if (!ptr_rule->is_block && ptr_rule->is_publisher && !ptr_rule->path_pattern_exp && !ptr_rule->publisher.original_filename)
	{
		if (!context->reference || !autorule_isprotectedplace (&context->reference->sr))
			return r_obj_createstring (r_locale_getstring (IDS_AUTORULE_PUBLISHERONLY));

		if (autorule_isblockedtool (&context->reference->sr, &context->reference_signature, TRUE, tool_name, RTL_NUMBER_OF (tool_name)))
			return r_format_string (menus_getsafenameformat (r_locale_getstring (IDS_AUTORULE_BLOCKEDTOOL)), tool_name);
	}

	return NULL;
}

static BOOLEAN autoruleui_isinterpreter (
	_In_ PAUTORULE_EDIT_CONTEXT context,
	_In_ PITEM_AUTORULE ptr_rule
)
{
	if (context->reference && autorule_isinterpreter (&context->reference->sr))
		return TRUE;

	if (context->reference_signature.original_filename && autorule_isinterpreter (&context->reference_signature.original_filename->sr))
		return TRUE;

	if (context->reference_signature.internal_name && autorule_isinterpreter (&context->reference_signature.internal_name->sr))
		return TRUE;

	if (ptr_rule->path_pattern_exp && !ptr_rule->is_filewildcard && autorule_isinterpreter (&ptr_rule->path_pattern_exp->sr))
		return TRUE;

	return ptr_rule->publisher.original_filename && autorule_isinterpreter (&ptr_rule->publisher.original_filename->sr);
}

_Ret_maybenull_
static PAUTORULE_SIGNATURE autoruleui_findfilesignature (
	_In_ PAUTORULE_EDIT_CONTEXT context,
	_In_ PR_STRING path,
	_In_ BOOLEAN is_hash
)
{
	PAUTORULE_EDIT_FILE item;
	PR_ARRAY files;

	files = is_hash ? context->hashed_files : context->checked_files;

	for (ULONG_PTR i = 0; i < r_obj_getarraysize (files); i++)
	{
		item = (PAUTORULE_EDIT_FILE)r_obj_getarrayitem (files, i);

		if (item && r_str_isequal (&item->path->sr, &path->sr, TRUE))
			return &item->signature;
	}

	return NULL;
}

static VOID autoruleui_deletefilearray (
	_In_ PR_ARRAY files
)
{
	PAUTORULE_EDIT_FILE item;

	for (ULONG_PTR i = 0; i < r_obj_getarraysize (files); i++)
	{
		item = (PAUTORULE_EDIT_FILE)r_obj_getarrayitem (files, i);

		if (!item)
			continue;

		autorule_deletesignature (&item->signature);

		// an item the cache took over is zeroed (autoruleui_onverified)
		if (item->path)
			r_obj_dereference (item->path);
	}

	r_obj_dereference (files);
}

static VOID autoruleui_deletefiles (
	_Inout_ PAUTORULE_EDIT_CONTEXT context
)
{
	if (context->checked_files)
	{
		autoruleui_deletefilearray (context->checked_files);

		context->checked_files = NULL;
	}

	if (context->hashed_files)
	{
		autoruleui_deletefilearray (context->hashed_files);

		context->hashed_files = NULL;
	}

	if (context->verify_paths)
		r_obj_clearreference ((PVOID_PTR)&context->verify_paths);
}

// the signature checks of the preview on g_file_queue; the page gets the results with
// WM_AUTORULE_VERIFIED, or they are dropped when the editor is gone
typedef struct AUTORULE_VERIFY_JOB
{
	HWND hpage;
	PR_LIST paths; // referenced
	PR_ARRAY files; // AUTORULE_EDIT_FILE
	ULONG generation;
	BOOLEAN is_revocation;
	BOOLEAN is_hash;
} AUTORULE_VERIFY_JOB, *PAUTORULE_VERIFY_JOB;

// The page names the job whose result it waits for in a window property (a generation no job had
// before), a closed page names none. The worker checks it and posts under lock_autoruleui_verify,
// WM_DESTROY removes it and drops the results already posted under the same lock: a late job
// neither reaches the closed page nor a later window that got the same handle, and nothing posted
// is lost unfreed.
#define AUTORULE_VERIFY_PROP L"AutoRuleVerifyJob"

static R_QUEUED_LOCK lock_autoruleui_verify = PR_QUEUED_LOCK_INIT;
static ULONG s_autoruleui_verify_generation = 0; // ui thread only

static BOOLEAN autoruleui_isverifycurrent (
	_In_ HWND hpage,
	_In_ ULONG generation
)
{
	return ((ULONG_PTR)GetPropW (hpage, AUTORULE_VERIFY_PROP) == generation);
}

static VOID autoruleui_deleteverifyjob (
	_In_ PAUTORULE_VERIFY_JOB job
)
{
	r_obj_dereference (job->paths);

	autoruleui_deletefilearray (job->files);

	r_mem_free (job);
}

static VOID NTAPI autoruleui_verifythread (
	_In_opt_ PVOID arglist
)
{
	AUTORULE_EDIT_FILE item;
	PAUTORULE_VERIFY_JOB job;
	PR_STRING path;
	BOOLEAN is_posted;

	job = (PAUTORULE_VERIFY_JOB)arglist;

	if (!job)
		return;

	for (ULONG_PTR i = 0; i < r_obj_getlistsize (job->paths); i++)
	{
		if (!autoruleui_isverifycurrent (job->hpage, job->generation))
			break;

		path = (PR_STRING)r_obj_getlistitem (job->paths, i);

		if (!path)
			continue;

		RtlZeroMemory (&item, sizeof (item));

		item.path = r_obj_reference (path);

		if (job->is_hash)
		{
			autorule_checkhash (&path->sr, &item.signature);
		}
		else
		{
			verify_file_forrule (&path->sr, job->is_revocation, &item.signature);
		}

		r_obj_addarrayitem (job->files, &item, NULL);
	}

	r_queuedlock_acquireshared (&lock_autoruleui_verify);

	is_posted = autoruleui_isverifycurrent (job->hpage, job->generation) && PostMessageW (job->hpage, WM_AUTORULE_VERIFIED, 0, (LPARAM)job);

	r_queuedlock_releaseshared (&lock_autoruleui_verify);

	if (!is_posted)
		autoruleui_deleteverifyjob (job);
}

static VOID autoruleui_startverify (
	_Inout_ PAUTORULE_EDIT_CONTEXT context
)
{
	PAUTORULE_VERIFY_JOB job;

	// the running one ends in check(), which asks again for what is left
	if (context->is_verifying || !context->verify_paths || !r_obj_getlistsize (context->verify_paths))
		return;

	// 0 is "none"
	s_autoruleui_verify_generation += 1;

	if (!s_autoruleui_verify_generation)
		s_autoruleui_verify_generation = 1;

	if (!SetPropW (context->hgeneral, AUTORULE_VERIFY_PROP, (HANDLE)(ULONG_PTR)s_autoruleui_verify_generation))
		return;

	job = (PAUTORULE_VERIFY_JOB)r_mem_allocate (sizeof (AUTORULE_VERIFY_JOB));

	job->hpage = context->hgeneral;
	job->paths = context->verify_paths;
	job->files = r_obj_createarray (sizeof (AUTORULE_EDIT_FILE), 0x10, NULL);
	job->generation = s_autoruleui_verify_generation;
	job->is_revocation = r_config_getboolean (CFG_OCSP_ENABLED, FALSE, NULL);
	job->is_hash = context->is_verifyhash;

	context->verify_paths = NULL;
	context->is_verifying = TRUE;

	r_workqueue_queueitem (&g_file_queue, &autoruleui_verifythread, job);
}

// WM_AUTORULE_VERIFIED: the results into the cache, without the lock (ui thread only)
static VOID autoruleui_onverified (
	_Inout_opt_ PAUTORULE_EDIT_CONTEXT context,
	_In_ PAUTORULE_VERIFY_JOB job
)
{
	PAUTORULE_EDIT_FILE item;
	PR_ARRAY files;

	if (!context || !context->checked_files || !context->hashed_files || !context->hgeneral || !autoruleui_isverifycurrent (context->hgeneral, job->generation))
	{
		autoruleui_deleteverifyjob (job);
		return;
	}

	context->is_verifying = FALSE;

	files = job->is_hash ? context->hashed_files : context->checked_files;

	for (ULONG_PTR i = 0; i < r_obj_getarraysize (job->files); i++)
	{
		item = (PAUTORULE_EDIT_FILE)r_obj_getarrayitem (job->files, i);

		if (!item || !item->path)
			continue;

		if (autoruleui_findfilesignature (context, item->path, job->is_hash))
			continue;

		// the cache takes the strings over
		r_obj_addarrayitem (files, item, NULL);

		RtlZeroMemory (item, sizeof (AUTORULE_EDIT_FILE));
	}

	autoruleui_deleteverifyjob (job);
}

static VOID autoruleui_appendline (
	_Inout_ PR_STRINGBUILDER sb,
	_In_ LPCWSTR text
)
{
	if (sb->string->length)
		r_obj_appendstringbuilder (sb, L"\r\n");

	r_obj_appendstringbuilder (sb, (LPWSTR)text);
}

static VOID autoruleui_setchanged (
	_In_ HWND hpage,
	_In_ INT ctrl_id,
	_In_ LPCWSTR text
)
{
	PR_STRING current;
	BOOLEAN is_same;

	current = r_ctrl_getstring (hpage, ctrl_id);

	is_same = current ? !wcscmp (current->buffer, text) : !*text;

	if (current)
		r_obj_dereference (current);

	if (!is_same)
		r_ctrl_setstring (hpage, ctrl_id, text);
}

static VOID autoruleui_check (
	_In_ PAUTORULE_EDIT_CONTEXT context
)
{
	R_STRINGBUILDER sb_note;
	R_STRINGBUILDER sb;
	AUTORULE_SIGNATURE no_signature;
	PITEM_AUTORULE ptr_rule;
	PAUTORULE_SIGNATURE signature;
	PR_STRING error;
	PR_STRING string;
	PR_STRING path;
	PR_LIST files;
	PR_LIST verify_paths = NULL;
	HWND hpage;
	BOOLEAN is_versionvalid;
	BOOLEAN is_waiting;

	// the pages exist once the frame created them
	if (!context->hgeneral || !context->hpublisher || !context->hhash)
		return;

	hpage = context->hgeneral;

	r_obj_clearlist (context->files);

	context->is_capped = FALSE;

	r_obj_initializestringbuilder (&sb, 0x80);

	ptr_rule = autoruleui_createrule (context, NULL, NULL, &is_versionvalid);

	is_waiting = context->is_referencechecking && autoruleui_issignature (context);

	error = is_waiting ? NULL : autoruleui_geterror (context, ptr_rule, is_versionvalid);

	r_obj_initializestringbuilder (&sb_note, 0x80);

	if (autoruleui_issignature (context))
	{
		r_obj_appendstringbuilder (&sb_note, r_locale_getstring (IDS_AUTORULE_CHECK_SIGNATURE_NOTE));
	}
	else if (autoruleui_ishash (context))
	{
		r_obj_appendstringbuilder (&sb_note, r_locale_getstring (IDS_AUTORULE_CHECK_HASH_NOTE));
	}

	if (error && ptr_rule->rule_status == AUTORULE_STATUS_USERWRITABLE && is_versionvalid)
	{
		autoruleui_appendline (&sb_note, error->buffer);

		r_obj_dereference (error);
	}
	else if (error)
	{
		r_obj_appendstringbuilder2 (&sb, &error->sr);

		r_obj_dereference (error);
	}
	else if (!ptr_rule->is_block && !is_waiting)
	{
		if (ptr_rule->is_userwritable && !ptr_rule->is_publisher && !ptr_rule->is_hash)
		{
			string = autoruleui_getwritabletext (!autorule_iswritablecheckrequired ());

			autoruleui_appendline (&sb_note, string->buffer);

			r_obj_dereference (string);
		}

		// a hash takes only the files of its list, whatever their name
		if (ptr_rule->is_filewildcard && !ptr_rule->is_hash)
			autoruleui_appendline (&sb_note, r_locale_getstring (IDS_AUTORULE_FILEWILDCARD));

		if (autoruleui_isinterpreter (context, ptr_rule))
			autoruleui_appendline (&sb_note, r_locale_getstring (IDS_AUTORULE_INTERPRETER));
	}

	autoruleui_setchanged (hpage, IDC_AUTORULE_CHECK_NOTE, sb_note.string->buffer);

	r_obj_deletestringbuilder (&sb_note);

	autoruleui_fitchecknote (hpage, context);
	autoruleui_updatesave (context);

	editor_fitpages (context->hwnd, FALSE);

	if (is_waiting)
	{
		autoruleui_setchanged (hpage, IDC_AUTORULE_MATCHES, r_locale_getstring (IDS_AUTORULE_MATCHES_CHECKING));
	}
	else if (!error && ptr_rule->path_pattern_exp)
	{
		files = r_obj_createlist (0x10, &r_obj_dereference);

		autorule_findfiles (ptr_rule, files, &context->is_capped);

		for (ULONG_PTR i = 0; i < r_obj_getlistsize (files); i++)
		{
			path = (PR_STRING)r_obj_getlistitem (files, i);

			if (!path)
				continue;

			if (ptr_rule->is_publisher || ptr_rule->is_hash)
			{
				signature = autoruleui_findfilesignature (context, path, !!ptr_rule->is_hash);

				if (!signature)
				{
					if (!verify_paths)
						verify_paths = r_obj_createlist (0x10, &r_obj_dereference);

					r_obj_addlistitem (verify_paths, r_obj_reference (path), NULL);

					continue;
				}
			}
			else
			{
				// without a publisher condition matchfile looks at the path only
				RtlZeroMemory (&no_signature, sizeof (no_signature));

				signature = &no_signature;
			}

			if (autorule_matchfile (ptr_rule, &path->sr, signature))
				r_obj_addlistitem (context->files, r_obj_reference (path), NULL);
		}

		r_obj_dereference (files);

		if (verify_paths)
		{
			autoruleui_setchanged (hpage, IDC_AUTORULE_MATCHES, r_locale_getstring (ptr_rule->is_hash ? IDS_AUTORULE_MATCHES_HASHING : IDS_AUTORULE_MATCHES_CHECKING));
		}
		else
		{
			string = autoruleui_getmatchestext (context);

			if (r_obj_getlistsize (context->files))
				r_obj_movereference ((PVOID_PTR)&string, r_format_string (L"%s <a>%s</a>", string->buffer, r_locale_getstring (IDS_AUTORULE_MATCHES_SHOW)));

			autoruleui_setchanged (hpage, IDC_AUTORULE_MATCHES, string->buffer);

			r_obj_dereference (string);
		}
	}
	else
	{
		autoruleui_setchanged (hpage, IDC_AUTORULE_MATCHES, L"");
	}

	r_obj_movereference ((PVOID_PTR)&context->verify_paths, verify_paths);

	context->is_verifyhash = !!ptr_rule->is_hash;

	if (verify_paths)
		SetTimer (hpage, AUTORULE_VERIFY_TIMER, AUTORULE_VERIFY_TIMER_MSEC, NULL);

	autoruleui_setchanged (hpage, IDC_AUTORULE_STATUS, sb.string->buffer);

	ShowWindow (GetDlgItem (hpage, IDC_AUTORULE_STATUS), sb.string->length ? SW_SHOWNA : SW_HIDE);
	ShowWindow (GetDlgItem (hpage, IDC_AUTORULE_MATCHES), sb.string->length ? SW_HIDE : SW_SHOWNA);

	r_obj_deletestringbuilder (&sb);

	r_obj_dereference (ptr_rule);
}

static PR_STRING autoruleui_formatfiles (
	_In_ PR_LIST files
)
{
	R_STRINGBUILDER sb;
	PR_STRING path;
	PR_STRING string;

	r_obj_initializestringbuilder (&sb, 0x100);

	for (ULONG_PTR i = 0; i < r_obj_getlistsize (files); i++)
	{
		path = (PR_STRING)r_obj_getlistitem (files, i);

		if (!path)
			continue;

		if (i)
			r_obj_appendstringbuilder (&sb, SZ_CRLF);

		if (i == AUTORULE_FILES_SHOWN_MAX)
		{
			r_obj_appendstringbuilder (&sb, L"\u2026");
			break;
		}

		r_obj_appendstringbuilder2 (&sb, &path->sr);
	}

	string = r_obj_createstring2 (&sb.string->sr);

	r_obj_deletestringbuilder (&sb);

	return string;
}

static VOID autoruleui_showfiles (
	_In_ HWND hwnd,
	_In_ PAUTORULE_EDIT_CONTEXT context
)
{
	PR_STRING title;
	PR_STRING files;

	if (!r_obj_getlistsize (context->files))
		return;

	title = autoruleui_getmatchestext (context);
	files = autoruleui_formatfiles (context->files);

	messagebox_show (hwnd, MB_OK | MB_ICONINFORMATION, title->buffer, files->buffer);

	r_obj_dereference (files);
	r_obj_dereference (title);
}

static VOID autoruleui_onsegment (
	_In_ PAUTORULE_EDIT_CONTEXT context,
	_In_ ULONG_PTR index,
	_In_ INT link_index
)
{
	PR_STRING reference;
	PR_STRING current;
	PR_STRING pattern;
	PR_LIST segments;
	HWND hpage;

	if (!context->segments || !autoruleui_isclickable (context->segments, index))
		return;

	hpage = context->hgeneral;

	segments = autoruleui_getshownsegments (hpage, context);

	reference = (PR_STRING)r_obj_getlistitem (context->segments, index);
	current = (PR_STRING)r_obj_getlistitem (segments, index);

	if (reference && current)
	{
		r_obj_setlistitem (segments, index, autoruleui_nextsegment (current, reference));

		pattern = autoruleui_joinpath (segments);

		// a multi-line edit sends no EN_CHANGE for a text set from here
		r_ctrl_setstring (hpage, IDC_AUTORULE_PATTERN, pattern->buffer);

		r_obj_dereference (pattern);

		context->focused_link = link_index;

		autoruleui_setsegments (hpage, context);
		autoruleui_check (context);
	}

	r_obj_dereference (segments);
}

static VOID autoruleui_focuscontrol (
	_In_ PAUTORULE_EDIT_CONTEXT context,
	_In_ HWND hpage,
	_In_ INT ctrl_id
)
{
	HWND hctrl;

	for (INT i = 0; i < r_tab_getitemcount (context->hwnd, IDC_TAB); i++)
	{
		if ((HWND)r_tab_getitemlparam (context->hwnd, IDC_TAB, i) == hpage)
		{
			r_tab_selectitem (context->hwnd, IDC_TAB, i);
			break;
		}
	}

	hctrl = GetDlgItem (hpage, ctrl_id);

	if (hctrl)
		SendMessageW (context->hwnd, WM_NEXTDLGCTL, (WPARAM)hctrl, TRUE);
}

static BOOLEAN autoruleui_askduplicate (
	_Inout_ PAUTORULE_EDIT_CONTEXT context,
	_In_ PITEM_AUTORULE ptr_rule
)
{
	TASKDIALOG_BUTTON buttons[3] = {0};
	TASKDIALOGCONFIG tdc = {0};
	PITEM_AUTORULE ptr_other;
	PR_STRING content;
	INT command_id = 0;

	ptr_other = autorule_findsamerule (ptr_rule, context->rule ? context->rule->rule_id : 0);

	if (!ptr_other)
		return TRUE;

	content = r_format_string (menus_getsafenameformat (r_locale_getstring (IDS_AUTORULE_DUPLICATE_SAME)), r_obj_getstringordefault (ptr_other->name, L"-"));

	buttons[0].nButtonID = IDYES;
	buttons[0].pszButtonText = r_locale_getstring (IDS_AUTORULE_DUPLICATE_OPEN);

	buttons[1].nButtonID = IDNO;
	buttons[1].pszButtonText = r_locale_getstring (IDS_AUTORULE_DUPLICATE_SAVE);

	buttons[2].nButtonID = IDCANCEL;
	buttons[2].pszButtonText = r_locale_getstring (IDS_CANCEL);

	tdc.cbSize = sizeof (tdc);
	tdc.dwFlags = TDF_ALLOW_DIALOG_CANCELLATION | TDF_SIZE_TO_CONTENT;
	tdc.hwndParent = context->hwnd;
	tdc.hInstance = r_sys_getimagebase ();
	tdc.pfCallback = &r_msg_callback;
	tdc.pszWindowTitle = r_app_getname ();
	tdc.pszMainIcon = TD_WARNING_ICON;
	tdc.pszMainInstruction = r_locale_getstring (IDS_AUTORULE_DUPLICATE_TITLE);
	tdc.pszContent = content->buffer;
	tdc.pButtons = buttons;
	tdc.cButtons = RTL_NUMBER_OF (buttons);
	tdc.nDefaultButton = IDYES;
	tdc.cxWidth = taskdialog_fitwidth (&tdc);

	if (FAILED (taskdialog_show (&tdc, &command_id, NULL)))
		command_id = IDCANCEL;

	if (command_id == IDYES)
	{
		context->open_rule_id = ptr_other->rule_id;

		EndDialog (context->hwnd, 0);
	}

	r_obj_dereference (content);
	r_obj_dereference (ptr_other);

	return (command_id == IDNO);
}

// also reached by Enter while "Save" is grey
static BOOLEAN autoruleui_save (
	_In_ PAUTORULE_EDIT_CONTEXT context
)
{
	PITEM_AUTORULE ptr_rule;
	PR_STRING name;
	PR_STRING comment;
	PR_STRING error;
	BOOLEAN is_versionvalid;
	BOOLEAN is_save;

	if (!autoruleui_iscomplete (context))
		return FALSE;

	// the main window stays usable beside the editor: a rule switched, changed or deleted there
	// in the meantime (every change replaces its object) is not overwritten from here
	if (context->rule)
	{
		ptr_rule = autorule_getbyid (context->rule->rule_id);

		if (ptr_rule != context->rule)
		{
			if (ptr_rule)
				r_obj_dereference (ptr_rule);

			messagebox_show (context->hwnd, MB_OK | MB_ICONWARNING, NULL, r_locale_getstring (IDS_AUTORULE_CHANGED));

			return FALSE;
		}

		r_obj_dereference (ptr_rule);
	}

	name = r_ctrl_getstring (context->hgeneral, IDC_AUTORULE_NAME);

	if (name)
		r_str_trimstring2 (&name->sr, L" \t\r\n", 0);

	comment = r_ctrl_getstring (context->hgeneral, IDC_AUTORULE_COMMENT);

	if (comment)
		r_str_trimstring2 (&comment->sr, L" \t\r\n", 0);

	ptr_rule = autoruleui_createrule (context, NULL, NULL, &is_versionvalid);

	error = autoruleui_geterror (context, ptr_rule, is_versionvalid);

	if (error)
	{
		messagebox_show (context->hwnd, MB_OK | MB_ICONWARNING, NULL, error->buffer);

		if (!is_versionvalid)
		{
			autoruleui_focuscontrol (context, context->hpublisher, IDC_AUTORULE_VERSION);
		}
		else if (ptr_rule->rule_status == AUTORULE_STATUS_HASH)
		{
			autoruleui_focuscontrol (context, context->hhash, IDC_AUTORULE_HASH_ADD);
		}
		else if (ptr_rule->rule_status == AUTORULE_STATUS_USERWRITABLE)
		{
			autoruleui_focuscontrol (context, context->hgeneral, IDC_AUTORULE_CHECK_NONE);
		}
		else if (ptr_rule->rule_status == AUTORULE_STATUS_PATTERN || (r_ctrl_isbuttonchecked (context->hgeneral, IDC_AUTORULE_PATTERN_CHK) && !ptr_rule->path_pattern))
		{
			autoruleui_focuscontrol (context, context->hgeneral, IDC_AUTORULE_PATTERN);
		}
		else
		{
			autoruleui_focuscontrol (context, context->hgeneral, IDC_AUTORULE_PATTERN_CHK);
		}

		r_obj_dereference (error);
		r_obj_dereference (ptr_rule);

		if (comment)
			r_obj_dereference (comment);

		if (name)
			r_obj_dereference (name);

		return FALSE;
	}

	is_save = autoruleui_askduplicate (context, ptr_rule);

	r_obj_dereference (ptr_rule);

	if (is_save)
		context->result = autoruleui_createrule (context, name, comment, &is_versionvalid);

	if (comment)
		r_obj_dereference (comment);

	if (name)
		r_obj_dereference (name);

	return is_save;
}

static VOID autoruleui_setreference (
	_Inout_ PAUTORULE_EDIT_CONTEXT context,
	_In_ PR_STRING path,
	_Inout_ PAUTORULE_SIGNATURE signature,
	_In_ BOOLEAN is_chosen
);

static VOID autoruleui_prefillhash (
	_Inout_ PAUTORULE_EDIT_CONTEXT context
);

static VOID autoruleui_choosereference (
	_Inout_ PAUTORULE_EDIT_CONTEXT context
)
{
	COMDLG_FILTERSPEC filters[] = {{L"Executable files (*.exe)", L"*.exe"}, {L"All files (*.*)", L"*.*"}};
	AUTORULE_SIGNATURE signature;
	R_FILE_DIALOG file_dialog;
	PR_STRING path = NULL;
	HCURSOR hcursor;
	HWND hpage;
	HRESULT status;

	hpage = context->hpublisher;

	status = r_filedialog_initialize (&file_dialog, PR_FILEDIALOG_OPENFILE);

	if (FAILED (status))
		return;

	r_filedialog_setfilter (&file_dialog, filters, RTL_NUMBER_OF (filters));

	if (context->reference)
		r_filedialog_setpath (&file_dialog, context->reference->buffer);

	status = r_filedialog_show (context->hwnd, &file_dialog);

	if (SUCCEEDED (status))
		status = r_filedialog_getpath (&file_dialog, &path);

	r_filedialog_destroy (&file_dialog);

	if (FAILED (status) || !path)
		return;

	hcursor = SetCursor (LoadCursorW (NULL, IDC_WAIT));

	verify_file_forrule (&path->sr, r_config_getboolean (CFG_OCSP_ENABLED, FALSE, NULL), &signature);

	SetCursor (hcursor);

	if (signature.status != ERROR_SUCCESS)
	{
		messagebox_show (context->hwnd, MB_OK | MB_ICONWARNING, NULL, r_locale_getstring (IDS_AUTORULE_REFERENCE_INVALID));

		autorule_deletesignature (&signature);

		r_obj_dereference (path);

		return;
	}

	autoruleui_setreference (context, path, &signature, TRUE);

	r_obj_dereference (path);

	autoruleui_updatecontrols (context);
	autoruleui_check (context);
}

_Ret_maybenull_
static PR_STRING autoruleui_getbrowsepath (
	_In_opt_ PR_STRING pattern
)
{
	PR_STRING path = NULL;
	PR_STRING folder;
	ULONG_PTR separator;

	if (r_obj_isstringempty (pattern))
		return NULL;

	if (r_str_findchar (&pattern->sr, L'%', FALSE) != SIZE_MAX)
	{
		if (!autorule_expandvariables (&pattern->sr, &path))
			return NULL;
	}
	else
	{
		path = r_obj_createstring2 (&pattern->sr);
	}

	if (r_str_findchar (&path->sr, L'*', FALSE) == SIZE_MAX && r_fs_exists (&path->sr) && !r_fs_isdirectory (&path->sr))
		return path;

	while (TRUE)
	{
		separator = r_str_findlastchar (&path->sr, OBJ_NAME_PATH_SEPARATOR, FALSE);

		if (separator == SIZE_MAX || separator < 2)
		{
			r_obj_dereference (path);

			return NULL;
		}

		r_str_setlength (&path->sr, separator * sizeof (WCHAR));

		if (r_str_findchar (&path->sr, L'*', FALSE) == SIZE_MAX && r_fs_isdirectory (&path->sr))
			break;
	}

	folder = r_obj_concatstrings (2, path->buffer, L"\\");

	r_obj_dereference (path);

	return folder;
}

static BOOLEAN autoruleui_ispatternmatch (
	_In_ PAUTORULE_EDIT_CONTEXT context,
	_In_ PR_STRING path
)
{
	PITEM_AUTORULE ptr_rule;
	PR_STRING pattern;
	BOOLEAN is_match;

	if (!r_ctrl_isbuttonchecked (context->hgeneral, IDC_AUTORULE_PATTERN_CHK))
		return FALSE;

	pattern = autoruleui_getpattern (context->hgeneral);

	if (!pattern)
		return FALSE;

	ptr_rule = autorule_create (NULL, NULL, pattern, NULL, 0, 0, TRUE, FALSE, FALSE);

	is_match = ptr_rule->path_pattern_exp && autorule_matchpath (&ptr_rule->path_pattern_exp->sr, &path->sr);

	r_obj_dereference (ptr_rule);
	r_obj_dereference (pattern);

	return is_match;
}

// Posted back to the page with WM_AUTORULE_REFERENCE; the page keeps the generation it waits
// for in AUTORULE_REFERENCE_PROP, under the lock of the preview checks.
typedef struct AUTORULE_REFERENCE_JOB
{
	HWND hpage;
	PR_STRING path;
	AUTORULE_SIGNATURE signature;
	ULONG generation;
	BOOLEAN is_revocation;
} AUTORULE_REFERENCE_JOB, *PAUTORULE_REFERENCE_JOB;

#define AUTORULE_REFERENCE_PROP L"AutoRuleReferenceJob"

static BOOLEAN autoruleui_isreferencecurrent (
	_In_ HWND hpage,
	_In_ ULONG generation
)
{
	return ((ULONG_PTR)GetPropW (hpage, AUTORULE_REFERENCE_PROP) == generation);
}

static VOID autoruleui_deletereferencejob (
	_In_ PAUTORULE_REFERENCE_JOB job
)
{
	r_obj_dereference (job->path);

	autorule_deletesignature (&job->signature);

	r_mem_free (job);
}

static VOID NTAPI autoruleui_referencethread (
	_In_opt_ PVOID arglist
)
{
	PAUTORULE_REFERENCE_JOB job;
	BOOLEAN is_posted;

	job = (PAUTORULE_REFERENCE_JOB)arglist;

	if (!job)
		return;

	verify_file_forrule (&job->path->sr, job->is_revocation, &job->signature);

	r_queuedlock_acquireshared (&lock_autoruleui_verify);

	is_posted = autoruleui_isreferencecurrent (job->hpage, job->generation) && PostMessageW (job->hpage, WM_AUTORULE_REFERENCE, 0, (LPARAM)job);

	r_queuedlock_releaseshared (&lock_autoruleui_verify);

	if (!is_posted)
		autoruleui_deletereferencejob (job);
}

// the running check is no longer waited for; a result it posts is dropped
static VOID autoruleui_cancelreference (
	_In_ PAUTORULE_EDIT_CONTEXT context
)
{
	if (!context->hgeneral)
		return;

	r_queuedlock_acquireexclusive (&lock_autoruleui_verify);

	RemovePropW (context->hgeneral, AUTORULE_REFERENCE_PROP);

	r_queuedlock_releaseexclusive (&lock_autoruleui_verify);
}

static VOID autoruleui_finishreference (
	_Inout_ PAUTORULE_EDIT_CONTEXT context
)
{
	AUTORULE_SIGNATURE signature;
	PR_STRING path;
	HCURSOR hcursor;

	if (!context->is_referencechecking || !context->reference)
		return;

	path = r_obj_reference (context->reference);

	hcursor = SetCursor (LoadCursorW (NULL, IDC_WAIT));

	verify_file_forrule (&path->sr, r_config_getboolean (CFG_OCSP_ENABLED, FALSE, NULL), &signature);

	SetCursor (hcursor);

	autoruleui_setreference (context, path, &signature, FALSE);

	r_obj_dereference (path);

	autoruleui_updatecontrols (context);
}

static VOID autoruleui_startreference (
	_Inout_ PAUTORULE_EDIT_CONTEXT context,
	_In_ PR_STRING path
)
{
	PAUTORULE_REFERENCE_JOB job;

	r_obj_movereference ((PVOID_PTR)&context->reference, r_obj_reference (path));

	context->is_referencechosen = FALSE;
	context->is_storedvalues = FALSE;
	context->is_referencemissing = FALSE;
	context->is_referencechecking = TRUE;

	autoruleui_showpublisher (context);

	// 0 is "none"
	s_autoruleui_verify_generation += 1;

	if (!s_autoruleui_verify_generation)
		s_autoruleui_verify_generation = 1;

	if (!SetPropW (context->hgeneral, AUTORULE_REFERENCE_PROP, (HANDLE)(ULONG_PTR)s_autoruleui_verify_generation))
	{
		autoruleui_finishreference (context);

		return;
	}

	job = (PAUTORULE_REFERENCE_JOB)r_mem_allocate (sizeof (AUTORULE_REFERENCE_JOB));

	job->hpage = context->hgeneral;
	job->path = r_obj_reference (path);
	job->generation = s_autoruleui_verify_generation;
	job->is_revocation = r_config_getboolean (CFG_OCSP_ENABLED, FALSE, NULL);

	r_workqueue_queueitem (&g_file_queue, &autoruleui_referencethread, job);
}

// A hidden page is left alone: WM_SETREDRAW TRUE would show it again.
static BOOLEAN autoruleui_holdredraw (
	_In_ HWND hpage
)
{
	if (!IsWindowVisible (hpage))
		return FALSE;

	SendMessageW (hpage, WM_SETREDRAW, FALSE, 0);

	return TRUE;
}

static VOID autoruleui_releaseredraw (
	_In_ HWND hpage,
	_In_ BOOLEAN is_held
)
{
	if (!is_held)
		return;

	SendMessageW (hpage, WM_SETREDRAW, TRUE, 0);

	RedrawWindow (hpage, NULL, NULL, RDW_INVALIDATE | RDW_FRAME | RDW_ERASE | RDW_ALLCHILDREN | RDW_UPDATENOW);
}

static VOID autoruleui_onreference (
	_Inout_opt_ PAUTORULE_EDIT_CONTEXT context,
	_In_ PAUTORULE_REFERENCE_JOB job
)
{
	if (!context || !context->hgeneral || !autoruleui_isreferencecurrent (context->hgeneral, job->generation))
	{
		autoruleui_deletereferencejob (job);
		return;
	}

	autoruleui_setreference (context, job->path, &job->signature, FALSE);
	autoruleui_updatecontrols (context);
	autoruleui_check (context);

	autoruleui_deletereferencejob (job);
}

// The context takes ownership of the strings in signature.
static VOID autoruleui_setreference (
	_Inout_ PAUTORULE_EDIT_CONTEXT context,
	_In_ PR_STRING path,
	_Inout_ PAUTORULE_SIGNATURE signature,
	_In_ BOOLEAN is_chosen
)
{
	PR_STRING subject;
	BOOLEAN is_samepublisher;

	autoruleui_cancelreference (context);

	r_obj_movereference ((PVOID_PTR)&context->reference, r_obj_reference (path));

	context->is_referencechosen = is_chosen;
	context->is_storedvalues = FALSE;
	context->is_referencemissing = FALSE;
	context->is_referencechecking = FALSE;

	autorule_deletesignature (&context->reference_signature);

	context->reference_signature = *signature;

	RtlZeroMemory (signature, sizeof (AUTORULE_SIGNATURE));

	subject = context->publisher.subject ? r_obj_reference (context->publisher.subject) : NULL;

	if (context->reference_signature.status == ERROR_SUCCESS)
	{
		autoruleui_setpublisher (context, &context->reference_signature);
	}
	else
	{
		autorule_deletepublisher (&context->publisher);
	}

	is_samepublisher = subject && context->publisher.subject && r_str_isequal (&subject->sr, &context->publisher.subject->sr, FALSE);

	if (!is_samepublisher)
		context->level = autoruleui_getdefaultlevel (autoruleui_getlevels (context));

	context->is_levelnote = FALSE;

	if (subject)
		r_obj_dereference (subject);

	autoruleui_showpublisher (context);
}

static VOID autoruleui_browseprogram (
	_Inout_ PAUTORULE_EDIT_CONTEXT context
)
{
	COMDLG_FILTERSPEC filters[] = {{L"Executable files (*.exe)", L"*.exe"}, {L"All files (*.*)", L"*.*"}};
	R_FILE_DIALOG file_dialog;
	PR_STRING chain_path;
	PR_STRING start_path;
	PR_STRING pattern;
	PR_STRING name;
	PR_STRING path = NULL;
	HWND hpage;
	HRESULT status;
	BOOLEAN is_match;
	BOOLEAN is_held;

	hpage = context->hgeneral;

	status = r_filedialog_initialize (&file_dialog, PR_FILEDIALOG_OPENFILE);

	if (FAILED (status))
		return;

	r_filedialog_setfilter (&file_dialog, filters, RTL_NUMBER_OF (filters));

	pattern = autoruleui_getpattern (hpage);

	start_path = autoruleui_getbrowsepath (pattern);

	if (start_path)
	{
		r_filedialog_setpath (&file_dialog, start_path->buffer);

		r_obj_dereference (start_path);
	}

	if (pattern)
		r_obj_dereference (pattern);

	status = r_filedialog_show (context->hwnd, &file_dialog);

	if (SUCCEEDED (status))
		status = r_filedialog_getpath (&file_dialog, &path);

	r_filedialog_destroy (&file_dialog);

	if (FAILED (status) || !path)
		return;

	is_held = autoruleui_holdredraw (hpage);

	chain_path = autoruleui_unexpandpath (path);

	if (context->segments)
		r_obj_dereference (context->segments);

	context->segments = autoruleui_splitpath (&chain_path->sr);

	ShowWindow (GetDlgItem (hpage, IDC_AUTORULE_SEGMENTS_HINT), SW_SHOWNA);
	ShowWindow (GetDlgItem (hpage, IDC_AUTORULE_SEGMENTS), SW_SHOWNA);

	is_match = autoruleui_ispatternmatch (context, path);

	if (!is_match)
	{
		r_ctrl_checkbutton (hpage, IDC_AUTORULE_PATTERN_CHK, TRUE);

		// a multi-line edit sends no EN_CHANGE for a text set from here
		r_ctrl_setstring (hpage, IDC_AUTORULE_PATTERN, chain_path->buffer);
	}

	name = r_ctrl_getstring (hpage, IDC_AUTORULE_NAME);

	if (name)
		r_str_trimstring2 (&name->sr, L" \t\r\n", 0);

	if (r_obj_isstringempty (name))
		r_obj_movereference ((PVOID_PTR)&name, r_path_getbasenamestring (&path->sr));

	if (name)
	{
		r_ctrl_setstring (hpage, IDC_AUTORULE_NAME, name->buffer);

		r_obj_dereference (name);
	}

	// a reference chosen by "Choose reference file..." that the new pattern does not match is not
	// replaced; "Check additionally" stays as it is
	if (!context->reference || is_match || !context->is_referencechosen || autoruleui_ispatternmatch (context, context->reference))
		autoruleui_startreference (context, path);

	autoruleui_updatecontrols (context);

	autoruleui_prefillhash (context);

	context->focused_link = INT_ERROR;

	autoruleui_setsegments (hpage, context);
	autoruleui_check (context);

	autoruleui_releaseredraw (hpage, is_held);

	r_obj_dereference (chain_path);
	r_obj_dereference (path);
}

static VOID autoruleui_initpage (
	_In_ HWND hwnd,
	_In_ PAUTORULE_EDIT_CONTEXT context
)
{
	r_wnd_replacecontext (hwnd, SHORT_MAX, context);

	EnableThemeDialogTexture (hwnd, ETDT_DISABLE);

	SetPropW (hwnd, L"r_cardpage", (HANDLE)1);

	options_scroll_remember (hwnd);

	r_wnd_topzorder (hwnd, TRUE);
}

static VOID autoruleui_initgeneral (
	_In_ HWND hwnd,
	_In_ PAUTORULE_EDIT_CONTEXT context
)
{
	HWND htip;

	autoruleui_initpage (hwnd, context);

	r_ctrl_setstring (hwnd, IDC_AUTORULE_TITLE_DESCRIPTION, r_locale_getstring (IDS_EDITOR_DESCRIPTION));
	r_ctrl_setstring (hwnd, IDC_AUTORULE_NAME_HINT, r_locale_getstring (IDS_NAME));
	r_ctrl_setstring (hwnd, IDC_AUTORULE_COMMENT_HINT, r_locale_getstring (IDS_COMMENT));
	r_ctrl_setstring (hwnd, IDC_AUTORULE_TITLE_ACTION, r_locale_getstring (IDS_ACTION));
	r_ctrl_setstringformat (hwnd, IDC_AUTORULE_LOCKDOWN_CHK, menus_getsafenameformat (r_locale_getstring (IDS_AUTORULE_LOCKDOWN_CHK)), r_locale_getstring (IDS_LOCKDOWN_RESTRICTED));
	r_ctrl_setstring (hwnd, IDC_AUTORULE_TITLE_PATH, r_locale_getstring (IDS_AUTORULE_GROUP_PATH));

	r_ctrl_setstring (hwnd, IDC_AUTORULE_PATTERN_CHK, r_locale_getstring (IDS_AUTORULE_COLUMN_PATTERN));
	r_ctrl_setstring (hwnd, IDC_AUTORULE_BROWSE, r_locale_getstring (IDS_BROWSE_PROGRAM));
	r_ctrl_setstring (hwnd, IDC_AUTORULE_SEGMENTS_HINT, r_locale_getstring (IDS_AUTORULE_SEGMENTS));
	r_ctrl_setstring (hwnd, IDC_AUTORULE_WILDCARD_HINT, r_locale_getstring (IDS_AUTORULE_WILDCARD_HINT));

	ctrl_setsegments (hwnd, IDC_AUTORULE_ACTION_BLOCK, IDC_AUTORULE_ACTION_ALLOW, R_SEGMENT_BLOCK, R_SEGMENT_ALLOW);

	r_ctrl_setstring (hwnd, IDC_AUTORULE_ACTION_BLOCK, r_locale_getstring (IDS_ACTION_BLOCK));
	r_ctrl_setstring (hwnd, IDC_AUTORULE_ACTION_ALLOW, r_locale_getstring (IDS_ACTION_ALLOW));

	ctrl_fitsegments (hwnd, IDC_AUTORULE_ACTION_BLOCK, IDC_AUTORULE_ACTION_ALLOW);

	r_ctrl_checkradio (hwnd, IDC_AUTORULE_ACTION_BLOCK, IDC_AUTORULE_ACTION_ALLOW, context->is_block ? IDC_AUTORULE_ACTION_BLOCK : IDC_AUTORULE_ACTION_ALLOW);

	r_ctrl_setstring (hwnd, IDC_AUTORULE_TITLE_CHECK, r_locale_getstring (IDS_AUTORULE_GROUP_CHECK));
	r_ctrl_setstring (hwnd, IDC_AUTORULE_CHECK_NONE, r_locale_getstring (IDS_AUTORULE_CHECK_NONE));
	r_ctrl_setstring (hwnd, IDC_AUTORULE_CHECK_SIGNATURE, r_locale_getstring (IDS_AUTORULE_CHECK_SIGNATURE));
	r_ctrl_setstring (hwnd, IDC_AUTORULE_CHECK_HASH, r_locale_getstring (IDS_AUTORULE_CHECK_HASH));

	ctrl_setsegments (hwnd, IDC_AUTORULE_CHECK_NONE, IDC_AUTORULE_CHECK_HASH, R_SEGMENT_NEUTRAL, R_SEGMENT_NEUTRAL);
	ctrl_fitsegments (hwnd, IDC_AUTORULE_CHECK_NONE, IDC_AUTORULE_CHECK_HASH);

	r_ctrl_checkradio (hwnd, IDC_AUTORULE_CHECK_NONE, IDC_AUTORULE_CHECK_HASH, context->is_publisher ? IDC_AUTORULE_CHECK_SIGNATURE : (context->is_hashcheck ? IDC_AUTORULE_CHECK_HASH : IDC_AUTORULE_CHECK_NONE));

	htip = r_ctrl_createtip (hwnd);

	if (htip)
		r_ctrl_settiptext (htip, hwnd, IDC_AUTORULE_ACTION_BLOCK, r_locale_getstring (IDS_AUTORULE_ACTION_BLOCK));

	r_edit_settextlimit (hwnd, IDC_AUTORULE_NAME, RULE_NAME_CCH_MAX);
	r_edit_settextlimit (hwnd, IDC_AUTORULE_PATTERN, AUTORULE_PATTERN_CCH_MAX);

	if (context->name)
		r_ctrl_setstring (hwnd, IDC_AUTORULE_NAME, context->name->buffer);

	if (context->pattern)
		r_ctrl_setstring (hwnd, IDC_AUTORULE_PATTERN, context->pattern->buffer);

	if (context->comment)
		r_ctrl_setstring (hwnd, IDC_AUTORULE_COMMENT, context->comment->buffer);

	r_ctrl_checkbutton (hwnd, IDC_AUTORULE_LOCKDOWN_CHK, context->is_lockdownallowed);
	r_ctrl_checkbutton (hwnd, IDC_AUTORULE_PATTERN_CHK, context->is_pattern);

	if (!context->segments)
	{
		ShowWindow (GetDlgItem (hwnd, IDC_AUTORULE_SEGMENTS_HINT), SW_HIDE);
		ShowWindow (GetDlgItem (hwnd, IDC_AUTORULE_SEGMENTS), SW_HIDE);
	}
}

// the heading is drawn by the card (theme_options.c, semibold, 2 px in), so its width is measured
// in that font
static VOID autoruleui_placetitlehint (
	_In_ HWND hwnd,
	_In_ INT group_id,
	_In_ INT hint_id
)
{
	TEXTMETRICW tm = {0};
	WCHAR text[128];
	LOGFONTW lf = {0};
	RECT group_rect;
	RECT hint_rect;
	SIZE size = {0};
	HGDIOBJ hold_font;
	HFONT hfont_bold;
	HFONT hfont;
	HWND hgroup;
	HWND hhint;
	HDC hdc;
	LONG dpi_value;
	INT length;

	hgroup = GetDlgItem (hwnd, group_id);
	hhint = GetDlgItem (hwnd, hint_id);

	if (!hgroup || !hhint || !GetWindowRect (hgroup, &group_rect) || !GetWindowRect (hhint, &hint_rect))
		return;

	MapWindowPoints (HWND_DESKTOP, hwnd, (PPOINT)&group_rect, 2);
	MapWindowPoints (HWND_DESKTOP, hwnd, (PPOINT)&hint_rect, 2);

	length = GetWindowTextW (hgroup, text, RTL_NUMBER_OF (text));

	hfont = (HFONT)SendMessageW (hgroup, WM_GETFONT, 0, 0);

	if (!hfont || !GetObjectW (hfont, sizeof (lf), &lf))
		return;

	lf.lfWeight = FW_SEMIBOLD;

	hfont_bold = r_dc_getcachedfont (&lf);

	if (!hfont_bold)
		return;

	hdc = GetDC (hgroup);

	if (hdc)
	{
		hold_font = SelectObject (hdc, hfont_bold);

		GetTextExtentPoint32W (hdc, text, max (length, 0), &size);
		GetTextMetricsW (hdc, &tm);

		SelectObject (hdc, hold_font);

		ReleaseDC (hgroup, hdc);
	}

	dpi_value = r_dc_getwindowdpi (hwnd);

	// on the line of the heading: theme_options.c theme_getgrouplayout puts it 4 px below the top of the
	// group box (the band of 2 + 4 px, the text, 4 px, less the 6 px it sits above the card)
	SetWindowPos (
		hhint,
		NULL,
		group_rect.left + r_dc_getdpi (2, dpi_value) + size.cx + r_dc_getdpi (4, dpi_value),
		group_rect.top + r_dc_getdpi (4, dpi_value),
		max (group_rect.right - group_rect.left - size.cx - r_dc_getdpi (8, dpi_value), 0),
		max (tm.tmHeight, hint_rect.bottom - hint_rect.top),
		SWP_NOZORDER | SWP_NOACTIVATE
	);
}

static VOID autoruleui_gettiptext (
	_In_ PAUTORULE_EDIT_CONTEXT context,
	_In_ HWND hctrl,
	_Inout_ LPNMTTDISPINFOW lpnmdi
)
{
	PR_STRING string = NULL;
	INT ctrl_id;

	ctrl_id = GetDlgCtrlID (hctrl);

	switch (ctrl_id)
	{
		case IDC_AUTORULE_REFERENCE_PATH:
		{
			if (context->reference)
				string = r_obj_reference (context->reference);

			break;
		}

		case IDC_AUTORULE_SIGNATURE:
		{
			string = r_format_string (L"%s\r\n\"%s\"", r_locale_getstring (IDS_AUTORULE_REVOCATION_HINT), r_locale_getstring (IDS_USEOCSP_CHK));
			break;
		}

		case IDC_AUTORULE_LEVEL_PUBLISHER_VALUE:
		{
			if (context->publisher.subject)
			{
				PR_STRING signed_by;
				PR_STRING issued_by;

				signed_by = r_format_string (menus_getsafenameformat (r_locale_getstring (IDS_AUTORULE_SIGNEDBY)), context->publisher.subject->buffer);
				issued_by = r_format_string (menus_getsafenameformat (r_locale_getstring (IDS_AUTORULE_ISSUEDBY)), r_obj_getstringordefault (context->publisher.issuer_name, L"-"));

				string = r_obj_concatstrings (3, signed_by->buffer, L"\r\n", issued_by->buffer);

				if (context->publisher.pca_key && r_combobox_getcurrentitem (context->hpublisher, IDC_AUTORULE_BINDING) != 1)
				{
					PR_STRING bound_to;

					bound_to = r_format_string (menus_getsafenameformat (r_locale_getstring (IDS_AUTORULE_BOUNDTO)), r_obj_getstringordefault (context->publisher.pca_name, L"-"));

					r_obj_movereference ((PVOID_PTR)&string, r_obj_concatstrings (3, string->buffer, L"\r\n", bound_to->buffer));

					r_obj_dereference (bound_to);
				}

				r_obj_dereference (issued_by);
				r_obj_dereference (signed_by);
			}

			break;
		}

		case IDC_AUTORULE_BINDING:
		{
			string = r_obj_createstring (r_locale_getstring (IDS_AUTORULE_BINDING_TIP));
			break;
		}
	}

	r_str_copy (context->tip_text, RTL_NUMBER_OF (context->tip_text), string ? string->buffer : L"");

	lpnmdi->lpszText = context->tip_text;

	if (string)
		r_obj_dereference (string);
}

static VOID autoruleui_initpublisher (
	_In_ HWND hwnd,
	_In_ PAUTORULE_EDIT_CONTEXT context
)
{
	HWND htip;

	autoruleui_initpage (hwnd, context);

	r_ctrl_setstring (hwnd, IDC_AUTORULE_TITLE_PUBLISHER, r_locale_getstring (IDS_AUTORULE_GROUP_REFERENCE));
	r_ctrl_setstring (hwnd, IDC_AUTORULE_REFERENCE, r_locale_getstring (IDS_AUTORULE_REFERENCE_BTN));

	htip = r_ctrl_createtip (hwnd);

	if (htip)
	{
		r_ctrl_settiptext (htip, hwnd, IDC_AUTORULE_REFERENCE_PATH, LPSTR_TEXTCALLBACKW);
		r_ctrl_settiptext (htip, hwnd, IDC_AUTORULE_SIGNATURE, LPSTR_TEXTCALLBACKW);
		r_ctrl_settiptext (htip, hwnd, IDC_AUTORULE_LEVEL_PUBLISHER_VALUE, LPSTR_TEXTCALLBACKW);
		r_ctrl_settiptext (htip, hwnd, IDC_AUTORULE_BINDING, LPSTR_TEXTCALLBACKW);

		// several lines
		SendMessageW (htip, TTM_SETMAXTIPWIDTH, 0, r_dc_getdpi (420, r_dc_getwindowdpi (hwnd)));
	}

	r_ctrl_setstring (hwnd, IDC_AUTORULE_TITLE_CONDITIONS, r_locale_getstring (IDS_AUTORULE_LEVEL_TITLE));
	r_ctrl_setstring (hwnd, IDC_AUTORULE_LEVEL_HINT, r_locale_getstring (IDS_AUTORULE_LEVEL_HINT));
	autoruleui_placetitlehint (hwnd, IDC_AUTORULE_TITLE_CONDITIONS, IDC_AUTORULE_LEVEL_HINT);

	r_ctrl_setstring (hwnd, IDC_AUTORULE_LEVEL, r_locale_getstring (IDS_AUTORULE_LEVEL_NAME));
	r_ctrl_setstringformat (hwnd, IDC_AUTORULE_LEVEL_PUBLISHER, L"%s:", r_locale_getstring (IDS_AUTORULE_LEVEL_PUBLISHER));
	r_ctrl_setstringformat (hwnd, IDC_AUTORULE_LEVEL_PRODUCT, L"%s:", r_locale_getstring (IDS_AUTORULE_LEVEL_PRODUCT));
	r_ctrl_setstringformat (hwnd, IDC_AUTORULE_LEVEL_FILENAME, L"%s:", r_locale_getstring (IDS_AUTORULE_LEVEL_FILENAME));
	r_ctrl_setstringformat (hwnd, IDC_AUTORULE_LEVEL_VERSION, L"%s:", r_locale_getstring (IDS_AUTORULE_LEVEL_VERSION));
	r_ctrl_setstring (hwnd, IDC_AUTORULE_LEVEL_ORHIGHER, r_locale_getstring (IDS_AUTORULE_LEVEL_ORHIGHER));
	r_ctrl_setstring (hwnd, IDC_AUTORULE_LEVEL_NOTE, r_locale_getstring (IDS_AUTORULE_LEVEL_NOTE));

	r_combobox_insertitem (hwnd, IDC_AUTORULE_BINDING, 0, r_locale_getstring (IDS_AUTORULE_BINDING_PUBLISHER), 0);
	r_combobox_insertitem (hwnd, IDC_AUTORULE_BINDING, 1, r_locale_getstring (IDS_AUTORULE_BINDING_CERTIFICATE), 1);

	r_combobox_setcurrentitem (hwnd, IDC_AUTORULE_BINDING, (context->binding == AUTORULE_BINDING_CERTIFICATE) ? 1 : 0);

	r_edit_settextlimit (hwnd, IDC_AUTORULE_VERSION, 23);

}


// The hash of a file for the list, on g_file_queue; the page gets it with WM_AUTORULE_HASHED, or it is
// dropped when the editor is gone. The page names the job it waits for in AUTORULE_HASH_PROP, as
// the page "General" does for the preview checks (same lock, same generations).
typedef struct AUTORULE_HASH_JOB
{
	HWND hpage;
	PR_STRING path; // referenced
	PR_STRING hash; // the result, NULL when the file could not be hashed (status)
	ULONG64 version;
	ULONG generation;
	NTSTATUS status;
	BOOLEAN is_reference; // the reference file, put in by itself: a failure is only told on the page
} AUTORULE_HASH_JOB, *PAUTORULE_HASH_JOB;

#define AUTORULE_HASH_PROP L"AutoRuleHashJob"

static BOOLEAN autoruleui_ishashcurrent (
	_In_ HWND hpage,
	_In_ ULONG generation
)
{
	return ((ULONG_PTR)GetPropW (hpage, AUTORULE_HASH_PROP) == generation);
}

static VOID autoruleui_deletehashjob (
	_In_ PAUTORULE_HASH_JOB job
)
{
	r_obj_dereference (job->path);

	if (job->hash)
		r_obj_dereference (job->hash);

	r_mem_free (job);
}

static VOID NTAPI autoruleui_hashthread (
	_In_opt_ PVOID arglist
)
{
	PAUTORULE_HASH_JOB job;
	BOOLEAN is_posted;

	job = (PAUTORULE_HASH_JOB)arglist;

	if (!job)
		return;

	if (autoruleui_ishashcurrent (job->hpage, job->generation))
	{
		job->status = verify_hashfile_forrule (&job->path->sr, &job->hash, &job->version);
	}
	else
	{
		job->status = STATUS_CANCELLED;
	}

	r_queuedlock_acquireshared (&lock_autoruleui_verify);

	is_posted = autoruleui_ishashcurrent (job->hpage, job->generation) && PostMessageW (job->hpage, WM_AUTORULE_HASHED, 0, (LPARAM)job);

	r_queuedlock_releaseshared (&lock_autoruleui_verify);

	if (!is_posted)
		autoruleui_deletehashjob (job);
}

static PR_STRING autoruleui_formatfileversion (
	_In_ ULONG64 version
)
{
	R_STRINGBUILDER sb;
	ULONG parts[4];
	ULONG count = RTL_NUMBER_OF (parts);

	parts[0] = (ULONG)((version >> 48) & 0xFFFF);
	parts[1] = (ULONG)((version >> 32) & 0xFFFF);
	parts[2] = (ULONG)((version >> 16) & 0xFFFF);
	parts[3] = (ULONG)(version & 0xFFFF);

	while (count > 2 && !parts[count - 1])
		count -= 1;

	r_obj_initializestringbuilder (&sb, 0x20);

	for (ULONG i = 0; i < count; i++)
		r_obj_appendstringbuilderformat (&sb, i ? L".%" TEXT (PR_ULONG) : L"%" TEXT (PR_ULONG), parts[i]);

	return r_obj_finalstringbuilder (&sb);
}

static VOID autoruleui_sizehashcolumns (
	_In_ PAUTORULE_EDIT_CONTEXT context
)
{
	HWND hlistview;
	RECT rect;
	LONG hash_width;

	if (!context->hhash)
		return;

	hlistview = GetDlgItem (context->hhash, IDC_AUTORULE_HASHES);

	if (!hlistview || !GetClientRect (hlistview, &rect) || rect.right <= 0)
		return;

	hash_width = (rect.right * 45) / 100;

	SendMessageW (hlistview, LVM_SETCOLUMNWIDTH, 0, MAKELPARAM (hash_width, 0));

	listview_fitlastcolumn (hlistview);
}

static VOID autoruleui_showhashes (
	_In_ PAUTORULE_EDIT_CONTEXT context,
	_In_ ULONG_PTR select_index
)
{
	PAUTORULE_HASHENTRY entry;
	PR_STRING string;
	HWND hpage;
	INT item_id;

	hpage = context->hhash;

	if (!hpage)
		return;

	r_listview_deleteallitems (hpage, IDC_AUTORULE_HASHES);

	for (ULONG_PTR i = 0; i < r_obj_getarraysize (context->hashes); i++)
	{
		entry = (PAUTORULE_HASHENTRY)r_obj_getarrayitem (context->hashes, i);

		if (!entry || !entry->hash || r_str_getlength2 (&entry->hash->sr) != AUTORULE_HASH_CCH)
			continue;

		string = r_format_string (L"%.6s\u2026%s", entry->hash->buffer, entry->hash->buffer + AUTORULE_HASH_CCH - 8);

		item_id = r_listview_additem (hpage, IDC_AUTORULE_HASHES, r_listview_getitemcount (hpage, IDC_AUTORULE_HASHES), string->buffer, I_DEFAULT, I_DEFAULT, (LPARAM)i);

		r_obj_dereference (string);

		if (item_id == INT_ERROR)
			continue;

		if (entry->file_name && entry->file_version)
		{
			string = r_format_string (L"%s %s", entry->file_name->buffer, entry->file_version->buffer);
		}
		else
		{
			string = r_obj_createstring (entry->file_name ? entry->file_name->buffer : (entry->file_version ? entry->file_version->buffer : L"-"));
		}

		r_listview_setitem (hpage, IDC_AUTORULE_HASHES, item_id, 1, string->buffer, I_DEFAULT, I_DEFAULT, I_DEFAULT);

		r_obj_dereference (string);

		if (i == select_index)
		{
			r_listview_setitemstate (hpage, IDC_AUTORULE_HASHES, item_id, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
			r_listview_setitemvisible (hpage, IDC_AUTORULE_HASHES, item_id);
		}
	}

	r_ctrl_enable (hpage, IDC_AUTORULE_HASH_REMOVE, r_listview_getselectedcount (hpage, IDC_AUTORULE_HASHES) > 0);

	r_ctrl_setstring (hpage, IDC_AUTORULE_HASH_NOTE, r_locale_getstring (context->hash_repair_hint && !r_obj_getarraysize (context->hashes) ? context->hash_repair_hint : IDS_AUTORULE_HASH_NOTE));
	r_ctrl_setstring (hpage, IDC_AUTORULE_HASH_STATUS, context->is_hashing ? r_locale_getstring (IDS_AUTORULE_HASH_CALCULATING) : L"");
}

static VOID autoruleui_starthash (
	_Inout_ PAUTORULE_EDIT_CONTEXT context,
	_In_ PR_STRING path,
	_In_ BOOLEAN is_reference
)
{
	PAUTORULE_HASH_JOB job;

	if (context->is_hashing || !context->hhash || (is_reference && context->hash_repair_hint))
		return;

	// 0 is "none"
	s_autoruleui_verify_generation += 1;

	if (!s_autoruleui_verify_generation)
		s_autoruleui_verify_generation = 1;

	if (!SetPropW (context->hhash, AUTORULE_HASH_PROP, (HANDLE)(ULONG_PTR)s_autoruleui_verify_generation))
		return;

	job = (PAUTORULE_HASH_JOB)r_mem_allocate (sizeof (AUTORULE_HASH_JOB));

	job->hpage = context->hhash;
	job->path = r_obj_reference (path);
	job->generation = s_autoruleui_verify_generation;
	job->is_reference = is_reference;

	context->is_hashing = TRUE;
	autoruleui_updatesave (context);

	autoruleui_showhashes (context, SIZE_MAX);

	r_workqueue_queueitem (&g_file_queue, &autoruleui_hashthread, job);
}

static VOID autoruleui_prefillhash (
	_Inout_ PAUTORULE_EDIT_CONTEXT context
)
{
	if (!autoruleui_ishash (context) || !context->reference || context->is_referencemissing || r_obj_getarraysize (context->hashes))
		return;

	autoruleui_starthash (context, context->reference, TRUE);
}

static VOID autoruleui_onhashed (
	_Inout_opt_ PAUTORULE_EDIT_CONTEXT context,
	_In_ PAUTORULE_HASH_JOB job
)
{
	PR_STRING file_name;
	PR_STRING version;
	ULONG_PTR index;

	if (!context || !context->hhash || !context->hashes || !autoruleui_ishashcurrent (context->hhash, job->generation))
	{
		autoruleui_deletehashjob (job);
		return;
	}

	context->is_hashing = FALSE;

	if (job->hash)
	{
		index = autorule_findhash (context->hashes, &job->hash->sr);

		if (index == SIZE_MAX && r_obj_getarraysize (context->hashes) < AUTORULE_HASHES_MAX)
		{
			file_name = r_path_getbasenamestring (&job->path->sr);
			version = job->version ? autoruleui_formatfileversion (job->version) : NULL;

			autorule_addhash (context->hashes, job->hash, file_name, version);

			index = r_obj_getarraysize (context->hashes) - 1;

			if (version)
				r_obj_dereference (version);

			if (file_name)
				r_obj_dereference (file_name);
		}

		autoruleui_showhashes (context, index);
	}
	else
	{
		autoruleui_showhashes (context, SIZE_MAX);

		if (job->is_reference)
		{
			r_ctrl_setstring (context->hhash, IDC_AUTORULE_HASH_STATUS, r_locale_getstring ((job->status == STATUS_FILE_TOO_LARGE) ? IDS_AUTORULE_HASH_TOOLARGE : IDS_AUTORULE_HASH_FAILED_STATUS));
		}
		else if (job->status == STATUS_FILE_TOO_LARGE)
		{
			messagebox_show (context->hwnd, MB_OK | MB_ICONWARNING, NULL, r_locale_getstring (IDS_AUTORULE_HASH_TOOLARGE));
		}
		else
		{
			messagebox_error (context->hwnd, r_locale_getstring (IDS_AUTORULE_HASH_FAILED), job->status, job->path->buffer, ET_NATIVE);
		}
	}

	autoruleui_check (context);

	autoruleui_deletehashjob (job);
}

// nothing while another file is hashed; the button stays enabled, it may hold the focus
static VOID autoruleui_addhashfile (
	_Inout_ PAUTORULE_EDIT_CONTEXT context
)
{
	COMDLG_FILTERSPEC filters[] = {{L"Executable files (*.exe)", L"*.exe"}, {L"All files (*.*)", L"*.*"}};
	R_FILE_DIALOG file_dialog;
	PR_STRING path = NULL;
	HRESULT status;

	if (context->is_hashing)
		return;

	if (r_obj_getarraysize (context->hashes) >= AUTORULE_HASHES_MAX)
	{
		messagebox_show (context->hwnd, MB_OK | MB_ICONWARNING, NULL, r_locale_getstring (IDS_AUTORULE_HASH_TOOMANY));
		return;
	}

	status = r_filedialog_initialize (&file_dialog, PR_FILEDIALOG_OPENFILE);

	if (FAILED (status))
		return;

	r_filedialog_setfilter (&file_dialog, filters, RTL_NUMBER_OF (filters));

	if (context->reference)
		r_filedialog_setpath (&file_dialog, context->reference->buffer);

	status = r_filedialog_show (context->hwnd, &file_dialog);

	if (SUCCEEDED (status))
		status = r_filedialog_getpath (&file_dialog, &path);

	r_filedialog_destroy (&file_dialog);

	if (FAILED (status) || !path)
		return;

	autoruleui_starthash (context, path, FALSE);

	r_obj_dereference (path);

	if (!r_obj_getarraysize (context->hashes))
		autoruleui_check (context);
}

static VOID autoruleui_removehashes (
	_Inout_ PAUTORULE_EDIT_CONTEXT context
)
{
	ULONG_PTR first_index = SIZE_MAX;
	ULONG_PTR count;
	ULONG_PTR index;
	HWND hfocus;
	INT item_id;

	for (item_id = r_listview_getitemcount (context->hhash, IDC_AUTORULE_HASHES) - 1; item_id >= 0; item_id--)
	{
		if (!r_listview_isitemselected (context->hhash, IDC_AUTORULE_HASHES, item_id))
			continue;

		index = (ULONG_PTR)r_listview_getitemlparam (context->hhash, IDC_AUTORULE_HASHES, item_id);

		if (index < r_obj_getarraysize (context->hashes))
		{
			r_obj_removearrayitems (context->hashes, index, 1);

			first_index = index;
		}
	}

	if (first_index == SIZE_MAX)
		return;

	count = r_obj_getarraysize (context->hashes);

	hfocus = GetFocus ();

	autoruleui_showhashes (context, count ? min (first_index, count - 1) : SIZE_MAX);

	// "Remove" is disabled with the last file, its focus goes to "Add file..." (a disabled control
	// keeps none, and without one Esc does not reach the editor)
	if (!count && hfocus == GetDlgItem (context->hhash, IDC_AUTORULE_HASH_REMOVE))
		SendMessageW (context->hwnd, WM_NEXTDLGCTL, (WPARAM)GetDlgItem (context->hhash, IDC_AUTORULE_HASH_ADD), TRUE);

	autoruleui_check (context);
}

static VOID autoruleui_copyhashes (
	_In_ PAUTORULE_EDIT_CONTEXT context
)
{
	R_STRINGBUILDER sb;
	PAUTORULE_HASHENTRY entry;
	ULONG_PTR index;
	INT item_id = INT_ERROR;

	r_obj_initializestringbuilder (&sb, 0x100);

	while ((item_id = r_listview_getnextselected (context->hhash, IDC_AUTORULE_HASHES, item_id)) != INT_ERROR)
	{
		index = (ULONG_PTR)r_listview_getitemlparam (context->hhash, IDC_AUTORULE_HASHES, item_id);

		entry = (index < r_obj_getarraysize (context->hashes)) ? (PAUTORULE_HASHENTRY)r_obj_getarrayitem (context->hashes, index) : NULL;

		if (!entry || !entry->hash)
			continue;

		if (sb.string->length)
			r_obj_appendstringbuilder (&sb, SZ_CRLF);

		r_obj_appendstringbuilder2 (&sb, &entry->hash->sr);
	}

	if (sb.string->length)
		r_clipboard_set (context->hwnd, &sb.string->sr);

	r_obj_deletestringbuilder (&sb);
}

static VOID autoruleui_gethashtip (
	_In_ PAUTORULE_EDIT_CONTEXT context,
	_Inout_ LPNMLVGETINFOTIPW lpnmlv
)
{
	PAUTORULE_HASHENTRY entry;
	ULONG_PTR index;

	if (!lpnmlv->pszText || lpnmlv->cchTextMax <= 0)
		return;

	index = (ULONG_PTR)r_listview_getitemlparam (context->hhash, IDC_AUTORULE_HASHES, lpnmlv->iItem);

	entry = (index < r_obj_getarraysize (context->hashes)) ? (PAUTORULE_HASHENTRY)r_obj_getarrayitem (context->hashes, index) : NULL;

	if (!entry || !entry->hash)
		return;

	r_str_printf (
		lpnmlv->pszText,
		lpnmlv->cchTextMax,
		L"SHA-256: %s\r\n%s %s",
		entry->hash->buffer,
		r_obj_getstringordefault (entry->file_name, L"-"),
		r_obj_getstringordefault (entry->file_version, L"")
	);
}

static VOID autoruleui_inithash (
	_In_ HWND hwnd,
	_In_ PAUTORULE_EDIT_CONTEXT context
)
{
	HWND htip;

	autoruleui_initpage (hwnd, context);

	r_ctrl_setstring (hwnd, IDC_AUTORULE_TITLE_HASH, r_locale_getstring (IDS_AUTORULE_GROUP_HASH));
	r_ctrl_setstring (hwnd, IDC_AUTORULE_HASH_HINT, r_locale_getstring (IDS_AUTORULE_HASH_HINT));
	autoruleui_placetitlehint (hwnd, IDC_AUTORULE_TITLE_HASH, IDC_AUTORULE_HASH_HINT);

	r_ctrl_setstring (hwnd, IDC_AUTORULE_HASH_ADD, r_locale_getstring (IDS_AUTORULE_HASH_ADD));
	r_ctrl_setstring (hwnd, IDC_AUTORULE_HASH_REMOVE, r_locale_getstring (IDS_AUTORULE_HASH_REMOVE));

	r_listview_setstyle (hwnd, IDC_AUTORULE_HASHES, LVS_EX_FULLROWSELECT | LVS_EX_INFOTIP | LVS_EX_LABELTIP | LVS_EX_DOUBLEBUFFER, FALSE);

	r_listview_addcolumn (hwnd, IDC_AUTORULE_HASHES, 0, L"SHA-256", -45, LVCFMT_LEFT);
	r_listview_addcolumn (hwnd, IDC_AUTORULE_HASHES, 1, r_locale_getstring (IDS_AUTORULE_HASH_COLUMN_FILE), -55, LVCFMT_LEFT);

	listview_setfitlastcolumn (hwnd, IDC_AUTORULE_HASHES);

	// several lines in the tooltip of a row
	htip = r_listview_gettooltips (hwnd, IDC_AUTORULE_HASHES);

	if (htip)
		SendMessageW (htip, TTM_SETMAXTIPWIDTH, 0, r_dc_getdpi (480, r_dc_getwindowdpi (hwnd)));

	// the rows come with autoruleui_createpages, once context->hhash names this page
}

static VOID autoruleui_destroypage (
	_In_ HWND hwnd
)
{
	KillTimer (hwnd, AUTORULE_EDIT_TIMER);

	RemovePropW (hwnd, L"r_cardpage");

	options_scroll_forget (hwnd);

	r_wnd_removecontext (hwnd, SHORT_MAX);
}

static INT_PTR CALLBACK autoruleui_general_dlgproc (
	_In_ HWND hwnd,
	_In_ UINT msg,
	_In_ WPARAM wparam,
	_In_ LPARAM lparam
)
{
	PAUTORULE_EDIT_CONTEXT context;

	if (options_scroll_onmessage (hwnd, msg, wparam, lparam))
		return TRUE;

	switch (msg)
	{
		case WM_INITDIALOG:
		{
			autoruleui_initgeneral (hwnd, (PAUTORULE_EDIT_CONTEXT)lparam);
			break;
		}

		case WM_DESTROY:
		{
			MSG msg_verified;

			KillTimer (hwnd, AUTORULE_VERIFY_TIMER);

			// no job may post here any more, and results that came too late are dropped; posted
			// messages only, so no sent message runs while the lock is held
			r_queuedlock_acquireexclusive (&lock_autoruleui_verify);

			RemovePropW (hwnd, AUTORULE_VERIFY_PROP);
			RemovePropW (hwnd, AUTORULE_REFERENCE_PROP);

			while (PeekMessageW (&msg_verified, hwnd, WM_AUTORULE_VERIFIED, WM_AUTORULE_VERIFIED, PM_REMOVE | PM_QS_POSTMESSAGE))
			{
				if (msg_verified.lParam)
					autoruleui_deleteverifyjob ((PAUTORULE_VERIFY_JOB)msg_verified.lParam);
			}

			while (PeekMessageW (&msg_verified, hwnd, WM_AUTORULE_REFERENCE, WM_AUTORULE_REFERENCE, PM_REMOVE | PM_QS_POSTMESSAGE))
			{
				if (msg_verified.lParam)
					autoruleui_deletereferencejob ((PAUTORULE_REFERENCE_JOB)msg_verified.lParam);
			}

			r_queuedlock_releaseexclusive (&lock_autoruleui_verify);

			autoruleui_destroypage (hwnd);

			break;
		}

		case WM_AUTORULE_VERIFIED:
		{
			if (!lparam)
				break;

			context = r_wnd_getcontext (hwnd, SHORT_MAX);

			autoruleui_onverified (context, (PAUTORULE_VERIFY_JOB)lparam);

			if (context)
				autoruleui_check (context);

			break;
		}

		case WM_AUTORULE_REFERENCE:
		{
			if (!lparam)
				break;

			context = r_wnd_getcontext (hwnd, SHORT_MAX);

			autoruleui_onreference (context, (PAUTORULE_REFERENCE_JOB)lparam);

			break;
		}

		case WM_TIMER:
		{
			context = r_wnd_getcontext (hwnd, SHORT_MAX);

			if (wparam == AUTORULE_VERIFY_TIMER)
			{
				KillTimer (hwnd, AUTORULE_VERIFY_TIMER);

				if (context)
					autoruleui_startverify (context);

				break;
			}

			if (wparam != AUTORULE_EDIT_TIMER)
				break;

			KillTimer (hwnd, AUTORULE_EDIT_TIMER);

			if (context)
				autoruleui_check (context);

			break;
		}

		case WM_NOTIFY:
		{
			R_STRINGREF id_sr;
			PNMLINK pnmlink;
			LPNMHDR nmlp;

			nmlp = (LPNMHDR)lparam;

			// a disabled link keeps its gray, high contrast the system color
			if (nmlp->code == NM_CUSTOMTEXT && (nmlp->idFrom == IDC_AUTORULE_SEGMENTS || nmlp->idFrom == IDC_AUTORULE_MATCHES))
			{
				if (((LPNMCUSTOMTEXT)lparam)->fLink && !r_theme_ishighcontrast () && IsWindowEnabled (nmlp->hwndFrom))
					SetTextColor (((LPNMCUSTOMTEXT)lparam)->hDC, theme_getlinkcolor (r_theme_isenabled ()));

				break;
			}

			if (nmlp->code != NM_CLICK && nmlp->code != NM_RETURN)
				break;

			context = r_wnd_getcontext (hwnd, SHORT_MAX);

			if (!context)
				break;

			pnmlink = (PNMLINK)lparam;

			if (nmlp->idFrom == IDC_AUTORULE_SEGMENTS)
			{
				r_obj_initializestringref (&id_sr, pnmlink->item.szID);

				autoruleui_onsegment (context, (ULONG_PTR)r_str_toulong (&id_sr), pnmlink->item.iLink);
			}
			else if (nmlp->idFrom == IDC_AUTORULE_MATCHES)
			{
				autoruleui_showfiles (context->hwnd, context);
			}

			break;
		}

		case WM_COMMAND:
		{
			INT ctrl_id = LOWORD (wparam);
			INT notify_code = HIWORD (wparam);

			context = r_wnd_getcontext (hwnd, SHORT_MAX);

			if (!context)
				break;

			if (ctrl_id == IDC_AUTORULE_PATTERN && notify_code == EN_CHANGE)
			{
				context->focused_link = INT_ERROR;

				autoruleui_setsegments (hwnd, context);
				autoruleui_updatesave (context);

				SetTimer (hwnd, AUTORULE_EDIT_TIMER, AUTORULE_EDIT_TIMER_MSEC, NULL);

				break;
			}

			if (ctrl_id == IDC_AUTORULE_NAME && notify_code == EN_CHANGE)
			{
				autoruleui_updatesave (context);
				break;
			}

			if ((ctrl_id == IDC_AUTORULE_ACTION_BLOCK || ctrl_id == IDC_AUTORULE_ACTION_ALLOW) && notify_code == BN_CLICKED)
			{
				ctrl_redrawsegments (hwnd, IDC_AUTORULE_ACTION_BLOCK, IDC_AUTORULE_ACTION_ALLOW);

				autoruleui_updatecontrols (context);
				autoruleui_check (context);

				break;
			}

			if ((ctrl_id == IDC_AUTORULE_CHECK_NONE || ctrl_id == IDC_AUTORULE_CHECK_SIGNATURE || ctrl_id == IDC_AUTORULE_CHECK_HASH) && notify_code == BN_CLICKED)
			{
				ctrl_redrawsegments (hwnd, IDC_AUTORULE_CHECK_NONE, IDC_AUTORULE_CHECK_HASH);

				autoruleui_updatecontrols (context);

				autoruleui_prefillhash (context);

				autoruleui_check (context);

				break;
			}

			if (ctrl_id == IDC_AUTORULE_PATTERN_CHK && notify_code == BN_CLICKED)
			{
				autoruleui_updatecontrols (context);
				autoruleui_check (context);

				break;
			}

			if (ctrl_id == IDC_AUTORULE_BROWSE && notify_code == BN_CLICKED)
			{
				autoruleui_browseprogram (context);
				break;
			}

			break;
		}
	}

	return FALSE;
}

static INT_PTR CALLBACK autoruleui_publisher_dlgproc (
	_In_ HWND hwnd,
	_In_ UINT msg,
	_In_ WPARAM wparam,
	_In_ LPARAM lparam
)
{
	PAUTORULE_EDIT_CONTEXT context;

	if (options_scroll_onmessage (hwnd, msg, wparam, lparam))
		return TRUE;

	switch (msg)
	{
		case WM_INITDIALOG:
		{
			autoruleui_initpublisher (hwnd, (PAUTORULE_EDIT_CONTEXT)lparam);
			break;
		}

		case WM_DESTROY:
		{
			autoruleui_destroypage (hwnd);
			break;
		}

		case WM_TIMER:
		{
			if (wparam != AUTORULE_EDIT_TIMER)
				break;

			KillTimer (hwnd, AUTORULE_EDIT_TIMER);

			context = r_wnd_getcontext (hwnd, SHORT_MAX);

			if (context)
				autoruleui_check (context);

			break;
		}

		case WM_NOTIFY:
		{
			LPNMHDR nmlp = (LPNMHDR)lparam;

			if (nmlp->code != TTN_GETDISPINFOW)
				break;

			context = r_wnd_getcontext (hwnd, SHORT_MAX);

			if (context)
				autoruleui_gettiptext (context, (HWND)nmlp->idFrom, (LPNMTTDISPINFOW)lparam);

			break;
		}

		case WM_COMMAND:
		{
			INT ctrl_id = LOWORD (wparam);
			INT notify_code = HIWORD (wparam);

			context = r_wnd_getcontext (hwnd, SHORT_MAX);

			if (!context)
				break;

			if (ctrl_id == IDC_AUTORULE_VERSION && notify_code == EN_CHANGE)
			{
				SetTimer (hwnd, AUTORULE_EDIT_TIMER, AUTORULE_EDIT_TIMER_MSEC, NULL);
				break;
			}

			if (ctrl_id == IDC_AUTORULE_BINDING && notify_code == CBN_SELCHANGE)
			{
				autoruleui_showlevels (context);
				autoruleui_check (context);
				break;
			}

			if (ctrl_id == IDC_AUTORULE_LEVEL && notify_code == LSN_CHANGED)
			{
				context->level = (INT)SendDlgItemMessageW (hwnd, IDC_AUTORULE_LEVEL, LSM_GETLEVEL, 0, 0);
				context->is_levelnote = FALSE;

				autoruleui_updatecontrols (context);
				autoruleui_check (context);

				break;
			}

			if (notify_code != BN_CLICKED)
				break;

			switch (ctrl_id)
			{
				case IDC_AUTORULE_REFERENCE:
				{
					autoruleui_choosereference (context);
					break;
				}
			}

			break;
		}
	}

	return FALSE;
}

static INT_PTR CALLBACK autoruleui_hash_dlgproc (
	_In_ HWND hwnd,
	_In_ UINT msg,
	_In_ WPARAM wparam,
	_In_ LPARAM lparam
)
{
	PAUTORULE_EDIT_CONTEXT context;

	if (options_scroll_onmessage (hwnd, msg, wparam, lparam))
		return TRUE;

	switch (msg)
	{
		case WM_INITDIALOG:
		{
			autoruleui_inithash (hwnd, (PAUTORULE_EDIT_CONTEXT)lparam);
			break;
		}

		case WM_DESTROY:
		{
			MSG msg_hashed;

			// as the page "General" with its preview checks: no job posts here any more, results
			// that came too late are freed
			r_queuedlock_acquireexclusive (&lock_autoruleui_verify);

			RemovePropW (hwnd, AUTORULE_HASH_PROP);

			while (PeekMessageW (&msg_hashed, hwnd, WM_AUTORULE_HASHED, WM_AUTORULE_HASHED, PM_REMOVE | PM_QS_POSTMESSAGE))
			{
				if (msg_hashed.lParam)
					autoruleui_deletehashjob ((PAUTORULE_HASH_JOB)msg_hashed.lParam);
			}

			r_queuedlock_releaseexclusive (&lock_autoruleui_verify);

			autoruleui_destroypage (hwnd);

			break;
		}

		case WM_AUTORULE_HASHED:
		{
			if (!lparam)
				break;

			autoruleui_onhashed (r_wnd_getcontext (hwnd, SHORT_MAX), (PAUTORULE_HASH_JOB)lparam);

			break;
		}

		case WM_NOTIFY:
		{
			LPNMHDR nmlp = (LPNMHDR)lparam;

			if (nmlp->idFrom != IDC_AUTORULE_HASHES)
				break;

			context = r_wnd_getcontext (hwnd, SHORT_MAX);

			if (!context)
				break;

			switch (nmlp->code)
			{
				case LVN_ITEMCHANGED:
				{
					r_ctrl_enable (hwnd, IDC_AUTORULE_HASH_REMOVE, r_listview_getselectedcount (hwnd, IDC_AUTORULE_HASHES) > 0);
					break;
				}

				case LVN_GETINFOTIPW:
				{
					autoruleui_gethashtip (context, (LPNMLVGETINFOTIPW)lparam);
					break;
				}

				case LVN_KEYDOWN:
				{
					LPNMLVKEYDOWN lpnmlv = (LPNMLVKEYDOWN)lparam;

					if (lpnmlv->wVKey == VK_DELETE)
					{
						autoruleui_removehashes (context);
					}
					else if (lpnmlv->wVKey == 'C' && (GetKeyState (VK_CONTROL) < 0))
					{
						autoruleui_copyhashes (context);
					}

					break;
				}
			}

			break;
		}

		case WM_COMMAND:
		{
			INT ctrl_id = LOWORD (wparam);
			INT notify_code = HIWORD (wparam);

			if (notify_code != BN_CLICKED)
				break;

			context = r_wnd_getcontext (hwnd, SHORT_MAX);

			if (!context)
				break;

			if (ctrl_id == IDC_AUTORULE_HASH_ADD)
			{
				autoruleui_addhashfile (context);
			}
			else if (ctrl_id == IDC_AUTORULE_HASH_REMOVE)
			{
				autoruleui_removehashes (context);
			}

			break;
		}
	}

	return FALSE;
}

_Ret_maybenull_
static HWND autoruleui_createpage (
	_In_ HWND hwnd,
	_In_ INT dlg_id,
	_In_ DLGPROC dlg_proc,
	_In_ PAUTORULE_EDIT_CONTEXT context
)
{
	HWND hpage;

	hpage = r_wnd_createwindow (r_sys_getimagebase (), MAKEINTRESOURCE (dlg_id), hwnd, dlg_proc, context);

	if (!hpage)
		return NULL;

	r_tab_adjustchild (hwnd, IDC_TAB, hpage);

	BringWindowToTop (hpage);

	return hpage;
}

BOOLEAN autoruleui_createpages (
	_In_ HWND hwnd,
	_In_ PAUTORULE_EDIT_CONTEXT context
)
{
	context->hwnd = hwnd;

	autoruleui_setopenstep (L"pages of the app rule");

	context->hgeneral = autoruleui_createpage (hwnd, IDD_AUTORULE_GENERAL, &autoruleui_general_dlgproc, context);
	context->hpublisher = autoruleui_createpage (hwnd, IDD_AUTORULE_PUBLISHER, &autoruleui_publisher_dlgproc, context);
	context->hhash = autoruleui_createpage (hwnd, IDD_AUTORULE_HASH, &autoruleui_hash_dlgproc, context);

	if (!context->hgeneral || !context->hpublisher || !context->hhash)
		return FALSE;

	if (!context->rule && context->reference && r_ctrl_isbuttonchecked (context->hgeneral, IDC_AUTORULE_PATTERN_CHK))
	{
		PITEM_AUTORULE ptr_rule;
		PR_STRING pattern;

		pattern = autoruleui_getpattern (context->hgeneral);

		if (pattern)
		{
			ptr_rule = autorule_create (NULL, NULL, pattern, NULL, 0, 0, TRUE, FALSE, FALSE);

			if (ptr_rule->is_userwritable)
				r_ctrl_checkradio (context->hgeneral, IDC_AUTORULE_CHECK_NONE, IDC_AUTORULE_CHECK_HASH, context->publisher.subject ? IDC_AUTORULE_CHECK_SIGNATURE : IDC_AUTORULE_CHECK_HASH);

			r_obj_dereference (ptr_rule);
			r_obj_dereference (pattern);
		}
	}

	autoruleui_showpublisher (context);
	autoruleui_showhashes (context, SIZE_MAX);
	autoruleui_updatecontrols (context);

	autoruleui_prefillhash (context);

	if (context->hash_file && autoruleui_ishash (context))
		autoruleui_starthash (context, context->hash_file, TRUE);

	autoruleui_setsegments (context->hgeneral, context);

	autoruleui_setopenstep (L"files the app rule matches");

	autoruleui_check (context);

	autoruleui_setopenstep (L"editor window");

	return TRUE;
}

HWND autoruleui_getpage (
	_In_ PAUTORULE_EDIT_CONTEXT context,
	_In_ INT index
)
{
	if (index == AUTORULE_TAB_HASH)
		return context->hhash;

	if (index == AUTORULE_TAB_SIGNATURE)
		return context->hpublisher;

	return context->hgeneral;
}

VOID autoruleui_setanchors (
	_Inout_ PR_LAYOUT_MANAGER layout_manager,
	_In_ PAUTORULE_EDIT_CONTEXT context
)
{
	// never PR_LAYOUT_ANCHOR_ALL: it holds the DOCK bits as well and would lay a card over the whole
	// page as soon as the size changes, the controls under it then only drawn on hover
	r_layout_setwindowanchor (layout_manager, GetDlgItem (context->hgeneral, IDC_AUTORULE_TITLE_DESCRIPTION), PR_LAYOUT_ANCHOR_LEFT | PR_LAYOUT_ANCHOR_TOP | PR_LAYOUT_ANCHOR_RIGHT);
	r_layout_setwindowanchor (layout_manager, GetDlgItem (context->hgeneral, IDC_AUTORULE_NAME_HINT), PR_LAYOUT_ANCHOR_LEFT | PR_LAYOUT_ANCHOR_TOP);
	r_layout_setwindowanchor (layout_manager, GetDlgItem (context->hgeneral, IDC_AUTORULE_NAME), PR_LAYOUT_ANCHOR_LEFT | PR_LAYOUT_ANCHOR_TOP | PR_LAYOUT_ANCHOR_RIGHT);
	r_layout_setwindowanchor (layout_manager, GetDlgItem (context->hgeneral, IDC_AUTORULE_COMMENT_HINT), PR_LAYOUT_ANCHOR_LEFT | PR_LAYOUT_ANCHOR_TOP);
	r_layout_setwindowanchor (layout_manager, GetDlgItem (context->hgeneral, IDC_AUTORULE_COMMENT), PR_LAYOUT_ANCHOR_LEFT | PR_LAYOUT_ANCHOR_TOP | PR_LAYOUT_ANCHOR_RIGHT);
	r_layout_setwindowanchor (layout_manager, GetDlgItem (context->hgeneral, IDC_AUTORULE_TITLE_PATH), PR_LAYOUT_ANCHOR_LEFT | PR_LAYOUT_ANCHOR_TOP | PR_LAYOUT_ANCHOR_RIGHT);
	r_layout_setwindowanchor (layout_manager, GetDlgItem (context->hgeneral, IDC_AUTORULE_PATTERN_CHK), PR_LAYOUT_ANCHOR_LEFT | PR_LAYOUT_ANCHOR_TOP);
	r_layout_setwindowanchor (layout_manager, GetDlgItem (context->hgeneral, IDC_AUTORULE_PATTERN), PR_LAYOUT_ANCHOR_LEFT | PR_LAYOUT_ANCHOR_TOP | PR_LAYOUT_ANCHOR_RIGHT);
	r_layout_setwindowanchor (layout_manager, GetDlgItem (context->hgeneral, IDC_AUTORULE_BROWSE), PR_LAYOUT_ANCHOR_TOP | PR_LAYOUT_ANCHOR_RIGHT);
	r_layout_setwindowanchor (layout_manager, GetDlgItem (context->hgeneral, IDC_AUTORULE_SEGMENTS_HINT), PR_LAYOUT_ANCHOR_LEFT | PR_LAYOUT_ANCHOR_TOP | PR_LAYOUT_ANCHOR_RIGHT);
	r_layout_setwindowanchor (layout_manager, GetDlgItem (context->hgeneral, IDC_AUTORULE_SEGMENTS), PR_LAYOUT_ANCHOR_LEFT | PR_LAYOUT_ANCHOR_TOP | PR_LAYOUT_ANCHOR_RIGHT);
	r_layout_setwindowanchor (layout_manager, GetDlgItem (context->hgeneral, IDC_AUTORULE_WILDCARD_HINT), PR_LAYOUT_ANCHOR_LEFT | PR_LAYOUT_ANCHOR_TOP | PR_LAYOUT_ANCHOR_RIGHT);
	r_layout_setwindowanchor (layout_manager, GetDlgItem (context->hgeneral, IDC_AUTORULE_STATUS), PR_LAYOUT_ANCHOR_LEFT | PR_LAYOUT_ANCHOR_TOP | PR_LAYOUT_ANCHOR_RIGHT);
	r_layout_setwindowanchor (layout_manager, GetDlgItem (context->hgeneral, IDC_AUTORULE_MATCHES), PR_LAYOUT_ANCHOR_LEFT | PR_LAYOUT_ANCHOR_TOP | PR_LAYOUT_ANCHOR_RIGHT);
	r_layout_setwindowanchor (layout_manager, GetDlgItem (context->hgeneral, IDC_AUTORULE_TITLE_CHECK), PR_LAYOUT_ANCHOR_LEFT | PR_LAYOUT_ANCHOR_TOP | PR_LAYOUT_ANCHOR_RIGHT);
	r_layout_setwindowanchor (layout_manager, GetDlgItem (context->hgeneral, IDC_AUTORULE_CHECK_NONE), PR_LAYOUT_ANCHOR_LEFT | PR_LAYOUT_ANCHOR_TOP);
	r_layout_setwindowanchor (layout_manager, GetDlgItem (context->hgeneral, IDC_AUTORULE_CHECK_SIGNATURE), PR_LAYOUT_ANCHOR_LEFT | PR_LAYOUT_ANCHOR_TOP);
	r_layout_setwindowanchor (layout_manager, GetDlgItem (context->hgeneral, IDC_AUTORULE_CHECK_HASH), PR_LAYOUT_ANCHOR_LEFT | PR_LAYOUT_ANCHOR_TOP);
	r_layout_setwindowanchor (layout_manager, GetDlgItem (context->hgeneral, IDC_AUTORULE_CHECK_NOTE), PR_LAYOUT_ANCHOR_LEFT | PR_LAYOUT_ANCHOR_TOP | PR_LAYOUT_ANCHOR_RIGHT);
	r_layout_setwindowanchor (layout_manager, GetDlgItem (context->hgeneral, IDC_AUTORULE_TITLE_ACTION), PR_LAYOUT_ANCHOR_LEFT | PR_LAYOUT_ANCHOR_TOP | PR_LAYOUT_ANCHOR_RIGHT);
	r_layout_setwindowanchor (layout_manager, GetDlgItem (context->hgeneral, IDC_AUTORULE_ACTION_BLOCK), PR_LAYOUT_ANCHOR_LEFT | PR_LAYOUT_ANCHOR_TOP);
	r_layout_setwindowanchor (layout_manager, GetDlgItem (context->hgeneral, IDC_AUTORULE_ACTION_ALLOW), PR_LAYOUT_ANCHOR_LEFT | PR_LAYOUT_ANCHOR_TOP);
	r_layout_setwindowanchor (layout_manager, GetDlgItem (context->hgeneral, IDC_AUTORULE_LOCKDOWN_CHK), PR_LAYOUT_ANCHOR_LEFT | PR_LAYOUT_ANCHOR_TOP | PR_LAYOUT_ANCHOR_RIGHT);

	r_layout_setwindowanchor (layout_manager, GetDlgItem (context->hpublisher, IDC_AUTORULE_TITLE_PUBLISHER), PR_LAYOUT_ANCHOR_LEFT | PR_LAYOUT_ANCHOR_TOP | PR_LAYOUT_ANCHOR_RIGHT);
	r_layout_setwindowanchor (layout_manager, GetDlgItem (context->hpublisher, IDC_AUTORULE_REFERENCE), PR_LAYOUT_ANCHOR_TOP | PR_LAYOUT_ANCHOR_RIGHT);
	r_layout_setwindowanchor (layout_manager, GetDlgItem (context->hpublisher, IDC_AUTORULE_REFERENCE_PATH), PR_LAYOUT_ANCHOR_LEFT | PR_LAYOUT_ANCHOR_TOP | PR_LAYOUT_ANCHOR_RIGHT);
	r_layout_setwindowanchor (layout_manager, GetDlgItem (context->hpublisher, IDC_AUTORULE_SIGNATURE), PR_LAYOUT_ANCHOR_LEFT | PR_LAYOUT_ANCHOR_TOP | PR_LAYOUT_ANCHOR_RIGHT);
	r_layout_setwindowanchor (layout_manager, GetDlgItem (context->hpublisher, IDC_AUTORULE_TITLE_CONDITIONS), PR_LAYOUT_ANCHOR_LEFT | PR_LAYOUT_ANCHOR_TOP | PR_LAYOUT_ANCHOR_RIGHT);
	r_layout_setwindowanchor (layout_manager, GetDlgItem (context->hpublisher, IDC_AUTORULE_BINDING), PR_LAYOUT_ANCHOR_TOP | PR_LAYOUT_ANCHOR_RIGHT);
	r_layout_setwindowanchor (layout_manager, GetDlgItem (context->hpublisher, IDC_AUTORULE_LEVEL_HINT), PR_LAYOUT_ANCHOR_LEFT | PR_LAYOUT_ANCHOR_TOP | PR_LAYOUT_ANCHOR_RIGHT);
	r_layout_setwindowanchor (layout_manager, GetDlgItem (context->hpublisher, IDC_AUTORULE_LEVEL), PR_LAYOUT_ANCHOR_LEFT | PR_LAYOUT_ANCHOR_TOP);
	r_layout_setwindowanchor (layout_manager, GetDlgItem (context->hpublisher, IDC_AUTORULE_LEVEL_PUBLISHER), PR_LAYOUT_ANCHOR_LEFT | PR_LAYOUT_ANCHOR_TOP);
	r_layout_setwindowanchor (layout_manager, GetDlgItem (context->hpublisher, IDC_AUTORULE_LEVEL_PRODUCT), PR_LAYOUT_ANCHOR_LEFT | PR_LAYOUT_ANCHOR_TOP);
	r_layout_setwindowanchor (layout_manager, GetDlgItem (context->hpublisher, IDC_AUTORULE_LEVEL_FILENAME), PR_LAYOUT_ANCHOR_LEFT | PR_LAYOUT_ANCHOR_TOP);
	r_layout_setwindowanchor (layout_manager, GetDlgItem (context->hpublisher, IDC_AUTORULE_LEVEL_VERSION), PR_LAYOUT_ANCHOR_LEFT | PR_LAYOUT_ANCHOR_TOP);
	r_layout_setwindowanchor (layout_manager, GetDlgItem (context->hpublisher, IDC_AUTORULE_LEVEL_PUBLISHER_VALUE), PR_LAYOUT_ANCHOR_LEFT | PR_LAYOUT_ANCHOR_TOP | PR_LAYOUT_ANCHOR_RIGHT);
	r_layout_setwindowanchor (layout_manager, GetDlgItem (context->hpublisher, IDC_AUTORULE_LEVEL_PRODUCT_VALUE), PR_LAYOUT_ANCHOR_LEFT | PR_LAYOUT_ANCHOR_TOP | PR_LAYOUT_ANCHOR_RIGHT);
	r_layout_setwindowanchor (layout_manager, GetDlgItem (context->hpublisher, IDC_AUTORULE_LEVEL_FILENAME_VALUE), PR_LAYOUT_ANCHOR_LEFT | PR_LAYOUT_ANCHOR_TOP | PR_LAYOUT_ANCHOR_RIGHT);
	r_layout_setwindowanchor (layout_manager, GetDlgItem (context->hpublisher, IDC_AUTORULE_VERSION), PR_LAYOUT_ANCHOR_LEFT | PR_LAYOUT_ANCHOR_TOP);
	r_layout_setwindowanchor (layout_manager, GetDlgItem (context->hpublisher, IDC_AUTORULE_LEVEL_ORHIGHER), PR_LAYOUT_ANCHOR_LEFT | PR_LAYOUT_ANCHOR_TOP);
	r_layout_setwindowanchor (layout_manager, GetDlgItem (context->hpublisher, IDC_AUTORULE_LEVEL_NOTE), PR_LAYOUT_ANCHOR_LEFT | PR_LAYOUT_ANCHOR_TOP | PR_LAYOUT_ANCHOR_RIGHT);

	r_layout_setwindowanchor (layout_manager, GetDlgItem (context->hhash, IDC_AUTORULE_TITLE_HASH), PR_LAYOUT_ANCHOR_LEFT | PR_LAYOUT_ANCHOR_TOP | PR_LAYOUT_ANCHOR_RIGHT);
	r_layout_setwindowanchor (layout_manager, GetDlgItem (context->hhash, IDC_AUTORULE_HASH_HINT), PR_LAYOUT_ANCHOR_LEFT | PR_LAYOUT_ANCHOR_TOP | PR_LAYOUT_ANCHOR_RIGHT);
	r_layout_setwindowanchor (layout_manager, GetDlgItem (context->hhash, IDC_AUTORULE_HASHES), PR_LAYOUT_ANCHOR_LEFT | PR_LAYOUT_ANCHOR_TOP | PR_LAYOUT_ANCHOR_RIGHT);
	r_layout_setwindowanchor (layout_manager, GetDlgItem (context->hhash, IDC_AUTORULE_HASH_ADD), PR_LAYOUT_ANCHOR_LEFT | PR_LAYOUT_ANCHOR_TOP);
	r_layout_setwindowanchor (layout_manager, GetDlgItem (context->hhash, IDC_AUTORULE_HASH_REMOVE), PR_LAYOUT_ANCHOR_LEFT | PR_LAYOUT_ANCHOR_TOP);
	r_layout_setwindowanchor (layout_manager, GetDlgItem (context->hhash, IDC_AUTORULE_HASH_STATUS), PR_LAYOUT_ANCHOR_LEFT | PR_LAYOUT_ANCHOR_TOP | PR_LAYOUT_ANCHOR_RIGHT);
	r_layout_setwindowanchor (layout_manager, GetDlgItem (context->hhash, IDC_AUTORULE_HASH_NOTE), PR_LAYOUT_ANCHOR_LEFT | PR_LAYOUT_ANCHOR_TOP | PR_LAYOUT_ANCHOR_RIGHT);
}

VOID autoruleui_setshown (
	_In_ PAUTORULE_EDIT_CONTEXT context,
	_In_ BOOLEAN is_shown
)
{
	context->is_shown = is_shown;

	if (is_shown)
		autoruleui_settabstate (context);
}

BOOLEAN autoruleui_isenabled (
	_In_ PAUTORULE_EDIT_CONTEXT context
)
{
	return context->is_enabled;
}

PR_STRING autoruleui_getrulename (
	_In_ PAUTORULE_EDIT_CONTEXT context
)
{
	return (context->rule && !r_obj_isstringempty (context->rule->name)) ? context->rule->name : NULL;
}

_Ret_maybenull_
HWND autoruleui_getfocus (
	_In_ PAUTORULE_EDIT_CONTEXT context
)
{
	return GetDlgItem (context->hgeneral, (context->pattern && !context->rule) ? IDC_AUTORULE_PATTERN : IDC_AUTORULE_NAME);
}

VOID autoruleui_onenable (
	_In_ PAUTORULE_EDIT_CONTEXT context
)
{
	autoruleui_check (context);
}

VOID autoruleui_onsize (
	_In_ PAUTORULE_EDIT_CONTEXT context
)
{
	autoruleui_sizehashcolumns (context);

	if (!context->hgeneral)
		return;

	autoruleui_fitsegments (context->hgeneral, context);
	autoruleui_fitchecknote (context->hgeneral, context);
}

BOOLEAN autoruleui_savepages (
	_In_ PAUTORULE_EDIT_CONTEXT context
)
{
	autoruleui_finishreference (context);

	return autoruleui_save (context);
}

BOOLEAN autoruleui_askapply (
	_In_ HWND hwnd,
	_In_ PR_LIST files
)
{
	TASKDIALOG_BUTTON buttons[2] = {0};
	TASKDIALOGCONFIG tdc = {0};
	WCHAR count_string[16];
	PR_STRING title;
	PR_STRING content;
	PR_STRING paths;
	INT command_id = 0;
	BOOLEAN is_apply;

	if (!r_obj_getlistsize (files))
		return FALSE;

	if (r_obj_getlistsize (files) == 1)
	{
		title = r_obj_createstring (r_locale_getstring (IDS_AUTORULE_APPLY_TITLE_ONE));
	}
	else
	{
		r_str_fromulong (count_string, RTL_NUMBER_OF (count_string), (ULONG)r_obj_getlistsize (files));

		title = r_format_string (menus_getsafenameformat (r_locale_getstring (IDS_AUTORULE_APPLY_TITLE)), count_string);
	}

	paths = autoruleui_formatfiles (files);

	content = r_obj_concatstrings (3, paths->buffer, L"\r\n\r\n", r_locale_getstring (IDS_AUTORULE_APPLY_TEXT));

	buttons[0].nButtonID = IDYES;
	buttons[0].pszButtonText = r_locale_getstring (IDS_AUTORULE_APPLY_BTN);

	buttons[1].nButtonID = IDNO;
	buttons[1].pszButtonText = r_locale_getstring (IDS_AUTORULE_APPLY_LATER);

	tdc.cbSize = sizeof (tdc);
	tdc.dwFlags = TDF_ALLOW_DIALOG_CANCELLATION | TDF_SIZE_TO_CONTENT;
	tdc.hwndParent = hwnd;
	tdc.hInstance = r_sys_getimagebase ();
	tdc.pfCallback = &r_msg_callback;
	tdc.pszWindowTitle = r_app_getname ();
	tdc.pszMainIcon = MAKEINTRESOURCE (IDI_MAIN);
	tdc.pszMainInstruction = title->buffer;
	tdc.pszContent = content->buffer;
	tdc.pButtons = buttons;
	tdc.cButtons = RTL_NUMBER_OF (buttons);
	tdc.nDefaultButton = IDYES;
	tdc.cxWidth = taskdialog_fitwidth (&tdc);

	is_apply = SUCCEEDED (taskdialog_show (&tdc, &command_id, NULL)) && command_id == IDYES;

	r_obj_dereference (content);
	r_obj_dereference (paths);
	r_obj_dereference (title);

	return is_apply;
}

VOID autoruleui_ondecided (
	_In_ HWND hwnd,
	_In_ LPARAM lparam
)
{
	PAUTORULE_DECISION decision;
	PAUTORULE_JOB job;
	PR_LIST files;
	BOOLEAN is_apply = TRUE;

	job = (PAUTORULE_JOB)lparam;

	if (!job)
		return;

	if (job->trigger == AUTORULE_TRIGGER_APPLY && !job->is_asked)
	{
		job->is_asked = TRUE;

		files = r_obj_createlist (0x10, &r_obj_dereference);

		for (ULONG_PTR i = 0; i < r_obj_getarraysize (job->decisions); i++)
		{
			decision = (PAUTORULE_DECISION)r_obj_getarrayitem (job->decisions, i);

			if (decision && decision->match.rule && autorule_isopenfile (decision->path) && autorule_iscurrentrule (decision->match.rule))
				r_obj_addlistitem (files, r_obj_reference (decision->path), NULL);
		}

		is_apply = r_obj_getlistsize (files) && autoruleui_askapply (hwnd, files);

		r_obj_dereference (files);
	}

	if (is_apply)
	{
		// the rows of new entries come through their WM_MODEL_APPS, which the chunk below posted
		autorule_applydecisions (job);

		if (job->next < r_obj_getarraysize (job->decisions) && PostMessageW (hwnd, WM_AUTORULE_DECIDED, 0, (LPARAM)job))
			return;
	}

	autorule_flushnotice (&job->notice);

	if (job->decided)
	{
		listview_updateby_id (hwnd, DATA_LISTVIEW_CURRENT, PR_UPDATE_TYPE | PR_UPDATE_FORCE);

		if (job->trigger == AUTORULE_TRIGGER_APPLY)
		{
			rulesfile_save (hwnd);
		}
		else
		{
			rulesfile_save_queue (hwnd);
		}

		r_listview_redraw (hwnd, userrules_getpathlist ());
	}

	// autorule_onappadded leaves the trusted tab of the startup scan to here
	if (job->is_trusted && job->trigger == AUTORULE_TRIGGER_STARTUP)
		tabs_updatetrusted (hwnd);

	autorule_deletejob (job);
}

_Ret_maybenull_
static PR_STRING autoruleui_getruleentry (
	_In_ ULONG rule_id
)
{
	PITEM_APP ptr_app = NULL;
	PR_STRING path = NULL;
	ULONG_PTR enum_key = 0;

	r_queuedlock_acquireshared (&lock_apps);

	while (r_obj_enumhashtablepointer (g_apps_table, (PVOID_PTR)&ptr_app, NULL, &enum_key))
	{
		if (ptr_app->autorule_id == rule_id && ptr_app->type == DATA_APP_REGULAR && !r_obj_isstringempty (ptr_app->original_path))
		{
			path = r_obj_reference (ptr_app->original_path);
			break;
		}
	}

	r_queuedlock_releaseshared (&lock_apps);

	return path;
}

// 0: none (ui thread only)
static ULONG s_autoruleui_newversion_hash = 0;

#define AUTORULE_REFERENCE_SLOW_MS 2000

static VOID autoruleui_applynewversion (
	_Inout_ PAUTORULE_EDIT_CONTEXT context,
	_In_ PITEM_APP ptr_app
)
{
	PITEM_APP ptr_old;
	PR_STRING old_path;
	PR_STRING pattern;
	ULONG old_hash;

	old_hash = (ULONG)_InterlockedCompareExchange (&ptr_app->newversion_hash, 0, 0);

	if (!old_hash || !context->pattern)
		return;

	ptr_old = rulesfile_getappitem (old_hash);

	if (!ptr_old)
		return;

	if (!r_obj_isstringempty (ptr_old->original_path))
	{
		old_path = autoruleui_unexpandpath (ptr_old->original_path);

		pattern = autorule_getversionpattern (&context->pattern->sr, &old_path->sr);

		if (pattern)
		{
			r_obj_movereference ((PVOID_PTR)&context->pattern, pattern);

			context->is_publisher = !!_InterlockedCompareExchange (&ptr_app->is_newversionpublisher, 0, 0);
		}

		r_obj_dereference (old_path);
	}

	r_obj_dereference (ptr_old);
}

static VOID autoruleui_applyruleupdate (
	_Inout_ PAUTORULE_EDIT_CONTEXT context,
	_In_ PITEM_AUTORULE ptr_rule,
	_In_ PITEM_APP ptr_app,
	_Inout_ PR_STRING_PTR chain_path
)
{
	PR_STRING pattern;

	if ((ULONG)_InterlockedCompareExchange (&ptr_app->newversion_rule, 0, 0) != ptr_rule->rule_id || r_obj_isstringempty (ptr_app->original_path))
		return;

	pattern = autorule_getextendedpattern (ptr_rule, ptr_app->original_path);

	if (pattern)
		r_obj_movereference ((PVOID_PTR)&context->pattern, pattern);

	if (ptr_rule->path_pattern_exp)
		r_obj_movereference ((PVOID_PTR)chain_path, autoruleui_unexpandpath (ptr_app->original_path));

	if (!_InterlockedCompareExchange (&ptr_app->is_newversionfile, 0, 0))
		return;

	if (ptr_rule->is_hash)
	{
		r_obj_movereference ((PVOID_PTR)&context->hash_file, r_obj_reference (ptr_app->original_path));
	}
	else if (ptr_rule->is_publisher)
	{
		r_obj_movereference ((PVOID_PTR)&context->reference, r_obj_reference (ptr_app->original_path));

		context->is_storedvalues = FALSE;
		context->is_referencemissing = FALSE;
	}
}

_Ret_maybenull_
PAUTORULE_EDIT_CONTEXT autoruleui_createcontext (
	_In_opt_ PITEM_AUTORULE ptr_rule,
	_In_ ULONG app_hash
)
{
	PAUTORULE_EDIT_CONTEXT context;
	PITEM_APP ptr_app;
	PR_STRING chain_path = NULL;
	PR_STRING expanded = NULL;
	PR_STRING found = NULL;
	PR_LIST files;

	context = r_mem_allocate (sizeof (AUTORULE_EDIT_CONTEXT));

	context->files = r_obj_createlist (0x10, &r_obj_dereference);
	context->checked_files = r_obj_createarray (sizeof (AUTORULE_EDIT_FILE), 0x08, NULL);
	context->hashed_files = r_obj_createarray (sizeof (AUTORULE_EDIT_FILE), 0x08, NULL);
	context->hashes = autorule_createhashes ();
	context->focused_link = INT_ERROR;
	context->is_enabled = TRUE;
	context->is_pattern = TRUE;

	if (ptr_rule)
	{
		context->rule = r_obj_reference (ptr_rule);

		context->name = r_obj_reference (ptr_rule->name);

		if (ptr_rule->path_pattern)
			context->pattern = r_obj_reference (ptr_rule->path_pattern);

		if (ptr_rule->comment)
			context->comment = r_obj_reference (ptr_rule->comment);

		context->is_block = !!ptr_rule->is_block;
		context->is_enabled = !!ptr_rule->is_enabled;
		context->is_lockdownallowed = !!ptr_rule->is_lockdownallowed;

		context->is_pattern = (ptr_rule->path_pattern != NULL);
		context->is_publisher = !!ptr_rule->is_publisher;
		context->is_hashcheck = !!ptr_rule->is_hash;
		context->binding = ptr_rule->binding;

		autorule_copypublisher (&context->publisher, &ptr_rule->publisher);

		if (ptr_rule->hash_entries)
		{
			PAUTORULE_HASHENTRY entry;

			for (ULONG_PTR i = 0; i < r_obj_getarraysize (ptr_rule->hash_entries); i++)
			{
				entry = (PAUTORULE_HASHENTRY)r_obj_getarrayitem (ptr_rule->hash_entries, i);

				if (entry && entry->hash)
					autorule_addhash (context->hashes, entry->hash, entry->file_name, entry->file_version);
			}
		}
		else if (autorule_needshashrepair (ptr_rule))
		{
			context->hash_repair_hint = ptr_rule->publisher.hashes ? IDS_AUTORULE_HASH_DAMAGED : IDS_AUTORULE_HASH_EMPTY;
		}

		if (ptr_rule->path_pattern_exp)
		{
			files = r_obj_createlist (0x10, &r_obj_dereference);

			autorule_findfiles (ptr_rule, files, NULL);

			if (r_obj_getlistsize (files) && r_obj_getlistitem (files, 0))
				found = r_obj_reference (r_obj_getlistitem (files, 0));

			r_obj_dereference (files);
		}

		if (!found)
			found = autoruleui_getruleentry (ptr_rule->rule_id);

		if (found && ptr_rule->path_pattern_exp)
			chain_path = autoruleui_unexpandpath (found);

		if (ptr_rule->is_publisher)
		{
			context->is_storedvalues = TRUE;

			if (!r_obj_isstringempty (ptr_rule->publisher.reference) && autorule_expandvariables (&ptr_rule->publisher.reference->sr, &expanded))
			{
				context->reference = expanded;
				context->is_referencemissing = !r_fs_exists (&expanded->sr);
			}
		}
		else if (found)
		{
			context->reference = r_obj_reference (found);
		}

		if (found)
			r_obj_dereference (found);

		if (s_autoruleui_newversion_hash)
		{
			ptr_app = rulesfile_getappitem (s_autoruleui_newversion_hash);

			if (ptr_app)
			{
				autoruleui_applyruleupdate (context, ptr_rule, ptr_app, &chain_path);

				r_obj_dereference (ptr_app);
			}
		}
	}
	else if (app_hash)
	{
		autoruleui_setopenstep (L"app entry of the new rule");

		ptr_app = rulesfile_getappitem (app_hash);

		if (ptr_app)
		{
			if (!r_obj_isstringempty (ptr_app->original_path))
			{
				context->reference = r_obj_reference (ptr_app->original_path);

				chain_path = autoruleui_unexpandpath (ptr_app->original_path);

				context->pattern = r_obj_reference (chain_path);

				if (app_hash == s_autoruleui_newversion_hash)
					autoruleui_applynewversion (context, ptr_app);
			}

			context->name = appinfo_getdisplayname (ptr_app);

			// a blocked app (no notification any more) gets a block rule, anything else allow
			context->is_block = !ptr_app->is_enabled && ptr_app->is_silent;

			r_obj_dereference (ptr_app);
		}
	}

	if (chain_path)
	{
		context->segments = autoruleui_splitpath (&chain_path->sr);

		r_obj_dereference (chain_path);
	}

	if (context->reference && !context->is_storedvalues)
	{
		autoruleui_setopenstep (L"signature check of the reference");

		verify_file_forrule (&context->reference->sr, r_config_getboolean (CFG_OCSP_ENABLED, FALSE, NULL), &context->reference_signature);

		// without "Check certificate revocation via OCSP" the check reads the windows cache only
		// and should be fast; a slow one goes to the error log with its time
		if (context->reference_signature.elapsed_ms > AUTORULE_REFERENCE_SLOW_MS)
			r_log_v (LOG_LEVEL_WARNING, NULL, L"app_autoruleui_open", context->reference_signature.status, L"signature check of the reference took %lu ms: %s", context->reference_signature.elapsed_ms, context->reference->buffer);

		if (context->reference_signature.status == ERROR_SUCCESS)
			autoruleui_setpublisher (context, &context->reference_signature);
	}

	autoruleui_setopenstep (L"editor window");

	if (ptr_rule && ptr_rule->is_publisher)
	{
		context->level = autoruleui_getrulelevel (ptr_rule, autoruleui_getlevels (context), &context->is_levelnote);
	}
	else
	{
		context->level = autoruleui_getdefaultlevel (autoruleui_getlevels (context));
	}

	autoruleui_levelslider_register ();

	return context;
}

VOID autoruleui_destroycontext (
	_In_ HWND hwnd,
	_In_ _Frees_ptr_ PAUTORULE_EDIT_CONTEXT context,
	_In_ BOOLEAN is_saved
)
{
	PITEM_AUTORULE ptr_rule;
	ULONG open_rule_id;

	if (is_saved && context->result)
	{
		if (context->rule)
		{
			autorule_replace (context->result);
		}
		else
		{
			autorule_add (context->result);
		}

		rulesfile_save (hwnd);

		autoruleui_refresh (hwnd, context->result->rule_id);

		if (!context->rule)
			userrules_settarget (hwnd, IDC_AUTORULES);

		autorule_queueapply (context->result);
	}

	if (context->result)
		r_obj_dereference (context->result);

	if (context->segments)
		r_obj_dereference (context->segments);

	if (context->reference)
		r_obj_dereference (context->reference);

	autorule_deletesignature (&context->reference_signature);
	autorule_deletepublisher (&context->publisher);

	if (context->version_text)
		r_obj_dereference (context->version_text);

	autoruleui_deletefiles (context);

	if (context->hashes)
		r_obj_dereference (context->hashes);

	if (context->comment)
		r_obj_dereference (context->comment);

	if (context->pattern)
		r_obj_dereference (context->pattern);

	if (context->name)
		r_obj_dereference (context->name);

	if (context->rule)
		r_obj_dereference (context->rule);

	if (context->hash_file)
		r_obj_dereference (context->hash_file);

	r_obj_dereference (context->files);

	open_rule_id = context->open_rule_id;

	r_mem_free (context);

	// "Open existing rule" of the question about a rule like it: its editor, now that this frame
	// is gone (one editor at a time)
	if (open_rule_id)
	{
		ptr_rule = autorule_getbyid (open_rule_id);

		if (ptr_rule)
		{
			editor_editautorule (hwnd, ptr_rule, FALSE);

			r_obj_dereference (ptr_rule);
		}
	}
}

VOID autoruleui_editselected (
	_In_ HWND hwnd,
	_In_ INT listview_id
)
{
	PITEM_AUTORULE ptr_rule;
	INT item_id;

	item_id = r_listview_getnextselected (hwnd, listview_id, INT_ERROR);

	if (item_id == INT_ERROR)
		return;

	ptr_rule = autorule_getbyid (autoruleui_getrowid (hwnd, listview_id, item_id));

	if (!ptr_rule)
		return;

	editor_editautorule (hwnd, ptr_rule, FALSE);

	r_obj_dereference (ptr_rule);
}

typedef struct AUTORULE_OPEN_WATCH
{
	HANDLE hdone;
	HWND hmain;
	ULONG64 start_time; // tick count of the request
	volatile LONG refs; // the ui thread and the watch thread
} AUTORULE_OPEN_WATCH, *PAUTORULE_OPEN_WATCH;

#define AUTORULE_OPEN_WATCH_FIRST 5000
#define AUTORULE_OPEN_WATCH_LAST 60000

// the step the last opening of the editor reached, a string literal (any thread reads it)
static LPCWSTR volatile s_autoruleui_open_step = NULL;

VOID autoruleui_setopenstep (
	_In_ LPCWSTR step
)
{
	_InterlockedExchangePointer ((volatile PVOID_PTR)&s_autoruleui_open_step, (PVOID)step);
}

static VOID autoruleui_releasewatch (
	_In_ PAUTORULE_OPEN_WATCH watch
)
{
	if (_InterlockedDecrement (&watch->refs))
		return;

	NtClose (watch->hdone);

	r_mem_free (watch);
}

static NTSTATUS NTAPI autoruleui_watchthread (
	_In_ PVOID arglist
)
{
	PAUTORULE_OPEN_WATCH watch;
	DWORD_PTR result;
	ULONG64 deadline;
	ULONG64 elapsed;
	LPCWSTR step;

	watch = (PAUTORULE_OPEN_WATCH)arglist;

	for (ULONG i = 0; i < 2; i++)
	{
		deadline = i ? AUTORULE_OPEN_WATCH_LAST : AUTORULE_OPEN_WATCH_FIRST;
		elapsed = GetTickCount64 () - watch->start_time;

		if (r_sys_waitforsingleobject (watch->hdone, (elapsed < deadline) ? (ULONG)(deadline - elapsed) : 0) == STATUS_WAIT_0)
			break;

		// a sent message runs in the modal loop of the editor as well
		if (SendMessageTimeoutW (watch->hmain, WM_NULL, 0, 0, SMTO_NORMAL, 1000, &result))
			break;

		step = (LPCWSTR)_InterlockedCompareExchangePointer ((volatile PVOID_PTR)&s_autoruleui_open_step, NULL, NULL);

		r_log_v (
			LOG_LEVEL_WARNING,
			NULL,
			L"app_autoruleui_open",
			0,
			L"the ui thread does not answer %" TEXT (PR_ULONG64) L" ms after the editor was asked for, step: %s",
			GetTickCount64 () - watch->start_time,
			step ? step : L"-"
		);
	}

	autoruleui_releasewatch (watch);

	return STATUS_SUCCESS;
}

static VOID autoruleui_newrulewatched (
	_In_ HWND hwnd,
	_In_ ULONG app_hash
)
{
	PAUTORULE_OPEN_WATCH watch;
	NTSTATUS status;

	autoruleui_setopenstep (L"editor asked for");

	watch = r_mem_allocate (sizeof (AUTORULE_OPEN_WATCH));

	watch->hmain = hwnd;
	watch->start_time = GetTickCount64 ();
	watch->refs = 2;

	status = NtCreateEvent (&watch->hdone, EVENT_ALL_ACCESS, NULL, NotificationEvent, FALSE);

	if (NT_SUCCESS (status))
		status = r_sys_createthread (NULL, NtCurrentProcess (), &autoruleui_watchthread, watch, NULL, L"EditorWatch");

	if (!NT_SUCCESS (status))
	{
		if (watch->hdone)
			NtClose (watch->hdone);

		r_mem_free (watch);

		watch = NULL;
	}

	editor_newrule (hwnd, NULL, app_hash, TRUE);

	if (watch)
	{
		NtSetEvent (watch->hdone, NULL);

		autoruleui_releasewatch (watch);
	}
}

VOID autoruleui_add (
	_In_ HWND hwnd,
	_In_ ULONG app_hash
)
{
	autoruleui_newrulewatched (hwnd, app_hash);
}

VOID autoruleui_addnewversion (
	_In_ HWND hwnd,
	_In_ ULONG app_hash
)
{
	PITEM_AUTORULE ptr_rule = NULL;
	PITEM_APP ptr_app;

	ptr_app = rulesfile_getappitem (app_hash);

	if (ptr_app)
	{
		ptr_rule = autorule_getbyid ((ULONG)_InterlockedCompareExchange (&ptr_app->newversion_rule, 0, 0));

		r_obj_dereference (ptr_app);
	}

	// read by autoruleui_createcontext, which the editor calls before its window opens
	s_autoruleui_newversion_hash = app_hash;

	if (ptr_rule)
	{
		editor_editautorule (hwnd, ptr_rule, FALSE);

		r_obj_dereference (ptr_rule);
	}
	else
	{
		autoruleui_newrulewatched (hwnd, app_hash);
	}

	s_autoruleui_newversion_hash = 0;
}

BOOLEAN autoruleui_iscreatable (
	_In_ ULONG app_hash
)
{
	PITEM_APP ptr_app;
	BOOLEAN is_creatable;

	ptr_app = rulesfile_getappitem (app_hash);

	if (!ptr_app)
		return FALSE;

	is_creatable = (ptr_app->type == DATA_APP_REGULAR) && !r_obj_isstringempty (ptr_app->original_path);

	r_obj_dereference (ptr_app);

	return is_creatable;
}

VOID autoruleui_createfromselection (
	_In_ HWND hwnd
)
{
	ULONG app_hash;
	INT item_id;

	item_id = r_listview_getnextselected (hwnd, IDC_APPS_PROGRAM, INT_ERROR);

	if (item_id == INT_ERROR)
		return;

	app_hash = (ULONG)listview_getitemcontext (hwnd, IDC_APPS_PROGRAM, item_id);

	if (!autoruleui_iscreatable (app_hash))
		return;

	autoruleui_add (hwnd, app_hash);
}
