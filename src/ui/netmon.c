// Copyright (c) 2027 Bolle - https://github.com/Bolle1987
// simplewall: Copyright (c) 2019-2026 Henry++

#include "lib/routine.h"
#include "ui/netmon.h"
#include "res/resource.h"
#include "app/messages.h"
#include "core/config_keys.h"
#include "core/model.h"
#include "core/netaddr.h"
#include "core/rules_xml.h"
#include "core/rulesfile.h"
#include "core/state.h"
#include "ui/listview.h"
#include "ui/workitems.h"

static VOID netmon_update_stats_values (
	_Inout_ PITEM_NETWORK ptr_network,
	_In_ ULONG64 bytes_in,
	_In_ ULONG64 bytes_out
)
{
	ULONG64 bytes_delta, current_tick, elapsed;

	current_tick = r_sys_gettickcount64 ();

	if (!ptr_network->is_stats_initialized)
	{
		ptr_network->last_bytes_in = bytes_in;
		ptr_network->last_bytes_out = bytes_out;
		ptr_network->last_stats_tick = current_tick;
		ptr_network->is_stats_initialized = TRUE;

		return;
	}

	elapsed = current_tick - ptr_network->last_stats_tick;

	if (!elapsed)
		return;

	bytes_delta = bytes_in >= ptr_network->last_bytes_in ? bytes_in - ptr_network->last_bytes_in : 0;

	_InterlockedExchange64 (&ptr_network->download_speed, (bytes_delta * 1000) / elapsed);

	bytes_delta = bytes_out >= ptr_network->last_bytes_out ? bytes_out - ptr_network->last_bytes_out : 0;

	_InterlockedExchange64 (&ptr_network->upload_speed, (bytes_delta * 1000) / elapsed);

	ptr_network->last_bytes_in = bytes_in;
	ptr_network->last_bytes_out = bytes_out;
	ptr_network->last_stats_tick = current_tick;
}

static VOID netmon_update_tcp4_stats (
	_Inout_ PITEM_NETWORK ptr_network,
	_In_ PMIB_TCPROW_OWNER_MODULE row
)
{
	TCP_ESTATS_DATA_ROD_v0 data_rod = {0};
	TCP_ESTATS_DATA_RW_v0 data_rw = {0};
	MIB_TCPROW tcp_row = {0};
	ULONG status;

	tcp_row.dwState = row->dwState;
	tcp_row.dwLocalAddr = row->dwLocalAddr;
	tcp_row.dwLocalPort = row->dwLocalPort;
	tcp_row.dwRemoteAddr = row->dwRemoteAddr;
	tcp_row.dwRemotePort = row->dwRemotePort;

	if (!ptr_network->is_stats_enabled)
	{
		data_rw.EnableCollection = TRUE;

		status = SetPerTcpConnectionEStats (&tcp_row, TcpConnectionEstatsData, (PUCHAR)&data_rw, 0, sizeof (TCP_ESTATS_DATA_RW_v0), 0);

		if (status != NO_ERROR)
			return;

		ptr_network->is_stats_enabled = TRUE;
	}

	status = GetPerTcpConnectionEStats (&tcp_row, TcpConnectionEstatsData, (PUCHAR)&data_rw, 0, sizeof (data_rw), NULL, 0, 0, (PUCHAR)&data_rod, 0, sizeof (TCP_ESTATS_DATA_ROD_v0));

	if (status == NO_ERROR && data_rw.EnableCollection)
		netmon_update_stats_values (ptr_network, data_rod.DataBytesIn, data_rod.DataBytesOut);
}

static VOID netmon_update_tcp6_stats (
	_Inout_ PITEM_NETWORK ptr_network,
	_In_ PMIB_TCP6ROW_OWNER_MODULE row
)
{
	TCP_ESTATS_DATA_ROD_v0 data_rod = {0};
	TCP_ESTATS_DATA_RW_v0 data_rw = {0};
	MIB_TCP6ROW tcp_row = {0};
	ULONG status;

	RtlCopyMemory (&tcp_row.LocalAddr, row->ucLocalAddr, sizeof (IN6_ADDR));
	tcp_row.dwLocalScopeId = row->dwLocalScopeId;
	tcp_row.dwLocalPort = row->dwLocalPort;
	RtlCopyMemory (&tcp_row.RemoteAddr, row->ucRemoteAddr, sizeof (IN6_ADDR));
	tcp_row.dwRemoteScopeId = row->dwRemoteScopeId;
	tcp_row.dwRemotePort = row->dwRemotePort;
	tcp_row.State = row->dwState;

	if (!ptr_network->is_stats_enabled)
	{
		data_rw.EnableCollection = TRUE;

		status = SetPerTcp6ConnectionEStats (&tcp_row, TcpConnectionEstatsData, (PUCHAR)&data_rw, 0, sizeof (TCP_ESTATS_DATA_RW_v0), 0);

		if (status != NO_ERROR)
			return;

		ptr_network->is_stats_enabled = TRUE;
	}

	status = GetPerTcp6ConnectionEStats (&tcp_row, TcpConnectionEstatsData, (PUCHAR)&data_rw, 0, sizeof (TCP_ESTATS_DATA_RW_v0), NULL, 0, 0, (PUCHAR)&data_rod, 0, sizeof (TCP_ESTATS_DATA_ROD_v0));

	if (status == NO_ERROR && data_rw.EnableCollection)
		netmon_update_stats_values (ptr_network, data_rod.DataBytesIn, data_rod.DataBytesOut);
}

_Ret_maybenull_
PITEM_NETWORK_CONTEXT netmon_getcontext ()
{
	static R_INITONCE init_once = PR_INITONCE_INIT;
	static PITEM_NETWORK_CONTEXT network_context = NULL;

	if (r_initonce_begin (&init_once))
	{
		network_context = (PITEM_NETWORK_CONTEXT)r_mem_allocate (sizeof (ITEM_NETWORK_CONTEXT));

		network_context->network_ptr = r_obj_createhashtablepointer (0x100);
		network_context->checker_ptr = r_obj_createhashtablepointer (0x100);

		r_initonce_end (&init_once);
	}

	return network_context;
}

// the monitor switched at run time (netmon_setenabled); read by its thread each pass
static volatile LONG s_network_is_enabled = TRUE;

