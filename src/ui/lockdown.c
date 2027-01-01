// Copyright (c) 2027 Bolle - https://github.com/Bolle1987

#include "lib/routine.h"
#include "ui/lockdown.h"
#include "res/resource.h"
#include "app/messagebox.h"
#include "app/messages.h"
#include "core/config_keys.h"
#include "core/model.h"
#include "core/rulesfile.h"
#include "core/state.h"
#include "wfp/wfp.h"
#include "ui/remoteguard.h"
#include "ui/tabs.h"
#include "ui/toolbar.h"
#include "ui/trial.h"

// menu images, in IDM_LOCKDOWN_NORMAL..IDM_LOCKDOWN_ALL order
static CONST ULONG s_lockdown_png_ids[] = {
	IDP_LOCKDOWN_NORMAL,
	IDP_LOCKDOWN_RESTRICTED,
	IDP_LOCKDOWN_INBOUND,
	IDP_LOCKDOWN_OUTBOUND,
	IDP_LOCKDOWN_ALL,
};

static CONST UINT s_lockdown_menu_ids[] = {
	IDM_LOCKDOWN_NORMAL,
	IDM_LOCKDOWN_RESTRICTED,
	IDM_LOCKDOWN_INBOUND,
	IDM_LOCKDOWN_OUTBOUND,
	IDM_LOCKDOWN_ALL,
};

C_ASSERT (RTL_NUMBER_OF (s_lockdown_png_ids) == RTL_NUMBER_OF (s_lockdown_menu_ids));
C_ASSERT (IDM_LOCKDOWN_ALL - IDM_LOCKDOWN_NORMAL == LOCKDOWN_BLOCK_ALL - LOCKDOWN_NORMAL);

static HBITMAP s_lockdown_bitmaps[RTL_NUMBER_OF (s_lockdown_png_ids)] = {0}; // ui thread only

// "Lift emergency lock after", in IDM_LOCKDOWN_AUTOREVERT_NEVER..IDM_LOCKDOWN_AUTOREVERT_1HOUR order
static CONST LONG s_lockdown_autorevert_minutes[] = {
	0, // never
	15,
	60,
};

C_ASSERT (IDM_LOCKDOWN_AUTOREVERT_1HOUR - IDM_LOCKDOWN_AUTOREVERT_NEVER == RTL_NUMBER_OF (s_lockdown_autorevert_minutes) - 1);

static volatile LONG64 s_autorevert_deadline = 0; // GetTickCount64 () at which the emergency mode is lifted, 0 = none; written on the ui thread only
static volatile LONG64 s_autorevert_until = 0; // the same moment as unix time, for the tooltip

static BOOLEAN lockdown_iswaiting ();

ENUM_LOCKDOWN_MODE lockdown_getmode ()
{
	LONG mode;

	mode = config.lockdown_mode;

	if (mode < LOCKDOWN_NORMAL || mode >= LOCKDOWN_MODE_COUNT)
		return LOCKDOWN_NORMAL;

	return (ENUM_LOCKDOWN_MODE)mode;
}

ENUM_LOCKDOWN_SCOPE lockdown_getscope ()
{
	LONG scope;

	scope = config.lockdown_scope;

	if (scope < LOCKDOWN_SCOPE_ALL || scope >= LOCKDOWN_SCOPE_COUNT)
		return LOCKDOWN_SCOPE_ALL;

	return (ENUM_LOCKDOWN_SCOPE)scope;
}

// IDM_LOCKDOWN_WAN..IDM_LOCKDOWN_WANLAN in menu order; the enum order differs because it starts
// with the default
static CONST ENUM_LOCKDOWN_SCOPE s_lockdown_menu_scopes[] = {
	LOCKDOWN_SCOPE_INTERNET, // IDM_LOCKDOWN_WAN
	LOCKDOWN_SCOPE_LAN, // IDM_LOCKDOWN_LAN
	LOCKDOWN_SCOPE_ALL, // IDM_LOCKDOWN_WANLAN
};

C_ASSERT (RTL_NUMBER_OF (s_lockdown_menu_scopes) == LOCKDOWN_SCOPE_COUNT);
C_ASSERT (IDM_LOCKDOWN_WANLAN - IDM_LOCKDOWN_WAN == RTL_NUMBER_OF (s_lockdown_menu_scopes) - 1);

ENUM_LOCKDOWN_SCOPE lockdown_getscopebyid (
	_In_ UINT item_id
)
{
	if (item_id < IDM_LOCKDOWN_WAN || item_id > IDM_LOCKDOWN_WANLAN)
		return LOCKDOWN_SCOPE_ALL;

	return s_lockdown_menu_scopes[item_id - IDM_LOCKDOWN_WAN];
}

static UINT lockdown_getscopeid (
	_In_ ENUM_LOCKDOWN_SCOPE scope
)
{
	for (UINT i = 0; i < RTL_NUMBER_OF (s_lockdown_menu_scopes); i++)
	{
		if (s_lockdown_menu_scopes[i] == scope)
			return IDM_LOCKDOWN_WAN + i;
	}

	return IDM_LOCKDOWN_WANLAN;
}

