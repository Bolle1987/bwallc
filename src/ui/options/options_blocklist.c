// Copyright (c) 2027 Bolle - https://github.com/Bolle1987
// simplewall: Copyright (c) 2016-2026 Henry++

#include "lib/routine.h"
#include "ui/options/options_blocklist.h"
#include "res/resource.h"
#include "app/app_frame.h"
#include "app/messagebox.h"
#include "app/messages.h"
#include "core/blocklist.h"
#include "core/config_keys.h"
#include "core/events.h"
#include "core/model.h"
#include "ui/editor/editor.h"
#include "ui/help.h"
#include "ui/listview.h"
#include "ui/mainwnd.h"
#include "ui/menus.h"
#include "ui/options/options.h"
#include "ui/theme/theme.h"

// NULL while the options window is closed
HWND hwnd_blocklist_page = NULL;

VOID options_blocklist_copyselected (
	_In_ HWND hwnd
)
{
	R_STRINGBUILDER sb;
	PR_STRING string;
	INT item_id = INT_ERROR;

	r_obj_initializestringbuilder (&sb, 0x100);

	// LV_COLUMN_BLOCKLISTSOURCES_URL
	while ((item_id = r_listview_getnextselected (hwnd, IDC_BLOCKLISTSOURCES, item_id)) != INT_ERROR)
	{
		string = r_listview_getitemtext (hwnd, IDC_BLOCKLISTSOURCES, item_id, 2);

		if (string)
		{
			r_obj_appendstringbuilder2 (&sb, &string->sr);
			r_obj_appendstringbuilder (&sb, SZ_CRLF);

			r_obj_dereference (string);
		}
	}

	string = r_obj_finalstringbuilder (&sb);

	r_str_trimstring2 (&string->sr, DIVIDER_TRIM, 0);

	if (!r_obj_isstringempty2 (string))
		r_clipboard_set (hwnd, &string->sr);

	r_obj_deletestringbuilder (&sb);
}

// TRUE for a source switched on without a rule yet; the caller starts one download for all of
// them, since the update takes its snapshot of the enabled sources when it starts
BOOLEAN options_blocklist_switchsource (
	_In_ PBLOCKLIST_SOURCE source,
	_In_ BOOLEAN is_enabled
)
{
	PITEM_RULE ptr_rule;
	ULONG_PTR rule_idx;
	HWND hmain;
	BOOLEAN is_fetch = FALSE;

	blocklist_setsourceenabled (&source->code->sr, is_enabled);

	hmain = app_frame_gethwnd ();

	if (!hmain)
		return FALSE;

	ptr_rule = blocklist_getsourcerule (&source->code->sr, &rule_idx);

	if (ptr_rule)
	{
		mainwnd_setruleenabled (hmain, IDC_RULES_BLOCKLIST, listview_finditem (hmain, IDC_RULES_BLOCKLIST, rule_idx), ptr_rule, is_enabled);

		r_obj_dereference (ptr_rule);
	}
	else
	{
		is_fetch = is_enabled;
	}

	listview_resetemptytext (hmain, IDC_RULES_BLOCKLIST);

	return is_fetch;
}

VOID options_blocklist_fetch (
	_In_ HWND hwnd
)
{
	blocklist_updateasync ();

	editor_enablebuttonicon (hwnd, IDC_BLOCKLISTSOURCES_UPDATENOW, IDP_UPDATE, IDP_UPDATE_GREY, FALSE);
}

