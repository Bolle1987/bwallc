// options_frame.h
// the frame of the options dialog: the window, its navigation and pages, "Reset all" (from
// routine's rapp.h and rinternal.h)
//
// Copyright (c) 2012-2025 Henry++

#pragma once

#include "lib/routine.h"

// logical pixels; the row height is a tab face of R_TABSTYLE_FACEHEIGHT with 3 px above and below
#define PR_OPTIONS_NAV_ITEMHEIGHT 30
#define PR_OPTIONS_NAV_GAP 8
#define PR_OPTIONS_NAV_PADDING 12

typedef struct R_OPTIONS_PAGE
{
	HWND hwnd;
	HICON hicon;
	LPWSTR locale_id;
	LONG dlg_id;
	INT icon_id;
	ULONG flags; // R_OPTIONS_PAGE_* (options_frame_addpageex)
} R_OPTIONS_PAGE, *PR_OPTIONS_PAGE;

#define R_OPTIONS_PAGE_NORESET 0x0001

#define R_OPTIONS_PAGE_GAPBEFORE 0x0002

EXTERN_C_START

// called once, before options_frame_addpage
VOID options_frame_initialize ();

PR_ARRAY options_frame_getpagelist ();

// icon_id: a PNG resource, 0 for none
VOID options_frame_addpage (
	_In_ INT dlg_id,
	_In_ LPWSTR locale_id,
	_In_opt_ INT icon_id
);

VOID options_frame_addpageex (
	_In_ INT dlg_id,
	_In_ LPWSTR locale_id,
	_In_opt_ INT icon_id,
	_In_ ULONG flags
);

VOID options_frame_adjustchild (
	_In_ HWND hwnd,
	_In_ INT ctrl_id,
	_In_ HWND hchild
);

VOID options_frame_createwindow (
	_In_opt_ HWND hparent,
	_In_opt_ DLGPROC dlg_proc,
	_In_opt_ LONG dlg_id
);

// reset_other runs after the pages are reset, before the ini is read again
typedef struct _R_OPTIONS_RESETALL_CALLBACKS
{
	BOOLEAN (NTAPI *ask) (_In_opt_ HWND hwnd);
	BOOLEAN (NTAPI *is_page) (_In_ LONG dlg_id);
	VOID (NTAPI *reset_other) (VOID);
} R_OPTIONS_RESETALL_CALLBACKS, *PR_OPTIONS_RESETALL_CALLBACKS;

VOID options_frame_setresetall (
	_In_opt_ PR_OPTIONS_RESETALL_CALLBACKS callbacks
);

VOID options_frame_resetall (
	_In_opt_ HWND hparent,
	_In_opt_ DLGPROC dlg_proc
);

INT_PTR CALLBACK options_frame_dlgproc (
	_In_ HWND hwnd,
	_In_ UINT msg,
	_In_ WPARAM wparam,
	_In_ LPARAM lparam
);

HWND options_frame_getwindow ();

VOID options_frame_reopen (
	_In_ INT ctrl_id
);

VOID options_frame_fitnavwidth (
	_In_ HWND hwnd
);

BOOLEAN options_frame_isicons ();

VOID options_frame_seticons (
	_In_ BOOLEAN is_icons
);

EXTERN_C_END
