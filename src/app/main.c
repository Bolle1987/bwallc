// Copyright (c) 2027 Bolle - https://github.com/Bolle1987
// simplewall: Copyright (c) 2016-2026 Henry++

#include "lib/routine.h"
#include "app/main.h"
#include "res/resource.h"
#include "res/resource_strings.h"
#include "app/app_frame.h"
#include "app/instance.h"
#include "app/messagebox.h"
#include "core/autorule.h"
#include "core/config_keys.h"
#include "core/datalocation.h"
#include "core/filtersoff.h"
#include "core/model.h"
#include "core/packages.h"
#include "core/rulesfile.h"
#include "core/state.h"
#include "wfp/acl.h"
#include "wfp/wfp.h"
#include "ui/colors.h"
#include "ui/editor/autoruleui.h"
#include "ui/icons.h"
#include "ui/listview.h"
#include "ui/mainwnd.h"
#include "ui/remoteguard.h"
#include "ui/tabs.h"
#include "ui/theme/theme.h"
#include "ui/toolbar.h"

#pragma comment(lib, "msimg32.lib")
#pragma comment(lib, "crypt32.lib")
#pragma comment(lib, "dnsapi.lib")
#pragma comment(lib, "fwpuclnt.lib")
#pragma comment(lib, "iphlpapi.lib")
#pragma comment(lib, "rpcrt4.lib")
#pragma comment(lib, "winmm.lib")
#pragma comment(lib, "wintrust.lib")

// the remote lockout guard (remoteguard.c) calls it from a thread pool timer as well, so it must
// work while the ui thread is stuck
VOID main_queuefilters (
	_In_ HWND hwnd,
	_In_ BOOLEAN is_install,
	_In_ ENUM_TRIAL_ACTION trial_action
)
{
	PITEM_CONTEXT context;

	context = (PITEM_CONTEXT)r_freelist_allocateitem (&g_context_free_list);

	context->hwnd = hwnd;
	context->is_install = is_install;
	context->trial_action = trial_action;

	wfp_setbusy (TRUE); // until wfp_applythread is through

	_InterlockedIncrement (&g_wfp_queue_count);

	r_workqueue_queueitem (&g_wfp_queue, &wfp_applythread, context);
}

BOOLEAN main_changefilters (
	_In_ HWND hwnd,
	_In_ BOOLEAN is_install,
	_In_ BOOLEAN is_forced
)
{
	PITEM_TAB_CONTEXT tab_context;

	tab_context = listview_getcontext (hwnd, INT_ERROR);

	if (!tab_context)
		return FALSE;

	listview_sort (hwnd, tab_context->listview_id, INT_ERROR, FALSE);

	if (is_forced || wfp_isfiltersinstalled ())
	{
		main_queuefilters (hwnd, is_install, TRIAL_NONE);

		return TRUE;
	}

	r_listview_redraw (hwnd, tab_context->listview_id);

	rulesfile_save (hwnd);

	return FALSE;
}

VOID main_resyncfilters (
	_In_ HWND hwnd
)
{
	ENUM_INSTALL_TYPE install_type;

	wfp_checkfiltersremoved ();

	install_type = wfp_getinstalltype ();

	r_log (LOG_LEVEL_INFO, NULL, L"main_resyncfilters", 0, (install_type != INSTALL_DISABLED) ? L"another process replaced the filters, applying them again" : L"another process removed the filters");

	// the provider now has the lifetime the other process chose (-install -temp or not);
	// a full apply of the other lifetime would replace it
	if (install_type != INSTALL_DISABLED)
		config.is_filterstemporary = (install_type == INSTALL_ENABLED_TEMPORARY);

	// installed: the full apply deletes every filter of the provider and adds the own set.
	// Removed: it only forgets the ids and ends a lockdown or a trial (wfp_applythread)
	main_changefilters (hwnd, install_type != INSTALL_DISABLED, TRUE);
}

