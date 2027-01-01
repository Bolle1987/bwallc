// Copyright (c) 2027 Bolle - https://github.com/Bolle1987

#include "lib/routine.h"
#include "ui/userrules.h"
#include "res/resource.h"
#include "core/config_keys.h"
#include "core/model.h"
#include "core/state.h"
#include "ui/editor/autoruleui.h"
#include "ui/listview.h"
#include "ui/menus.h"
#include "ui/search.h"
#include "ui/tabs.h"
#include "ui/toolbar.h"

#define USERRULES_BAR_CLASS L"BwallUserRulesBar" // the title rows and the bar between the lists
#define USERRULES_TITLE_HEIGHT 26 // logical pixels
#define USERRULES_SPLITTER_HEIGHT 7
#define USERRULES_LIST_MIN 48 // the least height of a list while both are shown
#define USERRULES_ICON_SIZE 16
#define USERRULES_SPLIT_DEFAULT 500 // per mille

// the kinds of custom rules, the index of the arrays below
#define USERRULES_KIND_ADDRESS 0
#define USERRULES_KIND_PATH 1

static CONST INT s_userrules_lists[2] = {IDC_RULES_CUSTOM, IDC_AUTORULES};
static CONST INT s_userrules_titles[2] = {IDC_USERRULES_TITLE_ADDRESS, IDC_USERRULES_TITLE_PATH};
static CONST INT s_userrules_pngs[2] = {IDP_USERRULES_ADDRESS, IDP_USERRULES_PATH};

// ui thread only
static HICON s_userrules_icons[2] = {0};
static LONG s_userrules_iconsize = 0;
static BOOLEAN s_userrules_isshrunk[2] = {0}; // "Separate": the list of a kind shows only its title row
static LONG s_userrules_listtop = 0; // "Separate": where the upper list starts, main window pixels
static LONG s_userrules_listarea = 0; // and the height both lists share
static LONG s_userrules_dragsplit = -1; // while the bar is dragged: the share of the upper list, per mille
static LONG s_userrules_grab = 0; // where the bar was taken, from its top

INT userrules_getview ()
{
	return r_calc_clamp (r_config_getlong (CFG_USERRULES_VIEW, USERRULES_VIEW_COMBINED, NULL), USERRULES_VIEW_COMBINED, USERRULES_VIEW_STATUS);
}

BOOLEAN userrules_ispathfirst ()
{
	return !r_config_getboolean (CFG_USERRULES_ADDRESS_FIRST, FALSE, NULL);
}

BOOLEAN userrules_islistview (
	_In_ INT listview_id
)
{
	return (listview_id == IDC_RULES_CUSTOM || listview_id == IDC_AUTORULES);
}

INT userrules_getotherlist (
	_In_ INT listview_id
)
{
	return (listview_id == IDC_AUTORULES) ? IDC_RULES_CUSTOM : IDC_AUTORULES;
}

BOOLEAN userrules_ispathrow (
	_In_ ULONG_PTR id_code
)
{
	return (id_code & USERRULES_PATHROW) != 0;
}

INT userrules_getpathlist ()
{
	return (userrules_getview () == USERRULES_VIEW_SEPARATE) ? IDC_AUTORULES : IDC_RULES_CUSTOM;
}

BOOLEAN userrules_isshownwith (
	_In_ INT listview_id,
	_In_ INT current_id
)
{
	if (listview_id == current_id)
		return TRUE;

	return userrules_getview () == USERRULES_VIEW_SEPARATE && userrules_islistview (listview_id) && userrules_islistview (current_id);
}

INT userrules_getgroup (
	_In_ BOOLEAN is_path,
	_In_ BOOLEAN is_enabled
)
{
	if (userrules_getview () == USERRULES_VIEW_COMBINED)
		return (is_path == userrules_ispathfirst ()) ? USERRULES_GROUP_TOP : USERRULES_GROUP_BOTTOM;

	// group 1 ("for chosen apps") stays empty: a path rule has no chosen apps
	return is_enabled ? 0 : 2;
}

static LPWSTR userrules_getkindname (
	_In_ INT kind
)
{
	return r_locale_getstring ((kind == USERRULES_KIND_PATH) ? IDS_USERRULES_PATH : IDS_USERRULES_ADDRESS);
}

static INT userrules_gettopkind ()
{
	return userrules_ispathfirst () ? USERRULES_KIND_PATH : USERRULES_KIND_ADDRESS;
}

VOID userrules_getviewname (
	_In_ INT view,
	_Out_writes_ (buffer_size) LPWSTR buffer,
	_In_ ULONG_PTR buffer_size
)
{
	INT top_kind;

	if (view == USERRULES_VIEW_STATUS)
	{
		r_str_copy (buffer, buffer_size, r_locale_getstring (IDS_USERRULES_VIEW_STATUS));

		return;
	}

	top_kind = userrules_gettopkind ();

	r_str_printf (buffer, buffer_size, L"%s: %s / %s", r_locale_getstring ((view == USERRULES_VIEW_SEPARATE) ? IDS_USERRULES_VIEW_SEPARATE : IDS_USERRULES_VIEW_COMBINED), userrules_getkindname (top_kind), userrules_getkindname (!top_kind));
}

