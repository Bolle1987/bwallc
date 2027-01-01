// Copyright (c) 2027 Bolle - https://github.com/Bolle1987

#include "lib/routine.h"
#include "ui/options/options_security.h"
#include "res/resource.h"
#include "app/app_frame.h"
#include "app/messagebox.h"
#include "core/autorule.h"
#include "core/config_keys.h"
#include "ui/config.h"
#include "ui/editor/autoruleui.h"
#include "ui/options/options.h"
#include "ui/options/options_frame.h"
#include "ui/session.h"
#include "ui/theme/theme.h"

VOID options_security_refreshall ();

// BM_SETCHECK / CB_SETCURSEL send no BN_CLICKED / CBN_SELCHANGE, so setting the boxes of all open
// pages from the ini never loops
typedef struct _SECURITY_SETTING
{
	LPWSTR config_key;
	LPWSTR title_id;
	LPWSTR question_id;
	INT ctrl_id;
	INT warn_id; // 0 when it can never be less safe than the default
	BOOLEAN default_value;
	BOOLEAN is_loosen_on;
} SECURITY_SETTING, *PSECURITY_SETTING;

// the order is the one of the page; the monitor action is a combobox (TRUE: revoke access)
static SECURITY_SETTING s_security_settings[] = {
	{CFG_CERTIFICATES_ENABLED, IDS_QUESTION_USECERTIFICATES_TITLE, IDS_QUESTION_USECERTIFICATES_OFF, IDC_USECERTIFICATES_CHK, IDC_USECERTIFICATES_WARN, TRUE, FALSE},
	{CFG_OCSP_ENABLED, IDS_USEOCSP_CHK, NULL, IDC_USEOCSP_CHK, 0, FALSE, FALSE},
	{CFG_HASHES_ENABLED, IDS_USEHASHES_CHK, NULL, IDC_USEHASHES_CHK, 0, FALSE, FALSE},
	{CFG_ENABLE_APP_MONITOR, IDS_USEAPPMONITOR_CHK, NULL, IDC_USEAPPMONITOR_CHK, 0, FALSE, FALSE},
	{CFG_APP_MONITOR_REVOKE_ON_CHANGE, IDS_QUESTION_APPMONITOR_TITLE, IDS_QUESTION_APPMONITOR_REPORT, IDC_APPMONITORACTION, IDC_APPMONITORACTION_WARN, TRUE, FALSE},
	{CFG_AUTO_RULES_WRITABLE_NEEDS_CHECK, IDS_QUESTION_AUTORULEWRITABLE_TITLE, IDS_QUESTION_AUTORULEWRITABLE_OFF, IDC_AUTORULEWRITABLE_CHK, IDC_AUTORULEWRITABLE_WARN, TRUE, FALSE},
	{CFG_USE_STEALTH_MODE, IDS_QUESTION_STEALTHMODE_TITLE, IDS_QUESTION_STEALTHMODE_OFF, IDC_USESTEALTHMODE_CHK, IDC_USESTEALTHMODE_WARN, TRUE, FALSE},
	{CFG_INSTALL_BOOTTIME_FILTERS, IDS_QUESTION_BOOTTIMEFILTERS_TITLE, IDS_QUESTION_BOOTTIMEFILTERS_OFF, IDC_INSTALLBOOTTIMEFILTERS_CHK, IDC_INSTALLBOOTTIMEFILTERS_WARN, TRUE, FALSE},
	{CFG_EXCLUDE_FROM_CAPTURE, IDS_EXCLUDEFROMCAPTURE_CHK, NULL, IDC_EXCLUDEFROMCAPTURE_CHK, 0, FALSE, FALSE},
	{CFG_INTERNAL_RULES_DISABLED, IDS_QUESTION_DISABLEINTERNALRULES_TITLE, IDS_QUESTION_DISABLEINTERNALRULES, IDC_DISABLEINTERNALRULES_CHK, IDC_DISABLEINTERNALRULES_WARN, FALSE, TRUE},
	{CFG_LOCKDOWN_RESET_ON_DISCONNECT, IDS_LOCKDOWNRESETONDISCONNECT_CHK, NULL, IDC_LOCKDOWNRESETONDISCONNECT_CHK, 0, TRUE, TRUE},
};

