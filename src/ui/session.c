// Copyright (c) 2027 Bolle - https://github.com/Bolle1987

#include "lib/routine.h"
#include "ui/session.h"
#include "core/config_keys.h"

BOOLEAN session_islocked ()
{
	PWTSINFOEXW session_info;
	ULONG length;
	BOOLEAN is_locked;

	if (!WTSQuerySessionInformationW (WTS_CURRENT_SERVER_HANDLE, WTS_CURRENT_SESSION, WTSSessionInfoEx, (LPWSTR *)&session_info, &length))
		return FALSE;

	is_locked = FALSE;

	if (session_info)
	{
		if (length >= sizeof (WTSINFOEXW) && session_info->Level == 1)
			is_locked = (session_info->Data.WTSInfoExLevel1.SessionFlags == WTS_SESSIONSTATE_LOCK);

		WTSFreeMemory (session_info);
	}

	return is_locked;
}

// WDA_EXCLUDEFROMCAPTURE requires Windows 10 2004. Skip older systems, where the flag behaves
// as WDA_MONITOR and shows a black window in captures.
static HWINEVENTHOOK s_capture_hook = NULL;

static VOID session_capture_setwindow (
	_In_ HWND hwnd,
	_In_ BOOLEAN is_exclude
)
{
	ULONG affinity = WDA_NONE;

	// only top-level windows carry a display affinity; child controls follow their root
	if (GetWindowLongPtrW (hwnd, GWL_STYLE) & WS_CHILD)
		return;

	if (!GetWindowDisplayAffinity (hwnd, &affinity))
		return;

	if (is_exclude)
	{
		if (affinity != WDA_EXCLUDEFROMCAPTURE)
			SetWindowDisplayAffinity (hwnd, WDA_EXCLUDEFROMCAPTURE);
	}
	else if (affinity == WDA_EXCLUDEFROMCAPTURE)
	{
		SetWindowDisplayAffinity (hwnd, WDA_NONE);
	}
}

// the out-of-context hook gets its events on the installing thread
static VOID CALLBACK session_capture_eventproc (
	_In_ HWINEVENTHOOK hook,
	_In_ ULONG event,
	_In_opt_ HWND hwnd,
	_In_ LONG object_id,
	_In_ LONG child_id,
	_In_ ULONG thread_id,
	_In_ ULONG event_time
)
{
	if (!hwnd || event == EVENT_OBJECT_DESTROY || object_id != OBJID_WINDOW || child_id != CHILDID_SELF)
		return;

	session_capture_setwindow (hwnd, TRUE);
}

static BOOL CALLBACK session_capture_enumwindows (
	_In_ HWND hwnd,
	_In_ LPARAM lparam
)
{
	ULONG pid = 0;

	GetWindowThreadProcessId (hwnd, &pid);

	if (pid == GetCurrentProcessId ())
		session_capture_setwindow (hwnd, (BOOLEAN)lparam);

	return TRUE;
}

BOOLEAN session_capture_issupported ()
{
	return r_sys_isosversiongreaterorequal (WINDOWS_10_20H1);
}

// main thread only: the out-of-context hook is delivered through its message loop
VOID session_capture_update ()
{
	BOOLEAN is_exclude;

	if (!session_capture_issupported ())
		return;

	is_exclude = r_config_getboolean (CFG_EXCLUDE_FROM_CAPTURE, FALSE, NULL);

	if (is_exclude)
	{
		if (!s_capture_hook)
		{
			s_capture_hook = SetWinEventHook (EVENT_OBJECT_CREATE, EVENT_OBJECT_SHOW, NULL, &session_capture_eventproc, GetCurrentProcessId (), 0, WINEVENT_OUTOFCONTEXT);

			if (!s_capture_hook)
				r_log (LOG_LEVEL_WARNING, NULL, L"SetWinEventHook", GetLastError (), L"screen capture exclusion - only already open windows are hidden");
		}
	}
	else if (s_capture_hook)
	{
		UnhookWinEvent (s_capture_hook);

		s_capture_hook = NULL;
	}

	EnumWindows (&session_capture_enumwindows, (LPARAM)is_exclude);
}
