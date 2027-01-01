// Copyright (c) 2027 Bolle - https://github.com/Bolle1987
// simplewall: Copyright (c) 2016-2026 Henry++

#include "lib/routine.h"
#include "ui/commands.h"
#include "res/resource.h"
#include "app/app_frame.h"
#include "app/main.h"
#include "app/messagebox.h"
#include "core/appinfo.h"
#include "core/apptimer.h"
#include "core/blocklist.h"
#include "core/config_keys.h"
#include "core/logfile.h"
#include "core/model.h"
#include "core/netaddr.h"
#include "core/rules_xml.h"
#include "core/rulesfile.h"
#include "core/state.h"
#include "wfp/netevents.h"
#include "wfp/wfp.h"
#include "ui/about.h"
#include "ui/config.h"
#include "ui/editor/autoruleui.h"
#include "ui/editor/editor.h"
#include "ui/help.h"
#include "ui/imagelists.h"
#include "ui/listview.h"
#include "ui/lockdown.h"
#include "ui/logview.h"
#include "ui/mainwnd.h"
#include "ui/menus.h"
#include "ui/netmon.h"
#include "ui/notifications.h"
#include "ui/options/options.h"
#include "ui/options/options_blocklist.h"
#include "ui/options/options_frame.h"
#include "ui/options/options_interface.h"
#include "ui/remoteguard.h"
#include "ui/search.h"
#include "ui/searchservice.h"
#include "ui/shortcuts.h"
#include "ui/tabs.h"
#include "ui/theme/theme.h"
#include "ui/toolbar.h"
#include "ui/trusted.h"
#include "ui/updates.h"
#include "ui/userrules.h"
#include "ui/workitems.h"

// the retry limit counts attempts, not wall-clock time
#define TRAYSTART_RETRY_MSEC (1 * 1000)
#define TRAYSTART_RETRY_MAX 180

// Require two Esc presses within this interval when the search field does not have focus.
#define ESC_HIDE_MSEC 1000

static LONG s_traystart_retry_count = 0;

VOID commands_setnotifications (
	_In_ HWND hwnd,
	_In_ BOOLEAN is_enabled,
	_In_ INT is_fullscreensilent
)
{
	HWND hoptions;
	HWND hnotify;
	HWND hpage;

	r_config_setboolean (CFG_NOTIFICATIONS_ENABLED, is_enabled, NULL);

	if (is_fullscreensilent != INT_ERROR)
		r_config_setboolean (CFG_NOTIFICATIONS_FULLSCREEN_SILENT_MODE, !!is_fullscreensilent, NULL);

	toolbar_setnotifystate (is_enabled);

	hnotify = notifications_getwindow (NULL);

	if (hnotify)
		notifications_refresh (hnotify);

	// the page "Notifications" of open options (its pages are the direct children of the window):
	// the boxes as stored, the controls that depend on them follow without storing again (WM_APP)
	hoptions = options_frame_getwindow ();

	if (!hoptions)
		return;

	for (hpage = GetWindow (hoptions, GW_CHILD); hpage; hpage = GetWindow (hpage, GW_HWNDNEXT))
	{
		if (!GetDlgItem (hpage, IDC_ENABLENOTIFICATIONS_CHK))
			continue;

		r_ctrl_checkbutton (hpage, IDC_ENABLENOTIFICATIONS_CHK, is_enabled);
		r_ctrl_checkbutton (hpage, IDC_NOTIFICATIONSOUND_CHK, r_config_getboolean (CFG_NOTIFICATIONS_SOUND, TRUE, NULL));
		r_ctrl_checkbutton (hpage, IDC_NOTIFICATIONFULLSCREENSILENTMODE_CHK, r_config_getboolean (CFG_NOTIFICATIONS_FULLSCREEN_SILENT_MODE, FALSE, NULL));

		r_ctrl_sendcommand (hpage, IDC_ENABLENOTIFICATIONS_CHK, WM_APP);
	}

	UNREFERENCED_PARAMETER (hwnd);
}

static VOID commands_onsearchchange (
	_In_ HWND hwnd
)
{
	PITEM_TAB_CONTEXT tab_context;
	PR_STRING string;

	tab_context = listview_getcontext (hwnd, INT_ERROR);

	if (!tab_context)
		return;

	string = r_ctrl_getstring (config.hrebar, IDC_SEARCH);

	r_obj_movereference ((PVOID_PTR)&config.search_string, string);

	// config.search_string is already up to date; search_queuefilter re-filters once typing pauses
	search_queuefilter (hwnd, tab_context->listview_id);
}

static BOOLEAN commands_onindexcommand (
	_In_ HWND hwnd,
	_In_ INT ctrl_id
)
{
	// the upper bound is not an off-by-one: r_locale_apply() maps a menu command to
	// ctrl_id - IDX_LANGUAGE - 2, and IDX_LANGUAGE itself is the "default" entry, so
	// the last real language sits at IDX_LANGUAGE + count + 1
	if (ctrl_id >= IDX_LANGUAGE && ctrl_id <= IDX_LANGUAGE + (INT)(INT_PTR)r_locale_getcount () + 1)
	{
		HMENU hmenu, hsubmenu;

		hmenu = GetMenu (hwnd);

		if (hmenu)
		{
			hsubmenu = GetSubMenu (GetSubMenu (hmenu, MENUBAR_VIEW_MENU), LANG_MENU);

			if (hsubmenu)
				r_locale_apply (hsubmenu, ctrl_id, IDX_LANGUAGE);
		}

		return TRUE;
	}
	else if (ctrl_id >= IDX_SEARCHSERVICE && ctrl_id < IDX_SEARCHSERVICE + SEARCHSERVICE_MAX)
	{
		searchservice_searchonline (hwnd, (ULONG_PTR)(ctrl_id - IDX_SEARCHSERVICE));

		return TRUE;
	}
	else if (ctrl_id >= IDX_RULES_SPECIAL && ctrl_id < IDX_COLUMN)
	{
		commands_idtorules (hwnd, ctrl_id);

		return TRUE;
	}
	else if (ctrl_id >= IDX_TIMER && ctrl_id <= (IDX_TIMER + (RTL_NUMBER_OF (g_timer_array) - 1)))
	{
		commands_idtotimers (hwnd, ctrl_id);

		return TRUE;
	}
	// a command sent without the menu goes to the current list
	else if (ctrl_id >= IDX_COLUMN)
	{
		PITEM_TAB_CONTEXT tab_context;
		INT listview_id;

		listview_id = menus_getcolumnslistview ();

		if (!listview_id)
		{
			tab_context = listview_getcontext (hwnd, INT_ERROR);

			if (tab_context)
				listview_id = tab_context->listview_id;
		}

		if (listview_id && ctrl_id < (IDX_COLUMN + r_listview_getcolumncount (hwnd, listview_id)))
		{
			listview_togglecolumn (hwnd, listview_id, ctrl_id - IDX_COLUMN);

			return TRUE;
		}
	}

	return FALSE;
}

static VOID commands_importrules (
	_In_ HWND hwnd
)
{
	COMDLG_FILTERSPEC filters[] = {{L"Rules files (*.xml)", L"*.xml"}, {L"All files (*.*)", L"*.*"}};
	R_FILE_DIALOG file_dialog;
	PR_STRING path;
	HRESULT status;

	status = r_filedialog_initialize (&file_dialog, PR_FILEDIALOG_OPENFILE);

	if (SUCCEEDED (status))
	{
		r_filedialog_setfilter (&file_dialog, filters, RTL_NUMBER_OF (filters));
		r_filedialog_setpath (&file_dialog, r_path_getbasename (&g_rulesfile_info.rules_path->sr));

		status = r_filedialog_show (hwnd, &file_dialog);

		if (SUCCEEDED (status))
		{
			status = r_filedialog_getpath (&file_dialog, &path);

			if (SUCCEEDED (status))
			{
				status = mainwnd_loadrulesfile (hwnd, path);

				if (NT_SUCCESS (status))
				{
					rulesfile_save (hwnd);

					main_changefilters (hwnd, TRUE, FALSE);
				}

				r_obj_dereference (path);
			}
		}

		r_filedialog_destroy (&file_dialog);
	}
}

static VOID commands_exportrules (
	_In_ HWND hwnd
)
{
	COMDLG_FILTERSPEC filters[] = {{L"Rules files (*.xml)", L"*.xml"}, {L"All files (*.*)", L"*.*"}};
	R_FILE_DIALOG file_dialog;
	DB_INFORMATION db_info;
	PR_STRING path;
	NTSTATUS status;

	status = r_filedialog_initialize (&file_dialog, PR_FILEDIALOG_SAVEFILE);

	if (SUCCEEDED (status))
	{
		r_filedialog_setfilter (&file_dialog, filters, RTL_NUMBER_OF (filters));
		r_filedialog_setpath (&file_dialog, r_path_getbasename (&g_rulesfile_info.rules_path->sr));

		status = r_filedialog_show (hwnd, &file_dialog);

		if (SUCCEEDED (status))
		{
			status = r_filedialog_getpath (&file_dialog, &path);

			if (SUCCEEDED (status))
			{
				// written from the tables of this session: a read-only session does not save,
				// so a copy of rules.xml could be the damaged file it started with
				status = rules_xml_initialize (&db_info, FALSE);

				if (SUCCEEDED (status))
					status = rules_xml_savetofile (&db_info, path, XML_TYPE_RULES, r_unixtime_now (), NULL);

				rules_xml_destroy (&db_info);

				if (!NT_SUCCESS (status))
					messagebox_error (hwnd, r_locale_getstring (IDS_RULESFILE_EXPORT_FAILED), status, path->buffer, ET_NATIVE);

				r_obj_dereference (path);
			}
		}

		r_filedialog_destroy (&file_dialog);
	}
}

static VOID commands_addfile (
	_In_ HWND hwnd
)
{
	COMDLG_FILTERSPEC filters[] = {{L"Executable files (*.exe)", L"*.exe"}, {L"All files (*.*)", L"*.*"}};
	R_FILE_DIALOG file_dialog;
	PITEM_APP ptr_app;
	PR_STRING path;
	HRESULT status;

	status = r_filedialog_initialize (&file_dialog, PR_FILEDIALOG_OPENFILE);

	if (SUCCEEDED (status))
	{
		r_filedialog_setfilter (&file_dialog, filters, RTL_NUMBER_OF (filters));

		status = r_filedialog_show (hwnd, &file_dialog);

		if (SUCCEEDED (status))
		{
			status = r_filedialog_getpath (&file_dialog, &path);

			if (SUCCEEDED (status))
			{
				ptr_app = listview_addapplication (hwnd, path);

				if (ptr_app)
				{
					listview_updateby_param (hwnd, ptr_app->app_hash, PR_SETITEM_UPDATE);
					listview_showitemby_param (hwnd, ptr_app->app_hash, TRUE);

					rulesfile_save (hwnd);

					r_obj_dereference (ptr_app);

					commands_properties (hwnd);
				}

				r_obj_dereference (path);
			}
		}

		r_filedialog_destroy (&file_dialog);
	}
}

static VOID commands_seticonshidden (
	_In_ HWND hwnd,
	_In_ INT ctrl_id
)
{
	PITEM_APP_INFO ptr_app_info = NULL;
	ULONG_PTR enum_key = 0;
	BOOLEAN new_val = r_config_invertboolean (CFG_ICONS_HIDDEN, FALSE, NULL);

	// the menu entry is "Show file icons" (View -> Lists), checked while they are not hidden
	r_menu_checkitem (GetMenu (hwnd), ctrl_id, 0, MF_BYCOMMAND, !new_val);

	// the lists take the icon of every app from its cached file information, which is loaded
	// once; both directions redo only the icon there, off the ui thread (reading icons from
	// many files takes a while). Entries not loaded yet pick up the new setting by themselves
	r_queuedlock_acquireshared (&lock_cache_information);

	while (r_obj_enumhashtablepointer (g_cache_information, (PVOID_PTR)&ptr_app_info, NULL, &enum_key))
	{
		if (ptr_app_info->is_loaded)
			r_workqueue_queueitem (&g_file_queue, &workitems_fileicon, r_obj_reference (ptr_app_info));
	}

	r_queuedlock_releaseshared (&lock_cache_information);
}

static VOID commands_traystart (
	_In_ HWND hwnd
)
{
	BOOLEAN is_filtersinstalled;

	// a filter (re)apply may still be in flight (e.g. a blocklist reload queued a fresh
	// install via main_changefilters right before the click); retry a bounded number of
	// times via TIMERID_TRAYSTART_RETRY instead of dropping the click
	if (wfp_isfiltersapplying ())
	{
		if (s_traystart_retry_count < TRAYSTART_RETRY_MAX)
		{
			s_traystart_retry_count += 1;

			r_log_v (LOG_LEVEL_INFO, NULL, TEXT (__FUNCTION__), 0, L"IDM_TRAY_START deferred, filters are still applying (retry %d/%d)", s_traystart_retry_count, TRAYSTART_RETRY_MAX);

			SetTimer (hwnd, TIMERID_TRAYSTART_RETRY, TRAYSTART_RETRY_MSEC, NULL);
		}
		else
		{
			s_traystart_retry_count = 0;

			r_log_v (LOG_LEVEL_WARNING, NULL, TEXT (__FUNCTION__), 0, L"IDM_TRAY_START gave up waiting for filters to finish applying after %d retries", TRAYSTART_RETRY_MAX);
		}

		return;
	}

	s_traystart_retry_count = 0;

	is_filtersinstalled = !wfp_isfiltersinstalled ();

	if (main_installmessage (hwnd, is_filtersinstalled, FALSE))
	{
		if (is_filtersinstalled && remoteguard_isneeded ())
		{
			// cancelled or not started: no filters, so the Windows Firewall stays on
			if (!remoteguard_start (hwnd))
				main_finishfirewalloff (FALSE);
		}
		else
		{
			main_changefilters (hwnd, is_filtersinstalled, TRUE);
		}
	}
}

