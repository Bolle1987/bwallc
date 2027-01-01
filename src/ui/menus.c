// Copyright (c) 2027 Bolle - https://github.com/Bolle1987
// simplewall: Copyright (c) 2021-2026 Henry++

#include "lib/routine.h"
#include "ui/menus.h"
#include "res/resource.h"
#include "app/autorun.h"
#include "app/skipuac.h"
#include "core/apptimer.h"
#include "core/blocklist.h"
#include "core/config_keys.h"
#include "core/logfile.h"
#include "core/model.h"
#include "core/rulesfile.h"
#include "core/state.h"
#include "wfp/wfp.h"
#include "ui/commands.h"
#include "ui/editor/autoruleui.h"
#include "ui/imagelists.h"
#include "ui/listview.h"
#include "ui/lockdown.h"
#include "ui/mainwnd.h"
#include "ui/netmon.h"
#include "ui/options/options_interface.h"
#include "ui/search.h"
#include "ui/searchservice.h"
#include "ui/session.h"
#include "ui/shortcuts.h"
#include "ui/tabs.h"
#include "ui/theme/theme.h"
#include "ui/toolbar.h"
#include "ui/trusted.h"
#include "ui/userrules.h"

VOID menus_initialize (
	_In_ HWND hwnd
)
{
	toolbar_createtrayicon (hwnd);
	toolbar_status_startpolling (hwnd);
	session_capture_update ();
	menus_refreshsettings (hwnd);
}

VOID menus_refreshsettings (
	_In_ HWND hwnd
)
{
	HMENU hmenu = GetMenu (hwnd);

	if (hmenu)
	{
		r_menu_checkitem (hmenu, IDM_ALWAYSONTOP_CHK, 0, MF_BYCOMMAND, r_config_getboolean (CFG_ALWAYS_ON_TOP, FALSE, NULL));

		tabs_checkstylemenu (hmenu, tabs_getstyle ());
		r_menu_checkitem (hmenu, IDM_TABUSEACCENT_CHK, 0, MF_BYCOMMAND, tabs_isaccent ());
		tabs_checkviewmenu (hmenu);
		tabs_checkindicatormenu (hmenu, tabs_isbar ());
		tabs_groups_checkstylemenu (hmenu, tabs_groups_getstyle ()); // also hands the look to the painter
		menus_checktabsmenu (hmenu);
		r_menu_checkitem (hmenu, IDM_ICONSISHIDDEN, 0, MF_BYCOMMAND, !r_config_getboolean (CFG_ICONS_HIDDEN, FALSE, NULL));
		options_interface_colorstyle_checkmenu (hmenu);

		imagelists_checksizemenu (hmenu, imagelists_geticonsize ());
		mainwnd_theme_checkmenu (hmenu);
		r_menu_checkitem (hmenu, IDM_LOADONSTARTUP_CHK, 0, MF_BYCOMMAND, autorun_isenabled ());
		r_menu_checkitem (hmenu, IDM_STARTMINIMIZED_CHK, 0, MF_BYCOMMAND, r_config_getboolean (CFG_START_MINIMIZED, FALSE, NULL));
		r_menu_checkitem (hmenu, IDM_SKIPUACWARNING_CHK, 0, MF_BYCOMMAND, skipuac_isenabled ());
		r_menu_checkitem (hmenu, IDM_ENABLEFILTERSONSTARTUP_CHK, 0, MF_BYCOMMAND, r_config_getboolean (CFG_ENABLE_FILTERS_ON_STARTUP, FALSE, NULL));
	}

	toolbar_setnotifystate (r_config_getboolean (CFG_NOTIFICATIONS_ENABLED, TRUE, NULL));
	toolbar_setlogstate (r_config_getboolean (CFG_LOG_ENABLED, FALSE, NULL));
}

VOID menus_localizeshortcuts (
	_In_ HWND hwnd
)
{
	WCHAR keys[64];
	PR_STRING string;

	shortcuts_applymenu (GetMenu (hwnd));

	r_menu_remeasure (GetMenu (hwnd));

	toolbar_setcaptions ();

	string = r_format_string (L"%s\u2026", r_locale_getstring (IDS_FIND));

	r_edit_setcuebanner (config.hrebar, IDC_SEARCH, string->buffer);

	r_obj_dereference (string);

	if (shortcuts_gettext (IDM_FIND, keys, RTL_NUMBER_OF (keys)))
	{
		string = r_format_string (L"%s (%s)", r_locale_getstring (IDS_FIND), keys);
	}
	else
	{
		string = r_obj_createstring (r_locale_getstring (IDS_FIND));
	}

	search_settip (hwnd, string->buffer);

	r_obj_dereference (string);
}

