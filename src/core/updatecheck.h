// Copyright (c) 2027 Bolle - https://github.com/Bolle1987

#pragma once

#include "lib/routine.h"


#define UPDATECHECK_VERSION_LENGTH 36
#define UPDATECHECK_DATA_LIMIT 128
#define UPDATECHECK_SIGNATURE_LIMIT 4096
#define UPDATECHECK_KEY_LIMIT 16384
#define UPDATECHECK_FINGERPRINT_LENGTH 50

typedef struct _UPDATECHECK_REQUEST
{
	BYTE data[UPDATECHECK_DATA_LIMIT + UPDATECHECK_SIGNATURE_LIMIT + 1];
	ULONG length;
	BOOLEAN other_issuer;
} UPDATECHECK_REQUEST, *PUPDATECHECK_REQUEST;

typedef enum _UPDATECHECK_STATE
{
	UPDATECHECK_LATEST,
	UPDATECHECK_AVAILABLE,
	UPDATECHECK_NOCONNECTION, // code = the WinHTTP error
	UPDATECHECK_BADRESPONSE,
	UPDATECHECK_BADSIGNATURE,
	UPDATECHECK_OTHERKEY,
} UPDATECHECK_STATE;

typedef struct _UPDATECHECK_RESULT
{
	UPDATECHECK_STATE state;
	ULONG code;
	WCHAR version[UPDATECHECK_VERSION_LENGTH]; // set for UPDATECHECK_AVAILABLE
	WCHAR found[UPDATECHECK_FINGERPRINT_LENGTH];
} UPDATECHECK_RESULT, *PUPDATECHECK_RESULT;

EXTERN_C_START

VOID updatecheck_shortversion (
	_In_ LPCWSTR version,
	_Out_writes_z_ (UPDATECHECK_VERSION_LENGTH) LPWSTR buffer
);

NTSTATUS updatesignature_verify (
	_In_reads_bytes_ (length) const BYTE *data,
	_In_ ULONG length,
	_Out_ PULONG manifest_length,
	_Out_opt_ PBOOLEAN other_issuer
);

VOID updatesignature_checkother (
	_In_ const UPDATECHECK_REQUEST *request,
	_In_reads_bytes_ (length) const BYTE *key,
	_In_ ULONG length,
	_Inout_ PUPDATECHECK_RESULT result
);

VOID updatecheck_evaluate (
	_In_reads_bytes_ (length) const BYTE *data,
	_In_ ULONG length,
	_In_ LPCWSTR current_version,
	_Out_ PUPDATECHECK_RESULT result
);

VOID updatecheck_query (
	_Inout_ PUPDATECHECK_REQUEST request,
	_Out_ PUPDATECHECK_RESULT result
);

EXTERN_C_END
