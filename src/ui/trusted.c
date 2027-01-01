// Copyright (c) 2027 Bolle - https://github.com/Bolle1987

#include "lib/routine.h"
#include "ui/trusted.h"
#include "res/resource.h"
#include "core/appinfo.h"
#include "core/model.h"
#include "core/rulesfile.h"
#include "core/state.h"
#include "wfp/wfp.h"
#include "ui/help.h"
#include "ui/listview.h"
#include "ui/tabs.h"
#include "ui/theme/theme.h"

static LPWSTR trusted_gettypename (
	_In_ ENUM_TYPE_DATA type
)
{
	switch (type)
	{
		case DATA_APP_SERVICE:
		{
			return r_locale_getstring (IDS_TRUSTED_TYPE_SERVICE);
		}

		case DATA_APP_UWP:
		{
			return r_locale_getstring (IDS_TRUSTED_TYPE_UWP);
		}
	}

	return r_locale_getstring (IDS_TRUSTED_TYPE_APP);
}

VOID trusted_initlistview (
	_In_ HWND hwnd
)
{
	r_listview_addcolumn (hwnd, IDC_APPS_TRUSTED, LV_COLUMN_TRUSTED_NAME, L"", -50, LVCFMT_LEFT);
	r_listview_addcolumn (hwnd, IDC_APPS_TRUSTED, LV_COLUMN_TRUSTED_TYPE, L"", -15, LVCFMT_LEFT);
	r_listview_addcolumn (hwnd, IDC_APPS_TRUSTED, LV_COLUMN_TRUSTED_STATE, L"", -25, LVCFMT_LEFT);
	r_listview_addcolumn (hwnd, IDC_APPS_TRUSTED, LV_COLUMN_TRUSTED_PLACEHOLDER, L"", 0, LVCFMT_LEFT);

	r_listview_addgroup (hwnd, IDC_APPS_TRUSTED, 0, L"", 0, LVGS_NOHEADER, LVGS_NOHEADER);
}

VOID trusted_localize (
	_In_ HWND hwnd
)
{
	r_listview_setcolumn (hwnd, IDC_APPS_TRUSTED, LV_COLUMN_TRUSTED_NAME, r_locale_getstring (IDS_NAME), 0);
	r_listview_setcolumn (hwnd, IDC_APPS_TRUSTED, LV_COLUMN_TRUSTED_TYPE, r_locale_getstring (IDS_TRUSTED_TYPE), 0);
	r_listview_setcolumn (hwnd, IDC_APPS_TRUSTED, LV_COLUMN_TRUSTED_STATE, r_locale_getstring (IDS_STATE), 0);
}

LONG trusted_getvaluewidth (
	_In_ HDC hdc,
	_In_ INT column_id
)
{
	R_STRINGREF sr;
	LPWSTR types[] = {IDS_TRUSTED_TYPE_APP, IDS_TRUSTED_TYPE_SERVICE, IDS_TRUSTED_TYPE_UWP};
	LPWSTR states[] = {IDS_TRUSTED_ALLOWED, IDS_TRUSTED_NOTALLOWED};
	LPWSTR* values;
	ULONG_PTR count;
	LONG width = 0;

	if (column_id == LV_COLUMN_TRUSTED_TYPE)
	{
		values = types;
		count = RTL_NUMBER_OF (types);
	}
	else if (column_id == LV_COLUMN_TRUSTED_STATE)
	{
		values = states;
		count = RTL_NUMBER_OF (states);
	}
	else
	{
		return 0;
	}

	for (ULONG_PTR i = 0; i < count; i++)
	{
		r_obj_initializestringref (&sr, r_locale_getstring (values[i]));

		width = max (width, r_dc_getfontwidth (hdc, &sr, NULL));
	}

	return width;
}

