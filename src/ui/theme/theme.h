// theme.h
// the theme of bwall classic's windows: the dark mode painters of the common controls, the tab strip and
// sidebar, the toolbar, the options navigation and cards, the segment switches and the dark task
// dialog (from routine's rapp.h, rtypes.h and routine.h)
//
// Copyright (c) 2012-2025 Henry++

#pragma once

#include "lib/routine.h"

#define WND_TABFACE_CLR RGB(0x38, 0x38, 0x38)
#define WND_TABCURRENT_CLR RGB(0xE0, 0xE0, 0xE0) // the current tab without the accent color
#define WND_TABCURRENTTEXT_CLR RGB(0x1A, 0x1A, 0x1A)
#define WND_LIGHT_TABCURRENT_CLR RGB(0x3B, 0x3B, 0x3B) // light theme: the current tab without the accent color
#define WND_LIGHT_ACCENTSHADE 73 // light theme: the current tab in the accent color at this percent of its brightness

#define WND_EDITBORDER_LIGHT_CLR RGB(0xE5, 0xE5, 0xE5)
#define WND_EDITLINE_LIGHT_CLR RGB(0x8A, 0x8A, 0x8A)
#define WND_EDITLINEHOT_LIGHT_CLR RGB(0x6E, 0x6E, 0x6E)
#define WND_EDITBORDER_DARK_CLR RGB(0x3A, 0x3A, 0x3A)
#define WND_EDITLINE_DARK_CLR RGB(0x9A, 0x9A, 0x9A)
#define WND_EDITLINEHOT_DARK_CLR RGB(0xB8, 0xB8, 0xB8)

typedef struct R_THEME_CONTEXT
{
	POINT pt;

	WNDPROC wnd_proc;

	HTHEME htheme;

	HDC hdc;

	BOOLEAN is_mouseactive;
} R_THEME_CONTEXT, *PR_THEME_CONTEXT;

typedef struct UAHMENUPOPUPMETRICS
{
	ULONG rgcx[4];
	ULONG fUpdateMaxWidths : 2; // from kernel symbols, padded to full dword
} UAHMENUPOPUPMETRICS, *LPUAHMENUPOPUPMETRICS;

typedef union UAHMENUITEMMETRICS
{
	struct
	{
		ULONG cx;
		ULONG cy;
	} rgSizeBar[2];

	struct
	{
		ULONG cx;
		ULONG cy;
	} rgSizePopup[4];
} UAHMENUITEMMETRICS, *LPUAHMENUITEMMETRICS;

// menu items are always referred to by iPosition here
typedef struct UAHMENUITEM
{
	LONG iPosition; // 0-based position of menu item in menubar
	UAHMENUITEMMETRICS umim;
	UAHMENUPOPUPMETRICS umpm;
} UAHMENUITEM, *LPUAHMENUITEM;

typedef struct UAHMENU
{
	HMENU hmenu;
	HDC hdc;
	ULONG dwFlags;
} UAHMENU, *LPUAHMENU;

// the DRAWITEMSTRUCT contains the states of the menu items, as well as
// the position index of the item in the menu, which is duplicated in
// the UAHMENUITEM's iPosition as well
typedef struct UAHDRAWMENUITEM
{
	DRAWITEMSTRUCT dis;
	UAHMENU um;
	UAHMENUITEM umi;
} UAHDRAWMENUITEM, *LPUAHDRAWMENUITEM;

#define WM_UAHDRAWMENU 0x0091 // lParam is UAHMENU
#define WM_UAHDRAWMENUITEM 0x0092 // lParam is UAHDRAWMENUITEM

#define HRGN_FULL ((HRGN)1) // passed by WM_NCPAINT even though it's completely undocumented (wj32)

#define DCX_USESTYLE 0x00010000
#define DCX_NODELETERGN 0x00040000

EXTERN_C_START

VOID theme_cleanup (
	_In_ HWND hwnd,
	_In_ PR_THEME_CONTEXT context
);

BOOL CALLBACK theme_enumchildwindows (
	_In_ HWND hwnd,
	_In_ LPARAM context
);

VOID theme_initialize (
	_In_ HWND hwnd,
	_In_ BOOLEAN is_enable
);

