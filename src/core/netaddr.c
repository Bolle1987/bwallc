// Copyright (c) 2027 Bolle - https://github.com/Bolle1987
// simplewall: Copyright (c) 2016-2026 Henry++

#include "lib/routine.h"
#include "core/netaddr.h"
#include "core/model.h"
#include "core/portnames.h"
#include "core/rules_xml.h"
#include "core/state.h"

#ifndef IN6_IS_ADDR_ULA
// fc00::/7; the mask evaluates the argument only once
#define IN6_IS_ADDR_ULA(address) ((((const UCHAR *)(address))[0] & 0xfe) == 0xfc)
#endif

VOID netaddr_addcachetable (
	_Inout_ PR_HASHTABLE hashtable,
	_In_ ULONG hash_code,
	_In_ PR_QUEUED_LOCK spin_lock,
	_In_opt_ PVOID string
)
{
	PR_OBJECT_POINTER entry;

	// The table takes over the caller's reference to string. Check overflow and insert under
	// one exclusive lock. With the size check in its own shared section, several resolver
	// threads could all see "still below the limit" and then grow the table past
	// MAP_CACHE_MAX together.
	r_queuedlock_acquireexclusive (spin_lock);

	// a full cache starts over, since nothing is evicted otherwise. Strings already handed
	// out by netaddr_getcachetable keep their own references.
	if (r_obj_gethashtablesize (hashtable) >= MAP_CACHE_MAX)
		r_obj_clearhashtable (hashtable);

	entry = r_obj_addhashtablepointer (hashtable, hash_code, string);

	r_queuedlock_releaseexclusive (spin_lock);

	// another resolver thread cached the same address first, the table kept that one
	if (!entry && string)
		r_obj_dereference (string);
}

BOOLEAN netaddr_checkipisnotlocal (
	_In_ ADDRESS_FAMILY af,
	_In_ LPCVOID address
)
{
	PIN6_ADDR p6addr;
	PIN_ADDR p4addr;

	switch (af)
	{
		case AF_INET:
		{
			p4addr = (const PIN_ADDR)address;

			if (IN4_IS_ADDR_UNSPECIFIED (p4addr) || IN4_IS_ADDR_LOOPBACK (p4addr) || IN4_IS_ADDR_RFC1918 (p4addr))
				return FALSE;

			return TRUE;
		}

		case AF_INET6:
		{
			p6addr = (const PIN6_ADDR)address;

			if (IN6_IS_ADDR_UNSPECIFIED (p6addr) || IN6_IS_ADDR_LOOPBACK (p6addr) || IN6_IS_ADDR_LINKLOCAL (p6addr) || IN6_IS_ADDR_SITELOCAL (p6addr) || IN6_IS_ADDR_ULA (p6addr))
				return FALSE;

			return TRUE;
		}

		default:
		{
			return FALSE;
		}
	}
}

// 0.0.0.0, :: or an unknown family: a net event without the address of the peer
BOOLEAN netaddr_isempty (
	_In_ ADDRESS_FAMILY af,
	_In_ LPCVOID address
)
{
	switch (af)
	{
		case AF_INET:
		{
			return IN4_IS_ADDR_UNSPECIFIED ((const PIN_ADDR)address);
		}

		case AF_INET6:
		{
			return IN6_IS_ADDR_UNSPECIFIED ((const PIN6_ADDR)address);
		}

		default:
		{
			return TRUE;
		}
	}
}

// TRUE when the table has an answer for hash_code; string is NULL for an address without
// a name
BOOLEAN netaddr_getcachetable (
	_Inout_ PR_HASHTABLE cache_table,
	_In_ ULONG hash_code,
	_In_ PR_QUEUED_LOCK spin_lock,
	_Outptr_result_maybenull_ PR_STRING_PTR string
)
{
	PR_OBJECT_POINTER object_ptr;

	// take the reference while still holding the lock, a table clear can drop the entry
	// and its body as soon as the lock is released
	r_queuedlock_acquireshared (spin_lock);

	object_ptr = (PR_OBJECT_POINTER)r_obj_findhashtable (cache_table, hash_code);

	if (object_ptr)
	{
		*string = r_obj_referencesafe (object_ptr->object_body);

		r_queuedlock_releaseshared (spin_lock);

		return TRUE;
	}

	r_queuedlock_releaseshared (spin_lock);

	*string = NULL;

	return FALSE;
}

