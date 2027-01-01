// Copyright (c) 2027 Bolle - https://github.com/Bolle1987
// simplewall: Copyright (c) 2016-2026 Henry++

#include "lib/routine.h"
#include "ui/tabs.h"
#include "res/resource.h"
#include "app/messages.h"
#include "core/config_keys.h"
#include "core/model.h"
#include "core/rulesfile.h"
#include "core/state.h"
#include "ui/editor/autoruleui.h"
#include "ui/listview.h"
#include "ui/lockdown.h"
#include "ui/menus.h"
#include "ui/netmon.h"
#include "ui/options/options_frame.h"
#include "ui/options/options_security.h"
#include "ui/search.h"
#include "ui/theme/theme.h"
#include "ui/toolbar.h"
#include "ui/trusted.h"
#include "ui/userrules.h"

#include <oleacc.h>

// a tab without a context (lparam 0) is a spacer between two tab groups
BOOLEAN tabs_isspacer (
	_In_ HWND hwnd,
	_In_ INT tab_id
)
{
	return (tab_id >= 0 && tab_id < r_tab_getitemcount (hwnd, IDC_TAB) && !r_tab_getitemlparam (hwnd, IDC_TAB, tab_id));
}

static VOID tabs_addwindowtab (
	_In_ HWND hwnd,
	_In_ INT listview_id,
	_In_ LPWSTR short_id,
	_In_ LPWSTR long_id,
	_In_ LPWSTR group_id
)
{
	PITEM_TAB_CONTEXT context;

	context = (PITEM_TAB_CONTEXT)r_mem_allocate (sizeof (ITEM_TAB_CONTEXT));

	context->listview_id = listview_id;
	context->short_id = short_id;
	context->long_id = long_id;
	context->group_id = group_id;

	// image 0: the blank image that widens the tab (tabs_setpadding)
	r_tab_additem (hwnd, IDC_TAB, INT_ERROR, L"", 0, (LPARAM)context);
}

static VOID tabs_addwindowtabspacer (
	_In_ HWND hwnd
)
{
	// no image: a spacer is as narrow as the tab control lets it be (tabs_setpadding)
	r_tab_additem (hwnd, IDC_TAB, INT_ERROR, L"", -1, 0);
}

VOID tabs_addwindowtabs (
	_In_ HWND hwnd
)
{
	// Trusted is always added here; tabs_updatetrusted takes it out where it is not shown
	tabs_addwindowtab (hwnd, IDC_APPS_PROGRAM, IDS_TAB_APPS_SHORT, IDS_TAB_APPS_LONG, IDS_TABGROUP_APPS);

	tabs_addwindowtab (hwnd, IDC_APPS_UWP, IDS_TAB_PACKAGES_SHORT, IDS_TAB_PACKAGES_LONG, IDS_TABGROUP_APPS);

	tabs_addwindowtab (hwnd, IDC_APPS_SERVICE, IDS_TAB_SERVICES_SHORT, IDS_TAB_SERVICES_LONG, IDS_TABGROUP_APPS);
	tabs_addwindowtab (hwnd, IDC_APPS_TRUSTED, IDS_TAB_TRUSTED_SHORT, IDS_TAB_TRUSTED_LONG, IDS_TABGROUP_APPS);

	tabs_addwindowtabspacer (hwnd);

	// rulesfile_isinternalrulesdisabled is the switch as it was at start, the value a reload of the
	// system rules goes by
	if (!rulesfile_isinternalrulesdisabled ())
		tabs_addwindowtab (hwnd, IDC_RULES_SYSTEM, IDS_TAB_SYSTEMRULES_SHORT, IDS_TAB_SYSTEMRULES_LONG, IDS_TABGROUP_RULES);

	tabs_addwindowtab (hwnd, IDC_RULES_CUSTOM, IDS_TAB_USERRULES_SHORT, IDS_TAB_USERRULES_LONG, IDS_TABGROUP_RULES);
	tabs_addwindowtab (hwnd, IDC_RULES_BLOCKLIST, IDS_TAB_BLOCKLIST_SHORT, IDS_TAB_BLOCKLIST_LONG, IDS_TABGROUP_RULES);

	tabs_addwindowtabspacer (hwnd);

	tabs_addwindowtab (hwnd, IDC_LOG, IDS_TAB_LOG_SHORT, IDS_TAB_LOG_LONG, IDS_TABGROUP_CONNECTIONS);
	tabs_addwindowtab (hwnd, IDC_NETWORK, IDS_TAB_NETWORK_SHORT, IDS_TAB_NETWORK_LONG, IDS_TABGROUP_CONNECTIONS);
}

static INT s_tabs_style = R_TABSTYLE_GROUPED;
static BOOLEAN s_tabs_is_accent = TRUE;
static BOOLEAN s_tabs_is_bar = TRUE;
static BOOLEAN s_tabs_is_icons = FALSE;
static BOOLEAN s_tabs_is_side = FALSE;
static BOOLEAN s_tabs_is_titles = TRUE;
static LONG s_tabs_side_width = 0; // at the last tabs_recompute, device pixels
static HIMAGELIST s_tabs_himl = NULL; // blank images that widen every tab but the spacers
BOOLEAN tabs_is_styleread = FALSE;
static BOOLEAN s_tabs_is_twoline = FALSE;
static LONG s_tabs_twoline_height = 0; // the extra line of the tab row, physical pixels
static LONG s_tabs_heading_height = 0; // physical pixels

static CONST INT s_tabs_icon_ids[][2] = {
	{IDC_APPS_PROGRAM, IDP_TAB_APPS},
	{IDC_APPS_UWP, IDP_TAB_UWP},
	{IDC_APPS_SERVICE, IDP_TAB_SERVICES},
	{IDC_APPS_TRUSTED, IDP_TAB_TRUSTED},
	{IDC_RULES_SYSTEM, IDP_TAB_SYSTEM},
	{IDC_RULES_CUSTOM, IDP_TAB_USER},
	{IDC_AUTORULES, IDP_TAB_USER}, // the tab names this list in "Separate" (userrules.h), same icon
	{IDC_RULES_BLOCKLIST, IDP_BLOCKLIST},
	{IDC_LOG, IDP_TAB_LOG},
	{IDC_NETWORK, IDP_TAB_NETWORK},
};

static HICON s_tabs_icons[RTL_NUMBER_OF (s_tabs_icon_ids)] = {0}; // in the order of s_tabs_icon_ids

static HICON CALLBACK tabs_geticon (
	_In_ HWND htab,
	_In_ INT item_id
)
{
	TCITEMW tci = {0};
	PITEM_TAB_CONTEXT tab_context;

	tci.mask = TCIF_PARAM;

	if (!SendMessageW (htab, TCM_GETITEMW, (WPARAM)item_id, (LPARAM)&tci) || !tci.lParam)
		return NULL;

	tab_context = (PITEM_TAB_CONTEXT)tci.lParam;

	for (ULONG_PTR i = 0; i < RTL_NUMBER_OF (s_tabs_icon_ids); i++)
	{
		if (s_tabs_icon_ids[i][0] == tab_context->listview_id)
			return s_tabs_icons[i];
	}

	return NULL;
}

VOID tabs_destroyicons ()
{
	for (ULONG_PTR i = 0; i < RTL_NUMBER_OF (s_tabs_icons); i++)
	{
		if (s_tabs_icons[i])
		{
			DestroyIcon (s_tabs_icons[i]);
			s_tabs_icons[i] = NULL;
		}
	}
}

static LPCWSTR tabs_getstylename (
	_In_ INT style
)
{
	if (style == R_TABSTYLE_SEPARATE)
		return L"separate";

	return L"grouped";
}

INT tabs_getstyle ()
{
	PR_STRING string;

	if (!tabs_is_styleread)
	{
		s_tabs_style = R_TABSTYLE_GROUPED;

		string = r_config_getstring (CFG_TAB_STYLE, L"grouped", NULL);

		if (string)
		{
			if (r_str_isequal2 (&string->sr, L"separate", TRUE))
				s_tabs_style = R_TABSTYLE_SEPARATE;

			r_obj_dereference (string);
		}

		s_tabs_is_accent = r_config_getboolean (CFG_TAB_USE_ACCENT, TRUE, NULL);
		s_tabs_is_icons = r_config_getboolean (CFG_TAB_ICONS, TRUE, NULL);
		s_tabs_is_titles = r_config_getboolean (CFG_TAB_TITLES, TRUE, NULL);

		if (!s_tabs_is_icons && !s_tabs_is_titles)
			s_tabs_is_titles = TRUE;

		s_tabs_is_side = FALSE;

		string = r_config_getstring (CFG_TAB_POSITION, L"top", NULL);

		if (string)
		{
			if (r_str_isequal2 (&string->sr, L"side", TRUE))
				s_tabs_is_side = TRUE;

			r_obj_dereference (string);
		}

		s_tabs_is_bar = TRUE;

		string = r_config_getstring (CFG_TAB_INDICATOR, L"bar", NULL);

		if (string)
		{
			if (r_str_isequal2 (&string->sr, L"fill", TRUE))
				s_tabs_is_bar = FALSE;

			r_obj_dereference (string);
		}

		tabs_is_styleread = TRUE;
	}

	return s_tabs_style;
}

BOOLEAN tabs_isaccent ()
{
	tabs_getstyle ();

	return s_tabs_is_accent;
}

BOOLEAN tabs_isicons ()
{
	tabs_getstyle ();

	return s_tabs_is_icons;
}

BOOLEAN tabs_isbar ()
{
	tabs_getstyle ();

	return s_tabs_is_bar;
}

BOOLEAN tabs_isside ()
{
	tabs_getstyle ();

	return s_tabs_is_side;
}

BOOLEAN tabs_istitles ()
{
	tabs_getstyle ();

	return s_tabs_is_titles;
}

VOID tabs_checkviewmenu (
	_In_ HMENU hmenu
)
{
	tabs_getstyle ();

	r_menu_checkitem (hmenu, IDM_TABPOSITION_TOP, IDM_TABPOSITION_SIDE, MF_BYCOMMAND, s_tabs_is_side ? IDM_TABPOSITION_SIDE : IDM_TABPOSITION_TOP);
	r_menu_checkitem (hmenu, IDM_TABICONS_CHK, 0, MF_BYCOMMAND, s_tabs_is_icons);
	r_menu_checkitem (hmenu, IDM_TABTITLES_CHK, 0, MF_BYCOMMAND, s_tabs_is_titles);

	// the last of both that is on stays on
	r_menu_enableitem (hmenu, IDM_TABICONS_CHK, FALSE, !s_tabs_is_icons || s_tabs_is_titles);
	r_menu_enableitem (hmenu, IDM_TABTITLES_CHK, FALSE, !s_tabs_is_titles || s_tabs_is_icons);
}

UINT tabs_getstylecommand (
	_In_ INT style
)
{
	if (style == R_TABSTYLE_SEPARATE)
		return IDM_TABSTYLE_SEPARATE;

	return IDM_TABSTYLE_GROUPED;
}

// a radio mark in View -> Style by position within the positions first..last: the commands
// are not numbered in menu order, and CheckMenuRadioItem by command walks the positions between
// the lowest and the highest id
static VOID tabs_checkmenuradio (
	_In_opt_ HMENU hmenu,
	_In_ INT first,
	_In_ INT last,
	_In_ UINT check_id
)
{
	HMENU hsubmenu;
	INT count;

	if (!hmenu)
		return;

	hsubmenu = GetSubMenu (GetSubMenu (hmenu, MENUBAR_VIEW_MENU), STYLE_MENU);

	if (!hsubmenu)
		return;

	count = GetMenuItemCount (hsubmenu);

	for (INT i = first; i <= min (last, count - 1); i++)
	{
		if (GetMenuItemID (hsubmenu, i) == check_id)
		{
			CheckMenuRadioItem (hsubmenu, (UINT)first, (UINT)last, (UINT)i, MF_BYPOSITION);
			break;
		}
	}
}

VOID tabs_checkstylemenu (
	_In_opt_ HMENU hmenu,
	_In_ INT style
)
{
	tabs_checkmenuradio (hmenu, STYLE_SHAPE_FIRST, STYLE_SHAPE_LAST, tabs_getstylecommand (style));
}

VOID tabs_checkindicatormenu (
	_In_opt_ HMENU hmenu,
	_In_ BOOLEAN is_bar
)
{
	tabs_checkmenuradio (hmenu, STYLE_INDICATOR_FIRST, STYLE_INDICATOR_LAST, is_bar ? IDM_TABINDICATOR_BAR : IDM_TABINDICATOR_FILL);
}

static VOID tabs_gethorzmetrics (
	_In_ LONG dpi_value,
	_Out_ PLONG spacer_width,
	_Out_ PLONG padding_x,
	_Out_ PLONG image_width
)
{
	*spacer_width = r_dc_getdpi (R_TABSTYLE_GROUPGAP - R_TABSTYLE_TABGAP, dpi_value);
	*padding_x = max (*spacer_width / 2, 1);
	*image_width = max (r_dc_getdpi (2 * TABS_FACEPADDING + R_TABSTYLE_TABGAP, dpi_value) - 3 * *padding_x, 1);
}

// comctl32 6 makes an empty tab 2 x the padding wide and a tab with an image text + image +
// 3 x the padding, so the padding is half a spacer and a blank image of the missing width widens
// every other tab (s_tabs_himl, image 0 of tabs_addwindowtab)
VOID tabs_setpadding (
	_In_ HWND hwnd,
	_In_ LONG dpi_value
)
{
	HIMAGELIST himl_old;
	HBITMAP hbitmap;
	HWND htab;
	LONG padding_x, padding_y, spacer_width, image_width, icon_size;
	INT style;

	style = tabs_getstyle ();

	htab = GetDlgItem (hwnd, IDC_TAB);

	theme_settabstyle (htab, s_tabs_is_twoline, &tabs_geticon, &tabs_gettext);

	// the sandbox reads this height as a property of the strip
	s_tabs_heading_height = htab ? theme_gettabheadingheight (htab) : 0;

	if (htab)
	{
		theme_settabheading (htab, &tabs_getheading, s_tabs_heading_height);

		SetPropW (htab, L"BwallTabHeadingHeight", (HANDLE)(ULONG_PTR)s_tabs_heading_height);
	}

	tabs_destroyicons ();

	s_tabs_twoline_height = s_tabs_is_twoline ? tabs_getlineheight (hwnd) : 0;

	padding_y = (theme_gettabfaceheight (style, s_tabs_is_bar) + 6) / 2; // the face with 3 px above and below

	// the same side padding with and without icons: the toolbar grid above depends on the tab widths
	if (s_tabs_is_icons)
	{
		padding_y = (R_TABSTYLE_ICONSIZE + (s_tabs_is_bar ? 24 : 20)) / 2;

		icon_size = r_dc_getdpi (R_TABSTYLE_ICONSIZE, dpi_value);

		for (ULONG_PTR i = 0; i < RTL_NUMBER_OF (s_tabs_icon_ids); i++)
		{
			hbitmap = NULL;

			if (NT_SUCCESS (r_res_loadimage (r_sys_getimagebase (), L"PNG", MAKEINTRESOURCE (s_tabs_icon_ids[i][1]), &GUID_ContainerFormatPng, icon_size, icon_size, &hbitmap)) && hbitmap)
			{
				s_tabs_icons[i] = r_dc_bitmaptoicon (hbitmap, icon_size, icon_size);

				DeleteObject (hbitmap);
			}
		}
	}

	tabs_gethorzmetrics (dpi_value, &spacer_width, &padding_x, &image_width);

	// the old image off first: a layout with the new padding and the old image (or the other
	// way round) could be wider than the window for a moment, and the scroll arrows the control
	// shows then stay after the final layout fits again (a wide style after another)
	r_wnd_sendmessage (hwnd, IDC_TAB, TCM_SETIMAGELIST, 0, 0);

	// the padding is on both sides of the caption: half of every extra row each, the faces sit
	// below the heading band (theme_drawtabstrip)
	r_wnd_sendmessage (hwnd, IDC_TAB, TCM_SETPADDING, 0, MAKELPARAM (padding_x, r_dc_getdpi (padding_y, dpi_value) + (s_tabs_twoline_height + 1) / 2 + (s_tabs_heading_height + 1) / 2));
	r_wnd_sendmessage (hwnd, IDC_TAB, TCM_SETMINTABWIDTH, 0, spacer_width);

	himl_old = s_tabs_himl;
	s_tabs_himl = ImageList_Create (image_width, 1, ILC_COLOR32, 1, 0);

	if (s_tabs_himl)
		ImageList_SetImageCount (s_tabs_himl, 1);

	r_wnd_sendmessage (hwnd, IDC_TAB, TCM_SETIMAGELIST, 0, (LPARAM)s_tabs_himl);

	if (himl_old)
		ImageList_Destroy (himl_old);
}

