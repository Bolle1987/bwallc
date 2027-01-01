// theme_controls.c
// bwall classic user interface, from Henry++'s routine library
//
// Copyright (c) 2012-2025 Henry++

#include "lib/routine.h"
#include "ui/theme/theme.h"
#include "ui/theme/theme_internal.h"

// extra room right of a right aligned caption, both in the Windows header and in the own dark
// painter; 0 for an empty caption. The lists widen such columns by it, so the caption is not cut.
static LONG theme_header_getgap (
	_In_ HWND hheader,
	_In_ INT item_id
)
{
	HDITEMW hdi = {0};
	WCHAR buffer[8] = {0};

	hdi.mask = HDI_FORMAT | HDI_TEXT;
	hdi.pszText = buffer;
	hdi.cchTextMax = RTL_NUMBER_OF (buffer);

	if (!SendMessageW (hheader, HDM_GETITEMW, (WPARAM)item_id, (LPARAM)&hdi) || (hdi.fmt & HDF_JUSTIFYMASK) != HDF_RIGHT || !buffer[0])
		return 0;

	return r_dc_getsystemmetrics (SM_CXSMICON, r_dc_getwindowdpi (hheader)) / 2;
}

// FALSE without a theme: then Windows draws the item
static BOOLEAN theme_header_drawitem (
	_In_ HWND hheader,
	_In_ LPNMCUSTOMDRAW lpnmcd,
	_In_ COLORREF text_clr,
	_In_ LONG gap
)
{
	HDITEMW hdi = {0};
	WCHAR buffer[128] = {0};
	HTHEME htheme;
	BOOLEAN is_opened = FALSE;
	HGDIOBJ hfont_old = NULL;
	HFONT hfont;
	RECT rect;
	SIZE arrow_size = {0};
	COLORREF clr;
	LONG margin;
	INT state_id;
	BOOLEAN is_sorted;

	htheme = GetWindowTheme (hheader);

	// the header may not hold its theme open (then GetWindowTheme has none to give)
	if (!htheme)
	{
		htheme = OpenThemeData (hheader, VSCLASS_HEADER);

		if (!htheme)
			return FALSE;

		is_opened = TRUE;
	}

	hdi.mask = HDI_FORMAT | HDI_TEXT;
	hdi.pszText = buffer;
	hdi.cchTextMax = RTL_NUMBER_OF (buffer);

	if (!SendMessageW (hheader, HDM_GETITEMW, (WPARAM)lpnmcd->dwItemSpec, (LPARAM)&hdi))
	{
		if (is_opened)
			CloseThemeData (htheme);

		return FALSE;
	}

	is_sorted = !!(hdi.fmt & (HDF_SORTUP | HDF_SORTDOWN));

	if (lpnmcd->uItemState & CDIS_SELECTED)
	{
		state_id = is_sorted ? HIS_SORTEDPRESSED : HIS_PRESSED;
	}
	else if (lpnmcd->uItemState & CDIS_HOT)
	{
		state_id = is_sorted ? HIS_SORTEDHOT : HIS_HOT;
	}
	else
	{
		state_id = is_sorted ? HIS_SORTEDNORMAL : HIS_NORMAL;
	}

	rect = lpnmcd->rc;

	DrawThemeBackground (htheme, lpnmcd->hdc, HP_HEADERITEM, state_id, &rect, NULL);

	if (is_sorted)
	{
		if (SUCCEEDED (GetThemePartSize (htheme, lpnmcd->hdc, HP_HEADERSORTARROW, (hdi.fmt & HDF_SORTUP) ? HSAS_SORTEDUP : HSAS_SORTEDDOWN, NULL, TS_TRUE, &arrow_size)))
		{
			rect.bottom = rect.top + arrow_size.cy;

			DrawThemeBackground (htheme, lpnmcd->hdc, HP_HEADERSORTARROW, (hdi.fmt & HDF_SORTUP) ? HSAS_SORTEDUP : HSAS_SORTEDDOWN, &rect, NULL);
		}

		rect = lpnmcd->rc;
	}

	if (text_clr == CLR_DEFAULT)
	{
		if (FAILED (GetThemeColor (htheme, HP_HEADERITEM, state_id, TMT_TEXTCOLOR, &clr)))
			clr = GetSysColor (COLOR_WINDOWTEXT);
	}
	else
	{
		clr = text_clr;
	}

	// the caption margin of the Windows header (three edges) on either side, plus the gap
	margin = r_dc_getsystemmetrics (SM_CXEDGE, r_dc_getwindowdpi (hheader)) * 3;

	rect.left += margin;
	rect.right -= margin + gap;

	hfont = (HFONT)SendMessageW (hheader, WM_GETFONT, 0, 0);

	if (hfont)
		hfont_old = SelectObject (lpnmcd->hdc, hfont);

	SetBkMode (lpnmcd->hdc, TRANSPARENT);
	SetTextColor (lpnmcd->hdc, clr);

	DrawTextW (lpnmcd->hdc, buffer, -1, &rect, DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_HIDEPREFIX | DT_NOCLIP);

	if (hfont_old)
		SelectObject (lpnmcd->hdc, hfont_old);

	if (is_opened)
		CloseThemeData (htheme);

	return TRUE;
}

// DarkMode_ItemsView darkens the header background but keeps the caption black. The header sends
// NM_CUSTOMDRAW to its listview, so the listview carries this subclass in both themes; ref_data is
// the text color while the dark theme is on, CLR_DEFAULT otherwise.
LRESULT CALLBACK theme_listview_headertext_subclassproc (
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
		case WM_NOTIFY:
		{
			LPNMCUSTOMDRAW lpnmcd = (LPNMCUSTOMDRAW)lparam;
			HWND hheader;
			LONG gap;

			if (lpnmcd->hdr.code != NM_CUSTOMDRAW)
				break;

			hheader = (HWND)SendMessageW (hwnd, LVM_GETHEADER, 0, 0);

			if (lpnmcd->hdr.hwndFrom != hheader)
				break;

			if (lpnmcd->dwDrawStage == CDDS_PREPAINT)
				return CDRF_NOTIFYITEMDRAW;

			if (lpnmcd->dwDrawStage == CDDS_ITEMPREPAINT)
			{
				gap = theme_header_getgap (hheader, (INT)lpnmcd->dwItemSpec);

				if (gap && theme_header_drawitem (hheader, lpnmcd, (COLORREF)ref_data, gap))
					return CDRF_SKIPDEFAULT;

				if ((COLORREF)ref_data != CLR_DEFAULT)
					SetTextColor (lpnmcd->hdc, (COLORREF)ref_data);

				return CDRF_DODEFAULT;
			}

			break;
		}

		case WM_NCDESTROY:
		{
			RemoveWindowSubclass (hwnd, &theme_listview_headertext_subclassproc, subclass_id);
			break;
		}
	}

	return DefSubclassProc (hwnd, msg, wparam, lparam);
}

static BOOLEAN theme_emptylist_isempty (
	_In_ HWND hwnd
)
{
	return SendMessageW (hwnd, LVM_GETITEMCOUNT, 0, 0) == 0;
}

// asked with LVN_GETEMPTYMARKUP on every paint; the markup doubles "&"
static BOOLEAN theme_emptylist_gettext (
	_In_ HWND hwnd,
	_Out_ NMLVEMPTYMARKUP* markup
)
{
	HWND hparent;
	ULONG_PTR length = 0;

	RtlZeroMemory (markup, sizeof (NMLVEMPTYMARKUP));

	hparent = GetParent (hwnd);

	if (!hparent)
		return FALSE;

	markup->hdr.hwndFrom = hwnd;
	markup->hdr.idFrom = (UINT_PTR)GetDlgCtrlID (hwnd);
	markup->hdr.code = LVN_GETEMPTYMARKUP;

	if (!SendMessageW (hparent, WM_NOTIFY, markup->hdr.idFrom, (LPARAM)markup))
		return FALSE;

	markup->szMarkup[RTL_NUMBER_OF (markup->szMarkup) - 1] = UNICODE_NULL;

	for (ULONG_PTR i = 0; markup->szMarkup[i]; i++)
	{
		if (markup->szMarkup[i] == L'&' && markup->szMarkup[i + 1] == L'&')
			i += 1;

		markup->szMarkup[length++] = markup->szMarkup[i];
	}

	markup->szMarkup[length] = UNICODE_NULL;

	return length != 0;
}

static VOID theme_emptylist_paint (
	_In_ HWND hwnd,
	_In_ HDC hdc,
	_In_ COLORREF text_clr
)
{
	NMLVEMPTYMARKUP markup;
	LOGFONTW lf = {0};
	R_DC_BUFFER buffer;
	R_STRINGREF sr;
	RECT text_rect;
	RECT area;
	RECT rect;
	HFONT hfont;
	HGDIOBJ hfont_old = NULL;
	HWND hheader;
	HDC hdc_buffer;
	LONG margin;
	LONG height;
	UINT flags;

	if (!GetClientRect (hwnd, &area))
		return;

	hheader = (HWND)SendMessageW (hwnd, LVM_GETHEADER, 0, 0);

	if (hheader && IsWindowVisible (hheader) && GetWindowRect (hheader, &rect))
	{
		MapWindowPoints (HWND_DESKTOP, hwnd, (LPPOINT)&rect, 2);

		area.top = max (area.top, rect.bottom);
	}

	if (area.bottom <= area.top)
		return;

	hdc_buffer = r_dc_beginbuffer (&buffer, hdc, &area);

	if (!hdc_buffer)
		return;

	OffsetRect (&area, -buffer.rect.left, -buffer.rect.top);

	r_dc_fillrect (hdc_buffer, &area, (COLORREF)SendMessageW (hwnd, LVM_GETBKCOLOR, 0, 0));

	if (theme_emptylist_gettext (hwnd, &markup))
	{
		hfont = (HFONT)SendMessageW (hwnd, WM_GETFONT, 0, 0);

		if (hfont && GetObjectW (hfont, sizeof (lf), &lf))
		{
			lf.lfItalic = TRUE;

			hfont = r_dc_getcachedfont (&lf);
		}

		if (hfont)
			hfont_old = SelectObject (hdc_buffer, hfont);

		r_obj_initializestringref (&sr, markup.szMarkup);

		margin = r_dc_getdpi (6, r_dc_getwindowdpi (hwnd));
		flags = DT_WORDBREAK | DT_NOPREFIX | ((markup.dwFlags & EMF_CENTERED) ? DT_CENTER : DT_LEFT);

		SetRect (&text_rect, area.left + margin, 0, area.right - margin, 0);

		r_dc_drawtext (NULL, hdc_buffer, &sr, &text_rect, 0, 0, flags | DT_CALCRECT, 0);

		height = text_rect.bottom - text_rect.top;

		SetRect (&text_rect, area.left + margin, area.top + (area.bottom - area.top - height) / 2, area.right - margin, 0);

		text_rect.bottom = text_rect.top + height;

		r_dc_drawtext (NULL, hdc_buffer, &sr, &text_rect, 0, 0, flags, text_clr);

		if (hfont_old)
			SelectObject (hdc_buffer, hfont_old);
	}

	r_dc_endbuffer (&buffer);
}

// A list without rows paints itself: the visual style draws its column lines through the empty
// text, and the dark one draws that text too dim. ref_data is TRUE in the dark theme. Moving the
// client area (size, horizontal scroll) moves the centered text, so the whole list is painted
// again then.
LRESULT CALLBACK theme_emptylist_subclassproc (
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
		case WM_ERASEBKGND:
		{
			if (theme_emptylist_isempty (hwnd))
				return TRUE;

			break;
		}

		case WM_PAINT:
		case WM_PRINTCLIENT:
		{
			PAINTSTRUCT ps;
			COLORREF text_clr;
			HDC hdc;

			if (!theme_emptylist_isempty (hwnd))
				break;

			text_clr = ref_data ? RGB (0xA0, 0xA0, 0xA0) : GetSysColor (COLOR_GRAYTEXT);

			if (wparam)
			{
				theme_emptylist_paint (hwnd, (HDC)wparam, text_clr);
			}
			else
			{
				hdc = BeginPaint (hwnd, &ps);

				if (hdc)
				{
					theme_emptylist_paint (hwnd, hdc, text_clr);

					EndPaint (hwnd, &ps);
				}
			}

			return 0;
		}

		case WM_SIZE:
		case WM_HSCROLL:
		case WM_MOUSEHWHEEL:
		{
			LRESULT result;

			result = DefSubclassProc (hwnd, msg, wparam, lparam);

			if (theme_emptylist_isempty (hwnd))
				InvalidateRect (hwnd, NULL, FALSE);

			return result;
		}

		case WM_NCDESTROY:
		{
			RemoveWindowSubclass (hwnd, &theme_emptylist_subclassproc, subclass_id);
			break;
		}
	}

	return DefSubclassProc (hwnd, msg, wparam, lparam);
}

#define R_THEME_CHECKBOX_SUBCLASS_ID 0x4D4B

typedef struct _R_THEME_LISTCHECK
{
	HIMAGELIST himl; // the own state images while set, NULL before
	BOOLEAN is_dark;
} R_THEME_LISTCHECK, *PR_THEME_LISTCHECK;

#define R_CHEVRON_DOWN 0
#define R_CHEVRON_RIGHT 1
#define R_CHEVRON_UP 2

static VOID theme_drawchevron (
	_In_ HDC hdc,
	_In_ LPCRECT rect,
	_In_ INT direction,
	_In_ COLORREF clr,
	_In_ LONG dpi_value
);

