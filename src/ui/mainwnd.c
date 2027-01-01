// Copyright (c) 2027 Bolle - https://github.com/Bolle1987
// simplewall: Copyright (c) 2016-2026 Henry++

#include "lib/routine.h"
#include "ui/mainwnd.h"
#include "res/resource.h"
#include "app/app_frame.h"
#include "app/crash.h"
#include "app/instance.h"
#include "app/main.h"
#include "app/messagebox.h"
#include "app/messages.h"
#include "core/apptimer.h"
#include "core/autorule.h"
#include "core/blocklist.h"
#include "core/config_keys.h"
#include "core/events.h"
#include "core/filemonitor.h"
#include "core/filtersoff.h"
#include "core/logfile.h"
#include "core/model.h"
#include "core/packages.h"
#include "core/rulesfile.h"
#include "core/state.h"
#include "wfp/netevents.h"
#include "wfp/wfp.h"
#include "ui/colors.h"
#include "ui/commands.h"
#include "ui/ctrlhelpers.h"
#include "ui/editor/autoruleui.h"
#include "ui/help.h"
#include "ui/imagelists.h"
#include "ui/listview.h"
#include "ui/listview_text.h"
#include "ui/lockdown.h"
#include "ui/logview.h"
#include "ui/menus.h"
#include "ui/netmon.h"
#include "ui/notifications.h"
#include "ui/options/options.h"
#include "ui/options/options_blocklist.h"
#include "ui/options/options_frame.h"
#include "ui/options/options_interface.h"
#include "ui/options/resetall.h"
#include "ui/remoteguard.h"
#include "ui/search.h"
#include "ui/shortcuts.h"
#include "ui/tabs.h"
#include "ui/theme/theme.h"
#include "ui/toolbar.h"
#include "ui/tooltips.h"
#include "ui/trusted.h"
#include "ui/updates.h"
#include "ui/userrules.h"

// -1: no theme applied yet
static INT s_theme_applied = -1;
static BOOLEAN s_theme_applied_hc = FALSE;

INT mainwnd_theme_getmode ()
{
	PR_STRING string;
	INT mode = THEME_MODE_SYSTEM;

	string = r_config_getstring (CFG_DARK_THEME_ENABLED, NULL, NULL);

	if (string)
	{
		if (!r_obj_isstringempty (string))
			mode = r_config_getboolean (CFG_DARK_THEME_ENABLED, FALSE, NULL) ? THEME_MODE_DARK : THEME_MODE_LIGHT;

		r_obj_dereference (string);
	}

	return mode;
}

VOID mainwnd_theme_checkmenu (
	_In_opt_ HMENU hmenu
)
{
	BOOLEAN is_enable;

	if (!hmenu)
		return;

	r_menu_checkitem (hmenu, IDM_THEME_SYSTEM, IDM_THEME_DARK, MF_BYCOMMAND, IDM_THEME_SYSTEM + mainwnd_theme_getmode ());

	is_enable = !r_theme_ishighcontrast ();

	for (UINT i = IDM_THEME_SYSTEM; i <= IDM_THEME_DARK; i++)
		r_menu_enableitem (hmenu, i, FALSE, is_enable);

	r_menu_enableitem (hmenu, IDM_TABUSEACCENT_CHK, FALSE, is_enable);
}

// a repaint alone leaves the title bar, the combo boxes and the buttons in the old theme; hidden
// pages are children of the window and follow
static VOID mainwnd_theme_applywindow (
	_In_ HWND hwnd
)
{
	theme_initialize (hwnd, r_theme_isenabled ());

	// the non-client area once more, so the title bar shows the new DWM colors at once
	SetWindowPos (hwnd, NULL, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);

	RedrawWindow (hwnd, NULL, NULL, RDW_ALLCHILDREN | RDW_INVALIDATE | RDW_ERASE | RDW_FRAME);
}

// EnumThreadWindows of mainwnd_theme_apply: a shown dialog other than the main window (lparam); the
// message windows keep the look they were made with (the own dark one, theme_taskdialog.c, or the
// TaskDialog of Windows, which draws itself)
static BOOL CALLBACK mainwnd_theme_enumwindows (
	_In_ HWND hwnd,
	_In_ LPARAM lparam
)
{
	WCHAR class_name[16];

	if (hwnd == (HWND)lparam || !IsWindowVisible (hwnd))
		return TRUE;

	if (!GetClassNameW (hwnd, class_name, RTL_NUMBER_OF (class_name)) || r_str_compare (class_name, L"#32770", TRUE) != 0)
		return TRUE;

	if (GetPropW (hwnd, L"r_taskdialog") || FindWindowExW (hwnd, NULL, L"DirectUIHWND", NULL))
		return TRUE;

	mainwnd_theme_applywindow (hwnd);

	return TRUE;
}

VOID mainwnd_theme_apply (
	_In_ HWND hwnd
)
{
	PITEM_TAB_CONTEXT tab_context;
	BOOLEAN is_dark;

	s_theme_applied = r_theme_isenabled ();
	s_theme_applied_hc = r_theme_ishighcontrast ();

	theme_initialize (hwnd, r_theme_isenabled ());

	// the default highlight colors follow the theme, otherwise the rows keep the other theme's
	// colors until the next start. Also in high contrast (which shows none, listview_text_custdraw),
	// so Options -> Colors and the lists after high contrast show the chosen theme's colors
	is_dark = r_theme_isdarkselected ();

	colors_setdefault (config.color_network, is_dark ? LV_COLOR_CONNECTION_DARK : LV_COLOR_CONNECTION);
	colors_setdefault (config.color_nonremovable, is_dark ? LV_COLOR_UNDELETE_DARK : LV_COLOR_UNDELETE);
	colors_setdefault (config.color_invalid, is_dark ? LV_COLOR_INVALID_DARK : LV_COLOR_INVALID);
	colors_setdefault (config.color_special, is_dark ? LV_COLOR_SPECIAL_DARK : LV_COLOR_SPECIAL);
	colors_setdefault (config.color_signed, is_dark ? LV_COLOR_SIGNED_DARK : LV_COLOR_SIGNED);
	colors_setdefault (config.color_system, is_dark ? LV_COLOR_SYSTEM_DARK : LV_COLOR_SYSTEM);
	colors_setdefault (config.color_pico, is_dark ? LV_COLOR_PICO_DARK : LV_COLOR_PICO);

	for (INT i = 0; i < r_tab_getitemcount (hwnd, IDC_TAB); i++)
	{
		tab_context = listview_getcontext (hwnd, i);

		if (tab_context)
			r_listview_redraw (hwnd, tab_context->listview_id);
	}

	mainwnd_theme_checkmenu (GetMenu (hwnd));

	RedrawWindow (hwnd, NULL, NULL, RDW_ALLCHILDREN | RDW_INVALIDATE | RDW_ERASE | RDW_FRAME);

	// every other open window of bwall classic the same way as when it opens; without it their controls
	// keep the old theme until the mouse passes over them
	EnumThreadWindows (GetCurrentThreadId (), &mainwnd_theme_enumwindows, (LPARAM)hwnd);
}

VOID mainwnd_theme_setmode (
	_In_ HWND hwnd,
	_In_ INT mode
)
{
	if (mode == THEME_MODE_SYSTEM)
	{
		r_config_setstring (CFG_DARK_THEME_ENABLED, NULL, NULL);
	}
	else
	{
		r_config_setboolean (CFG_DARK_THEME_ENABLED, mode == THEME_MODE_DARK, NULL);
	}

	mainwnd_theme_apply (hwnd);
}

// WM_SETTINGCHANGE "ImmersiveColorSet" also comes for accent color changes, so redraw only when the
// theme really changed; a high contrast switch (SPI_SETHIGHCONTRAST) reapplies everything
VOID mainwnd_theme_onsettingchange (
	_In_ HWND hwnd,
	_In_ WPARAM wparam,
	_In_ LPARAM lparam
)
{
	R_STRINGREF sr;
	HWND hoptions;

	r_theme_invalidatehighcontrast ();

	if (wparam == SPI_SETNONCLIENTMETRICS)
		tabs_recompute (hwnd, FALSE);

	if (wparam == SPI_SETHIGHCONTRAST || s_theme_applied_hc != r_theme_ishighcontrast ())
	{
		mainwnd_theme_apply (hwnd);

		tabs_recompute (hwnd, FALSE);

		hoptions = options_frame_getwindow ();

		if (hoptions)
			r_wnd_sendmessage (hoptions, 0, RM_LOCALIZE, 0, 0);

		return;
	}

	if (!r_wnd_getmessagestring (lparam) || mainwnd_theme_getmode () != THEME_MODE_SYSTEM)
		return;

	r_obj_initializestringref (&sr, (LPWSTR)lparam);

	if (!r_str_isequal2 (&sr, L"ImmersiveColorSet", TRUE))
		return;

	if (s_theme_applied == -1 || s_theme_applied != (INT)r_theme_isenabled ())
		mainwnd_theme_apply (hwnd);
}

VOID mainwnd_setruleenabled (
	_In_ HWND hwnd,
	_In_ INT listview_id,
	_In_ INT item_id,
	_In_ PITEM_RULE ptr_rule,
	_In_ BOOLEAN is_enabled
)
{
	PR_LIST rules;

	if (ptr_rule->is_enabled == is_enabled)
		return;

	listview_lock (hwnd, listview_id);

	rulesfile_ruleenable (ptr_rule, is_enabled, TRUE);

	if (item_id != INT_ERROR)
		listview_setruleiteminfo (hwnd, listview_id, item_id, ptr_rule, TRUE);

	listview_unlock (hwnd, listview_id);

	// only the filter update needs installed filters, the choice itself is saved below either
	// way, otherwise the change would be lost on the next start
	if (wfp_isfiltersinstalled ())
	{
		wfp_queuerulefilters (ptr_rule);

		// a revert switches the rule off and the queued apply skips it; an allow rule for incoming
		// remote desktop goes on trial when switched off
		rules = r_obj_createlist (1, NULL);
		r_obj_addlistitem (rules, ptr_rule, NULL);

		remoteguard_checkrules (hwnd, rules);

		if (!is_enabled)
			remoteguard_checkallowrules (hwnd, rules);

		r_obj_dereference (rules);
	}

	// Windows moves the item into its group by itself (I_GROUPIDCALLBACK)
	toolbar_status_queuerefresh (hwnd);
	listview_queuegrouprefresh (hwnd, listview_id);

	rulesfile_save_queue (hwnd);
}

