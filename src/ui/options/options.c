// Copyright (c) 2027 Bolle - https://github.com/Bolle1987
// simplewall: Copyright (c) 2016-2026 Henry++

#include "lib/routine.h"
#include "ui/options/options.h"
#include "res/resource.h"
#include "app/app_frame.h"
#include "app/crash.h"
#include "app/messages.h"
#include "core/blocklist.h"
#include "core/config_keys.h"
#include "core/datalocation.h"
#include "core/logfile.h"
#include "core/model.h"
#include "core/rulesfile.h"
#include "core/state.h"
#include "wfp/netevents.h"
#include "wfp/wfp.h"
#include "ui/config.h"
#include "ui/ctrlhelpers.h"
#include "ui/editor/editor.h"
#include "ui/listview.h"
#include "ui/listview_text.h"
#include "ui/logview.h"
#include "ui/mainwnd.h"
#include "ui/options/options_blocklist.h"
#include "ui/options/options_frame.h"
#include "ui/options/options_general.h"
#include "ui/options/options_interface.h"
#include "ui/options/options_logging.h"
#include "ui/options/options_notifications.h"
#include "ui/options/options_protocols.h"
#include "ui/options/options_rules.h"
#include "ui/options/options_scroll.h"
#include "ui/options/options_search.h"
#include "ui/options/options_security.h"
#include "ui/searchservice.h"
#include "ui/shortcuts.h"
#include "ui/tabs.h"
#include "ui/theme/theme.h"
#include "ui/toolbar.h"
#include "ui/userrules.h"
#include "ui/updates.h"

VOID options_updateappmonitor (
	_In_ HWND hwnd
)
{
	BOOLEAN is_hashesenabled;
	BOOLEAN is_monitorenabled;

	is_hashesenabled = r_config_getboolean (CFG_HASHES_ENABLED, FALSE, NULL);
	is_monitorenabled = is_hashesenabled && r_config_getboolean (CFG_ENABLE_APP_MONITOR, FALSE, NULL);

	r_ctrl_enable (hwnd, IDC_USEAPPMONITOR_CHK, is_hashesenabled);
	r_ctrl_enable (hwnd, IDC_APPMONITORACTION_HINT, is_monitorenabled);
	r_ctrl_enable (hwnd, IDC_APPMONITORACTION, is_monitorenabled);
}

OPTIONS_LISTSORT blocklist_sort = {NULL, IDC_BLOCKLISTSOURCES, LV_COLUMN_BLOCKLISTSOURCES_COUNT, LV_COLUMN_BLOCKLISTSOURCES_NAME, -1, FALSE};
OPTIONS_LISTSORT searchservices_sort = {NULL, IDC_SEARCHSERVICES, -1, -1, -1, FALSE};

static INT CALLBACK options_listsort_compare (
	_In_ LPARAM lparam1,
	_In_ LPARAM lparam2,
	_In_ LPARAM lparam
)
{
	POPTIONS_LISTSORT sort = (POPTIONS_LISTSORT)lparam;
	PR_STRING text1;
	PR_STRING text2;
	LPARAM index1;
	LPARAM index2;
	LONG number1;
	LONG number2;
	INT column;
	INT result = 0;

	column = (sort->column >= 0) ? sort->column : sort->default_column;

	// LVM_SORTITEMSEX hands over the row positions
	if (column >= 0)
	{
		text1 = r_listview_getitemtext (sort->hwnd, sort->listview_id, (INT)lparam1, column);
		text2 = r_listview_getitemtext (sort->hwnd, sort->listview_id, (INT)lparam2, column);

		if (column == sort->numeric_column)
		{
			// "123 (truncated: 5)": the leading number counts
			number1 = text1 ? wcstol (text1->buffer, NULL, 10) : 0;
			number2 = text2 ? wcstol (text2->buffer, NULL, 10) : 0;

			result = (number1 < number2) ? -1 : ((number1 > number2) ? 1 : 0);
		}
		else
		{
			result = r_str_compare_logical (text1 ? text1->buffer : L"", text2 ? text2->buffer : L"");
		}

		if (text1)
			r_obj_dereference (text1);

		if (text2)
			r_obj_dereference (text2);

		if (sort->is_descend)
			result = -result;
	}

	// equal rows keep the stored order in either direction
	if (!result)
	{
		index1 = r_listview_getitemlparam (sort->hwnd, sort->listview_id, (INT)lparam1);
		index2 = r_listview_getitemlparam (sort->hwnd, sort->listview_id, (INT)lparam2);

		result = (index1 < index2) ? -1 : ((index1 > index2) ? 1 : 0);
	}

	return result;
}

VOID options_listsort_apply (
	_In_ HWND hwnd,
	_Inout_ POPTIONS_LISTSORT sort
)
{
	INT column_count;

	sort->hwnd = hwnd;

	r_wnd_sendmessage (hwnd, sort->listview_id, LVM_SORTITEMSEX, (WPARAM)sort, (LPARAM)&options_listsort_compare);

	column_count = r_listview_getcolumncount (hwnd, sort->listview_id);

	for (INT i = 0; i < column_count; i++)
		r_listview_setcolumnsortindex (hwnd, sort->listview_id, i, (i == sort->column) ? (sort->is_descend ? -1 : 1) : 0);
}

static VOID options_listsort_onclick (
	_In_ HWND hwnd,
	_Inout_ POPTIONS_LISTSORT sort,
	_In_ INT column
)
{
	sort->is_descend = (column == sort->column) ? !sort->is_descend : FALSE;
	sort->column = column;

	options_listsort_apply (hwnd, sort);
}

VOID options_open (
	_In_opt_ HWND hparent,
	_In_opt_ LONG dlg_id
)
{
	if (!options_frame_getwindow ())
	{
		blocklist_sort.column = -1;
		blocklist_sort.is_descend = FALSE;

		searchservices_sort.column = -1;
		searchservices_sort.is_descend = FALSE;

		protocols_sort_column = -1;
		protocols_sort_descend = FALSE;
	}

	options_frame_createwindow (hparent, &options_dlgproc, dlg_id);
}

typedef struct _STARTTAB_ENTRY
{
	INT listview_id;
	LPCWSTR name;
	LPWSTR long_id;
} STARTTAB_ENTRY, *PSTARTTAB_ENTRY;

static CONST STARTTAB_ENTRY s_starttab_list[] = {
	{IDC_APPS_PROGRAM, L"apps", IDS_TAB_APPS_LONG},
	{IDC_APPS_UWP, L"uwp", IDS_TAB_PACKAGES_LONG},
	{IDC_APPS_SERVICE, L"services", IDS_TAB_SERVICES_LONG},
	{IDC_APPS_TRUSTED, L"trusted", IDS_TAB_TRUSTED_LONG},
	{IDC_RULES_SYSTEM, L"system", IDS_TAB_SYSTEMRULES_LONG},
	{IDC_RULES_CUSTOM, L"user", IDS_TAB_USERRULES_LONG},
	{IDC_RULES_BLOCKLIST, L"blocklist", IDS_TAB_BLOCKLIST_LONG},
	{IDC_LOG, L"log", IDS_TAB_LOG_LONG},
	{IDC_NETWORK, L"network", IDS_TAB_NETWORK_LONG},
};

static ULONG_PTR options_starttab_getindex ()
{
	PR_STRING string;
	ULONG_PTR index = 0;

	string = r_config_getstring (CFG_START_TAB, s_starttab_list[0].name, NULL);

	if (!string)
		return 0;

	for (ULONG_PTR i = 0; i < RTL_NUMBER_OF (s_starttab_list); i++)
	{
		if (r_str_isequal2 (&string->sr, (LPWSTR)s_starttab_list[i].name, TRUE))
		{
			index = i;
			break;
		}
	}

	r_obj_dereference (string);

	return index;
}

// tabs_settabid falls back to the first tab when this one is not in the strip
INT options_starttab_getlistview ()
{
	return s_starttab_list[options_starttab_getindex ()].listview_id;
}

VOID options_fillstarttab (
	_In_ HWND hwnd
)
{
	r_wnd_sendmessage (hwnd, IDC_STARTTAB, CB_RESETCONTENT, 0, 0);

	for (ULONG_PTR i = 0; i < RTL_NUMBER_OF (s_starttab_list); i++)
		r_combobox_insertitem (hwnd, IDC_STARTTAB, (INT)i, r_locale_getstring (s_starttab_list[i].long_id), (LPARAM)i);

	r_combobox_setcurrentitem (hwnd, IDC_STARTTAB, (INT)options_starttab_getindex ());
}

static VOID options_applyviewoption (
	_In_ HWND hmain,
	_In_ HWND hwnd,
	_In_ INT ctrl_id
)
{
	LPCWSTR key_name;
	INT command_id;
	BOOLEAN default_value;
	BOOLEAN is_inverted = FALSE;
	BOOLEAN value;

	switch (ctrl_id)
	{
		case IDC_SHOWSEARCHBAR_CHK:
		{
			command_id = IDM_SHOWSEARCHBAR_CHK;
			key_name = CFG_SHOW_SEARCH_BAR;
			default_value = TRUE;
			break;
		}

		case IDC_HIDELOOPBACKCONNECTIONS_CHK:
		{
			command_id = IDM_HIDELOOPBACKCONNECTIONS_CHK;
			key_name = CFG_HIDE_LOOPBACK_CONNECTIONS;
			default_value = FALSE;
			break;
		}

		default:
		{
			return;
		}
	}

	// the menu commands toggle, so only send one when the box and the stored value differ
	value = r_config_getboolean (key_name, default_value, NULL);

	if (r_ctrl_isbuttonchecked (hwnd, ctrl_id) != (is_inverted ? !value : value))
		r_ctrl_sendcommand (hmain, command_id, 0);

	value = r_config_getboolean (key_name, default_value, NULL);

	r_ctrl_checkbutton (hwnd, ctrl_id, is_inverted ? !value : value);
}

// emptied first: "Reset all" and a language change run this again
VOID options_fillappmonitoraction (
	_In_ HWND hwnd
)
{
	r_wnd_sendmessage (hwnd, IDC_APPMONITORACTION, CB_RESETCONTENT, 0, 0);

	r_combobox_insertitem (hwnd, IDC_APPMONITORACTION, 0, r_locale_getstring (IDS_APPMONITORACTION_REVOKE), (LPARAM)TRUE);
	r_combobox_insertitem (hwnd, IDC_APPMONITORACTION, 1, r_locale_getstring (IDS_APPMONITORACTION_REPORT), (LPARAM)FALSE);

	r_combobox_setcurrentitembylparam (hwnd, IDC_APPMONITORACTION, (LPARAM)r_config_getboolean (CFG_APP_MONITOR_REVOKE_ON_CHANGE, TRUE, NULL));

	options_updateappmonitor (hwnd);
}

VOID options_localizepage (
	_In_ HWND hwnd,
	_In_ INT dialog_id
);

// the three questions before a log is cleared have their own "Do not ask again" keys; the one
// box in the options stands for all of them and is ticked while all three still ask
static LPCWSTR s_confirm_logclear_keys[] = {
	CFG_CONFIRM_LOG_CLEAR,
	CFG_CONFIRM_LOG_CLEAR_ALL,
	CFG_CONFIRM_LOG_ERR_CLEAR,
};

BOOLEAN options_getconfirmlogclear ()
{
	for (ULONG_PTR i = 0; i < RTL_NUMBER_OF (s_confirm_logclear_keys); i++)
	{
		if (!r_config_getboolean (s_confirm_logclear_keys[i], TRUE, NULL))
			return FALSE;
	}

	return TRUE;
}

static VOID options_initpage (
	_In_ HWND hwnd,
	_In_ INT dialog_id
)
{
	switch (dialog_id)
	{
		case IDD_OPTIONS_GENERAL:
		{
			options_general_init (hwnd);
			break;
		}

		case IDD_OPTIONS_RULES:
		{
			options_rules_init (hwnd);
			break;
		}

		case IDD_OPTIONS_PROTOCOLS:
		{
			options_protocols_init (hwnd);
			break;
		}

		case IDD_OPTIONS_BLOCKLIST_SOURCES:
		{
			options_blocklist_init (hwnd);
			break;
		}

		case IDD_OPTIONS_INTERFACE:
		{
			options_interface_init (hwnd);
			options_interface_inithighlighting (hwnd);

			break;
		}

		case IDD_OPTIONS_NOTIFICATIONS:
		{
			options_notifications_init (hwnd);
			break;
		}

		case IDD_OPTIONS_LOGGING:
		{
			options_logging_init (hwnd);
			break;
		}

		case IDD_OPTIONS_SEARCH:
		{
			options_search_init (hwnd);
			break;
		}

		case IDD_OPTIONS_SECURITY:
		{
			options_security_init (hwnd);
			break;
		}

		case IDD_OPTIONS_SHORTCUTS:
		{
			shortcuts_page_init (hwnd);
			break;
		}
	}
}

