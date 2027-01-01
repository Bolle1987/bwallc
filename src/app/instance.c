// Copyright (c) 2027 Bolle - https://github.com/Bolle1987
// simplewall: Copyright (c) 2016-2026 Henry++

#include "lib/routine.h"
#include "app/instance.h"
#include "res/resource.h"
#include "app/messagebox.h"

#define INSTANCE_WINDOW_TIMEOUT 10000

LPWSTR instance_getmutexname ()
{
	static R_INITONCE init_once = PR_INITONCE_INIT;
	static PR_STRING cached_name = NULL;

	if (r_initonce_begin (&init_once))
	{
		// machine wide: there is one set of wfp filters and one rules file for the
		// whole computer, so a second user session must not start a second instance on them
		cached_name = r_format_string (L"Global\\%s", r_app_getnameshort ());

		r_initonce_end (&init_once);
	}

	return cached_name->buffer;
}

// a standard user who creates the name first owns the object and cannot make the administrators or
// system the owner. The handle needs READ_CONTROL
BOOLEAN instance_isownedbyadmins (
	_In_opt_ HANDLE hobject
)
{
	PSECURITY_DESCRIPTOR security_descriptor = NULL;
	PSID owner = NULL;
	BOOLEAN is_admins;

	if (!hobject)
		return FALSE;

	if (GetSecurityInfo (hobject, SE_KERNEL_OBJECT, OWNER_SECURITY_INFORMATION, &owner, NULL, NULL, NULL, &security_descriptor) != ERROR_SUCCESS)
		return FALSE;

	is_admins = owner && (IsWellKnownSid (owner, WinBuiltinAdministratorsSid) || IsWellKnownSid (owner, WinLocalSystemSid));

	LocalFree (security_descriptor);

	return is_admins;
}

// the handle needs MUTANT_QUERY_STATE
static BOOLEAN instance_isheld (
	_In_ HANDLE hmutex
)
{
	MUTANT_BASIC_INFORMATION info = {0};

	if (!NT_SUCCESS (NtQueryMutant (hmutex, MutantBasicInformation, &info, sizeof (info), NULL)))
		return FALSE;

	return info.CurrentCount <= 0;
}

BOOLEAN instance_acquireorphaned (
	_In_ HANDLE hmutex
)
{
	LARGE_INTEGER timeout = {0};
	NTSTATUS status;

	// a zero timeout only takes a mutant that nobody holds; abandoned means its last holder
	// ended without releasing it
	status = NtWaitForSingleObject (hmutex, FALSE, &timeout);

	return status == STATUS_WAIT_0 || status == STATUS_ABANDONED_WAIT_0;
}

// The second single-instance lock: a mutant in a private namespace whose boundary holds the
// administrators group. Only a token with that group enabled, so an elevated one, can create or
// open the namespace, and a standard user cannot take the name first as with the global
// mutant. Every start holds it besides the global mutant; when the global name belongs to
// another account, this one alone keeps two elevated starts apart.
static HANDLE s_admin_namespace = NULL;
static HANDLE s_admin_mutex = NULL;

// only system and the administrators may open the namespace and the mutant in it
#define INSTANCE_ADMIN_SDDL L"D:(A;;GA;;;SY)(A;;GA;;;BA)"

