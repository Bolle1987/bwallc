// theme_segments.c
// bwall classic user interface, from Henry++'s routine library
//
// Copyright (c) 2012-2025 Henry++

#include "lib/routine.h"
#include "ui/tabs.h"
#include "ui/theme/theme.h"
#include "ui/theme/theme_internal.h"

// the buttons of a segment switch lie side by side without a gap, in the order they were created
BOOLEAN theme_issegmentbutton (
	_In_ HWND hwnd
)
{
	return (GetPropW (hwnd, L"r_segment") != NULL);
}

static VOID theme_getsegmentgroup (
	_In_ HWND hwnd,
	_Out_ PRECT rect
)
{
	RECT first_rect;
	RECT last_rect;
	HWND hfirst;
	HWND hlast;
	HWND hnext;

	hfirst = hwnd;
	hlast = hwnd;

	while (!((ULONG_PTR)GetPropW (hfirst, L"r_segment") & R_SEGMENT_FIRST))
	{
		hnext = GetWindow (hfirst, GW_HWNDPREV);

		if (!hnext || !GetPropW (hnext, L"r_segment"))
			break;

		hfirst = hnext;
	}

	while (!((ULONG_PTR)GetPropW (hlast, L"r_segment") & R_SEGMENT_LAST))
	{
		hnext = GetWindow (hlast, GW_HWNDNEXT);

		if (!hnext || !GetPropW (hnext, L"r_segment"))
			break;

		hlast = hnext;
	}

	GetWindowRect (hfirst, &first_rect);
	GetWindowRect (hlast, &last_rect);

	UnionRect (rect, &first_rect, &last_rect);

	MapWindowPoints (HWND_DESKTOP, hwnd, (PPOINT)rect, 2);
}

_Ret_maybenull_
static HFONT theme_getsegmentfont (
	_In_opt_ HFONT hfont
)
{
	LOGFONTW lf = {0};

	if (!hfont || !GetObjectW (hfont, sizeof (lf), &lf))
		return NULL;

	lf.lfWeight = FW_SEMIBOLD;

	return r_dc_getcachedfont (&lf);
}

BOOLEAN theme_gettabnavblock (
	_In_ HWND htab,
	_Out_ PRECT rect
)
{
	RECT first_rect;
	RECT last_rect;
	LONG dpi_value;
	INT count;

	count = r_tab_getitemcount (htab, 0);

	if (count <= 0 || !r_tab_getrect (htab, 0, 0, &first_rect) || !r_tab_getrect (htab, 0, count - 1, &last_rect))
		return FALSE;

	dpi_value = r_dc_getwindowdpi (htab);

	// as theme_drawtabstrip lays out the block of the pages (grouped, the selection as a bar)
	rect->left = first_rect.left + r_dc_getdpi (R_TABSTYLE_TABGAP, dpi_value) / 2;
	rect->right = last_rect.right - r_dc_getdpi (R_TABSTYLE_TABGAP, dpi_value) / 2;

	theme_gettabfacerows (&first_rect, R_TABSTYLE_GROUPED, TRUE, FALSE, 0, 0, dpi_value, &rect->top, &rect->bottom);

	return TRUE;
}

