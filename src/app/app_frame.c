// Copyright (c) 2027 Bolle - https://github.com/Bolle1987
// simplewall: Copyright (c) 2016-2026 Henry++

#include "lib/routine.h"
#include "app/app_frame.h"
#include "app.h"
#include "res/resource.h"
#include "app/autorun.h"
#include "app/crashdump.h"
#include "app/instance.h"
#include "app/messagebox.h"
#include "app/messages.h"
#include "app/skipuac.h"
#include "core/config_keys.h"
#include "core/model.h"
#include "core/state.h"
#include "ui/options/options_frame.h"
#include "ui/theme/theme.h"

static LONG64 volatile s_app_frame_log_timestamp = 0;

static VOID NTAPI app_frame_onlogentry (
	_In_ R_LOG_LEVEL log_level,
	_In_ LPCGUID tray_guid,
	_In_ LONG64 timestamp
)
{
	LONG64 last_timestamp;
	ULONG number;

	number = r_log_leveltrayicon (log_level);

	if (!r_config_getboolean (CFG_NOTIFICATIONS_SOUND, TRUE, NULL))
		number |= NIIF_NOSOUND;

	// claimed atomically, so two concurrent loggers cannot both pass the check and show two balloons
	last_timestamp = _InterlockedCompareExchange64 (&s_app_frame_log_timestamp, 0, 0);

	if ((timestamp - last_timestamp) > APP_ERROR_PERIOD)
	{
		if (_InterlockedCompareExchange64 (&s_app_frame_log_timestamp, timestamp, last_timestamp) == last_timestamp)
			r_tray_popup (app_frame_gethwnd (), tray_guid, number, r_app_getname (), r_locale_getstring (IDS_ERRORLOG_TRAY));
	}
}

static VOID NTAPI app_frame_onlocalechanged (
	VOID
)
{
	HWND hwindow;

	hwindow = app_frame_gethwnd ();

	if (hwindow)
		r_wnd_sendmessage (hwindow, 0, RM_LOCALIZE, 0, 0);

	hwindow = options_frame_getwindow ();

	if (hwindow)
	{
		r_wnd_sendmessage (hwindow, 0, RM_LOCALIZE, 0, 0);

		theme_initialize (hwindow, r_theme_isenabled ());
	}
}

static volatile LONG s_config_error_pending;

static VOID NTAPI app_frame_configerror (
	_In_ NTSTATUS status
)
{
	HWND hwnd = app_frame_gethwnd ();

	if (hwnd && !_InterlockedCompareExchange (&s_config_error_pending, TRUE, FALSE))
	{
		if (!PostMessageW (hwnd, WM_CONFIG_ERROR, (WPARAM)status, 0))
			_InterlockedExchange (&s_config_error_pending, FALSE);
	}
}

VOID app_frame_configerrorhandled ()
{
	_InterlockedExchange (&s_config_error_pending, FALSE);
}

VOID app_frame_setinfo ()
{
	R_APP_INFO info = {0};

	info.name = APP_NAME;
	info.name_short = APP_NAME_SHORT;
	info.version = APP_VERSION;
	info.website_url = APP_WEBSITE_URL;

	info.localize_msg = RM_LOCALIZE;
	info.tray_popup_msg = RM_TRAY_POPUP;

	// "-portable" counts only when the arguments are the user's own: started through the elevated start
	// task they may come from any program
	info.is_portable_switch = !skipuac_isstartedbytask () && r_sys_getopt (r_sys_getcommandline (), L"portable", NULL);

	info.config_error = &app_frame_configerror;
	info.log_callback = &app_frame_onlogentry;
	info.locale_callback = &app_frame_onlocalechanged;

	r_app_setinfo (&info);
}

static struct
{
	WNDPROC wnd_proc;
	HANDLE hmutex;
	HWND hwnd;

	ULONG taskbar_msg;
	ULONG taskbarbutton_msg;
	ULONG closeforupdate_msg;

	BOOLEAN is_needmaximize;
} app_main = {0};

HWND app_frame_gethwnd ()
{
	return app_main.hwnd;
}

VOID app_frame_sethwnd (
	_In_opt_ HWND hwnd
)
{
	app_main.hwnd = hwnd;
}

