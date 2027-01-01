// Copyright (c) 2027 Bolle - https://github.com/Bolle1987
// simplewall: Copyright (c) 2016-2026 Henry++

#pragma once

#include "lib/routine.h"
#include "core/model.h"

_Ret_maybenull_
PITEM_APP_INFO appinfo_getbyhash (
	_In_ ULONG app_hash
);

LONG appinfo_geticonid (
	_In_ ULONG app_hash,
	_In_opt_ INT listview_id
);

// referenced, the caller dereferences it
_Ret_maybenull_
PR_STRING appinfo_getsignaturestring (
	_In_ ULONG app_hash
);

BOOLEAN appinfo_isappsigned (
	_In_ ULONG app_hash
);

BOOLEAN appinfo_isvalidbinary (
	_In_opt_ PR_STRING path
);

BOOLEAN appinfo_isvalidpath (
	_In_opt_ PR_STRING path
);

// a mapped network drive counts as well
BOOLEAN appinfo_isnetworkpath (
	_In_opt_ PR_STRING path
);

// opening a file on a share signs in to its server with the token of this elevated process
BOOLEAN appinfo_isautoopenallowed (
	_In_opt_ PR_STRING path,
	_In_ ULONG app_hash
);

// the table finds an entry by a 32-bit hash of the path, which is easy to collide; a decision that
// names a path checks with this that the entry it found is that path
BOOLEAN appinfo_isapppath (
	_In_ PITEM_APP ptr_app,
	_In_ PR_STRINGREF path
);

_Ret_maybenull_
PR_STRING appinfo_getdisplayname (
	_In_ PITEM_APP ptr_app
);

_Ret_maybenull_
PR_STRING appinfo_getpath (
	_In_ PITEM_APP ptr_app
);

VOID appinfo_getfileicon (
	_Inout_ PITEM_APP_INFO ptr_app_info
);