static LPWSTR lockdown_getscopename (
	_In_ ENUM_LOCKDOWN_SCOPE scope
)
{
	switch (scope)
	{
		case LOCKDOWN_SCOPE_INTERNET:
		{
			return r_locale_getstring (IDS_LOCKDOWN_STATE_WAN);
		}

		case LOCKDOWN_SCOPE_LAN:
		{
			return r_locale_getstring (IDS_LOCKDOWN_STATE_LAN);
		}
	}

	return r_locale_getstring (IDS_LOCKDOWN_STATE_WANLAN);
}

LPWSTR lockdown_getmodename (
	_In_ ENUM_LOCKDOWN_MODE mode
)
{
	switch (mode)
	{
		case LOCKDOWN_RESTRICTED:
		{
			return r_locale_getstring (IDS_LOCKDOWN_RESTRICTED);
		}

		case LOCKDOWN_BLOCK_INBOUND:
		{
			return r_locale_getstring (IDS_LOCKDOWN_INBOUND);
		}

		case LOCKDOWN_BLOCK_OUTBOUND:
		{
			return r_locale_getstring (IDS_LOCKDOWN_OUTBOUND);
		}

		case LOCKDOWN_BLOCK_ALL:
		{
			return r_locale_getstring (IDS_LOCKDOWN_ALL);
		}
	}

	return r_locale_getstring (IDS_LOCKDOWN_NORMAL);
}

PR_STRING lockdown_getfullname (
	_In_ ENUM_LOCKDOWN_MODE mode,
	_In_ ENUM_LOCKDOWN_SCOPE scope
)
{
	if (mode == LOCKDOWN_NORMAL)
		return r_obj_createstring (lockdown_getmodename (mode));

	return r_obj_concatstrings (3, lockdown_getmodename (mode), L" \x00B7 ", lockdown_getscopename (scope));
}

static BOOLEAN lockdown_isemergency (
	_In_ ENUM_LOCKDOWN_MODE mode
)
{
	return (mode == LOCKDOWN_BLOCK_INBOUND || mode == LOCKDOWN_BLOCK_OUTBOUND || mode == LOCKDOWN_BLOCK_ALL);
}

PR_STRING lockdown_getstatetext (
	_In_ ENUM_LOCKDOWN_MODE mode
)
{
	PR_STRING full_name;
	PR_STRING until_time = NULL;
	PR_STRING string;
	LONG64 until;

	full_name = lockdown_getfullname (mode, lockdown_getscope ());

	until = _InterlockedCompareExchange64 (&s_autorevert_until, 0, 0);

	// FDTF_NOAUTOREADINGORDER: without it the shell puts invisible direction marks (U+200E,
	// U+200F) around the time, which then end up in the tooltip text
	if (until && lockdown_isemergency (mode))
		until_time = r_format_unixtime (until, FDTF_SHORTTIME | FDTF_NOAUTOREADINGORDER);

	// strip any such marks a locale still adds
	if (until_time)
	{
		ULONG_PTR length = 0;

		for (ULONG_PTR i = 0; i < until_time->length / sizeof (WCHAR); i++)
		{
			WCHAR chr = until_time->buffer[i];

			if (chr == 0x200E || chr == 0x200F || (chr >= 0x202A && chr <= 0x202E))
				continue;

			until_time->buffer[length++] = chr;
		}

		until_time->buffer[length] = UNICODE_NULL;
		until_time->length = length * sizeof (WCHAR);
	}

	// joined instead of a localized "%s" format, see menus_getsafenameformat in menus.c
	if (until_time)
	{
		string = r_obj_concatstrings (7, r_locale_getstring (IDS_LOCKDOWN), L": ", full_name->buffer, L" \x00B7 ", r_locale_getstring (IDS_LOCKDOWN_UNTIL), L" ", until_time->buffer);

		r_obj_dereference (until_time);
	}
	else
	{
		string = r_obj_concatstrings (3, r_locale_getstring (IDS_LOCKDOWN), L": ", full_name->buffer);
	}

	r_obj_dereference (full_name);

	return string;
}

LONG lockdown_getimageid (
	_In_ ENUM_LOCKDOWN_MODE mode
)
{
	if (mode < LOCKDOWN_NORMAL || mode >= LOCKDOWN_MODE_COUNT)
		mode = LOCKDOWN_NORMAL;

	return (LONG)s_lockdown_png_ids[mode];
}

VOID lockdown_loadimages (
	_In_ LONG dpi_value
)
{
	LONG size_small;

	size_small = r_dc_getsystemmetrics (SM_CXSMICON, dpi_value);

	for (ULONG_PTR i = 0; i < RTL_NUMBER_OF (s_lockdown_png_ids); i++)
	{
		SAFE_DELETE_OBJECT (s_lockdown_bitmaps[i]);

		r_res_loadimage (r_sys_getimagebase (), L"PNG", MAKEINTRESOURCE (s_lockdown_png_ids[i]), &GUID_ContainerFormatPng, size_small, size_small, &s_lockdown_bitmaps[i]);
	}
}