// a list box paints its selection straight away when it changes, not only in WM_PAINT, so those
// messages run with redraw off and the list repaints itself
static VOID theme_combolist_paint (
	_In_ HWND hwnd,
	_In_ HDC hdc
)
{
	RECT client_rect = {0};
	RECT item_rect;
	RECT face_rect;
	RECT bar_rect;
	R_STRINGREF sr;
	HGDIOBJ hold_font;
	HFONT hfont;
	LPWSTR buffer;
	LONG dpi_value;
	INT count;
	INT top;
	INT selected;
	INT length;

	GetClientRect (hwnd, &client_rect);

	dpi_value = r_dc_getwindowdpi (hwnd);

	r_dc_fillrect (hdc, &client_rect, WND_BACKGROUND_CLR);

	hfont = (HFONT)SendMessageW (hwnd, WM_GETFONT, 0, 0);
	hold_font = hfont ? SelectObject (hdc, hfont) : NULL;

	SetBkMode (hdc, TRANSPARENT);

	count = (INT)SendMessageW (hwnd, LB_GETCOUNT, 0, 0);
	top = (INT)SendMessageW (hwnd, LB_GETTOPINDEX, 0, 0);
	selected = (INT)SendMessageW (hwnd, LB_GETCURSEL, 0, 0);

	for (INT i = max (top, 0); i < count; i++)
	{
		if (SendMessageW (hwnd, LB_GETITEMRECT, (WPARAM)i, (LPARAM)&item_rect) == LB_ERR)
			break;

		if (item_rect.top >= client_rect.bottom)
			break;

		if (i == selected)
		{
			face_rect = item_rect;

			InflateRect (&face_rect, -r_dc_getdpi (2, dpi_value), -max (r_dc_getdpi (1, dpi_value), 1));

			r_dc_fillroundrect (hdc, &face_rect, r_dc_getdpi (R_TABSTYLE_RADIUS, dpi_value), WND_HOT_CLR, WND_HOT_CLR);

			bar_rect = face_rect;
			bar_rect.right = bar_rect.left + r_dc_getdpi (3, dpi_value);

			InflateRect (&bar_rect, 0, -r_calc_rectheight (&face_rect) / 4);

			r_dc_fillroundrect (hdc, &bar_rect, r_dc_getdpi (1, dpi_value), WND_ACCENT_CLR, WND_ACCENT_CLR);
		}

		length = (INT)SendMessageW (hwnd, LB_GETTEXTLEN, (WPARAM)i, 0);

		if (length <= 0)
			continue;

		buffer = r_mem_allocate ((length + 1) * sizeof (WCHAR));

		if (SendMessageW (hwnd, LB_GETTEXT, (WPARAM)i, (LPARAM)buffer) > 0)
		{
			item_rect.left += r_dc_getdpi (8, dpi_value);
			item_rect.right -= r_dc_getdpi (4, dpi_value);

			r_obj_initializestringref (&sr, buffer);

			r_dc_drawtext (NULL, hdc, &sr, &item_rect, 0, 0, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS, WND_TEXT_CLR);
		}

		r_mem_free (buffer);
	}

	if (hold_font)
		SelectObject (hdc, hold_font);
}

LRESULT CALLBACK theme_combolist_subclassproc (
	_In_ HWND hwnd,
	_In_ UINT msg,
	_In_ WPARAM wparam,
	_In_ LPARAM lparam,
	_In_ UINT_PTR subclass_id,
	_In_ DWORD_PTR ref_data
)
{
	UNREFERENCED_PARAMETER (ref_data);

	switch (msg)
	{
		case WM_NCDESTROY:
		{
			RemoveWindowSubclass (hwnd, &theme_combolist_subclassproc, subclass_id);
			break;
		}

		case WM_ERASEBKGND:
		{
			return TRUE;
		}

		case WM_PAINT:
		case WM_PRINTCLIENT:
		{
			PAINTSTRUCT ps = {0};
			R_DC_BUFFER buffer;
			RECT rect = {0};
			HDC hdc_buffer;
			HDC hdc;

			hdc = (msg == WM_PAINT) ? BeginPaint (hwnd, &ps) : (HDC)wparam;

			if (!hdc)
				return 0;

			GetClientRect (hwnd, &rect);

			hdc_buffer = r_dc_beginbuffer (&buffer, hdc, &rect);

			if (hdc_buffer)
			{
				theme_combolist_paint (hwnd, hdc_buffer);

				r_dc_endbuffer (&buffer);
			}

			if (msg == WM_PAINT)
				EndPaint (hwnd, &ps);

			return 0;
		}

		case WM_MOUSEMOVE:
		case WM_LBUTTONDOWN:
		case WM_LBUTTONUP:
		case WM_KEYDOWN:
		case WM_CHAR:
		case WM_MOUSEWHEEL:
		case WM_VSCROLL:
		case WM_TIMER:
		case LB_SETCURSEL:
		case LB_SETTOPINDEX:
		{
			LRESULT result;
			INT selected;
			INT top;

			selected = (INT)SendMessageW (hwnd, LB_GETCURSEL, 0, 0);
			top = (INT)SendMessageW (hwnd, LB_GETTOPINDEX, 0, 0);

			DefSubclassProc (hwnd, WM_SETREDRAW, FALSE, 0);

			result = DefSubclassProc (hwnd, msg, wparam, lparam);

			if (!IsWindow (hwnd))
				return result;

			DefSubclassProc (hwnd, WM_SETREDRAW, TRUE, 0);

			if (selected != (INT)SendMessageW (hwnd, LB_GETCURSEL, 0, 0) || top != (INT)SendMessageW (hwnd, LB_GETTOPINDEX, 0, 0))
			{
				RedrawWindow (hwnd, NULL, NULL, RDW_INVALIDATE | RDW_UPDATENOW | RDW_FRAME);
			}
			else
			{
				InvalidateRect (hwnd, NULL, FALSE);
			}

			return result;
		}
	}

	return DefSubclassProc (hwnd, msg, wparam, lparam);
}

// Windows' dark style keeps a light 3D frame and a white line on an up-down control, so it is
// drawn here
LRESULT CALLBACK theme_updown_subclassproc (
	_In_ HWND hwnd,
	_In_ UINT msg,
	_In_ WPARAM wparam,
	_In_ LPARAM lparam,
	_In_ UINT_PTR subclass_id,
	_In_ DWORD_PTR ref_data
)
{
	UNREFERENCED_PARAMETER (ref_data);

	switch (msg)
	{
		case WM_NCDESTROY:
		{
			RemoveWindowSubclass (hwnd, &theme_updown_subclassproc, subclass_id);
			break;
		}

		case WM_ERASEBKGND:
		{
			return TRUE;
		}

		case WM_MOUSEMOVE:
		{
			TRACKMOUSEEVENT tme = {0};

			tme.cbSize = sizeof (tme);
			tme.dwFlags = TME_LEAVE;
			tme.hwndTrack = hwnd;

			TrackMouseEvent (&tme);

			InvalidateRect (hwnd, NULL, FALSE);

			break;
		}

		case WM_MOUSELEAVE:
		case WM_ENABLE:
		case WM_LBUTTONDOWN:
		case WM_LBUTTONUP:
		{
			InvalidateRect (hwnd, NULL, FALSE);
			break;
		}

		case WM_PAINT:
		{
			PAINTSTRUCT ps = {0};
			RECT rect = {0};
			RECT half[2];
			POINT pt = {0};
			HDC hdc;
			COLORREF arrow_clr;
			LONG dpi_value;
			BOOLEAN is_enabled;

			hdc = BeginPaint (hwnd, &ps);

			if (!hdc)
				return 0;

			GetClientRect (hwnd, &rect);

			dpi_value = r_dc_getwindowdpi (hwnd);
			is_enabled = !!IsWindowEnabled (hwnd);

			r_dc_fillrect (hdc, &rect, WND_BACKGROUND2_CLR);

			half[0] = rect;
			half[0].bottom = rect.top + r_calc_rectheight (&rect) / 2;

			half[1] = rect;
			half[1].top = half[0].bottom;

			GetCursorPos (&pt);

			// only while the mouse is over this control, not over a window above it
			if (WindowFromPoint (pt) != hwnd)
				pt.x = pt.y = LONG_MIN;
			else
				ScreenToClient (hwnd, &pt);

			arrow_clr = is_enabled ? WND_TEXT_CLR : WND_BUTTONGRAYTEXT_CLR;

			for (INT i = 0; i < 2; i++)
			{
				if (is_enabled && PtInRect (&half[i], pt))
				{
					RECT face_rect = half[i];

					InflateRect (&face_rect, -1, -1);

					r_dc_fillrect (hdc, &face_rect, (GetKeyState (VK_LBUTTON) & 0x8000) ? WND_HIGHLIGHT_CLR : WND_HOT_CLR);
				}

				theme_drawchevron (hdc, &half[i], (i == 0) ? R_CHEVRON_UP : R_CHEVRON_DOWN, arrow_clr, dpi_value);
			}

			r_dc_framerect (hdc, &rect, WND_HIGHLIGHT_CLR);

			EndPaint (hwnd, &ps);

			return 0;
		}
	}

	return DefSubclassProc (hwnd, msg, wparam, lparam);
}

// A disabled text static is drawn embossed by Windows (gray with a white shadow), which
// reads as bright on a dark background and ignores the color of WM_CTLCOLORSTATIC. In the dark
// theme its text is drawn here in the gray of the other disabled controls; enabled it paints as
// usual.
LRESULT CALLBACK theme_static_subclassproc (
	_In_ HWND hwnd,
	_In_ UINT msg,
	_In_ WPARAM wparam,
	_In_ LPARAM lparam,
	_In_ UINT_PTR subclass_id,
	_In_ DWORD_PTR ref_data
)
{
	UNREFERENCED_PARAMETER (ref_data);

	switch (msg)
	{
		case WM_NCDESTROY:
		{
			RemoveWindowSubclass (hwnd, &theme_static_subclassproc, subclass_id);
			break;
		}

		case WM_ENABLE:
		{
			InvalidateRect (hwnd, NULL, TRUE);
			break;
		}

		case WM_PAINT:
		{
			PAINTSTRUCT ps = {0};
			RECT rect = {0};
			PR_STRING string;
			HBRUSH hbrush;
			LONG_PTR style;
			UINT flags;
			HDC hdc;

			if (IsWindowEnabled (hwnd))
				break;

			hdc = BeginPaint (hwnd, &ps);

			if (!hdc)
				return 0;

			GetClientRect (hwnd, &rect);

			hbrush = (HBRUSH)SendMessageW (GetParent (hwnd), WM_CTLCOLORSTATIC, (WPARAM)hdc, (LPARAM)hwnd);

			if (hbrush)
			{
				FillRect (hdc, &rect, hbrush);
			}
			else
			{
				r_dc_fillrect (hdc, &rect, WND_BACKGROUND_CLR);
			}

			string = r_ctrl_getstring (hwnd, 0);

			if (string)
			{
				style = r_wnd_getstyle (hwnd, GWL_STYLE);

				flags = DT_EXPANDTABS;

				if ((style & SS_TYPEMASK) == SS_CENTER)
				{
					flags |= DT_CENTER;
				}
				else if ((style & SS_TYPEMASK) == SS_RIGHT)
				{
					flags |= DT_RIGHT;
				}

				if (style & SS_CENTERIMAGE)
				{
					flags |= DT_SINGLELINE | DT_VCENTER;
				}
				else if ((style & SS_TYPEMASK) != SS_LEFTNOWORDWRAP && (style & SS_TYPEMASK) != SS_SIMPLE)
				{
					flags |= DT_WORDBREAK;
				}

				if (style & SS_NOPREFIX)
					flags |= DT_NOPREFIX;

				if ((style & SS_ELLIPSISMASK) == SS_ENDELLIPSIS)
					flags |= DT_END_ELLIPSIS;

				SelectObject (hdc, (HGDIOBJ)SendMessageW (hwnd, WM_GETFONT, 0, 0));

				SetBkMode (hdc, TRANSPARENT);
				SetTextColor (hdc, WND_BUTTONGRAYTEXT_CLR);

				DrawTextW (hdc, string->buffer, (INT)(string->sr.length / sizeof (WCHAR)), &rect, flags);

				r_obj_dereference (string);
			}

			EndPaint (hwnd, &ps);

			return 0;
		}
	}

	return DefSubclassProc (hwnd, msg, wparam, lparam);
}

VOID theme_comboboxrender (
	_In_ PR_THEME_CONTEXT context,
	_In_ HWND hwnd,
	_In_ HDC hdc,
	_In_ HDC hdc_buffer,
	_In_ PRECT client_rect,
	_In_ WNDPROC wnd_proc
)
{
	COMBOBOXINFO info = {0};
	RECT rect;
	SIZE size = {0};
	PR_STRING string;
	LONG_PTR style;
	INT index;

	style = r_wnd_getstyle (hwnd, GWL_STYLE);

	if ((style & CBS_DROPDOWNLIST) != CBS_DROPDOWNLIST || (style & CBS_DROPDOWN) != CBS_DROPDOWN)
	{
		info.cbSize = sizeof (COMBOBOXINFO);

		if (CallWindowProcW (wnd_proc, hwnd, CB_GETCOMBOBOXINFO, 0, (LPARAM)&info))
			ExcludeClipRect (hdc, info.rcItem.left, info.rcItem.top, info.rcItem.right, info.rcItem.bottom);
	}

	SetRect (&rect, 0, 0, client_rect->right - client_rect->left, client_rect->bottom - client_rect->top);

	SetBkMode (hdc_buffer, TRANSPARENT);
	SetTextColor (hdc_buffer, WND_TEXT_CLR);

	SelectObject (hdc_buffer, (HGDIOBJ)CallWindowProcW (wnd_proc, hwnd, WM_GETFONT, 0, 0));

	r_dc_fillrect (hdc_buffer, client_rect, WND_BACKGROUND2_CLR);

	r_dc_framerect (hdc_buffer, client_rect, PtInRect (client_rect, context->pt) || GetFocus () == hwnd ? WND_ACCENT_CLR : WND_HIGHLIGHT_CLR);

	// the theme has only a light arrow, so it is drawn in the text color (gray while disabled)
	if (context->htheme)
		GetThemePartSize (context->htheme, hdc_buffer, CP_DROPDOWNBUTTONRIGHT, CBXSR_NORMAL, NULL, TS_TRUE, &size);

	if (!size.cy)
		size.cy = r_dc_getdpi (17, r_dc_getwindowdpi (hwnd));

	rect.left = client_rect->right - size.cy;

	theme_drawchevron (hdc_buffer, &rect, R_CHEVRON_DOWN, IsWindowEnabled (hwnd) ? WND_TEXT_CLR : WND_BUTTONGRAYTEXT_CLR, r_dc_getwindowdpi (hwnd));

	rect.left = 0;

	if ((style & CBS_DROPDOWNLIST) == CBS_DROPDOWNLIST)
	{
		index = r_combobox_getcurrentitem (hwnd, 0);

		if (index == CB_ERR)
			return;

		string = r_combobox_getitemtext (hwnd, 0, index);

		if (!string)
			return;

		rect.left += 6;
		rect.right -= 14;

		r_dc_drawtext (context->htheme, hdc_buffer, &string->sr, &rect, CP_DROPDOWNITEM, CBXSR_NORMAL, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS, IsWindowEnabled (hwnd) ? WND_TEXT_CLR : WND_BUTTONGRAYTEXT_CLR);

		r_obj_dereference (string);
	}
}

