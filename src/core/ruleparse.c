// Copyright (c) 2027 Bolle - https://github.com/Bolle1987
// simplewall: Copyright (c) 2016-2026 Henry++

#include "lib/routine.h"
#include "core/ruleparse.h"
#include "core/model.h"

// ParseNetworkString takes "[::1]:0" and "[::1]:" as an address without a port, which would make the
// rule cover every port
static BOOLEAN ruleparse_iszeroport (
	_In_ LPCWSTR string,
	_In_ NET_ADDRESS_FORMAT format,
	_In_ USHORT port
)
{
	return !port && wcsstr (string, (format == NET_ADDRESS_IPV4) ? L":" : L"]:");
}

_Success_ (return)
BOOLEAN ruleparse_parsenetworkstring (
	_In_ PR_STRINGREF network_string,
	_Inout_ PITEM_ADDRESS address
)
{
	NET_ADDRESS_INFO ni, ni_end;
	WCHAR rule_string[0x100];
	ULONG mask, types;
	USHORT port = 0, range_port1 = 0, range_port2 = 0;

	// ParseNetworkString only writes this for NET_STRING_IP_NETWORK input and leaves it
	// untouched for a plain ip address. PREFIX_LENGTH_UNSPECIFIED is clamped to "host only"
	// per address family further down.
	BYTE prefix_length = PREFIX_LENGTH_UNSPECIFIED;
	BYTE range_prefix1 = PREFIX_LENGTH_UNSPECIFIED;
	BYTE range_prefix2 = PREFIX_LENGTH_UNSPECIFIED;
	ULONG status;

	types = NET_STRING_IP_ADDRESS | NET_STRING_IP_ADDRESS_NO_SCOPE | NET_STRING_IP_SERVICE | NET_STRING_IP_NETWORK;

	if (address->is_range)
	{
		status = ParseNetworkString (address->range_start, types, &ni, &range_port1, &range_prefix1);

		if (status != ERROR_SUCCESS)
		{
			r_log (LOG_LEVEL_INFO, NULL, L"ParseNetworkString", status, address->range_start);

			return FALSE;
		}

		status = ParseNetworkString (address->range_end, types, &ni_end, &range_port2, &range_prefix2);

		if (status != ERROR_SUCCESS)
		{
			r_log (LOG_LEVEL_INFO, NULL, L"ParseNetworkString", status, address->range_end);

			return FALSE;
		}

		if (ruleparse_iszeroport (address->range_start, ni.Format, range_port1) || ruleparse_iszeroport (address->range_end, ni_end.Format, range_port2))
		{
			r_log (LOG_LEVEL_INFO, NULL, L"ruleparse_parsenetworkstring", ERROR_INVALID_PARAMETER, address->range_start);

			return FALSE;
		}

		// a prefix on an end would make the range wider than its two ends, and two ends of
		// different families have no order
		if (range_prefix1 != PREFIX_LENGTH_UNSPECIFIED || range_prefix2 != PREFIX_LENGTH_UNSPECIFIED || ni.Format != ni_end.Format)
		{
			r_log (LOG_LEVEL_INFO, NULL, L"ruleparse_parsenetworkstring", ERROR_INVALID_PARAMETER, address->range_start);

			return FALSE;
		}

		// one port for the whole range; two ports would leave one unused
		if (range_port1 && range_port2)
		{
			r_log (LOG_LEVEL_INFO, NULL, L"ruleparse_parsenetworkstring", ERROR_INVALID_PARAMETER, address->range_end);

			return FALSE;
		}

		port = range_port2 ? range_port2 : range_port1;
	}
	else
	{
		// do not parse a truncated copy, the resulting rule would differ from the one shown
		// in the editor
		if (r_str_getlength2 (network_string) >= RTL_NUMBER_OF (rule_string))
		{
			r_log (LOG_LEVEL_INFO, NULL, L"ruleparse_parsenetworkstring", STATUS_NAME_TOO_LONG, NULL);

			return FALSE;
		}

		r_str_copystring (rule_string, RTL_NUMBER_OF (rule_string), network_string);

		status = ParseNetworkString (rule_string, types, &ni, &port, &prefix_length);

		if (status != ERROR_SUCCESS)
		{
			r_log (LOG_LEVEL_INFO, NULL, L"ParseNetworkString", status, rule_string);

			return FALSE;
		}

		if (ruleparse_iszeroport (rule_string, ni.Format, port))
		{
			r_log (LOG_LEVEL_INFO, NULL, L"ruleparse_parsenetworkstring", ERROR_INVALID_PARAMETER, rule_string);

			return FALSE;
		}
	}

	address->format = ni.Format;
	address->port = port;

	if (ni.Format == NET_ADDRESS_IPV4)
	{
		if (address->is_range)
		{
			address->range.valueLow.type = FWP_UINT32;
			address->range.valueLow.uint32 = r_byteswap_ulong (ni.Ipv4Address.sin_addr.S_un.S_addr);

			address->range.valueHigh.type = FWP_UINT32;
			address->range.valueHigh.uint32 = r_byteswap_ulong (ni_end.Ipv4Address.sin_addr.S_un.S_addr);

			// the filter takes the range as low..high, so it must not run downwards (one
			// address as both ends stays a range of that address)
			if (address->range.valueLow.uint32 > address->range.valueHigh.uint32)
			{
				r_log (LOG_LEVEL_INFO, NULL, L"ruleparse_parsenetworkstring", ERROR_INVALID_PARAMETER, address->range_start);

				return FALSE;
			}
		}
		else
		{
			mask = 0;

			// plain ip notation without a prefix means exactly this one host
			if (prefix_length > 32)
				prefix_length = 32;

			if (ConvertLengthToIpv4Mask (prefix_length, &mask) == NOERROR)
				mask = r_byteswap_ulong (mask);

			address->addr4.addr = r_byteswap_ulong (ni.Ipv4Address.sin_addr.S_un.S_addr);
			address->addr4.mask = mask;
		}

		return TRUE;
	}
	else if (ni.Format == NET_ADDRESS_IPV6)
	{
		if (address->is_range)
		{
			address->range.valueLow.type = FWP_BYTE_ARRAY16_TYPE;

			RtlCopyMemory (address->addr6_low, ni.Ipv6Address.sin6_addr.u.Byte, FWP_V6_ADDR_SIZE);
			address->range.valueLow.byteArray16 = (FWP_BYTE_ARRAY16*)address->addr6_low;

			address->range.valueHigh.type = FWP_BYTE_ARRAY16_TYPE;

			RtlCopyMemory (address->addr6_high, ni_end.Ipv6Address.sin6_addr.u.Byte, FWP_V6_ADDR_SIZE);
			address->range.valueHigh.byteArray16 = (FWP_BYTE_ARRAY16*)address->addr6_high;

			// same as for ipv4: the 16 bytes compare in network order
			if (memcmp (address->addr6_low, address->addr6_high, FWP_V6_ADDR_SIZE) > 0)
			{
				r_log (LOG_LEVEL_INFO, NULL, L"ruleparse_parsenetworkstring", ERROR_INVALID_PARAMETER, address->range_start);

				return FALSE;
			}
		}
		else
		{
			RtlCopyMemory (address->addr6.addr, ni.Ipv6Address.sin6_addr.u.Byte, FWP_V6_ADDR_SIZE);

			// same as for ipv4: no prefix in the string means a single host
			address->addr6.prefixLength = min (prefix_length, 128);
		}

		return TRUE;
	}
	else
	{
		// unknown address family
	}

	return FALSE;
}