HBITMAP lockdown_getbitmap (
	_In_ ENUM_LOCKDOWN_MODE mode
)
{
	if (mode < LOCKDOWN_NORMAL || mode >= LOCKDOWN_MODE_COUNT)
		mode = LOCKDOWN_NORMAL;

	return s_lockdown_bitmaps[mode];
}

VOID lockdown_destroyimages ()
{
	for (ULONG_PTR i = 0; i < RTL_NUMBER_OF (s_lockdown_bitmaps); i++)
		SAFE_DELETE_OBJECT (s_lockdown_bitmaps[i]);
}

// the image next to the text; unlike a checkmark bitmap it keeps the radio state visible, the
// checked item gets the menu's check background behind it
static VOID lockdown_setitemimage (
	_In_ HMENU hmenu,
	_In_ UINT item_id,
	_In_opt_ HBITMAP hbitmap
)
{
	MENUITEMINFOW mii = {0};

	if (!hbitmap)
		return;

	mii.cbSize = sizeof (mii);
	mii.fMask = MIIM_BITMAP;
	mii.hbmpItem = hbitmap;

	SetMenuItemInfoW (hmenu, item_id, FALSE, &mii);
}

// by command id: the mode group has no contiguous positions
static VOID lockdown_setitemradio (
	_In_ HMENU hmenu,
	_In_ UINT item_id,
	_In_ BOOLEAN is_checked
)
{
	MENUITEMINFOW mii = {0};

	mii.cbSize = sizeof (mii);
	mii.fMask = MIIM_FTYPE | MIIM_STATE;

	if (!GetMenuItemInfoW (hmenu, item_id, FALSE, &mii))
		return;

	mii.fType |= MFT_RADIOCHECK;

	if (is_checked)
	{
		mii.fState |= MFS_CHECKED;
	}
	else
	{
		mii.fState &= ~MFS_CHECKED;
	}

	SetMenuItemInfoW (hmenu, item_id, FALSE, &mii);
}

VOID lockdown_preparemenu (
	_In_ HMENU hsubmenu
)
{
	LPWSTR mode_texts[] = {
		r_locale_getstring (IDS_LOCKDOWN_NORMAL),
		r_locale_getstring (IDS_LOCKDOWN_RESTRICTED),
		r_locale_getstring (IDS_LOCKDOWN_INBOUND),
		r_locale_getstring (IDS_LOCKDOWN_OUTBOUND),
		r_locale_getstring (IDS_LOCKDOWN_ALL),
	};

	ENUM_LOCKDOWN_MODE mode;
	ENUM_LOCKDOWN_SCOPE scope;
	BOOLEAN is_enabled;

	C_ASSERT (RTL_NUMBER_OF (mode_texts) == LOCKDOWN_MODE_COUNT);

	mode = lockdown_getmode ();
	scope = lockdown_getscope ();

	for (ULONG_PTR i = 0; i < RTL_NUMBER_OF (mode_texts); i++)
		r_menu_setitemtext (hsubmenu, IDM_LOCKDOWN_NORMAL + (UINT)i, FALSE, mode_texts[i]);

	r_menu_setitemtext (hsubmenu, IDM_LOCKDOWN_WAN, FALSE, r_locale_getstring (IDS_LOCKDOWN_WAN));
	r_menu_setitemtext (hsubmenu, IDM_LOCKDOWN_LAN, FALSE, r_locale_getstring (IDS_LOCKDOWN_LAN));
	r_menu_setitemtext (hsubmenu, IDM_LOCKDOWN_WANLAN, FALSE, r_locale_getstring (IDS_LOCKDOWN_WANLAN));

	r_menu_setitemtext (hsubmenu, IDM_LOCKDOWN_AUTOREVERT_NEVER, FALSE, r_locale_getstring (IDS_LOCKDOWN_AUTOREVERT_NEVER));
	r_menu_setitemtext (hsubmenu, IDM_LOCKDOWN_AUTOREVERT_15MIN, FALSE, r_locale_getstring (IDS_LOCKDOWN_AUTOREVERT_15MIN));
	r_menu_setitemtext (hsubmenu, IDM_LOCKDOWN_AUTOREVERT_1HOUR, FALSE, r_locale_getstring (IDS_LOCKDOWN_AUTOREVERT_1HOUR));

	for (ULONG_PTR i = 0; i < RTL_NUMBER_OF (s_lockdown_menu_ids); i++)
		lockdown_setitemimage (hsubmenu, s_lockdown_menu_ids[i], s_lockdown_bitmaps[i]);

	// the modes one by one: CheckMenuRadioItem would walk every position between Normal and
	// Block all, the separator included
	for (UINT i = IDM_LOCKDOWN_NORMAL; i <= IDM_LOCKDOWN_ALL; i++)
		lockdown_setitemradio (hsubmenu, i, i == IDM_LOCKDOWN_NORMAL + (UINT)mode);

	r_menu_checkitem (hsubmenu, IDM_LOCKDOWN_WAN, IDM_LOCKDOWN_WANLAN, MF_BYCOMMAND, lockdown_getscopeid (scope));

	// a value from the ini that is none of the three leaves the group unchecked
	for (UINT i = 0; i < RTL_NUMBER_OF (s_lockdown_autorevert_minutes); i++)
	{
		if (s_lockdown_autorevert_minutes[i] == lockdown_getautorevert ())
			r_menu_checkitem (hsubmenu, IDM_LOCKDOWN_AUTOREVERT_NEVER, IDM_LOCKDOWN_AUTOREVERT_1HOUR, MF_BYCOMMAND, IDM_LOCKDOWN_AUTOREVERT_NEVER + i);
	}

	// with an image next to every entry the radio mark is not drawn, so the current mode is
	// shown in bold instead
	SetMenuDefaultItem (hsubmenu, IDM_LOCKDOWN_NORMAL + (UINT)mode, FALSE);

	// the lockdown filters live in bwall classic's sublayer: without the filters there is nothing to
	// put them into, and while a re-apply runs a mode change waits for it (lockdown_setmode)
	is_enabled = wfp_isfiltersinstalled () && !wfp_isfiltersapplying ();

	for (UINT i = IDM_LOCKDOWN_NORMAL; i <= IDM_LOCKDOWN_ALL; i++)
		r_menu_enableitem (hsubmenu, i, FALSE, is_enabled && (i == IDM_LOCKDOWN_NORMAL || !lockdown_iswaiting ()));

	for (UINT i = IDM_LOCKDOWN_WAN; i <= IDM_LOCKDOWN_WANLAN; i++)
		r_menu_enableitem (hsubmenu, i, FALSE, is_enabled && mode != LOCKDOWN_NORMAL && !lockdown_iswaiting ());
}