VOID netmon_initialize (
	_In_ HWND hwnd
)
{
	PITEM_NETWORK_CONTEXT network_context;
	R_ENVIRONMENT environment;
	NTSTATUS status;

	if (!r_config_getboolean (CFG_NETWORK_MONITOR_ENABLED, TRUE, NULL))
		return;

	_InterlockedExchange (&s_network_is_enabled, TRUE);

	network_context = netmon_getcontext ();

	if (!network_context)
		return;

	network_context->hwnd = hwnd;

	r_queuedlock_acquireexclusive (&network_context->lock_network);
	r_obj_clearhashtable (network_context->network_ptr);
	r_queuedlock_releaseexclusive (&network_context->lock_network);

	r_queuedlock_acquireexclusive (&network_context->lock_checker);
	r_obj_clearhashtable (network_context->checker_ptr);
	r_queuedlock_releaseexclusive (&network_context->lock_checker);

	if (!network_context->stop_event)
	{
		status = NtCreateEvent (&network_context->stop_event, EVENT_ALL_ACCESS, NULL, NotificationEvent, FALSE);

		if (!NT_SUCCESS (status))
		{
			r_log (LOG_LEVEL_WARNING, NULL, L"NtCreateEvent", status, NULL);

			network_context->stop_event = NULL;
		}
	}
	else
	{
		NtResetEvent (network_context->stop_event, NULL);
	}

	// auto-reset, one wake per signal
	if (!network_context->wake_event)
	{
		status = NtCreateEvent (&network_context->wake_event, EVENT_ALL_ACCESS, NULL, SynchronizationEvent, FALSE);

		if (!NT_SUCCESS (status))
		{
			r_log (LOG_LEVEL_WARNING, NULL, L"NtCreateEvent", status, NULL);

			network_context->wake_event = NULL;
		}
	}

	r_sys_setenvironment (&environment, THREAD_PRIORITY_ABOVE_NORMAL, IoPriorityNormal, MEMORY_PRIORITY_NORMAL);

	if (NT_SUCCESS (r_sys_createthread (&network_context->hthread, NtCurrentProcess (), &netmon_threadproc, network_context, &environment, L"NetworkMonitor")))
		NtResumeThread (network_context->hthread, NULL);
}

VOID netmon_clearcache (
	VOID
)
{
	PITEM_NETWORK_CONTEXT network_context;

	network_context = netmon_getcontext ();

	if (!network_context)
		return;

	r_queuedlock_acquireexclusive (&network_context->lock_network);
	r_obj_clearhashtable (network_context->network_ptr);
	r_queuedlock_releaseexclusive (&network_context->lock_network);

	r_queuedlock_acquireexclusive (&network_context->lock_checker);
	r_obj_clearhashtable (network_context->checker_ptr);
	r_queuedlock_releaseexclusive (&network_context->lock_checker);
}

VOID netmon_stop (
	VOID
)
{
	PITEM_NETWORK_CONTEXT network_context;
	ULONG64 deadline_tick;
	MSG msg;

	network_context = netmon_getcontext ();

	if (!network_context || !network_context->hthread)
		return;

	if (network_context->stop_event)
		NtSetEvent (network_context->stop_event, NULL);

	// the thread may be in a SendMessage to this thread meanwhile (WM_NETMON_PRUNE, the list), so
	// the messages sent here are handled while it waits; posted ones stay queued
	deadline_tick = r_sys_gettickcount64 () + NETWORK_STOP_TIMEOUT_MSEC;

	while (MsgWaitForMultipleObjects (1, &network_context->hthread, FALSE, NETWORK_STOP_POLL_MSEC, QS_SENDMESSAGE) != WAIT_OBJECT_0)
	{
		if (r_sys_gettickcount64 () >= deadline_tick)
			break;

		PeekMessageW (&msg, NULL, 0, 0, PM_NOREMOVE | PM_QS_SENDMESSAGE);
	}

	NtClose (network_context->hthread);
	network_context->hthread = NULL;
}

// switched off, the thread empties the table and the list on its next pass and idles; it is not
// stopped, as stopping waits for it while it may wait for the ui thread (the list). Ui thread only.
VOID netmon_setenabled (
	_In_ HWND hwnd,
	_In_ BOOLEAN is_enabled
)
{
	PITEM_NETWORK_CONTEXT network_context;

	_InterlockedExchange (&s_network_is_enabled, is_enabled);

	network_context = netmon_getcontext ();

	if (is_enabled && network_context && !network_context->hthread)
	{
		netmon_initialize (hwnd);

		return;
	}

	netmon_wake ();
}

VOID netmon_wake (
	VOID
)
{
	PITEM_NETWORK_CONTEXT network_context;

	network_context = netmon_getcontext ();

	if (!network_context || !network_context->wake_event)
		return;

	NtSetEvent (network_context->wake_event, NULL);
}

VOID netmon_uninitialize (
	_In_ PITEM_NETWORK_CONTEXT context
)
{
	r_queuedlock_acquireexclusive (&context->lock_network);
	r_obj_clearhashtable (context->network_ptr);
	r_queuedlock_releaseexclusive (&context->lock_network);

	r_queuedlock_acquireexclusive (&context->lock_checker);
	r_obj_clearhashtable (context->checker_ptr);
	r_queuedlock_releaseexclusive (&context->lock_checker);
}

// reads one socket table into the shared buffer and grows it as needed; a table that grows
// between the size query and the read is read again, otherwise all its connections would count
// as closed for one pass
static ULONG netmon_readtable (
	_Inout_ PVOID_PTR buffer,
	_Inout_ PULONG allocated_size,
	_In_ ULONG af,
	_In_ BOOLEAN is_tcp
)
{
	ULONG required_size = 0;
	ULONG status = ERROR_NOT_FOUND;

	if (is_tcp)
	{
		GetExtendedTcpTable (NULL, &required_size, FALSE, af, TCP_TABLE_OWNER_MODULE_ALL, 0);
	}
	else
	{
		GetExtendedUdpTable (NULL, &required_size, FALSE, af, UDP_TABLE_OWNER_MODULE, 0);
	}

	for (ULONG attempt = 0; attempt < 4 && required_size; attempt++)
	{
		// some slack for sockets opened between the calls
		required_size += 0x400;

		if (*allocated_size < required_size)
		{
			*buffer = r_mem_reallocate (*buffer, required_size);
			*allocated_size = required_size;
		}

		required_size = *allocated_size;

		if (is_tcp)
		{
			status = GetExtendedTcpTable (*buffer, &required_size, FALSE, af, TCP_TABLE_OWNER_MODULE_ALL, 0);
		}
		else
		{
			status = GetExtendedUdpTable (*buffer, &required_size, FALSE, af, UDP_TABLE_OWNER_MODULE, 0);
		}

		if (status != ERROR_INSUFFICIENT_BUFFER)
			break;
	}

	return status;
}