#define TABS_SIDE_LISTMINWIDTH 360 // logical pixels

static LONG tabs_getsideminwidth (
	_In_ HWND hwnd
)
{
	MONITORINFO monitor_info = {0};
	RECT window_rect;
	RECT client_rect;
	RECT item_rect;
	HMONITOR hmonitor;
	LONG dpi_value;
	LONG width;
	INT count;

	if (!GetWindowRect (hwnd, &window_rect) || !GetClientRect (hwnd, &client_rect))
		return 0;

	dpi_value = r_dc_getwindowdpi (hwnd);

	width = theme_gettabsidewidth (GetDlgItem (hwnd, IDC_TAB)) + r_dc_getdpi (TABS_SIDE_LISTMINWIDTH, dpi_value);

	count = config.htoolbar ? r_toolbar_getbuttoncount (config.htoolbar, 0) : 0;

	if (count > 0 && SendMessageW (config.htoolbar, TB_GETITEMRECT, (WPARAM)(count - 1), (LPARAM)&item_rect))
		width = max (width, item_rect.right + r_dc_getdpi (R_TABSTYLE_GROUPGAP + SEARCH_MINWIDTH + 8, dpi_value));

	width += (window_rect.right - window_rect.left) - client_rect.right;

	hmonitor = MonitorFromWindow (hwnd, MONITOR_DEFAULTTONEAREST);
	monitor_info.cbSize = sizeof (monitor_info);

	if (hmonitor && GetMonitorInfoW (hmonitor, &monitor_info))
		width = min (width, monitor_info.rcWork.right - monitor_info.rcWork.left);

	return width;
}

LONG tabs_getminwindowwidth (
	_In_ HWND hwnd
)
{
	MONITORINFO monitor_info = {0};
	RECT window_rect;
	RECT client_rect;
	RECT rect;
	HMONITOR hmonitor;
	LONG width = 0;
	INT count;

	count = r_tab_getitemcount (hwnd, IDC_TAB);

	if (count <= 0)
		return 0;

	if (s_tabs_is_side)
		return tabs_getsideminwidth (hwnd);

	for (INT i = 0; i < count; i++)
	{
		if (r_tab_getrect (hwnd, IDC_TAB, i, &rect))
			width += rect.right - rect.left;
	}

	if (!width || !GetWindowRect (hwnd, &window_rect) || !GetClientRect (hwnd, &client_rect))
		return 0;

	// without the group "Connections" the search box sits behind the strip: a group gap and its
	// least width (toolbar_setsearchposition)
	if (!tabs_hasconnections (hwnd))
		width += r_dc_getdpi (R_TABSTYLE_GROUPGAP + SEARCH_MINWIDTH, r_dc_getwindowdpi (hwnd));

	// the control's margin at the left and a little room at the right end
	width += r_dc_getdpi (8, r_dc_getwindowdpi (hwnd));
	width += (window_rect.right - window_rect.left) - client_rect.right;

	hmonitor = MonitorFromWindow (hwnd, MONITOR_DEFAULTTONEAREST);
	monitor_info.cbSize = sizeof (monitor_info);

	if (hmonitor && GetMonitorInfoW (hmonitor, &monitor_info))
		width = min (width, monitor_info.rcWork.right - monitor_info.rcWork.left);

	return width;
}

// NULL for a spacer
static PITEM_TAB_CONTEXT tabs_getitemcontext (
	_In_ HWND htab,
	_In_ INT item_id
)
{
	TCITEMW tci = {0};

	tci.mask = TCIF_PARAM;

	if (!SendMessageW (htab, TCM_GETITEMW, (WPARAM)item_id, (LPARAM)&tci) || !tci.lParam)
		return NULL;

	return (PITEM_TAB_CONTEXT)tci.lParam;
}

// the control holds the widened caption only for measuring, the strip paints this one; NULL for
// a spacer
LPCWSTR CALLBACK tabs_gettext (
	_In_ HWND htab,
	_In_ INT item_id
)
{
	PITEM_TAB_CONTEXT tab_context;

	tab_context = tabs_getitemcontext (htab, item_id);

	if (!tab_context)
		return NULL;

	if (!s_tabs_is_titles)
		return L"";

	return r_locale_getstring (tab_context->short_id);
}

// NULL for a spacer
static LPCWSTR tabs_getlongtext (
	_In_ HWND htab,
	_In_ INT item_id
)
{
	PITEM_TAB_CONTEXT tab_context;

	tab_context = tabs_getitemcontext (htab, item_id);

	if (!tab_context)
		return NULL;

	return r_locale_getstring (tab_context->long_id);
}

// NULL for a spacer
LPCWSTR CALLBACK tabs_getheading (
	_In_ HWND htab,
	_In_ INT item_id
)
{
	PITEM_TAB_CONTEXT tab_context;

	tab_context = tabs_getitemcontext (htab, item_id);

	if (!tab_context || !tab_context->group_id)
		return NULL;

	return r_locale_getstring (tab_context->group_id);
}

PR_STRING tabs_getwidetext (
	_In_ LPCWSTR text,
	_In_ ULONG_PTR length,
	_In_ WCHAR chr,
	_In_ ULONG_PTR count
)
{
	PR_STRING string;

	string = r_obj_createstring_ex (NULL, (length + 2 * count) * sizeof (WCHAR));

	for (ULONG_PTR i = 0; i < count; i++)
	{
		string->buffer[i] = chr;
		string->buffer[count + length + i] = chr;
	}

	RtlCopyMemory (string->buffer + count, text, length * sizeof (WCHAR));

	string->buffer[length + 2 * count] = UNICODE_NULL;

	return string;
}

LONG tabs_getfilladvance (
	_In_ HWND hwnd,
	_Out_ PWCHAR chr_out
)
{
	static CONST WCHAR widen_chars[] = {L'\x200A', L'\x2009'};

	HGDIOBJ hold_font = NULL;
	HFONT hfont;
	HWND htab;
	HDC hdc;
	SIZE size;
	LONG advance = 0;
	WORD glyph_index;
	WCHAR chr = L' ';

	*chr_out = chr;

	htab = GetDlgItem (hwnd, IDC_TAB);

	if (!htab)
		return 0;

	hdc = GetDC (htab);

	if (!hdc)
		return 0;

	hfont = (HFONT)SendMessageW (htab, WM_GETFONT, 0, 0);

	if (hfont)
		hold_font = SelectObject (hdc, hfont);

	for (ULONG_PTR i = 0; i < RTL_NUMBER_OF (widen_chars); i++)
	{
		glyph_index = 0xFFFF;

		if (GetGlyphIndicesW (hdc, &widen_chars[i], 1, &glyph_index, GGI_MARK_NONEXISTING_GLYPHS) == 1 && glyph_index != 0xFFFF)
		{
			chr = widen_chars[i];
			break;
		}
	}

	if (GetTextExtentPoint32W (hdc, &chr, 1, &size))
		advance = size.cx;

	if (hold_font)
		SelectObject (hdc, hold_font);

	ReleaseDC (htab, hdc);

	*chr_out = chr;

	return advance;
}

// physical pixels, 0 on failure
LONG tabs_getlineheight (
	_In_ HWND hwnd
)
{
	TEXTMETRICW tm;
	HGDIOBJ hold_font = NULL;
	HFONT hfont;
	HWND htab;
	HDC hdc;
	LONG height = 0;

	htab = GetDlgItem (hwnd, IDC_TAB);

	if (!htab)
		return 0;

	hdc = GetDC (htab);

	if (!hdc)
		return 0;

	hfont = (HFONT)SendMessageW (htab, WM_GETFONT, 0, 0);

	if (hfont)
		hold_font = SelectObject (hdc, hfont);

	if (GetTextMetricsW (hdc, &tm))
		height = tm.tmHeight;

	if (hold_font)
		SelectObject (hdc, hold_font);

	ReleaseDC (htab, hdc);

	return height;
}

// TRUE when the height of the row changed; the caller lays the window out (WM_SIZE). The sandbox
// reads the mode from the property "BwallTabTwoLine". Ui thread only.
BOOLEAN tabs_settwoline (
	_In_ HWND hwnd,
	_In_ BOOLEAN is_twoline
)
{
	HFONT hfont;
	HWND htab;

	htab = GetDlgItem (hwnd, IDC_TAB);

	if (s_tabs_is_twoline == is_twoline && (!is_twoline || s_tabs_twoline_height == tabs_getlineheight (hwnd)) && (!htab || s_tabs_heading_height == theme_gettabheadingheight (htab)))
		return FALSE;

	s_tabs_is_twoline = is_twoline;

	tabs_setpadding (hwnd, r_dc_getwindowdpi (hwnd));

	// the control measures its tabs again only on a font change, setting the same font will do
	if (htab)
	{
		hfont = (HFONT)SendMessageW (htab, WM_GETFONT, 0, 0);

		SendMessageW (htab, WM_SETFONT, (WPARAM)hfont, FALSE);

		SetPropW (htab, L"BwallTabTwoLine", (HANDLE)(ULONG_PTR)is_twoline);
	}

	return TRUE;
}

static VOID tabs_getmeasuredpart (
	_In_ HWND hwnd,
	_In_ LPCWSTR text,
	_In_ BOOLEAN is_twoline,
	_Out_ PULONG_PTR offset,
	_Out_ PULONG_PTR length
)
{
	SIZE size1 = {0};
	SIZE size2 = {0};
	HGDIOBJ hold_font = NULL;
	HFONT hfont;
	HWND htab;
	HDC hdc;
	INT_PTR break_index;

	*offset = 0;
	*length = wcslen (text);

	if (!is_twoline)
		return;

	break_index = theme_gettabbreak (text, *length);

	if (break_index < 0)
		return;

	htab = GetDlgItem (hwnd, IDC_TAB);
	hdc = htab ? GetDC (htab) : NULL;

	if (hdc)
	{
		hfont = (HFONT)SendMessageW (htab, WM_GETFONT, 0, 0);

		if (hfont)
			hold_font = SelectObject (hdc, hfont);

		GetTextExtentPoint32W (hdc, text, (INT)break_index, &size1);
		GetTextExtentPoint32W (hdc, text + break_index + 1, (INT)(*length - (ULONG_PTR)break_index - 1), &size2);

		if (hold_font)
			SelectObject (hdc, hold_font);

		ReleaseDC (htab, hdc);
	}

	if (size2.cx > size1.cx)
	{
		*offset = (ULONG_PTR)break_index + 1;
		*length = *length - (ULONG_PTR)break_index - 1;
	}
	else
	{
		*length = (ULONG_PTR)break_index;
	}
}

static ULONG tabs_geticonfill (
	_In_ HWND hwnd,
	_In_ WCHAR chr
)
{
	SIZE size = {0};
	HGDIOBJ hold_font = NULL;
	HFONT hfont;
	HWND htab;
	HDC hdc;
	LONG icon_width;

	htab = GetDlgItem (hwnd, IDC_TAB);
	hdc = htab ? GetDC (htab) : NULL;

	if (!hdc)
		return 1;

	hfont = (HFONT)SendMessageW (htab, WM_GETFONT, 0, 0);

	if (hfont)
		hold_font = SelectObject (hdc, hfont);

	GetTextExtentPoint32W (hdc, &chr, 1, &size);

	if (hold_font)
		SelectObject (hdc, hold_font);

	ReleaseDC (htab, hdc);

	icon_width = r_dc_getdpi (R_TABSTYLE_ICONSIZE, r_dc_getwindowdpi (hwnd));

	if (size.cx <= 0)
		return 1;

	return (ULONG)max ((icon_width + 2 * size.cx - 1) / (2 * size.cx), 1);
}

static PR_STRING tabs_getfilltext (
	_In_ HWND hwnd,
	_In_ PITEM_TAB_CONTEXT tab_context,
	_In_ WCHAR chr,
	_In_ ULONG count,
	_In_ BOOLEAN is_twoline
)
{
	LPWSTR natural;
	ULONG_PTR offset;
	ULONG_PTR length;

	if (!s_tabs_is_titles)
		return tabs_getwidetext (L"", 0, chr, count + tabs_geticonfill (hwnd, chr));

	natural = r_locale_getstring (tab_context->short_id);

	tabs_getmeasuredpart (hwnd, natural, is_twoline, &offset, &length);

	return tabs_getwidetext (natural + offset, length, chr, count);
}

BOOLEAN tabs_setfill (
	_In_ HWND hwnd,
	_In_ INT tab_id,
	_In_ WCHAR chr,
	_In_ ULONG count
)
{
	PITEM_TAB_CONTEXT tab_context;
	PR_STRING string;
	PR_STRING text;
	BOOLEAN is_changed = FALSE;

	tab_context = listview_getcontext (hwnd, tab_id);

	if (!tab_context)
		return FALSE;

	text = tabs_getfilltext (hwnd, tab_context, chr, count, s_tabs_is_twoline);

	string = r_tab_getitemtext (hwnd, IDC_TAB, tab_id);

	if (!string || !r_str_isequal (&string->sr, &text->sr, FALSE))
	{
		r_tab_setitem (hwnd, IDC_TAB, tab_id, text->buffer, I_DEFAULT, I_DEFAULT);

		is_changed = TRUE;
	}

	if (string)
		r_obj_dereference (string);

	r_obj_dereference (text);

	return is_changed;
}

// The MSAA proxy of the tab control names a tab by its caption with the widening characters. A
// property server (IAccPropServices, ANNO_CONTAINER on the tab control) answers for its children
// instead: the long name for a tab, an empty name and STATE_SYSTEM_INVISIBLE for a spacer. The proxy
// numbers the tabs 1..count in strip order, so child id - 1 is the item index. COM runs on the ui
// thread, and calls from other processes are delivered there.
static IAccPropServices *s_tabs_accprops = NULL;
static HWND s_tabs_acchwnd = NULL;

static HRESULT STDMETHODCALLTYPE tabs_accserver_queryinterface (
	_In_ IAccPropServer *This,
	_In_ REFIID riid,
	_Outptr_ void **ppv
)
{
	if (IsEqualIID (riid, &IID_IUnknown) || IsEqualIID (riid, &IID_IAccPropServer))
	{
		*ppv = This;

		return S_OK;
	}

	*ppv = NULL;

	return E_NOINTERFACE;
}

// a static object: no reference counting
static ULONG STDMETHODCALLTYPE tabs_accserver_addref (
	_In_ IAccPropServer *This
)
{
	UNREFERENCED_PARAMETER (This);

	return 2;
}

static ULONG STDMETHODCALLTYPE tabs_accserver_release (
	_In_ IAccPropServer *This
)
{
	UNREFERENCED_PARAMETER (This);

	return 1;
}

static HRESULT STDMETHODCALLTYPE tabs_accserver_getpropvalue (
	_In_ IAccPropServer *This,
	_In_reads_bytes_ (id_length) const BYTE *id_string,
	_In_ DWORD id_length,
	_In_ MSAAPROPID prop_id,
	_Out_ VARIANT *value,
	_Out_ BOOL *has_prop
)
{
	LPCWSTR text;
	HWND htab;
	DWORD object_id;
	DWORD child_id;
	INT count;

	UNREFERENCED_PARAMETER (This);

	VariantInit (value);

	*has_prop = FALSE;

	if (!s_tabs_accprops || FAILED (IAccPropServices_DecomposeHwndIdentityString (s_tabs_accprops, id_string, id_length, &htab, &object_id, &child_id)))
		return S_OK;

	if (htab != s_tabs_acchwnd || object_id != (DWORD)OBJID_CLIENT || child_id == CHILDID_SELF)
		return S_OK;

	count = (INT)SendMessageW (htab, TCM_GETITEMCOUNT, 0, 0);

	if (child_id > (DWORD)count)
		return S_OK;

	text = tabs_getlongtext (htab, (INT)child_id - 1);

	if (IsEqualGUID (&prop_id, &PROPID_ACC_NAME))
	{
		value->bstrVal = SysAllocString (text ? text : L"");

		if (!value->bstrVal)
			return E_OUTOFMEMORY;

		value->vt = VT_BSTR;

		*has_prop = TRUE;
	}
	else if (IsEqualGUID (&prop_id, &PROPID_ACC_STATE) && !text)
	{
		value->vt = VT_I4;
		value->lVal = STATE_SYSTEM_INVISIBLE;

		*has_prop = TRUE;
	}

	return S_OK;
}