VOID menus_localize (
	_In_ HWND hwnd
)
{
	PITEM_TAB_CONTEXT tab_context;
	INT listview_id;
	INT tab_count;
	PR_STRING localized_string = NULL;
	HMENU hmenu, hsubmenu;
	LONG dpi_value;

	hmenu = GetMenu (hwnd);

	if (hmenu)
	{
		// top-level popups have no command id, so every call here is position-based
		// (see the MENUBAR_* block in core/model.h, kept in sync with res/resource.rc)
		r_menu_setitemtext (hmenu, MENUBAR_FILE_MENU, TRUE, r_locale_getstring (IDS_FILE));
		r_menu_setitemtext (hmenu, MENUBAR_EDIT_MENU, TRUE, r_locale_getstring (IDS_EDIT));
		r_menu_setitemtext (hmenu, MENUBAR_VIEW_MENU, TRUE, r_locale_getstring (IDS_VIEW));
		r_menu_setitemtext (hmenu, MENUBAR_SETTINGS_MENU, TRUE, r_locale_getstring (IDS_SETTINGS));
		r_menu_setitemtext (hmenu, MENUBAR_HELP_MENU, TRUE, r_locale_getstring (IDS_HELP));

		r_menu_setitemtextformat (hmenu, IDM_OPTIONS, FALSE, L"%s\u2026", r_locale_getstring (IDS_OPTIONS));
		r_menu_setitemtextformat (hmenu, IDM_IMPORT, FALSE, L"%s\u2026", r_locale_getstring (IDS_IMPORT));
		r_menu_setitemtextformat (hmenu, IDM_EXPORT, FALSE, L"%s\u2026", r_locale_getstring (IDS_EXPORT));
		r_menu_setitemtext (hmenu, IDM_EXIT, FALSE, r_locale_getstring (IDS_EXIT));

		r_menu_setitemtextformat (hmenu, IDM_ADD_FILE, FALSE, L"%s\u2026", r_locale_getstring (IDS_ADD_FILE));
		r_menu_setitemtextformat (hmenu, IDM_ADD_AUTORULE, FALSE, L"%s\u2026", r_locale_getstring (IDS_ADD_APPRULE));
		r_menu_setitemtextformat (hmenu, IDM_OPENRULESEDITOR, FALSE, L"%s\u2026", r_locale_getstring (IDS_ADD_CONNECTIONRULE));
		r_menu_setitemtextformat (hmenu, IDM_PURGE_UNUSED, FALSE, L"%s\u2026", r_locale_getstring (IDS_PURGE_UNUSED));
		r_menu_setitemtextformat (hmenu, IDM_PURGE_MISSING, FALSE, L"%s\u2026", r_locale_getstring (IDS_PURGE_MISSING));
		r_menu_setitemtextformat (hmenu, IDM_PURGE_TIMERS, FALSE, L"%s\u2026", r_locale_getstring (IDS_PURGE_TIMERS));
		r_menu_setitemtextformat (hmenu, IDM_LOGCLEAR, FALSE, L"%s\u2026", r_locale_getstring (IDS_LOGCLEARALL));
		r_menu_setitemtext (hmenu, IDM_REFRESH, FALSE, r_locale_getstring (IDS_REFRESH));

		r_menu_setitemtext (hmenu, IDM_ALWAYSONTOP_CHK, FALSE, r_locale_getstring (IDS_ALWAYSONTOP_CHK));

		r_menu_setitemtext (hmenu, IDM_SIZE_SMALL, FALSE, r_locale_getstring (IDS_ICONSSMALL));
		r_menu_setitemtext (hmenu, IDM_SIZE_MEDIUM, FALSE, r_locale_getstring (IDS_ICONSMEDIUM));
		r_menu_setitemtext (hmenu, IDM_SIZE_LARGE, FALSE, r_locale_getstring (IDS_ICONSLARGE));
		r_menu_setitemtext (hmenu, IDM_SIZE_EXTRALARGE, FALSE, r_locale_getstring (IDS_ICONSEXTRALARGE));

		r_menu_setitemtext (hmenu, IDM_TABSTYLE_SEPARATE, FALSE, r_locale_getstring (IDS_TABSTYLE_SEPARATE));
		r_menu_setitemtext (hmenu, IDM_TABSTYLE_GROUPED, FALSE, r_locale_getstring (IDS_TABSTYLE_GROUPED));
		r_menu_setitemtext (hmenu, IDM_ICONSISHIDDEN, FALSE, r_locale_getstring (IDS_SHOWFILEICONS_CHK));
		r_menu_setitemtextformat (hmenu, IDM_FONT, FALSE, L"%s\u2026", r_locale_getstring (IDS_FONT));
		r_menu_setitemtext (hmenu, IDM_COLORSTYLE_ROW, FALSE, r_locale_getstring (IDS_COLORSTYLE_ROW));
		r_menu_setitemtext (hmenu, IDM_COLORSTYLE_STRIPES, FALSE, r_locale_getstring (IDS_COLORSTYLE_STRIPES));
		r_menu_setitemtext (hmenu, IDM_TABUSEACCENT_CHK, FALSE, r_locale_getstring (IDS_TABUSEACCENT));
		r_menu_setitemtext (hmenu, IDM_TABICONS_CHK, FALSE, r_locale_getstring (IDS_TABICONS));
		r_menu_setitemtext (hmenu, IDM_TABTITLES_CHK, FALSE, r_locale_getstring (IDS_TABTITLES));
		r_menu_setitemtext (hmenu, IDM_TABPOSITION_TOP, FALSE, r_locale_getstring (IDS_TABPOSITION_TOP));
		r_menu_setitemtext (hmenu, IDM_TABPOSITION_SIDE, FALSE, r_locale_getstring (IDS_TABPOSITION_SIDE));
		r_menu_setitemtext (hmenu, IDM_TABINDICATOR_FILL, FALSE, r_locale_getstring (IDS_TABINDICATOR_FILL));
		r_menu_setitemtext (hmenu, IDM_TABINDICATOR_BAR, FALSE, r_locale_getstring (IDS_TABINDICATOR_BAR));
		r_menu_setitemtext (hmenu, IDM_GROUPSTYLE_CARD, FALSE, r_locale_getstring (IDS_GROUPSTYLE_CARD));
		r_menu_setitemtext (hmenu, IDM_GROUPSTYLE_LINE, FALSE, r_locale_getstring (IDS_GROUPSTYLE_LINE));
		r_menu_setitemtext (hmenu, IDM_TRUSTED_TAB, FALSE, r_locale_getstring (IDS_TRUSTED_TAB_SHOW));
		r_menu_setitemtext (hmenu, IDM_TRUSTED_AUTOHIDE_CHK, FALSE, r_locale_getstring (IDS_TRUSTED_TAB_AUTOHIDE));
		r_menu_setitemtext (hmenu, IDM_LOG_TAB, FALSE, r_locale_getstring (IDS_LOG_TAB_SHOW));
		r_menu_setitemtext (hmenu, IDM_NETWORK_TAB, FALSE, r_locale_getstring (IDS_NETWORK_TAB_SHOW));


		r_menu_setitemtext (hmenu, IDM_THEME_SYSTEM, FALSE, r_locale_getstring (IDS_THEME_SYSTEM));
		r_menu_setitemtext (hmenu, IDM_THEME_LIGHT, FALSE, r_locale_getstring (IDS_THEME_LIGHT));
		r_menu_setitemtext (hmenu, IDM_THEME_DARK, FALSE, r_locale_getstring (IDS_THEME_DARK));

		userrules_checkmenu (hmenu);

		// the submenus of "View" have no command id either: THEME_MENU, TABS_MENU, USERRULES_MENU,
		// STYLE_MENU, LISTS_MENU and LANG_MENU are positions (core/model.h) that must match
		// res/resource.rc
		hsubmenu = GetSubMenu (hmenu, MENUBAR_VIEW_MENU);

		if (hsubmenu)
		{
			r_menu_setitemtext (hsubmenu, THEME_MENU, TRUE, r_locale_getstring (IDS_THEME));
			r_menu_setitemtext (hsubmenu, TABS_MENU, TRUE, r_locale_getstring (IDS_TABS_MENU));
			r_menu_setitemtext (hsubmenu, USERRULES_MENU, TRUE, r_locale_getstring (IDS_USERRULES_MENU));
			r_menu_setitemtext (hsubmenu, STYLE_MENU, TRUE, r_locale_getstring (IDS_STYLE));
			r_menu_setitemtext (hsubmenu, LISTS_MENU, TRUE, r_locale_getstring (IDS_TITLE_LISTS));
			if (_wcsicmp (r_locale_getstring (IDS_LANGUAGE), L"Language") == 0)
			{
				r_menu_setitemtext (hsubmenu, LANG_MENU, TRUE, r_locale_getstring (IDS_LANGUAGE));
			}
			else
			{
				r_menu_setitemtextformat (hsubmenu, LANG_MENU, TRUE, L"%s (Language)", r_locale_getstring (IDS_LANGUAGE));
			}

			r_locale_enum (hsubmenu, LANG_MENU, IDX_LANGUAGE);
		}


		r_menu_setitemtext (hmenu, IDM_LOADONSTARTUP_CHK, FALSE, r_locale_getstring (IDS_LOADONSTARTUP_CHK));
		r_menu_setitemtext (hmenu, IDM_STARTMINIMIZED_CHK, FALSE, r_locale_getstring (IDS_STARTMINIMIZED_CHK));
		r_menu_setitemtext (hmenu, IDM_SKIPUACWARNING_CHK, FALSE, r_locale_getstring (IDS_SKIPUACWARNING_CHK));
		r_menu_setitemtext (hmenu, IDM_ENABLEFILTERSONSTARTUP_CHK, FALSE, r_locale_getstring (IDS_ENABLEFILTERSONSTARTUP_CHK));
		r_menu_setitemtextformat (hmenu, IDM_RESETALL, FALSE, L"%s\u2026", r_locale_getstring (IDS_RESETALL));

		r_menu_setitemtext (hmenu, IDM_MANUAL, FALSE, r_locale_getstring (IDS_MANUAL));
		r_menu_setitemtext (hmenu, IDM_CHECKUPDATES, FALSE, r_locale_getstring (IDS_CHECKUPDATES));
		r_menu_setitemtext (hmenu, IDM_ABOUT, FALSE, r_locale_getstring (IDS_ABOUT));
	}

	dpi_value = r_dc_getwindowdpi (hwnd);

	toolbar_setinterfacestate (hwnd, dpi_value);

	menus_localizeshortcuts (hwnd);

	toolbar_resize (hwnd, dpi_value);

	// the "Trusted apps" columns also while that tab is out of the strip (tabs_updatetrusted)
	trusted_localize (hwnd);

	autoruleui_localize (hwnd);

	tab_count = r_tab_getitemcount (hwnd, IDC_TAB);

	for (INT i = 0; i < tab_count + TABS_HIDDEN_COUNT; i++)
	{
		tab_context = (i < tab_count) ? listview_getcontext (hwnd, i) : tabs_gethiddencontext (i - tab_count);

		if (!tab_context)
			continue;

		if (i < tab_count)
			r_tab_setitem (hwnd, IDC_TAB, i, r_locale_getstring (tab_context->short_id), I_DEFAULT, I_DEFAULT);

		// "Custom" may name its path rules now: the columns of its address rules all the same (the
		// path rules follow in autoruleui_localize)
		listview_id = userrules_islistview (tab_context->listview_id) ? IDC_RULES_CUSTOM : tab_context->listview_id;

		switch (listview_id)
		{
			case IDC_APPS_PROGRAM:
			case IDC_APPS_SERVICE:
			case IDC_APPS_UWP:
			{
				r_listview_setcolumn (hwnd, listview_id, 0, r_locale_getstring (IDS_NAME), 0);
				r_listview_setcolumn (hwnd, listview_id, 1, r_locale_getstring (IDS_ADDED), 0);
				r_listview_setcolumn (hwnd, listview_id, 2, r_locale_getstring (IDS_LASTCONNECT), 0);
				r_listview_setcolumn (hwnd, listview_id, 3, r_locale_getstring (IDS_COMMENT), 0);

				if (listview_id == IDC_APPS_PROGRAM)
				{
					r_listview_setcolumn (hwnd, listview_id, LV_COLUMN_APPS_FOLDER, r_locale_getstring (IDS_FOLDER), 0);
				}
				else if (listview_id == IDC_APPS_SERVICE)
				{
					r_listview_setcolumn (hwnd, listview_id, LV_COLUMN_APPS_STARTTYPE, r_locale_getstring (IDS_STARTUPTYPE), 0);
				}

				r_listview_setcolumn (hwnd, listview_id, listview_getlockdowncolumn (listview_id), r_locale_getstring (IDS_LOCKDOWN_TRUSTED), 0);

				break;
			}

			case IDC_APPS_TRUSTED:
			{
				break;
			}

			case IDC_RULES_BLOCKLIST:
			case IDC_RULES_SYSTEM:
			case IDC_RULES_CUSTOM:
			{
				r_listview_setcolumn (hwnd, listview_id, 0, r_locale_getstring (IDS_NAME), 0);
				r_listview_setcolumn (hwnd, listview_id, 1, r_locale_getstring (IDS_PROTOCOL), 0);
				r_listview_setcolumn (hwnd, listview_id, 2, r_locale_getstring (IDS_DIRECTION), 0);
				r_listview_setcolumn (hwnd, listview_id, LV_COLUMN_RULES_APPS, r_locale_getstring (IDS_TAB_APPS), 0);
				r_listview_setcolumn (hwnd, listview_id, LV_COLUMN_RULES_IPVERSION, r_locale_getstring (IDS_PORTVERSION), 0);
				r_listview_setcolumn (hwnd, listview_id, LV_COLUMN_RULES_REMOTE, r_locale_getstring (IDS_COLUMN_RULE_REMOTE), 0);
				r_listview_setcolumn (hwnd, listview_id, LV_COLUMN_RULES_LOCAL, r_locale_getstring (listview_id == IDC_RULES_BLOCKLIST ? IDS_BLOCKLISTSOURCES_COLUMN_URL : IDS_COLUMN_RULE_LOCAL), 0);

				if (listview_id == IDC_RULES_CUSTOM)
					r_listview_setcolumn (hwnd, listview_id, LV_COLUMN_RULES_PUBLISHER, r_locale_getstring (IDS_AUTORULE_COLUMN_PUBLISHER), 0);

				break;
			}

			case IDC_NETWORK:
			{
				r_listview_setcolumn (hwnd, listview_id, 0, r_locale_getstring (IDS_NAME), 0);
				r_listview_setcolumn (hwnd, listview_id, 1, r_locale_getstring (IDS_COLUMN_LOCALIP), 0);
				r_listview_setcolumn (hwnd, listview_id, 2, r_locale_getstring (IDS_COLUMN_LOCALHOST), 0);
				r_listview_setcolumn (hwnd, listview_id, 3, r_locale_getstring (IDS_COLUMN_LOCALPORT), 0);
				r_listview_setcolumn (hwnd, listview_id, 4, r_locale_getstring (IDS_COLUMN_REMOTEIP), 0);
				r_listview_setcolumn (hwnd, listview_id, 5, r_locale_getstring (IDS_COLUMN_REMOTEHOST), 0);
				r_listview_setcolumn (hwnd, listview_id, 6, r_locale_getstring (IDS_COLUMN_REMOTEPORT), 0);
				r_listview_setcolumn (hwnd, listview_id, 7, r_locale_getstring (IDS_PROTOCOL), 0);
				r_listview_setcolumn (hwnd, listview_id, 8, r_locale_getstring (IDS_STATE), 0);

				r_obj_movereference ((PVOID_PTR)&localized_string, r_format_string (L"\u2193 %s", r_locale_getstring (IDS_COLUMN_RECEIVE)));
				r_listview_setcolumn (hwnd, listview_id, 9, localized_string->buffer, 0);

				r_obj_movereference ((PVOID_PTR)&localized_string, r_format_string (L"\u2191 %s", r_locale_getstring (IDS_COLUMN_SEND)));
				r_listview_setcolumn (hwnd, listview_id, 10, localized_string->buffer, 0);

				break;
			}

			case IDC_LOG:
			{
				r_listview_setcolumn (hwnd, listview_id, 0, r_locale_getstring (IDS_NAME), 0);
				r_listview_setcolumn (hwnd, listview_id, 1, r_locale_getstring (IDS_COLUMN_TIMESTAMP), 0);
				r_listview_setcolumn (hwnd, listview_id, 2, r_locale_getstring (IDS_COLUMN_LOCALIP), 0);
				r_listview_setcolumn (hwnd, listview_id, 3, r_locale_getstring (IDS_COLUMN_LOCALHOST), 0);
				r_listview_setcolumn (hwnd, listview_id, 4, r_locale_getstring (IDS_COLUMN_LOCALPORT), 0);
				r_listview_setcolumn (hwnd, listview_id, 5, r_locale_getstring (IDS_COLUMN_REMOTEIP), 0);
				r_listview_setcolumn (hwnd, listview_id, 6, r_locale_getstring (IDS_COLUMN_REMOTEHOST), 0);
				r_listview_setcolumn (hwnd, listview_id, 7, r_locale_getstring (IDS_COLUMN_REMOTEPORT), 0);
				r_listview_setcolumn (hwnd, listview_id, 8, r_locale_getstring (IDS_PROTOCOL), 0);
				r_listview_setcolumn (hwnd, listview_id, 9, r_locale_getstring (IDS_DIRECTION), 0);
				r_listview_setcolumn (hwnd, listview_id, 10, r_locale_getstring (IDS_FILTER), 0);

				break;
			}
		}
	}

	// a list that was already shown empty keeps the empty text it got first, a redraw does not
	// ask again; the "Trusted apps" list also while its tab is out of the strip
	for (INT listview_id = IDC_APPS_PROGRAM; listview_id <= IDC_LOG; listview_id++)
		listview_resetemptytext (hwnd, listview_id);

	listview_resetemptytext (hwnd, IDC_APPS_TRUSTED);
	listview_resetemptytext (hwnd, IDC_AUTORULES);

	listview_updateby_id (hwnd, DATA_LISTVIEW_CURRENT, PR_UPDATE_TYPE | PR_UPDATE_FORCE);

	tabs_recompute (hwnd, FALSE);

	toolbar_setsearchposition (hwnd);

	if (localized_string)
		r_obj_dereference (localized_string);
}

static HMENU s_menutip_hmenu = NULL; // "Behavior" of the open context menu, see menus_menutip_select

VOID menus_generate_appmenu (
	_In_ HMENU hmenu,
	_In_opt_ HMENU hsubmenu_rules,
	_In_opt_ HMENU hsubmenu_timers,
	_In_ ULONG app_hash,
	_In_ BOOLEAN is_apprule
)
{
	HMENU hsubmenu_behavior;

	r_menu_addseparator (hmenu);

	if (hsubmenu_rules)
	{
		r_menu_addsubmenu (hmenu, MAXUINT, hsubmenu_rules, r_locale_getstring (IDS_RULES));

		if (is_apprule)
		{
			WCHAR buffer[0x80];

			r_str_printf (buffer, RTL_NUMBER_OF (buffer), L"%s\u2026", r_locale_getstring (IDS_AUTORULE_CREATEFROM));

			r_menu_additem (hsubmenu_rules, IDM_AUTORULE_FROMAPP, buffer);

			if (!autoruleui_iscreatable (app_hash))
				r_menu_enableitem (hsubmenu_rules, IDM_AUTORULE_FROMAPP, FALSE, FALSE);
		}

		menus_generate_createrulemenuitem (hsubmenu_rules);

		r_menu_addseparator (hsubmenu_rules);

		menus_generate_rulescontrol (hsubmenu_rules, app_hash);

		hsubmenu_behavior = CreatePopupMenu ();

		if (hsubmenu_behavior)
		{
			r_menu_addsubmenu (hmenu, MAXUINT, hsubmenu_behavior, r_locale_getstring (IDS_BEHAVIOR));

			r_menu_additem (hsubmenu_behavior, IDM_DISABLENOTIFICATIONS, r_locale_getstring (IDS_DISABLENOTIFICATIONS));
			r_menu_additem (hsubmenu_behavior, IDM_NOTIFYONCONNECT, r_locale_getstring (IDS_NOTIFYONCONNECT));
			r_menu_addseparator (hsubmenu_behavior);
			r_menu_additem (hsubmenu_behavior, IDM_EXCLUDEFROMLOG, r_locale_getstring (IDS_EXCLUDEFROMLOG));
			r_menu_additem (hsubmenu_behavior, IDM_HIDEINCONNECTIONS, r_locale_getstring (IDS_HIDEINCONNECTIONS));
			r_menu_addseparator (hsubmenu_behavior);
			r_menu_additem (hsubmenu_behavior, IDM_LOCKDOWN_ALLOW, r_locale_getstring (IDS_LOCKDOWN_ALLOW));
			r_menu_additem (hsubmenu_behavior, IDM_DISABLEREMOVAL, r_locale_getstring (IDS_DISABLEREMOVAL));

			if (rulesfile_isdisabledremoval (app_hash))
				r_menu_enableitem (hsubmenu_behavior, IDM_DISABLEREMOVAL, FALSE, FALSE);

			// its entries get a tip while the menu is open; menus_contextmenu clears it
			s_menutip_hmenu = hsubmenu_behavior;
		}
	}

	if (hsubmenu_timers)
	{
		r_menu_addsubmenu (hmenu, MAXUINT, hsubmenu_timers, r_locale_getstring (IDS_TIMER));

		r_menu_additem (hsubmenu_timers, IDM_DISABLETIMER, r_locale_getstring (IDS_DISABLETIMER));
		r_menu_addseparator (hsubmenu_timers);

		menus_generate_timerscontrol (hsubmenu_timers, app_hash);
	}

	r_menu_addseparator (hmenu);
}

