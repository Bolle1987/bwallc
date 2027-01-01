// Copyright (c) 2027 Bolle - https://github.com/Bolle1987

#include "lib/routine.h"
#include "core/filtersoff.h"
#include "core/config_keys.h"

#define FILTERSOFF_UNKNOWN (-1)

// FILTERSOFF_UNKNOWN until the start sets it, then TRUE or FALSE. Written on the ui thread, read
// by the log workers and the file monitor, so both are interlocked.
static volatile LONG s_filters_installed = FILTERSOFF_UNKNOWN;
static volatile LONG s_is_scanpending = FALSE;

BOOLEAN filtersoff_isfiltersinstalled (
	VOID
)
{
	return (_InterlockedCompareExchange (&s_filters_installed, 0, 0) != FALSE);
}

BOOLEAN filtersoff_isautorulespaused (
	VOID
)
{
	return !filtersoff_isfiltersinstalled () && r_config_getboolean (CFG_FILTERS_OFF_PAUSE_AUTO_RULES, TRUE, NULL);
}

BOOLEAN filtersoff_isappmonitorpaused (
	VOID
)
{
	return !filtersoff_isfiltersinstalled () && r_config_getboolean (CFG_FILTERS_OFF_PAUSE_APP_MONITOR, TRUE, NULL);
}

BOOLEAN filtersoff_isnewappsskipped (
	_In_ BOOLEAN is_myprovider
)
{
	// a block of the own filters means they are installed, even before the ui thread has taken
	// the new state over
	if (is_myprovider)
		return FALSE;

	return !filtersoff_isfiltersinstalled () && r_config_getboolean (CFG_FILTERS_OFF_SKIP_NEW_APPS, TRUE, NULL);
}

VOID filtersoff_setscanpending (
	VOID
)
{
	_InterlockedExchange (&s_is_scanpending, TRUE);
}

BOOLEAN filtersoff_takescan (
	VOID
)
{
	if (filtersoff_isautorulespaused ())
		return FALSE;

	return (_InterlockedExchange (&s_is_scanpending, FALSE) != FALSE);
}

ULONG filtersoff_setfiltersinstalled (
	_In_ BOOLEAN is_installed
)
{
	LONG previous;
	ULONG state = 0;

	previous = _InterlockedExchange (&s_filters_installed, is_installed ? TRUE : FALSE);

	if (previous != FILTERSOFF_UNKNOWN && previous != (is_installed ? TRUE : FALSE))
		state |= FILTERSOFF_STATE_CHANGED;

	// the state is written first: an entry a log worker adds from now on is decided at once
	if (is_installed && filtersoff_takescan ())
		state |= FILTERSOFF_STATE_RUNSCAN;

	return state;
}

static PR_STRING filtersoff_fillpattern (
	_In_ LPCWSTR pattern,
	_In_ LPCWSTR first,
	_In_opt_ LPCWSTR second
)
{
	R_STRINGBUILDER sb;
	LPCWSTR args[2];
	ULONG next = 0;

	args[0] = first;
	args[1] = second;

	r_obj_initializestringbuilder (&sb, 256);

	for (LPCWSTR ptr = pattern; *ptr; ptr++)
	{
		if (ptr[0] == L'%' && ptr[1] == L's')
		{
			if (next < RTL_NUMBER_OF (args) && args[next])
				r_obj_appendstringbuilder (&sb, args[next]);

			next += 1;
			ptr += 1;

			continue;
		}

		if (ptr[0] == L'%' && ptr[1] == L'%')
			ptr += 1;

		r_obj_appendstringbuilder_ex (&sb, ptr, sizeof (WCHAR));
	}

	return r_obj_finalstringbuilder (&sb);
}

PR_STRING filtersoff_formatpausedtext (
	_In_ const FILTERSOFF_PAUSEDTEXTS* texts,
	_In_ BOOLEAN is_autorules,
	_In_ BOOLEAN is_appmonitor,
	_In_ BOOLEAN is_newapps
)
{
	LPCWSTR parts[4];
	PR_STRING list;
	PR_STRING string;
	ULONG count = 0;

	parts[count++] = texts->filters;

	if (is_autorules)
		parts[count++] = texts->autorules;

	if (is_appmonitor)
		parts[count++] = texts->appmonitor;

	if (is_newapps)
		parts[count++] = texts->newapps;

	// from the end: the last two as a pair, every part before them joined to the rest
	list = r_obj_createstring (parts[count - 1]);

	for (ULONG i = count - 1; i > 0; i--)
	{
		string = filtersoff_fillpattern ((i == count - 1) ? texts->pair : texts->join, parts[i - 1], list->buffer);

		r_obj_movereference ((PVOID_PTR)&list, string);
	}

	string = filtersoff_fillpattern (texts->text, list->buffer, NULL);

	r_obj_dereference (list);

	return string;
}