NTSTATUS instance_acquireadminmutex (
	_Out_ PBOOLEAN is_running_ptr
)
{
	SECURITY_ATTRIBUTES sa = {0};
	PSECURITY_DESCRIPTOR security_descriptor = NULL;
	BYTE admins_sid[SECURITY_MAX_SID_SIZE];
	ULONG sid_length = sizeof (admins_sid);
	PR_STRING mutex_name;
	HANDLE hboundary;
	HANDLE hnamespace;
	HANDLE hmutex;
	NTSTATUS status;
	ULONG error;

	*is_running_ptr = FALSE;

	hboundary = CreateBoundaryDescriptorW (r_app_getnameshort (), 0);

	if (!hboundary)
		return r_sys_doserrortontstatus (NtLastError ());

	if (!CreateWellKnownSid (WinBuiltinAdministratorsSid, NULL, admins_sid, &sid_length) || !AddSIDToBoundaryDescriptor (&hboundary, admins_sid))
	{
		status = r_sys_doserrortontstatus (NtLastError ());

		DeleteBoundaryDescriptor (hboundary);

		return status;
	}

	if (ConvertStringSecurityDescriptorToSecurityDescriptorW (INSTANCE_ADMIN_SDDL, SDDL_REVISION_1, &security_descriptor, NULL))
	{
		sa.nLength = sizeof (sa);
		sa.lpSecurityDescriptor = security_descriptor;
	}

	hnamespace = CreatePrivateNamespaceW (security_descriptor ? &sa : NULL, hboundary, r_app_getnameshort ());

	if (!hnamespace && NtLastError () == ERROR_ALREADY_EXISTS)
		hnamespace = OpenPrivateNamespaceW (hboundary, r_app_getnameshort ());

	error = NtLastError ();

	DeleteBoundaryDescriptor (hboundary);

	if (!hnamespace)
	{
		status = r_sys_doserrortontstatus (error);

		goto CleanupExit;
	}

	mutex_name = r_format_string (L"%s\\instance", r_app_getnameshort ());

	hmutex = CreateMutexW (security_descriptor ? &sa : NULL, TRUE, mutex_name->buffer);
	error = NtLastError ();

	r_obj_dereference (mutex_name);

	if (!hmutex)
	{
		ClosePrivateNamespace (hnamespace, 0);

		status = r_sys_doserrortontstatus (error);

		goto CleanupExit;
	}

	if (error == ERROR_ALREADY_EXISTS)
	{
		if (!instance_isownedbyadmins (hmutex))
		{
			NtClose (hmutex);
			ClosePrivateNamespace (hnamespace, 0);

			status = STATUS_ACCESS_DENIED;

			goto CleanupExit;
		}

		if (!instance_acquireorphaned (hmutex))
		{
			NtClose (hmutex);
			ClosePrivateNamespace (hnamespace, 0);

			*is_running_ptr = TRUE;
			status = STATUS_SUCCESS;

			goto CleanupExit;
		}
	}

	s_admin_namespace = hnamespace;
	s_admin_mutex = hmutex;

	status = STATUS_SUCCESS;

CleanupExit:

	if (security_descriptor)
		LocalFree (security_descriptor);

	return status;
}

VOID instance_releaseadminmutex ()
{
	if (s_admin_mutex)
	{
		ReleaseMutex (s_admin_mutex);
		NtClose (s_admin_mutex);

		s_admin_mutex = NULL;
	}

	if (s_admin_namespace)
	{
		ClosePrivateNamespace (s_admin_namespace, 0);

		s_admin_namespace = NULL;
	}
}

// without admin rights the token of a process above this one's level (or of another account) cannot
// be read, which counts as yes; an elevated caller counts an unreadable token as no
static BOOLEAN instance_isinstanceprocess (
	_In_ ULONG pid
)
{
	PTOKEN_MANDATORY_LABEL label;
	R_STRINGREF image_path;
	R_STRINGREF process_path;
	PR_STRING path;
	HANDLE hprocess;
	HANDLE htoken;
	ULONG level;
	NTSTATUS status;
	BOOLEAN is_samename;

	status = r_sys_getprocessimagepathbyid (UlongToHandle (pid), FALSE, &path);

	if (!NT_SUCCESS (status))
		return FALSE;

	r_obj_initializestringref (&image_path, r_sys_getimagepath ());
	r_obj_initializestringref (&process_path, r_path_getbasename (&path->sr));

	is_samename = r_str_isequal2 (&process_path, r_path_getbasename (&image_path), TRUE);

	r_obj_dereference (path);

	if (!is_samename)
		return FALSE;

	status = r_sys_openprocess (UlongToHandle (pid), PROCESS_QUERY_LIMITED_INFORMATION, &hprocess);

	if (!NT_SUCCESS (status))
		return status == STATUS_ACCESS_DENIED && !r_sys_iselevated ();

	status = NtOpenProcessTokenEx (hprocess, TOKEN_QUERY, 0, &htoken);

	NtClose (hprocess);

	if (!NT_SUCCESS (status))
		return status == STATUS_ACCESS_DENIED && !r_sys_iselevated ();

	status = r_sys_querytokeninformation (htoken, TokenIntegrityLevel, (PVOID_PTR)&label);

	NtClose (htoken);

	if (!NT_SUCCESS (status))
		return FALSE;

	level = *GetSidSubAuthority (label->Label.Sid, *GetSidSubAuthorityCount (label->Label.Sid) - 1);

	r_mem_free (label);

	return level >= SECURITY_MANDATORY_HIGH_RID;
}