// group titles shared by several pages: every page gets all of them, a page without the
// control ignores the call
static VOID options_localizetitles (
	_In_ HWND hwnd
)
{
	r_ctrl_setstring (hwnd, IDC_TITLE_GENERAL, r_locale_getstring (IDS_TITLE_GENERAL));
	r_ctrl_setstring (hwnd, IDC_TITLE_STARTUPFILTER, r_locale_getstring (IDS_TITLE_CLEANUP));
	r_ctrl_setstring (hwnd, IDC_TITLE_WINDOW, r_locale_getstring (IDS_TITLE_WINDOW));
	r_ctrl_setstring (hwnd, IDC_TITLE_CONNECTIONS, r_locale_getstring (IDS_TITLE_DEFAULTBEHAVIOR));
	r_ctrl_setstring (hwnd, IDC_TITLE_CONFIRMATIONS, r_locale_getstring (IDS_TITLE_CONFIRMATIONS));
	r_ctrl_setstring (hwnd, IDC_TITLE_HIGHLIGHTING, r_locale_getstring (IDS_TITLE_HIGHLIGHTING));
	r_ctrl_setstring (hwnd, IDC_TITLE_LOGVIEWER, r_locale_getstring (IDS_TITLE_LOGGENERAL));
	r_ctrl_setstring (hwnd, IDC_TITLE_PACKETLOG, r_locale_getstring (IDS_TITLE_PACKETLOG));
	r_ctrl_setstring (hwnd, IDC_TITLE_ERRORLOG, r_locale_getstring (IDS_TITLE_ERRORLOG));
	r_ctrl_setstringformat (hwnd, IDC_LOGLEVEL_HINT, L"%s:", r_locale_getstring (IDS_LOGLEVEL_HINT));
	r_ctrl_setstring (hwnd, IDC_TITLE_NOTIFICATIONS, r_locale_getstring (IDS_EXCLUDE_NOTIFY_HINT));
	r_ctrl_setstring (hwnd, IDC_TITLE_NOTIFYGENERAL, r_locale_getstring (IDS_GENERAL));
	r_ctrl_setstring (hwnd, IDC_TITLE_NOTIFYPOSITION, r_locale_getstring (IDS_TITLE_POSITION));
	r_ctrl_setstring (hwnd, IDC_TITLE_NOTIFYVIEW, r_locale_getstring (IDS_TITLE_NOTIFYVIEW));
	r_ctrl_setstring (hwnd, IDC_TITLE_LOGGING, r_locale_getstring (IDS_EXCLUDE_LOG_HINT));
	r_ctrl_setstring (hwnd, IDC_TITLE_APPVERIFY, r_locale_getstring (IDS_TITLE_APPVERIFY));
	r_ctrl_setstring (hwnd, IDC_TITLE_FILTERSOFF, r_locale_getstring (IDS_TITLE_FILTERSOFF));
	r_ctrl_setstring (hwnd, IDC_TITLE_NETWORK, r_locale_getstring (IDS_TITLE_NETWORK));
	r_ctrl_setstring (hwnd, IDC_TITLE_CRASHREPORTS, r_locale_getstring (IDS_TITLE_CRASHREPORTS));
	r_ctrl_setstringformat (hwnd, IDC_CRASHRETENTION_HINT, L"%s:", r_locale_getstring (IDS_CRASHRETENTION_HINT));
	r_ctrl_setstring (hwnd, IDC_TITLE_UPDATES, r_locale_getstring (IDS_TITLE_UPDATES));
	r_ctrl_setstring (hwnd, IDC_TITLE_BACKUP, r_locale_getstring (IDS_TITLE_BACKUP));
	r_ctrl_setstring (hwnd, IDC_TITLE_DATALOCATION, r_locale_getstring (IDS_TITLE_DATALOCATION));
	r_ctrl_setstring (hwnd, IDC_TITLE_SYSTEMRULES, r_locale_getstring (IDS_TITLE_SYSTEMRULES));
	r_ctrl_setstring (hwnd, IDC_TITLE_BLOCKLISTSOURCES, r_locale_getstring (IDS_TITLE_BLOCKLISTSOURCES));
	r_ctrl_setstring (hwnd, IDC_TITLE_BLOCKLISTSCHEDULE, r_locale_getstring (IDS_TITLE_BLOCKLISTSCHEDULE));
	r_ctrl_setstring (hwnd, IDC_TITLE_PROTOCOLS, r_locale_getstring (IDS_TITLE_PROTOCOLS));
	r_ctrl_setstring (hwnd, IDC_TITLE_SEARCHSERVICES, r_locale_getstring (IDS_TITLE_SEARCHSERVICES));
	r_ctrl_setstring (hwnd, IDC_TITLE_PROTECTION_STRENGTHEN, r_locale_getstring (IDS_TITLE_PROTECTION_STRENGTHEN));
	r_ctrl_setstring (hwnd, IDC_TITLE_PROTECTION_LOOSEN, r_locale_getstring (IDS_TITLE_PROTECTION_LOOSEN));
}