static IAccPropServerVtbl s_tabs_accserver_vtbl = {
	&tabs_accserver_queryinterface,
	&tabs_accserver_addref,
	&tabs_accserver_release,
	&tabs_accserver_getpropvalue,
};

static IAccPropServer s_tabs_accserver = {&s_tabs_accserver_vtbl};

VOID tabs_accinit (
	_In_ HWND hwnd
)
{
	MSAAPROPID props[] = {PROPID_ACC_NAME, PROPID_ACC_STATE};
	HWND htab;
	HRESULT status;

	htab = GetDlgItem (hwnd, IDC_TAB);

	if (!htab || s_tabs_accprops)
		return;

	status = CoCreateInstance (&CLSID_AccPropServices, NULL, CLSCTX_INPROC_SERVER, &IID_IAccPropServices, (PVOID*)&s_tabs_accprops);

	if (FAILED (status))
	{
		s_tabs_accprops = NULL;

		return;
	}

	status = IAccPropServices_SetHwndPropServer (s_tabs_accprops, htab, (DWORD)OBJID_CLIENT, CHILDID_SELF, props, RTL_NUMBER_OF (props), &s_tabs_accserver, ANNO_CONTAINER);

	if (FAILED (status))
	{
		IAccPropServices_Release (s_tabs_accprops);

		s_tabs_accprops = NULL;

		return;
	}

	s_tabs_acchwnd = htab;
}

// the server off before the tab control goes away (WM_DESTROY of the main window)
VOID tabs_accuninit (
	_In_ HWND hwnd
)
{
	MSAAPROPID props[] = {PROPID_ACC_NAME, PROPID_ACC_STATE};

	UNREFERENCED_PARAMETER (hwnd);

	if (!s_tabs_accprops)
		return;

	if (s_tabs_acchwnd)
		IAccPropServices_ClearHwndProps (s_tabs_accprops, s_tabs_acchwnd, (DWORD)OBJID_CLIENT, CHILDID_SELF, props, RTL_NUMBER_OF (props));

	IAccPropServices_Release (s_tabs_accprops);

	s_tabs_accprops = NULL;
	s_tabs_acchwnd = NULL;
}

BOOLEAN tabs_getlastgrouprect (
	_In_ HWND hwnd,
	_Out_ PRECT rect
)
{
	RECT last_rect;
	HWND htab;
	LONG inset_x;
	INT first;
	INT last;

	SetRectEmpty (rect);

	htab = GetDlgItem (hwnd, IDC_TAB);

	if (!htab || s_tabs_is_side)
		return FALSE;

	last = r_tab_getitemcount (hwnd, IDC_TAB) - 1;

	while (last >= 0 && tabs_isspacer (hwnd, last))
		last -= 1;

	if (last < 0)
		return FALSE;

	first = last;

	while (first > 0 && !tabs_isspacer (hwnd, first - 1))
		first -= 1;

	if (!r_tab_getrect (hwnd, IDC_TAB, first, rect) || !r_tab_getrect (hwnd, IDC_TAB, last, &last_rect))
		return FALSE;

	// the faces keep half the tab gap from the edge of their tab (theme_drawtabstrip)
	inset_x = r_dc_getdpi (R_TABSTYLE_TABGAP, r_dc_getwindowdpi (hwnd)) / 2;

	rect->left += inset_x;
	rect->right = last_rect.right - inset_x;

	MapWindowPoints (htab, hwnd, (LPPOINT)rect, 2);

	return TRUE;
}

static LONG tabs_getgroupheaderheight (
	_In_ HWND hlistview
)
{
	LVGROUP lvg;
	RECT header_rect;
	RECT group_rect;
	INT count;

	if (!SendMessageW (hlistview, LVM_ISGROUPVIEWENABLED, 0, 0))
		return 0;

	count = (INT)SendMessageW (hlistview, LVM_GETGROUPCOUNT, 0, 0);

	for (INT i = 0; i < count; i++)
	{
		RtlZeroMemory (&lvg, sizeof (lvg));

		lvg.cbSize = sizeof (lvg);
		lvg.mask = LVGF_GROUPID | LVGF_STATE;
		lvg.stateMask = LVGS_HIDDEN;

		if (!SendMessageW (hlistview, LVM_GETGROUPINFOBYINDEX, (WPARAM)i, (LPARAM)&lvg) || (lvg.state & LVGS_HIDDEN))
			continue;

		header_rect.top = LVGGR_HEADER;
		group_rect.top = LVGGR_GROUP;

		if (!SendMessageW (hlistview, LVM_GETGROUPRECT, (WPARAM)lvg.iGroupId, (LPARAM)&header_rect) || !SendMessageW (hlistview, LVM_GETGROUPRECT, (WPARAM)lvg.iGroupId, (LPARAM)&group_rect))
			continue;

		if (header_rect.bottom > header_rect.top && group_rect.bottom > group_rect.top)
			return header_rect.bottom - header_rect.top;
	}

	return 0;
}

// the measures of a list for tabs_getminlistheight, each the larger of the one given and the
// list's own: a row (0 without one), a row as the list estimates it also while it is empty, a
// group header, the column headers and the frame
static VOID tabs_measurelist (
	_In_ HWND hlistview,
	_Inout_ PLONG row_height,
	_Inout_ PLONG estimated_height,
	_Inout_ PLONG group_height,
	_Inout_ PLONG header_height,
	_Inout_ PLONG frame_height
)
{
	RECT client_rect;
	RECT rect;
	HWND hheader;
	LONG height;

	rect.left = LVIR_BOUNDS;

	if (SendMessageW (hlistview, LVM_GETITEMRECT, 0, (LPARAM)&rect))
	{
		*row_height = max (*row_height, rect.bottom - rect.top);
	}
	else
	{
		// the view of five rows less the one of a single row; -1: the current size of the list
		height = (LONG)HIWORD (SendMessageW (hlistview, LVM_APPROXIMATEVIEWRECT, 5, MAKELPARAM (-1, -1)));
		height -= (LONG)HIWORD (SendMessageW (hlistview, LVM_APPROXIMATEVIEWRECT, 1, MAKELPARAM (-1, -1)));

		*estimated_height = max (*estimated_height, height / 4);
	}

	*group_height = max (*group_height, tabs_getgroupheaderheight (hlistview));

	hheader = (HWND)SendMessageW (hlistview, LVM_GETHEADER, 0, 0);

	if (hheader && GetWindowRect (hheader, &rect))
		*header_height = max (*header_height, rect.bottom - rect.top);

	// the border only: a horizontal scroll bar shown now is added for every list
	if (GetWindowRect (hlistview, &rect) && GetClientRect (hlistview, &client_rect))
	{
		height = (rect.bottom - rect.top) - client_rect.bottom;

		if (GetWindowLongPtrW (hlistview, GWL_STYLE) & WS_HSCROLL)
			height -= r_dc_getsystemmetrics (SM_CYHSCROLL, r_dc_getwindowdpi (hlistview));

		*frame_height = max (*frame_height, height);
	}
}

// The height of a list with its frame that shows its column headers and two group headers with a
// row each above a horizontal scroll bar, by the largest of the lists of the tabs. Without a row
// in any list, the rows are estimated; 0 while no list can tell.
LONG tabs_getminlistheight (
	_In_ HWND hwnd
)
{
	PITEM_TAB_CONTEXT tab_context;
	HWND hlistview;
	HWND htab;
	LONG header_height = 0;
	LONG group_height = 0;
	LONG row_height = 0;
	LONG estimated_height = 0;
	LONG frame_height = 0;
	INT count;

	htab = GetDlgItem (hwnd, IDC_TAB);
	count = r_tab_getitemcount (hwnd, IDC_TAB);

	if (!htab || count <= 0)
		return 0;

	for (INT i = 0; i < count; i++)
	{
		tab_context = tabs_getitemcontext (htab, i);

		if (!tab_context)
			continue;

		hlistview = GetDlgItem (hwnd, tab_context->listview_id);

		if (hlistview)
			tabs_measurelist (hlistview, &row_height, &estimated_height, &group_height, &header_height, &frame_height);

		// the tab "Custom" names only one of its two lists
		if (userrules_islistview (tab_context->listview_id))
		{
			hlistview = GetDlgItem (hwnd, userrules_getotherlist (tab_context->listview_id));

			if (hlistview)
				tabs_measurelist (hlistview, &row_height, &estimated_height, &group_height, &header_height, &frame_height);
		}
	}

	if (!row_height)
		row_height = estimated_height;

	if (row_height <= 0)
		return 0;

	if (!group_height)
		group_height = row_height;

	return frame_height + header_height + 2 * (group_height + row_height) + r_dc_getsystemmetrics (SM_CYHSCROLL, r_dc_getwindowdpi (hwnd));
}

// The least height of the window: the bars, the tab strip and the status bar around the page,
// which holds one list of tabs_getminlistheight or, in the view "Separate", two of them with their
// title rows and the bar (userrules_getminpageheight). 0 while no list can tell the height of a
// row; capped to the work area.
LONG tabs_getminwindowheight (
	_In_ HWND hwnd
)
{
	MONITORINFO monitor_info = {0};
	RECT window_rect;
	RECT page_rect;
	HMONITOR hmonitor;
	HWND htab;
	LONG list_height;
	LONG height;

	htab = GetDlgItem (hwnd, IDC_TAB);

	if (!htab || r_tab_getitemcount (hwnd, IDC_TAB) <= 0 || !GetWindowRect (hwnd, &window_rect) || !GetClientRect (htab, &page_rect))
		return 0;

	list_height = tabs_getminlistheight (hwnd);

	if (!list_height)
		return 0;

	SendMessageW (htab, TCM_ADJUSTRECT, FALSE, (LPARAM)&page_rect);

	height = (window_rect.bottom - window_rect.top) - (page_rect.bottom - page_rect.top);
	height += userrules_getminpageheight (hwnd, list_height);

	hmonitor = MonitorFromWindow (hwnd, MONITOR_DEFAULTTONEAREST);
	monitor_info.cbSize = sizeof (monitor_info);

	if (hmonitor && GetMonitorInfoW (hmonitor, &monitor_info))
		height = min (height, monitor_info.rcWork.bottom - monitor_info.rcWork.top);

	return height;
}

VOID tabs_fitwindow (
	_In_ HWND hwnd
)
{
	MONITORINFO monitor_info = {0};
	RECT window_rect;
	HMONITOR hmonitor;
	LONG min_height;
	LONG min_width;
	LONG height;
	LONG width;

	if (IsIconic (hwnd) || IsZoomed (hwnd) || !GetWindowRect (hwnd, &window_rect))
		return;

	width = window_rect.right - window_rect.left;
	height = window_rect.bottom - window_rect.top;

	min_width = max (tabs_getminwindowwidth (hwnd), width);
	min_height = max (tabs_getminwindowheight (hwnd), height);

	if (min_width == width && min_height == height)
		return;

	hmonitor = MonitorFromWindow (hwnd, MONITOR_DEFAULTTONEAREST);
	monitor_info.cbSize = sizeof (monitor_info);

	if (hmonitor && GetMonitorInfoW (hmonitor, &monitor_info))
	{
		min_width = max (min (min_width, monitor_info.rcWork.right - monitor_info.rcWork.left), width);
		min_height = max (min (min_height, monitor_info.rcWork.bottom - monitor_info.rcWork.top), height);

		if (window_rect.left + min_width > monitor_info.rcWork.right)
			window_rect.left = max (monitor_info.rcWork.right - min_width, monitor_info.rcWork.left);

		if (window_rect.top + min_height > monitor_info.rcWork.bottom)
			window_rect.top = max (monitor_info.rcWork.bottom - min_height, monitor_info.rcWork.top);
	}

	if (min_width == width && min_height == height)
		return;

	SetWindowPos (hwnd, NULL, window_rect.left, window_rect.top, min_width, min_height, SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOOWNERZORDER);
}

static VOID tabs_relayout (
	_In_ HWND hwnd
)
{
	HWND htab;
	HFONT hfont;

	tabs_setpadding (hwnd, r_dc_getwindowdpi (hwnd));

	// the control measures its tabs again only on a font change, setting the same font will do
	htab = GetDlgItem (hwnd, IDC_TAB);

	if (htab)
	{
		hfont = (HFONT)SendMessageW (htab, WM_GETFONT, 0, 0);

		SendMessageW (htab, WM_SETFONT, (WPARAM)hfont, FALSE);
	}

	tabs_recompute (hwnd, FALSE);

	tabs_fitwindow (hwnd);

	r_wnd_sendmessage (hwnd, 0, WM_SIZE, 0, 0);

	if (htab)
		InvalidateRect (htab, NULL, TRUE);

	if (config.htoolbar)
		InvalidateRect (config.htoolbar, NULL, TRUE);
}

VOID tabs_setstyle (
	_In_ HWND hwnd,
	_In_ INT style
)
{
	tabs_getstyle (); // the saved one is read (once) before it is replaced

	s_tabs_style = style;

	r_config_setstring (CFG_TAB_STYLE, tabs_getstylename (style), NULL);

	tabs_checkstylemenu (GetMenu (hwnd), style);

	tabs_relayout (hwnd);
}

VOID tabs_setindicator (
	_In_ HWND hwnd,
	_In_ BOOLEAN is_bar
)
{
	tabs_getstyle (); // the saved one is read (once) before it is replaced

	s_tabs_is_bar = is_bar;

	r_config_setstring (CFG_TAB_INDICATOR, is_bar ? L"bar" : L"fill", NULL);

	tabs_checkindicatormenu (GetMenu (hwnd), is_bar);

	tabs_relayout (hwnd);
}

VOID tabs_seticons (
	_In_ HWND hwnd,
	_In_ BOOLEAN is_icons
)
{
	tabs_getstyle (); // the saved one is read (once) before it is replaced

	if (!is_icons && !s_tabs_is_titles)
		return;

	s_tabs_is_icons = is_icons;

	r_config_setboolean (CFG_TAB_ICONS, is_icons, NULL);

	tabs_checkviewmenu (GetMenu (hwnd));

	tabs_relayout (hwnd);
}

// multiline, so the control never shows its scroll arrows over the sidebar; the sandbox reads the
// place from the property "BwallTabSide"
VOID tabs_applyposition (
	_In_ HWND hwnd
)
{
	HWND htab;

	htab = GetDlgItem (hwnd, IDC_TAB);

	if (!htab)
		return;

	r_wnd_setstyle (htab, TCS_MULTILINE, s_tabs_is_side ? TCS_MULTILINE : 0, GWL_STYLE);

	SetPropW (htab, L"BwallTabSide", (HANDLE)(ULONG_PTR)s_tabs_is_side);
}

VOID tabs_setposition (
	_In_ HWND hwnd,
	_In_ BOOLEAN is_side
)
{
	HWND htip;

	tabs_getstyle (); // the saved one is read (once) before it is replaced

	s_tabs_is_side = is_side;

	r_config_setstring (CFG_TAB_POSITION, is_side ? L"side" : L"top", NULL);

	tabs_checkviewmenu (GetMenu (hwnd));

	// a tooltip of the old place would stay where it was
	htip = (HWND)r_wnd_sendmessage (hwnd, IDC_TAB, TCM_GETTOOLTIPS, 0, 0);

	if (htip)
		SendMessageW (htip, TTM_POP, 0, 0);

	tabs_applyposition (hwnd);

	tabs_relayout (hwnd);
}

VOID tabs_settitles (
	_In_ HWND hwnd,
	_In_ BOOLEAN is_titles
)
{
	tabs_getstyle (); // the saved one is read (once) before it is replaced

	if (!is_titles && !s_tabs_is_icons)
		return;

	s_tabs_is_titles = is_titles;

	r_config_setboolean (CFG_TAB_TITLES, is_titles, NULL);

	tabs_checkviewmenu (GetMenu (hwnd));

	tabs_relayout (hwnd);
}

