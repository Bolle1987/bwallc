// Copyright (c) 2027 Bolle - https://github.com/Bolle1987

#pragma once

#include "lib/routine.h"

#define MONITOR_STOP_TIMEOUT_MSEC 10000

// for files whose folder cannot be watched (network share, removable drive, missing folder)
#define MONITOR_INTERVAL_MINUTES 10

// for files whose folder is watched: a write through a hard link in another folder reports nothing
// in theirs
#define MONITOR_INTERVAL_WATCHED_MINUTES 60

// a watched file is hashed once it has been quiet for this long after a change (updaters write
// in many small steps), but at the latest this long after the first change of a burst
#define MONITOR_SETTLE_MSEC 3000
#define MONITOR_SETTLE_MAX_MSEC 60000

// how often the monitor brings its watched set in line with the apps table
#define MONITOR_SYNC_MSEC 5000

#define MONITOR_REOPEN_MSEC 60000

// hash attempts on a file that is still locked or missing after a change
#define MONITOR_RETRY_MAX 20

#define MONITOR_BUFFER_SIZE 0x4000

#define MONITOR_STATE_RUNNING 0
#define MONITOR_STATE_STOPPING 1
#define MONITOR_STATE_LEAVING 2

// TRUE once a stop was requested; from then on filemonitor_takeback cannot keep the thread
FORCEINLINE BOOLEAN filemonitor_leave (
	_Inout_ volatile LONG *state
)
{
	return _InterlockedCompareExchange (state, MONITOR_STATE_LEAVING, MONITOR_STATE_STOPPING) != MONITOR_STATE_RUNNING;
}

FORCEINLINE BOOLEAN filemonitor_takeback (
	_Inout_ volatile LONG *state
)
{
	return _InterlockedCompareExchange (state, MONITOR_STATE_RUNNING, MONITOR_STATE_STOPPING) != MONITOR_STATE_LEAVING;
}

FORCEINLINE BOOLEAN filemonitor_isshortname (
	_In_ PR_STRINGREF name
)
{
	for (ULONG_PTR i = 0; i + 1 < r_str_getlength2 (name); i++)
	{
		if (name->buffer[i] == L'~' && r_str_isdigit (name->buffer[i + 1]))
			return TRUE;
	}

	return FALSE;
}

_Ret_maybenull_
FORCEINLINE PR_STRING filemonitor_getparentpath (
	_In_ PR_STRINGREF path
)
{
	R_STRINGREF directory;
	ULONG_PTR length;

	if (!r_path_getpathinfo (path, &directory, NULL))
		return NULL;

	length = r_str_getlength2 (&directory);

	if ((length == 2 || (length == 6 && r_str_isstartswith2 (&directory, L"\\\\?\\", FALSE))) && directory.buffer[length - 1] == L':')
		directory.length += sizeof (WCHAR);

	return r_obj_createstring2 (&directory);
}

VOID filemonitor_wait (
	_In_ ULONG milliseconds
);

BOOLEAN filemonitor_isstopping ();

VOID filemonitor_enable ();

VOID filemonitor_stop ();

NTSTATUS NTAPI filemonitor_thread (
	_In_opt_ PVOID context
);
