// theme_tabs.c
// bwall classic user interface, from Henry++'s routine library
//
// Copyright (c) 2012-2025 Henry++

#include "lib/routine.h"
#include "res/resource.h"
#include "ui/options/options_frame.h"
#include "ui/tabs.h"
#include "ui/theme/theme.h"
#include "ui/theme/theme_internal.h"

static HWND s_tabstyle_hwnd = NULL; // the strip; NULL until theme_settabstyle, "grouped" and the bar until then
static BOOLEAN s_tabstyle_istwoline = FALSE;
static PR_TABICON_CALLBACK s_tabstyle_iconcallback = NULL;
static PR_TABTEXT_CALLBACK s_tabstyle_textcallback = NULL;
static PR_TABTEXT_CALLBACK s_tabstyle_headingcallback = NULL;
static LONG s_tabstyle_headingheight = 0; // physical pixels

INT_PTR theme_gettabbreak (
	_In_ LPCWSTR text,
	_In_ ULONG_PTR length
)
{
	ULONG_PTR distance;
	ULONG_PTR best_distance = MAXULONG_PTR;
	INT_PTR best = -1;

	// twice the distance to the middle, so an odd length needs no fraction
	for (ULONG_PTR i = 0; i < length; i++)
	{
		if (text[i] != L' ')
			continue;

		distance = (2 * i > length) ? (2 * i - length) : (length - 2 * i);

		if (distance < best_distance)
		{
			best_distance = distance;
			best = (INT_PTR)i;
		}
	}

	return best;
}

VOID theme_settabstyle (
	_In_ HWND htab,
	_In_ BOOLEAN is_twoline,
	_In_opt_ PR_TABICON_CALLBACK icon_callback,
	_In_opt_ PR_TABTEXT_CALLBACK text_callback
)
{
	HWND hoptions;
	HWND hnav;

	s_tabstyle_hwnd = htab;
	s_tabstyle_istwoline = is_twoline;
	s_tabstyle_iconcallback = icon_callback;
	s_tabstyle_textcallback = text_callback;

	hoptions = options_frame_getwindow ();

	if (hoptions)
	{
		options_frame_fitnavwidth (hoptions);

		hnav = GetDlgItem (hoptions, IDC_NAV);

		if (hnav)
			InvalidateRect (hnav, NULL, TRUE);
	}
}

LONG theme_gettabfaceheight (
	_In_ INT style,
	_In_ BOOLEAN is_bar
)
{
	UNREFERENCED_PARAMETER (style);
	UNREFERENCED_PARAMETER (is_bar);

	return R_TABSTYLE_MAINFACEHEIGHT;
}

INT theme_gettabshape ()
{
	if (!s_tabstyle_hwnd)
		return R_TABSTYLE_GROUPED;

	return tabs_getstyle ();
}

BOOLEAN theme_istabbar ()
{
	if (!s_tabstyle_hwnd)
		return TRUE;

	return tabs_isbar ();
}

BOOLEAN theme_isaccentenabled ()
{
	// also without a main window (-install, -uninstall): tabs.c reads the saved setting then
	return tabs_isaccent ();
}

// heading_height and extra_height in physical pixels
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
)
{
	LONG face_height;
	LONG row_top;

	row_top = min (tab_rect->top + heading_height, tab_rect->bottom);

	if (is_icons)
	{
		*top = row_top + r_dc_getdpi (3, dpi_value);
		*bottom = tab_rect->bottom - r_dc_getdpi (3, dpi_value);

		return;
	}

	face_height = min (r_dc_getdpi (theme_gettabfaceheight (style, is_bar), dpi_value) + extra_height, tab_rect->bottom - row_top);

	*top = row_top + ((tab_rect->bottom - row_top) - face_height) / 2;
	*bottom = *top + face_height;
}

// high contrast is never dark (r_theme_isenabled): the pairs of the scheme only, nothing mixed and
// no accent. is_nav: the block on the background of the options instead of the one of the lists
VOID theme_gettabcolors (
	_In_ INT style,
	_In_ BOOLEAN is_dark,
	_In_ BOOLEAN is_accent,
	_In_ BOOLEAN is_nav,
	_Out_ PR_THEME_TABCOLORS colors
)
{
	COLORREF accent_clr;

	accent_clr = WND_ACCENT_CLR;

	colors->accent = accent_clr;
	colors->border = CLR_NONE;

	if (r_theme_ishighcontrast ())
	{
		colors->bg = GetSysColor ((style != R_TABSTYLE_PLAIN) ? COLOR_WINDOW : COLOR_BTNFACE);
		colors->face = GetSysColor (COLOR_BTNFACE);
		colors->hot = GetSysColor (COLOR_HOTLIGHT);
		colors->text = GetSysColor (COLOR_BTNTEXT);
		colors->current = GetSysColor (COLOR_HIGHLIGHT);
		colors->current_text = GetSysColor (COLOR_HIGHLIGHTTEXT);
		colors->selected = colors->current;
		colors->line = GetSysColor (COLOR_GRAYTEXT);
		colors->border = colors->text;
		colors->accent = colors->current;
		colors->soft = colors->face;
		colors->soft_hot = colors->face;
		colors->block = colors->face;
		colors->block_border = colors->text;
		colors->block_hot = colors->face;
		colors->separator = colors->line;
		colors->bar = colors->current;
	}
	else if (style != R_TABSTYLE_PLAIN)
	{
		if (is_dark)
		{
			colors->bg = WND_BACKGROUND_CLR;
			colors->face = WND_TABFACE_CLR;
			colors->hot = WND_HOT_CLR;
			colors->text = WND_TEXT_CLR;

			if (is_accent)
			{
				colors->current = accent_clr;
				colors->current_text = r_dc_getcolorbrightness (accent_clr); // black on a very light accent
			}
			else
			{
				colors->current = WND_TABCURRENT_CLR;
				colors->current_text = WND_TABCURRENTTEXT_CLR;
			}

			colors->soft = RGB (0x44, 0x44, 0x44);
			colors->soft_hot = WND_HOT_CLR;
			colors->block = r_dc_mixcolor (WND_BACKGROUND_CLR, WND_TABFACE_CLR, 50);
			colors->block_border = RGB (0x46, 0x46, 0x46);
			colors->block_hot = WND_BACKGROUND2_CLR;
			colors->separator = RGB (0x4A, 0x4A, 0x4A);
		}
		else
		{
			colors->bg = GetSysColor (COLOR_WINDOW);
			colors->face = theme_getlightshade (R_THEME_LIGHT_TABFACE);
			colors->hot = theme_getlightshade (R_THEME_LIGHT_HOT);
			colors->text = GetSysColor (COLOR_BTNTEXT);

			if (is_accent)
			{
				colors->current = RGB (
					GetRValue (accent_clr) * WND_LIGHT_ACCENTSHADE / 100,
					GetGValue (accent_clr) * WND_LIGHT_ACCENTSHADE / 100,
					GetBValue (accent_clr) * WND_LIGHT_ACCENTSHADE / 100
				);
			}
			else
			{
				colors->current = WND_LIGHT_TABCURRENT_CLR;
			}

			colors->current_text = r_dc_getcolorbrightness (colors->current);

			colors->soft = theme_getlightshade (20);
			colors->soft_hot = colors->hot;

			if (is_nav)
			{
				colors->block = r_dc_mixcolor (GetSysColor (COLOR_BTNFACE), GetSysColor (COLOR_WINDOW), 70);
			}
			else
			{
				colors->block = r_dc_mixcolor (GetSysColor (COLOR_WINDOW), theme_getlightshade (R_THEME_LIGHT_TABFACE), 50);
			}

			colors->block_border = theme_getlightshade (28);
			colors->block_hot = theme_getlightshade (20);
			colors->separator = theme_getlightshade (32);
		}

		colors->selected = colors->current;
		colors->line = colors->current;
		colors->bar = is_accent ? accent_clr : colors->text;
	}
	else if (is_dark)
	{
		colors->bg = WND_BACKGROUND_CLR;
		colors->selected = WND_BACKGROUND2_CLR;
		colors->hot = WND_HOT_CLR;
		colors->text = WND_TEXT_CLR;
		colors->line = WND_HIGHLIGHT_CLR;
		colors->face = colors->bg;
		colors->current = colors->selected;
		colors->current_text = colors->text;
	}
	else
	{
		colors->bg = GetSysColor (COLOR_BTNFACE);
		colors->selected = GetSysColor (COLOR_WINDOW);
		colors->hot = theme_getlightshade (R_THEME_LIGHT_HOT);
		colors->text = GetSysColor (COLOR_BTNTEXT);
		colors->line = GetSysColor (COLOR_BTNSHADOW);
		colors->face = colors->bg;
		colors->current = colors->selected;
		colors->current_text = colors->text;
	}

	if (style == R_TABSTYLE_PLAIN && !r_theme_ishighcontrast ())
	{
		colors->soft = colors->face;
		colors->soft_hot = colors->hot;
		colors->block = colors->bg;
		colors->block_border = colors->line;
		colors->block_hot = colors->hot;
		colors->separator = colors->line;
		colors->bar = accent_clr;
	}
}

