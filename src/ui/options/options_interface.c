// Copyright (c) 2027 Bolle - https://github.com/Bolle1987
// simplewall: Copyright (c) 2016-2026 Henry++

#include "lib/routine.h"
#include "ui/options/options_interface.h"
#include "res/resource.h"
#include "app/app_frame.h"
#include "core/config_keys.h"
#include "core/model.h"
#include "core/state.h"
#include "ui/ctrlhelpers.h"
#include "ui/icons.h"
#include "ui/listview.h"
#include "ui/mainwnd.h"
#include "ui/options/options.h"
#include "ui/options/options_frame.h"
#include "ui/options/options_security.h"
#include "ui/session.h"
#include "ui/theme/theme.h"
#include "ui/userrules.h"

// client pixels of the page, with a gap of 4 px
static LONG options_interface_getlabelsend (
	_In_ HWND hwnd,
	_In_ INT first_id,
	_In_ INT second_id
)
{
	WCHAR text[256];
	SIZE size;
	RECT rect;
	HGDIOBJ hold_font;
	HWND hctrl;
	HDC hdc;
	LONG end = 0;
	INT ids[] = {first_id, second_id};

	for (ULONG_PTR i = 0; i < RTL_NUMBER_OF (ids); i++)
	{
		hctrl = GetDlgItem (hwnd, ids[i]);

		if (!hctrl || !GetWindowRect (hctrl, &rect) || !GetWindowTextW (hctrl, text, RTL_NUMBER_OF (text)))
			continue;

		MapWindowPoints (HWND_DESKTOP, hwnd, (PPOINT)&rect, 2);

		hdc = GetDC (hctrl);

		if (!hdc)
			continue;

		hold_font = SelectObject (hdc, (HFONT)SendMessageW (hctrl, WM_GETFONT, 0, 0));

		if (GetTextExtentPoint32W (hdc, text, lstrlenW (text), &size))
			end = max (end, rect.left + size.cx + r_dc_getdpi (4, r_dc_getwindowdpi (hwnd)));

		SelectObject (hdc, hold_font);
		ReleaseDC (hctrl, hdc);
	}

	return end;
}

static VOID options_interface_fitlanguagelist (
	_In_ HWND hwnd
)
{
	WCHAR text[256];
	SIZE size;
	RECT rect;
	HGDIOBJ hold_font;
	HWND hcombo;
	HDC hdc;
	LONG dpi_value;
	LONG width = 0;
	INT count;

	hcombo = GetDlgItem (hwnd, IDC_LANGUAGE);

	if (!hcombo || !GetWindowRect (hcombo, &rect))
		return;

	hdc = GetDC (hcombo);

	if (!hdc)
		return;

	hold_font = SelectObject (hdc, (HFONT)SendMessageW (hcombo, WM_GETFONT, 0, 0));

	count = (INT)SendMessageW (hcombo, CB_GETCOUNT, 0, 0);

	for (INT i = 0; i < count; i++)
	{
		if ((INT)SendMessageW (hcombo, CB_GETLBTEXTLEN, (WPARAM)i, 0) >= RTL_NUMBER_OF (text))
			continue;

		if (SendMessageW (hcombo, CB_GETLBTEXT, (WPARAM)i, (LPARAM)text) != CB_ERR && GetTextExtentPoint32W (hdc, text, lstrlenW (text), &size))
			width = max (width, size.cx);
	}

	SelectObject (hdc, hold_font);
	ReleaseDC (hcombo, hdc);

	// the padding of the entries on both sides and the frame, the scroll bar when not all fit
	dpi_value = r_dc_getwindowdpi (hwnd);

	width += r_dc_getdpi (12, dpi_value) + 2 * r_dc_getsystemmetrics (SM_CXEDGE, dpi_value);

	if (count > (INT)SendMessageW (hcombo, CB_GETMINVISIBLE, 0, 0))
		width += r_dc_getsystemmetrics (SM_CXVSCROLL, dpi_value);

	SendMessageW (hcombo, CB_SETDROPPEDWIDTH, (WPARAM)max (width, r_calc_rectwidth (&rect)), 0);
}