_Ret_maybenull_
static PITEM_TAB_CONTEXT userrules_gettabcontext (
	_In_ HWND hwnd,
	_Out_opt_ PBOOLEAN is_current
)
{
	INT tab_id;

	tab_id = tabs_findbylistview (hwnd, IDC_RULES_CUSTOM);

	if (is_current)
		*is_current = (tab_id != INT_ERROR && r_tab_getcurrentitem (hwnd, IDC_TAB) == tab_id);

	if (tab_id == INT_ERROR)
		return NULL;

	return listview_getcontext (hwnd, tab_id);
}

static VOID userrules_countrows (
	_In_ HWND hwnd,
	_In_ INT listview_id,
	_Out_opt_ PINT total_count,
	_Out_opt_ PINT checked_count,
	_Out_opt_ PINT shown_count
)
{
	INT item_count;
	INT checked = 0;
	INT shown = 0;

	item_count = r_listview_getitemcount (hwnd, listview_id);

	for (INT i = 0; i < item_count; i++)
	{
		if (checked_count && r_listview_isitemchecked (hwnd, listview_id, i))
			checked += 1;

		if (shown_count && !listview_isitemhidden (r_listview_getitemlparam (hwnd, listview_id, i)))
			shown += 1;
	}

	if (total_count)
		*total_count = item_count;

	if (checked_count)
		*checked_count = checked;

	if (shown_count)
		*shown_count = shown;
}

static VOID userrules_getshrunk (
	_In_ HWND hwnd,
	_Out_writes_ (2) PBOOLEAN is_shrunk
)
{
	INT shown[2] = {0};

	for (ULONG_PTR i = 0; i < RTL_NUMBER_OF (s_userrules_lists); i++)
		userrules_countrows (hwnd, s_userrules_lists[i], NULL, NULL, &shown[i]);

	is_shrunk[USERRULES_KIND_ADDRESS] = (!shown[USERRULES_KIND_ADDRESS] && shown[USERRULES_KIND_PATH]);
	is_shrunk[USERRULES_KIND_PATH] = (!shown[USERRULES_KIND_PATH] && shown[USERRULES_KIND_ADDRESS]);
}

static LONG userrules_getsplit ()
{
	if (s_userrules_dragsplit >= 0)
		return s_userrules_dragsplit;

	return r_calc_clamp (r_config_getlong (CFG_USERRULES_SPLIT, USERRULES_SPLIT_DEFAULT, NULL), 0, 1000);
}

static VOID userrules_destroyicons ()
{
	for (ULONG_PTR i = 0; i < RTL_NUMBER_OF (s_userrules_icons); i++)
	{
		if (s_userrules_icons[i])
		{
			DestroyIcon (s_userrules_icons[i]);
			s_userrules_icons[i] = NULL;
		}
	}

	s_userrules_iconsize = 0;
}

static VOID userrules_loadicons (
	_In_ LONG dpi_value
)
{
	HBITMAP hbitmap;
	LONG icon_size;

	icon_size = r_dc_getdpi (USERRULES_ICON_SIZE, dpi_value);

	if (icon_size == s_userrules_iconsize)
		return;

	userrules_destroyicons ();

	for (ULONG_PTR i = 0; i < RTL_NUMBER_OF (s_userrules_pngs); i++)
	{
		hbitmap = NULL;

		if (NT_SUCCESS (r_res_loadimage (r_sys_getimagebase (), L"PNG", MAKEINTRESOURCE (s_userrules_pngs[i]), &GUID_ContainerFormatPng, icon_size, icon_size, &hbitmap)) && hbitmap)
		{
			s_userrules_icons[i] = r_dc_bitmaptoicon (hbitmap, icon_size, icon_size);

			DeleteObject (hbitmap);
		}
	}

	s_userrules_iconsize = icon_size;
}

static VOID userrules_gettitle (
	_In_ HWND hwnd,
	_In_ INT kind,
	_Out_writes_ (buffer_size) LPWSTR buffer,
	_In_ ULONG_PTR buffer_size
)
{
	INT total_count;
	INT checked_count;

	userrules_countrows (hwnd, s_userrules_lists[kind], &total_count, &checked_count, NULL);

	r_str_printf (buffer, buffer_size, L"%s (%d/%d)", userrules_getkindname (kind), checked_count, total_count);
}

