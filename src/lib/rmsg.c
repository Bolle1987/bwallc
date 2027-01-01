// rmsg.c
// project sdk library
//
// Copyright (c) 2012-2025 Henry++

#include "rapp.h"

HRESULT CALLBACK r_msg_callback (
	_In_ HWND hwnd,
	_In_ UINT msg,
	_In_ WPARAM wparam,
	_In_ LPARAM lparam,
	_In_opt_ LONG_PTR lpdata
)
{
	UNREFERENCED_PARAMETER (wparam);
	UNREFERENCED_PARAMETER (lparam);

	switch (msg)
	{
		case TDN_CREATED:
		{
			HWND hparent;

			hparent = GetParent (hwnd);

			r_wnd_center (hwnd, hparent);

			// The dialog stays topmost. Do not toggle TOPMOST -> NOTOPMOST here: in TDN_CREATED
			// the dialog is not shown yet, and a z-order toggle at this point leaves it created
			// but never visible (only its sound plays, the app looks frozen). Raising it without
			// topmost has to happen after the dialog is visible.
			r_wnd_top (hwnd, TRUE);

			if (r_sys_isosversiongreaterorequal (WINDOWS_11))
				DwmSetWindowAttribute (hwnd, DWMWA_WINDOW_CORNER_PREFERENCE, &(DWM_WINDOW_CORNER_PREFERENCE){ DWMWCP_DONOTROUND }, sizeof (DWM_WINDOW_CORNER_PREFERENCE));

			break;
		}

		case TDN_DIALOG_CONSTRUCTED:
		{
			r_wnd_seticon (hwnd, NULL, NULL);

			break;
		}

		case TDN_HYPERLINK_CLICKED:
		{
			R_STRINGREF link_sr;
			LPCWSTR link;

			link = (LPCWSTR)lparam;

			if (!link)
				break;

			// dialog texts can carry names from outside (package names), so only web
			// addresses are opened, never a file or another protocol
			r_obj_initializestringref (&link_sr, link);

			if (r_str_isstartswith2 (&link_sr, L"https://", TRUE) || r_str_isstartswith2 (&link_sr, L"http://", TRUE))
				r_shell_opendefault (link);

			break;
		}
	}

	return S_OK;
}