// the caller dereferences it
static PR_STRING main_getpausedtext ()
{
	FILTERSOFF_PAUSEDTEXTS texts;

	texts.filters = r_locale_getstring (IDS_STOP_PAUSED_FILTERS);
	texts.autorules = r_locale_getstring (IDS_STOP_PAUSED_AUTORULES);
	texts.appmonitor = r_locale_getstring (IDS_STOP_PAUSED_APPMONITOR);
	texts.newapps = r_locale_getstring (IDS_STOP_PAUSED_NEWAPPS);
	texts.join = r_locale_getstring (IDS_STOP_PAUSED_JOIN);
	texts.pair = r_locale_getstring (IDS_STOP_PAUSED_PAIR);
	texts.text = r_locale_getstring (IDS_STOP_PAUSED_TEXT);

	return filtersoff_formatpausedtext (
		&texts,
		r_config_getboolean (CFG_FILTERS_OFF_PAUSE_AUTO_RULES, TRUE, NULL),
		r_config_getboolean (CFG_FILTERS_OFF_PAUSE_APP_MONITOR, TRUE, NULL),
		r_config_getboolean (CFG_FILTERS_OFF_SKIP_NEW_APPS, TRUE, NULL)
	);
}

// "Disable Windows Firewall" was ticked when protection went on; it is done once the filters are
// installed for good, so a failed or reverted install never leaves the computer with no firewall
static volatile LONG s_main_firewalloff_pending = FALSE;

VOID main_finishfirewalloff (
	_In_ BOOLEAN is_installed
)
{
	// taken once; a caller whose install failed takes it as well to drop it
	if (InterlockedExchange (&s_main_firewalloff_pending, FALSE) && is_installed)
		wfp_firewallenable (FALSE);
}

BOOLEAN main_installmessage (
	_In_opt_ HWND hwnd,
	_In_ BOOLEAN is_install,
	_In_ BOOLEAN is_temporary
)
{
	TASKDIALOGCONFIG tdc = {0};
	TASKDIALOG_NOTES notes = {0};
	WCHAR str_button_text_1[0x40], str_button_text_2[0x40], str_flag[0x80], str_main[0x100], str_content[0x200], radio_text_1[0x80], radio_text_2[0x80];
	TASKDIALOG_BUTTON td_buttons[2] = {0}, td_radios[2] = {0};
	PR_STRING paused_text = NULL;
	INT command_id, radio_id;
	BOOL is_flagchecked;
	HRESULT status;

	tdc.cbSize = sizeof (TASKDIALOGCONFIG);
	tdc.dwFlags = TDF_ENABLE_HYPERLINKS | TDF_ALLOW_DIALOG_CANCELLATION | TDF_NO_SET_FOREGROUND;
	tdc.hwndParent = hwnd;
	tdc.pszWindowTitle = r_app_getname ();
	tdc.pszMainIcon = is_install ? TD_INFORMATION_ICON : TD_WARNING_ICON;
	tdc.pfCallback = &r_msg_callback;
	tdc.nDefaultButton = IDYES;

	notes.tone = is_install ? TASKDIALOG_TONE_ON : TASKDIALOG_TONE_OFF;

	if (is_install ? r_config_getboolean (CFG_WF_DISABLE_ON_START, FALSE, NULL) : r_config_getboolean (CFG_WF_ENABLE_ON_STOP, TRUE, NULL))
		tdc.dwFlags |= TDF_VERIFICATION_FLAG_CHECKED;

	tdc.pButtons = td_buttons;
	tdc.cButtons = RTL_NUMBER_OF (td_buttons);

	r_str_copy (str_button_text_1, RTL_NUMBER_OF (str_button_text_1), toolbar_getstateaction (is_install ? INSTALL_DISABLED : INSTALL_ENABLED));
	r_str_copy (str_button_text_2, RTL_NUMBER_OF (str_button_text_2), r_locale_getstring (IDS_CANCEL));

	td_buttons[0].nButtonID = IDYES;
	td_buttons[0].pszButtonText = str_button_text_1;

	td_buttons[1].nButtonID = IDNO;
	td_buttons[1].pszButtonText = str_button_text_2;

	if (is_install)
	{
		r_str_copy (str_main, RTL_NUMBER_OF (str_main), r_locale_getstring (IDS_QUESTION_START));
		r_str_copy (str_content, RTL_NUMBER_OF (str_content), r_locale_getstring (IDS_QUESTION_START_TEXT));
		r_str_copy (str_flag, RTL_NUMBER_OF (str_flag), r_locale_getstring (IDS_DISABLEWINDOWSFIREWALL_CHK));

		tdc.pRadioButtons = td_radios;
		tdc.cRadioButtons = RTL_NUMBER_OF (td_radios);

		tdc.nDefaultRadioButton = is_temporary ? IDNO : IDYES;

		r_str_copy (radio_text_1, RTL_NUMBER_OF (radio_text_1), r_locale_getstring (IDS_INSTALL_PERMANENT));
		r_str_copy (radio_text_2, RTL_NUMBER_OF (radio_text_2), r_locale_getstring (IDS_INSTALL_TEMPORARY));

		td_radios[0].nButtonID = IDYES;
		td_radios[0].pszButtonText = radio_text_1;

		td_radios[1].nButtonID = IDNO;
		td_radios[1].pszButtonText = radio_text_2;
	}
	else
	{
		r_str_copy (str_main, RTL_NUMBER_OF (str_main), r_locale_getstring (IDS_QUESTION_STOP));
		r_str_copy (str_content, RTL_NUMBER_OF (str_content), r_locale_getstring (IDS_QUESTION_STOP_TEXT));
		r_str_copy (str_flag, RTL_NUMBER_OF (str_flag), r_locale_getstring (IDS_ENABLEWINDOWSFIREWALL_CHK));

		paused_text = main_getpausedtext ();

		notes.content = paused_text->buffer;
	}

	tdc.pszMainInstruction = str_main;
	tdc.pszContent = str_content;
	tdc.pszVerificationText = str_flag;
	tdc.cxWidth = taskdialog_fitwidth (&tdc);

	status = taskdialog_show_ex (&tdc, &notes, &command_id, &radio_id, &is_flagchecked);

	if (paused_text)
		r_obj_dereference (paused_text);

	if (SUCCEEDED (status))
	{
		r_config_setboolean (is_install ? CFG_WF_DISABLE_ON_START : CFG_WF_ENABLE_ON_STOP, is_flagchecked ? TRUE : FALSE, NULL);

		if (command_id == IDYES)
		{
			if (is_install)
			{
				config.is_filterstemporary = (radio_id == IDNO);

				// done once the filters are in (main_finishfirewalloff)
				InterlockedExchange (&s_main_firewalloff_pending, is_flagchecked ? TRUE : FALSE);
			}
			else
			{
				config.is_filterstemporary = FALSE;

				if (is_flagchecked)
					wfp_firewallenable (TRUE);
			}

			return TRUE;
		}
	}

	return FALSE;
}