VOID userrules_addmenu (
	_In_ HMENU hmenu
)
{
	WCHAR buffer[0x100];

	if (GetMenuItemCount (hmenu) > 0)
		r_menu_addseparator (hmenu);

	r_menu_additem (hmenu, IDM_USERRULES_MOVE, r_locale_getstring (IDS_USERRULES_SWAP));

	r_menu_enableitem (hmenu, IDM_USERRULES_MOVE, FALSE, userrules_getview () != USERRULES_VIEW_STATUS);
	r_menu_addseparator (hmenu);

	for (INT i = 0; i < USERRULES_VIEW_COUNT; i++)
	{
		userrules_getviewname (i, buffer, RTL_NUMBER_OF (buffer));

		r_menu_additem (hmenu, IDM_USERRULES_VIEW_COMBINED + i, buffer);
	}

	r_menu_checkitem (hmenu, IDM_USERRULES_VIEW_COMBINED, IDM_USERRULES_VIEW_STATUS, MF_BYCOMMAND, IDM_USERRULES_VIEW_COMBINED + userrules_getview ());
}

VOID userrules_checkmenu (
	_In_ HMENU hmenu
)
{
	WCHAR buffer[0x100];

	r_menu_setitemtext (hmenu, IDM_USERRULES_MOVE, FALSE, r_locale_getstring (IDS_USERRULES_SWAP));

	r_menu_enableitem (hmenu, IDM_USERRULES_MOVE, FALSE, userrules_getview () != USERRULES_VIEW_STATUS);

	for (INT i = 0; i < USERRULES_VIEW_COUNT; i++)
	{
		userrules_getviewname (i, buffer, RTL_NUMBER_OF (buffer));

		r_menu_setitemtext (hmenu, IDM_USERRULES_VIEW_COMBINED + i, FALSE, buffer);
	}

	r_menu_checkitem (hmenu, IDM_USERRULES_VIEW_COMBINED, IDM_USERRULES_VIEW_STATUS, MF_BYCOMMAND, IDM_USERRULES_VIEW_COMBINED + userrules_getview ());
}

static VOID userrules_showmenu (
	_In_ HWND hwnd,
	_In_ HWND howner,
	_In_ PPOINT point
)
{
	HMENU hmenu;
	INT command_id;

	hmenu = CreatePopupMenu ();

	if (!hmenu)
		return;

	userrules_addmenu (hmenu);

	is_contextmenu_tracking = TRUE;

	command_id = r_menu_popup (hmenu, howner, point, FALSE);

	is_contextmenu_tracking = FALSE;

	DestroyMenu (hmenu);

	if (command_id)
		r_ctrl_sendcommand (hwnd, command_id, 0);
}

static VOID userrules_drawtitle (
	_In_ HWND hbar,
	_In_ HDC hdc,
	_In_ LPCRECT rect,
	_In_ INT kind
)
{
	WCHAR count_text[64];
	R_STRINGREF text_sr;
	LOGFONTW logfont = {0};
	PITEM_TAB_CONTEXT tab_context;
	RECT text_rect;
	RECT mark_rect;
	SIZE size = {0};
	HGDIOBJ hold_font = NULL;
	HFONT hfont;
	HFONT hfont_bold = NULL;
	HWND hwnd;
	COLORREF text_clr;
	COLORREF grey_clr;
	LONG dpi_value;
	LONG x;
	INT total_count;
	INT checked_count;
	BOOLEAN is_dark;
	BOOLEAN is_highcontrast;

	hwnd = GetParent (hbar);

	dpi_value = r_dc_getwindowdpi (hbar);
	is_dark = r_theme_isenabled ();
	is_highcontrast = r_theme_ishighcontrast ();

	text_clr = is_dark ? WND_TEXT_CLR : GetSysColor (COLOR_WINDOWTEXT);
	grey_clr = is_dark ? RGB (0xA0, 0xA0, 0xA0) : GetSysColor (COLOR_GRAYTEXT);

	tab_context = userrules_gettabcontext (hwnd, NULL);

	if (tab_context && tab_context->listview_id == s_userrules_lists[kind])
	{
		SetRect (&mark_rect, rect->left, rect->top + r_dc_getdpi (5, dpi_value), rect->left + r_dc_getdpi (3, dpi_value), rect->bottom - r_dc_getdpi (5, dpi_value));

		r_dc_fillrect (hdc, &mark_rect, is_highcontrast ? GetSysColor (COLOR_HIGHLIGHT) : WND_ACCENT_CLR);
	}

	x = rect->left + r_dc_getdpi (8, dpi_value);

	if (s_userrules_icons[kind])
	{
		DrawIconEx (hdc, x, rect->top + (r_calc_rectheight (rect) - s_userrules_iconsize) / 2, s_userrules_icons[kind], s_userrules_iconsize, s_userrules_iconsize, 0, NULL, DI_NORMAL);

		x += s_userrules_iconsize + r_dc_getdpi (6, dpi_value);
	}

	hfont = (HFONT)SendMessageW (GetDlgItem (hwnd, s_userrules_lists[kind]), WM_GETFONT, 0, 0);

	if (hfont && GetObjectW (hfont, sizeof (logfont), &logfont))
	{
		logfont.lfWeight = FW_BOLD;

		hfont_bold = r_dc_getcachedfont (&logfont);
	}

	if (hfont_bold || hfont)
		hold_font = SelectObject (hdc, hfont_bold ? hfont_bold : hfont);

	SetBkMode (hdc, TRANSPARENT);

	r_obj_initializestringref (&text_sr, userrules_getkindname (kind));

	GetTextExtentPoint32W (hdc, text_sr.buffer, (INT)(text_sr.length / sizeof (WCHAR)), &size);

	SetRect (&text_rect, x, rect->top, rect->right, rect->bottom);

	r_dc_drawtext (NULL, hdc, &text_sr, &text_rect, 0, 0, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS, text_clr);

	if (hfont)
		SelectObject (hdc, hfont);

	userrules_countrows (hwnd, s_userrules_lists[kind], &total_count, &checked_count, NULL);

	r_str_printf (count_text, RTL_NUMBER_OF (count_text), L" (%d/%d)", checked_count, total_count);

	r_obj_initializestringref (&text_sr, count_text);

	text_rect.left = x + size.cx;

	if (text_rect.left < text_rect.right)
		r_dc_drawtext (NULL, hdc, &text_sr, &text_rect, 0, 0, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS, grey_clr);

	if (hold_font)
		SelectObject (hdc, hold_font);
}

