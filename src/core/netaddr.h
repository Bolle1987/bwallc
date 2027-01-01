// Copyright (c) 2027 Bolle - https://github.com/Bolle1987
// simplewall: Copyright (c) 2016-2026 Henry++

#pragma once

#include "lib/routine.h"
#include "core/model.h"

#define FMTADDR_AS_RULE 0x0001
#define FMTADDR_USE_PROTOCOL 0x0002

typedef enum _NETADDR_PTR_ANSWER
{
	NETADDR_PTR_NAME,
	NETADDR_PTR_NONAME, // the lookup name does not exist or has no PTR record
	NETADDR_PTR_FAILED, // no DNS server, timeout: a later lookup may still find a name
} NETADDR_PTR_ANSWER;

VOID netaddr_addcachetable (
	_Inout_ PR_HASHTABLE hashtable,
	_In_ ULONG hash_code,
	_In_ PR_QUEUED_LOCK spin_lock,
	_In_opt_ PVOID string
);

BOOLEAN netaddr_checkipisnotlocal (
	_In_ ADDRESS_FAMILY af,
	_In_ LPCVOID address
);

BOOLEAN netaddr_isempty (
	_In_ ADDRESS_FAMILY af,
	_In_ LPCVOID address
);

BOOLEAN netaddr_getcachetable (
	_Inout_ PR_HASHTABLE cache_table,
	_In_ ULONG hash_code,
	_In_ PR_QUEUED_LOCK spin_lock,
	_Outptr_result_maybenull_ PR_STRING_PTR string
);

NETADDR_PTR_ANSWER netaddr_getptranswer (
	_In_ LONG status,
	_In_ BOOLEAN is_found
);

PR_STRING netaddr_formatarpa (
	_In_ ADDRESS_FAMILY af,
	_In_ LPCVOID address
);

_Ret_maybenull_
PR_STRING netaddr_formataddress (
	_In_ ADDRESS_FAMILY af,
	_In_ UINT8 proto,
	_In_ LPCVOID address,
	_In_opt_ UINT16 port,
	_In_ ULONG flags
);

PR_STRING netaddr_formataddress_interlocked (
	_In_ volatile PVOID_PTR string,
	_In_ ADDRESS_FAMILY af,
	_In_ LPCVOID address
);

_Success_ (NT_SUCCESS (return))
NTSTATUS netaddr_formatip (
	_Out_writes_to_ (buffer_length, buffer_length) LPWSTR buffer,
	_In_ ULONG buffer_length,
	_In_ ADDRESS_FAMILY af,
	_In_ LPCVOID address,
	_In_ BOOLEAN is_checkempty
);

PR_STRING netaddr_formatport (
	_In_ UINT16 port,
	_In_ UINT8 proto
);

_Ret_maybenull_
PR_STRING netaddr_resolveaddress (
	_In_ ADDRESS_FAMILY af,
	_In_ LPCVOID address
);

PR_STRING netaddr_resolveaddress_interlocked (
	_In_ volatile PVOID_PTR string,
	_In_ ADDRESS_FAMILY af,
	_In_ LPCVOID address,
	_In_ BOOLEAN is_resolutionenabled
);
