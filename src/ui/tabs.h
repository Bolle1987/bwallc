// Copyright (c) 2027 Bolle - https://github.com/Bolle1987
// simplewall: Copyright (c) 2016-2026 Henry++

#pragma once

#include "lib/routine.h"
#include "core/model.h"
#include "ui/toolbar.h"

BOOLEAN tabs_isspacer (
	_In_ HWND hwnd,
	_In_ INT tab_id
);

VOID tabs_setpadding (
	_In_ HWND hwnd,
	_In_ LONG dpi_value
);

INT tabs_getstyle ();

UINT tabs_getstylecommand (
	_In_ INT style
);

VOID tabs_setstyle (
	_In_ HWND hwnd,
	_In_ INT style
);

BOOLEAN tabs_isaccent ();

VOID tabs_setaccent (
	_In_ HWND hwnd,
	_In_ BOOLEAN is_accent
);

VOID tabs_checkstylemenu (
	_In_opt_ HMENU hmenu,
	_In_ INT style
);

BOOLEAN tabs_isicons ();

VOID tabs_seticons (
	_In_ HWND hwnd,
	_In_ BOOLEAN is_icons
);

BOOLEAN tabs_isside ();

VOID tabs_setposition (
	_In_ HWND hwnd,
	_In_ BOOLEAN is_side
);

// icons and titles are never both off
BOOLEAN tabs_istitles ();

VOID tabs_settitles (
	_In_ HWND hwnd,
	_In_ BOOLEAN is_titles
);

VOID tabs_checkviewmenu (
	_In_ HMENU hmenu
);

BOOLEAN tabs_isbar ();

VOID tabs_setindicator (
	_In_ HWND hwnd,
	_In_ BOOLEAN is_bar
);

VOID tabs_checkindicatormenu (
	_In_opt_ HMENU hmenu,
	_In_ BOOLEAN is_bar
);

VOID tabs_destroyicons ();

INT tabs_groups_getstyle ();

VOID tabs_groups_setstyle (
	_In_ HWND hwnd,
	_In_ INT style
);

VOID tabs_groups_checkstylemenu (
	_In_opt_ HMENU hmenu,
	_In_ INT style
);

// client coordinates of the main window
BOOLEAN tabs_getlastgrouprect (
	_In_ HWND hwnd,
	_Out_ PRECT rect
);

// physical pixels, as the strip at the top has them, also with the sidebar; 0 without the group
// "Connections". Ui thread only
LONG tabs_getlastgroupwidth (
	_In_ HWND hwnd
);

LONG tabs_getminwindowwidth (
	_In_ HWND hwnd
);

LONG tabs_getminlistheight (
	_In_ HWND hwnd
);

LONG tabs_getminwindowheight (
	_In_ HWND hwnd
);

VOID tabs_fitwindow (
	_In_ HWND hwnd
);

// TRUE on a change; ui thread only
BOOLEAN tabs_setfill (
	_In_ HWND hwnd,
	_In_ INT tab_id,
	_In_ WCHAR chr,
	_In_ ULONG count
);

// the advance in pixels, 0 on failure
LONG tabs_getfilladvance (
	_In_ HWND hwnd,
	_Out_ PWCHAR chr
);

PR_STRING tabs_getwidetext (
	_In_ LPCWSTR text,
	_In_ ULONG_PTR length,
	_In_ WCHAR chr,
	_In_ ULONG_PTR count
);

// on either side of the caption without icons, logical pixels
#define TABS_FACEPADDING 10

// two-line captions (tabs_recompute decides); ui thread only
LONG tabs_getlineheight (
	_In_ HWND hwnd
);

BOOLEAN tabs_settwoline (
	_In_ HWND hwnd,
	_In_ BOOLEAN is_twoline
);

// ui thread only
VOID tabs_accinit (
	_In_ HWND hwnd
);

VOID tabs_accuninit (
	_In_ HWND hwnd
);

// the caption of a tab without its widening characters, NULL for a spacer
LPCWSTR CALLBACK tabs_gettext (
	_In_ HWND htab,
	_In_ INT item_id
);

// NULL for a spacer
LPCWSTR CALLBACK tabs_getheading (
	_In_ HWND htab,
	_In_ INT item_id
);

// safe to call from any thread
VOID tabs_updatetrusted (
	_In_ HWND hwnd
);

BOOLEAN tabs_istrustedautohide ();

// safe to call from any thread
VOID tabs_updateconnections (
	_In_ HWND hwnd
);

VOID tabs_setnetworkshown (
	_In_ HWND hwnd,
	_In_ BOOLEAN is_shown
);

BOOLEAN tabs_hasconnections (
	_In_ HWND hwnd
);

// the tabs that can be out of the strip; their context then lives here, not with a tab item
#define TABS_HIDDEN_TRUSTED 0
#define TABS_HIDDEN_LOG 1
#define TABS_HIDDEN_NETWORK 2
#define TABS_HIDDEN_COUNT 3

_Ret_maybenull_
PITEM_TAB_CONTEXT tabs_gethiddencontext (
	_In_ INT index
);

extern BOOLEAN tabs_is_styleread;

VOID tabs_applyposition (
	_In_ HWND hwnd
);

extern BOOLEAN groups_is_styleread;

VOID tabs_init (
	_In_ HWND hwnd,
	_In_ LONG dpi_value
);

extern INT tabs_lastindex;

INT tabs_findbylistview (
	_In_ HWND hwnd,
	_In_ INT listview_id
);

BOOLEAN tabs_gettooltip (
	_In_ HWND hwnd,
	_Inout_ LPNMTTDISPINFOW lpnmdi
);

// physical pixels
typedef struct _TABFILL_INPUT
{
	LONG group_natural[3]; // span of each group with plain captions
	INT group_tabs[3];
	LONG protect_natural; // first group: left edge of the switch to the right edge of the tab before the last
	LONG lockbutton_natural; // first group: width of its last tab, the one before the lock button of the toolbar
	LONG switch_min; // the switch with the wider of its captions
	LONG lockbutton_width;
	LONG blocks_width; // the blocks of column 2 without gaps
	INT middle_gaps; // the gaps between them: TOOLBAR_MIDDLEGAPS, 0 with "Grouped" (one block)
	LONG search_min;
	LONG lead; // what the gap before the first block takes beyond the spacer
	LONG gap_preferred;
	LONG gap_floor;
	LONG epsilon;
	LONG fill_advance;
	LONG heading_min[3]; // the least span of each group for its heading, 0 without (theme_gettabheadingwidth)
} TABFILL_INPUT, *PTABFILL_INPUT;

typedef CONST TABFILL_INPUT *PCTABFILL_INPUT;

typedef struct _TABFILL_OUTPUT
{
	ULONG fill_switch; // characters on either side, first group but its last tab
	ULONG fill_lockbutton; // the last tab of the first group
	ULONG fill_middle;
	ULONG fill_last;
	LONG gap_between[TOOLBAR_MIDDLEGAPS];
	BOOLEAN is_grid;
} TABFILL_OUTPUT, *PTABFILL_OUTPUT;

typedef CONST TABFILL_OUTPUT *PCTABFILL_OUTPUT;

VOID tabs_fill_solve (
	_In_ PCTABFILL_INPUT input,
	_Out_ PTABFILL_OUTPUT output
);

BOOLEAN tabs_fill_selftest ();

VOID tabs_recompute (
	_In_ HWND hwnd,
	_In_ BOOLEAN is_paintoff // the caller has painting of the strip off and turns it on
);

BOOLEAN tabs_settabid (
	_In_ HWND hwnd,
	_In_ INT page_id
);