static PSECURITY_SETTING options_security_find (
	_In_ INT ctrl_id
)
{
	for (ULONG_PTR i = 0; i < RTL_NUMBER_OF (s_security_settings); i++)
	{
		if (s_security_settings[i].ctrl_id == ctrl_id)
			return &s_security_settings[i];
	}

	return NULL;
}

static BOOLEAN options_security_getvalue (
	_In_ PSECURITY_SETTING setting
)
{
	return r_config_getboolean (setting->config_key, setting->default_value, NULL);
}

static BOOLEAN options_security_isloosened (
	_In_ PSECURITY_SETTING setting,
	_In_ BOOLEAN value
)
{
	if (value == setting->default_value || value != setting->is_loosen_on)
		return FALSE;

	if (setting->ctrl_id == IDC_APPMONITORACTION)
		return r_config_getboolean (CFG_HASHES_ENABLED, FALSE, NULL) && r_config_getboolean (CFG_ENABLE_APP_MONITOR, FALSE, NULL);

	return TRUE;
}

static BOOLEAN options_security_ask (
	_In_ HWND hwnd,
	_In_ PSECURITY_SETTING setting
)
{
	if (!setting->question_id)
		return TRUE;

	return messagebox_confirm (hwnd, r_locale_getstring (setting->title_id), r_locale_getstring (setting->question_id), NULL, TRUE);
}

static VOID options_security_apply (
	_In_ PSECURITY_SETTING setting,
	_In_ BOOLEAN value
)
{
	HWND hmain;

	hmain = app_frame_gethwnd ();

	switch (setting->ctrl_id)
	{
		case IDC_USEOCSP_CHK:
		case IDC_APPMONITORACTION:
		case IDC_DISABLEINTERNALRULES_CHK: // takes effect on the next start (IDS_RESTART_REQUIRED)
		{
			r_config_setboolean (setting->config_key, value, NULL);
			break;
		}

		case IDC_EXCLUDEFROMCAPTURE_CHK:
		{
			r_config_setboolean (setting->config_key, value, NULL);

			session_capture_update ();

			break;
		}

		case IDC_AUTORULEWRITABLE_CHK:
		{
			r_config_setboolean (setting->config_key, value, NULL);

			if (hmain && autorule_refreshstatus ())
				autoruleui_refresh (hmain, 0);

			break;
		}

		default:
		{
			if (hmain)
			{
				config_set (hmain, NULL, setting->ctrl_id, value);
			}
			else
			{
				r_config_setboolean (setting->config_key, value, NULL);
			}

			break;
		}
	}
}

static VOID options_security_fitaction (
	_In_ HWND hwnd
);

VOID options_security_refreshpage (
	_In_ HWND hwnd
)
{
	PSECURITY_SETTING setting;
	HWND hwarn;
	BOOLEAN value;

	for (ULONG_PTR i = 0; i < RTL_NUMBER_OF (s_security_settings); i++)
	{
		setting = &s_security_settings[i];

		if (!GetDlgItem (hwnd, setting->ctrl_id))
			continue;

		value = options_security_getvalue (setting);

		if (setting->ctrl_id == IDC_APPMONITORACTION)
		{
			r_combobox_setcurrentitembylparam (hwnd, setting->ctrl_id, (LPARAM)value);
		}
		else
		{
			r_ctrl_checkbutton (hwnd, setting->ctrl_id, value);
		}

		hwarn = setting->warn_id ? GetDlgItem (hwnd, setting->warn_id) : NULL;

		if (hwarn)
			ShowWindow (hwarn, options_security_isloosened (setting, value) ? SW_SHOWNA : SW_HIDE);
	}

	options_security_fitaction (hwnd);

	if (GetDlgItem (hwnd, IDC_USEOCSP_CHK))
		r_ctrl_enable (hwnd, IDC_USEOCSP_CHK, r_config_getboolean (CFG_CERTIFICATES_ENABLED, TRUE, NULL));

	if (GetDlgItem (hwnd, IDC_USEAPPMONITOR_CHK))
		options_updateappmonitor (hwnd);

	if (GetDlgItem (hwnd, IDC_EXCLUDEFROMCAPTURE_CHK))
		r_ctrl_enable (hwnd, IDC_EXCLUDEFROMCAPTURE_CHK, session_capture_issupported ()); // windows 10 2004+

	if (GetDlgItem (hwnd, IDC_INSTALLBOOTTIMEOUTBOUND_CHK))
		r_ctrl_enable (hwnd, IDC_INSTALLBOOTTIMEOUTBOUND_CHK, r_config_getboolean (CFG_INSTALL_BOOTTIME_FILTERS, TRUE, NULL) && r_config_getboolean (CFG_BLOCK_OUTBOUND_CONNECTIONS, TRUE, NULL));
}

