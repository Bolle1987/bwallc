// Copyright (c) 2027 Bolle - https://github.com/Bolle1987
// simplewall: Copyright (c) 2016-2026 Henry++

#include "lib/routine.h"
#include "ui/toolbar.h"
#include "res/resource.h"
#include "app/instance.h"
#include "app/main.h"
#include "app/messages.h"
#include "core/config_keys.h"
#include "core/events.h"
#include "core/model.h"
#include "core/rulesfile.h"
#include "core/state.h"
#include "wfp/wfp.h"
#include "ui/config.h"
#include "ui/ctrlhelpers.h"
#include "ui/listview.h"
#include "ui/lockdown.h"
#include "ui/logview.h"
#include "ui/menus.h"
#include "ui/search.h"
#include "ui/shortcuts.h"
#include "ui/tabs.h"
#include "ui/theme/theme.h"

LPCWSTR toolbar_getstateaction (
	_In_ ENUM_INSTALL_TYPE install_type
)
{
	switch (install_type)
	{
		case INSTALL_DISABLED:
		{
			return r_locale_getstring (IDS_TRAY_START);
		}

		case INSTALL_ENABLED:
		case INSTALL_ENABLED_TEMPORARY:
		{
			return r_locale_getstring (IDS_TRAY_STOP);
		}

		default:
		{
			return NULL;
		}
	}
}

HBITMAP toolbar_getstatebitmap (
	_In_ ENUM_INSTALL_TYPE install_type
)
{
	switch (install_type)
	{
		case INSTALL_DISABLED:
		{
			return config.hbmp_enable;
		}

		case INSTALL_ENABLED:
		case INSTALL_ENABLED_TEMPORARY:
		{
			return config.hbmp_disable;
		}

		default:
		{
			return NULL;
		}
	}
}

LONG toolbar_getstateicon (
	_In_ ENUM_INSTALL_TYPE install_type
)
{
	switch (install_type)
	{
		case INSTALL_DISABLED:
		{
			return IDI_INACTIVE;
		}

		case INSTALL_ENABLED:
		case INSTALL_ENABLED_TEMPORARY:
		{
			return IDI_ACTIVE;
		}

		default:
		{
			return IDI_INACTIVE;
		}
	}
}

LPCWSTR toolbar_getstatelocale (
	_In_ ENUM_INSTALL_TYPE install_type
)
{
	switch (install_type)
	{
		case INSTALL_DISABLED:
		{
			return r_locale_getstring (IDS_STATUS_FILTERS_INACTIVE);
		}

		case INSTALL_ENABLED:
		{
			return r_locale_getstring (IDS_STATUS_FILTERS_ACTIVE);
		}

		case INSTALL_ENABLED_TEMPORARY:
		{
			return r_locale_getstring (IDS_STATUS_FILTERS_ACTIVE_TEMP);
		}

		default:
		{
			return NULL;
		}
	}
}

VOID toolbar_showbusy (
	_In_opt_ HWND hwnd
)
{
	HMENU hmenu;
	BOOLEAN is_busy;

	if (!hwnd)
		return;

	is_busy = wfp_isbusy ();

	r_toolbar_enablebutton (config.hrebar, IDC_TOOLBAR, IDM_TRAY_START, !is_busy);

	hmenu = GetMenu (hwnd);

	if (hmenu)
		EnableMenuItem (hmenu, IDM_REFRESH, MF_BYCOMMAND | (is_busy ? MF_GRAYED : MF_ENABLED));

	r_status_settext (hwnd, IDC_STATUSBAR, 0, is_busy ? r_locale_getstring (IDS_STATUS_FILTERS_PROCESSING) : toolbar_getstatelocale (wfp_getinstalltype ()));
}

VOID toolbar_onmodelevent (
	_In_ HWND hwnd,
	_In_ UINT msg,
	_In_ ULONG_PTR change,
	_In_ ULONG_PTR id
)
{
	if (msg == WM_MODEL_NETEVENTS)
	{
		if (change == MODEL_CHANGE_CHANGED)
			r_toolbar_enablebutton (config.hrebar, IDC_TOOLBAR, IDM_ENABLENOTIFICATIONS_CHK, !!id);

		return;
	}

	if (msg != WM_MODEL_FILTERS)
		return;

	if (change == MODEL_CHANGE_CHANGED)
		toolbar_showbusy (hwnd);
	else if (change == MODEL_CHANGE_RESET)
		toolbar_setinterfacestate (hwnd, r_dc_getwindowdpi (hwnd));
}

#define STATUS_POLL_INTERVAL_MSEC 3000

VOID toolbar_status_startpolling (
	_In_ HWND hwnd
)
{
	SetTimer (hwnd, TIMERID_STATUS_POLL, STATUS_POLL_INTERVAL_MSEC, NULL);
}

static volatile LONG s_status_refresh_pending = 0;

VOID toolbar_status_queuerefresh (
	_In_ HWND hwnd
)
{
	_InterlockedExchange (&s_status_refresh_pending, 1);

	// re-arming a running timer with the same id restarts its countdown
	if (!SetTimer (hwnd, TIMERID_STATUS_REFRESH, STATUS_REFRESH_DEBOUNCE_MSEC, NULL))
	{
		_InterlockedExchange (&s_status_refresh_pending, 0);

		toolbar_refreshstatus (hwnd);
	}
}

BOOLEAN toolbar_status_ontimer (
	_In_ HWND hwnd,
	_In_ ULONG_PTR timer_id
)
{
	static ENUM_INSTALL_TYPE last_install_type = INSTALL_DISABLED;
	static BOOLEAN is_seeded = FALSE;

	ENUM_INSTALL_TYPE install_type;

	if (timer_id == TIMERID_STATUS_REFRESH)
	{
		KillTimer (hwnd, TIMERID_STATUS_REFRESH);

		if (_InterlockedExchange (&s_status_refresh_pending, 0))
			toolbar_refreshstatus (hwnd);

		return TRUE;
	}

	if (timer_id != TIMERID_STATUS_POLL)
		return FALSE;

	// our own transitions are redrawn by the apply path once they finish
	if (wfp_isfiltersapplying ())
		return TRUE;

	// -install or -uninstall in a second process replaced or removed every filter, and the
	// ids this instance tracks point to nothing (instance_createfiltersevent); left signalled
	// while an apply runs, so it is taken up on a later tick
	if (instance_isfilterschanged ())
		main_resyncfilters (hwnd);

	install_type = wfp_getinstalltype ();

	if (is_seeded && install_type == last_install_type)
		return TRUE;

	last_install_type = install_type;
	is_seeded = TRUE;

	toolbar_setinterfacestate (hwnd, r_dc_getwindowdpi (hwnd));

	return TRUE;
}

