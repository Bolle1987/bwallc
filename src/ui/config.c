// Copyright (c) 2027 Bolle - https://github.com/Bolle1987
// simplewall: Copyright (c) 2016-2026 Henry++

#include "lib/routine.h"
#include "ui/config.h"
#include "res/resource.h"
#include "app/autorun.h"
#include "app/main.h"
#include "app/skipuac.h"
#include "core/autorule.h"
#include "core/config_keys.h"
#include "core/filemonitor.h"
#include "core/filtersoff.h"
#include "core/model.h"
#include "core/state.h"
#include "wfp/wfp.h"
#include "ui/options/options_interface.h"
#include "ui/options/options_security.h"
#include "ui/userrules.h"
#include "ui/workitems.h"

VOID config_set (
	_In_ HWND hwnd,
	_In_opt_ HWND hoptions,
	_In_ INT ctrl_id,
	_In_ BOOLEAN new_val
)
{
	HMENU hmenu;
	BOOLEAN is_enabled;

	hmenu = GetMenu (hwnd);

	if (!hmenu)
		return;

	switch (ctrl_id)
	{
		case IDC_LOADONSTARTUP_CHK:
		case IDM_LOADONSTARTUP_CHK:
		{
			autorun_enable (hoptions ? hoptions : hwnd, new_val);

			is_enabled = autorun_isenabled ();

			r_menu_checkitem (hmenu, IDM_LOADONSTARTUP_CHK, 0, MF_BYCOMMAND, is_enabled);

			if (hoptions)
				r_ctrl_checkbutton (hoptions, IDC_LOADONSTARTUP_CHK, is_enabled);

			break;
		}

		case IDC_STARTMINIMIZED_CHK:
		case IDM_STARTMINIMIZED_CHK:
		{
			r_config_setboolean (CFG_START_MINIMIZED, new_val, NULL);

			r_menu_checkitem (hmenu, IDM_STARTMINIMIZED_CHK, 0, MF_BYCOMMAND, new_val);

			break;
		}

		case IDC_SKIPUACWARNING_CHK:
		case IDM_SKIPUACWARNING_CHK:
		{
			skipuac_enable (hoptions ? hoptions : hwnd, new_val);

			is_enabled = skipuac_isenabled ();

			r_menu_checkitem (hmenu, IDM_SKIPUACWARNING_CHK, 0, MF_BYCOMMAND, is_enabled);

			if (hoptions)
				r_ctrl_checkbutton (hoptions, IDC_SKIPUACWARNING_CHK, is_enabled);

			break;
		}

		case IDC_PURGEMISSINGAPPSONSTARTUP_CHK:
		{
			r_config_setboolean (CFG_PURGE_MISSING_APPS_ON_STARTUP, new_val, NULL);

			if (hoptions)
				r_ctrl_checkbutton (hoptions, IDC_PURGEMISSINGAPPSONSTARTUP_CHK, new_val);

			break;
		}

		case IDC_PURGEMISSINGUWPONSTARTUP_CHK:
		{
			r_config_setboolean (CFG_PURGE_MISSING_UWP_ON_STARTUP, new_val, NULL);

			if (hoptions)
				r_ctrl_checkbutton (hoptions, IDC_PURGEMISSINGUWPONSTARTUP_CHK, new_val);

			break;
		}

		case IDC_PURGEMISSINGSERVICESONSTARTUP_CHK:
		{
			r_config_setboolean (CFG_PURGE_MISSING_SERVICES_ON_STARTUP, new_val, NULL);

			if (hoptions)
				r_ctrl_checkbutton (hoptions, IDC_PURGEMISSINGSERVICESONSTARTUP_CHK, new_val);

			break;
		}

		case IDC_ENABLEFILTERSONSTARTUP_CHK:
		case IDM_ENABLEFILTERSONSTARTUP_CHK:
		{
			r_config_setboolean (CFG_ENABLE_FILTERS_ON_STARTUP, new_val, NULL);

			r_menu_checkitem (hmenu, IDM_ENABLEFILTERSONSTARTUP_CHK, 0, MF_BYCOMMAND, new_val);

			if (hoptions)
				r_ctrl_checkbutton (hoptions, IDC_ENABLEFILTERSONSTARTUP_CHK, new_val);

			break;
		}

		case IDC_LOCKDOWNRESETONDISCONNECT_CHK:
		{
			r_config_setboolean (CFG_LOCKDOWN_RESET_ON_DISCONNECT, new_val, NULL);

			break;
		}

		case IDC_RULE_BLOCKOUTBOUND:
		{
			r_config_setboolean (CFG_BLOCK_OUTBOUND_CONNECTIONS, new_val, NULL);

			break;
		}

		case IDC_RULE_BLOCKINBOUND:
		{
			r_config_setboolean (CFG_BLOCK_INBOUND_CONNECTIONS, new_val, NULL);

			break;
		}

		case IDC_RULE_ALLOWLOOPBACK:
		{
			r_config_setboolean (CFG_ALLOW_LOOPBACK_CONNECTIONS, new_val, NULL);

			break;
		}

		case IDC_RULE_ALLOW6TO4:
		{
			r_config_setboolean (CFG_ALLOW_IPV6, new_val, NULL);

			break;
		}

		case IDC_USESTEALTHMODE_CHK:
		{
			r_config_setboolean (CFG_USE_STEALTH_MODE, new_val, NULL);
			break;
		}

		case IDC_INSTALLBOOTTIMEFILTERS_CHK:
		{
			r_config_setboolean (CFG_INSTALL_BOOTTIME_FILTERS, new_val, NULL);

			break;
		}

		case IDC_INSTALLBOOTTIMEOUTBOUND_CHK:
		{
			r_config_setboolean (CFG_INSTALL_BOOTTIME_OUTBOUND_BLOCK, new_val, NULL);
			break;
		}

		case IDC_USECERTIFICATES_CHK:
		{
			PITEM_APP ptr_app = NULL;
			ULONG_PTR enum_key = 0;

			r_config_setboolean (CFG_CERTIFICATES_ENABLED, new_val, NULL);

			if (new_val)
			{
				r_queuedlock_acquireshared (&lock_apps);

				while (r_obj_enumhashtablepointer (g_apps_table, (PVOID_PTR)&ptr_app, NULL, &enum_key))
				{
					workitems_getfileinformation (ptr_app->real_path, ptr_app->app_hash, ptr_app->type);
				}

				r_queuedlock_releaseshared (&lock_apps);
			}

			break;
		}

		case IDC_AUTOREMOVEUNUSED_CHK:
		{
			r_config_setboolean (CFG_AUTO_REMOVE_UNUSED_APPS, new_val, NULL);

			break;
		}

		case IDC_USEHASHES_CHK:
		{
			PITEM_APP ptr_app = NULL;
			ULONG_PTR enum_key = 0;

			r_config_setboolean (CFG_HASHES_ENABLED, new_val, NULL);

			if (new_val)
			{
				r_queuedlock_acquireshared (&lock_apps);

				while (r_obj_enumhashtablepointer (g_apps_table, (PVOID_PTR)&ptr_app, NULL, &enum_key))
				{
					workitems_getfileinformation (ptr_app->real_path, ptr_app->app_hash, ptr_app->type);
				}

				r_queuedlock_releaseshared (&lock_apps);
			}

			break;
		}

		case IDC_USENETWORKRESOLUTION_CHK:
		{
			r_config_setboolean (CFG_NETWORK_RESOLUTIONS_ENABLED, new_val, NULL);

			break;
		}

		case IDC_USEAPPMONITOR_CHK:
		{
			r_config_setboolean (CFG_ENABLE_APP_MONITOR, new_val, NULL);

			filemonitor_enable ();

			break;
		}

		case IDC_FILTERSOFF_AUTORULES_CHK:
		{
			r_config_setboolean (CFG_FILTERS_OFF_PAUSE_AUTO_RULES, new_val, NULL);

			// switched off while the filters are off: what waited is decided now
			if (filtersoff_takescan ())
				autorule_startupscan ();

			break;
		}

		case IDC_FILTERSOFF_APPMONITOR_CHK:
		{
			r_config_setboolean (CFG_FILTERS_OFF_PAUSE_APP_MONITOR, new_val, NULL);

			filemonitor_enable ();

			break;
		}

		case IDC_FILTERSOFF_NEWAPPS_CHK:
		{
			r_config_setboolean (CFG_FILTERS_OFF_SKIP_NEW_APPS, new_val, NULL);

			break;
		}

		case IDM_USERRULES_MOVE:
		{
			userrules_setpathfirst (hwnd, new_val);

			userrules_checkmenu (hmenu);
			options_interface_refreshuserrulesview ();

			break;
		}

		case IDM_USERRULES_VIEW_COMBINED:
		case IDM_USERRULES_VIEW_SEPARATE:
		case IDM_USERRULES_VIEW_STATUS:
		{
			if (new_val)
				userrules_setview (hwnd, ctrl_id - IDM_USERRULES_VIEW_COMBINED);

			userrules_checkmenu (hmenu);
			options_interface_refreshuserrulesview ();

			break;
		}
	}

	switch (ctrl_id)
	{
		case IDM_LOADONSTARTUP_CHK:
		case IDC_LOADONSTARTUP_CHK:
		case IDM_STARTMINIMIZED_CHK:
		case IDC_STARTMINIMIZED_CHK:
		case IDM_SKIPUACWARNING_CHK:
		case IDC_SKIPUACWARNING_CHK:
		case IDC_PURGEMISSINGAPPSONSTARTUP_CHK:
		case IDC_PURGEMISSINGUWPONSTARTUP_CHK:
		case IDC_PURGEMISSINGSERVICESONSTARTUP_CHK:
		case IDC_ENABLEFILTERSONSTARTUP_CHK:
		case IDM_ENABLEFILTERSONSTARTUP_CHK:
		case IDC_LOCKDOWNRESETONDISCONNECT_CHK:
		case IDC_USENETWORKRESOLUTION_CHK:
		case IDC_USECERTIFICATES_CHK:
		case IDC_AUTOREMOVEUNUSED_CHK:
		case IDC_USEHASHES_CHK:
		case IDC_USEAPPMONITOR_CHK:
		case IDC_FILTERSOFF_AUTORULES_CHK:
		case IDC_FILTERSOFF_APPMONITOR_CHK:
		case IDC_FILTERSOFF_NEWAPPS_CHK:
		case IDM_USERRULES_MOVE:
		case IDM_USERRULES_VIEW_COMBINED:
		case IDM_USERRULES_VIEW_SEPARATE:
		case IDM_USERRULES_VIEW_STATUS:
		{
			return;
		}

		default:
		{
			break;
		}
	}

	if (wfp_isfiltersinstalled ())
		main_changefilters (hwnd, TRUE, TRUE);
}