static LONG s_main_default_height = 0; // outer height of the dialog template at 96 dpi, ui thread only
static BOOLEAN s_main_is_defaultsizepending = FALSE;
static BOOLEAN s_main_is_initialized = FALSE;

static LONG mainwnd_getdefaultwidth (
	_In_ HWND hwnd
)
{
	static CONST INT rule_ids[] = {IDC_RULES_SYSTEM, IDC_RULES_CUSTOM, IDC_RULES_BLOCKLIST, IDC_APPS_PROGRAM, IDC_APPS_SERVICE, IDC_APPS_UWP, IDC_NETWORK};

	MONITORINFO monitor_info = {0};
	RECT window_rect, listview_rect, client_rect;
	HMONITOR hmonitor;
	HWND hlistview;
	LONG width, row_width, frame_width;

	width = tabs_getminwindowwidth (hwnd);

	if (!width || !GetWindowRect (hwnd, &window_rect))
		return width;

	for (ULONG_PTR i = 0; i < RTL_NUMBER_OF (rule_ids); i++)
	{
		hlistview = GetDlgItem (hwnd, rule_ids[i]);

		if (!hlistview || !GetWindowRect (hlistview, &listview_rect) || !GetClientRect (hlistview, &client_rect))
			continue;

		if (listview_rect.right <= listview_rect.left)
			continue;

		row_width = listview_getminrowwidth (hwnd, rule_ids[i]);

		if (!row_width)
			continue;

		// a vertical scrollbar the list shows now is taken out, one is always added
		frame_width = (window_rect.right - window_rect.left) - client_rect.right;

		if (GetWindowLongPtrW (hlistview, GWL_STYLE) & WS_VSCROLL)
			frame_width -= r_dc_getsystemmetrics (SM_CXVSCROLL, r_dc_getwindowdpi (hwnd));

		frame_width += r_dc_getsystemmetrics (SM_CXVSCROLL, r_dc_getwindowdpi (hwnd));

		width = max (width, row_width + frame_width);
	}

	hmonitor = MonitorFromWindow (hwnd, MONITOR_DEFAULTTONEAREST);
	monitor_info.cbSize = sizeof (monitor_info);

	if (hmonitor && GetMonitorInfoW (hmonitor, &monitor_info))
		width = min (width, monitor_info.rcWork.right - monitor_info.rcWork.left);

	return width;
}

static VOID mainwnd_setdefaultsize (
	_In_ HWND hwnd,
	_In_ BOOLEAN is_center
)
{
	R_RECTANGLE rectangle;
	RECT window_rect;
	LONG width, height;

	if (IsZoomed (hwnd) || IsIconic (hwnd))
		ShowWindow (hwnd, SW_RESTORE);

	if (!GetWindowRect (hwnd, &window_rect))
		return;

	width = mainwnd_getdefaultwidth (hwnd);

	if (!width)
		return;

	height = s_main_default_height ? r_dc_getdpi (s_main_default_height, r_dc_getwindowdpi (hwnd)) : (window_rect.bottom - window_rect.top);

	r_wnd_recttorectangle (&rectangle, &window_rect);

	rectangle.width = width;
	rectangle.height = height;

	r_wnd_adjustrectangletoworkingarea (&rectangle, hwnd);

	SetWindowPos (hwnd, NULL, rectangle.left, rectangle.top, rectangle.width, rectangle.height, SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOOWNERZORDER);

	if (is_center)
		r_wnd_center (hwnd, NULL);
}

static VOID mainwnd_resetview (
	_In_ HWND hwnd
)
{
	PITEM_TAB_CONTEXT tab_context;
	INT count;

	r_wnd_top (hwnd, r_config_getboolean (CFG_ALWAYS_ON_TOP, FALSE, NULL));

	options_interface_colorstyle_checkmenu (GetMenu (hwnd));

	if (!resetall_isselected (RESETALL_VIEW))
		goto ResetColumns;

	tabs_updatetrusted (hwnd);
	tabs_updateconnections (hwnd);

	menus_checktabsmenu (GetMenu (hwnd));

	tabs_is_styleread = FALSE;

	// the place first, the layout follows below
	tabs_getstyle ();
	tabs_applyposition (hwnd);

	tabs_setstyle (hwnd, tabs_getstyle ());

	r_config_setstring (CFG_TAB_STYLE, NULL, NULL);

	tabs_checkviewmenu (GetMenu (hwnd));

	tabs_checkindicatormenu (GetMenu (hwnd), tabs_isbar ());

	r_menu_checkitem (GetMenu (hwnd), IDM_TABUSEACCENT_CHK, 0, MF_BYCOMMAND, tabs_isaccent ());

	groups_is_styleread = FALSE;

	tabs_groups_checkstylemenu (GetMenu (hwnd), tabs_groups_getstyle ());

	r_config_setstring (CFG_OPTIONS_GROUP_STYLE, NULL, NULL);

	listview_loadfont (r_dc_getwindowdpi (hwnd));

ResetColumns:

	count = r_tab_getitemcount (hwnd, IDC_TAB);

	for (INT i = 0; i < count + TABS_HIDDEN_COUNT; i++)
	{
		tab_context = (i < count) ? listview_getcontext (hwnd, i) : tabs_gethiddencontext (i - count);

		if (!tab_context)
			continue;

		listview_setfont (hwnd, tab_context->listview_id);
		listview_setview (hwnd, tab_context->listview_id);
		listview_restorecolumns (hwnd, tab_context->listview_id);
		listview_sort (hwnd, tab_context->listview_id, INT_ERROR, FALSE);
		listview_resize (hwnd, tab_context->listview_id);
	}

	// both lists of "Custom", the tab names only one of them
	for (INT i = 0; i < 2; i++)
	{
		INT listview_id = i ? IDC_AUTORULES : IDC_RULES_CUSTOM;

		listview_setfont (hwnd, listview_id);
		listview_setview (hwnd, listview_id);
		listview_restorecolumns (hwnd, listview_id);
		listview_sort (hwnd, listview_id, INT_ERROR, FALSE);
		listview_resize (hwnd, listview_id);
	}

	r_wnd_sendmessage (hwnd, 0, WM_SIZE, 0, 0);
}

// The notification mask can contain more than one drive-letter bit.
static BOOLEAN mainwnd_isapphavedriveinmask (
	_In_ ULONG unitmask
)
{
	for (INT i = 0; i < PR_DEVICE_COUNT; ++i)
	{
		if ((unitmask & (1UL << i)) && rulesfile_isapphavedrive (i))
			return TRUE;
	}

	return FALSE;
}

static VOID mainwnd_initoptions ()
{
	options_frame_addpage (IDD_OPTIONS_GENERAL, IDS_GENERAL, IDP_OPTIONS_GENERAL);
	options_frame_addpage (IDD_OPTIONS_INTERFACE, IDS_TITLE_INTERFACE, IDP_OPTIONS_APPEARANCE);
	options_frame_addpage (IDD_OPTIONS_RULES, IDS_OPTIONSPAGE_RULES, IDP_OPTIONS_RULES);
	options_frame_addpage (IDD_OPTIONS_PROTOCOLS, IDS_OPTIONSPAGE_PROTOCOLS, IDP_OPTIONS_PROTOCOLS);

	options_frame_addpage (IDD_OPTIONS_BLOCKLIST_SOURCES, IDS_BLOCKLISTS, IDP_BLOCKLIST);

	options_frame_addpage (IDD_OPTIONS_NOTIFICATIONS, IDS_TITLE_NOTIFICATIONS, IDP_NOTIFICATIONS);
	options_frame_addpage (IDD_OPTIONS_LOGGING, IDS_OPTIONSPAGE_LOGGING, IDP_TAB_LOG);
	options_frame_addpage (IDD_OPTIONS_SEARCH, IDS_OPTIONSPAGE_SEARCH, IDP_OPTIONS_SEARCH);
	options_frame_addpage (IDD_OPTIONS_SHORTCUTS, IDS_OPTIONSPAGE_SHORTCUTS, IDP_OPTIONS_SHORTCUTS);

	options_frame_addpageex (IDD_OPTIONS_SECURITY, IDS_OPTIONSPAGE_SECURITY, IDP_OPTIONS_SECURITY, R_OPTIONS_PAGE_NORESET | R_OPTIONS_PAGE_GAPBEFORE);

	resetall_register ();
}

