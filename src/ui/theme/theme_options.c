// theme_options.c
// bwall classic user interface, from Henry++'s routine library
//
// Copyright (c) 2012-2025 Henry++

#include "lib/routine.h"
#include "ui/options/options_frame.h"
#include "ui/tabs.h"
#include "ui/theme/theme.h"
#include "ui/theme/theme_internal.h"

// The group box draws the heading, the border of its card and the lines, never the room of its
// controls (they lie over it); the page draws the cards with its background (theme_drawgroupcards),
// so every control in a card gets the card color behind it. The controls of the pages start 16
// dialog units below the top of their group box.

typedef struct _R_THEME_GROUPLAYOUT
{
	RECT card; // not R_GROUPSTYLE_LINE; client pixels of the group box
	RECT text;
	LONG line_y; // R_GROUPSTYLE_LINE: the line beside the heading
} R_THEME_GROUPLAYOUT, *PR_THEME_GROUPLAYOUT;

BOOLEAN theme_isoptionspage (
	_In_opt_ HWND hwnd
)
{
	HWND hoptions;

	if (hwnd && GetPropW (hwnd, L"r_cardpage"))
		return TRUE;

	hoptions = options_frame_getwindow ();

	return hwnd && hoptions && hwnd != hoptions && GetParent (hwnd) == hoptions;
}

static BOOLEAN theme_isgroupbox (
	_In_ HWND hwnd
)
{
	WCHAR class_name[16];

	if (!GetClassNameW (hwnd, class_name, RTL_NUMBER_OF (class_name)) || r_str_compare (class_name, WC_BUTTON, TRUE) != 0)
		return FALSE;

	return (r_wnd_getstyle (hwnd, GWL_STYLE) & BS_TYPEMASK) == BS_GROUPBOX;
}

BOOLEAN theme_isoptionsgroupbox (
	_In_ HWND hwnd
)
{
	return theme_isoptionspage (GetParent (hwnd)) && theme_isgroupbox (hwnd);
}

static HFONT theme_getgroupfont (
	_In_ HWND hwnd
)
{
	LOGFONTW lf = {0};
	HFONT hfont;

	hfont = (HFONT)SendMessageW (hwnd, WM_GETFONT, 0, 0);

	if (!hfont)
		hfont = (HFONT)GetStockObject (DEFAULT_GUI_FONT);

	if (!GetObjectW (hfont, sizeof (lf), &lf))
		return NULL;

	lf.lfWeight = FW_SEMIBOLD;

	return r_dc_getcachedfont (&lf);
}

static LONG theme_getheadingleft (
	_In_ INT style,
	_In_ LONG dpi_value
)
{
	return (style == R_GROUPSTYLE_CARD) ? r_dc_getdpi (2, dpi_value) : 0;
}

LONG theme_getgroupheadingleft (
	_In_ HWND hwnd
)
{
	return theme_getheadingleft (tabs_groups_getstyle (), r_dc_getwindowdpi (hwnd));
}

// device pixels, client coordinates of the group box; the groups on the pages lie only 2 dialog
// units apart, so a card keeps 2 px free below
static VOID theme_getgrouplayout (
	_In_ HWND hwnd,
	_In_ INT style,
	_In_ LONG text_height,
	_In_ LONG text_width,
	_Out_ PR_THEME_GROUPLAYOUT layout
)
{
	RECT client_rect = {0};
	LONG dpi_value;
	LONG margin;
	LONG padding;
	LONG band;

	GetClientRect (hwnd, &client_rect);

	dpi_value = r_dc_getwindowdpi (hwnd);

	margin = r_dc_getdpi (2, dpi_value);
	padding = r_dc_getdpi (4, dpi_value);
	band = margin + padding + text_height + padding;

	layout->card = client_rect;
	layout->card.top += band;
	layout->card.bottom = max (client_rect.bottom - margin, layout->card.top);

	layout->text.left = theme_getheadingleft (style, dpi_value);
	layout->text.top = max (band - r_dc_getdpi (6, dpi_value) - text_height, 0);

	layout->line_y = layout->text.top + text_height / 2;

	layout->text.right = min (layout->text.left + text_width, client_rect.right - layout->text.left);
	layout->text.bottom = layout->text.top + text_height;
}