static VOID userrules_drawsplitter (
	_In_ HWND hbar,
	_In_ HDC hdc,
	_In_ LPCRECT rect,
	_In_ COLORREF bg_clr
)
{
	RECT line_rect;
	RECT grip_rect;
	COLORREF text_clr;
	LONG dpi_value;
	LONG middle;

	dpi_value = r_dc_getwindowdpi (hbar);

	text_clr = r_theme_isenabled () ? WND_TEXT_CLR : GetSysColor (COLOR_WINDOWTEXT);

	middle = (rect->top + rect->bottom) / 2;

	SetRect (&line_rect, rect->left, middle, rect->right, middle + max (r_dc_getdpi (1, dpi_value), 1));

	r_dc_fillrect (hdc, &line_rect, r_dc_mixcolor (bg_clr, text_clr, 20));

	SetRect (&grip_rect, (rect->left + rect->right) / 2 - r_dc_getdpi (16, dpi_value), middle - r_dc_getdpi (1, dpi_value), (rect->left + rect->right) / 2 + r_dc_getdpi (16, dpi_value), middle + r_dc_getdpi (2, dpi_value));

	r_dc_fillrect (hdc, &grip_rect, r_dc_mixcolor (bg_clr, text_clr, 45));
}

static VOID userrules_drawbar (
	_In_ HWND hbar,
	_In_ HDC hdc,
	_In_ LPCRECT rect
)
{
	HWND hlistview;
	COLORREF bg_clr = CLR_NONE;
	INT ctrl_id;

	ctrl_id = GetDlgCtrlID (hbar);

	hlistview = GetDlgItem (GetParent (hbar), IDC_RULES_CUSTOM);

	if (hlistview)
		bg_clr = ListView_GetBkColor (hlistview);

	if (bg_clr == CLR_NONE)
		bg_clr = GetSysColor (COLOR_WINDOW);

	r_dc_fillrect (hdc, rect, bg_clr);

	if (ctrl_id == IDC_USERRULES_SPLITTER)
	{
		userrules_drawsplitter (hbar, hdc, rect, bg_clr);
	}
	else
	{
		userrules_drawtitle (hbar, hdc, rect, (ctrl_id == IDC_USERRULES_TITLE_PATH) ? USERRULES_KIND_PATH : USERRULES_KIND_ADDRESS);
	}
}

