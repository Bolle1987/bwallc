// rtimer.c
// project sdk library
//
// Copyright (c) 2027 Bolle - https://github.com/Bolle1987

#include "routine.h"

_Ret_maybenull_
PTP_TIMER r_threadpooltimer_ensure (
	_Inout_ PTP_TIMER *timer_ptr,
	_In_ PTP_TIMER_CALLBACK callback,
	_In_opt_ PVOID context
)
{
	PTP_TIMER new_timer;
	PTP_TIMER existing_timer;
	NTSTATUS status;

	existing_timer = *(PTP_TIMER volatile *)timer_ptr;

	if (existing_timer)
		return existing_timer;

	status = TpAllocTimer (&new_timer, callback, context, NULL);

	if (!NT_SUCCESS (status))
		return NULL;

	// two threads can race here: only the winner's timer survives, the loser's one is released
	// again so it never leaks and is never fired
	existing_timer = (PTP_TIMER)_InterlockedCompareExchangePointer ((volatile PVOID_PTR)timer_ptr, new_timer, NULL);

	if (existing_timer)
	{
		TpReleaseTimer (new_timer);

		return existing_timer;
	}

	return new_timer;
}

VOID r_threadpooltimer_arm (
	_In_ PTP_TIMER timer,
	_In_ LONGLONG relative_negative_100ns
)
{
	LARGE_INTEGER due_time;

	due_time.QuadPart = relative_negative_100ns;

	TpSetTimer (timer, &due_time, 0, 0);
}

VOID r_threadpooltimer_cancel (
	_In_opt_ PTP_TIMER timer
)
{
	if (timer)
		TpSetTimer (timer, NULL, 0, 0);
}

VOID r_threadpooltimer_destroy (
	_Inout_ PTP_TIMER *timer_ptr
)
{
	PTP_TIMER current_timer;

	// claim the handle atomically so two threads never release the same timer twice
	current_timer = (PTP_TIMER)_InterlockedExchangePointer ((volatile PVOID_PTR)timer_ptr, NULL);

	if (current_timer)
	{
		// msdn order for safely destroying a threadpool timer: cancel pending firings,
		// wait for a callback that may already be running, only then release the object
		TpSetTimer (current_timer, NULL, 0, 0);
		TpWaitForTimer (current_timer, TRUE);

		TpReleaseTimer (current_timer);
	}
}
