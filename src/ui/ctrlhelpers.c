// Copyright (c) 2027 Bolle - https://github.com/Bolle1987
// simplewall: Copyright (c) 2016-2026 Henry++

#include "lib/routine.h"
#include "ui/ctrlhelpers.h"
#include "core/state.h"
#include "ui/theme/theme.h"
#include "ui/toolbar.h"

HFONT ctrl_createfont (
	_Inout_ PLOGFONT logfont,
	_In_opt_ LONG size,
	_In_ BOOLEAN is_underline,
	_In_ LONG dpi_value
)
{
	if (size)
		logfont->lfHeight = r_dc_fontsizetoheight (size, dpi_value);

	logfont->lfUnderline = is_underline;
	logfont->lfCharSet = DEFAULT_CHARSET;
	logfont->lfQuality = DEFAULT_QUALITY;

	return CreateFontIndirectW (logfont);
}

VOID ctrl_windowloadfont (
	_In_ LONG dpi_value
)
{
	NONCLIENTMETRICS ncm = {0};
	HFONT hfont_new;
	HFONT hfont_old;

	ncm.cbSize = sizeof (NONCLIENTMETRICS);

	if (!r_dc_getsystemparametersinfo (SPI_GETNONCLIENTMETRICS, ncm.cbSize, &ncm, dpi_value))
		return;

	hfont_new = ctrl_createfont (&ncm.lfMessageFont, 0, FALSE, 0);

	if (!hfont_new)
		return;

	// Keep the old font alive until the toolbar and search box have received the new one.
	hfont_old = config.wnd_font;

	config.wnd_font = hfont_new;

	toolbar_setfont ();

	if (hfont_old)
		DeleteObject (hfont_old);
}

VOID ctrl_setsegments (
	_In_ HWND hwnd,
	_In_ INT first_id,
	_In_ INT last_id,
	_In_ ULONG_PTR style,
	_In_ ULONG_PTR last_style
)
{
	ULONG_PTR segment;

	for (INT id = first_id; id <= last_id; id++)
	{
		segment = (id == last_id) ? (last_style | R_SEGMENT_LAST) : style;

		if (id == first_id)
			segment |= R_SEGMENT_FIRST;

		SetPropW (GetDlgItem (hwnd, id), L"r_segment", (HANDLE)segment);
	}
}

VOID ctrl_fitsegments (
	_In_ HWND hwnd,
	_In_ INT first_id,
	_In_ INT last_id
)
{
	HDWP hdefer;
	HWND hctrl;
	RECT first_rect;
	RECT last_rect;
	RECT part_rect;
	ULONG_PTR segment;
	LONG face_width = 0;
	LONG part_x;
	BOOLEAN is_placed;
	LONG padding;
	LONG width;
	LONG x;
	LONG total = 0;

	hctrl = GetDlgItem (hwnd, first_id);

	if (!hctrl || !GetDlgItem (hwnd, last_id))
		return;

	segment = (ULONG_PTR)GetPropW (hctrl, L"r_segment");

	padding = r_dc_getdpi (R_SEGMENT_RAILPADDING, r_dc_getwindowdpi (hwnd));

	for (INT id = first_id; id <= last_id; id++)
	{
		hctrl = GetDlgItem (hwnd, id);

		if (hctrl)
			face_width = max (face_width, theme_getsegmentwidth (hctrl));
	}

	for (INT id = first_id; id <= last_id; id++)
		total += face_width + ((id == first_id) ? padding : 0) + ((id == last_id) ? padding : 0);

	GetWindowRect (GetDlgItem (hwnd, first_id), &first_rect);
	GetWindowRect (GetDlgItem (hwnd, last_id), &last_rect);

	MapWindowPoints (HWND_DESKTOP, hwnd, (PPOINT)&first_rect, 2);
	MapWindowPoints (HWND_DESKTOP, hwnd, (PPOINT)&last_rect, 2);

	x = (segment & R_SEGMENT_ALIGNRIGHT) ? (last_rect.right - total) : first_rect.left;

	is_placed = TRUE;
	part_x = x;

	for (INT id = first_id; id <= last_id && is_placed; id++)
	{
		width = face_width + ((id == first_id) ? padding : 0) + ((id == last_id) ? padding : 0);

		if (!GetWindowRect (GetDlgItem (hwnd, id), &part_rect))
		{
			is_placed = FALSE;
			break;
		}

		MapWindowPoints (HWND_DESKTOP, hwnd, (PPOINT)&part_rect, 2);

		is_placed = (part_rect.left == part_x && part_rect.top == first_rect.top && r_calc_rectwidth (&part_rect) == width && r_calc_rectheight (&part_rect) == r_calc_rectheight (&first_rect));

		part_x += width;
	}

	if (is_placed)
		return;

	hdefer = BeginDeferWindowPos (last_id - first_id + 1);

	for (INT id = first_id; id <= last_id; id++)
	{
		hctrl = GetDlgItem (hwnd, id);

		if (!hctrl)
			continue;

		width = face_width + ((id == first_id) ? padding : 0) + ((id == last_id) ? padding : 0);

		if (hdefer)
			hdefer = DeferWindowPos (hdefer, hctrl, NULL, x, first_rect.top, width, r_calc_rectheight (&first_rect), SWP_NOACTIVATE | SWP_NOZORDER | SWP_NOOWNERZORDER);

		if (!hdefer)
			SetWindowPos (hctrl, NULL, x, first_rect.top, width, r_calc_rectheight (&first_rect), SWP_NOACTIVATE | SWP_NOZORDER | SWP_NOOWNERZORDER);

		x += width;
	}

	if (hdefer)
		EndDeferWindowPos (hdefer);

	ctrl_redrawsegments (hwnd, first_id, last_id);
}