static VOID commands_explore (
	_In_ HWND hwnd
)
{
	PITEM_TAB_CONTEXT tab_context;
	PITEM_NETWORK ptr_network;
	PITEM_APP ptr_app;
	PITEM_LOG ptr_log;
	ULONG hash_code;
	INT item_id = INT_ERROR;
	INT opened_count = 0;
	HRESULT status;

	tab_context = listview_getcontext (hwnd, INT_ERROR);

	if (!tab_context)
		return;

	if ((tab_context->listview_id >= IDC_APPS_PROGRAM && tab_context->listview_id <= IDC_APPS_UWP) || tab_context->listview_id == IDC_APPS_TRUSTED)
	{
		while (opened_count < IDM_EXPLORE_MAX_WINDOWS && (item_id = r_listview_getnextselected (hwnd, tab_context->listview_id, item_id)) != INT_ERROR)
		{
			hash_code = (ULONG)listview_getitemcontext (hwnd, tab_context->listview_id, item_id);
			ptr_app = rulesfile_getappitem (hash_code);

			if (ptr_app)
			{
				if (ptr_app->real_path)
				{
					if (appinfo_isvalidpath (ptr_app->real_path))
					{
						status = r_shell_showfile (&ptr_app->real_path->sr);

						if (FAILED (status))
							messagebox_error (hwnd, r_locale_getstring (IDS_EXPLORE_FAILED), status, ptr_app->real_path->buffer, ET_WINDOWS);

						opened_count += 1;
					}
				}

				r_obj_dereference (ptr_app);
			}
		}
	}
	else if (tab_context->listview_id == IDC_NETWORK)
	{
		while (opened_count < IDM_EXPLORE_MAX_WINDOWS && (item_id = r_listview_getnextselected (hwnd, tab_context->listview_id, item_id)) != INT_ERROR)
		{
			hash_code = (ULONG)listview_getitemcontext (hwnd, tab_context->listview_id, item_id);
			ptr_network = netmon_getitem (hash_code);

			if (ptr_network)
			{
				if (ptr_network->path)
				{
					if (appinfo_isvalidpath (ptr_network->path))
					{
						status = r_shell_showfile (&ptr_network->path->sr);

						if (FAILED (status))
							messagebox_error (hwnd, r_locale_getstring (IDS_EXPLORE_FAILED), status, ptr_network->path->buffer, ET_WINDOWS);

						opened_count += 1;
					}
				}

				r_obj_dereference (ptr_network);
			}
		}
	}
	else if (tab_context->listview_id == IDC_LOG)
	{
		while (opened_count < IDM_EXPLORE_MAX_WINDOWS && (item_id = r_listview_getnextselected (hwnd, tab_context->listview_id, item_id)) != INT_ERROR)
		{
			hash_code = (ULONG)listview_getitemcontext (hwnd, tab_context->listview_id, item_id);
			ptr_log = rulesfile_getlogitem (hash_code);

			if (ptr_log)
			{
				if (ptr_log->path)
				{
					if (appinfo_isvalidpath (ptr_log->path))
					{
						status = r_shell_showfile (&ptr_log->path->sr);

						if (FAILED (status))
							messagebox_error (hwnd, r_locale_getstring (IDS_EXPLORE_FAILED), status, ptr_log->path->buffer, ET_WINDOWS);

						opened_count += 1;
					}
				}

				r_obj_dereference (ptr_log);
			}
		}
	}
}

static VOID commands_selectall (
	_In_ HWND hwnd
)
{
	PITEM_TAB_CONTEXT tab_context;
	INT item_count;
	LPARAM lparam;

	tab_context = listview_getcontext (hwnd, INT_ERROR);

	if (!tab_context)
		return;

	if (GetFocus () == GetDlgItem (hwnd, tab_context->listview_id))
	{
		r_listview_setitemstate (hwnd, tab_context->listview_id, INT_ERROR, 0, LVIS_SELECTED);

		item_count = r_listview_getitemcount (hwnd, tab_context->listview_id);

		for (INT i = 0; i < item_count; i++)
		{
			lparam = r_listview_getitemlparam (hwnd, tab_context->listview_id, i);

			if (listview_isitemhidden (lparam))
				continue;

			if (tab_context->listview_id == IDC_NETWORK && netmon_isinclosedgroup (hwnd, i))
				continue;

			r_listview_setitemstate (hwnd, tab_context->listview_id, i, LVIS_SELECTED, LVIS_SELECTED);
		}
	}
}

static VOID commands_switchtab (
	_In_ HWND hwnd,
	_In_ BOOLEAN is_next
)
{
	INT item_id, tabs_count;

	tabs_count = r_tab_getitemcount (hwnd, IDC_TAB);

	if (!tabs_count)
		return;

	item_id = r_tab_getcurrentitem (hwnd, IDC_TAB);

	if (item_id == INT_ERROR)
		return;

	// the group spacers are skipped
	for (INT i = 0; i < tabs_count; i++)
	{
		if (is_next)
		{
			item_id += 1;

			if (item_id >= tabs_count)
				item_id = 0;
		}
		else
		{
			item_id -= 1;

			if (item_id == INT_ERROR)
				item_id = tabs_count - 1;
		}

		if (!tabs_isspacer (hwnd, item_id))
			break;
	}

	r_tab_selectitem (hwnd, IDC_TAB, item_id);
}