VOID options_localizepage (
	_In_ HWND hwnd,
	_In_ INT dialog_id
)
{
	options_localizetitles (hwnd);

	switch (dialog_id)
	{
		case IDD_OPTIONS_GENERAL:
		{
			r_ctrl_setstring (hwnd, IDC_LOADONSTARTUP_CHK, r_locale_getstring (IDS_LOADONSTARTUP_CHK));
			r_ctrl_setstring (hwnd, IDC_STARTMINIMIZED_CHK, r_locale_getstring (IDS_STARTMINIMIZED_CHK));
			r_ctrl_setstring (hwnd, IDC_SKIPUACWARNING_CHK, r_locale_getstring (IDS_SKIPUACWARNING_CHK));

			r_ctrl_setstring (hwnd, IDC_ENABLEFILTERSONSTARTUP_CHK, r_locale_getstring (IDS_ENABLEFILTERSONSTARTUP_CHK));
			r_ctrl_setstring (hwnd, IDC_LOCKDOWNRESETONDISCONNECT_CHK, r_locale_getstring (IDS_LOCKDOWNRESETONDISCONNECT_CHK));
			r_ctrl_setstring (hwnd, IDC_PURGEMISSINGAPPSONSTARTUP_CHK, r_locale_getstring (IDS_PURGEMISSINGAPPS_CHK));
			r_ctrl_setstring (hwnd, IDC_PURGEMISSINGUWPONSTARTUP_CHK, r_locale_getstring (IDS_PURGEMISSINGUWP_CHK));
			r_ctrl_setstring (hwnd, IDC_PURGEMISSINGSERVICESONSTARTUP_CHK, r_locale_getstring (IDS_PURGEMISSINGSERVICES_CHK));
			r_ctrl_setstring (hwnd, IDC_AUTOREMOVEUNUSED_CHK, r_locale_getstring (IDS_AUTOREMOVEUNUSEDONSTARTUP_CHK));

			r_ctrl_setstring (hwnd, IDC_STARTTAB_HINT, r_locale_getstring (IDS_STARTTAB_HINT));
			options_fillstarttab (hwnd);

			r_ctrl_setstring (hwnd, IDC_CHECKUPDATES_CHK, r_locale_getstring (IDS_CHECKUPDATES_CHK));

			r_ctrl_setstring (hwnd, IDC_BACKUP_CHK, r_locale_getstring (IDS_BACKUP_CHK));
			r_ctrl_setstring (hwnd, IDC_OPENBACKUPFOLDER, r_locale_getstring (IDS_OPENBACKUPFOLDER));
			r_ctrl_setstring (hwnd, IDC_BACKUPNOW, r_locale_getstring (IDS_BACKUPNOW));

			if (datalocation_isforced ())
			{
				r_ctrl_setstring (hwnd, IDC_DATALOCATION_STATE, r_locale_getstring (IDS_DATALOCATION_FORCED));
			}
			else
			{
				r_ctrl_setstring (hwnd, IDC_DATALOCATION_STATE, r_locale_getstring (r_app_isportable () ? IDS_DATALOCATION_PORTABLE : IDS_DATALOCATION_FIXED));
			}

			options_general_fitdatalocation (hwnd);

			r_ctrl_setstring (hwnd, IDC_DATALOCATION_SWITCH, r_locale_getstring (r_app_isportable () ? IDS_DATALOCATION_TOFIXED : IDS_DATALOCATION_TOPORTABLE));

			break;
		}

		case IDD_OPTIONS_RULES:
		{
			// recommended settings carry a "*", explained once by the footer between the options buttons
			r_ctrl_setstringformat (hwnd, IDC_RULE_BLOCKOUTBOUND, L"%s *", r_locale_getstring (IDS_RULE_BLOCKOUTBOUND));
			r_ctrl_setstringformat (hwnd, IDC_RULE_BLOCKINBOUND, L"%s *", r_locale_getstring (IDS_RULE_BLOCKINBOUND));
			r_ctrl_setstringformat (hwnd, IDC_RULE_ALLOWLOOPBACK, L"%s *", r_locale_getstring (IDS_RULE_ALLOWLOOPBACK));
			r_ctrl_setstringformat (hwnd, IDC_RULE_ALLOW6TO4, L"%s *", r_locale_getstring (IDS_RULE_ALLOW6TO4));
			r_ctrl_setstringformat (hwnd, IDC_USESTEALTHMODE_CHK, L"%s *", r_locale_getstring (IDS_USESTEALTHMODE_CHK));
			r_ctrl_setstringformat (hwnd, IDC_INSTALLBOOTTIMEFILTERS_CHK, L"%s *", r_locale_getstring (IDS_INSTALLBOOTTIMEFILTERS_CHK));
			r_ctrl_setstring (hwnd, IDC_INSTALLBOOTTIMEOUTBOUND_CHK, r_locale_getstring (IDS_INSTALLBOOTTIMEOUTBOUND_CHK));

			r_ctrl_setstring (hwnd, IDC_USECERTIFICATES_CHK, r_locale_getstring (IDS_USECERTIFICATES_CHK));
			r_ctrl_setstring (hwnd, IDC_USEHASHES_CHK, r_locale_getstring (IDS_USEHASHES_CHK));
			r_ctrl_setstring (hwnd, IDC_USEAPPMONITOR_CHK, r_locale_getstring (IDS_USEAPPMONITOR_CHK));
			r_ctrl_setstringformat (hwnd, IDC_APPMONITORACTION_HINT, L"%s:", r_locale_getstring (IDS_APPMONITORACTION_HINT));
			options_fillappmonitoraction (hwnd);
			r_ctrl_setstring (hwnd, IDC_USEOCSP_CHK, r_locale_getstring (IDS_USEOCSP_CHK));
			r_ctrl_setstring (hwnd, IDC_AUTORULEWRITABLE_CHK, r_locale_getstring (IDS_AUTORULEWRITABLE_CHK));

			r_ctrl_setstring (hwnd, IDC_FILTERSOFF_FILTERS_CHK, r_locale_getstring (IDS_FILTERSOFF_FILTERS_CHK));
			r_ctrl_setstring (hwnd, IDC_FILTERSOFF_AUTORULES_CHK, r_locale_getstring (IDS_FILTERSOFF_AUTORULES_CHK));
			r_ctrl_setstring (hwnd, IDC_FILTERSOFF_APPMONITOR_CHK, r_locale_getstring (IDS_FILTERSOFF_APPMONITOR_CHK));
			r_ctrl_setstring (hwnd, IDC_FILTERSOFF_NEWAPPS_CHK, r_locale_getstring (IDS_FILTERSOFF_NEWAPPS_CHK));
			r_ctrl_setstring (hwnd, IDC_FILTERSOFF_HINT, r_locale_getstring (IDS_FILTERSOFF_HINT));

			r_ctrl_setstring (hwnd, IDC_USENETWORKRESOLUTION_CHK, r_locale_getstring (IDS_USENETWORKRESOLUTION_CHK));
			r_ctrl_setstring (hwnd, IDC_NETWORKMONITOR_CHK, r_locale_getstring (IDS_NETWORKMONITOR_CHK));
			r_ctrl_setstring (hwnd, IDC_HIDELOOPBACKCONNECTIONS_CHK, r_locale_getstring (IDS_HIDELOOPBACKCONNECTIONS_CHK));
			r_ctrl_setstring (hwnd, IDC_SAVEAPPSWITHENVIRONMENT_CHK, r_locale_getstring (IDS_SAVEAPPSWITHENVIRONMENT_CHK));

			r_ctrl_setstring (hwnd, IDC_DISABLEINTERNALRULES_CHK, r_locale_getstring (IDS_DISABLEINTERNALRULES_CHK));
			r_ctrl_setstring (hwnd, IDC_DISABLEINTERNALRULES_RESTART, r_locale_getstring (IDS_RESTART_REQUIRED));
			options_security_placerestarthint (hwnd);

			r_ctrl_setstringformat (GetParent (hwnd), IDC_OPTIONS_HINT, L"* %s", r_locale_getstring (IDS_RECOMMENDED));

			break;
		}

		case IDD_OPTIONS_PROTOCOLS:
		{
			r_listview_setcolumn (hwnd, IDC_PROTOCOLS, 0, r_locale_getstring (IDS_PROTOCOLS_COLUMN_NUMBER), 0);
			r_listview_setcolumn (hwnd, IDC_PROTOCOLS, 1, r_locale_getstring (IDS_PROTOCOLS_COLUMN_NAME), 0);

			r_ctrl_setstring (hwnd, IDC_PROTOCOLS_HIDEUNCOMMON_CHK, r_locale_getstring (IDS_PROTOCOLS_HIDEUNCOMMON_CHK));
			r_ctrl_setstring (hwnd, IDC_PROTOCOLS_GROUPBYSTATUS_CHK, r_locale_getstring (IDS_PROTOCOLS_GROUPBYSTATUS_CHK));

			options_protocols_fill (hwnd);
			r_wnd_sendmessage (hwnd, 0, WM_SIZE, 0, 0); // column widths (options_resizecolumns)

			r_ctrl_setstring (hwnd, IDC_PROTOCOLS_SELECTALL, r_locale_getstring (IDS_SELECT_ALL));
			r_ctrl_setstring (hwnd, IDC_PROTOCOLS_SELECTNONE, r_locale_getstring (IDS_SELECT_NONE));

			r_ctrl_setstringformat (GetParent (hwnd), IDC_OPTIONS_HINT, L"* %s", r_locale_getstring (IDS_PROTOCOLS_NOEFFECT));

			break;
		}

		case IDD_OPTIONS_BLOCKLIST_SOURCES:
		{
			r_ctrl_setstring (hwnd, IDC_BLOCKLISTSOURCES_ADD, r_locale_getstring (IDS_BLOCKLISTSOURCES_ADD));
			r_ctrl_setstringformat (hwnd, IDC_BLOCKLISTSOURCES_REMOVE, L"%s\u2026", r_locale_getstring (IDS_BLOCKLISTSOURCES_REMOVE));
			r_ctrl_setstring (hwnd, IDC_BLOCKLISTSOURCES_UPDATENOW, r_locale_getstring (IDS_BLOCKLISTSOURCES_UPDATENOW));

			r_ctrl_setstringformat (hwnd, IDC_BLOCKLISTUPDATEINTERVAL_HINT, L"%s:", r_locale_getstring (IDS_BLOCKLISTUPDATEINTERVAL_HINT));

			break;
		}

		case IDD_OPTIONS_INTERFACE:
		{
			PITEM_COLOR ptr_clr;

			r_ctrl_setstring (hwnd, IDC_ALWAYSONTOP_CHK, r_locale_getstring (IDS_ALWAYSONTOP_CHK));
			r_ctrl_setstring (hwnd, IDC_EXCLUDEFROMCAPTURE_CHK, r_locale_getstring (IDS_EXCLUDEFROMCAPTURE_CHK));
			r_ctrl_setstring (hwnd, IDC_OPTIONSICONS_CHK, r_locale_getstring (IDS_OPTIONSICONS_CHK));
			r_ctrl_setstringformat (hwnd, IDC_THEME_HINT, L"%s:", r_locale_getstring (IDS_THEME));
			r_ctrl_setstring (hwnd, IDC_LANGUAGE_HINT, r_locale_getstring (IDS_LANGUAGE_HINT));
			r_ctrl_setstring (hwnd, IDC_USERRULES_VIEW_HINT, r_locale_getstring (IDS_USERRULES_VIEW_HINT));
			options_interface_filltheme (hwnd); // after the labels: their width counts
			options_interface_filluserrulesview (hwnd);
			r_ctrl_setstring (hwnd, IDC_SHOWSEARCHBAR_CHK, r_locale_getstring (IDS_SHOWSEARCHBAR_CHK));


			r_ctrl_setstring (hwnd, IDC_CONFIRMEXIT_CHK, r_locale_getstring (IDS_CONFIRMEXIT_CHK));
			r_ctrl_setstring (hwnd, IDC_CONFIRMEXITTIMER_CHK, r_locale_getstring (IDS_CONFIRMEXITTIMER_CHK));
			r_ctrl_setstring (hwnd, IDC_CONFIRMLOGCLEAR_CHK, r_locale_getstring (IDS_CONFIRMLOGCLEAR_CHK));
			r_ctrl_setstring (hwnd, IDC_CONFIRMALLOW_CHK, r_locale_getstring (IDS_CONFIRMALLOW_CHK));
			r_ctrl_setstring (hwnd, IDC_CONFIRMMISSINGNONE_CHK, r_locale_getstring (IDS_CONFIRMMISSINGNONE_CHK));
			r_ctrl_setstring (hwnd, IDC_CONFIRMUNUSEDNONE_CHK, r_locale_getstring (IDS_CONFIRMUNUSEDNONE_CHK));
			r_ctrl_setstring (hwnd, IDC_TRAYICONENABLED_CHK, r_locale_getstring (IDS_TRAYICONENABLED_CHK));
			r_ctrl_setstring (hwnd, IDC_TRAYICONSINGLECLICK_CHK, r_locale_getstring (IDS_TRAYICONSINGLECLICK_CHK));
			r_ctrl_setstring (hwnd, IDC_MINIMIZETOTRAY_CHK, r_locale_getstring (IDS_MINIMIZETOTRAY_CHK));
			r_ctrl_setstring (hwnd, IDC_CLOSETOTRAY_CHK, r_locale_getstring (IDS_CLOSETOTRAY_CHK));

			r_listview_setcolumn (hwnd, IDC_COLORS, 0, NULL, -100);

			for (INT i = 0; i < r_listview_getitemcount (hwnd, IDC_COLORS); i++)
			{
				ptr_clr = (PITEM_COLOR)r_listview_getitemlparam (hwnd, IDC_COLORS, i);

				if (ptr_clr)
					r_listview_setitem (hwnd, IDC_COLORS, i, 0, r_locale_getstring (ptr_clr->locale_id), I_DEFAULT, I_DEFAULT, I_DEFAULT);
			}

			// after a dpi change the rows and the dialog units do not grow alike
			options_interface_fithighlighting (hwnd);

			r_ctrl_setstringformat (hwnd, IDC_COLORSTYLE_HINT, L"%s:", r_locale_getstring (IDS_COLORSTYLE_HINT));
			options_interface_fillcolorstyle (hwnd);
			options_interface_placecolorstyle (hwnd);

			r_ctrl_setstring (hwnd, IDC_COLORS_HINT, r_locale_getstring (IDS_COLORS_HINT));
			r_ctrl_setstring (hwnd, IDC_COLORS_HIGHCONTRAST_HINT, r_locale_getstring (IDS_COLORS_HIGHCONTRAST_HINT));
			options_interface_showhighcontrasthint (hwnd);

			break;
		}

		case IDD_OPTIONS_NOTIFICATIONS:
		{
			r_ctrl_setstring (hwnd, IDC_ENABLENOTIFICATIONS_CHK, r_locale_getstring (IDS_ENABLENOTIFICATIONS_CHK));
			r_ctrl_setstring (hwnd, IDC_NOTIFICATIONSOUND_CHK, r_locale_getstring (IDS_NOTIFICATIONSOUND_CHK));
			r_ctrl_setstring (hwnd, IDC_NOTIFICATIONFULLSCREENSILENTMODE_CHK, r_locale_getstring (IDS_NOTIFICATIONFULLSCREENSILENTMODE_CHK));
			options_notifications_fillposition (hwnd);
			r_ctrl_setstring (hwnd, IDC_NOTIFICATIONTIMEOUT_HINT, r_locale_getstring (IDS_NOTIFICATIONTIMEOUT_HINT));
			r_ctrl_setstring (hwnd, IDC_EXCLUDEBLOCKLIST_CHK, r_locale_getstring (IDS_EXCLUDE_BLOCKLIST));
			r_ctrl_setstring (hwnd, IDC_EXCLUDECUSTOM_CHK, r_locale_getstring (IDS_EXCLUDE_CUSTOM));
			r_ctrl_setstring (hwnd, IDC_NOTIFYAUTORULES_CHK, r_locale_getstring (IDS_NOTIFYAUTORULES_CHK));
			r_ctrl_setstring (hwnd, IDC_NOTIFYNEWVERSION_CHK, r_locale_getstring (IDS_NOTIFYNEWVERSION_CHK));

			break;
		}

		case IDD_OPTIONS_LOGGING:
		{
			r_ctrl_setstring (hwnd, IDC_ENABLELOG_CHK, r_locale_getstring (IDS_ENABLELOG_CHK));
			r_ctrl_setstring (hwnd, IDC_LOGSIZELIMIT_HINT, r_locale_getstring (IDS_LOGSIZELIMIT_HINT));
			r_ctrl_setstring (hwnd, IDC_ERRORLOGSIZELIMIT_HINT, r_locale_getstring (IDS_LOGSIZELIMIT_HINT));
			r_ctrl_setstring (hwnd, IDC_ENABLEUILOG_CHK, r_locale_getstring (IDS_ENABLEUILOG_CHK));

			r_ctrl_setstring (hwnd, IDC_EXCLUDESTEALTH_CHK, r_locale_getstring (IDS_EXCLUDE_STEALTH));
			r_ctrl_setstring (hwnd, IDC_EXCLUDECLASSIFYALLOW_CHK, r_locale_getstring (IDS_EXCLUDE_CLASSIFYALLOW));
			r_ctrl_setstring (hwnd, IDC_EXCLUDEINBOUND_CHK, r_locale_getstring (IDS_EXCLUDE_INBOUND));

			r_ctrl_setstring (hwnd, IDC_OPENCRASHFOLDER, r_locale_getstring (IDS_OPENCRASHFOLDER));
			r_ctrl_setstring (hwnd, IDC_PURGECRASHDUMPSNOW, r_locale_getstring (IDS_PURGECRASHDUMPSNOW));

			options_logging_placechoices (hwnd);

			break;
		}

		case IDD_OPTIONS_SEARCH:
		{
			r_listview_setcolumn (hwnd, IDC_SEARCHSERVICES, 0, r_locale_getstring (IDS_NAME), 0);
			r_listview_setcolumn (hwnd, IDC_SEARCHSERVICES, 1, r_locale_getstring (IDS_SEARCHSERVICES_COLUMN_TYPE), 0);
			r_listview_setcolumn (hwnd, IDC_SEARCHSERVICES, 2, r_locale_getstring (IDS_ADDRESS), 0);

			r_ctrl_setstringformat (hwnd, IDC_SEARCHSERVICES_ADD, L"%s\u2026", r_locale_getstring (IDS_ADD));
			r_ctrl_setstringformat (hwnd, IDC_SEARCHSERVICES_EDIT, L"%s\u2026", r_locale_getstring (IDS_EDIT2));
			r_ctrl_setstringformat (hwnd, IDC_SEARCHSERVICES_REMOVE, L"%s\u2026", r_locale_getstring (IDS_BLOCKLISTSOURCES_REMOVE));
			r_ctrl_setstring (hwnd, IDC_SEARCHSERVICES_MOVEUP, L"\u2191");
			r_ctrl_setstring (hwnd, IDC_SEARCHSERVICES_MOVEDOWN, L"\u2193");
			// one locale string per paragraph, the locale files have no line break escape
			PR_STRING hint = r_obj_concatstrings (7, r_locale_getstring (IDS_SEARCHSERVICES_HINT), L"\r\n\r\n", r_locale_getstring (IDS_SEARCHSERVICES_HINT_ADDRESS), L"\r\n\r\n", r_locale_getstring (IDS_SEARCHSERVICES_HINT_HASH), L"\r\n\r\n", r_locale_getstring (IDS_SEARCHSERVICES_HINT_ALL));

			r_ctrl_setstring (hwnd, IDC_SEARCHSERVICES_HINT, hint->buffer);

			r_obj_dereference (hint);

			r_wnd_sendmessage (hwnd, 0, WM_SIZE, 0, 0); // column widths (options_resizecolumns)

			break;
		}

		case IDD_OPTIONS_SECURITY:
		{
			r_ctrl_setstring (hwnd, IDC_SECURITY_HINT, r_locale_getstring (IDS_SECURITY_HINT));

			r_ctrl_setstring (hwnd, IDC_USECERTIFICATES_CHK, r_locale_getstring (IDS_USECERTIFICATES_CHK));
			r_ctrl_setstring (hwnd, IDC_USEOCSP_CHK, r_locale_getstring (IDS_USEOCSP_CHK));
			r_ctrl_setstring (hwnd, IDC_USEHASHES_CHK, r_locale_getstring (IDS_USEHASHES_CHK));
			r_ctrl_setstring (hwnd, IDC_USEAPPMONITOR_CHK, r_locale_getstring (IDS_USEAPPMONITOR_CHK));
			r_ctrl_setstringformat (hwnd, IDC_APPMONITORACTION_HINT, L"%s:", r_locale_getstring (IDS_APPMONITORACTION_HINT));
			options_fillappmonitoraction (hwnd);
			r_ctrl_setstring (hwnd, IDC_AUTORULEWRITABLE_CHK, r_locale_getstring (IDS_AUTORULEWRITABLE_CHK));
			r_ctrl_setstring (hwnd, IDC_USESTEALTHMODE_CHK, r_locale_getstring (IDS_USESTEALTHMODE_CHK));
			r_ctrl_setstring (hwnd, IDC_INSTALLBOOTTIMEFILTERS_CHK, r_locale_getstring (IDS_INSTALLBOOTTIMEFILTERS_CHK));
			r_ctrl_setstring (hwnd, IDC_EXCLUDEFROMCAPTURE_CHK, r_locale_getstring (IDS_EXCLUDEFROMCAPTURE_CHK));

			r_ctrl_setstring (hwnd, IDC_DISABLEINTERNALRULES_CHK, r_locale_getstring (IDS_DISABLEINTERNALRULES_CHK));
			r_ctrl_setstring (hwnd, IDC_DISABLEINTERNALRULES_RESTART, r_locale_getstring (IDS_RESTART_REQUIRED));
			r_ctrl_setstring (hwnd, IDC_LOCKDOWNRESETONDISCONNECT_CHK, r_locale_getstring (IDS_LOCKDOWNRESETONDISCONNECT_CHK));

			options_security_placeintro (hwnd);
			options_security_placerestarthint (hwnd);

			break;
		}

		case IDD_OPTIONS_SHORTCUTS:
		{
			shortcuts_page_localize (hwnd);
			break;
		}
	}

	// the warning signs behind the captions just set (the pages that have them)
	options_security_placewarnings (hwnd);
}

