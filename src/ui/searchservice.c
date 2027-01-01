// Copyright (c) 2027 Bolle - https://github.com/Bolle1987

#include "lib/routine.h"
#include "ui/searchservice.h"
#include "res/resource.h"
#include "app/messagebox.h"
#include "core/config_keys.h"
#include "core/model.h"
#include "core/rulesfile.h"
#include "ui/ctrlhelpers.h"
#include "ui/help.h"
#include "ui/listview.h"
#include "ui/menus.h"
#include "ui/netmon.h"
#include "ui/theme/theme.h"

// the edit fields carry the ids of the blocklist source dialog
INT_PTR CALLBACK searchservice_edit_dlgproc (
	_In_ HWND hwnd,
	_In_ UINT msg,
	_In_ WPARAM wparam,
	_In_ LPARAM lparam
)
{
	PSEARCHSERVICE_EDIT_CONTEXT context;

	switch (msg)
	{
		case WM_INITDIALOG:
		{
			context = (PSEARCHSERVICE_EDIT_CONTEXT)lparam;

			r_wnd_replacecontext (hwnd, SHORT_MAX, context);

			r_wnd_center (hwnd, GetParent (hwnd));

			r_ctrl_setstringformat (hwnd, 0, L"%s - %s", r_locale_getstring (IDS_OPTIONSPAGE_SEARCH), r_locale_getstring (context->is_edit ? IDS_EDIT2 : IDS_ADD));

			r_ctrl_setstringformat (hwnd, IDC_BLOCKLISTSOURCE_NAME_HINT, L"%s:", r_locale_getstring (IDS_NAME));
			r_ctrl_setstringformat (hwnd, IDC_BLOCKLISTSOURCE_URL_HINT, L"%s:", r_locale_getstring (IDS_ADDRESS));

			r_edit_settextlimit (hwnd, IDC_BLOCKLISTSOURCE_NAME, SEARCHSERVICE_NAME_CCH_MAX);
			r_edit_settextlimit (hwnd, IDC_BLOCKLISTSOURCE_URL, SEARCHSERVICE_URL_CCH_MAX);

			r_edit_setcuebanner (hwnd, IDC_BLOCKLISTSOURCE_URL, L"https://example.org/search?q=%s");

			if (context->name)
				r_ctrl_setstring (hwnd, IDC_BLOCKLISTSOURCE_NAME, context->name->buffer);

			if (context->url)
				r_ctrl_setstring (hwnd, IDC_BLOCKLISTSOURCE_URL, context->url->buffer);

			r_ctrl_setstringformat (hwnd, IDC_SEARCHSERVICE_TYPE_HINT, L"%s:", r_locale_getstring (IDS_SEARCHSERVICES_COLUMN_TYPE));

			ctrl_setsegments (hwnd, IDC_SEARCHSERVICE_TYPE_ALL, IDC_SEARCHSERVICE_TYPE_HASH, R_SEGMENT_NEUTRAL, R_SEGMENT_NEUTRAL);

			for (ULONG i = SEARCHSERVICE_TYPE_ALL; i <= SEARCHSERVICE_TYPE_FILEHASH; i++)
				r_ctrl_setstring (hwnd, IDC_SEARCHSERVICE_TYPE_ALL + (INT)(i - SEARCHSERVICE_TYPE_ALL), searchservice_gettypename (i));

			ctrl_fitsegments (hwnd, IDC_SEARCHSERVICE_TYPE_ALL, IDC_SEARCHSERVICE_TYPE_HASH);

			r_ctrl_checkradio (hwnd, IDC_SEARCHSERVICE_TYPE_ALL, IDC_SEARCHSERVICE_TYPE_HASH, IDC_SEARCHSERVICE_TYPE_ALL + (INT)(min (context->type, SEARCHSERVICE_TYPE_FILEHASH) - SEARCHSERVICE_TYPE_ALL));

			// one locale string per paragraph, the locale files have no line break escape
			PR_STRING hint = r_obj_concatstrings (5, r_locale_getstring (IDS_SEARCHSERVICES_EDIT_HINT), L"\r\n\r\n", r_locale_getstring (IDS_SEARCHSERVICES_EDIT_HINT_ADDRESS), L"\r\n\r\n", r_locale_getstring (IDS_SEARCHSERVICES_EDIT_HINT_HASH));

			r_ctrl_setstring (hwnd, IDC_BLOCKLISTSOURCE_INFO, hint->buffer);

			r_obj_dereference (hint);

			r_ctrl_setstring (hwnd, IDC_SAVE, r_locale_getstring (context->is_edit ? IDS_SAVE : IDS_ADD));
			r_ctrl_setstring (hwnd, IDC_CLOSE, r_locale_getstring (IDS_CANCEL));

			theme_initialize (hwnd, r_theme_isenabled ());

			break;
		}

		case WM_HELP:
		{
			help_opencontext (HELP_CONTEXT_DIALOG, IDD_SEARCHSERVICE_EDIT);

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
					PR_STRING name, url;
					INT item_id;
					BOOLEAN is_valid;

					context = r_wnd_getcontext (hwnd, SHORT_MAX);

					if (!context)
						return FALSE;

					name = r_ctrl_getstring (hwnd, IDC_BLOCKLISTSOURCE_NAME);
					url = r_ctrl_getstring (hwnd, IDC_BLOCKLISTSOURCE_URL);

					if (name)
						r_str_trimstring2 (&name->sr, L" \t\r\n", 0);

					if (url)
						r_str_trimstring2 (&url->sr, L" \t\r\n", 0);

					is_valid = name && url && searchservice_isvalid (&name->sr, &url->sr);

					if (!is_valid)
					{
						messagebox_show (hwnd, MB_OK | MB_ICONWARNING, NULL, r_locale_getstring (IDS_SEARCHSERVICES_INVALID));

						if (name)
							r_obj_dereference (name);

						if (url)
							r_obj_dereference (url);

						return FALSE;
					}

					r_obj_movereference ((PVOID_PTR)&context->name, name);
					r_obj_movereference ((PVOID_PTR)&context->url, url);

					item_id = r_ctrl_isradiochecked (hwnd, IDC_SEARCHSERVICE_TYPE_ALL, IDC_SEARCHSERVICE_TYPE_HASH);

					context->type = (item_id >= IDC_SEARCHSERVICE_TYPE_ALL && item_id <= IDC_SEARCHSERVICE_TYPE_HASH) ? (ULONG)(SEARCHSERVICE_TYPE_ALL + (item_id - IDC_SEARCHSERVICE_TYPE_ALL)) : SEARCHSERVICE_TYPE_ALL;

					EndDialog (hwnd, 1);

					break;
				}

				case IDC_SEARCHSERVICE_TYPE_ALL:
				case IDC_SEARCHSERVICE_TYPE_ADDRESS:
				case IDC_SEARCHSERVICE_TYPE_HASH:
				{
					ctrl_redrawsegments (hwnd, IDC_SEARCHSERVICE_TYPE_ALL, IDC_SEARCHSERVICE_TYPE_HASH);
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

// without "service_count" in the ini the built-in list applies; "service_count=0" is an empty list
#define SEARCHSERVICE_TYPE_ADDRESS_NAME L"address"
#define SEARCHSERVICE_TYPE_FILEHASH_NAME L"filehash"

// the names are service names, not ui texts, so they are the same in every language
static const struct
{
	LPCWSTR name;
	LPCWSTR url;
	ULONG type;
} searchservice_defaults[] = {
	{L"Google", L"https://www.google.com/search?q=%s", SEARCHSERVICE_TYPE_ALL},
	{L"DuckDuckGo", L"https://duckduckgo.com/?q=%s", SEARCHSERVICE_TYPE_ALL},
	{L"Brave", L"https://search.brave.com/search?q=%s", SEARCHSERVICE_TYPE_ALL},
	{L"Startpage", L"https://www.startpage.com/do/search?q=%s", SEARCHSERVICE_TYPE_ALL},
	{L"Qwant", L"https://www.qwant.com/?q=%s", SEARCHSERVICE_TYPE_ALL},
	{L"Ecosia", L"https://www.ecosia.org/search?q=%s", SEARCHSERVICE_TYPE_ALL},
	{L"VirusTotal (IP/Domain)", L"https://www.virustotal.com/gui/search/%s", SEARCHSERVICE_TYPE_ADDRESS},
	{L"VirusTotal (Hash)", L"https://www.virustotal.com/gui/file/%s", SEARCHSERVICE_TYPE_FILEHASH},
};

static VOID NTAPI searchservice_cleanup (
	_In_ PVOID object_body
)
{
	PSEARCH_SERVICE service = object_body;

	if (service->name)
		r_obj_dereference (service->name);

	if (service->url)
		r_obj_dereference (service->url);
}

BOOLEAN searchservice_isvalid (
	_In_ PR_STRINGREF name,
	_In_ PR_STRINGREF url
)
{
	ULONG_PTR name_length = name->length / sizeof (WCHAR);
	ULONG_PTR url_length = url->length / sizeof (WCHAR);
	ULONG placeholders = 0;

	if (name_length == 0 || name_length > SEARCHSERVICE_NAME_CCH_MAX || url_length == 0 || url_length > SEARCHSERVICE_URL_CCH_MAX)
		return FALSE;

	for (ULONG_PTR i = 0; i < name_length; i++)
	{
		if (name->buffer[i] < L' ')
			return FALSE;
	}

	if (!r_str_isstartswith2 (url, L"https://", TRUE) && !r_str_isstartswith2 (url, L"http://", TRUE))
		return FALSE;

	for (ULONG_PTR i = 0; i < url_length; i++)
	{
		if (url->buffer[i] <= L' ')
			return FALSE;

		if (url->buffer[i] == L'%' && i + 1 < url_length && url->buffer[i + 1] == L's')
			placeholders += 1;
	}

	return placeholders == 1;
}

BOOLEAN searchservice_add (
	_Inout_ PR_LIST services,
	_In_ PR_STRINGREF name,
	_In_ PR_STRINGREF url,
	_In_ ULONG type,
	_In_ BOOLEAN is_enabled
)
{
	PSEARCH_SERVICE service;

	if (r_obj_getlistsize (services) >= SEARCHSERVICE_MAX || !searchservice_isvalid (name, url))
		return FALSE;

	service = r_obj_allocate (sizeof (SEARCH_SERVICE), &searchservice_cleanup);

	if (!service)
		return FALSE;

	service->name = r_obj_createstring2 (name);
	service->url = r_obj_createstring2 (url);
	service->type = (type == SEARCHSERVICE_TYPE_ADDRESS || type == SEARCHSERVICE_TYPE_FILEHASH) ? type : SEARCHSERVICE_TYPE_ALL;
	service->is_enabled = is_enabled;

	if (!service->name || !service->url)
	{
		r_obj_dereference (service);

		return FALSE;
	}

	r_obj_addlistitem (services, service, NULL);

	return TRUE;
}

// the caller dereferences the list
_Ret_maybenull_
PR_LIST searchservice_getlist (
	VOID
)
{
	PR_STRING name, url, type_string;
	R_STRINGREF name_sr, url_sr;
	PR_LIST services;
	WCHAR key_name[64];
	ULONG type;
	LONG count;
	BOOLEAN is_enabled;

	services = r_obj_createlist (8, &r_obj_dereference);

	if (!services)
		return NULL;

	count = r_config_getlong (CFG_SEARCH_SERVICE_COUNT, -1, CFG_SECTION_SEARCH);

	if (count < 0)
	{
		for (ULONG_PTR i = 0; i < RTL_NUMBER_OF (searchservice_defaults); i++)
		{
			r_obj_initializestringref (&name_sr, (LPWSTR)searchservice_defaults[i].name);
			r_obj_initializestringref (&url_sr, (LPWSTR)searchservice_defaults[i].url);

			searchservice_add (services, &name_sr, &url_sr, searchservice_defaults[i].type, TRUE);
		}

		return services;
	}

	for (LONG i = 1; i <= min (count, SEARCHSERVICE_MAX); i++)
	{
		r_str_printf (key_name, RTL_NUMBER_OF (key_name), CFG_SEARCH_SERVICE_NAME_FORMAT, i);
		name = r_config_getstring (key_name, NULL, CFG_SECTION_SEARCH);

		r_str_printf (key_name, RTL_NUMBER_OF (key_name), CFG_SEARCH_SERVICE_URL_FORMAT, i);
		url = r_config_getstring (key_name, NULL, CFG_SECTION_SEARCH);

		r_str_printf (key_name, RTL_NUMBER_OF (key_name), CFG_SEARCH_SERVICE_TYPE_FORMAT, i);
		type_string = r_config_getstring (key_name, NULL, CFG_SECTION_SEARCH);

		type = SEARCHSERVICE_TYPE_ALL;

		if (type_string)
		{
			if (r_str_isequal2 (&type_string->sr, SEARCHSERVICE_TYPE_ADDRESS_NAME, TRUE))
			{
				type = SEARCHSERVICE_TYPE_ADDRESS;
			}
			else if (r_str_isequal2 (&type_string->sr, SEARCHSERVICE_TYPE_FILEHASH_NAME, TRUE))
			{
				type = SEARCHSERVICE_TYPE_FILEHASH;
			}

			r_obj_dereference (type_string);
		}

		r_str_printf (key_name, RTL_NUMBER_OF (key_name), CFG_SEARCH_SERVICE_DISABLED_FORMAT, i);
		is_enabled = !r_config_getboolean (key_name, FALSE, CFG_SECTION_SEARCH);

		if (name && url && !searchservice_add (services, &name->sr, &url->sr, type, is_enabled))
			r_log_v (LOG_LEVEL_WARNING, NULL, TEXT (__FUNCTION__), 0, L"Search service %ld skipped: invalid name or url", i);

		if (name)
			r_obj_dereference (name);

		if (url)
			r_obj_dereference (url);
	}

	return services;
}

NTSTATUS searchservice_savelist (
	_In_opt_ PR_LIST services
)
{
	R_CONFIG_VALUE values[1 + SEARCHSERVICE_MAX * 4] = {0};
	WCHAR keys[SEARCHSERVICE_MAX * 4][64];
	WCHAR number[16];
	LONG count = 0;

	for (ULONG_PTR i = 0; services && i < r_obj_getlistsize (services); i++)
	{
		PSEARCH_SERVICE service = r_obj_getlistitem (services, i);

		if (!service)
			continue;

		if (count >= SEARCHSERVICE_MAX)
			return STATUS_INVALID_PARAMETER;

		PR_CONFIG_VALUE row = &values[1 + count * 4];
		row[0].value = service->name->buffer;
		row[1].value = service->url->buffer;

		if (service->type != SEARCHSERVICE_TYPE_ALL)
			row[2].value = service->type == SEARCHSERVICE_TYPE_ADDRESS ? SEARCHSERVICE_TYPE_ADDRESS_NAME : SEARCHSERVICE_TYPE_FILEHASH_NAME;

		if (!service->is_enabled)
			row[3].value = L"true";

		count++;
	}

	r_str_printf (number, RTL_NUMBER_OF (number), L"%ld", count);
	values[0].key = CFG_SEARCH_SERVICE_COUNT;
	values[0].value = services ? number : NULL;

	for (LONG i = 0; i < SEARCHSERVICE_MAX; i++)
	{
		static LPCWSTR formats[] = {CFG_SEARCH_SERVICE_NAME_FORMAT, CFG_SEARCH_SERVICE_URL_FORMAT, CFG_SEARCH_SERVICE_TYPE_FORMAT, CFG_SEARCH_SERVICE_DISABLED_FORMAT};

		for (ULONG j = 0; j < RTL_NUMBER_OF (formats); j++)
		{
			ULONG index = i * 4 + j;
			r_str_printf (keys[index], RTL_NUMBER_OF (keys[index]), formats[j], i + 1);
			values[index + 1].key = keys[index];
		}
	}

	return r_config_setsection (CFG_SECTION_SEARCH, values, RTL_NUMBER_OF (values));
}

VOID searchservice_resetlist (
	VOID
)
{
	searchservice_savelist (NULL);
}

LPWSTR searchservice_gettypename (
	_In_ ULONG type
)
{
	if (type == SEARCHSERVICE_TYPE_ADDRESS)
		return r_locale_getstring (IDS_SEARCHSERVICE_TYPE_ADDRESS);

	if (type == SEARCHSERVICE_TYPE_FILEHASH)
		return r_locale_getstring (IDS_SEARCHSERVICE_TYPE_FILEHASH);

	return r_locale_getstring (IDS_SEARCHSERVICE_TYPE_ALL);
}

static BOOLEAN searchservice_isaddresscolumn (
	_In_ INT listview_id,
	_In_ INT column_id
)
{
	if (listview_id == IDC_NETWORK)
		return column_id == LV_COLUMN_NETWORK_REMOTEADDRESS || column_id == LV_COLUMN_NETWORK_REMOTEHOST;

	if (listview_id == IDC_LOG)
		return column_id == LV_COLUMN_LOG_REMOTEADDRESS || column_id == LV_COLUMN_LOG_REMOTEHOST;

	return FALSE;
}

static BOOLEAN searchservice_isport (
	_In_ PR_STRINGREF string
)
{
	ULONG_PTR length = string->length / sizeof (WCHAR);
	ULONG dashes = 0;

	if (!length)
		return FALSE;

	for (ULONG_PTR i = 0; i < length; i++)
	{
		if (string->buffer[i] == DIVIDER_RULE_RANGE)
		{
			dashes += 1;
		}
		else if (!r_str_isdigit (string->buffer[i]))
		{
			return FALSE;
		}
	}

	return dashes <= 1 && string->buffer[0] != DIVIDER_RULE_RANGE && string->buffer[length - 1] != DIVIDER_RULE_RANGE;
}

// the last label is never all digits, so an address range like "1.2.3.4-1.2.3.9" is no host name
static BOOLEAN searchservice_isdomain (
	_In_ PR_STRINGREF string
)
{
	ULONG_PTR length = string->length / sizeof (WCHAR);
	ULONG_PTR label_start = 0;
	ULONG labels = 0;
	BOOLEAN is_numeric = TRUE;
	WCHAR chr;

	if (!length || length > 253)
		return FALSE;

	for (ULONG_PTR i = 0; i <= length; i++)
	{
		chr = (i < length) ? string->buffer[i] : L'.';

		if (chr == L'.')
		{
			if (i == label_start || i - label_start > 63 || string->buffer[label_start] == L'-' || string->buffer[i - 1] == L'-')
				return FALSE;

			labels += 1;

			if (i == length && is_numeric)
				return FALSE;

			label_start = i + 1;
			is_numeric = TRUE;

			continue;
		}

		if (chr == L'-')
		{
			is_numeric = FALSE;
			continue;
		}

		if (!IsCharAlphaNumericW (chr))
			return FALSE;

		if (!r_str_isdigit (chr))
			is_numeric = FALSE;
	}

	return labels >= 2;
}

// the caller dereferences the result
_Ret_maybenull_
static PR_STRING searchservice_getruleaddress (
	_In_opt_ PR_STRING value
)
{
	R_STRINGREF host, port;
	WCHAR buffer[0x100];
	ULONG_PTR length, close = 0, last_colon = 0;
	ULONG colons = 0;

	if (r_obj_isstringempty (value))
		return NULL;

	length = r_str_getlength2 (&value->sr);

	for (ULONG_PTR i = 0; i < length; i++)
	{
		if (value->buffer[i] == L',' || value->buffer[i] == DIVIDER_RULE[0] || value->buffer[i] == L'/' || value->buffer[i] <= L' ')
			return NULL;

		if (value->buffer[i] == L':')
		{
			colons += 1;
			last_colon = i;
		}
		else if (value->buffer[i] == L']' && !close)
		{
			close = i;
		}
	}

	host = value->sr;

	if (value->buffer[0] == L'[')
	{
		if (!close)
			return NULL;

		if (close + 1 < length)
		{
			if (value->buffer[close + 1] != L':')
				return NULL;

			r_obj_initializestringref_ex (&port, value->buffer + close + 2, (length - close - 2) * sizeof (WCHAR));

			if (!searchservice_isport (&port))
				return NULL;
		}

		r_obj_initializestringref_ex (&host, value->buffer + 1, (close - 1) * sizeof (WCHAR));
	}
	else if (colons == 1)
	{
		// more than one ':' is a bare ipv6 address without a port
		r_obj_initializestringref_ex (&port, value->buffer + last_colon + 1, (length - last_colon - 1) * sizeof (WCHAR));

		if (!searchservice_isport (&port))
			return NULL;

		r_obj_initializestringref_ex (&host, value->buffer, last_colon * sizeof (WCHAR));
	}

	length = r_str_getlength2 (&host);

	if (!length || length >= RTL_NUMBER_OF (buffer) || searchservice_isport (&host))
		return NULL;

	r_str_copystring (buffer, RTL_NUMBER_OF (buffer), &host);

	// a single address only; a range ("a-b") does not parse as one
	if (ParseNetworkString (buffer, NET_STRING_IP_ADDRESS | NET_STRING_IP_ADDRESS_NO_SCOPE, NULL, NULL, NULL) == ERROR_SUCCESS || searchservice_isdomain (&host))
		return r_obj_createstring2 (&host);

	return NULL;
}

// the caller dereferences the result
_Ret_maybenull_
static PR_STRING searchservice_getaddress (
	_In_ INT listview_id,
	_In_ INT column_id,
	_In_opt_ PR_STRING value
)
{
	if (r_obj_isstringempty (value))
		return NULL;

	if (searchservice_isaddresscolumn (listview_id, column_id))
		return r_obj_reference (value);

	if ((listview_id == IDC_RULES_SYSTEM || listview_id == IDC_RULES_CUSTOM) && column_id == LV_COLUMN_RULES_REMOTE)
		return searchservice_getruleaddress (value);

	return NULL;
}

// the caller dereferences the result
_Ret_maybenull_
static PR_STRING searchservice_getfilepath (
	_In_ HWND hwnd,
	_In_ INT listview_id,
	_In_ INT item_id
)
{
	PITEM_NETWORK ptr_network;
	PITEM_LOG ptr_log;
	PITEM_APP ptr_app;
	PR_STRING path = NULL;
	ULONG context;

	if (listview_id != IDC_APPS_PROGRAM && listview_id != IDC_NETWORK && listview_id != IDC_LOG)
		return NULL;

	ptr_app = rulesfile_getappitem (listview_getappcontext (hwnd, listview_id, item_id));

	if (ptr_app)
	{
		if (ptr_app->type == DATA_APP_REGULAR && ptr_app->real_path)
			path = r_obj_reference (ptr_app->real_path);

		r_obj_dereference (ptr_app);
	}
	else if (listview_id != IDC_APPS_PROGRAM)
	{
		context = (ULONG)listview_getcontextcode (r_listview_getitemlparam (hwnd, listview_id, item_id));

		if (listview_id == IDC_NETWORK)
		{
			ptr_network = netmon_getitem (context);

			if (ptr_network)
			{
				if (ptr_network->type == DATA_APP_REGULAR && ptr_network->path)
					path = r_obj_reference (ptr_network->path);

				r_obj_dereference (ptr_network);
			}
		}
		else
		{
			ptr_log = rulesfile_getlogitem (context);

			if (ptr_log)
			{
				if (ptr_log->path)
					path = r_obj_reference (ptr_log->path);

				r_obj_dereference (ptr_log);
			}
		}
	}

	if (path && (r_obj_isstringempty2 (path) || !r_fs_exists (&path->sr) || r_fs_isdirectory (&path->sr)))
		r_obj_clearreference ((PVOID_PTR)&path);

	return path;
}

static BOOLEAN searchservice_issearchablecolumn (
	_In_ INT listview_id,
	_In_ INT column_id,
	_In_opt_ PR_STRING value
)
{
	PR_STRING address;

	if (column_id == 0)
		return TRUE;

	if (searchservice_isaddresscolumn (listview_id, column_id))
		return TRUE;

	if (listview_id == IDC_RULES_BLOCKLIST)
		return column_id == LV_COLUMN_RULES_LOCAL;

	address = searchservice_getaddress (listview_id, column_id, value);

	if (!address)
		return FALSE;

	r_obj_dereference (address);

	return TRUE;
}

// ui thread only; cached so a refresh while the menu is open cannot change what is searched
static PR_STRING s_searchservice_menu_value = NULL;
static PR_STRING s_searchservice_menu_address = NULL;
static PR_STRING s_searchservice_menu_path = NULL;

// the entry ids are IDX_SEARCHSERVICE + the index in the whole list, not in the menu
VOID searchservice_addmenu (
	_In_ HMENU hmenu,
	_In_ HWND hwnd,
	_In_ INT listview_id,
	_In_ INT item_id,
	_In_ INT column_id
)
{
	PSEARCH_SERVICE service;
	PR_STRING value, title, path, address;
	PR_LIST services;
	HMENU hsubmenu;
	UINT count = 0;
	BOOLEAN is_novalue = TRUE;

	hsubmenu = CreatePopupMenu ();

	if (!hsubmenu)
		return;

	if (listview_id == IDC_NETWORK && column_id == LV_COLUMN_NETWORK_REMOTEHOST)
	{
		PITEM_NETWORK network = netmon_getitem ((ULONG)listview_getcontextcode (r_listview_getitemlparam (hwnd, listview_id, item_id)));
		value = network ? r_obj_referencesafe (_InterlockedCompareExchangePointer ((volatile PVOID_PTR)&network->remote_host_str, NULL, NULL)) : NULL;
		if (network)
			r_obj_dereference (network);
	}
	else if (listview_id == IDC_LOG && column_id == LV_COLUMN_LOG_REMOTEHOST)
	{
		PITEM_LOG log = rulesfile_getlogitem ((ULONG)listview_getcontextcode (r_listview_getitemlparam (hwnd, listview_id, item_id)));
		value = log ? r_obj_referencesafe (_InterlockedCompareExchangePointer ((volatile PVOID_PTR)&log->remote_host_str, NULL, NULL)) : NULL;
		if (log)
			r_obj_dereference (log);
	}
	else
	{
		value = r_listview_getitemtext (hwnd, listview_id, item_id, column_id);
	}

	if (column_id != 0 && (r_obj_isstringempty (value) || !searchservice_issearchablecolumn (listview_id, column_id, value)))
	{
		column_id = 0;

		r_obj_movereference ((PVOID_PTR)&value, r_listview_getitemtext (hwnd, listview_id, item_id, column_id));
	}

	// the history numbers the names of its rows ("3. app.exe"); the number is no part of the name
	if (listview_id == IDC_LOG && column_id == 0 && !r_obj_isstringempty (value))
	{
		ULONG_PTR length = value->length / sizeof (WCHAR);
		ULONG_PTR pos = 0;

		while (pos < length && value->buffer[pos] >= L'0' && value->buffer[pos] <= L'9')
			pos += 1;

		if (pos && pos + 1 < length && value->buffer[pos] == L'.' && value->buffer[pos + 1] == L' ')
			r_obj_movereference ((PVOID_PTR)&value, r_obj_createstring_ex (value->buffer + pos + 2, (length - pos - 2) * sizeof (WCHAR)));
	}

	path = searchservice_getfilepath (hwnd, listview_id, item_id);
	address = searchservice_getaddress (listview_id, column_id, value);

	// not with r_str_trimstring, which would write a terminator into the value the menu keeps
	if (value)
	{
		ULONG_PTR length = value->length / sizeof (WCHAR);
		ULONG_PTR dashes = 0;

		for (ULONG_PTR i = 0; i < length; i++)
		{
			if (value->buffer[i] == L'-')
			{
				dashes += 1;
			}
			else if (value->buffer[i] != L' ')
			{
				dashes = 2;
				break;
			}
		}

		is_novalue = (dashes <= 1);
	}

	services = searchservice_getlist ();

	if (services)
	{
		for (ULONG_PTR i = 0; i < r_obj_getlistsize (services); i++)
		{
			service = r_obj_getlistitem (services, i);

			if (!service || !service->is_enabled)
				continue;

			if (service->type == SEARCHSERVICE_TYPE_FILEHASH)
			{
				if (!path)
					continue;
			}
			else if (service->type == SEARCHSERVICE_TYPE_ADDRESS)
			{
				if (!address)
					continue;
			}

			r_menu_additem (hsubmenu, IDX_SEARCHSERVICE + (UINT)i, service->name->buffer);

			if (service->type == SEARCHSERVICE_TYPE_ALL && is_novalue)
				r_menu_enableitem (hsubmenu, IDX_SEARCHSERVICE + (UINT)i, FALSE, FALSE);

			count += 1;
		}

		r_obj_dereference (services);
	}

	title = menus_getvaluecaption (r_locale_getstring (IDS_SEARCHONLINE), value);

	r_menu_addsubmenu (hmenu, MAXUINT, hsubmenu, title ? title->buffer : r_locale_getstring (IDS_SEARCHONLINE));

	if (!count)
		r_menu_enableitem (hmenu, (UINT)GetMenuItemCount (hmenu) - 1, TRUE, FALSE);

	if (title)
		r_obj_dereference (title);

	r_obj_movereference ((PVOID_PTR)&s_searchservice_menu_value, value);
	r_obj_movereference ((PVOID_PTR)&s_searchservice_menu_address, address);
	r_obj_movereference ((PVOID_PTR)&s_searchservice_menu_path, path);
}

_Ret_maybenull_
static PR_STRING searchservice_encode (
	_In_ PR_STRINGREF value
)
{
	R_STRINGBUILDER sb;
	PR_BYTE utf8;
	WCHAR part[4];
	UCHAR chr;
	NTSTATUS status;

	status = r_str_utf16toutf8 (value, &utf8);

	if (!NT_SUCCESS (status))
		return NULL;

	r_obj_initializestringbuilder (&sb, 0x100);

	for (ULONG_PTR i = 0; i < utf8->length; i++)
	{
		chr = (UCHAR)utf8->buffer[i];

		if ((chr >= 'A' && chr <= 'Z') || (chr >= 'a' && chr <= 'z') || (chr >= '0' && chr <= '9') || chr == '-' || chr == '.' || chr == '_' || chr == '~')
		{
			part[0] = (WCHAR)chr;
			part[1] = UNICODE_NULL;
		}
		else
		{
			r_str_printf (part, RTL_NUMBER_OF (part), L"%%%02X", chr);
		}

		r_obj_appendstringbuilder (&sb, part);
	}

	r_obj_dereference (utf8);

	return r_obj_finalstringbuilder (&sb);
}

VOID searchservice_searchonline (
	_In_ HWND hwnd,
	_In_ ULONG_PTR service_index
)
{
	PSEARCH_SERVICE service;
	PR_STRING string = NULL, path = NULL, encoded, url;
	PR_LIST services;
	R_STRINGREF prefix_sr, suffix_sr;
	ULONG_PTR url_length;
	NTSTATUS status;

	services = searchservice_getlist ();

	if (!services)
		return;

	service = (service_index < r_obj_getlistsize (services)) ? r_obj_getlistitem (services, service_index) : NULL;

	if (!service)
		goto CleanupExit;

	if (service->type == SEARCHSERVICE_TYPE_FILEHASH)
	{
		if (!s_searchservice_menu_path)
			goto CleanupExit;

		path = r_obj_reference (s_searchservice_menu_path);

		status = r_crypt_getfilehash (BCRYPT_SHA256_ALGORITHM, &path->sr, NULL, &string);

		if (!NT_SUCCESS (status) || !string)
		{
			r_log_v (LOG_LEVEL_WARNING, NULL, TEXT (__FUNCTION__), status, L"Search online with %s: no SHA-256 of %s", service->name->buffer, path->buffer);

			messagebox_error (hwnd, r_locale_getstring (IDS_SEARCHSERVICES_HASHFAILED), status, path->buffer, ET_NATIVE);

			goto CleanupExit;
		}
	}
	else if (service->type == SEARCHSERVICE_TYPE_ADDRESS)
	{
		string = s_searchservice_menu_address ? r_obj_reference (s_searchservice_menu_address) : NULL;
	}
	else
	{
		string = s_searchservice_menu_value ? r_obj_reference (s_searchservice_menu_value) : NULL;
	}

	if (!string || r_obj_isstringempty2 (string))
		goto CleanupExit;

	encoded = searchservice_encode (&string->sr);

	if (!encoded)
		goto CleanupExit;

	// "%s" is there exactly once (searchservice_isvalid); the url is not used as a format
	// string, so a "%20" in it stays as it is
	url_length = service->url->length / sizeof (WCHAR);

	for (ULONG_PTR i = 0; i + 1 < url_length; i++)
	{
		if (service->url->buffer[i] != L'%' || service->url->buffer[i + 1] != L's')
			continue;

		r_obj_initializestringref_ex (&prefix_sr, service->url->buffer, i * sizeof (WCHAR));
		r_obj_initializestringref_ex (&suffix_sr, service->url->buffer + i + 2, (url_length - i - 2) * sizeof (WCHAR));

		url = r_obj_concatstringrefs (3, &prefix_sr, &encoded->sr, &suffix_sr);

		if (url)
		{
			if (path)
			{
				r_log_v (LOG_LEVEL_INFO, NULL, TEXT (__FUNCTION__), 0, L"Search online with %s: %s (SHA-256 %s of %s)", service->name->buffer, url->buffer, string->buffer, path->buffer);
			}
			else
			{
				r_log_v (LOG_LEVEL_INFO, NULL, TEXT (__FUNCTION__), 0, L"Search online with %s: %s", service->name->buffer, url->buffer);
			}

			r_shell_opendefault (url->buffer);

			r_obj_dereference (url);
		}

		break;
	}

	r_obj_dereference (encoded);

CleanupExit:

	if (string)
		r_obj_dereference (string);

	if (path)
		r_obj_dereference (path);

	r_obj_dereference (services);
}