static VOID mainwnd_oninitdialog (
	_In_ HWND hwnd
)
{
	ENUM_INSTALL_TYPE install_type;
	LONG dpi_value;
	BOOLEAN is_rebuilt = FALSE;
	BOOLEAN guard_ready;

	dpi_value = r_dc_getwindowdpi (hwnd);

	app_frame_sethwnd (hwnd);

	// the window still has the size of the dialog template here: its height is the default
	// one, its width follows the tab strip (mainwnd_setdefaultsize, once the tabs have text)
	{
		RECT window_rect;
		PR_STRING size_string;

		if (GetWindowRect (hwnd, &window_rect))
			s_main_default_height = r_calc_multipledivide (window_rect.bottom - window_rect.top, USER_DEFAULT_SCREEN_DPI, dpi_value);

		size_string = r_config_getstring (CFG_SIZE, NULL, CFG_SECTION_WINDOW);

		if (size_string)
		{
			r_obj_dereference (size_string);
		}
		else
		{
			s_main_is_defaultsizepending = TRUE;
		}
	}

	main_initialize (hwnd);

	shortcuts_initialize ();

	BufferedPaintInit ();

	DragAcceptFiles (hwnd, TRUE);

	r_window_restoreposition (hwnd, CFG_SECTION_WINDOW);

	imagelists_init (hwnd, dpi_value);

	toolbar_init (hwnd, dpi_value);
	toolbar_resize (hwnd, dpi_value);

	// "Show log" and "Clear log" start enabled, the file may not exist yet
	logfile_updatefilestate (NULL, NULL);

	tabs_init (hwnd, dpi_value);

	// the lists are filled below, once the startup cleanups are through
	rulesfile_load (hwnd, NULL, &is_rebuilt);
	rulesfile_backupatstart ();

	if (r_config_getboolean (CFG_AUTO_REMOVE_UNUSED_APPS, FALSE, NULL))
	{
		// the last known good copy (*.lkg) is made only once per session (rulesfile_save), so force
		// it now, before anything is removed below, to keep a recovery copy of the original state
		rulesfile_save_flush (hwnd);
		rulesfile_removeunusedapps (hwnd);
	}

	rulesfile_purgemissingapps (hwnd);

	// the first load always rebuilds the (empty) tables
	if (is_rebuilt)
		listview_additems (hwnd);

	crash_purgedumps (r_config_getlong (CFG_CRASH_DUMPS_RETENTION_DAYS, CRASHDUMPS_RETENTION_DEFAULT, NULL));

	// a remote lockout guard trial that never finished (bwall classic crashed or was closed while the
	// filters were on trial) left its persistent provider/sublayer behind, which would read as
	// "filters enabled" below and bring them back unguarded
	guard_ready = remoteguard_cleanup ();

	// trial leftovers of block and allow rules, before the filters below bring them back
	remoteguard_ruletrialcleanup (hwnd);
	remoteguard_allowtrialcleanup (hwnd);

	if (!WTSRegisterSessionNotification (hwnd, NOTIFY_FOR_THIS_SESSION))
		r_log (LOG_LEVEL_WARNING, NULL, L"WTSRegisterSessionNotification", GetLastError (), NULL);

	// from here on a second process that changes the filters tells this instance; the first
	// apply below already takes in whatever it did until then
	instance_createfiltersevent ();

	install_type = guard_ready ? wfp_getinstalltype () : INSTALL_DISABLED;

	if (guard_ready && install_type == INSTALL_DISABLED && r_config_getboolean (CFG_ENABLE_FILTERS_ON_STARTUP, FALSE, NULL))
	{
		// in a remote desktop session the lockout guard tries the filters first when the rules
		// would cut remote desktop off; otherwise this would switch them straight back on
		// after the guard reverted them and the user reconnected
		if (remoteguard_isneeded () && remoteguard_isrdpcutoff ())
		{
			remoteguard_start (hwnd);
		}
		else
		{
			install_type = INSTALL_ENABLED;
		}
	}

	if (install_type != INSTALL_DISABLED)
	{
		if (install_type == INSTALL_ENABLED_TEMPORARY)
			config.is_filterstemporary = TRUE;

		main_changefilters (hwnd, TRUE, TRUE);
	}
	else if (!remoteguard_isactive ())
	{
		r_status_settext (hwnd, IDC_STATUSBAR, 0, toolbar_getstatelocale (install_type));
	}

	// a trial started above counts as installed
	filtersoff_setfiltersinstalled (install_type != INSTALL_DISABLED || remoteguard_isactive ());

	if (filtersoff_isautorulespaused ())
	{
		filtersoff_setscanpending ();
	}
	else
	{
		autorule_startupscan ();
	}

	mainwnd_initoptions ();

	netmon_initialize (hwnd);

	tabs_updatetrusted (hwnd);

	tabs_updateconnections (hwnd);

	tabs_settabid (hwnd, options_starttab_getlistview ());

	// the app monitor and the blocklist schedule start with the first RM_INITIALIZE, after the
	// tray icon (mainwnd_onfirstinitialize)
}

// The first pass of the app monitor may find a changed file at once, and the balloon about it needs
// the tray icon menus_initialize has just created. RM_INITIALIZE comes again after "Reset all", which
// must not start the download "after startup" anew.
static VOID mainwnd_onfirstinitialize (
	_In_ HWND hwnd
)
{
	filemonitor_enable ();

	blocklist_startschedule (hwnd);

	updates_startschedule (hwnd);
}

static VOID mainwnd_ontrayicon (
	_In_ HWND hwnd,
	_In_ LPARAM lparam
)
{
	switch (LOWORD (lparam))
	{
		case NIN_KEYSELECT:
		{
			if (GetForegroundWindow () != hwnd)
				r_wnd_toggle (hwnd, TRUE);

			break;
		}

		case WM_MBUTTONUP:
		{
			r_ctrl_sendcommand (hwnd, IDM_TRAY_LOGSHOW, 0);
			break;
		}

		case WM_LBUTTONUP:
		{
			if (r_config_getboolean (CFG_TRAY_ICON_SINGLE_CLICK, TRUE, NULL))
			{
				r_wnd_toggle (hwnd, FALSE);
			}
			else
			{
				SetForegroundWindow (hwnd);
			}

			break;
		}

		case WM_LBUTTONDBLCLK:
		{
			if (!r_config_getboolean (CFG_TRAY_ICON_SINGLE_CLICK, TRUE, NULL))
				r_wnd_toggle (hwnd, FALSE);

			break;
		}

		case WM_CONTEXTMENU:
		{
			menus_traycontextmenu (hwnd);
			break;
		}
	}
}

static BOOLEAN s_is_saving = FALSE;

VOID mainwnd_refreshrules (
	_In_ HWND hwnd
)
{
	if (s_is_saving)
		return;

	s_is_saving = TRUE;

	listview_flushgrouprefresh (hwnd);
	wfp_flushqueuedfilters ();

	if (g_rulesfile_info.is_readonly)
	{
		if (!NT_SUCCESS (g_rulesfile_info.load_error))
			messagebox_error (hwnd, r_locale_getstring (IDS_RULESFILE_LOAD_READONLY), g_rulesfile_info.load_error, g_rulesfile_info.rules_path->buffer, ET_NATIVE);
	}
	else if (NT_SUCCESS (rulesfile_save_flush (hwnd)))
	{
		mainwnd_loadrulesfile (hwnd, NULL);
		main_changefilters (hwnd, TRUE, FALSE);
	}

	s_is_saving = FALSE;
}

NTSTATUS mainwnd_loadrulesfile (
	_In_ HWND hwnd,
	_In_opt_ PR_STRING path_custom
)
{
	BOOLEAN is_rebuilt = FALSE;
	NTSTATUS status;

	status = rulesfile_load (hwnd, path_custom, &is_rebuilt);

	if (is_rebuilt)
	{
		listview_clearitems (hwnd);
		listview_additems (hwnd);
	}

	if (NT_SUCCESS (status))
		PostMessageW (hwnd, WM_HASH_WARNING, 0, 0);

	return status;
}

static ULONG_PTR s_blocklist_retry = 0;

static VOID mainwnd_onblocklistupdated (
	_In_ HWND hwnd,
	_In_ ULONG_PTR generation
)
{
	ULONG_PTR claimed = blocklist_claimreload (generation);

	if (!claimed)
		return;

	if (s_blocklist_retry)
	{
		KillTimer (hwnd, TIMERID_BLOCKLIST_RELOAD);
		s_blocklist_retry = 0;
	}

	listview_resetemptytext (hwnd, IDC_RULES_BLOCKLIST);

	// a scheduled update at startup regularly lands here while the initial filter
	// apply is still running; dropping the message would leave the fresh cache files
	// unused until the next restart, so try again shortly instead
	if (wfp_isfiltersapplying ())
	{
		s_blocklist_retry = claimed;
		SetTimer (hwnd, TIMERID_BLOCKLIST_RELOAD, BLOCKLIST_RELOAD_RETRY_MSEC, NULL);
		return;
	}

	listview_flushgrouprefresh (hwnd);
	wfp_flushqueuedfilters ();
	rulesfile_save_flush (hwnd);

	blocklist_reload ();

	// the rows of every other list keep the g_rules_list indices they were created with
	listview_refreshtype (hwnd, DATA_RULE_BLOCKLIST);

	main_changefilters (hwnd, TRUE, FALSE);

	options_blocklist_refresh ();
}

static BOOLEAN mainwnd_confirmclose (
	_In_ HWND hwnd
)
{
	LPCWSTR cfg_name;
	LPWSTR locale_id;

	if (!wfp_isfiltersinstalled ())
		return TRUE;

	if (apptimer_isanyactive ())
	{
		cfg_name = CFG_CONFIRM_EXIT_TIMER;
		locale_id = IDS_QUESTION_TIMER;
	}
	else
	{
		cfg_name = CFG_CONFIRM_EXIT2;
		locale_id = IDS_QUESTION_EXIT;
	}

	return messagebox_confirm (hwnd, r_locale_getstring (locale_id), NULL, cfg_name, FALSE);
}

static VOID mainwnd_ontimer (
	_In_ HWND hwnd,
	_In_ WPARAM timer_id
)
{
	if (listview_ontimer (hwnd, timer_id))
		return;

	if (search_ontimer (hwnd, timer_id))
		return;

	if (toolbar_status_ontimer (hwnd, timer_id))
		return;

	if (logview_ontimer (hwnd, timer_id))
		return;

	if (timer_id == TIMERID_BLOCKLIST_RELOAD)
	{
		ULONG_PTR generation = s_blocklist_retry;

		KillTimer (hwnd, TIMERID_BLOCKLIST_RELOAD);
		s_blocklist_retry = 0;

		if (generation)
			mainwnd_onblocklistupdated (hwnd, generation);

		return;
	}

	if (blocklist_ontimer (hwnd, timer_id))
		return;

	if (updates_ontimer (hwnd, timer_id))
		return;

	if (lockdown_ontimer (hwnd, timer_id))
		return;

	if (menus_menutip_ontimer (hwnd, timer_id))
		return;

	if (notifications_ontimer (hwnd, timer_id))
		return;

	if (timer_id == TIMERID_TRAYSTART_RETRY)
	{
		KillTimer (hwnd, TIMERID_TRAYSTART_RETRY);

		// IDM_TRAY_START re-checks wfp_isfiltersapplying () itself and either completes the toggle or re-arms
		// this timer (bounded by s_traystart_retry_count in commands.c)
		SendMessageW (hwnd, WM_COMMAND, MAKEWPARAM (IDM_TRAY_START, 0), 0);
	}
}