VOID menus_generate_createrulemenuitem (
	_In_ HMENU hsubmenu
)
{
	WCHAR buffer[0x80];

	r_str_printf (buffer, RTL_NUMBER_OF (buffer), L"%s\u2026", r_locale_getstring (IDS_OPENRULESEDITOR));

	r_menu_additem (hsubmenu, IDM_OPENRULESEDITOR, buffer);
}

// a translation that is not exactly one %s (%% allowed) falls back to a plain %s
LPCWSTR menus_getsafenameformat (
	_In_opt_ LPCWSTR format
)
{
	return r_str_isstringformat (format, 1) ? format : L"%s";
}

typedef struct RULE_MENU_ENTRY
{
	PITEM_RULE ptr_rule;
} RULE_MENU_ENTRY, *PRULE_MENU_ENTRY;

// the rules of the rules menu built last, referenced, by slot (menu item id minus
// IDX_RULES_SPECIAL); only one popup menu is open at a time, so a click always belongs to it.
// Rules, not positions: a blocklist reload while the menu is open can move them in g_rules_list.
static PITEM_RULE s_rulemenu_rules[RULES_MENU_MAX];
static ULONG_PTR s_rulemenu_count = 0;

_Success_ (return)
BOOLEAN menus_getruleindex (
	_In_ INT ctrl_id,
	_Out_ PULONG_PTR index_ptr
)
{
	ULONG_PTR slot;
	BOOLEAN is_found = FALSE;

	*index_ptr = 0;

	if (ctrl_id < IDX_RULES_SPECIAL)
		return FALSE;

	slot = (ULONG_PTR)(ctrl_id - IDX_RULES_SPECIAL);

	if (slot >= s_rulemenu_count || !s_rulemenu_rules[slot])
		return FALSE;

	// its position now; a rule gone from the list in the meantime has none
	r_queuedlock_acquireshared (&lock_rules);

	for (ULONG_PTR i = 0; i < r_obj_getlistsize (g_rules_list); i++)
	{
		if (r_obj_getlistitem (g_rules_list, i) == s_rulemenu_rules[slot])
		{
			*index_ptr = i;
			is_found = TRUE;

			break;
		}
	}

	r_queuedlock_releaseshared (&lock_rules);

	return is_found;
}

static INT __cdecl menus_rulemenuentry_compare (
	_In_ const void *entry1,
	_In_ const void *entry2
)
{
	PRULE_MENU_ENTRY e1 = (PRULE_MENU_ENTRY)entry1;
	PRULE_MENU_ENTRY e2 = (PRULE_MENU_ENTRY)entry2;

	return r_str_compare_logical (r_obj_getstringorempty (e1->ptr_rule->name), r_obj_getstringorempty (e2->ptr_rule->name));
}

VOID menus_generate_rulescontrol (
	_In_ HMENU hsubmenu,
	_In_ ULONG app_hash
)
{
	ITEM_STATUS info_status;
	PITEM_RULE ptr_rule;
	PR_ARRAY matched_rules;
	PRULE_MENU_ENTRY entry;
	WCHAR buffer[0x80];
	ULONG_PTR i, j;
	BOOLEAN is_enabled, is_global;
	BOOLEAN is_separatorpending = FALSE;
	ULONG_PTR added_count = 0;

	for (i = 0; i < s_rulemenu_count; i++)
		SAFE_DELETE_REFERENCE (s_rulemenu_rules[i]);

	s_rulemenu_count = 0;

	rulesfile_getcount (&info_status);

	if (info_status.rules_count == 0)
	{
		r_menu_additem_ex (hsubmenu, IDX_RULES_SPECIAL, r_locale_getstring (IDS_STATUS_NOENTRIES), MF_DISABLED);
	}
	else
	{
		for (ULONG_PTR type = 0; type < 2; type++)
		{
			if (type == 0)
			{
				if (info_status.rules_predefined_count == 0)
					continue;
			}
			else
			{
				if (info_status.rules_user_count == 0)
					continue;
			}

			for (ULONG_PTR loop = 0; loop < 2; loop++)
			{
				matched_rules = r_obj_createarray (sizeof (RULE_MENU_ENTRY), 0x20, NULL);

				r_queuedlock_acquireshared (&lock_rules);

				for (i = 0; i < r_obj_getlistsize (g_rules_list); i++)
				{
					ptr_rule = (PITEM_RULE)r_obj_getlistitem (g_rules_list, i);

					if (!ptr_rule || ptr_rule->type != DATA_RULE_USER)
						continue;

					is_global = (ptr_rule->is_enabled && r_obj_isempty (ptr_rule->apps));
					is_enabled = is_global || (ptr_rule->is_enabled && (r_obj_findhashtable (ptr_rule->apps, app_hash)));

					if ((type == 0 && (!ptr_rule->is_readonly || is_global)) || (type == 1 && (ptr_rule->is_readonly || is_global)))
						continue;

					if ((loop == 0 && !is_enabled) || (loop == 1 && is_enabled))
						continue;

					entry = (PRULE_MENU_ENTRY)r_obj_addarrayitem (matched_rules, NULL, NULL);

					// the raw list pointer must not outlive the lock: take our own reference
					// here and drop it below, otherwise a rule deleted between the enumeration
					// and the menu build leaves a dangling pointer in matched_rules
					entry->ptr_rule = (PITEM_RULE)r_obj_reference (ptr_rule);
				}

				r_queuedlock_releaseshared (&lock_rules);

				if (r_obj_getarraysize (matched_rules))
				{
					qsort (r_obj_getarrayitem (matched_rules, 0), r_obj_getarraysize (matched_rules), sizeof (RULE_MENU_ENTRY), &menus_rulemenuentry_compare);

					for (j = 0; j < r_obj_getarraysize (matched_rules); j++)
					{
						// no slot left before the address entries and IDX_COLUMN
						if (s_rulemenu_count >= RULES_MENU_MAX)
							break;

						entry = (PRULE_MENU_ENTRY)r_obj_getarrayitem (matched_rules, j);

						r_str_printf (buffer, RTL_NUMBER_OF (buffer), menus_getsafenameformat (r_locale_getstring (IDS_RULE_APPLY_2)), r_obj_getstring (entry->ptr_rule->name));

						if (entry->ptr_rule->is_readonly)
							r_str_append (buffer, RTL_NUMBER_OF (buffer), SZ_RULE_INTERNAL_MENU);

						if (is_separatorpending)
						{
							r_menu_addseparator (hsubmenu);

							is_separatorpending = FALSE;
						}

						s_rulemenu_rules[s_rulemenu_count] = (PITEM_RULE)r_obj_reference (entry->ptr_rule);

						r_menu_additem_ex (hsubmenu, (ULONG)(IDX_RULES_SPECIAL + s_rulemenu_count), buffer, (loop == 0) ? MF_CHECKED : MF_UNCHECKED);

						s_rulemenu_count += 1;
						added_count += 1;
					}
				}

				for (j = 0; j < r_obj_getarraysize (matched_rules); j++)
				{
					entry = (PRULE_MENU_ENTRY)r_obj_getarrayitem (matched_rules, j);

					if (entry->ptr_rule)
						r_obj_dereference (entry->ptr_rule);
				}

				r_obj_dereference (matched_rules);
			}

			if (type == 0 && added_count)
				is_separatorpending = TRUE;
		}
	}
}

VOID menus_generate_timerscontrol (
	_In_ HMENU hsubmenu,
	_In_ ULONG app_hash
)
{
	PR_STRING string;
	LONG64 app_time = 0, current_time, timestamp;
	ULONG index;
	BOOLEAN is_protected;
	BOOLEAN is_checked = FALSE;

	current_time = r_unixtime_now ();

	app_time = rulesfile_getappinfobyhash_timer (app_hash);

	is_protected = wfp_isfiltersinstalled ();

	for (ULONG_PTR i = 0; i < RTL_NUMBER_OF (g_timer_array); i++)
	{
		timestamp = g_timer_array[i];

		string = apptimer_formatinterval (timestamp);

		if (!string)
			continue;

		index = (ULONG)(IDX_TIMER + i);

		r_menu_additem (hsubmenu, index, string->buffer);
		r_menu_enableitem (hsubmenu, index, FALSE, is_protected);

		if (!is_checked && (app_time > current_time) && (app_time <= (current_time + timestamp)))
		{
			r_menu_checkitem (hsubmenu, IDX_TIMER, index, MF_BYCOMMAND, index);

			is_checked = TRUE;
		}

		r_obj_dereference (string);
	}

	if (app_time <= current_time)
		r_menu_enableitem (hsubmenu, IDM_DISABLETIMER, FALSE, FALSE);
}

BOOLEAN is_contextmenu_tracking = FALSE;

// the value is cut to MENU_VALUE_CCH_MAX UTF-16 code units, the ellipsis included
_Ret_maybenull_
PR_STRING menus_getvaluecaption (
	_In_ LPCWSTR caption,
	_In_opt_ PR_STRING value
)
{
	R_STRINGREF value_sr;
	PR_STRING part, result;
	BOOLEAN is_cut = FALSE;

	if (value)
	{
		r_obj_initializestringref2 (&value_sr, &value->sr);
	}
	else
	{
		r_obj_initializestringrefempty (&value_sr);
	}

	if (value_sr.length / sizeof (WCHAR) > MENU_VALUE_CCH_MAX)
	{
		value_sr.length = (MENU_VALUE_CCH_MAX - 1) * sizeof (WCHAR);
		is_cut = TRUE;
	}

	part = r_obj_createstring2 (&value_sr);

	result = r_obj_concatstrings (4, caption, L" \"", part ? part->buffer : L"", is_cut ? L"\x2026\"" : L"\"");

	if (part)
		r_obj_dereference (part);

	return result;
}

_Ret_maybenull_
static PR_STRING menus_getcellcaption (
	_In_ HWND hwnd,
	_In_ INT listview_id,
	_In_ INT item_id,
	_In_ INT column_id,
	_In_ LPCWSTR caption
)
{
	PR_STRING value, result;

	value = r_listview_getitemtext (hwnd, listview_id, item_id, column_id);

	result = menus_getvaluecaption (caption, value);

	if (value)
		r_obj_dereference (value);

	return result;
}

static VOID menus_addblocklistupdate (
	_In_ HMENU hmenu
)
{
	r_menu_additem (hmenu, IDM_BLOCKLIST_UPDATENOW, r_locale_getstring (IDS_BLOCKLISTSOURCES_UPDATENOW));

	if (blocklist_isupdating ())
		r_menu_enableitem (hmenu, IDM_BLOCKLIST_UPDATENOW, FALSE, FALSE);
}

static VOID menus_addlogclearlist (
	_In_ HMENU hmenu
)
{
	r_menu_additem (hmenu, IDM_LOG_CLEARLIST, r_locale_getstring (IDS_LOG_CLEARLIST));
}

VOID menus_checktabsmenu (
	_In_ HMENU hmenu
)
{
	BOOLEAN is_shown;

	is_shown = !tabs_gethiddencontext (TABS_HIDDEN_TRUSTED);

	r_menu_checkitem (hmenu, IDM_TRUSTED_TAB, 0, MF_BYCOMMAND, is_shown);
	r_menu_enableitem (hmenu, IDM_TRUSTED_TAB, FALSE, !is_shown || (!trusted_hasany () && lockdown_getmode () != LOCKDOWN_RESTRICTED));
	r_menu_checkitem (hmenu, IDM_TRUSTED_AUTOHIDE_CHK, 0, MF_BYCOMMAND, tabs_istrustedautohide ());
	r_menu_checkitem (hmenu, IDM_LOG_TAB, 0, MF_BYCOMMAND, !tabs_gethiddencontext (TABS_HIDDEN_LOG));
	r_menu_checkitem (hmenu, IDM_NETWORK_TAB, 0, MF_BYCOMMAND, !tabs_gethiddencontext (TABS_HIDDEN_NETWORK));

	tabs_checkviewmenu (hmenu);
}

// the autostart and the elevated start task can be changed outside bwall classic, so they are asked
// again whenever their popup opens (WM_INITMENUPOPUP)
VOID menus_checkstartupmenu (
	_In_ HMENU hmenu
)
{
	INT count;

	count = GetMenuItemCount (hmenu);

	for (INT i = 0; i < count; i++)
	{
		if (GetMenuItemID (hmenu, i) != IDM_LOADONSTARTUP_CHK)
			continue;

		r_menu_checkitem (hmenu, IDM_LOADONSTARTUP_CHK, 0, MF_BYCOMMAND, autorun_isenabled ());
		r_menu_checkitem (hmenu, IDM_SKIPUACWARNING_CHK, 0, MF_BYCOMMAND, skipuac_isenabled ());

		break;
	}
}

static VOID menus_addtrustedtabs (
	_In_ HMENU hmenu,
	_In_ INT listview_id
)
{
	if (GetMenuItemCount (hmenu))
		r_menu_addseparator (hmenu);

	r_menu_additem (hmenu, IDM_TRUSTED_TAB, r_locale_getstring ((listview_id == IDC_APPS_TRUSTED) ? IDS_TAB_HIDE : IDS_TRUSTED_TAB_SHOW));
	r_menu_additem (hmenu, IDM_TRUSTED_AUTOHIDE_CHK, r_locale_getstring ((listview_id == IDC_APPS_TRUSTED) ? IDS_TAB_AUTOHIDE : IDS_TRUSTED_TAB_AUTOHIDE));
}

