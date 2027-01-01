// Copyright (c) 2027 Bolle - https://github.com/Bolle1987

#pragma once

#include "lib/routine.h"

#define RESETALL_VIEW 0
#define RESETALL_COLUMNS 1
#define RESETALL_CONFIRMATIONS 2
#define RESETALL_OTHER_COUNT 3

VOID resetall_register ();

BOOLEAN resetall_isselected (
	_In_ ULONG part
);