VOID tabs_setaccent (
	_In_ HWND hwnd,
	_In_ BOOLEAN is_accent
)
{
	HWND htab;

	tabs_getstyle (); // the saved one is read (once) before it is replaced

	s_tabs_is_accent = is_accent;

	r_config_setboolean (CFG_TAB_USE_ACCENT, is_accent, NULL);

	r_menu_checkitem (GetMenu (hwnd), IDM_TABUSEACCENT_CHK, 0, MF_BYCOMMAND, is_accent);

	htab = GetDlgItem (hwnd, IDC_TAB);

	theme_settabstyle (htab, s_tabs_is_twoline, &tabs_geticon, &tabs_gettext);

	if (htab)
		InvalidateRect (htab, NULL, TRUE);
}

static INT s_groups_style = R_GROUPSTYLE_CARD;
BOOLEAN groups_is_styleread = FALSE;

static LPCWSTR tabs_groups_getstylename (
	_In_ INT style
)
{
	if (style == R_GROUPSTYLE_LINE)
		return L"line";

	return L"card";
}

INT tabs_groups_getstyle ()
{
	PR_STRING string;

	if (!groups_is_styleread)
	{
		s_groups_style = R_GROUPSTYLE_CARD;

		string = r_config_getstring (CFG_OPTIONS_GROUP_STYLE, L"card", NULL);

		if (string)
		{
			if (r_str_isequal2 (&string->sr, L"line", TRUE))
				s_groups_style = R_GROUPSTYLE_LINE;

			r_obj_dereference (string);
		}

		groups_is_styleread = TRUE;
	}

	return s_groups_style;
}

VOID tabs_groups_checkstylemenu (
	_In_opt_ HMENU hmenu,
	_In_ INT style
)
{
	tabs_checkmenuradio (hmenu, STYLE_GROUPS_FIRST, STYLE_GROUPS_LAST, (style == R_GROUPSTYLE_LINE) ? IDM_GROUPSTYLE_LINE : IDM_GROUPSTYLE_CARD);
}

VOID tabs_groups_setstyle (
	_In_ HWND hwnd,
	_In_ INT style
)
{
	HWND hoptions;
	HWND hpage;

	tabs_groups_getstyle (); // the saved one is read (once) before it is replaced

	s_groups_style = style;

	r_config_setstring (CFG_OPTIONS_GROUP_STYLE, tabs_groups_getstylename (style), NULL);

	tabs_groups_checkstylemenu (GetMenu (hwnd), style);

	hoptions = options_frame_getwindow ();

	if (hoptions)
	{
		for (hpage = GetWindow (hoptions, GW_CHILD); hpage; hpage = GetWindow (hpage, GW_HWNDNEXT))
			options_security_placeintro (hpage);

		RedrawWindow (hoptions, NULL, NULL, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN);
	}
}

static POINT s_tabs_hotpoint = {LONG_MIN, LONG_MIN}; // ui thread only
static BOOLEAN s_tabs_is_tracking = FALSE;

// INT_ERROR for a spacer or no tab
static INT tabs_getlistviewid (
	_In_ HWND htab,
	_In_ INT tab_id
)
{
	PITEM_TAB_CONTEXT tab_context;
	TCITEMW tci = {0};

	if (tab_id == INT_ERROR)
		return INT_ERROR;

	tci.mask = TCIF_PARAM;

	if (!SendMessageW (htab, TCM_GETITEMW, (WPARAM)tab_id, (LPARAM)&tci) || !tci.lParam)
		return INT_ERROR;

	tab_context = (PITEM_TAB_CONTEXT)tci.lParam;

	return tab_context->listview_id;
}

static VOID tabs_sideselect (
	_In_ HWND htab,
	_In_ INT tab_id
)
{
	NMHDR hdr = {0};
	HWND hparent;

	if (tab_id == (INT)SendMessageW (htab, TCM_GETCURSEL, 0, 0))
		return;

	hparent = GetParent (htab);

	hdr.hwndFrom = htab;
	hdr.idFrom = (UINT_PTR)GetDlgCtrlID (htab);
	hdr.code = TCN_SELCHANGING;

	if (SendMessageW (hparent, WM_NOTIFY, hdr.idFrom, (LPARAM)&hdr))
		return;

	SendMessageW (htab, TCM_SETCURSEL, (WPARAM)tab_id, 0);

	hdr.code = TCN_SELCHANGE;

	SendMessageW (hparent, WM_NOTIFY, hdr.idFrom, (LPARAM)&hdr);

	InvalidateRect (htab, NULL, FALSE);
}

// the control puts the tools of its tooltip on its own layout, not the one shown, whenever it lays
// the tabs out
static VOID tabs_sidetiprects (
	_In_ HWND htab
)
{
	TTTOOLINFOW ti;
	RECT rect;
	HWND htip;
	INT count;

	htip = (HWND)SendMessageW (htab, TCM_GETTOOLTIPS, 0, 0);

	if (!htip)
		return;

	count = (INT)SendMessageW (htab, TCM_GETITEMCOUNT, 0, 0);

	for (INT i = 0; i < count; i++)
	{
		RtlZeroMemory (&ti, sizeof (ti));

		ti.cbSize = sizeof (ti);
		ti.hwnd = htab;
		ti.uId = (UINT_PTR)i;

		if (!theme_gettabsiderect (htab, i, &rect))
			SetRectEmpty (&rect);

		ti.rect = rect;

		SendMessageW (htip, TTM_NEWTOOLRECTW, 0, (LPARAM)&ti);
	}
}

static BOOLEAN tabs_sideproc (
	_In_ HWND hwnd,
	_In_ UINT msg,
	_In_ WPARAM wparam,
	_In_ LPARAM lparam,
	_Out_ LRESULT *result
)
{
	*result = 0;

	switch (msg)
	{
		case TCM_HITTEST:
		{
			LPTCHITTESTINFO hti;
			INT tab_id;

			hti = (LPTCHITTESTINFO)lparam;

			if (!hti)
				return FALSE;

			tab_id = theme_hittabside (hwnd, hti->pt);

			hti->flags = (tab_id != -1) ? TCHT_ONITEM : TCHT_NOWHERE;

			*result = tab_id;

			return TRUE;
		}

		case TCM_GETITEMRECT:
		{
			if (!lparam)
				return FALSE;

			*result = theme_gettabsiderect (hwnd, (INT)wparam, (LPRECT)lparam);

			return TRUE;
		}

		case TCM_ADJUSTRECT:
		{
			LPRECT rect;
			RECT default_rect;
			LONG margin_x;
			LONG margin_y;

			rect = (LPRECT)lparam;

			if (!rect || wparam)
				return FALSE;

			default_rect = *rect;

			DefSubclassProc (hwnd, msg, wparam, (LPARAM)&default_rect);

			margin_x = max (rect->right - default_rect.right, 0);
			margin_y = max (rect->bottom - default_rect.bottom, 0);

			rect->left += theme_gettabsidewidth (hwnd);
			rect->top += margin_y;
			rect->right -= margin_x;
			rect->bottom -= margin_y;

			return TRUE;
		}

		case WM_NCHITTEST:
		{
			POINT point;

			point.x = GET_X_LPARAM (lparam);
			point.y = GET_Y_LPARAM (lparam);

			ScreenToClient (hwnd, &point);

			*result = (point.x >= 0 && point.x < theme_gettabsidewidth (hwnd)) ? HTCLIENT : HTTRANSPARENT;

			return TRUE;
		}

		case WM_LBUTTONDOWN:
		case WM_LBUTTONDBLCLK:
		{
			POINT point;
			INT tab_id;

			point.x = GET_X_LPARAM (lparam);
			point.y = GET_Y_LPARAM (lparam);

			tab_id = theme_hittabside (hwnd, point);

			if (tab_id != -1 && !tabs_isspacer (GetParent (hwnd), tab_id))
				tabs_sideselect (hwnd, tab_id);

			return TRUE;
		}

		case WM_KEYDOWN:
		{
			if (wparam == VK_UP || wparam == VK_DOWN)
			{
				*result = DefSubclassProc (hwnd, msg, (wparam == VK_UP) ? VK_LEFT : VK_RIGHT, lparam);

				return TRUE;
			}

			break;
		}

		case WM_MOUSEMOVE:
		{
			tabs_sidetiprects (hwnd);
			break;
		}
	}

	return FALSE;
}

static LRESULT CALLBACK tabs_subclassproc (
	_In_ HWND hwnd,
	_In_ UINT msg,
	_In_ WPARAM wparam,
	_In_ LPARAM lparam,
	_In_ UINT_PTR subclass_id,
	_In_ DWORD_PTR ref_data
)
{
	UNREFERENCED_PARAMETER (ref_data);

	if (theme_istabside (hwnd))
	{
		LRESULT side_result;

		if (tabs_sideproc (hwnd, msg, wparam, lparam, &side_result))
			return side_result;
	}

	switch (msg)
	{
		case WM_SETFONT:
		{
			LRESULT result;

			// posted, so it runs after the control has laid the tabs out for the new font (also the one the
			// dialog manager hands out for a new dpi)
			result = DefSubclassProc (hwnd, msg, wparam, lparam);

			PostMessageW (GetParent (hwnd), WM_TABS_RECOMPUTE, 0, 0);

			return result;
		}

		// the control lets a point of the strip beside the tabs through to the main window
		// (HTTRANSPARENT); the strip keeps it, so a right click behind the last group gets the
		// menu of the strip as one between two groups does (WM_RBUTTONUP)
		case WM_NCHITTEST:
		{
			LRESULT result;
			RECT rect;
			POINT point;

			result = DefSubclassProc (hwnd, msg, wparam, lparam);

			if (result != HTTRANSPARENT)
				return result;

			point.x = GET_X_LPARAM (lparam);
			point.y = GET_Y_LPARAM (lparam);

			ScreenToClient (hwnd, &point);

			if (SendMessageW (hwnd, TCM_GETITEMRECT, 0, (LPARAM)&rect) && point.y >= 0 && point.y < rect.bottom)
				return HTCLIENT;

			return result;
		}

		case WM_LBUTTONDOWN:
		case WM_LBUTTONDBLCLK:
		case WM_RBUTTONDOWN:
		{
			TCHITTESTINFO hti = {0};
			INT tab_id;

			hti.pt.x = GET_X_LPARAM (lparam);
			hti.pt.y = GET_Y_LPARAM (lparam);

			tab_id = (INT)SendMessageW (hwnd, TCM_HITTEST, 0, (LPARAM)&hti);

			if (tab_id != INT_ERROR)
			{
				TCITEMW tci = {0};

				tci.mask = TCIF_PARAM;

				if (SendMessageW (hwnd, TCM_GETITEMW, (WPARAM)tab_id, (LPARAM)&tci) && !tci.lParam)
					return 0;

				if (theme_istabheadingpoint (hwnd, tab_id, hti.pt.y))
					return 0;
			}

			break;
		}

		case WM_RBUTTONUP:
		{
			TCHITTESTINFO hti = {0};
			POINT point;
			INT listview_id;
			INT tab_id;

			hti.pt.x = GET_X_LPARAM (lparam);
			hti.pt.y = GET_Y_LPARAM (lparam);

			tab_id = (INT)SendMessageW (hwnd, TCM_HITTEST, 0, (LPARAM)&hti);

			point = hti.pt;

			ClientToScreen (hwnd, &point);

			listview_id = (tab_id != INT_ERROR && !theme_istabheadingpoint (hwnd, tab_id, hti.pt.y)) ? tabs_getlistviewid (hwnd, tab_id) : 0;

			if (listview_id <= 0)
			{
				menus_tabsmenu (GetParent (hwnd), hwnd, &point);

				return 0;
			}

			if (!menus_tabcontextmenu (GetParent (hwnd), hwnd, listview_id, &point))
				break;

			return 0;
		}

		case WM_CONTEXTMENU:
		{
			POINT point;
			RECT rect;
			INT tab_id;

			if (lparam != -1)
				break;

			tab_id = (INT)SendMessageW (hwnd, TCM_GETCURSEL, 0, 0);

			if (tab_id == INT_ERROR || !SendMessageW (hwnd, TCM_GETITEMRECT, (WPARAM)tab_id, (LPARAM)&rect))
				return 0;

			point.x = rect.left;
			point.y = rect.bottom;

			ClientToScreen (hwnd, &point);

			menus_tabcontextmenu (GetParent (hwnd), hwnd, tabs_getlistviewid (hwnd, tab_id), &point);

			return 0;
		}

		case WM_MOUSEMOVE:
		{
			TRACKMOUSEEVENT tme = {0};
			TCHITTESTINFO hti = {0};
			HWND htip;
			INT tab_id;

			hti.pt.x = GET_X_LPARAM (lparam);
			hti.pt.y = GET_Y_LPARAM (lparam);

			tab_id = (INT)SendMessageW (hwnd, TCM_HITTEST, 0, (LPARAM)&hti);

			if (tab_id != INT_ERROR && theme_istabheadingpoint (hwnd, tab_id, hti.pt.y))
			{
				htip = (HWND)SendMessageW (hwnd, TCM_GETTOOLTIPS, 0, 0);

				if (htip)
					SendMessageW (htip, TTM_POP, 0, 0);
			}

			if (!s_tabs_is_tracking)
			{
				tme.cbSize = sizeof (tme);
				tme.dwFlags = TME_LEAVE;
				tme.hwndTrack = hwnd;

				TrackMouseEvent (&tme);

				s_tabs_is_tracking = TRUE;
			}

			s_tabs_hotpoint.x = GET_X_LPARAM (lparam);
			s_tabs_hotpoint.y = GET_Y_LPARAM (lparam);

			InvalidateRect (hwnd, NULL, FALSE);

			break;
		}

		case WM_MOUSELEAVE:
		{
			s_tabs_hotpoint.x = LONG_MIN;
			s_tabs_hotpoint.y = LONG_MIN;

			s_tabs_is_tracking = FALSE;

			InvalidateRect (hwnd, NULL, FALSE);

			break;
		}

		case WM_ERASEBKGND:
		{
			return TRUE;
		}

		case WM_PAINT:
		{
			PAINTSTRUCT ps;
			RECT client_rect;
			RECT page_rect;
			R_DC_BUFFER buffer;
			HDC buffer_dc;
			HDC hdc;

			hdc = BeginPaint (hwnd, &ps);

			if (!hdc)
				return 0;

			if (GetClientRect (hwnd, &client_rect))
			{
				page_rect = client_rect;

				SendMessageW (hwnd, TCM_ADJUSTRECT, FALSE, (LPARAM)&page_rect);

				ExcludeClipRect (hdc, page_rect.left, page_rect.top, page_rect.right, page_rect.bottom);

				buffer_dc = r_dc_beginbuffer (&buffer, hdc, &client_rect);

				if (buffer_dc)
				{
					if (theme_istabside (hwnd))
					{
						theme_drawtabside (hwnd, buffer_dc, &client_rect, &s_tabs_hotpoint, r_theme_isenabled ());
					}
					else
					{
						theme_drawtabstrip (hwnd, buffer_dc, &client_rect, &s_tabs_hotpoint, r_theme_isenabled ());
					}

					r_dc_endbuffer (&buffer);
				}
			}

			EndPaint (hwnd, &ps);

			return 0;
		}

		case WM_NCDESTROY:
		{
			RemoveWindowSubclass (hwnd, &tabs_subclassproc, subclass_id);
			break;
		}
	}

	return DefSubclassProc (hwnd, msg, wparam, lparam);
}