VOID netmon_generatetable (
	_Inout_ PITEM_NETWORK_CONTEXT network_context
)
{
	PMIB_TCP6TABLE_OWNER_MODULE tcp6_table;
	PMIB_UDP6TABLE_OWNER_MODULE udp6_table;
	PMIB_TCPTABLE_OWNER_MODULE tcp4_table;
	PMIB_UDPTABLE_OWNER_MODULE udp4_table;
	PITEM_NETWORK ptr_network;
	IN_ADDR local_addr, remote_addr;
	PVOID buffer = NULL;
	ULONG allocated_size = 0, network_hash;
	ULONG status;

	r_queuedlock_acquireexclusive (&network_context->lock_checker);
	r_obj_clearhashtable (network_context->checker_ptr);
	r_queuedlock_releaseexclusive (&network_context->lock_checker);

	status = netmon_readtable (&buffer, &allocated_size, AF_INET, TRUE);

	if (status == NO_ERROR)
	{
		tcp4_table = (PMIB_TCPTABLE_OWNER_MODULE)buffer;

		for (ULONG i = 0; i < tcp4_table->dwNumEntries; i++)
		{
			RtlZeroMemory (&remote_addr, sizeof (IN_ADDR));
			RtlZeroMemory (&local_addr, sizeof (IN_ADDR));

			remote_addr.S_un.S_addr = tcp4_table->table[i].dwRemoteAddr;
			local_addr.S_un.S_addr = tcp4_table->table[i].dwLocalAddr;

			network_hash = netmon_gethash (
				AF_INET,
				tcp4_table->table[i].dwOwningPid,
				&remote_addr,
				tcp4_table->table[i].dwRemotePort,
				&local_addr,
				tcp4_table->table[i].dwLocalPort,
				IPPROTO_TCP,
				tcp4_table->table[i].dwState
			);

			ptr_network = netmon_getitem (network_hash);

			if (ptr_network)
			{
				netmon_update_tcp4_stats (ptr_network, &tcp4_table->table[i]);

				r_queuedlock_acquireexclusive (&network_context->lock_checker);
				r_obj_addhashtablepointer (network_context->checker_ptr, network_hash, NULL);
				r_queuedlock_releaseexclusive (&network_context->lock_checker);

				r_obj_dereference (ptr_network);

				continue;
			}

			ptr_network = (PITEM_NETWORK)r_obj_allocate (sizeof (ITEM_NETWORK), &rulesfile_dereferencenetwork);

			if (!netmon_getpath (ptr_network, tcp4_table->table[i].dwOwningPid, tcp4_table->table[i].OwningModuleInfo))
			{
				r_obj_dereference (ptr_network);
				continue;
			}

			ptr_network->af = AF_INET;
			ptr_network->protocol = IPPROTO_TCP;
			ptr_network->protocol_str = r_obj_createstring (rules_xml_getprotoname (ptr_network->protocol, ptr_network->af, L"<unknown protocol>"));

			ptr_network->remote_addr.S_un.S_addr = tcp4_table->table[i].dwRemoteAddr;
			ptr_network->remote_port = r_byteswap_ushort ((USHORT)tcp4_table->table[i].dwRemotePort);
			ptr_network->local_addr.S_un.S_addr = tcp4_table->table[i].dwLocalAddr;
			ptr_network->local_port = r_byteswap_ushort ((USHORT)tcp4_table->table[i].dwLocalPort);

			ptr_network->state = tcp4_table->table[i].dwState;

			netmon_update_tcp4_stats (ptr_network, &tcp4_table->table[i]);

			if (tcp4_table->table[i].dwState == MIB_TCP_STATE_ESTAB)
			{
				if (netmon_isvalidconnection (ptr_network->af, &ptr_network->remote_addr) || netmon_isvalidconnection (ptr_network->af, &ptr_network->local_addr))
					ptr_network->is_connection = TRUE;
			}

			r_queuedlock_acquireexclusive (&network_context->lock_network);
			r_obj_addhashtablepointer (network_context->network_ptr, network_hash, r_obj_reference (ptr_network));
			r_queuedlock_releaseexclusive (&network_context->lock_network);

			r_queuedlock_acquireexclusive (&network_context->lock_checker);
			r_obj_addhashtablepointer (network_context->checker_ptr, network_hash, r_obj_reference (ptr_network->path));
			r_queuedlock_releaseexclusive (&network_context->lock_checker);

			r_obj_dereference (ptr_network);
		}
	}

	status = netmon_readtable (&buffer, &allocated_size, AF_INET6, TRUE);

	if (status == NO_ERROR)
	{
		tcp6_table = (PMIB_TCP6TABLE_OWNER_MODULE)buffer;

		for (ULONG i = 0; i < tcp6_table->dwNumEntries; i++)
		{
			network_hash = netmon_gethash (
				AF_INET6,
				tcp6_table->table[i].dwOwningPid,
				tcp6_table->table[i].ucRemoteAddr,
				tcp6_table->table[i].dwRemotePort,
				tcp6_table->table[i].ucLocalAddr,
				tcp6_table->table[i].dwLocalPort,
				IPPROTO_TCP,
				tcp6_table->table[i].dwState
			);

			ptr_network = netmon_getitem (network_hash);

			if (ptr_network)
			{
				netmon_update_tcp6_stats (ptr_network, &tcp6_table->table[i]);

				r_queuedlock_acquireexclusive (&network_context->lock_checker);
				r_obj_addhashtablepointer (network_context->checker_ptr, network_hash, NULL);
				r_queuedlock_releaseexclusive (&network_context->lock_checker);

				r_obj_dereference (ptr_network);

				continue;
			}

			ptr_network = (PITEM_NETWORK)r_obj_allocate (sizeof (ITEM_NETWORK), &rulesfile_dereferencenetwork);

			if (!netmon_getpath (ptr_network, tcp6_table->table[i].dwOwningPid, tcp6_table->table[i].OwningModuleInfo))
			{
				r_obj_dereference (ptr_network);
				continue;
			}

			ptr_network->af = AF_INET6;
			ptr_network->protocol = IPPROTO_TCP;
			ptr_network->protocol_str = r_obj_createstring (rules_xml_getprotoname (ptr_network->protocol, ptr_network->af, L"<unknown protocol>"));

			RtlCopyMemory (ptr_network->remote_addr6.u.Byte, tcp6_table->table[i].ucRemoteAddr, FWP_V6_ADDR_SIZE);
			ptr_network->remote_port = r_byteswap_ushort ((USHORT)tcp6_table->table[i].dwRemotePort);
			RtlCopyMemory (ptr_network->local_addr6.u.Byte, tcp6_table->table[i].ucLocalAddr, FWP_V6_ADDR_SIZE);
			ptr_network->local_port = r_byteswap_ushort ((USHORT)tcp6_table->table[i].dwLocalPort);

			ptr_network->state = tcp6_table->table[i].dwState;

			netmon_update_tcp6_stats (ptr_network, &tcp6_table->table[i]);

			if (tcp6_table->table[i].dwState == MIB_TCP_STATE_ESTAB)
			{
				if (netmon_isvalidconnection (ptr_network->af, &ptr_network->remote_addr6) || netmon_isvalidconnection (ptr_network->af, &ptr_network->local_addr6))
					ptr_network->is_connection = TRUE;
			}

			r_queuedlock_acquireexclusive (&network_context->lock_network);
			r_obj_addhashtablepointer (network_context->network_ptr, network_hash, r_obj_reference (ptr_network));
			r_queuedlock_releaseexclusive (&network_context->lock_network);

			r_queuedlock_acquireexclusive (&network_context->lock_checker);
			r_obj_addhashtablepointer (network_context->checker_ptr, network_hash, r_obj_reference (ptr_network->path));
			r_queuedlock_releaseexclusive (&network_context->lock_checker);

			r_obj_dereference (ptr_network);
		}
	}

	status = netmon_readtable (&buffer, &allocated_size, AF_INET, FALSE);

	if (status == NO_ERROR)
	{
		udp4_table = (PMIB_UDPTABLE_OWNER_MODULE)buffer;

		for (ULONG i = 0; i < udp4_table->dwNumEntries; i++)
		{
			RtlZeroMemory (&local_addr, sizeof (IN_ADDR));

			local_addr.S_un.S_addr = udp4_table->table[i].dwLocalAddr;

			network_hash = netmon_gethash (AF_INET, udp4_table->table[i].dwOwningPid, NULL, 0, &local_addr, udp4_table->table[i].dwLocalPort, IPPROTO_UDP, 0);

			if (netmon_isitemfound (network_hash))
			{
				r_queuedlock_acquireexclusive (&network_context->lock_checker);
				r_obj_addhashtablepointer (network_context->checker_ptr, network_hash, NULL);
				r_queuedlock_releaseexclusive (&network_context->lock_checker);

				continue;
			}

			ptr_network = (PITEM_NETWORK)r_obj_allocate (sizeof (ITEM_NETWORK), &rulesfile_dereferencenetwork);

			if (!netmon_getpath (ptr_network, udp4_table->table[i].dwOwningPid, udp4_table->table[i].OwningModuleInfo))
			{
				r_obj_dereference (ptr_network);
				continue;
			}

			ptr_network->af = AF_INET;
			ptr_network->protocol = IPPROTO_UDP;
			ptr_network->protocol_str = r_obj_createstring (rules_xml_getprotoname (ptr_network->protocol, ptr_network->af, L"<unknown protocol>"));

			ptr_network->local_addr.S_un.S_addr = udp4_table->table[i].dwLocalAddr;
			ptr_network->local_port = r_byteswap_ushort ((USHORT)udp4_table->table[i].dwLocalPort);

			if (netmon_isvalidconnection (ptr_network->af, &ptr_network->local_addr))
				ptr_network->is_connection = TRUE;

			r_queuedlock_acquireexclusive (&network_context->lock_network);
			r_obj_addhashtablepointer (network_context->network_ptr, network_hash, r_obj_reference (ptr_network));
			r_queuedlock_releaseexclusive (&network_context->lock_network);

			r_queuedlock_acquireexclusive (&network_context->lock_checker);
			r_obj_addhashtablepointer (network_context->checker_ptr, network_hash, r_obj_reference (ptr_network->path));
			r_queuedlock_releaseexclusive (&network_context->lock_checker);

			r_obj_dereference (ptr_network);
		}
	}

	status = netmon_readtable (&buffer, &allocated_size, AF_INET6, FALSE);

	if (status == NO_ERROR)
	{
		udp6_table = (PMIB_UDP6TABLE_OWNER_MODULE)buffer;

		for (ULONG i = 0; i < udp6_table->dwNumEntries; i++)
		{
			network_hash = netmon_gethash (AF_INET6, udp6_table->table[i].dwOwningPid, NULL, 0, udp6_table->table[i].ucLocalAddr, udp6_table->table[i].dwLocalPort, IPPROTO_UDP, 0);

			if (netmon_isitemfound (network_hash))
			{
				r_queuedlock_acquireexclusive (&network_context->lock_checker);
				r_obj_addhashtablepointer (network_context->checker_ptr, network_hash, NULL);
				r_queuedlock_releaseexclusive (&network_context->lock_checker);

				continue;
			}

			ptr_network = (PITEM_NETWORK)r_obj_allocate (sizeof (ITEM_NETWORK), &rulesfile_dereferencenetwork);

			if (!netmon_getpath (ptr_network, udp6_table->table[i].dwOwningPid, udp6_table->table[i].OwningModuleInfo))
			{
				r_obj_dereference (ptr_network);
				continue;
			}

			ptr_network->af = AF_INET6;
			ptr_network->protocol = IPPROTO_UDP;
			ptr_network->protocol_str = r_obj_createstring (rules_xml_getprotoname (ptr_network->protocol, ptr_network->af, L"<unknown protocol>"));

			RtlCopyMemory (ptr_network->local_addr6.u.Byte, udp6_table->table[i].ucLocalAddr, FWP_V6_ADDR_SIZE);
			ptr_network->local_port = r_byteswap_ushort ((USHORT)udp6_table->table[i].dwLocalPort);

			if (netmon_isvalidconnection (ptr_network->af, &ptr_network->local_addr6))
				ptr_network->is_connection = TRUE;

			r_queuedlock_acquireexclusive (&network_context->lock_network);
			r_obj_addhashtablepointer (network_context->network_ptr, network_hash, r_obj_reference (ptr_network));
			r_queuedlock_releaseexclusive (&network_context->lock_network);

			r_queuedlock_acquireexclusive (&network_context->lock_checker);
			r_obj_addhashtablepointer (network_context->checker_ptr, network_hash, r_obj_reference (ptr_network->path));
			r_queuedlock_releaseexclusive (&network_context->lock_checker);

			r_obj_dereference (ptr_network);
		}
	}

	if (buffer)
		r_mem_free (buffer);
}