LRESULT CALLBACK theme_combobox_subclassproc (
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

		// the theme data is opened for a dpi, so it is opened anew after a move to another monitor
		case WM_THEMECHANGED:
		case WM_DPICHANGED_AFTERPARENT:
		{
			if (context->htheme)
				CloseThemeData (context->htheme);

			context->htheme = r_dc_openthemedata (hwnd, VSCLASS_COMBOBOX, r_dc_getwindowdpi (hwnd));

			break;
		}

		case WM_ERASEBKGND:
		{
			return TRUE;
		}

		case WM_MOUSEMOVE:
		{
			context->pt.x = GET_X_LPARAM (lparam);
			context->pt.y = GET_Y_LPARAM (lparam);

			break;
		}

		case WM_MOUSELEAVE:
		{
			context->pt.x = LONG_MIN;
			context->pt.y = LONG_MIN;

			break;
		}

		case WM_PAINT:
		{
			R_DC_BUFFER buffer;
			RECT rect = {0};
			HDC hdc_buffer;
			HDC hdc;

			GetClientRect (hwnd, &rect);

			hdc = GetDC (hwnd);

			hdc_buffer = r_dc_beginbuffer (&buffer, hdc, &rect);

			if (hdc_buffer)
			{
				theme_comboboxrender (context, hwnd, hdc, hdc_buffer, &rect, wnd_proc);

				r_dc_endbuffer (&buffer);
			}

			ReleaseDC (hwnd, hdc);

			return DefWindowProcW (hwnd, msg, wparam, lparam);
		}
	}

	return CallWindowProcW (wnd_proc, hwnd, msg, wparam, lparam);
}

COLORREF theme_geteditfocuscolor ()
{
	COLORREF accent_clr;

	if (r_theme_isenabled ())
		return theme_isaccentenabled () ? WND_ACCENT_CLR : WND_TABCURRENT_CLR;

	if (!theme_isaccentenabled ())
		return WND_LIGHT_TABCURRENT_CLR;

	accent_clr = WND_ACCENT_CLR;

	return RGB (
		GetRValue (accent_clr) * WND_LIGHT_ACCENTSHADE / 100,
		GetGValue (accent_clr) * WND_LIGHT_ACCENTSHADE / 100,
		GetBValue (accent_clr) * WND_LIGHT_ACCENTSHADE / 100
	);
}

LRESULT CALLBACK theme_edit_subclassproc (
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

		case WM_DPICHANGED:
		case WM_DPICHANGED_AFTERPARENT:
		{
			InvalidateRect (hwnd, NULL, FALSE);
			break;
		}

		case WM_NCPAINT:
		{
			RECT rect = {0};
			RECT strip;
			RECT line;
			POINT pt = {0};
			HDC hdc;
			HBRUSH hbrush;
			LONG_PTR style;
			LONG dpi_value;
			LONG edge_x;
			LONG edge_y;
			LONG line_height;
			COLORREF border_clr;
			COLORREF line_clr;
			BOOLEAN is_dark;
			BOOLEAN is_enabled;
			BOOLEAN is_hot;
			INT i;

			// The searchbox control does its own theme drawing.
			if (r_wnd_getcontext (hwnd, SHORT_MAX))
				break;

			CallWindowProcW (wnd_proc, hwnd, msg, wparam, lparam);

			hdc = GetWindowDC (hwnd);

			if (hdc)
			{
				dpi_value = r_dc_getwindowdpi (hwnd);

				GetClientRect (hwnd, &rect);

				rect.right += 2 * r_dc_getsystemmetrics (SM_CXEDGE, dpi_value);

				style = r_wnd_getstyle (hwnd, GWL_STYLE);

				if ((style & WS_HSCROLL) == WS_HSCROLL)
					rect.bottom += r_dc_getsystemmetrics (SM_CYHSCROLL, dpi_value);

				rect.bottom += 2 * r_dc_getsystemmetrics (SM_CYEDGE, dpi_value);

				if ((style & WS_VSCROLL) == WS_VSCROLL)
					rect.right += r_dc_getsystemmetrics (SM_CXVSCROLL, dpi_value);

				is_dark = r_theme_isenabled ();
				is_enabled = !!IsWindowEnabled (hwnd);

				edge_x = r_dc_getsystemmetrics (SM_CXEDGE, dpi_value);
				edge_y = r_dc_getsystemmetrics (SM_CYEDGE, dpi_value);

				hbrush = (HBRUSH)SendMessageW (GetParent (hwnd), (is_enabled && !(style & ES_READONLY)) ? WM_CTLCOLOREDIT : WM_CTLCOLORSTATIC, (WPARAM)hdc, (LPARAM)hwnd);

				for (i = 0; i < 4; i++)
				{
					strip = rect;

					if (i == 0)
						strip.bottom = rect.top + edge_y;
					else if (i == 1)
						strip.top = rect.bottom - edge_y;
					else if (i == 2)
						strip.right = rect.left + edge_x;
					else
						strip.left = rect.right - edge_x;

					if (hbrush)
					{
						FillRect (hdc, &strip, hbrush);
					}
					else
					{
						r_dc_fillrect (hdc, &strip, is_dark ? WND_BACKGROUND2_CLR : GetSysColor (COLOR_WINDOW));
					}
				}

				GetCursorPos (&pt);
				ScreenToClient (hwnd, &pt);

				// the cursor in window coordinates, as the rect
				pt.x += edge_x;
				pt.y += edge_y;

				is_hot = context->is_mouseactive && PtInRect (&rect, pt);

				border_clr = is_dark ? WND_EDITBORDER_DARK_CLR : WND_EDITBORDER_LIGHT_CLR;

				r_dc_framerect (hdc, &rect, border_clr);

				line_height = 1;

				if (!is_enabled)
				{
					line_clr = border_clr;
				}
				else if (GetFocus () == hwnd)
				{
					line_clr = theme_geteditfocuscolor ();
					line_height = min (r_dc_getdpi (2, dpi_value), edge_y);
				}
				else if (is_dark)
				{
					line_clr = is_hot ? WND_EDITLINEHOT_DARK_CLR : WND_EDITLINE_DARK_CLR;
				}
				else
				{
					line_clr = is_hot ? WND_EDITLINEHOT_LIGHT_CLR : WND_EDITLINE_LIGHT_CLR;
				}

				line = rect;
				line.top = rect.bottom - line_height;

				r_dc_fillrect (hdc, &line, line_clr);

				ReleaseDC (hwnd, hdc);

				return 0;
			}

			break;
		}

		case WM_NCCALCSIZE:
		{
			LPRECT rect;
			LONG_PTR style;
			LONG dpi_value;

			// The searchbox control does its own theme drawing.
			if (r_wnd_getcontext (hwnd, SHORT_MAX))
				break;

			rect = (LPRECT)lparam;

			dpi_value = r_dc_getwindowdpi (hwnd);

			InflateRect (rect, -r_dc_getsystemmetrics (SM_CXEDGE, dpi_value), -r_dc_getsystemmetrics (SM_CYEDGE, dpi_value));

			style = r_wnd_getstyle (hwnd, GWL_STYLE);

			if ((style & WS_VSCROLL) == WS_VSCROLL)
				rect->right -= r_dc_getsystemmetrics (SM_CXVSCROLL, dpi_value);

			if ((style & WS_HSCROLL) == WS_HSCROLL)
				rect->bottom -= r_dc_getsystemmetrics (SM_CYHSCROLL, dpi_value);

			return 0;
		}

		case WM_PAINT:
		{
			R_DC_BUFFER buffer;
			PR_STRING string;
			RECT rect;
			HDC buffer_dc;
			HDC hdc;

			string = r_edit_getcuebanner (hwnd, 0);

			if (
				r_obj_isstringempty (string) ||
				GetFocus () == hwnd ||
				CallWindowProcW (wnd_proc, hwnd, WM_GETTEXTLENGTH, 0, 0) > 0
				)
			{
				if (string)
					r_obj_dereference (string);

				return CallWindowProcW (wnd_proc, hwnd, msg, wparam, lparam);
			}

			hdc = (HDC)wparam ? (HDC)wparam : GetDC (hwnd);

			if (hdc)
			{
				GetClientRect (hwnd, &rect);

				buffer_dc = r_dc_beginbuffer (&buffer, hdc, &rect);

				if (buffer_dc)
				{
					SetBkMode (buffer_dc, TRANSPARENT);

					if (r_theme_isenabled ())
					{
						SetTextColor (buffer_dc, RGB (170, 170, 170));

						r_dc_fillrect (buffer_dc, &rect, WND_BACKGROUND2_CLR);
					}
					else
					{
						SetTextColor (buffer_dc, GetSysColor (COLOR_GRAYTEXT));

						r_dc_fillrect (buffer_dc, &rect, GetSysColor (COLOR_WINDOW));
					}

					r_dc_fixfont (buffer_dc, hwnd, 0);

					rect.left += 2;

					r_dc_drawtext (NULL, buffer_dc, &string->sr, &rect, 0, 0, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOCLIP, 0);

					r_dc_endbuffer (&buffer);
				}

				if (!(HDC)wparam)
					ReleaseDC (hwnd, hdc);
			}

			if (string)
				r_obj_dereference (string);

			return DefWindowProcW (hwnd, msg, wparam, lparam);
		}

		case WM_MOUSEMOVE:
		{
			TRACKMOUSEEVENT tme = {0};

			if (GetFocus () == hwnd)
				break;

			if (!context->is_mouseactive)
			{
				context->is_mouseactive = TRUE;

				RedrawWindow (hwnd, NULL, NULL, RDW_INVALIDATE | RDW_FRAME);
			}

			tme.cbSize = sizeof (TRACKMOUSEEVENT);
			tme.dwFlags = TME_LEAVE;
			tme.hwndTrack = hwnd;
			tme.dwHoverTime = HOVER_DEFAULT;

			TrackMouseEvent (&tme);

			break;
		}

		case WM_MOUSELEAVE:
		{
			TRACKMOUSEEVENT tme = {0};

			if (context->is_mouseactive)
			{
				context->is_mouseactive = FALSE;

				RedrawWindow (hwnd, NULL, NULL, RDW_INVALIDATE | RDW_FRAME);
			}

			tme.cbSize = sizeof (TRACKMOUSEEVENT);
			tme.dwFlags = TME_LEAVE | TME_CANCEL;
			tme.hwndTrack = hwnd;
			tme.dwHoverTime = HOVER_DEFAULT;

			TrackMouseEvent (&tme);

			break;
		}

		case WM_SETFOCUS:
		case WM_KILLFOCUS:
		{
			LRESULT result;

			result = CallWindowProcW (wnd_proc, hwnd, msg, wparam, lparam);

			RedrawWindow (hwnd, NULL, NULL, RDW_INVALIDATE | RDW_FRAME);

			return result;
		}
	}

	return CallWindowProcW (wnd_proc, hwnd, msg, wparam, lparam);
}

VOID theme_headercontrol (
	_In_ PR_THEME_CONTEXT context,
	_In_ HWND hwnd,
	_In_ HDC hdc,
	_In_ LPCRECT rect
)
{
	HDITEMW hdi = {0};
	WCHAR buffer[128] = {0};
	R_STRINGREF sr;
	RECT arrow_rect;
	RECT head_rect;
	SIZE arrow_size = {0};
	INT flags = DT_VCENTER | DT_SINGLELINE | DT_HIDEPREFIX | DT_WORD_ELLIPSIS;
	INT item_flags;
	INT state_id = 0;
	INT count;

	COLORREF bg_clr;
	RECT line_rect;
	LONG dpi_value;

	SetBkMode (hdc, TRANSPARENT);

	SetTextColor (hdc, WND_TEXT_CLR);

	r_dc_fixfont (hdc, hwnd, 0);

	dpi_value = r_dc_getwindowdpi (hwnd);

	// the card color of the options
	bg_clr = RGB (0x31, 0x31, 0x31);

	r_dc_fillrect (hdc, rect, bg_clr);

	count = (INT)CallWindowProcW (context->wnd_proc, hwnd, HDM_GETITEMCOUNT, 0, 0);

	for (INT i = 0; i < count; i++)
	{
		RtlZeroMemory (&head_rect, sizeof (head_rect));

		if (!CallWindowProcW (context->wnd_proc, hwnd, HDM_GETITEMRECT, (WPARAM)i, (LPARAM)&head_rect))
			continue;

		if (PtInRect (&head_rect, context->pt))
			r_dc_fillrect (hdc, &head_rect, WND_HOT_CLR);

		line_rect = head_rect;
		line_rect.left = line_rect.right - max (r_dc_getdpi (1, dpi_value), 1);
		line_rect.top += r_dc_getdpi (4, dpi_value);
		line_rect.bottom -= r_dc_getdpi (4, dpi_value);

		r_dc_fillrect (hdc, &line_rect, RGB (0x46, 0x46, 0x46));

		RtlZeroMemory (&hdi, sizeof (hdi));

		hdi.mask = HDI_TEXT | HDI_FORMAT;
		hdi.pszText = buffer;
		hdi.cchTextMax = RTL_NUMBER_OF (buffer);

		if (!CallWindowProcW (context->wnd_proc, hwnd, HDM_GETITEM, (WPARAM)i, (LPARAM)&hdi))
			break;

		if (hdi.fmt & HDF_SORTUP)
		{
			state_id = HSAS_SORTEDUP;
		}
		else if (hdi.fmt & HDF_SORTDOWN)
		{
			state_id = HSAS_SORTEDDOWN;
		}

		if ((hdi.fmt & HDF_SORTUP) == HDF_SORTUP || (hdi.fmt & HDF_SORTDOWN) == HDF_SORTDOWN)
		{
			arrow_rect = head_rect;

			if (context->htheme && SUCCEEDED (GetThemePartSize (context->htheme, hdc, HP_HEADERSORTARROW, state_id, NULL, TS_TRUE, &arrow_size)) && arrow_size.cy)
			{
				arrow_rect.bottom = arrow_rect.top + arrow_size.cy;
			}
			else
			{
				arrow_rect.bottom = arrow_rect.top + r_dc_getdpi (8, dpi_value);
			}

			theme_drawchevron (hdc, &arrow_rect, (state_id == HSAS_SORTEDUP) ? R_CHEVRON_UP : R_CHEVRON_DOWN, WND_BUTTONGRAYTEXT_CLR, dpi_value);
		}

		// Per column, not or-ed into flags: DT_LEFT is 0 and cannot clear a DT_RIGHT
		// left over from an earlier right aligned column
		if (hdi.fmt & HDF_RIGHT)
		{
			item_flags = flags | DT_RIGHT;
		}
		else if (hdi.fmt & HDF_CENTER)
		{
			item_flags = flags | DT_CENTER;
		}
		else
		{
			item_flags = flags | DT_LEFT;
		}

		head_rect.left += 6;
		head_rect.right -= 8 + theme_header_getgap (hwnd, i);

		r_obj_initializestringref (&sr, buffer);

		r_dc_drawtext (NULL, hdc, &sr, &head_rect, 0, 0, item_flags, 0);
	}
}

