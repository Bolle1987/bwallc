// Copyright (c) 2027 Bolle - https://github.com/Bolle1987

#include "lib/routine.h"
#include "ui/options/resetall.h"
#include "res/resource.h"
#include "app/messages.h"
#include "core/config_keys.h"
#include "ui/help.h"
#include "ui/listview_text.h"
#include "ui/options/options_frame.h"
#include "ui/theme/theme.h"

#define RESETALL_PAGES_MAX 32
#define RESETALL_GROUP_PAGES 0
#define RESETALL_GROUP_OTHER 1
#define RESETALL_ITEM_OTHER 0x10000 // lparam of the other parts: RESETALL_ITEM_OTHER + RESETALL_*

// the choice of the last "Reset all" (ui thread only)
static LONG s_resetall_pages[RESETALL_PAGES_MAX] = {0};
static ULONG s_resetall_pages_count = 0;
static BOOLEAN s_resetall_other[RESETALL_OTHER_COUNT] = {0};

BOOLEAN resetall_isselected (
	_In_ ULONG part
)
{
	if (part >= RESETALL_OTHER_COUNT)
		return FALSE;

	return s_resetall_other[part];
}

static BOOLEAN NTAPI resetall_ispage (
	_In_ LONG dlg_id
)
{
	for (ULONG i = 0; i < s_resetall_pages_count; i++)
	{
		if (s_resetall_pages[i] == dlg_id)
			return TRUE;
	}

	return FALSE;
}

// "Reset all" reads and writes the ini directly: the config table holds only hashes of the names,
// so it cannot list keys or sections, and r_config cannot remove a whole section
static LPWSTR resetall_getkeys (
	_In_ LPCWSTR section,
	_In_ LPCWSTR path
)
{
	LPWSTR buffer;
	ULONG buffer_length = 0x4000;
	ULONG length;

	// GetPrivateProfileString returns size - 2 when the buffer was too small
	for (ULONG attempt = 0; attempt < 4; attempt++)
	{
		buffer = r_mem_allocate (buffer_length * sizeof (WCHAR));

		length = GetPrivateProfileStringW (section, NULL, NULL, buffer, buffer_length, path);

		if (length < buffer_length - 2)
			return buffer;

		r_mem_free (buffer);

		buffer_length *= 4;
	}

	return NULL;
}

static VOID NTAPI resetall_resetother (VOID)
{
	LPCWSTR view_keys[] = {CFG_TAB_STYLE, CFG_TAB_USE_ACCENT, CFG_TAB_ICONS, CFG_TAB_TITLES, CFG_TAB_POSITION, CFG_TAB_INDICATOR, CFG_OPTIONS_GROUP_STYLE, CFG_ICON_SIZE, CFG_ICONS_HIDDEN, CFG_FONT, CFG_USERRULES_SPLIT, CFG_LOG_TAB_HIDDEN, CFG_TRUSTED_TAB_SHOWN, CFG_TRUSTED_TAB_AUTO_HIDE};
	PR_STRING path;
	PR_STRING prefix;
	LPWSTR buffer;
	LPWSTR name;

	if (s_resetall_other[RESETALL_VIEW])
	{
		for (ULONG_PTR i = 0; i < RTL_NUMBER_OF (view_keys); i++)
			r_config_setstring (view_keys[i], NULL, NULL);
	}

	// the ticks of the Windows Firewall questions
	if (s_resetall_other[RESETALL_CONFIRMATIONS])
	{
		r_config_setstring (CFG_WF_DISABLE_ON_START, NULL, NULL);
		r_config_setstring (CFG_WF_ENABLE_ON_STOP, NULL, NULL);
	}

	path = r_app_getconfigpath ();

	if (!path)
		return;

	// the removals below go straight through WritePrivateProfileStringW, which misses the first
	// section of a file with the UTF-8 BOM; on failure they go into the file as it is
	r_config_preparefile (path);

	// the lists keep their columns in a section each ([<name>\listview\<id>]), removed whole
	if (s_resetall_other[RESETALL_COLUMNS])
	{
		buffer = resetall_getkeys (NULL, path->buffer); // NULL section: the section names

		if (buffer)
		{
			prefix = r_obj_concatstrings (3, r_app_getnameshort (), L"\\", CFG_SECTION_LISTVIEW_PREFIX);

			for (name = buffer; *name; name += wcslen (name) + 1)
			{
				if (_wcsnicmp (name, prefix->buffer, prefix->length / sizeof (WCHAR)) == 0)
					WritePrivateProfileStringW (name, NULL, NULL, path->buffer);
			}

			r_obj_dereference (prefix);
			r_mem_free (buffer);
		}
	}

	if (s_resetall_other[RESETALL_CONFIRMATIONS])
	{
		buffer = resetall_getkeys (r_app_getnameshort (), path->buffer);

		if (buffer)
		{
			for (name = buffer; *name; name += wcslen (name) + 1)
			{
				if (_wcsnicmp (name, CFG_CONFIRM_PREFIX, RTL_NUMBER_OF (CFG_CONFIRM_PREFIX) - 1) == 0)
					WritePrivateProfileStringW (r_app_getnameshort (), name, NULL, path->buffer);
			}

			r_mem_free (buffer);
		}
	}
}