// for a column of fixed width (LVCFMT_FIXED_WIDTH), which LVSCW_AUTOSIZE leaves as it is
static INT options_measurecolumn (
	_In_ HWND hlistview,
	_In_ INT column,
	_In_ LONG dpi_value
)
{
	LVCOLUMNW lvc = {0};
	WCHAR buffer[128] = {0};
	INT width = 0;
	INT count;

	lvc.mask = LVCF_TEXT;
	lvc.pszText = buffer;
	lvc.cchTextMax = RTL_NUMBER_OF (buffer);

	if (ListView_GetColumn (hlistview, column, &lvc))
		width = ListView_GetStringWidth (hlistview, buffer);

	count = ListView_GetItemCount (hlistview);

	for (INT i = 0; i < count; i++)
	{
		buffer[0] = UNICODE_NULL;

		ListView_GetItemText (hlistview, i, column, buffer, RTL_NUMBER_OF (buffer));

		width = max (width, ListView_GetStringWidth (hlistview, buffer));
	}

	return width + r_dc_getdpi (16, dpi_value);
}

// LVSCW_AUTOSIZE leaves out checkbox, icon and the indent of the group.
static INT options_measurenames (
	_In_ HWND hwnd,
	_In_ INT listview_id,
	_In_ LONG dpi_value
)
{
	WCHAR buffer[256];
	RECT bounds_rect, label_rect;
	HWND hlistview;
	INT count, offset = 0, width = 0;
	BOOLEAN has_offset = FALSE;

	hlistview = GetDlgItem (hwnd, listview_id);

	if (!hlistview)
		return 0;

	count = ListView_GetItemCount (hlistview);

	for (INT i = 0; i < count; i++)
	{
		if (!has_offset && ListView_GetItemRect (hlistview, i, &bounds_rect, LVIR_BOUNDS) && ListView_GetItemRect (hlistview, i, &label_rect, LVIR_LABEL))
		{
			offset = label_rect.left - bounds_rect.left;
			has_offset = TRUE;
		}

		buffer[0] = UNICODE_NULL;

		ListView_GetItemText (hlistview, i, 0, buffer, RTL_NUMBER_OF (buffer));

		width = max (width, ListView_GetStringWidth (hlistview, buffer));
	}

	return offset + width + r_dc_getdpi (16, dpi_value);
}

// TRUE while options_resizecolumns sizes the columns of a list, so that its HDN_ITEMCHANGED does
// not size the flexible column in between (options_onnotify); ui thread only
static BOOLEAN options_is_sizingcolumns = FALSE;

// the flexible column stands before the measured column at the right edge (options_blocklist_init,
// options_search_init), so its right border can always be dragged back; a layout pass
// (is_exact) sets it to exactly the rest of the list again
static VOID options_fitflexcolumn (
	_In_ HWND hwnd,
	_In_ INT listview_id,
	_In_ INT flex_column,
	_In_ BOOLEAN is_exact
)
{
	HWND hlistview;
	RECT rect;
	INT current;
	INT width;
	INT count;

	hlistview = GetDlgItem (hwnd, listview_id);

	if (!hlistview || !GetClientRect (hlistview, &rect))
		return;

	count = Header_GetItemCount (ListView_GetHeader (hlistview));
	width = rect.right;

	for (INT i = 0; i < count; i++)
	{
		if (i != flex_column)
			width -= ListView_GetColumnWidth (hlistview, i);
	}

	width = max (width, r_dc_getdpi (40, r_dc_getwindowdpi (hlistview)));
	current = ListView_GetColumnWidth (hlistview, flex_column);

	if (is_exact ? (current != width) : (current < width))
		ListView_SetColumnWidth (hlistview, flex_column, width);
}

static VOID options_resizecolumns (
	_In_ HWND hwnd
)
{
	RECT rect;
	HWND hlistview;

	shortcuts_page_resize (hwnd); // the page with the list only

	hlistview = GetDlgItem (hwnd, IDC_COLORS);

	if (hlistview)
		listview_fitlastcolumn (hlistview);

	hlistview = GetDlgItem (hwnd, IDC_PROTOCOLS);

	if (hlistview && GetClientRect (hlistview, &rect))
	{
		ListView_SetColumnWidth (hlistview, 0, LVSCW_AUTOSIZE_USEHEADER);

		listview_fitlastcolumn (hlistview);
	}

	hlistview = GetDlgItem (hwnd, IDC_SEARCHSERVICES);

	if (hlistview)
	{
		INT name_width;
		LONG dpi_value;

		dpi_value = r_dc_getwindowdpi (hwnd);

		// the address narrow first: the sum of the columns never stands over the edge on the
		// way, otherwise the horizontal scrollbar of that moment can stay (listview_fitlastcolumn_ex)
		options_is_sizingcolumns = TRUE;

		ListView_SetColumnWidth (hlistview, 2, 0);

		ListView_SetColumnWidth (hlistview, 0, LVSCW_AUTOSIZE);
		name_width = ListView_GetColumnWidth (hlistview, 0);
		ListView_SetColumnWidth (hlistview, 0, LVSCW_AUTOSIZE_USEHEADER);
		name_width = max (name_width, ListView_GetColumnWidth (hlistview, 0)) + r_dc_getdpi (12, dpi_value);

		r_listview_setcolumn (hwnd, IDC_SEARCHSERVICES, 0, NULL, name_width);
		r_listview_setcolumn (hwnd, IDC_SEARCHSERVICES, 1, NULL, options_measurecolumn (hlistview, 1, dpi_value));

		options_is_sizingcolumns = FALSE;

		options_fitflexcolumn (hwnd, IDC_SEARCHSERVICES, 2, TRUE);
	}

	hlistview = GetDlgItem (hwnd, IDC_BLOCKLISTSOURCES);

	if (hlistview)
	{
		INT count_width, name_width, count_width_min;
		LONG dpi_value;

		dpi_value = r_dc_getwindowdpi (hwnd);

		// the source narrow first, or the horizontal scrollbar of that moment can stay
		options_is_sizingcolumns = TRUE;

		ListView_SetColumnWidth (hlistview, LV_COLUMN_BLOCKLISTSOURCES_URL, 0);

		name_width = options_measurenames (hwnd, IDC_BLOCKLISTSOURCES, dpi_value);
		ListView_SetColumnWidth (hlistview, 0, LVSCW_AUTOSIZE_USEHEADER);
		name_width = max (name_width, ListView_GetColumnWidth (hlistview, 0));

		count_width = options_measurecolumn (hlistview, LV_COLUMN_BLOCKLISTSOURCES_COUNT, dpi_value);

		// the count is right aligned: its caption keeps a gap to the divider
		// (theme_header_getgap), the measuring above does not know about it
		count_width += listview_getcaptiongap (hwnd, IDC_BLOCKLISTSOURCES, 1, dpi_value);

		count_width_min = r_dc_getdpi (40, dpi_value); // enough for 4 digits

		if (count_width < count_width_min)
			count_width = count_width_min;

		r_listview_setcolumn (hwnd, IDC_BLOCKLISTSOURCES, 0, NULL, name_width);
		r_listview_setcolumn (hwnd, IDC_BLOCKLISTSOURCES, 1, NULL, count_width);

		options_is_sizingcolumns = FALSE;

		options_fitflexcolumn (hwnd, IDC_BLOCKLISTSOURCES, LV_COLUMN_BLOCKLISTSOURCES_URL, TRUE);
	}
}

static VOID options_gettooltip (
	_Inout_ LPNMTTDISPINFOW lpnmdi
)
{
	// the tooltip control reads the text after this procedure returned, so the
	// buffer must outlive the handler (static is safe here, ui thread only).
	static WCHAR buffer[0x400] = {0};
	INT ctrl_id;

	if ((lpnmdi->uFlags & TTF_IDISHWND) != TTF_IDISHWND)
		return;

	ctrl_id = GetDlgCtrlID ((HWND)(lpnmdi->hdr.idFrom));

	if (ctrl_id == IDC_RULE_BLOCKOUTBOUND)
	{
		r_str_copy (buffer, RTL_NUMBER_OF (buffer), r_locale_getstring (IDS_RULE_BLOCKOUTBOUND));
	}
	else if (ctrl_id == IDC_NOTIFICATIONPOSITION_CORNER)
	{
		r_str_copy (buffer, RTL_NUMBER_OF (buffer), r_locale_getstring (IDS_NOTIFICATIONPOSITION_CORNER_TIP));
	}
	else if (ctrl_id == IDC_NOTIFICATIONPOSITION_CUSTOM)
	{
		r_str_copy (buffer, RTL_NUMBER_OF (buffer), r_locale_getstring (IDS_NOTIFICATIONPOSITION_CUSTOM_TIP));
	}
	else if (ctrl_id == IDC_RULE_BLOCKINBOUND)
	{
		r_str_copy (buffer, RTL_NUMBER_OF (buffer), r_locale_getstring (IDS_RULE_BLOCKINBOUND));
	}
	else if (ctrl_id == IDC_RULE_ALLOWLOOPBACK)
	{
		r_str_copy (buffer, RTL_NUMBER_OF (buffer), r_locale_getstring (IDS_RULE_ALLOWLOOPBACK_HINT));
	}
	else if (ctrl_id == IDC_LOGVIEWER_BTN)
	{
		r_str_copy (buffer, RTL_NUMBER_OF (buffer), r_locale_getstring (IDS_BROWSE_PROGRAM));
	}
	else if (ctrl_id == IDC_LOGPATH_BTN || ctrl_id == IDC_ERRORLOGPATH_BTN)
	{
		r_str_copy (buffer, RTL_NUMBER_OF (buffer), r_locale_getstring (IDS_BROWSE_SAVEFILE));
	}
	else if (ctrl_id == IDC_CRASHPATH_BTN)
	{
		r_str_copy (buffer, RTL_NUMBER_OF (buffer), r_locale_getstring (IDS_BROWSE_FOLDER));
	}
	else if (ctrl_id == IDC_OPENCRASHFOLDER || ctrl_id == IDC_OPENBACKUPFOLDER || ctrl_id == IDC_BLOCKLISTSOURCES_OPENFOLDER)
	{
		r_str_copy (buffer, RTL_NUMBER_OF (buffer), r_locale_getstring (IDS_OPENCRASHFOLDER));
	}
	else if (ctrl_id == IDC_PURGECRASHDUMPSNOW)
	{
		r_str_copy (buffer, RTL_NUMBER_OF (buffer), r_locale_getstring (IDS_PURGECRASHDUMPS_TIP));
	}
	else if (ctrl_id == IDC_PROTOCOLS_SELECTALL || ctrl_id == IDC_PROTOCOLS_SELECTNONE || ctrl_id == IDC_SEARCHSERVICES_ADD || ctrl_id == IDC_SEARCHSERVICES_EDIT || ctrl_id == IDC_SEARCHSERVICES_REMOVE || ctrl_id == IDC_BLOCKLISTSOURCES_ADD || ctrl_id == IDC_BLOCKLISTSOURCES_REMOVE || ctrl_id == IDC_BLOCKLISTSOURCES_UPDATENOW || ctrl_id == IDC_SHORTCUTS_CHANGE || ctrl_id == IDC_SHORTCUTS_REMOVE)
	{
		GetWindowTextW ((HWND)(lpnmdi->hdr.idFrom), buffer, RTL_NUMBER_OF (buffer));
	}
	else if (ctrl_id == IDC_SEARCHSERVICES_MOVEUP)
	{
		r_str_copy (buffer, RTL_NUMBER_OF (buffer), r_locale_getstring (IDS_SEARCHSERVICES_MOVEUP));
	}
	else if (ctrl_id == IDC_SEARCHSERVICES_MOVEDOWN)
	{
		r_str_copy (buffer, RTL_NUMBER_OF (buffer), r_locale_getstring (IDS_SEARCHSERVICES_MOVEDOWN));
	}
	else if (ctrl_id == IDC_BACKUPNOW)
	{
		r_str_copy (buffer, RTL_NUMBER_OF (buffer), r_locale_getstring (IDS_BACKUPNOW));
	}
	else if (ctrl_id == IDC_USESTEALTHMODE_CHK)
	{
		r_str_copy (buffer, RTL_NUMBER_OF (buffer), r_locale_getstring (IDS_USESTEALTHMODE_HINT));
	}
	else if (ctrl_id == IDC_INSTALLBOOTTIMEFILTERS_CHK)
	{
		r_str_copy (buffer, RTL_NUMBER_OF (buffer), r_locale_getstring (IDS_INSTALLBOOTTIMEFILTERS_HINT));
	}
	else if (ctrl_id == IDC_INSTALLBOOTTIMEOUTBOUND_CHK)
	{
		r_str_copy (buffer, RTL_NUMBER_OF (buffer), r_locale_getstring (IDS_INSTALLBOOTTIMEOUTBOUND_HINT));
	}
	else if (ctrl_id == IDC_DISABLEINTERNALRULES_CHK)
	{
		r_str_copy (buffer, RTL_NUMBER_OF (buffer), r_locale_getstring (IDS_DISABLEINTERNALRULES_HINT));
	}
	else if (ctrl_id == IDC_LOCKDOWNRESETONDISCONNECT_CHK)
	{
		r_str_copy (buffer, RTL_NUMBER_OF (buffer), r_locale_getstring (IDS_LOCKDOWNRESETONDISCONNECT_HINT));
	}
	else if (ctrl_id == IDC_AUTORULEWRITABLE_CHK)
	{
		r_str_copy (buffer, RTL_NUMBER_OF (buffer), r_locale_getstring (IDS_AUTORULEWRITABLE_HINT));
	}
	else if (ctrl_id == IDC_USECERTIFICATES_WARN || ctrl_id == IDC_APPMONITORACTION_WARN || ctrl_id == IDC_AUTORULEWRITABLE_WARN || ctrl_id == IDC_USESTEALTHMODE_WARN || ctrl_id == IDC_INSTALLBOOTTIMEFILTERS_WARN || ctrl_id == IDC_DISABLEINTERNALRULES_WARN)
	{
		r_str_copy (buffer, RTL_NUMBER_OF (buffer), r_locale_getstring (IDS_SECURITY_LOOSENED_TIP));
	}
	else
	{
		return;
	}

	lpnmdi->lpszText = buffer;
}