VOID theme_drawtabface (
	_In_ HDC hdc,
	_In_ LPCRECT rect,
	_In_ LONG radius,
	_In_ PR_THEME_TABCOLORS colors,
	_In_ BOOLEAN is_selected,
	_In_ BOOLEAN is_hot,
	_In_ BOOLEAN is_bar,
	_In_ BOOLEAN is_highcontrast
)
{
	RECT frame_rect;
	COLORREF fill_clr;

	frame_rect = *rect;

	if (is_selected && !is_bar)
	{
		r_dc_fillroundrect (hdc, &frame_rect, radius, colors->current, colors->current);
	}
	else if (is_highcontrast)
	{
		// the fill stays the button face, the hover is the frame (the hot-track color is
		// meant for text, not as a face under the caption)
		r_dc_fillroundrect (hdc, &frame_rect, radius, colors->face, is_hot ? colors->hot : colors->border);

		if (is_hot)
		{
			InflateRect (&frame_rect, -1, -1);

			r_dc_fillroundrect (hdc, &frame_rect, max (radius - 1, 0), colors->face, colors->hot);
		}
	}
	else
	{
		if (is_selected)
		{
			fill_clr = is_hot ? colors->soft_hot : colors->soft;
		}
		else
		{
			fill_clr = is_hot ? colors->hot : colors->face;
		}

		r_dc_fillroundrect (hdc, &frame_rect, radius, fill_clr, fill_clr);
	}
}

static VOID theme_drawtabbar (
	_In_ HDC hdc,
	_In_ LONG center_x,
	_In_ LONG bottom,
	_In_ LONG dpi_value,
	_In_ COLORREF clr
)
{
	RECT bar_rect;
	LONG bar_width;
	LONG bar_height;

	bar_width = r_dc_getdpi (R_TABSTYLE_BARWIDTH, dpi_value);
	bar_height = max (r_dc_getdpi (R_TABSTYLE_BARHEIGHT, dpi_value), 2);

	bar_rect.left = center_x - bar_width / 2;
	bar_rect.right = bar_rect.left + bar_width;
	bar_rect.bottom = bottom;
	bar_rect.top = bottom - bar_height;

	r_dc_fillroundrect (hdc, &bar_rect, bar_height / 2, clr, clr);
}

// the tabs are measured with the normal font and the semibold caption is drawn centered in the same
// place, so the tab widths never jump; made again when the font of the tab control changes
static HFONT s_tabstyle_boldfont = NULL;
static LOGFONTW s_tabstyle_boldsource = {0};

HFONT theme_gettabboldfont (
	_In_opt_ HFONT hfont
)
{
	LOGFONTW lf = {0};

	if (!hfont || !GetObjectW (hfont, sizeof (lf), &lf))
		return NULL;

	if (s_tabstyle_boldfont && RtlEqualMemory (&lf, &s_tabstyle_boldsource, sizeof (lf)))
		return s_tabstyle_boldfont;

	if (s_tabstyle_boldfont)
	{
		DeleteObject (s_tabstyle_boldfont);

		s_tabstyle_boldfont = NULL;
	}

	s_tabstyle_boldsource = lf;

	lf.lfWeight = FW_SEMIBOLD;

	// GDI has the semibold cut of Segoe UI as a family of its own
	if (lstrcmpiW (lf.lfFaceName, L"Segoe UI") == 0)
		lstrcpynW (lf.lfFaceName, L"Segoe UI Semibold", RTL_NUMBER_OF (lf.lfFaceName));

	s_tabstyle_boldfont = CreateFontIndirectW (&lf);

	return s_tabstyle_boldfont;
}

// made again when the font of the tab control changes (dpi, font); ui thread only
static HFONT s_tabstyle_headingfont = NULL;
static LOGFONTW s_tabstyle_headingsource = {0};

static HFONT theme_gettabheadingfont (
	_In_opt_ HFONT hfont
)
{
	LOGFONTW lf = {0};

	if (!hfont || !GetObjectW (hfont, sizeof (lf), &lf))
		return NULL;

	if (s_tabstyle_headingfont && RtlEqualMemory (&lf, &s_tabstyle_headingsource, sizeof (lf)))
		return s_tabstyle_headingfont;

	if (s_tabstyle_headingfont)
	{
		DeleteObject (s_tabstyle_headingfont);

		s_tabstyle_headingfont = NULL;
	}

	s_tabstyle_headingsource = lf;

	lf.lfHeight = MulDiv (lf.lfHeight, 7, 8);
	lf.lfWidth = 0;

	s_tabstyle_headingfont = CreateFontIndirectW (&lf);

	return s_tabstyle_headingfont;
}

VOID theme_settabheading (
	_In_ HWND htab,
	_In_opt_ PR_TABTEXT_CALLBACK heading_callback,
	_In_ LONG heading_height
)
{
	if (htab != s_tabstyle_hwnd)
		return;

	s_tabstyle_headingcallback = heading_callback;
	s_tabstyle_headingheight = heading_callback ? max (heading_height, 0) : 0;
}

static BOOLEAN theme_measuretabheading (
	_In_ HWND htab,
	_In_opt_ LPCWSTR text,
	_Out_ PLONG text_height,
	_Out_ PLONG text_width
)
{
	TEXTMETRICW tm;
	SIZE size = {0};
	HGDIOBJ hold_font;
	HFONT hfont;
	HDC hdc;
	BOOLEAN is_ok;

	*text_height = 0;
	*text_width = 0;

	hfont = theme_gettabheadingfont (r_ctrl_getfont (htab, 0));

	if (!hfont)
		return FALSE;

	hdc = GetDC (htab);

	if (!hdc)
		return FALSE;

	hold_font = SelectObject (hdc, hfont);

	is_ok = !!GetTextMetricsW (hdc, &tm);

	if (is_ok)
	{
		*text_height = tm.tmHeight;

		if (text && *text && GetTextExtentPoint32W (hdc, text, (INT)wcslen (text), &size))
			*text_width = size.cx;
	}

	SelectObject (hdc, hold_font);

	ReleaseDC (htab, hdc);

	return is_ok;
}

LONG theme_gettabheadingheight (
	_In_ HWND htab
)
{
	LONG dpi_value;
	LONG text_height;
	LONG text_width;

	if (!theme_measuretabheading (htab, NULL, &text_height, &text_width) || !text_height)
		return 0;

	dpi_value = r_dc_getwindowdpi (htab);

	return r_dc_getdpi (R_TABSTYLE_HEADINGTOP, dpi_value) + text_height + 2 * r_dc_getdpi (R_TABSTYLE_HEADINGBELOW, dpi_value) + max (r_dc_getdpi (1, dpi_value), 1);
}

LONG theme_gettabheadingwidth (
	_In_ HWND htab,
	_In_opt_ LPCWSTR text
)
{
	LONG dpi_value;
	LONG text_height;
	LONG text_width;

	if (!text || !*text || !theme_measuretabheading (htab, text, &text_height, &text_width))
		return 0;

	dpi_value = r_dc_getwindowdpi (htab);

	return text_width + 2 * (r_dc_getdpi (R_TABSTYLE_HEADINGGAP, dpi_value) + r_dc_getdpi (R_TABSTYLE_HEADINGLINEMIN, dpi_value)) + 2 * (r_dc_getdpi (R_TABSTYLE_TABGAP, dpi_value) / 2);
}