// a row's lParam is the index into blocklist_getsources (options_blocklist_getsource)
static VOID options_blocklist_fill (
	_In_ HWND hwnd
)
{
	PBLOCKLIST_SOURCE source;
	PR_STRING date_string, copy_path;
	PR_LIST sources;
	WCHAR count_string[128];
	LONG64 last_success = 0;
	INT item_id;

	// the checkboxes set below must not reach the LVN_ITEMCHANGED handler, which would switch
	// the source's rule along with them
	listview_lock (hwnd, IDC_BLOCKLISTSOURCES);

	r_listview_deleteallitems (hwnd, IDC_BLOCKLISTSOURCES);

	sources = blocklist_getsources ();

	if (!sources)
	{
		listview_unlock (hwnd, IDC_BLOCKLISTSOURCES);
		return;
	}

	for (ULONG_PTR i = 0; i < r_obj_getlistsize (sources); i++)
	{
		source = r_obj_getlistitem (sources, i);

		if (!source)
			continue;

		item_id = r_listview_additem (hwnd, IDC_BLOCKLISTSOURCES, (INT)i, source->name->buffer, I_DEFAULT, source->is_custom ? BLOCKLISTSOURCES_GROUP_CUSTOM : BLOCKLISTSOURCES_GROUP_BUILTIN, (LPARAM)i);

		r_listview_setitemcheck (hwnd, IDC_BLOCKLISTSOURCES, item_id, source->is_enabled);

		if (source->is_enabled && source->last_success > last_success)
			last_success = source->last_success;

		if (source->truncated_count > 0)
		{
			r_str_printf (count_string, RTL_NUMBER_OF (count_string), L"%ld (%s: %ld)", source->rule_count, r_locale_getstring (IDS_BLOCKLISTSOURCES_TRUNCATED), source->truncated_count);
		}
		else if (source->rule_count == 0 && (source->last_success > 0 || source->skipped_count > 0))
		{
			r_str_printf (count_string, RTL_NUMBER_OF (count_string), L"0 (%s)", r_locale_getstring (IDS_BLOCKLISTSOURCES_NOADDRESS));
		}
		else
		{
			r_str_fromlong (count_string, RTL_NUMBER_OF (count_string), source->rule_count);
		}

		r_listview_setitem (hwnd, IDC_BLOCKLISTSOURCES, item_id, 1, count_string, I_DEFAULT, I_DEFAULT, I_DEFAULT);

		// a local file: the copy bwall classic reads, not the original it was taken from
		copy_path = source->is_local ? blocklist_getsourcepath (source->code->buffer) : NULL;

		if (copy_path)
		{
			r_listview_setitem (hwnd, IDC_BLOCKLISTSOURCES, item_id, 2, copy_path->buffer, I_DEFAULT, I_DEFAULT, I_DEFAULT);

			r_obj_dereference (copy_path);
		}
		else
		{
			r_listview_setitem (hwnd, IDC_BLOCKLISTSOURCES, item_id, 2, source->url->buffer, I_DEFAULT, I_DEFAULT, I_DEFAULT);
		}
	}

	date_string = last_success ? r_format_unixtime (last_success, FDTF_SHORTDATE | FDTF_SHORTTIME) : NULL;

	r_ctrl_setstringformat (hwnd, IDC_BLOCKLISTSOURCES_STATUS, r_locale_getformat (IDS_BLOCKLISTSOURCES_LASTUPDATE, L"Last update: %s"), date_string ? date_string->buffer : r_locale_getstring (IDS_BLOCKLISTSOURCES_NEVER));

	if (date_string)
		r_obj_dereference (date_string);

	r_obj_dereference (sources);

	options_listsort_apply (hwnd, &blocklist_sort);

	listview_unlock (hwnd, IDC_BLOCKLISTSOURCES);

	// sizes the columns (options.c options_resizecolumns)
	r_wnd_sendmessage (hwnd, 0, WM_SIZE, 0, 0);

	editor_enablebuttonicon (hwnd, IDC_BLOCKLISTSOURCES_REMOVE, IDP_BLOCK, IDP_BLOCK_GREY, FALSE);
}

// the caller dereferences the returned object
_Ret_maybenull_
PBLOCKLIST_SOURCE options_blocklist_getsource (
	_In_ LPARAM index
)
{
	PBLOCKLIST_SOURCE source = NULL;
	PR_LIST sources;

	sources = blocklist_getsources ();

	if (!sources)
		return NULL;

	if ((ULONG_PTR)index < r_obj_getlistsize (sources))
	{
		source = r_obj_getlistitem (sources, (ULONG_PTR)index);

		if (source)
			r_obj_reference (source);
	}

	r_obj_dereference (sources);

	return source;
}

