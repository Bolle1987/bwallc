// Copyright (c) 2027 Bolle - https://github.com/Bolle1987
// simplewall: Copyright (c) 2022-2026 Henry++

#pragma once

#include "lib/routine.h"

_Success_ (return)
BOOLEAN uwp_getpackageinfo (
	_In_ PR_STRING package_name,
	_Out_ PR_STRING_PTR out_name,
	_Out_ PR_STRING_PTR out_path
);

// Whether an account of this computer has the package installed. A package that Windows only keeps
// ready, such as a preinstalled app every account removed, is staged. Needs administrator rights.
// Asked on a thread of its own: the filter apply holds its locks while it waits here, and a COM call
// on a window thread would run the window's messages meanwhile.
HRESULT uwp_hasuser (
	_In_ PR_STRING full_name,
	_Out_ PBOOLEAN out_has_user
);