// returns the headings drawn plus the lines drawn << 8 (the sandbox reads it from the window
// property BwallTabHeadingPaint)
static ULONG theme_drawtabheadings (
	_In_ HWND hwnd,
	_In_ HDC hdc,
	_In_ PR_THEME_TABCOLORS colors,
	_In_ INT style,
	_In_ BOOLEAN is_bar,
	_In_ BOOLEAN is_icons,
	_In_ BOOLEAN is_dark,
	_In_ BOOLEAN is_highcontrast,
	_In_ LONG extra_height,
	_In_ LONG heading_height,
	_In_ LONG dpi_value,
	_In_reads_ (count) PBOOLEAN is_spacer,
	_In_ INT count
)
{
	R_STRINGREF text_sr;
	TEXTMETRICW tm;
	RECT rect;
	RECT last_rect;
	RECT group_rect;
	RECT text_rect;
	RECT line_rect;
	SIZE text_size;
	HGDIOBJ hold_font;
	HFONT hfont;
	LPCWSTR text;
	COLORREF text_clr;
	LONG line_width;
	LONG inset_x;
	LONG inset_line;
	LONG gap;
	LONG line_min;
	LONG face_top;
	LONG face_bottom;
	LONG text_width;
	LONG text_left;
	LONG em_height;
	ULONG headings = 0;
	ULONG lines = 0;
	INT last;

	if (!s_tabstyle_headingcallback)
		return 0;

	hfont = theme_gettabheadingfont (r_ctrl_getfont (hwnd, 0));

	if (!hfont)
		return 0;

	hold_font = SelectObject (hdc, hfont);

	if (!GetTextMetricsW (hdc, &tm))
	{
		SelectObject (hdc, hold_font);

		return 0;
	}

	if (is_highcontrast)
	{
		text_clr = (style == R_TABSTYLE_GROUPED) ? colors->text : GetSysColor (COLOR_WINDOWTEXT);
	}
	else
	{
		text_clr = is_dark ? RGB (0xA0, 0xA0, 0xA0) : GetSysColor (COLOR_GRAYTEXT);
	}

	line_width = max (r_dc_getdpi (1, dpi_value), 1);
	inset_x = r_dc_getdpi (R_TABSTYLE_TABGAP, dpi_value) / 2;
	inset_line = r_dc_getdpi (R_TABSTYLE_HEADINGINSET, dpi_value);
	gap = r_dc_getdpi (R_TABSTYLE_HEADINGGAP, dpi_value);
	line_min = r_dc_getdpi (R_TABSTYLE_HEADINGLINEMIN, dpi_value);
	em_height = tm.tmHeight - tm.tmInternalLeading;

	for (INT i = 0; i < count; i++)
	{
		if (is_spacer[i])
			continue;

		last = i;

		while (last + 1 < count && !is_spacer[last + 1])
			last += 1;

		text = s_tabstyle_headingcallback (hwnd, i);

		if (text && *text && r_tab_getrect (hwnd, 0, i, &rect) && r_tab_getrect (hwnd, 0, last, &last_rect))
		{
			theme_gettabfacerows (&rect, style, is_bar, is_icons, extra_height, heading_height, dpi_value, &face_top, &face_bottom);

			group_rect.left = rect.left + inset_x;
			group_rect.right = last_rect.right - inset_x;
			group_rect.top = face_top - heading_height;
			group_rect.bottom = face_top;

			r_obj_initializestringref (&text_sr, (LPWSTR)text);

			text_size.cx = 0;

			GetTextExtentPoint32W (hdc, text_sr.buffer, (INT)(text_sr.length / sizeof (WCHAR)), &text_size);

			text_rect = group_rect;
			text_rect.top = group_rect.top + r_dc_getdpi (R_TABSTYLE_HEADINGTOP, dpi_value);
			text_rect.bottom = text_rect.top + tm.tmHeight;

			if (style == R_TABSTYLE_GROUPED)
			{
				text_rect.left += inset_line;
				text_rect.right -= inset_line;
			}

			if (text_rect.right > text_rect.left)
			{
				// r_dc_drawtext treats 0 as an unspecified color, so set the DC color explicitly.
				SetTextColor (hdc, text_clr);

				r_dc_drawtext (NULL, hdc, &text_sr, &text_rect, 0, 0, DT_CENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS | DT_NOCLIP, text_clr);

				headings += 1;
			}

			if (style == R_TABSTYLE_GROUPED)
			{
				line_rect.left = group_rect.left + inset_line;
				line_rect.right = group_rect.right - inset_line;
				line_rect.top = text_rect.top + tm.tmHeight + r_dc_getdpi (R_TABSTYLE_HEADINGBELOW, dpi_value);
				line_rect.bottom = line_rect.top + line_width;

				if (line_rect.right > line_rect.left)
				{
					r_dc_fillrect (hdc, &line_rect, colors->separator);

					lines += 1;
				}
			}
			else
			{
				text_width = min (text_size.cx, group_rect.right - group_rect.left);
				text_left = (group_rect.left + group_rect.right - text_width) / 2;

				line_rect.top = text_rect.top + tm.tmAscent - em_height * 3 / 10;
				line_rect.bottom = line_rect.top + line_width;

				line_rect.left = group_rect.left;
				line_rect.right = text_left - gap;

				if (line_rect.right - line_rect.left >= max (line_min / 2, 1))
				{
					r_dc_fillrect (hdc, &line_rect, colors->separator);

					lines += 1;
				}

				line_rect.left = text_left + text_width + gap;
				line_rect.right = group_rect.right;

				if (line_rect.right - line_rect.left >= max (line_min / 2, 1))
				{
					r_dc_fillrect (hdc, &line_rect, colors->separator);

					lines += 1;
				}
			}
		}

		i = last;
	}

	SelectObject (hdc, hold_font);

	SetTextColor (hdc, colors->text);

	return (lines << 8) | headings;
}