VOID theme_initializecontext (
	_In_ HWND hwnd,
	_In_opt_ LPCWSTR class_list,
	_In_ WNDPROC subclass_proc,
	_In_ BOOLEAN is_enable
);

#define R_TABSTYLE_PLAIN 0 // not selectable: other tab controls only
#define R_TABSTYLE_SEPARATE 2
#define R_TABSTYLE_GROUPED 3
#define R_TABSTYLE_ICONSIZE 20 // logical pixels
#define R_TABSTYLE_RADIUS 4 // logical pixels
#define R_TABSTYLE_BLOCKRADIUS 6 // logical pixels
#define R_TABSTYLE_FACEHEIGHT 24 // a face of the options navigation, logical pixels
// tabs (without icons) and toolbar buttons share this height: the toolbar icon (PR_SIZE_ITEMHEIGHT)
// with 6 px above and below, logical pixels
#define R_TABSTYLE_MAINFACEHEIGHT 32
#define R_TABSTYLE_DROPDOWNWIDTH 8 // the arrow of a toolbar button with a menu, logical pixels
// the arrow strip at the right edge of a split button's face; a button with a menu is an icon button
// plus this strip wide, logical pixels
#define R_TABSTYLE_SPLITWIDTH 16
#define R_TABSTYLE_DROPDOWNGAP 4 // the lock: between its icon and its arrow, logical pixels

#define R_TABSTYLE_TABGAP 4 // logical pixels
#define R_TABSTYLE_GROUPGAP 16
#define R_TABSTYLE_BARWIDTH 24 // logical pixels
#define R_TABSTYLE_BARHEIGHT 3
#define R_TABSTYLE_NAVICONSIZE 16 // logical pixels
// the group headings of the main window's tabs, logical pixels
#define R_TABSTYLE_HEADINGTOP 3
#define R_TABSTYLE_HEADINGBELOW 2 // between its text and the line under it ("grouped"), and below that line
#define R_TABSTYLE_HEADINGINSET 8 // the line under it ("grouped"): in from the edges of the block
#define R_TABSTYLE_HEADINGGAP 6 // between its text and the lines beside it ("separate")
#define R_TABSTYLE_HEADINGLINEMIN 12

// percent of COLOR_BTNSHADOW mixed into COLOR_BTNFACE (theme_getlightshade)
#define R_THEME_LIGHT_TABFACE 8
#define R_THEME_LIGHT_HOT 32
#define R_THEME_LIGHT_CHECKED 42
#define R_THEME_LIGHT_PRESSED 52

COLORREF theme_getlightshade (
	_In_ LONG percent
);

COLORREF theme_getoptionsnavcolor (
	_In_ BOOLEAN is_dark
);

COLORREF theme_getoptionsnavlinecolor (
	_In_ BOOLEAN is_dark,
	_In_ BOOLEAN is_highcontrast
);

LONG theme_getoptionsnavroom (
	_In_ HWND htree
);

LRESULT theme_drawoptionsnav (
	_In_ LPNMTVCUSTOMDRAW draw_info
);

typedef HICON (CALLBACK *PR_TABICON_CALLBACK) (
	_In_ HWND htab,
	_In_ INT item_id
);

typedef LPCWSTR (CALLBACK *PR_TABTEXT_CALLBACK) (
	_In_ HWND htab,
	_In_ INT item_id
);

// text_callback gives the caption to paint when the control's own one carries characters that only
// widen the tab; NULL from it paints the control's caption
VOID theme_settabstyle (
	_In_ HWND htab,
	_In_ BOOLEAN is_twoline,
	_In_opt_ PR_TABICON_CALLBACK icon_callback,
	_In_opt_ PR_TABTEXT_CALLBACK text_callback
);

BOOLEAN theme_istabside (
	_In_ HWND htab
);

// device pixels; 0 for a control other than the main window's strip
LONG theme_gettabsidewidth (
	_In_ HWND htab
);

// width in physical pixels; TRUE when it changed
BOOLEAN theme_settabsideminwidth (
	_In_ LONG width
);

// client pixels of htab; FALSE for a spacer or without a sidebar
BOOLEAN theme_gettabsiderect (
	_In_ HWND htab,
	_In_ INT tab_id,
	_Out_ LPRECT rect
);

