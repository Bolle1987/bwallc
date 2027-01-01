// rwnd.c
// project sdk library
//
// Copyright (c) 2012-2025 Henry++

#include "routine.h"

// posted with every F1 key press, not in the SDK headers
#ifndef WM_KEYF1
#define WM_KEYF1 0x004D
#endif

static R_QUEUED_LOCK r_context_lock = PR_QUEUED_LOCK_INIT;

BOOLEAN r_wnd_addstyle (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id,
	_In_ LONG_PTR mask,
	_In_ LONG_PTR state_mask,
	_In_ INT index
)
{
	HWND htarget;
	LONG_PTR style;

	htarget = r_ctrl_getdlgitem (hwnd, ctrl_id);

	if (!htarget)
		return FALSE;

	style = (GetWindowLongPtrW (htarget, index) & ~state_mask) | mask;

	SetWindowLongPtrW (htarget, index, style);

	return !!SetWindowPos (
		htarget,
		NULL,
		0,
		0,
		0,
		0,
		SWP_NOSIZE | SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED | SWP_NOOWNERZORDER
	);
}

VOID r_wnd_adjustrectangletobounds (
	_Inout_ PR_RECTANGLE rectangle,
	_In_ PR_RECTANGLE bounds
)
{
	if (rectangle->left + rectangle->width > bounds->left + bounds->width)
		rectangle->left = bounds->left + bounds->width - rectangle->width;

	if (rectangle->top + rectangle->height > bounds->top + bounds->height)
		rectangle->top = bounds->top + bounds->height - rectangle->height;

	if (rectangle->left < bounds->left)
		rectangle->left = bounds->left;

	if (rectangle->top < bounds->top)
		rectangle->top = bounds->top;

	if (rectangle->width > bounds->width)
		rectangle->width = bounds->width;

	if (rectangle->height > bounds->height)
		rectangle->height = bounds->height;
}

VOID r_wnd_adjustrectangletoworkingarea (
	_Inout_ PR_RECTANGLE rectangle,
	_In_opt_ HWND hwnd
)
{
	MONITORINFO monitor_info = {0};
	R_RECTANGLE bounds;
	HMONITOR hmonitor;
	RECT rect;

	if (hwnd)
	{
		hmonitor = MonitorFromWindow (hwnd, MONITOR_DEFAULTTONEAREST);
	}
	else
	{
		r_wnd_rectangletorect (&rect, rectangle);

		hmonitor = MonitorFromRect (&rect, MONITOR_DEFAULTTONEAREST);
	}

	monitor_info.cbSize = sizeof (monitor_info);

	if (!GetMonitorInfoW (hmonitor, &monitor_info))
		return;

	r_wnd_recttorectangle (&bounds, &monitor_info.rcWork);
	r_wnd_adjustrectangletobounds (rectangle, &bounds);
}

_Success_ (return)
BOOLEAN r_wnd_center (
	_In_ HWND hwnd,
	_In_opt_ HWND hparent
)
{
	MONITORINFO monitor_info = {0};
	R_RECTANGLE parent_rect;
	R_RECTANGLE rectangle;
	R_RECTANGLE bounds;
	HMONITOR hmonitor;
	RECT center_rect;

	if (hparent)
	{
		if (!r_wnd_isvisible (hparent, TRUE))
			return FALSE;

		if (IsIconic (hparent))
			return FALSE;

		if (!r_wnd_getposition (hwnd, &rectangle) || !r_wnd_getposition (hparent, &parent_rect))
			return FALSE;

		// whole in the work area of the monitor under the centre of the parent, not of the
		// monitor the window happens to be on before it is moved
		center_rect.left = parent_rect.left + parent_rect.width / 2;
		center_rect.top = parent_rect.top + parent_rect.height / 2;
		center_rect.right = center_rect.left + 1;
		center_rect.bottom = center_rect.top + 1;

		monitor_info.cbSize = sizeof (monitor_info);

		if (GetMonitorInfoW (MonitorFromRect (&center_rect, MONITOR_DEFAULTTONEAREST), &monitor_info))
		{
			r_wnd_recttorectangle (&bounds, &monitor_info.rcWork);
			r_wnd_centeroverrect (&rectangle, &parent_rect, &bounds);
		}
		else
		{
			r_wnd_centerwindowrect (&rectangle, &parent_rect);
			r_wnd_adjustrectangletoworkingarea (&rectangle, hwnd);
		}

		r_wnd_setposition (hwnd, &rectangle.position, &rectangle.size);

		return TRUE;
	}

	monitor_info.cbSize = sizeof (monitor_info);

	hmonitor = MonitorFromWindow (hwnd, MONITOR_DEFAULTTONEAREST);

	if (!GetMonitorInfoW (hmonitor, &monitor_info))
		return FALSE;

	if (!r_wnd_getposition (hwnd, &rectangle))
		return FALSE;

	r_wnd_recttorectangle (&parent_rect, &monitor_info.rcWork);
	r_wnd_centerwindowrect (&rectangle, &parent_rect);

	r_wnd_setposition (hwnd, &rectangle.position, &rectangle.size);

	return TRUE;
}