VOID lockdown_showmenu (
	_In_ HWND hwnd
)
{
	HMENU hmenu, hsubmenu;
	RECT rect = {0};
	POINT point = {0};
	PPOINT ppoint = NULL;

	hmenu = LoadMenuW (r_sys_getimagebase (), MAKEINTRESOURCE (IDM_TRAY));

	if (!hmenu)
		return;

	// the popup of the tray menu
	hsubmenu = GetSubMenu (GetSubMenu (hmenu, 0), LOCKDOWN_ID);

	if (hsubmenu)
	{
		lockdown_preparemenu (hsubmenu);

		if (config.htoolbar && SendMessageW (config.htoolbar, TB_GETRECT, IDM_LOCKDOWN_MENU, (LPARAM)&rect))
		{
			MapWindowPoints (config.htoolbar, HWND_DESKTOP, (LPPOINT)&rect, 2);

			point.x = rect.left;
			point.y = rect.bottom;

			ppoint = &point;
		}

		toolbar_beginmenu ();

		r_menu_popup (hsubmenu, hwnd, ppoint, 0);

		toolbar_endmenu (IDM_LOCKDOWN_MENU);
	}

	DestroyMenu (hmenu);
}

// Remote desktop trial: the mode is applied at once and the previous one noted. The countdown dialog
// on the ui thread and a thread pool timer (deadline plus a grace second) race for the decision;
// whichever moves the state from TRIAL_STATE_WAITING first decides (lockdown_decide), the other
// finds it moved on. The revert is just wfp_lockdown_apply, so it also works from the timer thread
// while the ui thread is stuck; the interface follows through WM_LOCKDOWN_TRIALDONE.

static VOID lockdown_formatconfirm (
	_Out_writes_ (length) LPWSTR buffer,
	_In_ ULONG_PTR length
);

static VOID lockdown_ontimeout (
	_In_ HWND hwnd
);

static APP_TRIAL s_lockdown_trial = {
	.format_content = &lockdown_formatconfirm,
	.countdown_text = IDS_TRIAL_COUNTDOWN,
	.countdown_one_text = IDS_TRIAL_COUNTDOWN_ONE,
	.on_timeout = &lockdown_ontimeout,
	.timer_error = L"network access trial - only the dialog can revert",
	.timeout_ms = LOCKDOWN_TRIAL_TIMEOUT_MS,
};

static LONG64 s_previous_deadline;
static LONG64 s_previous_until;
static BOOLEAN s_restore_deadline;
static volatile LONG s_trial_mode = LOCKDOWN_NORMAL;
static volatile LONG s_trial_previous = LOCKDOWN_NORMAL;
static volatile LONG s_trial_scope = LOCKDOWN_SCOPE_ALL;
static volatile LONG s_trial_previous_scope = LOCKDOWN_SCOPE_ALL;

static BOOLEAN lockdown_istrusted (
	_In_ ULONG app_hash
)
{
	PITEM_APP ptr_app;
	BOOLEAN is_trusted;

	ptr_app = rulesfile_getappitem (app_hash);

	if (!ptr_app)
		return FALSE;

	is_trusted = (ptr_app->is_lockdownallowed && ptr_app->is_enabled);

	r_obj_dereference (ptr_app);

	return is_trusted;
}