static VOID menus_addcustomrules (
	_In_ HMENU hmenu,
	_In_ BOOLEAN is_both
)
{
	WCHAR buffer[0x100];
	BOOLEAN is_pathfirst;

	is_pathfirst = is_both && userrules_ispathfirst ();

	for (INT i = 0; i < 2; i++)
	{
		if ((i == 0) == is_pathfirst)
		{
			if (!is_both)
				continue;

			r_str_printf (buffer, RTL_NUMBER_OF (buffer), L"%s\u2026", r_locale_getstring (IDS_ADD_APPRULE));
			r_menu_additem (hmenu, IDM_ADD_AUTORULE, buffer);
		}
		else
		{
			r_str_printf (buffer, RTL_NUMBER_OF (buffer), L"%s\u2026", r_locale_getstring (IDS_ADD_CONNECTIONRULE));
			r_menu_additem (hmenu, IDM_OPENRULESEDITOR, buffer);
		}
	}
}

static VOID menus_addconnectiontabs (
	_In_ HMENU hmenu,
	_In_ INT listview_id
)
{
	if (GetMenuItemCount (hmenu))
		r_menu_addseparator (hmenu);

	if (listview_id == IDC_LOG)
	{
		r_menu_additem (hmenu, IDM_LOG_TAB, r_locale_getstring (IDS_TAB_HIDE));
	}
	else if (listview_id == IDC_NETWORK)
	{
		r_menu_additem (hmenu, IDM_NETWORK_TAB, r_locale_getstring (IDS_TAB_HIDE));
	}
	else
	{
		r_menu_additem (hmenu, IDM_LOG_TAB, r_locale_getstring (IDS_LOG_TAB_SHOW));
		r_menu_additem (hmenu, IDM_NETWORK_TAB, r_locale_getstring (IDS_NETWORK_TAB_SHOW));
	}
}

VOID menus_tabsmenu (
	_In_ HWND hwnd,
	_In_ HWND htab,
	_In_ PPOINT point
)
{
	HMENU hmenu;
	INT command_id;

	hmenu = CreatePopupMenu ();

	if (!hmenu)
		return;

	r_menu_additem (hmenu, IDM_TABPOSITION_TOP, r_locale_getstring (IDS_TABPOSITION_TOP));
	r_menu_additem (hmenu, IDM_TABPOSITION_SIDE, r_locale_getstring (IDS_TABPOSITION_SIDE));
	r_menu_addseparator (hmenu);
	r_menu_additem (hmenu, IDM_TABICONS_CHK, r_locale_getstring (IDS_TABICONS));
	r_menu_additem (hmenu, IDM_TABTITLES_CHK, r_locale_getstring (IDS_TABTITLES));

	menus_addtrustedtabs (hmenu, 0);
	menus_addconnectiontabs (hmenu, 0);

	menus_checktabsmenu (hmenu);

	is_contextmenu_tracking = TRUE;

	command_id = r_menu_popup (hmenu, htab, point, FALSE);

	is_contextmenu_tracking = FALSE;

	DestroyMenu (hmenu);

	if (command_id)
		r_ctrl_sendcommand (hwnd, command_id, 0);
}

// FALSE when the tab has no menu
BOOLEAN menus_tabcontextmenu (
	_In_ HWND hwnd,
	_In_ HWND htab,
	_In_ INT listview_id,
	_In_ PPOINT point
)
{
	PR_STRING localized_string;
	HMENU hmenu;
	INT command_id;

	if (listview_id <= 0)
		return FALSE;

	hmenu = CreatePopupMenu ();

	if (!hmenu)
		return FALSE;

	if (listview_id == IDC_RULES_BLOCKLIST)
	{
		localized_string = r_obj_concatstrings (2, r_locale_getstring (IDS_BLOCKLISTS), L"\u2026");
		r_menu_additem (hmenu, IDM_BLOCKLIST_SOURCES, localized_string->buffer);
		r_obj_dereference (localized_string);

		menus_addblocklistupdate (hmenu);
	}
	else if (listview_id == IDC_LOG || listview_id == IDC_NETWORK)
	{
		if (listview_id == IDC_LOG && r_listview_getitemcount (hwnd, IDC_LOG))
			menus_addlogclearlist (hmenu);

		if (listview_id == IDC_LOG)
		{
			r_menu_additem (hmenu, IDM_LOGUI_CHK, r_locale_getstring (IDS_LOGUI_MENU));
			r_menu_checkitem (hmenu, IDM_LOGUI_CHK, 0, MF_BYCOMMAND, r_config_getboolean (CFG_LOG_UI_ENABLED, FALSE, NULL));
		}

		if (listview_id == IDC_NETWORK)
		{
			ITEM_STATUS status;

			rulesfile_getcount (&status);

			r_menu_additem (hmenu, IDM_SHOWHIDDENCONNECTIONS, r_locale_getstring (IDS_SHOWHIDDENCONNECTIONS));

			if (!status.apps_networkhidden_count)
				r_menu_enableitem (hmenu, IDM_SHOWHIDDENCONNECTIONS, FALSE, FALSE);
		}

		menus_addconnectiontabs (hmenu, listview_id);
	}
	else if (userrules_islistview (listview_id))
	{
		menus_addcustomrules (hmenu, TRUE);

		userrules_addmenu (hmenu);
	}
	else if (listview_id == IDC_APPS_PROGRAM || listview_id == IDC_APPS_TRUSTED)
	{
		if (listview_id == IDC_APPS_PROGRAM)
		{
			localized_string = r_obj_concatstrings (2, r_locale_getstring (IDS_ADD_FILE), L"\u2026");
			r_menu_additem (hmenu, IDM_ADD_FILE, localized_string->buffer);
			r_obj_dereference (localized_string);
		}

		menus_addtrustedtabs (hmenu, listview_id);
	}

	if (!GetMenuItemCount (hmenu))
	{
		DestroyMenu (hmenu);

		return FALSE;
	}

	menus_checktabsmenu (hmenu);

	// "Hide tab" on its own tab is an action: no tick there
	if (listview_id == IDC_APPS_TRUSTED)
		r_menu_checkitem (hmenu, IDM_TRUSTED_TAB, 0, MF_BYCOMMAND, FALSE);
	else if (listview_id == IDC_LOG)
		r_menu_checkitem (hmenu, IDM_LOG_TAB, 0, MF_BYCOMMAND, FALSE);
	else if (listview_id == IDC_NETWORK)
		r_menu_checkitem (hmenu, IDM_NETWORK_TAB, 0, MF_BYCOMMAND, FALSE);

	shortcuts_applymenu (hmenu);

	// the menu belongs to the tab strip; the main window drops a copy of the picked command
	// that Windows may still send while it tracks (see menus_contextmenu)
	is_contextmenu_tracking = TRUE;

	command_id = r_menu_popup (hmenu, htab, point, FALSE);

	is_contextmenu_tracking = FALSE;

	DestroyMenu (hmenu);

	if (command_id)
		r_ctrl_sendcommand (hwnd, command_id, 0);

	return TRUE;
}

// Tips for the entries of "Behavior" (menus_generate_appmenu). Win32 menus have none, so a tracking
// tooltip of the main window follows WM_MENUSELECT, which the owner of the menu gets even with
// TPM_NONOTIFY (r_menu_popup), up to the closing one (flags 0xFFFF, no menu). WM_EXITMENULOOP
// does not come with TPM_NONOTIFY, so menus_contextmenu hides the tip itself as well.
static HWND s_menutip_htip = NULL;
static UINT s_menutip_command_id = 0; // the entry the tip is for, shown or waiting for its timer
static BOOLEAN s_menutip_is_mouse = FALSE;
static BOOLEAN s_menutip_is_shown = FALSE;

#define MENUTIP_WIDTH 320 // the most a line takes, logical px
#define MENUTIP_GAP 4 // between the menu and the tip, logical px

static LPCWSTR menus_menutip_gettext (
	_In_ UINT command_id
)
{
	switch (command_id)
	{
		case IDM_DISABLENOTIFICATIONS:
			return r_locale_getstring (IDS_DISABLENOTIFICATIONS_TIP);

		case IDM_NOTIFYONCONNECT:
			return r_locale_getstring (IDS_NOTIFYONCONNECT_TIP);

		case IDM_EXCLUDEFROMLOG:
			return r_locale_getstring (IDS_EXCLUDEFROMLOG_TIP);

		case IDM_HIDEINCONNECTIONS:
			return r_locale_getstring (IDS_HIDEINCONNECTIONS_TIP);

		case IDM_LOCKDOWN_ALLOW:
			return r_locale_getstring (IDS_LOCKDOWN_ALLOW_TIP);

		case IDM_DISABLEREMOVAL:
			return r_locale_getstring (IDS_DISABLEREMOVAL_TIP);
	}

	return NULL;
}

VOID menus_menutip_hide (
	_In_ HWND hwnd
)
{
	TTTOOLINFOW tool_info = {0};

	KillTimer (hwnd, TIMERID_MENUTIP);

	s_menutip_command_id = 0;

	if (!s_menutip_is_shown)
		return;

	tool_info.cbSize = sizeof (tool_info);
	tool_info.hwnd = hwnd;

	SendMessageW (s_menutip_htip, TTM_TRACKACTIVATE, FALSE, (LPARAM)&tool_info);

	s_menutip_is_shown = FALSE;
}

VOID menus_menutip_select (
	_In_ HWND hwnd,
	_In_ WPARAM wparam,
	_In_ LPARAM lparam
)
{
	UINT command_id;
	UINT flags;
	BOOLEAN is_reshow;

	if (!s_menutip_hmenu)
		return;

	command_id = LOWORD (wparam);
	flags = HIWORD (wparam);

	if ((HMENU)lparam != s_menutip_hmenu || flags == 0xFFFF || (flags & (MF_POPUP | MF_SEPARATOR)) || !menus_menutip_gettext (command_id))
	{
		menus_menutip_hide (hwnd);

		return;
	}

	if (command_id == s_menutip_command_id)
		return;

	// from one tip straight to the next, as a tooltip does with its TTDT_RESHOW (a fifth of the
	// TTDT_INITIAL default, the double-click time the other tips of bwall classic wait)
	is_reshow = s_menutip_is_shown;

	menus_menutip_hide (hwnd);

	s_menutip_command_id = command_id;
	s_menutip_is_mouse = !!(flags & MF_MOUSESELECT);

	SetTimer (hwnd, TIMERID_MENUTIP, is_reshow ? GetDoubleClickTime () / 5 : GetDoubleClickTime (), NULL);
}

// The tip cannot be trusted with the wrap: the theme code sets its maximum width to "unlimited"
// again (r_ctrl_settipstyle), and the size it reports then is that of one long line. A word longer
// than a line breaks anywhere (Chinese and Japanese have no spaces). The caller dereferences the result
_Ret_maybenull_
static PR_STRING menus_menutip_wrap (
	_In_ HWND htip,
	_In_ LPCWSTR text,
	_In_ LONG max_width,
	_Out_ PSIZE text_size
)
{
	R_STRINGBUILDER sb;
	TEXTMETRICW tm = {0};
	PR_STRING result;
	HGDIOBJ hfont_old = NULL;
	HFONT hfont;
	SIZE size;
	HDC hdc;
	INT length;
	INT start = 0;
	INT fit;
	INT cut;
	INT next;
	INT lines = 0;

	text_size->cx = 0;
	text_size->cy = 0;

	hdc = GetDC (htip);

	if (!hdc)
		return NULL;

	hfont = (HFONT)SendMessageW (htip, WM_GETFONT, 0, 0);

	if (hfont)
		hfont_old = SelectObject (hdc, hfont);

	GetTextMetricsW (hdc, &tm);

	length = (INT)r_str_getlength (text);

	r_obj_initializestringbuilder (&sb, 256);

	while (start < length)
	{
		fit = 0;

		GetTextExtentExPointW (hdc, text + start, length - start, max_width, &fit, NULL, &size);

		if (fit >= length - start)
		{
			cut = length;
			next = length;
		}
		else
		{
			// the last space up to the first character that no longer fits; none: cut the word
			cut = start + max (fit, 1);

			for (INT i = start + fit; i > start; i--)
			{
				if (text[i] == L' ')
				{
					cut = i;
					break;
				}
			}

			next = cut;

			while (next < length && text[next] == L' ')
				next += 1;
		}

		if (lines)
			r_obj_appendstringbuilder (&sb, L"\r\n");

		r_obj_appendstringbuilder_ex (&sb, text + start, (ULONG_PTR)(cut - start) * sizeof (WCHAR));

		if (GetTextExtentPoint32W (hdc, text + start, cut - start, &size))
			text_size->cx = max (text_size->cx, size.cx);

		lines += 1;
		start = next;
	}

	text_size->cy = lines * tm.tmHeight;

	if (hfont_old)
		SelectObject (hdc, hfont_old);

	ReleaseDC (htip, hdc);

	result = r_obj_reference (r_obj_finalstringbuilder (&sb));

	r_obj_deletestringbuilder (&sb);

	return result;
}