// Windows' own tab edges would come on top of the separator lines, so the strip is drawn completely
// here. A tab without text is a spacer between two groups (tabs_addwindowtabs). The gaps come from
// the tab widths (tabs_setpadding): a face leaves half the tab gap free on either side of its tab, a
// spacer is as wide as the group gap less one tab gap.
VOID theme_drawtabstrip (
	_In_ HWND hwnd,
	_In_ HDC hdc,
	_In_ LPCRECT client_rect,
	_In_ LPPOINT pt,
	_In_ BOOLEAN is_dark
)
{
	R_THEME_TABCOLORS colors;
	R_THEME_TABCOLORS block_colors;
	RECT frame_rect;
	RECT segment_rect;
	RECT block_rect;
	RECT rect = {0};
	RECT next_rect;
	RECT text_rect;
	RECT line_rect;
	R_STRINGREF caption_sr;
	R_STRINGREF line_sr;
	PR_STRING string;
	LPCWSTR caption;
	PBOOLEAN is_spacer;
	PBOOLEAN is_filled;
	HICON hicon;
	HFONT hfont;
	HFONT hfont_bold;
	HGDIOBJ hold_font;
	TEXTMETRICW tm;
	COLORREF bg_clr, selected_clr, hot_clr, text_clr, line_clr, current_text_clr, accent_clr;
	COLORREF item_text_clr;
	COLORREF disabled_text_clr;
	LONG dpi_value;
	LONG line_width;
	LONG icon_size;
	LONG inset_x;
	LONG radius;
	LONG text_height;
	LONG block_top;
	LONG bar_gap;
	LONG bar_height;
	LONG extra_height = 0;
	LONG heading_height = 0;
	ULONG heading_paint;
	INT_PTR break_index;
	INT current_item;
	INT count;
	INT style;
	INT last;
	INT line_count;
	BOOLEAN is_selected;
	BOOLEAN is_disabled;
	BOOLEAN is_hot;
	BOOLEAN is_highcontrast;
	BOOLEAN is_bar;
	BOOLEAN is_icons;
	BOOLEAN is_twoline;
	BOOLEAN is_tabnav;

	is_tabnav = ((ULONG_PTR)GetPropW (hwnd, L"r_tabnav") == R_TABNAV_TOP);

	if (hwnd == s_tabstyle_hwnd)
	{
		style = tabs_getstyle ();
		is_bar = tabs_isbar ();
		is_icons = tabs_isicons ();
		is_twoline = s_tabstyle_istwoline;

		if (s_tabstyle_headingcallback)
			heading_height = s_tabstyle_headingheight;
	}
	else if (is_tabnav)
	{
		style = R_TABSTYLE_GROUPED;
		is_bar = TRUE;
		is_icons = FALSE;
		is_twoline = FALSE;
	}
	else
	{
		style = R_TABSTYLE_PLAIN;
		is_bar = FALSE;
		is_icons = FALSE;
		is_twoline = FALSE;
	}

	is_highcontrast = r_theme_ishighcontrast ();

	theme_gettabcolors (style, is_dark, tabs_isaccent (), is_tabnav, &colors);

	if (is_tabnav)
	{
		R_THEME_DIALOGCOLORS dialog_colors;

		theme_getdialogcolors (&dialog_colors);

		colors.bg = dialog_colors.bg;
	}

	bg_clr = colors.bg;
	selected_clr = colors.selected;
	hot_clr = colors.hot;
	text_clr = colors.text;
	line_clr = colors.line;
	current_text_clr = colors.current_text;
	accent_clr = colors.accent;

	if (is_highcontrast)
	{
		disabled_text_clr = GetSysColor (COLOR_GRAYTEXT);
	}
	else
	{
		disabled_text_clr = is_dark ? RGB (0x6E, 0x6E, 0x6E) : RGB (0xA0, 0xA0, 0xA0);
	}

	block_colors = colors;
	block_colors.face = colors.block;
	block_colors.border = colors.block;
	block_colors.soft = colors.block;
	block_colors.soft_hot = colors.block_hot;

	if (!is_highcontrast)
		block_colors.hot = colors.block_hot;

	dpi_value = r_dc_getwindowdpi (hwnd);
	line_width = max (r_dc_getdpi (1, dpi_value), 1);
	icon_size = r_dc_getdpi (R_TABSTYLE_ICONSIZE, dpi_value);
	inset_x = r_dc_getdpi (R_TABSTYLE_TABGAP, dpi_value) / 2;
	bar_height = max (r_dc_getdpi (R_TABSTYLE_BARHEIGHT, dpi_value), 2);
	bar_gap = r_dc_getdpi (2, dpi_value);

	SetBkMode (hdc, TRANSPARENT);
	SetTextColor (hdc, text_clr);

	r_dc_fixfont (hdc, hwnd, 0);

	hfont = r_ctrl_getfont (hwnd, 0);
	hfont_bold = is_bar ? theme_gettabboldfont (hfont) : NULL;

	if (is_twoline)
		extra_height = GetTextMetricsW (hdc, &tm) ? tm.tmHeight : r_dc_getdpi (16, dpi_value);

	r_dc_fillrect (hdc, client_rect, bg_clr);

	current_item = r_tab_getcurrentitem (hwnd, 0);
	count = r_tab_getitemcount (hwnd, 0);

	if (count <= 0)
		return;

	is_spacer = r_mem_allocate (sizeof (BOOLEAN) * (SIZE_T)count);
	is_filled = r_mem_allocate (sizeof (BOOLEAN) * (SIZE_T)count);

	// the spacers first, the blocks need the groups
	for (INT i = 0; i < count; i++)
	{
		string = r_tab_getitemtext (hwnd, 0, i);

		is_spacer[i] = !string || !string->length;

		if (string)
			r_obj_dereference (string);
	}

	for (INT i = 0; i < count && style == R_TABSTYLE_GROUPED; i++)
	{
		if (is_spacer[i])
			continue;

		last = i;

		while (last + 1 < count && !is_spacer[last + 1])
			last += 1;

		if (r_tab_getrect (hwnd, 0, i, &rect) && r_tab_getrect (hwnd, 0, last, &next_rect))
		{
			block_rect.left = rect.left + inset_x;
			block_rect.right = next_rect.right - inset_x;

			theme_gettabfacerows (&rect, style, is_bar, is_icons, extra_height, heading_height, dpi_value, &block_rect.top, &block_rect.bottom);

			block_rect.top -= heading_height;

			r_dc_fillroundrect (hdc, &block_rect, r_dc_getdpi (R_TABSTYLE_BLOCKRADIUS, dpi_value), colors.block, colors.block_border);
		}

		i = last;
	}

	for (INT i = 0; i < count; i++)
	{
		if (is_spacer[i])
			continue;

		r_tab_getrect (hwnd, 0, i, &rect);

		string = r_tab_getitemtext (hwnd, 0, i);

		if (!string)
			continue;

		// the caption as the user reads it: the control's one may carry characters that only
		// widen the tab (theme_settabstyle)
		caption_sr = string->sr;

		if (hwnd == s_tabstyle_hwnd && s_tabstyle_textcallback)
		{
			caption = s_tabstyle_textcallback (hwnd, i);

			if (caption)
				r_obj_initializestringref (&caption_sr, (LPWSTR)caption);
		}

		is_selected = current_item == i;
		is_hot = pt && !!PtInRect (&rect, *pt);

		// the band of the heading above the face is no part of the tab (theme_istabheadingpoint)
		if (is_hot && heading_height)
		{
			theme_gettabfacerows (&rect, style, is_bar, is_icons, extra_height, heading_height, dpi_value, &frame_rect.top, &frame_rect.bottom);

			if (pt->y < frame_rect.top)
				is_hot = FALSE;
		}

		// property r_tabdisabled: a bit per item the dialog locked
		is_disabled = (i < 32) && ((((ULONG_PTR)GetPropW (hwnd, L"r_tabdisabled")) >> i) & 1);

		if (is_disabled)
			is_hot = FALSE;

		item_text_clr = is_disabled ? disabled_text_clr : ((is_selected && !is_bar) ? current_text_clr : text_clr);

		if (style != R_TABSTYLE_PLAIN)
		{
			frame_rect = rect;
			frame_rect.left += inset_x;
			frame_rect.right -= inset_x;

			theme_gettabfacerows (&rect, style, is_bar, is_icons, extra_height, heading_height, dpi_value, &frame_rect.top, &frame_rect.bottom);

			if (style == R_TABSTYLE_GROUPED)
			{
				segment_rect = frame_rect;

				InflateRect (&segment_rect, -r_dc_getdpi (2, dpi_value), -r_dc_getdpi (2, dpi_value));

				theme_drawtabface (hdc, &segment_rect, r_dc_getdpi (R_TABSTYLE_RADIUS, dpi_value), &block_colors, is_selected, is_hot, is_bar, is_highcontrast);

				is_filled[i] = (is_selected && !is_bar) || is_hot;
			}
			else
			{
				radius = r_dc_getdpi (R_TABSTYLE_RADIUS, dpi_value);

				theme_drawtabface (hdc, &frame_rect, radius, &colors, is_selected, is_hot, is_bar, is_highcontrast);
			}

			text_rect = frame_rect;

			hold_font = (is_selected && hfont_bold) ? SelectObject (hdc, hfont_bold) : NULL;

			text_height = GetTextMetricsW (hdc, &tm) ? tm.tmHeight : r_dc_getdpi (16, dpi_value);

			break_index = is_twoline ? theme_gettabbreak (caption_sr.buffer, caption_sr.length / sizeof (WCHAR)) : -1;
			line_count = caption_sr.length ? ((break_index >= 0) ? 2 : 1) : 0;

			if (is_icons)
			{
				block_top = frame_rect.top + ((frame_rect.bottom - frame_rect.top) - (icon_size + (line_count ? r_dc_getdpi (2, dpi_value) : 0) + line_count * text_height + (is_bar ? bar_gap + bar_height : 0))) / 2;

				hicon = s_tabstyle_iconcallback ? s_tabstyle_iconcallback (hwnd, i) : NULL;

				if (hicon)
					DrawIconEx (hdc, (frame_rect.left + frame_rect.right - icon_size) / 2, block_top, hicon, icon_size, icon_size, 0, NULL, DI_NORMAL);

				text_rect.top = block_top + icon_size + (line_count ? r_dc_getdpi (2, dpi_value) : 0);
				text_rect.bottom = text_rect.top + line_count * text_height;
			}
			else if (is_bar)
			{
				if ((frame_rect.bottom - frame_rect.top - line_count * text_height) / 2 < r_dc_getdpi (3, dpi_value) + bar_height + bar_gap)
					text_rect.bottom = frame_rect.bottom - r_dc_getdpi (3, dpi_value) - bar_height - bar_gap;
			}

			// r_dc_drawtext takes 0 (black) for "no color" and would keep the color of the dc,
			// so the caption on a light accent or selection is set here as well
			SetTextColor (hdc, item_text_clr);

			if (line_count == 1)
			{
				r_dc_drawtext (NULL, hdc, &caption_sr, &text_rect, 0, 0, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_HIDEPREFIX | DT_NOCLIP, item_text_clr);
			}
			else if (line_count == 2)
			{
				line_rect = text_rect;
				line_rect.top = text_rect.top + ((text_rect.bottom - text_rect.top) - 2 * text_height) / 2;
				line_rect.bottom = line_rect.top + text_height;

				r_obj_initializestringref_ex (&line_sr, caption_sr.buffer, (ULONG_PTR)break_index * sizeof (WCHAR));
				r_dc_drawtext (NULL, hdc, &line_sr, &line_rect, 0, 0, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_HIDEPREFIX | DT_NOCLIP, item_text_clr);

				OffsetRect (&line_rect, 0, text_height);

				r_obj_initializestringref_ex (&line_sr, caption_sr.buffer + break_index + 1, caption_sr.length - ((ULONG_PTR)break_index + 1) * sizeof (WCHAR));
				r_dc_drawtext (NULL, hdc, &line_sr, &line_rect, 0, 0, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_HIDEPREFIX | DT_NOCLIP, item_text_clr);
			}

			if (hold_font)
				SelectObject (hdc, hold_font);

			if (is_selected && is_bar)
			{
				if (is_icons)
				{
					theme_drawtabbar (hdc, (text_rect.left + text_rect.right) / 2, text_rect.bottom + bar_gap + bar_height, dpi_value, colors.bar);
				}
				else
				{
					theme_drawtabbar (hdc, (text_rect.left + text_rect.right) / 2, frame_rect.bottom - r_dc_getdpi (3, dpi_value), dpi_value, colors.bar);
				}
			}

			SetTextColor (hdc, text_clr);
		}
		else
		{
			frame_rect = rect;

			if (is_selected)
				frame_rect.top = max (frame_rect.top - r_dc_getdpi (2, dpi_value), 0);

			if (is_highcontrast)
			{
				if (is_selected)
				{
					r_dc_fillrect (hdc, &frame_rect, selected_clr);
				}
				else if (is_hot)
				{
					r_dc_framerect (hdc, &frame_rect, hot_clr);

					InflateRect (&frame_rect, -1, -1);

					r_dc_framerect (hdc, &frame_rect, hot_clr);

					InflateRect (&frame_rect, 1, 1);
				}
			}
			else if (is_hot)
			{
				r_dc_fillrect (hdc, &frame_rect, hot_clr);
			}
			else if (is_selected)
			{
				r_dc_fillrect (hdc, &frame_rect, selected_clr);
			}

			text_rect = rect;

			if (is_selected)
				OffsetRect (&text_rect, -r_dc_getdpi (2, dpi_value), -r_dc_getdpi (1, dpi_value));

			item_text_clr = (is_selected && is_highcontrast) ? current_text_clr : text_clr;

			SetTextColor (hdc, item_text_clr);

			r_dc_drawtext (NULL, hdc, &caption_sr, &text_rect, 0, 0, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_HIDEPREFIX, item_text_clr);

			SetTextColor (hdc, text_clr);

			if (is_selected && !is_highcontrast)
			{
				frame_rect.left = rect.left + 1;
				frame_rect.right = rect.right - 1;
				frame_rect.top = max (rect.top - r_dc_getdpi (2, dpi_value), 0);
				frame_rect.bottom = frame_rect.top + r_dc_getdpi (3, dpi_value);

				r_dc_fillrect (hdc, &frame_rect, accent_clr);
			}
		}

		r_obj_dereference (string);
	}

	for (INT i = 0; i + 1 < count && style == R_TABSTYLE_GROUPED; i++)
	{
		if (is_spacer[i] || is_spacer[i + 1] || is_filled[i] || is_filled[i + 1])
			continue;

		if (!r_tab_getrect (hwnd, 0, i, &rect))
			continue;

		theme_gettabfacerows (&rect, style, is_bar, is_icons, extra_height, heading_height, dpi_value, &frame_rect.top, &frame_rect.bottom);

		frame_rect.left = rect.right - line_width / 2;
		frame_rect.right = frame_rect.left + line_width;
		frame_rect.top += r_dc_getdpi (7, dpi_value);
		frame_rect.bottom -= r_dc_getdpi (7, dpi_value);

		r_dc_fillrect (hdc, &frame_rect, colors.separator);
	}

	for (INT i = 0; i < count && style == R_TABSTYLE_PLAIN; i++)
	{
		r_tab_getrect (hwnd, 0, i, &rect);

		if (is_spacer[i])
		{
			frame_rect.left = (rect.left + rect.right) / 2 - line_width;
			frame_rect.right = frame_rect.left + 2 * line_width;
			frame_rect.top = rect.top + r_dc_getdpi (2, dpi_value);
			frame_rect.bottom = rect.bottom - r_dc_getdpi (1, dpi_value);

			r_dc_fillrect (hdc, &frame_rect, line_clr);
		}
		else if (i + 1 < count && !is_spacer[i + 1])
		{
			frame_rect.left = rect.right;
			frame_rect.right = frame_rect.left + line_width;
			frame_rect.top = rect.top + r_dc_getdpi (6, dpi_value);
			frame_rect.bottom = rect.bottom - r_dc_getdpi (5, dpi_value);

			r_dc_fillrect (hdc, &frame_rect, line_clr);
		}
	}

	// the group headings over everything else; what was drawn is a property of the strip for the
	// sandbox (BwallTabHeadingPaint: headings, lines << 8)
	if (heading_height)
	{
		heading_paint = theme_drawtabheadings (hwnd, hdc, &colors, style, is_bar, is_icons, is_dark, is_highcontrast, extra_height, heading_height, dpi_value, is_spacer, count);

		SetPropW (hwnd, L"BwallTabHeadingPaint", (HANDLE)(ULONG_PTR)heading_paint);
	}

	r_mem_free (is_filled);
	r_mem_free (is_spacer);
}

