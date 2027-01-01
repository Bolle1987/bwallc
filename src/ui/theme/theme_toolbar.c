// theme_toolbar.c
// bwall classic user interface, from Henry++'s routine library
//
// Copyright (c) 2012-2025 Henry++

#include "lib/routine.h"
#include "ui/theme/theme.h"
#include "ui/theme/theme_internal.h"

LRESULT CALLBACK theme_drawrebar (
	_In_ LPNMCUSTOMDRAW draw_info
)
{
	if (draw_info->dwDrawStage != CDDS_PREPAINT)
		return CDRF_DODEFAULT;

	switch (draw_info->dwDrawStage)
	{
		case CDDS_PREPAINT:
		{
			SetTextColor (draw_info->hdc, WND_TEXT_CLR);

			r_dc_fillrect (draw_info->hdc, &draw_info->rc, WND_BACKGROUND_CLR);

			return CDRF_NOTIFYITEMDRAW;
		}

		case CDDS_ITEMPREPAINT:
		{
			return CDRF_SKIPDEFAULT;
		}
	}

	return CDRF_DODEFAULT;
}

COLORREF theme_getlightshade (
	_In_ LONG percent
)
{
	if (r_theme_ishighcontrast ())
		return GetSysColor ((percent >= R_THEME_LIGHT_CHECKED) ? COLOR_HIGHLIGHT : COLOR_BTNFACE);

	return r_dc_mixcolor (GetSysColor (COLOR_BTNFACE), GetSysColor (COLOR_BTNSHADOW), percent);
}

LRESULT theme_drawtoolbarlight (
	_In_ LPNMTBCUSTOMDRAW draw_info
)
{
	UINT state;
	LONG shade = 0;

	if (r_theme_ishighcontrast ())
		return CDRF_DODEFAULT;

	switch (draw_info->nmcd.dwDrawStage)
	{
		case CDDS_PREPAINT:
		{
			return CDRF_NOTIFYITEMDRAW;
		}

		case CDDS_ITEMPREPAINT:
		{
			state = draw_info->nmcd.uItemState;

			if (state & CDIS_DISABLED)
			{
				shade = 0;
			}
			else if (state & CDIS_SELECTED)
			{
				shade = R_THEME_LIGHT_PRESSED;
			}
			else if (state & CDIS_CHECKED)
			{
				shade = (state & CDIS_HOT) ? R_THEME_LIGHT_PRESSED : R_THEME_LIGHT_CHECKED;
			}
			else if (state & CDIS_HOT)
			{
				shade = R_THEME_LIGHT_HOT;
			}

			if (shade)
				r_dc_fillrect (draw_info->nmcd.hdc, &draw_info->nmcd.rc, theme_getlightshade (shade));

			return TBCDRF_NOBACKGROUND | TBCDRF_NOEDGES;
		}
	}

	return CDRF_DODEFAULT;
}

LRESULT CALLBACK theme_drawtoolbar (
	_In_ LPNMTBCUSTOMDRAW draw_info
)
{
	switch (draw_info->nmcd.dwDrawStage)
	{
		case CDDS_PREPAINT:
		{
			return CDRF_NOTIFYITEMDRAW | CDRF_NOTIFYPOSTPAINT;
		}

		case CDDS_ITEMPREPAINT:
		{
			draw_info->clrText = WND_TEXT_CLR;
			draw_info->clrBtnHighlight = WND_HIGHLIGHT_CLR;
			draw_info->clrHighlightHotTrack = WND_HOT_CLR;

			draw_info->nStringBkMode = TRANSPARENT;
			draw_info->nHLStringBkMode = TRANSPARENT;

			return TBCDRF_HILITEHOTTRACK | TBCDRF_USECDCOLORS;
		}
	}

	return CDRF_DODEFAULT;
}

HWND toolbarstyle_hwnd = NULL;
static UINT s_toolbarstyle_switchid = 0;
static BOOLEAN s_toolbarstyle_ison = FALSE;
#define R_TOOLBAR_SPLIT_MAX 4

static UINT s_toolbarstyle_splitids[R_TOOLBAR_SPLIT_MAX] = {0};
static UINT s_toolbarstyle_splitopen = 0;

#define R_TOOLBAR_SWITCH_RED RGB (0xC4, 0x2B, 0x1C) // Windows 11 "critical"
#define R_TOOLBAR_SWITCH_GREEN RGB (0x0F, 0x7B, 0x0F) // Windows 11 "success"
#define R_TOOLBAR_SWITCH_RED_DARK RGB (0xFF, 0x99, 0xA4) // caption and frame on a dark face
#define R_TOOLBAR_SWITCH_GREEN_DARK RGB (0x6C, 0xCB, 0x5F)
#define R_TOOLBAR_SWITCH_PADDING 8 // left and right in the switch, logical px
#define R_TOOLBAR_SWITCH_GAP 4 // between shield and caption, logical px

static VOID theme_gettoolbarprotectcolors (
	_In_ BOOLEAN is_dark,
	_Out_ PR_TOOLBAR_PROTECTCOLORS colors
)
{
	theme_getprotectcolors (is_dark, s_toolbarstyle_ison, colors);
}

VOID theme_getprotectcolors (
	_In_ BOOLEAN is_dark,
	_In_ BOOLEAN is_on,
	_Out_ PR_TOOLBAR_PROTECTCOLORS colors
)
{
	COLORREF base_clr;
	COLORREF bg_clr;

	if (r_theme_ishighcontrast ())
	{
		colors->fill = GetSysColor (COLOR_BTNFACE);
		colors->border = GetSysColor (COLOR_BTNTEXT);
		colors->hot = GetSysColor (COLOR_BTNFACE);
		colors->pressed = GetSysColor (COLOR_HIGHLIGHT);
		colors->text = GetSysColor (COLOR_BTNTEXT);
		colors->line = GetSysColor (COLOR_BTNTEXT);

		return;
	}

	base_clr = is_on ? R_TOOLBAR_SWITCH_GREEN : R_TOOLBAR_SWITCH_RED;

	if (is_dark)
	{
		bg_clr = WND_BACKGROUND_CLR;

		colors->fill = r_dc_mixcolor (base_clr, bg_clr, 68);
		colors->hot = r_dc_mixcolor (base_clr, bg_clr, 55);
		colors->pressed = r_dc_mixcolor (base_clr, bg_clr, 45);
		colors->border = r_dc_mixcolor (base_clr, bg_clr, 30);
		colors->line = r_dc_mixcolor (base_clr, bg_clr, 40);
		colors->text = is_on ? R_TOOLBAR_SWITCH_GREEN_DARK : R_TOOLBAR_SWITCH_RED_DARK;
	}
	else
	{
		bg_clr = RGB (0xFF, 0xFF, 0xFF);

		colors->fill = r_dc_mixcolor (base_clr, bg_clr, 80);
		colors->hot = r_dc_mixcolor (base_clr, bg_clr, 70);
		colors->pressed = r_dc_mixcolor (base_clr, bg_clr, 60);
		colors->border = r_dc_mixcolor (base_clr, bg_clr, 45);
		colors->line = r_dc_mixcolor (base_clr, bg_clr, 55);
		colors->text = base_clr;
	}
}

// mixed into white an amber turns beige, so the light theme takes separate ambers for faces, frame
// and caption
#define R_TINT_AMBER RGB (0xFF, 0xC8, 0x32) // the faces, light theme
#define R_TINT_AMBER_BORDER RGB (0xE0, 0xB8, 0x4A)
#define R_TINT_AMBER_TEXT RGB (0x8A, 0x5A, 0x00)
#define R_TINT_AMBER_DARK RGB (0xC8, 0x8A, 0x00)
#define R_TINT_AMBER_DARK_TEXT RGB (0xFC, 0xE1, 0x00) // caption and frame on a dark face (Windows 11 "caution")

