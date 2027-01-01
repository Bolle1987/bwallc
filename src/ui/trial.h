// Copyright (c) 2027 Bolle - https://github.com/Bolle1987

#pragma once

#include "lib/routine.h"

// The dialog on the ui thread and a thread pool timer (deadline plus TRIAL_GRACE_MS) race
// for the decision: whichever moves the state from TRIAL_STATE_WAITING first decides
// (trial_decide).

#define TRIAL_GRACE_MS (1 * 1000) // extra time the timer gives the dialog before it reverts on its own

typedef enum _APP_TRIAL_STATE
{
	TRIAL_STATE_IDLE = 0,
	TRIAL_STATE_APPLYING, // change queued or running, the clock has not started yet
	TRIAL_STATE_WAITING, // change in place, confirmation pending
	TRIAL_STATE_DECIDED, // kept or being reverted
} APP_TRIAL_STATE;

// One per trial, a static of the caller. The first block is set by the caller and does not
// change; the rest belongs to this file.
typedef struct _APP_TRIAL
{
	// countdown_text with %d for the seconds, countdown_one_text for 1 second
	VOID (*format_content) (_Out_writes_ (length) LPWSTR buffer, _In_ ULONG_PTR length);
	LPWSTR countdown_text;
	LPWSTR countdown_one_text;

	// the timer's safety net, on the timer thread: decide "revert" without the dialog
	VOID (*on_timeout) (_In_ HWND hwnd);

	LPCWSTR timer_error; // logged when the timer cannot be created

	volatile LONG timeout_ms;

	volatile LONG state; // APP_TRIAL_STATE
	volatile LONG is_revertrequested; // see trial_requestrevert
	volatile LONG64 deadline; // Confirmation deadline in GetTickCount64 units.
	PTP_TIMER timer; // created once on the ui thread, then only (re)armed until trial_closetimer
	HWND hwnd; // passed to on_timeout, taken when the timer is created
	BOOLEAN is_showing; // the dialog is open (ui thread only)
} APP_TRIAL, *PAPP_TRIAL;

BOOLEAN trial_isactive (
	_In_ PAPP_TRIAL trial
);

BOOLEAN trial_iswaiting (
	_In_ PAPP_TRIAL trial
);

BOOLEAN trial_enter (
	_Inout_ PAPP_TRIAL trial,
	_In_ APP_TRIAL_STATE state
);

// A revert asked for while the change is still being applied finds nothing to decide yet
// (trial_decide only leaves TRIAL_STATE_WAITING). The request is kept until whoever moves the
// trial to TRIAL_STATE_WAITING takes it with trial_takerevertrequest; trial_enter clears it.
VOID trial_requestrevert (
	_Inout_ PAPP_TRIAL trial
);

BOOLEAN trial_takerevertrequest (
	_Inout_ PAPP_TRIAL trial
);

BOOLEAN trial_setwaiting (
	_Inout_ PAPP_TRIAL trial
);

APP_TRIAL_STATE trial_setidle (
	_Inout_ PAPP_TRIAL trial
);

// TRIAL_STATE_WAITING -> TRIAL_STATE_DECIDED and the timer stopped; FALSE when the other party
// already decided. Ui thread or timer thread.
BOOLEAN trial_decide (
	_Inout_ PAPP_TRIAL trial
);

VOID trial_settimeout (
	_Inout_ PAPP_TRIAL trial,
	_In_ LONG timeout_ms
);

VOID trial_setdeadline (
	_Inout_ PAPP_TRIAL trial
);

// ui thread; only the first call creates it, a failure is logged and leaves the dialog alone
VOID trial_createtimer (
	_Inout_ PAPP_TRIAL trial,
	_In_ HWND hwnd
);

VOID trial_armtimer (
	_Inout_ PAPP_TRIAL trial
);

VOID trial_stoptimer (
	_Inout_ PAPP_TRIAL trial
);

VOID trial_startclock (
	_Inout_ PAPP_TRIAL trial,
	_In_ HWND hwnd
);

// on exit: stops the timer, waits for a running on_timeout and frees the timer
VOID trial_closetimer (
	_Inout_ PAPP_TRIAL trial
);

// Only an explicit "keep" sets *is_keep. FALSE when the trial is not waiting or its dialog
// is already open.
BOOLEAN trial_showconfirm (
	_In_ HWND hwnd,
	_Inout_ PAPP_TRIAL trial,
	_Out_ PBOOLEAN is_keep
);