static VOID options_onitemchanged (
	_In_ HWND hwnd,
	_In_ LPNMLISTVIEW lpnmlv
)
{
	PITEM_COLOR ptr_clr;
	BOOLEAN is_enabled;

	if (lpnmlv->hdr.idFrom == IDC_SEARCHSERVICES)
	{
		if ((lpnmlv->uChanged & LVIF_STATE) == 0)
			return;

		if ((lpnmlv->uNewState & LVIS_SELECTED) != (lpnmlv->uOldState & LVIS_SELECTED))
			options_search_searchservices_updatebuttons (hwnd);

		// a real toggle of the checkbox, not a refill (locked) or a selection change
		if (((lpnmlv->uNewState ^ lpnmlv->uOldState) & LVIS_STATEIMAGEMASK) != 0 && (lpnmlv->uOldState & LVIS_STATEIMAGEMASK) != 0 && !listview_islocked (hwnd, IDC_SEARCHSERVICES))
			options_search_searchservices_ontoggle (hwnd, lpnmlv->lParam, (lpnmlv->uNewState & LVIS_STATEIMAGEMASK) == INDEXTOSTATEIMAGEMASK (LV_CHECKSTATE_CHECKED));

		return;
	}

	if (lpnmlv->hdr.idFrom != IDC_COLORS && lpnmlv->hdr.idFrom != IDC_BLOCKLISTSOURCES && lpnmlv->hdr.idFrom != IDC_PROTOCOLS)
		return;

	if ((lpnmlv->uChanged & LVIF_STATE) == 0)
		return;

	if (lpnmlv->hdr.idFrom == IDC_BLOCKLISTSOURCES && (lpnmlv->uNewState & LVIS_SELECTED) != (lpnmlv->uOldState & LVIS_SELECTED))
	{
		PBLOCKLIST_SOURCE source;
		INT selected_id;
		BOOLEAN is_removable = FALSE;

		selected_id = r_listview_getselecteditem (hwnd, IDC_BLOCKLISTSOURCES);

		if (selected_id != INT_ERROR)
		{
			source = options_blocklist_getsource (r_listview_getitemlparam (hwnd, IDC_BLOCKLISTSOURCES, selected_id));

			if (source)
			{
				is_removable = source->is_custom;

				r_obj_dereference (source);
			}
		}

		editor_enablebuttonicon (hwnd, IDC_BLOCKLISTSOURCES_REMOVE, IDP_BLOCK, IDP_BLOCK_GREY, is_removable);
	}

	if ((lpnmlv->uNewState & LVIS_STATEIMAGEMASK) == INDEXTOSTATEIMAGEMASK (LV_CHECKSTATE_UNCHECKED) || ((lpnmlv->uNewState & LVIS_STATEIMAGEMASK) == INDEXTOSTATEIMAGEMASK (LV_CHECKSTATE_CHECKED)))
	{
		if (listview_islocked (hwnd, (INT)(INT_PTR)lpnmlv->hdr.idFrom))
			return;

		is_enabled = (lpnmlv->uNewState & LVIS_STATEIMAGEMASK) == INDEXTOSTATEIMAGEMASK (LV_CHECKSTATE_CHECKED);

		if (lpnmlv->hdr.idFrom == IDC_PROTOCOLS)
		{
			// a selection change carries the check state too, only a real toggle is saved
			if (((lpnmlv->uNewState ^ lpnmlv->uOldState) & LVIS_STATEIMAGEMASK) != 0)
				options_protocols_ontoggle (hwnd, lpnmlv->iItem, lpnmlv->lParam, is_enabled);

			return;
		}

		if (lpnmlv->hdr.idFrom == IDC_BLOCKLISTSOURCES)
		{
			PBLOCKLIST_SOURCE source;

			// a selection change carries the check state too, only a real toggle counts
			if (((lpnmlv->uNewState ^ lpnmlv->uOldState) & LVIS_STATEIMAGEMASK) == 0)
				return;

			source = options_blocklist_getsource (lpnmlv->lParam);

			if (source)
			{
				if (options_blocklist_switchsource (source, is_enabled))
					options_blocklist_fetch (hwnd);

				r_obj_dereference (source);
			}

			return;
		}

		if (((lpnmlv->uNewState ^ lpnmlv->uOldState) & LVIS_STATEIMAGEMASK) == 0)
			return;

		ptr_clr = (PITEM_COLOR)lpnmlv->lParam;

		if (ptr_clr)
		{
			r_config_setboolean (ptr_clr->config_name->buffer, is_enabled, CFG_SECTION_COLORS);

			options_interface_redrawmainlist ();
		}
	}
}

static INT_PTR options_onnotify (
	_In_ HWND hwnd,
	_In_ LPARAM lparam
)
{
	LPNMHDR nmlp = (LPNMHDR)lparam;
	LONG_PTR result;

	if (shortcuts_page_onnotify (hwnd, nmlp, &result))
	{
		SetWindowLongPtrW (hwnd, DWLP_MSGRESULT, result);

		return TRUE;
	}

	switch (nmlp->code)
	{
		case TTN_GETDISPINFO:
		{
			options_gettooltip ((LPNMTTDISPINFOW)lparam);
			break;
		}

		case HDN_ITEMCHANGEDW:
		{
			LPNMHEADERW lpnmh = (LPNMHEADERW)lparam;

			// a double click on a border sizes a column to its content, the flexible one as well
			if (options_is_sizingcolumns || !lpnmh->pitem || !(lpnmh->pitem->mask & HDI_WIDTH))
				break;

			if (nmlp->hwndFrom == ListView_GetHeader (GetDlgItem (hwnd, IDC_BLOCKLISTSOURCES)))
			{
				options_fitflexcolumn (hwnd, IDC_BLOCKLISTSOURCES, LV_COLUMN_BLOCKLISTSOURCES_URL, FALSE);
			}
			else if (nmlp->hwndFrom == ListView_GetHeader (GetDlgItem (hwnd, IDC_SEARCHSERVICES)))
			{
				options_fitflexcolumn (hwnd, IDC_SEARCHSERVICES, 2, FALSE);
			}

			break;
		}

		case NM_RCLICK:
		{
			options_blocklist_showmenu (hwnd, (LPNMITEMACTIVATE)lparam, NULL);
			break;
		}

		case LVN_KEYDOWN:
		{
			LPNMLVKEYDOWN lpnmkd = (LPNMLVKEYDOWN)lparam;

			if (lpnmkd->hdr.idFrom == IDC_BLOCKLISTSOURCES && lpnmkd->wVKey == 'C' && (GetKeyState (VK_CONTROL) & 0x8000))
				options_blocklist_copyselected (hwnd);

			break;
		}

		case LVN_ITEMCHANGING:
		{
			LPNMLISTVIEW lpnmlv = (LPNMLISTVIEW)lparam;

			// an IPv6 extension header can be unchecked (an old choice) but never checked
			if (lpnmlv->hdr.idFrom != IDC_PROTOCOLS || (lpnmlv->uChanged & LVIF_STATE) == 0 || listview_islocked (hwnd, IDC_PROTOCOLS))
				break;

			if ((lpnmlv->uNewState & LVIS_STATEIMAGEMASK) != INDEXTOSTATEIMAGEMASK (LV_CHECKSTATE_CHECKED) || (lpnmlv->uOldState & LVIS_STATEIMAGEMASK) == INDEXTOSTATEIMAGEMASK (LV_CHECKSTATE_CHECKED))
				break;

			if (lpnmlv->lParam <= 0 || lpnmlv->lParam >= PROTOCOLS_COUNT || !editor_protocol_isextheader ((UINT8)lpnmlv->lParam))
				break;

			SetWindowLongPtrW (hwnd, DWLP_MSGRESULT, TRUE);

			return TRUE;
		}

		case LVN_ITEMCHANGED:
		{
			options_onitemchanged (hwnd, (LPNMLISTVIEW)lparam);
			break;
		}

		case LVN_COLUMNCLICK:
		{
			LPNMLISTVIEW lpnmlv = (LPNMLISTVIEW)lparam;

			if (lpnmlv->hdr.idFrom == IDC_BLOCKLISTSOURCES)
			{
				options_listsort_onclick (hwnd, &blocklist_sort, lpnmlv->iSubItem);
				break;
			}

			if (lpnmlv->hdr.idFrom == IDC_SEARCHSERVICES)
			{
				options_listsort_onclick (hwnd, &searchservices_sort, lpnmlv->iSubItem);
				options_search_searchservices_updatebuttons (hwnd);

				break;
			}

			if (lpnmlv->hdr.idFrom != IDC_PROTOCOLS)
				break;

			protocols_sort_descend = (lpnmlv->iSubItem == protocols_sort_column) ? !protocols_sort_descend : FALSE;
			protocols_sort_column = lpnmlv->iSubItem;

			options_protocols_sort (hwnd);

			break;
		}

		case NM_CUSTOMDRAW:
		{
			LPNMLVCUSTOMDRAW lpnmlvcd = (LPNMLVCUSTOMDRAW)lparam;
			LONG_PTR result;

			if (lpnmlvcd->nmcd.hdr.idFrom == IDC_PROTOCOLS && lpnmlvcd->nmcd.dwDrawStage == CDDS_ITEMPREPAINT && lpnmlvcd->dwItemType == LVCDI_ITEM)
			{
				result = CDRF_DODEFAULT;

				if (lpnmlvcd->nmcd.lItemlParam > 0 && lpnmlvcd->nmcd.lItemlParam < PROTOCOLS_COUNT && editor_protocol_isextheader ((UINT8)lpnmlvcd->nmcd.lItemlParam))
				{
					R_THEME_DIALOGCOLORS colors;

					// dark: the gray of the palette, the system gray is too dark on the dark list
					if (r_theme_isenabled ())
					{
						theme_getdialogcolors (&colors);

						lpnmlvcd->clrText = colors.gray;
					}
					else
					{
						lpnmlvcd->clrText = GetSysColor (COLOR_GRAYTEXT);
					}

					result = CDRF_NEWFONT;
				}
			}
			else
			{
				result = listview_text_custdraw (hwnd, lpnmlvcd);
			}

			if (lpnmlvcd->nmcd.hdr.idFrom == IDC_COLORS)
				result = listview_text_hidecolumnend (lpnmlvcd, result);

			SetWindowLongPtrW (hwnd, DWLP_MSGRESULT, result);

			return result;
		}

		case NM_DBLCLK:
		{
			LPNMITEMACTIVATE lpnmia = (LPNMITEMACTIVATE)lparam;

			if (lpnmia->hdr.idFrom == IDC_SEARCHSERVICES)
			{
				if (lpnmia->iItem != INT_ERROR)
					options_search_searchservices_change (hwnd, TRUE, FALSE);

				break;
			}

			options_interface_choosecolor (hwnd, lpnmia);
			break;
		}
	}

	return FALSE;
}

VOID options_enablenumber (
	_In_ HWND hwnd,
	_In_ INT updown_id,
	_In_ BOOLEAN is_enable
)
{
	HWND hbuddy;

	hbuddy = r_updown_getbuddy (hwnd, updown_id);

	if (hbuddy)
		r_ctrl_enable (hbuddy, 0, is_enable);

	r_ctrl_enable (hwnd, updown_id, is_enable);
}

static BOOLEAN options_savecombobox (
	_In_ HWND hwnd,
	_In_ INT ctrl_id,
	_In_ LPCWSTR key_name
)
{
	INT item_id;

	item_id = r_combobox_getcurrentitem (hwnd, ctrl_id);

	if (item_id == CB_ERR)
		return FALSE;

	r_config_setlong (key_name, (LONG)r_combobox_getitemlparam (hwnd, ctrl_id, item_id), NULL);

	return TRUE;
}

