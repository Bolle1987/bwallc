// Copyright (c) 2027 Bolle - https://github.com/Bolle1987

#include "lib/routine.h"
#include "wfp/layers.h"
#include "core/model.h"

_Success_ (return)
BOOLEAN layers_getdirection (
	_In_ LPCGUID layer_guid,
	_Out_ FWP_DIRECTION *direction
)
{
	if (IsEqualGUID (layer_guid, &FWPM_LAYER_ALE_AUTH_RECV_ACCEPT_V4) || IsEqualGUID (layer_guid, &FWPM_LAYER_ALE_AUTH_RECV_ACCEPT_V6))
	{
		*direction = FWP_DIRECTION_INBOUND;
		return TRUE;
	}

	if (IsEqualGUID (layer_guid, &FWPM_LAYER_ALE_AUTH_CONNECT_V4) || IsEqualGUID (layer_guid, &FWPM_LAYER_ALE_AUTH_CONNECT_V6) ||
		IsEqualGUID (layer_guid, &FWPM_LAYER_ALE_CONNECT_REDIRECT_V4) || IsEqualGUID (layer_guid, &FWPM_LAYER_ALE_CONNECT_REDIRECT_V6))
	{
		*direction = FWP_DIRECTION_OUTBOUND;
		return TRUE;
	}

	return FALSE;
}