VOID commands_oncommand (
	_In_ HWND hwnd,
	_In_ INT ctrl_id,
	_In_ INT notify_code,
	_In_ LPARAM lparam
)
{
	// the list's context menu runs the picked command itself; drop the copy Windows sends
	// while that menu is still open (see menus_contextmenu)
	if (is_contextmenu_tracking && notify_code == 0 && lparam == 0)
		return;

	if (notify_code == EN_CHANGE)
	{
		if (ctrl_id == IDC_SEARCH)
			commands_onsearchchange (hwnd);

		return;
	}
	else if (notify_code == 0)
	{
		if (commands_onindexcommand (hwnd, ctrl_id))
			return;
	}

	switch (ctrl_id)
	{
		case IDCANCEL:
		{
			// ui thread only
			static ULONG64 last_esc_tick = 0;
			ULONG64 current_tick;

			if (GetFocus () == config.hsearchbar)
			{
				r_ctrl_setstring (config.hsearchbar, 0, L"");

				SetFocus (hwnd);

				break;
			}

			current_tick = GetTickCount64 ();

			if (!last_esc_tick || current_tick - last_esc_tick > ESC_HIDE_MSEC)
			{
				last_esc_tick = current_tick;
				break;
			}

			last_esc_tick = 0;

			if (!config.is_tray_registered && r_config_getboolean (CFG_TRAY_ICON_ENABLED, TRUE, NULL))
			{
				ShowWindow (hwnd, SW_SHOWMINNOACTIVE);
				break;
			}

			FALLTHROUGH;
		}

		case IDM_TRAY_SHOW:
		{
			r_wnd_toggle (hwnd, FALSE);
			break;
		}

		case IDM_OPTIONS:
		case IDM_TRAY_OPTIONS:
		{
			options_open (hwnd, 0);
			break;
		}

		case IDM_RESETALL:
		{
			// the whole reset needs the option pages, so it runs in the options window
			options_frame_resetall (hwnd, &options_dlgproc);
			break;
		}

		case IDM_EXIT:
		case IDM_TRAY_EXIT:
		{
			r_wnd_sendmessage (hwnd, 0, WM_CLOSE, 0, 0);
			break;
		}

		case IDM_DONATE:
		{
			r_shell_opendefault (app_frame_getdonate_url ());
			break;
		}

		case IDM_CHECKUPDATES:
		{
			updates_check (hwnd);
			break;
		}

		case IDM_ABOUT:
		{
			about_show (hwnd);
			break;
		}

		case IDM_MANUAL:
		{
			// notify code 1 is the shortcut: the section of the tab shown; the menu opens the top of the
			// manual (no anchor)
			if (notify_code == 1)
			{
				help_openactivetab (hwnd);
			}
			else
			{
				help_openmanual (NULL);
			}

			break;
		}

		case IDM_IMPORT:
		{
			commands_importrules (hwnd);
			break;
		}

		case IDM_EXPORT:
		{
			commands_exportrules (hwnd);
			break;
		}

		case IDM_ALWAYSONTOP_CHK:
		{
			BOOLEAN new_val = r_config_invertboolean (CFG_ALWAYS_ON_TOP, FALSE, NULL);

			r_menu_checkitem (GetMenu (hwnd), ctrl_id, 0, MF_BYCOMMAND, new_val);

			r_wnd_top (hwnd, new_val);

			break;
		}

		case IDM_LOGUI_CHK:
		{
			HWND hoptions;
			HWND hpage;

			r_config_setboolean (CFG_LOG_UI_ENABLED, !r_config_getboolean (CFG_LOG_UI_ENABLED, FALSE, NULL), NULL);

			logview_resetemptytext (hwnd);

			hoptions = options_frame_getwindow ();

			for (hpage = hoptions ? GetWindow (hoptions, GW_CHILD) : NULL; hpage; hpage = GetWindow (hpage, GW_HWNDNEXT))
			{
				if (GetDlgItem (hpage, IDC_ENABLEUILOG_CHK))
					r_ctrl_checkbutton (hpage, IDC_ENABLEUILOG_CHK, r_config_getboolean (CFG_LOG_UI_ENABLED, FALSE, NULL));
			}

			break;
		}

		case IDM_SHOWSEARCHBAR_CHK:
		{
			// no entry in the menu bar; sent by the options checkbox and by the context menu of
			// the search box (search_showcontextmenu)
			HWND hoptions;
			HWND hpage;

			r_config_invertboolean (CFG_SHOW_SEARCH_BAR, TRUE, NULL);

			if (config.hsearchbar)
				search_setvisible (hwnd, config.hsearchbar, r_dc_getwindowdpi (hwnd));

			// open options show the new value (their pages are the direct children of the window)
			hoptions = options_frame_getwindow ();

			if (hoptions)
			{
				for (hpage = GetWindow (hoptions, GW_CHILD); hpage; hpage = GetWindow (hpage, GW_HWNDNEXT))
				{
					if (GetDlgItem (hpage, IDC_SHOWSEARCHBAR_CHK))
						r_ctrl_checkbutton (hpage, IDC_SHOWSEARCHBAR_CHK, r_config_getboolean (CFG_SHOW_SEARCH_BAR, TRUE, NULL));
				}
			}

			break;
		}

		case IDM_HIDELOOPBACKCONNECTIONS_CHK:
		{
			// no menu entry; sent by the options checkbox (and the sandbox tests)
			r_config_invertboolean (CFG_HIDE_LOOPBACK_CONNECTIONS, FALSE, NULL);

			// rebuild at once instead of waiting for the network thread's next 2-second poll.
			// Clearing the listview alone is not enough: printlistviewtable only (re)inserts a
			// connection that netmon.c's checker_ptr marks as new in this pass, and a tracked
			// connection never gets that mark again. Without clearing the network/checker
			// caches too, a connection present before the toggle would not come back.
			r_listview_deleteallitems (hwnd, IDC_NETWORK);
			netmon_clearcache ();

			break;
		}

		case IDM_TABSTYLE_SEPARATE:
		case IDM_TABSTYLE_GROUPED:
		{
			tabs_setstyle (hwnd, (ctrl_id == IDM_TABSTYLE_SEPARATE) ? R_TABSTYLE_SEPARATE : R_TABSTYLE_GROUPED);

			break;
		}

		case IDM_THEME_SYSTEM:
		case IDM_THEME_LIGHT:
		case IDM_THEME_DARK:
		{
			mainwnd_theme_setmode (hwnd, ctrl_id - IDM_THEME_SYSTEM);
			break;
		}

		case IDM_TABUSEACCENT_CHK:
		{
			tabs_setaccent (hwnd, !tabs_isaccent ());
			break;
		}

		case IDM_TABICONS_CHK:
		{
			tabs_seticons (hwnd, !tabs_isicons ());
			break;
		}

		case IDM_TABTITLES_CHK:
		{
			tabs_settitles (hwnd, !tabs_istitles ());
			break;
		}

		case IDM_TABPOSITION_TOP:
		case IDM_TABPOSITION_SIDE:
		{
			tabs_setposition (hwnd, ctrl_id == IDM_TABPOSITION_SIDE);
			break;
		}

		case IDM_TABINDICATOR_FILL:
		case IDM_TABINDICATOR_BAR:
		{
			tabs_setindicator (hwnd, ctrl_id == IDM_TABINDICATOR_BAR);
			break;
		}

		case IDM_GROUPSTYLE_CARD:
		case IDM_GROUPSTYLE_LINE:
		{
			tabs_groups_setstyle (hwnd, (ctrl_id == IDM_GROUPSTYLE_LINE) ? R_GROUPSTYLE_LINE : R_GROUPSTYLE_CARD);

			break;
		}

		case IDM_SIZE_SMALL:
		case IDM_SIZE_MEDIUM:
		case IDM_SIZE_LARGE:
		case IDM_SIZE_EXTRALARGE:
		{
			LONG icon_size;

			if (ctrl_id == IDM_SIZE_LARGE)
			{
				icon_size = SHIL_LARGE;
			}
			else if (ctrl_id == IDM_SIZE_EXTRALARGE)
			{
				icon_size = SHIL_EXTRALARGE;
			}
			else if (ctrl_id == IDM_SIZE_MEDIUM)
			{
				icon_size = ICON_SIZE_MEDIUM;
			}
			else
			{
				icon_size = SHIL_SMALL;
			}

			r_config_setlong (CFG_ICON_SIZE, icon_size, NULL);

			imagelists_checksizemenu (GetMenu (hwnd), icon_size);

			listview_updateby_id (hwnd, DATA_LISTVIEW_CURRENT, PR_UPDATE_TYPE);

			break;
		}

		case IDM_ICONSISHIDDEN:
		{
			commands_seticonshidden (hwnd, ctrl_id);
			break;
		}

		case IDM_FONT:
		{
			commands_selectfont (hwnd, hwnd);
			break;
		}

		case IDM_COLORSTYLE_ROW:
		case IDM_COLORSTYLE_STRIPES:
		{
			options_interface_colorstyle_set (ctrl_id == IDM_COLORSTYLE_STRIPES);
			break;
		}

		case IDM_FIND:
		{
			// also with the search bar switched off; it shows up until the search is empty again
			if (config.hsearchbar)
				search_open (hwnd, config.hsearchbar);

			break;
		}

		case IDM_REFRESH:
		{
			if (wfp_isbusy () || wfp_isfiltersapplying ())
				break;

			mainwnd_refreshrules (hwnd);

			break;
		}

		case IDM_LOADONSTARTUP_CHK:
		case IDM_STARTMINIMIZED_CHK:
		case IDM_SKIPUACWARNING_CHK:
		case IDM_ENABLEFILTERSONSTARTUP_CHK:
		{
			config_apply (hwnd, NULL, ctrl_id);
			break;
		}

		case IDM_BLOCKLIST_UPDATENOW:
		{
			blocklist_updateasync ();

			options_blocklist_refresh ();

			break;
		}

		case IDM_BLOCKLIST_SOURCES:
		{
			options_open (hwnd, IDD_OPTIONS_BLOCKLIST_SOURCES);
			break;
		}

		case IDM_TRAY_ENABLELOG_CHK:
		{
			BOOLEAN new_val = r_config_invertboolean (CFG_LOG_ENABLED, FALSE, NULL);
			HWND hoptions;
			HWND hpage;

			toolbar_setlogstate (new_val);

			logfile_init (new_val);

			// the page "Logging" of open options: the box as stored, the controls that depend on
			// it follow without storing again (WM_APP)
			hoptions = options_frame_getwindow ();

			for (hpage = hoptions ? GetWindow (hoptions, GW_CHILD) : NULL; hpage; hpage = GetWindow (hpage, GW_HWNDNEXT))
			{
				if (!GetDlgItem (hpage, IDC_ENABLELOG_CHK))
					continue;

				r_ctrl_checkbutton (hpage, IDC_ENABLELOG_CHK, new_val);
				r_ctrl_sendcommand (hpage, IDC_ENABLELOG_CHK, WM_APP);
			}

			break;
		}

		// "Off in full screen" stays stored for the next "On"
		case IDM_ENABLENOTIFICATIONS_CHK:
		{
			commands_setnotifications (hwnd, !r_config_getboolean (CFG_NOTIFICATIONS_ENABLED, TRUE, NULL), INT_ERROR);
			break;
		}

		case IDM_TRAY_ENABLENOTIFICATIONSSOUND_CHK:
		{
			r_config_invertboolean (CFG_NOTIFICATIONS_SOUND, TRUE, NULL);

			commands_setnotifications (hwnd, r_config_getboolean (CFG_NOTIFICATIONS_ENABLED, TRUE, NULL), INT_ERROR);

			break;
		}

		case IDM_NOTIFICATIONFULLSCREENSILENTMODE_CHK:
		{
			commands_setnotifications (hwnd, r_config_getboolean (CFG_NOTIFICATIONS_ENABLED, TRUE, NULL), !r_config_getboolean (CFG_NOTIFICATIONS_FULLSCREEN_SILENT_MODE, FALSE, NULL));
			break;
		}

		case IDM_NOTIFY_ON:
		case IDM_NOTIFY_FULLSCREENOFF:
		{
			commands_setnotifications (hwnd, TRUE, (ctrl_id == IDM_NOTIFY_FULLSCREENOFF));
			break;
		}

		case IDM_NOTIFY_OFF:
		{
			commands_setnotifications (hwnd, FALSE, INT_ERROR);
			break;
		}

		case IDM_TRAY_LOGSHOW:
		{
			commands_logshow (hwnd);
			break;
		}

		case IDM_TRAY_LOGCLEAR:
		{
			commands_logclear (hwnd);
			break;
		}

		case IDM_LOGCLEAR:
		{
			commands_logclearall (hwnd);
			break;
		}

		case IDM_LOG_CLEARLIST:
		{
			logview_clear (hwnd);
			break;
		}

		// showing the empty tab by hand switches "Hide trusted apps automatically" off, hiding it
		// switches it on again
		case IDM_TRUSTED_TAB:
		{
			BOOLEAN is_show;

			is_show = (tabs_findbylistview (hwnd, IDC_APPS_TRUSTED) == INT_ERROR);

			r_config_setboolean (CFG_TRUSTED_TAB_SHOWN, is_show, NULL);
			r_config_setboolean (CFG_TRUSTED_TAB_AUTO_HIDE, !is_show, NULL);

			tabs_updatetrusted (hwnd);

			break;
		}

		case IDM_LOG_TAB:
		{
			BOOLEAN is_show;

			is_show = (tabs_findbylistview (hwnd, IDC_LOG) == INT_ERROR);

			r_config_setboolean (CFG_LOG_TAB_HIDDEN, !is_show, NULL);

			tabs_updateconnections (hwnd);

			break;
		}

		// the Current tab and the connection monitoring go on and off together
		case IDM_NETWORK_TAB:
		{
			BOOLEAN is_show;

			is_show = (tabs_findbylistview (hwnd, IDC_NETWORK) == INT_ERROR);

			tabs_setnetworkshown (hwnd, is_show);

			break;
		}

		// the icon part of the file log button: the log while it is written and there is a file,
		// otherwise its menu (the arrow part and a right click open the menu always,
		// toolbar_subclassproc)
		case IDM_FILELOG_MENU:
		{
			BOOLEAN is_exists = FALSE;

			logfile_updatefilestate (&is_exists, NULL);

			if (r_config_getboolean (CFG_LOG_ENABLED, FALSE, NULL) && is_exists)
			{
				commands_logshow (hwnd);
			}
			else
			{
				menus_filelogmenu (hwnd);
			}

			break;
		}

		// Turning on Auto-hide clears the manual visibility override. The mode can still require Trusted.
		case IDM_TRUSTED_AUTOHIDE_CHK:
		{
			BOOLEAN is_autohide;

			is_autohide = !tabs_istrustedautohide ();

			r_config_setboolean (CFG_TRUSTED_TAB_AUTO_HIDE, is_autohide, NULL);

			if (is_autohide)
			{
				r_config_setboolean (CFG_TRUSTED_TAB_SHOWN, FALSE, NULL);

				tabs_updatetrusted (hwnd);
			}

			break;
		}

		case IDM_TRAY_LOGSHOW_ERR:
		{
			commands_logerrshow (hwnd);
			break;
		}

		case IDM_TRAY_LOGCLEAR_ERR:
		{
			commands_logerrclear (hwnd);
			break;
		}

		case IDM_TRAY_START:
		{
			commands_traystart (hwnd);
			break;
		}

		case IDM_LOCKDOWN_RESTRICTED:
		{
			if (lockdown_getmode () != LOCKDOWN_RESTRICTED && !trusted_hasany ())
			{
				trusted_add (hwnd);

				if (!trusted_hasany ())
					break;
			}

			lockdown_setmode (hwnd, LOCKDOWN_RESTRICTED);
			break;
		}

		case IDM_LOCKDOWN_NORMAL:
		case IDM_LOCKDOWN_INBOUND:
		case IDM_LOCKDOWN_OUTBOUND:
		case IDM_LOCKDOWN_ALL:
		{
			lockdown_setmode (hwnd, (ENUM_LOCKDOWN_MODE)(ctrl_id - IDM_LOCKDOWN_NORMAL));
			break;
		}

		case IDM_LOCKDOWN_WAN:
		case IDM_LOCKDOWN_LAN:
		case IDM_LOCKDOWN_WANLAN:
		{
			lockdown_setscope (hwnd, lockdown_getscopebyid (ctrl_id));
			break;
		}

		case IDM_LOCKDOWN_AUTOREVERT_NEVER:
		case IDM_LOCKDOWN_AUTOREVERT_15MIN:
		case IDM_LOCKDOWN_AUTOREVERT_1HOUR:
		{
			lockdown_setautorevert (hwnd, ctrl_id);
			break;
		}

		case IDM_TRUSTED_ADD:
		{
			trusted_add (hwnd);
			break;
		}

		case IDM_LOCKDOWN_MENU:
		{
			// the button itself sends TBN_DROPDOWN; this is the keyboard/automation path
			lockdown_showmenu (hwnd);
			break;
		}

		case IDM_ADD_FILE:
		{
			commands_addfile (hwnd);
			break;
		}

		case IDM_ADD_AUTORULE:
		{
			autoruleui_add (hwnd, 0);
			break;
		}

		case IDM_AUTORULE_FROMAPP:
		{
			autoruleui_createfromselection (hwnd);
			break;
		}

		// the menus of "Custom" and View -> Custom rules: the order of the kinds, the view (userrules.c),
		// then the tab to the front, already laid out the new way (no flash of the old one)
		case IDM_USERRULES_MOVE:
		{
			config_apply (hwnd, NULL, ctrl_id);

			userrules_showtab (hwnd);

			break;
		}

		case IDM_USERRULES_VIEW_COMBINED:
		case IDM_USERRULES_VIEW_SEPARATE:
		case IDM_USERRULES_VIEW_STATUS:
		{
			config_set (hwnd, NULL, ctrl_id, TRUE);

			userrules_showtab (hwnd);

			break;
		}

		case IDM_DISABLENOTIFICATIONS:
		case IDM_EXCLUDEFROMLOG:
		case IDM_HIDEINCONNECTIONS:
		case IDM_NOTIFYONCONNECT:
		case IDM_LOCKDOWN_ALLOW:
		case IDM_DISABLEREMOVAL:
		case IDM_DISABLETIMER:
		{
			commands_disable (hwnd, ctrl_id, INT_ERROR, NULL, INT_ERROR);
			break;
		}

		case IDM_SHOWHIDDENCONNECTIONS:
		{
			commands_showhiddenconnections (hwnd);
			break;
		}

		case IDM_COPY:
		case IDM_COPY_VALUE:
		{
			commands_copy (hwnd, ctrl_id, (INT)lparam);
			break;
		}

		case IDM_EXPLORE:
		{
			commands_explore (hwnd);
			break;
		}

		case IDM_OPENRULESEDITOR:
		{
			commands_openeditor (hwnd, FALSE);
			break;
		}

		case IDM_CLONE:
		{
			commands_clonerule (hwnd);
			break;
		}

		case IDM_OPEN_URL:
		{
			commands_openurl (hwnd);
			break;
		}

		case IDM_CHECK:
		case IDM_UNCHECK:
		{
			commands_checkbox (hwnd, ctrl_id);
			break;
		}

		case IDM_DELETE:
		{
			// The Delete key is a global accelerator (resource.rc), so it fires here even
			// while the search box has the input focus. Forward it as an
			// ordinary edit key instead of asking to delete a rule.
			if (GetFocus () == config.hsearchbar)
			{
				SendMessageW (config.hsearchbar, WM_KEYDOWN, VK_DELETE, 0);
				break;
			}

			commands_delete (hwnd);
			break;
		}

		case IDM_PROPERTIES:
		{
			// Enter is a global accelerator as well; in the search box it must not open the
			// editor of the row selected before
			if (notify_code == 1 && GetFocus () == config.hsearchbar)
				break;

			commands_properties (hwnd);
			break;
		}

		case IDM_PURGE_UNUSED:
		{
			commands_purgeunused (hwnd);
			break;
		}

		case IDM_PURGE_MISSING:
		{
			commands_purgemissing (hwnd);
			break;
		}

		case IDM_PURGE_TIMERS:
		{
			commands_purgetimers (hwnd);
			break;
		}

		case IDM_SELECT_ALL:
		{
			commands_selectall (hwnd);
			break;
		}

		case IDM_ZOOM:
		{
			ShowWindow (hwnd, IsZoomed (hwnd) ? SW_RESTORE : SW_MAXIMIZE);
			break;
		}

		case IDM_TAB_NEXT:
		case IDM_TAB_PREV:
		{
			commands_switchtab (hwnd, (ctrl_id == IDM_TAB_NEXT));
			break;
		}

		case IDM_TAB_GOTO_1:
		case IDM_TAB_GOTO_2:
		case IDM_TAB_GOTO_3:
		case IDM_TAB_GOTO_4:
		case IDM_TAB_GOTO_5:
		case IDM_TAB_GOTO_6:
		case IDM_TAB_GOTO_7:
		case IDM_TAB_GOTO_8:
		case IDM_TAB_GOTO_9:
		{
			shortcuts_gotab (hwnd, ctrl_id);
			break;
		}
	}
}