VOID theme_getcautioncolors (
	_In_ BOOLEAN is_dark,
	_Out_ PR_TOOLBAR_PROTECTCOLORS colors
)
{
	COLORREF bg_clr;

	if (r_theme_ishighcontrast ())
	{
		theme_getprotectcolors (is_dark, FALSE, colors);
		return;
	}

	if (is_dark)
	{
		bg_clr = WND_BACKGROUND_CLR;

		colors->fill = r_dc_mixcolor (R_TINT_AMBER_DARK, bg_clr, 68);
		colors->hot = r_dc_mixcolor (R_TINT_AMBER_DARK, bg_clr, 55);
		colors->pressed = r_dc_mixcolor (R_TINT_AMBER_DARK, bg_clr, 45);
		colors->border = r_dc_mixcolor (R_TINT_AMBER_DARK, bg_clr, 30);
		colors->line = r_dc_mixcolor (R_TINT_AMBER_DARK, bg_clr, 40);
		colors->text = R_TINT_AMBER_DARK_TEXT;
	}
	else
	{
		bg_clr = RGB (0xFF, 0xFF, 0xFF);

		colors->fill = r_dc_mixcolor (R_TINT_AMBER, bg_clr, 80);
		colors->hot = r_dc_mixcolor (R_TINT_AMBER, bg_clr, 70);
		colors->pressed = r_dc_mixcolor (R_TINT_AMBER, bg_clr, 60);
		colors->border = R_TINT_AMBER_BORDER;
		colors->line = r_dc_mixcolor (R_TINT_AMBER_BORDER, bg_clr, 30);
		colors->text = R_TINT_AMBER_TEXT;
	}
}

static COLORREF theme_getstatusdotcolor (
	_In_ BOOLEAN is_dark
)
{
	if (r_theme_ishighcontrast ())
		return GetSysColor (COLOR_BTNTEXT);

	if (is_dark)
		return s_toolbarstyle_ison ? R_TOOLBAR_SWITCH_GREEN_DARK : R_TOOLBAR_SWITCH_RED_DARK;

	return s_toolbarstyle_ison ? R_TOOLBAR_SWITCH_GREEN : R_TOOLBAR_SWITCH_RED;
}

// device pixels; a part is as wide as its text plus this, the text starts half of it after the left
// edge of the part
LONG theme_getstatusbarspacing (
	_In_ LONG dpi_value
)
{
	return r_dc_getdpi (32, dpi_value);
}

LRESULT CALLBACK theme_statusbar_subclassproc (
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

			context->htheme = r_dc_openthemedata (hwnd, VSCLASS_STATUS, r_dc_getwindowdpi (hwnd));

			break;
		}

		case WM_ERASEBKGND:
		{
			return TRUE;
		}

		case WM_PAINT:
		{
			R_THEME_TABCOLORS colors;
			PAINTSTRUCT ps;
			RECT rect = {0};
			RECT part = {0};
			RECT text_rect;
			RECT line_rect;
			RECT dot_rect;
			R_STRINGREF label_sr;
			R_STRINGREF value_sr;
			SIZE size = {0};
			PR_STRING string;
			COLORREF bg_clr;
			COLORREF text_clr;
			COLORREF gray_clr;
			HDC hdc;
			LONG dpi_value;
			LONG spacing;
			LONG line_width;
			LONG dot_size;
			LONG parts;
			BOOLEAN is_dark;
			BOOLEAN is_highcontrast;

			hdc = BeginPaint (hwnd, &ps);

			if (!hdc)
				return 0;

			is_dark = r_theme_isenabled ();
			is_highcontrast = r_theme_ishighcontrast ();

			dpi_value = r_dc_getwindowdpi (hwnd);

			theme_gettabcolors (R_TABSTYLE_GROUPED, is_dark, FALSE, FALSE, &colors);

			if (is_dark)
			{
				bg_clr = WND_BACKGROUND_CLR;
				text_clr = WND_TEXT_CLR;
				gray_clr = RGB (0xA0, 0xA0, 0xA0);
			}
			else
			{
				bg_clr = GetSysColor (COLOR_BTNFACE);
				text_clr = GetSysColor (COLOR_BTNTEXT);
				gray_clr = is_highcontrast ? text_clr : GetSysColor (COLOR_GRAYTEXT);
			}

			r_dc_fixfont (hdc, hwnd, 0);

			SetBkMode (hdc, TRANSPARENT);

			GetClientRect (hwnd, &rect);

			r_dc_fillrect (hdc, &ps.rcPaint, bg_clr);

			line_width = max (r_dc_getdpi (1, dpi_value), 1);

			line_rect = rect;
			line_rect.bottom = line_rect.top + line_width;

			r_dc_fillrect (hdc, &line_rect, colors.block_border);

			spacing = theme_getstatusbarspacing (dpi_value);

			parts = r_status_getparts (hwnd, 0);

			for (LONG i = 0; i < parts; i++)
			{
				if (!r_status_getrect (hwnd, 0, i, &part))
					continue;

				string = r_status_gettext (hwnd, 0, i, NULL);

				if (!string)
					continue;

				if (!string->sr.length)
				{
					r_obj_dereference (string);
					continue;
				}

				text_rect = part;
				text_rect.top = rect.top + line_width;
				text_rect.bottom = rect.bottom;

				if (i == 0)
				{
					dot_size = r_dc_getdpi (8, dpi_value);

					dot_rect.left = text_rect.left + r_dc_getdpi (8, dpi_value);
					dot_rect.top = text_rect.top + (r_calc_rectheight (&text_rect) - dot_size) / 2;
					dot_rect.right = dot_rect.left + dot_size;
					dot_rect.bottom = dot_rect.top + dot_size;

					r_dc_fillroundrect (hdc, &dot_rect, dot_size / 2, theme_getstatusdotcolor (is_dark), theme_getstatusdotcolor (is_dark));

					text_rect.left = dot_rect.right + r_dc_getdpi (6, dpi_value);

					r_dc_drawtext (NULL, hdc, &string->sr, &text_rect, 0, 0, DT_SINGLELINE | DT_VCENTER | DT_LEFT | DT_NOPREFIX | DT_END_ELLIPSIS, text_clr);
				}
				else
				{
					if (i > 1)
					{
						line_rect.left = part.left;
						line_rect.right = part.left + line_width;
						line_rect.top = text_rect.top + r_dc_getdpi (5, dpi_value);
						line_rect.bottom = text_rect.bottom - r_dc_getdpi (5, dpi_value);

						r_dc_fillrect (hdc, &line_rect, colors.block_border);
					}

					text_rect.left += spacing / 2;

					label_sr = string->sr;
					value_sr.buffer = NULL;
					value_sr.length = 0;

					for (SIZE_T j = string->sr.length / sizeof (WCHAR); j > 1; j--)
					{
						if (string->buffer[j - 2] == L':' && string->buffer[j - 1] == L' ')
						{
							label_sr.length = j * sizeof (WCHAR);
							value_sr.buffer = string->buffer + j;
							value_sr.length = string->sr.length - label_sr.length;

							break;
						}
					}

					r_dc_drawtext (NULL, hdc, &label_sr, &text_rect, 0, 0, DT_SINGLELINE | DT_VCENTER | DT_LEFT | DT_NOPREFIX, value_sr.length ? gray_clr : text_clr);

					if (value_sr.length)
					{
						GetTextExtentPoint32W (hdc, label_sr.buffer, (INT)(label_sr.length / sizeof (WCHAR)), &size);

						text_rect.left += size.cx;

						r_dc_drawtext (NULL, hdc, &value_sr, &text_rect, 0, 0, DT_SINGLELINE | DT_VCENTER | DT_LEFT | DT_NOPREFIX, text_clr);
					}
				}

				r_obj_dereference (string);
			}

			EndPaint (hwnd, &ps);

			return 0;
		}
	}

	return CallWindowProcW (wnd_proc, hwnd, msg, wparam, lparam);
}

