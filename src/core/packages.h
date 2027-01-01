// Copyright (c) 2027 Bolle - https://github.com/Bolle1987
// simplewall: Copyright (c) 2016-2026 Henry++

#pragma once

#include "lib/routine.h"
#include "core/model.h"

BOOLEAN packages_isexists (
	_In_ PR_STRING package_sid
);

BOOLEAN packages_isinstalled (
	_In_ PITEM_APP ptr_app
);

typedef struct _PACKAGE_ENTRY
{
	DECLSPEC_ALIGN (4) BYTE sid[SECURITY_MAX_SID_SIZE];
	PR_STRING full_name;
	ULONG64 answer_tick;
	BOOLEAN is_answered;
	BOOLEAN is_absent;
	BOOLEAN is_failed; // its failed question is in the log already
} PACKAGE_ENTRY, *PPACKAGE_ENTRY;

typedef struct _PACKAGE_LIST
{
	PR_ARRAY entries; // of PACKAGE_ENTRY, NULL when the list could not be read
	ULONG sid_length; // of every entry, 0 when they differ
	FILETIME write_time;
	NTSTATUS status;
	BOOLEAN is_set;
} PACKAGE_LIST, *PPACKAGE_LIST;

// Every rule with a missing package asks for each of its addresses, so the list is read again only
// after a change. A failure is kept the same way and logged once.
VOID packages_updatelist (
	_Inout_ PPACKAGE_LIST list,
	_In_opt_ HANDLE hkey,
	_In_ PFILETIME write_time,
	_In_ NTSTATUS status
);

// TRUE with the answer in out_absent, FALSE with the full names Windows has to be asked about.
_Success_ (return)
BOOLEAN packages_getanswer (
	_In_ PPACKAGE_LIST list,
	_In_ PSID sid,
	_In_ ULONG64 tick,
	_Out_ PBOOLEAN out_absent,
	_Inout_ PR_LIST names
);

// TRUE when the failure of this question has to be logged: once until it works or the list changes.
BOOLEAN packages_setfailed (
	_Inout_ PPACKAGE_LIST list,
	_In_ PR_STRING full_name,
	_In_ BOOLEAN is_failed
);

VOID packages_setanswer (
	_Inout_ PPACKAGE_LIST list,
	_In_ PFILETIME write_time,
	_In_ PSID sid,
	_In_ ULONG64 tick,
	_In_ BOOLEAN is_absent
);

// TRUE only when no account of this computer has the package installed. FALSE as well when that
// cannot be told, so it is not the opposite of packages_isinstalled, which asks for the current account.
BOOLEAN packages_isabsent (
	_In_ PITEM_APP ptr_app
);

// an "ms-resource:" reference is resolved in the language of the user; identity_name is the name
// part of package_name
_Ret_maybenull_
PR_STRING packages_getmanifestdisplayname (
	_In_ PR_STRING package_root,
	_In_ PR_STRING package_name,
	_In_ PR_STRING identity_name
);

VOID packages_parsepath (
	_Inout_ PR_STRING_PTR package_root_folder
);

// Whether the buffer holds exactly one SID: valid header and the length that header describes.
BOOLEAN packages_isvalidsid (
	_In_reads_bytes_ (length) PVOID buffer,
	_In_ ULONG length
);

// the registry pairs both in keys that any process of the user may write, so a SID is only taken for
// the name it was derived from
BOOLEAN packages_isappcontainersid (
	_In_ PSID sid,
	_In_ LPCWSTR name
);

VOID packages_getpackagebyname (
	_In_ HANDLE hroot,
	_In_ LPCWSTR path,
	_In_ PR_STRING key_name
);

VOID packages_getpackagebysid (
	_In_ HANDLE hroot,
	_In_ LPCWSTR path,
	_In_ PR_STRING key_name
);

NTSTATUS NTAPI packages_threadproc (
	_In_ PVOID arglist
);

VOID packages_monitor_start (
	VOID
);

VOID packages_monitor_stop (
	VOID
);

VOID packages_destroyrescantimer (); // call once at process shutdown

// hwnd owns the registry error dialogs. Pass NULL to suppress them.
VOID packages_getpackageslist (
	_In_opt_ HWND hwnd
);

_Ret_maybenull_
PR_STRING packages_getservicetemplate (
	_In_ LPCWSTR service_name
);

// arguments included; the status of ERROR_FILE_NOT_FOUND when it is empty
_Success_ (NT_SUCCESS (return))
NTSTATUS packages_queryservicepath (
	_In_ SC_HANDLE hsvcmgr,
	_In_ LPCWSTR service_name,
	_Out_ PR_STRING_PTR out_path
);

VOID packages_parseservicepath (
	_Inout_ PR_STRING_PTR service_path
);

VOID packages_getserviceslist (
	_In_opt_ HWND hwnd
);