static VOID mainwnd_ondestroy (
	_In_ HWND hwnd
)
{
	PITEM_TAB_CONTEXT tab_context_destroy;

	logfile_init (FALSE);

	netmon_stop (); // stop the monitor thread before the window/tray/WFP resources it touches go away
	packages_monitor_stop (); // likewise the services/packages registry monitor thread
	filemonitor_stop (); // and the file monitor: it disables apps, updates the list and queues rules file saves

	// widths are saved when a column border is dragged (HDN_ENDTRACK), not here
	for (INT tab_index = 0; tab_index < r_tab_getitemcount (hwnd, IDC_TAB); tab_index++)
	{
		tab_context_destroy = listview_getcontext (hwnd, tab_index);

		if (tab_context_destroy)
			listview_saveorder (hwnd, tab_context_destroy->listview_id);
	}

	// "Trusted apps", "History" and "Current" may be out of the strip
	for (INT i = 0; i < TABS_HIDDEN_COUNT; i++)
	{
		if (tabs_gethiddencontext (i))
			listview_saveorder (hwnd, tabs_gethiddencontext (i)->listview_id);
	}

	// both lists of "Custom", the tab names only one of them
	listview_saveorder (hwnd, IDC_RULES_CUSTOM);
	listview_saveorder (hwnd, IDC_AUTORULES);

	userrules_destroy (hwnd);

	tabs_destroyicons ();

	tabs_accuninit (hwnd);

	remoteguard_endruletrial (hwnd);
	remoteguard_endallowtrial (hwnd);
	blocklist_cancelupdate (); // a download still running must not post into a window that is going away

	listview_flushgrouprefresh (hwnd);
	search_flushfilter (hwnd);

	// Cancel the filter-queue timer and wait for its callback before the explicit flush.
	wfp_destroyfilterqueuetimer ();
	wfp_flushqueuedfilters ();

	rulesfile_destroysavetimer ();
	packages_destroyrescantimer ();

	// always drain and destroy the queue: wfp_applythread items keep running (and touch
	// the queue) after this window is gone, and whether lock_apply happens to be held
	// right now says nothing about whether an item is still queued
	r_workqueue_waitforfinish (&g_wfp_queue);
	r_workqueue_destroy (&g_wfp_queue);

	WTSUnRegisterSessionNotification (hwnd);

	// a lockdown is session-only, the next start is "Normal" again, and a remote desktop
	// trial's safety net must not bring a mode back after that
	lockdown_canceltrial ();
	wfp_lockdown_close ();

	r_tray_destroy (hwnd, &GUID_TrayIcon);

	wfp_uninitialize (wfp_getenginehandle (), FALSE);

	r_imagelist_destroy (config.himg_rules_small);
	r_imagelist_destroy (config.himg_rules_large);

	imagelists_destroyuserrules ();

	if (config.himg_rules_medium)
		r_imagelist_destroy (config.himg_rules_medium);

	if (config.himg_apps_medium)
		r_imagelist_destroy (config.himg_apps_medium);

	r_imagelist_destroy (config.himg_toolbar);

	lockdown_destroyimages ();

	BufferedPaintUnInit ();

	// the tab item lparam owns these allocations (see tabs_addwindowtabs) and nothing else
	// frees them. done last, after every flush above that may still resolve a tab context.
	for (INT tab_index = 0; tab_index < r_tab_getitemcount (hwnd, IDC_TAB); tab_index++)
	{
		tab_context_destroy = listview_getcontext (hwnd, tab_index);

		if (tab_context_destroy)
			r_mem_free (tab_context_destroy);
	}

	for (INT i = 0; i < TABS_HIDDEN_COUNT; i++)
	{
		if (tabs_gethiddencontext (i))
			r_mem_free (tabs_gethiddencontext (i));
	}

	PostQuitMessage (0);
}

static VOID mainwnd_ondropfiles (
	_In_ HWND hwnd,
	_In_ HDROP hdrop
)
{
	PITEM_APP ptr_app;
	PR_STRING path;
	ULONG app_hash = 0, length, numfiles;

	numfiles = DragQueryFileW (hdrop, UINT32_MAX, NULL, 0);

	for (ULONG i = 0; i < numfiles; i++)
	{
		length = DragQueryFileW (hdrop, i, NULL, 0);

		if (!length)
			continue;

		path = r_obj_createstring_ex (NULL, length * sizeof (WCHAR));

		if (!path)
			continue;

		if (DragQueryFileW (hdrop, i, path->buffer, length + 1))
		{
			r_str_trimtonullterminator (&path->sr);

			ptr_app = listview_addapplication (hwnd, path);

			if (ptr_app)
			{
				app_hash = ptr_app->app_hash;

				r_obj_dereference (ptr_app);
			}
		}

		r_obj_dereference (path);
	}

	DragFinish (hdrop);

	rulesfile_save (hwnd);

	if (!app_hash)
		return;

	listview_updateby_param (hwnd, app_hash, PR_SETITEM_UPDATE);
	listview_showitemby_param (hwnd, app_hash, TRUE);
}

static VOID mainwnd_ontabchange (
	_In_ HWND hwnd
)
{
	PITEM_TAB_CONTEXT tab_context;
	HWND hlistview;

	tab_context = listview_getcontext (hwnd, INT_ERROR);

	if (!tab_context)
		return;

	if (tab_context->listview_id == IDC_APPS_TRUSTED)
		trusted_refresh (hwnd);

	// the connections are only collected while their tab is in front, so start right away
	// instead of at the monitor's next 2 s poll
	if (tab_context->listview_id == IDC_NETWORK)
		netmon_wake ();

	userrules_layout (hwnd);

	search_applyfilter (hwnd, tab_context->listview_id, config.search_string);

	listview_updateby_id (hwnd, tab_context->listview_id, PR_UPDATE_FORCE | PR_UPDATE_NORESIZE);

	hlistview = GetDlgItem (hwnd, tab_context->listview_id);

	if (hlistview)
	{
		ShowWindow (hlistview, SW_SHOWNA);

		if (r_wnd_isvisible (hwnd, TRUE))
			SetFocus (hlistview);
	}

	listview_resize (hwnd, tab_context->listview_id);

	if (userrules_isshownwith (userrules_getotherlist (tab_context->listview_id), tab_context->listview_id))
		listview_updateby_id (hwnd, userrules_getotherlist (tab_context->listview_id), PR_UPDATE_FORCE);

	tabs_lastindex = r_tab_getcurrentitem (hwnd, IDC_TAB);
}

// FALSE vetoes the change
static BOOLEAN mainwnd_confirmitemchange (
	_In_ HWND hwnd,
	_In_ LPNMLISTVIEW lpnmlv
)
{
	ULONG_PTR app_hash;

	if (listview_islocked (hwnd, (INT)(INT_PTR)lpnmlv->hdr.idFrom))
		return TRUE;

	if (!(lpnmlv->uChanged & LVIF_STATE) || !lpnmlv->lParam)
		return TRUE;

	if (!(lpnmlv->hdr.idFrom >= IDC_APPS_PROGRAM && lpnmlv->hdr.idFrom <= IDC_APPS_UWP))
		return TRUE;

	app_hash = listview_getcontextcode (lpnmlv->lParam);

	if ((lpnmlv->uNewState & LVIS_STATEIMAGEMASK) == INDEXTOSTATEIMAGEMASK (LV_CHECKSTATE_UNCHECKED))
	{
		if (app_hash == config.my_hash)
			return messagebox_confirm (hwnd, r_locale_getstring (IDS_LOGLEVEL_WARNING), r_locale_getstring (IDS_WARNING_ME), NULL, FALSE);
	}
	else if ((lpnmlv->uNewState & LVIS_STATEIMAGEMASK) == INDEXTOSTATEIMAGEMASK (LV_CHECKSTATE_CHECKED))
	{
		if (app_hash == config.svchost_hash || app_hash == config.ntoskrnl_hash)
		{
			return messagebox_confirm (hwnd, r_locale_getstring (IDS_LOGLEVEL_WARNING), r_locale_getstring (IDS_WARNING_UNEXPECTED), NULL, FALSE);
		}
		else if (app_hash != config.my_hash)
		{
			return messagebox_confirm (hwnd, NULL, r_locale_getstring (IDS_QUESTION_ALLOW), CFG_CONFIRM_ALLOW, FALSE);
		}
	}

	return TRUE;
}