VOID commands_idtorules (
	_In_ HWND hwnd,
	_In_ INT ctrl_id
)
{
	PITEM_TAB_CONTEXT tab_context;
	PITEM_RULE ptr_rule;
	PITEM_APP ptr_app;
	PR_LIST rules;
	ULONG_PTR rule_idx;
	ULONG app_hash;
	INT item_id = INT_ERROR;
	BOOL is_remove = INT_ERROR;

	tab_context = listview_getcontext (hwnd, INT_ERROR);

	if (!tab_context || !r_listview_getselectedcount (hwnd, tab_context->listview_id))
		return;

	if (!menus_getruleindex (ctrl_id, &rule_idx))
		return;

	ptr_rule = rulesfile_getrulebyid (rule_idx);

	if (!ptr_rule)
		return;

	while ((item_id = r_listview_getnextselected (hwnd, tab_context->listview_id, item_id)) != INT_ERROR)
	{
		app_hash = listview_getappcontext (hwnd, tab_context->listview_id, item_id);

		if ((ptr_rule->is_fordriver || ptr_rule->is_forservice) && rulesfile_issystemhash (app_hash))
			continue;

		ptr_app = rulesfile_getappitem (app_hash);

		if (!ptr_app)
			continue;

		notifications_freeobject (NULL, ptr_app);

		if (is_remove == INT_ERROR)
			is_remove = !!(ptr_rule->is_enabled && r_obj_findhashtable (ptr_rule->apps, app_hash));

		// no row update here: the loop can cover thousands of selected apps (Ctrl+A), and
		// listview_updateby_id below refreshes the listview once
		rulesfile_setruletoapp (ptr_rule, ptr_app, !is_remove);

		r_obj_dereference (ptr_app);
	}

	if (wfp_isfiltersinstalled ())
	{
		rules = r_obj_createlist (0x10, NULL);

		r_obj_addlistitem (rules, ptr_rule, NULL);

		wfp_createrulefilters (wfp_getenginehandle (), rules, DBG_ARG, FALSE);

		remoteguard_checkrules (hwnd, rules);

		r_obj_dereference (rules);
	}

	listview_updateby_id (hwnd, tab_context->listview_id, 0);
	listview_updateitemby_param (hwnd, rule_idx, FALSE);

	r_obj_dereference (ptr_rule);

	rulesfile_save (hwnd);
}

VOID commands_idtotimers (
	_In_ HWND hwnd,
	_In_ INT ctrl_id
)
{
	PITEM_TAB_CONTEXT tab_context;
	PITEM_APP ptr_app;
	PR_LIST rules;
	ULONG_PTR timer_idx;
	LONG64 seconds;
	ULONG app_hash;
	INT item_id = INT_ERROR;

	tab_context = listview_getcontext (hwnd, INT_ERROR);

	if (!tab_context || !r_listview_getselectedcount (hwnd, tab_context->listview_id))
		return;

	if (ctrl_id < IDX_TIMER)
		return;

	timer_idx = (ULONG_PTR)(ctrl_id - IDX_TIMER);

	if (timer_idx >= RTL_NUMBER_OF (g_timer_array))
		return;

	seconds = g_timer_array[timer_idx];

	if (wfp_isfiltersinstalled ())
	{
		rules = r_obj_createlist (0x10, &r_obj_dereference);

		while ((item_id = r_listview_getnextselected (hwnd, tab_context->listview_id, item_id)) != INT_ERROR)
		{
			app_hash = listview_getappcontext (hwnd, tab_context->listview_id, item_id);
			ptr_app = rulesfile_getappitem (app_hash);

			if (ptr_app)
			{
				apptimer_set (ptr_app, seconds);

				listview_lock (hwnd, tab_context->listview_id);
				listview_setappiteminfo (hwnd, tab_context->listview_id, item_id, ptr_app);
				listview_unlock (hwnd, tab_context->listview_id);

				r_obj_addlistitem (rules, ptr_app, NULL);
			}
		}

		if (!r_obj_isempty2 (rules))
			wfp_createappfilters (wfp_getenginehandle (), rules, DBG_ARG, FALSE);

		r_obj_dereference (rules);
	}

	listview_updateby_id (hwnd, tab_context->listview_id, PR_UPDATE_FORCE);

	rulesfile_save (hwnd);
}

typedef struct COMMANDS_VIEWER_CONTEXT
{
	PR_STRING viewer_path;
	PR_STRING arguments;
} COMMANDS_VIEWER_CONTEXT, *PCOMMANDS_VIEWER_CONTEXT;

// the log viewer runs as the signed-in user, not with the rights of bwall classic; a failure
// shows its dialog from this thread, without an owner
static NTSTATUS NTAPI commands_viewerthread (
	_In_ PVOID arglist
)
{
	PCOMMANDS_VIEWER_CONTEXT context = (PCOMMANDS_VIEWER_CONTEXT)arglist;
	HRESULT status;

	status = r_shell_executeunelevated (context->viewer_path->buffer, context->arguments->buffer);

	if (FAILED (status))
	{
		r_log (LOG_LEVEL_WARNING, NULL, TEXT (__FUNCTION__), status, context->viewer_path->buffer);

		messagebox_error (NULL, r_locale_getstring (IDS_LOGVIEWER_FAILED), status, context->viewer_path->buffer, ET_WINDOWS);
	}

	r_obj_dereference (context->viewer_path);
	r_obj_dereference (context->arguments);

	r_mem_free (context);

	return STATUS_SUCCESS;
}

static VOID commands_openviewer (
	_In_opt_ HWND hwnd,
	_In_ PR_STRING viewer_path,
	_In_ PR_STRING file_path
)
{
	PCOMMANDS_VIEWER_CONTEXT context;
	NTSTATUS status;

	context = (PCOMMANDS_VIEWER_CONTEXT)r_mem_allocate (sizeof (COMMANDS_VIEWER_CONTEXT));

	context->viewer_path = r_obj_reference (viewer_path);
	context->arguments = r_obj_concatstrings (3, L"\"", file_path->buffer, L"\"");

	status = r_sys_createthread (NULL, NtCurrentProcess (), &commands_viewerthread, context, NULL, L"LogViewerThread");

	if (!NT_SUCCESS (status))
	{
		messagebox_error (hwnd, r_locale_getstring (IDS_LOGVIEWER_FAILED), status, viewer_path->buffer, ET_NATIVE);

		r_obj_dereference (context->viewer_path);
		r_obj_dereference (context->arguments);

		r_mem_free (context);
	}
}

VOID commands_logshow (
	_In_ HWND hwnd
)
{
	PR_STRING log_path, viewer_path;
	HANDLE current_handle;

	log_path = logfile_getpath ();
	viewer_path = logfile_getviewer ();

	if (!log_path || !r_fs_exists (&log_path->sr) || !viewer_path || !r_fs_exists (&viewer_path->sr))
	{
		if (viewer_path)
			r_obj_dereference (viewer_path);

		if (log_path)
			r_obj_dereference (log_path);

		r_wnd_toggle (hwnd, TRUE);

		return;
	}

	current_handle = (HANDLE)_InterlockedCompareExchangePointer ((volatile PVOID_PTR)&config.hlogfile, NULL, NULL);

	if (current_handle)
		r_fs_flushfile (current_handle);

	commands_openviewer (hwnd, viewer_path, log_path);

	r_obj_dereference (viewer_path);
	r_obj_dereference (log_path);
}

static VOID commands_logfile_clear (
	_In_ HWND hwnd
)
{
	PR_STRING failed_path;
	NTSTATUS status;

	status = logfile_clearfile (&failed_path);

	if (!NT_SUCCESS (status))
		messagebox_error (hwnd, NULL, status, r_obj_getstring (failed_path), ET_NATIVE);

	if (failed_path)
		r_obj_dereference (failed_path);
}

VOID commands_logclear (
	_In_ HWND hwnd
)
{
	if (!logfile_hascontent ())
		return;

	if (messagebox_confirm (hwnd, r_locale_getstring (IDS_QUESTION_LOGCLEAR), NULL, CFG_CONFIRM_LOG_CLEAR, TRUE))
		commands_logfile_clear (hwnd);
}

static BOOLEAN commands_logerr_hascontent ()
{
	PR_STRING path;
	BOOLEAN is_found;

	path = r_app_getlogpath ();

	if (!path)
		return FALSE;

	is_found = r_fs_exists (&path->sr) || r_path_hasrotatedfile (path);

	r_obj_dereference (path);

	return is_found;
}

static VOID commands_logerr_delete (
	_In_opt_ HWND hwnd
)
{
	PR_STRING path;
	PR_STRING rotated_path;
	NTSTATUS rotated_status;
	NTSTATUS status;

	path = r_app_getlogpath ();

	if (!path)
		return;

	// the error log is opened per write (r_log_getfilehandle), so there is no handle to reset
	status = r_fs_exists (&path->sr) ? r_safepath_deletefile (path) : STATUS_SUCCESS;
	rotated_status = r_path_deleterotatedfiles (path, &rotated_path);

	if (!NT_SUCCESS (status))
	{
		messagebox_error (hwnd, r_locale_getstring (IDS_LOGERR_DELETE_FAILED), status, path->buffer, ET_NATIVE);
	}
	else if (!NT_SUCCESS (rotated_status))
	{
		messagebox_error (hwnd, r_locale_getstring (IDS_LOGERR_DELETE_FAILED), rotated_status, r_obj_getstring (rotated_path), ET_NATIVE);
	}

	if (rotated_path)
		r_obj_dereference (rotated_path);

	r_obj_dereference (path);
}

VOID commands_logclearall (
	_In_ HWND hwnd
)
{
	BOOLEAN is_valid;

	is_valid = logfile_hascontent () || commands_logerr_hascontent ();

	if (!is_valid)
	{
		r_queuedlock_acquireshared (&lock_loglist);
		is_valid = !r_obj_isempty (g_log_table);
		r_queuedlock_releaseshared (&lock_loglist);
	}

	if (!is_valid)
		return;

	if (!messagebox_confirm (hwnd, r_locale_getstring (IDS_QUESTION_LOGCLEARALL), NULL, CFG_CONFIRM_LOG_CLEAR_ALL, TRUE))
		return;

	commands_logfile_clear (hwnd);
	logview_clear (hwnd);
	commands_logerr_delete (hwnd);
}

VOID commands_logerrshow (
	_In_opt_ HWND hwnd
)
{
	PR_STRING viewer_path;
	PR_STRING path;

	path = r_app_getlogpath ();

	if (!path)
		return;

	if (!r_fs_exists (&path->sr))
	{
		r_obj_dereference (path);
		return;
	}

	viewer_path = logfile_getviewer ();

	if (!viewer_path)
	{
		r_obj_dereference (path);
		return;
	}

	commands_openviewer (hwnd, viewer_path, path);

	r_obj_dereference (viewer_path);
	r_obj_dereference (path);
}

VOID commands_logerrclear (
	_In_opt_ HWND hwnd
)
{
	if (!commands_logerr_hascontent ())
		return;

	if (messagebox_confirm (hwnd, r_locale_getstring (IDS_QUESTION_LOGERRCLEAR), NULL, CFG_CONFIRM_LOG_ERR_CLEAR, TRUE))
		commands_logerr_delete (hwnd);
}

