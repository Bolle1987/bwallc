// theme_internal.h
// declarations shared only between the files of src/ui/theme/ (from routine's rinternal.h)
//
// Copyright (c) 2012-2025 Henry++

#pragma once

#include "lib/routine.h"

typedef struct _R_THEME_TABCOLORS
{
	COLORREF bg;
	COLORREF face;
	COLORREF hot;
	COLORREF text;
	COLORREF current;
	COLORREF current_text;
	COLORREF selected;
	COLORREF line;
	COLORREF border;
	COLORREF accent;
	COLORREF soft; // the current tab with the selection as a bar
	COLORREF soft_hot;
	COLORREF block; // a group of tabs in the shape "grouped", the list of the options navigation
	COLORREF block_border;
	COLORREF block_hot;
	COLORREF separator;
	COLORREF bar;
} R_THEME_TABCOLORS, *PR_THEME_TABCOLORS;

typedef struct _R_TOOLBAR_PROTECTCOLORS
{
	COLORREF fill;
	COLORREF border;
	COLORREF hot;
	COLORREF pressed;
	COLORREF text;
	COLORREF line;
} R_TOOLBAR_PROTECTCOLORS, *PR_TOOLBAR_PROTECTCOLORS;

// made once by theme_initialize
extern HBRUSH theme_bg_brush;

extern HWND toolbarstyle_hwnd;

LRESULT CALLBACK theme_listview_headertext_subclassproc (
	_In_ HWND hwnd,
	_In_ UINT msg,
	_In_ WPARAM wparam,
	_In_ LPARAM lparam,
	_In_ UINT_PTR subclass_id,
	_In_ DWORD_PTR ref_data
);

LRESULT CALLBACK theme_emptylist_subclassproc (
	_In_ HWND hwnd,
	_In_ UINT msg,
	_In_ WPARAM wparam,
	_In_ LPARAM lparam,
	_In_ UINT_PTR subclass_id,
	_In_ DWORD_PTR ref_data
);

LRESULT CALLBACK theme_combolist_subclassproc (
	_In_ HWND hwnd,
	_In_ UINT msg,
	_In_ WPARAM wparam,
	_In_ LPARAM lparam,
	_In_ UINT_PTR subclass_id,
	_In_ DWORD_PTR ref_data
);

LRESULT CALLBACK theme_updown_subclassproc (
	_In_ HWND hwnd,
	_In_ UINT msg,
	_In_ WPARAM wparam,
	_In_ LPARAM lparam,
	_In_ UINT_PTR subclass_id,
	_In_ DWORD_PTR ref_data
);

LRESULT CALLBACK theme_static_subclassproc (
	_In_ HWND hwnd,
	_In_ UINT msg,
	_In_ WPARAM wparam,
	_In_ LPARAM lparam,
	_In_ UINT_PTR subclass_id,
	_In_ DWORD_PTR ref_data
);

VOID theme_listview_initcheckboxes (
	_In_ HWND hwnd,
	_In_ BOOLEAN is_dark
);

BOOL CALLBACK theme_listview_refreshcheckboxes (
	_In_ HWND hwnd,
	_In_ LPARAM lparam
);

BOOL CALLBACK theme_forwardsyscolorchange (
	_In_ HWND hwnd,
	_In_ LPARAM lparam
);

BOOLEAN theme_ismenubutton (
	_In_ HWND hwnd
);

LRESULT theme_drawmenubuttonlight (
	_In_ LPNMCUSTOMDRAW draw_info
);

BOOLEAN theme_isflatbutton (
	_In_ HWND hwnd
);

LRESULT theme_drawflatbutton (
	_In_ LPNMCUSTOMDRAW draw_info
);

BOOLEAN theme_islinkbutton (
	_In_ HWND hwnd
);

LRESULT theme_drawlinkbutton (
	_In_ LPNMCUSTOMDRAW draw_info
);

LRESULT CALLBACK theme_drawlistviewgroup (
	_In_ LPNMLVCUSTOMDRAW draw_info
);

BOOLEAN theme_istintbutton (
	_In_ HWND hwnd
);

LRESULT theme_drawtintbutton (
	_In_ LPNMCUSTOMDRAW draw_info
);

BOOLEAN theme_isoptionspage (
	_In_opt_ HWND hwnd
);

BOOLEAN theme_isoptionsgroupbox (
	_In_ HWND hwnd
);

VOID theme_drawgroupcards (
	_In_ HWND hpage,
	_In_ HDC hdc
);

BOOLEAN theme_getcontrolcard (
	_In_ HWND hpage,
	_In_ HWND hctrl,
	_Out_ LPCOLORREF card_clr
);

HBRUSH theme_getcardbrush (
	_In_ COLORREF clr
);

VOID theme_getgroupcolors (
	_In_ BOOLEAN is_dark,
	_Out_ LPCOLORREF card_clr,
	_Out_ LPCOLORREF border_clr
);

BOOLEAN theme_ismaintab (
	_In_ HWND htab
);

VOID theme_gettabfacerows (
	_In_ LPCRECT tab_rect,
	_In_ INT style,
	_In_ BOOLEAN is_bar,
	_In_ BOOLEAN is_icons,
	_In_ LONG extra_height,
	_In_ LONG heading_height,
	_In_ LONG dpi_value,
	_Out_ PLONG top,
	_Out_ PLONG bottom
);

VOID theme_gettabcolors (
	_In_ INT style,
	_In_ BOOLEAN is_dark,
	_In_ BOOLEAN is_accent,
	_In_ BOOLEAN is_nav,
	_Out_ PR_THEME_TABCOLORS colors
);

VOID theme_drawtabface (
	_In_ HDC hdc,
	_In_ LPCRECT rect,
	_In_ LONG radius,
	_In_ PR_THEME_TABCOLORS colors,
	_In_ BOOLEAN is_selected,
	_In_ BOOLEAN is_hot,
	_In_ BOOLEAN is_bar,
	_In_ BOOLEAN is_highcontrast
);

HFONT theme_gettabboldfont (
	_In_opt_ HFONT hfont
);

LRESULT CALLBACK theme_drawrebar (
	_In_ LPNMCUSTOMDRAW draw_info
);

LRESULT theme_drawtoolbarlight (
	_In_ LPNMTBCUSTOMDRAW draw_info
);

LRESULT CALLBACK theme_drawtoolbar (
	_In_ LPNMTBCUSTOMDRAW draw_info
);

VOID theme_getprotectcolors (
	_In_ BOOLEAN is_dark,
	_In_ BOOLEAN is_on,
	_Out_ PR_TOOLBAR_PROTECTCOLORS colors
);

VOID theme_getcautioncolors (
	_In_ BOOLEAN is_dark,
	_Out_ PR_TOOLBAR_PROTECTCOLORS colors
);

VOID theme_drawtoolbarface (
	_In_ HDC hdc,
	_In_ LPCRECT rect,
	_In_ LONG radius,
	_In_ LONG frame_width,
	_In_ COLORREF fill_clr,
	_In_ COLORREF border_clr
);

LRESULT theme_drawtoolbargroups (
	_In_ LPNMTBCUSTOMDRAW draw_info
);

COLORREF taskdialog_getdarkframecolor ();

BOOLEAN theme_issegmentbutton (
	_In_ HWND hwnd
);

LRESULT theme_drawsegmentbutton (
	_In_ LPNMCUSTOMDRAW draw_info
);
