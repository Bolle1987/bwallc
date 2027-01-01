// Copyright (c) 2027 Bolle - https://github.com/Bolle1987

#include "lib/routine.h"
#include "ui/options/options_protocols.h"
#include "res/resource.h"
#include "core/config_keys.h"
#include "core/rules_xml.h"
#include "ui/editor/editor.h"
#include "ui/listview.h"

// the IPv6 extension headers are grayed and cannot be checked, they never match on bwall classic's
// layers; protocols_offered holds the choice while the page exists (ui thread only)
#define PROTOCOLS_GROUP_ACTIVE 1
#define PROTOCOLS_GROUP_INACTIVE 2

BOOLEAN protocols_offered[PROTOCOLS_COUNT] = {0};
INT protocols_sort_column = -1; // -1 = none clicked yet (by number, no arrow), 0 = number, 1 = name
BOOLEAN protocols_sort_descend = FALSE;

static INT CALLBACK options_protocols_compare (
	_In_ LPARAM lparam1,
	_In_ LPARAM lparam2,
	_In_ LPARAM lparam
)
{
	LPCWSTR name1;
	LPCWSTR name2;
	INT result = 0;

	UNREFERENCED_PARAMETER (lparam);

	if (protocols_sort_column == 1)
	{
		name1 = rules_xml_getprotoname ((ULONG)lparam1, AF_UNSPEC, NULL);
		name2 = rules_xml_getprotoname ((ULONG)lparam2, AF_UNSPEC, NULL);

		// numbers without a name stay after the named ones in either direction
		if (!name1 != !name2)
			return name1 ? -1 : 1;

		if (name1 && name2)
			result = _wcsicmp (name1, name2);
	}

	if (!result)
		result = (lparam1 < lparam2) ? -1 : ((lparam1 > lparam2) ? 1 : 0);

	return protocols_sort_descend ? -result : result;
}

VOID options_protocols_sort (
	_In_ HWND hwnd
)
{
	r_wnd_sendmessage (hwnd, IDC_PROTOCOLS, LVM_SORTITEMS, 0, (LPARAM)&options_protocols_compare);

	for (INT i = 0; i < 2; i++)
		r_listview_setcolumnsortindex (hwnd, IDC_PROTOCOLS, i, (i == protocols_sort_column) ? (protocols_sort_descend ? -1 : 1) : 0);
}

static VOID options_protocols_setname (
	_In_ HWND hwnd,
	_In_ INT item_id,
	_In_ UINT8 proto
)
{
	WCHAR buffer[0x100] = {0};
	LPCWSTR proto_name;

	proto_name = rules_xml_getprotoname (proto, AF_UNSPEC, NULL);

	if (proto_name)
		r_str_printf (buffer, RTL_NUMBER_OF (buffer), editor_protocol_isextheader (proto) ? L"%s *" : L"%s", proto_name);

	r_listview_setitem (hwnd, IDC_PROTOCOLS, item_id, 1, buffer, I_DEFAULT, I_DEFAULT, I_DEFAULT);
}

VOID options_protocols_fill (
	_In_ HWND hwnd
)
{
	WCHAR buffer[0x10];
	BOOLEAN is_hideuncommon;
	BOOLEAN is_groupview;
	INT item_id = 0;

	is_hideuncommon = r_config_getboolean (CFG_EDITOR_PROTOCOLS_HIDE_UNCOMMON, TRUE, NULL);
	is_groupview = r_config_getboolean (CFG_EDITOR_PROTOCOLS_GROUP_BY_STATUS, TRUE, NULL);

	listview_lock (hwnd, IDC_PROTOCOLS);

	r_listview_deleteallitems (hwnd, IDC_PROTOCOLS);
	r_listview_deleteallgroups (hwnd, IDC_PROTOCOLS);

	r_wnd_sendmessage (hwnd, IDC_PROTOCOLS, LVM_ENABLEGROUPVIEW, (WPARAM)is_groupview, 0);

	if (is_groupview)
	{
		r_listview_addgroup (hwnd, IDC_PROTOCOLS, PROTOCOLS_GROUP_ACTIVE, r_locale_getstring (IDS_PROTOCOLS_GROUP_ACTIVE), 0, 0, 0);
		r_listview_addgroup (hwnd, IDC_PROTOCOLS, PROTOCOLS_GROUP_INACTIVE, r_locale_getstring (IDS_PROTOCOLS_GROUP_INACTIVE), 0, 0, 0);
	}

	for (INT i = 1; i < PROTOCOLS_COUNT; i++)
	{
		if (is_hideuncommon && !protocols_offered[i] && !rules_xml_getprotoname (i, AF_UNSPEC, NULL))
			continue;

		r_str_printf (buffer, RTL_NUMBER_OF (buffer), L"%d", i);

		r_listview_additem (hwnd, IDC_PROTOCOLS, item_id, buffer, I_DEFAULT, is_groupview ? (protocols_offered[i] ? PROTOCOLS_GROUP_ACTIVE : PROTOCOLS_GROUP_INACTIVE) : I_DEFAULT, (LPARAM)i);

		options_protocols_setname (hwnd, item_id, (UINT8)i);

		r_listview_setitemcheck (hwnd, IDC_PROTOCOLS, item_id, protocols_offered[i]);

		item_id += 1;
	}

	options_protocols_sort (hwnd);

	listview_unlock (hwnd, IDC_PROTOCOLS);
}