VOID theme_settoolbarstyle (
	_In_opt_ HWND htoolbar,
	_In_ UINT switch_id,
	_In_ BOOLEAN is_switchon
)
{
	toolbarstyle_hwnd = htoolbar;
	s_toolbarstyle_switchid = switch_id;
	s_toolbarstyle_ison = is_switchon;

	if (htoolbar)
		InvalidateRect (htoolbar, NULL, TRUE);
}

// the toolbar measures the caption in its own font, but the switch draws it semibold, so the switch
// gets its width from here (device pixels)
LONG theme_gettoolbarswitchwidth (
	_In_ HWND htoolbar,
	_In_ LPCWSTR text
)
{
	SIZE text_size = {0};
	HIMAGELIST himl;
	HGDIOBJ hold_font = NULL;
	HFONT hfont;
	HFONT hfont_bold;
	HDC hdc;
	LONG dpi_value;
	INT icon_cx = 0, icon_cy = 0;

	dpi_value = r_dc_getwindowdpi (htoolbar);

	hdc = GetDC (htoolbar);

	if (hdc)
	{
		hfont = (HFONT)SendMessageW (htoolbar, WM_GETFONT, 0, 0);
		hfont_bold = theme_gettabboldfont (hfont);

		if (hfont_bold)
		{
			hold_font = SelectObject (hdc, hfont_bold);
		}
		else if (hfont)
		{
			hold_font = SelectObject (hdc, hfont);
		}

		GetTextExtentPoint32W (hdc, text, (INT)wcslen (text), &text_size);

		if (hold_font)
			SelectObject (hdc, hold_font);

		ReleaseDC (htoolbar, hdc);
	}

	himl = (HIMAGELIST)SendMessageW (htoolbar, TB_GETIMAGELIST, 0, 0);

	if (himl)
		ImageList_GetIconSize (himl, &icon_cx, &icon_cy);

	return icon_cx + r_dc_getdpi (R_TOOLBAR_SWITCH_GAP, dpi_value) + text_size.cx + 2 * r_dc_getdpi (R_TOOLBAR_SWITCH_PADDING, dpi_value) + r_dc_getdpi (R_TABSTYLE_TABGAP, dpi_value);
}

// the control places the icon from the top of the item rect, so it would sit above the middle of
// the face; the faces and their content follow these rows instead (theme_drawtoolbargroups)
VOID theme_gettoolbarfacerows (
	_In_ LPCRECT item_rect,
	_In_ LONG dpi_value,
	_Out_ PLONG top,
	_Out_ PLONG bottom
)
{
	LONG face_height;

	face_height = min (r_dc_getdpi (R_TABSTYLE_MAINFACEHEIGHT, dpi_value), item_rect->bottom - item_rect->top);

	*top = item_rect->top + ((item_rect->bottom - item_rect->top) - face_height) / 2;
	*bottom = *top + face_height;
}

static LONG theme_gettoolbariconpadding (
	_In_ LONG icon_cy,
	_In_ LONG dpi_value
)
{
	return max ((r_dc_getdpi (R_TABSTYLE_MAINFACEHEIGHT, dpi_value) - icon_cy) / 2, 0);
}

LONG theme_gettoolbarbuttonwidth (
	_In_ HWND htoolbar,
	_In_ BOOLEAN is_dropdown
)
{
	HIMAGELIST himl;
	LONG dpi_value;
	LONG content_width;
	INT icon_cx = 0, icon_cy = 0;

	dpi_value = r_dc_getwindowdpi (htoolbar);

	himl = (HIMAGELIST)SendMessageW (htoolbar, TB_GETIMAGELIST, 0, 0);

	if (himl)
		ImageList_GetIconSize (himl, &icon_cx, &icon_cy);

	content_width = icon_cx + 2 * theme_gettoolbariconpadding (icon_cy, dpi_value);

	if (is_dropdown)
		content_width += r_dc_getdpi (R_TABSTYLE_SPLITWIDTH, dpi_value);

	return content_width + 2 * (r_dc_getdpi (R_TABSTYLE_TABGAP, dpi_value) / 2);
}

VOID theme_settoolbarsplit (
	_In_ UINT command_id,
	_In_ BOOLEAN is_menuopen
)
{
	BOOLEAN is_known = FALSE;

	for (ULONG_PTR i = 0; i < RTL_NUMBER_OF (s_toolbarstyle_splitids); i++)
	{
		if (s_toolbarstyle_splitids[i] == command_id)
			is_known = TRUE;
	}

	for (ULONG_PTR i = 0; i < RTL_NUMBER_OF (s_toolbarstyle_splitids) && !is_known; i++)
	{
		if (!s_toolbarstyle_splitids[i])
		{
			s_toolbarstyle_splitids[i] = command_id;
			is_known = TRUE;
		}
	}

	if (is_menuopen)
	{
		s_toolbarstyle_splitopen = command_id;
	}
	else if (s_toolbarstyle_splitopen == command_id)
	{
		s_toolbarstyle_splitopen = 0;
	}

	if (toolbarstyle_hwnd)
	{
		InvalidateRect (toolbarstyle_hwnd, NULL, FALSE);
		UpdateWindow (toolbarstyle_hwnd);
	}
}


#define R_TOOLBAR_BOUNDS_MAX 64

static HIMAGELIST s_toolbarbounds_himl = NULL;
static INT s_toolbarbounds_cx = 0;
static RECT s_toolbarbounds_rect[R_TOOLBAR_BOUNDS_MAX];
static BOOLEAN s_toolbarbounds_isset[R_TOOLBAR_BOUNDS_MAX];

static VOID theme_gettoolbarimagebounds (
	_In_ HIMAGELIST himl,
	_In_ INT image_id,
	_In_ INT icon_cx,
	_In_ INT icon_cy,
	_Out_ PRECT bounds
)
{
	BITMAPINFO bmi = {0};
	IMAGEINFO image_info = {0};
	HDC hdc;
	LONG width;
	LONG height;
	BYTE alpha;

	SetRect (bounds, 0, 0, icon_cx, icon_cy);

	if (image_id < 0 || image_id >= R_TOOLBAR_BOUNDS_MAX)
		return;

	if (s_toolbarbounds_himl != himl || s_toolbarbounds_cx != icon_cx)
	{
		s_toolbarbounds_himl = himl;
		s_toolbarbounds_cx = icon_cx;

		RtlZeroMemory (s_toolbarbounds_isset, sizeof (s_toolbarbounds_isset));
	}

	if (s_toolbarbounds_isset[image_id])
	{
		*bounds = s_toolbarbounds_rect[image_id];

		return;
	}

	if (!ImageList_GetImageInfo (himl, image_id, &image_info) || !image_info.hbmImage)
		return;

	width = image_info.rcImage.right - image_info.rcImage.left;
	height = image_info.rcImage.bottom - image_info.rcImage.top;

	if (width <= 0 || height <= 0)
		return;

	bmi.bmiHeader.biSize = sizeof (BITMAPINFOHEADER);
	bmi.bmiHeader.biWidth = width;
	bmi.bmiHeader.biHeight = -height; // top-down
	bmi.bmiHeader.biPlanes = 1;
	bmi.bmiHeader.biBitCount = 32;
	bmi.bmiHeader.biCompression = BI_RGB;

	hdc = GetDC (NULL);

	if (hdc)
	{
		BITMAP bm = {0};
		PULONG row_bits;

		if (GetObjectW (image_info.hbmImage, sizeof (bm), &bm) && bm.bmBitsPixel == 32 && bm.bmWidth >= image_info.rcImage.right)
		{
			bmi.bmiHeader.biWidth = bm.bmWidth;
			bmi.bmiHeader.biHeight = -bm.bmHeight;

			row_bits = r_mem_allocate (sizeof (ULONG) * (SIZE_T)bm.bmWidth * (SIZE_T)bm.bmHeight);

			if (GetDIBits (hdc, image_info.hbmImage, 0, (UINT)bm.bmHeight, row_bits, &bmi, DIB_RGB_COLORS))
			{
				RECT found = {LONG_MAX, LONG_MAX, LONG_MIN, LONG_MIN};

				for (LONG y = 0; y < height; y++)
				{
					for (LONG x = 0; x < width; x++)
					{
						alpha = (BYTE)(row_bits[(SIZE_T)(image_info.rcImage.top + y) * (SIZE_T)bm.bmWidth + (SIZE_T)(image_info.rcImage.left + x)] >> 24);

						if (alpha < 96) // the soft shadow under a picture (alpha up to about 70) does not count
							continue;

						found.left = min (found.left, x);
						found.top = min (found.top, y);
						found.right = max (found.right, x + 1);
						found.bottom = max (found.bottom, y + 1);
					}
				}

				if (found.right > found.left && found.bottom > found.top)
					*bounds = found;
			}

			r_mem_free (row_bits);
		}

		ReleaseDC (NULL, hdc);
	}

	s_toolbarbounds_rect[image_id] = *bounds;
	s_toolbarbounds_isset[image_id] = TRUE;
}