static VOID options_interface_placebylanguage (
	_In_ HWND hwnd,
	_In_ INT label_id,
	_In_ INT combo_id
)
{
	RECT language_rect;
	RECT rect;
	HWND hcombo;
	HWND hlabel;
	LONG left;
	LONG gap;

	hcombo = GetDlgItem (hwnd, combo_id);
	hlabel = GetDlgItem (hwnd, label_id);

	if (!hcombo || !hlabel || !GetWindowRect (GetDlgItem (hwnd, IDC_LANGUAGE), &language_rect) || !GetWindowRect (hcombo, &rect))
		return;

	MapWindowPoints (HWND_DESKTOP, hwnd, (PPOINT)&language_rect, 2);
	MapWindowPoints (HWND_DESKTOP, hwnd, (PPOINT)&rect, 2);

	gap = r_dc_getdpi (4, r_dc_getwindowdpi (hwnd));

	left = max (language_rect.left, options_interface_getlabelsend (hwnd, label_id, label_id));
	left = min (left, language_rect.right - r_calc_rectwidth (&language_rect) / 2);

	SetWindowPos (hcombo, NULL, left, rect.top, language_rect.right - left, r_calc_rectheight (&rect), SWP_NOZORDER | SWP_NOACTIVATE);

	if (GetWindowRect (hlabel, &rect))
	{
		MapWindowPoints (HWND_DESKTOP, hwnd, (PPOINT)&rect, 2);

		SetWindowPos (hlabel, NULL, 0, 0, max (left - rect.left - gap, 0), r_calc_rectheight (&rect), SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
	}
}

VOID options_interface_filluserrulesview (
	_In_ HWND hwnd
)
{
	WCHAR buffer[0x100];
	SIZE size;
	RECT rect;
	HGDIOBJ hold_font;
	HWND hcombo;
	HDC hdc;
	LONG width = 0;

	hcombo = GetDlgItem (hwnd, IDC_USERRULES_VIEW);

	if (!hcombo)
		return;

	r_wnd_sendmessage (hwnd, IDC_USERRULES_VIEW, CB_RESETCONTENT, 0, 0);

	hdc = GetDC (hcombo);

	hold_font = hdc ? SelectObject (hdc, (HFONT)SendMessageW (hcombo, WM_GETFONT, 0, 0)) : NULL;

	for (INT i = 0; i < USERRULES_VIEW_COUNT; i++)
	{
		userrules_getviewname (i, buffer, RTL_NUMBER_OF (buffer));

		r_combobox_insertitem (hwnd, IDC_USERRULES_VIEW, i, buffer, (LPARAM)i);

		if (hdc && GetTextExtentPoint32W (hdc, buffer, lstrlenW (buffer), &size))
			width = max (width, size.cx);
	}

	if (hdc)
	{
		SelectObject (hdc, hold_font);
		ReleaseDC (hcombo, hdc);
	}

	r_combobox_setcurrentitembylparam (hwnd, IDC_USERRULES_VIEW, (LPARAM)userrules_getview ());

	// the padding of the entries on both sides and the frame
	if (GetWindowRect (hcombo, &rect))
		SendMessageW (hcombo, CB_SETDROPPEDWIDTH, (WPARAM)max (width + r_dc_getdpi (12, r_dc_getwindowdpi (hwnd)) + 2 * r_dc_getsystemmetrics (SM_CXEDGE, r_dc_getwindowdpi (hwnd)), r_calc_rectwidth (&rect)), 0);
}

VOID options_interface_refreshuserrulesview ()
{
	HWND hoptions;
	HWND hpage;

	// the pages are the direct children of the options window
	hoptions = options_frame_getwindow ();

	if (!hoptions)
		return;

	for (hpage = GetWindow (hoptions, GW_CHILD); hpage; hpage = GetWindow (hpage, GW_HWNDNEXT))
	{
		if (GetDlgItem (hpage, IDC_USERRULES_VIEW))
			options_interface_filluserrulesview (hpage);
	}
}

// the parts in the order of THEME_MODE_*
VOID options_interface_filltheme (
	_In_ HWND hwnd
)
{
	static CONST ULONG glyphs[] = {R_SEGMENT_GLYPH_MONITOR, R_SEGMENT_GLYPH_SUN, R_SEGMENT_GLYPH_MOON};
	static CONST INT row_ids[][2] = {{IDC_THEME_HINT, 0}, {IDC_LANGUAGE_HINT, IDC_LANGUAGE}};
	LPWSTR locale_ids[] = {IDS_THEME_SYSTEM, IDS_THEME_LIGHT, IDS_THEME_DARK};
	RECT switch_rect;
	RECT rect;
	HWND hctrl;
	BOOLEAN is_enabled;

	ctrl_setsegments (hwnd, IDC_THEME_SYSTEM, IDC_THEME_DARK, R_SEGMENT_NEUTRAL | R_SEGMENT_ALIGNRIGHT, R_SEGMENT_NEUTRAL);

	for (INT i = 0; i < RTL_NUMBER_OF (locale_ids); i++)
		r_ctrl_setstring (hwnd, IDC_THEME_SYSTEM + i, r_locale_getstring (locale_ids[i]));

	ctrl_setsegmentglyphs (hwnd, IDC_THEME_SYSTEM, IDC_THEME_DARK, glyphs);
	ctrl_fitsegments (hwnd, IDC_THEME_SYSTEM, IDC_THEME_DARK);

	// long captions (Armenian) would push the switch over the left edge of the card and leave no
	// room for the labels: then the glyphs alone, the captions stay for the tooltips
	if (GetWindowRect (GetDlgItem (hwnd, IDC_THEME_SYSTEM), &switch_rect))
	{
		MapWindowPoints (HWND_DESKTOP, hwnd, (PPOINT)&switch_rect, 2);

		if (switch_rect.left < options_interface_getlabelsend (hwnd, row_ids[0][0], row_ids[1][0]))
		{
			ctrl_setsegments (hwnd, IDC_THEME_SYSTEM, IDC_THEME_DARK, R_SEGMENT_NEUTRAL | R_SEGMENT_ALIGNRIGHT | R_SEGMENT_ICONONLY, R_SEGMENT_NEUTRAL | R_SEGMENT_ICONONLY);
			ctrl_fitsegments (hwnd, IDC_THEME_SYSTEM, IDC_THEME_DARK);
		}
	}

	if (GetWindowRect (GetDlgItem (hwnd, IDC_THEME_SYSTEM), &switch_rect))
	{
		MapWindowPoints (HWND_DESKTOP, hwnd, (PPOINT)&switch_rect, 2);

		for (ULONG_PTR i = 0; i < RTL_NUMBER_OF (row_ids); i++)
		{
			hctrl = row_ids[i][1] ? GetDlgItem (hwnd, row_ids[i][1]) : NULL;

			if (hctrl && GetWindowRect (hctrl, &rect))
			{
				MapWindowPoints (HWND_DESKTOP, hwnd, (PPOINT)&rect, 2);

				SetWindowPos (hctrl, NULL, switch_rect.left, rect.top, rect.right - switch_rect.left, r_calc_rectheight (&rect), SWP_NOZORDER | SWP_NOACTIVATE);
			}

			hctrl = GetDlgItem (hwnd, row_ids[i][0]);

			if (hctrl && GetWindowRect (hctrl, &rect))
			{
				MapWindowPoints (HWND_DESKTOP, hwnd, (PPOINT)&rect, 2);

				SetWindowPos (hctrl, NULL, 0, 0, max (switch_rect.left - rect.left - r_dc_getdpi (4, r_dc_getwindowdpi (hwnd)), 0), r_calc_rectheight (&rect), SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
			}
		}
	}

	options_interface_fitlanguagelist (hwnd);

	options_interface_placebylanguage (hwnd, IDC_USERRULES_VIEW_HINT, IDC_USERRULES_VIEW);

	r_ctrl_checkradio (hwnd, IDC_THEME_SYSTEM, IDC_THEME_DARK, IDC_THEME_SYSTEM + r_calc_clamp (mainwnd_theme_getmode (), THEME_MODE_SYSTEM, THEME_MODE_DARK));

	// high contrast: light whatever it says (r_theme_isenabled), the choice is kept for later
	is_enabled = !r_theme_ishighcontrast ();

	for (INT id = IDC_THEME_SYSTEM; id <= IDC_THEME_DARK; id++)
		r_ctrl_enable (hwnd, id, is_enabled);

	ctrl_settabstopsegments (hwnd, IDC_THEME_SYSTEM, IDC_THEME_DARK);
	ctrl_redrawsegments (hwnd, IDC_THEME_SYSTEM, IDC_THEME_DARK);
}

VOID options_interface_init (
	_In_ HWND hwnd
)
{
	r_ctrl_checkbutton (hwnd, IDC_ALWAYSONTOP_CHK, r_config_getboolean (CFG_ALWAYS_ON_TOP, FALSE, NULL));
	r_ctrl_checkbutton (hwnd, IDC_EXCLUDEFROMCAPTURE_CHK, r_config_getboolean (CFG_EXCLUDE_FROM_CAPTURE, FALSE, NULL));
	r_ctrl_enable (hwnd, IDC_EXCLUDEFROMCAPTURE_CHK, session_capture_issupported ()); // windows 10 2004+
	r_ctrl_checkbutton (hwnd, IDC_OPTIONSICONS_CHK, options_frame_isicons ());
	options_interface_filltheme (hwnd);
	r_locale_enum (hwnd, IDC_LANGUAGE, 0);
	options_interface_fitlanguagelist (hwnd); // the entries are there now
	options_interface_filluserrulesview (hwnd);
	r_ctrl_checkbutton (hwnd, IDC_SHOWSEARCHBAR_CHK, r_config_getboolean (CFG_SHOW_SEARCH_BAR, TRUE, NULL));


	r_ctrl_checkbutton (hwnd, IDC_CONFIRMEXIT_CHK, r_config_getboolean (CFG_CONFIRM_EXIT2, TRUE, NULL));
	r_ctrl_checkbutton (hwnd, IDC_CONFIRMEXITTIMER_CHK, r_config_getboolean (CFG_CONFIRM_EXIT_TIMER, TRUE, NULL));
	r_ctrl_checkbutton (hwnd, IDC_CONFIRMLOGCLEAR_CHK, options_getconfirmlogclear ());
	r_ctrl_checkbutton (hwnd, IDC_CONFIRMALLOW_CHK, r_config_getboolean (CFG_CONFIRM_ALLOW, TRUE, NULL));
	r_ctrl_checkbutton (hwnd, IDC_CONFIRMMISSINGNONE_CHK, r_config_getboolean (CFG_CONFIRM_MISSING_NONE, TRUE, NULL));
	r_ctrl_checkbutton (hwnd, IDC_CONFIRMUNUSEDNONE_CHK, r_config_getboolean (CFG_CONFIRM_UNUSED_NONE, TRUE, NULL));
	r_ctrl_checkbutton (hwnd, IDC_TRAYICONENABLED_CHK, r_config_getboolean (CFG_TRAY_ICON_ENABLED, TRUE, NULL));
	r_ctrl_checkbutton (hwnd, IDC_TRAYICONSINGLECLICK_CHK, r_config_getboolean (CFG_TRAY_ICON_SINGLE_CLICK, TRUE, NULL));
	r_ctrl_checkbutton (hwnd, IDC_MINIMIZETOTRAY_CHK, r_config_getboolean (CFG_MINIMIZE_TO_TRAY, TRUE, NULL));
	r_ctrl_checkbutton (hwnd, IDC_CLOSETOTRAY_CHK, r_config_getboolean (CFG_CLOSE_TO_TRAY, TRUE, NULL));
	r_ctrl_enable (hwnd, IDC_TRAYICONSINGLECLICK_CHK, r_config_getboolean (CFG_TRAY_ICON_ENABLED, TRUE, NULL));
	r_ctrl_enable (hwnd, IDC_MINIMIZETOTRAY_CHK, r_config_getboolean (CFG_TRAY_ICON_ENABLED, TRUE, NULL));
	r_ctrl_enable (hwnd, IDC_CLOSETOTRAY_CHK, r_config_getboolean (CFG_TRAY_ICON_ENABLED, TRUE, NULL));

	options_security_refreshpage (hwnd);
}

// dialog pixels
static VOID options_interface_movecontrol (
	_In_ HWND hwnd,
	_In_ INT ctrl_id,
	_In_ LONG grow_height,
	_In_ LONG move_y
)
{
	HWND hctrl;
	RECT rect;

	hctrl = GetDlgItem (hwnd, ctrl_id);

	if (!hctrl || !GetWindowRect (hctrl, &rect))
		return;

	MapWindowPoints (HWND_DESKTOP, hwnd, (PPOINT)&rect, 2);

	SetWindowPos (hctrl, NULL, rect.left, rect.top + move_y, r_calc_rectwidth (&rect), r_calc_rectheight (&rect) + grow_height, SWP_NOZORDER | SWP_NOACTIVATE);
}

VOID options_interface_fithighlighting (
	_In_ HWND hwnd
)
{
	HWND hlist;
	RECT window_rect;
	RECT client_rect;
	RECT first_rect;
	RECT last_rect;
	LONG height;
	LONG delta;
	INT count;

	hlist = GetDlgItem (hwnd, IDC_COLORS);

	if (!hlist)
		return;

	count = r_listview_getitemcount (hwnd, IDC_COLORS);

	if (!count)
		return;

	first_rect.left = LVIR_BOUNDS;
	last_rect.left = LVIR_BOUNDS;

	if (!SendMessageW (hlist, LVM_GETITEMRECT, 0, (LPARAM)&first_rect) || !SendMessageW (hlist, LVM_GETITEMRECT, (WPARAM)(count - 1), (LPARAM)&last_rect))
		return;

	GetWindowRect (hlist, &window_rect);
	GetClientRect (hlist, &client_rect);

	// the rows plus the border (window minus client, the scroll bar is below or beside it)
	height = (last_rect.bottom - first_rect.top) + (r_calc_rectheight (&window_rect) - r_calc_rectheight (&client_rect));
	delta = height - r_calc_rectheight (&window_rect);

	if (!delta)
		return;

	MapWindowPoints (HWND_DESKTOP, hwnd, (PPOINT)&window_rect, 2);

	SetWindowPos (hlist, NULL, 0, 0, r_calc_rectwidth (&window_rect), height, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);

	options_interface_movecontrol (hwnd, IDC_COLORSTYLE_HINT, 0, delta);
	options_interface_movecontrol (hwnd, IDC_COLORSTYLE, 0, delta);
	options_interface_movecontrol (hwnd, IDC_COLORS_HINT, 0, delta);
	options_interface_movecontrol (hwnd, IDC_COLORS_HIGHCONTRAST_HINT, 0, delta);
	options_interface_movecontrol (hwnd, IDC_TITLE_HIGHLIGHTING, delta, 0);
}

VOID options_interface_showhighcontrasthint (
	_In_ HWND hwnd
)
{
	HWND hhint;
	HWND hcolors_hint;
	RECT hint_rect;
	RECT colors_hint_rect;
	BOOLEAN is_visible;
	BOOLEAN is_show;
	LONG height;

	hhint = GetDlgItem (hwnd, IDC_COLORS_HIGHCONTRAST_HINT);
	hcolors_hint = GetDlgItem (hwnd, IDC_COLORS_HINT);

	if (!hhint || !hcolors_hint)
		return;

	// the own style, the page itself can be hidden
	is_visible = (GetWindowLongPtrW (hhint, GWL_STYLE) & WS_VISIBLE) != 0;
	is_show = r_theme_ishighcontrast ();

	if (is_visible == is_show)
		return;

	GetWindowRect (hhint, &hint_rect);
	GetWindowRect (hcolors_hint, &colors_hint_rect);

	height = hint_rect.bottom - colors_hint_rect.bottom;

	ShowWindow (hhint, is_show ? SW_SHOWNA : SW_HIDE);

	options_interface_movecontrol (hwnd, IDC_TITLE_HIGHLIGHTING, is_show ? height : -height, 0);

	InvalidateRect (hwnd, NULL, TRUE);
}

VOID options_interface_fillcolorstyle (
	_In_ HWND hwnd
)
{
	r_wnd_sendmessage (hwnd, IDC_COLORSTYLE, CB_RESETCONTENT, 0, 0);

	r_combobox_insertitem (hwnd, IDC_COLORSTYLE, 0, r_locale_getstring (IDS_COLORSTYLE_ROW), 0);
	r_combobox_insertitem (hwnd, IDC_COLORSTYLE, 1, r_locale_getstring (IDS_COLORSTYLE_STRIPES), 1);

	r_combobox_setcurrentitem (hwnd, IDC_COLORSTYLE, r_config_getboolean (CFG_HIGHLIGHT_STRIPES, FALSE, NULL) ? 1 : 0);
}

VOID options_interface_placecolorstyle (
	_In_ HWND hwnd
)
{
	options_interface_placebylanguage (hwnd, IDC_COLORSTYLE_HINT, IDC_COLORSTYLE);
}

VOID options_interface_inithighlighting (
	_In_ HWND hwnd
)
{
	PITEM_COLOR ptr_clr = NULL;
	ULONG_PTR enum_key = 0;
	LONG icon_id;
	INT item_id = 0;

	r_listview_setstyle (hwnd, IDC_COLORS, LVS_EX_DOUBLEBUFFER | LVS_EX_FULLROWSELECT | LVS_EX_INFOTIP | LVS_EX_LABELTIP | LVS_EX_CHECKBOXES, FALSE);

	listview_setview (hwnd, IDC_COLORS);

	r_listview_deleteallitems (hwnd, IDC_COLORS);
	r_listview_deleteallcolumns (hwnd, IDC_COLORS);

	r_listview_addcolumn (hwnd, IDC_COLORS, LV_COLUMN_COLORS_NAME, L"", 0, LVCFMT_LEFT);

	listview_setfitlastcolumn (hwnd, IDC_COLORS);

	icon_id = icons_getdefaultapp_id (DATA_APP_REGULAR);

	listview_lock (hwnd, IDC_COLORS);

	while (r_obj_enumhashtable (g_colors_table, (PVOID_PTR)&ptr_clr, NULL, &enum_key))
	{
		ptr_clr->new_clr = r_config_getulong (ptr_clr->config_value->buffer, ptr_clr->default_clr, CFG_SECTION_COLORS);

		r_listview_additem (hwnd, IDC_COLORS, item_id, r_locale_getstring (ptr_clr->locale_id), icon_id, I_GROUPIDNONE, (LPARAM)ptr_clr);
		r_listview_setitemcheck (hwnd, IDC_COLORS, item_id, r_config_getboolean (ptr_clr->config_name->buffer, ptr_clr->is_enabled, CFG_SECTION_COLORS));

		item_id += 1;
	}

	listview_unlock (hwnd, IDC_COLORS);

	options_interface_fillcolorstyle (hwnd);

	options_interface_fithighlighting (hwnd);
	options_interface_showhighcontrasthint (hwnd);
}

VOID options_interface_redrawmainlist ()
{
	PITEM_TAB_CONTEXT tab_context;
	HWND hmain;

	hmain = app_frame_gethwnd ();

	if (!hmain)
		return;

	tab_context = listview_getcontext (hmain, INT_ERROR);

	if (tab_context)
		r_listview_redraw (hmain, tab_context->listview_id);
}

VOID options_interface_colorstyle_checkmenu (
	_In_opt_ HMENU hmenu
)
{
	UINT check_id;

	if (!hmenu)
		return;

	check_id = r_config_getboolean (CFG_HIGHLIGHT_STRIPES, FALSE, NULL) ? IDM_COLORSTYLE_STRIPES : IDM_COLORSTYLE_ROW;

	CheckMenuRadioItem (hmenu, IDM_COLORSTYLE_ROW, IDM_COLORSTYLE_STRIPES, check_id, MF_BYCOMMAND);
}

VOID options_interface_colorstyle_set (
	_In_ BOOLEAN is_stripes
)
{
	HWND hoptions;
	HWND hpage;
	HWND hmain;

	// the default leaves no key behind
	if (is_stripes)
	{
		r_config_setboolean (CFG_HIGHLIGHT_STRIPES, TRUE, NULL);
	}
	else
	{
		r_config_setstring (CFG_HIGHLIGHT_STRIPES, NULL, NULL);
	}

	hmain = app_frame_gethwnd ();

	if (hmain)
		options_interface_colorstyle_checkmenu (GetMenu (hmain));

	// the pages are the direct children of the options window
	hoptions = options_frame_getwindow ();

	if (hoptions)
	{
		for (hpage = GetWindow (hoptions, GW_CHILD); hpage; hpage = GetWindow (hpage, GW_HWNDNEXT))
		{
			if (!GetDlgItem (hpage, IDC_COLORSTYLE))
				continue;

			r_combobox_setcurrentitem (hpage, IDC_COLORSTYLE, is_stripes ? 1 : 0);
			r_listview_redraw (hpage, IDC_COLORS);
		}
	}

	options_interface_redrawmainlist ();
}

VOID options_interface_choosecolor (
	_In_ HWND hwnd,
	_In_ LPNMITEMACTIVATE lpnmlv
)
{
	PITEM_COLOR ptr_clr = NULL, ptr_clr_crnt;
	CHOOSECOLOR cc = {0};
	COLORREF cust[0x10] = {0};
	ULONG_PTR enum_key = 0, index = 0;

	if (lpnmlv->iItem == INT_ERROR || lpnmlv->hdr.idFrom != IDC_COLORS)
		return;

	ptr_clr_crnt = (PITEM_COLOR)r_listview_getitemlparam (hwnd, (INT)(INT_PTR)lpnmlv->hdr.idFrom, lpnmlv->iItem);

	if (!ptr_clr_crnt)
		return;

	while (r_obj_enumhashtable (g_colors_table, (PVOID_PTR)&ptr_clr, NULL, &enum_key))
	{
		if (index >= RTL_NUMBER_OF (cust))
			break;

		cust[index++] = ptr_clr->default_clr;
	}

	cc.lStructSize = sizeof (CHOOSECOLOR);
	cc.Flags = CC_RGBINIT | CC_FULLOPEN;
	cc.hwndOwner = hwnd;
	cc.lpCustColors = cust;
	cc.rgbResult = ptr_clr_crnt->new_clr;

	if (ChooseColorW (&cc))
	{
		ptr_clr_crnt->new_clr = cc.rgbResult;

		r_config_setulong (ptr_clr_crnt->config_value->buffer, cc.rgbResult, CFG_SECTION_COLORS);

		r_listview_redraw (hwnd, IDC_COLORS);

		options_interface_redrawmainlist ();
	}
}

#define COLORS_MENU_CHANGE 1
#define COLORS_MENU_RESET 2

BOOLEAN options_interface_showcolorsmenu (
	_In_ HWND hwnd,
	_In_ HWND hlist,
	_In_ LPARAM lparam
)
{
	NMITEMACTIVATE nmia = {0};
	LVHITTESTINFO lvhi = {0};
	WCHAR buffer[128];
	PITEM_COLOR ptr_clr;
	HMENU hmenu;
	POINT point;
	RECT rect;
	INT item_id;
	INT command_id;

	if (lparam == -1)
	{
		item_id = (INT)SendMessageW (hlist, LVM_GETNEXTITEM, (WPARAM)-1, LVNI_FOCUSED);

		if (item_id == INT_ERROR)
			item_id = (INT)SendMessageW (hlist, LVM_GETNEXTITEM, (WPARAM)-1, LVNI_SELECTED);

		if (item_id == INT_ERROR)
			return FALSE;

		rect.left = LVIR_LABEL;

		if (!SendMessageW (hlist, LVM_GETITEMRECT, (WPARAM)item_id, (LPARAM)&rect))
			return FALSE;

		point.x = rect.left;
		point.y = rect.bottom;

		ClientToScreen (hlist, &point);
	}
	else
	{
		point.x = GET_X_LPARAM (lparam);
		point.y = GET_Y_LPARAM (lparam);

		lvhi.pt = point;

		ScreenToClient (hlist, &lvhi.pt);

		item_id = (INT)SendMessageW (hlist, LVM_HITTEST, 0, (LPARAM)&lvhi);

		if (item_id == INT_ERROR)
			return FALSE;
	}

	ptr_clr = (PITEM_COLOR)r_listview_getitemlparam (hwnd, IDC_COLORS, item_id);

	if (!ptr_clr)
		return FALSE;

	r_listview_setitemstate (hwnd, IDC_COLORS, item_id, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);

	hmenu = CreatePopupMenu ();

	if (!hmenu)
		return FALSE;

	r_str_printf (buffer, RTL_NUMBER_OF (buffer), L"%s\u2026", r_locale_getstring (IDS_COLOR_CHANGE));
	r_menu_additem (hmenu, COLORS_MENU_CHANGE, buffer);
	r_menu_additem (hmenu, COLORS_MENU_RESET, r_locale_getstring (IDS_RESET));

	SetMenuDefaultItem (hmenu, COLORS_MENU_CHANGE, FALSE);

	r_menu_enableitem (hmenu, COLORS_MENU_RESET, FALSE, ptr_clr->new_clr != ptr_clr->default_clr);

	command_id = r_menu_popup (hmenu, hwnd, &point, FALSE);

	DestroyMenu (hmenu);

	if (command_id == COLORS_MENU_CHANGE)
	{
		nmia.hdr.hwndFrom = hlist;
		nmia.hdr.idFrom = IDC_COLORS;
		nmia.hdr.code = NM_DBLCLK;
		nmia.iItem = item_id;

		options_interface_choosecolor (hwnd, &nmia);
	}
	else if (command_id == COLORS_MENU_RESET)
	{
		ptr_clr->new_clr = ptr_clr->default_clr;

		r_config_setstring (ptr_clr->config_value->buffer, NULL, CFG_SECTION_COLORS);

		r_listview_redraw (hwnd, IDC_COLORS);

		options_interface_redrawmainlist ();
	}

	return TRUE;
}

VOID options_interface_ontrayicon (
	_In_ HWND hwnd,
	_In_ INT ctrl_id
)
{
	BOOLEAN is_checked;
	HWND hmain;

	is_checked = r_ctrl_isbuttonchecked (hwnd, ctrl_id);

	r_config_setboolean (CFG_TRAY_ICON_ENABLED, is_checked, NULL);

	r_ctrl_enable (hwnd, IDC_TRAYICONSINGLECLICK_CHK, is_checked);
	r_ctrl_enable (hwnd, IDC_MINIMIZETOTRAY_CHK, is_checked);
	r_ctrl_enable (hwnd, IDC_CLOSETOTRAY_CHK, is_checked);

	hmain = app_frame_gethwnd ();

	if (hmain)
	{
		r_tray_toggle (hmain, &GUID_TrayIcon, is_checked);

		// close/minimize to tray check IsTrayIconEnabled directly (app_frame.c, WM_SIZE and
		// WM_SYSCOMMAND), so hiding the tray icon cannot strand the window; only make sure it
		// is visible in case it was already hidden
		if (!is_checked && !r_wnd_isvisible (hmain, FALSE))
			ShowWindow (hmain, SW_SHOW);
	}
}