VOID tabs_init (
	_In_ HWND hwnd,
	_In_ LONG dpi_value
)
{
	PITEM_TAB_CONTEXT tab_context;
	RECT rect = {0};
	LONG rebar_height, statusbar_height;
	LONG_PTR style;
	HWND hlistview;

	statusbar_height = r_status_getheight (hwnd, IDC_STATUSBAR);
	rebar_height = r_rebar_getheight (hwnd, IDC_REBAR);

	if (!GetClientRect (hwnd, &rect))
		return;

	SetWindowPos (config.hrebar, NULL, 0, 0, rect.right, rebar_height, SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOOWNERZORDER);
	SetWindowPos (GetDlgItem (hwnd, IDC_TAB), NULL, 0, rebar_height, rect.right, rect.bottom - rebar_height - statusbar_height, SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOOWNERZORDER);

	listview_loadfont (dpi_value);

	style = LVS_EX_DOUBLEBUFFER | LVS_EX_FULLROWSELECT | LVS_EX_INFOTIP | LVS_EX_LABELTIP | LVS_EX_HEADERINALLVIEWS | LVS_EX_HEADERDRAGDROP;

	tabs_setpadding (hwnd, dpi_value);

	tabs_applyposition (hwnd);

	SetWindowSubclass (GetDlgItem (hwnd, IDC_TAB), &tabs_subclassproc, 1, 0);

	tabs_addwindowtabs (hwnd);

	tabs_accinit (hwnd);

	for (INT i = 0; i < r_tab_getitemcount (hwnd, IDC_TAB); i++)
	{
		tab_context = listview_getcontext (hwnd, i);

		if (!tab_context)
			continue;

		hlistview = GetDlgItem (hwnd, tab_context->listview_id);

		if (!hlistview)
			continue;

		r_tab_adjustchild (hwnd, IDC_TAB, hlistview);

		if (tab_context->listview_id >= IDC_APPS_PROGRAM && tab_context->listview_id <= IDC_RULES_CUSTOM)
		{
			r_listview_setstyle (hwnd, tab_context->listview_id, style | LVS_EX_CHECKBOXES, TRUE);

			if (tab_context->listview_id >= IDC_APPS_PROGRAM && tab_context->listview_id <= IDC_APPS_UWP)
			{
				r_listview_addcolumn (hwnd, tab_context->listview_id, LV_COLUMN_APPS_NAME, L"", -45, LVCFMT_LEFT);
				r_listview_addcolumn (hwnd, tab_context->listview_id, LV_COLUMN_APPS_TIMESTAMP, L"", -15, LVCFMT_LEFT);
				r_listview_addcolumn (hwnd, tab_context->listview_id, LV_COLUMN_APPS_LASTCONNECT, L"", -15, LVCFMT_LEFT);
				r_listview_addcolumn (hwnd, tab_context->listview_id, LV_COLUMN_APPS_COMMENT, L"", -25, LVCFMT_LEFT);

				if (tab_context->listview_id == IDC_APPS_PROGRAM)
				{
					r_listview_addcolumn (hwnd, tab_context->listview_id, LV_COLUMN_APPS_FOLDER, L"", -25, LVCFMT_LEFT);
				}
				else if (tab_context->listview_id == IDC_APPS_SERVICE)
				{
					r_listview_addcolumn (hwnd, tab_context->listview_id, LV_COLUMN_APPS_STARTTYPE, L"", -15, LVCFMT_LEFT);
				}

				// appended after every column whose index the saved settings already use (listview.h)
				r_listview_addcolumn (hwnd, tab_context->listview_id, listview_getplaceholdercolumn (tab_context->listview_id), L"", 0, LVCFMT_LEFT);
				r_listview_addcolumn (hwnd, tab_context->listview_id, listview_getlockdowncolumn (tab_context->listview_id), L"", -10, LVCFMT_CENTER);
			}
			else
			{
				// added in index order; listview_restorecolumns below applies the display order
				r_listview_addcolumn (hwnd, tab_context->listview_id, LV_COLUMN_RULES_NAME, L"", -50, LVCFMT_LEFT);
				r_listview_addcolumn (hwnd, tab_context->listview_id, LV_COLUMN_RULES_PROTOCOL, L"", -10, LVCFMT_LEFT);
				r_listview_addcolumn (hwnd, tab_context->listview_id, LV_COLUMN_RULES_DIRECTION, L"", -10, LVCFMT_LEFT);
				r_listview_addcolumn (hwnd, tab_context->listview_id, LV_COLUMN_RULES_APPS, L"", -20, LVCFMT_LEFT);
				r_listview_addcolumn (hwnd, tab_context->listview_id, LV_COLUMN_RULES_IPVERSION, L"", -10, LVCFMT_LEFT);
				r_listview_addcolumn (hwnd, tab_context->listview_id, LV_COLUMN_RULES_PLACEHOLDER, L"", 0, LVCFMT_LEFT);
				r_listview_addcolumn (hwnd, tab_context->listview_id, LV_COLUMN_RULES_REMOTE, L"", -20, (tab_context->listview_id == IDC_RULES_BLOCKLIST) ? LVCFMT_RIGHT : LVCFMT_LEFT);
				r_listview_addcolumn (hwnd, tab_context->listview_id, LV_COLUMN_RULES_LOCAL, L"", -15, LVCFMT_LEFT);

				// the publisher of the path rules that share the list (userrules.h)
				if (tab_context->listview_id == IDC_RULES_CUSTOM)
					r_listview_addcolumn (hwnd, tab_context->listview_id, LV_COLUMN_RULES_PUBLISHER, L"", -15, LVCFMT_LEFT);
			}

			r_listview_addgroup (hwnd, tab_context->listview_id, 0, L"", 0, LVGS_COLLAPSIBLE, LVGS_COLLAPSIBLE);
			r_listview_addgroup (hwnd, tab_context->listview_id, 1, L"", 0, LVGS_COLLAPSIBLE, LVGS_COLLAPSIBLE);
			r_listview_addgroup (hwnd, tab_context->listview_id, 2, L"", 0, LVGS_COLLAPSIBLE, LVGS_COLLAPSIBLE);
			r_listview_addgroup (hwnd, tab_context->listview_id, 3, L"", 0, LVGS_COLLAPSIBLE, LVGS_COLLAPSIBLE);
			r_listview_addgroup (hwnd, tab_context->listview_id, 4, L"", 0, LVGS_COLLAPSIBLE, LVGS_COLLAPSIBLE);
		}
		else if (tab_context->listview_id == IDC_NETWORK)
		{
			r_listview_setstyle (hwnd, tab_context->listview_id, style, TRUE);

			r_listview_addcolumn (hwnd, tab_context->listview_id, LV_COLUMN_NETWORK_NAME, L"", -20, LVCFMT_LEFT);
			r_listview_addcolumn (hwnd, tab_context->listview_id, LV_COLUMN_NETWORK_LOCALADDRESS, L"", -10, LVCFMT_LEFT);
			r_listview_addcolumn (hwnd, tab_context->listview_id, LV_COLUMN_NETWORK_LOCALHOST, L"", -10, LVCFMT_LEFT);
			r_listview_addcolumn (hwnd, tab_context->listview_id, LV_COLUMN_NETWORK_LOCALPORT, L"", -10, LVCFMT_RIGHT);
			r_listview_addcolumn (hwnd, tab_context->listview_id, LV_COLUMN_NETWORK_REMOTEADDRESS, L"", -10, LVCFMT_LEFT);
			r_listview_addcolumn (hwnd, tab_context->listview_id, LV_COLUMN_NETWORK_REMOTEHOST, L"", -10, LVCFMT_LEFT);
			r_listview_addcolumn (hwnd, tab_context->listview_id, LV_COLUMN_NETWORK_REMOTEPORT, L"", -10, LVCFMT_RIGHT);
			r_listview_addcolumn (hwnd, tab_context->listview_id, LV_COLUMN_NETWORK_PROTOCOL, L"", -10, LVCFMT_LEFT);
			r_listview_addcolumn (hwnd, tab_context->listview_id, LV_COLUMN_NETWORK_STATE, L"", -10, LVCFMT_LEFT);
			r_listview_addcolumn (hwnd, tab_context->listview_id, LV_COLUMN_NETWORK_DOWNLOADSPEED, L"", -10, LVCFMT_RIGHT);
			r_listview_addcolumn (hwnd, tab_context->listview_id, LV_COLUMN_NETWORK_UPLOADSPEED, L"", -10, LVCFMT_RIGHT);
			r_listview_addcolumn (hwnd, tab_context->listview_id, LV_COLUMN_NETWORK_PLACEHOLDER, L"", 0, LVCFMT_LEFT);

			r_listview_addgroup (hwnd, tab_context->listview_id, 0, L"", 0, LVGS_COLLAPSIBLE, LVGS_COLLAPSIBLE);
			r_listview_addgroup (hwnd, tab_context->listview_id, 1, L"", 0, LVGS_COLLAPSIBLE, LVGS_COLLAPSIBLE);
			r_listview_addgroup (hwnd, tab_context->listview_id, 2, L"", 0, LVGS_COLLAPSIBLE, LVGS_COLLAPSIBLE);

			// the collapsed state is set only here and by netmon_showhiddengroup, so a group the user opened
			// stays open
			r_listview_addgroup (hwnd, tab_context->listview_id, LV_NETWORK_HIDDENAPPS_GROUP_ID, L"", 0, LVGS_COLLAPSIBLE | LVGS_COLLAPSED, LVGS_COLLAPSIBLE | LVGS_COLLAPSED);
		}
		else if (tab_context->listview_id == IDC_APPS_TRUSTED)
		{
			// no checkboxes: being on this list is the flag, allowing stays on the app's own tab
			r_listview_setstyle (hwnd, tab_context->listview_id, style, TRUE);

			trusted_initlistview (hwnd);
		}
		else if (tab_context->listview_id == IDC_LOG)
		{
			r_listview_setstyle (hwnd, tab_context->listview_id, style, TRUE);

			r_listview_addcolumn (hwnd, tab_context->listview_id, LV_COLUMN_LOG_NAME, L"", -10, LVCFMT_LEFT);
			r_listview_addcolumn (hwnd, tab_context->listview_id, LV_COLUMN_LOG_TIMESTAMP, L"", -10, LVCFMT_LEFT);
			r_listview_addcolumn (hwnd, tab_context->listview_id, LV_COLUMN_LOG_LOCALADDRESS, L"", -10, LVCFMT_LEFT);
			r_listview_addcolumn (hwnd, tab_context->listview_id, LV_COLUMN_LOG_LOCALHOST, L"", -10, LVCFMT_LEFT);
			r_listview_addcolumn (hwnd, tab_context->listview_id, LV_COLUMN_LOG_LOCALPORT, L"", -10, LVCFMT_RIGHT);
			r_listview_addcolumn (hwnd, tab_context->listview_id, LV_COLUMN_LOG_REMOTEADDRESS, L"", -10, LVCFMT_LEFT);
			r_listview_addcolumn (hwnd, tab_context->listview_id, LV_COLUMN_LOG_REMOTEHOST, L"", -10, LVCFMT_LEFT);
			r_listview_addcolumn (hwnd, tab_context->listview_id, LV_COLUMN_LOG_REMOTEPORT, L"", -10, LVCFMT_RIGHT);
			r_listview_addcolumn (hwnd, tab_context->listview_id, LV_COLUMN_LOG_PROTOCOL, L"", -10, LVCFMT_LEFT);
			r_listview_addcolumn (hwnd, tab_context->listview_id, LV_COLUMN_LOG_DIRECTION, L"", -10, LVCFMT_LEFT);
			r_listview_addcolumn (hwnd, tab_context->listview_id, LV_COLUMN_LOG_FILTER, L"", -10, LVCFMT_LEFT);
			r_listview_addcolumn (hwnd, tab_context->listview_id, LV_COLUMN_LOG_PLACEHOLDER, L"", 0, LVCFMT_LEFT);

			r_listview_addgroup (hwnd, tab_context->listview_id, 0, L"", 0, LVGS_COLLAPSIBLE | LVGS_NOHEADER, LVGS_COLLAPSIBLE | LVGS_NOHEADER);
		}

		r_listview_addgroup (hwnd, tab_context->listview_id, LV_HIDDEN_GROUP_ID, L"", 0, LVGS_COLLAPSED | LVGS_HIDDEN | LVGS_NOHEADER, LVGS_COLLAPSED | LVGS_HIDDEN | LVGS_NOHEADER);

		listview_setfont (hwnd, tab_context->listview_id);

		// after all columns above are in their default state
		listview_restorecolumns (hwnd, tab_context->listview_id);

		BringWindowToTop (hlistview);
	}

	autoruleui_initlistview (hwnd, (ULONG)style);

	userrules_init (hwnd);
}

INT tabs_lastindex = 0; // the last real (non-spacer) tab, ui thread only

// the contexts of the tabs while they are out of the strip; otherwise the tab item owns the
// context. Ui thread only
static PITEM_TAB_CONTEXT s_tabs_hidden_context[TABS_HIDDEN_COUNT] = {0};

// INT_ERROR if it is not in the strip
INT tabs_findbylistview (
	_In_ HWND hwnd,
	_In_ INT listview_id
)
{
	PITEM_TAB_CONTEXT tab_context;

	for (INT i = 0; i < r_tab_getitemcount (hwnd, IDC_TAB); i++)
	{
		tab_context = listview_getcontext (hwnd, i);

		if (!tab_context)
			continue;

		// "Custom" names either of its two lists
		if (tab_context->listview_id == listview_id || (userrules_islistview (listview_id) && userrules_islistview (tab_context->listview_id)))
			return i;
	}

	return INT_ERROR;
}

BOOLEAN tabs_istrustedautohide ()
{
	return r_config_getboolean (CFG_TRUSTED_TAB_AUTO_HIDE, TRUE, NULL);
}

VOID tabs_updatetrusted (
	_In_ HWND hwnd
)
{
	static BOOLEAN had_trusted = FALSE;

	PITEM_TAB_CONTEXT tab_context;
	HWND htab;
	INT tab_id, current_id, apps_id, current_listview;
	BOOLEAN is_visible, has_trusted;

	htab = GetDlgItem (hwnd, IDC_TAB);

	if (!htab)
		return;

	if (GetWindowThreadProcessId (hwnd, NULL) != GetCurrentThreadId ())
	{
		PostMessageW (hwnd, WM_TRUSTED_UPDATETAB, 0, 0);
		return;
	}

	has_trusted = trusted_hasany ();

	if (had_trusted && !has_trusted)
		r_config_setboolean (CFG_TRUSTED_TAB_SHOWN, !tabs_istrustedautohide (), NULL);

	had_trusted = has_trusted;

	is_visible = (lockdown_getmode () == LOCKDOWN_RESTRICTED) || has_trusted || r_config_getboolean (CFG_TRUSTED_TAB_SHOWN, FALSE, NULL);

	tab_id = tabs_findbylistview (hwnd, IDC_APPS_TRUSTED);

	if (!(is_visible && tab_id == INT_ERROR && s_tabs_hidden_context[TABS_HIDDEN_TRUSTED]) && !(!is_visible && tab_id != INT_ERROR))
		return;

	SendMessageW (htab, WM_SETREDRAW, FALSE, 0);

	if (config.hrebar)
		SendMessageW (config.hrebar, WM_SETREDRAW, FALSE, 0);

	tab_context = listview_getcontext (hwnd, INT_ERROR);
	current_listview = tab_context ? tab_context->listview_id : 0;

	if (is_visible)
	{
		tab_id = tabs_findbylistview (hwnd, IDC_APPS_SERVICE);

		if (tab_id == INT_ERROR)
			tab_id = tabs_findbylistview (hwnd, IDC_APPS_UWP);

		tab_id = (tab_id == INT_ERROR) ? 0 : tab_id + 1;

		tab_context = s_tabs_hidden_context[TABS_HIDDEN_TRUSTED];

		r_tab_additem (hwnd, IDC_TAB, tab_id, r_locale_getstring (tab_context->short_id), 0, (LPARAM)tab_context);

		s_tabs_hidden_context[TABS_HIDDEN_TRUSTED] = NULL;

		r_tab_adjustchild (hwnd, IDC_TAB, GetDlgItem (hwnd, IDC_APPS_TRUSTED));
	}
	else
	{
		tab_context = listview_getcontext (hwnd, tab_id);

		if (current_listview == IDC_APPS_TRUSTED)
		{
			// selected through the tab control like a click, so list, toolbar and status bar follow
			apps_id = tabs_findbylistview (hwnd, IDC_APPS_PROGRAM);

			r_tab_selectitem (hwnd, IDC_TAB, (apps_id == INT_ERROR) ? 0 : apps_id);

			current_listview = IDC_APPS_PROGRAM;
		}

		SendMessageW (htab, TCM_DELETEITEM, (WPARAM)tab_id, 0);

		ShowWindow (GetDlgItem (hwnd, IDC_APPS_TRUSTED), SW_HIDE);

		s_tabs_hidden_context[TABS_HIDDEN_TRUSTED] = tab_context;
	}

	// the current tab is kept by its list, not by its index: the tabs behind the new or removed
	// one moved
	current_id = current_listview ? tabs_findbylistview (hwnd, current_listview) : INT_ERROR;

	if (current_id != INT_ERROR && current_id != r_tab_getcurrentitem (hwnd, IDC_TAB))
		SendMessageW (htab, TCM_SETCURSEL, (WPARAM)current_id, 0);

	tabs_lastindex = r_tab_getcurrentitem (hwnd, IDC_TAB);

	tabs_recompute (hwnd, TRUE);

	if (config.hrebar)
		SendMessageW (config.hrebar, WM_SETREDRAW, TRUE, 0);

	SendMessageW (htab, WM_SETREDRAW, TRUE, 0);

	if (config.hrebar)
		RedrawWindow (config.hrebar, NULL, NULL, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN);

	RedrawWindow (htab, NULL, NULL, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN);
}