static VOID options_oncommand (
	_In_ HWND hwnd,
	_In_ INT ctrl_id,
	_In_ INT notify_code,
	_In_ LPARAM lparam
)
{
	BOOLEAN is_postmessage = (lparam == WM_APP);

	if (shortcuts_page_oncommand (hwnd, ctrl_id, notify_code))
		return;

	switch (ctrl_id)
	{
		case IDC_ALWAYSONTOP_CHK:
		{
			HWND hmain;
			BOOLEAN is_enabled;

			is_enabled = r_ctrl_isbuttonchecked (hwnd, ctrl_id);

			r_config_setboolean (CFG_ALWAYS_ON_TOP, is_enabled, NULL);
			is_enabled = r_config_getboolean (CFG_ALWAYS_ON_TOP, FALSE, NULL);

			hmain = app_frame_gethwnd ();

			if (hmain)
			{
				r_menu_checkitem (GetMenu (hmain), IDM_ALWAYSONTOP_CHK, 0, MF_BYCOMMAND, is_enabled);

				// the options follow the main window (WM_INITDIALOG of options_frame.c)
				r_wnd_top (hmain, is_enabled);

				if (options_frame_getwindow ())
					r_wnd_top (options_frame_getwindow (), is_enabled);
			}

			break;
		}

		case IDC_USECERTIFICATES_CHK:
		case IDC_USEOCSP_CHK:
		case IDC_USEHASHES_CHK:
		case IDC_USEAPPMONITOR_CHK:
		case IDC_AUTORULEWRITABLE_CHK:
		case IDC_USESTEALTHMODE_CHK:
		case IDC_INSTALLBOOTTIMEFILTERS_CHK:
		case IDC_EXCLUDEFROMCAPTURE_CHK:
		case IDC_DISABLEINTERNALRULES_CHK:
		case IDC_LOCKDOWNRESETONDISCONNECT_CHK:
		{
			options_security_set (hwnd, ctrl_id, r_ctrl_isbuttonchecked (hwnd, ctrl_id));
			break;
		}

		case IDC_LANGUAGE:
		{
			if (notify_code != CBN_SELCHANGE)
				break;

			r_locale_apply (hwnd, ctrl_id, 0);

			// the lists and choices of the pages are filled once: the options open again, at the
			// same place on this page, with everything in the new language
			options_frame_reopen (ctrl_id);

			break;
		}

		case IDC_PROTOCOLS_DEFAULT:
		case IDC_PROTOCOLS_SELECTALL:
		case IDC_PROTOCOLS_SELECTNONE:
		{
			LPARAM proto;

			if (ctrl_id == IDC_PROTOCOLS_DEFAULT)
			{
				editor_protocol_getdefault (protocols_offered);
			}
			else
			{
				for (INT i = 0; i < r_listview_getitemcount (hwnd, IDC_PROTOCOLS); i++)
				{
					proto = r_listview_getitemlparam (hwnd, IDC_PROTOCOLS, i);

					if (proto > 0 && proto < PROTOCOLS_COUNT)
						protocols_offered[proto] = (ctrl_id == IDC_PROTOCOLS_SELECTALL) && !editor_protocol_isextheader ((UINT8)proto);
				}
			}

			editor_protocol_save (protocols_offered);
			options_protocols_fill (hwnd);

			break;
		}

		case IDC_PROTOCOLS_HIDEUNCOMMON_CHK:
		case IDC_PROTOCOLS_GROUPBYSTATUS_CHK:
		{
			r_config_setboolean ((ctrl_id == IDC_PROTOCOLS_HIDEUNCOMMON_CHK) ? CFG_EDITOR_PROTOCOLS_HIDE_UNCOMMON : CFG_EDITOR_PROTOCOLS_GROUP_BY_STATUS, r_ctrl_isbuttonchecked (hwnd, ctrl_id), NULL);

			options_protocols_fill (hwnd);
			r_wnd_sendmessage (hwnd, 0, WM_SIZE, 0, 0); // column widths (options_resizecolumns)

			break;
		}

		case IDC_CONFIRMEXIT_CHK:
		{
			r_config_setboolean (CFG_CONFIRM_EXIT2, r_ctrl_isbuttonchecked (hwnd, ctrl_id), NULL);
			break;
		}

		case IDC_CONFIRMEXITTIMER_CHK:
		{
			r_config_setboolean (CFG_CONFIRM_EXIT_TIMER, r_ctrl_isbuttonchecked (hwnd, ctrl_id), NULL);
			break;
		}

		case IDC_CONFIRMLOGCLEAR_CHK:
		{
			for (ULONG_PTR i = 0; i < RTL_NUMBER_OF (s_confirm_logclear_keys); i++)
				r_config_setboolean (s_confirm_logclear_keys[i], r_ctrl_isbuttonchecked (hwnd, ctrl_id), NULL);

			break;
		}

		case IDC_CONFIRMALLOW_CHK:
		{
			r_config_setboolean (CFG_CONFIRM_ALLOW, r_ctrl_isbuttonchecked (hwnd, ctrl_id), NULL);
			break;
		}

		case IDC_CONFIRMMISSINGNONE_CHK:
		{
			r_config_setboolean (CFG_CONFIRM_MISSING_NONE, r_ctrl_isbuttonchecked (hwnd, ctrl_id), NULL);
			break;
		}

		case IDC_CONFIRMUNUSEDNONE_CHK:
		{
			r_config_setboolean (CFG_CONFIRM_UNUSED_NONE, r_ctrl_isbuttonchecked (hwnd, ctrl_id), NULL);
			break;
		}

		case IDC_TRAYICONENABLED_CHK:
		{
			options_interface_ontrayicon (hwnd, ctrl_id);
			break;
		}

		case IDC_TRAYICONSINGLECLICK_CHK:
		{
			r_config_setboolean (CFG_TRAY_ICON_SINGLE_CLICK, r_ctrl_isbuttonchecked (hwnd, ctrl_id), NULL);
			break;
		}

		case IDC_MINIMIZETOTRAY_CHK:
		{
			r_config_setboolean (CFG_MINIMIZE_TO_TRAY, r_ctrl_isbuttonchecked (hwnd, ctrl_id), NULL);
			break;
		}

		case IDC_CLOSETOTRAY_CHK:
		{
			r_config_setboolean (CFG_CLOSE_TO_TRAY, r_ctrl_isbuttonchecked (hwnd, ctrl_id), NULL);
			break;
		}

		// the same switch as 'Show "Current" tab' of the tab menu: the monitor and the tab
		case IDC_NETWORKMONITOR_CHK:
		{
			tabs_setnetworkshown (app_frame_gethwnd (), r_ctrl_isbuttonchecked (hwnd, ctrl_id));
			break;
		}

		case IDC_CHECKUPDATES_CHK:
		{
			updates_setautomatic (app_frame_gethwnd (), r_ctrl_isbuttonchecked (hwnd, ctrl_id));
			break;
		}

		case IDC_BACKUP_CHK:
		{
			options_general_onbackup (hwnd, ctrl_id, is_postmessage);
			break;
		}

		case IDC_SAVEAPPSWITHENVIRONMENT_CHK:
		{
			r_config_setboolean (CFG_SAVE_APPS_WITH_ENVIRONMENT, r_ctrl_isbuttonchecked (hwnd, ctrl_id), NULL);
			break;
		}

		case IDC_INSTALLBOOTTIMEOUTBOUND_CHK:
		{
			options_rules_onboottimeoutbound (hwnd, ctrl_id);
			break;
		}

		case IDC_LOADONSTARTUP_CHK:
		case IDC_STARTMINIMIZED_CHK:
		case IDC_SKIPUACWARNING_CHK:
		case IDC_ENABLEFILTERSONSTARTUP_CHK:
		case IDC_PURGEMISSINGAPPSONSTARTUP_CHK:
		case IDC_PURGEMISSINGUWPONSTARTUP_CHK:
		case IDC_PURGEMISSINGSERVICESONSTARTUP_CHK:
		case IDC_RULE_BLOCKOUTBOUND:
		case IDC_RULE_BLOCKINBOUND:
		case IDC_RULE_ALLOWLOOPBACK:
		case IDC_RULE_ALLOW6TO4:
		case IDC_USENETWORKRESOLUTION_CHK:
		case IDC_AUTOREMOVEUNUSED_CHK:
		case IDC_FILTERSOFF_AUTORULES_CHK:
		case IDC_FILTERSOFF_APPMONITOR_CHK:
		case IDC_FILTERSOFF_NEWAPPS_CHK:
		{
			HWND hmain = app_frame_gethwnd ();

			if (hmain)
				config_apply (hmain, hwnd, ctrl_id);

			break;
		}

		case IDC_OPTIONSICONS_CHK:
		{
			options_frame_seticons (r_ctrl_isbuttonchecked (hwnd, ctrl_id));
			break;
		}

		// view settings the main window's own command handler applies (config, menu check
		// mark, redraw); afterwards the box shows what was really stored
		case IDC_SHOWSEARCHBAR_CHK:
		case IDC_HIDELOOPBACKCONNECTIONS_CHK:
		{
			HWND hmain = app_frame_gethwnd ();

			if (hmain)
				options_applyviewoption (hmain, hwnd, ctrl_id);

			break;
		}

		case IDC_ENABLELOG_CHK:
		{
			options_logging_onenablelog (hwnd, ctrl_id, is_postmessage);
			break;
		}

		case IDC_ENABLEUILOG_CHK:
		{
			r_config_setboolean (CFG_LOG_UI_ENABLED, r_ctrl_isbuttonchecked (hwnd, ctrl_id), NULL);

			logview_resetemptytext (app_frame_gethwnd ());

			break;
		}

		case IDC_LOGPATH:
		case IDC_ERRORLOGPATH:
		case IDC_LOGVIEWER:
		case IDC_CRASHPATH:
		{
			// only a typed text: the shown default must not become a stored path. Text set by
			// code (init, browse, reset) goes through WM_SETTEXT, which clears the flag
			if (notify_code == EN_KILLFOCUS && SendDlgItemMessageW (hwnd, ctrl_id, EM_GETMODIFY, 0, 0))
			{
				options_logging_savepath (hwnd, ctrl_id);

				SendDlgItemMessageW (hwnd, ctrl_id, EM_SETMODIFY, FALSE, 0);
			}

			break;
		}

		case IDC_LOGPATH_BTN:
		case IDC_ERRORLOGPATH_BTN:
		case IDC_LOGVIEWER_BTN:
		case IDC_CRASHPATH_BTN:
		{
			options_logging_browselogpath (hwnd, ctrl_id);
			break;
		}

		case IDC_LOGSIZELIMIT_CTRL:
		{
			if (notify_code != EN_KILLFOCUS)
				break;

			r_config_setlong (CFG_LOG_SIZE_LIMIT_KB, r_updown_getvalue (hwnd, IDC_LOGSIZELIMIT) * 1024, NULL);

			break;
		}

		case IDC_ERRORLOGSIZELIMIT_CTRL:
		{
			if (notify_code != EN_KILLFOCUS)
				break;

			r_config_setlong (CFG_ERROR_LOG_SIZE_LIMIT_KB, r_updown_getvalue (hwnd, IDC_ERRORLOGSIZELIMIT) * 1024, NULL);

			break;
		}

		case IDC_CRASHDUMPSRETENTION:
		{
			if (notify_code == CBN_SELCHANGE)
			{
				options_savecombobox (hwnd, ctrl_id, CFG_CRASH_DUMPS_RETENTION_DAYS);
				options_logging_updatecrashdumpsbuttons (hwnd);
			}

			break;
		}

		case IDC_BLOCKLISTUPDATEINTERVAL:
		{
			if (notify_code != CBN_SELCHANGE)
				break;

			if (!options_savecombobox (hwnd, ctrl_id, CFG_BLOCKLIST_UPDATE_INTERVAL))
				break;

			blocklist_checkschedule (FALSE);

			break;
		}

		case IDC_BLOCKLISTSOURCES_UPDATENOW:
		{
			blocklist_updateasync ();

			editor_enablebuttonicon (hwnd, IDC_BLOCKLISTSOURCES_UPDATENOW, IDP_UPDATE, IDP_UPDATE_GREY, FALSE);

			break;
		}

		case IDC_BLOCKLISTSOURCES_ADD:
		{
			options_blocklist_addsource (hwnd);
			break;
		}

		case IDC_BLOCKLISTSOURCES_REMOVE:
		{
			options_blocklist_removesource (hwnd);
			break;
		}

		case IDC_BLOCKLISTSOURCES_OPENFOLDER:
		{
			options_blocklist_openfolder ();
			break;
		}

		case IDC_BLOCKLISTSOURCES_COPY:
		{
			options_blocklist_copyselected (hwnd);

			break;
		}

		case IDC_SEARCHSERVICES_ADD:
		case IDC_SEARCHSERVICES_EDIT:
		case IDC_SEARCHSERVICES_REMOVE:
		{
			options_search_searchservices_change (hwnd, ctrl_id == IDC_SEARCHSERVICES_EDIT, ctrl_id == IDC_SEARCHSERVICES_REMOVE);
			break;
		}

		case IDC_SEARCHSERVICES_MOVEUP:
		case IDC_SEARCHSERVICES_MOVEDOWN:
		{
			options_search_searchservices_move (hwnd, ctrl_id == IDC_SEARCHSERVICES_MOVEDOWN);
			break;
		}

		case IDC_LOGLEVEL:
		{
			if (!is_postmessage && notify_code != CBN_SELCHANGE)
				break;

			options_logging_onloglevel (hwnd, ctrl_id, is_postmessage);

			break;
		}

		case IDC_OPENCRASHFOLDER:
		{
			PR_STRING crash_dir = r_app_getcrashdirectory (FALSE);

			if (crash_dir)
				r_shell_opendefault (crash_dir->buffer);

			break;
		}

		case IDC_PURGECRASHDUMPSNOW:
		{
			INT item_id;
			LONG retention_days;

			item_id = r_combobox_getcurrentitem (hwnd, IDC_CRASHDUMPSRETENTION);

			if (item_id == CB_ERR)
				break;

			retention_days = (LONG)r_combobox_getitemlparam (hwnd, IDC_CRASHDUMPSRETENTION, item_id);

			crash_purgedumps (retention_days);

			options_logging_updatecrashdumpsbuttons (hwnd);

			break;
		}

		case IDC_THEME_SYSTEM:
		case IDC_THEME_LIGHT:
		case IDC_THEME_DARK:
		{
			HWND hmain;

			if (notify_code != BN_CLICKED)
				break;

			ctrl_redrawsegments (hwnd, IDC_THEME_SYSTEM, IDC_THEME_DARK);

			hmain = app_frame_gethwnd ();

			// the parts in the order of THEME_MODE_*
			if (hmain && mainwnd_theme_getmode () != ctrl_id - IDC_THEME_SYSTEM)
				mainwnd_theme_setmode (hmain, ctrl_id - IDC_THEME_SYSTEM);

			break;
		}

		case IDC_USERRULES_VIEW:
		{
			LPARAM view;
			HWND hmain;
			INT item_id;

			if (notify_code != CBN_SELCHANGE)
				break;

			item_id = r_combobox_getcurrentitem (hwnd, ctrl_id);

			if (item_id == CB_ERR)
				break;

			view = r_combobox_getitemlparam (hwnd, ctrl_id, item_id);
			hmain = app_frame_gethwnd ();

			if (hmain && view >= USERRULES_VIEW_COMBINED && view < USERRULES_VIEW_COUNT)
			{
				config_set (hmain, hwnd, IDM_USERRULES_VIEW_COMBINED + (INT)view, TRUE);

				userrules_showtab (hmain);
			}

			break;
		}

		case IDC_COLORSTYLE:
		{
			INT item_id;

			if (notify_code != CBN_SELCHANGE)
				break;

			item_id = r_combobox_getcurrentitem (hwnd, ctrl_id);

			if (item_id == CB_ERR)
				break;

			options_interface_colorstyle_set (item_id == 1);

			break;
		}

		case IDC_STARTTAB:
		{
			INT item_id;
			ULONG_PTR index;

			if (notify_code != CBN_SELCHANGE)
				break;

			item_id = r_combobox_getcurrentitem (hwnd, ctrl_id);

			if (item_id == CB_ERR)
				break;

			index = (ULONG_PTR)r_combobox_getitemlparam (hwnd, ctrl_id, item_id);

			if (index < RTL_NUMBER_OF (s_starttab_list))
				r_config_setstring (CFG_START_TAB, s_starttab_list[index].name, NULL);

			break;
		}

		case IDC_APPMONITORACTION:
		{
			INT item_id;

			if (notify_code != CBN_SELCHANGE)
				break;

			item_id = r_combobox_getcurrentitem (hwnd, ctrl_id);

			if (item_id != CB_ERR)
				options_security_set (hwnd, ctrl_id, !!r_combobox_getitemlparam (hwnd, ctrl_id, item_id));

			break;
		}

		case IDC_OPENBACKUPFOLDER:
		{
			options_general_openbackupfolder ();
			break;
		}

		case IDC_BACKUPNOW:
		{
			rulesfile_backupnow (hwnd);
			options_general_updatebackupbuttons (hwnd);

			break;
		}

		case IDC_DATALOCATION_SWITCH:
		{
			datalocation_switch (hwnd);
			break;
		}

		case IDC_ENABLENOTIFICATIONS_CHK:
		{
			options_notifications_onenablenotifications (hwnd, ctrl_id, is_postmessage);
			break;
		}

		case IDC_NOTIFICATIONSOUND_CHK:
		{
			options_notifications_onnotificationsound (hwnd, ctrl_id, is_postmessage);
			break;
		}

		case IDC_NOTIFICATIONFULLSCREENSILENTMODE_CHK:
		{
			r_config_setboolean (CFG_NOTIFICATIONS_FULLSCREEN_SILENT_MODE, r_ctrl_isbuttonchecked (hwnd, ctrl_id), NULL);

			toolbar_setnotifystate (r_config_getboolean (CFG_NOTIFICATIONS_ENABLED, TRUE, NULL));

			break;
		}

		case IDC_NOTIFICATIONPOSITION_CENTER:
		case IDC_NOTIFICATIONPOSITION_CORNER:
		case IDC_NOTIFICATIONPOSITION_CUSTOM:
		{
			ctrl_redrawsegments (hwnd, IDC_NOTIFICATIONPOSITION_CENTER, IDC_NOTIFICATIONPOSITION_CUSTOM);

			options_notifications_onnotificationposition (hwnd);
			break;
		}

		case IDC_NOTIFICATIONVIEW_DETAILED:
		case IDC_NOTIFICATIONVIEW_COMPACT:
		{
			ctrl_redrawsegments (hwnd, IDC_NOTIFICATIONVIEW_DETAILED, IDC_NOTIFICATIONVIEW_COMPACT);

			options_notifications_onnotificationview (hwnd);
			break;
		}

		case IDC_NOTIFICATIONTIMEOUT_CTRL:
		{
			if (notify_code == EN_KILLFOCUS)
				r_config_setlong (CFG_NOTIFICATIONS_TIMEOUT, r_updown_getvalue (hwnd, IDC_NOTIFICATIONTIMEOUT), NULL);

			break;
		}

		case IDC_EXCLUDESTEALTH_CHK:
		{
			r_config_setboolean (CFG_EXCLUDE_STEALTH, r_ctrl_isbuttonchecked (hwnd, ctrl_id), NULL);
			break;
		}

		case IDC_EXCLUDECLASSIFYALLOW_CHK:
		{
			r_config_setboolean (CFG_EXCLUDE_CLASSIFY_ALLOW, r_ctrl_isbuttonchecked (hwnd, ctrl_id), NULL);

			netevents_setoption (wfp_getenginehandle ());

			break;
		}

		case IDC_EXCLUDEBLOCKLIST_CHK:
		{
			r_config_setboolean (CFG_EXCLUDE_BLOCKLIST, r_ctrl_isbuttonchecked (hwnd, ctrl_id), NULL);
			break;
		}

		case IDC_EXCLUDECUSTOM_CHK:
		{
			r_config_setboolean (CFG_EXCLUDE_CUSTOM_RULES, r_ctrl_isbuttonchecked (hwnd, ctrl_id), NULL);
			break;
		}

		case IDC_NOTIFYAUTORULES_CHK:
		{
			r_config_setboolean (CFG_NOTIFICATIONS_AUTO_RULES, r_ctrl_isbuttonchecked (hwnd, ctrl_id), NULL);
			break;
		}

		case IDC_NOTIFYNEWVERSION_CHK:
		{
			r_config_setboolean (CFG_NOTIFICATIONS_NEW_VERSION, r_ctrl_isbuttonchecked (hwnd, ctrl_id), NULL);
			break;
		}

		case IDC_EXCLUDEINBOUND_CHK:
		{
			r_config_setboolean (CFG_EXCLUDE_INBOUND, r_ctrl_isbuttonchecked (hwnd, ctrl_id), NULL);

			netevents_setoption (wfp_getenginehandle ());

			break;
		}
	}
}