// "Trusted apps only" keeps every permit of a trusted app (wfp_lockdown_createfilters), so remote
// desktop gets through when svchost.exe or the remote desktop service itself is trusted
static BOOLEAN lockdown_isrdpblocked (
	_In_ ENUM_LOCKDOWN_MODE mode
)
{
	R_STRINGREF service_name;

	switch (mode)
	{
		case LOCKDOWN_BLOCK_INBOUND:
		case LOCKDOWN_BLOCK_ALL:
		{
			return TRUE;
		}

		case LOCKDOWN_RESTRICTED:
		{
			if (config.svchost_hash && lockdown_istrusted (config.svchost_hash))
				return FALSE;

			r_obj_initializestringref (&service_name, REMOTEGUARD_RDP_SERVICE);

			return !lockdown_istrusted (r_str_gethash2 (&service_name, TRUE));
		}
	}

	return FALSE;
}

static BOOLEAN lockdown_iswaiting ()
{
	return trial_isactive (&s_lockdown_trial);
}

// ui thread or timer thread
static VOID lockdown_decide (
	_In_ HWND hwnd,
	_In_ BOOLEAN is_keep,
	_In_ BOOLEAN is_notify
)
{
	ENUM_LOCKDOWN_MODE previous;
	ENUM_LOCKDOWN_SCOPE previous_scope;
	BOOLEAN is_reverted = FALSE;

	if (!trial_decide (&s_lockdown_trial))
		return;

	if (is_keep)
	{
		r_log_v (LOG_LEVEL_INFO, NULL, TEXT (__FUNCTION__), 0, L"network access: trial of mode %d ended, mode %d stays", s_trial_mode, config.lockdown_mode);
	}
	else if (config.lockdown_mode == s_trial_mode && config.lockdown_scope == s_trial_scope) // not already left, e.g. filters switched off
	{
		previous = (ENUM_LOCKDOWN_MODE)_InterlockedCompareExchange (&s_trial_previous, 0, 0);
		previous_scope = (ENUM_LOCKDOWN_SCOPE)_InterlockedCompareExchange (&s_trial_previous_scope, 0, 0);

		// "Normal" only closes the session and cannot fail; a mode that has to be built again
		// would wait for a running re-apply (see lockdown_setmode), so fall back to "Normal"
		if (previous == LOCKDOWN_NORMAL || wfp_isfiltersapplying () ||
			(s_previous_deadline && s_previous_deadline <= (LONG64)GetTickCount64 ()) || !wfp_lockdown_apply (previous, previous_scope))
			wfp_lockdown_apply (LOCKDOWN_NORMAL, LOCKDOWN_SCOPE_ALL);
		else
			s_restore_deadline = TRUE;

		r_log_v (LOG_LEVEL_WARNING, NULL, TEXT (__FUNCTION__), 0, L"network access: mode %d not confirmed in the remote desktop session, back to mode %d", s_trial_mode, config.lockdown_mode);

		is_reverted = is_notify;
	}

	PostMessageW (hwnd, WM_LOCKDOWN_TRIALDONE, is_reverted, 0);
}

static VOID lockdown_ontimeout (
	_In_ HWND hwnd
)
{
	lockdown_decide (hwnd, FALSE, TRUE);
}

static VOID lockdown_starttrial (
	_In_ HWND hwnd,
	_In_ ENUM_LOCKDOWN_MODE previous,
	_In_ ENUM_LOCKDOWN_SCOPE previous_scope,
	_In_ ENUM_LOCKDOWN_MODE mode,
	_In_ ENUM_LOCKDOWN_SCOPE scope
)
{
	if (!trial_enter (&s_lockdown_trial, TRIAL_STATE_WAITING))
		return;

	s_restore_deadline = FALSE;
	_InterlockedExchange (&s_trial_mode, mode);
	_InterlockedExchange (&s_trial_previous, previous);
	_InterlockedExchange (&s_trial_scope, scope);
	_InterlockedExchange (&s_trial_previous_scope, previous_scope);

	trial_startclock (&s_lockdown_trial, hwnd);

	if (!s_lockdown_trial.timer)
	{
		lockdown_decide (hwnd, FALSE, TRUE);
		return;
	}

	r_log_v (LOG_LEVEL_INFO, NULL, TEXT (__FUNCTION__), 0, L"network access: remote desktop session, mode %d (scope %d) on trial, mode %d (scope %d) before", mode, scope, previous, previous_scope);

	PostMessageW (hwnd, WM_LOCKDOWN_CONFIRM, 0, 0);
}

static VOID lockdown_formatconfirm (
	_Out_writes_ (length) LPWSTR buffer,
	_In_ ULONG_PTR length
)
{
	r_str_copy (buffer, length, r_locale_getstring (IDS_LOCKDOWN_CHANGED));
}

VOID lockdown_showconfirm (
	_In_ HWND hwnd
)
{
	BOOLEAN is_keep;

	if (trial_showconfirm (hwnd, &s_lockdown_trial, &is_keep))
		lockdown_decide (hwnd, is_keep, TRUE);
}