VOID toolbar_setinterfacestate (
	_In_ HWND hwnd,
	_In_ LONG dpi_value
)
{
	ENUM_INSTALL_TYPE install_type;
	HICON hico_big, hico_small;
	LONG icon_id, icon_large, icon_small;
	BOOLEAN is_filtersinstalled;

	install_type = wfp_getinstalltype ();
	is_filtersinstalled = (install_type != INSTALL_DISABLED);

	// every change of the filter state comes through here, from this window, from -install or
	// -uninstall in another process (main_resyncfilters) and from the poll
	config_onfiltersstate (is_filtersinstalled);

	icon_small = r_dc_getsystemmetrics (SM_CXSMICON, dpi_value);
	icon_large = r_dc_getsystemmetrics (SM_CXICON, dpi_value);

	icon_id = toolbar_getstateicon (install_type);

	hico_small = r_sys_loadsharedicon (r_sys_getimagebase (), MAKEINTRESOURCE (icon_id), icon_small);
	hico_big = r_sys_loadsharedicon (r_sys_getimagebase (), MAKEINTRESOURCE (icon_id), icon_large);

	r_wnd_seticon (hwnd, hico_small, hico_big);

	toolbar_showbusy (hwnd);

	// the caption shows the state; the tooltip names the action (TBN_GETINFOTIP in mainwnd.c)
	r_toolbar_setbutton (config.hrebar, IDC_TOOLBAR, IDM_TRAY_START, r_locale_getstring (is_filtersinstalled ? IDS_TOOLBAR_FILTERS_ON : IDS_TOOLBAR_FILTERS_OFF), BTNS_BUTTON | BTNS_SHOWTEXT, 0, is_filtersinstalled ? TOOLBAR_IMAGE_SHIELD_ENABLE : TOOLBAR_IMAGE_SHIELD_DISABLE);

	// its width comes from its semibold caption, which the toolbar does not measure
	toolbar_setswitchwidth ();

	theme_settoolbarstyle (config.htoolbar, IDM_TRAY_START, is_filtersinstalled);

	InvalidateRect (GetDlgItem (hwnd, IDC_STATUSBAR), NULL, TRUE);

	// the caption may have changed the width of the toolbar
	toolbar_setsearchposition (hwnd);

	toolbar_settrayicon (hwnd, install_type);

	toolbar_setlockdownstate ();

	tabs_updatetrusted (hwnd);

	logview_resetemptytext (hwnd);
}

VOID toolbar_settrayicon (
	_In_ HWND hwnd,
	_In_ ENUM_INSTALL_TYPE install_type
)
{
	ENUM_LOCKDOWN_MODE lockdown_mode;
	HICON current_handle, new_handle, hoverlay;
	PR_STRING tooltip = NULL, state_text;
	LONG icon_id, icon_size;

	icon_size = r_dc_getsystemmetrics (SM_CXSMICON, r_dc_gettaskbardpi ());
	icon_id = toolbar_getstateicon (install_type);

	// keep the old icon alive until the new one is loaded and handed to the tray, then
	// swap unconditionally: a compare-exchange would leak the new handle and destroy a
	// handle that is still installed whenever the slot was refilled in the meantime
	r_sys_loadicon (r_sys_getimagebase (), MAKEINTRESOURCE (icon_id), icon_size, &new_handle);

	lockdown_mode = lockdown_getmode ();

	if (lockdown_mode != LOCKDOWN_NORMAL)
	{
		if (new_handle)
		{
			hoverlay = lockdown_createicon (new_handle, icon_size, lockdown_mode);

			if (hoverlay)
			{
				DestroyIcon (new_handle);

				new_handle = hoverlay;
			}
		}

		state_text = lockdown_getstatetext (lockdown_mode);

		tooltip = r_obj_concatstrings (3, r_app_getname (), L" \x2013 ", state_text->buffer);

		r_obj_dereference (state_text);
	}

	r_tray_setinfo (hwnd, &GUID_TrayIcon, new_handle, tooltip ? tooltip->buffer : r_app_getname ());

	if (tooltip)
		r_obj_dereference (tooltip);

	current_handle = (HICON)_InterlockedExchangePointer ((volatile PVOID_PTR)&config.htray_icon, new_handle);

	if (current_handle)
		DestroyIcon (current_handle);
}

VOID toolbar_createtrayicon (
	_In_ HWND hwnd
)
{
	ENUM_INSTALL_TYPE install_type;
	HICON hicon = NULL;
	LONG icon_size;

	install_type = wfp_getinstalltype ();
	icon_size = r_dc_getsystemmetrics (SM_CXSMICON, r_dc_gettaskbardpi ());

	// Windows 11 keeps the icon given here for the head of every notification, so it gets the
	// program icon; the state icon follows right after
	r_sys_loadicon (r_sys_getimagebase (), MAKEINTRESOURCE (IDI_MAIN), icon_size, &hicon);

	config.is_tray_registered = NT_SUCCESS (r_tray_create (hwnd, &GUID_TrayIcon, RM_TRAYICON, hicon, NULL, !r_config_getboolean (CFG_TRAY_ICON_ENABLED, TRUE, NULL)));

	// the shell keeps its own copy
	if (hicon)
		DestroyIcon (hicon);

	toolbar_settrayicon (hwnd, install_type);
}

// the empty caption with BTNS_SHOWTEXT is needed: a button without any string takes the common button
// width of TBSTYLE_EX_MIXEDBUTTONS and ignores the width set for it
static VOID toolbar_addgap ()
{
	r_toolbar_addbutton (config.hrebar, IDC_TOOLBAR, 0, BTNS_BUTTON | BTNS_SHOWTEXT, L"", 0, I_IMAGENONE);
}

BOOLEAN toolbar_gettabgroup (
	_In_ HWND hwnd,
	_In_ INT group,
	_In_ HWND hwnd_to,
	_Out_ PINT first_tab,
	_Out_ PINT last_tab
)
{
	INT count;
	INT current = 0;
	INT i = 0;

	*first_tab = -1;
	*last_tab = -1;

	count = r_tab_getitemcount (hwnd, IDC_TAB);

	while (i < count)
	{
		while (i < count && tabs_isspacer (hwnd, i))
			i += 1;

		if (i >= count)
			break;

		if (current == group)
		{
			*first_tab = i;

			while (i + 1 < count && !tabs_isspacer (hwnd, i + 1))
				i += 1;

			*last_tab = i;

			return TRUE;
		}

		while (i < count && !tabs_isspacer (hwnd, i))
			i += 1;

		current += 1;
	}

	UNREFERENCED_PARAMETER (hwnd_to);

	return FALSE;
}

BOOLEAN toolbar_gettabrect (
	_In_ HWND hwnd,
	_In_ INT index,
	_In_ HWND hwnd_to,
	_Out_ PRECT rect
)
{
	if (!r_tab_getrect (hwnd, IDC_TAB, index, rect))
		return FALSE;

	MapWindowPoints (GetDlgItem (hwnd, IDC_TAB), hwnd_to, (LPPOINT)rect, 2);

	return TRUE;
}

static VOID toolbar_setwidthbyindex (
	_In_ INT index,
	_In_ LONG width
)
{
	TBBUTTONINFOW tbi = {0};
	RECT item_rect;

	tbi.cbSize = sizeof (tbi);
	tbi.dwMask = TBIF_BYINDEX | TBIF_SIZE;

	if (SendMessageW (config.htoolbar, TB_GETBUTTONINFOW, (WPARAM)index, (LPARAM)&tbi) == -1)
		return;

	// the item rect counts as well: after a theme change the control lays a button out by its caption
	// while still reporting the old cx
	if (tbi.cx == (WORD)width && SendMessageW (config.htoolbar, TB_GETITEMRECT, (WPARAM)index, (LPARAM)&item_rect) && item_rect.right - item_rect.left == width)
		return;

	tbi.dwMask = TBIF_BYINDEX | TBIF_SIZE;
	tbi.cx = (WORD)width;

	SendMessageW (config.htoolbar, TB_SETBUTTONINFOW, (WPARAM)index, (LPARAM)&tbi);
}

