// Copyright (c) 2027 Bolle - https://github.com/Bolle1987

#pragma once

#include "lib/routine.h"
#include "core/model.h"

VOID trusted_initlistview (
	_In_ HWND hwnd
);

VOID trusted_localize (
	_In_ HWND hwnd
);

LONG trusted_getvaluewidth (
	_In_ HDC hdc,
	_In_ INT column_id
);

BOOLEAN trusted_hasany ();

VOID trusted_refresh (
	_In_ HWND hwnd
);

VOID trusted_displayinfo (
	_In_ PITEM_APP ptr_app,
	_Inout_ LPNMLVDISPINFOW lpnmlv
);

VOID trusted_removeselected (
	_In_ HWND hwnd,
	_Inout_opt_ PR_ARRAY removed_hashes
);

VOID trusted_add (
	_In_ HWND hwnd
);