// bg_clr is the face below: the bite of the moon is drawn in it
static VOID theme_drawsegmentglyph (
	_In_ HDC hdc,
	_In_ ULONG_PTR glyph,
	_In_ LONG x,
	_In_ LONG y,
	_In_ LONG size,
	_In_ COLORREF clr,
	_In_ COLORREF bg_clr
)
{
	PVOID graphics = NULL, path = NULL, brush = NULL, pen = NULL;
	FLOAT points[4];
	FLOAT stroke;
	FLOAT angle;
	FLOAT f;
	FLOAT ox;
	FLOAT oy;

	if (!r_dc_initgdiplus () || r_gdip.CreateFromHDC (hdc, &graphics) != 0)
		return;

	r_gdip.SetSmoothingMode (graphics, 4); // SmoothingModeAntiAlias
	r_gdip.SetPixelOffsetMode (graphics, 4); // PixelOffsetModeHalf

	f = size / 16.0f;
	ox = (FLOAT)x;
	oy = (FLOAT)y;

	stroke = max (1.5f * f, 1.0f);

	if (r_gdip.CreatePen1 (R_ARGB (clr), stroke, 2, &pen) != 0) // UnitPixel
		pen = NULL;

	if (pen)
	{
		r_gdip.SetPenLineCap (pen, 2, 2, 2); // LineCapRound, LineCapRound, DashCapRound
		r_gdip.SetPenLineJoin (pen, 2); // LineJoinRound
	}

	if (r_gdip.CreateSolidFill (R_ARGB (clr), &brush) != 0)
		brush = NULL;

	switch (glyph)
	{
		case R_SEGMENT_GLYPH_MONITOR:
		case R_SEGMENT_GLYPH_SCREENCENTER:
		case R_SEGMENT_GLYPH_SCREENTRAY:
		case R_SEGMENT_GLYPH_SCREENFREE:
		{
			if (pen && r_gdip.CreatePath (0, &path) == 0)
			{
				if (glyph == R_SEGMENT_GLYPH_MONITOR)
				{
					r_gdip.AddPathRectangle (path, ox + 1.5f * f, oy + 2.0f * f, 13.0f * f, 9.0f * f);
				}
				else
				{
					r_gdip.AddPathRectangle (path, ox + 1.0f * f, oy + 2.0f * f, 14.0f * f, 12.0f * f);
				}

				r_gdip.DrawPath (graphics, pen, path);
				r_gdip.DeletePath (path);
				path = NULL;
			}

			if (glyph == R_SEGMENT_GLYPH_MONITOR && pen)
			{
				points[0] = ox + 8.0f * f;
				points[1] = oy + 11.0f * f;
				points[2] = ox + 8.0f * f;
				points[3] = oy + 14.0f * f;

				r_gdip.DrawLines (graphics, pen, points, 2);

				points[0] = ox + 5.0f * f;
				points[1] = oy + 14.0f * f;
				points[2] = ox + 11.0f * f;
				points[3] = oy + 14.0f * f;

				r_gdip.DrawLines (graphics, pen, points, 2);
			}
			else if (brush && r_gdip.CreatePath (0, &path) == 0)
			{
				if (glyph == R_SEGMENT_GLYPH_SCREENCENTER)
				{
					r_gdip.AddPathRectangle (path, ox + 4.5f * f, oy + 5.5f * f, 7.0f * f, 5.0f * f);
				}
				else if (glyph == R_SEGMENT_GLYPH_SCREENFREE)
				{
					r_gdip.AddPathRectangle (path, ox + 3.0f * f, oy + 4.0f * f, 5.5f * f, 4.0f * f);
				}
				else
				{
					r_gdip.AddPathRectangle (path, ox + 1.0f * f, oy + 11.5f * f, 14.0f * f, 2.5f * f);
					r_gdip.AddPathRectangle (path, ox + 9.0f * f, oy + 6.5f * f, 4.5f * f, 3.5f * f);
				}

				r_gdip.FillPath (graphics, brush, path);
				r_gdip.DeletePath (path);
				path = NULL;
			}

			break;
		}

		case R_SEGMENT_GLYPH_VIEWDETAILED:
		case R_SEGMENT_GLYPH_VIEWCOMPACT:
		{
			if (pen && r_gdip.CreatePath (0, &path) == 0)
			{
				if (glyph == R_SEGMENT_GLYPH_VIEWDETAILED)
				{
					r_gdip.AddPathRectangle (path, ox + 1.0f * f, oy + 2.0f * f, 14.0f * f, 12.0f * f);
				}
				else
				{
					r_gdip.AddPathRectangle (path, ox + 3.0f * f, oy + 5.0f * f, 10.0f * f, 6.0f * f);
				}

				r_gdip.DrawPath (graphics, pen, path);
				r_gdip.DeletePath (path);
				path = NULL;
			}

			if (brush && r_gdip.CreatePath (0, &path) == 0)
			{
				if (glyph == R_SEGMENT_GLYPH_VIEWDETAILED)
				{
					r_gdip.AddPathRectangle (path, ox + 3.5f * f, oy + 4.5f * f, 9.0f * f, 1.5f * f);
					r_gdip.AddPathRectangle (path, ox + 3.5f * f, oy + 7.5f * f, 9.0f * f, 1.5f * f);
					r_gdip.AddPathRectangle (path, ox + 3.5f * f, oy + 10.5f * f, 6.0f * f, 1.5f * f);
				}
				else
				{
					r_gdip.AddPathRectangle (path, ox + 5.0f * f, oy + 7.25f * f, 6.0f * f, 1.5f * f);
				}

				r_gdip.FillPath (graphics, brush, path);
				r_gdip.DeletePath (path);
				path = NULL;
			}

			break;
		}

		case R_SEGMENT_GLYPH_SUN:
		{
			if (brush && r_gdip.CreatePath (0, &path) == 0)
			{
				r_gdip.AddPathEllipse (path, ox + 5.0f * f, oy + 5.0f * f, 6.0f * f, 6.0f * f);
				r_gdip.FillPath (graphics, brush, path);
				r_gdip.DeletePath (path);
				path = NULL;
			}

			for (INT i = 0; pen && i < 8; i++)
			{
				angle = i * 3.14159265f / 4.0f;

				points[0] = ox + (8.0f + 4.8f * cosf (angle)) * f;
				points[1] = oy + (8.0f + 4.8f * sinf (angle)) * f;
				points[2] = ox + (8.0f + 6.8f * cosf (angle)) * f;
				points[3] = oy + (8.0f + 6.8f * sinf (angle)) * f;

				r_gdip.DrawLines (graphics, pen, points, 2);
			}

			break;
		}

		case R_SEGMENT_GLYPH_MOON:
		{
			PVOID bite_brush = NULL;

			if (brush && r_gdip.CreatePath (0, &path) == 0)
			{
				r_gdip.AddPathEllipse (path, ox + 2.0f * f, oy + 2.0f * f, 12.0f * f, 12.0f * f);
				r_gdip.FillPath (graphics, brush, path);
				r_gdip.DeletePath (path);
				path = NULL;
			}

			if (r_gdip.CreateSolidFill (R_ARGB (bg_clr), &bite_brush) == 0)
			{
				if (r_gdip.CreatePath (0, &path) == 0)
				{
					r_gdip.AddPathEllipse (path, ox + 6.0f * f, oy + 0.5f * f, 10.0f * f, 10.0f * f);
					r_gdip.FillPath (graphics, bite_brush, path);
					r_gdip.DeletePath (path);
					path = NULL;
				}

				r_gdip.DelBrush (bite_brush);
			}

			break;
		}
	}

	if (brush)
		r_gdip.DelBrush (brush);

	if (pen)
		r_gdip.DelPen (pen);

	r_gdip.DeleteGraphics (graphics);
}