#define TOOLBAR_GAPPLAY 4 // how much a gap of the grid may shrink below a group gap, logical pixels

VOID toolbar_getgaps (
	_In_ LONG dpi_value,
	_Out_ PLONG gap_preferred,
	_Out_ PLONG gap_floor
)
{
	*gap_preferred = r_dc_getdpi (R_TABSTYLE_GROUPGAP - R_TABSTYLE_TABGAP, dpi_value);
	*gap_floor = *gap_preferred - r_dc_getdpi (TOOLBAR_GAPPLAY, dpi_value);
}

LONG toolbar_sharerest (
	_In_ LONG rest,
	_In_ INT index,
	_In_ INT parts
)
{
	if (parts <= 0)
		return 0;

	return rest * (index + 1) / parts - rest * index / parts;
}

LONG toolbar_getswitchminwidth ()
{
	return max (theme_gettoolbarswitchwidth (config.htoolbar, r_locale_getstring (IDS_TOOLBAR_FILTERS_ON)), theme_gettoolbarswitchwidth (config.htoolbar, r_locale_getstring (IDS_TOOLBAR_FILTERS_OFF)));
}

static BOOLEAN toolbar_issplit (
	_In_ INT command_id
)
{
	return (command_id == IDM_ENABLENOTIFICATIONS_CHK || command_id == IDM_FILELOG_MENU);
}

static LONG toolbar_getownwidth (
	_In_ INT command_id,
	_In_ BYTE style
)
{
	return theme_gettoolbarbuttonwidth (config.htoolbar, (style & BTNS_WHOLEDROPDOWN) || toolbar_issplit (command_id));
}

static LONG toolbar_getslotwidth ()
{
	return theme_gettoolbarbuttonwidth (config.htoolbar, TRUE);
}

INT toolbar_getmiddlegaps ()
{
	return (tabs_getstyle () == R_TABSTYLE_GROUPED) ? 0 : TOOLBAR_MIDDLEGAPS;
}

LONG toolbar_getblockswidth ()
{
	TBBUTTON tbb;
	LONG width = 0;
	INT count;
	INT gaps = 0;

	count = r_toolbar_getbuttoncount (config.htoolbar, 0);

	for (INT i = 0; i < count; i++)
	{
		RtlZeroMemory (&tbb, sizeof (tbb));

		if (!SendMessageW (config.htoolbar, TB_GETBUTTON, (WPARAM)i, (LPARAM)&tbb))
			continue;

		if (!tbb.idCommand)
		{
			gaps += 1;
			continue;
		}

		if (gaps && !(tbb.fsState & TBSTATE_HIDDEN))
			width += toolbar_getslotwidth ();
	}

	return width;
}

static VOID toolbar_setmiddle (
	_In_ INT first_gap,
	_In_ LONG rest,
	_In_ BOOLEAN is_grid,
	_In_ LONG gap_min
)
{
	TBBUTTON tbb;
	TBBUTTONINFOW tbi;
	LONG width;
	INT buttons = 0;
	INT gaps = 0;
	INT button_id = 0;
	INT gap_id = 0;
	INT count;
	BOOLEAN is_block;

	is_block = (toolbar_getmiddlegaps () == 0);

	count = r_toolbar_getbuttoncount (config.htoolbar, 0);

	for (INT i = first_gap + 1; i < count; i++)
	{
		RtlZeroMemory (&tbb, sizeof (tbb));

		if (!SendMessageW (config.htoolbar, TB_GETBUTTON, (WPARAM)i, (LPARAM)&tbb))
			continue;

		if (tbb.idCommand)
		{
			buttons += 1;
		}
		else
		{
			gaps += 1;
		}
	}

	for (INT i = first_gap + 1; i < count; i++)
	{
		RtlZeroMemory (&tbb, sizeof (tbb));

		if (!SendMessageW (config.htoolbar, TB_GETBUTTON, (WPARAM)i, (LPARAM)&tbb))
			continue;

		if (tbb.idCommand)
		{
			width = toolbar_getslotwidth ();

			if (is_block && is_grid)
				width += toolbar_sharerest (rest, button_id, buttons);

			toolbar_setwidthbyindex (i, width);

			button_id += 1;

			continue;
		}

		// a hidden gap joins the buttons beside it into one block (theme_gettoolbargroup)
		if (!!(tbb.fsState & TBSTATE_HIDDEN) != is_block)
		{
			RtlZeroMemory (&tbi, sizeof (tbi));

			tbi.cbSize = sizeof (tbi);
			tbi.dwMask = TBIF_BYINDEX | TBIF_STATE;
			tbi.fsState = is_block ? (tbb.fsState | TBSTATE_HIDDEN) : (tbb.fsState & ~TBSTATE_HIDDEN);

			SendMessageW (config.htoolbar, TB_SETBUTTONINFOW, (WPARAM)i, (LPARAM)&tbi);
		}

		if (!is_block)
			toolbar_setwidthbyindex (i, is_grid ? toolbar_sharerest (rest, gap_id, gaps) : gap_min);

		gap_id += 1;
	}
}

static LONG toolbar_getsideedge (
	_In_ HWND hwnd
)
{
	POINT point;
	HWND htab;

	htab = GetDlgItem (hwnd, IDC_TAB);

	if (!htab || !tabs_isside ())
		return 0;

	point.x = theme_gettabsidewidth (htab);
	point.y = 0;

	MapWindowPoints (htab, config.htoolbar, &point, 1);

	return point.x;
}

static LONG toolbar_getsideneed (
	_In_ HWND hwnd,
	_In_ LONG switch_right
)
{
	POINT point;
	HWND htab;

	htab = GetDlgItem (hwnd, IDC_TAB);

	if (!htab || !tabs_isside ())
		return 0;

	point.x = switch_right;
	point.y = 0;

	MapWindowPoints (config.htoolbar, htab, &point, 1);

	return max (point.x, 0);
}