VOID r_wnd_centerwindowrect (
	_In_ PR_RECTANGLE rectangle,
	_In_ PR_RECTANGLE bounds
)
{
	rectangle->left = bounds->left + (bounds->width - rectangle->width) / 2;
	rectangle->top = bounds->top + (bounds->height - rectangle->height) / 2;
}

VOID r_wnd_centeroverrect (
	_Inout_ PR_RECTANGLE rectangle,
	_In_ PR_RECTANGLE parent,
	_In_ PR_RECTANGLE bounds
)
{
	r_wnd_centerwindowrect (rectangle, parent);
	r_wnd_adjustrectangletobounds (rectangle, bounds);
}

VOID r_wnd_changemessagefilter (
	_In_ HWND hwnd,
	_In_reads_ (count) PUINT messages,
	_In_ ULONG_PTR count,
	_In_ ULONG action
)
{
	for (ULONG_PTR i = 0; i < count; i++)
	{
		ChangeWindowMessageFilterEx (hwnd, messages[i], action, NULL);
	}
}

INT_PTR r_wnd_createmodalwindow (
	_In_ PVOID hinst,
	_In_ LPCWSTR name,
	_In_opt_ HWND hparent,
	_In_ DLGPROC dlg_proc,
	_In_opt_ PVOID lparam
)
{
	R_STORAGE buffer;
	INT_PTR result;
	NTSTATUS status;

	status = r_res_loadresource (hinst, RT_DIALOG, name, 0, &buffer);

	if (!NT_SUCCESS (status))
		return 0;

	result = DialogBoxIndirectParamW (hinst, (LPCDLGTEMPLATE)buffer.buffer, hparent, dlg_proc, (LPARAM)lparam);

	return result;
}

_Ret_maybenull_
HWND r_wnd_createwindow (
	_In_ PVOID hinst,
	_In_ LPCWSTR name,
	_In_opt_ HWND hparent,
	_In_ DLGPROC dlg_proc,
	_In_opt_ PVOID lparam
)
{
	R_STORAGE buffer;
	HWND hwnd;
	NTSTATUS status;

	status = r_res_loadresource (hinst, RT_DIALOG, name, 0, &buffer);

	if (!NT_SUCCESS (status))
		return NULL;

	hwnd = CreateDialogIndirectParamW (hinst, (LPCDLGTEMPLATE)buffer.buffer, hparent, dlg_proc, (LPARAM)lparam);

	return hwnd;
}

_Ret_maybenull_
PR_STRING r_wnd_getclassname (
	_In_ HWND hwnd
)
{
	PR_STRING string;
	ULONG length = 128;

	string = r_obj_createstring_ex (NULL, length * sizeof (WCHAR));

	length = GetClassNameW (hwnd, string->buffer, length);

	if (!length)
	{
		r_obj_dereference (string);

		return NULL;
	}

	r_str_setlength (&string->sr, length * sizeof (WCHAR));

	return string;
}