INT theme_hittabside (
	_In_ HWND htab,
	_In_ POINT pt
);

VOID theme_drawtabside (
	_In_ HWND hwnd,
	_In_ HDC hdc,
	_In_ LPCRECT client_rect,
	_In_ LPPOINT pt,
	_In_ BOOLEAN is_dark
);

// heading_callback names the group of a tab (NULL: none); heading_height in physical pixels, 0 for
// no headings
VOID theme_settabheading (
	_In_ HWND htab,
	_In_opt_ PR_TABTEXT_CALLBACK heading_callback,
	_In_ LONG heading_height
);

// physical pixels
LONG theme_gettabheadingheight (
	_In_ HWND htab
);

// physical pixels; 0 without text
LONG theme_gettabheadingwidth (
	_In_ HWND htab,
	_In_opt_ LPCWSTR text
);

BOOLEAN theme_istabheadingpoint (
	_In_ HWND htab,
	_In_ INT tab_id,
	_In_ LONG y
);

INT_PTR theme_gettabbreak (
	_In_ LPCWSTR text,
	_In_ ULONG_PTR length
);

// logical pixels; style and is_bar do not change it
LONG theme_gettabfaceheight (
	_In_ INT style,
	_In_ BOOLEAN is_bar
);

// "grouped" and the bar until the main window sets its strip (theme_settabstyle)
INT theme_gettabshape ();

BOOLEAN theme_istabbar ();

BOOLEAN theme_isaccentenabled ();

// FALSE in high contrast or without GDI+: the caller draws the glyph of Windows
BOOLEAN theme_drawcheckglyph_ex (
	_In_ HDC hdc,
	_In_ LPCRECT rect,
	_In_ INT part_id,
	_In_ INT state_id,
	_In_ BOOLEAN is_dark,
	_In_ LONG dpi_value,
	_In_ COLORREF accent_clr
);

// a button with command id 0 is the gap between two groups and is not drawn; htoolbar NULL: no
// toolbar of this kind
VOID theme_settoolbarstyle (
	_In_opt_ HWND htoolbar,
	_In_ UINT switch_id,
	_In_ BOOLEAN is_switchon
);

// the control knows one plain button: the owner opens the menu on the arrow part
// (theme_istoolbarsplitpoint) and passes is_menuopen while it is open
VOID theme_settoolbarsplit (
	_In_ UINT command_id,
	_In_ BOOLEAN is_menuopen
);

BOOLEAN theme_istoolbarsplitpoint (
	_In_ HWND htoolbar,
	_In_ INT index,
	_In_ LONG x
);

// Return horizontal face bounds and vertical item bounds in toolbar client coordinates.
// A grouped button face can be narrower than its item.
BOOLEAN theme_gettoolbarface (
	_In_ HWND htoolbar,
	_In_ INT command_id,
	_Out_ PRECT face_rect
);

typedef struct _R_THEME_DIALOGCOLORS
{
	COLORREF bg;
	COLORREF card;
	COLORREF border;
	COLORREF text;
	COLORREF gray;
} R_THEME_DIALOGCOLORS, *PR_THEME_DIALOGCOLORS;

VOID theme_getdialogcolors (
	_Out_ PR_THEME_DIALOGCOLORS colors
);

VOID theme_drawcard (
	_In_ HDC hdc,
	_In_ LPCRECT rect,
	_In_ LONG dpi_value
);

// values of the window property r_textstyle
#define R_TEXTSTYLE_CARD 1
#define R_TEXTSTYLE_CARDGRAY 2
#define R_TEXTSTYLE_GRAY 3
#define R_TEXTSTYLE_HINT 4
#define R_TEXTSTYLE_TEXT 5

// values of the window property r_link
#define R_LINK_ONBACKGROUND 2
#define R_LINK_ONHINT 3

// values of the window property r_tint
#define R_TINT_ALLOW 1
#define R_TINT_BLOCK 2
#define R_TINT_CAUTION 3

#define R_MENUBUTTON_ARROW 16 // logical pixels

VOID theme_setmenubutton (
	_In_ HWND hctrl,
	_In_ LONG dpi_value
);

