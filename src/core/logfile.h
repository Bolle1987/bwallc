// Copyright (c) 2027 Bolle - https://github.com/Bolle1987
// simplewall: Copyright (c) 2016-2026 Henry++

#pragma once

#include "lib/routine.h"
#include "core/model.h"

VOID logfile_init (
	_In_ BOOLEAN is_install
);

NTSTATUS logfile_initfile (
	_In_ HANDLE hfile
);

ULONG logfile_gethash (
	_In_ PITEM_LOG ptr_log
);

_Ret_maybenull_
PR_STRING logfile_getpath ();

_Ret_maybenull_
PR_STRING logfile_getviewer ();

BOOLEAN logfile_islimitreached (
	_In_ HANDLE hfile
);

NTSTATUS logfile_clear (
	_In_opt_ HANDLE hfile
);

BOOLEAN logfile_hascontent ();

NTSTATUS logfile_clearfile (
	_Outptr_result_maybenull_ PR_STRING_PTR out_failed
);

VOID logfile_postfilestate ();

VOID logfile_updatefilestate (
	_Out_opt_ PBOOLEAN is_exists_ptr,
	_Out_opt_ PBOOLEAN is_content_ptr
);

// A value for a quoted field of the packet log: every quote doubled, and an apostrophe in front
// when a spreadsheet would read it as a formula (=, +, -, @, tab or CR first).
PR_STRING logfile_csvvalue (
	_In_opt_ LPCWSTR value
);

VOID logfile_write (
	_In_ PITEM_LOG ptr_log
);