// goes through the handler a click would run, so its side effects happen as usual; a checkbox
// is only touched when it differs from its default, the boxes mirror what is stored
static VOID options_resetcheck (
	_In_ HWND hwnd,
	_In_ INT ctrl_id,
	_In_ BOOLEAN default_value
)
{
	if (!GetDlgItem (hwnd, ctrl_id) || r_ctrl_isbuttonchecked (hwnd, ctrl_id) == default_value)
		return;

	r_ctrl_checkbutton (hwnd, ctrl_id, default_value);

	r_ctrl_sendcommand (hwnd, ctrl_id, 0);
}

static VOID options_resetcombo (
	_In_ HWND hwnd,
	_In_ INT ctrl_id,
	_In_ LPARAM default_value
)
{
	HWND hctrl;

	hctrl = GetDlgItem (hwnd, ctrl_id);

	if (!hctrl || !r_combobox_setcurrentitembylparam (hwnd, ctrl_id, default_value))
		return;

	SendMessageW (hwnd, WM_COMMAND, MAKEWPARAM (ctrl_id, CBN_SELCHANGE), (LPARAM)hctrl);
}

// up-down number: the value goes through the edit field's EN_KILLFOCUS handler
static VOID options_resetnumber (
	_In_ HWND hwnd,
	_In_ INT updown_id,
	_In_ INT edit_id,
	_In_ LONG default_value
)
{
	if (!GetDlgItem (hwnd, updown_id))
		return;

	r_updown_setvalue (hwnd, updown_id, default_value);

	SendMessageW (hwnd, WM_COMMAND, MAKEWPARAM (edit_id, EN_KILLFOCUS), (LPARAM)GetDlgItem (hwnd, edit_id));
}