static VOID menus_menutip_show (
	_In_ HWND hwnd
)
{
	TTTOOLINFOW tool_info = {0};
	MONITORINFO monitor_info = {0};
	PR_STRING wrapped;
	SIZE text_size;
	RECT tip_rect;
	RECT item_rect;
	RECT menu_rect;
	RECT work_rect;
	POINT point;
	HWND hmenuwnd = NULL;
	LPCWSTR text;
	LONG dpi_value;
	LONG gap;
	LONG width;
	LONG height;
	LONG x;
	LONG y;
	INT item_pos = INT_ERROR;
	INT item_count;

	text = menus_menutip_gettext (s_menutip_command_id);

	if (!text)
		return;

	item_count = GetMenuItemCount (s_menutip_hmenu);

	for (INT i = 0; i < item_count; i++)
	{
		if (GetMenuItemID (s_menutip_hmenu, i) == s_menutip_command_id)
		{
			item_pos = i;
			break;
		}
	}

	// screen coordinates; without a window the popup window of the menu is looked up
	if (item_pos == INT_ERROR || !GetMenuItemRect (NULL, s_menutip_hmenu, item_pos, &item_rect))
		return;

	// the outer edges come from the popup window of "Behavior" (class "#32768"); only those of
	// this thread are asked, a menu window of another process might not answer
	menu_rect = item_rect;

	while ((hmenuwnd = FindWindowExW (NULL, hmenuwnd, L"#32768", NULL)))
	{
		if (GetWindowThreadProcessId (hmenuwnd, NULL) != GetCurrentThreadId () || !IsWindowVisible (hmenuwnd))
			continue;

		if ((HMENU)SendMessageW (hmenuwnd, MN_GETHMENU, 0, 0) == s_menutip_hmenu)
		{
			GetWindowRect (hmenuwnd, &menu_rect);
			break;
		}
	}

	if (!s_menutip_htip)
	{
		s_menutip_htip = r_ctrl_createtip (hwnd);

		if (!s_menutip_htip)
			return;

		tool_info.cbSize = sizeof (tool_info);
		tool_info.uFlags = TTF_TRACK | TTF_ABSOLUTE;
		tool_info.hwnd = hwnd;
		tool_info.hinst = r_sys_getimagebase ();
		tool_info.lpszText = (LPWSTR)text;

		SendMessageW (s_menutip_htip, TTM_ADDTOOL, 0, (LPARAM)&tool_info);
	}

	dpi_value = r_dc_getwindowdpi (hwnd);
	gap = r_dc_getdpi (MENUTIP_GAP, dpi_value);

	// several lines, broken here (menus_menutip_wrap); the tip keeps them as they are
	wrapped = menus_menutip_wrap (s_menutip_htip, text, r_dc_getdpi (MENUTIP_WIDTH, dpi_value), &text_size);

	SendMessageW (s_menutip_htip, TTM_SETMAXTIPWIDTH, 0, MAXSHORT);

	tool_info.cbSize = sizeof (tool_info);
	tool_info.hwnd = hwnd;
	tool_info.hinst = r_sys_getimagebase ();
	tool_info.lpszText = wrapped ? wrapped->buffer : (LPWSTR)text; // the tip keeps a copy

	SendMessageW (s_menutip_htip, TTM_UPDATETIPTEXTW, 0, (LPARAM)&tool_info);

	if (wrapped)
		r_obj_dereference (wrapped);

	SetRect (&tip_rect, 0, 0, text_size.cx, text_size.cy);

	SendMessageW (s_menutip_htip, TTM_ADJUSTRECT, TRUE, (LPARAM)&tip_rect);

	width = tip_rect.right - tip_rect.left;
	height = tip_rect.bottom - tip_rect.top;

	monitor_info.cbSize = sizeof (monitor_info);

	if (!GetMonitorInfoW (MonitorFromRect (&menu_rect, MONITOR_DEFAULTTONEAREST), &monitor_info))
		return;

	work_rect = monitor_info.rcWork;

	y = item_rect.top;

	if (menu_rect.right + gap + width <= work_rect.right)
	{
		x = menu_rect.right + gap;
	}
	else if (menu_rect.left - gap - width >= work_rect.left)
	{
		x = menu_rect.left - gap - width;
	}
	else if (s_menutip_is_mouse && GetCursorPos (&point))
	{
		// the arrow takes about the upper three quarters of the cursor cell
		x = point.x;
		y = point.y + r_dc_getsystemmetrics (SM_CYCURSOR, dpi_value) * 3 / 4;

		if (y + height > work_rect.bottom)
			y = point.y - gap - height;
	}
	else
	{
		x = item_rect.left;
		y = item_rect.bottom;

		if (y + height > work_rect.bottom)
			y = item_rect.top - height;
	}

	x = max (work_rect.left, min (x, work_rect.right - width));
	y = max (work_rect.top, min (y, work_rect.bottom - height));

	SendMessageW (s_menutip_htip, TTM_TRACKPOSITION, 0, MAKELPARAM (x, y));
	SendMessageW (s_menutip_htip, TTM_TRACKACTIVATE, TRUE, (LPARAM)&tool_info);

	// MAKELPARAM cuts the point to two WORDs: placed again, so a monitor left of or above the
	// primary one (negative coordinates) gets the same spot
	SetWindowPos (s_menutip_htip, HWND_TOPMOST, x, y, 0, 0, SWP_NOSIZE | SWP_NOACTIVATE);

	s_menutip_is_shown = TRUE;
}

BOOLEAN menus_menutip_ontimer (
	_In_ HWND hwnd,
	_In_ WPARAM timer_id
)
{
	if (timer_id != TIMERID_MENUTIP)
		return FALSE;

	KillTimer (hwnd, TIMERID_MENUTIP);

	if (s_menutip_hmenu && s_menutip_command_id)
		menus_menutip_show (hwnd);

	return TRUE;
}

