// Copyright (c) 2027 Bolle - https://github.com/Bolle1987
// simplewall: Copyright (c) 2016-2026 Henry++

#pragma once

#include "lib/routine.h"

#define OPTIONS_PROP_TIPS L"bwall_tips"

// column -1: none clicked yet, the rows follow default_column ascending without an arrow;
// default_column -1 is the stored order (lParam), also the tie-breaker. Only the view is
// sorted: edit, remove and the menu still go by the rows' lParam.
typedef struct OPTIONS_LISTSORT
{
	HWND hwnd;
	INT listview_id;
	INT numeric_column;
	INT default_column;
	INT column;
	BOOLEAN is_descend;
} OPTIONS_LISTSORT, *POPTIONS_LISTSORT;

VOID options_updateappmonitor (
	_In_ HWND hwnd
);

extern OPTIONS_LISTSORT blocklist_sort;

extern OPTIONS_LISTSORT searchservices_sort;

VOID options_listsort_apply (
	_In_ HWND hwnd,
	_Inout_ POPTIONS_LISTSORT sort
);

// dlg_id 0: the last page
VOID options_open (
	_In_opt_ HWND hparent,
	_In_opt_ LONG dlg_id
);

INT options_starttab_getlistview ();

VOID options_fillstarttab (
	_In_ HWND hwnd
);

VOID options_fillappmonitoraction (
	_In_ HWND hwnd
);

BOOLEAN options_getconfirmlogclear ();

VOID options_localizepage (
	_In_ HWND hwnd,
	_In_ INT dialog_id
);

VOID options_enablenumber (
	_In_ HWND hwnd,
	_In_ INT updown_id,
	_In_ BOOLEAN is_enable
);

INT_PTR CALLBACK options_dlgproc (
	_In_ HWND hwnd,
	_In_ UINT msg,
	_In_ WPARAM wparam,
	_In_ LPARAM lparam
);
