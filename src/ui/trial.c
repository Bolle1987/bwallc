// Copyright (c) 2027 Bolle - https://github.com/Bolle1987

#include "lib/routine.h"
#include "ui/trial.h"
#include "res/resource.h"
#include "ui/remoteguard.h"
#include "ui/theme/theme.h"

BOOLEAN trial_isactive (
	_In_ PAPP_TRIAL trial
)
{
	return (_InterlockedCompareExchange (&trial->state, 0, 0) != TRIAL_STATE_IDLE);
}

BOOLEAN trial_iswaiting (
	_In_ PAPP_TRIAL trial
)
{
	return (_InterlockedCompareExchange (&trial->state, 0, 0) == TRIAL_STATE_WAITING);
}

BOOLEAN trial_enter (
	_Inout_ PAPP_TRIAL trial,
	_In_ APP_TRIAL_STATE state
)
{
	if (_InterlockedCompareExchange (&trial->state, state, TRIAL_STATE_IDLE) != TRIAL_STATE_IDLE)
		return FALSE;

	_InterlockedExchange (&trial->is_revertrequested, FALSE);

	return TRUE;
}

VOID trial_requestrevert (
	_Inout_ PAPP_TRIAL trial
)
{
	_InterlockedExchange (&trial->is_revertrequested, TRUE);
}

BOOLEAN trial_takerevertrequest (
	_Inout_ PAPP_TRIAL trial
)
{
	return (_InterlockedExchange (&trial->is_revertrequested, FALSE) != FALSE);
}

BOOLEAN trial_setwaiting (
	_Inout_ PAPP_TRIAL trial
)
{
	return (_InterlockedCompareExchange (&trial->state, TRIAL_STATE_WAITING, TRIAL_STATE_APPLYING) == TRIAL_STATE_APPLYING);
}

APP_TRIAL_STATE trial_setidle (
	_Inout_ PAPP_TRIAL trial
)
{
	return (APP_TRIAL_STATE)_InterlockedExchange (&trial->state, TRIAL_STATE_IDLE);
}

VOID trial_stoptimer (
	_Inout_ PAPP_TRIAL trial
)
{
	if (trial->timer)
		SetThreadpoolTimer (trial->timer, NULL, 0, 0);
}

BOOLEAN trial_decide (
	_Inout_ PAPP_TRIAL trial
)
{
	if (_InterlockedCompareExchange (&trial->state, TRIAL_STATE_DECIDED, TRIAL_STATE_WAITING) != TRIAL_STATE_WAITING)
		return FALSE;

	trial_stoptimer (trial);

	return TRUE;
}

VOID trial_settimeout (
	_Inout_ PAPP_TRIAL trial,
	_In_ LONG timeout_ms
)
{
	_InterlockedExchange (&trial->timeout_ms, timeout_ms);
}

VOID trial_setdeadline (
	_Inout_ PAPP_TRIAL trial
)
{
	_InterlockedExchange64 (&trial->deadline, (LONG64)GetTickCount64 () + _InterlockedCompareExchange (&trial->timeout_ms, 0, 0));
}

static VOID CALLBACK trial_timercallback (
	_Inout_ PTP_CALLBACK_INSTANCE instance,
	_Inout_opt_ PVOID context,
	_Inout_ PTP_TIMER timer
)
{
	PAPP_TRIAL trial;

	UNREFERENCED_PARAMETER (instance);
	UNREFERENCED_PARAMETER (timer);

	trial = (PAPP_TRIAL)context;

	// The timer can race with the dialog, so the callback must claim the decision.
	if (trial)
		trial->on_timeout (trial->hwnd);
}

VOID trial_createtimer (
	_Inout_ PAPP_TRIAL trial,
	_In_ HWND hwnd
)
{
	if (trial->timer)
		return;

	// before the timer exists, so its callback always sees the window
	trial->hwnd = hwnd;

	trial->timer = CreateThreadpoolTimer (&trial_timercallback, trial, NULL);

	if (!trial->timer)
		r_log (LOG_LEVEL_WARNING, NULL, L"CreateThreadpoolTimer", GetLastError (), trial->timer_error);
}