VOID menus_contextmenu (
	_In_ HWND hwnd,
	_In_ LPNMITEMACTIVATE lpnmlv,
	_In_opt_ LPPOINT point
)
{
	HMENU hmenu, hsubmenu_rules = NULL, hsubmenu_timers = NULL;
	PR_STRING column_text = NULL, localized_string = NULL;
	PITEM_NETWORK ptr_network;
	PITEM_APP ptr_app = NULL;
	ULONG app_hash, hash_code;
	INT listview_id;
	INT menu_id;
	INT command_id;
	BOOLEAN is_checked = FALSE;

	listview_id = (INT)(INT_PTR)lpnmlv->hdr.idFrom;

	if (lpnmlv->iItem == INT_ERROR && listview_id != IDC_APPS_TRUSTED && listview_id != IDC_APPS_PROGRAM && !userrules_islistview (listview_id) && listview_id != IDC_RULES_BLOCKLIST && listview_id != IDC_LOG)
		return;

	menu_id = listview_id;

	if (listview_id == IDC_RULES_CUSTOM && lpnmlv->iItem != INT_ERROR && userrules_ispathrow (listview_getitemcontext (hwnd, listview_id, lpnmlv->iItem)))
		menu_id = IDC_AUTORULES;

	if (!(listview_id >= IDC_APPS_PROGRAM && listview_id <= IDC_LOG) && listview_id != IDC_APPS_TRUSTED && listview_id != IDC_AUTORULES)
		return;

	hmenu = CreatePopupMenu ();

	if (!hmenu)
		return;

	app_hash = listview_getappcontext (hwnd, listview_id, lpnmlv->iItem);

	switch (menu_id)
	{
		case IDC_APPS_PROGRAM:
		case IDC_APPS_SERVICE:
		case IDC_APPS_UWP:
		{
			if (lpnmlv->iItem == INT_ERROR)
			{
				if (listview_id == IDC_APPS_PROGRAM)
				{
					r_obj_movereference ((PVOID_PTR)&localized_string, r_obj_concatstrings (2, r_locale_getstring (IDS_ADD_FILE), L"\u2026"));
					r_menu_additem (hmenu, IDM_ADD_FILE, localized_string->buffer);
				}

				break;
			}

			ptr_app = rulesfile_getappitem (app_hash);

			r_menu_additem (hmenu, IDM_CHECK, r_locale_getstring (IDS_CHECK));
			r_menu_additem (hmenu, IDM_UNCHECK, r_locale_getstring (IDS_UNCHECK));

			r_obj_movereference ((PVOID_PTR)&localized_string, r_obj_concatstrings (2, r_locale_getstring (IDS_EDIT2), L"\u2026"));

			r_menu_additem_ex (hmenu, IDM_PROPERTIES, localized_string->buffer, MF_DEFAULT);

			hsubmenu_rules = CreatePopupMenu ();
			hsubmenu_timers = CreatePopupMenu ();

			// "Create path rule from this..." in the submenu "Rules", for a program file only
			menus_generate_appmenu (hmenu, hsubmenu_rules, hsubmenu_timers, app_hash, listview_id == IDC_APPS_PROGRAM);

			r_obj_movereference ((PVOID_PTR)&localized_string, r_obj_createstring (r_locale_getstring (IDS_EXPLORE)));
			r_menu_additem (hmenu, IDM_EXPLORE, localized_string->buffer);

			if (listview_id == IDC_APPS_PROGRAM)
			{
				r_obj_movereference ((PVOID_PTR)&localized_string, r_obj_concatstrings (2, r_locale_getstring (IDS_DELETE), L"\u2026"));
				r_menu_additem (hmenu, IDM_DELETE, localized_string->buffer);
			}

			r_menu_addseparator (hmenu);

			r_obj_movereference ((PVOID_PTR)&localized_string, r_obj_createstring (r_locale_getstring (IDS_COPY)));
			r_menu_additem (hmenu, IDM_COPY, localized_string->buffer);

			column_text = r_listview_getcolumntext (hwnd, listview_id, lpnmlv->iSubItem);

			if (column_text)
			{
				r_obj_movereference ((PVOID_PTR)&localized_string, menus_getcellcaption (hwnd, listview_id, lpnmlv->iItem, lpnmlv->iSubItem, r_locale_getstring (IDS_COPY)));
				r_menu_additem (hmenu, IDM_COPY_VALUE, localized_string->buffer);

				searchservice_addmenu (hmenu, hwnd, listview_id, lpnmlv->iItem, lpnmlv->iSubItem);

				r_obj_dereference (column_text);
			}

			if (ptr_app)
			{
				if (rulesfile_getappinfo_issilent (ptr_app))
					r_menu_checkitem (hmenu, IDM_DISABLENOTIFICATIONS, 0, MF_BYCOMMAND, TRUE);

				if (rulesfile_getappinfo_islogexcluded (ptr_app))
					r_menu_checkitem (hmenu, IDM_EXCLUDEFROMLOG, 0, MF_BYCOMMAND, TRUE);

				if (rulesfile_getappinfo_isnetworkhidden (ptr_app))
					r_menu_checkitem (hmenu, IDM_HIDEINCONNECTIONS, 0, MF_BYCOMMAND, TRUE);

				if (rulesfile_getappinfo_isnotifyonconnect (ptr_app))
					r_menu_checkitem (hmenu, IDM_NOTIFYONCONNECT, 0, MF_BYCOMMAND, TRUE);

				// Allowed-event reporting does not resolve services to their own entries.
				if (ptr_app->type == DATA_APP_SERVICE)
					r_menu_enableitem (hmenu, IDM_NOTIFYONCONNECT, FALSE, FALSE);

				if (rulesfile_getappinfo_islockdownallowed (ptr_app))
					r_menu_checkitem (hmenu, IDM_LOCKDOWN_ALLOW, 0, MF_BYCOMMAND, TRUE);

				is_checked = rulesfile_getappinfo_isundeletable (ptr_app);

				r_menu_checkitem (hmenu, IDM_DISABLEREMOVAL, 0, MF_BYCOMMAND, is_checked);

				if (is_checked)
					r_menu_enableitem (hmenu, IDM_DELETE, FALSE, FALSE);
			}

			break;
		}

		case IDC_APPS_TRUSTED:
		{
			if (lpnmlv->iItem == INT_ERROR)
			{
				r_obj_movereference ((PVOID_PTR)&localized_string, r_obj_concatstrings (2, r_locale_getstring (IDS_ADD), L"\u2026"));
				r_menu_additem (hmenu, IDM_TRUSTED_ADD, localized_string->buffer);

				break;
			}

			r_obj_movereference ((PVOID_PTR)&localized_string, r_obj_createstring (r_locale_getstring (IDS_SHOWINLIST)));
			r_menu_additem_ex (hmenu, IDM_PROPERTIES, localized_string->buffer, MF_DEFAULT);

			r_menu_addseparator (hmenu);

			r_obj_movereference ((PVOID_PTR)&localized_string, r_obj_createstring (r_locale_getstring (IDS_TRUSTED_REMOVE)));
			r_menu_additem (hmenu, IDM_DELETE, localized_string->buffer);

			r_menu_addseparator (hmenu);

			r_obj_movereference ((PVOID_PTR)&localized_string, r_obj_createstring (r_locale_getstring (IDS_EXPLORE)));
			r_menu_additem (hmenu, IDM_EXPLORE, localized_string->buffer);

			r_menu_addseparator (hmenu);

			r_obj_movereference ((PVOID_PTR)&localized_string, r_obj_createstring (r_locale_getstring (IDS_COPY)));
			r_menu_additem (hmenu, IDM_COPY, localized_string->buffer);

			column_text = r_listview_getcolumntext (hwnd, listview_id, lpnmlv->iSubItem);

			if (column_text)
			{
				r_obj_movereference ((PVOID_PTR)&localized_string, menus_getcellcaption (hwnd, listview_id, lpnmlv->iItem, lpnmlv->iSubItem, r_locale_getstring (IDS_COPY)));
				r_menu_additem (hmenu, IDM_COPY_VALUE, localized_string->buffer);

				r_obj_dereference (column_text);
			}

			break;
		}

		case IDC_RULES_BLOCKLIST:
		case IDC_RULES_SYSTEM:
		case IDC_RULES_CUSTOM:
		{
			if (lpnmlv->iItem == INT_ERROR)
			{
				if (listview_id == IDC_RULES_CUSTOM)
				{
					menus_addcustomrules (hmenu, userrules_getview () != USERRULES_VIEW_SEPARATE);

					userrules_addmenu (hmenu);
				}
				else if (listview_id == IDC_RULES_BLOCKLIST)
				{
					r_obj_movereference ((PVOID_PTR)&localized_string, r_obj_concatstrings (2, r_locale_getstring (IDS_BLOCKLISTS), L"\u2026"));
					r_menu_additem (hmenu, IDM_BLOCKLIST_SOURCES, localized_string->buffer);

					menus_addblocklistupdate (hmenu);
				}

				break;
			}

			r_obj_movereference ((PVOID_PTR)&localized_string, r_obj_concatstrings (2, r_locale_getstring (IDS_EDIT2), L"\u2026"));
			r_menu_additem_ex (hmenu, IDM_PROPERTIES, localized_string->buffer, MF_DEFAULT);

			if (listview_id == IDC_RULES_BLOCKLIST)
			{
				PR_STRING url = commands_getblocklistruleurl (hwnd, lpnmlv->iItem);

				r_menu_additem (hmenu, IDM_OPEN_URL, r_locale_getstring (IDS_OPEN_URL));

				if (!url)
					r_menu_enableitem (hmenu, IDM_OPEN_URL, FALSE, FALSE);
				else
					r_obj_dereference (url);

				menus_addblocklistupdate (hmenu);
			}

			if (listview_id == IDC_RULES_CUSTOM)
			{
				r_obj_movereference ((PVOID_PTR)&localized_string, r_obj_concatstrings (2, r_locale_getstring (IDS_CLONE), L"\u2026"));
				r_menu_additem (hmenu, IDM_CLONE, localized_string->buffer);

				r_obj_movereference ((PVOID_PTR)&localized_string, r_obj_concatstrings (2, r_locale_getstring (IDS_DELETE), L"\u2026"));
				r_menu_additem (hmenu, IDM_DELETE, localized_string->buffer);

				hash_code = (ULONG)listview_getitemcontext (hwnd, listview_id, lpnmlv->iItem);

				if (rulesfile_getruleinfobyid_isreadonly (hash_code))
					r_menu_enableitem (hmenu, IDM_DELETE, FALSE, FALSE);
			}

			r_menu_addseparator (hmenu);
			r_menu_additem (hmenu, IDM_CHECK, r_locale_getstring (IDS_CHECK));
			r_menu_additem (hmenu, IDM_UNCHECK, r_locale_getstring (IDS_UNCHECK));
			r_menu_addseparator (hmenu);

			r_obj_movereference ((PVOID_PTR)&localized_string, r_obj_createstring (r_locale_getstring (IDS_COPY)));

			r_menu_additem (hmenu, IDM_COPY, localized_string->buffer);

			column_text = r_listview_getcolumntext (hwnd, listview_id, lpnmlv->iSubItem);

			if (column_text)
			{
				r_obj_movereference ((PVOID_PTR)&localized_string, menus_getcellcaption (hwnd, listview_id, lpnmlv->iItem, lpnmlv->iSubItem, r_locale_getstring (IDS_COPY)));
				r_menu_additem (hmenu, IDM_COPY_VALUE, localized_string->buffer);

				searchservice_addmenu (hmenu, hwnd, listview_id, lpnmlv->iItem, lpnmlv->iSubItem);

				r_obj_dereference (column_text);
			}

			break;
		}

		case IDC_AUTORULES:
		{
			if (lpnmlv->iItem == INT_ERROR)
			{
				r_obj_movereference ((PVOID_PTR)&localized_string, r_obj_concatstrings (2, r_locale_getstring (IDS_ADD_APPRULE), L"\u2026"));
				r_menu_additem (hmenu, IDM_ADD_AUTORULE, localized_string->buffer);

				userrules_addmenu (hmenu);

				break;
			}

			r_obj_movereference ((PVOID_PTR)&localized_string, r_obj_concatstrings (2, r_locale_getstring (IDS_EDIT2), L"\u2026"));
			r_menu_additem_ex (hmenu, IDM_PROPERTIES, localized_string->buffer, MF_DEFAULT);

			r_obj_movereference ((PVOID_PTR)&localized_string, r_obj_concatstrings (2, r_locale_getstring (IDS_DELETE), L"\u2026"));
			r_menu_additem (hmenu, IDM_DELETE, localized_string->buffer);

			r_menu_addseparator (hmenu);
			r_menu_additem (hmenu, IDM_CHECK, r_locale_getstring (IDS_CHECK));
			r_menu_additem (hmenu, IDM_UNCHECK, r_locale_getstring (IDS_UNCHECK));
			r_menu_addseparator (hmenu);

			r_obj_movereference ((PVOID_PTR)&localized_string, r_obj_createstring (r_locale_getstring (IDS_COPY)));
			r_menu_additem (hmenu, IDM_COPY, localized_string->buffer);

			column_text = r_listview_getcolumntext (hwnd, listview_id, lpnmlv->iSubItem);

			if (column_text)
			{
				r_obj_movereference ((PVOID_PTR)&localized_string, menus_getcellcaption (hwnd, listview_id, lpnmlv->iItem, lpnmlv->iSubItem, r_locale_getstring (IDS_COPY)));
				r_menu_additem (hmenu, IDM_COPY_VALUE, localized_string->buffer);

				r_obj_dereference (column_text);
			}

			break;
		}

		case IDC_NETWORK:
		{
			r_obj_movereference ((PVOID_PTR)&localized_string, r_obj_createstring (r_locale_getstring (IDS_SHOWINLIST)));
			r_menu_additem_ex (hmenu, IDM_PROPERTIES, localized_string->buffer, MF_DEFAULT);

			r_obj_movereference ((PVOID_PTR)&localized_string, r_obj_concatstrings (2, r_locale_getstring (IDS_OPENRULESEDITOR), L"\u2026"));
			r_menu_additem (hmenu, IDM_OPENRULESEDITOR, localized_string->buffer);

			r_menu_addseparator (hmenu);

			r_obj_movereference ((PVOID_PTR)&localized_string, r_obj_createstring (r_locale_getstring (IDS_EXPLORE)));
			r_menu_additem (hmenu, IDM_EXPLORE, localized_string->buffer);

			r_menu_additem (hmenu, IDM_DELETE, r_locale_getstring (IDS_NETWORK_CLOSE));
			r_menu_addseparator (hmenu);

			// checked on a row of the group "Hidden": unchecking brings that app back (the command
			// toggles, commands_disable), the next entry all hidden apps at once
			r_menu_additem (hmenu, IDM_HIDEINCONNECTIONS, r_locale_getstring (IDS_HIDEINCONNECTIONS));
			r_menu_additem (hmenu, IDM_SHOWHIDDENCONNECTIONS, r_locale_getstring (IDS_SHOWHIDDENCONNECTIONS));

			{
				ITEM_STATUS status;

				rulesfile_getcount (&status);

				if (!status.apps_networkhidden_count)
					r_menu_enableitem (hmenu, IDM_SHOWHIDDENCONNECTIONS, FALSE, FALSE);
			}

			// the flag lives on an app of the list; one that is not in it yet is added by the
			// command (commands_disable), which needs its program file
			if (!rulesfile_isappfound (app_hash))
			{
				ptr_network = netmon_getitem ((ULONG)listview_getitemcontext (hwnd, listview_id, lpnmlv->iItem));

				if (!ptr_network || !ptr_network->app_hash || r_obj_isstringempty (ptr_network->path))
					r_menu_enableitem (hmenu, IDM_HIDEINCONNECTIONS, FALSE, FALSE);

				if (ptr_network)
					r_obj_dereference (ptr_network);
			}
			else if (netmon_isapphidden (app_hash))
			{
				r_menu_checkitem (hmenu, IDM_HIDEINCONNECTIONS, 0, MF_BYCOMMAND, TRUE);
			}

			r_menu_addseparator (hmenu);

			r_obj_movereference ((PVOID_PTR)&localized_string, r_obj_createstring (r_locale_getstring (IDS_COPY)));
			r_menu_additem (hmenu, IDM_COPY, localized_string->buffer);

			column_text = r_listview_getcolumntext (hwnd, listview_id, lpnmlv->iSubItem);

			if (column_text)
			{
				r_obj_movereference ((PVOID_PTR)&localized_string, menus_getcellcaption (hwnd, listview_id, lpnmlv->iItem, lpnmlv->iSubItem, r_locale_getstring (IDS_COPY)));
				r_menu_additem (hmenu, IDM_COPY_VALUE, localized_string->buffer);

				searchservice_addmenu (hmenu, hwnd, listview_id, lpnmlv->iItem, lpnmlv->iSubItem);

				r_obj_dereference (column_text);
			}

			hash_code = (ULONG)listview_getitemcontext (hwnd, listview_id, lpnmlv->iItem);

			ptr_network = netmon_getitem (hash_code);

			if (ptr_network)
			{
				if (ptr_network->af != AF_INET || ptr_network->state != MIB_TCP_STATE_ESTAB)
					r_menu_enableitem (hmenu, IDM_DELETE, FALSE, FALSE);

				r_obj_dereference (ptr_network);
			}

			break;
		}

		case IDC_LOG:
		{
			if (lpnmlv->iItem == INT_ERROR)
			{
				if (r_listview_getitemcount (hwnd, IDC_LOG))
				{
					menus_addlogclearlist (hmenu);
					r_menu_addseparator (hmenu);
				}

				r_menu_additem (hmenu, IDM_LOGUI_CHK, r_locale_getstring (IDS_LOGUI_MENU));
				r_menu_checkitem (hmenu, IDM_LOGUI_CHK, 0, MF_BYCOMMAND, r_config_getboolean (CFG_LOG_UI_ENABLED, FALSE, NULL));

				break;
			}

			r_obj_movereference ((PVOID_PTR)&localized_string, r_obj_createstring (r_locale_getstring (IDS_SHOWINLIST)));
			r_menu_additem_ex (hmenu, IDM_PROPERTIES, localized_string->buffer, MF_DEFAULT);

			r_obj_movereference ((PVOID_PTR)&localized_string, r_obj_concatstrings (2, r_locale_getstring (IDS_OPENRULESEDITOR), L"\u2026"));
			r_menu_additem (hmenu, IDM_OPENRULESEDITOR, localized_string->buffer);

			r_menu_addseparator (hmenu);

			r_obj_movereference ((PVOID_PTR)&localized_string, r_obj_createstring (r_locale_getstring (IDS_EXPLORE)));
			r_menu_additem (hmenu, IDM_EXPLORE, localized_string->buffer);

			menus_addlogclearlist (hmenu);

			r_menu_addseparator (hmenu);

			r_menu_additem (hmenu, IDM_EXCLUDEFROMLOG, r_locale_getstring (IDS_EXCLUDEFROMLOG));

			if (!rulesfile_isappfound (app_hash))
				r_menu_enableitem (hmenu, IDM_EXCLUDEFROMLOG, FALSE, FALSE);

			r_menu_addseparator (hmenu);

			r_obj_movereference ((PVOID_PTR)&localized_string, r_obj_createstring (r_locale_getstring (IDS_COPY)));
			r_menu_additem (hmenu, IDM_COPY, localized_string->buffer);

			column_text = r_listview_getcolumntext (hwnd, listview_id, lpnmlv->iSubItem);

			if (column_text)
			{
				r_obj_movereference ((PVOID_PTR)&localized_string, menus_getcellcaption (hwnd, listview_id, lpnmlv->iItem, lpnmlv->iSubItem, r_locale_getstring (IDS_COPY)));
				r_menu_additem (hmenu, IDM_COPY_VALUE, localized_string->buffer);

				searchservice_addmenu (hmenu, hwnd, listview_id, lpnmlv->iItem, lpnmlv->iSubItem);

				r_obj_dereference (column_text);
			}

			ptr_app = rulesfile_getappitem (app_hash);

			if (ptr_app)
			{
				r_menu_checkitem (hmenu, IDM_DISABLENOTIFICATIONS, 0, MF_BYCOMMAND, rulesfile_getappinfo_issilent (ptr_app));

				r_menu_checkitem (hmenu, IDM_EXCLUDEFROMLOG, 0, MF_BYCOMMAND, rulesfile_getappinfo_islogexcluded (ptr_app));

				r_menu_checkitem (hmenu, IDM_HIDEINCONNECTIONS, 0, MF_BYCOMMAND, rulesfile_getappinfo_isnetworkhidden (ptr_app));

				r_menu_checkitem (hmenu, IDM_NOTIFYONCONNECT, 0, MF_BYCOMMAND, rulesfile_getappinfo_isnotifyonconnect (ptr_app));

				if (ptr_app->type == DATA_APP_SERVICE)
					r_menu_enableitem (hmenu, IDM_NOTIFYONCONNECT, FALSE, FALSE);

				r_menu_checkitem (hmenu, IDM_LOCKDOWN_ALLOW, 0, MF_BYCOMMAND, rulesfile_getappinfo_islockdownallowed (ptr_app));

				r_menu_checkitem (hmenu, IDM_DISABLEREMOVAL, 0, MF_BYCOMMAND, rulesfile_getappinfo_isundeletable (ptr_app));
			}

			break;
		}
	}

	if (lpnmlv->iItem != INT_ERROR)
	{
		PR_STRING cell_text;

		cell_text = r_listview_getitemtext (hwnd, listview_id, lpnmlv->iItem, lpnmlv->iSubItem);

		if (r_obj_isstringempty (cell_text))
			r_menu_enableitem (hmenu, IDM_COPY_VALUE, FALSE, FALSE);

		if (cell_text)
			r_obj_dereference (cell_text);
	}

	// The command is sent below with the clicked column as lparam (IDM_COPY_VALUE reads it, the
	// IDX_SEARCHSERVICE entries use what searchservice_addmenu kept); the last argument of r_menu_popup
	// is the is_sendmessage flag, not the column.
	// Windows still delivers a WM_COMMAND of its own for the picked item while this menu is tracking,
	// despite TPM_RETURNCMD | TPM_NONOTIFY. The main window drops those while is_contextmenu_tracking
	// is set, so the command runs once, below, with the column.
	PR_ARRAY selection = r_obj_createarray (sizeof (ULONG_PTR), 8, NULL);
	INT selected = INT_ERROR;

	while ((selected = r_listview_getnextselected (hwnd, listview_id, selected)) != INT_ERROR)
	{
		ULONG_PTR id = listview_getitemcontext (hwnd, listview_id, selected);
		if (id)
			r_obj_addarrayitem (selection, &id, NULL);
	}

	shortcuts_applymenu (hmenu);
	is_contextmenu_tracking = TRUE;

	command_id = r_menu_popup (hmenu, hwnd, point, FALSE);

	is_contextmenu_tracking = FALSE;

	// the menu is closed, its handles go with it below
	menus_menutip_hide (hwnd);

	s_menutip_hmenu = NULL;

	if (command_id == IDM_OPENRULESEDITOR)
	{
		// only the context menu fills the new rule with the selected apps/connection, the
		// Edit menu always starts an empty one
		commands_openeditor (hwnd, TRUE);
	}
	else if (command_id == IDM_DISABLENOTIFICATIONS || command_id == IDM_EXCLUDEFROMLOG ||
		command_id == IDM_HIDEINCONNECTIONS || command_id == IDM_NOTIFYONCONNECT ||
		command_id == IDM_LOCKDOWN_ALLOW || command_id == IDM_DISABLEREMOVAL)
	{
		UINT state = GetMenuState (hmenu, command_id, MF_BYCOMMAND);

		if (state != (UINT)-1)
			commands_disable (hwnd, command_id, !(state & MF_CHECKED), selection, listview_id);
	}
	else if (command_id)
	{
		r_ctrl_sendcommand (hwnd, command_id, (LPARAM)lpnmlv->iSubItem);
	}

	r_obj_dereference (selection);

	if (localized_string)
		r_obj_dereference (localized_string);

	if (ptr_app)
		r_obj_dereference (ptr_app);

	// hsubmenu_rules/hsubmenu_timers are attached to hmenu via r_menu_addsubmenu()
	// (MIIM_SUBMENU), so DestroyMenu(hmenu) destroys them as well; destroying them
	// separately would free the same handles twice.
	DestroyMenu (hmenu);
}