VOID lockdown_ontrialdone (
	_In_ HWND hwnd,
	_In_ BOOLEAN is_reverted
)
{
	WCHAR str_title[0x80];
	WCHAR str_text[0x200];
	PR_STRING full_name;

	trial_closetimer (&s_lockdown_trial);

	if (s_restore_deadline && lockdown_isemergency (lockdown_getmode ()))
	{
		LONG64 remaining = s_previous_deadline - (LONG64)GetTickCount64 ();

		KillTimer (hwnd, TIMERID_LOCKDOWN_AUTOREVERT);
		_InterlockedExchange64 (&s_autorevert_deadline, s_previous_deadline);
		_InterlockedExchange64 (&s_autorevert_until, s_previous_until);

		if (s_previous_deadline && (remaining <= 0 || !SetTimer (hwnd, TIMERID_LOCKDOWN_AUTOREVERT, (UINT)remaining, NULL)))
			wfp_lockdown_apply (LOCKDOWN_NORMAL, LOCKDOWN_SCOPE_ALL);
	}

	trial_setidle (&s_lockdown_trial);
	lockdown_updateinterface (hwnd);

	if (!is_reverted)
		return;

	remoteguard_gettitle (str_title, RTL_NUMBER_OF (str_title));

	full_name = lockdown_getfullname (lockdown_getmode (), lockdown_getscope ());

	r_str_printf (str_text, RTL_NUMBER_OF (str_text), r_locale_getformat (IDS_LOCKDOWN_REVERTED, L"%s"), full_name->buffer);

	r_obj_dereference (full_name);

	r_tray_popup (hwnd, &GUID_TrayIcon, NIIF_WARNING, str_title, str_text);
}

VOID lockdown_ondisconnect (
	_In_ HWND hwnd
)
{
	ENUM_LOCKDOWN_MODE mode;

	// an undecided trial is reverted first regardless of the option: nobody is left to
	// confirm it or to see a popup
	lockdown_decide (hwnd, FALSE, FALSE);

	if (!r_config_getboolean (CFG_LOCKDOWN_RESET_ON_DISCONNECT, TRUE, NULL))
		return;

	mode = lockdown_getmode ();

	if (!lockdown_isrdpblocked (mode))
		return;

	wfp_lockdown_apply (LOCKDOWN_NORMAL, LOCKDOWN_SCOPE_ALL);

	r_log_v (LOG_LEVEL_WARNING, NULL, TEXT (__FUNCTION__), 0, L"network access: remote desktop session disconnected, mode %d blocked remote desktop - back to Normal", mode);

	lockdown_updateinterface (hwnd);
}

VOID lockdown_canceltrial ()
{
	trial_setidle (&s_lockdown_trial);

	trial_closetimer (&s_lockdown_trial);
}

VOID lockdown_setmode (
	_In_ HWND hwnd,
	_In_ ENUM_LOCKDOWN_MODE mode
)
{
	ENUM_LOCKDOWN_MODE previous;
	ENUM_LOCKDOWN_SCOPE scope;

	if (mode < LOCKDOWN_NORMAL || mode >= LOCKDOWN_MODE_COUNT)
		return;

	previous = lockdown_getmode ();
	scope = lockdown_getscope (); // kept from mode to mode, "Internet and LAN" after Normal

	if (mode != previous)
	{
		// Back to Normal only closes the lockdown session and is always possible (it also ends an undecided
		// trial). Any other mode must not start while a re-apply holds a transaction: the apply thread talks
		// to this window, which would then be stuck waiting for BFE.
		if (mode != LOCKDOWN_NORMAL && (!wfp_isfiltersinstalled () || wfp_isfiltersapplying () || lockdown_iswaiting () || remoteguard_isactive ()))
		{
			MessageBeep (MB_ICONWARNING);
		}
		else if (!wfp_lockdown_apply (mode, (mode == LOCKDOWN_NORMAL) ? LOCKDOWN_SCOPE_ALL : scope))
		{
			messagebox_show (hwnd, MB_OK | MB_ICONERROR, NULL, r_locale_getstring (IDS_LOCKDOWN_FAILED));
		}
		else
		{
			if (mode != LOCKDOWN_NORMAL)
			{
				s_previous_deadline = s_autorevert_deadline;
				s_previous_until = s_autorevert_until;
			}

			lockdown_restartautorevert (hwnd);

			if (mode == LOCKDOWN_NORMAL)
			{
				// the dialog sees the trial gone and closes; keeping "Normal" is what was asked for
				lockdown_decide (hwnd, TRUE, FALSE);
			}
			else if (lockdown_getmode () == mode && remoteguard_isneeded () && lockdown_isrdpblocked (mode))
			{
				lockdown_starttrial (hwnd, previous, scope, mode, scope);
			}
		}
	}

	lockdown_updateinterface (hwnd);
}

VOID lockdown_setscope (
	_In_ HWND hwnd,
	_In_ ENUM_LOCKDOWN_SCOPE scope
)
{
	ENUM_LOCKDOWN_SCOPE previous_scope;
	ENUM_LOCKDOWN_MODE mode;

	if (scope < LOCKDOWN_SCOPE_ALL || scope >= LOCKDOWN_SCOPE_COUNT)
		return;

	mode = lockdown_getmode ();
	previous_scope = lockdown_getscope ();

	if (scope != previous_scope)
	{
		if (mode == LOCKDOWN_NORMAL || !wfp_isfiltersinstalled () || wfp_isfiltersapplying () || lockdown_iswaiting () || remoteguard_isactive ())
		{
			MessageBeep (MB_ICONWARNING);
		}
		else if (!wfp_lockdown_apply (mode, scope))
		{
			messagebox_show (hwnd, MB_OK | MB_ICONERROR, NULL, r_locale_getstring (IDS_LOCKDOWN_FAILED));
		}
		else if (previous_scope != LOCKDOWN_SCOPE_ALL && remoteguard_isneeded () && lockdown_isrdpblocked (mode))
		{
			// changing from a narrower scope can block addresses that were open before, and the
			// remote desktop client may be among them, so this goes on trial as well
			s_previous_deadline = s_autorevert_deadline;
			s_previous_until = s_autorevert_until;
			lockdown_starttrial (hwnd, mode, previous_scope, mode, scope);
		}
	}

	lockdown_updateinterface (hwnd);
}

