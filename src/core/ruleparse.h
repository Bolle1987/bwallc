// Copyright (c) 2027 Bolle - https://github.com/Bolle1987
// simplewall: Copyright (c) 2016-2026 Henry++

#pragma once

#include "lib/routine.h"
#include "core/model.h"

// marker for "ParseNetworkString did not report a prefix length". The api leaves the output
// untouched for plain ip notation, so the variable is pre-set to this and clamped to the
// address family's host length (32 / 128) afterwards
#define PREFIX_LENGTH_UNSPECIFIED 0xFF

_Success_ (return)
BOOLEAN ruleparse_parsenetworkstring (
	_In_ PR_STRINGREF network_string,
	_Inout_ PITEM_ADDRESS address
);

_Success_ (return)
BOOLEAN ruleparse_parserulestring (
	_In_opt_ PR_STRINGREF rule,
	_Out_ PITEM_ADDRESS address
);
