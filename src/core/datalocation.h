// Copyright (c) 2027 Bolle - https://github.com/Bolle1987

#pragma once

#include "lib/routine.h"

#define DATALOCATION_STAGING_FOLDER L"%s-datalocation.tmp"

#define DATALOCATION_MIGRATION_FOLDER L"%s-migration"

BOOLEAN datalocation_isforced ();

_Ret_maybenull_
PR_STRING datalocation_gettarget (
	_In_ BOOLEAN is_toportable
);

// runs in wWinMain before the main window loads the rules file, so the question has no owner window;
// a failure stops startup
NTSTATUS datalocation_takeover (
	_In_ BOOLEAN is_interactive
);

// runs in wWinMain before datalocation_takeover
VOID datalocation_reportrejected ();

// asks about r_app_getfounddatadirectory; needs a visible desktop, and as long as this fails there is no
// data folder
_Success_ (NT_SUCCESS (return))
NTSTATUS datalocation_settlefound ();

VOID datalocation_switch (
	_In_ HWND hwnd
);