_Success_ (return)
BOOLEAN r_wnd_getclientsize (
	_In_ HWND hwnd,
	_Out_ PR_RECTANGLE rectangle
)
{
	RECT rect;

	if (!GetClientRect (hwnd, &rect))
		return FALSE;

	r_wnd_setrectangle (rectangle, 0, 0, rect.right, rect.bottom);

	return TRUE;
}

// any process on the same desktop can post such a message with an arbitrary lparam, so the
// address is checked against the memory of this process before a character is read
LPCWSTR r_wnd_getmessagestring (
	_In_opt_ LPARAM lparam
)
{
	MEMORY_BASIC_INFORMATION info;
	LPCWSTR text;
	ULONG_PTR address;
	ULONG_PTR count;

	address = (ULONG_PTR)lparam;

	if (!address || (address % sizeof (WCHAR)) != 0)
		return NULL;

	if (!VirtualQuery ((LPCVOID)address, &info, sizeof (info)))
		return NULL;

	if (info.State != MEM_COMMIT || (info.Protect & PAGE_GUARD))
		return NULL;

	if (!(info.Protect & (PAGE_READONLY | PAGE_READWRITE | PAGE_WRITECOPY | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY)))
		return NULL;

	count = ((ULONG_PTR)info.BaseAddress + info.RegionSize - address) / sizeof (WCHAR);

	if (count > UNICODE_STRING_MAX_CHARS)
		count = UNICODE_STRING_MAX_CHARS;

	text = (LPCWSTR)address;

	// the characters from address on lie in one committed, readable region of this process
	for (ULONG_PTR i = 0; i < count; i++)
	{
		if (text[i] == UNICODE_NULL)
			return text;
	}

	return NULL;
}

_Success_ (return)
BOOLEAN r_wnd_getposition (
	_In_ HWND hwnd,
	_Out_ PR_RECTANGLE rectangle
)
{
	RECT rect;

	if (!GetWindowRect (hwnd, &rect))
		return FALSE;

	r_wnd_recttorectangle (rectangle, &rect);

	return TRUE;
}

