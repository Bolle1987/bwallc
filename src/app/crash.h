// Copyright (c) 2027 Bolle - https://github.com/Bolle1987
// simplewall: Copyright (c) 2021-2026 Henry++

#pragma once

#include "lib/routine.h"

VOID crash_purgedumps (
	_In_ LONG retention_days
);

BOOLEAN crash_dumpsexist ();

BOOLEAN crash_haspurgeabledumps (
	_In_ LONG retention_days
);
