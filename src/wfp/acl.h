// Copyright (c) 2027 Bolle - https://github.com/Bolle1987
// simplewall: Copyright (c) 2020-2026 Henry++

#pragma once

#include "lib/routine.h"

_Ret_maybenull_
PSID acl_querybuiltinsid (
	_In_ WELL_KNOWN_SID_TYPE sid_type
);

VOID acl_generatecredentials ();

_Ret_maybenull_
PACL acl_createaccesscontrollist (
	_In_ PACL acl,
	_In_ BOOLEAN is_secure
);

VOID acl_setexplicitaccess (
	_Out_ PEXPLICIT_ACCESS ea,
	_In_ ULONG inheritance,
	_In_ ACCESS_MODE mode,
	_In_ ULONG rights,
	_In_opt_ PSID sid
);

typedef DWORD (WINAPI *PACL_SET_ENGINE_SECURITY) (
	HANDLE engine, SECURITY_INFORMATION information, const SID *owner, const SID *group, const ACL *dacl, const ACL *sacl
);

DWORD acl_setengineaccess (_In_ HANDLE engine, _In_ PACL dacl, _In_ PACL_SET_ENGINE_SECURITY setter);

VOID acl_setenginesecurity (
	_In_ HANDLE hengine
);

VOID acl_setprovidersecurity (
	_In_ HANDLE hengine,
	_In_ LPCGUID provider_guid,
	_In_ BOOLEAN is_secure
);

VOID acl_setsublayersecurity (
	_In_ HANDLE hengine,
	_In_ LPCGUID sublayer_guid,
	_In_ BOOLEAN is_secure
);

VOID acl_setcalloutsecurity (
	_In_ HANDLE hengine,
	_In_ LPCGUID callout_guid,
	_In_ BOOLEAN is_secure
);

VOID acl_setfiltersecurity (
	_In_ HANDLE hengine,
	_In_ LPCGUID filter_guid,
	_In_ BOOLEAN is_secure,
	_In_ LPCWSTR file_name,
	_In_ ULONG line
);