PR_STRING netaddr_formatarpa (
	_In_ ADDRESS_FAMILY af,
	_In_ LPCVOID address
)
{
	R_STRINGBUILDER formatted_address;
	PIN6_ADDR p6addr;
	PIN_ADDR p4addr;

	r_obj_initializestringbuilder (&formatted_address, 0);

	switch (af)
	{
		case AF_INET:
		{
			p4addr = (const PIN_ADDR)address;

			r_obj_appendstringbuilderformat (&formatted_address, L"%hhu.%hhu.%hhu.%hhu.%s", p4addr->s_impno, p4addr->s_lh, p4addr->s_host, p4addr->s_net, DNS_IP4_REVERSE_DOMAIN_STRING_W);

			break;
		}

		case AF_INET6:
		{
			p6addr = (const PIN6_ADDR)address;

			for (INT i = sizeof (IN6_ADDR) - 1; i >= 0; i--)
			{
				r_obj_appendstringbuilderformat (&formatted_address, L"%hhx.%hhx.", p6addr->s6_addr[i] & 0xF, (p6addr->s6_addr[i] >> 4) & 0xF);
			}

			r_obj_appendstringbuilder (&formatted_address, DNS_IP6_REVERSE_DOMAIN_STRING_W);

			break;
		}

		default:
		{
			r_obj_appendstringbuilderformat (&formatted_address, L"<unknown address family %d>", af);
			break;
		}
	}

	return r_obj_finalstringbuilder (&formatted_address);
}

_Ret_maybenull_
PR_STRING netaddr_formataddress (
	_In_ ADDRESS_FAMILY af,
	_In_ UINT8 proto,
	_In_ LPCVOID address,
	_In_opt_ UINT16 port,
	_In_ ULONG flags
)
{
	WCHAR addr_str[DNS_MAX_NAME_BUFFER_LENGTH];
	R_STRINGBUILDER formatted_address;
	LPCWSTR string;
	NTSTATUS status;

	r_obj_initializestringbuilder (&formatted_address, 0);

	if (flags & FMTADDR_USE_PROTOCOL)
	{
		string = rules_xml_getprotoname (proto, af, NULL);

		if (string)
		{
			r_obj_appendstringbuilder (&formatted_address, string);
			r_obj_appendstringbuilder (&formatted_address, L"://");
		}
	}

	status = netaddr_formatip (addr_str, RTL_NUMBER_OF (addr_str), af, address, !!(flags & FMTADDR_AS_RULE));

	if (NT_SUCCESS (status))
	{
		if (af == AF_INET6 && port)
		{
			r_obj_appendstringbuilderformat (&formatted_address, L"[%s]", addr_str);
		}
		else
		{
			r_obj_appendstringbuilder (&formatted_address, addr_str);
		}
	}

	if (port && !(flags & FMTADDR_USE_PROTOCOL))
	{
		r_obj_appendstringbuilderformat (&formatted_address, NT_SUCCESS (status) ? L":%" TEXT (PRIu16) : L"%" TEXT (PRIu16), port);

		status = STATUS_SUCCESS;
	}

	if (NT_SUCCESS (status))
		return r_obj_finalstringbuilder (&formatted_address);

	r_obj_deletestringbuilder (&formatted_address);

	return NULL;
}

PR_STRING netaddr_formataddress_interlocked (
	_In_ volatile PVOID_PTR string,
	_In_ ADDRESS_FAMILY af,
	_In_ LPCVOID address
)
{
	PR_STRING current_string, new_string;

	current_string = (PR_STRING)_InterlockedCompareExchangePointer (string, NULL, NULL);

	if (current_string)
		return current_string;

	new_string = netaddr_formataddress (af, 0, address, 0, 0);

	current_string = (PR_STRING)_InterlockedCompareExchangePointer (string, new_string, NULL);

	if (!current_string)
	{
		current_string = new_string;
	}
	else
	{
		if (new_string)
			r_obj_dereference (new_string);
	}

	return current_string;
}