static LONG theme_gettoolbarsplitx (
	_In_ HWND htoolbar,
	_In_ LPCRECT face_rect
)
{
	return max (face_rect->right - r_dc_getdpi (R_TABSTYLE_SPLITWIDTH, r_dc_getwindowdpi (htoolbar)), face_rect->left);
}

static BOOLEAN theme_istoolbarsplit (
	_In_ UINT_PTR command_id
)
{
	if (!command_id)
		return FALSE;

	for (ULONG_PTR i = 0; i < RTL_NUMBER_OF (s_toolbarstyle_splitids); i++)
	{
		if (s_toolbarstyle_splitids[i] == command_id)
			return TRUE;
	}

	return FALSE;
}

// ImageList_DrawIndirect with ILS_SATURATE | ILS_ALPHA draws the 32-bit images in full color, so the
// gray is made here from the bits of the image list
static BOOLEAN theme_drawtoolbarimagegrey (
	_In_ HDC hdc,
	_In_ HIMAGELIST himl,
	_In_ INT image_id,
	_In_ LONG x,
	_In_ LONG y
)
{
	BLENDFUNCTION blend = {AC_SRC_OVER, 0, 150, AC_SRC_ALPHA};
	BITMAPINFO bmi = {0};
	IMAGEINFO image_info = {0};
	BITMAP bm = {0};
	PULONG src_bits;
	PULONG dst_bits = NULL;
	HBITMAP hdib;
	HGDIOBJ hold_bitmap;
	HDC hdc_screen;
	HDC hdc_mem;
	LONG width;
	LONG height;
	BOOLEAN is_premultiplied = TRUE;
	BOOLEAN is_success = FALSE;

	if (!ImageList_GetImageInfo (himl, image_id, &image_info) || !image_info.hbmImage)
		return FALSE;

	if (!GetObjectW (image_info.hbmImage, sizeof (bm), &bm) || bm.bmBitsPixel != 32)
		return FALSE;

	width = image_info.rcImage.right - image_info.rcImage.left;
	height = image_info.rcImage.bottom - image_info.rcImage.top;

	if (width <= 0 || height <= 0 || bm.bmWidth < image_info.rcImage.right)
		return FALSE;

	hdc_screen = GetDC (NULL);

	if (!hdc_screen)
		return FALSE;

	src_bits = r_mem_allocate (sizeof (ULONG) * (SIZE_T)bm.bmWidth * (SIZE_T)bm.bmHeight);

	bmi.bmiHeader.biSize = sizeof (BITMAPINFOHEADER);
	bmi.bmiHeader.biWidth = bm.bmWidth;
	bmi.bmiHeader.biHeight = -bm.bmHeight;
	bmi.bmiHeader.biPlanes = 1;
	bmi.bmiHeader.biBitCount = 32;
	bmi.bmiHeader.biCompression = BI_RGB;

	if (GetDIBits (hdc_screen, image_info.hbmImage, 0, (UINT)bm.bmHeight, src_bits, &bmi, DIB_RGB_COLORS))
	{
		bmi.bmiHeader.biWidth = width;
		bmi.bmiHeader.biHeight = -height;

		hdib = CreateDIBSection (hdc_screen, &bmi, DIB_RGB_COLORS, (PVOID_PTR)&dst_bits, NULL, 0);

		if (hdib && dst_bits)
		{
			// straight or premultiplied alpha: a color channel above its alpha means straight
			for (LONG py = 0; py < height && is_premultiplied; py++)
			{
				for (LONG px = 0; px < width; px++)
				{
					ULONG pixel = src_bits[(SIZE_T)(image_info.rcImage.top + py) * (SIZE_T)bm.bmWidth + (SIZE_T)(image_info.rcImage.left + px)];
					ULONG a = pixel >> 24;

					if (((pixel >> 16) & 0xFF) > a || ((pixel >> 8) & 0xFF) > a || (pixel & 0xFF) > a)
					{
						is_premultiplied = FALSE;
						break;
					}
				}
			}

			for (LONG py = 0; py < height; py++)
			{
				for (LONG px = 0; px < width; px++)
				{
					ULONG pixel = src_bits[(SIZE_T)(image_info.rcImage.top + py) * (SIZE_T)bm.bmWidth + (SIZE_T)(image_info.rcImage.left + px)];
					ULONG a = pixel >> 24;
					ULONG r = (pixel >> 16) & 0xFF;
					ULONG g = (pixel >> 8) & 0xFF;
					ULONG b = pixel & 0xFF;
					ULONG gray;

					if (is_premultiplied && a)
					{
						r = r * 255 / a;
						g = g * 255 / a;
						b = b * 255 / a;
					}

					gray = (r * 299 + g * 587 + b * 114) / 1000;
					gray = (gray * 60 + 128 * 40) / 100;

					gray = gray * a / 255; // premultiplied for AlphaBlend

					dst_bits[(SIZE_T)py * (SIZE_T)width + (SIZE_T)px] = (a << 24) | (gray << 16) | (gray << 8) | gray;
				}
			}

			hdc_mem = CreateCompatibleDC (hdc);

			if (hdc_mem)
			{
				hold_bitmap = SelectObject (hdc_mem, hdib);

				is_success = !!AlphaBlend (hdc, x, y, width, height, hdc_mem, 0, 0, width, height, blend);

				SelectObject (hdc_mem, hold_bitmap);
				DeleteDC (hdc_mem);
			}
		}

		if (hdib)
			DeleteObject (hdib);
	}

	r_mem_free (src_bits);

	ReleaseDC (NULL, hdc_screen);

	return is_success;
}

static COLORREF theme_gettoolbararrowcolor (
	_In_ BOOLEAN is_dark,
	_In_ BOOLEAN is_highcontrast,
	_In_ BOOLEAN is_pressed,
	_In_ BOOLEAN is_disabled
)
{
	if (is_highcontrast)
		return GetSysColor (is_disabled ? COLOR_GRAYTEXT : (is_pressed ? COLOR_HIGHLIGHTTEXT : COLOR_BTNTEXT));

	if (is_dark)
		return is_disabled ? RGB (0x80, 0x80, 0x80) : WND_TEXT_CLR; // WND_GRAYTEXT_CLR vanishes on the dark tint

	return GetSysColor (is_disabled ? COLOR_GRAYTEXT : COLOR_BTNTEXT);
}

