// Copyright (c) 2027 Bolle - https://github.com/Bolle1987

#pragma once

#include "lib/routine.h"
#include "core/model.h"

_Success_ (return)
BOOLEAN layers_getdirection (
	_In_ LPCGUID layer_guid,
	_Out_ FWP_DIRECTION *direction
);