static VOID theme_measuregroup (
	_In_ HWND hwnd,
	_Out_ PR_THEME_GROUPLAYOUT layout
)
{
	TEXTMETRICW tm = {0};
	WCHAR text[256];
	SIZE size = {0};
	HGDIOBJ hold_font = NULL;
	HFONT hfont;
	HDC hdc;
	INT length;

	hdc = GetDC (hwnd);

	if (!hdc)
	{
		theme_getgrouplayout (hwnd, tabs_groups_getstyle (), 0, 0, layout);

		return;
	}

	hfont = theme_getgroupfont (hwnd);

	if (hfont)
		hold_font = SelectObject (hdc, hfont);

	GetTextMetricsW (hdc, &tm);

	length = GetWindowTextW (hwnd, text, RTL_NUMBER_OF (text));

	if (length > 0)
		GetTextExtentPoint32W (hdc, text, length, &size);

	if (hold_font)
		SelectObject (hdc, hold_font);

	ReleaseDC (hwnd, hdc);

	theme_getgrouplayout (hwnd, tabs_groups_getstyle (), tm.tmHeight, size.cx, layout);
}

// also drawn when a control asks for what lies behind it: DrawThemeParentBackground moves the
// origin of the dc to the control; GDI follows it, GDI+ is not relied upon there (the rounded
// corners are never behind a control)
VOID theme_drawgroupcards (
	_In_ HWND hpage,
	_In_ HDC hdc
)
{
	R_THEME_GROUPLAYOUT layout;
	POINT origin = {0};
	RECT rect;
	HWND hchild;
	HGDIOBJ hold_brush;
	HGDIOBJ hold_pen;
	HBRUSH hbrush;
	HPEN hpen;
	COLORREF card_clr;
	COLORREF border_clr;
	LONG radius;

	if (tabs_groups_getstyle () == R_GROUPSTYLE_LINE)
		return;

	theme_getgroupcolors (r_theme_isenabled (), &card_clr, &border_clr);

	radius = r_dc_getdpi (R_TABSTYLE_BLOCKRADIUS, r_dc_getwindowdpi (hpage));

	GetViewportOrgEx (hdc, &origin);

	for (hchild = GetWindow (hpage, GW_CHILD); hchild; hchild = GetWindow (hchild, GW_HWNDNEXT))
	{
		if (!(r_wnd_getstyle (hchild, GWL_STYLE) & WS_VISIBLE) || !theme_isgroupbox (hchild))
			continue;

		theme_measuregroup (hchild, &layout);

		rect = layout.card;

		MapWindowPoints (hchild, hpage, (PPOINT)&rect, 2);

		if (!origin.x && !origin.y)
		{
			r_dc_fillroundrect (hdc, &rect, radius, card_clr, border_clr);

			continue;
		}

		hbrush = CreateSolidBrush (card_clr);
		hpen = CreatePen (PS_SOLID, 1, border_clr);

		hold_brush = SelectObject (hdc, hbrush);
		hold_pen = SelectObject (hdc, hpen);

		RoundRect (hdc, rect.left, rect.top, rect.right, rect.bottom, 2 * radius, 2 * radius);

		SelectObject (hdc, hold_brush);
		SelectObject (hdc, hold_pen);

		DeleteObject (hbrush);
		DeleteObject (hpen);
	}
}

BOOLEAN theme_getcontrolcard (
	_In_ HWND hpage,
	_In_ HWND hctrl,
	_Out_ LPCOLORREF card_clr
)
{
	R_THEME_GROUPLAYOUT layout;
	RECT client_rect;
	RECT rect;
	POINT center;
	POINT pt;
	HWND hchild;
	COLORREF border_clr;

	*card_clr = CLR_NONE;

	if (tabs_groups_getstyle () == R_GROUPSTYLE_LINE || theme_isgroupbox (hctrl) || !GetWindowRect (hctrl, &rect))
		return FALSE;

	center.x = rect.left + (rect.right - rect.left) / 2;
	center.y = rect.top + (rect.bottom - rect.top) / 2;

	for (hchild = GetWindow (hpage, GW_CHILD); hchild; hchild = GetWindow (hchild, GW_HWNDNEXT))
	{
		if (!(r_wnd_getstyle (hchild, GWL_STYLE) & WS_VISIBLE) || !theme_isgroupbox (hchild))
			continue;

		pt = center;

		if (!ScreenToClient (hchild, &pt) || !GetClientRect (hchild, &client_rect) || !PtInRect (&client_rect, pt))
			continue;

		theme_measuregroup (hchild, &layout);

		if (!PtInRect (&layout.card, pt))
			continue;

		theme_getgroupcolors (r_theme_isenabled (), card_clr, &border_clr);

		return TRUE;
	}

	return FALSE;
}