LONG theme_getsegmentwidth (
	_In_ HWND hwnd
)
{
	PR_STRING string;
	SIZE text_size = {0};
	HGDIOBJ hold_font = NULL;
	HFONT hfont;
	HFONT hfont_bold;
	HDC hdc;
	LONG dpi_value;
	LONG width;

	dpi_value = r_dc_getwindowdpi (hwnd);

	if ((ULONG_PTR)GetPropW (hwnd, L"r_segment") & R_SEGMENT_ICONONLY)
		return r_dc_getdpi (R_SEGMENT_ICONSIZE + 2 * R_SEGMENT_ICONPADDING, dpi_value);

	width = 2 * r_dc_getdpi (R_SEGMENT_TEXTPADDING, dpi_value);

	if (GetPropW (hwnd, L"r_segment_icon") || GetPropW (hwnd, L"r_segment_glyph"))
		width += r_dc_getdpi (R_SEGMENT_ICONSIZE + R_SEGMENT_ICONGAP, dpi_value);

	string = r_ctrl_getstring (hwnd, 0);

	if (!string)
		return width;

	hdc = GetDC (hwnd);

	if (hdc)
	{
		// measured semibold, the caption of the chosen part
		hfont = (HFONT)SendMessageW (hwnd, WM_GETFONT, 0, 0);
		hfont_bold = theme_getsegmentfont (hfont);

		if (hfont_bold)
		{
			hold_font = SelectObject (hdc, hfont_bold);
		}
		else if (hfont)
		{
			hold_font = SelectObject (hdc, hfont);
		}

		GetTextExtentPoint32W (hdc, string->buffer, (INT)(string->length / sizeof (WCHAR)), &text_size);

		if (hold_font)
			SelectObject (hdc, hold_font);

		ReleaseDC (hwnd, hdc);
	}

	r_obj_dereference (string);

	return width + text_size.cx;
}

