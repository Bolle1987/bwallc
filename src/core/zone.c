// Copyright (c) 2027 Bolle - https://github.com/Bolle1987

#include "lib/routine.h"
#include "core/zone.h"
#include "core/model.h"

// s_zones_list is swapped wholesale by zone_replaceall, so a lookup holds lock_zones only long enough
// to take a reference. NULL until the first blocklist load publishes a list.
static PR_LIST s_zones_list = NULL;
static R_QUEUED_LOCK lock_zones = PR_QUEUED_LOCK_INIT;

static VOID NTAPI zone_dereference (
	_In_ PVOID entry
)
{
	PITEM_ZONE ptr_zone = (PITEM_ZONE)entry;

	if (ptr_zone->code)
		r_obj_dereference (ptr_zone->code);

	if (ptr_zone->name)
		r_obj_dereference (ptr_zone->name);

	if (ptr_zone->ranges4)
		r_obj_dereference (ptr_zone->ranges4);

	if (ptr_zone->ranges6)
		r_obj_dereference (ptr_zone->ranges6);
}

_Ret_maybenull_
PITEM_ZONE zone_create (
	_In_ PR_STRING code,
	_In_ PR_STRING name
)
{
	PITEM_ZONE ptr_zone;

	ptr_zone = r_obj_allocate (sizeof (ITEM_ZONE), &zone_dereference);

	if (!ptr_zone)
		return NULL;

	RtlZeroMemory (ptr_zone, sizeof (ITEM_ZONE));

	ptr_zone->code = r_obj_reference (code);
	ptr_zone->name = r_obj_reference (name);

	ptr_zone->ranges4 = r_obj_createarray (sizeof (ITEM_ZONE_RANGE4), 0x400, NULL);
	ptr_zone->ranges6 = r_obj_createarray (sizeof (ITEM_ZONE_RANGE6), 0x20, NULL);

	return ptr_zone;
}

BOOLEAN zone_addaddress (
	_In_ PITEM_ZONE ptr_zone,
	_In_ PITEM_ADDRESS address
)
{
	ITEM_ZONE_RANGE4 range4;
	ITEM_ZONE_RANGE6 range6;

	if (address->type != DATA_TYPE_IP)
		return FALSE;

	if (zone_getentrycount (ptr_zone) >= ZONE_ENTRIES_MAX)
		return FALSE;

	if (address->format == NET_ADDRESS_IPV4)
	{
		if (address->is_range)
		{
			// ruleparse_parsenetworkstring already byte-swapped both bounds into host order
			range4.low = address->range.valueLow.uint32;
			range4.high = address->range.valueHigh.uint32;

			// a source that lists a range backwards would otherwise produce a span that
			// matches nothing and silently shrink the zone
			if (range4.low > range4.high)
				return FALSE;
		}
		else
		{
			// addr/mask -> [network, broadcast]; a plain host address carries an all-ones
			// mask and therefore collapses to a single-address span
			range4.low = address->addr4.addr & address->addr4.mask;
			range4.high = range4.low | ~address->addr4.mask;
		}

		r_obj_addarrayitem (ptr_zone->ranges4, &range4, NULL);

		return TRUE;
	}

	if (address->format == NET_ADDRESS_IPV6)
	{
		if (address->is_range)
		{
			RtlCopyMemory (range6.low, address->addr6_low, FWP_V6_ADDR_SIZE);
			RtlCopyMemory (range6.high, address->addr6_high, FWP_V6_ADDR_SIZE);

			if (memcmp (range6.low, range6.high, FWP_V6_ADDR_SIZE) > 0)
				return FALSE;
		}
		else
		{
			const UINT8 prefix_length = min (address->addr6.prefixLength, 128);

			RtlCopyMemory (range6.low, address->addr6.addr, FWP_V6_ADDR_SIZE);
			RtlCopyMemory (range6.high, address->addr6.addr, FWP_V6_ADDR_SIZE);

			// clear the host bits in low and set them in high, byte by byte, so the span
			// covers exactly the prefix
			for (UINT8 i = 0; i < FWP_V6_ADDR_SIZE; i += 1)
			{
				const UINT8 bits = (prefix_length >= (UINT8)((i + 1) * 8)) ? 8 : (prefix_length > (UINT8)(i * 8) ? (UINT8)(prefix_length - (i * 8)) : 0);
				const UINT8 mask = (bits == 0) ? 0x00 : (UINT8)(0xFFu << (8 - bits));

				range6.low[i] &= mask;
				range6.high[i] |= (UINT8)~mask;
			}
		}

		r_obj_addarrayitem (ptr_zone->ranges6, &range6, NULL);

		return TRUE;
	}

	return FALSE;
}

static int __cdecl zone_range4_compare (
	_In_ const void *first,
	_In_ const void *second
)
{
	const PITEM_ZONE_RANGE4 range1 = (const PITEM_ZONE_RANGE4)first;
	const PITEM_ZONE_RANGE4 range2 = (const PITEM_ZONE_RANGE4)second;

	if (range1->low != range2->low)
		return (range1->low < range2->low) ? -1 : 1;

	if (range1->high != range2->high)
		return (range1->high < range2->high) ? -1 : 1;

	return 0;
}