static LRESULT CALLBACK userrules_barproc (
	_In_ HWND hbar,
	_In_ UINT msg,
	_In_ WPARAM wparam,
	_In_ LPARAM lparam
)
{
	HWND hwnd;
	INT ctrl_id;

	ctrl_id = GetDlgCtrlID (hbar);

	switch (msg)
	{
		case WM_ERASEBKGND:
		{
			return TRUE;
		}

		case WM_PAINT:
		{
			PAINTSTRUCT ps;
			R_DC_BUFFER buffer;
			RECT rect;
			HDC hdc_buffer;
			HDC hdc;

			hdc = BeginPaint (hbar, &ps);

			if (!hdc)
				return 0;

			if (GetClientRect (hbar, &rect))
			{
				hdc_buffer = r_dc_beginbuffer (&buffer, hdc, &rect);

				userrules_drawbar (hbar, hdc_buffer ? hdc_buffer : hdc, &rect);

				r_dc_endbuffer (&buffer);
			}

			EndPaint (hbar, &ps);

			return 0;
		}

		case WM_SETCURSOR:
		{
			if (ctrl_id != IDC_USERRULES_SPLITTER)
				break;

			SetCursor (LoadCursorW (NULL, IDC_SIZENS));

			return TRUE;
		}

		case WM_LBUTTONDOWN:
		{
			hwnd = GetParent (hbar);

			if (ctrl_id == IDC_USERRULES_SPLITTER)
			{
				s_userrules_grab = GET_Y_LPARAM (lparam);
				s_userrules_dragsplit = userrules_getsplit ();

				SetCapture (hbar);
			}
			else
			{
				HWND hlistview;

				hlistview = GetDlgItem (hwnd, s_userrules_lists[(ctrl_id == IDC_USERRULES_TITLE_PATH) ? USERRULES_KIND_PATH : USERRULES_KIND_ADDRESS]);

				if (hlistview && IsWindowVisible (hlistview))
					SetFocus (hlistview);
			}

			return 0;
		}

		case WM_MOUSEMOVE:
		{
			POINT point;
			LONG top_height;

			if (ctrl_id != IDC_USERRULES_SPLITTER || GetCapture () != hbar || s_userrules_listarea <= 0)
				break;

			hwnd = GetParent (hbar);

			point.x = 0;
			point.y = GET_Y_LPARAM (lparam);

			MapWindowPoints (hbar, hwnd, &point, 1);

			top_height = point.y - s_userrules_grab - s_userrules_listtop;

			s_userrules_dragsplit = r_calc_clamp (r_calc_multipledivide (top_height, 1000, s_userrules_listarea), 0, 1000);

			userrules_layout (hwnd);

			return 0;
		}

		case WM_LBUTTONUP:
		{
			if (GetCapture () == hbar)
				ReleaseCapture ();

			return 0;
		}

		case WM_CAPTURECHANGED:
		{
			if (ctrl_id != IDC_USERRULES_SPLITTER || s_userrules_dragsplit < 0)
				break;

			r_config_setlong (CFG_USERRULES_SPLIT, s_userrules_dragsplit, NULL);

			s_userrules_dragsplit = -1;

			userrules_layout (GetParent (hbar));

			return 0;
		}

		case WM_CONTEXTMENU:
		{
			POINT point;
			RECT rect;

			if (ctrl_id == IDC_USERRULES_SPLITTER)
				return 0;

			// from the keyboard (lparam -1) below the row
			if (GET_X_LPARAM (lparam) == -1 && GET_Y_LPARAM (lparam) == -1 && GetWindowRect (hbar, &rect))
			{
				point.x = rect.left;
				point.y = rect.bottom;
			}
			else
			{
				point.x = GET_X_LPARAM (lparam);
				point.y = GET_Y_LPARAM (lparam);
			}

			userrules_showmenu (GetParent (hbar), hbar, &point);

			return 0;
		}
	}

	return DefWindowProcW (hbar, msg, wparam, lparam);
}

VOID userrules_init (
	_In_ HWND hwnd
)
{
	WNDCLASSEXW wcx = {0};
	INT ids[] = {IDC_USERRULES_TITLE_ADDRESS, IDC_USERRULES_TITLE_PATH, IDC_USERRULES_SPLITTER};

	wcx.cbSize = sizeof (wcx);
	wcx.lpfnWndProc = &userrules_barproc;
	wcx.hInstance = r_sys_getimagebase ();
	wcx.hCursor = LoadCursorW (NULL, IDC_ARROW);
	wcx.lpszClassName = USERRULES_BAR_CLASS;

	// a second main window (restart) finds the class registered
	RegisterClassExW (&wcx);

	for (ULONG_PTR i = 0; i < RTL_NUMBER_OF (ids); i++)
		CreateWindowExW (0, USERRULES_BAR_CLASS, L"", WS_CHILD, 0, 0, 0, 0, hwnd, (HMENU)(INT_PTR)ids[i], r_sys_getimagebase (), NULL);

	userrules_loadicons (r_dc_getwindowdpi (hwnd));

	userrules_update (hwnd);
}

VOID userrules_destroy (
	_In_ HWND hwnd
)
{
	UNREFERENCED_PARAMETER (hwnd);

	userrules_destroyicons ();
}