VOID theme_gethintcolors (
	_Out_ LPCOLORREF fill_clr,
	_Out_ LPCOLORREF border_clr,
	_Out_ LPCOLORREF text_clr
);

COLORREF theme_getstatetextcolor ();

// the color of every link outside high contrast, whatever the accent color
COLORREF theme_getlinkcolor (
	_In_ BOOLEAN is_dark
);

// value of the window property r_tabnav
#define R_TABNAV_TOP 1

VOID theme_settabnav (
	_In_ HWND htab
);

// values of the window property r_segment
#define R_SEGMENT_NEUTRAL 1
#define R_SEGMENT_BLOCK 2
#define R_SEGMENT_ALLOW 3
#define R_SEGMENT_FIRST 0x100
#define R_SEGMENT_LAST 0x200
#define R_SEGMENT_ALIGNRIGHT 0x400 // set on the first part only (ctrl_fitsegments)
#define R_SEGMENT_ICONONLY 0x800 // the caption stays for the tooltip and screen readers

BOOLEAN theme_gettabnavblock (
	_In_ HWND htab,
	_Out_ PRECT rect
);

// logical pixels
#define R_SEGMENT_RAILRADIUS 9
#define R_SEGMENT_FACERADIUS 6
#define R_SEGMENT_RAILPADDING 3
#define R_SEGMENT_TEXTPADDING 10
#define R_SEGMENT_ICONSIZE 16
#define R_SEGMENT_ICONGAP 5
#define R_SEGMENT_ICONPADDING 12 // R_SEGMENT_ICONONLY: left and right of the icon

// values of the window property r_segment_glyph
#define R_SEGMENT_GLYPH_MONITOR 1
#define R_SEGMENT_GLYPH_SUN 2
#define R_SEGMENT_GLYPH_MOON 3
#define R_SEGMENT_GLYPH_SCREENCENTER 4
#define R_SEGMENT_GLYPH_SCREENTRAY 5
#define R_SEGMENT_GLYPH_SCREENFREE 6
#define R_SEGMENT_GLYPH_VIEWDETAILED 7
#define R_SEGMENT_GLYPH_VIEWCOMPACT 8

// device pixels, measured semibold
LONG theme_getsegmentwidth (
	_In_ HWND hwnd
);

// device pixels
LONG theme_getstatusbarspacing (
	_In_ LONG dpi_value
);


// device pixels, measured semibold
LONG theme_gettoolbarswitchwidth (
	_In_ HWND htoolbar,
	_In_ LPCWSTR text
);

// device pixels; the search box takes the same rows
VOID theme_gettoolbarfacerows (
	_In_ LPCRECT item_rect,
	_In_ LONG dpi_value,
	_Out_ PLONG top,
	_Out_ PLONG bottom
);

// device pixels; is_dropdown adds the arrow strip (R_TABSTYLE_SPLITWIDTH)
LONG theme_gettoolbarbuttonwidth (
	_In_ HWND htoolbar,
	_In_ BOOLEAN is_dropdown
);

#define R_GROUPSTYLE_CARD 0
#define R_GROUPSTYLE_LINE 1

VOID theme_drawtabstrip (
	_In_ HWND hwnd,
	_In_ HDC hdc,
	_In_ LPCRECT client_rect,
	_In_ LPPOINT pt,
	_In_ BOOLEAN is_dark
);


VOID theme_setwindowframe (
	_In_ HWND hwnd,
	_In_ BOOLEAN is_enable
);

LRESULT CALLBACK theme_combobox_subclassproc (
	_In_ HWND hwnd,
	_In_ UINT msg,
	_In_ WPARAM wparam,
	_In_ LPARAM lparam
);

LRESULT CALLBACK theme_drawbutton (
	_In_ LPNMCUSTOMDRAW draw_info,
	_In_ LONG_PTR style
);

LRESULT CALLBACK theme_drawcheckbox (
	_In_ LPNMCUSTOMDRAW draw_info,
	_In_ LONG_PTR style,
	_In_ BOOLEAN is_dark
);

LONG theme_getchecktextoffset (
	_In_ HWND hwnd
);

LONG theme_getgroupheadingleft (
	_In_ HWND hwnd
);

COLORREF theme_geteditfocuscolor ();