static VOID resetall_updatebutton (
	_In_ HWND hwnd
)
{
	BOOLEAN is_any = FALSE;
	INT count;

	count = r_listview_getitemcount (hwnd, IDC_RESETALL_LIST);

	for (INT i = 0; i < count; i++)
	{
		if (r_listview_isitemchecked (hwnd, IDC_RESETALL_LIST, i))
		{
			is_any = TRUE;
			break;
		}
	}

	r_ctrl_enable (hwnd, IDC_RESETALL_OK, is_any);
}

static VOID resetall_savechoice (
	_In_ HWND hwnd
)
{
	LPARAM lparam;
	INT count;

	s_resetall_pages_count = 0;

	RtlZeroMemory (s_resetall_other, sizeof (s_resetall_other));

	count = r_listview_getitemcount (hwnd, IDC_RESETALL_LIST);

	for (INT i = 0; i < count; i++)
	{
		if (!r_listview_isitemchecked (hwnd, IDC_RESETALL_LIST, i))
			continue;

		lparam = r_listview_getitemlparam (hwnd, IDC_RESETALL_LIST, i);

		if (lparam >= RESETALL_ITEM_OTHER)
		{
			if (lparam - RESETALL_ITEM_OTHER < RESETALL_OTHER_COUNT)
				s_resetall_other[lparam - RESETALL_ITEM_OTHER] = TRUE;
		}
		else if (s_resetall_pages_count < RTL_NUMBER_OF (s_resetall_pages))
		{
			s_resetall_pages[s_resetall_pages_count++] = (LONG)lparam;
		}
	}
}

static VOID resetall_fill (
	_In_ HWND hwnd
)
{
	LPWSTR other_ids[] = {IDS_RESETALL_VIEW, IDS_RESETALL_COLUMNS, IDS_RESETALL_CONFIRMATIONS};
	PR_OPTIONS_PAGE ptr_page;
	INT item_id = 0;

	C_ASSERT (RTL_NUMBER_OF (other_ids) == RESETALL_OTHER_COUNT);

	r_listview_setstyle (hwnd, IDC_RESETALL_LIST, LVS_EX_DOUBLEBUFFER | LVS_EX_FULLROWSELECT | LVS_EX_CHECKBOXES, TRUE);

	r_listview_addcolumn (hwnd, IDC_RESETALL_LIST, 0, L"", -100, LVCFMT_LEFT);

	r_listview_addgroup (hwnd, IDC_RESETALL_LIST, RESETALL_GROUP_PAGES, r_locale_getstring (IDS_OPTIONS), 0, 0, 0);
	r_listview_addgroup (hwnd, IDC_RESETALL_LIST, RESETALL_GROUP_OTHER, r_locale_getstring (IDS_RESETALL_GROUP_OTHER), 0, 0, 0);

	for (ULONG_PTR i = 0; i < r_obj_getarraysize (options_frame_getpagelist ()); i++)
	{
		ptr_page = r_obj_getarrayitem (options_frame_getpagelist (), i);

		if (!ptr_page)
			continue;

		r_listview_additem (hwnd, IDC_RESETALL_LIST, item_id, r_locale_getstring (ptr_page->locale_id), I_IMAGENONE, RESETALL_GROUP_PAGES, (LPARAM)ptr_page->dlg_id);
		r_listview_setitemcheck (hwnd, IDC_RESETALL_LIST, item_id, TRUE);

		item_id += 1;
	}

	for (ULONG i = 0; i < RESETALL_OTHER_COUNT; i++)
	{
		r_listview_additem (hwnd, IDC_RESETALL_LIST, item_id, r_locale_getstring (other_ids[i]), I_IMAGENONE, RESETALL_GROUP_OTHER, (LPARAM)(RESETALL_ITEM_OTHER + i));
		r_listview_setitemcheck (hwnd, IDC_RESETALL_LIST, item_id, TRUE);

		item_id += 1;
	}
}