VOID options_protocols_ontoggle (
	_In_ HWND hwnd,
	_In_ INT item_id,
	_In_ LPARAM proto,
	_In_ BOOLEAN is_enabled
)
{
	if (proto <= 0 || proto >= PROTOCOLS_COUNT)
		return;

	protocols_offered[proto] = is_enabled;

	editor_protocol_save (protocols_offered);

	// the row moves to the other group; the order stays sorted since it keeps its index
	if (r_listview_isgroupviewenabled (hwnd, IDC_PROTOCOLS))
	{
		listview_lock (hwnd, IDC_PROTOCOLS);

		r_listview_setitem (hwnd, IDC_PROTOCOLS, item_id, 0, NULL, I_DEFAULT, is_enabled ? PROTOCOLS_GROUP_ACTIVE : PROTOCOLS_GROUP_INACTIVE, I_DEFAULT);

		listview_unlock (hwnd, IDC_PROTOCOLS);
	}
}

VOID options_protocols_init (
	_In_ HWND hwnd
)
{
	r_listview_setstyle (hwnd, IDC_PROTOCOLS, LVS_EX_DOUBLEBUFFER | LVS_EX_FULLROWSELECT | LVS_EX_INFOTIP | LVS_EX_LABELTIP | LVS_EX_CHECKBOXES, FALSE);

	r_listview_deleteallcolumns (hwnd, IDC_PROTOCOLS);

	r_listview_addcolumn (hwnd, IDC_PROTOCOLS, 0, r_locale_getstring (IDS_PROTOCOLS_COLUMN_NUMBER), 0, LVCFMT_LEFT);
	r_listview_addcolumn (hwnd, IDC_PROTOCOLS, 1, r_locale_getstring (IDS_PROTOCOLS_COLUMN_NAME), 0, LVCFMT_LEFT);

	listview_setfitlastcolumn (hwnd, IDC_PROTOCOLS);

	r_ctrl_checkbutton (hwnd, IDC_PROTOCOLS_HIDEUNCOMMON_CHK, r_config_getboolean (CFG_EDITOR_PROTOCOLS_HIDE_UNCOMMON, TRUE, NULL));
	r_ctrl_checkbutton (hwnd, IDC_PROTOCOLS_GROUPBYSTATUS_CHK, r_config_getboolean (CFG_EDITOR_PROTOCOLS_GROUP_BY_STATUS, TRUE, NULL));

	editor_protocol_load (protocols_offered);

	options_protocols_fill (hwnd);

	// once per page, a reset runs this again
	if (!SendDlgItemMessageW (hwnd, IDC_PROTOCOLS_SELECTALL, BM_GETIMAGE, IMAGE_ICON, 0))
	{
		HWND htip;

		editor_setbuttonicon (hwnd, IDC_PROTOCOLS_SELECTALL, IDP_CHECK_BOX, IDP_CHECK_BOX_GREY);
		editor_setbuttonicon (hwnd, IDC_PROTOCOLS_SELECTNONE, IDP_CHECK_BOX_UNCHECK, IDP_CHECK_BOX_UNCHECK_GREY);

		htip = r_ctrl_createtip (hwnd);

		if (htip)
		{
			r_ctrl_settiptext (htip, hwnd, IDC_PROTOCOLS_SELECTALL, LPSTR_TEXTCALLBACK);
			r_ctrl_settiptext (htip, hwnd, IDC_PROTOCOLS_SELECTNONE, LPSTR_TEXTCALLBACK);
		}
	}

	// the columns were just recreated with width 0, size them to the listview (resizecolumns)
	r_wnd_sendmessage (hwnd, 0, WM_SIZE, 0, 0);
}