static VOID theme_drawtoolbararrow (
	_In_ HDC hdc,
	_In_ LPCRECT face_rect,
	_In_ LONG arrow_x,
	_In_ LONG arrow_width,
	_In_ COLORREF arrow_clr
)
{
	POINT arrow[3];
	HBRUSH hbrush;
	HGDIOBJ hold_brush;
	HGDIOBJ hold_pen;
	LONG arrow_height;
	LONG arrow_y;

	arrow_height = arrow_width / 2;
	arrow_y = face_rect->top + ((face_rect->bottom - face_rect->top) - arrow_height) / 2;

	arrow[0].x = arrow_x;
	arrow[0].y = arrow_y;
	arrow[1].x = arrow_x + arrow_width;
	arrow[1].y = arrow_y;
	arrow[2].x = arrow_x + arrow_width / 2;
	arrow[2].y = arrow_y + arrow_height;

	hbrush = CreateSolidBrush (arrow_clr);

	if (!hbrush)
		return;

	hold_brush = SelectObject (hdc, hbrush);
	hold_pen = SelectObject (hdc, GetStockObject (NULL_PEN));

	Polygon (hdc, arrow, RTL_NUMBER_OF (arrow));

	SelectObject (hdc, hold_pen);
	SelectObject (hdc, hold_brush);

	DeleteObject (hbrush);
}

static VOID theme_drawtoolbarcontent (
	_In_ LPNMTBCUSTOMDRAW draw_info,
	_In_ LPCRECT face_rect,
	_In_ BOOLEAN is_dark,
	_In_ BOOLEAN is_highcontrast,
	_In_ BOOLEAN is_pressed,
	_In_ BOOLEAN is_disabled,
	_In_ LONG dpi_value
)
{
	IMAGELISTDRAWPARAMS ildp = {0};
	TBBUTTONINFOW tbi = {0};
	HIMAGELIST himl;
	HWND htoolbar;
	RECT bounds;
	RECT icon_rect;
	LONG split_x;
	LONG arrow_x;
	LONG arrow_width;
	LONG pair_gap;
	LONG image_x, image_y;
	INT icon_cx = 0, icon_cy = 0;
	INT image_id;
	BOOLEAN is_dropdown;
	BOOLEAN is_split;

	htoolbar = draw_info->nmcd.hdr.hwndFrom;

	tbi.cbSize = sizeof (tbi);
	tbi.dwMask = TBIF_IMAGE | TBIF_STYLE;

	if (SendMessageW (htoolbar, TB_GETBUTTONINFOW, (WPARAM)draw_info->nmcd.dwItemSpec, (LPARAM)&tbi) == -1)
		return;

	image_id = tbi.iImage;

	is_split = theme_istoolbarsplit (draw_info->nmcd.dwItemSpec);
	is_dropdown = !!(tbi.fsStyle & BTNS_WHOLEDROPDOWN) || is_split;

	himl = (HIMAGELIST)SendMessageW (htoolbar, TB_GETIMAGELIST, 0, 0);

	if (himl && image_id >= 0)
		ImageList_GetIconSize (himl, &icon_cx, &icon_cy);

	if (himl && icon_cx)
	{
		theme_gettoolbarimagebounds (himl, image_id, icon_cx, icon_cy, &bounds);
	}
	else
	{
		SetRectEmpty (&bounds);
	}

	icon_rect = *face_rect;

	arrow_width = r_dc_getdpi (R_TABSTYLE_DROPDOWNWIDTH, dpi_value);
	pair_gap = r_dc_getdpi (R_TABSTYLE_DROPDOWNGAP, dpi_value);
	arrow_x = 0;

	if (is_split)
	{
		split_x = theme_gettoolbarsplitx (htoolbar, face_rect);
		icon_rect.right = split_x;

		arrow_x = split_x + ((face_rect->right - split_x) - arrow_width) / 2;
	}

	image_x = icon_rect.left + ((icon_rect.right - icon_rect.left) - (bounds.right - bounds.left)) / 2 - bounds.left;
	image_y = icon_rect.top + ((icon_rect.bottom - icon_rect.top) - (bounds.bottom - bounds.top)) / 2 - bounds.top;

	if (is_dropdown && !is_split)
	{
		image_x = face_rect->left + ((face_rect->right - face_rect->left) - ((bounds.right - bounds.left) + pair_gap + arrow_width)) / 2 - bounds.left;
		arrow_x = image_x + bounds.right + pair_gap;
	}

	if (himl && icon_cx)
	{
		ildp.cbSize = sizeof (ildp);
		ildp.himl = himl;
		ildp.i = image_id;
		ildp.hdcDst = draw_info->nmcd.hdc;
		ildp.x = image_x;
		ildp.y = image_y;
		ildp.rgbBk = CLR_NONE;
		ildp.rgbFg = CLR_NONE;
		ildp.fStyle = ILD_TRANSPARENT;
		ildp.fState = is_disabled ? ILS_ALPHA : ILS_NORMAL;
		ildp.Frame = is_disabled ? 128 : 0;

		if (!is_disabled || !theme_drawtoolbarimagegrey (draw_info->nmcd.hdc, himl, image_id, image_x, image_y))
			ImageList_DrawIndirect (&ildp);
	}

	if (!is_dropdown)
		return;

	theme_drawtoolbararrow (draw_info->nmcd.hdc, face_rect, arrow_x, arrow_width, theme_gettoolbararrowcolor (is_dark, is_highcontrast, is_pressed, is_disabled));
}

static VOID theme_drawtoolbarsplitparts (
	_In_ HDC hdc,
	_In_ HWND htoolbar,
	_In_ LPCRECT base_rect,
	_In_ LONG split_x,
	_In_ PR_THEME_TABCOLORS colors,
	_In_ BOOLEAN is_dark,
	_In_ BOOLEAN is_highcontrast,
	_In_ BOOLEAN is_hot,
	_In_ BOOLEAN is_pressed,
	_In_ BOOLEAN is_arrowpressed,
	_In_ LONG dpi_value
)
{
	RECT segment_rect;
	POINT point;
	COLORREF fill_clr;
	LONG inset;
	LONG radius;
	BOOLEAN is_parthot[2] = {FALSE, FALSE};
	BOOLEAN is_partpressed[2];

	if (is_hot && GetCursorPos (&point) && ScreenToClient (htoolbar, &point))
	{
		is_parthot[1] = (point.x >= split_x);
		is_parthot[0] = !is_parthot[1];
	}

	is_partpressed[0] = is_pressed;
	is_partpressed[1] = is_arrowpressed;

	inset = r_dc_getdpi (3, dpi_value);
	radius = r_dc_getdpi (R_TABSTYLE_RADIUS, dpi_value);

	for (INT i = 0; i < 2; i++)
	{
		if (!is_parthot[i] && !is_partpressed[i])
			continue;

		segment_rect = *base_rect;

		segment_rect.top += inset;
		segment_rect.bottom -= inset;

		if (i == 0)
		{
			segment_rect.left += inset;
			segment_rect.right = split_x - max (r_dc_getdpi (1, dpi_value), 1);
		}
		else
		{
			segment_rect.left = split_x + max (r_dc_getdpi (1, dpi_value), 1);
			segment_rect.right = split_x + r_dc_getdpi (R_TABSTYLE_SPLITWIDTH, dpi_value) - max (r_dc_getdpi (1, dpi_value), 1);
		}

		if (segment_rect.right <= segment_rect.left)
			continue;

		if (is_highcontrast)
		{
			if (is_partpressed[i])
			{
				fill_clr = GetSysColor (COLOR_HIGHLIGHT);

				r_dc_fillroundrect (hdc, &segment_rect, radius, fill_clr, fill_clr);
			}
			else
			{
				theme_drawtoolbarface (hdc, &segment_rect, radius, 2, GetSysColor (COLOR_BTNFACE), GetSysColor (COLOR_HOTLIGHT));
			}
		}
		else
		{
			fill_clr = is_partpressed[i] ? (is_dark ? WND_HOT_CLR : theme_getlightshade (R_THEME_LIGHT_HOT)) : colors->block_hot;

			r_dc_fillroundrect (hdc, &segment_rect, radius, fill_clr, fill_clr);
		}
	}
}