LONG lockdown_getautorevert ()
{
	LONG minutes;

	minutes = r_config_getlong (CFG_LOCKDOWN_AUTO_REVERT, 15, NULL); // 0 = never

	if (minutes <= 0)
		return 0;

	return min (minutes, LOCKDOWN_AUTOREVERT_MAX_MINUTES);
}

static VOID lockdown_stopautorevert (
	_In_ HWND hwnd
)
{
	_InterlockedExchange64 (&s_autorevert_deadline, 0);
	_InterlockedExchange64 (&s_autorevert_until, 0);

	KillTimer (hwnd, TIMERID_LOCKDOWN_AUTOREVERT);
}

VOID lockdown_restartautorevert (
	_In_ HWND hwnd
)
{
	LONG minutes;

	minutes = lockdown_getautorevert ();

	if (!minutes || !lockdown_isemergency (lockdown_getmode ()))
	{
		lockdown_stopautorevert (hwnd);

		return;
	}

	_InterlockedExchange64 (&s_autorevert_deadline, (LONG64)GetTickCount64 () + (LONG64)minutes * 60000);
	_InterlockedExchange64 (&s_autorevert_until, r_unixtime_now () + (LONG64)minutes * 60);

	if (!SetTimer (hwnd, TIMERID_LOCKDOWN_AUTOREVERT, (UINT)minutes * 60000, NULL))
	{
		lockdown_stopautorevert (hwnd);
		wfp_lockdown_apply (LOCKDOWN_NORMAL, LOCKDOWN_SCOPE_ALL);
	}
}

VOID lockdown_setautorevert (
	_In_ HWND hwnd,
	_In_ UINT item_id
)
{
	if (item_id < IDM_LOCKDOWN_AUTOREVERT_NEVER || item_id > IDM_LOCKDOWN_AUTOREVERT_1HOUR)
		return;

	r_config_setlong (CFG_LOCKDOWN_AUTO_REVERT, s_lockdown_autorevert_minutes[item_id - IDM_LOCKDOWN_AUTOREVERT_NEVER], NULL);

	lockdown_restartautorevert (hwnd);

	lockdown_updateinterface (hwnd);
}

BOOLEAN lockdown_ontimer (
	_In_ HWND hwnd,
	_In_ WPARAM timer_id
)
{
	WCHAR str_text[0x200];
	ENUM_LOCKDOWN_MODE mode;
	LONG64 deadline;
	LONG64 now;

	if (timer_id != TIMERID_LOCKDOWN_AUTOREVERT)
		return FALSE;

	KillTimer (hwnd, TIMERID_LOCKDOWN_AUTOREVERT);

	mode = lockdown_getmode ();
	deadline = _InterlockedCompareExchange64 (&s_autorevert_deadline, 0, 0);

	if (!deadline || !lockdown_isemergency (mode))
	{
		lockdown_stopautorevert (hwnd);

		return TRUE;
	}

	now = (LONG64)GetTickCount64 ();

	if (now < deadline && SetTimer (hwnd, TIMERID_LOCKDOWN_AUTOREVERT, (UINT)(deadline - now), NULL))
		return TRUE;

	r_log_v (LOG_LEVEL_WARNING, NULL, TEXT (__FUNCTION__), 0, L"network access: emergency mode %d lifted automatically after the time limit, back to Normal", mode);

	lockdown_setmode (hwnd, LOCKDOWN_NORMAL);

	if (lockdown_getmode () == LOCKDOWN_NORMAL)
	{
		r_str_copy (str_text, RTL_NUMBER_OF (str_text), r_locale_getstring (IDS_LOCKDOWN_AUTOREVERTED));

		r_tray_popup (hwnd, &GUID_TrayIcon, NIIF_INFO, r_app_getname (), str_text);
	}

	return TRUE;
}

VOID lockdown_updateinterface (
	_In_ HWND hwnd
)
{
	if (!lockdown_isemergency (lockdown_getmode ()))
		lockdown_stopautorevert (hwnd);

	toolbar_setlockdownstate ();

	toolbar_settrayicon (hwnd, wfp_getinstalltype ());

	// "Trusted apps only" keeps the "Trusted apps" tab in the strip even when it is empty
	tabs_updatetrusted (hwnd);
}