BOOLEAN trusted_hasany ()
{
	PITEM_APP ptr_app = NULL;
	ULONG_PTR enum_key = 0;
	BOOLEAN is_found = FALSE;

	r_queuedlock_acquireshared (&lock_apps);

	while (r_obj_enumhashtablepointer (g_apps_table, (PVOID_PTR)&ptr_app, NULL, &enum_key))
	{
		if (ptr_app->is_lockdownallowed && listview_getbytype (ptr_app->type))
		{
			is_found = TRUE;
			break;
		}
	}

	r_queuedlock_releaseshared (&lock_apps);

	return is_found;
}

VOID trusted_refresh (
	_In_ HWND hwnd
)
{
	PITEM_APP ptr_app = NULL;
	PR_ARRAY app_hashes;
	ULONG_PTR enum_key = 0;
	ULONG app_hash;
	INT item_id;

	if (!GetDlgItem (hwnd, IDC_APPS_TRUSTED))
		return;

	app_hashes = r_obj_createarray (sizeof (ULONG), 0x10, NULL);

	r_queuedlock_acquireshared (&lock_apps);

	while (r_obj_enumhashtablepointer (g_apps_table, (PVOID_PTR)&ptr_app, NULL, &enum_key))
	{
		if (ptr_app->is_lockdownallowed && listview_getbytype (ptr_app->type))
			r_obj_addarrayitem (app_hashes, &ptr_app->app_hash, NULL);
	}

	r_queuedlock_releaseshared (&lock_apps);

	// inserted outside lock_apps: an insert sends LVN_GETDISPINFO, which takes it again (see
	// listview_additems); the contexts of the old items go with LVN_DELETEITEM
	r_listview_deleteallitems (hwnd, IDC_APPS_TRUSTED);

	for (ULONG_PTR i = 0; i < r_obj_getarraysize (app_hashes); i++)
	{
		app_hash = *(PULONG)r_obj_getarrayitem (app_hashes, i);

		item_id = r_listview_getitemcount (hwnd, IDC_APPS_TRUSTED);

		r_listview_additem (hwnd, IDC_APPS_TRUSTED, item_id, LPSTR_TEXTCALLBACK, I_IMAGECALLBACK, I_GROUPIDCALLBACK, listview_createcontext (app_hash));
	}

	r_obj_dereference (app_hashes);

	listview_updateby_id (hwnd, IDC_APPS_TRUSTED, 0);

	tabs_updatetrusted (hwnd);
}

VOID trusted_displayinfo (
	_In_ PITEM_APP ptr_app,
	_Inout_ LPNMLVDISPINFOW lpnmlv
)
{
	PR_STRING string;
	LONG icon_id = 0;

	if ((lpnmlv->item.mask & LVIF_TEXT) == LVIF_TEXT)
	{
		switch (lpnmlv->item.iSubItem)
		{
			case LV_COLUMN_TRUSTED_NAME:
			{
				string = appinfo_getdisplayname (ptr_app);

				if (string)
				{
					r_str_copy (lpnmlv->item.pszText, lpnmlv->item.cchTextMax, string->buffer);

					r_obj_dereference (string);
				}

				break;
			}

			case LV_COLUMN_TRUSTED_TYPE:
			{
				r_str_copy (lpnmlv->item.pszText, lpnmlv->item.cchTextMax, trusted_gettypename (ptr_app->type));
				break;
			}

			case LV_COLUMN_TRUSTED_STATE:
			{
				r_str_copy (lpnmlv->item.pszText, lpnmlv->item.cchTextMax, r_locale_getstring (ptr_app->is_enabled ? IDS_TRUSTED_ALLOWED : IDS_TRUSTED_NOTALLOWED));
				break;
			}
		}
	}

	// the icon as on the app's own tab (its default differs for uwp apps)
	if ((lpnmlv->item.mask & LVIF_IMAGE) == LVIF_IMAGE)
	{
		icon_id = appinfo_geticonid (ptr_app->app_hash, listview_getbytype (ptr_app->type));

		if (icon_id)
			lpnmlv->item.iImage = icon_id;
	}

	if ((lpnmlv->item.mask & LVIF_GROUPID) == LVIF_GROUPID)
		lpnmlv->item.iGroupId = listview_isitemhidden (lpnmlv->item.lParam) ? LV_HIDDEN_GROUP_ID : 0;
}

