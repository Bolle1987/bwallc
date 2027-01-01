// Copyright (c) 2027 Bolle - https://github.com/Bolle1987

#include "lib/routine.h"
#include "ui/options/options_search.h"
#include "res/resource.h"
#include "app/messagebox.h"
#include "core/model.h"
#include "ui/editor/editor.h"
#include "ui/listview.h"
#include "ui/menus.h"
#include "ui/options/options.h"
#include "ui/searchservice.h"

// the rows' lParam is the index into searchservice_getlist
VOID options_search_searchservices_fill (
	_In_ HWND hwnd
)
{
	PSEARCH_SERVICE service;
	PR_LIST services;
	ULONG_PTR count = 0;
	INT item_id;

	// the checkboxes set below must not reach the LVN_ITEMCHANGED handler, which would save them
	listview_lock (hwnd, IDC_SEARCHSERVICES);

	r_listview_deleteallitems (hwnd, IDC_SEARCHSERVICES);

	services = searchservice_getlist ();

	if (services)
	{
		count = r_obj_getlistsize (services);

		for (ULONG_PTR i = 0; i < r_obj_getlistsize (services); i++)
		{
			service = r_obj_getlistitem (services, i);

			if (!service)
				continue;

			item_id = r_listview_additem (hwnd, IDC_SEARCHSERVICES, (INT)i, service->name->buffer, I_DEFAULT, I_DEFAULT, (LPARAM)i);

			r_listview_setitem (hwnd, IDC_SEARCHSERVICES, item_id, 1, searchservice_gettypename (service->type), I_DEFAULT, I_DEFAULT, I_DEFAULT);
			r_listview_setitem (hwnd, IDC_SEARCHSERVICES, item_id, 2, service->url->buffer, I_DEFAULT, I_DEFAULT, I_DEFAULT);

			r_listview_setitemcheck (hwnd, IDC_SEARCHSERVICES, item_id, service->is_enabled);
		}

		r_obj_dereference (services);
	}

	options_listsort_apply (hwnd, &searchservices_sort);

	listview_unlock (hwnd, IDC_SEARCHSERVICES);

	editor_enablebuttonicon (hwnd, IDC_SEARCHSERVICES_ADD, IDP_ADD, IDP_ADD_GREY, count < SEARCHSERVICE_MAX);

	editor_enablebuttonicon (hwnd, IDC_SEARCHSERVICES_EDIT, IDP_PENCIL, IDP_PENCIL_GREY, FALSE);
	editor_enablebuttonicon (hwnd, IDC_SEARCHSERVICES_REMOVE, IDP_BLOCK, IDP_BLOCK_GREY, FALSE);
	r_ctrl_enable (hwnd, IDC_SEARCHSERVICES_MOVEUP, FALSE);
	r_ctrl_enable (hwnd, IDC_SEARCHSERVICES_MOVEDOWN, FALSE);

	// the name and "For" columns follow the new content (options_resizecolumns)
	r_wnd_sendmessage (hwnd, 0, WM_SIZE, 0, 0);
}

VOID options_search_searchservices_ontoggle (
	_In_ HWND hwnd,
	_In_ LPARAM index,
	_In_ BOOLEAN is_enabled
)
{
	PSEARCH_SERVICE service;
	PR_LIST services;

	services = searchservice_getlist ();

	if (!services)
		return;

	if ((ULONG_PTR)index < r_obj_getlistsize (services))
	{
		service = r_obj_getlistitem (services, (ULONG_PTR)index);

		if (service && service->is_enabled != is_enabled)
		{
			service->is_enabled = is_enabled;

			if (!NT_SUCCESS (searchservice_savelist (services)))
				options_search_searchservices_fill (hwnd);
		}
	}

	r_obj_dereference (services);
}

VOID options_search_searchservices_updatebuttons (
	_In_ HWND hwnd
)
{
	INT selected_id;
	INT count;
	BOOLEAN is_selected;

	selected_id = r_listview_getselecteditem (hwnd, IDC_SEARCHSERVICES);
	count = r_listview_getitemcount (hwnd, IDC_SEARCHSERVICES);

	is_selected = (selected_id != INT_ERROR);

	editor_enablebuttonicon (hwnd, IDC_SEARCHSERVICES_EDIT, IDP_PENCIL, IDP_PENCIL_GREY, is_selected);
	editor_enablebuttonicon (hwnd, IDC_SEARCHSERVICES_REMOVE, IDP_BLOCK, IDP_BLOCK_GREY, is_selected);
	r_ctrl_enable (hwnd, IDC_SEARCHSERVICES_MOVEUP, is_selected && selected_id > 0);
	r_ctrl_enable (hwnd, IDC_SEARCHSERVICES_MOVEDOWN, is_selected && selected_id < count - 1);
}

