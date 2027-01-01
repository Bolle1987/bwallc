// Copyright (c) 2027 Bolle - https://github.com/Bolle1987

#pragma once

#include "lib/routine.h"
#include "core/model.h"

// wfp_createzonefilter puts the whole range list of a zone into one filter with N conditions on
// FWPM_CONDITION_IP_REMOTE_ADDRESS, which WFP OR-combines because they share a field key.

// counted before merging
#define ZONE_ENTRIES_MAX 0x8000

// one merged span, both bounds inclusive and in host byte order, which is the form
// FWP_RANGE0 expects for FWP_UINT32
typedef struct ITEM_ZONE_RANGE4
{
	UINT32 low;
	UINT32 high;
} ITEM_ZONE_RANGE4, *PITEM_ZONE_RANGE4;

// ipv6 spans keep the raw network-order bytes, because that is what FWP_BYTE_ARRAY16
// wants and comparing them bytewise is the same ordering as comparing the addresses
typedef struct ITEM_ZONE_RANGE6
{
	UINT8 low[FWP_V6_ADDR_SIZE];
	UINT8 high[FWP_V6_ADDR_SIZE];
} ITEM_ZONE_RANGE6, *PITEM_ZONE_RANGE6;

typedef struct ITEM_ZONE
{
	PR_STRING code; // source identifier, also names the cache file
	PR_STRING name;

	PR_ARRAY ranges4; // ITEM_ZONE_RANGE4, sorted by low and merged
	PR_ARRAY ranges6; // ITEM_ZONE_RANGE6, sorted by low and merged

	LONG parsed; // entries read from the cache file, before merging
} ITEM_ZONE, *PITEM_ZONE;

// a detached, still-unmerged zone; becomes visible to lookups only via zone_replaceall
_Ret_maybenull_
PITEM_ZONE zone_create (
	_In_ PR_STRING code,
	_In_ PR_STRING name
);

BOOLEAN zone_addaddress (
	_In_ PITEM_ZONE ptr_zone,
	_In_ PITEM_ADDRESS address
);

// sorts and merges the collected spans; must run before the zone is published
VOID zone_finalize (
	_In_ PITEM_ZONE ptr_zone
);

// swaps the whole zone list under lock_zones; takes ownership of the list
VOID zone_replaceall (
	_In_opt_ PR_LIST zones
);

// returns a referenced zone, or NULL when no source with that code was loaded as a zone (no
// cache file, or the source was removed)
_Ret_maybenull_
PITEM_ZONE zone_getitem (
	_In_ PR_STRINGREF code
);

ULONG_PTR zone_getentrycount (
	_In_ PITEM_ZONE ptr_zone
);
