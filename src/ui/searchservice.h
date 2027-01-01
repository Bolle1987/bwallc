// Copyright (c) 2027 Bolle - https://github.com/Bolle1987

#pragma once

#include "lib/routine.h"

typedef struct SEARCHSERVICE_EDIT_CONTEXT
{
	PR_STRING name;
	PR_STRING url;
	ULONG type;
	BOOLEAN is_edit;
} SEARCHSERVICE_EDIT_CONTEXT, *PSEARCHSERVICE_EDIT_CONTEXT;

INT_PTR CALLBACK searchservice_edit_dlgproc (
	_In_ HWND hwnd,
	_In_ UINT msg,
	_In_ WPARAM wparam,
	_In_ LPARAM lparam
);

BOOLEAN searchservice_isvalid (
	_In_ PR_STRINGREF name,
	_In_ PR_STRINGREF url
);

BOOLEAN searchservice_add (
	_Inout_ PR_LIST services,
	_In_ PR_STRINGREF name,
	_In_ PR_STRINGREF url,
	_In_ ULONG type,
	_In_ BOOLEAN is_enabled
);

LPWSTR searchservice_gettypename (
	_In_ ULONG type
);

_Ret_maybenull_
PR_LIST searchservice_getlist (
	VOID
);

NTSTATUS searchservice_savelist (
	_In_opt_ PR_LIST services
);

VOID searchservice_resetlist (
	VOID
);

VOID searchservice_addmenu (
	_In_ HMENU hmenu,
	_In_ HWND hwnd,
	_In_ INT listview_id,
	_In_ INT item_id,
	_In_ INT column_id
);

VOID searchservice_searchonline (
	_In_ HWND hwnd,
	_In_ ULONG_PTR service_index
);