static BOOLEAN theme_getmaintabrows (
	_In_ HWND htab,
	_In_ INT tab_id,
	_Out_ PLONG top,
	_Out_ PLONG bottom
)
{
	TEXTMETRICW tm;
	RECT rect;
	HGDIOBJ hold_font;
	HDC hdc;
	LONG dpi_value;
	LONG extra_height = 0;
	LONG heading_height;

	*top = 0;
	*bottom = 0;

	if (!r_tab_getrect (htab, 0, tab_id, &rect))
		return FALSE;

	if (!s_tabstyle_hwnd || htab != s_tabstyle_hwnd)
	{
		*top = rect.top;
		*bottom = rect.bottom;

		return TRUE;
	}

	heading_height = s_tabstyle_headingcallback ? s_tabstyle_headingheight : 0;

	dpi_value = r_dc_getwindowdpi (htab);

	if (s_tabstyle_istwoline)
	{
		hdc = GetDC (htab);

		if (hdc)
		{
			hold_font = r_dc_fixfont (hdc, htab, 0);

			extra_height = GetTextMetricsW (hdc, &tm) ? tm.tmHeight : r_dc_getdpi (16, dpi_value);

			if (hold_font)
				SelectObject (hdc, hold_font);

			ReleaseDC (htab, hdc);
		}
	}

	theme_gettabfacerows (&rect, tabs_getstyle (), tabs_isbar (), tabs_isicons (), extra_height, heading_height, dpi_value, top, bottom);

	return TRUE;
}

BOOLEAN theme_istabheadingpoint (
	_In_ HWND htab,
	_In_ INT tab_id,
	_In_ LONG y
)
{
	LONG top;
	LONG bottom;

	if (!s_tabstyle_hwnd || htab != s_tabstyle_hwnd || !s_tabstyle_headingcallback || s_tabstyle_headingheight <= 0)
		return FALSE;

	if (tabs_isside ())
		return FALSE;

	if (!theme_getmaintabrows (htab, tab_id, &top, &bottom))
		return FALSE;

	return (y < top);
}

#define R_TABSIDE_MARGIN 6 // logical pixels
#define R_TABSIDE_TOP 6
#define R_TABSIDE_ROWHEIGHT 30 // one tab; its face 2 px less on either side
#define R_TABSIDE_PADDING 10
#define R_TABSIDE_ICONGAP 8
#define R_TABSIDE_GROUPGAP 10
#define R_TABSIDE_LINEGAP 6 // without titles: above and below the line between two groups
#define R_TABSIDE_MINWIDTH 120
#define R_TABSIDE_MAXWIDTH 320

// device pixels
static LONG s_tabside_minwidth = 0;

BOOLEAN theme_ismaintab (
	_In_ HWND htab
)
{
	return htab && htab == s_tabstyle_hwnd;
}

BOOLEAN theme_istabside (
	_In_ HWND htab
)
{
	return htab && htab == s_tabstyle_hwnd && tabs_isside ();
}