_Success_ (return)
BOOLEAN ruleparse_preparserulestring (
	_In_ PR_STRINGREF rule,
	_Out_ PITEM_ADDRESS address
)
{
	WCHAR valid_chars[] = {
		L'.',
		L':',
		L'[',
		L']',
		L'-',
		L'_',
		L'/',
	};

	R_STRINGREF range_start_part, range_end_part;
	WCHAR rule_string[0x100];
	ULONG_PTR length;
	ULONG types;
	BOOLEAN is_valid;
	ULONG status;

	length = r_str_getlength2 (rule);

	for (ULONG_PTR i = 0; i < length; i++)
	{
		if (IsCharAlphaNumericW (rule->buffer[i]))
			continue;

		is_valid = FALSE;

		for (ULONG_PTR j = 0; j < RTL_NUMBER_OF (valid_chars); j++)
		{
			if (rule->buffer[i] == valid_chars[j])
			{
				is_valid = TRUE;
				break;
			}
		}

		if (!is_valid)
			return FALSE;
	}

	address->is_range = r_str_splitatchar (rule, DIVIDER_RULE_RANGE, &range_start_part, &range_end_part);

	if (address->is_range)
	{
		if (r_obj_isstringempty2 (&range_start_part) || r_obj_isstringempty2 (&range_end_part))
			return FALSE;

		// reject instead of truncating into the fixed buffers, a cut off address would be
		// parsed as a different (and possibly much wider) rule than the one shown
		if (r_str_getlength2 (&range_start_part) >= RTL_NUMBER_OF (address->range_start) ||
			r_str_getlength2 (&range_end_part) >= RTL_NUMBER_OF (address->range_end))
		{
			r_log (LOG_LEVEL_INFO, NULL, L"ruleparse_preparserulestring", STATUS_NAME_TOO_LONG, NULL);

			return FALSE;
		}

		r_str_copystring (address->range_start, RTL_NUMBER_OF (address->range_start), &range_start_part);
		r_str_copystring (address->range_end, RTL_NUMBER_OF (address->range_end), &range_end_part);
	}

	if (address->type == DATA_UNKNOWN)
	{
		address->type = DATA_TYPE_PORT;

		for (ULONG_PTR i = 0; i < length; i++)
		{
			if (!r_str_isdigit (rule->buffer[i]) && rule->buffer[i] != DIVIDER_RULE_RANGE)
			{
				address->type = DATA_UNKNOWN;
				break;
			}
		}
	}

	if (address->type != DATA_UNKNOWN)
		return TRUE;

	types = NET_STRING_IP_ADDRESS | NET_STRING_IP_SERVICE | NET_STRING_IP_NETWORK | NET_STRING_IP_ADDRESS_NO_SCOPE | NET_STRING_IP_SERVICE_NO_SCOPE;

	if (address->is_range)
	{
		status = ParseNetworkString (address->range_start, types, NULL, NULL, NULL);

		if (status != ERROR_SUCCESS)
		{
			r_log (LOG_LEVEL_INFO, NULL, L"ParseNetworkString", status, address->range_start);

			return FALSE;
		}

		status = ParseNetworkString (address->range_end, types, NULL, NULL, NULL);

		if (status != ERROR_SUCCESS)
		{
			r_log (LOG_LEVEL_INFO, NULL, L"ParseNetworkString", status, address->range_end);

			return FALSE;
		}

		address->type = DATA_TYPE_IP;

		return TRUE;
	}
	else
	{
		// see above: do not validate a truncated copy
		if (length >= RTL_NUMBER_OF (rule_string))
		{
			r_log (LOG_LEVEL_INFO, NULL, L"ruleparse_preparserulestring", STATUS_NAME_TOO_LONG, NULL);

			return FALSE;
		}

		r_str_copystring (rule_string, RTL_NUMBER_OF (rule_string), rule);

		status = ParseNetworkString (rule_string, types, NULL, NULL, NULL);

		if (status == ERROR_SUCCESS)
		{
			address->type = DATA_TYPE_IP;

			return TRUE;
		}
		else
		{
			r_log (LOG_LEVEL_INFO, NULL, L"ParseNetworkString", status, rule_string);
		}
	}

	return FALSE;
}