// the options pages hand the security relevant switches to options_security_set instead, with the
// state of the clicked box: the same switch can be on two pages and the other box be out of date
VOID config_apply (
	_In_ HWND hwnd,
	_In_opt_ HWND hoptions,
	_In_ INT ctrl_id
)
{
	BOOLEAN new_val = FALSE;

	switch (ctrl_id)
	{
		case IDC_LOADONSTARTUP_CHK:
		case IDM_LOADONSTARTUP_CHK:
		{
			new_val = !autorun_isenabled ();
			break;
		}

		case IDC_STARTMINIMIZED_CHK:
		case IDM_STARTMINIMIZED_CHK:
		{
			new_val = !r_config_getboolean (CFG_START_MINIMIZED, FALSE, NULL);
			break;
		}

		case IDC_SKIPUACWARNING_CHK:
		case IDM_SKIPUACWARNING_CHK:
		{
			new_val = !skipuac_isenabled ();
			break;
		}

		case IDC_PURGEMISSINGAPPSONSTARTUP_CHK:
		{
			new_val = !r_config_getboolean (CFG_PURGE_MISSING_APPS_ON_STARTUP, FALSE, NULL);
			break;
		}

		case IDC_PURGEMISSINGUWPONSTARTUP_CHK:
		{
			new_val = !r_config_getboolean (CFG_PURGE_MISSING_UWP_ON_STARTUP, FALSE, NULL);
			break;
		}

		case IDC_PURGEMISSINGSERVICESONSTARTUP_CHK:
		{
			new_val = !r_config_getboolean (CFG_PURGE_MISSING_SERVICES_ON_STARTUP, FALSE, NULL);
			break;
		}

		case IDC_ENABLEFILTERSONSTARTUP_CHK:
		case IDM_ENABLEFILTERSONSTARTUP_CHK:
		{
			new_val = !r_config_getboolean (CFG_ENABLE_FILTERS_ON_STARTUP, FALSE, NULL);
			break;
		}

		case IDC_RULE_BLOCKOUTBOUND:
		{
			new_val = !r_config_getboolean (CFG_BLOCK_OUTBOUND_CONNECTIONS, TRUE, NULL);
			break;
		}

		case IDC_RULE_BLOCKINBOUND:
		{
			new_val = !r_config_getboolean (CFG_BLOCK_INBOUND_CONNECTIONS, TRUE, NULL);
			break;
		}

		case IDC_RULE_ALLOWLOOPBACK:
		{
			new_val = !r_config_getboolean (CFG_ALLOW_LOOPBACK_CONNECTIONS, TRUE, NULL);
			break;
		}

		case IDC_RULE_ALLOW6TO4:
		{
			new_val = !r_config_getboolean (CFG_ALLOW_IPV6, TRUE, NULL);
			break;
		}

		case IDC_AUTOREMOVEUNUSED_CHK:
		{
			new_val = !r_config_getboolean (CFG_AUTO_REMOVE_UNUSED_APPS, FALSE, NULL);
			break;
		}

		case IDC_INSTALLBOOTTIMEOUTBOUND_CHK:
		{
			new_val = !r_config_getboolean (CFG_INSTALL_BOOTTIME_OUTBOUND_BLOCK, FALSE, NULL);
			break;
		}

		case IDC_USENETWORKRESOLUTION_CHK:
		{
			new_val = !r_config_getboolean (CFG_NETWORK_RESOLUTIONS_ENABLED, TRUE, NULL);
			break;
		}

		case IDC_FILTERSOFF_AUTORULES_CHK:
		{
			new_val = !r_config_getboolean (CFG_FILTERS_OFF_PAUSE_AUTO_RULES, TRUE, NULL);
			break;
		}

		case IDC_FILTERSOFF_APPMONITOR_CHK:
		{
			new_val = !r_config_getboolean (CFG_FILTERS_OFF_PAUSE_APP_MONITOR, TRUE, NULL);
			break;
		}

		case IDC_FILTERSOFF_NEWAPPS_CHK:
		{
			new_val = !r_config_getboolean (CFG_FILTERS_OFF_SKIP_NEW_APPS, TRUE, NULL);
			break;
		}

		case IDM_USERRULES_MOVE:
		{
			new_val = !userrules_ispathfirst ();
			break;
		}

		default:
		{
			return;
		}
	}

	config_set (hwnd, hoptions, ctrl_id, new_val);

	switch (ctrl_id)
	{
		case IDC_RULE_BLOCKOUTBOUND:
		{
			options_security_refreshall ();
			break;
		}
	}
}

VOID config_onfiltersstate (
	_In_ BOOLEAN is_installed
)
{
	ULONG state;

	state = filtersoff_setfiltersinstalled (is_installed);

	if (state & FILTERSOFF_STATE_RUNSCAN)
		autorule_startupscan ();

	if (state & FILTERSOFF_STATE_CHANGED)
		filemonitor_enable ();
}