static VOID resetall_growby (
	_In_ HWND hwnd,
	_In_ HWND hlistview,
	_In_ LONG delta
)
{
	RECT rect_window;
	RECT rect_ctrl;
	HWND hctrl;
	INT ctrl_ids[] = {IDC_RESETALL_OK, IDC_CLOSE};

	if (!delta || !GetWindowRect (hwnd, &rect_window) || !GetWindowRect (hlistview, &rect_ctrl))
		return;

	MapWindowPoints (HWND_DESKTOP, hwnd, (PPOINT)&rect_ctrl, 2);

	SetWindowPos (hlistview, NULL, 0, 0, rect_ctrl.right - rect_ctrl.left, rect_ctrl.bottom - rect_ctrl.top + delta, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);

	for (ULONG_PTR i = 0; i < RTL_NUMBER_OF (ctrl_ids); i++)
	{
		hctrl = GetDlgItem (hwnd, ctrl_ids[i]);

		if (!hctrl || !GetWindowRect (hctrl, &rect_ctrl))
			continue;

		MapWindowPoints (HWND_DESKTOP, hwnd, (PPOINT)&rect_ctrl, 2);

		SetWindowPos (hctrl, NULL, rect_ctrl.left, rect_ctrl.top + delta, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
	}

	SetWindowPos (hwnd, NULL, 0, 0, rect_window.right - rect_window.left, rect_window.bottom - rect_window.top + delta, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
}

// positive = too short, negative = room to spare; FALSE when the entry has no rectangle yet
static BOOLEAN resetall_getshortfall (
	_In_ HWND hwnd,
	_In_ HWND hlistview,
	_In_ INT count,
	_Out_ PLONG shortfall
)
{
	RECT rect_client;
	RECT rect_item = {0};

	*shortfall = 0;

	if (!GetClientRect (hlistview, &rect_client))
		return FALSE;

	rect_item.left = LVIR_BOUNDS;

	if (!SendMessageW (hlistview, LVM_GETITEMRECT, (WPARAM)(count - 1), (LPARAM)&rect_item))
		return FALSE;

	*shortfall = rect_item.bottom + r_dc_getdpi (6, r_dc_getwindowdpi (hwnd)) - rect_client.bottom;

	return TRUE;
}

static VOID resetall_fitlist (
	_In_ HWND hwnd
)
{
	MONITORINFO monitor_info = {0};
	RECT rect_client;
	RECT rect_window;
	HWND hlistview;
	LONG shortfall;
	LONG room;
	INT count;

	hlistview = GetDlgItem (hwnd, IDC_RESETALL_LIST);

	if (!hlistview)
		return;

	count = r_listview_getitemcount (hwnd, IDC_RESETALL_LIST);

	// measured again while the list still scrolls: it may lay out its groups anew once it grew
	for (INT attempt = 0; attempt < 3 && count > 0; attempt++)
	{
		if (attempt && !(GetWindowLongPtrW (hlistview, GWL_STYLE) & WS_VSCROLL))
			break;

		if (!GetWindowRect (hwnd, &rect_window) || !resetall_getshortfall (hwnd, hlistview, count, &shortfall))
			break;

		monitor_info.cbSize = sizeof (monitor_info);

		if (GetMonitorInfoW (MonitorFromWindow (hwnd, MONITOR_DEFAULTTONEAREST), &monitor_info))
		{
			room = (monitor_info.rcWork.bottom - monitor_info.rcWork.top) - (rect_window.bottom - rect_window.top);

			shortfall = min (shortfall, room);
		}

		if (shortfall <= 0)
			break;

		resetall_growby (hwnd, hlistview, shortfall);
	}

	// room to spare under the last entry goes, unless the list would scroll again without it
	if (count > 0 && !(GetWindowLongPtrW (hlistview, GWL_STYLE) & WS_VSCROLL) && resetall_getshortfall (hwnd, hlistview, count, &shortfall) && shortfall < 0)
	{
		resetall_growby (hwnd, hlistview, shortfall);

		if (GetWindowLongPtrW (hlistview, GWL_STYLE) & WS_VSCROLL)
			resetall_growby (hwnd, hlistview, -shortfall);
	}

	if (GetClientRect (hlistview, &rect_client))
		SendMessageW (hlistview, LVM_SETCOLUMNWIDTH, 0, rect_client.right);
}

static INT_PTR CALLBACK resetall_dlgproc (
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
			r_ctrl_setstring (hwnd, 0, r_locale_getstring (IDS_RESETALL));
			r_ctrl_setstring (hwnd, IDC_RESETALL_HINT, r_locale_getstring (IDS_RESETALL_HINT));
			r_ctrl_setstring (hwnd, IDC_RESETALL_OK, r_locale_getstring (IDS_RESET));
			r_ctrl_setstring (hwnd, IDC_CLOSE, r_locale_getstring (IDS_CANCEL));

			resetall_fill (hwnd);

			theme_initialize (hwnd, r_theme_isenabled ());

			resetall_updatebutton (hwnd);

			// the height of the rows is only final once the list has its font and has laid out its
			// groups; the window is not visible before the queue is empty, so this runs first
			PostMessageW (hwnd, RESETALL_MSG_FIT, 0, 0);

			break;
		}

		case RESETALL_MSG_FIT:
		{
			resetall_fitlist (hwnd);

			r_wnd_center (hwnd, GetParent (hwnd));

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

		case WM_SETTINGCHANGE:
		{
			r_wnd_message_settingchange (hwnd, wparam, lparam);
			break;
		}

		case WM_NOTIFY:
		{
			LPNMHDR nmlp = (LPNMHDR)lparam;

			if (nmlp->idFrom == IDC_RESETALL_LIST && nmlp->code == NM_CUSTOMDRAW)
			{
				SetWindowLongPtrW (hwnd, DWLP_MSGRESULT, listview_text_hidecolumnend ((LPNMLVCUSTOMDRAW)lparam, CDRF_DODEFAULT));

				return TRUE;
			}

			if (nmlp->idFrom == IDC_RESETALL_LIST && nmlp->code == LVN_ITEMCHANGED && (((LPNMLISTVIEW)lparam)->uChanged & LVIF_STATE))
				resetall_updatebutton (hwnd);

			break;
		}

		case WM_HELP:
		{
			help_opencontext (HELP_CONTEXT_DIALOG, IDD_RESETALL);

			SetWindowLongPtrW (hwnd, DWLP_MSGRESULT, TRUE);

			return TRUE;
		}

		case WM_CLOSE:
		{
			EndDialog (hwnd, FALSE);
			break;
		}

		case WM_COMMAND:
		{
			switch (LOWORD (wparam))
			{
				case IDOK:
				case IDC_RESETALL_OK:
				{
					if (!IsWindowEnabled (GetDlgItem (hwnd, IDC_RESETALL_OK)))
						break;

					resetall_savechoice (hwnd);

					EndDialog (hwnd, TRUE);

					break;
				}

				case IDCANCEL:
				case IDC_CLOSE:
				{
					EndDialog (hwnd, FALSE);
					break;
				}
			}

			break;
		}
	}

	return FALSE;
}

static BOOLEAN NTAPI resetall_ask (
	_In_opt_ HWND hwnd
)
{
	return r_wnd_createmodalwindow (r_sys_getimagebase (), MAKEINTRESOURCE (IDD_RESETALL), hwnd, &resetall_dlgproc, NULL) == TRUE;
}

static R_OPTIONS_RESETALL_CALLBACKS s_resetall_callbacks = {
	&resetall_ask,
	&resetall_ispage,
	&resetall_resetother,
};

VOID resetall_register ()
{
	options_frame_setresetall (&s_resetall_callbacks);
}
