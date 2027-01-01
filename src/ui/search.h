// Copyright (c) 2027 Bolle - https://github.com/Bolle1987
// simplewall: Copyright (c) 2021-2026 Henry++
// Copyright (c) 2012-2026 dmex

#pragma once

#include "lib/routine.h"
#include "ui/listview.h"

typedef struct SEARCH_CONTEXT
{
	RECT rect;
	HICON hicon_light;
	HICON hicon_dark;
	HICON hicon_light_faint;
	HICON hicon_dark_faint;
	HBITMAP old_bitmap;
	HBITMAP hbitmap;
	HWND hwnd;
	HDC hdc;

	WNDPROC wnd_proc;

	union
	{
		ULONG flags;

		struct
		{
			ULONG is_hot : 1;
			ULONG is_pushed : 1;
			ULONG is_mouseactive : 1;
			ULONG is_buttonhot : 1;
			ULONG spare_bits : 28;
		};
	};

	LONG dpi_value;

	LONG image_width;
	LONG image_height;

	INT cx_width;
	INT cx_border;
} SEARCH_CONTEXT, *PSEARCH_CONTEXT;

VOID search_initialize (
	_Inout_ PSEARCH_CONTEXT context
);

VOID search_create (
	_In_ HWND hwnd
);

VOID search_initializeimages (
	_In_ PSEARCH_CONTEXT context
);

VOID search_themechanged (
	_In_ HWND hwnd,
	_Inout_ PSEARCH_CONTEXT context
);

VOID search_setvisible (
	_In_ HWND hwnd,
	_In_ HWND hsearch,
	_In_ LONG dpi_value
);

// ui thread only
VOID search_settip (
	_In_ HWND hwnd,
	_In_ LPCWSTR text
);

VOID toolbar_setsearchposition (
	_In_ HWND hwnd
);

VOID search_open (
	_In_ HWND hwnd,
	_In_ HWND hsearch
);

LONG search_getradius (
	_In_ PSEARCH_CONTEXT context,
	_In_ LONG height
);

VOID search_drawwindow (
	_Inout_ PSEARCH_CONTEXT context,
	_In_ LPCRECT wnd_rect,
	_In_ BOOLEAN is_active
);

VOID search_drawbutton (
	_Inout_ PSEARCH_CONTEXT context,
	_In_ HWND hwnd,
	_In_ LPCRECT wnd_rect
);

VOID search_getbuttonrect (
	_In_ PSEARCH_CONTEXT context,
	_In_ LPCRECT wnd_rect,
	_Out_ PRECT btn_rect
);

BOOLEAN search_applyfiltercallback (
	_In_ HWND hwnd,
	_In_ INT listview_id,
	_In_opt_ PR_STRING search_string
);

BOOLEAN search_applyfilteritem (
	_In_ HWND hwnd,
	_In_ INT listview_id,
	_In_ INT item_id,
	_Inout_ PITEM_LISTVIEW_CONTEXT context,
	_In_opt_ PR_STRING search_string
);

VOID search_applyfilter (
	_In_ HWND hwnd,
	_In_ INT listview_id,
	_In_opt_ PR_STRING search_string
);

VOID search_queuefilter (
	_In_ HWND hwnd,
	_In_ INT listview_id
);

VOID search_flushfilter (
	_In_ HWND hwnd
);

BOOLEAN search_ontimer (
	_In_ HWND hwnd,
	_In_ UINT_PTR timer_id
);

LRESULT CALLBACK search_subclassproc (
	_In_ HWND hwnd,
	_In_ UINT msg,
	_In_ WPARAM wparam,
	_In_ LPARAM lparam
);