_Ret_maybenull_
PITEM_NETWORK netmon_getitem (
	_In_ ULONG network_hash
)
{
	PITEM_NETWORK_CONTEXT network_context;
	PITEM_NETWORK ptr_network;

	network_context = netmon_getcontext ();

	if (!network_context)
		return NULL;

	r_queuedlock_acquireshared (&network_context->lock_network);
	ptr_network = (PITEM_NETWORK)r_obj_findhashtablepointer (network_context->network_ptr, network_hash);
	r_queuedlock_releaseshared (&network_context->lock_network);

	return ptr_network;
}

_Success_ (return != 0)
ULONG netmon_getappitem (
	_In_ ULONG network_hash
)
{
	PITEM_NETWORK ptr_network;
	ULONG hash_code;

	ptr_network = netmon_getitem (network_hash);

	if (!ptr_network)
		return 0;

	hash_code = ptr_network->app_hash;

	r_obj_dereference (ptr_network);

	return hash_code;
}

ULONG netmon_gethash (
	_In_ ADDRESS_FAMILY af,
	_In_ ULONG pid,
	_In_opt_ LPCVOID remote_addr,
	_In_opt_ ULONG remote_port,
	_In_opt_ LPCVOID local_addr,
	_In_opt_ ULONG local_port,
	_In_ UINT8 proto,
	_In_opt_ ULONG state
)
{
	WCHAR local_address[LEN_IP_MAX] = {0}, remote_address[LEN_IP_MAX] = {0}, network_string[0x100];

	if (remote_addr)
		netaddr_formatip (remote_address, RTL_NUMBER_OF (remote_address), af, remote_addr, FALSE);

	if (local_addr)
		netaddr_formatip (local_address, RTL_NUMBER_OF (local_address), af, local_addr, FALSE);

	r_str_printf (
		network_string,
		RTL_NUMBER_OF (network_string),
		L"%" TEXT (PRIu8) L"_%" TEXT (PR_ULONG) L"_%s_%" TEXT (PR_ULONG) L"_%s_%" TEXT (PR_ULONG) L"_%" TEXT (PRIu8) L"_%" TEXT (PR_ULONG),
		af,
		pid,
		remote_address,
		remote_port,
		local_address,
		local_port,
		proto,
		state
	);

	return r_str_gethash (network_string, TRUE);
}