VOID options_blocklist_refresh (
	VOID
)
{
	if (!hwnd_blocklist_page || !IsWindow (hwnd_blocklist_page))
		return;

	options_blocklist_fill (hwnd_blocklist_page);

	editor_enablebuttonicon (hwnd_blocklist_page, IDC_BLOCKLISTSOURCES_UPDATENOW, IDP_UPDATE, IDP_UPDATE_GREY, !blocklist_isupdating ());
}

VOID options_blocklist_init (
	_In_ HWND hwnd
)
{
	LONG update_interval;

	hwnd_blocklist_page = hwnd;

	r_listview_setstyle (hwnd, IDC_BLOCKLISTSOURCES, LVS_EX_DOUBLEBUFFER | LVS_EX_FULLROWSELECT | LVS_EX_LABELTIP | LVS_EX_CHECKBOXES, TRUE);

	r_listview_deleteallcolumns (hwnd, IDC_BLOCKLISTSOURCES);

	r_listview_addcolumn (hwnd, IDC_BLOCKLISTSOURCES, LV_COLUMN_BLOCKLISTSOURCES_NAME, r_locale_getstring (IDS_BLOCKLISTSOURCES_COLUMN_NAME), 118, LVCFMT_LEFT);
	r_listview_addcolumn (hwnd, IDC_BLOCKLISTSOURCES, LV_COLUMN_BLOCKLISTSOURCES_COUNT, r_locale_getstring (IDS_BLOCKLISTSOURCES_COLUMN_COUNT), 50, LVCFMT_RIGHT | LVCFMT_FIXED_WIDTH);
	r_listview_addcolumn (hwnd, IDC_BLOCKLISTSOURCES, LV_COLUMN_BLOCKLISTSOURCES_URL, r_locale_getstring (IDS_BLOCKLISTSOURCES_COLUMN_URL), 110, LVCFMT_LEFT);

	// on screen the source stands between the name and the rule count, so its right border can
	// always be dragged back
	{
		INT order[] = {LV_COLUMN_BLOCKLISTSOURCES_NAME, LV_COLUMN_BLOCKLISTSOURCES_URL, LV_COLUMN_BLOCKLISTSOURCES_COUNT};

		r_wnd_sendmessage (hwnd, IDC_BLOCKLISTSOURCES, LVM_SETCOLUMNORDERARRAY, RTL_NUMBER_OF (order), (LPARAM)order);
	}

	r_listview_addgroup (hwnd, IDC_BLOCKLISTSOURCES, BLOCKLISTSOURCES_GROUP_BUILTIN, r_locale_getstring (IDS_BLOCKLISTSOURCES_GROUP_BUILTIN), 0, LVGS_COLLAPSIBLE, LVGS_COLLAPSIBLE);
	r_listview_addgroup (hwnd, IDC_BLOCKLISTSOURCES, BLOCKLISTSOURCES_GROUP_CUSTOM, r_locale_getstring (IDS_BLOCKLISTSOURCES_GROUP_CUSTOM), 0, LVGS_COLLAPSIBLE, LVGS_COLLAPSIBLE);

	options_blocklist_fill (hwnd);

	r_wnd_sendmessage (hwnd, IDC_BLOCKLISTUPDATEINTERVAL, CB_RESETCONTENT, 0, 0); // "Reset all" runs this again

	r_combobox_insertitem (hwnd, IDC_BLOCKLISTUPDATEINTERVAL, 0, r_locale_getstring (IDS_BLOCKLISTUPDATEINTERVAL_MANUAL), (LPARAM)0);
	r_combobox_insertitem (hwnd, IDC_BLOCKLISTUPDATEINTERVAL, 1, r_locale_getstring (IDS_BLOCKLISTUPDATEINTERVAL_STARTUP), (LPARAM)1);
	r_combobox_insertitem (hwnd, IDC_BLOCKLISTUPDATEINTERVAL, 2, r_locale_getstring (IDS_BLOCKLISTUPDATEINTERVAL_DAILY), (LPARAM)2);
	r_combobox_insertitem (hwnd, IDC_BLOCKLISTUPDATEINTERVAL, 3, r_locale_getstring (IDS_BLOCKLISTUPDATEINTERVAL_WEEKLY), (LPARAM)3);

	update_interval = r_calc_clamp (r_config_getlong (CFG_BLOCKLIST_UPDATE_INTERVAL, 0, NULL), 0, 3);

	r_combobox_setcurrentitembylparam (hwnd, IDC_BLOCKLISTUPDATEINTERVAL, (LPARAM)update_interval);

	if (r_combobox_getcurrentitem (hwnd, IDC_BLOCKLISTUPDATEINTERVAL) == CB_ERR)
		r_combobox_setcurrentitem (hwnd, IDC_BLOCKLISTUPDATEINTERVAL, 0); // default: manual

	editor_enablebuttonicon (hwnd, IDC_BLOCKLISTSOURCES_UPDATENOW, IDP_UPDATE, IDP_UPDATE_GREY, !blocklist_isupdating ());

	// once per page, a reset runs this again
	if (!SendDlgItemMessageW (hwnd, IDC_BLOCKLISTSOURCES_ADD, BM_GETIMAGE, IMAGE_ICON, 0))
	{
		HWND htip;

		editor_setbuttonicon (hwnd, IDC_BLOCKLISTSOURCES_ADD, IDP_ADD, IDP_ADD_GREY);
		editor_setbuttonicon (hwnd, IDC_BLOCKLISTSOURCES_OPENFOLDER, IDP_FOLDER_GO, IDP_FOLDER_GO_GREY);

		htip = r_ctrl_createtip (hwnd);

		if (htip)
		{
			r_ctrl_settiptext (htip, hwnd, IDC_BLOCKLISTSOURCES_ADD, LPSTR_TEXTCALLBACK);
			r_ctrl_settiptext (htip, hwnd, IDC_BLOCKLISTSOURCES_REMOVE, LPSTR_TEXTCALLBACK);
			r_ctrl_settiptext (htip, hwnd, IDC_BLOCKLISTSOURCES_OPENFOLDER, LPSTR_TEXTCALLBACK);
			r_ctrl_settiptext (htip, hwnd, IDC_BLOCKLISTSOURCES_UPDATENOW, LPSTR_TEXTCALLBACK);
		}
	}

	// switching to this page (options_frame.c TVN_SELCHANGING) only moves and shows it, without
	// a resize that would size the columns
	r_wnd_sendmessage (hwnd, 0, WM_SIZE, 0, 0);
}