VOID ctrl_fitallsegments (
	_In_ HWND hwnd
)
{
	HWND hctrl;
	HWND hlast;
	ULONG_PTR segment;

	for (hctrl = GetWindow (hwnd, GW_CHILD); hctrl; hctrl = GetWindow (hctrl, GW_HWNDNEXT))
	{
		segment = (ULONG_PTR)GetPropW (hctrl, L"r_segment");

		if (!(segment & R_SEGMENT_FIRST))
			continue;

		hlast = hctrl;

		while (!((ULONG_PTR)GetPropW (hlast, L"r_segment") & R_SEGMENT_LAST))
		{
			if (!GetWindow (hlast, GW_HWNDNEXT) || !GetPropW (GetWindow (hlast, GW_HWNDNEXT), L"r_segment"))
				break;

			hlast = GetWindow (hlast, GW_HWNDNEXT);
		}

		ctrl_fitsegments (hwnd, GetDlgCtrlID (hctrl), GetDlgCtrlID (hlast));

		hctrl = hlast;
	}
}

_Ret_maybenull_
static HICON ctrl_loadsegmenticon (
	_In_ ULONG png_id,
	_In_ LONG icon_size
)
{
	HBITMAP hbitmap = NULL;
	HICON hicon;

	if (!png_id)
		return NULL;

	if (!NT_SUCCESS (r_res_loadimage (r_sys_getimagebase (), L"PNG", MAKEINTRESOURCE (png_id), &GUID_ContainerFormatPng, icon_size, icon_size, &hbitmap)) || !hbitmap)
		return NULL;

	hicon = r_dc_bitmaptoicon (hbitmap, icon_size, icon_size);

	DeleteObject (hbitmap);

	return hicon;
}

VOID ctrl_setsegmenticons (
	_In_ HWND hwnd,
	_In_ INT first_id,
	_In_ INT last_id,
	_In_reads_ (last_id - first_id + 1) CONST ULONG *png_ids,
	_In_reads_opt_ (last_id - first_id + 1) CONST ULONG *png_grey_ids
)
{
	HWND hctrl;
	LONG icon_size;

	ctrl_destroysegmenticons (hwnd, first_id, last_id);

	icon_size = r_dc_getdpi (R_SEGMENT_ICONSIZE, r_dc_getwindowdpi (hwnd));

	for (INT id = first_id; id <= last_id; id++)
	{
		hctrl = GetDlgItem (hwnd, id);

		if (!hctrl)
			continue;

		SetPropW (hctrl, L"r_segment_icon", ctrl_loadsegmenticon (png_ids[id - first_id], icon_size));

		if (png_grey_ids)
			SetPropW (hctrl, L"r_segment_icongray", ctrl_loadsegmenticon (png_grey_ids[id - first_id], icon_size));
	}

	ctrl_redrawsegments (hwnd, first_id, last_id);
}

VOID ctrl_setsegmentglyphs (
	_In_ HWND hwnd,
	_In_ INT first_id,
	_In_ INT last_id,
	_In_reads_ (last_id - first_id + 1) CONST ULONG *glyphs
)
{
	HWND hctrl;

	for (INT id = first_id; id <= last_id; id++)
	{
		hctrl = GetDlgItem (hwnd, id);

		if (hctrl)
			SetPropW (hctrl, L"r_segment_glyph", (HANDLE)(ULONG_PTR)glyphs[id - first_id]);
	}

	ctrl_redrawsegments (hwnd, first_id, last_id);
}

VOID ctrl_destroysegmenticons (
	_In_ HWND hwnd,
	_In_ INT first_id,
	_In_ INT last_id
)
{
	HICON hicon;
	HWND hctrl;

	for (INT id = first_id; id <= last_id; id++)
	{
		hctrl = GetDlgItem (hwnd, id);

		if (!hctrl)
			continue;

		hicon = (HICON)RemovePropW (hctrl, L"r_segment_icon");

		if (hicon)
			DestroyIcon (hicon);

		hicon = (HICON)RemovePropW (hctrl, L"r_segment_icongray");

		if (hicon)
			DestroyIcon (hicon);
	}
}

VOID ctrl_settabstopsegments (
	_In_ HWND hwnd,
	_In_ INT first_id,
	_In_ INT last_id
)
{
	HWND hctrl;
	INT target_id = 0;

	for (INT id = first_id; id <= last_id; id++)
	{
		hctrl = GetDlgItem (hwnd, id);

		if (hctrl && IsWindowEnabled (hctrl) && r_ctrl_isbuttonchecked (hwnd, id))
		{
			target_id = id;
			break;
		}
	}

	for (INT id = first_id; id <= last_id && !target_id; id++)
	{
		hctrl = GetDlgItem (hwnd, id);

		if (hctrl && IsWindowEnabled (hctrl))
			target_id = id;
	}

	for (INT id = first_id; id <= last_id; id++)
	{
		hctrl = GetDlgItem (hwnd, id);

		if (hctrl)
			r_wnd_addstyle (hwnd, id, (id == target_id) ? WS_TABSTOP : 0, WS_TABSTOP, GWL_STYLE);
	}
}

VOID ctrl_redrawsegments (
	_In_ HWND hwnd,
	_In_ INT first_id,
	_In_ INT last_id
)
{
	HWND hctrl;

	for (INT id = first_id; id <= last_id; id++)
	{
		hctrl = GetDlgItem (hwnd, id);

		if (hctrl)
			InvalidateRect (hctrl, NULL, FALSE);
	}
}