VOID main_initialize (
	_In_opt_ HWND hwnd
)
{
	ULONG privileges[] = {
		SE_SECURITY_PRIVILEGE,
		SE_TAKE_OWNERSHIP_PRIVILEGE,
		SE_INC_BASE_PRIORITY_PRIVILEGE,
		SE_BACKUP_PRIVILEGE,
		SE_RESTORE_PRIVILEGE,
		SE_DEBUG_PRIVILEGE,
	};

	R_STRINGREF svchost_sr = PR_STRINGREF_INIT (PATH_SVCHOST);
	R_ENVIRONMENT environment;
	NTSTATUS status;
	BOOLEAN is_dark_theme;

	// this is reachable twice (main_parseargs during command line parsing, then WM_INITDIALOG);
	// running the whole initialization a second time would re-create every workqueue, table and
	// free list and leak the first set. only the window-bound part is repeated for the second call.
	if (config.is_initialized)
	{
		if (hwnd)
			packages_monitor_start ();

		return;
	}

	config.is_initialized = TRUE;

	r_sys_setprocessprivilege (NtCurrentProcess (), privileges, RTL_NUMBER_OF (privileges), TRUE);

	r_sys_setenvironment (&environment, PROCESS_PRIORITY_CLASS_HIGH, IoPriorityHigh, MEMORY_PRIORITY_NORMAL);

	r_sys_setprocessenvironment (NtCurrentProcess (), &environment);

	r_sys_setenvironment (&environment, THREAD_PRIORITY_ABOVE_NORMAL, IoPriorityHigh, MEMORY_PRIORITY_NORMAL);

	r_workqueue_initialize (&g_resolve_notify_queue, 2, &environment, L"NotificationQueue");

	r_sys_setenvironment (&environment, THREAD_PRIORITY_BELOW_NORMAL, IoPriorityLow, MEMORY_PRIORITY_NORMAL);

	r_workqueue_initialize (&g_file_queue, 12, &environment, L"FilesQueue");
	r_workqueue_initialize (&g_resolver_queue, 6, &environment, L"ResolverQueue");
	r_workqueue_initialize (&g_log_queue, 6, &environment, L"PacketsQueue");

	r_sys_setenvironment (&environment, THREAD_PRIORITY_HIGHEST, IoPriorityHigh, MEMORY_PRIORITY_NORMAL);

	r_workqueue_initialize (&g_wfp_queue, 1, &environment, L"FiltersQueue");

	r_sys_getsystemroot (&config.windows_dir);

	rulesfile_initialize ();

	config.my_path = r_obj_createstring (r_sys_getimagepath ());

	config.svchost_path = r_obj_concatstringrefs (
		2,
		r_sys_getsystemdirectory (),
		&svchost_sr
	);

	config.system_path = r_obj_createstring (PROC_SYSTEM_NAME);
	config.ntoskrnl_path = r_sys_getkernelfilename (TRUE);

	if (!config.ntoskrnl_path)
		config.ntoskrnl_path = r_obj_createstring (L"ntoskrnl.exe");

	// the kernel is stored in the rules file under the "System" pseudo path (PROC_SYSTEM_NAME);
	// ntoskrnl_path is only the resolved real path, hashing it would orphan every "System" entry
	config.ntoskrnl_hash = r_str_gethash2 (&config.system_path->sr, TRUE);
	config.svchost_hash = r_str_gethash2 (&config.svchost_path->sr, TRUE);
	config.my_hash = r_str_gethash2 (&config.my_path->sr, TRUE);

	r_freelist_initialize (&g_listview_free_list, sizeof (ITEM_LISTVIEW_CONTEXT), 0x800);
	r_freelist_initialize (&g_context_free_list, sizeof (ITEM_CONTEXT), 0x20);

	g_colors_table = r_obj_createhashtable (sizeof (ITEM_COLOR), 0x08, NULL);

	is_dark_theme = r_theme_isdarkselected (); // not light because of high contrast

	config.color_network = colors_add (IDS_HIGHLIGHT_CONNECTION, CFG_HIGHLIGHT_CONNECTION, CFG_COLOR_CONNECTION, is_dark_theme ? LV_COLOR_CONNECTION_DARK : LV_COLOR_CONNECTION);
	config.color_nonremovable = colors_add (IDS_DISABLEREMOVAL, CFG_HIGHLIGHT_UNDELETE, CFG_COLOR_UNDELETE, is_dark_theme ? LV_COLOR_UNDELETE_DARK : LV_COLOR_UNDELETE);
	config.color_invalid = colors_add (IDS_HIGHLIGHT_INVALID, CFG_HIGHLIGHT_INVALID, CFG_COLOR_INVALID, is_dark_theme ? LV_COLOR_INVALID_DARK : LV_COLOR_INVALID);
	config.color_special = colors_add (IDS_HIGHLIGHT_SPECIAL, CFG_HIGHLIGHT_SPECIAL, CFG_COLOR_SPECIAL, is_dark_theme ? LV_COLOR_SPECIAL_DARK : LV_COLOR_SPECIAL);
	config.color_signed = colors_add (IDS_HIGHLIGHT_SIGNED, CFG_HIGHLIGHT_SIGNED, CFG_COLOR_SIGNED, is_dark_theme ? LV_COLOR_SIGNED_DARK : LV_COLOR_SIGNED);
	config.color_system = colors_add (IDS_HIGHLIGHT_SYSTEM, CFG_HIGHLIGHT_SYSTEM, CFG_COLOR_SYSTEM, is_dark_theme ? LV_COLOR_SYSTEM_DARK : LV_COLOR_SYSTEM);
	config.color_pico = colors_add (IDS_HIGHLIGHT_PICO, CFG_HIGHLIGHT_PICO, CFG_COLOR_PICO, is_dark_theme ? LV_COLOR_PICO_DARK : LV_COLOR_PICO);

	acl_generatecredentials ();

	icons_getdefault ();

	g_filter_ids = r_obj_createarray (sizeof (GUID), 0x10, NULL);

	g_apps_table = r_obj_createhashtablepointer (0x20);

	g_rules_list = r_obj_createlist (0x10, &r_obj_dereference);

	g_rules_config = r_obj_createhashtable (sizeof (ITEM_RULE_CONFIG), 0x10, &rulesfile_dereferenceruleconfig);

	g_autorules_list = r_obj_createlist (0x04, &r_obj_dereference);

	g_log_table = r_obj_createhashtablepointer (0x20);

	g_cache_information = r_obj_createhashtablepointer (0x20);
	g_cache_resolution = r_obj_createhashtablepointer (0x20);

	status = NtCreateEvent (&config.hnotify_evt, EVENT_ALL_ACCESS, NULL, NotificationEvent, TRUE);

	if (!NT_SUCCESS (status))
	{
		// keep the handle NULL instead of an indeterminate value: notifications.c waits on it and
		// would otherwise block on (or signal) a foreign handle without any hint why
		config.hnotify_evt = NULL;

		r_log (LOG_LEVEL_ERROR, NULL, L"NtCreateEvent", status, NULL);
	}

	if (hwnd)
		packages_monitor_start ();
}