VOID trial_armtimer (
	_Inout_ PAPP_TRIAL trial
)
{
	LARGE_INTEGER due_time;
	FILETIME due_filetime;

	if (!trial->timer)
		return;

	// relative due time in 100 ns units
	due_time.QuadPart = -((LONG64)(_InterlockedCompareExchange (&trial->timeout_ms, 0, 0) + TRIAL_GRACE_MS) * 10000);

	due_filetime.dwLowDateTime = due_time.LowPart;
	due_filetime.dwHighDateTime = (ULONG)due_time.HighPart;

	SetThreadpoolTimer (trial->timer, &due_filetime, 0, 0);
}

VOID trial_startclock (
	_Inout_ PAPP_TRIAL trial,
	_In_ HWND hwnd
)
{
	trial_setdeadline (trial);

	trial_createtimer (trial, hwnd);

	trial_armtimer (trial);
}

VOID trial_closetimer (
	_Inout_ PAPP_TRIAL trial
)
{
	if (!trial->timer)
		return;

	SetThreadpoolTimer (trial->timer, NULL, 0, 0);
	WaitForThreadpoolTimerCallbacks (trial->timer, TRUE);
	CloseThreadpoolTimer (trial->timer);

	trial->timer = NULL;
}

typedef struct _APP_TRIAL_COUNTDOWN
{
	PAPP_TRIAL trial;
	LONG timeout_ms; // read once when the dialog opens, the range of the progress bar
	LONG last_seconds;
	WCHAR content[0x200];
	// the TaskDialog of Windows keeps this pointer (Ctrl+C copies the text)
	WCHAR text[0x300];
} APP_TRIAL_COUNTDOWN, *PAPP_TRIAL_COUNTDOWN;

static VOID trial_formatcountdown (
	_In_ PAPP_TRIAL trial,
	_Out_writes_ (length) LPWSTR buffer,
	_In_ ULONG_PTR length,
	_In_ LONG seconds
)
{
	if (seconds == 1)
	{
		r_str_copy (buffer, length, r_locale_getstring (trial->countdown_one_text));
	}
	else
	{
		r_str_printf (buffer, length, r_locale_getformat (trial->countdown_text, L"%d"), seconds);
	}
}

static BOOLEAN trial_updatecountdown (
	_In_ HWND hwnd,
	_Inout_ PAPP_TRIAL_COUNTDOWN countdown
)
{
	WCHAR str_countdown[0x100];
	LONG64 remaining;
	LONG seconds;

	remaining = _InterlockedCompareExchange64 (&countdown->trial->deadline, 0, 0) - (LONG64)GetTickCount64 ();

	if (remaining <= 0)
		return FALSE;

	SendMessageW (hwnd, TDM_SET_PROGRESS_BAR_POS, (WPARAM)(remaining / 100), 0);

	seconds = (LONG)((remaining + 999) / 1000);

	// only on a change: a new content lays the dialog out again
	if (seconds != countdown->last_seconds)
	{
		countdown->last_seconds = seconds;

		trial_formatcountdown (countdown->trial, str_countdown, RTL_NUMBER_OF (str_countdown), seconds);

		if (!taskdialog_setprogresstext (hwnd, str_countdown))
		{
			r_str_printf (countdown->text, RTL_NUMBER_OF (countdown->text), L"%s\n\n%s", countdown->content, str_countdown);

			SendMessageW (hwnd, TDM_SET_ELEMENT_TEXT, TDE_CONTENT, (LPARAM)countdown->text);
		}
	}

	return TRUE;
}