// reads the port number in rule[start, end): digits only, 1 to 65535
static BOOLEAN ruleparse_getport (
	_In_ PR_STRINGREF rule,
	_In_ ULONG_PTR start,
	_In_ ULONG_PTR end,
	_Out_ PUSHORT port
)
{
	ULONG value = 0;

	*port = 0;

	if (end <= start || end - start > 5)
		return FALSE;

	for (ULONG_PTR i = start; i < end; i++)
	{
		if (!r_str_isdigit (rule->buffer[i]))
			return FALSE;

		value = value * 10 + (rule->buffer[i] - L'0');
	}

	if (value < 1 || value > 65535)
		return FALSE;

	*port = (USHORT)value;

	return TRUE;
}

// "address:low-high", an address with a port range. The '-' range split in
// ruleparse_preparserulestring cannot tell this apart from an address range and would cut
// "1.2.3.4:1000-2000" into "1.2.3.4:1000" and "2000". Recognized for ipv4, an ipv4 range
// ("a-b:low-high") and bracketed ipv6 ("[addr]:low-high"); a bare ipv6 address has no port
// syntax, so its ':' is never taken for one. On success the address part is everything
// before the port's ':'.
static BOOLEAN ruleparse_splitportrange (
	_In_ PR_STRINGREF rule,
	_Out_ PR_STRINGREF address_part,
	_Out_ PUSHORT port_low,
	_Out_ PUSHORT port_high
)
{
	ULONG_PTR length;
	ULONG_PTR separator = 0;
	ULONG_PTR dash = 0;
	ULONG colons = 0;
	BOOLEAN is_bracketed = FALSE;

	*port_low = 0;
	*port_high = 0;

	r_obj_initializestringrefempty (address_part);

	length = r_str_getlength2 (rule);

	for (ULONG_PTR i = 0; i < length; i++)
	{
		if (rule->buffer[i] == L':')
		{
			colons += 1;
			separator = i;
		}
		else if (rule->buffer[i] == L'[')
		{
			is_bracketed = TRUE;
		}
	}

	if (!colons || !separator)
		return FALSE;

	// more than one ':' is ipv6, and there the port only follows a closing bracket
	if ((colons > 1 || is_bracketed) && rule->buffer[separator - 1] != L']')
		return FALSE;

	for (ULONG_PTR i = separator + 1; i < length; i++)
	{
		if (rule->buffer[i] == DIVIDER_RULE_RANGE)
		{
			if (dash)
				return FALSE;

			dash = i;
		}
		else if (!r_str_isdigit (rule->buffer[i]))
		{
			return FALSE;
		}
	}

	if (!dash)
		return FALSE;

	if (!ruleparse_getport (rule, separator + 1, dash, port_low) || !ruleparse_getport (rule, dash + 1, length, port_high))
		return FALSE;

	if (*port_low >= *port_high)
		return FALSE;

	r_obj_initializestringref_ex (address_part, rule->buffer, separator * sizeof (WCHAR));

	return TRUE;
}