static VOID mainwnd_onitemchanged (
	_In_ HWND hwnd,
	_In_ LPNMLISTVIEW lpnmlv
)
{
	PITEM_RULE ptr_rule;
	PITEM_APP ptr_app;
	ULONG_PTR rule_idx;
	ULONG app_hash;
	BOOLEAN is_changed = FALSE, is_enabled;

	if ((lpnmlv->uChanged & LVIF_STATE) == 0)
		return;

	if ((lpnmlv->hdr.idFrom >= IDC_APPS_PROGRAM && lpnmlv->hdr.idFrom <= IDC_LOG) || lpnmlv->hdr.idFrom == IDC_APPS_TRUSTED || lpnmlv->hdr.idFrom == IDC_AUTORULES)
	{
		if ((lpnmlv->uNewState ^ lpnmlv->uOldState) & LVIS_SELECTED)
			toolbar_status_queuerefresh (hwnd); // debounced: a Shift-click/Ctrl+A select-all fires one LVN_ITEMCHANGED per row
	}

	if ((lpnmlv->uNewState & LVIS_STATEIMAGEMASK) != INDEXTOSTATEIMAGEMASK (LV_CHECKSTATE_UNCHECKED) && ((lpnmlv->uNewState & LVIS_STATEIMAGEMASK) != INDEXTOSTATEIMAGEMASK (LV_CHECKSTATE_CHECKED)))
		return;

	if (listview_islocked (hwnd, (INT)(INT_PTR)lpnmlv->hdr.idFrom))
		return;

	if (lpnmlv->hdr.idFrom == IDC_AUTORULES || (lpnmlv->hdr.idFrom == IDC_RULES_CUSTOM && userrules_ispathrow (listview_getcontextcode (lpnmlv->lParam))))
	{
		if (lpnmlv->lParam)
			autoruleui_oncheck (hwnd, lpnmlv);

		return;
	}

	is_enabled = (lpnmlv->uNewState & LVIS_STATEIMAGEMASK) == INDEXTOSTATEIMAGEMASK (LV_CHECKSTATE_CHECKED);

	if (lpnmlv->hdr.idFrom >= IDC_APPS_PROGRAM && lpnmlv->hdr.idFrom <= IDC_APPS_UWP)
	{
		app_hash = (ULONG)listview_getcontextcode (lpnmlv->lParam);
		ptr_app = rulesfile_getappitem (app_hash);

		if (!ptr_app)
			return;

		if (ptr_app->is_enabled != is_enabled)
		{
			ptr_app->is_enabled = is_enabled;

			listview_lock (hwnd, (INT)(INT_PTR)lpnmlv->hdr.idFrom);
			listview_setappiteminfo (hwnd, (INT)(INT_PTR)lpnmlv->hdr.idFrom, lpnmlv->iItem, ptr_app);
			listview_unlock (hwnd, (INT)(INT_PTR)lpnmlv->hdr.idFrom);

			if (is_enabled)
				notifications_freeobject (NULL, ptr_app);

			if (!is_enabled && apptimer_isset (ptr_app))
				apptimer_reset (ptr_app);

			// the choice itself is saved whether or not filters are installed,
			// otherwise the change would be lost on the next start
			is_changed = TRUE;

			if (wfp_isfiltersinstalled ())
				wfp_queueappfilters (ptr_app);
		}

		r_obj_dereference (ptr_app);
	}
	else if (lpnmlv->hdr.idFrom >= IDC_RULES_BLOCKLIST && lpnmlv->hdr.idFrom <= IDC_RULES_CUSTOM)
	{
		rule_idx = listview_getcontextcode (lpnmlv->lParam);
		ptr_rule = rulesfile_getrulebyid (rule_idx);

		if (!ptr_rule)
			return;

		if (ptr_rule->is_enabled != is_enabled)
		{
			mainwnd_setruleenabled (hwnd, (INT)(INT_PTR)lpnmlv->hdr.idFrom, lpnmlv->iItem, ptr_rule, is_enabled);

			// the source's checkbox in the options is the same switch
			if (lpnmlv->hdr.idFrom == IDC_RULES_BLOCKLIST)
				options_blocklist_refresh ();
		}

		r_obj_dereference (ptr_rule);
	}

	if (is_changed)
	{
		toolbar_status_queuerefresh (hwnd);
		listview_queuegrouprefresh (hwnd, (INT)(INT_PTR)lpnmlv->hdr.idFrom);

		rulesfile_save_queue (hwnd);
	}
}

static VOID mainwnd_ondblclick (
	_In_ HWND hwnd,
	_In_ LPNMITEMACTIVATE lpnmlv
)
{
	LPNMMOUSE lpmouse;

	if (lpnmlv->iItem == INT_ERROR)
		return;

	if ((lpnmlv->hdr.idFrom >= IDC_APPS_PROGRAM && lpnmlv->hdr.idFrom <= IDC_LOG) || lpnmlv->hdr.idFrom == IDC_APPS_TRUSTED || lpnmlv->hdr.idFrom == IDC_AUTORULES)
	{
		r_ctrl_sendcommand (hwnd, IDM_PROPERTIES, 0);
	}
	else if (lpnmlv->hdr.idFrom == IDC_STATUSBAR)
	{
		lpmouse = (LPNMMOUSE)lpnmlv;

		// the part order is defined by toolbar_refreshstatus() in toolbar.c
		if (lpmouse->dwItemSpec == STATUSBAR_PART_STATE)
		{
			r_ctrl_sendcommand (hwnd, IDM_SELECT_ALL, 0);
		}
		else if (lpmouse->dwItemSpec == STATUSBAR_PART_UNUSED)
		{
			r_ctrl_sendcommand (hwnd, IDM_PURGE_UNUSED, 0);
		}
		else if (lpmouse->dwItemSpec == STATUSBAR_PART_TIMERS)
		{
			r_ctrl_sendcommand (hwnd, IDM_PURGE_TIMERS, 0);
		}
		else if (lpmouse->dwItemSpec == STATUSBAR_PART_NETWORKHIDDEN)
		{
			netmon_showhiddengroup (hwnd);
		}
	}
}

static VOID mainwnd_setemptymarkup (
	_Inout_ NMLVEMPTYMARKUP* lpnmlv,
	_In_ LPCWSTR text,
	_In_opt_ LPCWSTR path
)
{
	WCHAR buffer[0x200];
	ULONG_PTR length = 0;

	if (path)
	{
		r_str_printf (buffer, RTL_NUMBER_OF (buffer), L"%s\n%s", text, path);
	}
	else
	{
		r_str_copy (buffer, RTL_NUMBER_OF (buffer), text);
	}

	// the markup treats "&" as a mnemonic prefix, and a page name may hold one ("Firewall & rules")
	for (ULONG_PTR i = 0; buffer[i] && length + 2 < RTL_NUMBER_OF (lpnmlv->szMarkup); i++)
	{
		if (buffer[i] == L'&')
			lpnmlv->szMarkup[length++] = L'&';

		lpnmlv->szMarkup[length++] = buffer[i];
	}

	lpnmlv->szMarkup[length] = UNICODE_NULL;
}

static VOID mainwnd_setblocklistemptymarkup (
	_Inout_ NMLVEMPTYMARKUP* lpnmlv
)
{
	WCHAR path[0x100];

	if (blocklist_isupdating ())
	{
		mainwnd_setemptymarkup (lpnmlv, r_locale_getstring (IDS_BLOCKLIST_LOADING), NULL);
	}
	else if (!blocklist_isanyenabled ())
	{
		r_str_printf (path, RTL_NUMBER_OF (path), L"%s -> %s", r_locale_getstring (IDS_OPTIONS), r_locale_getstring (IDS_BLOCKLISTS));

		mainwnd_setemptymarkup (lpnmlv, r_locale_getstring (IDS_BLOCKLIST_NOSOURCE), path);
	}
	else
	{
		r_str_printf (path, RTL_NUMBER_OF (path), L"%s -> %s -> %s", r_locale_getstring (IDS_OPTIONS), r_locale_getstring (IDS_BLOCKLISTS), r_locale_getstring (IDS_BLOCKLISTSOURCES_UPDATENOW));

		mainwnd_setemptymarkup (lpnmlv, r_locale_getstring (IDS_BLOCKLIST_NOTLOADED), path);
	}
}