static INT theme_gettoolbarcommand (
	_In_ HWND htoolbar,
	_In_ INT index
)
{
	TBBUTTON tbb = {0};

	if (!SendMessageW (htoolbar, TB_GETBUTTON, (WPARAM)index, (LPARAM)&tbb))
		return 0;

	if (tbb.fsStyle & BTNS_SEP)
		return 0;

	return tbb.idCommand;
}

static BOOLEAN theme_istoolbarprotect (
	_In_ HWND htoolbar,
	_In_ INT index
)
{
	INT switch_index;

	if (index < 0 || !s_toolbarstyle_switchid)
		return FALSE;

	switch_index = (INT)SendMessageW (htoolbar, TB_COMMANDTOINDEX, (WPARAM)s_toolbarstyle_switchid, 0);

	if (switch_index < 0)
		return FALSE;

	for (INT i = min (index, switch_index); i <= max (index, switch_index); i++)
	{
		if (!theme_gettoolbarcommand (htoolbar, i))
			return FALSE;
	}

	return TRUE;
}

static VOID theme_gettoolbarfield (
	_In_ HWND htoolbar,
	_In_ INT index,
	_In_ LPCRECT item_rect,
	_Out_ PRECT field_rect
)
{
	TBBUTTON tbb = {0};
	LONG width;

	*field_rect = *item_rect;

	if (theme_gettabshape () != R_TABSTYLE_GROUPED || index < 0 || theme_istoolbarprotect (htoolbar, index))
		return;

	if (!SendMessageW (htoolbar, TB_GETBUTTON, (WPARAM)index, (LPARAM)&tbb) || !tbb.idCommand)
		return;

	width = theme_gettoolbarbuttonwidth (htoolbar, (tbb.fsStyle & BTNS_WHOLEDROPDOWN) || theme_istoolbarsplit (tbb.idCommand));

	if (width >= item_rect->right - item_rect->left)
		return;

	field_rect->left = item_rect->left + ((item_rect->right - item_rect->left) - width) / 2;
	field_rect->right = field_rect->left + width;
}

BOOLEAN theme_istoolbarsplitpoint (
	_In_ HWND htoolbar,
	_In_ INT index,
	_In_ LONG x
)
{
	RECT item_rect;
	RECT face_rect;
	LONG inset_x;

	if (!SendMessageW (htoolbar, TB_GETITEMRECT, (WPARAM)index, (LPARAM)&item_rect))
		return FALSE;

	theme_gettoolbarfield (htoolbar, index, &item_rect, &face_rect);

	inset_x = r_dc_getdpi (R_TABSTYLE_TABGAP, r_dc_getwindowdpi (htoolbar)) / 2;

	face_rect.left += inset_x;
	face_rect.right -= inset_x;

	return (x >= theme_gettoolbarsplitx (htoolbar, &face_rect) && x < item_rect.right);
}

BOOLEAN theme_gettoolbarface (
	_In_ HWND htoolbar,
	_In_ INT command_id,
	_Out_ PRECT face_rect
)
{
	RECT item_rect;
	INT index;
	LONG inset_x;

	index = (INT)SendMessageW (htoolbar, TB_COMMANDTOINDEX, (WPARAM)command_id, 0);

	if (index < 0 || !SendMessageW (htoolbar, TB_GETITEMRECT, (WPARAM)index, (LPARAM)&item_rect))
		return FALSE;

	theme_gettoolbarfield (htoolbar, index, &item_rect, face_rect);

	inset_x = r_dc_getdpi (R_TABSTYLE_TABGAP, r_dc_getwindowdpi (htoolbar)) / 2;

	face_rect->left += inset_x;
	face_rect->right -= inset_x;

	return TRUE;
}

// a gap hidden by the owner joins the groups beside it into one block
static BOOLEAN theme_istoolbarhidden (
	_In_ HWND htoolbar,
	_In_ INT index
)
{
	TBBUTTON tbb = {0};

	if (!SendMessageW (htoolbar, TB_GETBUTTON, (WPARAM)index, (LPARAM)&tbb))
		return FALSE;

	return !!(tbb.fsState & TBSTATE_HIDDEN);
}

static INT theme_getnexttoolbarbutton (
	_In_ HWND htoolbar,
	_In_ INT index
)
{
	INT count;

	count = (INT)SendMessageW (htoolbar, TB_BUTTONCOUNT, 0, 0);

	for (INT i = index + 1; i < count; i++)
	{
		if (!theme_istoolbarhidden (htoolbar, i))
			return i;
	}

	return -1;
}

static BOOLEAN theme_gettoolbargroup (
	_In_ HWND htoolbar,
	_In_ INT index,
	_Out_ PRECT rect
)
{
	RECT last_rect;
	INT command_id;
	INT count;
	INT first;
	INT last;

	count = (INT)SendMessageW (htoolbar, TB_BUTTONCOUNT, 0, 0);

	first = index;
	last = index;

	for (INT i = index - 1; i >= 0; i--)
	{
		if (theme_istoolbarhidden (htoolbar, i))
			continue;

		command_id = theme_gettoolbarcommand (htoolbar, i);

		if (!command_id)
			break;

		first = i;
	}

	for (INT i = index + 1; i < count; i++)
	{
		if (theme_istoolbarhidden (htoolbar, i))
			continue;

		command_id = theme_gettoolbarcommand (htoolbar, i);

		if (!command_id)
			break;

		last = i;
	}

	if (!SendMessageW (htoolbar, TB_GETITEMRECT, (WPARAM)first, (LPARAM)rect) || !SendMessageW (htoolbar, TB_GETITEMRECT, (WPARAM)last, (LPARAM)&last_rect))
		return FALSE;

	rect->right = last_rect.right;

	return TRUE;
}

VOID theme_drawtoolbarface (
	_In_ HDC hdc,
	_In_ LPCRECT rect,
	_In_ LONG radius,
	_In_ LONG frame_width,
	_In_ COLORREF fill_clr,
	_In_ COLORREF border_clr
)
{
	RECT inner_rect;

	if (frame_width <= 1 || fill_clr == border_clr)
	{
		r_dc_fillroundrect (hdc, rect, radius, fill_clr, border_clr);

		return;
	}

	r_dc_fillroundrect (hdc, rect, radius, border_clr, border_clr);

	inner_rect = *rect;

	InflateRect (&inner_rect, -frame_width, -frame_width);

	r_dc_fillroundrect (hdc, &inner_rect, max (radius - frame_width, 0), fill_clr, fill_clr);
}

