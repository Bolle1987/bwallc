// Copyright (c) 2027 Bolle - https://github.com/Bolle1987

#pragma once

#include "lib/routine.h"

// a trial or a temporary install counts as installed; before the start has reported the state, the
// filters count as installed and nothing is paused

// returned by filtersoff_setfiltersinstalled
#define FILTERSOFF_STATE_CHANGED 0x01
#define FILTERSOFF_STATE_RUNSCAN 0x02 // the startup scan of the path rules waited for this, run it now

// any thread
BOOLEAN filtersoff_isfiltersinstalled (
	VOID
);

// any thread: the path rules leave new entries undecided and the startup scan waits
BOOLEAN filtersoff_isautorulespaused (
	VOID
);

// any thread: the file monitor does not run (filemonitor_enable)
BOOLEAN filtersoff_isappmonitorpaused (
	VOID
);

// any thread: a blocked attempt of an app not in the list adds no entry (netevents_logthread);
// never for a block of the own filters (is_myprovider)
BOOLEAN filtersoff_isnewappsskipped (
	_In_ BOOLEAN is_myprovider
);

// any thread: something waits for the startup scan of the path rules (the scan at the start, or an
// entry left undecided), see filtersoff_takescan
VOID filtersoff_setscanpending (
	VOID
);

// ui thread: TRUE once when a scan waits and the path rules are not paused any more; the caller
// runs it (autorule_startupscan)
BOOLEAN filtersoff_takescan (
	VOID
);

// UI thread only. The first call records the installed state without returning FILTERSOFF_STATE_CHANGED.
// It can still return FILTERSOFF_STATE_RUNSCAN when a scan is pending and filters are installed.
ULONG filtersoff_setfiltersinstalled (
	_In_ BOOLEAN is_installed
);

// localized parts of the line that names what pauses; join, pair and text take the parts with "%s",
// in their order
typedef struct _FILTERSOFF_PAUSEDTEXTS
{
	LPCWSTR filters;
	LPCWSTR autorules;
	LPCWSTR appmonitor;
	LPCWSTR newapps;
	LPCWSTR join; // "%s, %s": a part and the rest of the list
	LPCWSTR pair; // "%s and %s": the last two parts
	LPCWSTR text; // "%s are paused.": the sentence around the list
} FILTERSOFF_PAUSEDTEXTS, *PFILTERSOFF_PAUSEDTEXTS;

// any thread; the caller dereferences the result. Only "%s" and "%%" of the patterns are replaced,
// so a broken translation cannot read beyond the arguments.
PR_STRING filtersoff_formatpausedtext (
	_In_ const FILTERSOFF_PAUSEDTEXTS* texts,
	_In_ BOOLEAN is_autorules,
	_In_ BOOLEAN is_appmonitor,
	_In_ BOOLEAN is_newapps
);