LRESULT CALLBACK theme_header_subclassproc (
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

		// the theme data is opened for a dpi, so it is opened anew after a move to another monitor
		case WM_THEMECHANGED:
		case WM_DPICHANGED_AFTERPARENT:
		{
			if (context->htheme)
				CloseThemeData (context->htheme);

			context->htheme = r_dc_openthemedata (hwnd, VSCLASS_HEADER, r_dc_getwindowdpi (hwnd));

			break;
		}

		case WM_ERASEBKGND:
		{
			return TRUE;
		}

		case WM_CONTEXTMENU:
		{
			LRESULT result;

			result = CallWindowProcW (wnd_proc, hwnd, msg, wparam, lparam);

			InvalidateRect (hwnd, NULL, TRUE);

			return result;
		}

		case WM_PAINT:
		{
			R_DC_BUFFER buffer;
			RECT rect = {0};
			HDC hdc_buffer;
			HDC hdc;

			GetClientRect (hwnd, &rect);

			hdc = GetDC (hwnd);

			hdc_buffer = r_dc_beginbuffer (&buffer, hdc, &rect);

			if (hdc_buffer)
			{
				theme_headercontrol (context, hwnd, hdc_buffer, &rect);

				r_dc_endbuffer (&buffer);
			}

			ReleaseDC (hwnd, hdc);

			return DefWindowProcW (hwnd, msg, wparam, lparam);
		}

		case WM_MOUSEMOVE:
		{
			TRACKMOUSEEVENT tme = {0};

			if (GetCapture () == hwnd)
				break;

			if (!context->is_mouseactive)
			{
				tme.cbSize = sizeof (TRACKMOUSEEVENT);
				tme.dwFlags = TME_LEAVE;
				tme.hwndTrack = hwnd;

				TrackMouseEvent (&tme);

				context->is_mouseactive = TRUE;
			}

			context->pt.x = GET_X_LPARAM (lparam);
			context->pt.y = GET_Y_LPARAM (lparam);

			InvalidateRect (hwnd, NULL, FALSE);

			break;
		}

		case WM_MOUSELEAVE:
		{
			LRESULT result;

			result = CallWindowProcW (wnd_proc, hwnd, msg, wparam, lparam);

			context->is_mouseactive = FALSE;
			context->pt.x = LONG_MIN;
			context->pt.y = LONG_MIN;

			InvalidateRect (hwnd, NULL, TRUE);

			return result;
		}
	}

	return CallWindowProcW (wnd_proc, hwnd, msg, wparam, lparam);
}

LRESULT CALLBACK theme_rebar_subclassproc (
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

		case WM_CTLCOLOREDIT:
		{
			HDC hdc = (HDC)wparam;

			SetBkMode (hdc, TRANSPARENT);
			SetTextColor (hdc, WND_TEXT_CLR);
			SetDCBrushColor (hdc, WND_BACKGROUND2_CLR);

			return (LRESULT)GetStockObject (DC_BRUSH);
		}

		case WM_CTLCOLORSTATIC:
		{
			HDC hdc = (HDC)wparam;

			SetBkMode (hdc, TRANSPARENT);
			SetTextColor (hdc, WND_TEXT_CLR);
			SetBkColor (hdc, WND_BACKGROUND_CLR);

			return (LRESULT)theme_bg_brush;
		}
	}

	return CallWindowProcW (wnd_proc, hwnd, msg, wparam, lparam);
}

// check boxes and radio buttons use the Windows accent color whatever View > Style > Use accent
// color says; high contrast and a system without GDI+ keep the graphic of Windows

// state_id as the visual style counts them (CBS_* / RBS_*: normal, hot, pressed and disabled for
// unchecked, checked and mixed each)
static VOID theme_drawcheckglyph_gdip (
	_In_ PVOID graphics,
	_In_ FLOAT x,
	_In_ FLOAT y,
	_In_ FLOAT size,
	_In_ INT part_id,
	_In_ INT state_id,
	_In_ BOOLEAN is_dark,
	_In_ FLOAT scale,
	_In_ COLORREF accent_clr
)
{
	PVOID path = NULL;
	PVOID brush = NULL;
	PVOID pen = NULL;
	FLOAT points[6] = {0};
	COLORREF base_clr;
	COLORREF border_clr;
	COLORREF fill_clr;
	COLORREF mark_clr;
	COLORREF disabled_clr;
	FLOAT pen_width;
	FLOAT inset;
	FLOAT d;
	FLOAT r;
	FLOAT dot;
	INT kind;
	INT look;

	if (state_id < CBS_UNCHECKEDNORMAL || state_id > CBS_MIXEDDISABLED)
		state_id = CBS_UNCHECKEDNORMAL;

	kind = (state_id - 1) / 4; // 0 unchecked, 1 checked, 2 mixed
	look = (state_id - 1) % 4; // 0 normal, 1 hot, 2 pressed, 3 disabled

	base_clr = is_dark ? RGB (0x1F, 0x1F, 0x1F) : RGB (0xFF, 0xFF, 0xFF);
	border_clr = is_dark ? RGB (0x9D, 0x9D, 0x9D) : RGB (0x8A, 0x8A, 0x8A);
	disabled_clr = is_dark ? RGB (0x5A, 0x5A, 0x5A) : RGB (0xC5, 0xC5, 0xC5);

	if (look == 3)
	{
		fill_clr = kind ? disabled_clr : base_clr;
		border_clr = disabled_clr;
		mark_clr = is_dark ? RGB (0xA0, 0xA0, 0xA0) : RGB (0xFF, 0xFF, 0xFF);
	}
	else if (kind == 0)
	{
		fill_clr = r_dc_mixcolor (base_clr, border_clr, look * 10);
		mark_clr = fill_clr;
	}
	else
	{
		fill_clr = r_dc_mixcolor (accent_clr, base_clr, look * 10);
		border_clr = fill_clr;
		mark_clr = r_dc_getcolorbrightness (fill_clr); // black on a very light accent
	}

	// the border runs inside the square
	pen_width = max (scale, 1.0f);
	inset = pen_width / 2.0f;
	d = size - pen_width;

	if (r_gdip.CreatePath (0, &path) != 0)
		return;

	if (part_id == BP_RADIOBUTTON)
	{
		r_gdip.AddPathEllipse (path, x + inset, y + inset, d, d);
	}
	else
	{
		r = min (3.0f * scale, d / 2.0f) * 2.0f; // diameter of the corners

		r_gdip.AddPathArc (path, x + inset, y + inset, r, r, 180.0f, 90.0f);
		r_gdip.AddPathArc (path, x + inset + d - r, y + inset, r, r, 270.0f, 90.0f);
		r_gdip.AddPathArc (path, x + inset + d - r, y + inset + d - r, r, r, 0.0f, 90.0f);
		r_gdip.AddPathArc (path, x + inset, y + inset + d - r, r, r, 90.0f, 90.0f);
		r_gdip.ClosePathFigure (path);
	}

	if (r_gdip.CreateSolidFill (R_ARGB (fill_clr), &brush) == 0)
	{
		r_gdip.FillPath (graphics, brush, path);
		r_gdip.DelBrush (brush);
	}

	if (r_gdip.CreatePen1 (R_ARGB (border_clr), pen_width, 2, &pen) == 0) // UnitPixel
	{
		r_gdip.DrawPath (graphics, pen, path);
		r_gdip.DelPen (pen);
	}

	r_gdip.DeletePath (path);

	if (kind == 0)
		return;

	if (part_id == BP_RADIOBUTTON)
	{
		dot = size * ((look == 1) ? 0.5f : (look == 2) ? 0.3f : 0.4f);

		if (r_gdip.CreatePath (0, &path) == 0)
		{
			r_gdip.AddPathEllipse (path, x + (size - dot) / 2.0f, y + (size - dot) / 2.0f, dot, dot);

			if (r_gdip.CreateSolidFill (R_ARGB (mark_clr), &brush) == 0)
			{
				r_gdip.FillPath (graphics, brush, path);
				r_gdip.DelBrush (brush);
			}

			r_gdip.DeletePath (path);
		}

		return;
	}

	if (kind == 1)
	{
		points[0] = x + size * 0.25f;
		points[1] = y + size * 0.52f;
		points[2] = x + size * 0.42f;
		points[3] = y + size * 0.69f;
		points[4] = x + size * 0.75f;
		points[5] = y + size * 0.33f;
	}
	else
	{
		points[0] = x + size * 0.28f;
		points[1] = y + size * 0.5f;
		points[2] = x + size * 0.72f;
		points[3] = y + size * 0.5f;
	}

	if (r_gdip.CreatePen1 (R_ARGB (mark_clr), max (size / 8.0f, 1.0f), 2, &pen) == 0) // UnitPixel
	{
		r_gdip.SetPenLineCap (pen, 2, 2, 2); // LineCapRound, LineCapRound, DashCapRound
		r_gdip.SetPenLineJoin (pen, 2); // LineJoinRound

		r_gdip.DrawLines (graphics, pen, points, (kind == 1) ? 3 : 2);

		r_gdip.DelPen (pen);
	}
}

BOOLEAN theme_drawcheckglyph_ex (
	_In_ HDC hdc,
	_In_ LPCRECT rect,
	_In_ INT part_id,
	_In_ INT state_id,
	_In_ BOOLEAN is_dark,
	_In_ LONG dpi_value,
	_In_ COLORREF accent_clr
)
{
	PVOID graphics = NULL;
	LONG size;

	if (r_theme_ishighcontrast () || !r_dc_initgdiplus ())
		return FALSE;

	if (r_gdip.CreateFromHDC (hdc, &graphics) != 0)
		return FALSE;

	r_gdip.SetSmoothingMode (graphics, 4); // SmoothingModeAntiAlias
	r_gdip.SetPixelOffsetMode (graphics, 4); // PixelOffsetModeHalf

	size = min (r_calc_rectwidth (rect), r_calc_rectheight (rect));

	theme_drawcheckglyph_gdip (graphics, (FLOAT)rect->left, (FLOAT)(rect->top + (r_calc_rectheight (rect) - size) / 2), (FLOAT)size, part_id, state_id, is_dark, (FLOAT)dpi_value / 96.0f, accent_clr);

	r_gdip.DeleteGraphics (graphics);

	return TRUE;
}

static BOOLEAN theme_drawcheckglyph (
	_In_ HDC hdc,
	_In_ LPCRECT rect,
	_In_ INT part_id,
	_In_ INT state_id,
	_In_ BOOLEAN is_dark,
	_In_ LONG dpi_value
)
{
	return theme_drawcheckglyph_ex (hdc, rect, part_id, state_id, is_dark, dpi_value, WND_ACCENT_CLR);
}

static HIMAGELIST theme_createcheckimagelist (
	_In_ HWND hwnd,
	_In_ BOOLEAN is_dark
)
{
	SIZE size = {0};
	HIMAGELIST himl;
	HBITMAP hbitmap;
	HTHEME htheme;
	PVOID graphics = NULL;
	PVOID bitmap = NULL;
	PVOID bits;
	LONG dpi_value;
	LONG glyph;
	LONG cx;
	LONG cy;
	BOOLEAN is_drawn = FALSE;

	dpi_value = r_dc_getwindowdpi (hwnd);

	cx = r_dc_getsystemmetrics (SM_CXSMICON, dpi_value);
	cy = r_dc_getsystemmetrics (SM_CYSMICON, dpi_value);

	htheme = r_dc_openthemedata (hwnd, VSCLASS_BUTTON, dpi_value);

	if (htheme)
	{
		GetThemePartSize (htheme, NULL, BP_CHECKBOX, CBS_UNCHECKEDNORMAL, NULL, TS_DRAW, &size);

		CloseThemeData (htheme);
	}

	glyph = size.cx ? size.cx : r_dc_getdpi (13, dpi_value);
	glyph = min (glyph, min (cx, cy));

	himl = ImageList_Create (cx, cy, ILC_COLOR32, 2, 0);

	if (!himl)
		return NULL;

	// both images side by side in one bitmap, ImageList_Add cuts it by the cell width; a dib
	// section starts zeroed, i.e. transparent
	hbitmap = r_dc_createbitmap (NULL, 2 * cx, cy, &bits);

	if (hbitmap)
	{
		// straight (not premultiplied) alpha, like the images of the resources (32bppBGRA)
		if (r_gdip.CreateBitmapFromScan0 (2 * cx, cy, 2 * cx * 4, 0x0026200A, bits, &bitmap) == 0) // PixelFormat32bppARGB
		{
			if (r_gdip.GetImageGraphicsContext (bitmap, &graphics) == 0)
			{
				r_gdip.SetSmoothingMode (graphics, 4); // SmoothingModeAntiAlias
				r_gdip.SetPixelOffsetMode (graphics, 4); // PixelOffsetModeHalf

				for (INT i = 0; i < 2; i++)
				{
					theme_drawcheckglyph_gdip (
						graphics,
						(FLOAT)(i * cx + (cx - glyph) / 2),
						(FLOAT)((cy - glyph) / 2),
						(FLOAT)glyph,
						BP_CHECKBOX,
						i ? CBS_CHECKEDNORMAL : CBS_UNCHECKEDNORMAL,
						is_dark,
						(FLOAT)dpi_value / 96.0f,
						WND_ACCENT_CLR
					);
				}

				r_gdip.DeleteGraphics (graphics);

				is_drawn = TRUE;
			}

			r_gdip.DisposeImage (bitmap);
		}

		if (is_drawn && ImageList_Add (himl, hbitmap, NULL) == INT_ERROR)
			is_drawn = FALSE;

		DeleteObject (hbitmap);
	}

	if (!is_drawn)
	{
		ImageList_Destroy (himl);

		return NULL;
	}

	return himl;
}