// The confirmation for -install/-uninstall is a TaskDialog, and it needs a desktop someone can
// see: started as SYSTEM (PsExec, a scheduled task, a remote shell) the process runs on a
// window station without WSF_VISIBLE, where the dialog would wait forever for a click that
// cannot come.
static BOOLEAN main_cmdline_isinteractive ()
{
	USEROBJECTFLAGS flags = {0};
	HWINSTA hwinsta;

	hwinsta = GetProcessWindowStation ();

	if (!hwinsta)
		return FALSE;

	if (!GetUserObjectInformationW (hwinsta, UOI_FLAGS, &flags, sizeof (flags), NULL))
		return TRUE; // unknown, so ask

	return (flags.dwFlags & WSF_VISIBLE) != 0;
}

static VOID main_cmdline_report (
	_In_ R_LOG_LEVEL log_level,
	_In_ LPCWSTR text
)
{
	CHAR buffer[512];
	PR_STRING string;
	HANDLE hstdout;
	HANDLE hconsole;
	INT length;
	ULONG written;

	string = r_format_string (L"%s %s", r_app_getnameshort (), text);

	text = string->buffer;

	r_log (log_level, NULL, L"main_parseargs", 0, text);

	hstdout = GetStdHandle (STD_OUTPUT_HANDLE);

	if (hstdout && hstdout != INVALID_HANDLE_VALUE && GetFileType (hstdout) != FILE_TYPE_CHAR)
	{
		length = WideCharToMultiByte (CP_UTF8, 0, text, -1, buffer, RTL_NUMBER_OF (buffer) - 2, NULL, NULL);

		if (length > 0)
		{
			buffer[length - 1] = '\r';
			buffer[length] = '\n';

			WriteFile (hstdout, buffer, (ULONG)length + 1, &written, NULL);
		}

		r_obj_dereference (string);

		return;
	}

	if (!AttachConsole (ATTACH_PARENT_PROCESS))
	{
		r_obj_dereference (string);

		return;
	}

	hconsole = CreateFileW (L"CONOUT$", GENERIC_WRITE, FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL);

	if (hconsole != INVALID_HANDLE_VALUE)
	{
		WriteConsoleW (hconsole, L"\r\n", 2, &written, NULL);
		WriteConsoleW (hconsole, text, (ULONG)wcslen (text), &written, NULL);
		WriteConsoleW (hconsole, L"\r\n", 2, &written, NULL);

		CloseHandle (hconsole);
	}

	FreeConsole ();

	r_obj_dereference (string);
}