static BOOLEAN instance_getothersession (
	_In_ BOOLEAN is_verify,
	_Out_ PULONG session_id,
	_Out_ PR_STRING_PTR user_name
)
{
	PWTS_PROCESS_INFOW process_info;
	R_STRINGREF image_path;
	R_STRINGREF process_name;
	LPWSTR image_name;
	ULONG current_session;
	ULONG current_pid;
	ULONG count;
	BOOLEAN is_othersession = FALSE;
	BOOLEAN is_thissession = FALSE;

	*session_id = 0;
	*user_name = NULL;

	r_obj_initializestringref (&image_path, r_sys_getimagepath ());

	image_name = r_path_getbasename (&image_path);

	if (!WTSEnumerateProcessesW (WTS_CURRENT_SERVER_HANDLE, 0, 1, &process_info, &count))
		return FALSE;

	current_session = NtCurrentPeb ()->SessionId;
	current_pid = HandleToULong (NtCurrentProcessId ());

	for (ULONG i = 0; i < count; i++)
	{
		if (process_info[i].ProcessId == current_pid || !process_info[i].pProcessName)
			continue;

		r_obj_initializestringref (&process_name, process_info[i].pProcessName);

		if (!r_str_isequal2 (&process_name, image_name, TRUE))
			continue;

		if (is_verify && !instance_isinstanceprocess (process_info[i].ProcessId))
			continue;

		if (process_info[i].SessionId == current_session)
		{
			is_thissession = TRUE;

			break;
		}

		if (!is_othersession)
		{
			is_othersession = TRUE;

			*session_id = process_info[i].SessionId;

			if (process_info[i].pUserSid)
				r_sys_getusername (process_info[i].pUserSid, TRUE, user_name);
		}
	}

	WTSFreeMemory (process_info);

	if (is_thissession && *user_name)
	{
		r_obj_dereference (*user_name);

		*user_name = NULL;
	}

	return is_othersession && !is_thissession;
}

BOOLEAN instance_reportothersession (
	_In_ BOOLEAN is_verify
)
{
	WCHAR message[512];
	PR_STRING user_name;
	LPCWSTR format;
	ULONG session_id;

	if (!instance_getothersession (is_verify, &session_id, &user_name))
		return FALSE;

	format = r_locale_getformat (IDS_ALREADYRUNNING_OTHERSESSION, L"%d %s");

	r_str_printf (message, RTL_NUMBER_OF (message), format, session_id, user_name ? user_name->buffer : L"?");

	messagebox_show (NULL, MB_OK | MB_ICONINFORMATION, NULL, message);

	if (user_name)
		r_obj_dereference (user_name);

	return TRUE;
}

static BOOL CALLBACK instance_findmainwindow_callback (
	_In_ HWND hwnd,
	_In_ LPARAM lparam
)
{
	R_STRINGREF title_sr;
	WCHAR title[64];
	ULONG pid;

	if (!r_wnd_isdialog (hwnd))
		return TRUE;

	GetWindowThreadProcessId (hwnd, &pid);

	if (HandleToULong (NtCurrentProcessId ()) == pid)
		return TRUE;

	if (!(r_wnd_getstyle (hwnd, GWL_STYLE) & WS_DLGFRAME))
		return TRUE;

	// GetWindowText, not WM_GETTEXT (r_ctrl_getstring): for a window of another process it reads the
	// text kept by the system without a message, which uipi may drop to the elevated window
	if (!GetWindowTextW (hwnd, title, RTL_NUMBER_OF (title)))
		return TRUE;

	r_obj_initializestringref (&title_sr, title);

	if (!r_str_isequal2 (&title_sr, r_app_getname (), FALSE) || !GetPropW (hwnd, r_app_getnameshort ()))
		return TRUE;

	// any process of the desktop can set title and prop on a dialog of its own
	if (!instance_isinstanceprocess (pid))
		return TRUE;

	*(HWND *)lparam = hwnd;

	return FALSE;
}

BOOLEAN instance_isrunningwindow ()
{
	HWND hwnd = NULL;

	EnumWindows (&instance_findmainwindow_callback, (LPARAM)&hwnd);

	return !!hwnd;
}

// the caller hands its foreground right on to the running instance first. Asking it works where
// showing a window of another process does not: across uipi and without a foreground right of its own
BOOLEAN instance_activaterunning ()
{
	COPYDATASTRUCT copy_data = {0};
	HWND hwnd = NULL;
	ULONG_PTR result;
	ULONG pid = 0;

	EnumWindows (&instance_findmainwindow_callback, (LPARAM)&hwnd);

	if (!hwnd)
		return FALSE;

	GetWindowThreadProcessId (hwnd, &pid);

	if (pid)
		AllowSetForegroundWindow (pid);

	copy_data.dwData = APP_COPYDATA_ACTIVATE;

	if (!SendMessageTimeoutW (hwnd, WM_COPYDATA, 0, (LPARAM)&copy_data, SMTO_ABORTIFHUNG, 5000, &result))
		return FALSE;

	return !!result;
}

static BOOLEAN instance_showrunningwindow ()
{
	HWND hwnd = NULL;

	// the window of an elevated process of this program, not just any window with title and prop
	EnumWindows (&instance_findmainwindow_callback, (LPARAM)&hwnd);

	if (!hwnd)
		return FALSE;

	r_wnd_toggle (hwnd, TRUE);

	return TRUE;
}

