// Copyright (c) 2027 Bolle - https://github.com/Bolle1987
// simplewall: Copyright (c) 2016-2026 Henry++

#pragma once

#include "lib/routine.h"

BOOLEAN main_changefilters (
	_In_ HWND hwnd,
	_In_ BOOLEAN is_install,
	_In_ BOOLEAN is_forced
);

VOID main_resyncfilters (
	_In_ HWND hwnd
);

// is_temporary preselects "until the next restart" in the question to turn the filters on; the
// choice made there counts
BOOLEAN main_installmessage (
	_In_opt_ HWND hwnd,
	_In_ BOOLEAN is_install,
	_In_ BOOLEAN is_temporary
);

// call after the last apply (filters not on trial), or with FALSE to drop the request of
// main_installmessage
VOID main_finishfirewalloff (
	_In_ BOOLEAN is_installed
);

VOID main_initialize (
	_In_opt_ HWND hwnd
);