// puts the own state images into a list with LVS_EX_CHECKBOXES. The control makes its own again
// when it gets the style or the visual style changes, so this runs after those as well
// (theme_listview_checkbox_subclassproc). High contrast and a system without GDI+ keep the images
// of the control.
//
// Ownership (Windows 11, comctl32 6): whatever state list the control holds is the control's.
// Despite LVS_SHAREIMAGELISTS it destroys it when it builds its own again (WM_THEMECHANGED,
// SetWindowTheme, WM_SYSCOLORCHANGE, check boxes off/on) and on WM_NCDESTROY. Only the list
// LVM_SETIMAGELIST hands back is ours to destroy; context->himl is just the handle last put in,
// for comparing, and is never destroyed here. Destroying it as well would free it twice, and
// since the address is reused at once, that would hit the check box images of another list.
static VOID theme_listview_setcheckboxes (
	_In_ HWND hwnd,
	_In_ PR_THEME_LISTCHECK context
)
{
	HIMAGELIST himl_old;
	HIMAGELIST himl;

	if (!(SendMessageW (hwnd, LVM_GETEXTENDEDLISTVIEWSTYLE, 0, 0) & LVS_EX_CHECKBOXES))
		return;

	if (r_theme_ishighcontrast () || !r_dc_initgdiplus ())
	{
		// High contrast switched on while the own images are in. The control makes its
		// own again on a visual style change and destroys the own ones itself (the subclass
		// below sees context->himl unset and leaves its images)
		himl = context->himl;

		if (himl && (HIMAGELIST)SendMessageW (hwnd, LVM_GETIMAGELIST, LVSIL_STATE, 0) == himl)
		{
			context->himl = NULL;

			SendMessageW (hwnd, WM_THEMECHANGED, 0, 0);

			if ((HIMAGELIST)SendMessageW (hwnd, LVM_GETIMAGELIST, LVSIL_STATE, 0) == himl)
				context->himl = himl; // the control kept them

			InvalidateRect (hwnd, NULL, FALSE);
		}

		return;
	}

	himl = theme_createcheckimagelist (hwnd, context->is_dark);

	if (!himl)
		return;

	himl_old = (HIMAGELIST)SendMessageW (hwnd, LVM_SETIMAGELIST, LVSIL_STATE, (LPARAM)himl);

	// the one taken out (the control's own or the previous own one) is held by nobody else; an own
	// one the control had replaced meanwhile it has destroyed already (see above)
	if (himl_old)
		ImageList_Destroy (himl_old);

	context->himl = himl;

	InvalidateRect (hwnd, NULL, FALSE);
}

static LRESULT CALLBACK theme_listview_checkbox_subclassproc (
	_In_ HWND hwnd,
	_In_ UINT msg,
	_In_ WPARAM wparam,
	_In_ LPARAM lparam,
	_In_ UINT_PTR subclass_id,
	_In_ DWORD_PTR ref_data
)
{
	PR_THEME_LISTCHECK context;
	HIMAGELIST himl;
	LRESULT result;

	context = (PR_THEME_LISTCHECK)ref_data;

	switch (msg)
	{
		case LVM_SETEXTENDEDLISTVIEWSTYLE:
		case WM_THEMECHANGED:
		case WM_DPICHANGED_AFTERPARENT:
		{
			result = DefSubclassProc (hwnd, msg, wparam, lparam);

			himl = (HIMAGELIST)SendMessageW (hwnd, LVM_GETIMAGELIST, LVSIL_STATE, 0);

			if (msg == LVM_SETEXTENDEDLISTVIEWSTYLE && !(SendMessageW (hwnd, LVM_GETEXTENDEDLISTVIEWSTYLE, 0, 0) & LVS_EX_CHECKBOXES))
			{
				// without the check boxes the control drops its state images and destroys them
				if (himl != context->himl)
					context->himl = NULL;
			}
			else if (msg != LVM_SETEXTENDEDLISTVIEWSTYLE || himl != context->himl)
			{
				// (another extended style alone keeps the own images)
				theme_listview_setcheckboxes (hwnd, context);
			}

			return result;
		}

		case WM_NCDESTROY:
		{
			// the control destroys the state images it holds itself (see theme_listview_setcheckboxes)
			r_mem_free (context);

			RemoveWindowSubclass (hwnd, &theme_listview_checkbox_subclassproc, subclass_id);

			break;
		}
	}

	return DefSubclassProc (hwnd, msg, wparam, lparam);
}

VOID theme_listview_initcheckboxes (
	_In_ HWND hwnd,
	_In_ BOOLEAN is_dark
)
{
	PR_THEME_LISTCHECK context;
	DWORD_PTR ref_data = 0;

	if (GetWindowSubclass (hwnd, &theme_listview_checkbox_subclassproc, R_THEME_CHECKBOX_SUBCLASS_ID, &ref_data) && ref_data)
	{
		context = (PR_THEME_LISTCHECK)ref_data;
	}
	else
	{
		context = r_mem_allocate (sizeof (R_THEME_LISTCHECK));

		SetWindowSubclass (hwnd, &theme_listview_checkbox_subclassproc, R_THEME_CHECKBOX_SUBCLASS_ID, (DWORD_PTR)context);
	}

	context->is_dark = is_dark;

	theme_listview_setcheckboxes (hwnd, context);
}

BOOL CALLBACK theme_listview_refreshcheckboxes (
	_In_ HWND hwnd,
	_In_ LPARAM lparam
)
{
	DWORD_PTR ref_data = 0;

	UNREFERENCED_PARAMETER (lparam);

	if (GetWindowSubclass (hwnd, &theme_listview_checkbox_subclassproc, R_THEME_CHECKBOX_SUBCLASS_ID, &ref_data) && ref_data)
		theme_listview_setcheckboxes (hwnd, (PR_THEME_LISTCHECK)ref_data);

	return TRUE;
}

BOOL CALLBACK theme_forwardsyscolorchange (
	_In_ HWND hwnd,
	_In_ LPARAM lparam
)
{
	UNREFERENCED_PARAMETER (lparam);

	// EnumChildWindows reaches the controls of the pages of the options as well; a page itself
	// (WS_CHILD) does nothing more with it in theme_subclassproc
	SendMessageW (hwnd, WM_SYSCOLORCHANGE, 0, 0);

	return TRUE;
}

ULONG theme_getbuttondrawstyle (
	_In_ HWND hwnd,
	_In_ LONG_PTR style
)
{
	ULONG flags = DT_LEFT; // DT_LEFT is 0

	switch (style & BS_TYPEMASK)
	{
		case BS_PUSHBUTTON:
		case BS_DEFPUSHBUTTON:
		case BS_SPLITBUTTON:
		case BS_DEFSPLITBUTTON:
		{
			style |= BS_CENTER | DT_VCENTER;
			break;
		}
	}

	flags |= (style & BS_MULTILINE) ? DT_WORDBREAK : DT_SINGLELINE;
	flags |= ((style & BS_CENTER) == BS_CENTER) ? DT_CENTER : (style & BS_RIGHT) ? DT_RIGHT : 0;
	flags |= ((style & BS_VCENTER) == BS_VCENTER) ? DT_VCENTER : (style & BS_BOTTOM) ? DT_BOTTOM : 0;
	flags |= (r_ctrl_getuistate (hwnd, 0) & UISF_HIDEACCEL) ? DT_HIDEPREFIX : 0;

	if (!(style & BS_MULTILINE) && !(style & BS_BOTTOM) && !(style & BS_TOP))
		flags |= DT_VCENTER;

	return flags;
}

// device pixels, not scaled
#define THEME_CHECK_TEXT_GAP 4

LONG theme_getchecktextoffset (
	_In_ HWND hwnd
)
{
	SIZE size = {0};
	HTHEME htheme;
	LONG dpi_value;

	dpi_value = r_dc_getwindowdpi (hwnd);

	htheme = r_dc_openthemedata (hwnd, VSCLASS_BUTTON, dpi_value);

	if (htheme)
	{
		GetThemePartSize (htheme, NULL, BP_CHECKBOX, CBS_UNCHECKEDNORMAL, NULL, TS_DRAW, &size);

		CloseThemeData (htheme);
	}

	return ((size.cx > 0) ? size.cx : r_dc_getdpi (13, dpi_value)) + THEME_CHECK_TEXT_GAP;
}

VOID theme_rendercheckbox (
	_In_ LPNMCUSTOMDRAW draw_info,
	_In_ HTHEME htheme,
	_In_ HDC hdc,
	_In_ PR_STRING string,
	_In_ INT part_id,
	_In_ INT state_id,
	_In_ LONG_PTR style,
	_In_ BOOLEAN is_dark
)
{
	LOGFONT lf = {0};
	RECT rect_text = {0};
	RECT rect_focus;
	RECT rect_client;
	RECT rect_bg;
	SIZE size = {0};
	HFONT hold_font = NULL;
	HFONT hfont = NULL;
	COLORREF clr_text;
	ULONG flags;
	HRESULT status;
	BOOLEAN is_focus;

	if (SUCCEEDED (GetThemeFont (htheme, hdc, part_id, state_id, TMT_FONT, &lf)))
		hfont = r_dc_getcachedfont (&lf);

	if (!hfont)
		hfont = r_ctrl_getfont (draw_info->hdr.hwndFrom, 0);

	if (hfont)
		hold_font = SelectObject (hdc, hfont);

	status = GetThemeBackgroundContentRect (htheme, hdc, part_id, state_id, &draw_info->rc, &rect_text);

	if (FAILED (status))
		rect_text = draw_info->rc;

	rect_bg = draw_info->rc;

	GetThemePartSize (htheme, hdc, part_id, state_id, NULL, TS_DRAW, &size);

	flags = theme_getbuttondrawstyle (draw_info->hdr.hwndFrom, style);

	if (flags & DT_SINGLELINE)
		rect_bg.top += (r_calc_rectheight (&rect_text) - size.cy) / 2;

	rect_bg.bottom = rect_bg.top + size.cy;
	rect_bg.right = rect_bg.left + size.cx;

	rect_text.left = rect_bg.right + THEME_CHECK_TEXT_GAP;

	rect_client = draw_info->rc;

	DrawThemeParentBackground (draw_info->hdr.hwndFrom, hdc, &rect_client);

	if (!theme_drawcheckglyph (hdc, &rect_bg, part_id, state_id, is_dark, r_dc_getwindowdpi (draw_info->hdr.hwndFrom)))
		DrawThemeBackground (htheme, hdc, part_id, state_id, &rect_bg, NULL);

	if (is_dark)
	{
		clr_text = style & WS_DISABLED ? WND_GRAYTEXT_CLR : WND_TEXT_CLR;
	}
	else
	{
		// 0: the text color of the visual style
		clr_text = 0;
	}

	// CDIS_FOCUS, not BST_FOCUS: that is a button state (BM_GETSTATE) with the value of CDIS_CHECKED in
	// the custom draw item state
	is_focus = (draw_info->uItemState & CDIS_FOCUS) && !(r_ctrl_getuistate (draw_info->hdr.hwndFrom, 0) & UISF_HIDEFOCUS);

	r_dc_drawtext (htheme, hdc, &string->sr, &rect_text, part_id, state_id, flags, clr_text);

	if (is_focus)
	{
		r_dc_drawtext (htheme, hdc, &string->sr, &rect_text, part_id, state_id, flags | DTT_CALCRECT, clr_text);

		rect_focus = rect_text;

		// a pixel of room on either side, so the frame leaves the first letter whole
		InflateRect (&rect_focus, r_dc_getdpi (1, r_dc_getwindowdpi (draw_info->hdr.hwndFrom)), -GetSystemMetrics (SM_CYEDGE));

		DrawFocusRect (hdc, &rect_focus);
	}

	// the font is the cache's (r_dc_getcachedfont), so it only has to be deselected
	if (hold_font)
		SelectObject (hdc, hold_font);
}

VOID theme_paintcheckbox (
	_In_ LPNMCUSTOMDRAW draw_info,
	_In_ HTHEME htheme,
	_In_ PR_STRING string,
	_In_ INT part_id,
	_In_ INT state_id,
	_In_ LONG_PTR style,
	_In_ BOOLEAN is_dark
)
{
	BP_ANIMATIONPARAMS anim_params = {0};
	HANIMATIONBUFFER hanimation;
	HDC hdc_from = NULL;
	HDC hdc_to = NULL;

	if (BufferedPaintRenderAnimation (draw_info->hdr.hwndFrom, draw_info->hdc))
		return;

	anim_params.cbSize = sizeof (BP_ANIMATIONPARAMS);
	anim_params.style = BPAS_LINEAR;

	GetThemeTransitionDuration (htheme, part_id, state_id, state_id, TMT_TRANSITIONDURATIONS, &anim_params.dwDuration);

	hanimation = BeginBufferedAnimation (draw_info->hdr.hwndFrom, draw_info->hdc, &draw_info->rc, BPBF_COMPATIBLEBITMAP, NULL, &anim_params, &hdc_from, &hdc_to);

	if (hanimation)
	{
		if (hdc_from)
			theme_rendercheckbox (draw_info, htheme, hdc_from, string, part_id, state_id, style, is_dark);

		if (hdc_to)
			theme_rendercheckbox (draw_info, htheme, hdc_to, string, part_id, state_id, style, is_dark);

		EndBufferedAnimation (hanimation, TRUE);
	}
	else
	{
		theme_rendercheckbox (draw_info, htheme, draw_info->hdc, string, part_id, state_id, style, is_dark);
	}
}