LRESULT CALLBACK theme_edit_subclassproc (
	_In_ HWND hwnd,
	_In_ UINT msg,
	_In_ WPARAM wparam,
	_In_ LPARAM lparam
);

LRESULT CALLBACK theme_groupbox_subclassproc (
	_In_ HWND hwnd,
	_In_ UINT msg,
	_In_ WPARAM wparam,
	_In_ LPARAM lparam
);

LRESULT CALLBACK theme_header_subclassproc (
	_In_ HWND hwnd,
	_In_ UINT msg,
	_In_ WPARAM wparam,
	_In_ LPARAM lparam
);

LRESULT CALLBACK theme_rebar_subclassproc (
	_In_ HWND hwnd,
	_In_ UINT msg,
	_In_ WPARAM wparam,
	_In_ LPARAM lparam
);

LRESULT CALLBACK theme_statusbar_subclassproc (
	_In_ HWND hwnd,
	_In_ UINT msg,
	_In_ WPARAM wparam,
	_In_ LPARAM lparam
);

LRESULT CALLBACK theme_tabcontrol_subclassproc (
	_In_ HWND hwnd,
	_In_ UINT msg,
	_In_ WPARAM wparam,
	_In_ LPARAM lparam
);

LRESULT CALLBACK theme_subclassproc (
	_In_ HWND hwnd,
	_In_ UINT msg,
	_In_ WPARAM wparam,
	_In_ LPARAM lparam
);

LRESULT CALLBACK theme_optionsnav_subclassproc (
	_In_ HWND hwnd,
	_In_ UINT msg,
	_In_ WPARAM wparam,
	_In_ LPARAM lparam,
	_In_ UINT_PTR subclass_id,
	_In_ DWORD_PTR ref_data
);

// TaskDialogIndirect; in the dark theme the own dark dialog of theme_taskdialog.c
_Success_ (SUCCEEDED (return))
HRESULT taskdialog_show (
	_In_ const LPTASKDIALOGCONFIG task_dialog,
	_Out_opt_ PINT button_ptr,
	_Out_opt_ PBOOL is_flagchecked_ptr
);

// the color of the main instruction: the accent, or the green (on) or red (off) of the protection
// switch
typedef enum _TASKDIALOG_TONE
{
	TASKDIALOG_TONE_ACCENT,
	TASKDIALOG_TONE_ON,
	TASKDIALOG_TONE_OFF,
} TASKDIALOG_TONE;

// progress_text needs TDF_SHOW_PROGRESS_BAR; change it with taskdialog_setprogresstext
typedef struct _TASKDIALOG_NOTES
{
	LPCWSTR content;
	TASKDIALOG_TONE tone;
	LPCWSTR progress_text;
	BOOLEAN is_own_window; // the own dialog even where nothing else asks for it
} TASKDIALOG_NOTES, *PTASKDIALOG_NOTES;

// the own dialog in every theme; the TaskDialog of Windows only for a part the own one does not
// rebuild, after taskdialog_usesystem or when its window cannot be made, and there the line below
// the content joins the content
_Success_ (SUCCEEDED (return))
HRESULT taskdialog_show_ex (
	_In_ const LPTASKDIALOGCONFIG task_dialog,
	_In_opt_ const TASKDIALOG_NOTES* notes,
	_Out_opt_ PINT button_ptr,
	_Out_opt_ PINT radio_button_ptr,
	_Out_opt_ PBOOL is_flagchecked_ptr
);

// from now on only the TaskDialog of Windows
VOID taskdialog_usesystem ();

// cxWidth in dialog units; 0 when it cannot be measured, for command links and after
// taskdialog_usesystem
UINT taskdialog_fitwidth (
	_In_ const TASKDIALOGCONFIG* config
);

UINT taskdialog_fitwidth_ex (
	_In_ const TASKDIALOGCONFIG* config,
	_In_opt_ const TASKDIALOG_NOTES* notes
);

// FALSE for any dialog without TASKDIALOG_NOTES.progress_text, the TaskDialog of Windows
// included
BOOLEAN taskdialog_setprogresstext (
	_In_ HWND hwnd,
	_In_ LPCWSTR text
);

EXTERN_C_END