static VOID theme_drawtoolbarswitchcontent (
	_In_ LPNMTBCUSTOMDRAW draw_info,
	_In_ LPCRECT rect,
	_In_ COLORREF text_clr,
	_In_ BOOLEAN is_disabled,
	_In_ LONG dpi_value
)
{
	IMAGELISTDRAWPARAMS ildp = {0};
	TBBUTTONINFOW tbi = {0};
	PR_STRING text;
	HIMAGELIST himl;
	HWND htoolbar;
	HFONT hfont;
	HFONT hfont_bold;
	HGDIOBJ hold_font = NULL;
	HDC hdc;
	RECT text_rect;
	RECT bounds;
	SIZE text_size = {0};
	LONG image_x, image_y;
	LONG content_width;
	LONG gap;
	INT image_id;
	INT icon_cx = 0, icon_cy = 0;

	htoolbar = draw_info->nmcd.hdr.hwndFrom;
	hdc = draw_info->nmcd.hdc;

	tbi.cbSize = sizeof (tbi);
	tbi.dwMask = TBIF_IMAGE;

	image_id = (SendMessageW (htoolbar, TB_GETBUTTONINFOW, (WPARAM)draw_info->nmcd.dwItemSpec, (LPARAM)&tbi) != -1) ? tbi.iImage : I_IMAGENONE;

	text = r_toolbar_gettext (htoolbar, 0, (UINT)draw_info->nmcd.dwItemSpec);

	if (text && !text->sr.length)
		SAFE_DELETE_REFERENCE (text);

	hfont = (HFONT)SendMessageW (htoolbar, WM_GETFONT, 0, 0);
	hfont_bold = theme_gettabboldfont (hfont);

	if (hfont_bold)
	{
		hold_font = SelectObject (hdc, hfont_bold);
	}
	else if (hfont)
	{
		hold_font = SelectObject (hdc, hfont);
	}

	if (text)
		GetTextExtentPoint32W (hdc, text->buffer, (INT)(text->sr.length / sizeof (WCHAR)), &text_size);

	himl = (HIMAGELIST)SendMessageW (htoolbar, TB_GETIMAGELIST, 0, 0);

	if (himl && image_id >= 0)
		ImageList_GetIconSize (himl, &icon_cx, &icon_cy);

	SetRect (&bounds, 0, 0, icon_cx, icon_cy);

	if (himl && icon_cx)
		theme_gettoolbarimagebounds (himl, image_id, icon_cx, icon_cy, &bounds);

	gap = (icon_cx && text) ? r_dc_getdpi (R_TOOLBAR_SWITCH_GAP, dpi_value) : 0;
	content_width = (bounds.right - bounds.left) + gap + text_size.cx;

	image_x = rect->left + ((rect->right - rect->left) - content_width) / 2 - bounds.left;
	image_y = rect->top + ((rect->bottom - rect->top) - (bounds.bottom - bounds.top)) / 2 - bounds.top;

	if (himl && icon_cx)
	{
		ildp.cbSize = sizeof (ildp);
		ildp.himl = himl;
		ildp.i = image_id;
		ildp.hdcDst = hdc;
		ildp.x = image_x;
		ildp.y = image_y;
		ildp.rgbBk = CLR_NONE;
		ildp.rgbFg = CLR_NONE;
		ildp.fStyle = ILD_TRANSPARENT;
		ildp.fState = is_disabled ? ILS_ALPHA : ILS_NORMAL;
		ildp.Frame = 128;

		ImageList_DrawIndirect (&ildp);
	}

	if (text)
	{
		text_rect = *rect;
		text_rect.left = image_x + bounds.right + gap;
		text_rect.right = text_rect.left + text_size.cx;

		SetBkMode (hdc, TRANSPARENT);
		SetTextColor (hdc, text_clr);

		DrawTextW (hdc, text->buffer, (INT)(text->sr.length / sizeof (WCHAR)), &text_rect, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_NOCLIP);

		r_obj_dereference (text);
	}

	if (hold_font)
		SelectObject (hdc, hold_font);
}