BOOLEAN app_frame_initialize_com ()
{
	HRESULT status;

	status = CoInitializeEx (NULL, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);

	if (FAILED (status))
	{
		messagebox_reporterror (r_locale_getstring (IDS_COM_FAILED), NULL, status, ET_WINDOWS);

		return FALSE;
	}

	return TRUE;
}

VOID app_frame_initialize_components ()
{
	r_obj_clearreference (&app_global.locale.default_name);

	app_global.locale.resource_name = r_obj_createstring (APP_LANGUAGE_DEFAULT);

	r_app_initialize_locale ();

	if (!app_main.taskbar_msg)
		app_main.taskbar_msg = RegisterWindowMessageW (L"TaskbarCreated");

	// sent by Explorer whenever it creates the taskbar button of the window anew, e.g. when the
	// taskbar moves to another monitor; the button may have missed the icon then
	if (!app_main.taskbarbutton_msg)
		app_main.taskbarbutton_msg = RegisterWindowMessageW (L"TaskbarButtonCreated");

	// the installer (scripts/installer.iss) sends it to end a running instance before it replaces the files
	if (!app_main.closeforupdate_msg)
	{
		PR_STRING msg_name;

		msg_name = r_format_string (L"%sCloseForUpdate", r_app_getnameshort ());

		app_main.closeforupdate_msg = RegisterWindowMessageW (msg_name->buffer);

		r_obj_dereference (msg_name);
	}

	options_frame_initialize ();
}

static BOOLEAN app_frame_askretryelevation ()
{
	TASKDIALOGCONFIG tdc = {0};
	TASKDIALOG_BUTTON td_buttons[2] = {0};
	INT command_id = 0;

	td_buttons[0].nButtonID = IDRETRY;
	td_buttons[0].pszButtonText = r_locale_getstring (IDS_TRYAGAIN);

	td_buttons[1].nButtonID = IDCLOSE;
	td_buttons[1].pszButtonText = r_locale_getstring (IDS_CLOSE);

	tdc.cbSize = sizeof (tdc);
	tdc.dwFlags = TDF_ALLOW_DIALOG_CANCELLATION | TDF_SIZE_TO_CONTENT;
	tdc.hInstance = r_sys_getimagebase ();
	tdc.pszMainIcon = TD_WARNING_ICON;
	tdc.pszWindowTitle = r_app_getname ();
	tdc.pszMainInstruction = r_locale_getstring (IDS_ADMINRIGHTS_REQUIRED);
	tdc.pszContent = r_locale_getstring (IDS_ADMINRIGHTS_DECLINED);
	tdc.pfCallback = &r_msg_callback;
	tdc.pButtons = td_buttons;
	tdc.cButtons = RTL_NUMBER_OF (td_buttons);
	tdc.nDefaultButton = IDRETRY;
	tdc.cxWidth = taskdialog_fitwidth (&tdc);

	if (taskdialog_show (&tdc, &command_id, NULL) != S_OK)
		return FALSE;

	return (command_id == IDRETRY);
}

static BOOLEAN app_frame_takeadminmutex (
	_In_ BOOLEAN is_foreign,
	_In_ NTSTATUS mutant_status
)
{
	NTSTATUS status;
	BOOLEAN is_running;

	status = instance_acquireadminmutex (&is_running);

	if (!NT_SUCCESS (status))
	{
		if (is_foreign)
		{
			r_log (LOG_LEVEL_WARNING, NULL, L"CreatePrivateNamespaceW", status, L"the administrators' single-instance mutant could not be used");
			r_log (LOG_LEVEL_WARNING, NULL, L"r_mutant_create", mutant_status, L"the single-instance mutant was created by another account, started without it");
		}
		else
		{
			r_log (LOG_LEVEL_WARNING, NULL, L"CreatePrivateNamespaceW", status, L"the administrators' single-instance mutant could not be used, started with the global one");
		}

		return TRUE;
	}

	if (is_running)
	{
		// an instance that started while another account held the global name
		r_mutant_destroy (&app_main.hmutex);

		r_log (LOG_LEVEL_INFO, NULL, L"r_mutant_create", mutant_status, L"an instance is already running, this start ends");

		if (instance_reportothersession (TRUE))
			return FALSE;

		if (!instance_isbackgroundstart ())
			instance_bringtofront ();

		return FALSE;
	}

	if (is_foreign)
		r_log (LOG_LEVEL_WARNING, NULL, L"r_mutant_create", mutant_status, L"the single-instance mutant was created by another account, started with the administrators' mutant");

	return TRUE;
}

