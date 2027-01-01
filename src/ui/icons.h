// Copyright (c) 2027 Bolle - https://github.com/Bolle1987
// simplewall: Copyright (c) 2016-2026 Henry++

#pragma once

#include "lib/routine.h"
#include "core/model.h"

typedef struct ICON_INFORMATION
{
	HICON app_hicon;
	HICON service_hicon;
	HICON uwp_hicon;

	LONG app_icon_id;
	LONG service_icon_id;
	LONG uwp_icon_id;
} ICON_INFORMATION, *PICON_INFORMATION;

PICON_INFORMATION icons_getdefault ();

_Ret_maybenull_
HICON icons_getdefaultapp_hicon ();

_Ret_maybenull_
HICON icons_getdefaulttype_hicon (
	_In_ ENUM_TYPE_DATA type,
	_In_ PICON_INFORMATION icon_info
);

LONG icons_getdefaultapp_id (
	_In_ ENUM_TYPE_DATA type
);

_Ret_maybenull_
HICON icons_getsafeapp_hicon (
	_In_ ULONG app_hash
);

VOID icons_loaddefaults (
	_In_ ENUM_TYPE_DATA type,
	_Inout_opt_ HICON_PTR out_hicon,
	_Inout_opt_ PLONG out_icon_id
);

VOID icons_loadfromfile (
	_In_opt_ PR_STRING path,
	_In_ ENUM_TYPE_DATA type,
	_Out_opt_ PLONG out_icon_id,
	_Out_opt_ HICON_PTR out_hicon,
	_In_ BOOLEAN is_loaddefaults
);