static VOID trusted_setflag (
	_In_ HWND hwnd,
	_In_ PR_ARRAY app_hashes,
	_In_ BOOLEAN is_trusted,
	_Inout_opt_ PR_ARRAY changed_hashes
)
{
	PITEM_APP ptr_app;
	ULONG_PTR changed_hash;
	ULONG app_hash;
	BOOLEAN is_changed = FALSE;

	for (ULONG_PTR i = 0; i < r_obj_getarraysize (app_hashes); i++)
	{
		app_hash = *(PULONG)r_obj_getarrayitem (app_hashes, i);

		ptr_app = rulesfile_getappitem (app_hash);

		if (!ptr_app)
			continue;

		if (!!ptr_app->is_lockdownallowed != is_trusted)
		{
			rulesfile_setappinfo_islockdownallowed (ptr_app, is_trusted);

			listview_updateitemby_param (hwnd, app_hash, TRUE);

			is_changed = TRUE;

			if (changed_hashes)
			{
				changed_hash = app_hash;

				r_obj_addarrayitem (changed_hashes, &changed_hash, NULL);
			}
		}

		r_obj_dereference (ptr_app);
	}

	if (!is_changed)
		return;

	// The restricted filters depend on both the trust and allow flags.
	if (!wfp_isfiltersapplying ())
		wfp_lockdown_refresh ();

	trusted_refresh (hwnd);

	rulesfile_save (hwnd);
}

VOID trusted_removeselected (
	_In_ HWND hwnd,
	_Inout_opt_ PR_ARRAY removed_hashes
)
{
	PR_ARRAY app_hashes;
	ULONG app_hash;
	INT item_id = INT_ERROR;

	app_hashes = r_obj_createarray (sizeof (ULONG), 0x10, NULL);

	while ((item_id = r_listview_getnextselected (hwnd, IDC_APPS_TRUSTED, item_id)) != INT_ERROR)
	{
		app_hash = (ULONG)listview_getitemcontext (hwnd, IDC_APPS_TRUSTED, item_id);

		if (app_hash)
			r_obj_addarrayitem (app_hashes, &app_hash, NULL);
	}

	trusted_setflag (hwnd, app_hashes, FALSE, removed_hashes);

	r_obj_dereference (app_hashes);
}