#define THEME_DISABLED_ICON_ALPHA 82

static VOID theme_drawbuttonicon (
	_In_ HDC hdc,
	_In_ HICON hicon,
	_In_ LONG x,
	_In_ LONG y,
	_In_ LONG width,
	_In_ LONG height,
	_In_ BOOLEAN is_faded,
	_In_ COLORREF face_clr
)
{
	BLENDFUNCTION blend = {AC_SRC_OVER, 0, THEME_DISABLED_ICON_ALPHA, 0};
	RECT rect;
	HGDIOBJ hold_bitmap;
	HBITMAP hbitmap;
	HDC hdc_mem;

	if (is_faded)
	{
		hdc_mem = CreateCompatibleDC (hdc);

		if (hdc_mem)
		{
			hbitmap = CreateCompatibleBitmap (hdc, width, height);

			if (hbitmap)
			{
				hold_bitmap = SelectObject (hdc_mem, hbitmap);

				SetRect (&rect, 0, 0, width, height);

				r_dc_fillrect (hdc_mem, &rect, face_clr);

				DrawIconEx (hdc_mem, 0, 0, hicon, width, height, 0, NULL, DI_NORMAL);

				AlphaBlend (hdc, x, y, width, height, hdc_mem, 0, 0, width, height, blend);

				SelectObject (hdc_mem, hold_bitmap);
				DeleteObject (hbitmap);
				DeleteDC (hdc_mem);

				return;
			}

			DeleteDC (hdc_mem);
		}
	}

	DrawIconEx (hdc, x, y, hicon, width, height, 0, NULL, DI_NORMAL);
}

VOID theme_drawicon (
	_In_ LPNMCUSTOMDRAW draw_info,
	_In_ PR_STRING string,
	_In_ HICON hicon,
	_In_ LPCRECT rect,
	_In_ LONG dpi_value,
	_In_ BOOLEAN is_faded,
	_In_ COLORREF face_clr
)
{
	BUTTON_IMAGELIST btn_imagelist = {0};
	ICONINFO ii = {0};
	BITMAP bmp = {0};
	SIZE size = {0};

	size.cx = r_dc_getsystemmetrics (SM_CXSMICON, dpi_value);
	size.cy = r_dc_getsystemmetrics (SM_CYSMICON, dpi_value);

	if (GetIconInfo (hicon, &ii))
	{
		if (ii.hbmColor)
		{
			if (GetObjectW (ii.hbmColor, sizeof (BITMAP), &bmp))
			{
				size.cx = bmp.bmWidth;
				size.cy = bmp.bmHeight;
			}
		}
		else if (ii.hbmMask)
		{
			if (GetObjectW (ii.hbmMask, sizeof (BITMAP), &bmp))
			{
				size.cx = bmp.bmWidth;
				size.cy = bmp.bmHeight / 2;
			}
		}

		SAFE_DELETE_OBJECT (ii.hbmColor);
		SAFE_DELETE_OBJECT (ii.hbmMask);

		theme_drawbuttonicon (
			draw_info->hdc,
			hicon,
			r_str_getlength2 (&string->sr) > 1 ? rect->left + (size.cx / 2) : rect->left + (r_calc_rectwidth (rect) - size.cx) / 2,
			rect->top + (r_calc_rectheight (rect) - size.cy) / 2,
			size.cx,
			size.cy,
			is_faded,
			face_clr
		);
	}
	else
	{
		if (r_ctrl_getbuttonimagelist (draw_info->hdr.hwndFrom, 0, &btn_imagelist) && btn_imagelist.himl)
		{
			ImageList_GetIconSize (btn_imagelist.himl, &size.cx, &size.cy);

			r_imagelist_draw (
				btn_imagelist.himl,
				0,
				draw_info->hdc,
				r_str_getlength2 (&string->sr) > 1 ? rect->left + (size.cx / 2) : rect->left + (r_calc_rectwidth (rect) - size.cx) / 2,
				rect->top + (r_calc_rectheight (rect) - size.cy) / 2,
				size.cx,
				size.cy,
				0,
				0,
				ILD_NORMAL,
				TRUE
			);
		}
	}
}

VOID theme_drawsplitglyph (
	_In_ const PBUTTON_SPLITINFO split_info,
	_In_ HDC hdc,
	_Inout_ LPRECT rect,
	_In_ LONG dpi_value
)
{
	RECT dropdown_rect;
	LOGFONTW logfont = {0};
	HFONT old_font;
	HFONT hfont;
	INT width;
	INT height;

	dropdown_rect = *rect;

	// The dropdown takes priority if the client rect is too small, it will only have a dropdown
	if (split_info->uSplitStyle & BCSS_ALIGNLEFT)
	{
		dropdown_rect.right = min (rect->left + split_info->size.cx, rect->right);

		rect->right += r_dc_getdpi (8, dpi_value);
	}
	else
	{
		dropdown_rect.left = max (rect->right - split_info->size.cy, rect->left);

		rect->left -= r_dc_getdpi (8, dpi_value);
	}

	if (split_info->mask & BCSIF_IMAGE)
	{
		// When the glyph is an image list, Windows is very buggy with BCSS_STRETCH,
		// positions it weirdly and doesn't even stretch it, but instead extends the
		// image, leaking into other images in the list (or black if none). Instead,
		// we'll ignore this and just position it at center as without BCSS_STRETCH.
		if (!ImageList_GetIconSize (split_info->himlGlyph, &width, &height))
			return;

		ImageList_Draw (
			split_info->himlGlyph,
			0,
			hdc,
			rect->left + (r_calc_rectwidth (rect) - width) / 2,
			rect->top + (r_calc_rectheight (rect) - height) / 2,
			ILD_NORMAL
		);
	}
	else if (split_info->size.cy >= 0)
	{
		logfont.lfQuality = ANTIALIASED_QUALITY;
		logfont.lfCharSet = SYMBOL_CHARSET;
		logfont.lfWeight = FW_NORMAL;

		r_str_copy (logfont.lfFaceName, RTL_NUMBER_OF (logfont.lfFaceName), L"Marlett");

		if (split_info->size.cy)
		{
			// BCSS_STRETCH preserves aspect ratio, uses minimum as size
			if (split_info->uSplitStyle & BCSS_STRETCH)
			{
				logfont.lfHeight = min (split_info->size.cx, split_info->size.cy);
			}
			else
			{
				logfont.lfWidth = split_info->size.cx;
				logfont.lfHeight = split_info->size.cy;
			}
		}
		else
		{
			logfont.lfHeight = split_info->size.cx;
		}

		hfont = r_dc_getcachedfont (&logfont);

		if (hfont)
		{
			SetBkMode (hdc, TRANSPARENT);
			SetTextColor (hdc, WND_TEXT_CLR);

			old_font = SelectObject (hdc, hfont);

			dropdown_rect.top = r_dc_getdpi (2, dpi_value);
			dropdown_rect.left -= r_dc_getdpi (10, dpi_value);

			DrawTextW (hdc, L"u", 1, &dropdown_rect, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOCLIP | DT_NOPREFIX);

			SelectObject (hdc, old_font);
		}
	}
}

// the light theme leaves the face and the caption of a menu button to Windows (centered left of the
// chevron through the text margin) and draws the chevron after it (CDDS_POSTPAINT); the dark theme
// draws all of it in theme_drawbutton
BOOLEAN theme_ismenubutton (
	_In_ HWND hwnd
)
{
	return (GetPropW (hwnd, L"r_menubutton") != NULL);
}

static VOID theme_getmenubuttonarrow (
	_In_ LPCRECT client_rect,
	_In_ LONG dpi_value,
	_Out_ LPRECT arrow_rect
)
{
	*arrow_rect = *client_rect;

	arrow_rect->right -= r_dc_getdpi (4, dpi_value);
	arrow_rect->left = arrow_rect->right - r_dc_getdpi (R_MENUBUTTON_ARROW, dpi_value);
}

VOID theme_setmenubutton (
	_In_ HWND hctrl,
	_In_ LONG dpi_value
)
{
	RECT rect;
	LONG padding;

	SetPropW (hctrl, L"r_menubutton", (HANDLE)1);

	padding = r_dc_getdpi (4, dpi_value);

	SetRect (&rect, padding, 0, padding + r_dc_getdpi (R_MENUBUTTON_ARROW, dpi_value), 0);

	SendMessageW (hctrl, BCM_SETTEXTMARGIN, 0, (LPARAM)&rect);

	InvalidateRect (hctrl, NULL, TRUE);
}

LRESULT theme_drawmenubuttonlight (
	_In_ LPNMCUSTOMDRAW draw_info
)
{
	RECT client_rect;
	RECT arrow_rect;
	HTHEME htheme;
	COLORREF clr;
	LONG dpi_value;
	BOOLEAN is_enabled;

	if (draw_info->dwDrawStage == CDDS_PREPAINT)
		return CDRF_NOTIFYPOSTPAINT;

	if (draw_info->dwDrawStage != CDDS_POSTPAINT)
		return CDRF_DODEFAULT;

	dpi_value = r_dc_getwindowdpi (draw_info->hdr.hwndFrom);
	is_enabled = !!IsWindowEnabled (draw_info->hdr.hwndFrom);

	clr = GetSysColor (is_enabled ? COLOR_BTNTEXT : COLOR_GRAYTEXT);

	if (!r_theme_ishighcontrast ())
	{
		htheme = r_dc_openthemedata (draw_info->hdr.hwndFrom, VSCLASS_BUTTON, dpi_value);

		if (htheme)
		{
			if (FAILED (GetThemeColor (htheme, BP_PUSHBUTTON, is_enabled ? PBS_NORMAL : PBS_DISABLED, TMT_TEXTCOLOR, &clr)))
				clr = GetSysColor (is_enabled ? COLOR_BTNTEXT : COLOR_GRAYTEXT);

			CloseThemeData (htheme);
		}
	}

	GetClientRect (draw_info->hdr.hwndFrom, &client_rect);

	theme_getmenubuttonarrow (&client_rect, dpi_value, &arrow_rect);

	theme_drawchevron (draw_info->hdc, &arrow_rect, R_CHEVRON_DOWN, clr, dpi_value);

	return CDRF_DODEFAULT;
}

BOOLEAN theme_isflatbutton (
	_In_ HWND hwnd
)
{
	return (GetPropW (hwnd, L"r_flat") != NULL);
}

LRESULT theme_drawflatbutton (
	_In_ LPNMCUSTOMDRAW draw_info
)
{
	HICON hicon;
	ICONINFO icon_info = {0};
	BITMAP bitmap = {0};
	COLORREF clr = 0;
	BOOLEAN is_fill = FALSE;
	LONG icon_width = 0;
	LONG icon_height = 0;
	LONG offset = 0;

	if (draw_info->dwDrawStage != CDDS_PREPAINT)
		return CDRF_DODEFAULT;

	DrawThemeParentBackground (draw_info->hdr.hwndFrom, draw_info->hdc, NULL);

	if ((draw_info->uItemState & (CDIS_SELECTED | CDIS_HOT)) && !(draw_info->uItemState & CDIS_DISABLED))
	{
		is_fill = TRUE;

		if (r_theme_isenabled ())
		{
			clr = WND_HOT_CLR;
		}
		else if (r_theme_ishighcontrast ())
		{
			clr = GetSysColor (COLOR_HIGHLIGHT);
		}
		else
		{
			clr = theme_getlightshade ((draw_info->uItemState & CDIS_SELECTED) ? R_THEME_LIGHT_PRESSED : R_THEME_LIGHT_HOT);
		}
	}

	if (is_fill)
		r_dc_fillrect (draw_info->hdc, &draw_info->rc, clr);

	hicon = r_ctrl_geticon (draw_info->hdr.hwndFrom, 0);

	if (hicon && GetIconInfo (hicon, &icon_info))
	{
		if (icon_info.hbmColor && GetObjectW (icon_info.hbmColor, sizeof (bitmap), &bitmap))
		{
			icon_width = bitmap.bmWidth;
			icon_height = bitmap.bmHeight;
		}

		SAFE_DELETE_OBJECT (icon_info.hbmColor);
		SAFE_DELETE_OBJECT (icon_info.hbmMask);
	}

	if (hicon && icon_width && icon_height)
	{
		if (draw_info->uItemState & CDIS_SELECTED)
			offset = 1;

		DrawIconEx (
			draw_info->hdc,
			draw_info->rc.left + (r_calc_rectwidth (&draw_info->rc) - icon_width) / 2 + offset,
			draw_info->rc.top + (r_calc_rectheight (&draw_info->rc) - icon_height) / 2 + offset,
			hicon,
			icon_width,
			icon_height,
			0,
			NULL,
			DI_NORMAL
		);
	}

	if ((draw_info->uItemState & CDIS_FOCUS) && (draw_info->uItemState & CDIS_SHOWKEYBOARDCUES))
		DrawFocusRect (draw_info->hdc, &draw_info->rc);

	return CDRF_SKIPDEFAULT;
}

BOOLEAN theme_islinkbutton (
	_In_ HWND hwnd
)
{
	return (GetPropW (hwnd, L"r_link") != NULL);
}

// the link colors of Windows 11 with its blue accent
COLORREF theme_getlinkcolor (
	_In_ BOOLEAN is_dark
)
{
	return is_dark ? RGB (0x99, 0xEB, 0xFF) : RGB (0x00, 0x5F, 0xB8);
}