BOOLEAN app_frame_initialize (
	_In_opt_ PR_CMDLINE_CALLBACK cmd_callback
)
{
	PR_STRING data_dir;
	PR_STRING rejected_path;
	NTSTATUS rejected_status;
	NTSTATUS mutant_status;
	BOOLEAN is_foreign;

	r_app_initialize_mitigations ();

	// win10rs1+
	r_sys_setthreadname (NtCurrentThread (), L"MainThread");

	r_app_initialize_controls ();

	r_app_initialize_dll ();

#if !defined(_DEBUG)
	crashdump_initialize ();
#endif

	if (!app_frame_initialize_com ())
		return FALSE;

	app_frame_initialize_components ();

	if (!r_sys_iselevated ())
	{
		NTSTATUS elevation_status;
		BOOLEAN is_command;

		// a start through the task runs no command, so it counts as a normal start
		is_command = !skipuac_isstartedbytask () && (
			r_sys_getopt (r_sys_getcommandline (), L"help", NULL) ||
			r_sys_getopt (r_sys_getcommandline (), L"install", NULL) ||
			r_sys_getopt (r_sys_getcommandline (), L"uninstall", NULL));

		if (!is_command)
		{
			if (instance_isrunningbeforeelevation ())
				return FALSE;
		}

		do
		{
			elevation_status = app_frame_runasadmin (is_command);
		}
		while (elevation_status == STATUS_CANCELLED && app_frame_askretryelevation ());

		if (elevation_status != STATUS_SUCCESS && elevation_status != STATUS_CANCELLED)
			messagebox_reporterror (r_locale_getstring (IDS_ADMINRIGHTS_REQUIRED), NULL, elevation_status, ET_NATIVE);

		return FALSE;
	}

	if (!autorun_isenabled ())
		r_sys_registerrestart (TRUE);

	AllowSetForegroundWindow (ASFW_ANY);

	data_dir = r_app_getdatadirectory ();

	// started through the skip-uac task: the arguments may come from any program of the
	// user, so none of the commands runs, only the normal window
	if (!skipuac_isstartedbytask ())
	{
		if (cmd_callback)
		{
			// only a data folder that cannot be determined stops a command (ERROR_APP_INIT_FAILURE);
			// a rejected folder or one that waits for a decision does not
			if (!data_dir && !r_app_getfounddatadirectory () && (
				r_sys_getopt (r_sys_getcommandline (), L"help", NULL) ||
				r_sys_getopt (r_sys_getcommandline (), L"install", NULL) ||
				r_sys_getopt (r_sys_getcommandline (), L"uninstall", NULL)))
			{
				rejected_path = r_app_getrejecteddatadirectory (&rejected_status);

				if (!rejected_path)
				{
					r_log (LOG_LEVEL_ERROR, NULL, L"r_app_getdatadirectory", STATUS_OBJECT_PATH_NOT_FOUND, L"the data folder could not be determined, the command did not run");

					return FALSE;
				}

				r_obj_dereference (rejected_path);
			}

			if (r_sys_getopt (r_sys_getcommandline (), L"help", NULL))
			{
				if (cmd_callback (CmdlineHelp))
					return FALSE;
			}

			if (r_sys_getopt (r_sys_getcommandline (), L"install", NULL))
			{
				if (cmd_callback (CmdlineInstall))
					return FALSE;
			}

			if (r_sys_getopt (r_sys_getcommandline (), L"uninstall", NULL))
			{
				if (cmd_callback (CmdlineUninstall))
					return FALSE;
			}
		}
		else
		{
			if (r_sys_getopt (r_sys_getcommandline (), L"help", NULL))
				return FALSE;

			if (r_sys_getopt (r_sys_getcommandline (), L"install", NULL))
				return FALSE;

			if (r_sys_getopt (r_sys_getcommandline (), L"uninstall", NULL))
				return FALSE;
		}
	}

	// the check and the creation must be one atomic step, or two instances started at once could both
	// run. r_mutant_create opens an existing mutant, so a running instance shows up as
	// STATUS_OBJECT_NAME_EXISTS; one of another user that this caller may not open fully gives
	// STATUS_ACCESS_DENIED
	mutant_status = r_mutant_create (instance_getmutexname (), MUTANT_ALL_ACCESS, TRUE, &app_main.hmutex);

	if (mutant_status == STATUS_OBJECT_NAME_EXISTS || mutant_status == STATUS_OBJECT_NAME_COLLISION || mutant_status == STATUS_ACCESS_DENIED)
	{
		// This process runs elevated, and the mutant of an instance grants the administrators
		// full access with them as owner. A standard user may create the machine-wide name
		// first; such an object stands for no instance, so this start only ends for one it finds.
		is_foreign = !instance_isownedbyadmins (app_main.hmutex);

		// Only system and administrators may wait on such a mutant (r_mutant_create), so when no
		// process holds it, the instance that created it has ended while another account keeps
		// a handle open, which keeps the object alive. Taking it over is the same as creating it.
		if (!is_foreign && instance_acquireorphaned (app_main.hmutex))
		{
			r_log (LOG_LEVEL_WARNING, NULL, L"r_mutant_create", mutant_status, L"the single-instance mutant was left by an instance that has ended, it is used again");

			return app_frame_takeadminmutex (FALSE, mutant_status);
		}

		if (app_main.hmutex)
		{
			NtClose (app_main.hmutex); // not ours: release the handle to the other instance's mutant

			app_main.hmutex = NULL;
		}

		// windows of another session cannot be brought to the front from here, so say where
		// it runs instead of exiting without a word. A foreign mutant proves no instance, so
		// there only an elevated process of this name counts.
		if (instance_reportothersession (is_foreign))
			return FALSE;

		if (instance_isbackgroundstart () && (!is_foreign || instance_isrunningwindow ()))
		{
			r_log (LOG_LEVEL_INFO, NULL, L"r_mutant_create", mutant_status, L"an instance is already running, the start with -minimized ends");

			return FALSE;
		}

		if (!is_foreign || instance_isrunningwindow ())
		{
			r_log (LOG_LEVEL_INFO, NULL, L"r_mutant_create", mutant_status, L"an instance is already running, this start ends");

			// started through the skip-uac task or the uac prompt this process may lack the foreground right for
			// a window of another process, so the running instance is asked to come forward itself; activating
			// the window directly is the fallback when it does not answer
			instance_bringtofront ();

			return FALSE;
		}

		return app_frame_takeadminmutex (TRUE, mutant_status);
	}
	else if (!NT_SUCCESS (mutant_status))
	{
		// without the single-instance mutant it is not safe to continue
		r_log (LOG_LEVEL_CRITICAL, NULL, L"r_mutant_create", mutant_status, instance_getmutexname ());

		return FALSE;
	}

	return app_frame_takeadminmutex (FALSE, mutant_status);
}