BOOLEAN netmon_getpath (
	_Inout_ PITEM_NETWORK ptr_network,
	_In_ ULONG pid,
	_In_opt_ PULONG64 modules
)
{
	PTOKEN_APPCONTAINER_INFORMATION app_container = NULL;
	PR_STRING process_name = NULL;
	HANDLE hprocess, htoken;
	NTSTATUS status;

	if (pid == PROC_WAITING_PID)
	{
		ptr_network->app_hash = 0;
		ptr_network->type = DATA_APP_REGULAR;
		ptr_network->path = r_obj_createstring (PROC_WAITING_NAME);

		return TRUE;
	}
	else if (pid == PROC_SYSTEM_PID)
	{
		ptr_network->app_hash = config.ntoskrnl_hash;
		ptr_network->type = DATA_APP_REGULAR;
		ptr_network->path = r_obj_createstring (PROC_SYSTEM_NAME);

		return TRUE;
	}

	if (modules)
	{
		process_name = r_sys_querytaginformation (UlongToHandle (pid), ULongToPtr (*(PULONG)modules));

		if (process_name)
			ptr_network->type = DATA_APP_SERVICE;
	}

	if (!process_name)
	{
		status = r_sys_openprocess (UlongToHandle (pid), PROCESS_QUERY_LIMITED_INFORMATION, &hprocess);

		if (NT_SUCCESS (status))
		{
			ptr_network->type = r_sys_isprocessimmersive (hprocess) ? DATA_APP_UWP : DATA_APP_REGULAR;

			if (ptr_network->type == DATA_APP_UWP)
			{
				status = NtOpenProcessTokenEx (hprocess, TOKEN_QUERY, 0, &htoken);

				if (NT_SUCCESS (status))
				{
					status = r_sys_querytokeninformation (htoken, TokenAppContainerSid, (PVOID_PTR)&app_container);

					if (NT_SUCCESS (status))
					{
						if (app_container->TokenAppContainer && RtlValidSid (app_container->TokenAppContainer))
							r_str_fromsid (app_container->TokenAppContainer, &process_name);

						r_mem_free (app_container);
					}

					NtClose (htoken);
				}
			}

			if (!process_name)
			{
				status = r_sys_queryprocessstring (hprocess, ProcessImageFileNameWin32, &process_name);

				// the Win32 path query fails for WSL processes
				if (status == STATUS_UNSUCCESSFUL)
					status = r_sys_queryprocessstring (hprocess, ProcessImageFileName, &process_name);
			}

			NtClose (hprocess);
		}
	}

	if (process_name)
	{
		ptr_network->app_hash = r_str_gethash2 (&process_name->sr, TRUE);
		ptr_network->path = process_name;

		return TRUE;
	}

	return FALSE;
}

BOOLEAN netmon_isapphaveconnection (
	_In_ ULONG app_hash
)
{
	PITEM_NETWORK_CONTEXT network_context;
	PITEM_NETWORK ptr_network = NULL;
	ULONG_PTR enum_key = 0;

	network_context = netmon_getcontext ();

	if (!network_context)
		return FALSE;

	// called once per painted row of the app/rule listviews (listview_text.c NM_CUSTOMDRAW), so
	// skip the lock and the table scan in the common case of no tracked connections
	if (!r_obj_gethashtablesize (network_context->network_ptr))
		return FALSE;

	r_queuedlock_acquireshared (&network_context->lock_network);

	while (r_obj_enumhashtablepointer (network_context->network_ptr, (PVOID_PTR)&ptr_network, NULL, &enum_key))
	{
		if (ptr_network->app_hash != app_hash)
			continue;

		if (ptr_network->is_connection)
		{
			r_queuedlock_releaseshared (&network_context->lock_network);

			return TRUE;
		}
	}

	r_queuedlock_releaseshared (&network_context->lock_network);

	return FALSE;
}

BOOLEAN netmon_isitemfound (
	_In_ ULONG network_hash
)
{
	PITEM_NETWORK_CONTEXT network_context;
	BOOLEAN is_found;

	network_context = netmon_getcontext ();

	if (!network_context)
		return FALSE;

	r_queuedlock_acquireshared (&network_context->lock_network);
	is_found = (r_obj_findhashtable (network_context->network_ptr, network_hash) != NULL);
	r_queuedlock_releaseshared (&network_context->lock_network);

	return is_found;
}

BOOLEAN netmon_isvalidconnection (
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

			return (!IN4_IS_ADDR_UNSPECIFIED (p4addr) &&
					!IN4_IS_ADDR_LOOPBACK (p4addr) &&
					!IN4_IS_ADDR_LINKLOCAL (p4addr) &&
					!IN4_IS_ADDR_MULTICAST (p4addr) &&
					!IN4_IS_ADDR_MC_ADMINLOCAL (p4addr) &&
					!IN4_IS_ADDR_RFC1918 (p4addr));
		}

		case AF_INET6:
		{
			p6addr = (const PIN6_ADDR)address;

			return (!IN6_IS_ADDR_UNSPECIFIED (p6addr) &&
					!IN6_IS_ADDR_LOOPBACK (p6addr) &&
					!IN6_IS_ADDR_ANYCAST (p6addr) &&
					!IN6_IS_ADDR_LINKLOCAL (p6addr) &&
					!IN6_IS_ADDR_MULTICAST (p6addr) &&
					!IN6_IS_ADDR_SITELOCAL (p6addr));
		}

		default:
		{
			return FALSE;
		}
	}
}

// FALSE for an app that is not in the list
BOOLEAN netmon_isapphidden (
	_In_ ULONG app_hash
)
{
	PITEM_APP ptr_app;
	BOOLEAN is_hidden = FALSE;

	ptr_app = rulesfile_getappitem (app_hash);

	if (ptr_app)
	{
		is_hidden = !!ptr_app->is_networkhidden;

		r_obj_dereference (ptr_app);
	}

	return is_hidden;
}

LONG netmon_getvaluewidth (
	_In_ HDC hdc,
	_In_ INT column_id
)
{
	R_STRINGREF sr;
	WCHAR buffer[0x40];
	LPCWSTR protocols[] = {L"tcp", L"tcp6", L"udp", L"udp6"};
	LPCWSTR name;
	LONG width = 0;

	switch (column_id)
	{
		case LV_COLUMN_NETWORK_LOCALADDRESS:
		case LV_COLUMN_NETWORK_REMOTEADDRESS:
		{
			// ipv4 width: a longer ipv6 address is cut with an ellipsis
			r_obj_initializestringref (&sr, L"255.255.255.255");

			return r_dc_getfontwidth (hdc, &sr, NULL);
		}

		case LV_COLUMN_NETWORK_LOCALPORT:
		case LV_COLUMN_NETWORK_REMOTEPORT:
		{
			// a short service name fits, rare long ones such as "microsoft-ds" are cut
			r_obj_initializestringref (&sr, L"65535 (https)");

			return r_dc_getfontwidth (hdc, &sr, NULL);
		}

		case LV_COLUMN_NETWORK_PROTOCOL:
		{
			for (ULONG_PTR i = 0; i < RTL_NUMBER_OF (protocols); i++)
			{
				r_obj_initializestringref (&sr, (LPWSTR)protocols[i]);

				width = max (width, r_dc_getfontwidth (hdc, &sr, NULL));
			}

			r_obj_initializestringref (&sr, r_locale_getstring (IDS_ANY));

			return max (width, r_dc_getfontwidth (hdc, &sr, NULL));
		}

		case LV_COLUMN_NETWORK_STATE:
		{
			for (ULONG state = MIB_TCP_STATE_CLOSED; state <= MIB_TCP_STATE_DELETE_TCB; state++)
			{
				name = rules_xml_getconnectionstatename (state);

				if (!name)
					continue;

				r_obj_initializestringref (&sr, (LPWSTR)name);

				width = max (width, r_dc_getfontwidth (hdc, &sr, NULL));
			}

			return width;
		}

		case LV_COLUMN_NETWORK_DOWNLOADSPEED:
		case LV_COLUMN_NETWORK_UPLOADSPEED:
		{
			for (ULONG shift = 0; shift <= 40; shift += 10)
			{
				if (FAILED (r_format_bytesize64 (buffer, RTL_NUMBER_OF (buffer), 999ULL << shift)))
					continue;

				r_str_append (buffer, RTL_NUMBER_OF (buffer), L"/s");

				r_obj_initializestringref (&sr, buffer);

				width = max (width, r_dc_getfontwidth (hdc, &sr, NULL));
			}

			return width;
		}
	}

	return 0;
}

