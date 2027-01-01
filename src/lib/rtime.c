// rtime.c
// project sdk library
//
// Copyright (c) 2012-2025 Henry++

#include "routine.h"

LONG64 r_unixtime_now ()
{
	LARGE_INTEGER time_value = {0};

	time_value.QuadPart = *(volatile ULONG64*)&USER_SHARED_DATA->SystemTime;

	return r_unixtime_from_largeinteger (&time_value);
}

BOOLEAN r_unixtime_isperiodelapsed (
	_In_ LONG64 last,
	_In_ LONG64 now,
	_In_ LONG64 period_seconds
)
{
	if (period_seconds <= 0)
		return FALSE;

	// a last time in the future, left by a clock that was set back, would otherwise silence
	// the check until that time has passed
	if (last > now)
		return TRUE;

	return (now - last) > period_seconds;
}

LONG64 r_unixtime_from_filetime (
	_In_ const PFILETIME file_time
)
{
	LARGE_INTEGER time_value = {0};

	time_value.HighPart = file_time->dwHighDateTime;
	time_value.LowPart = file_time->dwLowDateTime;

	return r_unixtime_from_largeinteger (&time_value);
}

LONG64 r_unixtime_from_systemtime (
	_In_ const LPSYSTEMTIME system_time
)
{
	FILETIME file_time = {0};
	TIME_FIELDS tf = {0};
	LONG64 timestamp = 0;

	tf.Year = system_time->wYear;
	tf.Month = system_time->wMonth;
	tf.Day = system_time->wDay;
	tf.Hour = system_time->wHour;
	tf.Minute = system_time->wMinute;
	tf.Second = system_time->wSecond;
	tf.Milliseconds = system_time->wMilliseconds;

	if (RtlTimeFieldsToTime (&tf, (PLARGE_INTEGER)&file_time))
		timestamp = r_unixtime_from_filetime (&file_time);

	return timestamp;
}

VOID r_unixtime_to_filetime (
	_In_ LONG64 unixtime,
	_Out_ PFILETIME file_time
)
{
	LARGE_INTEGER time_value = {0};

	time_value.QuadPart = (unixtime * 10000000LL) + 116444736000000000LL;

	file_time->dwHighDateTime = time_value.HighPart;
	file_time->dwLowDateTime = time_value.LowPart;
}

VOID r_unixtime_to_systemtime (
	_In_ LONG64 unixtime,
	_Out_ PSYSTEMTIME system_time
)
{
	TIME_FIELDS tf = {0};
	FILETIME file_time;
	PLARGE_INTEGER li;

	r_unixtime_to_filetime (unixtime, &file_time);

	li = (PLARGE_INTEGER)&file_time;

	RtlTimeToTimeFields (li, &tf);

	system_time->wYear = tf.Year;
	system_time->wMonth = tf.Month;
	system_time->wDay = tf.Day;
	system_time->wHour = tf.Hour;
	system_time->wMinute = tf.Minute;
	system_time->wSecond = tf.Second;
	system_time->wMilliseconds = tf.Milliseconds;
	system_time->wDayOfWeek = tf.Weekday;
}

VOID r_unixtime_to_localsystemtime (
	_In_ LONG64 unixtime,
	_Out_ PSYSTEMTIME system_time
)
{
	SYSTEMTIME utc;

	r_unixtime_to_systemtime (unixtime, &utc);

	if (!SystemTimeToTzSpecificLocalTime (NULL, &utc, system_time))
		*system_time = utc;
}

// in the hour that repeats when daylight saving time ends, Windows picks one of the two
LONG64 r_unixtime_from_localsystemtime (
	_In_ const LPSYSTEMTIME system_time
)
{
	SYSTEMTIME utc;

	if (!r_unixtime_from_systemtime (system_time))
		return 0;

	if (!TzSpecificLocalTimeToSystemTime (NULL, system_time, &utc))
		return 0;

	return r_unixtime_from_systemtime (&utc);
}
