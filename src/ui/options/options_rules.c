// Copyright (c) 2027 Bolle - https://github.com/Bolle1987
// simplewall: Copyright (c) 2016-2026 Henry++

#include "lib/routine.h"
#include "ui/options/options_rules.h"
#include "res/resource.h"
#include "app/app_frame.h"
#include "app/messagebox.h"
#include "core/config_keys.h"
#include "ui/config.h"
#include "ui/options/options.h"
#include "ui/options/options_security.h"

VOID options_rules_init (
	_In_ HWND hwnd
)
{
	HWND htip;

	r_ctrl_checkbutton (hwnd, IDC_RULE_BLOCKOUTBOUND, r_config_getboolean (CFG_BLOCK_OUTBOUND_CONNECTIONS, TRUE, NULL));
	r_ctrl_checkbutton (hwnd, IDC_RULE_BLOCKINBOUND, r_config_getboolean (CFG_BLOCK_INBOUND_CONNECTIONS, TRUE, NULL));
	r_ctrl_checkbutton (hwnd, IDC_RULE_ALLOWLOOPBACK, r_config_getboolean (CFG_ALLOW_LOOPBACK_CONNECTIONS, TRUE, NULL));
	r_ctrl_checkbutton (hwnd, IDC_RULE_ALLOW6TO4, r_config_getboolean (CFG_ALLOW_IPV6, TRUE, NULL));
	r_ctrl_checkbutton (hwnd, IDC_USESTEALTHMODE_CHK, r_config_getboolean (CFG_USE_STEALTH_MODE, TRUE, NULL));
	r_ctrl_checkbutton (hwnd, IDC_INSTALLBOOTTIMEFILTERS_CHK, r_config_getboolean (CFG_INSTALL_BOOTTIME_FILTERS, TRUE, NULL));
	r_ctrl_checkbutton (hwnd, IDC_INSTALLBOOTTIMEOUTBOUND_CHK, r_config_getboolean (CFG_INSTALL_BOOTTIME_OUTBOUND_BLOCK, FALSE, NULL));
	r_ctrl_checkbutton (hwnd, IDC_USECERTIFICATES_CHK, r_config_getboolean (CFG_CERTIFICATES_ENABLED, TRUE, NULL));
	r_ctrl_checkbutton (hwnd, IDC_USEHASHES_CHK, r_config_getboolean (CFG_HASHES_ENABLED, FALSE, NULL));
	r_ctrl_checkbutton (hwnd, IDC_USEAPPMONITOR_CHK, r_config_getboolean (CFG_ENABLE_APP_MONITOR, FALSE, NULL));

	options_fillappmonitoraction (hwnd);

	// the filters always pause with the protection; the box only says so
	r_ctrl_checkbutton (hwnd, IDC_FILTERSOFF_FILTERS_CHK, TRUE);
	r_ctrl_checkbutton (hwnd, IDC_FILTERSOFF_AUTORULES_CHK, r_config_getboolean (CFG_FILTERS_OFF_PAUSE_AUTO_RULES, TRUE, NULL));
	r_ctrl_checkbutton (hwnd, IDC_FILTERSOFF_APPMONITOR_CHK, r_config_getboolean (CFG_FILTERS_OFF_PAUSE_APP_MONITOR, TRUE, NULL));
	r_ctrl_checkbutton (hwnd, IDC_FILTERSOFF_NEWAPPS_CHK, r_config_getboolean (CFG_FILTERS_OFF_SKIP_NEW_APPS, TRUE, NULL));

	r_ctrl_checkbutton (hwnd, IDC_HIDELOOPBACKCONNECTIONS_CHK, r_config_getboolean (CFG_HIDE_LOOPBACK_CONNECTIONS, FALSE, NULL));
	r_ctrl_checkbutton (hwnd, IDC_USENETWORKRESOLUTION_CHK, r_config_getboolean (CFG_NETWORK_RESOLUTIONS_ENABLED, TRUE, NULL));
	r_ctrl_checkbutton (hwnd, IDC_NETWORKMONITOR_CHK, r_config_getboolean (CFG_NETWORK_MONITOR_ENABLED, TRUE, NULL));
	r_ctrl_checkbutton (hwnd, IDC_USEOCSP_CHK, r_config_getboolean (CFG_OCSP_ENABLED, FALSE, NULL));
	r_ctrl_enable (hwnd, IDC_USEOCSP_CHK, r_config_getboolean (CFG_CERTIFICATES_ENABLED, TRUE, NULL));
	r_ctrl_checkbutton (hwnd, IDC_SAVEAPPSWITHENVIRONMENT_CHK, r_config_getboolean (CFG_SAVE_APPS_WITH_ENVIRONMENT, TRUE, NULL));
	r_ctrl_checkbutton (hwnd, IDC_DISABLEINTERNALRULES_CHK, r_config_getboolean (CFG_INTERNAL_RULES_DISABLED, FALSE, NULL));

	options_security_refreshpage (hwnd);

	// once per page ("Reset all" runs this again with the options open)
	if (GetPropW (hwnd, OPTIONS_PROP_TIPS))
		return;

	htip = r_ctrl_createtip (hwnd);

	if (!htip)
		return;

	SetPropW (hwnd, OPTIONS_PROP_TIPS, htip);

	r_ctrl_settiptext (htip, hwnd, IDC_RULE_BLOCKOUTBOUND, LPSTR_TEXTCALLBACK);
	r_ctrl_settiptext (htip, hwnd, IDC_RULE_BLOCKINBOUND, LPSTR_TEXTCALLBACK);
	r_ctrl_settiptext (htip, hwnd, IDC_RULE_ALLOWLOOPBACK, LPSTR_TEXTCALLBACK);
	r_ctrl_settiptext (htip, hwnd, IDC_RULE_ALLOW6TO4, LPSTR_TEXTCALLBACK);

	r_ctrl_settiptext (htip, hwnd, IDC_USESTEALTHMODE_CHK, LPSTR_TEXTCALLBACK);
	r_ctrl_settiptext (htip, hwnd, IDC_INSTALLBOOTTIMEFILTERS_CHK, LPSTR_TEXTCALLBACK);
	r_ctrl_settiptext (htip, hwnd, IDC_INSTALLBOOTTIMEOUTBOUND_CHK, LPSTR_TEXTCALLBACK);
	r_ctrl_settiptext (htip, hwnd, IDC_AUTORULEWRITABLE_CHK, LPSTR_TEXTCALLBACK);
	r_ctrl_settiptext (htip, hwnd, IDC_DISABLEINTERNALRULES_CHK, LPSTR_TEXTCALLBACK);
}

VOID options_rules_onboottimeoutbound (
	_In_ HWND hwnd,
	_In_ INT ctrl_id
)
{
	PR_STRING text;
	HWND hmain;
	BOOLEAN is_confirmed;

	// the locale files hold one line per text, so the paragraphs are put together here
	if (r_ctrl_isbuttonchecked (hwnd, ctrl_id))
	{
		text = r_format_string (
			L"%s\r\n\r\n%s",
			r_locale_getstring (IDS_QUESTION_BOOTTIMEOUTBOUND),
			r_locale_getstring (IDS_BOOTTIMEOUTBOUND_RISK)
		);

		is_confirmed = messagebox_confirm (hwnd, r_locale_getstring (IDS_QUESTION_BOOTTIMEOUTBOUND_TITLE), text->buffer, NULL, TRUE);

		r_obj_dereference (text);

		if (!is_confirmed)
		{
			r_ctrl_checkbutton (hwnd, ctrl_id, FALSE);
			return;
		}
	}

	hmain = app_frame_gethwnd ();

	if (hmain)
		config_apply (hmain, hwnd, ctrl_id);
}