VOID options_blocklist_showmenu (
	_In_ HWND hwnd,
	_In_ LPNMITEMACTIVATE lpnmia,
	_In_opt_ LPPOINT point
)
{
	HMENU hmenu;

	if (lpnmia->hdr.idFrom != IDC_BLOCKLISTSOURCES || lpnmia->iItem == INT_ERROR)
		return;

	r_listview_setitemstate (hwnd, IDC_BLOCKLISTSOURCES, lpnmia->iItem, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);

	hmenu = CreatePopupMenu ();

	if (!hmenu)
		return;

	r_menu_additem (hmenu, IDC_BLOCKLISTSOURCES_COPY, r_locale_getstring (IDS_COPY));

	r_menu_popup (hmenu, hwnd, point, TRUE);

	DestroyMenu (hmenu);
}

typedef struct BLOCKLIST_ADDSOURCE_CONTEXT
{
	PR_STRING name;
	PR_STRING url;
} BLOCKLIST_ADDSOURCE_CONTEXT, *PBLOCKLIST_ADDSOURCE_CONTEXT;

static VOID options_blocklist_browsefile (
	_In_ HWND hwnd
)
{
	COMDLG_FILTERSPEC filters[] = {{L"Text files (*.txt)", L"*.txt"}, {L"All files (*.*)", L"*.*"}};
	R_FILE_DIALOG file_dialog;
	PR_STRING path;
	HRESULT status;

	status = r_filedialog_initialize (&file_dialog, PR_FILEDIALOG_OPENFILE);

	if (FAILED (status))
		return;

	r_filedialog_setfilter (&file_dialog, filters, RTL_NUMBER_OF (filters));

	status = r_filedialog_show (hwnd, &file_dialog);

	if (SUCCEEDED (status))
	{
		status = r_filedialog_getpath (&file_dialog, &path);

		if (SUCCEEDED (status))
		{
			r_ctrl_setstring (hwnd, IDC_BLOCKLISTSOURCE_URL, path->buffer);

			r_obj_dereference (path);
		}
	}

	r_filedialog_destroy (&file_dialog);
}