VOID userrules_layout (
	_In_ HWND hwnd
)
{
	PITEM_TAB_CONTEXT tab_context;
	RECT page_rect;
	HWND htab;
	HWND hlistview;
	HWND hctrl;
	LONG dpi_value;
	LONG title_height;
	LONG splitter_height;
	LONG list_min;
	LONG area;
	LONG heights[2];
	LONG width;
	LONG y;
	INT top_kind;
	INT kind;
	BOOLEAN is_current;
	BOOLEAN is_both;

	htab = GetDlgItem (hwnd, IDC_TAB);

	if (!htab)
		return;

	tab_context = userrules_gettabcontext (hwnd, &is_current);

	dpi_value = r_dc_getwindowdpi (hwnd);

	userrules_loadicons (dpi_value);

	if (!GetClientRect (htab, &page_rect))
		return;

	MapWindowPoints (htab, hwnd, (LPPOINT)&page_rect, 2);

	SendMessageW (htab, TCM_ADJUSTRECT, FALSE, (LPARAM)&page_rect);

	width = r_calc_rectwidth (&page_rect);

	if (userrules_getview () != USERRULES_VIEW_SEPARATE)
	{
		if (tab_context && tab_context->listview_id != IDC_RULES_CUSTOM)
			tab_context->listview_id = IDC_RULES_CUSTOM;

		for (ULONG_PTR i = 0; i < RTL_NUMBER_OF (s_userrules_titles); i++)
			ShowWindow (GetDlgItem (hwnd, s_userrules_titles[i]), SW_HIDE);

		ShowWindow (GetDlgItem (hwnd, IDC_USERRULES_SPLITTER), SW_HIDE);
		ShowWindow (GetDlgItem (hwnd, IDC_AUTORULES), SW_HIDE);

		hlistview = GetDlgItem (hwnd, IDC_RULES_CUSTOM);

		if (hlistview)
			SetWindowPos (hlistview, NULL, page_rect.left, page_rect.top, width, r_calc_rectheight (&page_rect), SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOOWNERZORDER | (is_current ? SWP_SHOWWINDOW : 0));

		RtlZeroMemory (s_userrules_isshrunk, sizeof (s_userrules_isshrunk));

		s_userrules_listarea = 0;

		return;
	}

	userrules_getshrunk (hwnd, s_userrules_isshrunk);

	top_kind = userrules_gettopkind ();

	title_height = r_dc_getdpi (USERRULES_TITLE_HEIGHT, dpi_value);
	splitter_height = r_dc_getdpi (USERRULES_SPLITTER_HEIGHT, dpi_value);

	is_both = !s_userrules_isshrunk[USERRULES_KIND_ADDRESS] && !s_userrules_isshrunk[USERRULES_KIND_PATH];

	area = max (r_calc_rectheight (&page_rect) - 2 * title_height - (is_both ? splitter_height : 0), 0);

	if (is_both)
	{
		list_min = max (r_dc_getdpi (USERRULES_LIST_MIN, dpi_value), tabs_getminlistheight (hwnd));
		list_min = min (list_min, area / 2);

		heights[top_kind] = r_calc_clamp (r_calc_multipledivide (area, userrules_getsplit (), 1000), list_min, area - list_min);
		heights[!top_kind] = area - heights[top_kind];
	}
	else
	{
		heights[top_kind] = s_userrules_isshrunk[top_kind] ? 0 : area;
		heights[!top_kind] = s_userrules_isshrunk[!top_kind] ? 0 : area;
	}

	s_userrules_listtop = page_rect.top + title_height;
	s_userrules_listarea = is_both ? area : 0;

	if (tab_context && s_userrules_isshrunk[(tab_context->listview_id == IDC_AUTORULES) ? USERRULES_KIND_PATH : USERRULES_KIND_ADDRESS])
		tab_context->listview_id = userrules_getotherlist (tab_context->listview_id);

	y = page_rect.top;

	for (INT i = 0; i < 2; i++)
	{
		kind = i ? !top_kind : top_kind;

		hctrl = GetDlgItem (hwnd, s_userrules_titles[kind]);

		if (hctrl)
		{
			SetWindowPos (hctrl, HWND_TOP, page_rect.left, y, width, title_height, SWP_NOACTIVATE | SWP_NOOWNERZORDER | (is_current ? SWP_SHOWWINDOW : SWP_HIDEWINDOW));

			InvalidateRect (hctrl, NULL, FALSE);
		}

		y += title_height;

		hlistview = GetDlgItem (hwnd, s_userrules_lists[kind]);

		if (hlistview)
		{
			if (s_userrules_isshrunk[kind] && GetFocus () == hlistview)
				SetFocus (GetDlgItem (hwnd, s_userrules_lists[!kind]));

			SetWindowPos (hlistview, NULL, page_rect.left, y, width, heights[kind], SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOOWNERZORDER | ((is_current && !s_userrules_isshrunk[kind]) ? SWP_SHOWWINDOW : SWP_HIDEWINDOW));
		}

		y += heights[kind];

		if (i == 0)
		{
			hctrl = GetDlgItem (hwnd, IDC_USERRULES_SPLITTER);

			if (hctrl)
				SetWindowPos (hctrl, HWND_TOP, page_rect.left, y, width, splitter_height, SWP_NOACTIVATE | SWP_NOOWNERZORDER | ((is_current && is_both) ? SWP_SHOWWINDOW : SWP_HIDEWINDOW));

			if (is_both)
				y += splitter_height;
		}
	}

	// Tab goes from the upper list to the lower one: the lower one right after it in the z-order
	SetWindowPos (GetDlgItem (hwnd, s_userrules_lists[!top_kind]), GetDlgItem (hwnd, s_userrules_lists[top_kind]), 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOOWNERZORDER);
}

