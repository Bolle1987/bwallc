// Copyright (c) 2027 Bolle - https://github.com/Bolle1987

#include "lib/routine.h"
#include "ui/remoteguard.h"
#include "res/resource.h"
#include "app/messages.h"
#include "core/config_keys.h"
#include "core/events.h"
#include "core/model.h"
#include "core/rulesfile.h"
#include "core/state.h"
#include "wfp/wfp.h"
#include "ui/listview.h"
#include "ui/theme/theme.h"
#include "ui/toolbar.h"
#include "ui/trial.h"

// Remote lockout guard, see remoteguard.h for the idea. The trial itself (dynamic
// WFP session, config.is_filterstrial) lives in wfp.c; this file decides when it starts and
// how it ends. Two parties can end it: the confirmation dialog on the ui thread and a thread
// pool timer that reverts on its own shortly after the dialog's deadline, so a stuck ui
// thread cannot keep unconfirmed filters alive. Whichever comes first wins
// (remoteguard_decide); the other one finds the state already moved on (trial.c).
// The state passes through TRIAL_STATE_APPLYING while the trial install is queued or
// running; TRIAL_STATE_DECIDED means the matching apply is queued. A disconnect during
// TRIAL_STATE_APPLYING is kept as a revert request and decided once the install is done.

static VOID remoteguard_formatconfirm (
	_Out_writes_ (length) LPWSTR buffer,
	_In_ ULONG_PTR length
);

static VOID remoteguard_ontimeout (
	_In_ HWND hwnd
);

// the timeout is the length of the current trial, see remoteguard_prepare; the timer is
// never closed
static APP_TRIAL s_guard_trial = {
	.format_content = &remoteguard_formatconfirm,
	.countdown_text = IDS_TRIAL_COUNTDOWN,
	.countdown_one_text = IDS_TRIAL_COUNTDOWN_ONE,
	.on_timeout = &remoteguard_ontimeout,
	.timer_error = L"remote lockout guard - only the dialog can revert",
	.timeout_ms = REMOTEGUARD_TIMEOUT_MS,
};

VOID remoteguard_gettitle (
	_Out_writes_ (length) LPWSTR buffer,
	_In_ ULONG_PTR length
)
{
	r_str_printf (buffer, length, L"%s - %s", r_app_getname (), r_locale_getstring (IDS_REMOTEGUARD_TITLE));
}