static INT_PTR mainwnd_onnotify (
	_In_ HWND hwnd,
	_In_ LPARAM lparam
)
{
	LPNMHDR nmlp;

	nmlp = (LPNMHDR)lparam;

	switch (nmlp->code)
	{
		case TTN_GETDISPINFOW:
		{
			tabs_gettooltip (hwnd, (LPNMTTDISPINFOW)lparam);

			break;
		}

		case HDN_BEGINTRACK:
		{
			// a hidden column sits at 0 width right on its neighbor's border, so dragging
			// that border could pull it open behind the header menu's back; the placeholder,
			// hidden by default at the far right of every tab, would be the usual victim
			LPNMHEADERW pheader;
			INT listview_id;

			pheader = (LPNMHEADERW)lparam;

			listview_id = listview_findbyheader (hwnd, nmlp->hwndFrom);

			if (listview_id != INT_ERROR && listview_iscolumnhidden (hwnd, listview_id, pheader->iItem))
			{
				SetWindowLongPtrW (hwnd, DWLP_MSGRESULT, TRUE);

				return TRUE;
			}

			break;
		}

		case HDN_ENDDRAG:
		{
			// the header applies the new order only after this notification returns; then the
			// hidden columns go back behind the visible ones, in case the dragged column was
			// dropped between or behind them, and the arrangement is saved
			INT listview_id;

			listview_id = listview_findbyheader (hwnd, nmlp->hwndFrom);

			if (listview_id != INT_ERROR)
				PostMessageW (hwnd, WM_LISTVIEW_ORDERCHANGED, (WPARAM)listview_id, 0);

			break;
		}

		case HDN_ENDTRACK:
		{
			LPNMHEADERW pheader;
			INT listview_id;

			pheader = (LPNMHEADERW)lparam;

			listview_id = listview_findbyheader (hwnd, nmlp->hwndFrom);

			if (listview_id != INT_ERROR)
			{
				// without "Show window contents while dragging" the header takes the new width
				// only after this notification, which carries it
				if (pheader->pitem && (pheader->pitem->mask & HDI_WIDTH))
					ListView_SetColumnWidth (GetDlgItem (hwnd, listview_id), pheader->iItem, pheader->pitem->cxy);

				listview_savewidths (hwnd, listview_id, pheader->iItem);

				// dragging a column border only changes that one column and nothing
				// redistributes the space it freed or took, so without this the flexible
				// column would leave a gap (or overflow) until the next resize or tab switch
				listview_resize (hwnd, listview_id);
			}

			break;
		}

		case RBN_HEIGHTCHANGE:
		{
			r_wnd_sendmessage (hwnd, 0, WM_SIZE, 0, 0);
			break;
		}

		case TBN_DROPDOWN:
		{
			LPNMTOOLBARW lpnmtb = (LPNMTOOLBARW)lparam;

			if (lpnmtb->iItem != IDM_LOCKDOWN_MENU)
				break;

			lockdown_showmenu (hwnd);

			SetWindowLongPtrW (hwnd, DWLP_MSGRESULT, TBDDRET_DEFAULT);

			return TRUE;
		}

		case TBN_GETINFOTIPW:
		{
			LPNMTBGETINFOTIPW lpnmtbit = (LPNMTBGETINFOTIPW)lparam;

			if (!lpnmtbit->pszText || !lpnmtbit->cchTextMax || !lpnmtbit->iItem)
				break;

			if (lpnmtbit->iItem == IDM_TRAY_START)
			{
				r_str_copy (lpnmtbit->pszText, lpnmtbit->cchTextMax, r_locale_getstring ((wfp_getinstalltype () != INSTALL_DISABLED) ? IDS_TOOLBAR_FILTERS_ON_TIP : IDS_TOOLBAR_FILTERS_OFF_TIP));
			}
			else if (nmlp->hwndFrom == config.htoolbar)
			{
				// every other button of the toolbar: its caption (toolbar_setcaptions; they
				// carry BTNS_SHOWTEXT for their width, so the control asks here)
				PR_STRING string;

				string = r_toolbar_gettext (config.htoolbar, 0, lpnmtbit->iItem);

				if (string)
				{
					r_str_copy (lpnmtbit->pszText, lpnmtbit->cchTextMax, string->buffer);

					r_obj_dereference (string);
				}
			}

			break;
		}

		case TCN_SELCHANGING:
		{
			PITEM_TAB_CONTEXT tab_context;
			HWND hlistview;

			tab_context = listview_getcontext (hwnd, INT_ERROR);

			if (!tab_context)
				break;

			hlistview = GetDlgItem (hwnd, tab_context->listview_id);

			if (!hlistview)
				break;

			ShowWindow (hlistview, SW_HIDE);

			break;
		}

		case TCN_SELCHANGE:
		{
			INT tab_id;

			tab_id = r_tab_getcurrentitem (hwnd, IDC_TAB);

			// a group spacer is never the current tab: the arrow keys move on past it in the
			// direction they came from (a click on it never gets here, tabs_subclassproc)
			if (tabs_isspacer (hwnd, tab_id))
			{
				tab_id += (tab_id > tabs_lastindex) ? 1 : -1;

				if (tabs_isspacer (hwnd, tab_id) || tab_id < 0 || tab_id >= r_tab_getitemcount (hwnd, IDC_TAB))
					tab_id = tabs_lastindex;

				r_tab_selectitem (hwnd, IDC_TAB, tab_id);

				break;
			}

			mainwnd_ontabchange (hwnd);

			break;
		}

		case NM_CUSTOMDRAW:
		{
			LONG_PTR result;

			result = listview_text_custdraw (hwnd, (LPNMLVCUSTOMDRAW)lparam);

			SetWindowLongPtrW (hwnd, DWLP_MSGRESULT, result);

			return result;
		}

		case LVN_INSERTITEM:
		{
			PITEM_LISTVIEW_CONTEXT context;
			LPNMLISTVIEW lpnmlv;
			INT listview_id;

			lpnmlv = (LPNMLISTVIEW)lparam;
			listview_id = (INT)(INT_PTR)lpnmlv->hdr.idFrom;

			if (!(listview_id >= IDC_APPS_PROGRAM && listview_id <= IDC_LOG) && listview_id != IDC_APPS_TRUSTED && listview_id != IDC_AUTORULES)
				break;

			if (r_obj_isstringempty (config.search_string))
				break;

			context = (PITEM_LISTVIEW_CONTEXT)r_listview_getitemlparam (hwnd, listview_id, lpnmlv->iItem);

			if (!context)
				break;

			search_applyfilteritem (hwnd, listview_id, lpnmlv->iItem, context, config.search_string);

			break;
		}

		case LVN_DELETEITEM:
		{
			LPNMLISTVIEW lpnmlv = (LPNMLISTVIEW)lparam;
			PITEM_LISTVIEW_CONTEXT context;

			if (!(lpnmlv->hdr.idFrom >= IDC_APPS_PROGRAM && lpnmlv->hdr.idFrom <= IDC_LOG) && lpnmlv->hdr.idFrom != IDC_APPS_TRUSTED && lpnmlv->hdr.idFrom != IDC_AUTORULES)
				break;

			context = (PITEM_LISTVIEW_CONTEXT)lpnmlv->lParam;

			if (!context)
				break;

			listview_destroycontext (context);

			break;
		}

		case LVN_COLUMNCLICK:
		{
			LPNMLISTVIEW lpnmlv = (LPNMLISTVIEW)lparam;

			listview_sort (hwnd, (INT)(INT_PTR)lpnmlv->hdr.idFrom, lpnmlv->iSubItem, TRUE);

			break;
		}

		case LVN_GETINFOTIP:
		{
			LPNMLVGETINFOTIPW lpnmlv = (LPNMLVGETINFOTIPW)lparam;
			PR_STRING string;
			LPARAM item_lparam;

			// own variable instead of overwriting the message's lparam, which still points
			// at lpnmlv and is reused by the surrounding handler
			item_lparam = listview_getitemcontext (hwnd, (INT)(INT_PTR)lpnmlv->hdr.idFrom, lpnmlv->iItem);

			string = tooltips_getbylparam (hwnd, (INT)(INT_PTR)lpnmlv->hdr.idFrom, item_lparam, (ULONG_PTR)lpnmlv->cchTextMax);

			if (!string)
				break;

			r_str_copy (lpnmlv->pszText, lpnmlv->cchTextMax, string->buffer);

			r_obj_dereference (string);

			break;
		}

		case LVN_ITEMCHANGING:
		{
			if (mainwnd_confirmitemchange (hwnd, (LPNMLISTVIEW)lparam))
				break;

			SetWindowLongPtrW (hwnd, DWLP_MSGRESULT, TRUE);

			return TRUE;
		}

		case LVN_ITEMCHANGED:
		{
			mainwnd_onitemchanged (hwnd, (LPNMLISTVIEW)lparam);
			break;
		}

		case LVN_GETDISPINFO:
		{
			LPNMLVDISPINFOW lpnmlv = (LPNMLVDISPINFOW)lparam;

			listview_text_displayinfo (hwnd, (INT)(INT_PTR)lpnmlv->hdr.idFrom, lpnmlv);

			break;
		}

		case LVN_GETEMPTYMARKUP:
		{
			NMLVEMPTYMARKUP* lpnmlv = (NMLVEMPTYMARKUP*)lparam;

			lpnmlv->dwFlags = EMF_CENTERED;

			if (lpnmlv->hdr.idFrom == IDC_LOG && !r_config_getboolean (CFG_LOG_UI_ENABLED, FALSE, NULL))
			{
				WCHAR path[0x100];

				r_str_printf (path, RTL_NUMBER_OF (path), L"%s -> %s -> %s", r_locale_getstring (IDS_OPTIONS), r_locale_getstring (IDS_OPTIONSPAGE_LOGGING), r_locale_getstring (IDS_TITLE_LOGGENERAL));

				mainwnd_setemptymarkup (lpnmlv, r_locale_getstring (IDS_LOGUI_OFF), path);
			}
			else if (lpnmlv->hdr.idFrom == IDC_LOG && !wfp_isfiltersinstalled ())
			{
				mainwnd_setemptymarkup (lpnmlv, r_locale_getstring (IDS_LOGUI_FILTERSOFF), NULL);
			}
			else if (lpnmlv->hdr.idFrom == IDC_APPS_TRUSTED)
			{
				WCHAR text[0x200];

				r_str_printf (text, RTL_NUMBER_OF (text), L"%s\n%s\n%s", r_locale_getstring (IDS_TRUSTED_EMPTY), r_locale_getstring (IDS_TRUSTED_EMPTY_MODE), r_locale_getstring (IDS_TRUSTED_EMPTY_ADD));

				mainwnd_setemptymarkup (lpnmlv, text, NULL);
			}
			else if (lpnmlv->hdr.idFrom == IDC_RULES_BLOCKLIST)
			{
				mainwnd_setblocklistemptymarkup (lpnmlv);
			}
			else if (lpnmlv->hdr.idFrom == IDC_AUTORULES)
			{
				WCHAR path[0x100];
				WCHAR text[0x200];

				r_str_printf (path, RTL_NUMBER_OF (path), L"%s -> %s -> %s\u2026", r_locale_getstring (IDS_TAB_APPS_SHORT), r_locale_getstring (IDS_RULES), r_locale_getstring (IDS_AUTORULE_CREATEFROM));

				r_str_printf (text, RTL_NUMBER_OF (text), L"%s\n%s\n%s", r_locale_getstring (IDS_STATUS_NOENTRIES), r_locale_getstring (IDS_AUTORULE_EMPTY), path);

				mainwnd_setemptymarkup (lpnmlv, text, NULL);
			}
			else
			{
				r_str_copy (lpnmlv->szMarkup, RTL_NUMBER_OF (lpnmlv->szMarkup), r_locale_getstring (IDS_STATUS_NOENTRIES));
			}

			SetWindowLongPtrW (hwnd, DWLP_MSGRESULT, TRUE);

			return TRUE;
		}

		case NM_DBLCLK:
		{
			mainwnd_ondblclick (hwnd, (LPNMITEMACTIVATE)lparam);
			break;
		}

		case NM_SETFOCUS:
		{
			userrules_onsetfocus (hwnd, (INT)(INT_PTR)nmlp->idFrom);
			break;
		}

		case LVN_KEYDOWN:
		{
			if (userrules_onkeydown (hwnd, (INT)(INT_PTR)nmlp->idFrom, ((LPNMLVKEYDOWN)lparam)->wVKey))
			{
				SetWindowLongPtrW (hwnd, DWLP_MSGRESULT, TRUE);

				return TRUE;
			}

			break;
		}

		case NM_RCLICK:
		{
			WCHAR class_name[64];

			if (nmlp->idFrom)
			{
				// only a list sends NMITEMACTIVATE, the tab control sends a bare NMHDR
				if (GetClassNameW (nmlp->hwndFrom, class_name, RTL_NUMBER_OF (class_name)) && _wcsicmp (class_name, WC_LISTVIEWW) == 0)
				{
					menus_contextmenu (hwnd, (LPNMITEMACTIVATE)lparam, NULL);

					// no WM_CONTEXTMENU of a list after it: the menu may have moved the rows, and
					// the point could be on a group header now (menus_groupcontextmenu)
					SetWindowLongPtrW (hwnd, DWLP_MSGRESULT, TRUE);

					return TRUE;
				}
			}
			else
			{
				menus_contextmenu_columns (hwnd, nmlp);
			}

			break;
		}
	}

	return FALSE;
}