LONG userrules_getminpageheight (
	_In_ HWND hwnd,
	_In_ LONG list_height
)
{
	LONG dpi_value;

	if (userrules_getview () != USERRULES_VIEW_SEPARATE || !userrules_gettabcontext (hwnd, NULL))
		return list_height;

	dpi_value = r_dc_getwindowdpi (hwnd);

	return 2 * r_dc_getdpi (USERRULES_TITLE_HEIGHT, dpi_value) + r_dc_getdpi (USERRULES_SPLITTER_HEIGHT, dpi_value) + 2 * list_height;
}

VOID userrules_update (
	_In_ HWND hwnd
)
{
	WCHAR buffer[0x100];
	WCHAR current[0x100];
	BOOLEAN is_shrunk[2];
	HWND hctrl;

	if (userrules_getview () != USERRULES_VIEW_SEPARATE)
		return;

	for (INT kind = 0; kind < 2; kind++)
	{
		hctrl = GetDlgItem (hwnd, s_userrules_titles[kind]);

		if (!hctrl)
			continue;

		userrules_gettitle (hwnd, kind, buffer, RTL_NUMBER_OF (buffer));

		if (!GetWindowTextW (hctrl, current, RTL_NUMBER_OF (current)) || wcscmp (current, buffer) != 0)
			SetWindowTextW (hctrl, buffer);

		InvalidateRect (hctrl, NULL, FALSE);
	}

	userrules_getshrunk (hwnd, is_shrunk);

	if (RtlCompareMemory (is_shrunk, s_userrules_isshrunk, sizeof (is_shrunk)) != sizeof (is_shrunk))
		userrules_layout (hwnd);
}

VOID userrules_refreshgroups (
	_In_ HWND hwnd
)
{
	WCHAR buffer[0x100];
	INT total_counts[2] = {0};
	INT checked_counts[2] = {0};
	INT item_count;
	INT group_id;
	INT top_kind;
	INT index;

	item_count = r_listview_getitemcount (hwnd, IDC_RULES_CUSTOM);

	for (INT i = 0; i < item_count; i++)
	{
		group_id = r_listview_getitemgroup (hwnd, IDC_RULES_CUSTOM, i);

		if (group_id == USERRULES_GROUP_TOP)
		{
			index = 0;
		}
		else if (group_id == USERRULES_GROUP_BOTTOM)
		{
			index = 1;
		}
		else
		{
			continue; // filtered out by the search
		}

		total_counts[index] += 1;

		if (r_listview_isitemchecked (hwnd, IDC_RULES_CUSTOM, i))
			checked_counts[index] += 1;
	}

	top_kind = userrules_gettopkind ();

	for (INT i = 0; i < 2; i++)
	{
		r_str_printf (buffer, RTL_NUMBER_OF (buffer), L"%s (%d/%d)", userrules_getkindname (i ? !top_kind : top_kind), checked_counts[i], total_counts[i]);

		r_listview_setgroup (hwnd, IDC_RULES_CUSTOM, i ? USERRULES_GROUP_BOTTOM : USERRULES_GROUP_TOP, buffer, 0, 0);
	}
}

static VOID userrules_apply (
	_In_ HWND hwnd
)
{
	PITEM_TAB_CONTEXT tab_context;
	HWND hlistview;
	INT item_count;
	BOOLEAN is_separate;
	BOOLEAN is_focused;

	is_separate = (userrules_getview () == USERRULES_VIEW_SEPARATE);

	tab_context = userrules_gettabcontext (hwnd, NULL);

	hlistview = GetDlgItem (hwnd, IDC_AUTORULES);

	is_focused = (hlistview && GetFocus () == hlistview);

	if (!is_separate && tab_context && tab_context->listview_id != IDC_RULES_CUSTOM)
	{
		ShowWindow (hlistview, SW_HIDE);

		tab_context->listview_id = IDC_RULES_CUSTOM;
	}

	autoruleui_refresh (hwnd, 0);

	item_count = r_listview_getitemcount (hwnd, IDC_RULES_CUSTOM);

	for (INT i = 0; i < item_count; i++)
		listview_updateitemby_id (hwnd, IDC_RULES_CUSTOM, i);

	listview_restorecolumns (hwnd, IDC_RULES_CUSTOM);

	search_applyfilter (hwnd, IDC_RULES_CUSTOM, config.search_string);

	userrules_layout (hwnd);
	userrules_update (hwnd);
	tabs_fitwindow (hwnd);

	// the list of the path rules went away with the focus
	if (is_focused && !is_separate)
		SetFocus (GetDlgItem (hwnd, IDC_RULES_CUSTOM));

	listview_updateby_id (hwnd, IDC_RULES_CUSTOM, PR_UPDATE_FORCE);

	if (is_separate)
		listview_updateby_id (hwnd, IDC_AUTORULES, PR_UPDATE_FORCE);

	toolbar_refreshstatus (hwnd);
}

