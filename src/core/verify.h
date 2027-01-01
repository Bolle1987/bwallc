// Copyright (c) 2027 Bolle - https://github.com/Bolle1987
// simplewall: Copyright (c) 2016-2026 Henry++

#pragma once

#include "lib/routine.h"
#include "core/autorule.h"
#include "core/model.h"

LONG verify_getfilesignatureinfo (
	_Inout_ PITEM_APP_INFO ptr_app_info,
	_In_ HANDLE hfile
);

NTSTATUS verify_getfileversioninfo (
	_Inout_ PITEM_APP_INFO ptr_app_info
);

// the fields are set only when status is ERROR_SUCCESS; free them with autorule_deletesignature
VOID verify_file_forrule (
	_In_ PR_STRINGREF path,
	_In_ BOOLEAN is_revocation,
	_Out_ PAUTORULE_SIGNATURE signature
);

// STATUS_RESOURCE_DATA_NOT_FOUND: the file has no usable version resource
_Success_ (NT_SUCCESS (return))
NTSTATUS verify_readversionblock (
	_In_ HANDLE hfile,
	_Outptr_result_maybenull_ PR_BYTE *out_block
);

NTSTATUS verify_hashfile_forrule (
	_In_ PR_STRINGREF path,
	_Outptr_result_maybenull_ PR_STRING_PTR out_hash,
	_Out_opt_ PULONG64 out_version
);

// keeps the hash of an entry the app monitor watches; out_hash is a referenced string the caller
// dereferences, not a pointer into the app entry
NTSTATUS verify_getfilehashinfo (
	_In_ HANDLE hfile,
	_In_ ULONG app_hash,
	_Outptr_result_maybenull_ PR_STRING_PTR out_hash
);