LRESULT theme_drawsegmentbutton (
	_In_ LPNMCUSTOMDRAW draw_info
)
{
	R_THEME_TABCOLORS colors;
	R_THEME_DIALOGCOLORS dialog_colors;
	R_TOOLBAR_PROTECTCOLORS protect_colors;
	RECT rect;
	RECT rail_rect;
	RECT face_rect;
	RECT text_rect;
	PR_STRING string;
	HGDIOBJ hold_font = NULL;
	HFONT hfont;
	HFONT hfont_bold = NULL;
	HICON hicon;
	SIZE text_size = {0};
	ULONG_PTR glyph;
	COLORREF card_clr;
	COLORREF rail_clr;
	COLORREF rail_border_clr;
	COLORREF face_clr = CLR_NONE;
	COLORREF face_border_clr = CLR_NONE;
	COLORREF text_clr;
	ULONG_PTR segment;
	LONG dpi_value;
	LONG padding;
	LONG face_radius;
	LONG frame_width;
	LONG icon_size = 0;
	LONG gap = 0;
	LONG x;
	BOOLEAN is_checked;
	BOOLEAN is_disabled;
	BOOLEAN is_hot;
	BOOLEAN is_focus;
	BOOLEAN is_dark;
	BOOLEAN is_highcontrast;

	if (draw_info->dwDrawStage != CDDS_PREPAINT)
		return CDRF_DODEFAULT;

	segment = (ULONG_PTR)GetPropW (draw_info->hdr.hwndFrom, L"r_segment");

	dpi_value = r_dc_getwindowdpi (draw_info->hdr.hwndFrom);

	is_dark = r_theme_isenabled ();
	is_highcontrast = r_theme_ishighcontrast ();
	is_checked = (SendMessageW (draw_info->hdr.hwndFrom, BM_GETCHECK, 0, 0) == BST_CHECKED);
	is_disabled = (draw_info->uItemState & CDIS_DISABLED) != 0;
	is_hot = !is_disabled && (draw_info->uItemState & (CDIS_HOT | CDIS_SELECTED)) != 0;
	is_focus = (draw_info->uItemState & CDIS_FOCUS) && (draw_info->uItemState & CDIS_SHOWKEYBOARDCUES);

	theme_gettabcolors (R_TABSTYLE_GROUPED, is_dark, tabs_isaccent (), TRUE, &colors);
	theme_getdialogcolors (&dialog_colors);

	if (is_highcontrast)
	{
		rail_clr = GetSysColor (COLOR_BTNFACE);
		rail_border_clr = GetSysColor (COLOR_BTNTEXT);
	}
	else
	{
		rail_clr = dialog_colors.bg;
		rail_border_clr = dialog_colors.border;
	}

	GetClientRect (draw_info->hdr.hwndFrom, &rect);

	if (is_highcontrast)
	{
		card_clr = GetSysColor (COLOR_BTNFACE);
	}
	else if (!theme_getcontrolcard (GetParent (draw_info->hdr.hwndFrom), draw_info->hdr.hwndFrom, &card_clr))
	{
		card_clr = dialog_colors.bg;
	}

	r_dc_fillrect (draw_info->hdc, &rect, card_clr);

	// the DC is clipped to this part, so every part draws its piece of the rail
	theme_getsegmentgroup (draw_info->hdr.hwndFrom, &rail_rect);

	r_dc_fillroundrect (draw_info->hdc, &rail_rect, r_dc_getdpi (R_SEGMENT_RAILRADIUS, dpi_value), rail_clr, rail_border_clr);

	padding = r_dc_getdpi (R_SEGMENT_RAILPADDING, dpi_value);
	face_radius = r_dc_getdpi (R_SEGMENT_FACERADIUS, dpi_value);

	face_rect = rect;
	face_rect.top += padding;
	face_rect.bottom -= padding;

	if (segment & R_SEGMENT_FIRST)
		face_rect.left += padding;

	if (segment & R_SEGMENT_LAST)
		face_rect.right -= padding;

	text_clr = is_highcontrast ? GetSysColor (COLOR_BTNTEXT) : dialog_colors.gray;

	if (is_checked && is_disabled)
	{
		if (is_highcontrast)
		{
			face_clr = GetSysColor (COLOR_BTNFACE);
			face_border_clr = GetSysColor (COLOR_GRAYTEXT);
		}
		else
		{
			face_clr = colors.soft;
		}
	}
	else if (is_checked)
	{
		if (is_highcontrast)
		{
			face_clr = GetSysColor (COLOR_HIGHLIGHT);
			text_clr = GetSysColor (COLOR_HIGHLIGHTTEXT);
		}
		else if ((segment & 0xFF) == R_SEGMENT_BLOCK || (segment & 0xFF) == R_SEGMENT_ALLOW)
		{
			theme_getprotectcolors (is_dark, (segment & 0xFF) == R_SEGMENT_ALLOW, &protect_colors);

			face_clr = protect_colors.fill;
			face_border_clr = protect_colors.border;
			text_clr = protect_colors.text;
		}
		else
		{
			face_clr = colors.current;
			text_clr = colors.current_text;
		}
	}
	else if (!is_disabled)
	{
		if (is_highcontrast)
		{
			if (is_hot)
			{
				face_clr = GetSysColor (COLOR_BTNFACE);
				face_border_clr = GetSysColor (COLOR_HOTLIGHT);
			}
		}
		else
		{
			face_clr = is_hot ? colors.block_hot : dialog_colors.card;
		}
	}

	if (is_disabled)
	{
		if (is_highcontrast)
		{
			text_clr = GetSysColor (COLOR_GRAYTEXT);
		}
		else if (is_dark)
		{
			text_clr = WND_BUTTONGRAYTEXT_CLR;
		}
		else
		{
			text_clr = r_dc_mixcolor (GetSysColor (COLOR_GRAYTEXT), dialog_colors.bg, 50);
		}
	}

	frame_width = max (r_dc_getdpi (2, dpi_value), 2);

	if (is_focus)
	{
		theme_drawtoolbarface (draw_info->hdc, &face_rect, face_radius, frame_width, (face_clr != CLR_NONE) ? face_clr : rail_clr, is_highcontrast ? GetSysColor (COLOR_HOTLIGHT) : WND_ACCENT_CLR);
	}
	else if (face_clr != CLR_NONE)
	{
		if (is_highcontrast && is_hot && !is_checked)
		{
			theme_drawtoolbarface (draw_info->hdc, &face_rect, face_radius, frame_width, face_clr, face_border_clr);
		}
		else
		{
			r_dc_fillroundrect (draw_info->hdc, &face_rect, face_radius, face_clr, (face_border_clr != CLR_NONE) ? face_border_clr : face_clr);
		}
	}

	hfont = (HFONT)SendMessageW (draw_info->hdr.hwndFrom, WM_GETFONT, 0, 0);

	if (is_checked)
		hfont_bold = theme_getsegmentfont (hfont);

	if (hfont_bold)
	{
		hold_font = SelectObject (draw_info->hdc, hfont_bold);
	}
	else if (hfont)
	{
		hold_font = SelectObject (draw_info->hdc, hfont);
	}

	hicon = NULL;

	if (is_disabled)
		hicon = (HICON)GetPropW (draw_info->hdr.hwndFrom, L"r_segment_icongray");

	if (!hicon)
		hicon = (HICON)GetPropW (draw_info->hdr.hwndFrom, L"r_segment_icon");

	glyph = (ULONG_PTR)GetPropW (draw_info->hdr.hwndFrom, L"r_segment_glyph");

	// the caption of a part with the icon alone stays for the tooltip and screen readers
	string = ((segment & R_SEGMENT_ICONONLY) && (hicon || glyph)) ? NULL : r_ctrl_getstring (draw_info->hdr.hwndFrom, 0);

	if (hicon || glyph)
	{
		icon_size = r_dc_getdpi (R_SEGMENT_ICONSIZE, dpi_value);

		if (string)
			gap = r_dc_getdpi (R_SEGMENT_ICONGAP, dpi_value);
	}

	if (string)
		GetTextExtentPoint32W (draw_info->hdc, string->buffer, (INT)(string->length / sizeof (WCHAR)), &text_size);

	x = face_rect.left + max ((r_calc_rectwidth (&face_rect) - (icon_size + gap + text_size.cx)) / 2, 0);

	if (glyph)
	{
		theme_drawsegmentglyph (draw_info->hdc, glyph, x, face_rect.top + (r_calc_rectheight (&face_rect) - icon_size) / 2, icon_size, text_clr, (face_clr != CLR_NONE) ? face_clr : rail_clr);
	}
	else if (hicon)
	{
		DrawIconEx (draw_info->hdc, x, face_rect.top + (r_calc_rectheight (&face_rect) - icon_size) / 2, hicon, icon_size, icon_size, 0, NULL, DI_NORMAL);
	}

	if (string)
	{
		text_rect = face_rect;
		text_rect.left = x + icon_size + gap;

		// set here as well: r_dc_drawtext takes 0 (black) for "no color" and would keep the
		// color of the dc (white in the dark theme) on a light accent
		SetTextColor (draw_info->hdc, text_clr);

		r_dc_drawtext (NULL, draw_info->hdc, &string->sr, &text_rect, 0, 0, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_HIDEPREFIX | DT_END_ELLIPSIS, text_clr);

		r_obj_dereference (string);
	}

	if (hold_font)
		SelectObject (draw_info->hdc, hold_font);

	return CDRF_SKIPDEFAULT;
}