static BOOLEAN netmon_islivesortcolumn (
	_In_ HWND hwnd
)
{
	WCHAR section_name[0x80];
	LONG column_id;

	UNREFERENCED_PARAMETER (hwnd);

	r_str_printf (section_name, RTL_NUMBER_OF (section_name), CFG_SECTION_LISTVIEW_FORMAT, IDC_NETWORK);

	column_id = r_config_getlong (CFG_SORT_COLUMN, 0, section_name);

	return (column_id == LV_COLUMN_NETWORK_LOCALHOST || column_id == LV_COLUMN_NETWORK_REMOTEHOST || column_id == LV_COLUMN_NETWORK_DOWNLOADSPEED || column_id == LV_COLUMN_NETWORK_UPLOADSPEED);
}

VOID netmon_printlistviewtable (
	_Inout_ PITEM_NETWORK_CONTEXT network_context
)
{
	PITEM_NETWORK ptr_network = NULL;
	PR_STRING string;
	PR_HASHTABLE pending;
	ULONG_PTR enum_key = 0;
	ULONG network_hash;
	BOOLEAN is_pruned, is_refresh = FALSE;
	BOOLEAN is_hideloopback = r_config_getboolean (CFG_HIDE_LOOPBACK_CONNECTIONS, FALSE, NULL);

	// Keep the rows alive without holding a cache lock across synchronous UI messages.
	pending = r_obj_createhashtablepointer (0x20);

	r_queuedlock_acquireshared (&network_context->lock_network);
	r_queuedlock_acquireshared (&network_context->lock_checker);

	while (r_obj_enumhashtablepointer (network_context->network_ptr, (PVOID_PTR)&ptr_network, &network_hash, &enum_key))
	{
		string = (PR_STRING)r_obj_findhashtablepointer (network_context->checker_ptr, network_hash);

		if (string)
		{
			r_obj_addhashtablepointer (pending, network_hash, r_obj_reference (ptr_network));
			r_obj_dereference (string);
		}
	}

	r_queuedlock_releaseshared (&network_context->lock_checker);
	r_queuedlock_releaseshared (&network_context->lock_network);

	enum_key = 0;

	while (r_obj_enumhashtablepointer (pending, (PVOID_PTR)&ptr_network, &network_hash, &enum_key))
	{
		if (is_hideloopback)
		{
			BOOLEAN is_local;

			if (ptr_network->af == AF_INET)
			{
				is_local = !netmon_isvalidconnection (AF_INET, &ptr_network->local_addr) &&
					!netmon_isvalidconnection (AF_INET, &ptr_network->remote_addr);
			}
			else
			{
				is_local = !netmon_isvalidconnection (AF_INET6, &ptr_network->local_addr6) &&
					!netmon_isvalidconnection (AF_INET6, &ptr_network->remote_addr6);
			}

			if (is_local)
				continue;
		}

		// a connection of an app flagged 'Hide in "Current" tab' gets its row as well, the group
		// callback puts it into the group "Hidden"
		listview_addnetworkitem (network_context->hwnd, network_hash);

		if (ptr_network->path && ptr_network->app_hash)
			workitems_getfileinformation (ptr_network->path, ptr_network->app_hash, ptr_network->type);

		workitems_queueresolver (IDC_NETWORK, network_hash, ptr_network);

		is_refresh = TRUE;
	}

	r_obj_dereference (pending);

	is_pruned = FALSE;

	SendMessageW (network_context->hwnd, WM_NETMON_PRUNE, (WPARAM)&is_pruned, 0);

	if (is_pruned)
		is_refresh = TRUE;

	// a state change replaces the row, the state is part of its hash
	if (is_refresh)
	{
		listview_updateby_id (network_context->hwnd, IDC_NETWORK, PR_UPDATE_NORESIZE);
	}
	else
	{
		r_listview_redraw (network_context->hwnd, IDC_NETWORK);

		// the rows stayed: only a sort by a value that changes between passes (host names, traffic
		// counters) can change their order
		if (netmon_islivesortcolumn (network_context->hwnd))
			listview_sort (network_context->hwnd, IDC_NETWORK, INT_ERROR, FALSE);
	}

	// UI pruning only sees connections with rows. Remove closed entries without rows too,
	// such as hidden loopback connections. Removing the current hashtable entry is safe.
	enum_key = 0;

	r_queuedlock_acquireexclusive (&network_context->lock_network);
	r_queuedlock_acquireshared (&network_context->lock_checker);

	while (r_obj_enumhashtablepointer (network_context->network_ptr, NULL, &network_hash, &enum_key))
	{
		if (!r_obj_findhashtable (network_context->checker_ptr, network_hash))
			r_obj_removehashtableitem (network_context->network_ptr, network_hash);
	}

	r_queuedlock_releaseshared (&network_context->lock_checker);
	r_queuedlock_releaseexclusive (&network_context->lock_network);
}

// The monitor thread waits in SendMessage meanwhile and holds no lock; its table of the open
// connections (checker_ptr) stays as it is.
VOID netmon_onprune (
	_In_ HWND hwnd,
	_Out_ PBOOLEAN is_pruned
)
{
	PITEM_NETWORK_CONTEXT network_context;
	ULONG app_hash, network_hash;
	BOOLEAN is_highlight;

	*is_pruned = FALSE;

	network_context = netmon_getcontext ();

	if (!network_context)
		return;

	is_highlight = r_config_getboolean (CFG_HIGHLIGHT_CONNECTION, TRUE, CFG_SECTION_COLORS);

	for (INT i = r_listview_getitemcount (hwnd, IDC_NETWORK) - 1; i != INT_ERROR; i--)
	{
		network_hash = (ULONG)listview_getitemcontext (hwnd, IDC_NETWORK, i);

		if (r_obj_findhashtable (network_context->checker_ptr, network_hash))
			continue;

		r_listview_deleteitem (hwnd, IDC_NETWORK, i);

		app_hash = netmon_getappitem (network_hash);

		netmon_removeitem (network_hash);

		if (app_hash && is_highlight)
			listview_updateby_param (hwnd, app_hash, PR_SETITEM_REDRAW);

		*is_pruned = TRUE;
	}
}

VOID netmon_removeitem (
	_In_ ULONG network_hash
)
{
	PITEM_NETWORK_CONTEXT network_context;

	network_context = netmon_getcontext ();

	if (!network_context)
		return;

	r_queuedlock_acquireexclusive (&network_context->lock_network);
	r_obj_removehashtableitem (network_context->network_ptr, network_hash);
	r_queuedlock_releaseexclusive (&network_context->lock_network);
}