LRESULT theme_drawlinkbutton (
	_In_ LPNMCUSTOMDRAW draw_info
)
{
	R_THEME_DIALOGCOLORS colors;
	LOGFONTW lf = {0};
	PR_STRING string;
	HGDIOBJ hold_font = NULL;
	HFONT hfont;
	HFONT hfont_underline = NULL;
	COLORREF hint_fill;
	COLORREF hint_border;
	COLORREF hint_text;
	COLORREF fill_clr;
	COLORREF text_clr;
	RECT rect;

	if (draw_info->dwDrawStage != CDDS_PREPAINT)
		return CDRF_DODEFAULT;

	theme_getdialogcolors (&colors);

	rect = draw_info->rc;

	if ((ULONG_PTR)GetPropW (draw_info->hdr.hwndFrom, L"r_link") == R_LINK_ONHINT)
	{
		theme_gethintcolors (&hint_fill, &hint_border, &hint_text);

		fill_clr = hint_fill;
	}
	else
	{
		fill_clr = colors.bg;
	}

	r_dc_fillrect (draw_info->hdc, &rect, fill_clr);

	if (draw_info->uItemState & CDIS_DISABLED)
	{
		text_clr = colors.gray;
	}
	else if (r_theme_ishighcontrast ())
	{
		text_clr = GetSysColor (COLOR_HOTLIGHT);
	}
	else
	{
		text_clr = theme_getlinkcolor (r_theme_isenabled ());
	}

	hfont = (HFONT)SendMessageW (draw_info->hdr.hwndFrom, WM_GETFONT, 0, 0);

	if (hfont && (draw_info->uItemState & (CDIS_HOT | CDIS_SELECTED)) && GetObjectW (hfont, sizeof (lf), &lf))
	{
		lf.lfUnderline = TRUE;

		hfont_underline = r_dc_getcachedfont (&lf);
	}

	if (hfont_underline)
	{
		hold_font = SelectObject (draw_info->hdc, hfont_underline);
	}
	else if (hfont)
	{
		hold_font = SelectObject (draw_info->hdc, hfont);
	}

	string = r_ctrl_getstring (draw_info->hdr.hwndFrom, 0);

	if (string)
	{
		r_dc_drawtext (NULL, draw_info->hdc, &string->sr, &rect, 0, 0, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX, text_clr);

		r_obj_dereference (string);
	}

	if (hold_font)
		SelectObject (draw_info->hdc, hold_font);

	if ((draw_info->uItemState & CDIS_FOCUS) && (draw_info->uItemState & CDIS_SHOWKEYBOARDCUES))
		DrawFocusRect (draw_info->hdc, &draw_info->rc);

	return CDRF_SKIPDEFAULT;
}

LRESULT CALLBACK theme_drawbutton (
	_In_ LPNMCUSTOMDRAW draw_info,
	_In_ LONG_PTR style
)
{
	switch (draw_info->dwDrawStage)
	{
		case CDDS_PREPAINT:
		{
			BUTTON_SPLITINFO split_info = {0};
			PR_STRING string;
			RECT rect_content = {0};
			RECT rect_client = {0};
			HTHEME htheme;
			HICON hicon;
			COLORREF clr = WND_BUTTON_CLR;
			COLORREF frame_clr;
			LONG dpi_value;
			ULONG flags;
			INT state_id = PBS_NORMAL;
			BOOLEAN is_default;

			dpi_value = r_dc_getwindowdpi (draw_info->hdr.hwndFrom);

			htheme = r_dc_openthemedata (draw_info->hdr.hwndFrom, VSCLASS_BUTTON, dpi_value);

			if (!htheme)
				return CDRF_DODEFAULT;

			switch (style & BS_TYPEMASK)
			{
				case BS_PUSHBUTTON:
				case BS_DEFPUSHBUTTON:
				case BS_SPLITBUTTON:
				case BS_DEFSPLITBUTTON:
				{
					break;
				}

				default:
				{
					return CDRF_DODEFAULT;
				}
			}

			if ((draw_info->uItemState & CDIS_SELECTED) == CDIS_SELECTED)
			{
				state_id = PBS_PRESSED;
			}
			else if ((draw_info->uItemState & CDIS_DISABLED) == CDIS_DISABLED)
			{
				state_id = PBS_DISABLED;
			}
			else if ((draw_info->uItemState & CDIS_FOCUS) == CDIS_FOCUS || (draw_info->uItemState & CDIS_HOT) == CDIS_HOT)
			{
				state_id = PBS_HOT;
			}
			else if ((draw_info->uItemState & CDIS_DEFAULT) == CDIS_DEFAULT)
			{
				state_id = PBS_DEFAULTED;
			}

			GetClientRect (draw_info->hdr.hwndFrom, &rect_client);

			flags = theme_getbuttondrawstyle (draw_info->hdr.hwndFrom, style);

			if (IsThemeBackgroundPartiallyTransparent (htheme, BP_PUSHBUTTON, state_id))
				DrawThemeParentBackground (draw_info->hdr.hwndFrom, draw_info->hdc, NULL);

			rect_content = rect_client;

			GetThemeBackgroundContentRect (htheme, draw_info->hdc, BP_PUSHBUTTON, state_id, &rect_client, &rect_content);

			// an icon-only button (BS_ICON) keeps its caption for the tooltip and screen readers, but shows
			// the icon alone
			string = (style & BS_ICON) ? NULL : r_ctrl_getstring (draw_info->hdr.hwndFrom, 0);

			if (!string)
				string = r_obj_referenceemptystring ();

			if ((draw_info->uItemState & CDIS_SELECTED) == CDIS_SELECTED)
			{
				clr = WND_GRAYTEXT_CLR;
			}
			else if ((draw_info->uItemState & CDIS_HOT) == CDIS_HOT)
			{
				clr = WND_HOT_CLR;
			}

			r_dc_fillrect (draw_info->hdc, &draw_info->rc, clr);

			if (((style & BS_TYPEMASK) & BS_SPLITBUTTON) == BS_SPLITBUTTON || ((style & BS_TYPEMASK) & BS_DEFSPLITBUTTON) == BS_DEFSPLITBUTTON)
			{
				if (r_ctrl_getbuttonsplitinfo (draw_info->hdr.hwndFrom, 0, &split_info))
					theme_drawsplitglyph (&split_info, draw_info->hdc, &rect_content, dpi_value);
			}

			hicon = r_ctrl_geticon (draw_info->hdr.hwndFrom, 0);

			if (hicon && r_str_getlength2 (&string->sr) > 1)
			{
				// the theme's content rect keeps a wider padding than the light theme uses, so icon and caption are
				// laid out in the client rect with a small padding of their own
				RECT rect_text = {0};
				RECT rect_room;
				LONG icon_size;
				LONG gap;
				LONG total;
				LONG x;

				icon_size = r_dc_getsystemmetrics (SM_CXSMICON, dpi_value);
				gap = r_dc_getdpi (4, dpi_value);

				rect_room = rect_client;
				rect_room.left += gap;
				rect_room.right -= gap;

				GetThemeTextExtent (htheme, draw_info->hdc, BP_PUSHBUTTON, state_id, string->buffer, (INT)r_str_getlength2 (&string->sr), DT_SINGLELINE, &rect_room, &rect_text);

				total = icon_size + gap + r_calc_rectwidth (&rect_text);
				x = rect_room.left + max (0, (r_calc_rectwidth (&rect_room) - total) / 2);

				theme_drawbuttonicon (draw_info->hdc, hicon, x, rect_client.top + (r_calc_rectheight (&rect_client) - icon_size) / 2, icon_size, icon_size, (draw_info->uItemState & CDIS_DISABLED) == CDIS_DISABLED, clr);

				rect_content.left = x + icon_size + gap;
				rect_content.right = max (rect_content.left, rect_room.right);

				flags = (flags & ~(DT_CENTER | DT_RIGHT)) | DT_END_ELLIPSIS;
			}
			else if (hicon)
			{
				theme_drawicon (draw_info, string, hicon, &rect_content, dpi_value, (draw_info->uItemState & CDIS_DISABLED) == CDIS_DISABLED, clr);
			}

			if (theme_ismenubutton (draw_info->hdr.hwndFrom))
			{
				RECT rect_arrow;

				theme_getmenubuttonarrow (&rect_client, dpi_value, &rect_arrow);

				rect_content.right = max (rect_content.left, rect_arrow.left);

				theme_drawchevron (draw_info->hdc, &rect_arrow, R_CHEVRON_DOWN, (style & WS_DISABLED) ? WND_BUTTONGRAYTEXT_CLR : WND_TEXT_CLR, dpi_value);
			}

			r_dc_drawtext (htheme, draw_info->hdc, &string->sr, &rect_content, BP_PUSHBUTTON, state_id, flags, (style & WS_DISABLED) ? WND_BUTTONGRAYTEXT_CLR : WND_TEXT_CLR);

			is_default = ((style & BS_TYPEMASK) == BS_DEFPUSHBUTTON || (draw_info->uItemState & CDIS_DEFAULT) == CDIS_DEFAULT) && (draw_info->uItemState & CDIS_DISABLED) != CDIS_DISABLED;

			if (is_default)
			{
				RECT rect_frame = draw_info->rc;

				frame_clr = taskdialog_getdarkframecolor ();

				r_dc_framerect (draw_info->hdc, &rect_frame, frame_clr);

				InflateRect (&rect_frame, -1, -1);

				r_dc_framerect (draw_info->hdc, &rect_frame, frame_clr);
			}

			if ((draw_info->uItemState & CDIS_FOCUS) == CDIS_FOCUS)
			{
				RECT rect_focus = draw_info->rc;

				if (is_default)
					InflateRect (&rect_focus, -2, -2);

				DrawFocusRect (draw_info->hdc, &rect_focus);
			}
			else if (!is_default)
			{
				r_dc_framerect (draw_info->hdc, &draw_info->rc, WND_BACKGROUND2_CLR);
			}

			r_obj_dereference (string);

			CloseThemeData (htheme);

			return CDRF_SKIPDEFAULT;
		}
	}

	return CDRF_DODEFAULT;
}

LRESULT CALLBACK theme_drawcheckbox (
	_In_ LPNMCUSTOMDRAW draw_info,
	_In_ LONG_PTR style,
	_In_ BOOLEAN is_dark
)
{
	switch (draw_info->dwDrawStage)
	{
		case CDDS_PREPAINT:
		{
			PR_STRING string;
			HTHEME htheme;
			LONG dpi_value;
			INT part_id;
			INT state_id = RBS_UNCHECKEDNORMAL;
			INT check_offset;

			switch (style & BS_TYPEMASK)
			{
				case BS_CHECKBOX:
				case BS_AUTOCHECKBOX:
				case BS_3STATE:
				case BS_AUTO3STATE:
				{
					part_id = BP_CHECKBOX;
					break;
				}

				case BS_RADIOBUTTON:
				case BS_AUTORADIOBUTTON:
				{
					part_id = BP_RADIOBUTTON;
					break;
				}

				default:
				{
					return CDRF_DODEFAULT;
				}
			}

			// states of BP_CHECKBOX and BP_RADIOBUTTON are the same, four apart for unchecked, checked and
			// mixed (BST_INDETERMINATE of BS_3STATE, check boxes only)
			switch (r_wnd_sendmessage (draw_info->hdr.hwndFrom, 0, BM_GETCHECK, 0, 0))
			{
				case BST_CHECKED:
				{
					check_offset = RBS_CHECKEDNORMAL - RBS_UNCHECKEDNORMAL;
					break;
				}

				case BST_INDETERMINATE:
				{
					check_offset = (part_id == BP_CHECKBOX) ? CBS_MIXEDNORMAL - CBS_UNCHECKEDNORMAL : 0;
					break;
				}

				default:
				{
					check_offset = 0;
					break;
				}
			}

			if ((draw_info->uItemState & CDIS_DISABLED) == CDIS_DISABLED)
			{
				state_id = RBS_UNCHECKEDDISABLED + check_offset;
			}
			else if ((draw_info->uItemState & CDIS_SELECTED) == CDIS_SELECTED)
			{
				state_id = RBS_UNCHECKEDPRESSED + check_offset;
			}
			else if ((draw_info->uItemState & CDIS_HOT) == CDIS_HOT || (draw_info->uItemState & CDIS_FOCUS) == CDIS_FOCUS)
			{
				state_id = RBS_UNCHECKEDHOT + check_offset;
			}
			else
			{
				state_id = RBS_UNCHECKEDNORMAL + check_offset;
			}

			dpi_value = r_dc_getwindowdpi (draw_info->hdr.hwndFrom);

			htheme = r_dc_openthemedata (draw_info->hdr.hwndFrom, VSCLASS_BUTTON, dpi_value);

			if (!htheme)
				return CDRF_DODEFAULT;

			string = r_ctrl_getstring (draw_info->hdr.hwndFrom, 0);

			if (!string)
				string = r_obj_referenceemptystring ();

			theme_paintcheckbox (draw_info, htheme, string, part_id, state_id, style, is_dark);

			r_obj_dereference (string);

			CloseThemeData (htheme);

			return CDRF_SKIPDEFAULT;
		}
	}

	return CDRF_DODEFAULT;
}

static VOID theme_drawchevron (
	_In_ HDC hdc,
	_In_ LPCRECT rect,
	_In_ INT direction,
	_In_ COLORREF clr,
	_In_ LONG dpi_value
)
{
	POINT pts[3];
	HGDIOBJ hold_pen;
	HPEN hpen;
	LONG cx;
	LONG cy;
	LONG size;

	size = max (min (r_dc_getdpi (4, dpi_value), (r_calc_rectheight (rect) - 2) / 2), 2);

	cx = rect->left + r_calc_rectwidth (rect) / 2;
	cy = rect->top + r_calc_rectheight (rect) / 2;

	if (direction == R_CHEVRON_RIGHT)
	{
		pts[0].x = cx - size / 2;
		pts[0].y = cy - size;
		pts[1].x = cx + size / 2;
		pts[1].y = cy;
		pts[2].x = cx - size / 2;
		pts[2].y = cy + size;
	}
	else if (direction == R_CHEVRON_UP)
	{
		pts[0].x = cx - size;
		pts[0].y = cy + size / 2;
		pts[1].x = cx;
		pts[1].y = cy - size / 2;
		pts[2].x = cx + size;
		pts[2].y = cy + size / 2;
	}
	else
	{
		pts[0].x = cx - size;
		pts[0].y = cy - size / 2;
		pts[1].x = cx;
		pts[1].y = cy + size / 2;
		pts[2].x = cx + size;
		pts[2].y = cy - size / 2;
	}

	hpen = CreatePen (PS_SOLID, max (r_dc_getdpi (1, dpi_value), 1), clr);

	if (!hpen)
		return;

	hold_pen = SelectObject (hdc, hpen);

	Polyline (hdc, pts, RTL_NUMBER_OF (pts));

	SelectObject (hdc, hold_pen);

	DeleteObject (hpen);
}