// a failed save or an open modal window keeps the instance alive, so setup can abort
static VOID app_frame_closeforupdate (
	_In_ HWND hwnd
)
{
	GUITHREADINFO gui_info = {0};
	HWND hnotification;
	NTSTATUS status;

	gui_info.cbSize = sizeof (gui_info);

	// an open menu first ends its own loop, then the message comes again from the main loop
	if (GetGUIThreadInfo (GetCurrentThreadId (), &gui_info) && (gui_info.flags & (GUI_INMENUMODE | GUI_POPUPMENUMODE)))
	{
		EndMenu ();

		PostMessageW (hwnd, app_main.closeforupdate_msg, 0, 0);

		return;
	}

	status = (NTSTATUS)CallWindowProcW (app_main.wnd_proc, hwnd, RM_CONFIG_SAVE, 0, 0);

	if (!NT_SUCCESS (status))
	{
		r_log (LOG_LEVEL_ERROR, NULL, TEXT (__FUNCTION__), status, L"could not save settings; keeping the application running");

		return;
	}

	hnotification = _InterlockedCompareExchangePointer ((volatile PVOID_PTR)&config.hnotification, NULL, NULL);

	if (!IsWindowEnabled (hwnd) || (hnotification && !IsWindowEnabled (hnotification)))
	{
		r_log (LOG_LEVEL_INFO, NULL, L"app_frame_closeforupdate", 0, L"a modal window is open; keeping the application running");

		return;
	}

	DestroyWindow (hwnd);
}