_Success_ (NT_SUCCESS (return))
NTSTATUS netaddr_formatip (
	_Out_writes_to_ (buffer_length, buffer_length) LPWSTR buffer,
	_In_ ULONG buffer_length,
	_In_ ADDRESS_FAMILY af,
	_In_ LPCVOID address,
	_In_ BOOLEAN is_checkempty
)
{
	PIN6_ADDR p6addr;
	PIN_ADDR p4addr;

	RtlZeroMemory (buffer, buffer_length * sizeof (WCHAR));

	switch (af)
	{
		case AF_INET:
		{
			p4addr = (const PIN_ADDR)address;

			if (is_checkempty)
			{
				if (IN4_IS_ADDR_UNSPECIFIED (p4addr))
					return STATUS_INVALID_ADDRESS_COMPONENT;
			}

			return RtlIpv4AddressToStringExW (p4addr, 0, buffer, &buffer_length);
		}

		case AF_INET6:
		{
			p6addr = (const PIN6_ADDR)address;

			if (is_checkempty)
			{
				if (IN6_IS_ADDR_UNSPECIFIED (p6addr))
					return STATUS_INVALID_ADDRESS_COMPONENT;
			}

			return RtlIpv6AddressToStringExW (p6addr, 0, 0, buffer, &buffer_length);
		}

		default:
		{
			return STATUS_INVALID_PARAMETER;
		}
	}
}

PR_STRING netaddr_formatport (
	_In_ UINT16 port,
	_In_ UINT8 proto
)
{
	LPCWSTR service_string;

	service_string = portnames_get (port, proto);

	if (service_string)
		return r_format_string (L"%" TEXT (PRIu16) L" (%s)", port, service_string);

	return r_format_string (L"%" TEXT (PRIu16), port);
}

NETADDR_PTR_ANSWER netaddr_getptranswer (
	_In_ LONG status,
	_In_ BOOLEAN is_found
)
{
	if (status == ERROR_SUCCESS)
		return is_found ? NETADDR_PTR_NAME : NETADDR_PTR_NONAME;

	if (status == DNS_ERROR_RCODE_NAME_ERROR || status == DNS_INFO_NO_RECORDS)
		return NETADDR_PTR_NONAME;

	return NETADDR_PTR_FAILED;
}

_Ret_maybenull_
PR_STRING netaddr_resolveaddress (
	_In_ ADDRESS_FAMILY af,
	_In_ LPCVOID address
)
{
	PR_STRING arpa_string, string = NULL;
	PDNS_RECORD dns_records = NULL;
	ULONG arpa_hash;
	DNS_STATUS status;

	arpa_string = netaddr_formatarpa (af, address);
	arpa_hash = r_str_gethash2 (&arpa_string->sr, TRUE);

	if (netaddr_getcachetable (g_cache_resolution, arpa_hash, &lock_cache_resolution, &string))
	{
		r_obj_dereference (arpa_string);

		return string;
	}

	status = DnsQuery_W (arpa_string->buffer, DNS_TYPE_PTR, DNS_QUERY_BYPASS_CACHE | DNS_QUERY_NO_HOSTS_FILE | DNS_QUERY_NO_MULTICAST, NULL, &dns_records, NULL);

	if (status == ERROR_SUCCESS)
	{
		if (dns_records)
		{
			for (PDNS_RECORD dns_record = dns_records; dns_record; dns_record = dns_record->pNext)
			{
				if (dns_record->wType == DNS_TYPE_PTR)
				{
					string = r_obj_createstring (dns_record->Data.PTR.pNameHost);
					break;
				}
			}

			DnsFree (dns_records, DnsFreeRecordList);
		}
	}

	// a name and the answer that there is none are cached, a failed lookup asks again next time
	if (netaddr_getptranswer (status, string != NULL) != NETADDR_PTR_FAILED)
		netaddr_addcachetable (g_cache_resolution, arpa_hash, &lock_cache_resolution, r_obj_referencesafe (string));

	r_obj_dereference (arpa_string);

	return string;
}

PR_STRING netaddr_resolveaddress_interlocked (
	_In_ volatile PVOID_PTR string,
	_In_ ADDRESS_FAMILY af,
	_In_ LPCVOID address,
	_In_ BOOLEAN is_resolutionenabled
)
{
	PR_STRING current_string, new_string;

	current_string = (PR_STRING)_InterlockedCompareExchangePointer (string, NULL, NULL);

	if (current_string)
		return current_string;

	if (is_resolutionenabled)
	{
		new_string = netaddr_resolveaddress (af, address);

		if (!new_string)
			new_string = r_obj_referenceemptystring ();
	}
	else
	{
		new_string = r_obj_referenceemptystring ();
	}

	current_string = (PR_STRING)_InterlockedCompareExchangePointer (string, new_string, NULL);

	if (!current_string)
	{
		current_string = new_string;
	}
	else
	{
		r_obj_dereference (new_string);
	}

	return current_string;
}