// widths are only set when they change, to avoid an endless relayout
VOID toolbar_setswitchwidth ()
{
	RECT item_rect;
	RECT first_rect;
	RECT last_rect;
	RECT tab_rect;
	PR_STRING string;
	HWND hwnd;
	LONG dpi_value;
	LONG inset_x;
	LONG gap_min;
	LONG gap_floor;
	LONG switch_natural;
	LONG switch_width;
	LONG lockbutton_width;
	LONG x0;
	LONG blocks_width;
	LONG gap_first;
	LONG rest;
	INT gaps[TOOLBAR_GAPS];
	INT gap_count = 0;
	INT count;
	INT first_tab, last_tab;
	BOOLEAN is_grid = FALSE;

	if (!config.htoolbar || !config.hrebar)
		return;

	hwnd = GetParent (config.hrebar);
	dpi_value = r_dc_getwindowdpi (hwnd);

	inset_x = r_dc_getdpi (R_TABSTYLE_TABGAP, dpi_value) / 2;
	toolbar_getgaps (dpi_value, &gap_min, &gap_floor);

	string = r_toolbar_gettext (config.htoolbar, 0, IDM_TRAY_START);

	if (!string)
		return;

	switch_natural = theme_gettoolbarswitchwidth (config.htoolbar, string->buffer);

	r_obj_dereference (string);

	lockbutton_width = theme_gettoolbarbuttonwidth (config.htoolbar, TRUE);

	count = r_toolbar_getbuttoncount (config.htoolbar, 0);

	for (INT i = 0; i < RTL_NUMBER_OF (gaps); i++)
		gaps[i] = -1;

	for (INT i = 0; i < count && gap_count < RTL_NUMBER_OF (gaps); i++)
	{
		TBBUTTON tbb = {0};

		if (SendMessageW (config.htoolbar, TB_GETBUTTON, (WPARAM)i, (LPARAM)&tbb) && !tbb.idCommand)
			gaps[gap_count++] = i;
	}

	switch_width = switch_natural;

	blocks_width = toolbar_getblockswidth ();

	if (gap_count == TOOLBAR_GAPS && !tabs_isside () && SendMessageW (config.htoolbar, TB_GETITEMRECT, 0, (LPARAM)&first_rect))
	{
		x0 = first_rect.left;

		if (toolbar_gettabgroup (hwnd, 0, config.htoolbar, &first_tab, &last_tab) && toolbar_gettabrect (hwnd, first_tab, config.htoolbar, &tab_rect) && toolbar_gettabrect (hwnd, last_tab, config.htoolbar, &last_rect))
		{
			switch_width = max (switch_natural, last_rect.right - lockbutton_width - x0);

			if (last_tab > first_tab && toolbar_gettabrect (hwnd, last_tab - 1, config.htoolbar, &item_rect))
			{
				if (item_rect.right - x0 >= switch_natural && last_rect.right - item_rect.right >= lockbutton_width)
				{
					switch_width = item_rect.right - x0;
					lockbutton_width = last_rect.right - item_rect.right;
				}
			}

			if (toolbar_gettabgroup (hwnd, 1, config.htoolbar, &first_tab, &last_tab) && toolbar_gettabrect (hwnd, first_tab, config.htoolbar, &tab_rect) && toolbar_gettabrect (hwnd, last_tab, config.htoolbar, &last_rect))
			{
				gap_first = max (tab_rect.left - (x0 + switch_width + lockbutton_width), gap_min);
				rest = last_rect.right - (x0 + switch_width + lockbutton_width + gap_first + blocks_width);

				if (rest >= toolbar_getmiddlegaps () * gap_floor)
				{
					toolbar_setwidthbyindex (gaps[0], gap_first);

					toolbar_setmiddle (gaps[0], rest, TRUE, gap_min);

					is_grid = TRUE;
				}
			}
		}
	}

	if (!is_grid)
	{
		switch_width = switch_natural;
		lockbutton_width = theme_gettoolbarbuttonwidth (config.htoolbar, TRUE);

		if (tabs_isside () && SendMessageW (config.htoolbar, TB_GETITEMRECT, 0, (LPARAM)&first_rect))
		{
			if (theme_settabsideminwidth (tabs_istitles () ? toolbar_getsideneed (hwnd, first_rect.left + toolbar_getswitchminwidth ()) : 0))
				PostMessageW (hwnd, WM_TABS_RECOMPUTE, 0, 0);

			switch_width = max (switch_natural, toolbar_getsideedge (hwnd) - first_rect.left);
		}

		if (gaps[0] >= 0)
		{
			toolbar_setwidthbyindex (gaps[0], gap_min);

			toolbar_setmiddle (gaps[0], 0, FALSE, gap_min);
		}
	}

	toolbar_setwidthbyindex ((INT)SendMessageW (config.htoolbar, TB_COMMANDTOINDEX, IDM_TRAY_START, 0), switch_width);
	toolbar_setwidthbyindex ((INT)SendMessageW (config.htoolbar, TB_COMMANDTOINDEX, IDM_LOCKDOWN_MENU, 0), lockbutton_width);
}

static VOID toolbar_setmetrics (
	_In_ LONG dpi_value
)
{
	TBBUTTONINFOW tbi;
	TBBUTTON tbb;
	LONG needed_height;
	LONG padding_y;
	INT count;
	BOOLEAN is_middle = FALSE;

	if (!config.htoolbar)
		return;

	padding_y = r_dc_getdpi (12, dpi_value);

	SendMessageW (config.htoolbar, TB_SETPADDING, 0, MAKELPARAM (r_dc_getdpi (20, dpi_value), padding_y));

	count = r_toolbar_getbuttoncount (config.htoolbar, 0);

	for (INT i = 0; i < count; i++)
	{
		RtlZeroMemory (&tbb, sizeof (tbb));

		if (!SendMessageW (config.htoolbar, TB_GETBUTTON, (WPARAM)i, (LPARAM)&tbb) || tbb.idCommand == IDM_TRAY_START)
			continue;

		RtlZeroMemory (&tbi, sizeof (tbi));

		tbi.cbSize = sizeof (tbi);
		tbi.dwMask = TBIF_BYINDEX | TBIF_SIZE;

		if (!tbb.idCommand)
		{
			is_middle = TRUE;
			continue;
		}

		if (tbb.idCommand == IDM_LOCKDOWN_MENU || is_middle)
			continue;

		tbi.cx = (WORD)toolbar_getownwidth (tbb.idCommand, tbb.fsStyle);

		SendMessageW (config.htoolbar, TB_SETBUTTONINFOW, (WPARAM)i, (LPARAM)&tbi);
	}

	toolbar_setswitchwidth ();

	// the control makes a button as high as its content plus the padding, and the content height differs
	// with the dpi and the font, so the padding is derived from it
	needed_height = r_dc_getdpi (R_TABSTYLE_MAINFACEHEIGHT + 4, dpi_value);

	// computed from the sizes, not read back from the control: the item rect right after TB_SETPADDING
	// still has the old layout
	{
		TEXTMETRICW tm = {0};
		HIMAGELIST himl;
		HGDIOBJ hold_font = NULL;
		HFONT hfont;
		HDC hdc;
		INT icon_cx = 0, icon_cy = 0;
		LONG content_height;

		himl = (HIMAGELIST)SendMessageW (config.htoolbar, TB_GETIMAGELIST, 0, 0);

		if (himl)
			ImageList_GetIconSize (himl, &icon_cx, &icon_cy);

		content_height = icon_cy;

		hdc = GetDC (config.htoolbar);

		if (hdc)
		{
			hfont = (HFONT)SendMessageW (config.htoolbar, WM_GETFONT, 0, 0);

			if (hfont)
				hold_font = SelectObject (hdc, hfont);

			if (GetTextMetricsW (hdc, &tm))
				content_height = max (content_height, tm.tmHeight);

			if (hold_font)
				SelectObject (hdc, hold_font);

			ReleaseDC (config.htoolbar, hdc);
		}

		padding_y = max (needed_height - content_height, 0);

		SendMessageW (config.htoolbar, TB_SETPADDING, 0, MAKELPARAM (r_dc_getdpi (20, dpi_value), padding_y));
		SendMessageW (config.htoolbar, TB_AUTOSIZE, 0, 0);
	}
}