// not in high contrast: Windows draws the group headers there
LRESULT CALLBACK theme_drawlistviewgroup (
	_In_ LPNMLVCUSTOMDRAW draw_info
)
{
	R_THEME_TABCOLORS colors;
	LVGROUP lvg = {0};
	R_STRINGREF parts[3] = {0};
	SIZE size = {0};
	RECT rect;
	RECT chevron_rect;
	RECT line_rect;
	HGDIOBJ hold_font;
	HFONT hfont_bold;
	HFONT hfont;
	LOGFONTW lf = {0};
	COLORREF bg_clr;
	COLORREF text_clr;
	COLORREF gray_clr;
	HWND hwnd;
	LONG dpi_value;
	LONG line_width;
	SIZE_T length;
	SIZE_T count_start;
	SIZE_T rest_start;
	SIZE_T head_length;
	BOOLEAN is_dark;
	BOOLEAN is_collapsible;
	BOOLEAN is_first = TRUE;

	if (draw_info->nmcd.dwDrawStage != CDDS_PREPAINT)
		return CDRF_DODEFAULT;

	hwnd = draw_info->nmcd.hdr.hwndFrom;

	lvg.cbSize = sizeof (LVGROUP);
	lvg.mask = LVGF_HEADER | LVGF_STATE;
	lvg.stateMask = LVGS_COLLAPSIBLE | LVGS_COLLAPSED;

	if (r_wnd_sendmessage (hwnd, 0, LVM_GETGROUPINFO, draw_info->nmcd.dwItemSpec, (LPARAM)&lvg) == INT_ERROR)
		return CDRF_DODEFAULT;

	is_dark = r_theme_isenabled ();
	dpi_value = r_dc_getwindowdpi (hwnd);

	theme_gettabcolors (R_TABSTYLE_GROUPED, is_dark, FALSE, FALSE, &colors);

	bg_clr = (COLORREF)SendMessageW (hwnd, LVM_GETBKCOLOR, 0, 0);

	if (bg_clr == CLR_NONE)
		bg_clr = is_dark ? WND_BACKGROUND_CLR : GetSysColor (COLOR_WINDOW);

	text_clr = is_dark ? WND_TEXT_CLR : GetSysColor (COLOR_WINDOWTEXT);
	gray_clr = is_dark ? RGB (0xA0, 0xA0, 0xA0) : GetSysColor (COLOR_GRAYTEXT);

	rect = draw_info->rcText;

	r_dc_fillrect (draw_info->nmcd.hdc, &rect, bg_clr);

	line_width = max (r_dc_getdpi (1, dpi_value), 1);

	rect.left += r_dc_getdpi (6, dpi_value);

	is_collapsible = (lvg.state & LVGS_COLLAPSIBLE) != 0;

	if (is_collapsible)
	{
		chevron_rect = rect;
		chevron_rect.right = chevron_rect.left + r_dc_getdpi (16, dpi_value);

		theme_drawchevron (draw_info->nmcd.hdc, &chevron_rect, (lvg.state & LVGS_COLLAPSED) ? R_CHEVRON_RIGHT : R_CHEVRON_DOWN, gray_clr, dpi_value);

		rect.left = chevron_rect.right + r_dc_getdpi (4, dpi_value);
	}
	else
	{
		rect.left += r_dc_getdpi (4, dpi_value);
	}

	if (!lvg.pszHeader || !lvg.pszHeader[0])
		return CDRF_SKIPDEFAULT;

	length = r_str_getlength (lvg.pszHeader);
	rest_start = length;

	if (length > 1 && lvg.pszHeader[length - 1] == L']')
	{
		for (SIZE_T i = length - 1; i > 0; i--)
		{
			if (lvg.pszHeader[i] == L'[')
			{
				rest_start = i;
				break;
			}
		}
	}

	head_length = rest_start;

	while (head_length && lvg.pszHeader[head_length - 1] == L' ')
		head_length -= 1;

	count_start = head_length;

	if (head_length > 2 && lvg.pszHeader[head_length - 1] == L')')
	{
		for (SIZE_T i = head_length - 1; i > 0; i--)
		{
			if (lvg.pszHeader[i] == L'(')
			{
				count_start = i;
				break;
			}
		}
	}

	parts[0].buffer = lvg.pszHeader;
	parts[0].length = count_start * sizeof (WCHAR);

	while (parts[0].length >= sizeof (WCHAR) && parts[0].buffer[parts[0].length / sizeof (WCHAR) - 1] == L' ')
		parts[0].length -= sizeof (WCHAR);

	parts[1].buffer = lvg.pszHeader + count_start;
	parts[1].length = (head_length - count_start) * sizeof (WCHAR);

	parts[2].buffer = lvg.pszHeader + rest_start;
	parts[2].length = (length - rest_start) * sizeof (WCHAR);

	SetBkMode (draw_info->nmcd.hdc, TRANSPARENT);

	hfont = r_ctrl_getfont (hwnd, 0);
	hfont_bold = NULL;

	if (hfont && GetObjectW (hfont, sizeof (lf), &lf))
	{
		lf.lfWeight = FW_SEMIBOLD;

		hfont_bold = r_dc_getcachedfont (&lf);
	}

	if (!hfont)
		hfont = (HFONT)GetStockObject (DEFAULT_GUI_FONT);

	if (!hfont_bold)
		hfont_bold = hfont;

	hold_font = SelectObject (draw_info->nmcd.hdc, hfont_bold);

	for (ULONG i = 0; i < RTL_NUMBER_OF (parts); i++)
	{
		if (!parts[i].length || rect.left >= rect.right)
			continue;

		if (!is_first)
			rect.left += r_dc_getdpi (6, dpi_value);

		SelectObject (draw_info->nmcd.hdc, (i == 1) ? hfont : hfont_bold);

		GetTextExtentPoint32W (draw_info->nmcd.hdc, parts[i].buffer, (INT)(parts[i].length / sizeof (WCHAR)), &size);

		r_dc_drawtext (NULL, draw_info->nmcd.hdc, &parts[i], &rect, 0, 0, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX, (i == 1) ? gray_clr : text_clr);

		rect.left += size.cx;
		is_first = FALSE;
	}

	SelectObject (draw_info->nmcd.hdc, hold_font);

	line_rect.left = rect.left + r_dc_getdpi (10, dpi_value);
	line_rect.right = draw_info->rcText.right - r_dc_getdpi (8, dpi_value);
	line_rect.top = draw_info->rcText.top + r_calc_rectheight (&draw_info->rcText) / 2;
	line_rect.bottom = line_rect.top + line_width;

	if (line_rect.left < line_rect.right)
		r_dc_fillrect (draw_info->nmcd.hdc, &line_rect, colors.block_border);

	return CDRF_SKIPDEFAULT;
}

BOOLEAN theme_istintbutton (
	_In_ HWND hwnd
)
{
	return (GetPropW (hwnd, L"r_tint") != NULL);
}

static COLORREF theme_greyout (
	_In_ COLORREF clr,
	_In_ COLORREF bg_clr
)
{
	ULONG grey;

	grey = (GetRValue (clr) * 30 + GetGValue (clr) * 59 + GetBValue (clr) * 11) / 100;

	return r_dc_mixcolor (RGB (grey, grey, grey), bg_clr, 50);
}

LRESULT theme_drawtintbutton (
	_In_ LPNMCUSTOMDRAW draw_info
)
{
	R_TOOLBAR_PROTECTCOLORS colors;
	BUTTON_SPLITINFO split_info = {0};
	RECT rect;
	RECT face_rect;
	RECT split_rect;
	RECT line_rect;
	RECT content_rect;
	PR_STRING string;
	HICON hicon;
	HGDIOBJ hold_font = NULL;
	HFONT hfont;
	SIZE text_size = {0};
	COLORREF fill_clr;
	COLORREF text_clr;
	LONG_PTR style;
	LONG dpi_value;
	LONG radius;
	LONG icon_size;
	LONG gap;
	LONG total;
	LONG x;
	R_THEME_DIALOGCOLORS dialog_colors;
	BOOLEAN is_split;
	BOOLEAN is_disabled;

	if (draw_info->dwDrawStage != CDDS_PREPAINT)
		return CDRF_DODEFAULT;

	dpi_value = r_dc_getwindowdpi (draw_info->hdr.hwndFrom);
	style = r_wnd_getstyle (draw_info->hdr.hwndFrom, GWL_STYLE);

	if ((ULONG_PTR)GetPropW (draw_info->hdr.hwndFrom, L"r_tint") == R_TINT_CAUTION)
	{
		theme_getcautioncolors (r_theme_isenabled (), &colors);
	}
	else
	{
		theme_getprotectcolors (r_theme_isenabled (), (ULONG_PTR)GetPropW (draw_info->hdr.hwndFrom, L"r_tint") == R_TINT_ALLOW, &colors);
	}

	is_disabled = (draw_info->uItemState & CDIS_DISABLED) != 0;
	is_split = ((style & BS_TYPEMASK) == BS_SPLITBUTTON || (style & BS_TYPEMASK) == BS_DEFSPLITBUTTON);

	GetClientRect (draw_info->hdr.hwndFrom, &rect);

	// what lies behind the rounded corners: the button sits on the dialog background
	theme_getdialogcolors (&dialog_colors);

	r_dc_fillrect (draw_info->hdc, &rect, dialog_colors.bg);

	if (draw_info->uItemState & CDIS_SELECTED)
	{
		fill_clr = colors.pressed;

		if (r_theme_ishighcontrast ())
			colors.text = GetSysColor (COLOR_HIGHLIGHTTEXT);
	}
	else if (draw_info->uItemState & CDIS_HOT)
	{
		fill_clr = colors.hot;
	}
	else
	{
		fill_clr = colors.fill;
	}

	text_clr = is_disabled ? (r_theme_isenabled () ? WND_BUTTONGRAYTEXT_CLR : GetSysColor (COLOR_GRAYTEXT)) : colors.text;

	if (is_disabled && !r_theme_ishighcontrast ())
	{
		fill_clr = theme_greyout (fill_clr, dialog_colors.bg);
		colors.border = theme_greyout (colors.border, dialog_colors.bg);
	}

	radius = r_dc_getdpi (R_TABSTYLE_RADIUS, dpi_value);

	face_rect = rect;

	if ((draw_info->uItemState & CDIS_FOCUS) && (draw_info->uItemState & CDIS_SHOWKEYBOARDCUES))
	{
		theme_drawtoolbarface (draw_info->hdc, &face_rect, radius, max (r_dc_getdpi (2, dpi_value), 2), fill_clr, r_theme_ishighcontrast () ? GetSysColor (COLOR_HOTLIGHT) : WND_ACCENT_CLR);
	}
	else
	{
		r_dc_fillroundrect (draw_info->hdc, &face_rect, radius, fill_clr, colors.border);
	}

	content_rect = face_rect;

	if (is_split)
	{
		split_info.mask = BCSIF_SIZE;

		if (!SendMessageW (draw_info->hdr.hwndFrom, BCM_GETSPLITINFO, 0, (LPARAM)&split_info) || !split_info.size.cx)
			split_info.size.cx = r_dc_getdpi (16, dpi_value);

		split_rect = face_rect;
		split_rect.left = split_rect.right - max (split_info.size.cx, r_dc_getdpi (16, dpi_value)) - r_dc_getdpi (4, dpi_value);

		line_rect = split_rect;
		line_rect.right = line_rect.left + max (r_dc_getdpi (1, dpi_value), 1);
		InflateRect (&line_rect, 0, -r_dc_getdpi (5, dpi_value));

		r_dc_fillrect (draw_info->hdc, &line_rect, colors.line);

		theme_drawchevron (draw_info->hdc, &split_rect, R_CHEVRON_DOWN, text_clr, dpi_value);

		content_rect.right = split_rect.left;
	}

	hfont = (HFONT)SendMessageW (draw_info->hdr.hwndFrom, WM_GETFONT, 0, 0);

	if (hfont)
		hold_font = SelectObject (draw_info->hdc, hfont);

	// an icon-only button (BS_ICON) keeps its caption for the tooltip and screen readers
	string = (style & BS_ICON) ? NULL : r_ctrl_getstring (draw_info->hdr.hwndFrom, 0);

	hicon = r_ctrl_geticon (draw_info->hdr.hwndFrom, 0);

	icon_size = hicon ? r_dc_getsystemmetrics (SM_CXSMICON, dpi_value) : 0;
	gap = (hicon && string) ? r_dc_getdpi (6, dpi_value) : 0;

	if (string)
		GetTextExtentPoint32W (draw_info->hdc, string->buffer, (INT)(string->length / sizeof (WCHAR)), &text_size);

	total = icon_size + gap + text_size.cx;
	x = content_rect.left + max ((r_calc_rectwidth (&content_rect) - total) / 2, r_dc_getdpi (6, dpi_value));

	if (hicon)
		DrawIconEx (draw_info->hdc, x, content_rect.top + (r_calc_rectheight (&content_rect) - icon_size) / 2, hicon, icon_size, icon_size, 0, NULL, DI_NORMAL);

	if (string)
	{
		content_rect.left = x + icon_size + gap;

		r_dc_drawtext (NULL, draw_info->hdc, &string->sr, &content_rect, 0, 0, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS, text_clr);

		r_obj_dereference (string);
	}

	if (hold_font)
		SelectObject (draw_info->hdc, hold_font);

	return CDRF_SKIPDEFAULT;
}