INT_PTR CALLBACK mainwnd_dlgproc (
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
			mainwnd_oninitdialog (hwnd);
			break;
		}

		case WM_ACTIVATE:
		{
			if (LOWORD (wparam) != WA_INACTIVE)
			{
				logfile_updatefilestate (NULL, NULL);

				updates_queuequestion (hwnd);
			}

			break;
		}

		case WM_LOGFILE_STATE:
		{
			logfile_updatefilestate (NULL, NULL);
			break;
		}

		case RM_INITIALIZE:
		{
			menus_initialize (hwnd);

			if (!s_main_is_initialized)
			{
				s_main_is_initialized = TRUE;

				mainwnd_onfirstinitialize (hwnd);
			}

			break;
		}

		case WM_ENABLE:
		{
			if (wparam)
				PostMessageW (hwnd, WM_UPDATECHECK_PENDING, 0, 0);

			break;
		}

		case WM_UPDATECHECK_PENDING:
		{
			updates_showpending (hwnd);
			break;
		}

		case WM_UPDATECHECK_POPUP:
		{
			if (LOWORD (lparam) == NIN_BALLOONUSERCLICK || LOWORD (lparam) == NIN_SELECT || LOWORD (lparam) == NIN_KEYSELECT)
				updates_onpopupclick (hwnd);

			break;
		}

		case WM_UPDATECHECK_ASK:
		{
			updates_ask (hwnd);
			break;
		}

		case WM_UPDATECHECK_DONE:
		{
			updates_onfinished (hwnd, lparam);
			break;
		}

		case WM_HASH_WARNING:
		{
			autoruleui_warnhashes (hwnd);
			break;
		}

		case WM_CONFIG_ERROR:
		{
			HWND hoptions = options_frame_getwindow ();

			if (hoptions)
			{
				HTREEITEM item = (HTREEITEM)r_wnd_sendmessage (hoptions, IDC_NAV, TVM_GETNEXTITEM, TVGN_CARET, 0);
				PR_OPTIONS_PAGE page = item ? (PR_OPTIONS_PAGE)r_treeview_getitemlparam (hoptions, IDC_NAV, item) : NULL;

				if (page && page->hwnd)
					r_wnd_sendmessage (page->hwnd, 0, RM_INITIALIZE, (WPARAM)page->dlg_id, 0);
			}

			menus_refreshsettings (hwnd);
			messagebox_error (hoptions ? hoptions : hwnd, r_locale_getstring (IDS_CONFIG_SAVE_FAILED), (NTSTATUS)wparam, r_obj_getstring (r_app_getconfigpath ()), ET_NATIVE);
			app_frame_configerrorhandled ();
			break;
		}

		case RM_LOCALIZE:
		{
			menus_localize (hwnd);

			// a start without a saved size: the tabs have their captions now, so the strip
			// has its real width (sent before the window is shown, app_frame.c app_frame_createwindow)
			if (s_main_is_defaultsizepending)
			{
				PR_STRING position_string;

				s_main_is_defaultsizepending = FALSE;

				position_string = r_config_getstring (CFG_POSITION, NULL, CFG_SECTION_WINDOW);

				mainwnd_setdefaultsize (hwnd, !position_string);

				if (position_string)
					r_obj_dereference (position_string);
			}

			break;
		}

		case RM_TASKBARBUTTONCREATED:
		{
			toolbar_setinterfacestate (hwnd, r_dc_getwindowdpi (hwnd));
			break;
		}

		case RM_TASKBARCREATED:
		{
			toolbar_createtrayicon (hwnd);
			updates_restorepopup (hwnd);

			break;
		}

		case RM_CONFIG_SAVE:
		{
			// The close-for-update caller must keep the instance alive when saving fails.
			if (s_is_saving || remoteguard_isruletrialactive ())
				return STATUS_DEVICE_BUSY;

			listview_flushgrouprefresh (hwnd);
			wfp_flushqueuedfilters ();

			return rulesfile_save_flush (hwnd);
		}

		case RM_CONFIG_UPDATE:
		{
			// unlike IDM_REFRESH this does not skip while filters apply, so a second post queues another full
			// apply behind the running one
			mainwnd_refreshrules (hwnd);

			break;
		}

		case RM_CONFIG_RESET:
		{
			listview_flushgrouprefresh (hwnd);
			wfp_flushqueuedfilters ();
			rulesfile_save_flush (hwnd);

			main_changefilters (hwnd, TRUE, FALSE);

			mainwnd_resetview (hwnd);

			break;
		}

		case RM_TRAYICON:
		{
			mainwnd_ontrayicon (hwnd, lparam);
			break;
		}

		case RM_TRAY_POPUP:
		{
			r_tray_popupposted (lparam);
			break;
		}

		case WM_NOTIFICATION:
		{
			notifications_onqueued (hwnd, (ULONG)lparam);
			break;
		}

		case WM_MODEL_BLOCKLIST:
		{
			if (wparam == MODEL_CHANGE_RESET)
			{
				mainwnd_onblocklistupdated (hwnd, (ULONG_PTR)lparam);
			}
			else if (wparam == MODEL_CHANGE_CHANGED)
			{
				listview_resetemptytext (hwnd, IDC_RULES_BLOCKLIST);
			}

			break;
		}

		case WM_REMOTEGUARD_CONFIRM:
		{
			remoteguard_showconfirm (hwnd);
			break;
		}

		case WM_NETEVENTS_SUBSCRIBEFAILED:
		{
			netevents_showsubscribeerror (hwnd, (ULONG)wparam, (NTSTATUS)(ULONG)lparam);
			break;
		}

		case WM_LOCKDOWN_CONFIRM:
		{
			lockdown_showconfirm (hwnd);
			break;
		}

		case WM_REMOTEGUARD_RULECONFIRM:
		{
			remoteguard_showruleconfirm (hwnd);
			break;
		}

		case WM_REMOTEGUARD_RULETRIALDONE:
		{
			remoteguard_onruletrialdone (hwnd, !!wparam, !!lparam);
			break;
		}

		case WM_REMOTEGUARD_ALLOWCONFIRM:
		{
			remoteguard_showallowconfirm (hwnd);
			break;
		}

		case WM_REMOTEGUARD_ALLOWTRIALDONE:
		{
			remoteguard_onallowtrialdone (hwnd, !!wparam, !!lparam);
			break;
		}

		case WM_LOCKDOWN_TRIALDONE:
		{
			lockdown_ontrialdone (hwnd, !!wparam);
			break;
		}

		case WM_LISTVIEW_ORDERCHANGED:
		{
			listview_normalizeorder (hwnd, (INT)wparam);
			break;
		}

		case WM_LISTVIEW_ROWSADDED:
		{
			listview_onrowsadded (hwnd);
			break;
		}

		case WM_LISTVIEW_SELECTAFTERDELETE:
		{
			listview_onselectafterdelete (hwnd, wparam, lparam);
			break;
		}

		case WM_AUTORULE_DECIDED:
		{
			autoruleui_ondecided (hwnd, lparam);
			break;
		}

		case WM_TRUSTED_UPDATETAB:
		{
			PITEM_TAB_CONTEXT tab_context;

			// while its tab is in front the list is collected anew too (an entry trusted by an
			// automatic rule, autorule.c); trusted_refresh ends with the tab update
			tab_context = listview_getcontext (hwnd, INT_ERROR);

			if (tab_context && tab_context->listview_id == IDC_APPS_TRUSTED)
			{
				trusted_refresh (hwnd);
			}
			else
			{
				tabs_updatetrusted (hwnd);
			}

			tabs_updateconnections (hwnd);

			break;
		}

		case WM_TABS_RECOMPUTE:
		{
			tabs_recompute (hwnd, FALSE);
			break;
		}

		case WM_MODEL_APPS:
		case WM_MODEL_RULES:
		case WM_MODEL_PACKAGES:
		case WM_MODEL_NETWORK:
		{
			listview_onmodelevent (hwnd, msg, (ULONG_PTR)wparam, (ULONG_PTR)lparam);
			break;
		}

		case WM_MODEL_LOG:
		{
			logview_onmodelevent (hwnd, (ULONG_PTR)wparam);
			break;
		}

		case WM_MODEL_NOTIFICATIONS:
		{
			notifications_onmodelevent ((ULONG_PTR)wparam, (ULONG)lparam);
			break;
		}

		case WM_NETMON_PRUNE:
		{
			netmon_onprune (hwnd, (PBOOLEAN)wparam);
			break;
		}

		case WM_MODEL_FILTERS:
		case WM_MODEL_NETEVENTS:
		{
			toolbar_onmodelevent (hwnd, msg, (ULONG_PTR)wparam, (ULONG_PTR)lparam);

			// the last apply is over; filters on trial are not in for good yet, their
			// confirmation or revert ends with another apply
			if (msg == WM_MODEL_FILTERS && wparam == MODEL_CHANGE_RESET && lparam && !config.is_filterstrial)
				main_finishfirewalloff (wfp_isfiltersinstalled () && wfp_isinstallcommitted ());

			break;
		}

		case WM_WTSSESSION_CHANGE:
		{
			if (wparam == WTS_REMOTE_DISCONNECT)
			{
				lockdown_ondisconnect (hwnd);
				remoteguard_ondisconnect (hwnd);
				remoteguard_ruleondisconnect (hwnd);
				remoteguard_allowondisconnect (hwnd);
			}

			break;
		}

		case WM_CLOSE:
		{
			BOOLEAN close = FALSE;

			if (!s_is_saving && IsWindowEnabled (hwnd) && !remoteguard_isruletrialactive ())
			{
				s_is_saving = TRUE;

				if (mainwnd_confirmclose (hwnd) && !remoteguard_isruletrialactive ())
				{
					listview_flushgrouprefresh (hwnd);
					wfp_flushqueuedfilters ();

					close = rulesfile_saveonexit (hwnd);
				}

				s_is_saving = FALSE;
			}

			if (!close)
			{
				SetWindowLongPtrW (hwnd, DWLP_MSGRESULT, TRUE);

				return TRUE;
			}

			DestroyWindow (hwnd);

			break;
		}

		case WM_TIMER:
		{
			mainwnd_ontimer (hwnd, wparam);
			break;
		}

		case WM_DESTROY:
		{
			updates_closepopup (hwnd);
			mainwnd_ondestroy (hwnd);
			break;
		}

		case WM_QUERYENDSESSION:
		case WM_ENDSESSION:
		{
			if (msg == WM_QUERYENDSESSION || wparam)
			{
				listview_flushgrouprefresh (hwnd);
				wfp_flushqueuedfilters ();
				rulesfile_saveonsessionend (hwnd);
			}

			break;
		}

		case WM_DROPFILES:
		{
			mainwnd_ondropfiles (hwnd, (HDROP)wparam);
			break;
		}

		// the ticks of View -> Tabs follow the tabs, which also come and go by themselves
		// (trusted apps, Options -> General); any other menu has none of these commands
		case WM_INITMENUPOPUP:
		{
			if (!HIWORD (lparam))
			{
				menus_checktabsmenu ((HMENU)wparam);
				userrules_checkmenu ((HMENU)wparam);
				menus_checkstartupmenu ((HMENU)wparam);
			}

			break;
		}

		// a right click on a group header of a list or the keyboard (a list sends no NM_RCLICK for them)
		case WM_CONTEXTMENU:
		{
			if (menus_groupcontextmenu (hwnd, (HWND)wparam, lparam))
			{
				SetWindowLongPtrW (hwnd, DWLP_MSGRESULT, TRUE);

				return TRUE;
			}

			break;
		}

		case WM_MENUSELECT:
		{
			menus_menutip_select (hwnd, wparam, lparam);
			break;
		}

		case WM_UNINITMENUPOPUP:
		case WM_EXITMENULOOP:
		{
			menus_menutip_hide (hwnd);
			break;
		}

		case WM_ENTERSIZEMOVE:
		case WM_SIZING:
		case WM_EXITSIZEMOVE:
		{
			R_SIZE default_size = {0};

			default_size.cy = s_main_default_height;

			r_window_savesize (hwnd, msg, CFG_SECTION_WINDOW, &default_size);

			break;
		}

		case WM_DPICHANGED:
		{
			r_dc_clearfontcache ();

			r_wnd_message_dpichanged (hwnd, wparam, lparam);

			mainwnd_ondpichanged (hwnd, LOWORD (wparam));

			break;
		}

		case WM_SETTINGCHANGE:
		{
			r_dc_clearfontcache ();

			mainwnd_theme_onsettingchange (hwnd, wparam, lparam);
			break;
		}

		case WM_SYSCOLORCHANGE:
		{
			mainwnd_theme_onsettingchange (hwnd, SPI_SETHIGHCONTRAST, 0);
			break;
		}

		case WM_THEMECHANGED:
		{
			LONG dpi_value;

			r_dc_clearfontcache ();

			dpi_value = r_dc_getwindowdpi (hwnd);

			ctrl_windowloadfont (dpi_value);
			listview_loadfont (dpi_value);

			listview_updateby_id (hwnd, DATA_LISTVIEW_CURRENT, PR_UPDATE_TYPE | PR_UPDATE_FORCE);

			tabs_recompute (hwnd, FALSE);

			r_wnd_sendmessage (hwnd, 0, WM_SIZE, 0, 0);

			break;
		}

		case WM_SIZE:
		{
			RECT rect;
			LONG dpi_value;

			if (!GetClientRect (hwnd, &rect))
				break;

			dpi_value = r_dc_getwindowdpi (hwnd);

			mainwnd_resize (hwnd, &rect, dpi_value);

			break;
		}

		case WM_GETMINMAXINFO:
		{
			LPMINMAXINFO minmax;
			R_SIZE point = {0};
			LONG dpi_value;

			minmax = (LPMINMAXINFO)lparam;

			point.cx = WINDOW_MIN_WIDTH;
			point.cy = WINDOW_MIN_HEIGHT;

			dpi_value = r_dc_getwindowdpi (hwnd);

			r_dc_getsizedpivalue (&point, dpi_value, TRUE);

			point.cx = max (point.cx, tabs_getminwindowwidth (hwnd));
			point.cy = max (point.cy, tabs_getminwindowheight (hwnd));

			minmax->ptMinTrackSize.x = point.cx;
			minmax->ptMinTrackSize.y = point.cy;

			break;
		}

		case WM_NOTIFY:
		{
			return mainwnd_onnotify (hwnd, lparam);
		}

		case WM_POWERBROADCAST:
		{
			if (wfp_isfiltersapplying ())
				break;

			switch (wparam)
			{
				case PBT_APMSUSPEND:
				{
					logview_clear (hwnd);

					if (config.is_neteventset)
						netevents_unsubscribe (wfp_getenginehandle ());

					SetWindowLongPtrW (hwnd, DWLP_MSGRESULT, TRUE);

					return TRUE;
				}

				// a wake without user input (wake timer, maintenance) only sends
				// PBT_APMRESUMEAUTOMATIC; subscribing twice is a no-op
				case PBT_APMRESUMEAUTOMATIC:
				case PBT_APMRESUMECRITICAL:
				case PBT_APMRESUMESUSPEND:
				{
					if (config.is_neteventset)
						netevents_subscribe (hwnd, wfp_getenginehandle ());

					SetWindowLongPtrW (hwnd, DWLP_MSGRESULT, TRUE);

					return TRUE;
				}
			}

			break;
		}

		case WM_DEVICECHANGE:
		{
			switch (wparam)
			{
				case DBT_DEVICEARRIVAL:
				{
					PDEV_BROADCAST_VOLUME lpdbv;
					PDEV_BROADCAST_HDR lbhdr;

					if (wfp_isfiltersapplying () || !wfp_isfiltersinstalled ())
						break;

					lbhdr = (PDEV_BROADCAST_HDR)lparam;

					if (lbhdr && lbhdr->dbch_devicetype == DBT_DEVTYP_VOLUME)
					{
						lpdbv = (PDEV_BROADCAST_VOLUME)lparam;

						if (mainwnd_isapphavedriveinmask (lpdbv->dbcv_unitmask))
							main_changefilters (hwnd, TRUE, FALSE);
					}

					break;
				}
			}

			break;
		}

		case WM_HELP:
		{
			LPHELPINFO lphi = (LPHELPINFO)lparam;

			// F1 reaches the main window as the shortcut of IDM_MANUAL (the message loop drops its
			// WM_HELP then); WM_HELP comes while a menu is open, while the modal loop of a rule
			// editor runs, or when F1 lost its shortcut
			if (lphi && lphi->iContextType == HELPINFO_MENUITEM)
			{
				help_opencontext (HELP_CONTEXT_MENU, lphi->iCtrlId);
			}
			else
			{
				help_openactivetab (hwnd);
			}

			SetWindowLongPtrW (hwnd, DWLP_MSGRESULT, TRUE);

			return TRUE;
		}

		case WM_COMMAND:
		{
			commands_oncommand (hwnd, LOWORD (wparam), HIWORD (wparam), lparam);
			break;
		}
	}

	return FALSE;
}