// the brush stays owned here until the color changes
HBRUSH theme_getcardbrush (
	_In_ COLORREF clr
)
{
	static HBRUSH hbrush = NULL;
	static COLORREF brush_clr = CLR_NONE;

	if (!hbrush || brush_clr != clr)
	{
		if (hbrush)
			DeleteObject (hbrush);

		hbrush = CreateSolidBrush (clr);
		brush_clr = clr;
	}

	return hbrush;
}

static VOID theme_drawoptionsgroup (
	_In_ PPAINTSTRUCT ps,
	_In_ HWND hwnd
)
{
	R_THEME_GROUPLAYOUT layout;
	TEXTMETRICW tm = {0};
	WCHAR text[256];
	SIZE size = {0};
	RECT client_rect;
	RECT content_rect;
	RECT rect;
	HGDIOBJ hold_font = NULL;
	HFONT hfont;
	COLORREF bg_clr;
	COLORREF card_clr;
	COLORREF border_clr;
	COLORREF text_clr;
	LONG dpi_value;
	LONG line_width;
	LONG radius;
	INT length;
	BOOLEAN is_dark;
	BOOLEAN is_disabled;

	is_dark = r_theme_isenabled ();
	is_disabled = !!(r_wnd_getstyle (hwnd, GWL_STYLE) & WS_DISABLED);

	dpi_value = r_dc_getwindowdpi (hwnd);
	line_width = max (r_dc_getdpi (1, dpi_value), 1);
	radius = r_dc_getdpi (R_TABSTYLE_BLOCKRADIUS, dpi_value);

	GetClientRect (hwnd, &client_rect);

	hfont = theme_getgroupfont (hwnd);

	if (hfont)
		hold_font = SelectObject (ps->hdc, hfont);

	GetTextMetricsW (ps->hdc, &tm);

	length = GetWindowTextW (hwnd, text, RTL_NUMBER_OF (text));

	if (length > 0)
		GetTextExtentPoint32W (ps->hdc, text, length, &size);

	theme_getgrouplayout (hwnd, tabs_groups_getstyle (), tm.tmHeight, size.cx, &layout);

	bg_clr = theme_getoptionsnavcolor (is_dark); // the page background
	theme_getgroupcolors (is_dark, &card_clr, &border_clr);

	// the room of the controls stays as the page drew it, since they lie over the group box and
	// draw themselves; it keeps clear of the border and the rounded corners of the card
	if (tabs_groups_getstyle () == R_GROUPSTYLE_LINE)
	{
		content_rect = client_rect;
		content_rect.top = layout.text.bottom;
	}
	else
	{
		content_rect = layout.card;
		content_rect.left += radius;
		content_rect.right -= radius;
		content_rect.top = layout.card.top + line_width;
		content_rect.bottom -= line_width;
	}

	SaveDC (ps->hdc);

	if (content_rect.right > content_rect.left && content_rect.bottom > content_rect.top)
		ExcludeClipRect (ps->hdc, content_rect.left, content_rect.top, content_rect.right, content_rect.bottom);

	r_dc_fillrect (ps->hdc, &client_rect, bg_clr);

	if (tabs_groups_getstyle () == R_GROUPSTYLE_LINE)
	{
		rect.left = (length > 0) ? layout.text.right + r_dc_getdpi (8, dpi_value) : layout.text.left;
		rect.right = client_rect.right;
		rect.top = layout.line_y;
		rect.bottom = rect.top + line_width;

		if (rect.right > rect.left)
			r_dc_fillrect (ps->hdc, &rect, border_clr);
	}
	else
	{
		r_dc_fillroundrect (ps->hdc, &layout.card, radius, card_clr, border_clr);
	}

	if (length > 0)
	{
		if (is_dark)
		{
			text_clr = is_disabled ? WND_GRAYTEXT_CLR : WND_TEXT_CLR;
		}
		else
		{
			text_clr = GetSysColor (is_disabled ? COLOR_GRAYTEXT : COLOR_BTNTEXT);
		}

		SetBkMode (ps->hdc, TRANSPARENT);
		SetTextColor (ps->hdc, text_clr);

		rect = layout.text;

		DrawTextW (ps->hdc, text, length, &rect, DT_LEFT | DT_TOP | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
	}

	RestoreDC (ps->hdc, -1);

	if (hold_font)
		SelectObject (ps->hdc, hold_font);
}

VOID theme_drawgroupbox (
	_In_opt_ HTHEME htheme,
	_In_ PPAINTSTRUCT ps,
	_In_ HWND hwnd
)
{
	RECT rc_background;
	RECT rc_content;
	RECT rc_text;
	RECT rect;
	SIZE size = {0};
	PR_STRING string;
	LONG_PTR style;
	ULONG flags;
	INT state_id;
	BOOLEAN is_disabled;

	if (theme_isoptionsgroupbox (hwnd))
	{
		theme_drawoptionsgroup (ps, hwnd);

		return;
	}

	string = r_ctrl_getstring (hwnd, 0);

	if (!string)
		string = r_obj_referenceemptystring ();

	r_dc_fixfont (ps->hdc, hwnd, 0);

	GetClientRect (hwnd, &rect);

	rc_background = rect;
	rc_text = rect;

	r_dc_getfontwidth (ps->hdc, &string->sr, &size);

	rc_background.top += size.cy / 2;

	style = r_wnd_getstyle (hwnd, GWL_STYLE);

	is_disabled = (style & WS_DISABLED) == WS_DISABLED;

	rc_text.left += ((style & BS_CENTER) == BS_CENTER) ? ((rc_background.right - rc_background.left - size.cx) / 2) : 8;
	rc_text.bottom = rc_text.top + size.cy;
	rc_text.right = rc_text.left + size.cx + 4;

	ExcludeClipRect (ps->hdc, rc_text.left, rc_text.top, rc_text.right, rc_text.bottom);

	state_id = is_disabled ? GBS_DISABLED : GBS_NORMAL;

	if (htheme)
	{
		rc_content = rc_background;

		GetThemeBackgroundContentRect (htheme, ps->hdc, BP_GROUPBOX, state_id, &rc_background, &rc_content);

		ExcludeClipRect (ps->hdc, rc_content.left, rc_content.top, rc_content.right, rc_content.bottom);
	}

	r_dc_framerect (ps->hdc, &rc_background, WND_BACKGROUND2_CLR);

	SelectClipRgn (ps->hdc, NULL);

	flags = (((style & BS_CENTER) == BS_CENTER) ? DT_CENTER : DT_LEFT) | DT_SINGLELINE;

	if (r_ctrl_getuistate (hwnd, 0) & UISF_HIDEACCEL)
		flags |= DT_HIDEPREFIX;

	rc_text.right -= 2;
	rc_text.left += 2;

	r_dc_drawtext (htheme, ps->hdc, &string->sr, &rc_text, BP_GROUPBOX, state_id, flags, is_disabled ? WND_GRAYTEXT_CLR : WND_TEXT_CLR);

	r_obj_dereference (string);
}

LRESULT CALLBACK theme_groupbox_subclassproc (
	_In_ HWND hwnd,
	_In_ UINT msg,
	_In_ WPARAM wparam,
	_In_ LPARAM lparam
)
{
	PR_THEME_CONTEXT context;
	WNDPROC wnd_proc;

	context = r_wnd_getcontext (hwnd, 666);

	if (!context)
		return FALSE;

	wnd_proc = context->wnd_proc;

	switch (msg)
	{
		case WM_NCDESTROY:
		{
			theme_cleanup (hwnd, context);
			break;
		}

		case WM_THEMECHANGED:
		{
			if (context->htheme)
				CloseThemeData (context->htheme);

			context->htheme = r_dc_openthemedata (hwnd, VSCLASS_BUTTON, r_dc_getwindowdpi (hwnd));

			break;
		}

		case WM_ERASEBKGND:
		{
			return TRUE;
		}

		case WM_PAINT:
		{
			PAINTSTRUCT ps = {0};

			if (BeginPaint (hwnd, &ps))
			{
				theme_drawgroupbox (context->htheme, &ps, hwnd);

				EndPaint (hwnd, &ps);
			}

			return DefWindowProcW (hwnd, msg, wparam, lparam);
		}
	}

	return CallWindowProcW (wnd_proc, hwnd, msg, wparam, lparam);
}

VOID theme_getgroupcolors (
	_In_ BOOLEAN is_dark,
	_Out_ LPCOLORREF card_clr,
	_Out_ LPCOLORREF border_clr
)
{
	R_THEME_TABCOLORS colors;

	theme_gettabcolors (R_TABSTYLE_GROUPED, is_dark, FALSE, TRUE, &colors);

	*card_clr = colors.block;
	*border_clr = colors.block_border;
}

COLORREF theme_getoptionsnavcolor (
	_In_ BOOLEAN is_dark
)
{
	return is_dark ? WND_BACKGROUND_CLR : GetSysColor (COLOR_BTNFACE);
}

static INT theme_getoptionsnavstyle ()
{
	return theme_gettabshape ();
}

// device pixels
static LONG theme_getoptionsnavinset (
	_In_ INT style,
	_In_ LONG dpi_value
)
{
	return (style == R_TABSTYLE_GROUPED) ? r_dc_getdpi (4, dpi_value) : 0;
}

// device pixels, the page icon and its gap included with "Show icons in the options"
static LONG theme_getoptionsnavpadding (
	_In_ LONG dpi_value
)
{
	LONG padding;

	padding = r_dc_getdpi (PR_OPTIONS_NAV_PADDING, dpi_value);

	if (options_frame_isicons ())
		padding += r_dc_getdpi (R_TABSTYLE_NAVICONSIZE, dpi_value) + r_dc_getdpi (8, dpi_value);

	return padding;
}

// device pixels
LONG theme_getoptionsnavroom (
	_In_ HWND htree
)
{
	LONG dpi_value;
	INT style;

	dpi_value = r_dc_getwindowdpi (htree);
	style = theme_getoptionsnavstyle ();

	return theme_getoptionsnavpadding (dpi_value) + r_dc_getdpi (PR_OPTIONS_NAV_PADDING, dpi_value) + 2 * theme_getoptionsnavinset (style, dpi_value) + r_dc_getdpi (PR_OPTIONS_NAV_GAP, dpi_value) + max (r_dc_getdpi (1, dpi_value), 1);
}

// device pixels: half a standard row of the tree (an entry is two of them high, an entry with the
// gap three); 0 for every other entry
static LONG theme_getoptionsnavgap (
	_In_ HWND htree,
	_In_opt_ PR_OPTIONS_PAGE ptr_page
)
{
	if (!ptr_page || !(ptr_page->flags & R_OPTIONS_PAGE_GAPBEFORE))
		return 0;

	return (LONG)SendMessageW (htree, TVM_GETITEMHEIGHT, 0, 0);
}

static PR_OPTIONS_PAGE theme_getoptionsnavpage (
	_In_ HWND htree,
	_In_ HTREEITEM hitem
)
{
	TVITEMW item = {0};

	item.mask = TVIF_HANDLE | TVIF_PARAM;
	item.hItem = hitem;

	if (!SendMessageW (htree, TVM_GETITEMW, 0, (LPARAM)&item))
		return NULL;

	return (PR_OPTIONS_PAGE)item.lParam;
}

// The empty room above an entry (theme_getoptionsnavgap) belongs to that entry for the
// tree, but not for the user: a click there selects nothing and the pointer over it hovers nothing
static BOOLEAN theme_optionsnav_isingap (
	_In_ HWND htree,
	_In_ LPARAM lparam
)
{
	TVHITTESTINFO hit = {0};
	RECT rect;
	HTREEITEM hitem;
	LONG gap;

	hit.pt.x = GET_X_LPARAM (lparam);
	hit.pt.y = GET_Y_LPARAM (lparam);

	hitem = (HTREEITEM)SendMessageW (htree, TVM_HITTEST, 0, (LPARAM)&hit);

	if (!hitem)
		return FALSE;

	gap = theme_getoptionsnavgap (htree, theme_getoptionsnavpage (htree, hitem));

	if (!gap)
		return FALSE;

	*(HTREEITEM*)&rect = hitem;

	if (!SendMessageW (htree, TVM_GETITEMRECT, FALSE, (LPARAM)&rect))
		return FALSE;

	return hit.pt.y < rect.top + gap;
}

LRESULT CALLBACK theme_optionsnav_subclassproc (
	_In_ HWND hwnd,
	_In_ UINT msg,
	_In_ WPARAM wparam,
	_In_ LPARAM lparam,
	_In_ UINT_PTR subclass_id,
	_In_ DWORD_PTR ref_data
)
{
	switch (msg)
	{
		case WM_LBUTTONDOWN:
		case WM_LBUTTONDBLCLK:
		case WM_RBUTTONDOWN:
		case WM_RBUTTONDBLCLK:
		case WM_MBUTTONDOWN:
		case WM_MBUTTONDBLCLK:
		{
			if (theme_optionsnav_isingap (hwnd, lparam))
				return 0;

			break;
		}

		case WM_MOUSEMOVE:
		{
			// the tree clears its hovered entry on WM_MOUSELEAVE and sets it again on the next
			// move outside the gap
			if (theme_optionsnav_isingap (hwnd, lparam))
				return DefSubclassProc (hwnd, WM_MOUSELEAVE, 0, 0);

			break;
		}

		case WM_NCDESTROY:
		{
			RemoveWindowSubclass (hwnd, &theme_optionsnav_subclassproc, subclass_id);
			break;
		}
	}

	return DefSubclassProc (hwnd, msg, wparam, lparam);
}

static VOID theme_getoptionsnavgroup (
	_In_ HWND htree,
	_In_ HTREEITEM hitem,
	_Inout_ PRECT group_rect,
	_Out_ PBOOLEAN is_last
)
{
	RECT rect;
	HTREEITEM hcurrent;
	HTREEITEM hnext;
	PR_OPTIONS_PAGE ptr_page;
	BOOLEAN is_found = FALSE;
	BOOLEAN is_first = TRUE;

	*is_last = FALSE;

	hcurrent = (HTREEITEM)SendMessageW (htree, TVM_GETNEXTITEM, TVGN_ROOT, 0);

	while (hcurrent)
	{
		hnext = (HTREEITEM)SendMessageW (htree, TVM_GETNEXTITEM, TVGN_NEXT, (LPARAM)hcurrent);
		ptr_page = theme_getoptionsnavpage (htree, hcurrent);

		if (!is_first && ptr_page && (ptr_page->flags & R_OPTIONS_PAGE_GAPBEFORE))
		{
			if (is_found)
				break;

			is_first = TRUE;
		}

		*(HTREEITEM*)&rect = hcurrent;

		if (SendMessageW (htree, TVM_GETITEMRECT, FALSE, (LPARAM)&rect))
		{
			if (is_first)
				group_rect->top = rect.top + theme_getoptionsnavgap (htree, ptr_page);

			group_rect->bottom = rect.bottom;
		}

		is_first = FALSE;

		if (hcurrent == hitem)
		{
			is_found = TRUE;

			ptr_page = hnext ? theme_getoptionsnavpage (htree, hnext) : NULL;

			*is_last = !hnext || (ptr_page && (ptr_page->flags & R_OPTIONS_PAGE_GAPBEFORE));
		}

		hcurrent = hnext;
	}
}

COLORREF theme_getoptionsnavlinecolor (
	_In_ BOOLEAN is_dark,
	_In_ BOOLEAN is_highcontrast
)
{
	if (is_highcontrast)
		return GetSysColor (COLOR_GRAYTEXT);

	return is_dark ? WND_HIGHLIGHT_CLR : GetSysColor (COLOR_BTNSHADOW);
}

LRESULT theme_drawoptionsnav (
	_In_ LPNMTVCUSTOMDRAW draw_info
)
{
	R_THEME_TABCOLORS colors;
	R_STRINGREF sr;
	TVITEMW item = {0};
	WCHAR text[128];
	RECT client_rect;
	RECT face_rect;
	RECT block_rect;
	RECT rect;
	HWND htree;
	HDC hdc;
	HTREEITEM hitem;
	PR_OPTIONS_PAGE ptr_page;
	COLORREF bg_clr;
	COLORREF under_clr;
	COLORREF text_clr;
	COLORREF line_clr;
	LONG dpi_value;
	LONG line_width;
	LONG radius;
	LONG padding;
	LONG inset;
	LONG icon_size;
	LONG gap;
	INT style;
	BOOLEAN is_dark;
	BOOLEAN is_highcontrast;
	BOOLEAN is_grouplast;
	BOOLEAN is_current;
	BOOLEAN is_hot;
	BOOLEAN is_bar;

	htree = draw_info->nmcd.hdr.hwndFrom;
	hdc = draw_info->nmcd.hdc;

	is_highcontrast = r_theme_ishighcontrast ();
	is_dark = r_theme_isenabled ();

	bg_clr = theme_getoptionsnavcolor (is_dark);

	dpi_value = r_dc_getwindowdpi (htree);
	line_width = max (r_dc_getdpi (1, dpi_value), 1);

	if (!GetClientRect (htree, &client_rect))
		return CDRF_DODEFAULT;

	switch (draw_info->nmcd.dwDrawStage)
	{
		case CDDS_PREPAINT:
		{
			return CDRF_NOTIFYITEMDRAW | CDRF_NOTIFYPOSTPAINT;
		}

		case CDDS_POSTPAINT:
		{
			rect = client_rect;

			hitem = (HTREEITEM)SendMessageW (htree, TVM_GETNEXTITEM, TVGN_LASTVISIBLE, 0);

			if (hitem)
			{
				*(HTREEITEM*)&face_rect = hitem;

				if (SendMessageW (htree, TVM_GETITEMRECT, FALSE, (LPARAM)&face_rect))
					rect.top = face_rect.bottom;
			}

			if (rect.top < rect.bottom)
				r_dc_fillrect (hdc, &rect, bg_clr);

			// below the navigation the line goes on down to the button row as IDC_OPTIONS_NAVLINE
			line_clr = theme_getoptionsnavlinecolor (is_dark, is_highcontrast);

			rect = client_rect;
			rect.left = rect.right - line_width;

			r_dc_fillrect (hdc, &rect, line_clr);

			return CDRF_DODEFAULT;
		}

		case CDDS_ITEMPREPAINT:
		{
			break;
		}

		default:
		{
			return CDRF_DODEFAULT;
		}
	}

	hitem = (HTREEITEM)draw_info->nmcd.dwItemSpec;
	ptr_page = (PR_OPTIONS_PAGE)draw_info->nmcd.lItemlParam;

	// when the mouse leaves an entry, the tree asks for that entry once more with an empty
	// rectangle, on the screen dc. Drawn with it, the face would be 0 px high and the page icon
	// would land above the first row, so there is nothing to draw
	if (IsRectEmpty (&draw_info->nmcd.rc))
		return CDRF_SKIPDEFAULT;

	is_current = (hitem == (HTREEITEM)SendMessageW (htree, TVM_GETNEXTITEM, TVGN_CARET, 0));
	is_hot = !!(draw_info->nmcd.uItemState & CDIS_HOT);

	style = theme_getoptionsnavstyle ();
	is_bar = tabs_isbar ();

	theme_gettabcolors (style, is_dark, tabs_isaccent (), TRUE, &colors);

	radius = r_dc_getdpi (R_TABSTYLE_RADIUS, dpi_value);
	inset = theme_getoptionsnavinset (style, dpi_value);
	padding = theme_getoptionsnavpadding (dpi_value);

	rect.left = client_rect.left;
	rect.right = client_rect.right;
	rect.top = draw_info->nmcd.rc.top;
	rect.bottom = draw_info->nmcd.rc.bottom;

	gap = min (theme_getoptionsnavgap (htree, ptr_page), r_calc_rectheight (&rect));

	if (gap > 0)
	{
		face_rect = rect;
		face_rect.bottom = face_rect.top + gap;

		r_dc_fillrect (hdc, &face_rect, bg_clr);

		rect.top += gap;
	}

	// everything of the entry strictly within its row, so an unexpected rectangle from the tree
	// stays in its own row instead of showing up over a neighbor
	SaveDC (hdc);

	IntersectClipRect (hdc, rect.left, rect.top, rect.right, rect.bottom);

	r_dc_fillrect (hdc, &rect, bg_clr);

	face_rect = rect;
	face_rect.right -= line_width + r_dc_getdpi (PR_OPTIONS_NAV_GAP, dpi_value);

	under_clr = bg_clr;

	if (style == R_TABSTYLE_GROUPED)
	{
		// the whole block of this entry's group, clipped to the row, so its corners and border come out the
		// same whatever row is drawn again
		block_rect = face_rect;

		theme_getoptionsnavgroup (htree, hitem, &block_rect, &is_grouplast);

		SaveDC (hdc);

		IntersectClipRect (hdc, face_rect.left, face_rect.top, face_rect.right, face_rect.bottom);

		r_dc_fillroundrect (hdc, &block_rect, r_dc_getdpi (R_TABSTYLE_BLOCKRADIUS, dpi_value), colors.block, colors.block_border);

		RestoreDC (hdc, -1);

		if (!is_grouplast)
		{
			rect.left = block_rect.left + r_dc_getdpi (PR_OPTIONS_NAV_PADDING, dpi_value);
			rect.right = block_rect.right - r_dc_getdpi (PR_OPTIONS_NAV_PADDING, dpi_value);
			rect.bottom = face_rect.bottom;
			rect.top = rect.bottom - line_width;

			r_dc_fillrect (hdc, &rect, colors.separator);
		}

		InflateRect (&face_rect, -inset, 0);

		under_clr = colors.block;

		colors.face = colors.block;
		colors.border = colors.block;
	}

	InflateRect (&face_rect, 0, -max ((r_calc_rectheight (&face_rect) - r_dc_getdpi (R_TABSTYLE_FACEHEIGHT, dpi_value)) / 2, 0));

	if (!is_bar)
	{
		if (style == R_TABSTYLE_GROUPED && !is_highcontrast)
		{
			colors.hot = colors.block_hot;
		}

		theme_drawtabface (hdc, &face_rect, radius, &colors, is_current, is_hot, FALSE, is_highcontrast);

		text_clr = is_current ? colors.current_text : colors.text;
	}
	else
	{
		COLORREF face_clr = CLR_NONE;
		COLORREF bar_clr;

		if (is_highcontrast)
		{
			text_clr = GetSysColor (is_current ? COLOR_HIGHLIGHTTEXT : COLOR_BTNTEXT);
			bar_clr = GetSysColor (COLOR_HIGHLIGHTTEXT);

			if (is_current)
			{
				r_dc_fillroundrect (hdc, &face_rect, radius, GetSysColor (COLOR_HIGHLIGHT), GetSysColor (COLOR_HIGHLIGHT));
			}
			else if (is_hot)
			{
				r_dc_fillroundrect (hdc, &face_rect, radius, under_clr, GetSysColor (COLOR_HOTLIGHT));

				InflateRect (&face_rect, -1, -1);

				r_dc_fillroundrect (hdc, &face_rect, max (radius - 1, 0), under_clr, GetSysColor (COLOR_HOTLIGHT));

				InflateRect (&face_rect, 1, 1);
			}
		}
		else
		{
			if (is_dark)
			{
				text_clr = WND_TEXT_CLR;

				if (is_current && is_hot)
				{
					face_clr = WND_BACKGROUND2_CLR;
				}
				else if (is_current || is_hot)
				{
					face_clr = WND_TABFACE_CLR;
				}
			}
			else
			{
				text_clr = GetSysColor (COLOR_BTNTEXT);

				if (is_current && is_hot)
				{
					face_clr = theme_getlightshade (R_THEME_LIGHT_TABFACE * 2);
				}
				else if (is_current || is_hot)
				{
					face_clr = theme_getlightshade (R_THEME_LIGHT_TABFACE);
				}
			}

			bar_clr = colors.bar;

			if (face_clr != CLR_NONE)
				r_dc_fillroundrect (hdc, &face_rect, radius, face_clr, face_clr);
		}

		if (is_current)
		{
			RECT bar_rect;
			LONG bar_width;
			LONG bar_height;

			bar_width = max (r_dc_getdpi (R_TABSTYLE_BARHEIGHT, dpi_value), 2);
			bar_height = min (r_dc_getdpi (16, dpi_value), r_calc_rectheight (&face_rect));

			bar_rect.left = face_rect.left;
			bar_rect.right = bar_rect.left + bar_width;
			bar_rect.top = face_rect.top + (r_calc_rectheight (&face_rect) - bar_height) / 2;
			bar_rect.bottom = bar_rect.top + bar_height;

			r_dc_fillroundrect (hdc, &bar_rect, bar_width / 2, bar_clr, bar_clr);
		}
	}

	if (options_frame_isicons () && ptr_page && ptr_page->hicon)
	{
		icon_size = r_dc_getdpi (R_TABSTYLE_NAVICONSIZE, dpi_value);

		DrawIconEx (hdc, face_rect.left + r_dc_getdpi (PR_OPTIONS_NAV_PADDING, dpi_value), face_rect.top + (r_calc_rectheight (&face_rect) - icon_size) / 2, ptr_page->hicon, icon_size, icon_size, 0, NULL, DI_NORMAL);
	}

	item.mask = TVIF_HANDLE | TVIF_TEXT;
	item.hItem = hitem;
	item.pszText = text;
	item.cchTextMax = RTL_NUMBER_OF (text);

	text[0] = UNICODE_NULL;

	if (SendMessageW (htree, TVM_GETITEMW, 0, (LPARAM)&item) && text[0])
	{
		text[RTL_NUMBER_OF (text) - 1] = UNICODE_NULL;

		r_obj_initializestringref (&sr, text);

		rect = face_rect;
		rect.left += padding;
		rect.right -= r_dc_getdpi (PR_OPTIONS_NAV_PADDING, dpi_value);

		SetBkMode (hdc, TRANSPARENT);

		// set here as well: r_dc_drawtext takes 0 (black) for "no color" and would keep the one
		// the tree put into the dc (white of the selection, blue of the hot item)
		SetTextColor (hdc, text_clr);

		r_dc_drawtext (NULL, hdc, &sr, &rect, 0, 0, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS, text_clr);
	}

	if (is_current && GetFocus () == htree && !(SendMessageW (htree, WM_QUERYUISTATE, 0, 0) & UISF_HIDEFOCUS))
	{
		rect = face_rect;

		InflateRect (&rect, -r_dc_getdpi (2, dpi_value), -r_dc_getdpi (2, dpi_value));

		SetTextColor (hdc, text_clr);

		DrawFocusRect (hdc, &rect);
	}

	RestoreDC (hdc, -1);

	return CDRF_SKIPDEFAULT;
}
