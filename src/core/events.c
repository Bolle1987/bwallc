// Copyright (c) 2027 Bolle - https://github.com/Bolle1987

#include "lib/routine.h"
#include "core/events.h"
#include "app/app_frame.h"
#include "app/messages.h"

// written by the suspending thread only; the other threads read the count and compare the id
// with their own, which never matches
static volatile LONG s_event_suspend_count = 0;
static ULONG s_event_suspend_thread_id = 0;

typedef struct APP_EVENT_COALESCED
{
	UINT msg;
	ULONG_PTR change;
	volatile LONG is_pending; // posted and not acknowledged yet
} APP_EVENT_COALESCED, *PAPP_EVENT_COALESCED;

// the pairs events_post_once knows; any other pair is posted every time
static APP_EVENT_COALESCED s_event_coalesced[] = {
	{WM_MODEL_APPS, MODEL_CHANGE_REDRAW, 0},
	{WM_MODEL_LOG, MODEL_CHANGE_ADDED, 0},
	{WM_MODEL_LOG, MODEL_CHANGE_REDRAW, 0},
	{WM_MODEL_NETWORK, MODEL_CHANGE_REDRAW, 0},
};

_Ret_maybenull_
static PAPP_EVENT_COALESCED events_findcoalesced (
	_In_ UINT msg,
	_In_ ULONG_PTR change
)
{
	for (ULONG_PTR i = 0; i < RTL_NUMBER_OF (s_event_coalesced); i++)
	{
		if (s_event_coalesced[i].msg == msg && s_event_coalesced[i].change == change)
			return &s_event_coalesced[i];
	}

	return NULL;
}

BOOLEAN events_post (
	_In_ UINT msg,
	_In_ ULONG_PTR change,
	_In_ ULONG_PTR id
)
{
	HWND hwnd;

	if (s_event_suspend_count && s_event_suspend_thread_id == GetCurrentThreadId ())
		return FALSE;

	hwnd = app_frame_gethwnd ();

	if (!hwnd)
		return FALSE;

	// a window that is already destroyed fails the post, nothing else happens
	return !!PostMessageW (hwnd, msg, (WPARAM)change, (LPARAM)id);
}

BOOLEAN events_isuithread (
	VOID
)
{
	HWND hwnd;

	hwnd = app_frame_gethwnd ();

	if (!hwnd)
		return FALSE;

	return (GetWindowThreadProcessId (hwnd, NULL) == GetCurrentThreadId ());
}

BOOLEAN events_post_once (
	_In_ UINT msg,
	_In_ ULONG_PTR change
)
{
	PAPP_EVENT_COALESCED item;

	item = events_findcoalesced (msg, change);

	if (!item)
		return events_post (msg, change, 0);

	// already on its way, the receiver sees this change with the first one
	if (_InterlockedCompareExchange (&item->is_pending, 1, 0) != 0)
		return TRUE;

	if (events_post (msg, change, 0))
		return TRUE;

	// not posted: the next call tries again
	_InterlockedExchange (&item->is_pending, 0);

	return FALSE;
}

VOID events_acknowledge (
	_In_ UINT msg,
	_In_ ULONG_PTR change
)
{
	PAPP_EVENT_COALESCED item;

	item = events_findcoalesced (msg, change);

	if (item)
		_InterlockedExchange (&item->is_pending, 0);
}

VOID events_suspend (
	VOID
)
{
	// nested on the same thread only (the ui thread), so the id is set once and stays
	if (_InterlockedIncrement (&s_event_suspend_count) == 1)
		s_event_suspend_thread_id = GetCurrentThreadId ();
}

VOID events_resume (
	VOID
)
{
	_InterlockedDecrement (&s_event_suspend_count);
}