BOOLEAN menus_groupcontextmenu (
	_In_ HWND hwnd,
	_In_ HWND hlistview,
	_In_ LPARAM lparam
)
{
	NMITEMACTIVATE nmlv = {0};
	WCHAR class_name[64];
	POINT point;
	INT listview_id;
	INT item_count;
	INT group_id;
	INT first_id = INT_ERROR;

	if (!hlistview || GetParent (hlistview) != hwnd)
		return FALSE;

	if (!GetClassNameW (hlistview, class_name, RTL_NUMBER_OF (class_name)) || _wcsicmp (class_name, WC_LISTVIEWW) != 0)
		return FALSE;

	listview_id = GetDlgCtrlID (hlistview);

	// the keyboard (lparam -1): the menu of the selected row below its label, no cell
	if (GET_X_LPARAM (lparam) == -1 && GET_Y_LPARAM (lparam) == -1)
	{
		nmlv.hdr.hwndFrom = hlistview;
		nmlv.hdr.idFrom = (UINT_PTR)listview_id;
		nmlv.hdr.code = NM_RCLICK;
		nmlv.iItem = r_listview_getkeyboardmenuitem (hlistview, &point);
		nmlv.iSubItem = INT_ERROR;

		menus_contextmenu (hwnd, &nmlv, &point);

		return TRUE;
	}

	point.x = GET_X_LPARAM (lparam);
	point.y = GET_Y_LPARAM (lparam);

	if (!ScreenToClient (hlistview, &point))
		return FALSE;

	group_id = r_listview_getgroupatheader (hlistview, &point);

	if (group_id == INT_ERROR)
		return FALSE;

	// the commands go to the list with the focus ("Separate" of "Custom")
	if (GetFocus () != hlistview)
		SetFocus (hlistview);

	r_listview_setitemstate (hwnd, listview_id, INT_ERROR, 0, LVIS_SELECTED | LVIS_FOCUSED);

	item_count = r_listview_getitemcount (hwnd, listview_id);

	for (INT i = 0; i < item_count; i++)
	{
		if (r_listview_getitemgroup (hwnd, listview_id, i) != group_id)
			continue;

		if (first_id == INT_ERROR)
			first_id = i;

		r_listview_setitemstate (hwnd, listview_id, i, LVIS_SELECTED, LVIS_SELECTED);
	}

	if (first_id == INT_ERROR)
		return TRUE;

	r_listview_setitemstate (hwnd, listview_id, first_id, LVIS_FOCUSED, LVIS_FOCUSED);

	nmlv.hdr.hwndFrom = hlistview;
	nmlv.hdr.idFrom = (UINT_PTR)listview_id;
	nmlv.hdr.code = NM_RCLICK;
	nmlv.iItem = first_id;
	nmlv.iSubItem = INT_ERROR;
	nmlv.ptAction = point;

	menus_contextmenu (hwnd, &nmlv, NULL);

	return TRUE;
}

// the list the open column menu was built for, 0 while none is open; in "Separate" the clicked
// header can belong to a list other than the one with the focus
static INT s_columns_listview_id = 0;

INT menus_getcolumnslistview ()
{
	return s_columns_listview_id;
}

VOID menus_contextmenu_columns (
	_In_ HWND hwnd,
	_In_ LPNMHDR nmlp
)
{
	PR_STRING column_text;
	HWND hlistview;
	HMENU hmenu;
	PINT order;
	INT listview_id, column_count, column_index, placeholder_column;

	hlistview = GetParent (nmlp->hwndFrom);

	if (!hlistview)
		return;

	listview_id = GetDlgCtrlID (hlistview);

	if (!(listview_id >= IDC_APPS_PROGRAM && listview_id <= IDC_LOG) && listview_id != IDC_APPS_TRUSTED && listview_id != IDC_AUTORULES)
		return;

	hmenu = CreatePopupMenu ();

	if (!hmenu)
		return;

	column_count = r_listview_getcolumncount (hwnd, listview_id);

	// list the columns in their arranged left-to-right order, not by logical index, so the
	// menu matches the screen; a hidden column is listed at the slot it was hidden from and
	// comes back to, not behind the visible ones where the header keeps it
	// (listview_getuserorder)
	order = (PINT)r_mem_allocate (sizeof (INT) * (SIZE_T)column_count);

	listview_getuserorder (hwnd, listview_id, column_count, order);

	placeholder_column = listview_getplaceholdercolumn (listview_id);

	for (INT i = 0; i < column_count; i++)
	{
		column_index = order[i];

		// the placeholder's header is empty, its menu entry has a name of its own; shown, it
		// is listed where it sits on screen, hidden it is listed last (below)
		if (column_index == placeholder_column)
		{
			if (!listview_iscolumnhidden (hwnd, listview_id, placeholder_column))
			{
				r_menu_additem (hmenu, IDX_COLUMN + placeholder_column, r_locale_getstring (IDS_COLUMN_PLACEHOLDER));
				r_menu_checkitem (hmenu, IDX_COLUMN + placeholder_column, 0, MF_BYCOMMAND, TRUE);
			}

			continue;
		}

		if (listview_iscolumnunused (listview_id, column_index))
			continue;

		column_text = r_listview_getcolumntext (hwnd, listview_id, column_index);

		if (column_text)
		{
			r_menu_additem (hmenu, IDX_COLUMN + column_index, column_text->buffer);
			r_menu_checkitem (hmenu, IDX_COLUMN + column_index, 0, MF_BYCOMMAND, !listview_iscolumnhidden (hwnd, listview_id, column_index));

			r_obj_dereference (column_text);
		}

	}

	r_mem_free (order);

	if (placeholder_column != INT_ERROR && placeholder_column < column_count && listview_iscolumnhidden (hwnd, listview_id, placeholder_column))
	{
		r_menu_addseparator (hmenu);

		r_menu_additem (hmenu, IDX_COLUMN + placeholder_column, r_locale_getstring (IDS_COLUMN_PLACEHOLDER));
		r_menu_checkitem (hmenu, IDX_COLUMN + placeholder_column, 0, MF_BYCOMMAND, FALSE);
	}

	// r_menu_popup sends the WM_COMMAND of the clicked item before it returns, so the command
	// finds the list here (menus_getcolumnslistview)
	s_columns_listview_id = listview_id;

	r_menu_popup (hmenu, hwnd, NULL, TRUE);

	s_columns_listview_id = 0;

	DestroyMenu (hmenu);
}

static VOID menus_settrayimage (
	_In_ HMENU hmenu,
	_In_ UINT item,
	_In_ BOOL is_byposition,
	_In_opt_ HBITMAP hbitmap
)
{
	MENUITEMINFOW mii = {0};

	if (!hbitmap)
		return;

	mii.cbSize = sizeof (mii);
	mii.fMask = MIIM_BITMAP;
	mii.hbmpItem = hbitmap;

	SetMenuItemInfoW (hmenu, item, is_byposition, &mii);
}

// hmenu is the popup or a menu above it, the entries go by command id
static VOID menus_preparelogmenu (
	_In_ HMENU hmenu
)
{
	BOOLEAN is_log;
	BOOLEAN is_logexists;
	BOOLEAN is_logcontent;

	is_log = r_config_getboolean (CFG_LOG_ENABLED, FALSE, NULL);

	logfile_updatefilestate (&is_logexists, &is_logcontent);

	menus_settrayimage (hmenu, IDM_TRAY_LOGSHOW, FALSE, config.hbmp_tray[is_logexists ? TRAY_IMAGE_LOGSHOW : TRAY_IMAGE_LOGSHOW_OFF]);
	menus_settrayimage (hmenu, IDM_TRAY_LOGCLEAR, FALSE, config.hbmp_tray[is_logcontent ? TRAY_IMAGE_LOGCLEAR : TRAY_IMAGE_LOGCLEAR_OFF]);

	r_menu_setitemtext (hmenu, IDM_TRAY_ENABLELOG_CHK, FALSE, r_locale_getstring (IDS_ENABLELOG_CHK));
	r_menu_setitemtext (hmenu, IDM_TRAY_LOGSHOW, FALSE, r_locale_getstring (IDS_FILELOGSHOW));
	r_menu_setitemtextformat (hmenu, IDM_TRAY_LOGCLEAR, FALSE, L"%s\u2026", r_locale_getstring (IDS_FILELOGCLEAR));

	r_menu_checkitem (hmenu, IDM_TRAY_ENABLELOG_CHK, 0, MF_BYCOMMAND, is_log);

	EnableMenuItem (hmenu, IDM_TRAY_LOGSHOW, MF_BYCOMMAND | (is_logexists ? MF_ENABLED : MF_GRAYED));
	EnableMenuItem (hmenu, IDM_TRAY_LOGCLEAR, MF_BYCOMMAND | (is_logcontent ? MF_ENABLED : MF_GRAYED));
}