static VOID options_resetpage (
	_In_ HWND hwnd,
	_In_ INT dialog_id,
	_In_ BOOLEAN is_resetall
)
{
	switch (dialog_id)
	{
		case IDD_OPTIONS_GENERAL:
		{
			options_resetcheck (hwnd, IDC_LOADONSTARTUP_CHK, FALSE);
			options_resetcheck (hwnd, IDC_STARTMINIMIZED_CHK, FALSE);
			options_resetcheck (hwnd, IDC_SKIPUACWARNING_CHK, FALSE);
			options_resetcheck (hwnd, IDC_ENABLEFILTERSONSTARTUP_CHK, FALSE);
			options_resetcheck (hwnd, IDC_LOCKDOWNRESETONDISCONNECT_CHK, TRUE);
			options_resetcheck (hwnd, IDC_PURGEMISSINGAPPSONSTARTUP_CHK, FALSE);
			options_resetcheck (hwnd, IDC_PURGEMISSINGUWPONSTARTUP_CHK, FALSE);
			options_resetcheck (hwnd, IDC_PURGEMISSINGSERVICESONSTARTUP_CHK, FALSE);
			options_resetcheck (hwnd, IDC_AUTOREMOVEUNUSED_CHK, FALSE);
			options_resetcombo (hwnd, IDC_STARTTAB, 0); // "Apps"

			options_resetcheck (hwnd, IDC_CHECKUPDATES_CHK, FALSE);

			options_resetcheck (hwnd, IDC_BACKUP_CHK, FALSE);

			break;
		}

		case IDD_OPTIONS_INTERFACE:
		{
			PITEM_COLOR ptr_clr = NULL;
			ULONG_PTR enum_key = 0;

			options_resetcheck (hwnd, IDC_ALWAYSONTOP_CHK, FALSE);
			options_resetcheck (hwnd, IDC_EXCLUDEFROMCAPTURE_CHK, FALSE);

			if (GetDlgItem (hwnd, IDC_THEME_SYSTEM) && !r_ctrl_isbuttonchecked (hwnd, IDC_THEME_SYSTEM))
			{
				r_ctrl_checkradio (hwnd, IDC_THEME_SYSTEM, IDC_THEME_DARK, IDC_THEME_SYSTEM);

				SendMessageW (hwnd, WM_COMMAND, MAKEWPARAM (IDC_THEME_SYSTEM, BN_CLICKED), (LPARAM)GetDlgItem (hwnd, IDC_THEME_SYSTEM));
			}

			options_resetcheck (hwnd, IDC_SHOWSEARCHBAR_CHK, TRUE);
			options_resetcheck (hwnd, IDC_OPTIONSICONS_CHK, TRUE);
			options_resetcheck (hwnd, IDC_CONFIRMEXIT_CHK, TRUE);
			options_resetcheck (hwnd, IDC_CONFIRMEXITTIMER_CHK, TRUE);
			options_resetcheck (hwnd, IDC_CONFIRMLOGCLEAR_CHK, TRUE);
			options_resetcheck (hwnd, IDC_CONFIRMALLOW_CHK, TRUE);
			options_resetcheck (hwnd, IDC_CONFIRMMISSINGNONE_CHK, TRUE);
			options_resetcheck (hwnd, IDC_CONFIRMUNUSEDNONE_CHK, TRUE);
			options_resetcheck (hwnd, IDC_TRAYICONENABLED_CHK, TRUE);
			options_resetcheck (hwnd, IDC_TRAYICONSINGLECLICK_CHK, TRUE);
			options_resetcheck (hwnd, IDC_MINIMIZETOTRAY_CHK, TRUE);
			options_resetcheck (hwnd, IDC_CLOSETOTRAY_CHK, TRUE);

			if (GetDlgItem (hwnd, IDC_USERRULES_VIEW) && app_frame_gethwnd ())
			{
				config_set (app_frame_gethwnd (), hwnd, IDM_USERRULES_MOVE, TRUE);
				config_set (app_frame_gethwnd (), hwnd, IDM_USERRULES_VIEW_COMBINED, TRUE);
			}

			while (r_obj_enumhashtable (g_colors_table, (PVOID_PTR)&ptr_clr, NULL, &enum_key))
			{
				r_config_setstring (ptr_clr->config_name->buffer, NULL, CFG_SECTION_COLORS);
				r_config_setstring (ptr_clr->config_value->buffer, NULL, CFG_SECTION_COLORS);
			}

			r_config_setstring (CFG_HIGHLIGHT_STRIPES, NULL, NULL);

			options_interface_colorstyle_checkmenu (GetMenu (app_frame_gethwnd ()));
			options_interface_inithighlighting (hwnd);
			options_interface_redrawmainlist ();

			break;
		}

		case IDD_OPTIONS_RULES:
		{
			// dependent boxes before the ones they depend on
			options_resetcheck (hwnd, IDC_INSTALLBOOTTIMEOUTBOUND_CHK, FALSE);
			options_resetcheck (hwnd, IDC_INSTALLBOOTTIMEFILTERS_CHK, TRUE);
			options_resetcheck (hwnd, IDC_USEOCSP_CHK, FALSE);
			options_resetcheck (hwnd, IDC_USECERTIFICATES_CHK, TRUE);
			options_resetcheck (hwnd, IDC_USEAPPMONITOR_CHK, FALSE);
			options_resetcheck (hwnd, IDC_USEHASHES_CHK, FALSE);
			options_resetcombo (hwnd, IDC_APPMONITORACTION, (LPARAM)TRUE);
			options_resetcheck (hwnd, IDC_AUTORULEWRITABLE_CHK, TRUE);

			options_resetcheck (hwnd, IDC_FILTERSOFF_AUTORULES_CHK, TRUE);
			options_resetcheck (hwnd, IDC_FILTERSOFF_APPMONITOR_CHK, TRUE);
			options_resetcheck (hwnd, IDC_FILTERSOFF_NEWAPPS_CHK, TRUE);

			options_resetcheck (hwnd, IDC_RULE_BLOCKOUTBOUND, TRUE);
			options_resetcheck (hwnd, IDC_RULE_BLOCKINBOUND, TRUE);
			options_resetcheck (hwnd, IDC_RULE_ALLOWLOOPBACK, TRUE);
			options_resetcheck (hwnd, IDC_RULE_ALLOW6TO4, TRUE);
			options_resetcheck (hwnd, IDC_USESTEALTHMODE_CHK, TRUE);

			options_resetcheck (hwnd, IDC_USENETWORKRESOLUTION_CHK, TRUE);
			options_resetcheck (hwnd, IDC_NETWORKMONITOR_CHK, TRUE);
			options_resetcheck (hwnd, IDC_HIDELOOPBACKCONNECTIONS_CHK, FALSE);
			options_resetcheck (hwnd, IDC_SAVEAPPSWITHENVIRONMENT_CHK, TRUE);
			options_resetcheck (hwnd, IDC_DISABLEINTERNALRULES_CHK, FALSE);

			break;
		}

		case IDD_OPTIONS_PROTOCOLS:
		{
			options_resetcheck (hwnd, IDC_PROTOCOLS_HIDEUNCOMMON_CHK, TRUE);
			options_resetcheck (hwnd, IDC_PROTOCOLS_GROUPBYSTATUS_CHK, TRUE);

			protocols_sort_column = -1;
			protocols_sort_descend = FALSE;

			// IDC_PROTOCOLS_DEFAULT has no button of its own, the page reset uses its command
			r_ctrl_sendcommand (hwnd, IDC_PROTOCOLS_DEFAULT, 0);

			break;
		}

		case IDD_OPTIONS_BLOCKLIST_SOURCES:
		{
			// the sources first: their question can still cancel the whole reset
			if (!options_blocklist_reset (hwnd, is_resetall))
				break;

			blocklist_sort.column = -1;
			blocklist_sort.is_descend = FALSE;

			options_listsort_apply (hwnd, &blocklist_sort);

			options_resetcombo (hwnd, IDC_BLOCKLISTUPDATEINTERVAL, 0);
			break;
		}

		case IDD_OPTIONS_NOTIFICATIONS:
		{
			options_resetcheck (hwnd, IDC_ENABLENOTIFICATIONS_CHK, TRUE);
			options_resetcheck (hwnd, IDC_NOTIFICATIONSOUND_CHK, TRUE);
			options_resetcheck (hwnd, IDC_NOTIFICATIONFULLSCREENSILENTMODE_CHK, FALSE);

			if (r_ctrl_isradiochecked (hwnd, IDC_NOTIFICATIONPOSITION_CENTER, IDC_NOTIFICATIONPOSITION_CUSTOM) != IDC_NOTIFICATIONPOSITION_CENTER)
			{
				r_ctrl_checkradio (hwnd, IDC_NOTIFICATIONPOSITION_CENTER, IDC_NOTIFICATIONPOSITION_CUSTOM, IDC_NOTIFICATIONPOSITION_CENTER);

				options_notifications_onnotificationposition (hwnd);
			}

			if (r_ctrl_isradiochecked (hwnd, IDC_NOTIFICATIONVIEW_DETAILED, IDC_NOTIFICATIONVIEW_COMPACT) != IDC_NOTIFICATIONVIEW_DETAILED)
			{
				r_ctrl_checkradio (hwnd, IDC_NOTIFICATIONVIEW_DETAILED, IDC_NOTIFICATIONVIEW_COMPACT, IDC_NOTIFICATIONVIEW_DETAILED);

				options_notifications_onnotificationview (hwnd);
			}

			options_resetnumber (hwnd, IDC_NOTIFICATIONTIMEOUT, IDC_NOTIFICATIONTIMEOUT_CTRL, NOTIFY_TIMEOUT_DEFAULT);

			options_resetcheck (hwnd, IDC_EXCLUDEBLOCKLIST_CHK, TRUE);
			options_resetcheck (hwnd, IDC_EXCLUDECUSTOM_CHK, TRUE);
			options_resetcheck (hwnd, IDC_NOTIFYAUTORULES_CHK, FALSE);
			options_resetcheck (hwnd, IDC_NOTIFYNEWVERSION_CHK, TRUE);

			break;
		}

		case IDD_OPTIONS_LOGGING:
		{
			PR_STRING path;

			options_resetcheck (hwnd, IDC_ENABLELOG_CHK, FALSE);
			options_resetcheck (hwnd, IDC_ENABLEUILOG_CHK, FALSE);
			options_resetcheck (hwnd, IDC_EXCLUDESTEALTH_CHK, TRUE);
			options_resetcheck (hwnd, IDC_EXCLUDECLASSIFYALLOW_CHK, TRUE);
			options_resetcheck (hwnd, IDC_EXCLUDEINBOUND_CHK, FALSE);

			options_resetcombo (hwnd, IDC_LOGLEVEL, (LPARAM)LOG_LEVEL_DISABLED);
			options_resetcombo (hwnd, IDC_CRASHDUMPSRETENTION, (LPARAM)CRASHDUMPS_RETENTION_DEFAULT);

			options_resetnumber (hwnd, IDC_LOGSIZELIMIT, IDC_LOGSIZELIMIT_CTRL, LOG_SIZE_LIMIT_DEFAULT / 1024); // MB in the ui
			options_resetnumber (hwnd, IDC_ERRORLOGSIZELIMIT, IDC_ERRORLOGSIZELIMIT_CTRL, ERRORLOG_SIZE_LIMIT_DEFAULT / 1024);

			// paths: not set means the default location
			r_config_setstring (CFG_LOG_PATH, NULL, NULL);
			r_config_setstring (CFG_ERROR_LOG_PATH, NULL, NULL);
			r_config_setstring (CFG_LOG_VIEWER, NULL, NULL);

			logfile_postfilestate ();
			r_config_setstring (CFG_CRASH_DUMPS_PATH, NULL, NULL);

			path = logfile_getpath ();

			if (path)
			{
				r_ctrl_setstring (hwnd, IDC_LOGPATH, path->buffer);

				r_obj_dereference (path);
			}

			path = r_app_getlogpath ();

			if (path)
			{
				r_ctrl_setstring (hwnd, IDC_ERRORLOGPATH, path->buffer);

				r_obj_dereference (path);
			}

			path = r_config_getstringexpand (CFG_LOG_VIEWER, LOG_VIEWER_DEFAULT, NULL);

			if (path)
			{
				r_ctrl_setstring (hwnd, IDC_LOGVIEWER, path->buffer);

				r_obj_dereference (path);
			}

			path = r_app_getcrashdirectory (FALSE);

			if (path)
				r_ctrl_setstring (hwnd, IDC_CRASHPATH, path->buffer);

			options_logging_updatecrashdumpsbuttons (hwnd);

			break;
		}

		case IDD_OPTIONS_SEARCH:
		{
			searchservices_sort.column = -1;
			searchservices_sort.is_descend = FALSE;

			searchservice_resetlist ();
			options_search_searchservices_fill (hwnd);

			break;
		}

		case IDD_OPTIONS_SECURITY:
		{
			// its switches are reset with their usual pages; a running emergency mode keeps its end
			r_config_setstring (CFG_LOCKDOWN_AUTO_REVERT, NULL, NULL);

			break;
		}

		case IDD_OPTIONS_SHORTCUTS:
		{
			shortcuts_page_reset (hwnd);
			break;
		}
	}
}

INT_PTR CALLBACK options_dlgproc (
	_In_ HWND hwnd,
	_In_ UINT msg,
	_In_ WPARAM wparam,
	_In_ LPARAM lparam
)
{
	switch (msg)
	{
		case RM_INITIALIZE:
		{
			options_initpage (hwnd, (INT)wparam);
			break;
		}

		case RM_LOCALIZE:
		{
			options_localizepage (hwnd, (INT)wparam);
			break;
		}

		case RM_CONFIG_RESET:
		{
			options_resetpage (hwnd, (INT)wparam, !!lparam);
			break;
		}

		case RM_CONFIG_RESET_HINT:
		{
			if ((INT)wparam == IDD_OPTIONS_BLOCKLIST_SOURCES && lparam)
				r_str_copy ((LPWSTR)lparam, RM_CONFIG_RESET_HINT_LENGTH, r_locale_getstring (IDS_RESETBLOCKLIST_HINT));

			break;
		}

		case WM_SIZE:
		{
			options_resizecolumns (hwnd);
			break;
		}

		case WM_MOUSEWHEEL:
		{
			if (!options_scroll_onwheel (hwnd, wparam))
				break;

			SetWindowLongPtrW (hwnd, DWLP_MSGRESULT, 0);

			return TRUE;
		}

		case WM_DPICHANGED_BEFOREPARENT:
		{
			options_scroll_reset (hwnd);
			break;
		}

		case WM_VSCROLL:
		case WM_HSCROLL:
		{
			INT ctrl_id;

			// lparam 0: the scroll bar of the page itself
			if (msg == WM_VSCROLL && !lparam)
			{
				options_scroll_onscroll (hwnd, wparam);

				return TRUE;
			}

			ctrl_id = GetDlgCtrlID ((HWND)lparam);

			if (ctrl_id == IDC_LOGSIZELIMIT)
			{
				r_config_setlong (CFG_LOG_SIZE_LIMIT_KB, r_updown_getvalue (hwnd, ctrl_id) * 1024, NULL);
			}
			else if (ctrl_id == IDC_ERRORLOGSIZELIMIT)
			{
				r_config_setlong (CFG_ERROR_LOG_SIZE_LIMIT_KB, r_updown_getvalue (hwnd, ctrl_id) * 1024, NULL);
			}
			else if (ctrl_id == IDC_NOTIFICATIONTIMEOUT)
			{
				r_config_setlong (CFG_NOTIFICATIONS_TIMEOUT, r_updown_getvalue (hwnd, ctrl_id), NULL);
			}

			break;
		}

		case WM_DESTROY:
		{
			if (hwnd == hwnd_blocklist_page)
				hwnd_blocklist_page = NULL;

			options_scroll_forget (hwnd);

			editor_destroybuttonicon (hwnd, IDC_LOGVIEWER_BTN);
			editor_destroybuttonicon (hwnd, IDC_LOGPATH_BTN);
			editor_destroybuttonicon (hwnd, IDC_ERRORLOGPATH_BTN);
			editor_destroybuttonicon (hwnd, IDC_CRASHPATH_BTN);
			editor_destroybuttonicon (hwnd, IDC_OPENCRASHFOLDER);
			editor_destroybuttonicon (hwnd, IDC_PURGECRASHDUMPSNOW);
			editor_destroybuttonicon (hwnd, IDC_OPENBACKUPFOLDER);
			editor_destroybuttonicon (hwnd, IDC_BACKUPNOW);
			editor_destroybuttonicon (hwnd, IDC_DATALOCATION_SWITCH);

			// the line count of the data location sentence (options_general_fitdatalocation)
			if (GetDlgItem (hwnd, IDC_DATALOCATION_STATE))
				RemovePropW (GetDlgItem (hwnd, IDC_DATALOCATION_STATE), L"r_lines");

			editor_destroybuttonicon (hwnd, IDC_PROTOCOLS_SELECTALL);
			editor_destroybuttonicon (hwnd, IDC_PROTOCOLS_SELECTNONE);
			editor_destroybuttonicon (hwnd, IDC_SEARCHSERVICES_ADD);
			editor_destroybuttonicon (hwnd, IDC_SEARCHSERVICES_EDIT);
			editor_destroybuttonicon (hwnd, IDC_SEARCHSERVICES_REMOVE);
			editor_destroybuttonicon (hwnd, IDC_BLOCKLISTSOURCES_ADD);
			editor_destroybuttonicon (hwnd, IDC_BLOCKLISTSOURCES_REMOVE);
			editor_destroybuttonicon (hwnd, IDC_BLOCKLISTSOURCES_OPENFOLDER);
			editor_destroybuttonicon (hwnd, IDC_BLOCKLISTSOURCES_UPDATENOW);
			editor_destroybuttonicon (hwnd, IDC_SHORTCUTS_CHANGE);
			editor_destroybuttonicon (hwnd, IDC_SHORTCUTS_REMOVE);

			RemovePropW (hwnd, L"bwall_searchtips");
			RemovePropW (hwnd, OPTIONS_PROP_TIPS);

			options_security_destroywarnings (hwnd);

			shortcuts_page_destroy (hwnd);


			{
				HFONT hfont = (HFONT)RemovePropW (hwnd, L"bwall_arrowfont");

				if (hfont)
					DeleteObject (hfont);
			}

			break;
		}

		case WM_NOTIFY:
		{
			return options_onnotify (hwnd, lparam);
		}

		case WM_CONTEXTMENU:
		{
			HWND hlist = GetDlgItem (hwnd, IDC_COLORS);

			if (hlist && (HWND)wparam == hlist && options_interface_showcolorsmenu (hwnd, hlist, lparam))
				return TRUE;

			hlist = GetDlgItem (hwnd, IDC_BLOCKLISTSOURCES);

			// the context menu key or Shift+F10 (the list sends NM_RCLICK only for the mouse)
			if (hlist && (HWND)wparam == hlist && GET_X_LPARAM (lparam) == -1 && GET_Y_LPARAM (lparam) == -1)
			{
				NMITEMACTIVATE nmia = {0};
				POINT point;

				nmia.hdr.hwndFrom = hlist;
				nmia.hdr.idFrom = IDC_BLOCKLISTSOURCES;
				nmia.hdr.code = NM_RCLICK;
				nmia.iItem = r_listview_getkeyboardmenuitem (hlist, &point);
				nmia.iSubItem = INT_ERROR;

				options_blocklist_showmenu (hwnd, &nmia, &point);

				return TRUE;
			}

			break;
		}

		case WM_COMMAND:
		{
			options_oncommand (hwnd, LOWORD (wparam), HIWORD (wparam), lparam);
			break;
		}
	}

	return FALSE;
}
