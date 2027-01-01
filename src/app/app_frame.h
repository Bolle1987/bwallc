// Copyright (c) 2027 Bolle - https://github.com/Bolle1987
// simplewall: Copyright (c) 2016-2026 Henry++

#pragma once

#include "lib/routine.h"
#include "app.h"

// must be the first call of wWinMain, before anything reads a path or writes a log line
VOID app_frame_setinfo ();

FORCEINLINE LPCWSTR app_frame_getauthor ()
{
	return APP_AUTHOR;
}

FORCEINLINE LPCWSTR app_frame_getdonate_url ()
{
	return r_locale_iscurrent (L"German") ? APP_DONATE_URL_DE : APP_DONATE_URL;
}

FORCEINLINE LONG app_frame_getarch ()
{
	return 64L;
}

//
// Application: the frame of the main window (from routine's rapp.c)
//

EXTERN_C_START

HWND app_frame_gethwnd ();

VOID app_frame_configerrorhandled ();

VOID app_frame_sethwnd (
	_In_opt_ HWND hwnd
);

BOOLEAN app_frame_initialize_com ();

VOID app_frame_initialize_components ();

typedef enum R_CMDLINE_INFO_CLASS
{
	CmdlineHelp,
	CmdlineInstall,
	CmdlineUninstall,
} R_CMDLINE_INFO_CLASS;

typedef BOOLEAN (NTAPI *PR_CMDLINE_CALLBACK) (
	_In_ R_CMDLINE_INFO_CLASS info_class
	);

BOOLEAN app_frame_initialize (
	_In_opt_ PR_CMDLINE_CALLBACK cmd_callback
);

LRESULT CALLBACK app_frame_dlgproc (
	_In_ HWND hwnd,
	_In_ UINT msg,
	_In_ WPARAM wparam,
	_In_ LPARAM lparam
);

_Ret_maybenull_
HWND app_frame_createwindow (
	_In_ PVOID hinst,
	_In_ LPCWSTR dlg_name,
	_In_opt_ LPWSTR icon_name,
	_In_ DLGPROC dlg_proc
);

ULONG app_frame_getshowcode (
	_In_ HWND hwnd
);

NTSTATUS app_frame_runasadmin (
	_In_ BOOLEAN is_command
);

VOID app_frame_restartnow ();

EXTERN_C_END