static VOID app_frame_retrytrayicon (
	_In_ HWND hwnd
)
{
	if (config.is_tray_registered || !r_config_getboolean (CFG_TRAY_ICON_ENABLED, TRUE, NULL))
		return;

	r_wnd_sendmessage (hwnd, 0, RM_TASKBARCREATED, 0, 0);

	if (!config.is_tray_registered && !IsWindowVisible (hwnd))
	{
		BOOLEAN restore_maximized = app_main.is_needmaximize;
		WINDOWPLACEMENT placement = {0};

		app_main.is_needmaximize = FALSE;

		ShowWindow (hwnd, SW_SHOWMINNOACTIVE);

		placement.length = sizeof (placement);

		if (restore_maximized && GetWindowPlacement (hwnd, &placement) && placement.showCmd == SW_SHOWMINIMIZED)
		{
			placement.flags |= WPF_RESTORETOMAXIMIZED;

			SetWindowPlacement (hwnd, &placement);
		}
	}
}

static VOID app_frame_scheduletrayretry (
	_In_ HWND hwnd
)
{
	if (!config.is_tray_registered && r_config_getboolean (CFG_TRAY_ICON_ENABLED, TRUE, NULL))
	{
		if (!SetTimer (hwnd, TIMERID_TRAYICON_RETRY, 1000, NULL))
			app_frame_retrytrayicon (hwnd);
	}
}