VOID commands_copy (
	_In_ HWND hwnd,
	_In_ INT ctrl_id,
	_In_ INT column_id
)
{
	R_STRINGREF divider_sr = PR_STRINGREF_INIT (L": ");
	PITEM_TAB_CONTEXT tab_context;
	R_STRINGBUILDER sb;
	PR_STRING string, header;
	HWND hlistview;
	BOOLEAN is_firstrow = TRUE;
	INT order[64];
	INT column_count, placeholder_column, item_id = INT_ERROR;

	tab_context = listview_getcontext (hwnd, INT_ERROR);

	if (!tab_context)
		return;

	hlistview = GetDlgItem (hwnd, tab_context->listview_id);
	column_count = min (r_listview_getcolumncount (hwnd, tab_context->listview_id), (INT)RTL_NUMBER_OF (order));
	placeholder_column = listview_getplaceholdercolumn (tab_context->listview_id);

	// a row is copied the way it is shown: columns in their order on screen, without the hidden
	// ones (width 0)
	if (!hlistview || column_count <= 0 || !ListView_GetColumnOrderArray (hlistview, column_count, order))
	{
		for (INT i = 0; i < column_count; i++)
			order[i] = i;
	}

	r_obj_initializestringbuilder (&sb, 0x200);

	while ((item_id = r_listview_getnextselected (hwnd, tab_context->listview_id, item_id)) != INT_ERROR)
	{
		if (ctrl_id == IDM_COPY)
		{
			if (!is_firstrow)
				r_obj_appendstringbuilder (&sb, SZ_CRLF);

			is_firstrow = FALSE;

			for (INT k = 0; k < column_count; k++)
			{
				INT i = order[k];

				if (i == placeholder_column)
					continue; // always empty

				if (hlistview && ListView_GetColumnWidth (hlistview, i) == 0)
					continue;

				string = r_listview_getitemtext (hwnd, tab_context->listview_id, item_id, i);

				if (!string)
					continue;

				r_str_trimstring2 (&string->sr, L" ", 0);

				if (!r_obj_isstringempty2 (string))
				{
					header = r_listview_getcolumntext (hwnd, tab_context->listview_id, i);

					if (header)
					{
						r_obj_appendstringbuilder2 (&sb, &header->sr);

						r_obj_dereference (header);
					}

					r_obj_appendstringbuilder2 (&sb, &divider_sr);
					r_obj_appendstringbuilder2 (&sb, &string->sr);
					r_obj_appendstringbuilder (&sb, SZ_CRLF);
				}

				r_obj_dereference (string);
			}

			continue;
		}
		else
		{
			string = r_listview_getitemtext (hwnd, tab_context->listview_id, item_id, column_id);

			if (string)
			{
				r_obj_appendstringbuilder2 (&sb, &string->sr);

				r_obj_dereference (string);
			}
		}

		r_obj_appendstringbuilder (&sb, SZ_CRLF);
	}

	string = r_obj_finalstringbuilder (&sb);

	r_str_trimstring2 (&string->sr, DIVIDER_TRIM, 0);

	if (!r_obj_isstringempty2 (string))
		r_clipboard_set (hwnd, &string->sr);

	r_obj_deletestringbuilder (&sb);
}

VOID commands_checkbox (
	_In_ HWND hwnd,
	_In_ INT ctrl_id
)
{
	PITEM_TAB_CONTEXT tab_context;
	PITEM_RULE ptr_rule;
	PITEM_APP ptr_app;
	PR_LIST rules;
	ULONG hash_code;
	INT item_id = INT_ERROR;
	BOOLEAN is_changed = FALSE, new_val = (ctrl_id == IDM_CHECK);

	tab_context = listview_getcontext (hwnd, INT_ERROR);

	if (!tab_context)
		return;

	if (tab_context->listview_id == IDC_AUTORULES)
	{
		autoruleui_setenabled (hwnd, IDC_AUTORULES, new_val);
		return;
	}

	if (tab_context->listview_id == IDC_RULES_CUSTOM)
		autoruleui_setenabled (hwnd, IDC_RULES_CUSTOM, new_val);

	rules = r_obj_createlist (0x10, &r_obj_dereference);

	if (tab_context->listview_id >= IDC_APPS_PROGRAM && tab_context->listview_id <= IDC_APPS_UWP)
	{
		while ((item_id = r_listview_getnextselected (hwnd, tab_context->listview_id, item_id)) != INT_ERROR)
		{
			hash_code = (ULONG)listview_getitemcontext (hwnd, tab_context->listview_id, item_id);
			ptr_app = rulesfile_getappitem (hash_code);

			if (!ptr_app)
				continue;

			if (ptr_app->is_enabled != new_val)
			{
				if (!new_val)
				{
					apptimer_reset (ptr_app);
				}
				else
				{
					notifications_freeobject (NULL, ptr_app);
				}

				ptr_app->is_enabled = new_val;

				listview_lock (hwnd, tab_context->listview_id);
				listview_setappiteminfo (hwnd, tab_context->listview_id, item_id, ptr_app);
				listview_unlock (hwnd, tab_context->listview_id);

				r_obj_addlistitem (rules, ptr_app, NULL);

				is_changed = TRUE;

				// The list owns this reference now.
			}
			else
			{
				r_obj_dereference (ptr_app);
			}
		}

		if (is_changed && wfp_isfiltersinstalled ())
			wfp_createappfilters (wfp_getenginehandle (), rules, DBG_ARG, FALSE);
	}
	else if (tab_context->listview_id >= IDC_RULES_BLOCKLIST && tab_context->listview_id <= IDC_RULES_CUSTOM)
	{
		while ((item_id = r_listview_getnextselected (hwnd, tab_context->listview_id, item_id)) != INT_ERROR)
		{
			hash_code = (ULONG)listview_getitemcontext (hwnd, tab_context->listview_id, item_id);
			ptr_rule = rulesfile_getrulebyid (hash_code);

			if (!ptr_rule)
				continue;

			if (ptr_rule->is_enabled != new_val)
			{
				rulesfile_ruleenable (ptr_rule, new_val, TRUE);

				listview_lock (hwnd, tab_context->listview_id);
				listview_setruleiteminfo (hwnd, tab_context->listview_id, item_id, ptr_rule, TRUE);
				listview_unlock (hwnd, tab_context->listview_id);

				r_obj_addlistitem (rules, ptr_rule, NULL);

				is_changed = TRUE;

				// The list owns this reference now.
			}
			else
			{
				r_obj_dereference (ptr_rule);
			}
		}

		if (is_changed && wfp_isfiltersinstalled ())
		{
			wfp_createrulefilters (wfp_getenginehandle (), rules, DBG_ARG, FALSE);

			remoteguard_checkrules (hwnd, rules);

			// switching off an allow rule for incoming remote desktop puts it on trial
			if (!new_val)
				remoteguard_checkallowrules (hwnd, rules);
		}
	}

	if (is_changed)
	{
		listview_updateby_id (hwnd, tab_context->listview_id, PR_UPDATE_FORCE);

		rulesfile_save (hwnd);

		// the source's checkbox in the options is the same switch as the rule's
		if (tab_context->listview_id == IDC_RULES_BLOCKLIST)
			options_blocklist_refresh ();
	}

	r_obj_dereference (rules);
}

static BOOLEAN commands_ispathruleselected (
	_In_ HWND hwnd
)
{
	INT item_id = INT_ERROR;

	while ((item_id = r_listview_getnextselected (hwnd, IDC_RULES_CUSTOM, item_id)) != INT_ERROR)
	{
		if (userrules_ispathrow (listview_getitemcontext (hwnd, IDC_RULES_CUSTOM, item_id)))
			return TRUE;
	}

	return FALSE;
}

VOID commands_delete (
	_In_ HWND hwnd
)
{
	R_STRINGREF crlf = PR_STRINGREF_INIT (SZ_CRLF);
	PITEM_TAB_CONTEXT tab_context;
	R_STRINGBUILDER sb;
	PITEM_NETWORK ptr_network;
	PR_HASHTABLE apps_checker;
	PR_LIST removed_apps;
	PR_LIST removed_rules;
	PR_ARRAY freed_hashes;
	PR_ARRAY rows;
	PR_ARRAY deleted_codes;
	LISTVIEW_AFTERDELETE after_delete;
	MIB_TCPROW tcprow;
	PR_STRING string;
	PITEM_APP ptr_app;
	PITEM_RULE ptr_rule;
	ULONG_PTR enum_key = 0, rule_idx, id_code;
	LPARAM lparam;
	ULONG hash_code;
	ULONG shown_count;
	INT item_count, selected_count;
	BOOLEAN is_asked = FALSE;

	tab_context = listview_getcontext (hwnd, INT_ERROR);

	if (!tab_context)
		return;

	// afterwards the row after the last deleted one in view takes the selection, by the context
	// codes of the rows that went; nothing deleted, the selection stays
	rows = listview_getrowsbeforedelete (hwnd, tab_context->listview_id);
	deleted_codes = r_obj_createarray (sizeof (ULONG_PTR), 0x10, NULL);

	// "Remove from trusted apps": the flag, not the app, and nothing to confirm
	if (tab_context->listview_id == IDC_APPS_TRUSTED)
	{
		trusted_removeselected (hwnd, deleted_codes);

		goto CleanupExit;
	}

	if (tab_context->listview_id == IDC_AUTORULES)
	{
		autoruleui_deleteselected (hwnd, IDC_AUTORULES, deleted_codes);

		goto CleanupExit;
	}

	// path rules among the selected custom rules: their question covers every selected row, the
	// address rules go below without a second one
	if (tab_context->listview_id == IDC_RULES_CUSTOM && commands_ispathruleselected (hwnd))
	{
		// "No" to the question of the path rules: it covered every selected row, so nothing goes
		if (!autoruleui_deleteselected (hwnd, IDC_RULES_CUSTOM, deleted_codes))
			goto CleanupExit;

		is_asked = TRUE;
	}

	if (tab_context->listview_id != IDC_APPS_PROGRAM && tab_context->listview_id != IDC_RULES_CUSTOM && tab_context->listview_id != IDC_NETWORK)
		goto CleanupExit;

	selected_count = r_listview_getselectedcount (hwnd, tab_context->listview_id);

	if (!selected_count)
		goto CleanupExit;

	item_count = r_listview_getitemcount (hwnd, tab_context->listview_id);

	if (tab_context->listview_id != IDC_NETWORK && !is_asked)
	{
		r_obj_initializestringbuilder (&sb, 0);

		shown_count = 0;

		for (INT i = 0; i < item_count; i++)
		{
			if (r_listview_isitemselected (hwnd, tab_context->listview_id, i) && !listview_isitemhidden (r_listview_getitemlparam (hwnd, tab_context->listview_id, i)))
				shown_count += 1;
		}

		string = messagebox_getdeletequestion (shown_count);

		if (string)
		{
			r_obj_appendstringbuilder2 (&sb, &string->sr);
			r_obj_appendstringbuilder2 (&sb, &crlf);
			r_obj_appendstringbuilder2 (&sb, &crlf);

			r_obj_dereference (string);
		}

		for (INT i = 0, j = 1; i < item_count; i++)
		{
			if (!r_listview_isitemselected (hwnd, tab_context->listview_id, i))
				continue;

			lparam = r_listview_getitemlparam (hwnd, tab_context->listview_id, i);

			if (listview_isitemhidden (lparam))
				continue;

			string = r_listview_getitemtext (hwnd, tab_context->listview_id, i, 0);

			if (string)
			{
				r_obj_appendstringbuilderformat (&sb, L"%" TEXT (PRId32) ". ", j);
				r_obj_appendstringbuilder2 (&sb, &string->sr);
				r_obj_appendstringbuilder2 (&sb, &crlf);

				r_obj_dereference (string);

				j += 1;
			}
		}

		string = r_obj_finalstringbuilder (&sb);

		r_str_trimstring (&string->sr, &crlf, PR_TRIM_END_ONLY);

		// r_obj_finalstringbuilder() hands out the builder's own string without taking a
		// reference, so both paths release the builder, never the string itself
		if (messagebox_show (hwnd, MB_YESNO | MB_DEFBUTTON2 | MB_ICONEXCLAMATION, NULL, string->buffer) != IDYES)
		{
			r_obj_deletestringbuilder (&sb);

			goto CleanupExit;
		}

		r_obj_deletestringbuilder (&sb);
	}

	// the rows and the table entries go at once; the filters of the removed items go on the
	// apply worker behind a full apply that may run right now (wfp_removeitems), so the window
	// does not wait for it
	removed_apps = r_obj_createlist (0x10, &r_obj_dereference);
	removed_rules = r_obj_createlist (0x10, &r_obj_dereference);
	freed_hashes = r_obj_createarray (sizeof (ULONG), 0x10, NULL);

	// one table for all selected rules, so an app attached to several of them gets its row
	// refreshed once (listview_updateitemby_param is a linear scan)
	apps_checker = r_obj_createhashtable (sizeof (SHORT), 0x10, NULL);

	for (INT i = item_count - 1; i != INT_ERROR; i--)
	{
		if (!r_listview_isitemselected (hwnd, tab_context->listview_id, i))
			continue;

		if (listview_isitemhidden (r_listview_getitemlparam (hwnd, tab_context->listview_id, i)))
			continue;

		if (tab_context->listview_id == IDC_APPS_PROGRAM)
		{
			hash_code = (ULONG)listview_getitemcontext (hwnd, tab_context->listview_id, i);
			ptr_app = rulesfile_getappitem (hash_code);

			if (!ptr_app)
				continue;

			if (!ptr_app->is_undeletable)
			{
				r_listview_deleteitem (hwnd, tab_context->listview_id, i);

				id_code = hash_code;

				r_obj_addarrayitem (deleted_codes, &id_code, NULL);

				notifications_freeobject (NULL, ptr_app);
				apptimer_reset (ptr_app);

				// unchecked, so a queued build of the app adds nothing afterwards
				ptr_app->is_enabled = FALSE;

				rulesfile_freeapplication (hash_code);

				r_obj_addlistitem (removed_apps, r_obj_reference (ptr_app), NULL);
				r_obj_addarrayitem (freed_hashes, &hash_code, NULL);
			}

			r_obj_dereference (ptr_app);
		}
		else if (tab_context->listview_id == IDC_RULES_CUSTOM)
		{
			rule_idx = listview_getitemcontext (hwnd, tab_context->listview_id, i);
			ptr_rule = rulesfile_getrulebyid (rule_idx);

			if (!ptr_rule)
				continue;

			if (!ptr_rule->is_readonly)
			{
				r_obj_addlistitem (removed_rules, r_obj_reference (ptr_rule), NULL);

				enum_key = 0;

				while (r_obj_enumhashtable (ptr_rule->apps, NULL, &hash_code, &enum_key))
				{
					r_obj_addhashtableitem (apps_checker, hash_code, NULL);
				}

				r_listview_deleteitem (hwnd, tab_context->listview_id, i);

				r_obj_addarrayitem (deleted_codes, &rule_idx, NULL);

				// unchecked, so a queued build of the rule adds nothing afterwards
				ptr_rule->is_enabled = FALSE;

				// the list drops its own reference here, the one from rulesfile_getrulebyid
				// keeps the rule alive until the end of this iteration
				r_queuedlock_acquireexclusive (&lock_rules);
				r_obj_setlistitem (g_rules_list, rule_idx, NULL);
				r_queuedlock_releaseexclusive (&lock_rules);
			}

			r_obj_dereference (ptr_rule);
		}
		else if (tab_context->listview_id == IDC_NETWORK)
		{
			if (netmon_isinclosedgroup (hwnd, i))
				continue;

			hash_code = (ULONG)listview_getitemcontext (hwnd, tab_context->listview_id, i);
			ptr_network = netmon_getitem (hash_code);

			if (!ptr_network)
				continue;

			if (ptr_network->af == AF_INET && ptr_network->state == MIB_TCP_STATE_ESTAB)
			{
				RtlZeroMemory (&tcprow, sizeof (MIB_TCPROW));

				tcprow.dwState = MIB_TCP_STATE_DELETE_TCB;
				tcprow.dwRemoteAddr = ptr_network->remote_addr.S_un.S_addr;
				tcprow.dwRemotePort = r_byteswap_ushort ((USHORT)ptr_network->remote_port);
				tcprow.dwLocalAddr = ptr_network->local_addr.S_un.S_addr;
				tcprow.dwLocalPort = r_byteswap_ushort ((USHORT)ptr_network->local_port);

				if (SetTcpEntry (&tcprow) == NO_ERROR)
				{
					r_listview_deleteitem (hwnd, tab_context->listview_id, i);

					netmon_removeitem (hash_code);

					id_code = hash_code;

					r_obj_addarrayitem (deleted_codes, &id_code, NULL);
				}
			}

			r_obj_dereference (ptr_network);
		}
	}

	rulesfile_freeapplicationrules (freed_hashes);

	if (!r_obj_isempty (freed_hashes))
		netmon_regroup (hwnd);

	r_obj_dereference (freed_hashes);

	enum_key = 0;

	while (r_obj_enumhashtable (apps_checker, NULL, &hash_code, &enum_key))
	{
		listview_updateitemby_param (hwnd, hash_code, TRUE);
	}

	r_obj_dereference (apps_checker);

	// the filters, and the "Trusted apps only" permit of a deleted app, go on the worker
	wfp_removeitems (removed_apps, removed_rules);

	trusted_refresh (hwnd);

	listview_updateby_id (hwnd, tab_context->listview_id, 0);

	rulesfile_save (hwnd);

	r_obj_dereference (removed_apps);
	r_obj_dereference (removed_rules);

CleanupExit:

	if (listview_getafterdelete (rows, deleted_codes, &after_delete))
		listview_selectafterdelete (hwnd, tab_context->listview_id, &after_delete);

	r_obj_dereference (deleted_codes);
	r_obj_dereference (rows);
}