static VOID toolbar_setcaption_ex (
	_In_ UINT command_id,
	_In_ UINT shortcut_id,
	_In_ LPWSTR locale_id
)
{
	WCHAR keys[64];
	PR_STRING string;

	if (shortcuts_gettext (shortcut_id, keys, RTL_NUMBER_OF (keys)))
	{
		string = r_format_string (L"%s (%s)", r_locale_getstring (locale_id), keys);
	}
	else
	{
		string = r_obj_createstring (r_locale_getstring (locale_id));
	}

	r_toolbar_setbutton (config.hrebar, IDC_TOOLBAR, command_id, string->buffer, BTNS_BUTTON | BTNS_SHOWTEXT, 0, I_IMAGENONE);

	r_obj_dereference (string);
}

static VOID toolbar_setcaption (
	_In_ UINT command_id,
	_In_ LPWSTR locale_id
)
{
	toolbar_setcaption_ex (command_id, command_id, locale_id);
}

static VOID toolbar_setlogcaption (
	_In_ BOOLEAN is_enabled
)
{
	if (is_enabled)
	{
		toolbar_setcaption_ex (IDM_FILELOG_MENU, IDM_TRAY_LOGSHOW, IDS_FILELOGSHOW);
	}
	else
	{
		r_toolbar_setbutton (config.hrebar, IDC_TOOLBAR, IDM_FILELOG_MENU, r_locale_getstring (IDS_FILELOG_OFF_TIP), BTNS_BUTTON | BTNS_SHOWTEXT, 0, I_IMAGENONE);
	}

	// the control measured it by its new caption: its width on the grid again
	toolbar_setswitchwidth ();
}

static VOID toolbar_setnotifycaption ()
{
	WCHAR keys[64];
	PR_STRING string;
	LPWSTR state_id;
	BOOLEAN is_mute;

	is_mute = !r_config_getboolean (CFG_NOTIFICATIONS_SOUND, TRUE, NULL);

	if (!r_config_getboolean (CFG_NOTIFICATIONS_ENABLED, TRUE, NULL))
	{
		state_id = IDS_NOTIFY_OFF;
	}
	else if (r_config_getboolean (CFG_NOTIFICATIONS_FULLSCREEN_SILENT_MODE, FALSE, NULL))
	{
		state_id = is_mute ? IDS_NOTIFY_FULLSCREENOFF_SOUNDOFF : IDS_NOTIFY_FULLSCREENOFF;
	}
	else
	{
		state_id = is_mute ? IDS_NOTIFY_ON_SOUNDOFF : IDS_NOTIFY_ON;
	}

	if (shortcuts_gettext (IDM_ENABLENOTIFICATIONS_CHK, keys, RTL_NUMBER_OF (keys)))
	{
		string = r_format_string (L"%s: %s (%s)", r_locale_getstring (IDS_TITLE_NOTIFICATIONS), r_locale_getstring (state_id), keys);
	}
	else
	{
		string = r_format_string (L"%s: %s", r_locale_getstring (IDS_TITLE_NOTIFICATIONS), r_locale_getstring (state_id));
	}

	r_toolbar_setbutton (config.hrebar, IDC_TOOLBAR, IDM_ENABLENOTIFICATIONS_CHK, string->buffer, BTNS_BUTTON | BTNS_SHOWTEXT, 0, I_IMAGENONE);

	r_obj_dereference (string);

	toolbar_setswitchwidth ();
}

// every button gets BTNS_SHOWTEXT: with TBSTYLE_EX_MIXEDBUTTONS a button without it takes the common
// button width and ignores the width of toolbar_setmetrics
VOID toolbar_setcaptions ()
{
	toolbar_setcaption (IDM_OPTIONS, IDS_OPTIONS);
	toolbar_setcaption (IDM_DONATE, IDS_DONATE);

	toolbar_setnotifycaption ();
	toolbar_setlogcaption (r_config_getboolean (CFG_LOG_ENABLED, FALSE, NULL));

	// the new captions made the control measure these buttons by their text, so restore their
	// widths (the grid sets them)
	toolbar_setswitchwidth ();
}