// what a command line run ends with: done (ERROR_SUCCESS), declined or not confirmable
// (ERROR_CANCELLED) or failed (ERROR_FUNCTION_FAILED, or the status of a filter engine that
// could not be opened); the uninstaller keeps bwall classic while -uninstall does not end with
// ERROR_SUCCESS. A command started without admin rights ends with
// the exit code of its elevated run (app_frame_runasadmin); a start that ends before any command
// ran (no elevation, a data folder that cannot be determined) keeps ERROR_APP_INIT_FAILURE.
// A running instance does not stop a command: the single-instance check in app_frame_initialize
// comes after it, and the running window takes the new filters over (main_resyncfilters).
static ULONG s_app_cmdline_exitcode = ERROR_APP_INIT_FAILURE;

// the engine status is the exit code, never one the uninstaller reads as "removed" or "declined"
static VOID main_cmdline_enginefailed (
	_In_ LPCWSTR command,
	_In_ ULONG status,
	_In_ BOOLEAN is_message
)
{
	PR_STRING text;

	text = r_format_string (L"%s: the filter engine could not be opened (error %" TEXT (PR_ULONG) L"), nothing was changed.", command, status);

	main_cmdline_report (LOG_LEVEL_CRITICAL, text->buffer);

	r_obj_dereference (text);

	if (is_message)
		messagebox_error (NULL, r_locale_getstring (IDS_WFP_ENGINE_FAILED), status, NULL, ET_WINDOWS);

	s_app_cmdline_exitcode = (status == ERROR_SUCCESS || status == ERROR_CANCELLED) ? ERROR_FUNCTION_FAILED : status;
}