// returns a reference the caller owns, NULL when the entry cannot be resolved or added
_Ret_maybenull_
static PITEM_APP commands_addnetworkapp (
	_In_ HWND hwnd,
	_In_ INT item_id
)
{
	PITEM_NETWORK ptr_network;
	PITEM_APP ptr_app = NULL;

	ptr_network = netmon_getitem ((ULONG)listview_getitemcontext (hwnd, IDC_NETWORK, item_id));

	if (!ptr_network)
		return NULL;

	if (ptr_network->app_hash && !r_obj_isstringempty (ptr_network->path))
	{
		ptr_app = rulesfile_getappitem (ptr_network->app_hash);

		if (!ptr_app)
			ptr_app = listview_addapplication (hwnd, ptr_network->path);

		if (ptr_app)
		{
			ptr_network->app_hash = ptr_app->app_hash;

			listview_updateby_param (hwnd, ptr_network->app_hash, PR_SETITEM_UPDATE);
		}
	}

	r_obj_dereference (ptr_network);

	return ptr_app;
}

VOID commands_disable (
	_In_ HWND hwnd,
	_In_ INT ctrl_id,
	_In_ LONG new_val,
	_In_opt_ PR_ARRAY selection,
	_In_ INT source_id
)
{
	PITEM_TAB_CONTEXT tab_context;
	PITEM_APP ptr_app;
	PR_LIST timer_apps = NULL;
	ULONG app_hash;
	INT item_id = INT_ERROR;

	tab_context = listview_getcontext (hwnd, INT_ERROR);

	if (!tab_context || (!(tab_context->listview_id >= IDC_APPS_PROGRAM && tab_context->listview_id <= IDC_APPS_UWP) && tab_context->listview_id != IDC_LOG && !(tab_context->listview_id == IDC_NETWORK && ctrl_id == IDM_HIDEINCONNECTIONS)))
		return;

	if (selection && tab_context->listview_id != source_id)
		return;

	for (ULONG_PTR i = 0; ; i++)
	{
		if (selection)
		{
			if (i >= r_obj_getarraysize (selection))
				break;

			item_id = listview_finditem (hwnd, source_id, *(PULONG_PTR)r_obj_getarrayitem (selection, i));
			if (item_id == INT_ERROR)
				continue;
		}
		else if ((item_id = r_listview_getnextselected (hwnd, tab_context->listview_id, item_id)) == INT_ERROR)
		{
			break;
		}

		app_hash = listview_getappcontext (hwnd, tab_context->listview_id, item_id);

		ptr_app = rulesfile_getappitem (app_hash);

		// "Hide in "Current" tab" on a connection of an app that is not in the list yet adds it
		// first, without access as before (as "Show in list" does): the flag lives on the app
		if (!ptr_app && tab_context->listview_id == IDC_NETWORK && ctrl_id == IDM_HIDEINCONNECTIONS)
			ptr_app = commands_addnetworkapp (hwnd, item_id);

		if (!ptr_app)
			continue;

		if (ctrl_id == IDM_DISABLENOTIFICATIONS)
		{
			if (new_val == INT_ERROR)
				new_val = !ptr_app->is_silent;

			rulesfile_setappinfo_issilent (ptr_app, (BOOLEAN)new_val);
		}
		else if (ctrl_id == IDM_EXCLUDEFROMLOG)
		{
			if (new_val == INT_ERROR)
				new_val = !ptr_app->is_logexcluded;

			rulesfile_setappinfo_islogexcluded (ptr_app, (BOOLEAN)new_val);
		}
		else if (ctrl_id == IDM_HIDEINCONNECTIONS)
		{
			if (new_val == INT_ERROR)
				new_val = !ptr_app->is_networkhidden;

			rulesfile_setappinfo_isnetworkhidden (ptr_app, (BOOLEAN)new_val);
		}
		else if (ctrl_id == IDM_NOTIFYONCONNECT)
		{
			if (new_val == INT_ERROR)
				new_val = !ptr_app->is_notifyonconnect;

			if (ptr_app->type != DATA_APP_SERVICE)
				rulesfile_setappinfo_isnotifyonconnect (ptr_app, (BOOLEAN)new_val);
		}
		else if (ctrl_id == IDM_LOCKDOWN_ALLOW)
		{
			if (new_val == INT_ERROR)
				new_val = !ptr_app->is_lockdownallowed;

			rulesfile_setappinfo_islockdownallowed (ptr_app, (BOOLEAN)new_val);
		}
		else if (ctrl_id == IDM_DISABLEREMOVAL)
		{
			if (rulesfile_isdisabledremoval (app_hash))
			{
				r_obj_dereference (ptr_app);
				continue;
			}

			if (new_val == INT_ERROR)
				new_val = !ptr_app->is_undeletable;

			rulesfile_setappinfo_isundeletable (ptr_app, (BOOLEAN)new_val);
		}
		else if (ctrl_id == IDM_DISABLETIMER && apptimer_isset (ptr_app))
		{
			// "End timer": blocked again as when the timer runs out; an app of the selection
			// without a running timer keeps its state, also one allowed for good
			apptimer_reset (ptr_app);

			if (!timer_apps)
				timer_apps = r_obj_createlist (0x04, &r_obj_dereference);

			r_obj_addlistitem (timer_apps, r_obj_reference (ptr_app), NULL);

			listview_lock (hwnd, tab_context->listview_id);
			listview_setappiteminfo (hwnd, tab_context->listview_id, item_id, ptr_app);
			listview_unlock (hwnd, tab_context->listview_id);
		}

		listview_updateitemby_id (hwnd, tab_context->listview_id, item_id);

		r_obj_dereference (ptr_app);
	}

	listview_updateby_id (hwnd, tab_context->listview_id, 0);

	// the permits of the ended timers go now, as at the end of a timer (apptimer_callback);
	// wfp_createappfilters builds "Trusted apps only" again as well
	if (timer_apps)
	{
		if (wfp_isfiltersinstalled ())
			wfp_createappfilters (wfp_getenginehandle (), timer_apps, DBG_ARG, FALSE);

		r_obj_dereference (timer_apps);
	}

	// Refresh restricted-mode permits when no apply is in progress. Trust does not bypass block rules.
	if (ctrl_id == IDM_LOCKDOWN_ALLOW)
	{
		if (!wfp_isfiltersapplying ())
			wfp_lockdown_refresh ();

		trusted_refresh (hwnd);
	}

	if (ctrl_id == IDM_HIDEINCONNECTIONS)
		netmon_regroup (hwnd);

	// Reevaluate the engine's event settings. Global logging may still require allowed events.
	if (ctrl_id == IDM_NOTIFYONCONNECT)
		netevents_refreshconnectnotify ();

	rulesfile_save (hwnd);
}

VOID commands_showhiddenconnections (
	_In_ HWND hwnd
)
{
	PITEM_APP ptr_app = NULL;
	ULONG_PTR enum_key = 0;
	BOOLEAN is_changed = FALSE;

	r_queuedlock_acquireshared (&lock_apps);

	while (r_obj_enumhashtablepointer (g_apps_table, (PVOID_PTR)&ptr_app, NULL, &enum_key))
	{
		if (!ptr_app->is_networkhidden)
			continue;

		ptr_app->is_networkhidden = FALSE;

		is_changed = TRUE;
	}

	r_queuedlock_releaseshared (&lock_apps);

	if (!is_changed)
		return;

	netmon_regroup (hwnd);

	listview_updateby_id (hwnd, DATA_LISTVIEW_CURRENT, 0);

	rulesfile_save (hwnd);
}

static VOID commands_editnewrule (
	_In_ HWND hwnd,
	_In_ PITEM_RULE ptr_rule
)
{
	editor_newrule (hwnd, ptr_rule, 0, FALSE);
}