// items carry the app hash directly, not a listview context: the main window's listview handlers
// never see this list
static INT_PTR CALLBACK trusted_add_dlgproc (
	_In_ HWND hwnd,
	_In_ UINT msg,
	_In_ WPARAM wparam,
	_In_ LPARAM lparam
)
{
	switch (msg)
	{
		case WM_INITDIALOG:
		{
			PITEM_APP ptr_app = NULL;
			PR_LIST apps;
			PR_STRING string;
			HIMAGELIST himg = NULL;
			ULONG_PTR enum_key = 0;
			LONG icon_id;
			INT item_id;

			r_wnd_replacecontext (hwnd, SHORT_MAX, (PVOID)lparam);

			r_wnd_center (hwnd, GetParent (hwnd));

			r_ctrl_setstring (hwnd, 0, r_locale_getstring (IDS_TRUSTED_ADD));
			r_ctrl_setstring (hwnd, IDC_TRUSTED_ADD_HINT, r_locale_getstring (IDS_TRUSTED_ADD_HINT));

			r_listview_setstyle (hwnd, IDC_TRUSTED_ADD_LIST, LVS_EX_CHECKBOXES | LVS_EX_FULLROWSELECT | LVS_EX_INFOTIP | LVS_EX_LABELTIP | LVS_EX_DOUBLEBUFFER, FALSE);

			r_imagelist_getsystem (SHIL_SMALL, &himg);

			if (himg)
				r_listview_setimagelist (hwnd, IDC_TRUSTED_ADD_LIST, himg);

			r_listview_addcolumn (hwnd, IDC_TRUSTED_ADD_LIST, 0, r_locale_getstring (IDS_NAME), -70, LVCFMT_LEFT);
			r_listview_addcolumn (hwnd, IDC_TRUSTED_ADD_LIST, 1, r_locale_getstring (IDS_TRUSTED_TYPE), -30, LVCFMT_LEFT);

			// snapshot first: the icon lookup below takes other locks
			apps = r_obj_createlist (0x40, &r_obj_dereference);

			r_queuedlock_acquireshared (&lock_apps);

			while (r_obj_enumhashtablepointer (g_apps_table, (PVOID_PTR)&ptr_app, NULL, &enum_key))
			{
				if (ptr_app->is_enabled && !ptr_app->is_lockdownallowed && listview_getbytype (ptr_app->type))
					r_obj_addlistitem (apps, r_obj_reference (ptr_app), NULL);
			}

			r_queuedlock_releaseshared (&lock_apps);

			for (ULONG_PTR i = 0; i < r_obj_getlistsize (apps); i++)
			{
				ptr_app = (PITEM_APP)r_obj_getlistitem (apps, i);

				if (!ptr_app)
					continue;

				string = appinfo_getdisplayname (ptr_app);

				if (!string)
					continue;

				icon_id = appinfo_geticonid (ptr_app->app_hash, listview_getbytype (ptr_app->type));

				// LVS_SORTASCENDING: the returned index is where the item really went
				item_id = r_listview_additem (hwnd, IDC_TRUSTED_ADD_LIST, r_listview_getitemcount (hwnd, IDC_TRUSTED_ADD_LIST), string->buffer, icon_id, I_DEFAULT, (LPARAM)ptr_app->app_hash);

				if (item_id != INT_ERROR)
					r_listview_setitem (hwnd, IDC_TRUSTED_ADD_LIST, item_id, 1, trusted_gettypename (ptr_app->type), I_DEFAULT, I_DEFAULT, I_DEFAULT);

				r_obj_dereference (string);
			}

			r_obj_dereference (apps);

			if (!r_listview_getitemcount (hwnd, IDC_TRUSTED_ADD_LIST))
			{
				r_ctrl_setstring (hwnd, IDC_TRUSTED_ADD_HINT, r_locale_getstring (IDS_TRUSTED_ADD_NONE));
				r_ctrl_enable (hwnd, IDC_SAVE, FALSE);
			}

			r_ctrl_setstring (hwnd, IDC_SAVE, r_locale_getstring (IDS_ADD));
			r_ctrl_setstring (hwnd, IDC_CLOSE, r_locale_getstring (IDS_CANCEL));

			theme_initialize (hwnd, r_theme_isenabled ());

			break;
		}

		case WM_HELP:
		{
			help_opencontext (HELP_CONTEXT_DIALOG, IDD_TRUSTED_ADD);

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
					PR_ARRAY app_hashes;
					ULONG app_hash;
					INT item_count;

					app_hashes = r_wnd_getcontext (hwnd, SHORT_MAX);

					if (!app_hashes)
						return FALSE;

					item_count = r_listview_getitemcount (hwnd, IDC_TRUSTED_ADD_LIST);

					for (INT i = 0; i < item_count; i++)
					{
						if (!r_listview_isitemchecked (hwnd, IDC_TRUSTED_ADD_LIST, i))
							continue;

						app_hash = (ULONG)r_listview_getitemlparam (hwnd, IDC_TRUSTED_ADD_LIST, i);

						if (app_hash)
							r_obj_addarrayitem (app_hashes, &app_hash, NULL);
					}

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

VOID trusted_add (
	_In_ HWND hwnd
)
{
	PR_ARRAY app_hashes;

	app_hashes = r_obj_createarray (sizeof (ULONG), 0x10, NULL);

	if (r_wnd_createmodalwindow (r_sys_getimagebase (), MAKEINTRESOURCE (IDD_TRUSTED_ADD), hwnd, &trusted_add_dlgproc, app_hashes))
		trusted_setflag (hwnd, app_hashes, TRUE, NULL);

	r_obj_dereference (app_hashes);
}