// the window carries its mark only after the running instance has loaded its rules and filters
VOID instance_bringtofront ()
{
	ULONG64 deadline = GetTickCount64 () + INSTANCE_WINDOW_TIMEOUT;

	while (!instance_activaterunning () && !instance_showrunningwindow ())
	{
		if (GetTickCount64 () >= deadline)
		{
			r_log (LOG_LEVEL_WARNING, NULL, TEXT (__FUNCTION__), STATUS_TIMEOUT, L"no window of the running instance was found, this start ends");

			return;
		}

		Sleep (100);
	}
}

// The running instance tracks the id of every filter it added. -install and -uninstall in a
// second process replace or remove all filters of the provider, and the second process may run
// in another session (the mutant is machine wide, a command does not check it). So it signals a
// global event, and the running instance looks at it with its poll of the filter state.
static HANDLE s_instance_filters_event = NULL;

static PR_STRING instance_getfilterseventname ()
{
	return r_format_string (L"Global\\%sFiltersChanged", r_app_getnameshort ());
}

VOID instance_createfiltersevent ()
{
	SECURITY_ATTRIBUTES sa = {0};
	PSECURITY_DESCRIPTOR security_descriptor = NULL;
	PR_STRING name;
	ULONG status;

	if (s_instance_filters_event)
		return;

	name = instance_getfilterseventname ();

	// only system and administrators may signal it; if the descriptor cannot be built, the
	// default one of the elevated token is used
	if (ConvertStringSecurityDescriptorToSecurityDescriptorW (L"D:(A;;GA;;;SY)(A;;GA;;;BA)", SDDL_REVISION_1, &security_descriptor, NULL))
	{
		sa.nLength = sizeof (sa);
		sa.lpSecurityDescriptor = security_descriptor;
	}

	// auto-reset: one check consumes one signal
	s_instance_filters_event = CreateEventW (security_descriptor ? &sa : NULL, FALSE, FALSE, name->buffer);

	status = GetLastError ();

	if (security_descriptor)
		LocalFree (security_descriptor);

	if (!s_instance_filters_event)
	{
		r_log (LOG_LEVEL_WARNING, NULL, L"CreateEventW", status, name->buffer);
	}
	else if (status == ERROR_ALREADY_EXISTS && !instance_isownedbyadmins (s_instance_filters_event))
	{
		// created first by a standard user, who could signal it at will
		CloseHandle (s_instance_filters_event);

		s_instance_filters_event = NULL;

		r_log (LOG_LEVEL_WARNING, NULL, L"CreateEventW", status, L"the event was created by another account, it is not used");
	}

	r_obj_dereference (name);
}

BOOLEAN instance_isfilterschanged ()
{
	if (!s_instance_filters_event)
		return FALSE;

	return WaitForSingleObject (s_instance_filters_event, 0) == WAIT_OBJECT_0;
}

VOID instance_signalfilterschanged ()
{
	PR_STRING name;
	HANDLE hevent;

	name = instance_getfilterseventname ();

	// no event means no running instance
	hevent = OpenEventW (EVENT_MODIFY_STATE, FALSE, name->buffer);

	if (hevent)
	{
		SetEvent (hevent);

		CloseHandle (hevent);
	}

	r_obj_dereference (name);
}

BOOLEAN instance_isbackgroundstart ()
{
	return r_sys_getopt (r_sys_getcommandline (), L"minimized", NULL);
}

// the mutant lets every signed-in user read its owner and state; only a held mutant of the
// administrators or system proves a running instance
BOOLEAN instance_isrunningbeforeelevation ()
{
	HANDLE hmutex;
	NTSTATUS status;
	BOOLEAN is_running;

	status = r_mutant_open (instance_getmutexname (), READ_CONTROL | MUTANT_QUERY_STATE, &hmutex);

	if (!NT_SUCCESS (status))
		return FALSE;

	is_running = instance_isownedbyadmins (hmutex) && instance_isheld (hmutex);

	NtClose (hmutex);

	if (!is_running)
		return FALSE;

	if (instance_reportothersession (FALSE))
		return TRUE;

	if (instance_isbackgroundstart () && instance_isrunningwindow ())
		return TRUE;

	// Same session: the running window belongs to an elevated process, and uipi keeps this one
	// from showing it (ShowWindow fails, WM_SYSCOMMAND is dropped), so it is asked to show
	// itself. This start still has the foreground right from the user's click. Not found or
	// no answer: elevate, the elevated start handles it.
	return instance_activaterunning ();
}
