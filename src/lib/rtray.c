// rtray.c
// project sdk library
//
// Copyright (c) 2012-2025 Henry++

#include "routine.h"

VOID r_tray_initialize (
	_Out_ PNOTIFYICONDATA nid,
	_In_ HWND hwnd,
	_In_ LPCGUID guid,
	_In_opt_ UINT msg
)
{
	RtlSecureZeroMemory (nid, sizeof (NOTIFYICONDATA));

	nid->cbSize = sizeof (NOTIFYICONDATA);

	nid->uFlags = NIF_GUID;
	nid->hWnd = hwnd;

	if (msg)
	{
		nid->uFlags |= NIF_MESSAGE;

		nid->uCallbackMessage = msg;
	}

	// with guidItem set, uID is ignored

	RtlCopyMemory (&nid->guidItem, guid, sizeof (GUID));
}

NTSTATUS r_tray_create (
	_In_ HWND hwnd,
	_In_ LPCGUID guid,
	_In_ UINT msg,
	_In_opt_ HICON hicon,
	_In_opt_ LPCWSTR tooltip,
	_In_ BOOLEAN is_hidden
)
{
	NOTIFYICONDATA nid;
	HICON hicon_default = NULL;
	NTSTATUS status;
	LONG icon_size;

	r_tray_initialize (&nid, hwnd, guid, msg);

	Shell_NotifyIconW (NIM_DELETE, &nid); // NIM_ADD fails while an icon with this guid is left over

	nid.uFlags |= NIF_ICON;
	nid.hIcon = hicon;

	if (!nid.hIcon)
	{
		icon_size = r_dc_getsystemmetrics (SM_CXSMICON, r_dc_gettaskbardpi ());

		r_sys_loadicon (NULL, MAKEINTRESOURCE (IDI_APPLICATION), icon_size, &hicon_default);

		nid.hIcon = hicon_default;
	}

	if (tooltip)
	{
		nid.uFlags |= NIF_TIP | NIF_SHOWTIP;

		r_str_copy (nid.szTip, RTL_NUMBER_OF (nid.szTip), tooltip);
	}

	if (is_hidden)
	{
		nid.uFlags |= NIF_STATE;

		nid.dwState = NIS_HIDDEN;
		nid.dwStateMask = NIS_HIDDEN;
	}

	status = Shell_NotifyIconW (NIM_ADD, &nid) ? STATUS_SUCCESS : STATUS_UNSUCCESSFUL;

	nid.uVersion = NOTIFYICON_VERSION_4;

	if (Shell_NotifyIconW (NIM_SETVERSION, &nid))
		status = STATUS_SUCCESS;

	if (hicon_default)
		DestroyIcon (hicon_default);

	return status;
}

VOID r_tray_destroy (
	_In_ HWND hwnd,
	_In_ LPCGUID guid
)
{
	NOTIFYICONDATA nid;

	r_tray_initialize (&nid, hwnd, guid, 0);

	Shell_NotifyIconW (NIM_DELETE, &nid);
}

VOID r_tray_popup (
	_In_ HWND hwnd,
	_In_ LPCGUID guid,
	_In_opt_ ULONG flags,
	_In_opt_ LPCWSTR title,
	_In_opt_ LPCWSTR string
)
{
	PNOTIFYICONDATA nid;
	UINT msg;

	nid = r_mem_allocate (sizeof (NOTIFYICONDATA));

	r_tray_initialize (nid, hwnd, guid, 0);

	if (!(flags & NIIF_RESPECT_QUIET_TIME))
		nid->uFlags |= NIF_REALTIME;

	if (flags)
	{
		nid->uFlags |= NIF_INFO;

		nid->dwInfoFlags = flags;
	}

	if (title)
		r_str_copy (nid->szInfoTitle, RTL_NUMBER_OF (nid->szInfoTitle), title);

	if (string)
		r_str_copy (nid->szInfo, RTL_NUMBER_OF (nid->szInfo), string);

	msg = app_global.info.tray_popup_msg;

	if (!msg || GetWindowThreadProcessId (hwnd, NULL) == GetCurrentThreadId () || !PostMessageW (hwnd, msg, 0, (LPARAM)nid))
		r_tray_popupposted ((LPARAM)nid);
}

VOID r_tray_popupposted (
	_In_ LPARAM lparam
)
{
	PNOTIFYICONDATA nid;

	nid = (PNOTIFYICONDATA)lparam;

	Shell_NotifyIconW (NIM_MODIFY, nid);


	r_mem_free (nid);
}

VOID r_tray_setinfo (
	_In_ HWND hwnd,
	_In_ LPCGUID guid,
	_In_opt_ HICON hicon,
	_In_opt_ LPCWSTR tooltip
)
{
	NOTIFYICONDATA nid;

	r_tray_initialize (&nid, hwnd, guid, 0);

	if (hicon)
	{
		nid.uFlags |= NIF_ICON;

		nid.hIcon = hicon;
	}

	if (tooltip)
	{
		nid.uFlags |= NIF_SHOWTIP | NIF_TIP;

		r_str_copy (nid.szTip, RTL_NUMBER_OF (nid.szTip), tooltip);
	}

	Shell_NotifyIconW (NIM_MODIFY, &nid);
}

VOID r_tray_toggle (
	_In_ HWND hwnd,
	_In_ LPCGUID guid,
	_In_ BOOLEAN is_show
)
{
	NOTIFYICONDATA nid;

	r_tray_initialize (&nid, hwnd, guid, 0);

	nid.uFlags |= NIF_STATE;

	nid.dwState = is_show ? 0 : NIS_HIDDEN;
	nid.dwStateMask = NIS_HIDDEN;

	Shell_NotifyIconW (NIM_MODIFY, &nid);
}
