// Copyright (c) 2027 Bolle - https://github.com/Bolle1987

#pragma once

#include "lib/routine.h"

#define SHORTCUTS_CONFIG_NONE L"none"

#define SHORTCUT_MODIFIERS (FCONTROL | FSHIFT | FALT)

VOID shortcuts_initialize ();

VOID shortcuts_apply ();

_Success_ (return)
BOOLEAN shortcuts_gettext (
	_In_ UINT command_id,
	_Out_writes_ (buffer_size) LPWSTR buffer,
	_In_ ULONG_PTR buffer_size
);

VOID shortcuts_formatkey (
	_In_ BYTE modifiers,
	_In_ WORD key,
	_Out_writes_ (buffer_size) LPWSTR buffer,
	_In_ ULONG_PTR buffer_size
);

VOID shortcuts_applymenu (
	_In_opt_ HMENU hmenu
);

VOID shortcuts_gotab (
	_In_ HWND hwnd,
	_In_ INT ctrl_id
);

VOID shortcuts_page_init (
	_In_ HWND hwnd
);

VOID shortcuts_page_localize (
	_In_ HWND hwnd
);

VOID shortcuts_page_reset (
	_In_ HWND hwnd
);

VOID shortcuts_page_resize (
	_In_ HWND hwnd
);

VOID shortcuts_page_destroy (
	_In_ HWND hwnd
);

_Success_ (return)
BOOLEAN shortcuts_page_onnotify (
	_In_ HWND hwnd,
	_In_ LPNMHDR nmlp,
	_Out_ PLONG_PTR result
);

BOOLEAN shortcuts_page_oncommand (
	_In_ HWND hwnd,
	_In_ INT ctrl_id,
	_In_ INT notify_code
);