PITEM_TAB_CONTEXT tabs_gethiddencontext (
	_In_ INT index
)
{
	if (index < 0 || index >= TABS_HIDDEN_COUNT)
		return NULL;

	return s_tabs_hidden_context[index];
}

BOOLEAN tabs_hasconnections (
	_In_ HWND hwnd
)
{
	return (tabs_findbylistview (hwnd, IDC_LOG) != INT_ERROR || tabs_findbylistview (hwnd, IDC_NETWORK) != INT_ERROR);
}

static INT tabs_getlastgroupstart (
	_In_ HWND hwnd
)
{
	INT count;

	count = r_tab_getitemcount (hwnd, IDC_TAB);

	for (INT i = count - 1; i >= 0; i--)
	{
		if (tabs_isspacer (hwnd, i))
			return i + 1;
	}

	return count;
}

VOID tabs_updateconnections (
	_In_ HWND hwnd
)
{
	static CONST INT listview_ids[] = {IDC_LOG, IDC_NETWORK};
	static CONST INT hidden_ids[] = {TABS_HIDDEN_LOG, TABS_HIDDEN_NETWORK};

	PITEM_TAB_CONTEXT tab_context;
	HWND htab;
	INT current_listview;
	INT current_id;
	INT tab_id;
	INT count;
	BOOLEAN is_visible[2];
	BOOLEAN is_changed = FALSE;

	htab = GetDlgItem (hwnd, IDC_TAB);

	if (!htab)
		return;

	if (GetWindowThreadProcessId (hwnd, NULL) != GetCurrentThreadId ())
	{
		PostMessageW (hwnd, WM_TRUSTED_UPDATETAB, 0, 0);
		return;
	}

	is_visible[0] = !r_config_getboolean (CFG_LOG_TAB_HIDDEN, FALSE, NULL);
	is_visible[1] = r_config_getboolean (CFG_NETWORK_MONITOR_ENABLED, TRUE, NULL);

	for (ULONG_PTR i = 0; i < RTL_NUMBER_OF (listview_ids); i++)
	{
		tab_id = tabs_findbylistview (hwnd, listview_ids[i]);

		// out of the strip and no context to put back: nothing to do for this tab
		if ((tab_id != INT_ERROR) != is_visible[i] && (tab_id != INT_ERROR || s_tabs_hidden_context[hidden_ids[i]]))
			is_changed = TRUE;
	}

	if (!is_changed)
		return;

	SendMessageW (htab, WM_SETREDRAW, FALSE, 0);

	if (config.hrebar)
		SendMessageW (config.hrebar, WM_SETREDRAW, FALSE, 0);

	tab_context = listview_getcontext (hwnd, INT_ERROR);
	current_listview = tab_context ? tab_context->listview_id : 0;

	for (ULONG_PTR i = 0; i < RTL_NUMBER_OF (listview_ids); i++)
	{
		if (is_visible[i])
			continue;

		tab_id = tabs_findbylistview (hwnd, listview_ids[i]);

		if (tab_id == INT_ERROR)
			continue;

		// selected through the tab control like a click, so list, toolbar and status bar follow; deleting
		// the hidden tab afterwards keeps the selection on the neighbor
		if (current_listview == listview_ids[i])
		{
			INT neighbour_id = is_visible[1 - i] ? tabs_findbylistview (hwnd, listview_ids[1 - i]) : INT_ERROR;

			r_tab_selectitem (hwnd, IDC_TAB, (neighbour_id == INT_ERROR) ? 0 : neighbour_id);

			tab_context = listview_getcontext (hwnd, INT_ERROR);
			current_listview = tab_context ? tab_context->listview_id : 0;
		}

		s_tabs_hidden_context[hidden_ids[i]] = listview_getcontext (hwnd, tab_id);

		SendMessageW (htab, TCM_DELETEITEM, (WPARAM)tab_id, 0);

		ShowWindow (GetDlgItem (hwnd, listview_ids[i]), SW_HIDE);
	}

	count = r_tab_getitemcount (hwnd, IDC_TAB);

	if (count > 0 && tabs_isspacer (hwnd, count - 1))
		SendMessageW (htab, TCM_DELETEITEM, (WPARAM)(count - 1), 0);

	for (ULONG_PTR i = 0; i < RTL_NUMBER_OF (listview_ids); i++)
	{
		tab_context = s_tabs_hidden_context[hidden_ids[i]];

		if (!is_visible[i] || !tab_context)
			continue;

		if (!tabs_hasconnections (hwnd))
			tabs_addwindowtabspacer (hwnd);

		tab_id = (listview_ids[i] == IDC_LOG) ? tabs_getlastgroupstart (hwnd) : r_tab_getitemcount (hwnd, IDC_TAB);

		r_tab_additem (hwnd, IDC_TAB, tab_id, r_locale_getstring (tab_context->short_id), 0, (LPARAM)tab_context);

		s_tabs_hidden_context[hidden_ids[i]] = NULL;

		r_tab_adjustchild (hwnd, IDC_TAB, GetDlgItem (hwnd, listview_ids[i]));
	}

	// the current tab is kept by its list, not by its index
	current_id = current_listview ? tabs_findbylistview (hwnd, current_listview) : INT_ERROR;

	if (current_id != INT_ERROR && current_id != r_tab_getcurrentitem (hwnd, IDC_TAB))
		SendMessageW (htab, TCM_SETCURSEL, (WPARAM)current_id, 0);

	tabs_lastindex = r_tab_getcurrentitem (hwnd, IDC_TAB);

	tabs_recompute (hwnd, TRUE);

	if (config.hrebar)
		SendMessageW (config.hrebar, WM_SETREDRAW, TRUE, 0);

	SendMessageW (htab, WM_SETREDRAW, TRUE, 0);

	if (config.hrebar)
		RedrawWindow (config.hrebar, NULL, NULL, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN);

	RedrawWindow (htab, NULL, NULL, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN);
}

VOID tabs_setnetworkshown (
	_In_ HWND hwnd,
	_In_ BOOLEAN is_shown
)
{
	HWND hoptions;
	HWND hpage;

	r_config_setboolean (CFG_NETWORK_MONITOR_ENABLED, is_shown, NULL);

	netmon_setenabled (hwnd, is_shown);

	tabs_updateconnections (hwnd);

	hoptions = options_frame_getwindow ();

	for (hpage = hoptions ? GetWindow (hoptions, GW_CHILD) : NULL; hpage; hpage = GetWindow (hpage, GW_HWNDNEXT))
	{
		if (GetDlgItem (hpage, IDC_NETWORKMONITOR_CHK) && r_ctrl_isbuttonchecked (hpage, IDC_NETWORKMONITOR_CHK) != is_shown)
			r_ctrl_checkbutton (hpage, IDC_NETWORKMONITOR_CHK, is_shown);
	}
}

// the tab control (TCS_TOOLTIPS) passes TTN_GETDISPINFO of its tooltip on with the tab index as
// idFrom. FALSE when the notification is not the strip's.
BOOLEAN tabs_gettooltip (
	_In_ HWND hwnd,
	_Inout_ LPNMTTDISPINFOW lpnmdi
)
{
	static WCHAR buffer[256]; // the tooltip copies the text before the next request, ui thread only

	PITEM_TAB_CONTEXT tab_context;
	LPCWSTR text;
	POINT point;
	HWND htab;
	INT tab_id;

	htab = GetDlgItem (hwnd, IDC_TAB);

	if (!htab || lpnmdi->hdr.hwndFrom != (HWND)SendMessageW (htab, TCM_GETTOOLTIPS, 0, 0))
		return FALSE;

	buffer[0] = UNICODE_NULL;

	lpnmdi->hinst = NULL;
	lpnmdi->lpszText = buffer;

	tab_id = (INT)lpnmdi->hdr.idFrom;

	text = tabs_getlongtext (htab, tab_id);

	if (!text)
		return TRUE;

	if (GetCursorPos (&point) && ScreenToClient (htab, &point) && theme_istabheadingpoint (htab, tab_id, point.y))
		return TRUE;

	tab_context = tabs_getitemcontext (htab, tab_id);

	if (tab_context && tab_context->listview_id == IDC_LOG && r_config_getboolean (CFG_EXCLUDE_CLASSIFY_ALLOW, TRUE, NULL))
	{
		r_str_printf (buffer, RTL_NUMBER_OF (buffer), L"%s (%s)", text, r_locale_getstring (IDS_TAB_LOG_TIP));
	}
	else
	{
		r_str_copy (buffer, RTL_NUMBER_OF (buffer), text);
	}

	return TRUE;
}

BOOLEAN tabs_settabid (
	_In_ HWND hwnd,
	_In_ INT page_id
)
{
	PITEM_TAB_CONTEXT tab_context;
	HWND hctrl;

	if (!page_id)
		return FALSE;

	hctrl = GetDlgItem (hwnd, page_id);

	if (!hctrl)
		return FALSE;

	// a list of "Custom" is shown by its tab, which may name the other one now
	if (userrules_islistview (page_id))
	{
		page_id = userrules_settarget (hwnd, page_id);
		hctrl = GetDlgItem (hwnd, page_id);
	}

	tab_context = listview_getcontext (hwnd, INT_ERROR);

	if (!tab_context || (tab_context->listview_id == page_id && r_wnd_isvisible (hctrl, FALSE)))
		return FALSE;

	for (INT i = 0; i < r_tab_getitemcount (hwnd, IDC_TAB); i++)
	{
		tab_context = listview_getcontext (hwnd, i);

		if (tab_context && tab_context->listview_id == page_id)
			return (r_tab_selectitem (hwnd, IDC_TAB, i) != INT_ERROR);
	}

	if (page_id != IDC_APPS_PROGRAM)
		return tabs_settabid (hwnd, IDC_APPS_PROGRAM);

	return FALSE;
}
// toolbar_getslotwidth at the default icon size, logical pixels
#define TOOLBAR_SLOTWIDTH (R_TABSTYLE_MAINFACEHEIGHT + R_TABSTYLE_SPLITWIDTH + R_TABSTYLE_TABGAP)
#define TABFILL_EPSILON 1 // rounding slack of the groups without play, physical pixels

static ULONG tabs_fill_getcount (
	_In_ LONG deficit,
	_In_ INT tabs,
	_In_ LONG advance
)
{
	LONG step;

	if (deficit <= 0 || tabs <= 0 || advance <= 0)
		return 0;

	step = 2 * tabs * advance;

	return (ULONG)((deficit + step - 1) / step);
}

static ULONG tabs_fill_getlast (
	_In_ LONG natural,
	_In_ INT tabs,
	_In_ LONG search_min,
	_In_ LONG heading_min,
	_In_ LONG advance,
	_In_ LONG epsilon
)
{
	ULONG count = 0;
	LONG span;

	if (search_min - natural > epsilon)
		count = tabs_fill_getcount (search_min - natural, tabs, advance);

	span = natural + 2 * tabs * (LONG)count * advance;

	if (heading_min - span > epsilon)
		count += tabs_fill_getcount (heading_min - span, tabs, advance);

	return count;
}

VOID tabs_fill_solve (
	_In_ PCTABFILL_INPUT input,
	_Out_ PTABFILL_OUTPUT output
)
{
	LONG span;
	LONG rest;
	ULONG extra;

	RtlZeroMemory (output, sizeof (TABFILL_OUTPUT));

	if (input->group_tabs[0] > 1)
	{
		if (input->switch_min - input->protect_natural > input->epsilon)
			output->fill_switch = tabs_fill_getcount (input->switch_min - input->protect_natural, input->group_tabs[0] - 1, input->fill_advance);

		if (input->lockbutton_width - input->lockbutton_natural > input->epsilon)
			output->fill_lockbutton = tabs_fill_getcount (input->lockbutton_width - input->lockbutton_natural, 1, input->fill_advance);
	}
	else if (input->group_tabs[0] == 1)
	{
		if (input->switch_min + input->lockbutton_width - input->protect_natural > input->epsilon)
			output->fill_lockbutton = tabs_fill_getcount (input->switch_min + input->lockbutton_width - input->protect_natural, 1, input->fill_advance);
	}

	if (input->group_tabs[0] > 0)
	{
		span = input->group_natural[0] + 2 * input->fill_advance * ((input->group_tabs[0] - 1) * (LONG)output->fill_switch + (LONG)output->fill_lockbutton);

		if (input->heading_min[0] - span > input->epsilon)
		{
			extra = tabs_fill_getcount (input->heading_min[0] - span, input->group_tabs[0], input->fill_advance);

			if (input->group_tabs[0] > 1)
				output->fill_switch += extra;

			output->fill_lockbutton += extra;
		}
	}

	span = input->group_natural[1];

	if (span < input->blocks_width + input->middle_gaps * input->gap_floor + input->lead)
	{
		output->fill_middle = tabs_fill_getcount (input->blocks_width + input->middle_gaps * input->gap_preferred + input->lead - span, input->group_tabs[1], input->fill_advance);

		span += 2 * input->group_tabs[1] * (LONG)output->fill_middle * input->fill_advance;
	}

	if (input->heading_min[1] - span > input->epsilon)
	{
		extra = tabs_fill_getcount (input->heading_min[1] - span, input->group_tabs[1], input->fill_advance);

		output->fill_middle += extra;

		span += 2 * input->group_tabs[1] * (LONG)extra * input->fill_advance;
	}

	rest = span - input->blocks_width - input->lead;

	for (INT i = 0; i < input->middle_gaps && i < TOOLBAR_MIDDLEGAPS; i++)
		output->gap_between[i] = toolbar_sharerest (rest, i, input->middle_gaps);

	output->is_grid = (rest >= input->middle_gaps * input->gap_floor);

	output->fill_last = tabs_fill_getlast (input->group_natural[2], input->group_tabs[2], input->search_min, input->heading_min[2], input->fill_advance, input->epsilon);
}

static BOOLEAN tabs_fill_selftest_middle (
	_In_ HANDLE hfile,
	_In_ LONG dpi_value,
	_In_ LPCWSTR name,
	_In_ INT tabs,
	_In_ LONG natural,
	_In_ LONG blocks,
	_In_ LONG lead,
	_In_ LONG advance
)
{
	TABFILL_INPUT input = {0};
	TABFILL_OUTPUT output;
	TABFILL_OUTPUT output2;
	PR_STRING line;
	LONG preferred_gap;
	LONG floor_gap;
	LONG span;
	LONG step;
	LONG gap_sum;
	LONG gap_min;
	LONG gap_max;
	BOOLEAN is_ok;

	C_ASSERT (TOOLBAR_MIDDLEGAPS == 3); // the line below prints three gaps

	toolbar_getgaps (dpi_value, &preferred_gap, &floor_gap);

	input.group_tabs[0] = 3;
	input.group_tabs[1] = tabs;
	input.group_tabs[2] = 2;
	input.group_natural[1] = natural;
	input.group_natural[2] = 1000;
	input.protect_natural = 1000;
	input.lockbutton_natural = 1000;
	input.blocks_width = blocks;
	input.lead = lead;
	input.gap_preferred = preferred_gap;
	input.gap_floor = floor_gap;
	input.middle_gaps = TOOLBAR_MIDDLEGAPS;
	input.epsilon = TABFILL_EPSILON;
	input.fill_advance = advance;

	tabs_fill_solve (&input, &output);
	tabs_fill_solve (&input, &output2);

	step = 2 * input.group_tabs[1] * advance;
	span = natural + step * (LONG)output.fill_middle;

	gap_sum = 0;
	gap_min = LONG_MAX;
	gap_max = LONG_MIN;

	for (INT i = 0; i < TOOLBAR_MIDDLEGAPS; i++)
	{
		gap_sum += output.gap_between[i];
		gap_min = min (gap_min, output.gap_between[i]);
		gap_max = max (gap_max, output.gap_between[i]);
	}

	if (natural >= blocks + TOOLBAR_MIDDLEGAPS * floor_gap + lead)
	{
		is_ok = !output.fill_middle && gap_sum == natural - blocks - lead && gap_min >= floor_gap;
	}
	else
	{
		is_ok = output.fill_middle && span >= blocks + TOOLBAR_MIDDLEGAPS * preferred_gap + lead && span - step < blocks + TOOLBAR_MIDDLEGAPS * preferred_gap + lead && gap_min >= preferred_gap;
	}

	is_ok = is_ok && output.is_grid && gap_max - gap_min <= 1 && !output.fill_switch && !output.fill_lockbutton && !output.fill_last;
	is_ok = is_ok && RtlEqualMemory (&output, &output2, sizeof (output));

	line = r_format_string (
		L"%s\tmiddle\tdpi=%d\t%s\ttabs=%d\tnatural=%d\tblocks=%d\tlead=%d\tadvance=%d\tpreferred=%d\tfloor=%d\tfill=%lu\tspan=%d\tgaps=%d/%d/%d\r\n",
		is_ok ? L"PASS" : L"FAIL",
		dpi_value,
		name,
		tabs,
		natural,
		blocks,
		lead,
		advance,
		preferred_gap,
		floor_gap,
		output.fill_middle,
		span,
		output.gap_between[0],
		output.gap_between[1],
		output.gap_between[2]
	);

	r_fs_writefile (hfile, line->buffer, (ULONG)line->length);

	r_obj_dereference (line);

	return is_ok;
}