static BOOLEAN main_settlefounddata ()
{
	PR_STRING directory;
	PR_STRING text;

	directory = r_app_getfounddatadirectory ();

	if (!directory)
		return TRUE;

	if (!main_cmdline_isinteractive ())
	{
		text = r_format_string (L"found %s and there is no visible desktop to ask on, nothing was changed. Start bwall classic in a signed-in session to decide.", directory->buffer);

		main_cmdline_report (LOG_LEVEL_WARNING, text->buffer);

		r_obj_dereference (text);

		return FALSE;
	}

	return NT_SUCCESS (datalocation_settlefound ());
}

static BOOLEAN main_takeover ()
{
	NTSTATUS status;

	status = datalocation_takeover (main_cmdline_isinteractive ());

	if (status == STATUS_CANCELLED)
		main_cmdline_report (LOG_LEVEL_WARNING, L"could not show the question whether to import settings and rules from the program folder, nothing was changed. The next start asks again.");

	return NT_SUCCESS (status);
}

BOOLEAN NTAPI main_parseargs (
	_In_ R_CMDLINE_INFO_CLASS info_class
)
{
	HANDLE hengine;
	ULONG engine_status;

	// before main_initialize reads the configuration
	if (info_class == CmdlineInstall && r_app_getfounddatadirectory ())
	{
		if (r_sys_getopt (r_sys_getcommandline (), L"silent", NULL))
		{
			main_cmdline_report (LOG_LEVEL_WARNING, L"-install: the data folder waits for a decision, nothing was changed. Start bwall classic and answer the question first.");

			s_app_cmdline_exitcode = ERROR_CANCELLED;

			return TRUE;
		}

		if (!main_settlefounddata ())
		{
			s_app_cmdline_exitcode = ERROR_CANCELLED;

			return TRUE;
		}
	}

	// main_initialize() enables SE_TAKE_OWNERSHIP/SE_SECURITY for this process and has to run
	// before the wfp session is opened. Tearing filters down resets the hardened dacl that
	// acl_setfiltersecurity() put on them, which needs WRITE_OWNER; the deny-everyone ace in
	// that dacl grants it to nobody, so it can only come from SeTakeOwnershipPrivilege.
	// The gui initializes at WM_INITDIALOG, before it touches the engine.
	main_initialize (NULL);

	// the session is opened by the commands that need it, after the checks for -silent and the
	// desktop: an error dialog without a visible desktop would wait forever, as the question does
	switch (info_class)
	{
		case CmdlineHelp:
		{
			PR_STRING help_text;
			LPCWSTR name;

			// -skipuac and the -selftest-* switches are internal
			name = r_app_getnameshort ();

			help_text = r_format_string (
				L"%s.exe -install - %s\r\n"
				L"%s.exe -install -temp - %s\r\n"
				L"%s.exe -install -silent - %s\r\n"
				L"%s.exe -uninstall - %s\r\n"
				L"%s.exe -portable - %s\r\n"
				L"%s.exe -minimized - %s\r\n"
				L"%s.exe -help - %s",
				name, r_locale_getstring (IDS_CMDLINE_INSTALL),
				name, r_locale_getstring (IDS_CMDLINE_INSTALL_TEMP),
				name, r_locale_getstring (IDS_CMDLINE_INSTALL_SILENT),
				name, r_locale_getstring (IDS_CMDLINE_UNINSTALL),
				name, r_locale_getstring (IDS_CMDLINE_PORTABLE),
				name, r_locale_getstring (IDS_CMDLINE_MINIMIZED),
				name, r_locale_getstring (IDS_CMDLINE_HELP)
			);

			messagebox_show (NULL, MB_OK | MB_ICONINFORMATION, r_locale_getstring (IDS_CMDLINE_TITLE), help_text->buffer);

			r_obj_dereference (help_text);

			s_app_cmdline_exitcode = ERROR_SUCCESS;

			return TRUE;
		}

		case CmdlineInstall:
		{
			BOOLEAN is_installed = FALSE;
			BOOLEAN is_silent;
			BOOLEAN is_temporary;

			is_silent = r_sys_getopt (r_sys_getcommandline (), L"silent", NULL);

			if (!is_silent && !main_cmdline_isinteractive ())
			{
				main_cmdline_report (LOG_LEVEL_WARNING, L"-install: no visible desktop to confirm on, nothing was changed. Add -silent to enable protection without the prompt.");

				s_app_cmdline_exitcode = ERROR_CANCELLED;

				return TRUE;
			}

			hengine = wfp_getenginehandle_ex (FALSE, &engine_status);

			if (!hengine)
			{
				main_cmdline_enginefailed (L"-install", engine_status, !is_silent);

				return TRUE;
			}

			is_temporary = r_sys_getopt (r_sys_getcommandline (), L"temp", NULL);

			// -temp chooses "until the next restart" in the question; what is chosen there counts
			if (is_silent)
			{
				if (is_temporary)
					config.is_filterstemporary = TRUE;
			}
			else if (!main_installmessage (NULL, TRUE, is_temporary))
			{
				main_cmdline_report (LOG_LEVEL_INFO, L"-install: declined, nothing was changed.");

				s_app_cmdline_exitcode = ERROR_CANCELLED;

				return TRUE;
			}

			rulesfile_initialize ();
			rulesfile_load (NULL, NULL, NULL);

			// single apps or rules that cannot be installed (missing file, invalid address) are
			// not a failure here, they are highlighted in the list as at the gui start
			if (wfp_initialize (NULL, hengine))
				is_installed = wfp_installfilters (hengine) && wfp_isfiltersinstalled ();

			wfp_uninitialize (hengine, FALSE);

			// the old filters of a running instance are gone, the new ones are not its own
			instance_signalfilterschanged ();

			main_finishfirewalloff (is_installed);

			if (is_installed)
			{
				main_cmdline_report (LOG_LEVEL_INFO, L"-install: the filters were installed.");

				s_app_cmdline_exitcode = ERROR_SUCCESS;
			}
			else
			{
				main_cmdline_report (LOG_LEVEL_ERROR, L"-install: the filters could not be installed, see the error log.");

				s_app_cmdline_exitcode = ERROR_FUNCTION_FAILED;
			}

			return TRUE;
		}

		case CmdlineUninstall:
		{
			// there is no -uninstall -silent: removing the filters always needs a confirmation,
			// otherwise any process could disable them
			hengine = wfp_getenginehandle_ex (FALSE, &engine_status);

			if (!hengine)
			{
				main_cmdline_enginefailed (L"-uninstall", engine_status, main_cmdline_isinteractive ());

				return TRUE;
			}

			ENUM_INSTALL_TYPE type;
			engine_status = wfp_queryprovider (hengine, &type);

			if (engine_status != ERROR_SUCCESS && engine_status != FWP_E_PROVIDER_NOT_FOUND)
			{
				main_cmdline_report (LOG_LEVEL_ERROR, L"-uninstall: could not query the filter provider.");
				s_app_cmdline_exitcode = ERROR_FUNCTION_FAILED;
				return TRUE;
			}

			if (engine_status == FWP_E_PROVIDER_NOT_FOUND)
			{
				main_cmdline_report (LOG_LEVEL_INFO, L"-uninstall: no filters of this program are installed, nothing was changed.");

				s_app_cmdline_exitcode = ERROR_SUCCESS;

				return TRUE;
			}

			if (!main_cmdline_isinteractive ())
			{
				main_cmdline_report (LOG_LEVEL_WARNING, L"-uninstall: no visible desktop to confirm on (started as SYSTEM or without a user session?), the filters are still active. Run it in a signed-in user session, or start the program there and use \"Disable protection\".");

				s_app_cmdline_exitcode = ERROR_CANCELLED;

				return TRUE;
			}

			if (!main_installmessage (NULL, FALSE, FALSE))
			{
				main_cmdline_report (LOG_LEVEL_INFO, L"-uninstall: declined, the filters are still active.");

				s_app_cmdline_exitcode = ERROR_CANCELLED;
			}
			else
			{
				// tear the filters down through the same initialized engine the -install branch
				// and the gui use; without the rules file and wfp_initialize the session is only
				// half set up and FwpmFilterDeleteByKey0 fails
				rulesfile_initialize ();
				rulesfile_load (NULL, NULL, NULL);

				if (wfp_initialize (NULL, hengine) && wfp_destroyfilters (hengine))
					wfp_uninitialize (hengine, TRUE);

				// a running instance forgets its filter ids, or puts its filters back should the
				// provider still be there
				instance_signalfilterschanged ();

				if (wfp_queryprovider (hengine, &type) != FWP_E_PROVIDER_NOT_FOUND)
				{
					main_cmdline_report (LOG_LEVEL_ERROR, L"-uninstall: the filters could not be removed, see the error log.");

					s_app_cmdline_exitcode = ERROR_FUNCTION_FAILED;
				}
				else
				{
					main_cmdline_report (LOG_LEVEL_INFO, L"-uninstall: the filters were removed.");

					s_app_cmdline_exitcode = ERROR_SUCCESS;
				}
			}

			return TRUE;
		}

		default:
		{
			return FALSE;
		}
	}
}