static BOOLEAN theme_istabspacer (
	_In_ HWND htab,
	_In_ INT tab_id
)
{
	PR_STRING string;
	BOOLEAN is_spacer;

	string = r_tab_getitemtext (htab, 0, tab_id);

	is_spacer = !string || !string->length;

	if (string)
		r_obj_dereference (string);

	return is_spacer;
}

static LPCWSTR theme_gettabsidetitle (
	_In_ HWND htab,
	_In_ INT tab_id
)
{
	if (!tabs_istitles () || !s_tabstyle_textcallback)
		return NULL;

	return s_tabstyle_textcallback (htab, tab_id);
}

LONG theme_gettabsidewidth (
	_In_ HWND htab
)
{
	SIZE size;
	HGDIOBJ hold_font;
	HFONT hfont;
	HFONT hfont_bold;
	HFONT hfont_heading;
	LPCWSTR text;
	HDC hdc;
	LONG dpi_value;
	LONG icon_room;
	LONG width = 0;
	LONG heading_width = 0;
	INT count;

	if (!theme_istabside (htab))
		return 0;

	dpi_value = r_dc_getwindowdpi (htab);

	if (!tabs_istitles ())
		return 2 * r_dc_getdpi (R_TABSIDE_MARGIN, dpi_value) + r_dc_getdpi (R_TABSTYLE_ICONSIZE, dpi_value) + 2 * r_dc_getdpi (R_TABSIDE_PADDING, dpi_value) + max (r_dc_getdpi (1, dpi_value), 1);

	hfont = r_ctrl_getfont (htab, 0);
	hfont_bold = theme_gettabboldfont (hfont);
	hfont_heading = theme_gettabheadingfont (hfont);

	hdc = GetDC (htab);

	if (!hdc)
		return r_dc_getdpi (R_TABSIDE_MINWIDTH, dpi_value);

	count = r_tab_getitemcount (htab, 0);

	hold_font = SelectObject (hdc, hfont_bold ? hfont_bold : hfont);

	// the title of the current tab is semibold, so every title is measured that way
	for (INT i = 0; i < count; i++)
	{
		text = theme_gettabsidetitle (htab, i);

		if (text && *text && GetTextExtentPoint32W (hdc, text, (INT)wcslen (text), &size))
			width = max (width, size.cx);
	}

	if (hfont_heading && s_tabstyle_headingcallback)
	{
		SelectObject (hdc, hfont_heading);

		for (INT i = 0; i < count; i++)
		{
			text = s_tabstyle_headingcallback (htab, i);

			if (text && *text && GetTextExtentPoint32W (hdc, text, (INT)wcslen (text), &size))
				heading_width = max (heading_width, size.cx);
		}
	}

	SelectObject (hdc, hold_font);

	ReleaseDC (htab, hdc);

	icon_room = tabs_isicons () ? (r_dc_getdpi (R_TABSTYLE_ICONSIZE, dpi_value) + r_dc_getdpi (R_TABSIDE_ICONGAP, dpi_value)) : 0;

	width = max (r_dc_getdpi (R_TABSIDE_PADDING, dpi_value) + icon_room + width + r_dc_getdpi (4, dpi_value) + 2 * r_dc_getdpi (4, dpi_value), 2 * r_dc_getdpi (R_TABSIDE_PADDING, dpi_value) + heading_width);

	width += 2 * r_dc_getdpi (R_TABSIDE_MARGIN, dpi_value) + max (r_dc_getdpi (1, dpi_value), 1);

	width = max (min (width, r_dc_getdpi (R_TABSIDE_MAXWIDTH, dpi_value)), r_dc_getdpi (R_TABSIDE_MINWIDTH, dpi_value));

	return max (width, s_tabside_minwidth);
}

BOOLEAN theme_settabsideminwidth (
	_In_ LONG width
)
{
	if (width == s_tabside_minwidth)
		return FALSE;

	s_tabside_minwidth = width;

	return TRUE;
}

// any array may be NULL; client pixels of htab
static VOID theme_layouttabside (
	_In_ HWND htab,
	_In_ INT count,
	_Out_writes_opt_ (count) LPRECT rects,
	_Out_writes_opt_ (count) LPRECT headings,
	_Out_writes_opt_ (count) LPRECT lines
)
{
	RECT rect;
	LPCWSTR text;
	LONG dpi_value;
	LONG left;
	LONG right;
	LONG y;
	LONG row_height;
	LONG heading_height;
	LONG line_width;
	BOOLEAN is_groupstart = TRUE;

	dpi_value = r_dc_getwindowdpi (htab);

	left = r_dc_getdpi (R_TABSIDE_MARGIN, dpi_value);
	right = theme_gettabsidewidth (htab) - max (r_dc_getdpi (1, dpi_value), 1) - r_dc_getdpi (R_TABSIDE_MARGIN, dpi_value);

	y = r_dc_getdpi (R_TABSIDE_TOP, dpi_value);

	row_height = r_dc_getdpi (R_TABSIDE_ROWHEIGHT, dpi_value);
	heading_height = (tabs_istitles () && s_tabstyle_headingcallback) ? theme_gettabheadingheight (htab) : 0;
	line_width = max (r_dc_getdpi (1, dpi_value), 1);

	for (INT i = 0; i < count; i++)
	{
		if (rects)
			SetRectEmpty (&rects[i]);

		if (headings)
			SetRectEmpty (&headings[i]);

		if (lines)
			SetRectEmpty (&lines[i]);

		if (theme_istabspacer (htab, i))
		{
			if (tabs_istitles ())
			{
				y += r_dc_getdpi (R_TABSIDE_GROUPGAP, dpi_value);
			}
			else
			{
				SetRect (&rect, left, y + r_dc_getdpi (R_TABSIDE_LINEGAP, dpi_value), right, y + r_dc_getdpi (R_TABSIDE_LINEGAP, dpi_value) + line_width);

				if (lines)
					lines[i] = rect;

				y = rect.bottom + r_dc_getdpi (R_TABSIDE_LINEGAP, dpi_value);
			}

			is_groupstart = TRUE;

			continue;
		}

		if (is_groupstart && heading_height)
		{
			text = s_tabstyle_headingcallback (htab, i);

			if (text && *text)
			{
				if (headings)
					SetRect (&headings[i], left, y, right, y + heading_height);

				y += heading_height;
			}
		}

		is_groupstart = FALSE;

		if (rects)
			SetRect (&rects[i], left, y, right, y + row_height);

		y += row_height;
	}
}

BOOLEAN theme_gettabsiderect (
	_In_ HWND htab,
	_In_ INT tab_id,
	_Out_ LPRECT rect
)
{
	LPRECT rects;
	INT count;
	BOOLEAN is_found = FALSE;

	SetRectEmpty (rect);

	if (!theme_istabside (htab))
		return FALSE;

	count = r_tab_getitemcount (htab, 0);

	if (tab_id < 0 || tab_id >= count)
		return FALSE;

	rects = r_mem_allocate (sizeof (RECT) * (SIZE_T)count);

	theme_layouttabside (htab, count, rects, NULL, NULL);

	if (!IsRectEmpty (&rects[tab_id]))
	{
		*rect = rects[tab_id];

		is_found = TRUE;
	}

	r_mem_free (rects);

	return is_found;
}

INT theme_hittabside (
	_In_ HWND htab,
	_In_ POINT pt
)
{
	LPRECT rects;
	INT count;
	INT tab_id = -1;

	if (!theme_istabside (htab))
		return -1;

	count = r_tab_getitemcount (htab, 0);

	if (count <= 0)
		return -1;

	rects = r_mem_allocate (sizeof (RECT) * (SIZE_T)count);

	theme_layouttabside (htab, count, rects, NULL, NULL);

	for (INT i = 0; i < count; i++)
	{
		if (!IsRectEmpty (&rects[i]) && PtInRect (&rects[i], pt))
		{
			tab_id = i;
			break;
		}
	}

	r_mem_free (rects);

	return tab_id;
}