static BOOLEAN tabs_fill_selftest_block (
	_In_ HANDLE hfile,
	_In_ LONG natural,
	_In_ LONG blocks,
	_In_ LONG advance
)
{
	TABFILL_INPUT input = {0};
	TABFILL_OUTPUT output;
	TABFILL_OUTPUT output2;
	PR_STRING line;
	LONG span;
	LONG step;
	BOOLEAN is_ok;

	toolbar_getgaps (USER_DEFAULT_SCREEN_DPI, &input.gap_preferred, &input.gap_floor);

	input.group_tabs[0] = 3;
	input.group_tabs[1] = 3;
	input.group_tabs[2] = 2;
	input.group_natural[1] = natural;
	input.group_natural[2] = 1000;
	input.protect_natural = 1000;
	input.lockbutton_natural = 1000;
	input.blocks_width = blocks;
	input.middle_gaps = 0;
	input.epsilon = TABFILL_EPSILON;
	input.fill_advance = advance;

	tabs_fill_solve (&input, &output);
	tabs_fill_solve (&input, &output2);

	step = 2 * input.group_tabs[1] * advance;
	span = natural + step * (LONG)output.fill_middle;

	if (natural >= blocks)
	{
		is_ok = !output.fill_middle;
	}
	else
	{
		is_ok = output.fill_middle && span >= blocks && span - step < blocks;
	}

	is_ok = is_ok && output.is_grid && !output.gap_between[0] && !output.gap_between[1] && !output.gap_between[2];
	is_ok = is_ok && !output.fill_switch && !output.fill_lockbutton && !output.fill_last && RtlEqualMemory (&output, &output2, sizeof (output));

	line = r_format_string (L"%s\tblock\tnatural=%d\tblocks=%d\tadvance=%d\tfill=%lu\tspan=%d\r\n", is_ok ? L"PASS" : L"FAIL", natural, blocks, advance, output.fill_middle, span);

	r_fs_writefile (hfile, line->buffer, (ULONG)line->length);

	r_obj_dereference (line);

	return is_ok;
}

static BOOLEAN tabs_fill_selftest_edges (
	_In_ HANDLE hfile,
	_In_ INT tabs,
	_In_ LONG switch_deficit,
	_In_ LONG lockbutton_deficit,
	_In_ LONG search_deficit,
	_In_ LONG advance
)
{
	TABFILL_INPUT input = {0};
	TABFILL_OUTPUT output;
	TABFILL_OUTPUT output2;
	PR_STRING line;
	BOOLEAN is_ok;

	toolbar_getgaps (USER_DEFAULT_SCREEN_DPI, &input.gap_preferred, &input.gap_floor);

	input.group_tabs[0] = tabs;
	input.group_tabs[1] = 3;
	input.group_tabs[2] = 2;
	input.switch_min = 200;
	input.protect_natural = 200 - switch_deficit;
	input.lockbutton_width = 40;
	input.lockbutton_natural = 40 - lockbutton_deficit;
	input.search_min = 124;
	input.group_natural[2] = 124 - search_deficit;
	input.blocks_width = 300;
	input.group_natural[1] = 1000;
	input.epsilon = TABFILL_EPSILON;
	input.fill_advance = advance;

	tabs_fill_solve (&input, &output);
	tabs_fill_solve (&input, &output2);

	is_ok = (switch_deficit <= TABFILL_EPSILON) ? !output.fill_switch : (2 * (tabs - 1) * advance * (LONG)output.fill_switch >= switch_deficit && 2 * (tabs - 1) * advance * ((LONG)output.fill_switch - 1) < switch_deficit);
	is_ok = is_ok && ((lockbutton_deficit <= TABFILL_EPSILON) ? !output.fill_lockbutton : (2 * advance * (LONG)output.fill_lockbutton >= lockbutton_deficit && 2 * advance * ((LONG)output.fill_lockbutton - 1) < lockbutton_deficit));
	is_ok = is_ok && ((search_deficit <= TABFILL_EPSILON) ? !output.fill_last : (2 * 2 * advance * (LONG)output.fill_last >= search_deficit && 2 * 2 * advance * ((LONG)output.fill_last - 1) < search_deficit));
	is_ok = is_ok && !output.fill_middle && RtlEqualMemory (&output, &output2, sizeof (output));

	line = r_format_string (
		L"%s\tedges\ttabs=%d\tswitch_deficit=%d\tlock_deficit=%d\tsearch_deficit=%d\tadvance=%d\tfill_switch=%lu\tfill_lock=%lu\tfill_last=%lu\r\n",
		is_ok ? L"PASS" : L"FAIL",
		tabs,
		switch_deficit,
		lockbutton_deficit,
		search_deficit,
		advance,
		output.fill_switch,
		output.fill_lockbutton,
		output.fill_last
	);

	r_fs_writefile (hfile, line->buffer, (ULONG)line->length);

	r_obj_dereference (line);

	return is_ok;
}

static BOOLEAN tabs_fill_selftest_heading (
	_In_ HANDLE hfile,
	_In_ INT group,
	_In_ LONG deficit,
	_In_ LONG advance
)
{
	static CONST INT group_tabs[] = {3, 3, 2};

	TABFILL_INPUT input = {0};
	TABFILL_OUTPUT output;
	TABFILL_OUTPUT output2;
	PR_STRING line;
	ULONG fill[3];
	ULONG count = 0;
	LONG step;
	BOOLEAN is_ok;

	toolbar_getgaps (USER_DEFAULT_SCREEN_DPI, &input.gap_preferred, &input.gap_floor);

	for (INT i = 0; i < 3; i++)
	{
		input.group_tabs[i] = group_tabs[i];
		input.group_natural[i] = 1000;
	}

	input.switch_min = 200;
	input.protect_natural = 1000;
	input.lockbutton_width = 40;
	input.lockbutton_natural = 1000;
	input.blocks_width = 300;
	input.search_min = 124;
	input.epsilon = TABFILL_EPSILON;
	input.fill_advance = advance;
	input.heading_min[group] = 1000 + deficit;

	tabs_fill_solve (&input, &output);
	tabs_fill_solve (&input, &output2);

	step = 2 * group_tabs[group] * advance;

	if (deficit > TABFILL_EPSILON)
		count = (ULONG)((deficit + step - 1) / step);

	fill[0] = output.fill_lockbutton;
	fill[1] = output.fill_middle;
	fill[2] = output.fill_last;

	is_ok = (fill[group] == count) && (group != 0 || output.fill_switch == count);
	is_ok = is_ok && (!count || ((LONG)count * step >= deficit && ((LONG)count - 1) * step < deficit));

	for (INT i = 0; i < 3; i++)
	{
		if (i != group)
			is_ok = is_ok && !fill[i] && (i != 0 || !output.fill_switch);
	}

	is_ok = is_ok && output.is_grid && RtlEqualMemory (&output, &output2, sizeof (output));

	line = r_format_string (
		L"%s\theading\tgroup=%d\tdeficit=%d\tadvance=%d\tfill_switch=%lu\tfill_lock=%lu\tfill_middle=%lu\tfill_last=%lu\r\n",
		is_ok ? L"PASS" : L"FAIL",
		group,
		deficit,
		advance,
		output.fill_switch,
		output.fill_lockbutton,
		output.fill_middle,
		output.fill_last
	);

	r_fs_writefile (hfile, line->buffer, (ULONG)line->length);

	r_obj_dereference (line);

	return is_ok;
}

static BOOLEAN tabs_fill_selftest_caption (
	_In_ HANDLE hfile,
	_In_ ULONG_PTR count
)
{
	static CONST WCHAR caption[] = L"User rules";

	PR_STRING text;
	PR_STRING line;
	ULONG_PTR length;
	ULONG_PTR text_length;
	BOOLEAN is_ok;

	length = RTL_NUMBER_OF (caption) - 1;

	text = tabs_getwidetext (caption, length, L'\x200A', count);

	text_length = text->length / sizeof (WCHAR);

	is_ok = (text_length == length + 2 * count) && (wcslen (text->buffer) == text_length);

	for (ULONG_PTR i = 0; is_ok && i < count; i++)
		is_ok = (text->buffer[i] == L'\x200A' && text->buffer[count + length + i] == L'\x200A');

	is_ok = is_ok && RtlEqualMemory (text->buffer + count, caption, length * sizeof (WCHAR));

	line = r_format_string (L"%s\tcaption\tcount=%" TEXT (PR_ULONG_PTR) L"\tlength=%" TEXT (PR_ULONG_PTR) L"\r\n", is_ok ? L"PASS" : L"FAIL", count, text_length);

	r_fs_writefile (hfile, line->buffer, (ULONG)line->length);

	r_obj_dereference (line);
	r_obj_dereference (text);

	return is_ok;
}

BOOLEAN tabs_fill_selftest ()
{
	static CONST LONG dpi_values[] = {96, 120, 144, 168};

	PR_STRING data_dir;
	PR_STRING output_path;
	HANDLE hfile;
	NTSTATUS status;
	LONG preferred_gap;
	LONG floor_gap;
	LONG blocks;
	BOOLEAN is_ok = TRUE;

	data_dir = r_app_getdatadirectory ();

	if (!data_dir)
		return FALSE;

	output_path = r_format_string (L"%s\\selftest-tabfill.txt", data_dir->buffer);

	status = r_fs_createfile (&output_path->sr, FILE_OVERWRITE_IF, GENERIC_WRITE, FILE_SHARE_READ, FILE_ATTRIBUTE_NORMAL, 0, FALSE, NULL, &hfile);

	r_obj_dereference (output_path);

	if (!NT_SUCCESS (status))
		return FALSE;

	for (ULONG_PTR i = 0; i < RTL_NUMBER_OF (dpi_values); i++)
	{
		toolbar_getgaps (dpi_values[i], &preferred_gap, &floor_gap);

		blocks = r_dc_getdpi ((TOOLBAR_MIDDLEGAPS + 1) * TOOLBAR_SLOTWIDTH, dpi_values[i]);

		for (LONG advance = 1; advance <= 4; advance++)
		{
			is_ok &= tabs_fill_selftest_middle (hfile, dpi_values[i], L"preferred", 3, blocks + TOOLBAR_MIDDLEGAPS * preferred_gap, blocks, 0, advance);
			is_ok &= tabs_fill_selftest_middle (hfile, dpi_values[i], L"preferred-1", 3, blocks + TOOLBAR_MIDDLEGAPS * preferred_gap - 1, blocks, 0, advance);
			is_ok &= tabs_fill_selftest_middle (hfile, dpi_values[i], L"floor", 3, blocks + TOOLBAR_MIDDLEGAPS * floor_gap, blocks, 0, advance);
			is_ok &= tabs_fill_selftest_middle (hfile, dpi_values[i], L"floor-1", 3, blocks + TOOLBAR_MIDDLEGAPS * floor_gap - 1, blocks, 0, advance);

			is_ok &= tabs_fill_selftest_middle (hfile, dpi_values[i], L"single", 1, r_dc_getdpi (75, dpi_values[i]), blocks, 0, advance);
			is_ok &= tabs_fill_selftest_middle (hfile, dpi_values[i], L"single-floor", 1, blocks + TOOLBAR_MIDDLEGAPS * floor_gap, blocks, 0, advance);
		}
	}

	blocks = (TOOLBAR_MIDDLEGAPS + 1) * TOOLBAR_SLOTWIDTH;

	toolbar_getgaps (USER_DEFAULT_SCREEN_DPI, &preferred_gap, &floor_gap);
	for (LONG natural = blocks + TOOLBAR_MIDDLEGAPS * floor_gap - 1; natural <= blocks + TOOLBAR_MIDDLEGAPS * preferred_gap + 1; natural++)
	{
		for (LONG advance = 1; advance <= 4; advance++)
			is_ok &= tabs_fill_selftest_middle (hfile, USER_DEFAULT_SCREEN_DPI, L"band", 3, natural, blocks, 0, advance);
	}

	for (LONG natural = blocks + TOOLBAR_MIDDLEGAPS * floor_gap + 4; natural <= blocks + TOOLBAR_MIDDLEGAPS * floor_gap + 7; natural++)
		is_ok &= tabs_fill_selftest_middle (hfile, USER_DEFAULT_SCREEN_DPI, L"lead", 3, natural, blocks, 5, 2);

	for (LONG advance = 1; advance <= 4; advance++)
	{
		is_ok &= tabs_fill_selftest_block (hfile, blocks - 1, blocks, advance);
		is_ok &= tabs_fill_selftest_block (hfile, blocks, blocks, advance);
		is_ok &= tabs_fill_selftest_block (hfile, blocks + 40, blocks, advance);
	}

	{
		static CONST ULONG_PTR caption_counts[] = {0, 1, 122, 123, 300, 1000};

		for (ULONG_PTR i = 0; i < RTL_NUMBER_OF (caption_counts); i++)
			is_ok &= tabs_fill_selftest_caption (hfile, caption_counts[i]);
	}

	for (INT tabs = 3; tabs <= 4; tabs++)
	{
		for (LONG advance = 1; advance <= 3; advance++)
		{
			is_ok &= tabs_fill_selftest_edges (hfile, tabs, 0, 0, 0, advance);
			is_ok &= tabs_fill_selftest_edges (hfile, tabs, 1, 1, 1, advance);
			is_ok &= tabs_fill_selftest_edges (hfile, tabs, 2, 2, 2, advance);
			is_ok &= tabs_fill_selftest_edges (hfile, tabs, 17, 9, 13, advance);
			is_ok &= tabs_fill_selftest_edges (hfile, tabs, -30, -5, -40, advance);
		}
	}

	for (INT group = 0; group < 3; group++)
	{
		static CONST LONG heading_deficits[] = {-20, 1, 25};

		for (LONG advance = 1; advance <= 3; advance++)
		{
			for (ULONG_PTR i = 0; i < RTL_NUMBER_OF (heading_deficits); i++)
				is_ok &= tabs_fill_selftest_heading (hfile, group, heading_deficits[i], advance);
		}
	}

	r_fs_flushfile (hfile);

	NtClose (hfile);

	return is_ok;
}

#define TABS_TWOLINE_MINWIDTH 1280 // logical pixels