// No row is added or removed, so the indices the monitor thread works with stay valid. Ui thread.
VOID netmon_regroup (
	_In_ HWND hwnd
)
{
	INT item_count;

	item_count = r_listview_getitemcount (hwnd, IDC_NETWORK);

	for (INT i = 0; i < item_count; i++)
		listview_updateitemby_id (hwnd, IDC_NETWORK, i);

	listview_refreshgroups (hwnd, IDC_NETWORK);
}

// ui thread
BOOLEAN netmon_isinclosedgroup (
	_In_ HWND hwnd,
	_In_ INT item_id
)
{
	if (r_listview_getitemgroup (hwnd, IDC_NETWORK, item_id) != LV_NETWORK_HIDDENAPPS_GROUP_ID)
		return FALSE;

	return (r_wnd_sendmessage (hwnd, IDC_NETWORK, LVM_GETGROUPSTATE, (WPARAM)LV_NETWORK_HIDDENAPPS_GROUP_ID, (LPARAM)LVGS_COLLAPSED) & LVGS_COLLAPSED) != 0;
}

// ui thread
VOID netmon_showhiddengroup (
	_In_ HWND hwnd
)
{
	RECT rect = {0};
	HWND hheader;
	LONG header_height = 0;
	INT item_count;
	INT first_id = INT_ERROR, last_id = INT_ERROR;

	r_listview_setgroup (hwnd, IDC_NETWORK, LV_NETWORK_HIDDENAPPS_GROUP_ID, NULL, 0, LVGS_COLLAPSED);

	// within a group the rows keep the order of their indices
	item_count = r_listview_getitemcount (hwnd, IDC_NETWORK);

	for (INT i = 0; i < item_count; i++)
	{
		if (r_listview_getitemgroup (hwnd, IDC_NETWORK, i) != LV_NETWORK_HIDDENAPPS_GROUP_ID)
			continue;

		if (first_id == INT_ERROR)
			first_id = i;

		last_id = i;
	}

	if (first_id == INT_ERROR)
		return;

	// the last row first, then the first one: as much of the group as fits, from its top
	r_listview_ensurevisible (hwnd, IDC_NETWORK, last_id);
	r_listview_ensurevisible (hwnd, IDC_NETWORK, first_id);

	// the heading above the first row may still be under the column header
	hheader = r_listview_getheader (hwnd, IDC_NETWORK);

	if (hheader && GetWindowRect (hheader, &rect))
		header_height = rect.bottom - rect.top;

	RtlZeroMemory (&rect, sizeof (rect));

	rect.top = LVGGR_HEADER;

	if (r_wnd_sendmessage (hwnd, IDC_NETWORK, LVM_GETGROUPRECT, (WPARAM)LV_NETWORK_HIDDENAPPS_GROUP_ID, (LPARAM)&rect) && rect.top < header_height)
		r_wnd_sendmessage (hwnd, IDC_NETWORK, LVM_SCROLL, 0, (LPARAM)(rect.top - header_height));
}

// a window of this process (main window or one of its dialogs) is in the foreground
static BOOLEAN netmon_isforeground ()
{
	HWND hwnd;
	ULONG process_id = 0;

	hwnd = GetForegroundWindow ();

	if (!hwnd)
		return FALSE;

	GetWindowThreadProcessId (hwnd, &process_id);

	return (process_id == GetCurrentProcessId ());
}

NTSTATUS NTAPI netmon_threadproc (
	_In_ PVOID arglist
)
{
	PITEM_NETWORK_CONTEXT network_context;
	PITEM_TAB_CONTEXT tab_context;
	ULONG64 tab_lastseen = 0; // GetTickCount64 () when the Connections tab was last open
	BOOLEAN is_tabactive;
	BOOLEAN is_tabseen = FALSE; // the Connections tab was open since the window was last shown
	BOOLEAN is_cleared = FALSE; // switched off and emptied (netmon_setenabled)

	network_context = (PITEM_NETWORK_CONTEXT)arglist;

	while (TRUE)
	{
		// Skip the table rebuild and repaint while the window is minimized or in the tray. With another tab
		// active it goes on while bwall classic is in the foreground (own dialogs included), but only if the
		// Connections tab was opened since the window was last shown, because the app tooltip and the
		// context menu read the same table; that lasts NETWORK_BACKGROUND_MSEC after the tab was last open.
		// Closed connections only drop out of the table in netmon_printlistviewtable.
		if (!_InterlockedCompareExchange (&s_network_is_enabled, 0, 0))
		{
			if (!is_cleared)
			{
				r_listview_deleteallitems (network_context->hwnd, IDC_NETWORK);

				netmon_clearcache ();

				is_cleared = TRUE;
			}

			is_tabseen = FALSE;
		}
		else if (!r_wnd_isvisible (network_context->hwnd, TRUE))
		{
			is_cleared = FALSE;
			is_tabseen = FALSE;
		}
		else
		{
			is_cleared = FALSE;

			tab_context = listview_getcontext (network_context->hwnd, INT_ERROR);

			is_tabactive = (tab_context && tab_context->listview_id == IDC_NETWORK);

			if (is_tabactive)
			{
				is_tabseen = TRUE;
				tab_lastseen = GetTickCount64 ();
			}
			else if (is_tabseen && (GetTickCount64 () - tab_lastseen) >= NETWORK_BACKGROUND_MSEC)
			{
				is_tabseen = FALSE;
			}

			if (is_tabactive || (is_tabseen && netmon_isforeground ()))
			{
				netmon_generatetable (network_context);
				netmon_printlistviewtable (network_context);
			}
		}

		if (network_context->stop_event && network_context->wake_event)
		{
			HANDLE events[] = {network_context->stop_event, network_context->wake_event};

			// the wake event (index 1) only cuts the interval short, the stop event ends the loop
			if (WaitForMultipleObjects (RTL_NUMBER_OF (events), events, FALSE, 2000) == WAIT_OBJECT_0)
				break;
		}
		else if (network_context->stop_event)
		{
			if (r_sys_waitforsingleobject (network_context->stop_event, 2000) == STATUS_WAIT_0)
				break;
		}
		else
		{
			r_sys_waitforsingleobject (NtCurrentThread (), 2000);
		}
	}

	netmon_uninitialize (network_context);

	return STATUS_SUCCESS;
}