static HRESULT CALLBACK trial_countdowncallback (
	_In_ HWND hwnd,
	_In_ UINT msg,
	_In_ WPARAM wparam,
	_In_ LPARAM lparam,
	_In_opt_ LONG_PTR lpdata
)
{
	PAPP_TRIAL_COUNTDOWN countdown;
	HWND hparent;

	countdown = (PAPP_TRIAL_COUNTDOWN)lpdata;

	switch (msg)
	{
		case TDN_CREATED:
		{
			countdown->last_seconds = 0;

			SendMessageW (hwnd, TDM_SET_PROGRESS_BAR_RANGE, 0, MAKELPARAM (0, countdown->timeout_ms / 100));

			trial_updatecountdown (hwnd, countdown);

			// r_msg_callback centers only on a visible owner; with the main window hidden or
			// minimized (tray, alert) the countdown goes to the middle of the work area
			hparent = GetParent (hwnd);

			if (hparent && (!r_wnd_isvisible (hparent, TRUE) || IsIconic (hparent)))
				r_wnd_center (hwnd, NULL);

			break;
		}

		case TDN_TIMER:
		{
			// time up or decided elsewhere: close as with Esc, which reverts
			if (!trial_iswaiting (countdown->trial) || !trial_updatecountdown (hwnd, countdown))
				SendMessageW (hwnd, TDM_CLICK_BUTTON, IDCANCEL, 0);

			break;
		}
	}

	return r_msg_callback (hwnd, msg, wparam, lparam, lpdata);
}

static BOOLEAN trial_countdown (
	_In_ HWND hwnd,
	_Inout_ PAPP_TRIAL_COUNTDOWN countdown
)
{
	TASKDIALOGCONFIG tdc = {0};
	TASKDIALOG_BUTTON td_button = {0};
	TASKDIALOG_NOTES notes = {0};
	WCHAR str_title[0x80], str_main[0x100], str_keep[0x80], str_countdown[0x100];
	INT command_id = 0;
	HRESULT status;

	// every trial runs in a remote desktop session, so all of them carry the guard's title
	remoteguard_gettitle (str_title, RTL_NUMBER_OF (str_title));

	r_str_copy (str_main, RTL_NUMBER_OF (str_main), r_locale_getstring (IDS_TRIAL_CONFIRM));
	r_str_copy (str_keep, RTL_NUMBER_OF (str_keep), r_locale_getstring (IDS_TRIAL_KEEP));

	countdown->trial->format_content (countdown->content, RTL_NUMBER_OF (countdown->content));

	trial_formatcountdown (countdown->trial, str_countdown, RTL_NUMBER_OF (str_countdown), countdown->timeout_ms / 1000);

	td_button.nButtonID = IDYES;
	td_button.pszButtonText = str_keep;

	tdc.cbSize = sizeof (TASKDIALOGCONFIG);
	tdc.dwFlags = TDF_ALLOW_DIALOG_CANCELLATION | TDF_CALLBACK_TIMER | TDF_SHOW_PROGRESS_BAR;
	tdc.hwndParent = hwnd;
	tdc.pszWindowTitle = str_title;
	tdc.pszMainIcon = TD_WARNING_ICON;
	tdc.pszMainInstruction = str_main;
	tdc.pszContent = countdown->content;
	tdc.pButtons = &td_button;
	tdc.cButtons = 1;
	tdc.nDefaultButton = IDYES; // whoever can still press Enter still has a working connection
	tdc.pfCallback = &trial_countdowncallback;
	tdc.lpCallbackData = (LONG_PTR)countdown;

	notes.progress_text = str_countdown;

	tdc.cxWidth = taskdialog_fitwidth_ex (&tdc, &notes);

	status = taskdialog_show_ex (&tdc, &notes, &command_id, NULL, NULL);

	return (SUCCEEDED (status) && command_id == IDYES);
}

BOOLEAN trial_showconfirm (
	_In_ HWND hwnd,
	_Inout_ PAPP_TRIAL trial,
	_Out_ PBOOLEAN is_keep
)
{
	APP_TRIAL_COUNTDOWN countdown = {0};

	*is_keep = FALSE;

	if (trial->is_showing || !trial_iswaiting (trial))
		return FALSE;

	countdown.trial = trial;
	countdown.timeout_ms = _InterlockedCompareExchange (&trial->timeout_ms, 0, 0);

	trial->is_showing = TRUE;

	*is_keep = trial_countdown (hwnd, &countdown) &&
		_InterlockedCompareExchange64 (&trial->deadline, 0, 0) > (LONG64)GetTickCount64 ();

	trial->is_showing = FALSE;

	return TRUE;
}