_Success_ (return)
BOOLEAN ruleparse_parserulestring (
	_In_opt_ PR_STRINGREF rule,
	_Out_ PITEM_ADDRESS address
)
{
	R_STRINGREF address_part;
	R_STRINGREF rewritten_sr;
	R_STRINGREF sr;
	WCHAR rewritten[0x100];
	ULONG value_low;
	ULONG value_high;
	USHORT port_low;
	USHORT port_high = 0;

	RtlZeroMemory (address, sizeof (ITEM_ADDRESS));

	if (r_obj_isstringempty (rule))
		return TRUE;

	// "address:low-high" goes through the parser as "address:low", which it already knows;
	// the upper bound is put back once the address has been parsed
	if (ruleparse_splitportrange (rule, &address_part, &port_low, &port_high))
	{
		if (r_str_getlength2 (&address_part) + 7 >= RTL_NUMBER_OF (rewritten))
		{
			r_log (LOG_LEVEL_INFO, NULL, L"ruleparse_parserulestring", STATUS_NAME_TOO_LONG, NULL);

			return FALSE;
		}

		r_str_copystring (rewritten, RTL_NUMBER_OF (rewritten), &address_part);
		r_str_appendformat (rewritten, RTL_NUMBER_OF (rewritten), L":%" TEXT (PRIu16), port_low);

		r_obj_initializestringref (&rewritten_sr, rewritten);

		rule = &rewritten_sr;
	}

	if (!ruleparse_preparserulestring (rule, address))
		return FALSE;

	if (port_high)
	{
		// only an address can carry a port range this way
		if (address->type != DATA_TYPE_IP)
			return FALSE;

		if (!ruleparse_parsenetworkstring (rule, address))
			return FALSE;

		// ParseNetworkString took ":low" as the port
		if (address->port != port_low)
			return FALSE;

		address->port_end = port_high;

		return TRUE;
	}

	if (address->type == DATA_TYPE_PORT)
	{
		// the bounds are checked on the full value before the cast: a UINT16 holds "70000" as
		// 4464, and a check after the cast could never reject it
		if (address->is_range)
		{
			r_obj_initializestringref (&sr, address->range_start);

			value_low = r_str_toulong (&sr);

			r_obj_initializestringref (&sr, address->range_end);

			value_high = r_str_toulong (&sr);

			if (value_low < 1 || value_high > 65535)
				return FALSE;

			if (value_low >= value_high)
				return FALSE;

			address->range.valueLow.type = FWP_UINT16;
			address->range.valueLow.uint16 = (UINT16)value_low;

			address->range.valueHigh.type = FWP_UINT16;
			address->range.valueHigh.uint16 = (UINT16)value_high;

			return TRUE;
		}
		else
		{
			value_low = r_str_toulong (rule);

			if (value_low < 1 || value_low > 65535)
				return FALSE;

			address->port = (UINT16)value_low;

			return TRUE;
		}
	}
	else if (address->type == DATA_TYPE_IP)
	{
		return ruleparse_parsenetworkstring (rule, address);
	}

	return TRUE;
}