// only an answer if the process hosts exactly one service; a shared svchost.exe has several
_Ret_maybenull_
static PR_STRING netmon_getservicebypid (
	_In_ ULONG pid
)
{
	LPENUM_SERVICE_STATUS_PROCESS services;
	PR_STRING service_name = NULL;
	PVOID buffer;
	SC_HANDLE hsvcmgr;
	ULONG buffer_size, return_length = 0, services_returned = 0;
	ULONG service_type = SERVICE_WIN32 | SERVICE_USER_SERVICE | SERVICE_USERSERVICE_INSTANCE;
	ULONG found_count = 0;
	BOOL is_success;

	hsvcmgr = OpenSCManagerW (NULL, NULL, SC_MANAGER_CONNECT | SC_MANAGER_ENUMERATE_SERVICE);

	if (!hsvcmgr)
		return NULL;

	buffer_size = PR_SIZE_BUFFER;
	buffer = r_mem_allocate (buffer_size);

	is_success = EnumServicesStatusExW (hsvcmgr, SC_ENUM_PROCESS_INFO, service_type, SERVICE_ACTIVE, (PBYTE)buffer, buffer_size, &return_length, &services_returned, NULL, NULL);

	if (!is_success && NtLastError () == ERROR_MORE_DATA)
	{
		buffer_size += return_length;
		buffer = r_mem_reallocate (buffer, buffer_size);

		is_success = EnumServicesStatusExW (hsvcmgr, SC_ENUM_PROCESS_INFO, service_type, SERVICE_ACTIVE, (PBYTE)buffer, buffer_size, &return_length, &services_returned, NULL, NULL);
	}

	if (is_success)
	{
		services = (LPENUM_SERVICE_STATUS_PROCESS)buffer;

		for (ULONG i = 0; i < services_returned; i++)
		{
			if (services[i].ServiceStatusProcess.dwProcessId != pid)
				continue;

			found_count += 1;

			if (found_count > 1)
				break;

			service_name = r_obj_createstring (services[i].lpServiceName);
		}

		if (found_count != 1)
			r_obj_clearreference ((PVOID_PTR)&service_name);
	}

	r_mem_free (buffer);

	CloseServiceHandle (hsvcmgr);

	return service_name;
}

// One socket owner on the looked-up port. The service tag in its module info names the service
// that opened the socket even inside a shared svchost.exe; without a tag only the process is
// left. FALSE once the port turns out to belong to more than one service (or to something that
// cannot be told apart), which ends the search without an answer.
static BOOLEAN netmon_addserviceowner (
	_Inout_ PR_STRING *service_name,
	_In_ ULONG pid,
	_In_ ULONG tag
)
{
	PR_STRING owner_name = NULL;
	BOOLEAN is_same;

	if (pid == PROC_WAITING_PID || pid == PROC_SYSTEM_PID)
		return FALSE;

	if (tag)
		owner_name = r_sys_querytaginformation (UlongToHandle (pid), ULongToPtr (tag));

	if (!owner_name)
		owner_name = netmon_getservicebypid (pid);

	if (!owner_name)
		return FALSE;

	if (!*service_name)
	{
		*service_name = owner_name;

		return TRUE;
	}

	is_same = r_str_isequal (&(*service_name)->sr, &owner_name->sr, TRUE);

	r_obj_dereference (owner_name);

	return is_same;
}

// Which Windows service a connection of svchost.exe belongs to. A WFP net event only carries
// the image path, which is the same svchost.exe for every service, so the socket tables are
// asked who owns the local port instead. This works for whatever still has its socket open
// when the event is processed, above all a listening service refusing an inbound connection
// (remote desktop on 3389). NULL when nobody or more than one service owns it.
_Ret_maybenull_
PR_STRING netmon_getservicebyport (
	_In_ UINT8 protocol,
	_In_ UINT16 local_port
)
{
	static const ADDRESS_FAMILY families[] = {AF_INET, AF_INET6};

	PMIB_TCP6TABLE_OWNER_MODULE tcp6_table;
	PMIB_UDP6TABLE_OWNER_MODULE udp6_table;
	PMIB_TCPTABLE_OWNER_MODULE tcp4_table;
	PMIB_UDPTABLE_OWNER_MODULE udp4_table;
	PR_STRING service_name = NULL;
	PVOID buffer;
	ULONG required_size, status;
	BOOLEAN is_valid = TRUE;

	if (!local_port || (protocol != IPPROTO_TCP && protocol != IPPROTO_UDP))
		return NULL;

	// both families: a dual-mode socket shows up in the ipv6 table only
	for (ULONG_PTR f = 0; f < RTL_NUMBER_OF (families) && is_valid; f++)
	{
		required_size = 0;

		if (protocol == IPPROTO_TCP)
		{
			GetExtendedTcpTable (NULL, &required_size, FALSE, families[f], TCP_TABLE_OWNER_MODULE_ALL, 0);
		}
		else
		{
			GetExtendedUdpTable (NULL, &required_size, FALSE, families[f], UDP_TABLE_OWNER_MODULE, 0);
		}

		if (!required_size)
			continue;

		// some slack for sockets opened between the two calls
		required_size += 0x400;

		buffer = r_mem_allocate (required_size);

		if (protocol == IPPROTO_TCP)
		{
			status = GetExtendedTcpTable (buffer, &required_size, FALSE, families[f], TCP_TABLE_OWNER_MODULE_ALL, 0);
		}
		else
		{
			status = GetExtendedUdpTable (buffer, &required_size, FALSE, families[f], UDP_TABLE_OWNER_MODULE, 0);
		}

		if (status == NO_ERROR)
		{
			// the tables keep the port in network byte order
			if (protocol == IPPROTO_TCP && families[f] == AF_INET)
			{
				tcp4_table = (PMIB_TCPTABLE_OWNER_MODULE)buffer;

				for (ULONG i = 0; i < tcp4_table->dwNumEntries && is_valid; i++)
				{
					if (r_byteswap_ushort ((USHORT)tcp4_table->table[i].dwLocalPort) == local_port)
						is_valid = netmon_addserviceowner (&service_name, tcp4_table->table[i].dwOwningPid, *(PULONG)tcp4_table->table[i].OwningModuleInfo);
				}
			}
			else if (protocol == IPPROTO_TCP)
			{
				tcp6_table = (PMIB_TCP6TABLE_OWNER_MODULE)buffer;

				for (ULONG i = 0; i < tcp6_table->dwNumEntries && is_valid; i++)
				{
					if (r_byteswap_ushort ((USHORT)tcp6_table->table[i].dwLocalPort) == local_port)
						is_valid = netmon_addserviceowner (&service_name, tcp6_table->table[i].dwOwningPid, *(PULONG)tcp6_table->table[i].OwningModuleInfo);
				}
			}
			else if (families[f] == AF_INET)
			{
				udp4_table = (PMIB_UDPTABLE_OWNER_MODULE)buffer;

				for (ULONG i = 0; i < udp4_table->dwNumEntries && is_valid; i++)
				{
					if (r_byteswap_ushort ((USHORT)udp4_table->table[i].dwLocalPort) == local_port)
						is_valid = netmon_addserviceowner (&service_name, udp4_table->table[i].dwOwningPid, *(PULONG)udp4_table->table[i].OwningModuleInfo);
				}
			}
			else
			{
				udp6_table = (PMIB_UDP6TABLE_OWNER_MODULE)buffer;

				for (ULONG i = 0; i < udp6_table->dwNumEntries && is_valid; i++)
				{
					if (r_byteswap_ushort ((USHORT)udp6_table->table[i].dwLocalPort) == local_port)
						is_valid = netmon_addserviceowner (&service_name, udp6_table->table[i].dwOwningPid, *(PULONG)udp6_table->table[i].OwningModuleInfo);
				}
			}
		}

		r_mem_free (buffer);
	}

	if (!is_valid)
		r_obj_clearreference ((PVOID_PTR)&service_name);

	return service_name;
}