BOOLEAN r_wnd_isdarkmodeenabled ()
{
	HANDLE hkey;
	ULONG value;
	BOOLEAN is_enabled = FALSE;
	NTSTATUS status;

	// "ShouldAppsUseDarkMode" is wrong from 1903 on, so the registry value is read instead
	status = r_reg_openkey (HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize", 0, KEY_READ, &hkey);

	if (NT_SUCCESS (status))
	{
		status = r_reg_queryulong (hkey, L"AppsUseLightTheme", &value);

		if (NT_SUCCESS (status))
			is_enabled = (value == 0);

		NtClose (hkey);
	}

	return is_enabled;
}

BOOLEAN r_wnd_isfocusassist ()
{
	static R_INITONCE init_once = {0};
	static NTQWNFSD _NtQueryWnfStateData = NULL;

	WNF_CHANGE_STAMP change_stamp;
	WNF_STATE_NAME state_name = {0};
	PVOID hntdll;
	ULONG buffer_length;
	ULONG buffer = 0;
	NTSTATUS status;

	if (r_initonce_begin (&init_once))
	{
		status = r_sys_loadlibrary2 (L"ntdll.dll", 0, &hntdll);

		if (NT_SUCCESS (status))
		{
			// win10rs3+
			_NtQueryWnfStateData = (NTQWNFSD)r_sys_getprocaddress (hntdll, "NtQueryWnfStateData", 0);

			r_sys_freelibrary (hntdll);
		}

		r_initonce_end (&init_once);
	}

	if (!_NtQueryWnfStateData)
		return FALSE;

	// WNF_SHEL_QUIETHOURS_ACTIVE_PROFILE_CHANGED: signaled when the active quiet hours profile changes;
	// the value is the restrictive level of that profile

	state_name.Data[0] = 0xA3BF1C75;
	state_name.Data[1] = 0xD83063E;

	buffer_length = sizeof (ULONG);

	status = _NtQueryWnfStateData (&state_name, NULL, NULL, &change_stamp, &buffer, &buffer_length);

	if (NT_SUCCESS (status))
	{
		if (buffer == FOCUS_ASSIST_PRIORITY_ONLY || buffer == FOCUS_ASSIST_ALARMS_ONLY)
			return TRUE;
	}

	return FALSE;
}

BOOLEAN r_wnd_isfullscreenusermode ()
{
	QUERY_USER_NOTIFICATION_STATE state = QUNS_NOT_PRESENT;
	HRESULT status;

	status = SHQueryUserNotificationState (&state);

	if (FAILED (status))
		return FALSE;

	return (state == QUNS_RUNNING_D3D_FULL_SCREEN || state == QUNS_PRESENTATION_MODE);
}

BOOLEAN r_wnd_isfullscreenwindowmode (
	_In_ HWND hwnd
)
{
	MONITORINFO monitor_info = {0};
	HMONITOR hmonitor;
	RECT rect;
	LONG_PTR style;
	LONG_PTR ex_style;

	if (!GetWindowRect (hwnd, &rect))
		return FALSE;

	hmonitor = MonitorFromRect (&rect, MONITOR_DEFAULTTONULL);

	if (!hmonitor)
		return FALSE;

	monitor_info.cbSize = sizeof (monitor_info);

	if (!GetMonitorInfoW (hmonitor, &monitor_info))
		return FALSE;

	if (!(monitor_info.dwFlags & MONITORINFOF_PRIMARY))
		return FALSE;

	if (!IntersectRect (&rect, &rect, &monitor_info.rcMonitor))
		return FALSE;

	if (!EqualRect (&rect, &monitor_info.rcMonitor))
		return FALSE;

	style = r_wnd_getstyle (hwnd, GWL_STYLE);
	ex_style = r_wnd_getstyle (hwnd, GWL_EXSTYLE);

	return !((style & (WS_DLGFRAME | WS_THICKFRAME)) || (ex_style & (WS_EX_WINDOWEDGE | WS_EX_TOOLWINDOW)));
}

BOOLEAN r_wnd_isfullscreenmode ()
{
	HWND hwnd;

	if (r_sys_isosversiongreaterorequal (WINDOWS_10_RS3))
	{
		if (r_wnd_isfocusassist ())
			return TRUE;
	}

	if (r_wnd_isfullscreenusermode ())
		return TRUE;

	hwnd = GetForegroundWindow ();

	if (!hwnd)
		return FALSE;

	// no check for a console in full screen: attached to the foreground console (AttachConsole),
	// a Ctrl+Break sent to it or its window being closed ends this elevated process too. Windows 10
	// consoles have no full screen mode; Alt+Enter gives a borderless window the window check covers.
	return r_wnd_isfullscreenwindowmode (hwnd);
}

BOOLEAN r_wnd_isoverlapped (
	_In_ HWND hwnd
)
{
	RECT rect_intersection;
	RECT rect_original;
	RECT rect_current;
	HWND hwnd_current;

	if (!GetWindowRect (hwnd, &rect_original))
		return FALSE;

	hwnd_current = hwnd;

	while ((hwnd_current = GetWindow (hwnd_current, GW_HWNDPREV)) && hwnd_current != hwnd)
	{
		if (!(r_wnd_getstyle (hwnd_current, GWL_STYLE) & WS_VISIBLE))
			continue;

		if (!GetWindowRect (hwnd_current, &rect_current))
			continue;

		if (!(r_wnd_getstyle (hwnd_current, GWL_EXSTYLE) & WS_EX_TOPMOST) && IntersectRect (&rect_intersection, &rect_original, &rect_current))
			return TRUE;
	}

	return FALSE;
}

// Author: Mikhail
// https://stackoverflow.com/a/9126096

BOOLEAN r_wnd_isvisible (
	_In_ HWND hwnd,
	_In_ BOOLEAN is_checkminimize
)
{
	if (is_checkminimize && r_wnd_isminimized (hwnd))
		return FALSE;

	return !!IsWindowVisible (hwnd);
}

// the accelerator table carries some editing keys for the lists (Ctrl+C copies rows, Delete
// removes a rule), so they must bypass it while an edit control has the focus
static BOOLEAN r_wnd_iseditkey (
	_In_ LPMSG msg
)
{
	WCHAR class_name[16];
	HWND hfocus;

	if (msg->message != WM_KEYDOWN)
		return FALSE;

	hfocus = GetFocus ();

	if (!hfocus || msg->hwnd != hfocus)
		return FALSE;

	if (!GetClassNameW (hfocus, class_name, RTL_NUMBER_OF (class_name)) || r_str_compare (class_name, WC_EDIT, TRUE) != 0)
		return FALSE;

	switch (msg->wParam)
	{
		case VK_DELETE:
		{
			return TRUE;
		}

		case 'X':
		case 'C':
		case 'V':
		case 'A':
		case 'Z':
		{
			return GetKeyState (VK_CONTROL) < 0 && GetKeyState (VK_SHIFT) >= 0 && GetKeyState (VK_MENU) >= 0;
		}
	}

	return FALSE;
}

// only used on the thread of the message loop
static HACCEL r_wnd_haccelerator = NULL;

VOID r_wnd_setaccelerator (
	_In_opt_ HACCEL haccelerator
)
{
	HACCEL hold;

	hold = r_wnd_haccelerator;
	r_wnd_haccelerator = haccelerator;

	if (hold && hold != haccelerator)
		DestroyAcceleratorTable (hold);
}

ULONG CALLBACK r_wnd_message_callback (
	_In_ HWND hwnd,
	_In_opt_ LPCWSTR accelerator_table
)
{
	MSG msg = {0};
	HACCEL haccelerator;
	HWND hactive_wnd;
	HWND hdialog;
	INT result;
	BOOLEAN is_processed;
	ULONG status = ERROR_SUCCESS;

	if (accelerator_table && !r_wnd_haccelerator)
		r_wnd_haccelerator = LoadAcceleratorsW (NULL, accelerator_table);

	while (TRUE)
	{
		result = GetMessageW (&msg, NULL, 0, 0);

		// on failure (-1) the api leaves msg untouched, so it must not be read
		if (result == -1)
			break;

		if (msg.message == WM_QUIT)
			status = (ULONG)msg.wParam;

		if (result <= 0)
			break;

		is_processed = FALSE;

		haccelerator = r_wnd_haccelerator; // may change with every message

		hactive_wnd = GetActiveWindow ();

		if (!hactive_wnd)
		{
			if (msg.hwnd && r_wnd_isdialog (msg.hwnd))
			{
				hactive_wnd = msg.hwnd;
			}
			else
			{
				hactive_wnd = hwnd;
			}
		}

		// a modeless dialog of its own (bwall classic: the notification) gets the keys of the dialog
		// manager as well: Tab, Esc, arrows, Alt+mnemonic, and Enter before the accelerator table
		// takes Enter for the main window
		hdialog = msg.hwnd ? GetAncestor (msg.hwnd, GA_ROOT) : NULL;

		if (hdialog == hwnd || (hdialog && !r_wnd_isdialog (hdialog)))
			hdialog = NULL;

		if (hdialog && msg.message == WM_KEYDOWN && msg.wParam == VK_RETURN && IsDialogMessageW (hdialog, &msg))
			is_processed = TRUE;

		if (!is_processed && haccelerator && !r_wnd_iseditkey (&msg))
		{
			// with no focused window every key reaches the active window as WM_SYSKEYDOWN, and
			// TranslateAccelerator only matches Alt accelerators on that, so Ctrl+F and the like
			// would do nothing until something in the window has the focus. Without Alt held
			// (context code, bit 29) it is an ordinary key, so translate it as one.
			if (msg.message == WM_SYSKEYDOWN && !(msg.lParam & (1 << 29)) && !GetFocus ())
			{
				MSG key_msg = msg;

				key_msg.message = WM_KEYDOWN;

				if (TranslateAcceleratorW (hactive_wnd, haccelerator, &key_msg))
					is_processed = TRUE;
			}

			if (!is_processed && TranslateAcceleratorW (hactive_wnd, haccelerator, &msg))
				is_processed = TRUE;

			// with F1 Windows also posts WM_KEYF1, which DefWindowProc turns into WM_HELP; when F1
			// was a shortcut, it must not open the help a second time
			if (is_processed && msg.wParam == VK_F1)
			{
				MSG help_msg;

				while (PeekMessageW (&help_msg, NULL, WM_KEYF1, WM_KEYF1, PM_REMOVE))
					;
			}
		}

		if (hdialog)
		{
			if (!is_processed && IsDialogMessageW (hdialog, &msg))
				is_processed = TRUE;
		}
		else if (IsDialogMessageW (hwnd, &msg))
		{
			is_processed = TRUE;
		}

		if (!is_processed)
		{
			TranslateMessage (&msg);
			DispatchMessageW (&msg);
		}
	}

	r_wnd_setaccelerator (NULL);

	return status;
}

VOID CALLBACK r_wnd_message_dpichanged (
	_In_ HWND hwnd,
	_In_opt_ WPARAM wparam,
	_In_opt_ LPARAM lparam
)
{
	// does nothing: the rectangle Windows suggests in lparam is not applied
	UNREFERENCED_PARAMETER (hwnd);
	UNREFERENCED_PARAMETER (wparam);
	UNREFERENCED_PARAMETER (lparam);
}

VOID CALLBACK r_wnd_message_settingchange (
	_In_ HWND hwnd,
	_In_opt_ WPARAM wparam,
	_In_opt_ LPARAM lparam
)
{
	static R_INITONCE init_once = PR_INITONCE_INIT;
	static RICPS _RefreshImmersiveColorPolicyState = NULL;
	static GIICUHC _GetIsImmersiveColorUsingHighContrast = NULL;

	R_STRINGREF sr;
	PVOID huxtheme;
	LPWSTR type;
	NTSTATUS status;

	UNREFERENCED_PARAMETER (wparam);

	type = (LPWSTR)r_wnd_getmessagestring (lparam);

	if (!type)
		return;

	r_obj_initializestringref (&sr, type);

	if (r_str_isequal2 (&sr, L"WindowMetrics", TRUE))
	{
		if (app_global.info.localize_msg)
			r_wnd_sendmessage (hwnd, 0, app_global.info.localize_msg, 0, 0);
	}
	else if (r_str_isequal2 (&sr, L"ImmersiveColorSet", TRUE))
	{
		if (r_initonce_begin (&init_once))
		{
			status = r_sys_getmodulehandle (L"uxtheme.dll", &huxtheme);

			if (NT_SUCCESS (status))
			{
				_RefreshImmersiveColorPolicyState = (RICPS)r_sys_getprocaddress (huxtheme, NULL, 104);
				_GetIsImmersiveColorUsingHighContrast = (GIICUHC)r_sys_getprocaddress (huxtheme, NULL, 106);
			}

			r_initonce_end (&init_once);
		}

		if (_RefreshImmersiveColorPolicyState)
			_RefreshImmersiveColorPolicyState ();

		if (_GetIsImmersiveColorUsingHighContrast)
			_GetIsImmersiveColorUsingHighContrast (IHCM_REFRESH);
	}
}

LRESULT r_wnd_sendmessage (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id,
	_In_ UINT msg,
	_Pre_maybenull_ _Post_valid_ WPARAM wparam,
	_Pre_maybenull_ _Post_valid_ LPARAM lparam
)
{
	LRESULT val;

	if (ctrl_id)
	{
		val = SendDlgItemMessageW (hwnd, ctrl_id, msg, wparam, lparam);
	}
	else
	{
		val = SendMessageW (hwnd, msg, wparam, lparam);
	}

	return val;
}

VOID r_wnd_setposition (
	_In_ HWND hwnd,
	_In_opt_ PR_SIZE position,
	_In_opt_ PR_SIZE size
)
{
	R_RECTANGLE rectangle = {0};
	UINT swp_flags;

	if (position && size)
	{
		MoveWindow (hwnd, position->cx, position->cy, size->cx, size->cy, TRUE);

		return;
	}

	swp_flags = SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED | SWP_NOOWNERZORDER;

	if (position)
	{
		RtlCopyMemory (&rectangle.position, position, sizeof (R_SIZE));
	}
	else
	{
		swp_flags |= SWP_NOMOVE;
	}

	if (size)
	{
		RtlCopyMemory (&rectangle.size, size, sizeof (R_SIZE));
	}
	else
	{
		swp_flags |= SWP_NOSIZE;
	}

	SetWindowPos (hwnd, NULL, rectangle.left, rectangle.top, rectangle.width, rectangle.height, swp_flags);
}

VOID r_wnd_setrectangle (
	_Out_ PR_RECTANGLE rectangle,
	_In_ LONG left,
	_In_ LONG top,
	_In_ LONG width,
	_In_ LONG height
)
{
	rectangle->left = left;
	rectangle->top = top;
	rectangle->width = width;
	rectangle->height = height;
}

VOID r_wnd_setstyle (
	_In_ HWND hwnd,
	_In_ LONG_PTR mask,
	_In_ LONG_PTR value,
	_In_ INT index
)
{
	LONG_PTR style;

	style = GetWindowLongPtrW (hwnd, index);

	style = (style & ~mask) | (value & mask);

	SetWindowLongPtrW (hwnd, index, style);
}

// every subclassed window long index needs its own context slot; otherwise
// subclassing the same window at GWLP_WNDPROC and DWLP_DLGPROC overwrites the
// stored procedure and the wrong one gets restored.
#define PR_WND_SUBCLASS_ID(index) (LONG_MAX - ((index) & 0xFF))

_Ret_maybenull_
WNDPROC r_wnd_getsubclass (
	_In_ HWND hwnd,
	_In_ LONG index
)
{
	WNDPROC wnd_proc;

	wnd_proc = (WNDPROC)r_wnd_getcontext (hwnd, PR_WND_SUBCLASS_ID (index));

	if (wnd_proc)
		return wnd_proc;

	return NULL;
}

BOOLEAN r_wnd_removesubclass (
	_In_ HWND hwnd,
	_In_ LONG index
)
{
	WNDPROC wnd_proc;

	wnd_proc = (WNDPROC)r_wnd_getcontext (hwnd, PR_WND_SUBCLASS_ID (index));

	if (wnd_proc)
	{
		r_wnd_removecontext (hwnd, PR_WND_SUBCLASS_ID (index));

		SetWindowLongPtrW (hwnd, index, (LONG_PTR)wnd_proc);

		return TRUE;
	}

	return FALSE;
}

WNDPROC r_wnd_setsubclass (
	_In_ HWND hwnd,
	_In_ LONG index,
	_In_ WNDPROC subclass_proc
)
{
	WNDPROC wnd_proc;

	wnd_proc = (WNDPROC)GetWindowLongPtrW (hwnd, index);

	if (wnd_proc != subclass_proc)
	{
		r_wnd_setcontext (hwnd, PR_WND_SUBCLASS_ID (index), wnd_proc);

		SetWindowLongPtrW (hwnd, index, (LONG_PTR)subclass_proc);
	}

	return wnd_proc;
}

VOID r_wnd_toggle (
	_In_ HWND hwnd,
	_In_ BOOLEAN is_show
)
{
	BOOLEAN is_minimized;
	BOOLEAN is_success;

	is_minimized = r_wnd_isminimized (hwnd);

	if (is_show || !r_wnd_isvisible (hwnd, FALSE) || is_minimized || r_wnd_isoverlapped (hwnd))
	{
		is_success = !!ShowWindow (hwnd, is_minimized ? SW_RESTORE : SW_SHOW);

		if (!is_success)
		{
			// uipi fix
			if (NtLastError () == ERROR_ACCESS_DENIED)
				r_wnd_sendmessage (hwnd, 0, WM_SYSCOMMAND, SC_RESTORE, 0);
		}

		SetForegroundWindow (hwnd);
	}
	else
	{
		ShowWindow (hwnd, SW_HIDE);
	}
}

PR_HASHTABLE r_wnd_getcontext_table ()
{
	static R_INITONCE init_once = PR_INITONCE_INIT;
	static PR_HASHTABLE hashtable = NULL;

	if (r_initonce_begin (&init_once))
	{
		hashtable = r_obj_createhashtable (sizeof (R_OBJECT_POINTER), 8, NULL);

		r_initonce_end (&init_once);
	}

	return hashtable;
}

FORCEINLINE ULONG r_wnd_getcontext_hash (
	_In_ HWND hwnd,
	_In_ ULONG property_id
)
{
	return r_math_hashinteger_ptr ((ULONG_PTR)hwnd) ^ property_id;
}

_Ret_maybenull_
PVOID r_wnd_getcontext (
	_In_ HWND hwnd,
	_In_ ULONG property_id
)
{
	PR_HASHTABLE hashtable;
	PR_OBJECT_POINTER object_pointer;
	ULONG hash_code;

	hashtable = r_wnd_getcontext_table ();
	hash_code = r_wnd_getcontext_hash (hwnd, property_id);

	r_queuedlock_acquireshared (&r_context_lock);
	object_pointer = r_obj_findhashtable (hashtable, hash_code);
	r_queuedlock_releaseshared (&r_context_lock);

	if (!object_pointer)
		return NULL;

	return object_pointer->object_body;
}

BOOLEAN r_wnd_removecontext (
	_In_ HWND hwnd,
	_In_ ULONG property_id
)
{
	PR_HASHTABLE hashtable;
	ULONG hash_code;
	BOOLEAN is_found;

	hashtable = r_wnd_getcontext_table ();
	hash_code = r_wnd_getcontext_hash (hwnd, property_id);

	r_queuedlock_acquireexclusive (&r_context_lock);
	is_found = r_obj_removehashtableitem (hashtable, hash_code);
	r_queuedlock_releaseexclusive (&r_context_lock);

	return is_found;
}

VOID r_wnd_setcontext (
	_In_ HWND hwnd,
	_In_ ULONG property_id,
	_In_ PVOID context
)
{
	R_OBJECT_POINTER object_pointer = {0};
	PR_HASHTABLE hashtable;
	ULONG hash_code;

	hashtable = r_wnd_getcontext_table ();
	hash_code = r_wnd_getcontext_hash (hwnd, property_id);

	object_pointer.object_body = context;

	r_queuedlock_acquireexclusive (&r_context_lock);
	r_obj_addhashtableitem (hashtable, hash_code, &object_pointer);
	r_queuedlock_releaseexclusive (&r_context_lock);
}

BOOLEAN r_wnd_replacecontext (
	_In_ HWND hwnd,
	_In_ ULONG property_id,
	_In_ PVOID context
)
{
	R_OBJECT_POINTER object_pointer = {0};
	PR_OBJECT_POINTER entry;
	PR_HASHTABLE hashtable;
	ULONG hash_code;

	hashtable = r_wnd_getcontext_table ();
	hash_code = r_wnd_getcontext_hash (hwnd, property_id);

	object_pointer.object_body = context;

	// overwrite an existing entry in place instead of removing and re-adding it:
	// both steps happen under the same exclusive lock, so a concurrent
	// r_wnd_getcontext never observes the intermediate "no context" state.
	r_queuedlock_acquireexclusive (&r_context_lock);

	entry = r_obj_findhashtable (hashtable, hash_code);

	if (entry)
	{
		entry->object_body = context;
	}
	else
	{
		entry = r_obj_addhashtableitem (hashtable, hash_code, &object_pointer);
	}

	r_queuedlock_releaseexclusive (&r_context_lock);

	return (entry != NULL);
}