LRESULT CALLBACK app_frame_dlgproc (
	_In_ HWND hwnd,
	_In_ UINT msg,
	_In_ WPARAM wparam,
	_In_ LPARAM lparam
)
{
	if (!app_main.wnd_proc)
		return FALSE;

	if (app_main.taskbar_msg && msg == app_main.taskbar_msg)
	{
		LRESULT result = CallWindowProcW (app_main.wnd_proc, hwnd, RM_TASKBARCREATED, 0, 0);

		if (!IsWindowVisible (hwnd))
			app_frame_scheduletrayretry (hwnd);

		return result;
	}

	if (app_main.taskbarbutton_msg && msg == app_main.taskbarbutton_msg)
		return CallWindowProcW (app_main.wnd_proc, hwnd, RM_TASKBARBUTTONCREATED, 0, 0);

	if (app_main.closeforupdate_msg && msg == app_main.closeforupdate_msg)
	{
		app_frame_closeforupdate (hwnd);

		return TRUE;
	}

	switch (msg)
	{
		// a second start in this session that is not elevated cannot show this window across uipi, so it
		// asks here
		case WM_COPYDATA:
		{
			PCOPYDATASTRUCT copy_data = (PCOPYDATASTRUCT)lparam;

			if (!copy_data || copy_data->dwData != APP_COPYDATA_ACTIVATE)
				break;

			r_wnd_toggle (hwnd, TRUE);

			SetWindowLongPtrW (hwnd, DWLP_MSGRESULT, TRUE);

			return TRUE;
		}

		case RM_LOCALIZE:
		{
			CallWindowProcW (app_main.wnd_proc, hwnd, msg, wparam, lparam);

			RedrawWindow (hwnd, NULL, NULL, RDW_ERASENOW | RDW_INVALIDATE);

			DrawMenuBar (hwnd);

			break;
		}

		case WM_DESTROY:
		{
			r_window_saveposition (hwnd, CFG_SECTION_WINDOW);
			break;
		}

		// the main window commits its pending work first (mainwnd_dlgproc); the session may end
		// in any case
		case WM_QUERYENDSESSION:
		{
			CallWindowProcW (app_main.wnd_proc, hwnd, msg, wparam, lparam);

			SetWindowLongPtrW (hwnd, DWLP_MSGRESULT, TRUE); // a dialog procedure answers through DWLP_MSGRESULT

			return TRUE;
		}

		// the process ends after this message without WM_DESTROY
		case WM_ENDSESSION:
		{
			if (wparam)
				r_window_saveposition (hwnd, CFG_SECTION_WINDOW);

			break;
		}

		case WM_TIMER:
		{
			if (wparam == TIMERID_TRAYICON_RETRY && KillTimer (hwnd, TIMERID_TRAYICON_RETRY))
			{
				app_frame_retrytrayicon (hwnd);

				return TRUE;
			}

			break;
		}

		case WM_SIZE:
		{
			if (wparam == SIZE_MINIMIZED && config.is_tray_registered)
			{
				if (r_config_getboolean (CFG_MINIMIZE_TO_TRAY, TRUE, NULL) && r_config_getboolean (CFG_TRAY_ICON_ENABLED, TRUE, NULL))
					ShowWindow (hwnd, SW_HIDE);
			}

			break;
		}

		case WM_EXITSIZEMOVE:
		{
			r_window_saveposition (hwnd, CFG_SECTION_WINDOW);

			InvalidateRect (hwnd, NULL, TRUE);

			break;
		}

		case WM_SYSCOMMAND:
		{
			if (wparam == SC_CLOSE)
			{
				if (r_config_getboolean (CFG_CLOSE_TO_TRAY, TRUE, NULL) && r_config_getboolean (CFG_TRAY_ICON_ENABLED, TRUE, NULL))
				{
					ShowWindow (hwnd, config.is_tray_registered ? SW_HIDE : SW_SHOWMINNOACTIVE);

					return TRUE;
				}
			}

			break;
		}

		case WM_SHOWWINDOW:
		{
			if (wparam)
			{
				if (app_main.is_needmaximize)
				{
					ShowWindow (hwnd, SW_SHOWMAXIMIZED);

					app_main.is_needmaximize = FALSE;
				}
			}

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
	}

	return CallWindowProcW (app_main.wnd_proc, hwnd, msg, wparam, lparam);
}

ULONG app_frame_getshowcode (
	_In_ HWND hwnd
)
{
	ULONG show_code;
	BOOLEAN is_windowhidden = FALSE;

	show_code = (NtCurrentPeb ()->ProcessParameters->WindowFlags & STARTF_USESHOWWINDOW) ? NtCurrentPeb ()->ProcessParameters->ShowWindowFlags : SW_SHOWNORMAL;

	if (show_code == SW_HIDE || show_code == SW_MINIMIZE || show_code == SW_SHOWMINNOACTIVE || show_code == SW_FORCEMINIMIZE)
		is_windowhidden = TRUE;

	if (!is_windowhidden)
	{
		if (r_config_getboolean (CFG_START_MINIMIZED, FALSE, NULL) || r_sys_getopt (r_sys_getcommandline (), L"minimized", NULL))
			is_windowhidden = TRUE;
	}

	// a second start can already have shown the window while this one was loading
	if (is_windowhidden && r_wnd_isvisible (hwnd, FALSE))
	{
		is_windowhidden = FALSE;

		if (show_code != SW_SHOWMAXIMIZED)
			show_code = SW_SHOW;
	}

	if (r_wnd_getstyle (hwnd, GWL_STYLE) & WS_MAXIMIZEBOX)
	{
		if (show_code == SW_SHOWMAXIMIZED || r_config_getboolean (CFG_MAXIMIZED, FALSE, CFG_SECTION_WINDOW))
		{
			if (is_windowhidden)
			{
				app_main.is_needmaximize = TRUE;
			}
			else
			{
				show_code = SW_SHOWMAXIMIZED;
			}
		}
	}

	if (is_windowhidden)
		show_code = SW_HIDE;

	return show_code;
}

_Ret_maybenull_
HWND app_frame_createwindow (
	_In_ PVOID hinst,
	_In_ LPCWSTR dlg_name,
	_In_opt_ LPWSTR icon_name,
	_In_ DLGPROC dlg_proc
)
{
	UINT messages[] = {
		WM_COPYDATA,
		WM_COPYGLOBALDATA,
		WM_DROPFILES,
		app_main.taskbar_msg,
		app_main.taskbarbutton_msg,
	};

	HWND hwnd;
	LONG dpi_value;
	LONG icon_small;
	LONG icon_large;
	ULONG show_code;

	hwnd = r_wnd_createwindow (hinst, dlg_name, NULL, dlg_proc, NULL);

	app_frame_sethwnd (hwnd);

	if (!hwnd)
		return NULL;

	r_ctrl_setstring (hwnd, 0, r_app_getname ());

	// the installer starts the program again with the same switch when it fails
	if (app_global.info.is_portable_switch)
		SetPropW (hwnd, APP_NAME_SHORT L"PortableSwitch", IntToPtr (1));

	// the short name is the mark a second instance and the installer look for
	SetPropW (hwnd, r_app_getnameshort (), IntToPtr (0x2A));

	r_wnd_top (hwnd, r_config_getboolean (CFG_ALWAYS_ON_TOP, FALSE, NULL));

	r_wnd_center (hwnd, NULL);

	theme_initialize (hwnd, r_theme_isenabled ());

	// let these messages through the UIPI filter; the close-for-update message is not among
	// them: the installer runs elevated, and any other process must not end the firewall
	r_wnd_changemessagefilter (hwnd, messages, RTL_NUMBER_OF (messages), MSGFLT_ALLOW);

	app_main.wnd_proc = r_wnd_setsubclass (hwnd, DWLP_DLGPROC, &app_frame_dlgproc);

	r_window_restoreposition (hwnd, CFG_SECTION_WINDOW);

	if (icon_name)
	{
		dpi_value = r_dc_getwindowdpi (hwnd);

		icon_small = r_dc_getsystemmetrics (SM_CXSMICON, dpi_value);
		icon_large = r_dc_getsystemmetrics (SM_CXICON, dpi_value);

		r_wnd_seticon (
			hwnd,
			r_sys_loadsharedicon (hinst, icon_name, icon_small),
			r_sys_loadsharedicon (hinst, icon_name, icon_large)
		);
	}

	r_wnd_sendmessage (hwnd, 0, RM_INITIALIZE, 0, 0);
	r_wnd_sendmessage (hwnd, 0, RM_LOCALIZE, 0, 0);

	show_code = app_frame_getshowcode (hwnd);

	// the first SW_SHOW of a process takes the command of its startup info instead, which can hide the window
	if (show_code != SW_SHOW || !r_wnd_isvisible (hwnd, FALSE))
		ShowWindow (hwnd, show_code);

	if (show_code == SW_HIDE)
		app_frame_scheduletrayretry (hwnd);

	return hwnd;
}

NTSTATUS app_frame_runasadmin (
	_In_ BOOLEAN is_command
)
{
	ULONG exit_code;
	NTSTATUS status;

	r_mutant_destroy (&app_main.hmutex);

	// This start has the foreground right because the user just launched it; the elevated
	// instance started through the task or the uac prompt does not. Handing it on to any process
	// lets that instance bring its new window, or the one of an instance already running, to the
	// front instead of leaving it flashing in the taskbar.
	AllowSetForegroundWindow (ASFW_ANY);

	// a start through the task runs no command (skipuac_isstartedbytask), so a command goes
	// through the uac prompt; this process waits for it and ends with its exit code
	if (is_command)
	{
		status = r_sys_runasadminandwait (r_sys_getimagepath (), r_sys_getcommandline (), r_sys_getcurrentdirectory (), &exit_code);

		if (status == STATUS_SUCCESS)
		{
			RtlExitUserProcess (exit_code);

			return STATUS_SUCCESS;
		}
	}
	else
	{
		// a start through the task that came up without admin rights goes to the uac prompt;
		// running the task again would only repeat it without end
		if (!skipuac_isstartedbytask () && skipuac_run ())
		{
			RtlExitUserProcess (STATUS_SUCCESS);

			return STATUS_SUCCESS;
		}

		status = r_sys_runasadmin (r_sys_getimagepath (), r_sys_getcommandline (), r_sys_getcurrentdirectory ());

		if (status == STATUS_SUCCESS)
		{
			RtlExitUserProcess (STATUS_SUCCESS);

			return STATUS_SUCCESS;
		}
	}

	r_mutant_create (instance_getmutexname (), MUTANT_ALL_ACCESS, TRUE, &app_main.hmutex);

	r_sys_sleep (500); // Delay before the caller can retry a failed elevation.

	return status;
}

// The job kills the suspended replacement if this process exits before releasing it.
// Returns NULL if the job cannot be created or configured.
static HANDLE app_frame_createkilljob (
	_In_ HANDLE hprocess
)
{
	JOBOBJECT_EXTENDED_LIMIT_INFORMATION limit = {0};
	HANDLE hjob;

	hjob = CreateJobObjectW (NULL, NULL);

	if (!hjob)
		return NULL;

	limit.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;

	if (!SetInformationJobObject (hjob, JobObjectExtendedLimitInformation, &limit, sizeof (limit)) || !AssignProcessToJobObject (hjob, hprocess))
	{
		r_log (LOG_LEVEL_ERROR, NULL, L"AssignProcessToJobObject", NtLastError (), NULL);

		NtClose (hjob);

		return NULL;
	}

	return hjob;
}

// Create the replacement suspended so a launch failure can be reported before closing this process.
// Release the instance mutexes before resuming the replacement.
VOID app_frame_restartnow ()
{
	JOBOBJECT_EXTENDED_LIMIT_INFORMATION limit = {0};
	PROCESS_INFORMATION process_info = {0};
	STARTUPINFOW startup_info = {0};
	PR_STRING command_line;
	HANDLE hjob;
	HWND hmain;
	BOOLEAN is_samethread;
	BOOLEAN is_created;
	ULONG error;

	// CreateProcessW may write to the command line
	command_line = r_obj_createstring (r_sys_getcommandline ());

	startup_info.cb = sizeof (startup_info);

	is_created = !!CreateProcessW (r_sys_getimagepath (), command_line->buffer, NULL, NULL, FALSE, CREATE_SUSPENDED | CREATE_UNICODE_ENVIRONMENT, NULL, r_sys_getcurrentdirectory (), &startup_info, &process_info);

	r_obj_dereference (command_line);

	if (!is_created)
	{
		error = NtLastError ();

		r_log (LOG_LEVEL_ERROR, NULL, TEXT (__FUNCTION__), error, NULL);
		messagebox_error (app_frame_gethwnd (), NULL, error, r_sys_getimagepath (), ET_WINDOWS);

		// The data location has already changed; this instance can no longer save edits.
		hmain = app_frame_gethwnd ();

		if (hmain)
			DestroyWindow (hmain);

		RtlExitUserProcess (STATUS_UNSUCCESSFUL);
	}

	hjob = app_frame_createkilljob (process_info.hProcess);

	hmain = app_frame_gethwnd ();

	if (hmain)
	{
		is_samethread = (GetWindowThreadProcessId (hmain, NULL) == GetCurrentThreadId ());

		DestroyWindow (hmain);

		// Poll IsWindow across threads. Wait functions cannot wait on an HWND.
		if (!is_samethread)
		{
			for (ULONG i = 0; i < 400; i++)
			{
				if (!IsWindow (hmain))
					break;

				r_sys_sleep (10);
			}
		}
	}

	r_mutant_destroy (&app_main.hmutex);
	instance_releaseadminmutex ();

	// the new process outlives this one from here on: its job no longer ends it
	if (hjob && !SetInformationJobObject (hjob, JobObjectExtendedLimitInformation, &limit, sizeof (limit)))
	{
		error = NtLastError ();

		r_log (LOG_LEVEL_ERROR, NULL, L"SetInformationJobObject", error, NULL);

		TerminateProcess (process_info.hProcess, error);
	}
	else if (ResumeThread (process_info.hThread) == (DWORD)-1)
	{
		error = NtLastError ();

		r_log (LOG_LEVEL_ERROR, NULL, L"ResumeThread", error, NULL);

		TerminateProcess (process_info.hProcess, error);
	}

	NtClose (process_info.hThread);
	NtClose (process_info.hProcess);

	// closing the job ends nothing any more
	if (hjob)
		NtClose (hjob);

	RtlExitUserProcess (STATUS_SUCCESS);
}