INT APIENTRY wWinMain (
	_In_ HINSTANCE hinst,
	_In_opt_ HINSTANCE prev_hinst,
	_In_ LPWSTR cmdline,
	_In_ INT show_cmd
)
{
	HWND hwnd;

	// the library learns the program's name, version and callbacks before anything else runs:
	// the selftests below log, and a log line already needs the data folder and the name
	app_frame_setinfo ();

	// test-only switches for the sandbox, never listed in -help; checked on the plain GetCommandLineW
	// before anything else runs, so each calls only the function under test
	if (r_sys_getopt (GetCommandLineW (), L"selftest-signature", NULL) && !r_sys_getopt (GetCommandLineW (), L"skipuac", NULL))
		return autorule_selftest_signature () ? 0 : 1;

	if (r_sys_getopt (GetCommandLineW (), L"selftest-tabfill", NULL) && !r_sys_getopt (GetCommandLineW (), L"skipuac", NULL))
		return tabs_fill_selftest () ? 0 : 1;

	// the built-in English texts as the last-resort locale fallback; must come before
	// app_frame_initialize (), which runs main_parseargs () itself for -install/-uninstall/-help
	r_locale_setfallbackmap (resource_string_map, resource_string_map_count);

	// a command line run ends here too (main_parseargs returned TRUE)
	if (!app_frame_initialize (&main_parseargs))
		return (INT)s_app_cmdline_exitcode;

	// after the elevation and the single-instance check, before the main window reads the
	// rules file from the data folder
	datalocation_reportrejected ();

	if (!main_settlefounddata ())
		return ERROR_APP_INIT_FAILURE;

	if (!main_takeover ())
		return ERROR_APP_INIT_FAILURE;

	hwnd = app_frame_createwindow (hinst, MAKEINTRESOURCE (IDD_MAIN), MAKEINTRESOURCE (IDI_MAIN), &mainwnd_dlgproc);

	if (!hwnd)
		return ERROR_APP_INIT_FAILURE;

	autoruleui_warnhashes (hwnd);

	return r_wnd_message_callback (hwnd, MAKEINTRESOURCE (IDA_MAIN));
}