LRESULT theme_drawtoolbargroups (
	_In_ LPNMTBCUSTOMDRAW draw_info
)
{
	R_TOOLBAR_PROTECTCOLORS protect = {0};
	R_THEME_TABCOLORS colors;
	BOOLEAN is_protect;
	RECT field_rect;
	RECT face_rect;
	RECT group_rect;
	RECT segment_rect;
	RECT line_rect;
	HWND htoolbar;
	HDC hdc;
	COLORREF fill_clr;
	LONG line_width;
	LONG line_height;
	INT command_id;
	LONG dpi_value;
	LONG inset_x;
	LONG inset_y;
	LONG radius;
	INT style;
	INT index;
	INT next_index;
	INT saved_dc;
	UINT state;
	LONG split_x;
	BOOLEAN is_dark;
	BOOLEAN is_highcontrast;
	BOOLEAN is_hot;
	BOOLEAN is_pressed;
	BOOLEAN is_disabled;
	BOOLEAN is_split;
	LRESULT result;

	switch (draw_info->nmcd.dwDrawStage)
	{
		case CDDS_PREPAINT:
		{
			return CDRF_NOTIFYITEMDRAW;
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

	// a gap between two groups: nothing
	if (!draw_info->nmcd.dwItemSpec)
		return CDRF_SKIPDEFAULT;

	htoolbar = draw_info->nmcd.hdr.hwndFrom;
	hdc = draw_info->nmcd.hdc;
	state = draw_info->nmcd.uItemState;

	is_dark = r_theme_isenabled ();
	is_highcontrast = r_theme_ishighcontrast ();

	style = theme_gettabshape ();

	theme_gettabcolors (R_TABSTYLE_GROUPED, is_dark, FALSE, TRUE, &colors);

	dpi_value = r_dc_getwindowdpi (htoolbar);
	inset_x = r_dc_getdpi (R_TABSTYLE_TABGAP, dpi_value) / 2;
	inset_y = r_dc_getdpi (2, dpi_value);

	is_disabled = !!(state & CDIS_DISABLED);
	is_hot = !is_disabled && !!(state & CDIS_HOT);
	is_pressed = !is_disabled && !!(state & (CDIS_SELECTED | CDIS_CHECKED));

	UNREFERENCED_PARAMETER (inset_y);

	index = (INT)SendMessageW (htoolbar, TB_COMMANDTOINDEX, (WPARAM)draw_info->nmcd.dwItemSpec, 0);

	theme_gettoolbarfield (htoolbar, index, &draw_info->nmcd.rc, &field_rect);

	face_rect = field_rect;
	face_rect.left += inset_x;
	face_rect.right -= inset_x;

	theme_gettoolbarfacerows (&draw_info->nmcd.rc, dpi_value, &face_rect.top, &face_rect.bottom);

	if (style == R_TABSTYLE_SEPARATE)
	{
		radius = r_dc_getdpi (R_TABSTYLE_RADIUS, dpi_value);
	}
	else
	{
		radius = r_dc_getdpi (R_TABSTYLE_BLOCKRADIUS, dpi_value);
	}

	is_protect = theme_istoolbarprotect (htoolbar, index);

	if (is_protect)
	{
		theme_gettoolbarprotectcolors (is_dark, &protect);

		colors.block = protect.fill;
		colors.block_border = protect.border;
		colors.block_hot = protect.hot;
		colors.separator = protect.line;
	}

	if (draw_info->nmcd.dwItemSpec == s_toolbarstyle_switchid)
	{
		if (style == R_TABSTYLE_GROUPED && theme_gettoolbargroup (htoolbar, index, &group_rect))
		{
			group_rect.left += inset_x;
			group_rect.right -= inset_x;
			group_rect.top = face_rect.top;
			group_rect.bottom = face_rect.bottom;

			saved_dc = SaveDC (hdc);

			IntersectClipRect (hdc, draw_info->nmcd.rc.left, draw_info->nmcd.rc.top, draw_info->nmcd.rc.right, draw_info->nmcd.rc.bottom);

			r_dc_fillroundrect (hdc, &group_rect, radius, protect.fill, protect.border);

			RestoreDC (hdc, saved_dc);

			segment_rect = draw_info->nmcd.rc;
			segment_rect.left = max (segment_rect.left, group_rect.left);
			segment_rect.right = min (segment_rect.right, group_rect.right);
			segment_rect.top = face_rect.top;
			segment_rect.bottom = face_rect.bottom;

			InflateRect (&segment_rect, -r_dc_getdpi (3, dpi_value), -r_dc_getdpi (3, dpi_value));

			if (is_highcontrast && is_hot && !is_pressed)
			{
				theme_drawtoolbarface (hdc, &segment_rect, r_dc_getdpi (R_TABSTYLE_RADIUS, dpi_value), 2, protect.fill, GetSysColor (COLOR_HOTLIGHT));
			}
			else if (is_hot || is_pressed)
			{
				r_dc_fillroundrect (hdc, &segment_rect, r_dc_getdpi (R_TABSTYLE_RADIUS, dpi_value), is_pressed ? protect.pressed : protect.hot, is_pressed ? protect.pressed : protect.hot);
			}

			command_id = theme_gettoolbarcommand (htoolbar, index + 1);

			if (index + 1 < (INT)SendMessageW (htoolbar, TB_BUTTONCOUNT, 0, 0) && command_id)
			{
				line_width = max (r_dc_getdpi (1, dpi_value), 1);
				line_height = max (r_calc_rectheight (&face_rect) - 2 * r_dc_getdpi (7, dpi_value), line_width);

				line_rect.right = draw_info->nmcd.rc.right;
				line_rect.left = line_rect.right - line_width;
				line_rect.top = face_rect.top + (r_calc_rectheight (&face_rect) - line_height) / 2;
				line_rect.bottom = line_rect.top + line_height;

				r_dc_fillrect (hdc, &line_rect, protect.line);
			}
		}
		else
		{
			if (is_highcontrast)
			{
				theme_drawtoolbarface (hdc, &face_rect, radius, (is_hot && !is_pressed) ? 2 : 1, is_pressed ? protect.pressed : protect.fill, GetSysColor ((is_hot && !is_pressed) ? COLOR_HOTLIGHT : COLOR_BTNTEXT));
			}
			else
			{
				fill_clr = is_pressed ? protect.pressed : (is_hot ? protect.hot : protect.fill);

				r_dc_fillroundrect (hdc, &face_rect, radius, fill_clr, protect.border);
			}
		}

		theme_drawtoolbarswitchcontent (draw_info, &face_rect, (is_highcontrast && is_pressed) ? GetSysColor (COLOR_HIGHLIGHTTEXT) : protect.text, is_disabled, dpi_value);

		return CDRF_SKIPDEFAULT;
	}

	is_split = (index >= 0 && theme_istoolbarsplit (draw_info->nmcd.dwItemSpec));

	split_x = is_split ? theme_gettoolbarsplitx (htoolbar, &face_rect) : 0;

	if (is_highcontrast)
	{
		fill_clr = GetSysColor (is_pressed ? COLOR_HIGHLIGHT : COLOR_BTNFACE);
	}
	else if (is_pressed)
	{
		fill_clr = is_protect ? protect.pressed : (is_dark ? WND_HOT_CLR : theme_getlightshade (R_THEME_LIGHT_HOT));
	}
	else if (is_hot)
	{
		fill_clr = colors.block_hot;
	}
	else
	{
		fill_clr = colors.block;
	}

	if (style == R_TABSTYLE_GROUPED)
	{
		if (index >= 0 && theme_gettoolbargroup (htoolbar, index, &group_rect))
		{
			group_rect.left += inset_x;
			group_rect.right -= inset_x;
			group_rect.top = face_rect.top;
			group_rect.bottom = face_rect.bottom;

			saved_dc = SaveDC (hdc);

			IntersectClipRect (hdc, draw_info->nmcd.rc.left, draw_info->nmcd.rc.top, draw_info->nmcd.rc.right, draw_info->nmcd.rc.bottom);

			r_dc_fillroundrect (hdc, &group_rect, radius, colors.block, colors.block_border);

			RestoreDC (hdc, saved_dc);

			segment_rect = field_rect;
			segment_rect.left = max (segment_rect.left, group_rect.left);
			segment_rect.right = min (segment_rect.right, group_rect.right);
			segment_rect.top = face_rect.top;
			segment_rect.bottom = face_rect.bottom;

			if (is_split)
			{
				theme_drawtoolbarsplitparts (hdc, htoolbar, &segment_rect, split_x, &colors, is_dark, is_highcontrast, is_hot, is_pressed, s_toolbarstyle_splitopen == draw_info->nmcd.dwItemSpec, dpi_value);
			}
			else
			{
				InflateRect (&segment_rect, -r_dc_getdpi (3, dpi_value), -r_dc_getdpi (3, dpi_value));

				if (is_highcontrast)
				{
					if (is_pressed)
					{
						r_dc_fillroundrect (hdc, &segment_rect, r_dc_getdpi (R_TABSTYLE_RADIUS, dpi_value), fill_clr, fill_clr);
					}
					else if (is_hot)
					{
						theme_drawtoolbarface (hdc, &segment_rect, r_dc_getdpi (R_TABSTYLE_RADIUS, dpi_value), 2, fill_clr, GetSysColor (COLOR_HOTLIGHT));
					}
				}
				else if (is_hot || is_pressed)
				{
					r_dc_fillroundrect (hdc, &segment_rect, r_dc_getdpi (R_TABSTYLE_RADIUS, dpi_value), fill_clr, fill_clr);
				}
			}

			// the toolbar repaints only the button that changes: the line lies inside this button at its right
			// edge, and a hovered or pressed face stays 3 px inside its part of the block so the line survives
			next_index = theme_getnexttoolbarbutton (htoolbar, index);
			command_id = (next_index >= 0) ? theme_gettoolbarcommand (htoolbar, next_index) : 0;

			if (command_id && (UINT)command_id != s_toolbarstyle_switchid)
			{
				line_width = max (r_dc_getdpi (1, dpi_value), 1);
				line_height = max (r_calc_rectheight (&face_rect) - 2 * r_dc_getdpi (7, dpi_value), line_width);

				line_rect.right = draw_info->nmcd.rc.right;
				line_rect.left = line_rect.right - line_width;
				line_rect.top = face_rect.top + (r_calc_rectheight (&face_rect) - line_height) / 2;
				line_rect.bottom = line_rect.top + line_height;

				r_dc_fillrect (hdc, &line_rect, colors.separator);
			}
		}
	}
	else if (is_split)
	{
		if (is_highcontrast)
		{
			theme_drawtoolbarface (hdc, &face_rect, radius, 1, GetSysColor (COLOR_BTNFACE), GetSysColor (COLOR_BTNTEXT));
		}
		else
		{
			r_dc_fillroundrect (hdc, &face_rect, radius, colors.block, colors.block_border);
		}

		theme_drawtoolbarsplitparts (hdc, htoolbar, &face_rect, split_x, &colors, is_dark, is_highcontrast, is_hot, is_pressed, s_toolbarstyle_splitopen == draw_info->nmcd.dwItemSpec, dpi_value);
	}
	else
	{
		if (is_highcontrast)
		{
			theme_drawtoolbarface (hdc, &face_rect, radius, (is_hot && !is_pressed) ? 2 : 1, fill_clr, GetSysColor ((is_hot && !is_pressed) ? COLOR_HOTLIGHT : COLOR_BTNTEXT));
		}
		else
		{
			r_dc_fillroundrect (hdc, &face_rect, radius, fill_clr, colors.block_border);
		}
	}

	theme_drawtoolbarcontent (draw_info, &face_rect, is_dark, is_highcontrast, is_split ? (s_toolbarstyle_splitopen == draw_info->nmcd.dwItemSpec) : is_pressed, is_disabled, dpi_value);

	result = CDRF_SKIPDEFAULT;

	return result;
}