VOID mainwnd_ondpichanged (
	_In_ HWND hwnd,
	_In_ LONG dpi_value
)
{
	ctrl_windowloadfont (dpi_value);

	imagelists_init (hwnd, dpi_value);

	tabs_setpadding (hwnd, dpi_value);

	toolbar_setinterfacestate (hwnd, dpi_value);

	toolbar_setcaptions ();

	listview_loadfont (dpi_value);
	listview_updateby_id (hwnd, DATA_LISTVIEW_CURRENT, PR_UPDATE_TYPE | PR_UPDATE_FORCE);

	tabs_recompute (hwnd, FALSE);

	r_wnd_sendmessage (hwnd, 0, WM_SIZE, 0, 0);
}

static VOID mainwnd_resize_layout (
	_In_ HWND hwnd,
	_In_ LPCRECT rect,
	_In_ LONG dpi_value
)
{
	PITEM_TAB_CONTEXT new_context;
	PITEM_TAB_CONTEXT tab_context;
	HDWP hdefer;
	LONG statusbar_height;
	LONG rebar_height;

	toolbar_resize (hwnd, dpi_value);

	r_wnd_sendmessage (config.hrebar, 0, WM_SIZE, 0, 0);
	r_wnd_sendmessage (hwnd, IDC_STATUSBAR, WM_SIZE, 0, 0);

	tab_context = listview_getcontext (hwnd, INT_ERROR);

	if (!tab_context)
		return;

	rebar_height = r_rebar_getheight (hwnd, IDC_REBAR);
	statusbar_height = r_status_getheight (hwnd, IDC_STATUSBAR);

	hdefer = BeginDeferWindowPos (2);

	if (hdefer)
	{
		// a failed DeferWindowPos frees the whole structure and returns NULL, so every
		// following call (including EndDeferWindowPos) must be skipped then
		hdefer = DeferWindowPos (hdefer, config.hrebar, NULL, 0, 0, rect->right, rebar_height, SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOOWNERZORDER);

		if (hdefer)
			hdefer = DeferWindowPos (hdefer, GetDlgItem (hwnd, IDC_TAB), NULL, 0, rebar_height, rect->right, rect->bottom - rebar_height - statusbar_height, SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOOWNERZORDER);

		if (hdefer)
			EndDeferWindowPos (hdefer);
	}

	for (INT i = 0; i < r_tab_getitemcount (hwnd, IDC_TAB); i++)
	{
		new_context = listview_getcontext (hwnd, i);

		if (!new_context)
			continue;

		r_tab_adjustchild (hwnd, IDC_TAB, GetDlgItem (hwnd, new_context->listview_id));

		if (new_context->listview_id == tab_context->listview_id)
			listview_resize (hwnd, new_context->listview_id);
	}

	userrules_layout (hwnd);

	if (userrules_isshownwith (userrules_getotherlist (tab_context->listview_id), tab_context->listview_id))
		listview_resize (hwnd, userrules_getotherlist (tab_context->listview_id));

	// above the last group of tabs, now that they have their place
	toolbar_setsearchposition (hwnd);

	toolbar_refreshstatus (hwnd);
}

VOID mainwnd_resize (
	_In_ HWND hwnd,
	_In_ LPCRECT rect,
	_In_ LONG dpi_value
)
{
	static BOOLEAN is_resizing = FALSE; // ui thread only
	static BOOLEAN is_pending = FALSE;

	// A rebar height change can send RBN_HEIGHTCHANGE and reenter through WM_SIZE.
	// A nested call requests a retry. The outer call allows at most two extra passes.
	if (is_resizing)
	{
		is_pending = TRUE;
		return;
	}

	is_resizing = TRUE;

	for (ULONG pass = 0; pass < 3; pass++)
	{
		is_pending = FALSE;

		mainwnd_resize_layout (hwnd, rect, dpi_value);

		if (!is_pending)
			break;
	}

	is_pending = FALSE;
	is_resizing = FALSE;
}