// safe from any thread: the filter state changes the toolbar from the apply thread
VOID toolbar_setsearchposition (
	_In_ HWND hwnd
)
{
	RECT rebar_rect;
	RECT group_rect;
	RECT first_rect;
	RECT last_rect;
	LONG dpi_value;
	LONG inset_x;
	LONG inset_y;
	LONG margin;
	LONG min_width;
	LONG width;
	LONG left;
	LONG right;
	LONG top;
	LONG height;
	INT count;

	if (!config.hsearchbar || !config.hrebar || !config.htoolbar)
		return;

	if (GetWindowThreadProcessId (hwnd, NULL) != GetCurrentThreadId ())
	{
		PostMessageW (hwnd, WM_SIZE, 0, 0);

		return;
	}

	count = r_toolbar_getbuttoncount (config.htoolbar, 0);

	if (count <= 0 || !GetClientRect (config.hrebar, &rebar_rect))
		return;

	if (!SendMessageW (config.htoolbar, TB_GETITEMRECT, 0, (LPARAM)&first_rect) || !SendMessageW (config.htoolbar, TB_GETITEMRECT, (WPARAM)(count - 1), (LPARAM)&last_rect))
		return;

	MapWindowPoints (config.htoolbar, config.hrebar, (LPPOINT)&first_rect, 2);
	MapWindowPoints (config.htoolbar, config.hrebar, (LPPOINT)&last_rect, 2);

	dpi_value = r_dc_getwindowdpi (hwnd);

	inset_x = r_dc_getdpi (R_TABSTYLE_TABGAP, dpi_value) / 2;
	inset_y = r_dc_getdpi (2, dpi_value);
	margin = r_dc_getdpi (4, dpi_value);
	min_width = r_dc_getdpi (SEARCH_MINWIDTH, dpi_value);

	UNREFERENCED_PARAMETER (inset_y);

	theme_gettoolbarfacerows (&first_rect, dpi_value, &top, &height);

	height = max (height - top, r_dc_getdpi (20, dpi_value));

	if (!tabs_hasconnections (hwnd))
	{
		left = 0;
		width = min_width;
	}
	else if (tabs_isside ())
	{
		left = 0;
		width = tabs_getlastgroupwidth (hwnd);

		if (width <= 0)
			width = min_width;
	}
	else if (tabs_getlastgrouprect (hwnd, &group_rect))
	{
		MapWindowPoints (hwnd, config.hrebar, (LPPOINT)&group_rect, 2);

		left = group_rect.left;
		width = group_rect.right - group_rect.left;
	}
	else
	{
		width = r_dc_getdpi (240, dpi_value);
		left = rebar_rect.right - margin - width;
	}

	left = max (left, last_rect.right - inset_x + r_dc_getdpi (R_TABSTYLE_GROUPGAP, dpi_value));
	right = left + width;

	if (right > rebar_rect.right - margin)
		right = rebar_rect.right - margin;

	if (right - left < min_width)
		left = right - min_width;

	SetWindowPos (config.hsearchbar, HWND_TOP, left, top, right - left, height, SWP_NOACTIVATE | SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
}

// the hovered part of a split button (toolbar_issplit): its index, and 0 icon, 1 arrow, -1
// none; ui thread only
static INT s_toolbar_splitindex = -1;
static INT s_toolbar_splitpart = -1;

static BOOLEAN s_toolbar_skiprbuttonup = FALSE;

VOID toolbar_beginmenu ()
{
	HWND htip;

	if (!config.htoolbar)
		return;

	// off, not only hidden: it would come back over the entries below the button
	htip = (HWND)SendMessageW (config.htoolbar, TB_GETTOOLTIPS, 0, 0);

	if (htip)
		SendMessageW (htip, TTM_ACTIVATE, FALSE, 0);
}

VOID toolbar_endmenu (
	_In_ INT command_id
)
{
	TBBUTTON tbb = {0};
	POINT point;
	HWND htip;
	MSG msg;
	INT index;
	BOOLEAN is_right;

	if (!config.htoolbar)
		return;

	htip = (HWND)SendMessageW (config.htoolbar, TB_GETTOOLTIPS, 0, 0);

	if (htip)
		SendMessageW (htip, TTM_ACTIVATE, TRUE, 0);

	// A click outside the menu ends TrackPopupMenu but stays in the queue for the window under
	// the cursor. On the part of the same button that opens the menu it would open it again at
	// once: that click is taken out, so it only closes the menu. A click on the icon part of a
	// split button still does its work
	if (!PeekMessageW (&msg, config.htoolbar, WM_LBUTTONDOWN, WM_RBUTTONDBLCLK, PM_NOREMOVE | PM_NOYIELD))
		return;

	if (msg.message != WM_LBUTTONDOWN && msg.message != WM_LBUTTONDBLCLK && msg.message != WM_RBUTTONDOWN && msg.message != WM_RBUTTONDBLCLK)
		return;

	point.x = GET_X_LPARAM (msg.lParam);
	point.y = GET_Y_LPARAM (msg.lParam);

	index = (INT)SendMessageW (config.htoolbar, TB_HITTEST, 0, (LPARAM)&point);

	if (index < 0 || !SendMessageW (config.htoolbar, TB_GETBUTTON, (WPARAM)index, (LPARAM)&tbb) || tbb.idCommand != command_id)
		return;

	is_right = (msg.message == WM_RBUTTONDOWN || msg.message == WM_RBUTTONDBLCLK);

	if (!is_right && toolbar_issplit (command_id) && !theme_istoolbarsplitpoint (config.htoolbar, index, point.x))
		return;

	PeekMessageW (&msg, config.htoolbar, msg.message, msg.message, PM_REMOVE | PM_NOYIELD);

	// a split button opens its menu on the release of the right button (toolbar_subclassproc)
	if (is_right)
		s_toolbar_skiprbuttonup = TRUE;
}

// A theme or color change (high contrast on or off arrives as several of them, in no fixed
// order with the main window's) makes the control measure its BTNS_SHOWTEXT buttons by their
// captions again. After each one it has handled, the main window lays the toolbar out anew
// (WM_SIZE, toolbar_setmetrics); posted, so it comes after the control is done.
static LRESULT CALLBACK toolbar_subclassproc (
	_In_ HWND hwnd,
	_In_ UINT msg,
	_In_ WPARAM wparam,
	_In_ LPARAM lparam,
	_In_ UINT_PTR subclass_id,
	_In_ DWORD_PTR ref_data
)
{
	LRESULT result;
	HWND hmain;

	UNREFERENCED_PARAMETER (ref_data);

	switch (msg)
	{
		case WM_THEMECHANGED:
		case WM_SYSCOLORCHANGE:
		case WM_SETTINGCHANGE:
		{
			result = DefSubclassProc (hwnd, msg, wparam, lparam);

			hmain = GetParent (GetParent (hwnd)); // toolbar -> rebar -> main window

			if (hmain)
				PostMessageW (hmain, WM_SIZE, 0, 0);

			return result;
		}

		// the bell and the file log button are split (theme_settoolbarsplit): a left click on
		// the arrow part and a right click anywhere on the button open its menu; the control only
		// gets the clicks on the icon part (WM_COMMAND with the button's id)
		case WM_LBUTTONDOWN:
		case WM_LBUTTONDBLCLK:
		case WM_RBUTTONDOWN:
		case WM_RBUTTONDBLCLK:
		case WM_RBUTTONUP:
		{
			TBBUTTON tbb = {0};
			POINT point;
			INT index;

			// the release of a right click that closed a menu (toolbar_endmenu); any new
			// click starts afresh
			if (msg == WM_RBUTTONUP && s_toolbar_skiprbuttonup)
			{
				s_toolbar_skiprbuttonup = FALSE;
				return 0;
			}

			s_toolbar_skiprbuttonup = FALSE;

			point.x = GET_X_LPARAM (lparam);
			point.y = GET_Y_LPARAM (lparam);

			index = (INT)SendMessageW (hwnd, TB_HITTEST, 0, (LPARAM)&point);

			// a free spot of the row: beside the buttons, a separator, or a gap (a button without a command)
			if (index < 0 || (SendMessageW (hwnd, TB_GETBUTTON, (WPARAM)index, (LPARAM)&tbb) && ((tbb.fsStyle & BTNS_SEP) || !tbb.idCommand)))
			{
				hmain = GetParent (GetParent (hwnd)); // toolbar -> rebar -> main window

				if (msg == WM_RBUTTONUP && hmain)
				{
					ClientToScreen (hwnd, &point);

					menus_toolbarrowmenu (hmain, hwnd, &point);

					return 0;
				}

				break;
			}

			if (!SendMessageW (hwnd, TB_GETBUTTON, (WPARAM)index, (LPARAM)&tbb) || !toolbar_issplit (tbb.idCommand))
				break;

			if ((msg == WM_LBUTTONDOWN || msg == WM_LBUTTONDBLCLK) && !theme_istoolbarsplitpoint (hwnd, index, point.x))
				break;

			// the right button opens the menu on its release, like a context menu
			if (msg == WM_RBUTTONDOWN || msg == WM_RBUTTONDBLCLK)
				return 0;

			hmain = GetParent (GetParent (hwnd)); // toolbar -> rebar -> main window

			if (!hmain)
				return 0;

			if (tbb.idCommand == IDM_FILELOG_MENU)
			{
				menus_filelogmenu (hmain);
			}
			else
			{
				menus_notifymenu (hmain);
			}

			return 0;
		}

		// each part of a split button is hovered on its own, but the control repaints a button
		// only when the hot button changes: the button is repainted when the cursor crosses parts
		case WM_MOUSEMOVE:
		case WM_MOUSELEAVE:
		{
			TBBUTTON tbb = {0};
			RECT item_rect;
			POINT point;
			INT index = -1;
			INT part = -1;

			if (msg == WM_MOUSEMOVE)
			{
				point.x = GET_X_LPARAM (lparam);
				point.y = GET_Y_LPARAM (lparam);

				index = (INT)SendMessageW (hwnd, TB_HITTEST, 0, (LPARAM)&point);

				if (index >= 0 && SendMessageW (hwnd, TB_GETBUTTON, (WPARAM)index, (LPARAM)&tbb) && toolbar_issplit (tbb.idCommand))
				{
					part = theme_istoolbarsplitpoint (hwnd, index, point.x) ? 1 : 0;
				}
				else
				{
					index = -1;
				}
			}

			if (index == s_toolbar_splitindex && part == s_toolbar_splitpart)
				break;

			if (s_toolbar_splitindex >= 0 && SendMessageW (hwnd, TB_GETITEMRECT, (WPARAM)s_toolbar_splitindex, (LPARAM)&item_rect))
				InvalidateRect (hwnd, &item_rect, FALSE);

			if (index >= 0 && SendMessageW (hwnd, TB_GETITEMRECT, (WPARAM)index, (LPARAM)&item_rect))
				InvalidateRect (hwnd, &item_rect, FALSE);

			s_toolbar_splitindex = index;
			s_toolbar_splitpart = part;

			break;
		}

		case WM_NCDESTROY:
		{
			RemoveWindowSubclass (hwnd, &toolbar_subclassproc, subclass_id);
			break;
		}
	}

	return DefSubclassProc (hwnd, msg, wparam, lparam);
}

VOID toolbar_init (
	_In_ HWND hwnd,
	_In_ LONG dpi_value
)
{
	ULONG button_size;

	config.hrebar = GetDlgItem (hwnd, IDC_REBAR);

	ctrl_windowloadfont (dpi_value);

	config.htoolbar = CreateWindowExW (
		0,
		TOOLBARCLASSNAMEW,
		NULL,
		WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS | CCS_NOPARENTALIGN | CCS_NODIVIDER | TBSTYLE_FLAT | TBSTYLE_LIST | TBSTYLE_TRANSPARENT | TBSTYLE_TOOLTIPS | TBSTYLE_AUTOSIZE,
		CW_USEDEFAULT,
		CW_USEDEFAULT,
		CW_USEDEFAULT,
		CW_USEDEFAULT,
		config.hrebar,
		(HMENU)IDC_TOOLBAR,
		r_sys_getimagebase (),
		NULL
	);

	if (config.htoolbar)
	{
		r_toolbar_setstyle (config.hrebar, IDC_TOOLBAR, TBSTYLE_EX_DOUBLEBUFFER | TBSTYLE_EX_MIXEDBUTTONS | TBSTYLE_EX_HIDECLIPPEDBUTTONS);

		SetWindowSubclass (config.htoolbar, &toolbar_subclassproc, 1, 0);

		r_ctrl_setfont (config.htoolbar, 0, config.wnd_font);
		r_toolbar_setimagelist (config.htoolbar, 0, config.himg_toolbar);

		r_toolbar_addbutton (config.hrebar, IDC_TOOLBAR, IDM_TRAY_START, BTNS_BUTTON, NULL, TBSTATE_ENABLED, I_IMAGENONE);
		r_toolbar_addbutton (config.hrebar, IDC_TOOLBAR, IDM_LOCKDOWN_MENU, BTNS_WHOLEDROPDOWN | BTNS_SHOWTEXT, NULL, TBSTATE_ENABLED, TOOLBAR_IMAGE_LOCKDOWN_NORMAL);
		toolbar_addgap ();
		r_toolbar_addbutton (config.hrebar, IDC_TOOLBAR, IDM_ENABLENOTIFICATIONS_CHK, BTNS_BUTTON | BTNS_SHOWTEXT, NULL, TBSTATE_ENABLED, TOOLBAR_IMAGE_NOTIFICATIONS);
		toolbar_addgap ();
		r_toolbar_addbutton (config.hrebar, IDC_TOOLBAR, IDM_FILELOG_MENU, BTNS_BUTTON | BTNS_SHOWTEXT, NULL, TBSTATE_ENABLED, TOOLBAR_IMAGE_FILELOG_OFF);
		toolbar_addgap ();
		r_toolbar_addbutton (config.hrebar, IDC_TOOLBAR, IDM_OPTIONS, BTNS_BUTTON | BTNS_SHOWTEXT, NULL, TBSTATE_ENABLED, TOOLBAR_IMAGE_OPTIONS);
		toolbar_addgap ();
		r_toolbar_addbutton (config.hrebar, IDC_TOOLBAR, IDM_DONATE, BTNS_BUTTON | BTNS_SHOWTEXT, NULL, TBSTATE_ENABLED, TOOLBAR_IMAGE_DONATE);

		theme_settoolbarsplit (IDM_ENABLENOTIFICATIONS_CHK, FALSE);
		theme_settoolbarsplit (IDM_FILELOG_MENU, FALSE);

		toolbar_setmetrics (dpi_value);

		r_toolbar_resize (config.hrebar, IDC_TOOLBAR);

		button_size = r_toolbar_getbuttonsize (config.hrebar, IDC_TOOLBAR);

		r_rebar_insertband (hwnd, IDC_REBAR, REBAR_TOOLBAR_ID, config.htoolbar, RBBS_VARIABLEHEIGHT | RBBS_NOGRIPPER | RBBS_USECHEVRON, LOWORD (button_size), HIWORD (button_size));
	}

	config.hsearchbar = CreateWindowExW (
		WS_EX_CLIENTEDGE,
		WC_EDITW,
		NULL,
		WS_CHILD | WS_CLIPSIBLINGS | WS_CLIPCHILDREN | ES_LEFT | ES_AUTOHSCROLL,
		CW_USEDEFAULT,
		CW_USEDEFAULT,
		CW_USEDEFAULT,
		CW_USEDEFAULT,
		config.hrebar,
		(HMENU)IDC_SEARCH,
		r_sys_getimagebase (),
		NULL
	);

	if (!config.hsearchbar)
		return;

	r_ctrl_setfont (config.hsearchbar, 0, config.wnd_font);

	search_create (config.hsearchbar);

	search_setvisible (hwnd, config.hsearchbar, dpi_value);
}

VOID toolbar_resize (
	_In_ HWND hwnd,
	_In_ LONG dpi_value
)
{
	static BOOLEAN is_resizing = FALSE; // ui thread only

	REBARBANDINFOW rbi;
	SIZE ideal_size = {0};
	ULONG button_size;

	// Band-height changes can reenter through RBN_HEIGHTCHANGE and WM_SIZE. Ignore nested calls.
	if (is_resizing)
		return;

	is_resizing = TRUE;

	toolbar_setfont ();

	toolbar_setmetrics (dpi_value);

	r_toolbar_resize (config.htoolbar, 0);

	for (ULONG i = 0; i < r_rebar_getcount (config.hrebar, 0); i++)
	{
		RtlZeroMemory (&rbi, sizeof (REBARBANDINFOW));

		rbi.cbSize = sizeof (REBARBANDINFOW);
		rbi.fMask = RBBIM_CHILD | RBBIM_ID | RBBIM_CHILDSIZE | RBBIM_IDEALSIZE;

		if (!r_rebar_getinfo (config.hrebar, 0, i, &rbi))
			continue;

		if (rbi.wID == REBAR_TOOLBAR_ID)
		{
			if (!r_toolbar_getidealsize (config.htoolbar, 0, FALSE, &ideal_size))
				continue;

			button_size = r_toolbar_getbuttonsize (config.hrebar, IDC_TOOLBAR);

			rbi.cxMinChild = LOWORD (button_size);
			rbi.cyMinChild = HIWORD (button_size);
			rbi.cxIdeal = (UINT)ideal_size.cx;
		}
		else
		{
			continue;
		}

		r_rebar_setinfo (config.hrebar, 0, i, &rbi);
	}

	is_resizing = FALSE;

	// the buttons may have become wider (toolbar_setmetrics), so the search box moves to keep
	// its distance behind the last one
	toolbar_setsearchposition (hwnd);
}

VOID toolbar_setlogstate (
	_In_ BOOLEAN is_enabled
)
{
	r_toolbar_setbutton (config.hrebar, IDC_TOOLBAR, IDM_FILELOG_MENU, NULL, 0, 0, is_enabled ? TOOLBAR_IMAGE_FILELOG_ON : TOOLBAR_IMAGE_FILELOG_OFF);

	if (config.htoolbar)
		toolbar_setlogcaption (is_enabled);
}

VOID toolbar_setlockdownstate ()
{
	ENUM_LOCKDOWN_MODE mode;
	PR_STRING string;

	mode = lockdown_getmode ();

	string = lockdown_getstatetext (mode);

	r_toolbar_setbutton (config.hrebar, IDC_TOOLBAR, IDM_LOCKDOWN_MENU, string->buffer, 0, 0, TOOLBAR_IMAGE_LOCKDOWN_NORMAL + mode);

	r_obj_dereference (string);

	// a new caption makes the control measure the button by its text again (BTNS_SHOWTEXT), so
	// restore its own width and move the search box after it
	toolbar_setswitchwidth ();

	r_toolbar_enablebutton (config.hrebar, IDC_TOOLBAR, IDM_LOCKDOWN_MENU, wfp_isfiltersinstalled ());

	if (config.htoolbar)
		toolbar_setsearchposition (GetParent (config.hrebar));
}

VOID toolbar_setnotifystate (
	_In_ BOOLEAN is_enabled
)
{
	ENUM_TOOLBAR_IMAGE image;
	BOOLEAN is_fullscreensilent;
	BOOLEAN is_mute;

	is_fullscreensilent = r_config_getboolean (CFG_NOTIFICATIONS_FULLSCREEN_SILENT_MODE, FALSE, NULL);
	is_mute = !r_config_getboolean (CFG_NOTIFICATIONS_SOUND, TRUE, NULL);

	if (!is_enabled)
	{
		image = TOOLBAR_IMAGE_NOTIFICATIONS_OFF;
	}
	else if (is_fullscreensilent)
	{
		image = is_mute ? TOOLBAR_IMAGE_NOTIFICATIONS_FULLSCREEN_MUTE : TOOLBAR_IMAGE_NOTIFICATIONS_FULLSCREEN;
	}
	else
	{
		image = is_mute ? TOOLBAR_IMAGE_NOTIFICATIONS_MUTE : TOOLBAR_IMAGE_NOTIFICATIONS;
	}

	r_toolbar_setbutton (config.hrebar, IDC_TOOLBAR, IDM_ENABLENOTIFICATIONS_CHK, NULL, 0, 0, image);

	if (config.htoolbar)
		toolbar_setnotifycaption ();
}


VOID toolbar_setfont ()
{
	if (config.htoolbar)
		r_ctrl_setfont (config.htoolbar, 0, config.wnd_font);

	if (config.hsearchbar)
		r_ctrl_setfont (config.hsearchbar, 0, config.wnd_font);
}

VOID toolbar_refreshstatus (
	_In_ HWND hwnd
)
{
	ITEM_STATUS status = {0};
	PITEM_TAB_CONTEXT tab_context;
	PR_STRING string[STATUSBAR_PARTS_COUNT] = {0};
	LONG calculated_width = 0, parts[STATUSBAR_PARTS_COUNT] = {0}, size[STATUSBAR_PARTS_COUNT] = {0}, spacing;
	INT total_count = 0, visible_count, selected_count = 0;
	HWND hstatus;
	HDC hdc;
	LONG dpi_value;

	hstatus = GetDlgItem (hwnd, IDC_STATUSBAR);

	if (!hstatus)
		return;

	hdc = GetDC (hstatus);

	if (!hdc)
		return;

	r_dc_fixfont (hdc, hwnd, IDC_STATUSBAR);

	rulesfile_getcount (&status);

	tab_context = listview_getcontext (hwnd, INT_ERROR);

	if (tab_context)
	{
		total_count = r_listview_getitemcount (hwnd, tab_context->listview_id);
		selected_count = r_listview_getselectedcount (hwnd, tab_context->listview_id);
	}

	visible_count = 0;

	for (INT i = 0; i < total_count; i++)
	{
		if (!listview_isitemhidden (r_listview_getitemlparam (hwnd, tab_context->listview_id, i)))
			visible_count += 1;
	}

	dpi_value = r_dc_getwindowdpi (hwnd);

	spacing = theme_getstatusbarspacing (dpi_value);

	for (ULONG_PTR i = 0; i < RTL_NUMBER_OF (parts); i++)
	{
		switch (i)
		{
			case 1:
			{
				string[i] = r_format_string (L"%s: %" TEXT (PR_ULONG_PTR), r_locale_getstring (IDS_STATUS_UNUSED_APPS), status.apps_unused_count);
				break;
			}

			case 2:
			{
				string[i] = r_format_string (L"%s: %" TEXT (PR_ULONG_PTR), r_locale_getstring (IDS_STATUS_TIMER_APPS), status.apps_timer_count);
				break;
			}

			case 3:
			{
				if (tab_context)
					string[i] = r_format_string (L"%s: %" TEXT (PR_ULONG_PTR) L"/%" TEXT (PR_ULONG_PTR), r_locale_getstring (IDS_STATUS_TOTAL), (ULONG_PTR)selected_count, (ULONG_PTR)visible_count);

				break;
			}

			case STATUSBAR_PART_NETWORKHIDDEN:
			{
				if (tab_context && tab_context->listview_id == IDC_NETWORK && status.apps_networkhidden_count)
					string[i] = r_format_string (L"%s: %" TEXT (PR_ULONG_PTR), r_locale_getstring (IDS_STATUS_NETWORKHIDDEN_APPS), status.apps_networkhidden_count);

				break;
			}
		}

		if (i)
		{
			if (string[i])
			{
				size[i] = r_dc_getfontwidth (hdc, &string[i]->sr, NULL) + spacing;

				calculated_width += size[i];
			}
		}
	}

	// the flat status bar has no size grip, only a margin at the right edge
	parts[0] = r_ctrl_getwidth (hwnd, IDC_STATUSBAR) - calculated_width - spacing / 2;

	// a narrow window with long texts makes the first part negative, which the statusbar
	// interprets as "spring to the right edge" and garbles the whole layout
	if (parts[0] < 0)
		parts[0] = 0;

	for (ULONG_PTR i = 1; i < RTL_NUMBER_OF (parts); i++)
		parts[i] = parts[i - 1] + size[i];

	r_status_setparts (hwnd, IDC_STATUSBAR, parts, RTL_NUMBER_OF (parts));

	for (ULONG_PTR i = 1; i < STATUSBAR_PARTS_COUNT; i++)
	{
		if (string[i])
		{
			r_status_settext (hwnd, IDC_STATUSBAR, (LONG)i, string[i]->buffer);

			r_obj_dereference (string[i]);
		}
		else if (i == STATUSBAR_PART_NETWORKHIDDEN)
		{
			// the part shrinks to nothing, its old count must not stay behind in it
			r_status_settext (hwnd, IDC_STATUSBAR, (LONG)i, L"");
		}
	}

	ReleaseDC (hstatus, hdc);
}