VOID commands_openeditor (
	_In_ HWND hwnd,
	_In_ BOOLEAN is_fromselection
)
{
	PITEM_TAB_CONTEXT tab_context;
	PITEM_NETWORK ptr_network;
	PITEM_RULE ptr_rule;
	PITEM_LOG ptr_log;
	PITEM_APP ptr_app;
	ULONG hash_code;
	INT item_id = INT_ERROR;

	tab_context = listview_getcontext (hwnd, INT_ERROR);

	if (!tab_context)
		return;

	// a new rule starts with an empty name instead of rulesfile_addrule's "<noname>", so the editor
	// titles it "Add address rule", puts the cursor into the name field and does not save it
	// unnamed
	ptr_rule = editor_createemptyrule ();

	switch (is_fromselection ? tab_context->listview_id : 0)
	{
		case IDC_APPS_PROGRAM:
		case IDC_APPS_SERVICE:
		case IDC_APPS_UWP:
		{
			while ((item_id = r_listview_getnextselected (hwnd, tab_context->listview_id, item_id)) != INT_ERROR)
			{
				hash_code = (ULONG)listview_getitemcontext (hwnd, tab_context->listview_id, item_id);

				if (rulesfile_isappfound (hash_code))
					r_obj_addhashtableitem (ptr_rule->apps, hash_code, NULL);
			}

			item_id = r_listview_getnextselected (hwnd, tab_context->listview_id, INT_ERROR);

			if (item_id != INT_ERROR)
			{
				hash_code = (ULONG)listview_getitemcontext (hwnd, tab_context->listview_id, item_id);
				ptr_app = rulesfile_getappitem (hash_code);

				if (ptr_app)
				{
					r_obj_movereference ((PVOID_PTR)&ptr_rule->name, r_listview_getitemtext (hwnd, tab_context->listview_id, item_id, 0));

					r_obj_dereference (ptr_app);
				}
			}

			break;
		}

		case IDC_NETWORK:
		{
			ptr_rule->action = FWP_ACTION_BLOCK;

			item_id = r_listview_getnextselected (hwnd, tab_context->listview_id, INT_ERROR);

			if (item_id != INT_ERROR)
			{
				hash_code = (ULONG)listview_getitemcontext (hwnd, tab_context->listview_id, item_id);
				ptr_network = netmon_getitem (hash_code);

				if (ptr_network)
				{
					r_obj_movereference ((PVOID_PTR)&ptr_rule->name, r_listview_getitemtext (hwnd, tab_context->listview_id, item_id, 0));

					if (ptr_network->app_hash && !r_obj_isstringempty (ptr_network->path))
					{
						if (!rulesfile_isappfound (ptr_network->app_hash))
						{
							ptr_app = listview_addapplication (hwnd, ptr_network->path);

							if (ptr_app)
							{
								ptr_network->app_hash = ptr_app->app_hash;

								listview_updateby_param (hwnd, ptr_network->app_hash, PR_SETITEM_UPDATE);

								r_obj_dereference (ptr_app);

								rulesfile_save (hwnd);
							}
						}

						r_obj_addhashtableitem (ptr_rule->apps, ptr_network->app_hash, NULL);
					}

					ptr_rule->protocol = ptr_network->protocol;

					if (netaddr_checkipisnotlocal (ptr_network->af, &ptr_network->remote_addr))
						r_obj_movereference ((PVOID_PTR)&ptr_rule->rule_remote, netaddr_formataddress (ptr_network->af, 0, &ptr_network->remote_addr, ptr_network->remote_port, FMTADDR_AS_RULE));

					if (netaddr_checkipisnotlocal (ptr_network->af, &ptr_network->local_addr))
						r_obj_movereference ((PVOID_PTR)&ptr_rule->rule_local, netaddr_formataddress (ptr_network->af, 0, &ptr_network->local_addr, ptr_network->local_port, FMTADDR_AS_RULE));

					r_obj_dereference (ptr_network);
				}
			}

			break;
		}

		case IDC_LOG:
		{
			item_id = r_listview_getnextselected (hwnd, tab_context->listview_id, INT_ERROR);

			if (item_id != INT_ERROR)
			{
				hash_code = (ULONG)listview_getitemcontext (hwnd, tab_context->listview_id, item_id);
				ptr_log = rulesfile_getlogitem (hash_code);

				if (ptr_log)
				{
					r_obj_movereference ((PVOID_PTR)&ptr_rule->name, r_listview_getitemtext (hwnd, tab_context->listview_id, item_id, 0));

					if (ptr_log->app_hash && !r_obj_isstringempty (ptr_log->path))
					{
						if (!rulesfile_isappfound (ptr_log->app_hash))
						{
							ptr_app = listview_addapplication (hwnd, ptr_log->path);

							if (ptr_app)
							{
								ptr_log->app_hash = ptr_app->app_hash;

								listview_updateby_param (hwnd, ptr_log->app_hash, PR_SETITEM_UPDATE);

								r_obj_dereference (ptr_app);

								rulesfile_save (hwnd);
							}
						}

						r_obj_addhashtableitem (ptr_rule->apps, ptr_log->app_hash, NULL);
					}

					ptr_rule->direction = ptr_log->direction;
					ptr_rule->protocol = ptr_log->protocol;

					if (netaddr_checkipisnotlocal (ptr_log->af, &ptr_log->remote_addr))
						r_obj_movereference ((PVOID_PTR)&ptr_rule->rule_remote, netaddr_formataddress (ptr_log->af, 0, &ptr_log->remote_addr, ptr_log->remote_port, FMTADDR_AS_RULE));

					if (netaddr_checkipisnotlocal (ptr_log->af, &ptr_log->local_addr))
						r_obj_movereference ((PVOID_PTR)&ptr_rule->rule_local, netaddr_formataddress (ptr_log->af, 0, &ptr_log->local_addr, ptr_log->local_port, FMTADDR_AS_RULE));

					r_obj_dereference (ptr_log);
				}
			}

			break;
		}
	}

	commands_editnewrule (hwnd, ptr_rule);

	r_obj_dereference (ptr_rule);
}

VOID commands_openurl (
	_In_ HWND hwnd
)
{
	PR_STRING url;

	url = commands_getblocklistruleurl (hwnd, r_listview_getnextselected (hwnd, IDC_RULES_BLOCKLIST, INT_ERROR));

	if (!url)
		return;

	r_log_v (LOG_LEVEL_INFO, NULL, TEXT (__FUNCTION__), 0, L"Open URL: %s", url->buffer);

	r_shell_opendefault (url->buffer);

	r_obj_dereference (url);
}

VOID commands_clonerule (
	_In_ HWND hwnd
)
{
	PITEM_RULE ptr_source;
	PITEM_RULE ptr_rule;
	PR_STRING name;
	ULONG_PTR enum_key = 0;
	ULONG hash_code;
	INT item_id;

	item_id = r_listview_getnextselected (hwnd, IDC_RULES_CUSTOM, INT_ERROR);

	if (item_id == INT_ERROR)
		return;

	ptr_source = rulesfile_getrulebyid (listview_getitemcontext (hwnd, IDC_RULES_CUSTOM, item_id));

	if (!ptr_source)
		return;

	name = r_obj_concatstrings (4, r_obj_getstring (ptr_source->name), L" (", r_locale_getstring (IDS_CLONE_SUFFIX), L")");

	ptr_rule = rulesfile_addrule (name, ptr_source->rule_remote, ptr_source->rule_local, ptr_source->direction, ptr_source->action, ptr_source->protocol, ptr_source->af);

	ptr_rule->weight = ptr_source->weight;
	ptr_rule->is_forservice = ptr_source->is_forservice;
	ptr_rule->is_fordriver = ptr_source->is_fordriver;

	if (ptr_source->comment)
		ptr_rule->comment = r_obj_createstring2 (&ptr_source->comment->sr);

	while (r_obj_enumhashtable (ptr_source->apps, NULL, &hash_code, &enum_key))
		r_obj_addhashtableitem (ptr_rule->apps, hash_code, NULL);

	// the stored paths that did not resolve, or the copy would apply to every app
	if (ptr_source->apps_unresolved)
		ptr_rule->apps_unresolved = r_obj_createstring2 (&ptr_source->apps_unresolved->sr);

	rulesfile_ruleenable (ptr_rule, !!ptr_source->is_enabled, FALSE);

	r_obj_dereference (name);
	r_obj_dereference (ptr_source);

	commands_editnewrule (hwnd, ptr_rule);

	r_obj_dereference (ptr_rule);
}

VOID commands_properties (
	_In_ HWND hwnd
)
{
	PITEM_TAB_CONTEXT tab_context;
	PEDITOR_CONTEXT context;
	PITEM_NETWORK ptr_network;
	PITEM_RULE ptr_rule;
	PITEM_APP ptr_app;
	PITEM_LOG ptr_log;
	PR_ARRAY old_apps;
	PULONG old_hash;
	ULONG_PTR enum_key = 0;
	ULONG hash_code;
	ULONG app_hash;
	INT item_id;

	tab_context = listview_getcontext (hwnd, INT_ERROR);

	if (!tab_context)
		return;

	item_id = r_listview_getnextselected (hwnd, tab_context->listview_id, INT_ERROR);

	if (item_id == INT_ERROR)
		return;

	switch (tab_context->listview_id)
	{
		case IDC_APPS_PROGRAM:
		case IDC_APPS_SERVICE:
		case IDC_APPS_UWP:
		{
			hash_code = (ULONG)listview_getitemcontext (hwnd, tab_context->listview_id, item_id);
			ptr_app = rulesfile_getappitem (hash_code);

			if (!ptr_app)
				return;

			context = editor_createwindow (hwnd, ptr_app, 0, FALSE);

			if (context)
			{
				// the main window stays usable while the editor is open, so item_id may name
				// another row by now; the row is looked up again by its app
				listview_updateitemby_param (hwnd, hash_code, TRUE);

				listview_updateby_id (hwnd, tab_context->listview_id, 0);

				editor_deletewindow (context);

				rulesfile_save (hwnd);
			}

			r_obj_dereference (ptr_app);

			break;
		}

		case IDC_APPS_TRUSTED:
		{
			hash_code = (ULONG)listview_getitemcontext (hwnd, tab_context->listview_id, item_id);

			if (hash_code && rulesfile_isappfound (hash_code))
				listview_showitemby_param (hwnd, hash_code, TRUE);

			break;
		}

		case IDC_AUTORULES:
		{
			autoruleui_editselected (hwnd, IDC_AUTORULES);
			break;
		}

		case IDC_RULES_BLOCKLIST:
		case IDC_RULES_SYSTEM:
		case IDC_RULES_CUSTOM:
		{
			hash_code = (ULONG)listview_getitemcontext (hwnd, tab_context->listview_id, item_id);

			if (userrules_ispathrow (hash_code))
			{
				autoruleui_editselected (hwnd, tab_context->listview_id);
				break;
			}

			ptr_rule = rulesfile_getrulebyid (hash_code);

			if (!ptr_rule)
				return;

			// the apps the rule has before the editor: an app that loses the rule needs its row
			// redrawn as well
			old_apps = r_obj_createarray (sizeof (ULONG), 0x04, NULL);

			while (r_obj_enumhashtable (ptr_rule->apps, NULL, &app_hash, &enum_key))
				r_obj_addarrayitem (old_apps, &app_hash, NULL);

			context = editor_createwindow (hwnd, ptr_rule, 0, TRUE);

			if (context)
			{
				// the main window stays usable while the editor is open, so item_id may name
				// another row by now; the rows are looked up again by rule index and app
				listview_updateitemby_param (hwnd, hash_code, FALSE);

				enum_key = 0;

				while (r_obj_enumhashtable (ptr_rule->apps, NULL, &app_hash, &enum_key))
				{
					if (app_hash)
						listview_updateitemby_param (hwnd, app_hash, TRUE);
				}

				for (ULONG_PTR i = 0; i < r_obj_getarraysize (old_apps); i++)
				{
					old_hash = (PULONG)r_obj_getarrayitem (old_apps, i);

					if (old_hash && *old_hash && !r_obj_findhashtable (ptr_rule->apps, *old_hash))
						listview_updateitemby_param (hwnd, *old_hash, TRUE);
				}

				listview_updateby_id (hwnd, tab_context->listview_id, 0);

				editor_deletewindow (context);

				rulesfile_save (hwnd);
			}

			r_obj_dereference (old_apps);
			r_obj_dereference (ptr_rule);

			break;
		}

		case IDC_NETWORK:
		{
			hash_code = (ULONG)listview_getitemcontext (hwnd, tab_context->listview_id, item_id);
			ptr_network = netmon_getitem (hash_code);

			if (!ptr_network)
				return;

			if (ptr_network->app_hash && !r_obj_isstringempty (ptr_network->path))
			{
				if (!rulesfile_isappfound (ptr_network->app_hash))
				{
					ptr_app = listview_addapplication (hwnd, ptr_network->path);

					if (ptr_app)
					{
						ptr_network->app_hash = ptr_app->app_hash;

						listview_updateby_param (hwnd, ptr_network->app_hash, PR_SETITEM_UPDATE);

						rulesfile_save (hwnd);

						r_obj_dereference (ptr_app);
					}
				}

				if (ptr_network->app_hash)
					listview_showitemby_param (hwnd, ptr_network->app_hash, TRUE);
			}

			r_obj_dereference (ptr_network);

			break;
		}

		case IDC_LOG:
		{
			hash_code = (ULONG)listview_getitemcontext (hwnd, tab_context->listview_id, item_id);
			ptr_log = rulesfile_getlogitem (hash_code);

			if (!ptr_log)
				return;

			if (ptr_log->app_hash && !r_obj_isstringempty (ptr_log->path))
			{
				if (!rulesfile_isappfound (ptr_log->app_hash))
				{
					ptr_app = listview_addapplication (hwnd, ptr_log->path);

					if (ptr_app)
					{
						ptr_log->app_hash = ptr_app->app_hash;

						listview_updateby_param (hwnd, ptr_log->app_hash, PR_SETITEM_UPDATE);

						rulesfile_save (hwnd);

						r_obj_dereference (ptr_app);
					}
				}

				if (ptr_log->app_hash)
					listview_showitemby_param (hwnd, ptr_log->app_hash, TRUE);
			}

			r_obj_dereference (ptr_log);

			break;
		}
	}
}