static VOID menus_preparenotifymenu (
	_In_ HMENU hmenu
)
{
	UINT check_id;
	BOOLEAN is_enabled;

	is_enabled = r_config_getboolean (CFG_NOTIFICATIONS_ENABLED, TRUE, NULL);

	if (!is_enabled)
	{
		check_id = IDM_NOTIFY_OFF;
	}
	else if (r_config_getboolean (CFG_NOTIFICATIONS_FULLSCREEN_SILENT_MODE, FALSE, NULL))
	{
		check_id = IDM_NOTIFY_FULLSCREENOFF;
	}
	else
	{
		check_id = IDM_NOTIFY_ON;
	}

	r_menu_setitemtext (hmenu, IDM_NOTIFY_ON, FALSE, r_locale_getstring (IDS_NOTIFY_ON));
	r_menu_setitemtext (hmenu, IDM_NOTIFY_FULLSCREENOFF, FALSE, r_locale_getstring (IDS_NOTIFY_FULLSCREENOFF));
	r_menu_setitemtext (hmenu, IDM_NOTIFY_OFF, FALSE, r_locale_getstring (IDS_NOTIFY_OFF));
	r_menu_setitemtext (hmenu, IDM_TRAY_ENABLENOTIFICATIONSSOUND_CHK, FALSE, r_locale_getstring (IDS_NOTIFICATIONSOUND_CHK));

	CheckMenuRadioItem (hmenu, IDM_NOTIFY_ON, IDM_NOTIFY_OFF, check_id, MF_BYCOMMAND);

	r_menu_checkitem (hmenu, IDM_TRAY_ENABLENOTIFICATIONSSOUND_CHK, 0, MF_BYCOMMAND, r_config_getboolean (CFG_NOTIFICATIONS_SOUND, TRUE, NULL));

	if (!is_enabled)
		r_menu_enableitem (hmenu, IDM_TRAY_ENABLENOTIFICATIONSSOUND_CHK, FALSE, FALSE);
}

static VOID menus_toolbarmenu (
	_In_ HWND hwnd,
	_In_ UINT command_id,
	_In_ INT popup_id,
	_In_ VOID (*prepare) (HMENU)
)
{
	HMENU hmenu, hsubmenu;
	RECT rect = {0};
	POINT point = {0};
	PPOINT ppoint = NULL;

	hmenu = LoadMenuW (r_sys_getimagebase (), MAKEINTRESOURCE (IDM_TRAY));

	if (!hmenu)
		return;

	hsubmenu = GetSubMenu (GetSubMenu (hmenu, 0), popup_id);

	if (hsubmenu)
	{
		prepare (hsubmenu);

		shortcuts_applymenu (hsubmenu);

		// under the face, not the item: with "Grouped" the face sits in the middle of a wider item
		if (config.htoolbar && (theme_gettoolbarface (config.htoolbar, command_id, &rect) || SendMessageW (config.htoolbar, TB_GETRECT, command_id, (LPARAM)&rect)))
		{
			MapWindowPoints (config.htoolbar, HWND_DESKTOP, (LPPOINT)&rect, 2);

			point.x = rect.left;
			point.y = rect.bottom;

			ppoint = &point;
		}

		theme_settoolbarsplit (command_id, TRUE);

		toolbar_beginmenu ();

		r_menu_popup (hsubmenu, hwnd, ppoint, 0);

		toolbar_endmenu (command_id);

		theme_settoolbarsplit (command_id, FALSE);
	}

	DestroyMenu (hmenu);
}

VOID menus_filelogmenu (
	_In_ HWND hwnd
)
{
	menus_toolbarmenu (hwnd, IDM_FILELOG_MENU, LOGGING_ID, &menus_preparelogmenu);
}

VOID menus_notifymenu (
	_In_ HWND hwnd
)
{
	menus_toolbarmenu (hwnd, IDM_ENABLENOTIFICATIONS_CHK, NOTIFICATIONS_ID, &menus_preparenotifymenu);
}

VOID menus_toolbarrowmenu (
	_In_ HWND hwnd,
	_In_ HWND htoolbar,
	_In_ PPOINT point
)
{
	HMENU hmenu;
	INT command_id;

	hmenu = CreatePopupMenu ();

	if (!hmenu)
		return;

	r_menu_additem (hmenu, IDM_TABPOSITION_TOP, r_locale_getstring (IDS_TABPOSITION_TOP));
	r_menu_additem (hmenu, IDM_TABPOSITION_SIDE, r_locale_getstring (IDS_TABPOSITION_SIDE));
	r_menu_addseparator (hmenu);
	r_menu_additem (hmenu, IDM_SHOWSEARCHBAR_CHK, r_locale_getstring (IDS_SHOWSEARCHBAR_CHK));

	tabs_checkviewmenu (hmenu);
	r_menu_checkitem (hmenu, IDM_SHOWSEARCHBAR_CHK, 0, MF_BYCOMMAND, r_config_getboolean (CFG_SHOW_SEARCH_BAR, TRUE, NULL));

	shortcuts_applymenu (hmenu);

	is_contextmenu_tracking = TRUE;

	command_id = r_menu_popup (hmenu, htoolbar, point, FALSE);

	is_contextmenu_tracking = FALSE;

	DestroyMenu (hmenu);

	if (command_id)
		r_ctrl_sendcommand (hwnd, command_id, 0);
}

VOID menus_traycontextmenu (
	_In_ HWND hwnd
)
{
	NOTIFYICONIDENTIFIER icon = {0};
	NOTIFYICONDATA nid;
	POINT point;
	RECT rect;
	INT command_id;
	MENUITEMINFOW mii = {0};
	ENUM_INSTALL_TYPE install_type;
	HMENU hmenu, hsubmenu;
	PR_STRING subtitle;
	WCHAR keys[64];
	UINT position = 1;
	BOOLEAN is_notifications;
	BOOLEAN is_log;

	hmenu = LoadMenuW (r_sys_getimagebase (), MAKEINTRESOURCE (IDM_TRAY));

	if (!hmenu)
		return;

	hsubmenu = GetSubMenu (hmenu, 0);

	if (!hsubmenu)
	{
		DestroyMenu (hmenu);

		return;
	}

	install_type = wfp_getinstalltype ();

	menus_settrayimage (hsubmenu, IDM_TRAY_START, FALSE, toolbar_getstatebitmap (install_type));

	is_notifications = r_config_getboolean (CFG_NOTIFICATIONS_ENABLED, TRUE, NULL);
	is_log = r_config_getboolean (CFG_LOG_ENABLED, FALSE, NULL);

	// the images; the popups have no command id and go by position (LOCKDOWN_ID..ERRLOG_ID in
	// core/model.h, kept in sync with res/resource.rc), so they are set before the error log entry may go
	menus_settrayimage (hsubmenu, LOCKDOWN_ID, TRUE, lockdown_getbitmap (lockdown_getmode ()));
	menus_settrayimage (hsubmenu, NOTIFICATIONS_ID, TRUE, config.hbmp_tray[is_notifications ? TRAY_IMAGE_NOTIFICATIONS : TRAY_IMAGE_NOTIFICATIONS_OFF]);
	menus_settrayimage (hsubmenu, LOGGING_ID, TRUE, config.hbmp_tray[is_log ? TRAY_IMAGE_FILELOG_ON : TRAY_IMAGE_FILELOG_OFF]);
	menus_settrayimage (hsubmenu, ERRLOG_ID, TRUE, config.hbmp_tray[TRAY_IMAGE_ERRLOG]);
	menus_settrayimage (hsubmenu, IDM_TRAY_SHOW, FALSE, config.hbmp_tray[TRAY_IMAGE_SHOW]);
	menus_settrayimage (hsubmenu, IDM_TRAY_OPTIONS, FALSE, config.hbmp_tray[TRAY_IMAGE_OPTIONS]);
	menus_settrayimage (hsubmenu, IDM_TRAY_EXIT, FALSE, config.hbmp_tray[TRAY_IMAGE_EXIT]);

	menus_preparenotifymenu (GetSubMenu (hsubmenu, NOTIFICATIONS_ID));
	menus_preparelogmenu (GetSubMenu (hsubmenu, LOGGING_ID));

	r_menu_setitemtext (hsubmenu, IDM_TRAY_SHOW, FALSE, r_locale_getstring (IDS_TRAY_SHOW));
	if (shortcuts_gettext (IDM_TRAY_START, keys, RTL_NUMBER_OF (keys)))
	{
		r_menu_setitemtextformat (hsubmenu, IDM_TRAY_START, FALSE, L"%s\u2026\t%s", toolbar_getstateaction (install_type), keys);
	}
	else
	{
		r_menu_setitemtextformat (hsubmenu, IDM_TRAY_START, FALSE, L"%s\u2026", toolbar_getstateaction (install_type));
	}
	r_menu_setitemtext (hsubmenu, LOCKDOWN_ID, TRUE, r_locale_getstring (IDS_LOCKDOWN));
	r_menu_setitemtext (hsubmenu, NOTIFICATIONS_ID, TRUE, r_locale_getstring (IDS_TITLE_NOTIFICATIONS));
	r_menu_setitemtext (hsubmenu, LOGGING_ID, TRUE, r_locale_getstring (IDS_TITLE_LOGGING));
	r_menu_setitemtext (hsubmenu, ERRLOG_ID, TRUE, r_locale_getstring (IDS_TRAY_LOGERR));

	lockdown_preparemenu (GetSubMenu (hsubmenu, LOCKDOWN_ID));

	{
		PR_STRING errorlog_path;

		errorlog_path = r_app_getlogpath ();

		if (errorlog_path && r_fs_exists (&errorlog_path->sr))
		{
			r_menu_setitemtext (hsubmenu, IDM_TRAY_LOGSHOW_ERR, FALSE, r_locale_getstring (IDS_LOGSHOW));
			r_menu_setitemtextformat (hsubmenu, IDM_TRAY_LOGCLEAR_ERR, FALSE, L"%s\u2026", r_locale_getstring (IDS_LOGCLEAR));
		}
		else
		{
			DeleteMenu (hsubmenu, ERRLOG_ID, MF_BYPOSITION);
		}

		if (errorlog_path)
			r_obj_dereference (errorlog_path);
	}

	r_menu_setitemtextformat (hsubmenu, IDM_TRAY_OPTIONS, FALSE, L"%s\u2026", r_locale_getstring (IDS_OPTIONS));
	r_menu_setitemtext (hsubmenu, IDM_TRAY_EXIT, FALSE, r_locale_getstring (IDS_EXIT));

	if (wfp_isfiltersapplying ())
		r_menu_enableitem (hsubmenu, IDM_TRAY_START, FALSE, FALSE);

	// Plain grayed entries, no owner draw: a menu with an MFT_OWNERDRAW or MFT_BITMAP entry loses the
	// theme of Windows and is drawn light and classic, also in dark mode. Inserted last, the popups
	// above go by position (LOCKDOWN_ID..ERRLOG_ID)
	r_menu_setitemtext (hsubmenu, IDM_TRAY_STATUS, FALSE, r_locale_getstring ((install_type != INSTALL_DISABLED) ? IDS_TOOLBAR_FILTERS_ON : IDS_TOOLBAR_FILTERS_OFF));

	mii.cbSize = sizeof (mii);
	mii.fMask = MIIM_STATE | MIIM_BITMAP;
	mii.fState = MFS_DISABLED | MFS_DEFAULT;
	mii.hbmpItem = (install_type != INSTALL_DISABLED) ? config.hbmp_enable : config.hbmp_disable;

	// Windows grays the image of the disabled line; in the dark menu only a white one stays visible
	if (r_theme_isenabled () && imagelists_getshieldlight (install_type != INSTALL_DISABLED))
		mii.hbmpItem = imagelists_getshieldlight (install_type != INSTALL_DISABLED);

	SetMenuItemInfoW (hsubmenu, IDM_TRAY_STATUS, FALSE, &mii);

	subtitle = lockdown_getstatetext (lockdown_getmode ());

	if (subtitle)
	{
		RtlZeroMemory (&mii, sizeof (mii));

		mii.cbSize = sizeof (mii);
		mii.fMask = MIIM_FTYPE | MIIM_STATE | MIIM_STRING;
		mii.fType = MFT_STRING;
		mii.fState = MFS_DISABLED;
		mii.dwTypeData = subtitle->buffer;

		InsertMenuItemW (hsubmenu, position++, TRUE, &mii);

		r_obj_dereference (subtitle);
	}

	RtlZeroMemory (&mii, sizeof (mii));

	mii.cbSize = sizeof (mii);
	mii.fMask = MIIM_FTYPE;
	mii.fType = MFT_SEPARATOR;

	InsertMenuItemW (hsubmenu, position, TRUE, &mii);

	SetForegroundWindow (hwnd); // required, otherwise the tray menu does not close when clicking elsewhere

	icon.cbSize = sizeof (icon);
	icon.hWnd = hwnd;
	icon.guidItem = GUID_TrayIcon;

	if (!GetCursorPos (&point))
		point.x = point.y = 0;

	if (SUCCEEDED (Shell_NotifyIconGetRect (&icon, &rect)) && !PtInRect (&rect, point))
	{
		point.x = rect.left;
		point.y = rect.top;
	}

	command_id = r_menu_popup (hsubmenu, hwnd, &point, 0);

	if (IsWindow (hwnd))
	{
		PostMessageW (hwnd, WM_NULL, 0, 0);

		if (!command_id && GetForegroundWindow () == hwnd)
		{
			r_tray_initialize (&nid, hwnd, &GUID_TrayIcon, 0);
			Shell_NotifyIconW (NIM_SETFOCUS, &nid);
		}
	}

	DestroyMenu (hmenu);
}