VOID userrules_showtab (
	_In_ HWND hwnd
)
{
	BOOLEAN is_current;

	userrules_gettabcontext (hwnd, &is_current);

	if (!is_current)
		tabs_settabid (hwnd, IDC_RULES_CUSTOM);
}

VOID userrules_setview (
	_In_ HWND hwnd,
	_In_ INT view
)
{
	view = r_calc_clamp (view, USERRULES_VIEW_COMBINED, USERRULES_VIEW_STATUS);

	if (view == userrules_getview ())
		return;

	if (view == USERRULES_VIEW_COMBINED)
	{
		r_config_setstring (CFG_USERRULES_VIEW, NULL, NULL);
	}
	else
	{
		r_config_setlong (CFG_USERRULES_VIEW, view, NULL);
	}

	userrules_apply (hwnd);
}

VOID userrules_setpathfirst (
	_In_ HWND hwnd,
	_In_ BOOLEAN is_pathfirst
)
{
	if (is_pathfirst == userrules_ispathfirst ())
		return;

	if (is_pathfirst)
	{
		r_config_setstring (CFG_USERRULES_ADDRESS_FIRST, NULL, NULL);
	}
	else
	{
		r_config_setboolean (CFG_USERRULES_ADDRESS_FIRST, TRUE, NULL);
	}

	userrules_apply (hwnd);
}

INT userrules_settarget (
	_In_ HWND hwnd,
	_In_ INT listview_id
)
{
	PITEM_TAB_CONTEXT tab_context;

	tab_context = userrules_gettabcontext (hwnd, NULL);

	if (!tab_context)
		return listview_id;

	if (userrules_getview () != USERRULES_VIEW_SEPARATE)
		return IDC_RULES_CUSTOM;

	if (!s_userrules_isshrunk[(listview_id == IDC_AUTORULES) ? USERRULES_KIND_PATH : USERRULES_KIND_ADDRESS] && tab_context->listview_id != listview_id)
	{
		tab_context->listview_id = listview_id;

		userrules_update (hwnd);
	}

	return tab_context->listview_id;
}

static BOOLEAN userrules_isshown (
	_In_ HWND hwnd,
	_In_ INT listview_id
)
{
	HWND hlistview;

	hlistview = GetDlgItem (hwnd, listview_id);

	return hlistview && (r_wnd_getstyle (hlistview, GWL_STYLE) & WS_VISIBLE) != 0;
}

VOID userrules_onsetfocus (
	_In_ HWND hwnd,
	_In_ INT listview_id
)
{
	PITEM_TAB_CONTEXT tab_context;
	HWND hother;

	if (userrules_getview () != USERRULES_VIEW_SEPARATE || !userrules_islistview (listview_id))
		return;

	// A list shrunk to its title row is hidden, but the focus can still come back to it: the main
	// window restores it there after the options or a message box, the list takes it itself after
	// its context menu. It goes on to the list that is shown, where the commands stay.
	if (!userrules_isshown (hwnd, listview_id))
	{
		hother = GetDlgItem (hwnd, userrules_getotherlist (listview_id));

		if (hother && userrules_isshown (hwnd, userrules_getotherlist (listview_id)))
			PostMessageW (hwnd, WM_NEXTDLGCTL, (WPARAM)hother, TRUE);

		return;
	}

	tab_context = userrules_gettabcontext (hwnd, NULL);

	if (!tab_context || tab_context->listview_id == listview_id)
		return;

	tab_context->listview_id = listview_id;

	for (ULONG_PTR i = 0; i < RTL_NUMBER_OF (s_userrules_titles); i++)
		InvalidateRect (GetDlgItem (hwnd, s_userrules_titles[i]), NULL, FALSE);

	toolbar_refreshstatus (hwnd);
}

BOOLEAN userrules_onkeydown (
	_In_ HWND hwnd,
	_In_ INT listview_id,
	_In_ WORD key
)
{
	HWND hlistview;

	if (key != VK_F6 || userrules_getview () != USERRULES_VIEW_SEPARATE || !userrules_islistview (listview_id))
		return FALSE;

	hlistview = GetDlgItem (hwnd, userrules_getotherlist (listview_id));

	if (hlistview && IsWindowVisible (hlistview))
		SetFocus (hlistview);

	return TRUE;
}