static INT_PTR CALLBACK options_blocklist_addsource_dlgproc (
	_In_ HWND hwnd,
	_In_ UINT msg,
	_In_ WPARAM wparam,
	_In_ LPARAM lparam
)
{
	PBLOCKLIST_ADDSOURCE_CONTEXT context;

	switch (msg)
	{
		case WM_INITDIALOG:
		{
			context = (PBLOCKLIST_ADDSOURCE_CONTEXT)lparam;

			r_wnd_replacecontext (hwnd, SHORT_MAX, context);

			r_wnd_center (hwnd, GetParent (hwnd));

			r_ctrl_setstringformat (hwnd, 0, L"%s - %s", r_locale_getstring (IDS_BLOCKLISTS), r_locale_getstring (IDS_ADD));

			r_ctrl_setstringformat (hwnd, IDC_BLOCKLISTSOURCE_NAME_HINT, L"%s:", r_locale_getstring (IDS_NAME));
			r_ctrl_setstringformat (hwnd, IDC_BLOCKLISTSOURCE_URL_HINT, L"%s:", r_locale_getstring (IDS_BLOCKLISTSOURCES_COLUMN_URL));

			r_edit_settextlimit (hwnd, IDC_BLOCKLISTSOURCE_NAME, 64);
			r_edit_settextlimit (hwnd, IDC_BLOCKLISTSOURCE_URL, 512);

			r_edit_setcuebanner (hwnd, IDC_BLOCKLISTSOURCE_URL, L"https://example.org/blocklist.txt");

			r_ctrl_setstring (hwnd, IDC_BLOCKLISTSOURCE_BROWSE, r_locale_getstring (IDS_BROWSE_FILE));

			r_ctrl_setstring (hwnd, IDC_BLOCKLISTSOURCE_INFO, r_locale_getstring (IDS_BLOCKLISTSOURCES_ADD_HINT));

			r_ctrl_setstring (hwnd, IDC_SAVE, r_locale_getstring (IDS_ADD));
			r_ctrl_setstring (hwnd, IDC_CLOSE, r_locale_getstring (IDS_CANCEL));

			theme_initialize (hwnd, r_theme_isenabled ());

			break;
		}

		case WM_HELP:
		{
			help_opencontext (HELP_CONTEXT_DIALOG, IDD_BLOCKLIST_ADDSOURCE);

			SetWindowLongPtrW (hwnd, DWLP_MSGRESULT, TRUE);

			return TRUE;
		}

		case WM_CLOSE:
		{
			EndDialog (hwnd, 0);
			break;
		}

		case WM_DESTROY:
		{
			r_wnd_removecontext (hwnd, SHORT_MAX);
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

		case WM_COMMAND:
		{
			INT ctrl_id = LOWORD (wparam);

			switch (ctrl_id)
			{
				case IDOK:
				case IDC_SAVE:
				{
					R_STRINGREF empty_sr;
					PR_STRING string;

					context = r_wnd_getcontext (hwnd, SHORT_MAX);

					if (!context)
						return FALSE;

					string = r_ctrl_getstring (hwnd, IDC_BLOCKLISTSOURCE_URL);

					if (string)
						r_str_trimstring2 (&string->sr, L" \t\r\n", 0);

					// validated for real in blocklist_addcustom; here only the obvious
					// "nothing typed" case, so the dialog stays open instead of failing later
					if (!string || r_obj_isstringempty2 (string))
					{
						r_ctrl_showballoontip (hwnd, IDC_BLOCKLISTSOURCE_URL, 0, NULL, r_locale_getstring (IDS_STATUS_EMPTY));

						if (string)
							r_obj_dereference (string);

						return FALSE;
					}

					r_obj_movereference ((PVOID_PTR)&context->url, string);

					string = r_ctrl_getstring (hwnd, IDC_BLOCKLISTSOURCE_NAME);

					if (string)
					{
						r_str_trimstring2 (&string->sr, L" \t\r\n", 0);

						r_obj_movereference ((PVOID_PTR)&context->name, string);
					}

					r_obj_initializestringrefempty (&empty_sr);

					if (!blocklist_addcustom (context->name ? &context->name->sr : &empty_sr, &context->url->sr))
					{
						messagebox_show (hwnd, MB_OK | MB_ICONWARNING, NULL, r_locale_getstring (blocklist_islocal (&context->url->sr) ? IDS_BLOCKLISTSOURCES_ADDFILE_FAILED : IDS_BLOCKLISTSOURCES_ADD_FAILED));

						return FALSE;
					}

					EndDialog (hwnd, 1);

					break;
				}

				case IDC_BLOCKLISTSOURCE_BROWSE:
				{
					options_blocklist_browsefile (hwnd);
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

VOID options_blocklist_addsource (
	_In_ HWND hwnd
)
{
	BLOCKLIST_ADDSOURCE_CONTEXT context = {0};
	HWND hmain;
	INT_PTR result;

	result = r_wnd_createmodalwindow (r_sys_getimagebase (), MAKEINTRESOURCE (IDD_BLOCKLIST_ADDSOURCE), hwnd, &options_blocklist_addsource_dlgproc, &context);

	if (result == 1 && context.url)
	{
		options_blocklist_fill (hwnd);

		if (blocklist_islocal (&context.url->sr))
		{
			// the copy is in place already: the same reload path as after a download
			hmain = app_frame_gethwnd ();

			if (hmain)
				r_wnd_sendmessage (hmain, 0, WM_MODEL_BLOCKLIST, MODEL_CHANGE_RESET, 0);
		}
		else
		{
			blocklist_updateasync ();

			editor_enablebuttonicon (hwnd, IDC_BLOCKLISTSOURCES_UPDATENOW, IDP_UPDATE, IDP_UPDATE_GREY, FALSE);
		}
	}

	if (context.name)
		r_obj_dereference (context.name);

	if (context.url)
		r_obj_dereference (context.url);
}

VOID options_blocklist_openfolder (
	VOID
)
{
	PR_STRING folder;

	folder = blocklist_getfolder (TRUE);

	if (!folder)
		return;

	r_shell_opendefault (folder->buffer);

	r_obj_dereference (folder);
}

VOID options_blocklist_removesource (
	_In_ HWND hwnd
)
{
	PBLOCKLIST_SOURCE source;
	PR_STRING question;
	HWND hmain;
	INT selected_id;

	selected_id = r_listview_getselecteditem (hwnd, IDC_BLOCKLISTSOURCES);

	if (selected_id == INT_ERROR)
		return;

	source = options_blocklist_getsource (r_listview_getitemlparam (hwnd, IDC_BLOCKLISTSOURCES, selected_id));

	if (!source)
		return;

	if (!source->is_custom)
		return;

	question = r_format_string (menus_getsafenameformat (r_locale_getstring (IDS_QUESTION_BLOCKLISTSOURCE_REMOVE)), r_obj_getstringordefault (source->name, L"-"));

	if (messagebox_confirm (hwnd, NULL, question->buffer, NULL, TRUE))
	{
		if (blocklist_removecustom (&source->code->sr))
		{
			options_blocklist_fill (hwnd);

			hmain = app_frame_gethwnd ();

			if (hmain)
				r_wnd_sendmessage (hmain, 0, WM_MODEL_BLOCKLIST, MODEL_CHANGE_RESET, 0);
		}
	}

	r_obj_dereference (question);
	r_obj_dereference (source);
}

// asks what happens to the own sources: IDYES removes them, IDNO (preselected) keeps them
// switched off, IDCANCEL resets nothing. Own buttons, so the labels follow the bwall classic language.
static INT options_blocklist_askcustom (
	_In_ HWND hwnd,
	_In_opt_ PR_STRING content
)
{
	TASKDIALOGCONFIG tdc = {0};
	TASKDIALOG_BUTTON td_buttons[3] = {0};
	INT command_id = IDCANCEL;

	td_buttons[0].nButtonID = IDYES;
	td_buttons[0].pszButtonText = r_locale_getstring (IDS_RESETCUSTOMSOURCES_REMOVE);

	td_buttons[1].nButtonID = IDNO;
	td_buttons[1].pszButtonText = r_locale_getstring (IDS_RESETCUSTOMSOURCES_KEEP);

	td_buttons[2].nButtonID = IDCANCEL;
	td_buttons[2].pszButtonText = r_locale_getstring (IDS_CANCEL);

	tdc.cbSize = sizeof (tdc);
	tdc.dwFlags = TDF_ALLOW_DIALOG_CANCELLATION | TDF_SIZE_TO_CONTENT;
	tdc.hwndParent = hwnd;
	tdc.hInstance = r_sys_getimagebase ();
	tdc.pszWindowTitle = r_app_getname ();
	tdc.pszMainIcon = MAKEINTRESOURCE (IDI_MAIN);
	tdc.pszMainInstruction = r_locale_getstring (IDS_QUESTION_RESETCUSTOMSOURCES);
	tdc.pszContent = content ? content->buffer : NULL;
	tdc.pButtons = td_buttons;
	tdc.cButtons = RTL_NUMBER_OF (td_buttons);
	tdc.nDefaultButton = IDNO;
	tdc.pfCallback = &r_msg_callback;
	tdc.cxWidth = taskdialog_fitwidth (&tdc);

	if (FAILED (taskdialog_show (&tdc, &command_id, NULL)))
		return IDCANCEL;

	return command_id;
}

// FALSE when cancelled; with is_resetall there is no question
BOOLEAN options_blocklist_reset (
	_In_ HWND hwnd,
	_In_ BOOLEAN is_resetall
)
{
	PBLOCKLIST_SOURCE source;
	PR_STRING content;
	PR_LIST sources;
	R_STRINGBUILDER sb;
	HWND hmain;
	INT command_id = IDNO;
	BOOLEAN is_custom = FALSE;

	sources = blocklist_getsources ();

	if (!sources)
		return TRUE;

	r_obj_initializestringbuilder (&sb, 0x100);

	for (ULONG_PTR i = 0; i < r_obj_getlistsize (sources); i++)
	{
		source = r_obj_getlistitem (sources, i);

		if (!source || !source->is_custom)
			continue;

		if (is_custom)
			r_obj_appendstringbuilder (&sb, L"\r\n");

		is_custom = TRUE;

		if (r_str_isequal (&source->name->sr, &source->url->sr, TRUE))
		{
			r_obj_appendstringbuilderformat (&sb, L"%s", source->url->buffer);
		}
		else
		{
			r_obj_appendstringbuilderformat (&sb, L"%s (%s)", source->name->buffer, source->url->buffer);
		}
	}

	content = r_obj_finalstringbuilder (&sb);

	if (is_resetall)
	{
		command_id = IDNO;
	}
	else if (is_custom)
	{
		command_id = options_blocklist_askcustom (hwnd, content);
	}

	if (content)
		r_obj_dereference (content);

	if (command_id != IDYES && command_id != IDNO)
	{
		r_obj_dereference (sources);

		return FALSE;
	}

	// a download still running would bring back a list deleted below
	blocklist_cancelupdate ();

	for (ULONG_PTR i = 0; i < r_obj_getlistsize (sources); i++)
	{
		source = r_obj_getlistitem (sources, i);

		if (!source)
			continue;

		if (!source->is_custom || is_resetall)
		{
			blocklist_setsourceenabled (&source->code->sr, source->is_enabled_default);

			if (!source->is_local)
				blocklist_clearsource (&source->code->sr);
		}
		else if (command_id == IDYES)
		{
			blocklist_removecustom (&source->code->sr);
		}
		else if (source->is_enabled)
		{
			options_blocklist_switchsource (source, FALSE);
		}
	}

	r_obj_dereference (sources);

	if (is_resetall)
		blocklist_keepcustom ();

	blocklist_finishreset ();

	// the same reload path as after a download, which only loads what still has a cache file
	hmain = app_frame_gethwnd ();

	if (hmain)
		r_wnd_sendmessage (hmain, 0, WM_MODEL_BLOCKLIST, MODEL_CHANGE_RESET, 0);

	options_blocklist_fill (hwnd);

	return TRUE;
}