VOID theme_drawtabside (
	_In_ HWND hwnd,
	_In_ HDC hdc,
	_In_ LPCRECT client_rect,
	_In_ LPPOINT pt,
	_In_ BOOLEAN is_dark
)
{
	R_THEME_TABCOLORS colors;
	R_THEME_TABCOLORS face_colors;
	R_STRINGREF sr;
	TEXTMETRICW tm;
	LPRECT rects;
	LPRECT headings;
	LPRECT lines;
	RECT column_rect;
	RECT block_rect;
	RECT face_rect;
	RECT text_rect;
	RECT line_rect;
	HGDIOBJ hold_font;
	HFONT hfont;
	HFONT hfont_bold;
	HFONT hfont_heading;
	HICON hicon;
	LPCWSTR text;
	COLORREF column_clr;
	COLORREF heading_clr;
	COLORREF text_clr;
	COLORREF face_clr;
	LONG dpi_value;
	LONG line_width;
	LONG icon_size;
	LONG radius;
	LONG padding;
	LONG inset;
	LONG x;
	LONG width;
	INT current_item;
	INT count;
	INT style;
	INT last;
	BOOLEAN is_selected;
	BOOLEAN is_hot;
	BOOLEAN is_bar;
	BOOLEAN is_highcontrast;

	style = theme_gettabshape ();
	is_bar = theme_istabbar ();
	is_highcontrast = r_theme_ishighcontrast ();

	dpi_value = r_dc_getwindowdpi (hwnd);
	line_width = max (r_dc_getdpi (1, dpi_value), 1);
	icon_size = r_dc_getdpi (R_TABSTYLE_ICONSIZE, dpi_value);
	radius = r_dc_getdpi (R_TABSTYLE_RADIUS, dpi_value);
	padding = r_dc_getdpi (R_TABSIDE_PADDING, dpi_value);
	inset = (style == R_TABSTYLE_GROUPED) ? r_dc_getdpi (4, dpi_value) : 0;

	theme_gettabcolors (style, is_dark, tabs_isaccent (), TRUE, &colors);

	column_clr = theme_getoptionsnavcolor (is_dark);

	r_dc_fillrect (hdc, client_rect, colors.bg);

	width = theme_gettabsidewidth (hwnd);

	column_rect = *client_rect;
	column_rect.right = column_rect.left + width;

	r_dc_fillrect (hdc, &column_rect, column_clr);

	line_rect = column_rect;
	line_rect.left = line_rect.right - line_width;

	r_dc_fillrect (hdc, &line_rect, theme_getoptionsnavlinecolor (is_dark, is_highcontrast));

	SetPropW (hwnd, L"BwallTabSideWidth", (HANDLE)(ULONG_PTR)width);

	count = r_tab_getitemcount (hwnd, 0);

	if (count <= 0)
		return;

	current_item = r_tab_getcurrentitem (hwnd, 0);

	rects = r_mem_allocate (sizeof (RECT) * (SIZE_T)count);
	headings = r_mem_allocate (sizeof (RECT) * (SIZE_T)count);
	lines = r_mem_allocate (sizeof (RECT) * (SIZE_T)count);

	theme_layouttabside (hwnd, count, rects, headings, lines);

	SetBkMode (hdc, TRANSPARENT);

	hfont = r_ctrl_getfont (hwnd, 0);
	hfont_bold = is_bar ? theme_gettabboldfont (hfont) : NULL;
	hfont_heading = theme_gettabheadingfont (hfont);

	hold_font = SelectObject (hdc, hfont ? hfont : GetStockObject (DEFAULT_GUI_FONT));

	for (INT i = 0; i < count && style == R_TABSTYLE_GROUPED; i++)
	{
		if (IsRectEmpty (&rects[i]))
			continue;

		last = i;

		while (last + 1 < count && !IsRectEmpty (&rects[last + 1]))
			last += 1;

		block_rect = rects[i];

		if (!IsRectEmpty (&headings[i]))
			block_rect.top = headings[i].top;

		block_rect.bottom = rects[last].bottom;

		r_dc_fillroundrect (hdc, &block_rect, r_dc_getdpi (R_TABSTYLE_BLOCKRADIUS, dpi_value), colors.block, colors.block_border);

		i = last;
	}

	if (hfont_heading)
	{
		SelectObject (hdc, hfont_heading);

		heading_clr = is_highcontrast ? colors.text : (is_dark ? RGB (0xA0, 0xA0, 0xA0) : GetSysColor (COLOR_GRAYTEXT));

		for (INT i = 0; i < count; i++)
		{
			if (IsRectEmpty (&headings[i]) || !s_tabstyle_headingcallback)
				continue;

			text = s_tabstyle_headingcallback (hwnd, i);

			if (!text || !*text || !GetTextMetricsW (hdc, &tm))
				continue;

			r_obj_initializestringref (&sr, (LPWSTR)text);

			text_rect = headings[i];
			text_rect.left += padding;
			text_rect.right -= padding;
			text_rect.top += r_dc_getdpi (R_TABSTYLE_HEADINGTOP, dpi_value);
			text_rect.bottom = text_rect.top + tm.tmHeight;

			SetTextColor (hdc, heading_clr);

			r_dc_drawtext (NULL, hdc, &sr, &text_rect, 0, 0, DT_LEFT | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS, heading_clr);

			if (style == R_TABSTYLE_GROUPED)
			{
				line_rect.left = headings[i].left + r_dc_getdpi (R_TABSTYLE_HEADINGINSET, dpi_value);
				line_rect.right = headings[i].right - r_dc_getdpi (R_TABSTYLE_HEADINGINSET, dpi_value);
				line_rect.top = text_rect.bottom + r_dc_getdpi (R_TABSTYLE_HEADINGBELOW, dpi_value);
			}
			else
			{
				SIZE size = {0};

				GetTextExtentPoint32W (hdc, text, (INT)wcslen (text), &size);

				line_rect.left = min (text_rect.left + size.cx + r_dc_getdpi (R_TABSTYLE_HEADINGGAP, dpi_value), text_rect.right);
				line_rect.right = headings[i].right;
				line_rect.top = text_rect.top + tm.tmAscent - (tm.tmHeight - tm.tmInternalLeading) * 3 / 10;
			}

			line_rect.bottom = line_rect.top + line_width;

			if (line_rect.right > line_rect.left)
				r_dc_fillrect (hdc, &line_rect, colors.separator);
		}
	}

	for (INT i = 0; i < count; i++)
	{
		if (!IsRectEmpty (&lines[i]))
			r_dc_fillrect (hdc, &lines[i], colors.separator);
	}

	for (INT i = 0; i < count; i++)
	{
		if (IsRectEmpty (&rects[i]))
			continue;

		is_selected = (i == current_item);
		is_hot = pt && !!PtInRect (&rects[i], *pt);

		face_rect = rects[i];

		InflateRect (&face_rect, -inset, -r_dc_getdpi (2, dpi_value));

		face_colors = colors;

		if (style == R_TABSTYLE_GROUPED)
		{
			face_colors.face = colors.block;
			face_colors.border = colors.block;
			face_colors.soft = colors.block;
			face_colors.soft_hot = colors.block_hot;

			if (!is_highcontrast)
				face_colors.hot = colors.block_hot;
		}

		if (!is_bar)
		{
			theme_drawtabface (hdc, &face_rect, radius, &face_colors, is_selected, is_hot, FALSE, is_highcontrast);

			text_clr = is_selected ? colors.current_text : colors.text;
		}
		else
		{
			face_clr = CLR_NONE;

			if (is_highcontrast)
			{
				text_clr = GetSysColor (is_selected ? COLOR_HIGHLIGHTTEXT : COLOR_BTNTEXT);

				if (is_selected)
				{
					face_clr = GetSysColor (COLOR_HIGHLIGHT);
				}
				else if (is_hot)
				{
					r_dc_fillroundrect (hdc, &face_rect, radius, (style == R_TABSTYLE_GROUPED) ? colors.block : column_clr, GetSysColor (COLOR_HOTLIGHT));
				}
			}
			else if (is_dark)
			{
				text_clr = WND_TEXT_CLR;

				if (is_selected && is_hot)
				{
					face_clr = WND_BACKGROUND2_CLR;
				}
				else if (is_selected || is_hot)
				{
					face_clr = WND_TABFACE_CLR;
				}
			}
			else
			{
				text_clr = GetSysColor (COLOR_BTNTEXT);

				if (is_selected && is_hot)
				{
					face_clr = theme_getlightshade (R_THEME_LIGHT_TABFACE * 2);
				}
				else if (is_selected || is_hot)
				{
					face_clr = theme_getlightshade (R_THEME_LIGHT_TABFACE);
				}
			}

			if (face_clr != CLR_NONE)
				r_dc_fillroundrect (hdc, &face_rect, radius, face_clr, face_clr);

			if (is_selected)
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

				r_dc_fillroundrect (hdc, &bar_rect, bar_width / 2, is_highcontrast ? GetSysColor (COLOR_HIGHLIGHTTEXT) : colors.bar, is_highcontrast ? GetSysColor (COLOR_HIGHLIGHTTEXT) : colors.bar);
			}
		}

		text = theme_gettabsidetitle (hwnd, i);

		hicon = (tabs_isicons () && s_tabstyle_iconcallback) ? s_tabstyle_iconcallback (hwnd, i) : NULL;

		if (!text || !*text)
		{
			if (hicon)
				DrawIconEx (hdc, (face_rect.left + face_rect.right - icon_size) / 2, (face_rect.top + face_rect.bottom - icon_size) / 2, hicon, icon_size, icon_size, 0, NULL, DI_NORMAL);

			continue;
		}

		x = face_rect.left + padding;

		if (hicon)
		{
			DrawIconEx (hdc, x, (face_rect.top + face_rect.bottom - icon_size) / 2, hicon, icon_size, icon_size, 0, NULL, DI_NORMAL);

			x += icon_size + r_dc_getdpi (R_TABSIDE_ICONGAP, dpi_value);
		}
		else if (tabs_isicons ())
		{
			x += icon_size + r_dc_getdpi (R_TABSIDE_ICONGAP, dpi_value);
		}

		SelectObject (hdc, (is_selected && hfont_bold) ? hfont_bold : (hfont ? hfont : GetStockObject (DEFAULT_GUI_FONT)));

		r_obj_initializestringref (&sr, (LPWSTR)text);

		text_rect = face_rect;
		text_rect.left = x;
		text_rect.right -= r_dc_getdpi (4, dpi_value);

		SetTextColor (hdc, text_clr);

		r_dc_drawtext (NULL, hdc, &sr, &text_rect, 0, 0, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_HIDEPREFIX | DT_END_ELLIPSIS, text_clr);
	}

	SelectObject (hdc, hold_font);

	SetTextColor (hdc, colors.text);

	r_mem_free (lines);
	r_mem_free (headings);
	r_mem_free (rects);
}