VOID commands_purgeunused (
	_In_ HWND hwnd
)
{
	R_STRINGBUILDER sb;
	PITEM_APP ptr_app = NULL;
	PR_STRING string = NULL;
	PR_HASHTABLE apps_with_rules;
	PR_LIST apps_snapshot;
	PR_LIST apps_list;
	PR_ARRAY freed_hashes;
	ULONG_PTR enum_key = 0;
	ULONG hash_code;
	INT i = 1;

	// The apps that have a rule are collected under lock_rules before lock_apps is taken, once
	// for the whole loop, so the unused check never takes lock_rules itself.
	apps_with_rules = rulesfile_createappswithrules ();

	apps_snapshot = r_obj_createlist (0x10, &r_obj_dereference);
	apps_list = r_obj_createlist (0x10, &r_obj_dereference);

	r_obj_initializestringbuilder (&sb, 0);

	r_queuedlock_acquireshared (&lock_apps);

	while (r_obj_enumhashtablepointer (g_apps_table, (PVOID_PTR)&ptr_app, NULL, &enum_key))
	{
		if (ptr_app->type != DATA_APP_REGULAR)
			continue;

		r_obj_addlistitem (apps_snapshot, r_obj_reference (ptr_app), NULL);
	}

	r_queuedlock_releaseshared (&lock_apps);

	for (ULONG_PTR app_index = 0; app_index < r_obj_getlistsize (apps_snapshot); app_index++)
	{
		ptr_app = (PITEM_APP)r_obj_getlistitem (apps_snapshot, app_index);

		if (!ptr_app)
			continue;

		if (!rulesfile_isappunused (ptr_app, apps_with_rules))
			continue;

		r_obj_addlistitem (apps_list, r_obj_reference (ptr_app), NULL);

		string = appinfo_getpath (ptr_app);

		if (string)
		{
			r_obj_appendstringbuilderformat (&sb, L"%d. ", i);
			r_obj_appendstringbuilder2 (&sb, &string->sr);
			r_obj_appendstringbuilder (&sb, SZ_CRLF);

			r_obj_dereference (string);

			i += 1;
		}
	}

	r_obj_dereference (apps_snapshot);
	r_obj_dereference (apps_with_rules);

	if (r_obj_getlistsize (apps_list))
	{
		string = r_obj_finalstringbuilder (&sb);

		r_str_trimstring2 (&string->sr, SZ_CRLF, PR_TRIM_END_ONLY);

		{
			LPCWSTR title;
			LPCWSTR confirm_key;

			title = r_locale_getstring (IDS_QUESTION_PURGE_UNUSED);
			confirm_key = CFG_CONFIRM_UNUSED;

			if (messagebox_confirm (hwnd, title, string->buffer, confirm_key, TRUE))
			{
			// Keep list operations outside lock_apps. The snapshot references keep these objects alive
			// while the removal helpers acquire their own locks.

			freed_hashes = r_obj_createarray (sizeof (ULONG), 0x10, NULL);

			for (ULONG_PTR i = 0; i < r_obj_getlistsize (apps_list); i++)
			{
				ptr_app = (PITEM_APP)r_obj_getlistitem (apps_list, i);

				if (!ptr_app)
					continue;

				hash_code = ptr_app->app_hash;

				listview_deleteappitem (hwnd, ptr_app->type, hash_code);
				notifications_freeobject (NULL, ptr_app);
				apptimer_reset (ptr_app);

				// unchecked, so a queued build of the app adds nothing afterwards; the filters go
				// on the apply worker behind a full apply that may run right now
				ptr_app->is_enabled = FALSE;

				rulesfile_freeapplication (hash_code);

				r_obj_addarrayitem (freed_hashes, &hash_code, NULL);
			}

			rulesfile_freeapplicationrules (freed_hashes);

			r_obj_dereference (freed_hashes);

			wfp_removeitems (apps_list, NULL);

			listview_updateby_id (hwnd, DATA_LISTVIEW_CURRENT, PR_UPDATE_TYPE | PR_UPDATE_FORCE);

			rulesfile_save (hwnd);
			}
		}
	}
	else
	{
		messagebox_info (hwnd, r_locale_getstring (IDS_PURGE_UNUSED), r_locale_getstring (IDS_PURGE_UNUSED_NONE), CFG_CONFIRM_UNUSED_NONE);
	}

	r_obj_deletestringbuilder (&sb);

	r_obj_dereference (apps_list);
}

VOID commands_purgemissing (
	_In_ HWND hwnd
)
{
	R_STRINGBUILDER sb;
	PITEM_APP ptr_app = NULL;
	PR_STRING string = NULL;
	PR_LIST apps_snapshot;
	PR_LIST apps_list;
	PR_ARRAY freed_hashes;
	ULONG_PTR enum_key = 0;
	ULONG hash_code;
	INT i = 1;

	// references first, the existence checks run without lock_apps (same order as purgeunused)
	apps_snapshot = r_obj_createlist (0x10, &r_obj_dereference);
	apps_list = r_obj_createlist (0x10, &r_obj_dereference);

	r_obj_initializestringbuilder (&sb, 0);

	r_queuedlock_acquireshared (&lock_apps);

	while (r_obj_enumhashtablepointer (g_apps_table, (PVOID_PTR)&ptr_app, NULL, &enum_key))
		r_obj_addlistitem (apps_snapshot, r_obj_reference (ptr_app), NULL);

	r_queuedlock_releaseshared (&lock_apps);

	for (ULONG_PTR app_index = 0; app_index < r_obj_getlistsize (apps_snapshot); app_index++)
	{
		ptr_app = (PITEM_APP)r_obj_getlistitem (apps_snapshot, app_index);

		if (!ptr_app || !rulesfile_ispurgemissingapp (ptr_app, TRUE, NULL))
			continue;

		r_obj_addlistitem (apps_list, r_obj_reference (ptr_app), NULL);

		string = appinfo_getdisplayname (ptr_app);

		if (string)
		{
			r_obj_appendstringbuilderformat (&sb, L"%d. ", i);
			r_obj_appendstringbuilder2 (&sb, &string->sr);
			r_obj_appendstringbuilder (&sb, SZ_CRLF);

			r_obj_dereference (string);

			i += 1;
		}
	}

	r_obj_dereference (apps_snapshot);

	if (r_obj_getlistsize (apps_list))
	{
		string = r_obj_finalstringbuilder (&sb);

		r_str_trimstring2 (&string->sr, SZ_CRLF, PR_TRIM_END_ONLY);

		if (messagebox_confirm (hwnd, r_locale_getstring (IDS_QUESTION_PURGE_MISSING), string->buffer, CFG_CONFIRM_MISSING, TRUE))
		{
			freed_hashes = r_obj_createarray (sizeof (ULONG), 0x10, NULL);

			for (ULONG_PTR j = 0; j < r_obj_getlistsize (apps_list); j++)
			{
				ptr_app = (PITEM_APP)r_obj_getlistitem (apps_list, j);

				if (!ptr_app)
					continue;

				hash_code = ptr_app->app_hash;

				listview_deleteappitem (hwnd, ptr_app->type, hash_code);
				notifications_freeobject (NULL, ptr_app);
				apptimer_reset (ptr_app);

				// unchecked, so a queued build of the app adds nothing afterwards; the filters go
				// on the apply worker behind a full apply that may run right now
				ptr_app->is_enabled = FALSE;

				rulesfile_freeapplication (hash_code);

				r_obj_addarrayitem (freed_hashes, &hash_code, NULL);
			}

			rulesfile_freeapplicationrules (freed_hashes);

			r_obj_dereference (freed_hashes);

			wfp_removeitems (apps_list, NULL);

			listview_updateby_id (hwnd, DATA_LISTVIEW_CURRENT, PR_UPDATE_TYPE | PR_UPDATE_FORCE);

			rulesfile_save (hwnd);
		}
	}
	else
	{
		messagebox_info (hwnd, r_locale_getstring (IDS_PURGE_MISSING), r_locale_getstring (IDS_PURGE_MISSING_NONE), CFG_CONFIRM_MISSING_NONE);
	}

	r_obj_deletestringbuilder (&sb);

	r_obj_dereference (apps_list);
}

VOID commands_purgetimers (
	_In_ HWND hwnd
)
{
	PITEM_APP ptr_app = NULL;
	R_STRINGBUILDER sb;
	PR_LIST apps_list;
	PR_STRING path, string;
	ULONG_PTR enum_key = 0;
	INT i = 1;

	if (!apptimer_isanyactive ())
		return;

	// same lifetime rule as in commands_purgeunused(): the entries are used after
	// lock_apps is released (confirmation dialog, filter update, timer reset), so the list
	// owns a reference to each of them instead of a raw g_apps_table pointer
	apps_list = r_obj_createlist (0x10, &r_obj_dereference);

	r_obj_initializestringbuilder (&sb, 0);

	r_queuedlock_acquireshared (&lock_apps);

	while (r_obj_enumhashtablepointer (g_apps_table, (PVOID_PTR)&ptr_app, NULL, &enum_key))
	{
		if (apptimer_isset (ptr_app))
		{
			r_obj_addlistitem (apps_list, r_obj_reference (ptr_app), NULL);

			path = appinfo_getpath (ptr_app);

			if (path)
			{
				r_obj_appendstringbuilderformat (&sb, L"%d. ", i);

				r_obj_appendstringbuilder2 (&sb, &path->sr);

				string = apptimer_formatinterval (ptr_app->timer - r_unixtime_now ());

				if (string)
				{
					r_obj_appendstringbuilder (&sb, L" (");
					r_obj_appendstringbuilder2 (&sb, &string->sr);
					r_obj_appendstringbuilder (&sb, L")");

					r_obj_dereference (string);
				}

				r_obj_appendstringbuilder (&sb, SZ_CRLF);

				r_obj_dereference (path);

				i += 1;
			}
		}
	}

	r_queuedlock_releaseshared (&lock_apps);

	if (!r_obj_isempty2 (apps_list))
	{
		string = r_obj_finalstringbuilder (&sb);

		r_str_trimstring2 (&string->sr, SZ_CRLF, PR_TRIM_END_ONLY);

		if (messagebox_confirm (hwnd, r_locale_getstring (IDS_QUESTION_TIMERS), string->buffer, CFG_CONFIRM_TIMERS, TRUE))
		{
			for (ULONG_PTR i = 0; i < r_obj_getlistsize (apps_list); i++)
			{
				ptr_app = (PITEM_APP)r_obj_getlistitem (apps_list, i);

				if (ptr_app)
				{
					apptimer_reset (ptr_app);

					listview_updateitemby_param (hwnd, ptr_app->app_hash, TRUE);
				}
			}

			// after the reset: the apps are blocked again, so their permits go (and the ones of
			// "Trusted apps only" with them)
			if (wfp_isfiltersinstalled ())
				wfp_createappfilters (wfp_getenginehandle (), apps_list, DBG_ARG, FALSE);

			listview_updateby_id (hwnd, DATA_LISTVIEW_CURRENT, PR_UPDATE_TYPE | PR_UPDATE_FORCE);

			rulesfile_save (hwnd);
		}
	}

	r_obj_deletestringbuilder (&sb);

	r_obj_dereference (apps_list);
}

VOID commands_selectfont (
	_In_ HWND hwnd,
	_In_ HWND howner
)
{
	CHOOSEFONT cf = {0};
	LOGFONT lf = {0};
	LONG dpi_value;

	cf.lStructSize = sizeof (CHOOSEFONT);
	cf.hwndOwner = howner; // the options page when opened from there, so the dialog stays in front
	cf.Flags = CF_INITTOLOGFONTSTRUCT | CF_NOSCRIPTSEL | CF_LIMITSIZE | CF_NOVERTFONTS;
	cf.nSizeMax = 32;
	cf.nSizeMin = 8;
	cf.lpLogFont = &lf;

	dpi_value = r_dc_getwindowdpi (hwnd);

	r_config_getfont (CFG_FONT, &lf, dpi_value, NULL);

	if (!ChooseFontW (&cf))
		return;

	r_config_setfont (CFG_FONT, &lf, dpi_value, NULL);

	listview_loadfont (dpi_value);
	listview_updateby_id (hwnd, DATA_LISTVIEW_CURRENT, PR_UPDATE_TYPE | PR_UPDATE_FORCE);

	RedrawWindow (hwnd, NULL, NULL, RDW_INVALIDATE | RDW_ERASE | RDW_NOINTERNALPAINT | RDW_ALLCHILDREN | RDW_NOFRAME);
}

_Ret_maybenull_
PR_STRING commands_getblocklistruleurl (
	_In_ HWND hwnd,
	_In_ INT item_id
)
{
	PITEM_RULE ptr_rule;
	PR_STRING url = NULL;

	if (item_id == INT_ERROR)
		return NULL;

	ptr_rule = rulesfile_getrulebyid (listview_getitemcontext (hwnd, IDC_RULES_BLOCKLIST, item_id));

	if (!ptr_rule)
		return NULL;

	if (ptr_rule->type == DATA_RULE_BLOCKLIST && !r_obj_isstringempty (ptr_rule->zone))
		url = blocklist_getsourceurl (&ptr_rule->zone->sr);

	r_obj_dereference (ptr_rule);

	if (url && !r_str_isstartswith2 (&url->sr, L"https://", TRUE) && !r_str_isstartswith2 (&url->sr, L"http://", TRUE))
		r_obj_clearreference ((PVOID_PTR)&url);

	return url;
}