// measured at 100 % and without icons, so neither the dpi nor "Show tab icons" switches the captions
static BOOLEAN tabs_decidetwoline (
	_In_ HWND hwnd
)
{
	LOGFONTW lf = {0};
	SIZE size;
	HGDIOBJ hold_font;
	LPCWSTR text;
	HFONT hfont;
	HFONT hfont_ref;
	HWND htab;
	HDC hdc;
	LONG group_width[3] = {0};
	LONG group_need[3];
	LONG dpi_value;
	LONG button_width;
	LONG blocks_width;
	LONG strip_width;
	INT first_tab[3] = {0};
	INT last_tab;

	htab = GetDlgItem (hwnd, IDC_TAB);

	if (!htab)
		return FALSE;

	hfont = (HFONT)SendMessageW (htab, WM_GETFONT, 0, 0);

	if (!hfont || !GetObjectW (hfont, sizeof (lf), &lf))
		return FALSE;

	dpi_value = r_dc_getwindowdpi (hwnd);

	lf.lfHeight = MulDiv (lf.lfHeight, USER_DEFAULT_SCREEN_DPI, dpi_value);
	lf.lfWidth = 0;

	hfont_ref = r_dc_getcachedfont (&lf);

	if (!hfont_ref)
		return FALSE;

	hdc = GetDC (NULL);

	if (!hdc)
		return FALSE;

	hold_font = SelectObject (hdc, hfont_ref);

	for (INT i = 0; i < 3; i++)
	{
		if (!toolbar_gettabgroup (hwnd, i, config.htoolbar, &first_tab[i], &last_tab))
		{
			if (i == 2 && !tabs_hasconnections (hwnd))
			{
				first_tab[2] = -1;
				break;
			}

			group_width[0] = 0;
			break;
		}

		for (INT j = first_tab[i]; j <= last_tab; j++)
		{
			text = tabs_gettext (htab, j);

			if (text && GetTextExtentPoint32W (hdc, text, (INT)wcslen (text), &size))
				group_width[i] += size.cx;

			group_width[i] += 2 * TABS_FACEPADDING + R_TABSTYLE_TABGAP;
		}
	}

	SelectObject (hdc, hold_font);
	ReleaseDC (NULL, hdc);

	if (!group_width[0])
		return FALSE;

	blocks_width = MulDiv (toolbar_getblockswidth (), USER_DEFAULT_SCREEN_DPI, dpi_value);
	button_width = MulDiv (theme_gettoolbarbuttonwidth (config.htoolbar, FALSE), USER_DEFAULT_SCREEN_DPI, dpi_value);

	group_need[0] = MulDiv (toolbar_getswitchminwidth () + theme_gettoolbarbuttonwidth (config.htoolbar, TRUE), USER_DEFAULT_SCREEN_DPI, dpi_value);
	group_need[1] = blocks_width + TOOLBAR_MIDDLEGAPS * (R_TABSTYLE_GROUPGAP - R_TABSTYLE_TABGAP);
	group_need[2] = SEARCH_MINWIDTH + R_TABSTYLE_TABGAP;

	for (INT i = 0; i < 3; i++)
	{
		if (first_tab[i] >= 0)
			group_need[i] = max (group_need[i], MulDiv (theme_gettabheadingwidth (htab, tabs_getheading (htab, first_tab[i])), USER_DEFAULT_SCREEN_DPI, dpi_value));
	}

	// two spacers between the groups
	strip_width = 2 * (R_TABSTYLE_GROUPGAP - R_TABSTYLE_TABGAP);

	for (INT i = 0; i < 3; i++)
		strip_width += max (group_width[i], group_need[i]);

	if (strip_width > TABS_TWOLINE_MINWIDTH)
		return TRUE;

	return (button_width > 0 && group_width[1] - blocks_width > TOOLBAR_MIDDLEGAPS * 2 * button_width);
}

static VOID tabs_applyfill (
	_In_ HWND hwnd,
	_In_ PINT first_tab,
	_In_ PINT last_tab,
	_In_ PCTABFILL_OUTPUT output,
	_In_ WCHAR chr
)
{
	for (INT i = first_tab[0]; i <= last_tab[0]; i++)
		tabs_setfill (hwnd, i, chr, (i == last_tab[0]) ? output->fill_lockbutton : output->fill_switch);

	for (INT i = first_tab[1]; i <= last_tab[1]; i++)
		tabs_setfill (hwnd, i, chr, output->fill_middle);

	for (INT i = first_tab[2]; i <= last_tab[2]; i++)
		tabs_setfill (hwnd, i, chr, output->fill_last);
}

static LONG tabs_gettopgroupwidth (
	_In_ HWND hwnd,
	_In_ INT first_tab,
	_In_ INT last_tab,
	_In_ BOOLEAN is_twoline,
	_In_ WCHAR chr,
	_In_ ULONG count
)
{
	PITEM_TAB_CONTEXT tab_context;
	SIZE size;
	HGDIOBJ hold_font;
	PR_STRING text;
	HFONT hfont;
	HWND htab;
	HDC hdc;
	LONG spacer_width;
	LONG padding_x;
	LONG image_width;
	LONG width = 0;

	htab = GetDlgItem (hwnd, IDC_TAB);

	if (!htab)
		return 0;

	tabs_gethorzmetrics (r_dc_getwindowdpi (hwnd), &spacer_width, &padding_x, &image_width);

	for (INT i = first_tab; i <= last_tab; i++)
	{
		tab_context = listview_getcontext (hwnd, i);

		if (!tab_context)
			continue;

		text = tabs_getfilltext (hwnd, tab_context, chr, count, is_twoline);

		size.cx = 0;

		hdc = GetDC (htab);

		if (hdc)
		{
			hfont = (HFONT)SendMessageW (htab, WM_GETFONT, 0, 0);
			hold_font = hfont ? SelectObject (hdc, hfont) : NULL;

			if (text->length)
				GetTextExtentPoint32W (hdc, text->buffer, (INT)(text->length / sizeof (WCHAR)), &size);

			if (hold_font)
				SelectObject (hdc, hold_font);

			ReleaseDC (htab, hdc);
		}

		r_obj_dereference (text);

		width += max (size.cx + image_width + 3 * padding_x, spacer_width);
	}

	return width;
}

LONG tabs_getlastgroupwidth (
	_In_ HWND hwnd
)
{
	RECT rect;
	HWND htab;
	LONG dpi_value;
	LONG advance;
	LONG search_min;
	LONG heading_min;
	LONG natural;
	LONG width;
	ULONG count;
	INT first_tab;
	INT last_tab;
	WCHAR chr;
	BOOLEAN is_twoline;

	if (!tabs_hasconnections (hwnd))
		return 0;

	if (!s_tabs_is_side)
		return tabs_getlastgrouprect (hwnd, &rect) ? rect.right - rect.left : 0;

	htab = GetDlgItem (hwnd, IDC_TAB);

	if (!htab || !toolbar_gettabgroup (hwnd, 2, config.htoolbar, &first_tab, &last_tab))
		return 0;

	dpi_value = r_dc_getwindowdpi (hwnd);

	// the same inputs as tabs_recompute at the top
	is_twoline = tabs_decidetwoline (hwnd);
	advance = tabs_getfilladvance (hwnd, &chr);
	search_min = r_dc_getdpi (SEARCH_MINWIDTH + R_TABSTYLE_TABGAP, dpi_value);
	heading_min = theme_gettabheadingwidth (htab, tabs_getheading (htab, first_tab));

	natural = tabs_gettopgroupwidth (hwnd, first_tab, last_tab, is_twoline, chr, 0);

	width = natural;

	if (advance > 0)
	{
		count = tabs_fill_getlast (natural, last_tab - first_tab + 1, search_min, heading_min, advance, TABFILL_EPSILON);

		if (count)
			width = tabs_gettopgroupwidth (hwnd, first_tab, last_tab, is_twoline, chr, count);

		// the one correction of tabs_recompute where the measured group is still short
		if ((count && width < search_min - TABFILL_EPSILON) || (heading_min && width < heading_min - TABFILL_EPSILON))
			width = tabs_gettopgroupwidth (hwnd, first_tab, last_tab, is_twoline, chr, count + 1);
	}

	// the faces keep half the tab gap from the edge of their tab (tabs_getlastgrouprect)
	return width - 2 * (r_dc_getdpi (R_TABSTYLE_TABGAP, dpi_value) / 2);
}

// only for what changes tab or button widths; WM_SIZE lays the controls out on the existing tabs
// (toolbar_setswitchwidth). The sandbox reads the number of runs from the property
// "BwallTabRecompute". Other threads post WM_TABS_RECOMPUTE instead.
VOID tabs_recompute (
	_In_ HWND hwnd,
	_In_ BOOLEAN is_paintoff
)
{
	static BOOLEAN is_computing = FALSE; // reentrancy guard: a new caption lays the strip out anew; ui thread only
	static ULONG_PTR recompute_count = 0;

	TABFILL_INPUT input = {0};
	TABFILL_OUTPUT output;
	RECT first_rect;
	RECT last_rect;
	RECT item_rect;
	HWND htab;
	LONG dpi_value;
	LONG x0;
	LONG side_width;
	INT first_tab[3];
	INT last_tab[3];
	INT count;
	WCHAR chr;
	BOOLEAN is_short[3];
	BOOLEAN has_groups = TRUE;
	BOOLEAN is_headingfit;
	BOOLEAN is_resized;

	if (!config.htoolbar || !config.hrebar || is_computing)
		return;

	htab = GetDlgItem (hwnd, IDC_TAB);

	if (!htab)
		return;

	if (GetWindowThreadProcessId (hwnd, NULL) != GetCurrentThreadId ())
	{
		PostMessageW (hwnd, WM_TABS_RECOMPUTE, 0, 0);

		return;
	}

	is_computing = TRUE;

	dpi_value = r_dc_getwindowdpi (hwnd);

	if (!is_paintoff)
		SendMessageW (htab, WM_SETREDRAW, FALSE, 0);

	is_resized = tabs_settwoline (hwnd, tabs_isside () ? FALSE : tabs_decidetwoline (hwnd));

	count = r_tab_getitemcount (hwnd, IDC_TAB);

	for (INT i = 0; i < count; i++)
	{
		if (!tabs_isspacer (hwnd, i))
			tabs_setfill (hwnd, i, L' ', 0);
	}

	// the last group ("Connections") can be out of the strip with both its tabs hidden
	// (tabs_updateconnections): no tabs below the search box then, nothing to widen there
	first_tab[2] = 0;
	last_tab[2] = -1;

	for (INT i = 0; i < 3; i++)
	{
		if (!toolbar_gettabgroup (hwnd, i, config.htoolbar, &first_tab[i], &last_tab[i]) || !toolbar_gettabrect (hwnd, first_tab[i], config.htoolbar, &first_rect) || !toolbar_gettabrect (hwnd, last_tab[i], config.htoolbar, &last_rect))
		{
			if (i == 2 && !tabs_hasconnections (hwnd))
			{
				first_tab[2] = 0;
				last_tab[2] = -1;

				break;
			}

			has_groups = FALSE;
			break;
		}

		input.group_natural[i] = last_rect.right - first_rect.left;
		input.group_tabs[i] = last_tab[i] - first_tab[i] + 1;
	}

	input.fill_advance = tabs_getfilladvance (hwnd, &chr);

	if (tabs_isside ())
		has_groups = FALSE;

	if (has_groups && input.fill_advance > 0 && SendMessageW (config.htoolbar, TB_GETITEMRECT, 0, (LPARAM)&item_rect))
	{
		x0 = item_rect.left;

		toolbar_getgaps (dpi_value, &input.gap_preferred, &input.gap_floor);

		toolbar_gettabrect (hwnd, last_tab[0], config.htoolbar, &last_rect);

		input.protect_natural = last_rect.right - x0;

		if (input.group_tabs[0] > 1 && toolbar_gettabrect (hwnd, last_tab[0] - 1, config.htoolbar, &item_rect))
		{
			input.protect_natural = item_rect.right - x0;
			input.lockbutton_natural = last_rect.right - item_rect.right;
		}

		// the grid takes at least gap_preferred before the first block (toolbar_setswitchwidth)
		toolbar_gettabrect (hwnd, first_tab[1], config.htoolbar, &first_rect);

		input.lead = max (input.gap_preferred - (first_rect.left - last_rect.right), 0);

		input.switch_min = toolbar_getswitchminwidth ();
		input.lockbutton_width = theme_gettoolbarbuttonwidth (config.htoolbar, TRUE);
		input.blocks_width = toolbar_getblockswidth ();
		input.middle_gaps = toolbar_getmiddlegaps ();
		input.search_min = r_dc_getdpi (SEARCH_MINWIDTH + R_TABSTYLE_TABGAP, dpi_value);
		input.epsilon = TABFILL_EPSILON;

		for (INT i = 0; i < 3; i++)
		{
			if (input.group_tabs[i])
				input.heading_min[i] = theme_gettabheadingwidth (htab, tabs_getheading (htab, first_tab[i]));
		}

		tabs_fill_solve (&input, &output);

		tabs_applyfill (hwnd, first_tab, last_tab, &output, chr);

		RtlZeroMemory (is_short, sizeof (is_short));

		if (toolbar_gettabrect (hwnd, last_tab[0], config.htoolbar, &last_rect))
		{
			if (input.group_tabs[0] > 1 && toolbar_gettabrect (hwnd, last_tab[0] - 1, config.htoolbar, &item_rect))
			{
				if (output.fill_switch && item_rect.right - x0 < input.switch_min - input.epsilon)
				{
					output.fill_switch += 1;
					is_short[0] = TRUE;
				}

				if (output.fill_lockbutton && last_rect.right - item_rect.right < input.lockbutton_width - input.epsilon)
				{
					output.fill_lockbutton += 1;
					is_short[0] = TRUE;
				}
			}
		}

		if (output.fill_middle && toolbar_gettabrect (hwnd, first_tab[1], config.htoolbar, &first_rect) && toolbar_gettabrect (hwnd, last_tab[1], config.htoolbar, &last_rect))
		{
			if (last_rect.right - first_rect.left < input.blocks_width + input.middle_gaps * input.gap_preferred + input.lead)
			{
				output.fill_middle += 1;
				is_short[1] = TRUE;
			}
		}

		if (output.fill_last && toolbar_gettabrect (hwnd, first_tab[2], config.htoolbar, &first_rect) && toolbar_gettabrect (hwnd, last_tab[2], config.htoolbar, &last_rect))
		{
			if (last_rect.right - first_rect.left < input.search_min - input.epsilon)
			{
				output.fill_last += 1;
				is_short[2] = TRUE;
			}
		}

		for (INT i = 0; i < 3; i++)
		{
			if (is_short[i] || !input.heading_min[i] || !toolbar_gettabrect (hwnd, first_tab[i], config.htoolbar, &first_rect) || !toolbar_gettabrect (hwnd, last_tab[i], config.htoolbar, &last_rect))
				continue;

			if (last_rect.right - first_rect.left >= input.heading_min[i] - input.epsilon)
				continue;

			if (i == 0)
			{
				if (input.group_tabs[0] > 1)
					output.fill_switch += 1;

				output.fill_lockbutton += 1;
			}
			else if (i == 1)
			{
				output.fill_middle += 1;
			}
			else
			{
				output.fill_last += 1;
			}
		}

		tabs_applyfill (hwnd, first_tab, last_tab, &output, chr);

		// read by the sandbox as a property of the strip
		is_headingfit = TRUE;

		for (INT i = 0; i < 3; i++)
		{
			if (input.heading_min[i] && toolbar_gettabrect (hwnd, first_tab[i], config.htoolbar, &first_rect) && toolbar_gettabrect (hwnd, last_tab[i], config.htoolbar, &last_rect))
			{
				if (last_rect.right - first_rect.left < input.heading_min[i] - input.epsilon)
					is_headingfit = FALSE;
			}
		}

		SetPropW (htab, L"BwallTabHeadingFit", (HANDLE)(ULONG_PTR)is_headingfit);
	}

	if (!is_paintoff)
	{
		SendMessageW (htab, WM_SETREDRAW, TRUE, 0);

		InvalidateRect (htab, NULL, TRUE);
	}

	recompute_count += 1;

	SetPropW (htab, L"BwallTabRecompute", (HANDLE)recompute_count);

	is_computing = FALSE;

	side_width = tabs_isside () ? theme_gettabsidewidth (htab) : 0;

	if (side_width != s_tabs_side_width)
	{
		s_tabs_side_width = side_width;
		is_resized = TRUE;
	}

	toolbar_setswitchwidth ();
	toolbar_setsearchposition (hwnd);
	tabs_fitwindow (hwnd);

	if (is_resized)
		r_wnd_sendmessage (hwnd, 0, WM_SIZE, 0, 0);

	userrules_layout (hwnd);
}