// every page of the open options, hidden ones too (they are the direct children of the window)
VOID options_security_refreshall ()
{
	HWND hoptions;
	HWND hpage;

	hoptions = options_frame_getwindow ();

	if (!hoptions)
		return;

	for (hpage = GetWindow (hoptions, GW_CHILD); hpage; hpage = GetWindow (hpage, GW_HWNDNEXT))
		options_security_refreshpage (hpage);
}

// new_val is the state of the clicked box, not the stored value inverted: the box of the other
// page could be out of date
VOID options_security_set (
	_In_ HWND hwnd,
	_In_ INT ctrl_id,
	_In_ BOOLEAN new_val
)
{
	static BOOLEAN is_busy = FALSE; // no second change while the question is open

	PSECURITY_SETTING setting;
	BOOLEAN old_val;

	setting = options_security_find (ctrl_id);

	if (!setting || is_busy)
		return;

	is_busy = TRUE;

	old_val = options_security_getvalue (setting);

	if (new_val != old_val)
	{
		if (!options_security_isloosened (setting, new_val) || options_security_ask (hwnd, setting))
			options_security_apply (setting, new_val);
	}

	options_security_refreshall ();

	is_busy = FALSE;
}

#define SECURITY_PROP_ICON L"bwall_warnicon"
#define SECURITY_PROP_DPI L"bwall_warndpi"
#define SECURITY_PROP_TIP L"bwall_warntip"
#define SECURITY_PROP_WIDTH L"bwall_fullwidth"

