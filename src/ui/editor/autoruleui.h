// Copyright (c) 2027 Bolle - https://github.com/Bolle1987

#pragma once

#include "lib/routine.h"
#include "core/autorule.h"

VOID autoruleui_initlistview (
	_In_ HWND hwnd,
	_In_ ULONG ex_style
);

VOID autoruleui_localize (
	_In_ HWND hwnd
);

VOID autoruleui_warnhashes (
	_In_ HWND hwnd
);

VOID autoruleui_refresh (
	_In_ HWND hwnd,
	_In_ ULONG select_id
);

VOID autoruleui_displayinfo (
	_In_ HWND hwnd,
	_In_ INT listview_id,
	_Inout_ LPNMLVDISPINFOW lpnmlv
);

_Ret_maybenull_
PR_STRING autoruleui_gettooltip (
	_In_ ULONG rule_id
);

VOID autoruleui_oncheck (
	_In_ HWND hwnd,
	_In_ LPNMLISTVIEW lpnmlv
);

BOOLEAN autoruleui_setenabled (
	_In_ HWND hwnd,
	_In_ INT listview_id,
	_In_ BOOLEAN is_enabled
);

// TRUE when the question was answered "Yes"; the caller deletes the address rules of a shared list
BOOLEAN autoruleui_deleteselected (
	_In_ HWND hwnd,
	_In_ INT listview_id,
	_Inout_opt_ PR_ARRAY removed_codes
);

VOID autoruleui_editselected (
	_In_ HWND hwnd,
	_In_ INT listview_id
);

VOID autoruleui_add (
	_In_ HWND hwnd,
	_In_ ULONG app_hash
);

VOID autoruleui_addnewversion (
	_In_ HWND hwnd,
	_In_ ULONG app_hash
);

// step must be a string literal: only the pointer is kept and logged when the ui thread stops
// answering
VOID autoruleui_setopenstep (
	_In_ LPCWSTR step
);

typedef struct AUTORULE_EDIT_CONTEXT *PAUTORULE_EDIT_CONTEXT;

_Ret_maybenull_
PAUTORULE_EDIT_CONTEXT autoruleui_createcontext (
	_In_opt_ PITEM_AUTORULE ptr_rule,
	_In_ ULONG app_hash
);

// before the frame's layout manager is set up
BOOLEAN autoruleui_createpages (
	_In_ HWND hwnd,
	_In_ PAUTORULE_EDIT_CONTEXT context
);

#define AUTORULE_TAB_GENERAL 0
#define AUTORULE_TAB_SIGNATURE 1
#define AUTORULE_TAB_HASH 2
#define AUTORULE_TAB_COUNT 3

HWND autoruleui_getpage (
	_In_ PAUTORULE_EDIT_CONTEXT context,
	_In_ INT index
);

VOID autoruleui_setanchors (
	_Inout_ PR_LAYOUT_MANAGER layout_manager,
	_In_ PAUTORULE_EDIT_CONTEXT context
);

VOID autoruleui_setshown (
	_In_ PAUTORULE_EDIT_CONTEXT context,
	_In_ BOOLEAN is_shown
);

BOOLEAN autoruleui_iscomplete (
	_In_ PAUTORULE_EDIT_CONTEXT context
);

BOOLEAN autoruleui_isenabled (
	_In_ PAUTORULE_EDIT_CONTEXT context
);

// not referenced, NULL for a new rule
_Ret_maybenull_
PR_STRING autoruleui_getrulename (
	_In_ PAUTORULE_EDIT_CONTEXT context
);

_Ret_maybenull_
HWND autoruleui_getfocus (
	_In_ PAUTORULE_EDIT_CONTEXT context
);

VOID autoruleui_onenable (
	_In_ PAUTORULE_EDIT_CONTEXT context
);

VOID autoruleui_onsize (
	_In_ PAUTORULE_EDIT_CONTEXT context
);

BOOLEAN autoruleui_savepages (
	_In_ PAUTORULE_EDIT_CONTEXT context
);

VOID autoruleui_destroycontext (
	_In_ HWND hwnd,
	_In_ _Frees_ptr_ PAUTORULE_EDIT_CONTEXT context,
	_In_ BOOLEAN is_saved
);

VOID autoruleui_createfromselection (
	_In_ HWND hwnd
);

BOOLEAN autoruleui_iscreatable (
	_In_ ULONG app_hash
);

// ui thread only; TRUE for "Apply"
BOOLEAN autoruleui_askapply (
	_In_ HWND hwnd,
	_In_ PR_LIST files
);

VOID autoruleui_ondecided (
	_In_ HWND hwnd,
	_In_ LPARAM lparam
);