VOID options_search_init (
	_In_ HWND hwnd
)
{
	r_listview_setstyle (hwnd, IDC_SEARCHSERVICES, LVS_EX_DOUBLEBUFFER | LVS_EX_FULLROWSELECT | LVS_EX_LABELTIP | LVS_EX_CHECKBOXES, FALSE);

	r_listview_deleteallcolumns (hwnd, IDC_SEARCHSERVICES);

	r_listview_addcolumn (hwnd, IDC_SEARCHSERVICES, 0, r_locale_getstring (IDS_NAME), 80, LVCFMT_LEFT);
	r_listview_addcolumn (hwnd, IDC_SEARCHSERVICES, 1, r_locale_getstring (IDS_SEARCHSERVICES_COLUMN_TYPE), 60, LVCFMT_LEFT | LVCFMT_FIXED_WIDTH);
	r_listview_addcolumn (hwnd, IDC_SEARCHSERVICES, 2, r_locale_getstring (IDS_ADDRESS), 120, LVCFMT_LEFT);

	// on screen the address stands between the name and "For", see options_blocklist_init
	{
		INT order[] = {0, 2, 1};

		r_wnd_sendmessage (hwnd, IDC_SEARCHSERVICES, LVM_SETCOLUMNORDERARRAY, RTL_NUMBER_OF (order), (LPARAM)order);
	}

	options_search_searchservices_fill (hwnd);

	// once per page, a reset runs this again
	if (!GetPropW (hwnd, L"bwall_searchtips"))
	{
		editor_setbuttonicon (hwnd, IDC_SEARCHSERVICES_ADD, IDP_ADD, IDP_ADD_GREY);

		HWND htip = r_ctrl_createtip (hwnd);

		if (htip)
		{
			r_ctrl_settiptext (htip, hwnd, IDC_SEARCHSERVICES_ADD, LPSTR_TEXTCALLBACK);
			r_ctrl_settiptext (htip, hwnd, IDC_SEARCHSERVICES_EDIT, LPSTR_TEXTCALLBACK);
			r_ctrl_settiptext (htip, hwnd, IDC_SEARCHSERVICES_REMOVE, LPSTR_TEXTCALLBACK);
			r_ctrl_settiptext (htip, hwnd, IDC_SEARCHSERVICES_MOVEUP, LPSTR_TEXTCALLBACK);
			r_ctrl_settiptext (htip, hwnd, IDC_SEARCHSERVICES_MOVEDOWN, LPSTR_TEXTCALLBACK);

			SetPropW (hwnd, L"bwall_searchtips", htip);
		}

		// ClearType gives the one-stroke arrows colored fringes (orange on dark, blue on light);
		// greyscale smoothing and bold keep them plain and readable
		{
			LOGFONTW lf = {0};
			HFONT hfont = (HFONT)SendDlgItemMessageW (hwnd, IDC_SEARCHSERVICES_MOVEUP, WM_GETFONT, 0, 0);

			if (hfont && GetObjectW (hfont, sizeof (lf), &lf))
			{
				lf.lfQuality = ANTIALIASED_QUALITY;
				lf.lfWeight = FW_BOLD;

				hfont = CreateFontIndirectW (&lf);

				if (hfont)
				{
					SendDlgItemMessageW (hwnd, IDC_SEARCHSERVICES_MOVEUP, WM_SETFONT, (WPARAM)hfont, FALSE);
					SendDlgItemMessageW (hwnd, IDC_SEARCHSERVICES_MOVEDOWN, WM_SETFONT, (WPARAM)hfont, FALSE);

					SetPropW (hwnd, L"bwall_arrowfont", hfont);
				}
			}
		}
	}

	// switching to the page does not resize it, see options_blocklist_init
	r_wnd_sendmessage (hwnd, 0, WM_SIZE, 0, 0);
}