static int __cdecl zone_range6_compare (
	_In_ const void *first,
	_In_ const void *second
)
{
	const PITEM_ZONE_RANGE6 range1 = (const PITEM_ZONE_RANGE6)first;
	const PITEM_ZONE_RANGE6 range2 = (const PITEM_ZONE_RANGE6)second;
	int result;

	result = memcmp (range1->low, range2->low, FWP_V6_ADDR_SIZE);

	if (result != 0)
		return result;

	return memcmp (range1->high, range2->high, FWP_V6_ADDR_SIZE);
}

// TRUE when "value + 1" is still representable, i.e. the span does not end at the very top
// of the address space, where merging must not wrap around
static BOOLEAN zone_increment6 (
	_In_reads_ (FWP_V6_ADDR_SIZE) const UINT8 *value,
	_Out_writes_ (FWP_V6_ADDR_SIZE) UINT8 *result
)
{
	RtlCopyMemory (result, value, FWP_V6_ADDR_SIZE);

	for (INT i = FWP_V6_ADDR_SIZE - 1; i >= 0; i -= 1)
	{
		if (result[i] != 0xFF)
		{
			result[i] += 1;

			return TRUE;
		}

		result[i] = 0x00;
	}

	return FALSE; // all ones, no successor
}

VOID zone_finalize (
	_In_ PITEM_ZONE ptr_zone
)
{
	ULONG_PTR count;
	ULONG_PTR merged;

	count = r_obj_getarraysize (ptr_zone->ranges4);

	if (count > 1)
	{
		PITEM_ZONE_RANGE4 items = (PITEM_ZONE_RANGE4)r_obj_getarrayitem (ptr_zone->ranges4, 0);

		qsort (items, count, sizeof (ITEM_ZONE_RANGE4), &zone_range4_compare);

		merged = 0;

		for (ULONG_PTR i = 1; i < count; i += 1)
		{
			// "+ 1" makes two adjacent spans (…/24 followed by the next /24) collapse into
			// one, which is where most of the reduction comes from; the guard keeps that
			// from wrapping at 255.255.255.255
			if (items[i].low <= items[merged].high || (items[merged].high != 0xFFFFFFFFu && items[i].low == items[merged].high + 1))
			{
				if (items[i].high > items[merged].high)
					items[merged].high = items[i].high;
			}
			else
			{
				merged += 1;
				items[merged] = items[i];
			}
		}

		merged += 1;

		if (merged < count)
			r_obj_removearrayitems (ptr_zone->ranges4, merged, count - merged);
	}

	count = r_obj_getarraysize (ptr_zone->ranges6);

	if (count > 1)
	{
		PITEM_ZONE_RANGE6 items = (PITEM_ZONE_RANGE6)r_obj_getarrayitem (ptr_zone->ranges6, 0);
		UINT8 successor[FWP_V6_ADDR_SIZE];

		qsort (items, count, sizeof (ITEM_ZONE_RANGE6), &zone_range6_compare);

		merged = 0;

		for (ULONG_PTR i = 1; i < count; i += 1)
		{
			const BOOLEAN is_overlapping = memcmp (items[i].low, items[merged].high, FWP_V6_ADDR_SIZE) <= 0;
			const BOOLEAN is_adjacent = !is_overlapping && zone_increment6 (items[merged].high, successor) && memcmp (items[i].low, successor, FWP_V6_ADDR_SIZE) == 0;

			if (is_overlapping || is_adjacent)
			{
				if (memcmp (items[i].high, items[merged].high, FWP_V6_ADDR_SIZE) > 0)
					RtlCopyMemory (items[merged].high, items[i].high, FWP_V6_ADDR_SIZE);
			}
			else
			{
				merged += 1;
				items[merged] = items[i];
			}
		}

		merged += 1;

		if (merged < count)
			r_obj_removearrayitems (ptr_zone->ranges6, merged, count - merged);
	}
}

VOID zone_replaceall (
	_In_opt_ PR_LIST zones
)
{
	PR_LIST previous;

	r_queuedlock_acquireexclusive (&lock_zones);

	previous = s_zones_list;
	s_zones_list = zones;

	r_queuedlock_releaseexclusive (&lock_zones);

	// dereferenced outside the lock: freeing a few thousand range entries has no business
	// holding up a lookup from the WFP apply path
	if (previous)
		r_obj_dereference (previous);
}

_Ret_maybenull_
PITEM_ZONE zone_getitem (
	_In_ PR_STRINGREF code
)
{
	PITEM_ZONE ptr_zone;
	PITEM_ZONE result = NULL;

	if (r_obj_isstringempty (code))
		return NULL;

	r_queuedlock_acquireshared (&lock_zones);

	if (s_zones_list)
	{
		for (ULONG_PTR i = 0; i < r_obj_getlistsize (s_zones_list); i += 1)
		{
			ptr_zone = (PITEM_ZONE)r_obj_getlistitem (s_zones_list, i);

			if (!ptr_zone)
				continue;

			if (r_str_isequal (&ptr_zone->code->sr, code, TRUE))
			{
				result = r_obj_reference (ptr_zone);

				break;
			}
		}
	}

	r_queuedlock_releaseshared (&lock_zones);

	return result;
}

ULONG_PTR zone_getentrycount (
	_In_ PITEM_ZONE ptr_zone
)
{
	return r_obj_getarraysize (ptr_zone->ranges4) + r_obj_getarraysize (ptr_zone->ranges6);
}
