// Copyright (c) 2027 Bolle - https://github.com/Bolle1987
// simplewall: Copyright (c) 2016-2026 Henry++

#pragma once

#include "lib/routine.h"
#include "core/model.h"

VOID workitems_getfileinformation (
	_In_ PR_STRING path,
	_In_ ULONG app_hash,
	_In_ ENUM_TYPE_DATA type
);

VOID workitems_queueresolver (
	_In_ INT listview_id,
	_In_ ULONG hash_code,
	_In_ PVOID base_address
);

VOID NTAPI workitems_fileinformation (
	_In_ PVOID arglist
);

VOID NTAPI workitems_fileicon (
	_In_ PVOID arglist
);

VOID NTAPI workitems_notifyinformation (
	_In_ PVOID arglist
);

VOID NTAPI workitems_resolveinformation (
	_In_ PVOID arglist
);