VOID options_search_searchservices_change (
	_In_ HWND hwnd,
	_In_ BOOLEAN is_edit,
	_In_ BOOLEAN is_remove
)
{
	SEARCHSERVICE_EDIT_CONTEXT context = {0};
	PSEARCH_SERVICE service = NULL;
	PR_LIST services, new_services;
	PR_STRING question;
	ULONG_PTR index = MAXULONG_PTR;
	INT selected_id;
	BOOLEAN is_confirmed;

	services = searchservice_getlist ();

	if (!services)
		return;

	if (is_edit || is_remove)
	{
		selected_id = r_listview_getselecteditem (hwnd, IDC_SEARCHSERVICES);

		if (selected_id == INT_ERROR)
			goto CleanupExit;

		index = (ULONG_PTR)r_listview_getitemlparam (hwnd, IDC_SEARCHSERVICES, selected_id);

		if (index >= r_obj_getlistsize (services))
			goto CleanupExit;

		service = r_obj_getlistitem (services, index);

		if (!service)
			goto CleanupExit;

		context.name = r_obj_reference (service->name);
		context.url = r_obj_reference (service->url);
		context.type = service->type;
		context.is_edit = TRUE;
	}
	else if (r_obj_getlistsize (services) >= SEARCHSERVICE_MAX)
	{
		goto CleanupExit; // "Add" is disabled then, see options_search_searchservices_fill
	}

	if (is_remove)
	{
		question = r_format_string (menus_getsafenameformat (r_locale_getstring (IDS_QUESTION_SEARCHSERVICE_REMOVE)), service ? r_obj_getstringordefault (service->name, L"-") : L"-");

		is_confirmed = messagebox_confirm (hwnd, NULL, question->buffer, NULL, TRUE);

		r_obj_dereference (question);

		if (!is_confirmed)
			goto CleanupExit;
	}
	else if (!r_wnd_createmodalwindow (r_sys_getimagebase (), MAKEINTRESOURCE (IDD_SEARCHSERVICE_EDIT), hwnd, &searchservice_edit_dlgproc, &context))
	{
		goto CleanupExit;
	}

	new_services = r_obj_createlist (8, &r_obj_dereference);

	if (!new_services)
		goto CleanupExit;

	for (ULONG_PTR i = 0; i < r_obj_getlistsize (services); i++)
	{
		service = r_obj_getlistitem (services, i);

		if (!service)
			continue;

		if (i != index)
		{
			searchservice_add (new_services, &service->name->sr, &service->url->sr, service->type, service->is_enabled);
		}
		else if (!is_remove)
		{
			searchservice_add (new_services, &context.name->sr, &context.url->sr, context.type, service->is_enabled);
		}
	}

	if (!is_edit && !is_remove)
		searchservice_add (new_services, &context.name->sr, &context.url->sr, context.type, TRUE);

	searchservice_savelist (new_services);

	r_obj_dereference (new_services);

	options_search_searchservices_fill (hwnd);

CleanupExit:

	if (context.name)
		r_obj_dereference (context.name);

	if (context.url)
		r_obj_dereference (context.url);

	r_obj_dereference (services);
}

VOID options_search_searchservices_move (
	_In_ HWND hwnd,
	_In_ BOOLEAN is_down
)
{
	PSEARCH_SERVICE service;
	PR_LIST services, new_services;
	ULONG_PTR order[SEARCHSERVICE_MAX];
	ULONG_PTR swap;
	INT selected_id;
	INT target_id;
	INT count;

	selected_id = r_listview_getselecteditem (hwnd, IDC_SEARCHSERVICES);
	count = r_listview_getitemcount (hwnd, IDC_SEARCHSERVICES);

	if (selected_id == INT_ERROR || count <= 0 || count > SEARCHSERVICE_MAX)
		return;

	target_id = is_down ? selected_id + 1 : selected_id - 1;

	if (target_id < 0 || target_id >= count)
		return;

	services = searchservice_getlist ();

	if (!services)
		return;

	for (INT i = 0; i < count; i++)
	{
		order[i] = (ULONG_PTR)r_listview_getitemlparam (hwnd, IDC_SEARCHSERVICES, i);

		if (order[i] >= r_obj_getlistsize (services))
			goto CleanupExit;
	}

	swap = order[selected_id];
	order[selected_id] = order[target_id];
	order[target_id] = swap;

	new_services = r_obj_createlist (8, &r_obj_dereference);

	if (!new_services)
		goto CleanupExit;

	for (INT i = 0; i < count; i++)
	{
		service = r_obj_getlistitem (services, order[i]);

		if (service)
			searchservice_add (new_services, &service->name->sr, &service->url->sr, service->type, service->is_enabled);
	}

	searchservice_savelist (new_services);

	r_obj_dereference (new_services);

	searchservices_sort.column = -1;
	searchservices_sort.is_descend = FALSE;

	options_search_searchservices_fill (hwnd);

	selected_id = r_listview_finditem (hwnd, IDC_SEARCHSERVICES, INT_ERROR, (LPARAM)target_id);

	if (selected_id != INT_ERROR)
	{
		r_listview_setitemstate (hwnd, IDC_SEARCHSERVICES, selected_id, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
		r_listview_ensurevisible (hwnd, IDC_SEARCHSERVICES, selected_id);
	}

	// at the top or bottom the pressed button grays out and would leave the focus nowhere
	if (!IsWindowEnabled (GetDlgItem (hwnd, is_down ? IDC_SEARCHSERVICES_MOVEDOWN : IDC_SEARCHSERVICES_MOVEUP)))
		SetFocus (GetDlgItem (hwnd, IDC_SEARCHSERVICES));

CleanupExit:

	r_obj_dereference (services);
}