HICON lockdown_createicon (
	_In_ HICON hbase,
	_In_ LONG icon_size,
	_In_ ENUM_LOCKDOWN_MODE mode
)
{
	BITMAPINFO bmi = {0};
	ICONINFO icon_info = {0};
	HBITMAP hoverlay = NULL, hcolor = NULL, hmask = NULL;
	HBITMAP hold;
	HDC hdc_screen = NULL, hdc_memory = NULL;
	PULONG pixels = NULL, overlay_pixels = NULL;
	HICON hicon = NULL;
	LONG overlay_size, offset;
	NTSTATUS status;

	if (icon_size <= 0)
		return NULL;

	overlay_size = max (icon_size * 5 / 8, 8);
	offset = icon_size - overlay_size;

	status = r_res_loadimage (r_sys_getimagebase (), L"PNG", MAKEINTRESOURCE (lockdown_getimageid (mode)), &GUID_ContainerFormatPng, overlay_size, overlay_size, &hoverlay);

	if (!NT_SUCCESS (status) || !hoverlay)
		goto CleanupExit;

	hdc_screen = GetDC (NULL);

	if (!hdc_screen)
		goto CleanupExit;

	hdc_memory = CreateCompatibleDC (hdc_screen);

	if (!hdc_memory)
		goto CleanupExit;

	bmi.bmiHeader.biSize = sizeof (BITMAPINFOHEADER);
	bmi.bmiHeader.biWidth = icon_size;
	bmi.bmiHeader.biHeight = -icon_size; // top-down
	bmi.bmiHeader.biPlanes = 1;
	bmi.bmiHeader.biBitCount = 32;
	bmi.bmiHeader.biCompression = BI_RGB;

	hcolor = CreateDIBSection (hdc_screen, &bmi, DIB_RGB_COLORS, (PVOID_PTR)&pixels, NULL, 0);

	if (!hcolor || !pixels)
		goto CleanupExit;

	RtlZeroMemory (pixels, (SIZE_T)icon_size * icon_size * sizeof (ULONG));

	// the base icon drawn onto a transparent surface leaves premultiplied BGRA behind
	hold = (HBITMAP)SelectObject (hdc_memory, hcolor);

	DrawIconEx (hdc_memory, 0, 0, hbase, icon_size, icon_size, 0, NULL, DI_NORMAL);

	SelectObject (hdc_memory, hold);

	GdiFlush ();

	// the lock as plain (not premultiplied) BGRA, the format r_res_loadimage decodes into
	overlay_pixels = (PULONG)r_mem_allocate ((SIZE_T)overlay_size * overlay_size * sizeof (ULONG));

	bmi.bmiHeader.biWidth = overlay_size;
	bmi.bmiHeader.biHeight = -overlay_size;

	if (!GetDIBits (hdc_screen, hoverlay, 0, (UINT)overlay_size, overlay_pixels, &bmi, DIB_RGB_COLORS))
		goto CleanupExit;

	for (LONG y = 0; y < overlay_size; y++)
	{
		for (LONG x = 0; x < overlay_size; x++)
		{
			ULONG src = overlay_pixels[y * overlay_size + x];
			PULONG dst = &pixels[(y + offset) * icon_size + (x + offset)];
			ULONG src_a = (src >> 24) & 0xFF;
			ULONG inv_a = 255 - src_a;
			ULONG out = 0;

			for (ULONG shift = 0; shift < 24; shift += 8)
			{
				ULONG src_c = ((src >> shift) & 0xFF) * src_a / 255;
				ULONG dst_c = ((*dst >> shift) & 0xFF) * inv_a / 255;

				out |= (min (src_c + dst_c, 255) << shift);
			}

			out |= (min (src_a + (((*dst >> 24) & 0xFF) * inv_a / 255), 255) << 24);

			*dst = out;
		}
	}

	// CreateIconIndirect wants straight alpha, like an .ico file
	for (LONG i = 0; i < icon_size * icon_size; i++)
	{
		ULONG value = pixels[i];
		ULONG alpha = (value >> 24) & 0xFF;
		ULONG out = alpha << 24;

		if (alpha)
		{
			for (ULONG shift = 0; shift < 24; shift += 8)
				out |= (min (((value >> shift) & 0xFF) * 255 / alpha, 255) << shift);
		}

		pixels[i] = out;
	}

	// all zero: the alpha channel alone decides (rows of a monochrome bitmap are WORD aligned)
	{
		PVOID mask_bits;

		mask_bits = r_mem_allocate ((SIZE_T)((icon_size + 15) / 16) * 2 * icon_size); // zeroed

		hmask = CreateBitmap (icon_size, icon_size, 1, 1, mask_bits);

		r_mem_free (mask_bits);
	}

	if (!hmask)
		goto CleanupExit;

	icon_info.fIcon = TRUE;
	icon_info.hbmColor = hcolor;
	icon_info.hbmMask = hmask;

	hicon = CreateIconIndirect (&icon_info);

CleanupExit:

	if (overlay_pixels)
		r_mem_free (overlay_pixels);

	if (hdc_memory)
		DeleteDC (hdc_memory);

	if (hdc_screen)
		ReleaseDC (NULL, hdc_screen);

	SAFE_DELETE_OBJECT (hmask);
	SAFE_DELETE_OBJECT (hcolor);
	SAFE_DELETE_OBJECT (hoverlay);

	return hicon;
}