static VOID options_security_fitaction (
	_In_ HWND hwnd
)
{
	RECT rect;
	HWND hcombo;
	HWND hwarn;
	LONG dpi_value;
	LONG icon_size;
	LONG gap;
	LONG width;

	hcombo = GetDlgItem (hwnd, IDC_APPMONITORACTION);
	hwarn = GetDlgItem (hwnd, IDC_APPMONITORACTION_WARN);

	if (!hcombo || !hwarn || !GetWindowRect (hcombo, &rect))
		return;

	MapWindowPoints (HWND_DESKTOP, hwnd, (PPOINT)&rect, 2);

	width = (LONG)(LONG_PTR)GetPropW (hcombo, SECURITY_PROP_WIDTH);

	if (!width)
	{
		width = r_calc_rectwidth (&rect);

		SetPropW (hcombo, SECURITY_PROP_WIDTH, (HANDLE)(LONG_PTR)width);
	}

	dpi_value = r_dc_getwindowdpi (hwnd);
	icon_size = r_dc_getdpi (16, dpi_value);
	gap = r_dc_getdpi (4, dpi_value);

	if (r_wnd_getstyle (hwarn, GWL_STYLE) & WS_VISIBLE)
		width -= icon_size + gap;

	SetWindowPos (hcombo, NULL, 0, 0, width, r_calc_rectheight (&rect), SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
	SetWindowPos (hwarn, NULL, rect.left + width + gap, rect.top + (r_calc_rectheight (&rect) - icon_size) / 2, icon_size, icon_size, SWP_NOZORDER | SWP_NOACTIVATE);
}

// the box as wide as its caption needs, so a click on the sign does not switch it
VOID options_security_placewarnings (
	_In_ HWND hwnd
)
{
	PSECURITY_SETTING setting;
	WCHAR text[256];
	RECT rect;
	SIZE size;
	HBITMAP hbitmap;
	HICON hicon;
	HICON hicon_old = NULL;
	HWND hwarn;
	HWND hctrl;
	HWND htip;
	HFONT hfont;
	HGDIOBJ hold_font;
	HDC hdc;
	LONG dpi_value;
	LONG icon_size;
	LONG gap;
	LONG width;
	LONG full_width;
	LONG old_dpi;
	BOOLEAN is_found = FALSE;

	for (ULONG_PTR i = 0; i < RTL_NUMBER_OF (s_security_settings) && !is_found; i++)
		is_found = s_security_settings[i].warn_id && GetDlgItem (hwnd, s_security_settings[i].warn_id);

	if (!is_found)
		return;

	dpi_value = r_dc_getwindowdpi (hwnd);
	icon_size = r_dc_getdpi (16, dpi_value);
	gap = r_dc_getdpi (4, dpi_value);

	hicon = (HICON)GetPropW (hwnd, SECURITY_PROP_ICON);
	old_dpi = (LONG)(LONG_PTR)GetPropW (hwnd, SECURITY_PROP_DPI);

	if (!hicon || old_dpi != dpi_value)
	{
		hicon_old = hicon;
		hicon = NULL;
		hbitmap = NULL;

		if (NT_SUCCESS (r_res_loadimage (r_sys_getimagebase (), L"PNG", MAKEINTRESOURCE (IDP_WARNING), &GUID_ContainerFormatPng, icon_size, icon_size, &hbitmap)) && hbitmap)
		{
			hicon = r_dc_bitmaptoicon (hbitmap, icon_size, icon_size);

			DeleteObject (hbitmap);
		}

		SetPropW (hwnd, SECURITY_PROP_ICON, hicon);
		SetPropW (hwnd, SECURITY_PROP_DPI, (HANDLE)(LONG_PTR)dpi_value);
	}

	htip = (HWND)GetPropW (hwnd, SECURITY_PROP_TIP);

	if (!htip)
	{
		htip = r_ctrl_createtip (hwnd);

		if (htip)
			SetPropW (hwnd, SECURITY_PROP_TIP, htip);
	}

	for (ULONG_PTR i = 0; i < RTL_NUMBER_OF (s_security_settings); i++)
	{
		setting = &s_security_settings[i];

		hwarn = setting->warn_id ? GetDlgItem (hwnd, setting->warn_id) : NULL;
		hctrl = GetDlgItem (hwnd, setting->ctrl_id);

		if (!hwarn || !hctrl || !GetWindowRect (hctrl, &rect))
			continue;

		MapWindowPoints (HWND_DESKTOP, hwnd, (PPOINT)&rect, 2);

		if (hicon)
			SendMessageW (hwarn, STM_SETIMAGE, IMAGE_ICON, (LPARAM)hicon);

		// the template width, kept for a longer caption after a language change; in pixels of the
		// dpi the signs were last placed for
		full_width = (LONG)(LONG_PTR)GetPropW (hctrl, SECURITY_PROP_WIDTH);

		if (!full_width)
		{
			full_width = r_calc_rectwidth (&rect);
		}
		else if (old_dpi && old_dpi != dpi_value)
		{
			full_width = MulDiv (full_width, dpi_value, old_dpi);
		}

		SetPropW (hctrl, SECURITY_PROP_WIDTH, (HANDLE)(LONG_PTR)full_width);

		if (setting->ctrl_id == IDC_APPMONITORACTION)
		{
			options_security_fitaction (hwnd);
		}
		else
		{
			width = full_width;
			text[0] = UNICODE_NULL;

			if (GetWindowTextW (hctrl, text, RTL_NUMBER_OF (text)))
			{
				hdc = GetDC (hctrl);

				if (hdc)
				{
					hfont = (HFONT)SendMessageW (hctrl, WM_GETFONT, 0, 0);
					hold_font = hfont ? SelectObject (hdc, hfont) : NULL;

					// the box, the space after it, the caption and a little room
					if (GetTextExtentPoint32W (hdc, text, lstrlenW (text), &size))
						width = r_dc_getsystemmetrics (SM_CXMENUCHECK, dpi_value) + r_dc_getdpi (8, dpi_value) + size.cx;

					if (hold_font)
						SelectObject (hdc, hold_font);

					ReleaseDC (hctrl, hdc);
				}
			}

			width = min (width, full_width - icon_size - gap);

			SetWindowPos (hctrl, NULL, 0, 0, width, r_calc_rectheight (&rect), SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);

			SetWindowPos (hwarn, NULL, rect.left + width + gap, rect.top + (r_calc_rectheight (&rect) - icon_size) / 2, icon_size, icon_size, SWP_NOZORDER | SWP_NOACTIVATE);
		}

		if (htip)
		{
			TTTOOLINFOW tool_info = {0};

			// added once per sign (TTM_DELTOOL of one that is not there does nothing)
			tool_info.cbSize = sizeof (tool_info);
			tool_info.hwnd = hwnd;
			tool_info.uId = (UINT_PTR)hwarn;

			SendMessageW (htip, TTM_DELTOOL, 0, (LPARAM)&tool_info);

			r_ctrl_settiptext (htip, hwnd, setting->warn_id, LPSTR_TEXTCALLBACK);
		}
	}

	if (hicon_old)
		DestroyIcon (hicon_old);
}

VOID options_security_destroywarnings (
	_In_ HWND hwnd
)
{
	HICON hicon;
	HWND hctrl;

	hicon = (HICON)RemovePropW (hwnd, SECURITY_PROP_ICON);

	if (hicon)
		DestroyIcon (hicon);

	RemovePropW (hwnd, SECURITY_PROP_DPI);
	RemovePropW (hwnd, SECURITY_PROP_TIP);

	for (ULONG_PTR i = 0; i < RTL_NUMBER_OF (s_security_settings); i++)
	{
		hctrl = GetDlgItem (hwnd, s_security_settings[i].ctrl_id);

		if (hctrl)
			RemovePropW (hctrl, SECURITY_PROP_WIDTH);
	}
}

VOID options_security_init (
	_In_ HWND hwnd
)
{
	HWND htip;

	options_fillappmonitoraction (hwnd);

	options_security_refreshpage (hwnd);

	options_localizepage (hwnd, IDD_OPTIONS_SECURITY);

	if (GetPropW (hwnd, OPTIONS_PROP_TIPS))
		return;

	htip = r_ctrl_createtip (hwnd);

	if (!htip)
		return;

	SetPropW (hwnd, OPTIONS_PROP_TIPS, htip);

	r_ctrl_settiptext (htip, hwnd, IDC_AUTORULEWRITABLE_CHK, LPSTR_TEXTCALLBACK);
	r_ctrl_settiptext (htip, hwnd, IDC_USESTEALTHMODE_CHK, LPSTR_TEXTCALLBACK);
	r_ctrl_settiptext (htip, hwnd, IDC_INSTALLBOOTTIMEFILTERS_CHK, LPSTR_TEXTCALLBACK);
	r_ctrl_settiptext (htip, hwnd, IDC_DISABLEINTERNALRULES_CHK, LPSTR_TEXTCALLBACK);
	r_ctrl_settiptext (htip, hwnd, IDC_LOCKDOWNRESETONDISCONNECT_CHK, LPSTR_TEXTCALLBACK);
}

VOID options_security_placeintro (
	_In_ HWND hwnd
)
{
	RECT title_rect;
	RECT rect;
	HWND hintro;
	HWND htitle;

	hintro = GetDlgItem (hwnd, IDC_SECURITY_HINT);
	htitle = GetDlgItem (hwnd, IDC_TITLE_PROTECTION_STRENGTHEN);

	if (!hintro || !htitle || !GetWindowRect (hintro, &rect) || !GetWindowRect (htitle, &title_rect))
		return;

	MapWindowPoints (HWND_DESKTOP, hwnd, (PPOINT)&rect, 2);
	MapWindowPoints (HWND_DESKTOP, hwnd, (PPOINT)&title_rect, 2);

	rect.left = title_rect.left + theme_getgroupheadingleft (htitle);

	SetWindowPos (hintro, NULL, rect.left, rect.top, r_calc_rectwidth (&rect), r_calc_rectheight (&rect), SWP_NOZORDER | SWP_NOACTIVATE);
}

VOID options_security_placerestarthint (
	_In_ HWND hwnd
)
{
	RECT check_rect;
	RECT rect;
	HWND hcheck;
	HWND hhint;

	hcheck = GetDlgItem (hwnd, IDC_DISABLEINTERNALRULES_CHK);
	hhint = GetDlgItem (hwnd, IDC_DISABLEINTERNALRULES_RESTART);

	if (!hcheck || !hhint || !GetWindowRect (hhint, &rect) || !GetWindowRect (hcheck, &check_rect))
		return;

	MapWindowPoints (HWND_DESKTOP, hwnd, (PPOINT)&rect, 2);
	MapWindowPoints (HWND_DESKTOP, hwnd, (PPOINT)&check_rect, 2);

	rect.left = check_rect.left + theme_getchecktextoffset (hcheck);

	SetWindowPos (hhint, NULL, rect.left, rect.top, r_calc_rectwidth (&rect), r_calc_rectheight (&rect), SWP_NOZORDER | SWP_NOACTIVATE);
}