VOID theme_rendertabcontrol (
	_In_ PR_THEME_CONTEXT context,
	_In_ HWND hwnd,
	_In_ HDC hdc,
	_In_ LPCRECT client_rect
)
{
	theme_drawtabstrip (hwnd, hdc, client_rect, &context->pt, TRUE);
}

LRESULT CALLBACK theme_tabcontrol_subclassproc (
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

		case WM_ERASEBKGND:
		{
			return TRUE;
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
			context->pt.x = LONG_MIN;
			context->pt.y = LONG_MIN;

			context->is_mouseactive = FALSE;

			InvalidateRect (hwnd, NULL, FALSE);

			break;
		}

		case WM_PAINT:
		{
			R_DC_BUFFER buffer;
			RECT client_rect;
			RECT rect;
			HDC buffer_dc;
			HDC hdc;

			if (!GetClientRect (hwnd, &client_rect))
				break;

			hdc = GetDC (hwnd);

			buffer_dc = r_dc_beginbuffer (&buffer, hdc, &client_rect);

			rect = client_rect;

			r_wnd_sendmessage (hwnd, 0, TCM_ADJUSTRECT, FALSE, (LPARAM)&rect);

			ExcludeClipRect (hdc, rect.left, rect.top, rect.right, rect.bottom);

			if (buffer_dc)
			{
				theme_rendertabcontrol (context, hwnd, buffer_dc, &client_rect);

				r_dc_endbuffer (&buffer);
			}

			ReleaseDC (hwnd, hdc);

			return DefWindowProcW (hwnd, msg, wparam, lparam);
		}
	}

	return CallWindowProcW (wnd_proc, hwnd, msg, wparam, lparam);
}

typedef struct _R_TABNAV_CONTEXT
{
	POINT pt;
	BOOLEAN is_tracking;
} R_TABNAV_CONTEXT, *PR_TABNAV_CONTEXT;

#define R_TABNAV_SUBCLASS_ID 0x544E

static LRESULT CALLBACK theme_tabnav_subclassproc (
	_In_ HWND hwnd,
	_In_ UINT msg,
	_In_ WPARAM wparam,
	_In_ LPARAM lparam,
	_In_ UINT_PTR subclass_id,
	_In_ DWORD_PTR ref_data
)
{
	PR_TABNAV_CONTEXT context;

	context = (PR_TABNAV_CONTEXT)ref_data;

	switch (msg)
	{
		case WM_NCDESTROY:
		{
			RemoveWindowSubclass (hwnd, &theme_tabnav_subclassproc, subclass_id);
			RemovePropW (hwnd, L"r_tabnav");

			r_mem_free (context);

			break;
		}

		case WM_ERASEBKGND:
		{
			return TRUE;
		}

		case WM_MOUSEMOVE:
		{
			TRACKMOUSEEVENT tme = {0};

			if (!context->is_tracking)
			{
				tme.cbSize = sizeof (tme);
				tme.dwFlags = TME_LEAVE;
				tme.hwndTrack = hwnd;

				TrackMouseEvent (&tme);

				context->is_tracking = TRUE;
			}

			context->pt.x = GET_X_LPARAM (lparam);
			context->pt.y = GET_Y_LPARAM (lparam);

			InvalidateRect (hwnd, NULL, FALSE);

			break;
		}

		case WM_MOUSELEAVE:
		{
			context->pt.x = LONG_MIN;
			context->pt.y = LONG_MIN;
			context->is_tracking = FALSE;

			InvalidateRect (hwnd, NULL, FALSE);

			break;
		}

		case WM_SETFOCUS:
		case WM_KILLFOCUS:
		{
			InvalidateRect (hwnd, NULL, FALSE);
			break;
		}

		// an item the dialog locked (property r_tabdisabled, a bit per item) takes no click; the
		// keyboard reaches it and the dialog moves on (TCN_SELCHANGE)
		case WM_LBUTTONDOWN:
		case WM_LBUTTONDBLCLK:
		{
			TCHITTESTINFO hti = {0};
			INT index;

			hti.pt.x = GET_X_LPARAM (lparam);
			hti.pt.y = GET_Y_LPARAM (lparam);

			index = (INT)SendMessageW (hwnd, TCM_HITTEST, 0, (LPARAM)&hti);

			if (index >= 0 && index < 32 && ((((ULONG_PTR)GetPropW (hwnd, L"r_tabdisabled")) >> index) & 1))
				return 0;

			break;
		}

		case WM_PAINT:
		{
			PAINTSTRUCT ps;
			R_DC_BUFFER buffer;
			RECT client_rect = {0};
			HDC buffer_dc;
			HDC hdc;

			hdc = BeginPaint (hwnd, &ps);

			if (!hdc)
				return 0;

			GetClientRect (hwnd, &client_rect);

			// the hover from where the cursor is now: a WM_MOUSELEAVE that did not come (the cursor
			// went straight onto a page above the control) leaves no face behind
			{
				POINT cursor;

				if (GetCursorPos (&cursor) && WindowFromPoint (cursor) == hwnd && ScreenToClient (hwnd, &cursor))
				{
					context->pt = cursor;
				}
				else
				{
					context->pt.x = LONG_MIN;
					context->pt.y = LONG_MIN;
				}
			}

			buffer_dc = r_dc_beginbuffer (&buffer, hdc, &client_rect);

			if (buffer_dc)
			{
				theme_drawtabstrip (hwnd, buffer_dc, &client_rect, &context->pt, r_theme_isenabled ());

				r_dc_endbuffer (&buffer);
			}

			EndPaint (hwnd, &ps);

			return 0;
		}
	}

	return DefSubclassProc (hwnd, msg, wparam, lparam);
}

VOID theme_settabnav (
	_In_ HWND htab
)
{
	PR_TABNAV_CONTEXT context;
	LONG dpi_value;

	if (GetPropW (htab, L"r_tabnav"))
		return;

	context = r_mem_allocate (sizeof (R_TABNAV_CONTEXT));

	context->pt.x = LONG_MIN;
	context->pt.y = LONG_MIN;

	SetPropW (htab, L"r_tabnav", (HANDLE)(ULONG_PTR)R_TABNAV_TOP);

	// no theme of Windows: the control is painted here in every theme
	SetWindowTheme (htab, L"", L"");

	dpi_value = r_dc_getwindowdpi (htab);

	SendMessageW (htab, TCM_SETPADDING, 0, MAKELPARAM (r_dc_getdpi (14, dpi_value), r_dc_getdpi ((R_TABSTYLE_MAINFACEHEIGHT + 6) / 2, dpi_value)));

	SetWindowSubclass (htab, &theme_tabnav_subclassproc, R_TABNAV_SUBCLASS_ID, (DWORD_PTR)context);
}