BOOLEAN remoteguard_isremotesession ()
{
	HANDLE hkey;
	ULONG glass_session_id;
	ULONG session_id;
	BOOLEAN is_remote = FALSE;
	NTSTATUS status;

	if (GetSystemMetrics (SM_REMOTESESSION))
		return TRUE;

	// with RemoteFX vGPU a remote session reports SM_REMOTESESSION as 0; the documented
	// fallback compares the own session with the console ("glass") session
	status = r_reg_openkey (HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Control\\Terminal Server", 0, KEY_READ, &hkey);

	if (NT_SUCCESS (status))
	{
		if (NT_SUCCESS (r_reg_queryulong (hkey, L"GlassSessionId", &glass_session_id)) && ProcessIdToSessionId (GetCurrentProcessId (), &session_id))
			is_remote = (glass_session_id != session_id);

		NtClose (hkey);
	}

	return is_remote;
}

BOOLEAN remoteguard_isneeded ()
{
	if (!r_config_getboolean (CFG_REMOTE_LOCKOUT_GUARD_ENABLED, TRUE, NULL))
		return FALSE;

	return remoteguard_isremotesession ();
}

BOOLEAN remoteguard_isactive ()
{
	return trial_isactive (&s_guard_trial);
}

static ULONG remoteguard_getrdpport ()
{
	HANDLE hkey;
	ULONG port = 0;
	NTSTATUS status;

	status = r_reg_openkey (HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Control\\Terminal Server\\WinStations\\RDP-Tcp", 0, KEY_READ, &hkey);

	if (NT_SUCCESS (status))
	{
		if (!NT_SUCCESS (r_reg_queryulong (hkey, L"PortNumber", &port)))
			port = 0;

		NtClose (hkey);
	}

	if (!port || port > 0xFFFF)
		port = REMOTEGUARD_RDP_PORT_DEFAULT;

	return port;
}

static BOOLEAN remoteguard_isappenabled (
	_In_ ULONG app_hash
)
{
	PITEM_APP ptr_app;
	BOOLEAN is_enabled;

	ptr_app = rulesfile_getappitem (app_hash);

	if (!ptr_app)
		return FALSE;

	is_enabled = !!ptr_app->is_enabled;

	r_obj_dereference (ptr_app);

	return is_enabled;
}

// regardless of whether the rule is switched on
static BOOLEAN remoteguard_isrdppermit (
	_In_ PITEM_RULE ptr_rule,
	_In_ ULONG port
)
{
	WCHAR port_string[16];

	if (ptr_rule->action != FWP_ACTION_PERMIT)
		return FALSE;

	if (ptr_rule->direction != FWP_DIRECTION_INBOUND && ptr_rule->direction != FWP_DIRECTION_MAX)
		return FALSE;

	if (ptr_rule->protocol != 0 && ptr_rule->protocol != IPPROTO_TCP)
		return FALSE;

	r_str_fromulong (port_string, RTL_NUMBER_OF (port_string), port);

	if (!ptr_rule->rule_local || !r_str_isequal2 (&ptr_rule->rule_local->sr, port_string, TRUE))
		return FALSE;

	// the listener is the TermService svchost, so a rule bound to other apps does not reach it
	if (!ptr_rule->is_forservice && !r_obj_isempty (ptr_rule->apps) && !r_obj_findhashtable (ptr_rule->apps, config.svchost_hash))
		return FALSE;

	return TRUE;
}

// Only a rough look at the configuration, not an evaluation of the real filter set (that is
// what the trial is for): does something enabled obviously let incoming remote desktop on
// this port through?
static BOOLEAN remoteguard_isrdpallowed (
	_In_ ULONG port
)
{
	PITEM_RULE ptr_rule;
	R_STRINGREF service_name;
	BOOLEAN is_allowed = FALSE;

	// inbound connections are not blocked in the first place (see wfp_createglobalfilters)
	if (!r_config_getboolean (CFG_USE_STEALTH_MODE, TRUE, NULL) && !r_config_getboolean (CFG_BLOCK_INBOUND_CONNECTIONS, TRUE, NULL))
		return TRUE;

	// an allowed app may do anything, inbound included: svchost.exe (every service, remote
	// desktop among them) or the remote desktop service itself
	if (remoteguard_isappenabled (config.svchost_hash))
		return TRUE;

	r_obj_initializestringref (&service_name, REMOTEGUARD_RDP_SERVICE);

	if (remoteguard_isappenabled (r_str_gethash2 (&service_name, TRUE)))
		return TRUE;

	r_queuedlock_acquireshared (&lock_rules);

	for (ULONG_PTR i = 0; i < r_obj_getlistsize (g_rules_list); i++)
	{
		ptr_rule = (PITEM_RULE)r_obj_getlistitem (g_rules_list, i);

		if (!ptr_rule || !ptr_rule->is_enabled || !remoteguard_isrdppermit (ptr_rule, port))
			continue;

		is_allowed = TRUE;

		break;
	}

	r_queuedlock_releaseshared (&lock_rules);

	return is_allowed;
}

BOOLEAN remoteguard_isrdpcutoff ()
{
	return !remoteguard_isrdpallowed (remoteguard_getrdpport ());
}

// Called before the filters are installed, so the full install picks the rule up by itself.
static VOID remoteguard_allowrdp (
	_In_ HWND hwnd,
	_In_ ULONG port
)
{
	PITEM_RULE ptr_rule = NULL;
	PR_STRING rule_name;
	PR_STRING rule_local;
	R_STRINGREF sr;
	WCHAR name_buffer[64];
	WCHAR port_string[16];
	ULONG_PTR rule_idx = SIZE_MAX;

	// default port: the predefined system rule, which is off by default
	if (port == REMOTEGUARD_RDP_PORT_DEFAULT)
	{
		r_obj_initializestringref (&sr, REMOTEGUARD_RDP_RULE_NAME);

		ptr_rule = rulesfile_getrulebyhash (r_str_gethash2 (&sr, TRUE));

		if (ptr_rule)
		{
			rulesfile_ruleenable (ptr_rule, TRUE, TRUE);

			listview_updateby_id (hwnd, listview_getbytype (ptr_rule->type), 0);

			r_obj_dereference (ptr_rule);

			rulesfile_save (hwnd);

			return;
		}

		// the system rule is gone (edited rules_internal.xml); a user rule does the same
	}

	// any other port: a user rule of its own, reused if an earlier trial already made it
	r_str_printf (name_buffer, RTL_NUMBER_OF (name_buffer), REMOTEGUARD_RDP_RULE_CUSTOM, port);

	r_queuedlock_acquireshared (&lock_rules);

	for (ULONG_PTR i = 0; i < r_obj_getlistsize (g_rules_list); i++)
	{
		ptr_rule = (PITEM_RULE)r_obj_getlistitem (g_rules_list, i);

		if (ptr_rule && ptr_rule->type == DATA_RULE_USER && r_str_isequal2 (&ptr_rule->name->sr, name_buffer, TRUE))
		{
			ptr_rule = (PITEM_RULE)r_obj_reference (ptr_rule);

			break;
		}

		ptr_rule = NULL;
	}

	r_queuedlock_releaseshared (&lock_rules);

	if (ptr_rule)
	{
		rulesfile_ruleenable (ptr_rule, TRUE, FALSE);

		listview_updateby_id (hwnd, listview_getbytype (ptr_rule->type), 0);

		r_obj_dereference (ptr_rule);
	}
	else
	{
		r_str_fromulong (port_string, RTL_NUMBER_OF (port_string), port);

		rule_name = r_obj_createstring (name_buffer);
		rule_local = r_obj_createstring (port_string);

		// any protocol: remote desktop uses udp next to tcp on the same port
		ptr_rule = rulesfile_addrule (rule_name, NULL, rule_local, FWP_DIRECTION_INBOUND, FWP_ACTION_PERMIT, 0, AF_UNSPEC);

		ptr_rule->weight = FWW_RULE_USER;

		rulesfile_ruleenable (ptr_rule, TRUE, FALSE);

		// the list takes over the reference rulesfile_addrule returned
		r_queuedlock_acquireexclusive (&lock_rules);
		r_obj_addlistitem (g_rules_list, ptr_rule, &rule_idx);
		r_queuedlock_releaseexclusive (&lock_rules);

		if (rule_idx != SIZE_MAX)
		{
			listview_addruleitem (hwnd, ptr_rule, rule_idx, TRUE);
			listview_updateby_id (hwnd, DATA_LISTVIEW_CURRENT, PR_UPDATE_TYPE);
		}

		r_obj_dereference (rule_name);
		r_obj_dereference (rule_local);
	}

	rulesfile_save (hwnd);
}

// FALSE if the dialog fails or is cancelled
static BOOLEAN remoteguard_prepare (
	_In_ HWND hwnd
)
{
	TASKDIALOGCONFIG tdc = {0};
	TASKDIALOG_BUTTON td_buttons[3] = {0};
	WCHAR str_title[0x80], str_main[0x100], str_content[0x200], str_allow[0x80], str_noallow[0x80], str_cancel[0x80];
	INT command_id = 0;
	ULONG port;

	port = remoteguard_getrdpport ();

	// The longer confirmation applies when the apparent RDP allowance skips the warning.
	if (remoteguard_isrdpallowed (port))
	{
		trial_settimeout (&s_guard_trial, REMOTEGUARD_TIMEOUT_UNWARNED_MS);

		return TRUE;
	}

	trial_settimeout (&s_guard_trial, REMOTEGUARD_TIMEOUT_MS);

	remoteguard_gettitle (str_title, RTL_NUMBER_OF (str_title));

	r_str_copy (str_main, RTL_NUMBER_OF (str_main), r_locale_getstring (IDS_REMOTEGUARD_BLOCKED));
	r_str_printf (str_content, RTL_NUMBER_OF (str_content), r_locale_getformat (IDS_REMOTEGUARD_BLOCKED_TEXT, L"%d"), port);
	r_str_copy (str_allow, RTL_NUMBER_OF (str_allow), r_locale_getstring (IDS_REMOTEGUARD_ALLOW));
	r_str_copy (str_noallow, RTL_NUMBER_OF (str_noallow), r_locale_getstring (IDS_REMOTEGUARD_NOALLOW));
	r_str_copy (str_cancel, RTL_NUMBER_OF (str_cancel), r_locale_getstring (IDS_CANCEL));

	td_buttons[0].nButtonID = IDYES;
	td_buttons[0].pszButtonText = str_allow;

	td_buttons[1].nButtonID = IDNO;
	td_buttons[1].pszButtonText = str_noallow;

	td_buttons[2].nButtonID = IDCANCEL;
	td_buttons[2].pszButtonText = str_cancel;

	tdc.cbSize = sizeof (TASKDIALOGCONFIG);
	tdc.dwFlags = TDF_ALLOW_DIALOG_CANCELLATION;
	tdc.hwndParent = hwnd;
	tdc.pszWindowTitle = str_title;
	tdc.pszMainIcon = TD_WARNING_ICON;
	tdc.pszMainInstruction = str_main;
	tdc.pszContent = str_content;
	tdc.pButtons = td_buttons;
	tdc.cButtons = RTL_NUMBER_OF (td_buttons);
	tdc.nDefaultButton = IDYES;
	tdc.pfCallback = &r_msg_callback;
	tdc.cxWidth = taskdialog_fitwidth (&tdc);

	if (FAILED (taskdialog_show (&tdc, &command_id, NULL)))
		return FALSE;

	if (command_id == IDYES)
	{
		remoteguard_allowrdp (hwnd, port);

		return TRUE;
	}

	return (command_id == IDNO);
}

// FALSE when the other party already decided
static BOOLEAN remoteguard_decide (
	_In_ HWND hwnd,
	_In_ BOOLEAN is_keep
)
{
	if (!trial_decide (&s_guard_trial))
		return FALSE;

	r_log (LOG_LEVEL_INFO, NULL, TEXT (__FUNCTION__), 0, is_keep ? L"remote lockout guard: filters confirmed, installing them persistently" : L"remote lockout guard: filters not confirmed, reverting them");

	main_queuefilters (hwnd, is_keep, is_keep ? TRIAL_CONFIRM : TRIAL_REVERT);

	return TRUE;
}

static VOID remoteguard_ontimeout (
	_In_ HWND hwnd
)
{
	remoteguard_decide (hwnd, FALSE);
}

VOID remoteguard_ondisconnect (
	_In_ HWND hwnd
)
{
	// before the decision, so an install that finishes in between still sees it
	trial_requestrevert (&s_guard_trial);

	remoteguard_decide (hwnd, FALSE);
}

BOOLEAN remoteguard_start (
	_In_ HWND hwnd
)
{
	if (!remoteguard_prepare (hwnd))
		return FALSE;

	if (!trial_enter (&s_guard_trial, TRIAL_STATE_APPLYING))
		return FALSE;

	trial_closetimer (&s_guard_trial);
	trial_createtimer (&s_guard_trial, hwnd);

	// marker first: if bwall classic dies from here on, the next start removes what is left
	if (!s_guard_trial.timer || g_rulesfile_info.is_readonly || !NT_SUCCESS (r_config_setstring (CFG_REMOTE_LOCKOUT_GUARD_TRIAL_PENDING, L"true", NULL)))
	{
		trial_closetimer (&s_guard_trial);
		trial_setidle (&s_guard_trial);
		return FALSE;
	}

	r_log (LOG_LEVEL_INFO, NULL, TEXT (__FUNCTION__), 0, L"remote lockout guard: remote desktop session, the filters go on trial");

	main_queuefilters (hwnd, TRUE, TRIAL_START);

	return TRUE;
}

// called by wfp_applythread (worker thread, lock_apply already released) after every apply
// that started or ended a trial
VOID remoteguard_onapplied (
	_In_ HWND hwnd,
	_In_ ENUM_TRIAL_ACTION trial_action,
	_In_ BOOLEAN is_done
)
{
	WCHAR str_title[0x80];
	APP_TRIAL_STATE previous_state;

	switch (trial_action)
	{
		case TRIAL_START:
		{
			// the session is open but the install failed: whatever it left is reverted like an
			// unconfirmed trial, the marker stays until the revert is done
			if (!is_done && config.is_filterstrial)
			{
				trial_stoptimer (&s_guard_trial);
				trial_setidle (&s_guard_trial);

				remoteguard_gettitle (str_title, RTL_NUMBER_OF (str_title));

				r_log (LOG_LEVEL_ERROR, NULL, TEXT (__FUNCTION__), STATUS_UNSUCCESSFUL, L"remote lockout guard: the filters could not be installed on trial - reverting the trial");

				r_tray_popup (hwnd, &GUID_TrayIcon, NIIF_ERROR, str_title, r_locale_getstring (IDS_REMOTEGUARD_FAILED));

				main_queuefilters (hwnd, FALSE, TRIAL_REVERT);

				break;
			}

			if (!is_done)
			{
				// the dynamic session could not be opened, nothing was installed
				trial_setidle (&s_guard_trial);

				r_config_setboolean (CFG_REMOTE_LOCKOUT_GUARD_TRIAL_PENDING, FALSE, NULL);

				remoteguard_gettitle (str_title, RTL_NUMBER_OF (str_title));

				r_log (LOG_LEVEL_ERROR, NULL, TEXT (__FUNCTION__), STATUS_UNSUCCESSFUL, L"remote lockout guard: no trial session - the filters stay disabled");

				r_tray_popup (hwnd, &GUID_TrayIcon, NIIF_ERROR, str_title, r_locale_getstring (IDS_REMOTEGUARD_FAILED));

				break;
			}

			trial_setdeadline (&s_guard_trial);

			if (!trial_setwaiting (&s_guard_trial))
				break;

			// a disconnect right after trial_setwaiting decides on its own; then the request is
			// stale and this decide finds the trial already decided
			if (trial_takerevertrequest (&s_guard_trial))
			{
				if (remoteguard_decide (hwnd, FALSE))
					r_log (LOG_LEVEL_INFO, NULL, TEXT (__FUNCTION__), 0, L"remote lockout guard: the session was disconnected while the filters went on trial");

				break;
			}

			trial_armtimer (&s_guard_trial);

			PostMessageW (hwnd, WM_REMOTEGUARD_CONFIRM, 0, 0);

			break;
		}

		case TRIAL_CONFIRM:
		case TRIAL_REVERT:
		{
			// confirmed, but the persistent filters could not be installed: the trial filters are
			// still the only ones and go with bwall classic, so the trial is reverted; the marker stays
			// until the revert has removed them
			if (trial_action == TRIAL_CONFIRM && !is_done && config.is_filterstrial)
			{
				trial_stoptimer (&s_guard_trial);
				trial_setidle (&s_guard_trial);

				remoteguard_gettitle (str_title, RTL_NUMBER_OF (str_title));

				r_log (LOG_LEVEL_ERROR, NULL, TEXT (__FUNCTION__), STATUS_UNSUCCESSFUL, L"remote lockout guard: the filters could not be installed persistently - reverting the trial");

				r_tray_popup (hwnd, &GUID_TrayIcon, NIIF_ERROR, str_title, r_locale_getstring (IDS_REMOTEGUARD_FAILED));

				main_queuefilters (hwnd, FALSE, TRIAL_REVERT);

				break;
			}

			trial_stoptimer (&s_guard_trial);

			previous_state = trial_setidle (&s_guard_trial);

			if (is_done)
				r_config_setboolean (CFG_REMOTE_LOCKOUT_GUARD_TRIAL_PENDING, FALSE, NULL);

			// a revert nobody decided on is the user switching the filters off during the
			// trial, which needs no report
			if (trial_action == TRIAL_REVERT && is_done && previous_state == TRIAL_STATE_DECIDED)
			{
				remoteguard_gettitle (str_title, RTL_NUMBER_OF (str_title));

				r_log (LOG_LEVEL_WARNING, NULL, TEXT (__FUNCTION__), 0, L"remote lockout guard: the filters were not confirmed and have been removed");

				r_tray_popup (hwnd, &GUID_TrayIcon, NIIF_WARNING, str_title, r_locale_getstring (IDS_REMOTEGUARD_REVERTED));
			}

			break;
		}

		default:
		{
			break;
		}
	}
}

static VOID remoteguard_formatconfirm (
	_Out_writes_ (length) LPWSTR buffer,
	_In_ ULONG_PTR length
)
{
	r_str_copy (buffer, length, r_locale_getstring (IDS_REMOTEGUARD_CHANGED));
}

VOID remoteguard_showconfirm (
	_In_ HWND hwnd
)
{
	BOOLEAN is_keep;

	if (trial_showconfirm (hwnd, &s_guard_trial, &is_keep))
		remoteguard_decide (hwnd, is_keep);
}

// On startup: a trial whose marker is still set was never decided because bwall classic crashed or
// was closed during it. Its filters went with the dynamic session, but provider and sublayer are
// persistent and would make the filters look enabled.
//
// They are deleted as "-uninstall" does, but without wfp_initialize, which would harden the
// engine and subscribe to net events only to undo it again, and show an error should the
// subscription fail. Nothing is subscribed this early, and the main handle is not dynamic, so
// the security of provider and sublayer can be opened up again for the deletion.
BOOLEAN remoteguard_cleanup ()
{
	HANDLE engine_handle;
	ULONG status;
	ENUM_INSTALL_TYPE type;

	if (!r_config_getboolean (CFG_REMOTE_LOCKOUT_GUARD_TRIAL_PENDING, FALSE, NULL))
		return TRUE;

	engine_handle = wfp_getenginehandle_ex (FALSE, &status);

	if (engine_handle)
	{
		status = wfp_queryprovider (engine_handle, &type);

		if (status == ERROR_SUCCESS)
		{
			if (wfp_destroyfilters (engine_handle))
				wfp_uninitialize (engine_handle, TRUE);

			status = wfp_queryprovider (engine_handle, &type);

			if (status == FWP_E_PROVIDER_NOT_FOUND)
				r_log (LOG_LEVEL_WARNING, NULL, TEXT (__FUNCTION__), 0, L"remote lockout guard: the previous trial was never confirmed, removed what it left behind");
		}
	}

	if (status != FWP_E_PROVIDER_NOT_FOUND)
	{
		r_log (LOG_LEVEL_ERROR, NULL, TEXT (__FUNCTION__), status, L"remote lockout guard: the previous trial was never confirmed, what it left behind could not be removed");
		return FALSE;
	}

	r_config_setboolean (CFG_REMOTE_LOCKOUT_GUARD_TRIAL_PENDING, FALSE, NULL);
	return TRUE;
}

// Rule trial. A block rule that may reach incoming remote desktop, switched on from a remote
// desktop session, goes on trial like a network access mode (lockdown.c): its filters are in
// place, a countdown asks to keep it, and without a "keep" in time the rule is switched off
// again. The dialog and a thread pool timer race for the decision (trial.c); the revert itself
// only removes filters, so it also works from the timer while the ui thread is stuck.
// TRIAL_STATE_DECIDED means WM_REMOTEGUARD_RULETRIALDONE is on its way.

static VOID remoteguard_formatruleconfirm (
	_Out_writes_ (length) LPWSTR buffer,
	_In_ ULONG_PTR length
);

static VOID remoteguard_ruleontimeout (
	_In_ HWND hwnd
);

static APP_TRIAL s_rule_trial = {
	.format_content = &remoteguard_formatruleconfirm,
	.countdown_text = IDS_RULETRIAL_COUNTDOWN,
	.countdown_one_text = IDS_RULETRIAL_COUNTDOWN_ONE,
	.on_timeout = &remoteguard_ruleontimeout,
	.timer_error = L"rule trial - only the dialog can revert",
	.timeout_ms = RULETRIAL_TIMEOUT_MS,
};

static APP_TRIAL s_allow_trial;

static PR_LIST s_ruletrial_rules = NULL; // referenced rules, owned from the start until the trial is done
static WCHAR s_ruletrial_name[0x80] = {0};

static BOOLEAN remoteguard_parseportrange (
	_In_ PR_STRINGREF part,
	_Out_ PULONG first,
	_Out_ PULONG last
)
{
	ULONG_PTR length;
	ULONG value = 0;
	BOOLEAN is_second = FALSE;
	BOOLEAN is_digit = FALSE;
	WCHAR chr;

	*first = 0;
	*last = 0;

	length = part->length / sizeof (WCHAR);

	for (ULONG_PTR i = 0; i < length; i++)
	{
		chr = part->buffer[i];

		if (chr >= L'0' && chr <= L'9')
		{
			value = value * 10 + (chr - L'0');

			if (value > 0xFFFF)
				return FALSE;

			is_digit = TRUE;
		}
		else if (chr == L'-' && !is_second && is_digit)
		{
			*first = value;
			value = 0;
			is_digit = FALSE;
			is_second = TRUE;
		}
		else if (chr != L' ')
		{
			return FALSE;
		}
	}

	if (!is_digit)
		return FALSE;

	if (!is_second)
		*first = value;

	*last = value;

	return TRUE;
}

static BOOLEAN remoteguard_isrdplistener (
	_In_ ULONG app_hash
)
{
	PITEM_APP ptr_app;
	BOOLEAN is_listener;

	if (app_hash == config.svchost_hash)
		return TRUE;

	ptr_app = rulesfile_getappitem (app_hash);

	if (!ptr_app)
		return FALSE;

	is_listener = (ptr_app->type == DATA_APP_SERVICE);

	r_obj_dereference (ptr_app);

	return is_listener;
}

static BOOLEAN remoteguard_hasrdplistener (
	_In_ PR_HASHTABLE apps
)
{
	ULONG_PTR enum_key = 0;
	ULONG app_hash;

	while (r_obj_enumhashtable (apps, NULL, &app_hash, &enum_key))
	{
		if (remoteguard_isrdplistener (app_hash))
			return TRUE;
	}

	return FALSE;
}

// Only a rough look like remoteguard_isrdpallowed: could the rule stop incoming remote
// desktop? Remote addresses are not checked, since the client's address may be among them.
static BOOLEAN remoteguard_isruleblockingrdp (
	_In_ PITEM_RULE ptr_rule,
	_In_ ULONG port
)
{
	R_STRINGREF remaining;
	R_STRINGREF part;
	ULONG first;
	ULONG last;

	if (!ptr_rule->is_enabled || ptr_rule->action != FWP_ACTION_BLOCK)
		return FALSE;

	if (ptr_rule->direction != FWP_DIRECTION_INBOUND && ptr_rule->direction != FWP_DIRECTION_MAX)
		return FALSE;

	if (ptr_rule->protocol != 0 && ptr_rule->protocol != IPPROTO_TCP && ptr_rule->protocol != IPPROTO_UDP)
		return FALSE;

	if (!ptr_rule->is_forservice && !r_obj_isempty (ptr_rule->apps) && !remoteguard_hasrdplistener (ptr_rule->apps))
		return FALSE;

	if (r_obj_isstringempty (ptr_rule->rule_local))
		return TRUE;

	remaining = ptr_rule->rule_local->sr;

	while (remaining.length != 0)
	{
		r_str_splitatchar (&remaining, DIVIDER_RULE[0], &part, &remaining);

		// a local address instead of a port may well be this host
		if (!remoteguard_parseportrange (&part, &first, &last))
			return TRUE;

		if (port >= first && port <= last)
			return TRUE;
	}

	return FALSE;
}

// Rule filters are persistent: if bwall classic dies during the countdown, the next start
// sets the rules listed under key back (remoteguard_restorepending).
static NTSTATUS remoteguard_setpending (
	_In_ LPCWSTR key,
	_In_opt_ PR_LIST rules
)
{
	R_STRINGBUILDER sb;
	PITEM_RULE ptr_rule;
	PR_STRING marker;
	BOOLEAN is_first = TRUE;

	if (rules && g_rulesfile_info.is_readonly)
		return STATUS_MEDIA_WRITE_PROTECTED;

	r_obj_initializestringbuilder (&sb, 0x200);

	for (ULONG_PTR i = 0; rules && i < r_obj_getlistsize (rules); i++)
	{
		ptr_rule = (PITEM_RULE)r_obj_getlistitem (rules, i);

		if (ptr_rule)
		{
			r_obj_appendstringbuilderformat (&sb, L"%s%" TEXT (PRIu32), is_first ? L"" : L",", ptr_rule->rule_hash);
			is_first = FALSE;
		}
	}

	marker = r_obj_finalstringbuilder (&sb);
	NTSTATUS status = r_config_setstring (key, marker->buffer, NULL);
	r_obj_dereference (marker);

	return status;
}

// only rules still as on trial go back; is_enable switches them on instead of off
static VOID remoteguard_restorepending (
	_In_ HWND hwnd,
	_In_ LPCWSTR key,
	_In_ BOOLEAN is_enable
)
{
	PITEM_RULE ptr_rule;
	PR_STRING string;
	LPWSTR ptr;
	LPWSTR end;
	ULONG rule_hash;
	BOOLEAN is_changed = FALSE;

	string = r_config_getstring (key, NULL, NULL);

	if (!string)
		return;

	for (ptr = string->buffer; *ptr; ptr = (*end == L',') ? end + 1 : end)
	{
		rule_hash = wcstoul (ptr, &end, 10);

		if (end == ptr)
			break;

		// rulesfile_getrulebyhash only knows the read-only rules, so user rules are looked up here
		r_queuedlock_acquireshared (&lock_rules);

		for (ULONG_PTR i = 0; i < r_obj_getlistsize (g_rules_list); i++)
		{
			ptr_rule = (PITEM_RULE)r_obj_getlistitem (g_rules_list, i);

			if (!ptr_rule || ptr_rule->rule_hash != rule_hash || ptr_rule->is_enabled == is_enable || ptr_rule->action != (is_enable ? FWP_ACTION_PERMIT : FWP_ACTION_BLOCK))
				continue;

			rulesfile_ruleenable (ptr_rule, is_enable, TRUE);

			if (is_enable)
			{
				r_log_v (LOG_LEVEL_WARNING, NULL, TEXT (__FUNCTION__), 0, L"remote lockout guard: allow rule \"%s\" was switched off on trial when bwall ended, switched on again", r_obj_getstringordefault (ptr_rule->name, L"<noname>"));
			}
			else
			{
				r_log_v (LOG_LEVEL_WARNING, NULL, TEXT (__FUNCTION__), 0, L"remote lockout guard: block rule \"%s\" was on trial when bwall ended, switched off", r_obj_getstringordefault (ptr_rule->name, L"<noname>"));
			}

			is_changed = TRUE;
		}

		r_queuedlock_releaseshared (&lock_rules);
	}

	r_obj_dereference (string);

	if (!g_rulesfile_info.is_readonly && (!is_changed || NT_SUCCESS (rulesfile_save (hwnd))))
		r_config_setstring (key, L"", NULL);
}

VOID remoteguard_ruletrialcleanup (
	_In_ HWND hwnd
)
{
	remoteguard_restorepending (hwnd, CFG_RULE_TRIAL_PENDING, FALSE);
}

// Switches the rules off and removes their filters; ui thread or timer thread.
static VOID remoteguard_revertrules (
	_In_ PR_LIST rules
)
{
	PITEM_RULE ptr_rule;

	for (ULONG_PTR i = 0; i < r_obj_getlistsize (rules); i++)
	{
		ptr_rule = (PITEM_RULE)r_obj_getlistitem (rules, i);

		if (ptr_rule)
			rulesfile_ruleenable (ptr_rule, FALSE, TRUE);
	}

	if (wfp_isfiltersinstalled ())
		wfp_removerulefilters (wfp_getenginehandle (), rules);
}

// ui thread or timer thread; is_notify: the tray says so when the rule was switched off
static VOID remoteguard_ruledecide (
	_In_ HWND hwnd,
	_In_ BOOLEAN is_keep,
	_In_ BOOLEAN is_notify
)
{
	if (!trial_decide (&s_rule_trial))
		return;

	if (is_keep)
	{
		r_log_v (LOG_LEVEL_INFO, NULL, TEXT (__FUNCTION__), 0, L"remote lockout guard: block rule \"%s\" confirmed", s_ruletrial_name);
	}
	else
	{
		remoteguard_revertrules (s_ruletrial_rules);

		r_log_v (LOG_LEVEL_WARNING, NULL, TEXT (__FUNCTION__), 0, L"remote lockout guard: block rule \"%s\" not confirmed in the remote desktop session, switched off", s_ruletrial_name);
	}

	if (is_keep)
		remoteguard_setpending (CFG_RULE_TRIAL_PENDING, NULL);

	PostMessageW (hwnd, WM_REMOTEGUARD_RULETRIALDONE, !is_keep, is_notify);
}

static VOID remoteguard_ruleontimeout (
	_In_ HWND hwnd
)
{
	remoteguard_ruledecide (hwnd, FALSE, TRUE);
}

static VOID remoteguard_formatrulenames (
	_Out_writes_ (length) LPWSTR buffer,
	_In_ ULONG_PTR length,
	_In_ PR_LIST rules
)
{
	PITEM_RULE ptr_rule;

	ptr_rule = (PITEM_RULE)r_obj_getlistitem (rules, 0);

	r_str_copy (buffer, length, ptr_rule ? r_obj_getstringordefault (ptr_rule->name, L"<noname>") : L"<noname>");

	if (r_obj_getlistsize (rules) > 1)
		r_str_appendformat (buffer, length, L" (+%" TEXT (PRIu32) L")", (ULONG)(r_obj_getlistsize (rules) - 1));
}

// A row keeps its check mark until it is set again, so rules switched off here need their rows
// refreshed; the receiver looks each rule up by its g_rules_list index (listview_onmodelevent).
static VOID remoteguard_postrulerows (
	_In_ PR_LIST rules
)
{
	PR_ARRAY indices;
	PITEM_RULE ptr_rule;

	indices = r_obj_createarray (sizeof (ULONG_PTR), r_obj_getlistsize (rules), NULL);

	r_queuedlock_acquireshared (&lock_rules);

	for (ULONG_PTR i = 0; i < r_obj_getlistsize (g_rules_list); i++)
	{
		ptr_rule = (PITEM_RULE)r_obj_getlistitem (g_rules_list, i);

		for (ULONG_PTR j = 0; ptr_rule && j < r_obj_getlistsize (rules); j++)
		{
			if (r_obj_getlistitem (rules, j) == ptr_rule)
			{
				r_obj_addarrayitem (indices, &i, NULL);

				break;
			}
		}
	}

	r_queuedlock_releaseshared (&lock_rules);

	// after the lock: the receiver takes lock_rules itself (rulesfile_getrulebyid)
	for (ULONG_PTR i = 0; i < r_obj_getarraysize (indices); i++)
		events_post (WM_MODEL_RULES, MODEL_CHANGE_CHANGED, *(PULONG_PTR)r_obj_getarrayitem (indices, i));

	r_obj_dereference (indices);
}

VOID remoteguard_checkrules (
	_In_ HWND hwnd,
	_In_ PR_LIST rules
)
{
	WCHAR str_title[0x80];
	WCHAR str_text[0x200];
	WCHAR name_buffer[0x80];
	PITEM_RULE ptr_rule;
	PR_LIST trial_rules = NULL;
	ULONG port;

	// filters on trial themselves: that trial covers the rule as well
	if (!wfp_isfiltersinstalled () || !remoteguard_isneeded () || remoteguard_isactive ())
		return;

	port = remoteguard_getrdpport ();

	for (ULONG_PTR i = 0; i < r_obj_getlistsize (rules); i++)
	{
		ptr_rule = (PITEM_RULE)r_obj_getlistitem (rules, i);

		if (!ptr_rule || !remoteguard_isruleblockingrdp (ptr_rule, port))
			continue;

		if (!trial_rules)
			trial_rules = r_obj_createlist (1, &r_obj_dereference);

		r_obj_addlistitem (trial_rules, r_obj_reference (ptr_rule), NULL);
	}

	if (!trial_rules)
		return;

	// another trial is still open: its dialog is modal to the main window only, so the alert
	// window can still switch a rule on
	if (trial_isactive (&s_allow_trial) || !trial_enter (&s_rule_trial, TRIAL_STATE_WAITING))
	{
		remoteguard_revertrules (trial_rules);

		remoteguard_formatrulenames (name_buffer, RTL_NUMBER_OF (name_buffer), trial_rules);

		r_log_v (LOG_LEVEL_WARNING, NULL, TEXT (__FUNCTION__), 0, L"remote lockout guard: block rule \"%s\" may stop remote desktop while another rule is on trial, switched off", name_buffer);

		remoteguard_postrulerows (trial_rules);

		r_obj_dereference (trial_rules);

		rulesfile_save (hwnd);

		remoteguard_gettitle (str_title, RTL_NUMBER_OF (str_title));

		r_str_printf (str_text, RTL_NUMBER_OF (str_text), r_locale_getformat (IDS_RULETRIAL_REVERTED, L"%s"), name_buffer);

		r_tray_popup (hwnd, &GUID_TrayIcon, NIIF_WARNING, str_title, str_text);

		return;
	}

	remoteguard_formatrulenames (s_ruletrial_name, RTL_NUMBER_OF (s_ruletrial_name), trial_rules);

	s_ruletrial_rules = trial_rules;

	// marker first: if bwall classic dies from here on, the next start switches the rules off
	if (!NT_SUCCESS (remoteguard_setpending (CFG_RULE_TRIAL_PENDING, trial_rules)))
	{
		remoteguard_ruledecide (hwnd, FALSE, TRUE);
		return;
	}

	trial_startclock (&s_rule_trial, hwnd);

	r_log_v (LOG_LEVEL_INFO, NULL, TEXT (__FUNCTION__), 0, L"remote lockout guard: block rule \"%s\" may stop remote desktop, on trial", s_ruletrial_name);

	PostMessageW (hwnd, WM_REMOTEGUARD_RULECONFIRM, 0, 0);
}

static VOID remoteguard_formatruleconfirm (
	_Out_writes_ (length) LPWSTR buffer,
	_In_ ULONG_PTR length
)
{
	r_str_printf (buffer, length, r_locale_getformat (IDS_RULETRIAL_CHANGED, L"%s"), s_ruletrial_name);
}

VOID remoteguard_showruleconfirm (
	_In_ HWND hwnd
)
{
	BOOLEAN is_keep;

	if (trial_showconfirm (hwnd, &s_rule_trial, &is_keep))
		remoteguard_ruledecide (hwnd, is_keep, TRUE);
}

VOID remoteguard_onruletrialdone (
	_In_ HWND hwnd,
	_In_ BOOLEAN is_reverted,
	_In_ BOOLEAN is_notify
)
{
	WCHAR str_title[0x80];
	WCHAR str_text[0x200];
	PITEM_RULE ptr_rule;
	PR_LIST rules;

	// Finish an entered timeout before another run can reuse the static trial.
	trial_closetimer (&s_rule_trial);

	rules = s_ruletrial_rules;
	s_ruletrial_rules = NULL;

	trial_setidle (&s_rule_trial);

	if (!rules)
		return;

	if (is_reverted)
	{
		for (ULONG_PTR i = 0; i < r_obj_getlistsize (rules); i++)
		{
			ptr_rule = (PITEM_RULE)r_obj_getlistitem (rules, i);

			if (ptr_rule)
				listview_updateby_id (hwnd, listview_getbytype (ptr_rule->type), PR_UPDATE_FORCE);
		}

		if (!g_rulesfile_info.is_readonly && NT_SUCCESS (rulesfile_save (hwnd)))
			remoteguard_setpending (CFG_RULE_TRIAL_PENDING, NULL);

		if (is_notify)
		{
			remoteguard_gettitle (str_title, RTL_NUMBER_OF (str_title));

			r_str_printf (str_text, RTL_NUMBER_OF (str_text), r_locale_getformat (IDS_RULETRIAL_REVERTED, L"%s"), s_ruletrial_name);

			r_tray_popup (hwnd, &GUID_TrayIcon, NIIF_WARNING, str_title, str_text);
		}
	}

	r_obj_dereference (rules);
}

VOID remoteguard_ruleondisconnect (
	_In_ HWND hwnd
)
{
	// nobody is left to confirm it, and nobody is there to see a popup
	remoteguard_ruledecide (hwnd, FALSE, FALSE);
}

VOID remoteguard_endruletrial (
	_In_ HWND hwnd
)
{
	PR_LIST rules;
	BOOLEAN is_waiting;

	// on exit an unconfirmed rule must not stay switched on in the saved rules file
	is_waiting = trial_iswaiting (&s_rule_trial);

	remoteguard_ruledecide (hwnd, FALSE, FALSE);

	trial_closetimer (&s_rule_trial);

	rules = s_ruletrial_rules;
	s_ruletrial_rules = NULL;

	trial_setidle (&s_rule_trial);

	if (rules)
	{
		if (is_waiting && !g_rulesfile_info.is_readonly && NT_SUCCESS (rulesfile_save (hwnd)))
			remoteguard_setpending (CFG_RULE_TRIAL_PENDING, NULL);

		r_obj_dereference (rules);
	}
}

// Allow rule trial: TRIAL_STATE_DECIDED means WM_REMOTEGUARD_ALLOWTRIALDONE is on its way.

static VOID remoteguard_formatallowconfirm (
	_Out_writes_ (length) LPWSTR buffer,
	_In_ ULONG_PTR length
);

static VOID remoteguard_allowontimeout (
	_In_ HWND hwnd
);

static APP_TRIAL s_allow_trial = {
	.format_content = &remoteguard_formatallowconfirm,
	.countdown_text = IDS_TRIAL_COUNTDOWN,
	.countdown_one_text = IDS_TRIAL_COUNTDOWN_ONE,
	.on_timeout = &remoteguard_allowontimeout,
	.timer_error = L"allow rule trial - only the dialog can revert",
	.timeout_ms = RULETRIAL_TIMEOUT_MS,
};

static PR_LIST s_allowtrial_rules = NULL; // referenced rules, owned from the start until the trial is done
static WCHAR s_allowtrial_name[0x80] = {0};

BOOLEAN remoteguard_isruletrialactive ()
{
	return trial_isactive (&s_rule_trial) || trial_isactive (&s_allow_trial);
}

// ui thread or timer thread
static VOID remoteguard_revertallowrules (
	_In_ PR_LIST rules
)
{
	PITEM_RULE ptr_rule;

	for (ULONG_PTR i = 0; i < r_obj_getlistsize (rules); i++)
	{
		ptr_rule = (PITEM_RULE)r_obj_getlistitem (rules, i);

		if (ptr_rule)
			rulesfile_ruleenable (ptr_rule, TRUE, TRUE);
	}

	if (!wfp_isfiltersinstalled ())
		return;

	for (ULONG_PTR i = 0; i < r_obj_getlistsize (rules); i++)
	{
		ptr_rule = (PITEM_RULE)r_obj_getlistitem (rules, i);

		if (ptr_rule)
			wfp_queuerulefilters (ptr_rule);
	}

	wfp_flushqueuedfilters_soon ();
}

// ui thread or timer thread
static VOID remoteguard_allowdecide (
	_In_ HWND hwnd,
	_In_ BOOLEAN is_keep,
	_In_ BOOLEAN is_notify
)
{
	if (!trial_decide (&s_allow_trial))
		return;

	if (is_keep)
	{
		r_log_v (LOG_LEVEL_INFO, NULL, TEXT (__FUNCTION__), 0, L"remote lockout guard: allow rule \"%s\" switched off, confirmed", s_allowtrial_name);
	}
	else
	{
		remoteguard_revertallowrules (s_allowtrial_rules);

		r_log_v (LOG_LEVEL_WARNING, NULL, TEXT (__FUNCTION__), 0, L"remote lockout guard: allow rule \"%s\" switched off, not confirmed in the remote desktop session, switched on again", s_allowtrial_name);
	}

	if (is_keep)
		remoteguard_setpending (CFG_ALLOW_TRIAL_PENDING, NULL);

	PostMessageW (hwnd, WM_REMOTEGUARD_ALLOWTRIALDONE, !is_keep, is_notify);
}

static VOID remoteguard_allowontimeout (
	_In_ HWND hwnd
)
{
	remoteguard_allowdecide (hwnd, FALSE, TRUE);
}

VOID remoteguard_checkallowrules (
	_In_ HWND hwnd,
	_In_ PR_LIST rules
)
{
	WCHAR str_title[0x80];
	WCHAR str_text[0x200];
	WCHAR name_buffer[0x80];
	PITEM_RULE ptr_rule;
	PR_LIST trial_rules = NULL;
	ULONG port;

	// filters on trial themselves: that trial covers the rule as well
	if (!wfp_isfiltersinstalled () || !remoteguard_isneeded () || remoteguard_isactive ())
		return;

	port = remoteguard_getrdpport ();

	for (ULONG_PTR i = 0; i < r_obj_getlistsize (rules); i++)
	{
		ptr_rule = (PITEM_RULE)r_obj_getlistitem (rules, i);

		if (!ptr_rule || ptr_rule->is_enabled || !remoteguard_isrdppermit (ptr_rule, port))
			continue;

		if (!trial_rules)
			trial_rules = r_obj_createlist (1, &r_obj_dereference);

		r_obj_addlistitem (trial_rules, r_obj_reference (ptr_rule), NULL);
	}

	if (!trial_rules)
		return;

	if (remoteguard_isrdpallowed (port))
	{
		r_obj_dereference (trial_rules);

		return;
	}

	if (trial_isactive (&s_rule_trial) || !trial_enter (&s_allow_trial, TRIAL_STATE_WAITING))
	{
		remoteguard_revertallowrules (trial_rules);

		remoteguard_formatrulenames (name_buffer, RTL_NUMBER_OF (name_buffer), trial_rules);

		r_log_v (LOG_LEVEL_WARNING, NULL, TEXT (__FUNCTION__), 0, L"remote lockout guard: allow rule \"%s\" switched off while another trial is open, switched on again", name_buffer);

		remoteguard_postrulerows (trial_rules);

		r_obj_dereference (trial_rules);

		rulesfile_save (hwnd);

		remoteguard_gettitle (str_title, RTL_NUMBER_OF (str_title));

		r_str_printf (str_text, RTL_NUMBER_OF (str_text), r_locale_getformat (IDS_ALLOWTRIAL_REVERTED, L"%s"), name_buffer);

		r_tray_popup (hwnd, &GUID_TrayIcon, NIIF_WARNING, str_title, str_text);

		return;
	}

	remoteguard_formatrulenames (s_allowtrial_name, RTL_NUMBER_OF (s_allowtrial_name), trial_rules);

	s_allowtrial_rules = trial_rules;

	// marker first: if bwall classic dies from here on, the next start switches the rules on again
	if (!NT_SUCCESS (remoteguard_setpending (CFG_ALLOW_TRIAL_PENDING, trial_rules)))
	{
		remoteguard_allowdecide (hwnd, FALSE, TRUE);
		return;
	}

	trial_startclock (&s_allow_trial, hwnd);

	r_log_v (LOG_LEVEL_INFO, NULL, TEXT (__FUNCTION__), 0, L"remote lockout guard: allow rule \"%s\" switched off, nothing else lets remote desktop in, on trial", s_allowtrial_name);

	PostMessageW (hwnd, WM_REMOTEGUARD_ALLOWCONFIRM, 0, 0);
}

static VOID remoteguard_formatallowconfirm (
	_Out_writes_ (length) LPWSTR buffer,
	_In_ ULONG_PTR length
)
{
	r_str_printf (buffer, length, r_locale_getformat (IDS_ALLOWTRIAL_CHANGED, L"%s"), s_allowtrial_name);
}

VOID remoteguard_showallowconfirm (
	_In_ HWND hwnd
)
{
	BOOLEAN is_keep;

	if (trial_showconfirm (hwnd, &s_allow_trial, &is_keep))
		remoteguard_allowdecide (hwnd, is_keep, TRUE);
}

VOID remoteguard_onallowtrialdone (
	_In_ HWND hwnd,
	_In_ BOOLEAN is_reverted,
	_In_ BOOLEAN is_notify
)
{
	WCHAR str_title[0x80];
	WCHAR str_text[0x200];
	PR_LIST rules;

	// Finish an entered timeout before another run can reuse the static trial.
	trial_closetimer (&s_allow_trial);

	rules = s_allowtrial_rules;
	s_allowtrial_rules = NULL;

	trial_setidle (&s_allow_trial);

	if (!rules)
		return;

	if (is_reverted)
	{
		remoteguard_postrulerows (rules);

		if (!g_rulesfile_info.is_readonly && NT_SUCCESS (rulesfile_save (hwnd)))
			remoteguard_setpending (CFG_ALLOW_TRIAL_PENDING, NULL);

		if (is_notify)
		{
			remoteguard_gettitle (str_title, RTL_NUMBER_OF (str_title));

			r_str_printf (str_text, RTL_NUMBER_OF (str_text), r_locale_getformat (IDS_ALLOWTRIAL_REVERTED, L"%s"), s_allowtrial_name);

			r_tray_popup (hwnd, &GUID_TrayIcon, NIIF_WARNING, str_title, str_text);
		}
	}

	r_obj_dereference (rules);
}

VOID remoteguard_allowondisconnect (
	_In_ HWND hwnd
)
{
	// nobody is left to confirm it, and nobody is there to see a popup
	remoteguard_allowdecide (hwnd, FALSE, FALSE);
}

VOID remoteguard_allowtrialcleanup (
	_In_ HWND hwnd
)
{
	remoteguard_restorepending (hwnd, CFG_ALLOW_TRIAL_PENDING, TRUE);
}

VOID remoteguard_endallowtrial (
	_In_ HWND hwnd
)
{
	PR_LIST rules;
	BOOLEAN is_waiting;

	is_waiting = trial_iswaiting (&s_allow_trial);

	remoteguard_allowdecide (hwnd, FALSE, FALSE);

	trial_closetimer (&s_allow_trial);

	rules = s_allowtrial_rules;
	s_allowtrial_rules = NULL;

	trial_setidle (&s_allow_trial);

	if (rules)
	{
		if (is_waiting && !g_rulesfile_info.is_readonly && NT_SUCCESS (rulesfile_save (hwnd)))
			remoteguard_setpending (CFG_ALLOW_TRIAL_PENDING, NULL);

		r_obj_dereference (rules);
	}
}
