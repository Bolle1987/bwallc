// Copyright (c) 2027 Bolle - https://github.com/Bolle1987
// simplewall: Copyright (c) 2016-2026 Henry++

#include "lib/routine.h"
#include "wfp/wfp.h"
#include "res/resource.h"
#include "app/app_frame.h"
#include "app/messagebox.h"
#include "app/messages.h"
#include "core/appinfo.h"
#include "core/config_keys.h"
#include "core/events.h"
#include "core/model.h"
#include "core/packages.h"
#include "core/ruleparse.h"
#include "core/rulesfile.h"
#include "core/state.h"
#include "core/zone.h"
#include "wfp/acl.h"
#include "wfp/netevents.h"
#include "ui/remoteguard.h"
#include "ui/toolbar.h"

#define WFP_MAX_LINKS 63

// Each synchronous transaction is built and committed on one thread. Input validation
// errors stay local to an item; engine add/delete failures invalidate its transaction.
static __declspec(thread) HANDLE s_transaction_engine = NULL;
static __declspec(thread) BOOLEAN s_transaction_failed = FALSE;

// the last standalone build of this thread got no transaction
static __declspec(thread) BOOLEAN s_is_buildnotstarted = FALSE;

// rounds of the filter queue in a row that left something undone
static volatile LONG s_filter_failed_rounds = 0;

// one of the lists of pending deletions has entries, read without lock_apply
static volatile LONG s_is_deletepending = FALSE;

// the provider is there without filters: it could not be removed, or the install failed; set under lock_apply
static volatile LONG s_is_filtersremoved = FALSE;

// this thread runs a round of the filter queue that only repeats what failed before
static __declspec(thread) BOOLEAN s_is_retryround = FALSE;

static PR_LIST s_filter_queue_apps = NULL;
static PR_LIST s_filter_queue_rules = NULL;

static VOID wfp_retryitems (
	_Inout_ PR_LIST *queue,
	_In_ PR_LIST items
);

// only the first failure in a row shows in the tray, not every repetition
static LPCGUID wfp_gettrayguid ()
{
	return s_is_retryround ? NULL : &GUID_TrayIcon;
}

static VOID wfp_armretry ();

static VOID wfp_setprovidersecurity (
	_In_ HANDLE engine_handle,
	_In_ BOOLEAN is_secure
);

HANDLE wfp_getenginehandle ()
{
	return wfp_getenginehandle_ex (TRUE, NULL);
}

static VOID wfp_engineerror (
	_In_ ULONG status
)
{
	messagebox_error (app_frame_gethwnd (), r_locale_getstring (IDS_WFP_ENGINE_FAILED), status, NULL, ET_WINDOWS);

	NtTerminateProcess (NtCurrentProcess (), status);
}

// opened once per process; with is_fatal a failure shows the error and ends the process
_Ret_maybenull_
HANDLE wfp_getenginehandle_ex (
	_In_ BOOLEAN is_fatal,
	_Out_opt_ PULONG status_ptr
)
{
	static R_INITONCE init_once = PR_INITONCE_INIT;
	static HANDLE hengine = NULL;
	static ULONG open_status = ERROR_SUCCESS;

	FWPM_SESSION0 session;
	NTSTATUS guid_status;
	ULONG attempts = 6;
	ULONG status;

	if (r_initonce_begin (&init_once))
	{
		guid_status = r_math_generateguid (&config.session_key);

		if (!NT_SUCCESS (guid_status))
		{
			open_status = RtlNtStatusToDosError (guid_status);

			r_log (LOG_LEVEL_CRITICAL, NULL, L"UuidCreate", guid_status, NULL);

			if (is_fatal)
				wfp_engineerror (open_status);
		}

		while (NT_SUCCESS (guid_status))
		{
			RtlZeroMemory (&session, sizeof (FWPM_SESSION0));

			session.displayData.name = r_app_getname ();
			session.displayData.description = r_app_getname ();
			session.sessionKey = config.session_key;
			session.txnWaitTimeoutInMSec = TRANSACTION_TIMEOUT;

			status = FwpmEngineOpen0 (NULL, RPC_C_AUTHN_DEFAULT, NULL, &session, &hengine);

			if (status == ERROR_SUCCESS)
				break;

			if (status == EPT_S_NOT_REGISTERED && attempts > 1)
			{
				attempts -= 1;

				r_sys_sleep (500);

				continue;
			}

			hengine = NULL;
			open_status = status;

			r_log (LOG_LEVEL_CRITICAL, NULL, L"FwpmEngineOpen0", status, NULL);

			// still inside the init once, so other threads wait here instead of showing the
			// error a second time
			if (is_fatal)
				wfp_engineerror (open_status);

			break;
		}

		r_initonce_end (&init_once);
	}

	if (status_ptr)
		*status_ptr = open_status;

	// an earlier call without is_fatal already failed
	if (!hengine && is_fatal)
		wfp_engineerror (open_status);

	return hengine;
}

// Remote lockout guard (remoteguard.c): trial filters use a second engine handle with
// FWPM_SESSION_FLAG_DYNAMIC. BFE removes its objects when the handle closes or the process
// ends. Provider and sublayer are created on the normal handle and can remain after the trial.
// Trial filters never carry a persistent flag (wfp_ispersistent).
//
// Opened and closed only by wfp_applythread, which holds lock_apply exclusively; closing
// also takes lock_transaction exclusively. Every path that swaps it in through
// wfp_getfilterhandle does so under one of the two locks, so the handle cannot be closed
// underneath it.
static HANDLE s_trial_engine = NULL;
static PR_ARRAY s_pending_filter_deletes = NULL;
static PR_ARRAY s_pending_trial_deletes = NULL;

// the caller holds lock_apply
static VOID wfp_updatedeletepending ()
{
	_InterlockedExchange (&s_is_deletepending, !r_obj_isempty (s_pending_filter_deletes) || !r_obj_isempty (s_pending_trial_deletes));
}

static BOOLEAN wfp_opentrialhandle ()
{
	FWPM_SESSION0 session = {0};
	HANDLE hengine = NULL;
	ULONG status;

	if (s_trial_engine)
		return TRUE;

	session.displayData.name = r_app_getname ();
	session.displayData.description = L"Remote lockout guard trial";
	session.txnWaitTimeoutInMSec = TRANSACTION_TIMEOUT;
	session.flags = FWPM_SESSION_FLAG_DYNAMIC;

	status = FwpmEngineOpen0 (NULL, RPC_C_AUTHN_DEFAULT, NULL, &session, &hengine);

	if (status != ERROR_SUCCESS)
	{
		r_log (LOG_LEVEL_ERROR, &GUID_TrayIcon, L"FwpmEngineOpen0", status, L"remote lockout guard trial session");

		return FALSE;
	}

	s_trial_engine = hengine;

	return TRUE;
}

static VOID wfp_closetrialhandle ()
{
	r_queuedlock_acquireexclusive (&lock_transaction);

	if (s_trial_engine)
	{
		// everything the trial added disappears with the session
		FwpmEngineClose0 (s_trial_engine);

		s_trial_engine = NULL;
		r_obj_clearreference ((PVOID_PTR)&s_pending_trial_deletes);

		wfp_updatedeletepending ();
	}

	r_queuedlock_releaseexclusive (&lock_transaction);
}

// call only while holding lock_apply or lock_transaction (see s_trial_engine above)
HANDLE wfp_getfilterhandle (
	_In_ HANDLE engine_handle
)
{
	if (config.is_filterstrial && s_trial_engine && engine_handle == wfp_getenginehandle ())
		return s_trial_engine;

	return engine_handle;
}

BOOLEAN wfp_ispersistent ()
{
	return !config.is_filterstemporary && !config.is_filterstrial;
}

BOOLEAN wfp_isfiltersapplying ()
{
	return r_queuedlock_islocked (&lock_apply) || r_queuedlock_islocked (&lock_transaction);
}

static volatile LONG s_busy_count = 0;

BOOLEAN wfp_isbusy ()
{
	return s_busy_count != 0;
}

// Always in pairs that may overlap: TRUE before the locks are taken, FALSE once they are free again.
// A worker thread posts WM_MODEL_FILTERS instead: a cross-thread SendMessage would hang while the ui
// thread waits for lock_apply, which the worker may hold
VOID wfp_setbusy (
	_In_ BOOLEAN is_busy
)
{
	if (is_busy)
		_InterlockedIncrement (&s_busy_count);
	else
		_InterlockedDecrement (&s_busy_count);

	if (events_isuithread ())
		toolbar_showbusy (app_frame_gethwnd ());
	else
		events_post (WM_MODEL_FILTERS, MODEL_CHANGE_CHANGED, 0);
}

ULONG wfp_queryprovider (
	_In_ HANDLE engine_handle,
	_Out_ ENUM_INSTALL_TYPE *type
)
{
	FWPM_PROVIDER0 *ptr_provider;
	ENUM_INSTALL_TYPE install_type;
	ULONG status;

	status = FwpmProviderGetByKey0 (engine_handle, &GUID_WfpProvider, &ptr_provider);

	*type = INSTALL_DISABLED;

	if (status != ERROR_SUCCESS)
		return status;

	if (!ptr_provider)
		return ERROR_INVALID_DATA;

	if ((ptr_provider->flags & FWPM_PROVIDER_FLAG_DISABLED) == FWPM_PROVIDER_FLAG_DISABLED)
	{
		install_type = INSTALL_DISABLED;
	}
	else if ((ptr_provider->flags & FWPM_PROVIDER_FLAG_PERSISTENT) == FWPM_PROVIDER_FLAG_PERSISTENT)
	{
		install_type = INSTALL_ENABLED;
	}
	else
	{
		install_type = INSTALL_ENABLED_TEMPORARY;
	}

	FwpmFreeMemory0 ((PVOID_PTR)&ptr_provider);

	*type = install_type;
	return ERROR_SUCCESS;
}

#define WFP_PROVIDER_UNKNOWN (-1)

static volatile LONG s_provider_type = WFP_PROVIDER_UNKNOWN;

ENUM_INSTALL_TYPE wfp_isproviderinstalled (
	_In_ HANDLE engine_handle
)
{
	static volatile LONG last_error = ERROR_SUCCESS;

	ENUM_INSTALL_TYPE type;
	LONG last_type;
	ULONG status;

	status = wfp_queryprovider (engine_handle, &type);

	if (status != ERROR_SUCCESS && status != FWP_E_PROVIDER_NOT_FOUND)
	{
		last_type = s_provider_type;

		if ((ULONG)_InterlockedExchange (&last_error, (LONG)status) != status)
			r_log (LOG_LEVEL_ERROR, NULL, L"FwpmProviderGetByKey0", status, (last_type == WFP_PROVIDER_UNKNOWN) ? L"it is not known whether filters are installed" : L"the last known state of the filters stays");

		return (last_type == WFP_PROVIDER_UNKNOWN) ? INSTALL_DISABLED : (ENUM_INSTALL_TYPE)last_type;
	}

	_InterlockedExchange (&last_error, ERROR_SUCCESS);
	_InterlockedExchange (&s_provider_type, (LONG)type);

	return type;
}

ENUM_INSTALL_TYPE wfp_issublayerinstalled (
	_In_ HANDLE engine_handle
)
{
	FWPM_SUBLAYER0 *ptr_sublayer;
	ENUM_INSTALL_TYPE install_type;
	ULONG status;

	status = FwpmSubLayerGetByKey0 (engine_handle, &GUID_WfpSublayer, &ptr_sublayer);

	if (status != ERROR_SUCCESS || !ptr_sublayer)
		return INSTALL_DISABLED;

	if ((ptr_sublayer->flags & FWPM_SUBLAYER_FLAG_PERSISTENT) == FWPM_SUBLAYER_FLAG_PERSISTENT)
	{
		install_type = INSTALL_ENABLED;
	}
	else
	{
		install_type = INSTALL_ENABLED_TEMPORARY;
	}

	FwpmFreeMemory0 ((PVOID_PTR)&ptr_sublayer);

	return install_type;
}

// whether the last full install of wfp_applythread committed its filters; the provider alone
// does not say so, wfp_initialize adds it before the transaction that can still fail
static volatile LONG s_wfp_installcommitted = FALSE;

BOOLEAN wfp_isinstallcommitted ()
{
	return !!InterlockedCompareExchange (&s_wfp_installcommitted, FALSE, FALSE);
}

BOOLEAN wfp_isfiltersinstalled ()
{
	return (wfp_getinstalltype () != INSTALL_DISABLED);
}

// FALSE as well while it is not known: only then may filter ids be forgotten
static BOOLEAN wfp_isfiltersabsent ()
{
	return s_is_filtersremoved || (!wfp_isfiltersinstalled () && s_provider_type != WFP_PROVIDER_UNKNOWN);
}

ENUM_INSTALL_TYPE wfp_getinstalltype ()
{
	// the provider alone protects nothing
	if (s_is_filtersremoved)
		return INSTALL_DISABLED;

	return wfp_isproviderinstalled (wfp_getenginehandle ());
}

// another process may have added filters below the provider that could not be removed here
VOID wfp_checkfiltersremoved ()
{
	PR_ARRAY guids;

	if (!s_is_filtersremoved || wfp_dumpfilters (wfp_getenginehandle (), &GUID_WfpProvider, &guids) != ERROR_SUCCESS)
		return;

	InterlockedExchange (&s_is_filtersremoved, FALSE);

	r_obj_dereference (guids);
}

static BOOLEAN wfp_hasnofilters (
	_In_ HANDLE engine_handle
)
{
	PR_ARRAY guids;
	ULONG status;

	status = wfp_dumpfilters (engine_handle, &GUID_WfpProvider, &guids);

	if (status == ERROR_SUCCESS)
		r_obj_dereference (guids);

	return status == ERROR_NOT_FOUND;
}

_Ret_maybenull_
PR_STRING wfp_getlayername (
	_In_ LPCGUID layer_guid
)
{
	LPCGUID layer_guids[] = {
		&FWPM_LAYER_ALE_AUTH_CONNECT_V4,
		&FWPM_LAYER_ALE_AUTH_CONNECT_V6,
		&FWPM_LAYER_ALE_CONNECT_REDIRECT_V4,
		&FWPM_LAYER_ALE_CONNECT_REDIRECT_V6,
		&FWPM_LAYER_ALE_AUTH_RECV_ACCEPT_V4,
		&FWPM_LAYER_ALE_AUTH_RECV_ACCEPT_V6,
		&FWPM_LAYER_ALE_AUTH_LISTEN_V4,
		&FWPM_LAYER_ALE_AUTH_LISTEN_V6,
		&FWPM_LAYER_ALE_RESOURCE_ASSIGNMENT_V4,
		&FWPM_LAYER_ALE_RESOURCE_ASSIGNMENT_V6,
		&FWPM_LAYER_OUTBOUND_TRANSPORT_V4,
		&FWPM_LAYER_OUTBOUND_TRANSPORT_V6,
		&FWPM_LAYER_INBOUND_TRANSPORT_V4,
		&FWPM_LAYER_INBOUND_TRANSPORT_V6,
		&FWPM_LAYER_IPFORWARD_V4,
		&FWPM_LAYER_IPFORWARD_V6,
		&FWPM_LAYER_INBOUND_ICMP_ERROR_V4,
		&FWPM_LAYER_INBOUND_ICMP_ERROR_V6,
		&FWPM_LAYER_OUTBOUND_ICMP_ERROR_V4,
		&FWPM_LAYER_OUTBOUND_ICMP_ERROR_V6,
	};

	R_STRINGREF layer_names[] = {
		PR_STRINGREF_INIT (L"FWPM_LAYER_ALE_AUTH_CONNECT_V4"),
		PR_STRINGREF_INIT (L"FWPM_LAYER_ALE_AUTH_CONNECT_V6"),
		PR_STRINGREF_INIT (L"FWPM_LAYER_ALE_CONNECT_REDIRECT_V4"),
		PR_STRINGREF_INIT (L"FWPM_LAYER_ALE_CONNECT_REDIRECT_V6"),
		PR_STRINGREF_INIT (L"FWPM_LAYER_ALE_AUTH_RECV_ACCEPT_V4"),
		PR_STRINGREF_INIT (L"FWPM_LAYER_ALE_AUTH_RECV_ACCEPT_V6"),
		PR_STRINGREF_INIT (L"FWPM_LAYER_ALE_AUTH_LISTEN_V4"),
		PR_STRINGREF_INIT (L"FWPM_LAYER_ALE_AUTH_LISTEN_V6"),
		PR_STRINGREF_INIT (L"FWPM_LAYER_ALE_RESOURCE_ASSIGNMENT_V4"),
		PR_STRINGREF_INIT (L"FWPM_LAYER_ALE_RESOURCE_ASSIGNMENT_V6"),
		PR_STRINGREF_INIT (L"FWPM_LAYER_OUTBOUND_TRANSPORT_V4"),
		PR_STRINGREF_INIT (L"FWPM_LAYER_OUTBOUND_TRANSPORT_V6"),
		PR_STRINGREF_INIT (L"FWPM_LAYER_INBOUND_TRANSPORT_V4"),
		PR_STRINGREF_INIT (L"FWPM_LAYER_INBOUND_TRANSPORT_V6"),
		PR_STRINGREF_INIT (L"FWPM_LAYER_IPFORWARD_V4"),
		PR_STRINGREF_INIT (L"FWPM_LAYER_IPFORWARD_V6"),
		PR_STRINGREF_INIT (L"FWPM_LAYER_INBOUND_ICMP_ERROR_V4"),
		PR_STRINGREF_INIT (L"FWPM_LAYER_INBOUND_ICMP_ERROR_V6"),
		PR_STRINGREF_INIT (L"FWPM_LAYER_OUTBOUND_ICMP_ERROR_V4"),
		PR_STRINGREF_INIT (L"FWPM_LAYER_OUTBOUND_ICMP_ERROR_V6"),
	};

	PR_STRING string;

	C_ASSERT (RTL_NUMBER_OF (layer_guids) == RTL_NUMBER_OF (layer_names));

	for (ULONG_PTR i = 0; i < RTL_NUMBER_OF (layer_guids); i++)
	{
		if (IsEqualGUID (layer_guid, layer_guids[i]))
			return r_obj_createstring2 (&layer_names[i]);
	}

	r_str_fromguid (layer_guid, TRUE, &string);

	return string;
}

// dependent filters go before provider and sublayer are deleted; the caller holds lock_transaction
// and has no open transaction
static VOID wfp_removemismatchedprovider (
	_In_ HANDLE engine_handle
)
{
	PR_ARRAY guids;
	LPCGUID guid;
	BOOLEAN is_intransact;
	ULONG status;

	// the lockdown filters reference the sublayer deleted below
	wfp_lockdown_close ();

	r_log (LOG_LEVEL_WARNING, NULL, L"wfp_initialize", FWP_E_LIFETIME_MISMATCH, config.is_filterstemporary ? L"replacing a persistent provider/sublayer for temporary filters" : L"replacing a non-persistent provider/sublayer for permanent filters");

	acl_setprovidersecurity (engine_handle, &GUID_WfpProvider, FALSE);
	acl_setsublayersecurity (engine_handle, &GUID_WfpSublayer, FALSE);

	status = wfp_dumpfilters (engine_handle, &GUID_WfpProvider, &guids);

	if (status != ERROR_SUCCESS)
		guids = NULL;

	if (guids)
	{
		for (ULONG_PTR i = 0; i < r_obj_getarraysize (guids); i++)
		{
			guid = (LPCGUID)r_obj_getarrayitem (guids, i);

			if (guid)
				acl_setfiltersecurity (engine_handle, guid, FALSE, DBG_ARG);
		}
	}

	is_intransact = wfp_transact_start (engine_handle, DBG_ARG);

	if (guids)
	{
		for (ULONG_PTR i = 0; i < r_obj_getarraysize (guids); i++)
		{
			guid = (LPCGUID)r_obj_getarrayitem (guids, i);

			if (guid)
				wfp_deletefilter (engine_handle, guid, DBG_ARG);
		}

		r_obj_dereference (guids);
	}

	status = FwpmSubLayerDeleteByKey0 (engine_handle, &GUID_WfpSublayer);

	if (status != ERROR_SUCCESS && status != FWP_E_SUBLAYER_NOT_FOUND)
		r_log (LOG_LEVEL_ERROR, &GUID_TrayIcon, L"FwpmSubLayerDeleteByKey0", status, NULL);

	status = FwpmProviderDeleteByKey0 (engine_handle, &GUID_WfpProvider);

	if (status != ERROR_SUCCESS && status != FWP_E_PROVIDER_NOT_FOUND)
		r_log (LOG_LEVEL_ERROR, &GUID_TrayIcon, L"FwpmProviderDeleteByKey0", status, NULL);

	if (is_intransact)
		wfp_transact_commit (engine_handle, DBG_ARG);
}

BOOLEAN wfp_initialize (
	_In_opt_ HWND hwnd,
	_In_ HANDLE engine_handle
)
{
	FWPM_PROVIDER0 provider;
	FWPM_SUBLAYER0 sublayer;
	FWP_VALUE0 *fwp_query = NULL, val;
	ENUM_INSTALL_TYPE provider_type, sublayer_type, lifetime_type;
	BOOLEAN is_intransact, is_providerexist, is_sublayerexist;
	BOOLEAN is_success = TRUE;
	ULONG status;

	r_queuedlock_acquireshared (&lock_transaction);

	acl_setenginesecurity (engine_handle);

	provider_type = wfp_isproviderinstalled (engine_handle);
	sublayer_type = wfp_issublayerinstalled (engine_handle);

	// an existing provider/sublayer must have the lifetime the filters below it will get,
	// otherwise all of them fail with FWP_E_LIFETIME_MISMATCH
	lifetime_type = config.is_filterstemporary ? INSTALL_ENABLED_TEMPORARY : INSTALL_ENABLED;

	if ((provider_type != INSTALL_DISABLED && provider_type != lifetime_type) || (sublayer_type != INSTALL_DISABLED && sublayer_type != lifetime_type))
	{
		wfp_removemismatchedprovider (engine_handle);

		provider_type = wfp_isproviderinstalled (engine_handle);
		sublayer_type = wfp_issublayerinstalled (engine_handle);
	}

	is_providerexist = (provider_type != INSTALL_DISABLED);
	is_sublayerexist = (sublayer_type != INSTALL_DISABLED);

	if (!is_providerexist || !is_sublayerexist)
	{
		is_intransact = wfp_transact_start (engine_handle, DBG_ARG);

		if (!is_providerexist)
		{
			RtlZeroMemory (&provider, sizeof (FWPM_PROVIDER0));

			provider.displayData.name = r_app_getname ();
			provider.displayData.description = r_app_getname ();
			provider.providerKey = GUID_WfpProvider;

			if (!config.is_filterstemporary)
				provider.flags = FWPM_PROVIDER_FLAG_PERSISTENT;

			status = FwpmProviderAdd0 (engine_handle, &provider, NULL);

			if (status != ERROR_SUCCESS && status != FWP_E_ALREADY_EXISTS)
			{
				if (is_intransact)
				{
					FwpmTransactionAbort0 (engine_handle);

					is_intransact = FALSE;
				}

				r_log (LOG_LEVEL_ERROR, &GUID_TrayIcon, L"FwpmProviderAdd0", status, NULL);

				is_success = FALSE;

				goto CleanupExit;
			}
			else
			{
				is_providerexist = TRUE;
			}
		}

		if (!is_sublayerexist)
		{
			RtlZeroMemory (&sublayer, sizeof (FWPM_SUBLAYER0));

			sublayer.displayData.name = r_app_getname ();
			sublayer.displayData.description = r_app_getname ();
			sublayer.providerKey = (LPGUID)&GUID_WfpProvider;
			sublayer.subLayerKey = GUID_WfpSublayer;
			sublayer.weight = (UINT16)r_config_getlong (CFG_SUBLAYER_WEIGHT, FWW_SUBLAYER, NULL);

			if (!config.is_filterstemporary)
				sublayer.flags = FWPM_SUBLAYER_FLAG_PERSISTENT;

			status = FwpmSubLayerAdd0 (engine_handle, &sublayer, NULL);

			if (status != ERROR_SUCCESS && status != FWP_E_ALREADY_EXISTS)
			{
				if (is_intransact)
				{
					FwpmTransactionAbort0 (engine_handle);

					is_intransact = FALSE;
				}

				r_log (LOG_LEVEL_ERROR, &GUID_TrayIcon, L"FwpmSubLayerAdd0", status, NULL);

				is_success = FALSE;

				goto CleanupExit;
			}
			else
			{
				is_sublayerexist = TRUE;
			}
		}

		if (is_intransact)
		{
			if (!wfp_transact_commit (engine_handle, DBG_ARG))
				is_success = FALSE;
		}
	}

	if (is_success)
		_InterlockedExchange (&s_provider_type, (LONG)lifetime_type);

	acl_setprovidersecurity (engine_handle, &GUID_WfpProvider, TRUE);
	acl_setsublayersecurity (engine_handle, &GUID_WfpSublayer, TRUE);

	if (!config.is_neteventset)
	{
		config.is_neteventenabled = FALSE;

		status = FwpmEngineGetOption0 (engine_handle, FWPM_ENGINE_COLLECT_NET_EVENTS, &fwp_query);

		if (status == ERROR_SUCCESS && fwp_query)
		{
			config.is_neteventenabled = (fwp_query->type == FWP_UINT32) && (!!fwp_query->uint32);

			FwpmFreeMemory0 ((PVOID_PTR)&fwp_query);
		}

		if (config.is_neteventenabled)
		{
			config.is_neteventset = TRUE;
		}
		else
		{
			RtlZeroMemory (&val, sizeof (FWP_VALUE0));

			val.type = FWP_UINT32;
			val.uint32 = TRUE;

			status = FwpmEngineSetOption0 (engine_handle, FWPM_ENGINE_COLLECT_NET_EVENTS, &val);

			if (status != ERROR_SUCCESS)
			{
				r_log (LOG_LEVEL_ERROR, NULL, L"FwpmEngineSetOption0", status, L"FWPM_ENGINE_COLLECT_NET_EVENTS");
			}
			else
			{
				config.is_neteventset = TRUE;
			}
		}

		if (config.is_neteventset)
		{
			netevents_setoption (engine_handle);
			netevents_subscribe (hwnd, engine_handle);
		}
	}

	// no packet queuing (FWPM_ENGINE_PACKET_QUEUING): with forward queuing the windows nat of the mobile
	// hotspot / internet connection sharing drops every forwarded packet of the clients (IPSEC_KERNEL_DROP)

CleanupExit:

	r_queuedlock_releaseshared (&lock_transaction);

	return is_success;
}

// the caller holds lock_transaction
static BOOLEAN wfp_removeprovider (
	_In_ HANDLE engine_handle
)
{
	PR_ARRAY callouts;
	PR_STRING string;
	LPCGUID guid;
	BOOLEAN is_success;
	ULONG status;

	acl_setprovidersecurity (engine_handle, &GUID_WfpProvider, FALSE);
	acl_setsublayersecurity (engine_handle, &GUID_WfpSublayer, FALSE);

	status = wfp_dumpcallouts (engine_handle, &GUID_WfpProvider, &callouts);

	if (status != ERROR_SUCCESS)
		callouts = NULL;

	for (ULONG_PTR i = 0; callouts && i < r_obj_getarraysize (callouts); i++)
	{
		guid = (LPCGUID)r_obj_getarrayitem (callouts, i);

		if (guid)
			acl_setcalloutsecurity (engine_handle, guid, FALSE);
	}

	is_success = wfp_transact_start (engine_handle, DBG_ARG);

	if (is_success)
	{
		for (ULONG_PTR i = 0; callouts && i < r_obj_getarraysize (callouts); i++)
		{
			guid = (LPCGUID)r_obj_getarrayitem (callouts, i);

			if (!guid)
				continue;

			status = FwpmCalloutDeleteByKey0 (engine_handle, guid);

			if (status != ERROR_SUCCESS && status != FWP_E_CALLOUT_NOT_FOUND)
			{
				r_str_fromguid (guid, TRUE, &string);

				r_log (LOG_LEVEL_ERROR, NULL, L"FwpmCalloutDeleteByKey0", status, r_obj_getstringordefault (string, L"<unknown callout>"));

				if (string)
					r_obj_dereference (string);

				s_transaction_failed = TRUE;
			}
		}

		status = FwpmSubLayerDeleteByKey0 (engine_handle, &GUID_WfpSublayer);

		if (status != ERROR_SUCCESS && status != FWP_E_SUBLAYER_NOT_FOUND)
		{
			r_log (LOG_LEVEL_ERROR, NULL, L"FwpmSubLayerDeleteByKey0", status, NULL);

			s_transaction_failed = TRUE;
		}

		status = FwpmProviderDeleteByKey0 (engine_handle, &GUID_WfpProvider);

		if (status != ERROR_SUCCESS && status != FWP_E_PROVIDER_NOT_FOUND)
		{
			r_log (LOG_LEVEL_ERROR, NULL, L"FwpmProviderDeleteByKey0", status, NULL);

			s_transaction_failed = TRUE;
		}

		is_success = wfp_transact_commit (engine_handle, DBG_ARG);
	}

	if (callouts)
		r_obj_dereference (callouts);

	return is_success;
}

BOOLEAN wfp_uninitialize (
	_In_ HANDLE engine_handle,
	_In_ BOOLEAN is_full
)
{
	FWP_VALUE0 val;
	BOOLEAN is_success = TRUE;
	ULONG status;

	r_queuedlock_acquireshared (&lock_transaction);

	if (config.is_neteventset)
		netevents_unsubscribe (engine_handle);

	if (!config.is_neteventenabled && config.is_neteventset)
	{
		RtlZeroMemory (&val, sizeof (FWP_VALUE0));

		val.type = FWP_UINT32;
		val.uint32 = FALSE;

		status = FwpmEngineSetOption0 (engine_handle, FWPM_ENGINE_COLLECT_NET_EVENTS, &val);

		if (status == ERROR_SUCCESS)
			config.is_neteventset = FALSE;
	}

	if (is_full)
	{
		for (ULONG attempt = 1; ; attempt++)
		{
			is_success = wfp_removeprovider (engine_handle);

			if (is_success || attempt == WFP_UNINITIALIZE_ATTEMPTS)
				break;

			r_sys_sleep (WFP_UNINITIALIZE_RETRY_MSEC);
		}

		if (is_success)
			_InterlockedExchange (&s_provider_type, INSTALL_DISABLED);
		else
			wfp_setprovidersecurity (engine_handle, TRUE);
	}

	r_queuedlock_releaseshared (&lock_transaction);

	return is_success;
}

static VOID wfp_setfiltererrors ()
{
	PITEM_APP ptr_app = NULL;
	PITEM_RULE ptr_rule;
	ULONG_PTR enum_key = 0;

	wfp_clearfilter_ids ();

	r_queuedlock_acquireshared (&lock_apps);

	while (r_obj_enumhashtablepointer (g_apps_table, (PVOID_PTR)&ptr_app, NULL, &enum_key))
	{
		if (ptr_app->is_enabled)
			ptr_app->is_haveerrors = TRUE;
	}

	r_queuedlock_releaseshared (&lock_apps);

	r_queuedlock_acquireshared (&lock_rules);

	for (ULONG_PTR i = 0; i < r_obj_getlistsize (g_rules_list); i++)
	{
		ptr_rule = (PITEM_RULE)r_obj_getlistitem (g_rules_list, i);

		if (ptr_rule && ptr_rule->is_enabled)
			ptr_rule->is_haveerrors = TRUE;
	}

	r_queuedlock_releaseshared (&lock_rules);
}

// lock_apply keeps the mapping stable until the full replacement has either committed or rolled back
static VOID wfp_savefilterids (
	_In_ PR_LIST saved,
	_In_ PR_ARRAY ids
)
{
	PR_ARRAY copy = r_obj_createarray (sizeof (GUID), max (1, ids->count), NULL);

	if (ids->count)
		r_obj_addarrayitems (copy, ids->items, ids->count);

	r_obj_addlistitem (saved, r_obj_reference (ids), NULL);
	r_obj_addlistitem (saved, copy, NULL);
}

static PR_LIST wfp_snapshotfilterids ()
{
	PR_LIST saved = r_obj_createlist (0x10, &r_obj_dereference);
	PITEM_APP ptr_app;
	PITEM_RULE ptr_rule;
	ULONG_PTR enum_key = 0;

	wfp_savefilterids (saved, g_filter_ids);
	r_queuedlock_acquireshared (&lock_apps);

	while (r_obj_enumhashtablepointer (g_apps_table, (PVOID_PTR)&ptr_app, NULL, &enum_key))
		wfp_savefilterids (saved, ptr_app->guids);

	r_queuedlock_releaseshared (&lock_apps);
	r_queuedlock_acquireshared (&lock_rules);

	for (ULONG_PTR i = 0; i < r_obj_getlistsize (g_rules_list); i++)
	{
		ptr_rule = r_obj_getlistitem (g_rules_list, i);
		if (ptr_rule)
			wfp_savefilterids (saved, ptr_rule->guids);
	}

	r_queuedlock_releaseshared (&lock_rules);
	return saved;
}

// Provider and sublayer belong to the normal handle: BFE refuses to change their security from
// the dynamic trial session (FWP_E_DYNAMIC_SESSION_IN_PROGRESS).
static VOID wfp_setprovidersecurity (
	_In_ HANDLE engine_handle,
	_In_ BOOLEAN is_secure
)
{
	if (s_trial_engine && engine_handle == s_trial_engine)
		return;

	acl_setprovidersecurity (engine_handle, &GUID_WfpProvider, is_secure);
	acl_setsublayersecurity (engine_handle, &GUID_WfpSublayer, is_secure);
}

static BOOLEAN wfp_installfilters_ex (
	_In_ HANDLE engine_handle,
	_Out_ PBOOLEAN is_committed
)
{
	PITEM_APP ptr_app = NULL;
	PITEM_RULE ptr_rule;
	PR_ARRAY guids;
	PR_LIST rules;
	PR_LIST saved_ids;
	LPCGUID guid;
	ULONG_PTR enum_key = 0;
	BOOLEAN is_intransact;
	BOOLEAN is_itemerrors = FALSE;
	BOOLEAN is_success = TRUE;
	ULONG status;

	*is_committed = FALSE;

	wfp_setprovidersecurity (engine_handle, FALSE);

	r_queuedlock_acquireshared (&lock_transaction);

	status = wfp_dumpfilters (engine_handle, &GUID_WfpProvider, &guids);

	if (status != ERROR_SUCCESS && status != ERROR_NOT_FOUND)
	{
		wfp_setprovidersecurity (engine_handle, TRUE);
		r_queuedlock_releaseshared (&lock_transaction);
		r_log (LOG_LEVEL_CRITICAL, &GUID_TrayIcon, L"wfp_installfilters", status, L"could not enumerate existing filters - apply cancelled");
		return FALSE;
	}


	if (status == ERROR_SUCCESS)
	{
		for (ULONG_PTR i = 0; i < r_obj_getarraysize (guids); i++)
		{
			guid = (LPCGUID)r_obj_getarrayitem (guids, i);

			if (guid)
				acl_setfiltersecurity (engine_handle, guid, FALSE, DBG_ARG);
		}
	}

	is_intransact = wfp_transact_start (engine_handle, DBG_ARG);

	// Never fall back to several independent partial transactions after the full
	// transaction failed. Apart from losing all-or-nothing semantics, that path would
	// have to re-enter lock_apply, which the full apply already owns. Leave the existing
	// kernel filters intact and restore their ACLs instead.
	if (!is_intransact)
	{
		if (status == ERROR_SUCCESS)
		{
			for (ULONG_PTR i = 0; i < r_obj_getarraysize (guids); i++)
			{
				guid = (LPCGUID)r_obj_getarrayitem (guids, i);

				if (guid)
					acl_setfiltersecurity (engine_handle, guid, TRUE, DBG_ARG);
			}

			r_obj_dereference (guids);
		}

		wfp_setprovidersecurity (engine_handle, TRUE);

		r_queuedlock_releaseshared (&lock_transaction);

		r_log (LOG_LEVEL_CRITICAL, &GUID_TrayIcon, L"wfp_installfilters", STATUS_UNSUCCESSFUL, L"could not start the full filter transaction - existing filters were preserved");

		return FALSE;
	}

	// forget the old per-app/per-rule guids only now that the transaction runs; when the
	// start above fails, the old filters stay installed and must stay tracked
	saved_ids = wfp_snapshotfilterids ();
	wfp_clearfilter_ids ();

	if (status == ERROR_SUCCESS)
	{
		for (ULONG_PTR i = 0; i < r_obj_getarraysize (guids); i++)
		{
			guid = (LPCGUID)r_obj_getarrayitem (guids, i);

			if (guid)
				wfp_deletefilter (engine_handle, guid, DBG_ARG);
		}

		r_obj_dereference (guids);
	}

	rules = r_obj_createlist (0x10, &r_obj_dereference);

	r_queuedlock_acquireshared (&lock_apps);

	while (r_obj_enumhashtablepointer (g_apps_table, (PVOID_PTR)&ptr_app, NULL, &enum_key))
	{
		if (ptr_app->is_enabled)
			r_obj_addlistitem (rules, r_obj_reference (ptr_app), NULL);
	}

	r_queuedlock_releaseshared (&lock_apps);

	if (!r_obj_isempty2 (rules))
	{
		if (!wfp_createappfilters (engine_handle, rules, DBG_ARG, TRUE))
			is_itemerrors = TRUE;

		r_obj_clearlist (rules);
	}

	r_queuedlock_acquireshared (&lock_rules);

	for (ULONG_PTR i = 0; i < r_obj_getlistsize (g_rules_list); i++)
	{
		ptr_rule = (PITEM_RULE)r_obj_getlistitem (g_rules_list, i);

		if (ptr_rule && ptr_rule->is_enabled)
			r_obj_addlistitem (rules, r_obj_reference (ptr_rule), NULL);
	}

	r_queuedlock_releaseshared (&lock_rules);

	if (!r_obj_isempty2 (rules))
	{
		if (!wfp_createrulefilters (engine_handle, rules, DBG_ARG, TRUE))
			is_itemerrors = TRUE;

		r_obj_clearlist (rules);
	}

	if (!wfp_createglobalfilters (engine_handle, DBG_ARG, TRUE))
		is_success = FALSE;

	if (!is_success)
		s_transaction_failed = TRUE;

	*is_committed = wfp_transact_commit (engine_handle, DBG_ARG);

	if (!*is_committed)
	{
		// None of the new filters exists. Restore the old ids so later partial applies
		// and removals still address the filters that the engine kept.
		wfp_setfiltererrors ();

		for (ULONG_PTR i = 0; i < r_obj_getlistsize (saved_ids); i += 2)
		{
			PR_ARRAY ids = r_obj_getlistitem (saved_ids, i);
			PR_ARRAY copy = r_obj_getlistitem (saved_ids, i + 1);
			r_obj_cleararray (ids);
			if (copy->count)
				r_obj_addarrayitems (ids, copy->items, copy->count);
		}

		is_success = FALSE;

		r_log (LOG_LEVEL_CRITICAL, &GUID_TrayIcon, L"wfp_installfilters", STATUS_UNSUCCESSFUL, L"the filter transaction could not be committed - the previous filters stay in place");
	}

	status = wfp_dumpfilters (engine_handle, &GUID_WfpProvider, &guids);

	if (status == ERROR_SUCCESS)
	{
		for (ULONG_PTR i = 0; i < r_obj_getarraysize (guids); i++)
		{
			guid = (LPCGUID)r_obj_getarrayitem (guids, i);

			if (guid)
				acl_setfiltersecurity (engine_handle, guid, TRUE, DBG_ARG);
		}

		r_obj_dereference (guids);
	}

	wfp_setprovidersecurity (engine_handle, TRUE);

	r_queuedlock_releaseshared (&lock_transaction);

	r_obj_dereference (rules);
	r_obj_dereference (saved_ids);

	wfp_lockdown_refresh ();

	if (*is_committed && is_itemerrors)
	{
		r_log (LOG_LEVEL_WARNING, NULL, L"wfp_installfilters", STATUS_UNSUCCESSFUL, L"some apps or rules could not be installed, they are highlighted in the list");
	}

	return is_success;
}

BOOLEAN wfp_installfilters (
	_In_ HANDLE engine_handle
)
{
	BOOLEAN is_committed;

	return wfp_installfilters_ex (engine_handle, &is_committed);
}

BOOLEAN wfp_transact_start_ex (
	_In_ HANDLE engine_handle,
	_In_ LPCWSTR file_name,
	_In_ ULONG line,
	_Out_ PBOOLEAN is_failed_ptr
)
{
	ULONG status;

	*is_failed_ptr = FALSE;

	status = FwpmTransactionBegin0 (engine_handle, 0);

	// A caller that owns an existing transaction passes is_intransact to its builders.
	// An unexpected open transaction must not turn a standalone apply into a nested one.

	if (status != ERROR_SUCCESS)
	{
		r_log_v (LOG_LEVEL_ERROR, wfp_gettrayguid (), L"FwpmTransactionBegin0", status, L"%s:%d", DBG_ARG_VAR);

		*is_failed_ptr = TRUE;

		return FALSE;
	}

	s_transaction_engine = engine_handle;
	s_transaction_failed = FALSE;

	return TRUE;
}

BOOLEAN wfp_transact_start (
	_In_ HANDLE engine_handle,
	_In_ LPCWSTR file_name,
	_In_ ULONG line
)
{
	BOOLEAN is_failed;

	return wfp_transact_start_ex (engine_handle, file_name, line, &is_failed);
}

BOOLEAN wfp_transact_commit (
	_In_ HANDLE engine_handle,
	_In_ LPCWSTR file_name,
	_In_ ULONG line
)
{
	ULONG status;

	if (s_transaction_engine == engine_handle && s_transaction_failed)
	{
		FwpmTransactionAbort0 (engine_handle);
		s_transaction_engine = NULL;
		return FALSE;
	}

	s_transaction_engine = NULL;
	status = FwpmTransactionCommit0 (engine_handle);

	if (status != ERROR_SUCCESS)
	{
		r_log_v (LOG_LEVEL_ERROR, wfp_gettrayguid (), L"FwpmTransactionCommit0", status, L"%s:%d", DBG_ARG_VAR);

		FwpmTransactionAbort0 (engine_handle);

		return FALSE;
	}

	return TRUE;
}

BOOLEAN wfp_deletefilter (
	_In_ HANDLE engine_handle,
	_In_ LPCGUID filter_id,
	_In_ LPCWSTR file_name,
	_In_ ULONG line
)
{
	PR_STRING string;
	ULONG status;

	status = FwpmFilterDeleteByKey0 (engine_handle, filter_id);

	if (status != ERROR_SUCCESS && status != FWP_E_FILTER_NOT_FOUND)
	{
		if (s_transaction_engine == engine_handle)
			s_transaction_failed = TRUE;

		r_str_fromguid (filter_id, TRUE, &string);

		r_log_v (LOG_LEVEL_ERROR, wfp_gettrayguid (), L"FwpmFilterDeleteByKey0", status, L"%s:%d (%s)", DBG_ARG_VAR, r_obj_getstringordefault (string, L"<unknown filter>"));

		if (string)
			r_obj_dereference (string);

		return FALSE;
	}

	return TRUE;
}

_Ret_maybenull_
FORCEINLINE static LPCWSTR wfp_filtertypetostring (
	_In_ ENUM_TYPE_DATA filter_type
)
{
	switch (filter_type)
	{
		case DATA_APP_REGULAR:
		case DATA_APP_DEVICE:
		case DATA_APP_NETWORK:
		case DATA_APP_PICO:
		case DATA_APP_SERVICE:
		case DATA_APP_UWP:
		{
			return L"App";
		}

		case DATA_RULE_BLOCKLIST:
		{
			return L"Blocklist";
		}

		case DATA_RULE_SYSTEM:
		{
			return L"System rule";
		}

		case DATA_RULE_SYSTEM_USER:
		case DATA_RULE_USER:
		{
			return L"User rule";
		}

		case DATA_FILTER_GENERAL:
		{
			return L"Internal";
		}

		default:
		{
			return NULL;
		}
	}
}

ULONG wfp_createfilter (
	_In_ HANDLE engine_handle,
	_In_ ENUM_TYPE_DATA type,
	_In_opt_ LPCWSTR filter_name,
	_In_reads_opt_ (count) FWPM_FILTER_CONDITION0 *lpcond,
	_In_ UINT32 count,
	_In_ LPCGUID layer_id,
	_In_opt_ LPCGUID callout_id,
	_In_ UINT8 weight,
	_In_ FWP_ACTION_TYPE action,
	_In_ UINT32 flags,
	_Inout_opt_ PR_ARRAY guids
)
{
	FWPM_FILTER0 filter = {0};
	WCHAR filter_description[0x80];
	PR_STRING layer_name;
	LPCWSTR filter_type;
	NTSTATUS guid_status;
	UINT64 filter_id;
	ULONG status;

	guid_status = r_math_generateguid (&filter.filterKey);

	if (!NT_SUCCESS (guid_status))
	{
		if (s_transaction_engine == engine_handle)
			s_transaction_failed = TRUE;

		r_log (LOG_LEVEL_ERROR, &GUID_TrayIcon, L"UuidCreate", guid_status, filter_name);

		return RtlNtStatusToDosError (guid_status);
	}

	filter_type = wfp_filtertypetostring (type);

	if (filter_type && filter_name)
	{
		r_str_printf (filter_description, RTL_NUMBER_OF (filter_description), L"%s\\%s", filter_type, filter_name);
	}
	else if (filter_name)
	{
		r_str_copy (filter_description, RTL_NUMBER_OF (filter_description), filter_name);
	}
	else
	{
		r_str_copy (filter_description, RTL_NUMBER_OF (filter_description), L"<no name>");
	}

	if ((weight == FWW_IMPORTANT) || (action == FWP_ACTION_BLOCK) || (action == FWP_ACTION_CALLOUT_TERMINATING))
		filter.flags |= FWPM_FILTER_FLAG_CLEAR_ACTION_RIGHT;

	if ((flags & FWPM_FILTER_FLAG_BOOTTIME) == 0)
	{
		if (wfp_ispersistent ())
			filter.flags |= FWPM_FILTER_FLAG_PERSISTENT;

		filter.flags |= FWPM_FILTER_FLAG_INDEXED;
	}

	if (flags)
		filter.flags |= flags;

	filter.displayData.name = r_app_getname ();
	filter.displayData.description = filter_description;

	RtlCopyMemory (&filter.subLayerKey, &GUID_WfpSublayer, sizeof (GUID));
	RtlCopyMemory (&filter.layerKey, layer_id, sizeof (GUID));

	if (callout_id)
		RtlCopyMemory (&filter.action.calloutKey, callout_id, sizeof (GUID));

	filter.providerKey = (LPGUID)&GUID_WfpProvider;
	filter.weight.type = FWP_UINT8;
	filter.weight.uint8 = weight;
	filter.action.type = action;

	if (count)
	{
		filter.numFilterConditions = count;
		filter.filterCondition = lpcond;
	}

	status = FwpmFilterAdd0 (engine_handle, &filter, NULL, &filter_id);

	if (status == ERROR_SUCCESS)
	{
		if (guids)
			r_obj_addarrayitem (guids, &filter.filterKey, NULL);
	}
	else
	{
		if (s_transaction_engine == engine_handle)
			s_transaction_failed = TRUE;

		layer_name = wfp_getlayername (layer_id);

		r_log_v (LOG_LEVEL_ERROR, wfp_gettrayguid (), L"FwpmFilterAdd0", status, L"%s\\%s", r_obj_getstringordefault (layer_name, L"<unknown layer>"), filter.displayData.description);

		if (layer_name)
			r_obj_dereference (layer_name);
	}

	return status;
}

VOID wfp_clearfilter_ids ()
{
	PITEM_APP ptr_app = NULL;
	PITEM_RULE ptr_rule;
	ULONG_PTR enum_key = 0;

	r_obj_cleararray (g_filter_ids);

	r_queuedlock_acquireshared (&lock_apps);

	while (r_obj_enumhashtablepointer (g_apps_table, (PVOID_PTR)&ptr_app, NULL, &enum_key))
	{
		ptr_app->is_haveerrors = FALSE;

		r_obj_cleararray (ptr_app->guids);
	}

	r_queuedlock_releaseshared (&lock_apps);

	r_queuedlock_acquireshared (&lock_rules);

	for (ULONG_PTR i = 0; i < r_obj_getlistsize (g_rules_list); i++)
	{
		ptr_rule = (PITEM_RULE)r_obj_getlistitem (g_rules_list, i);

		if (!ptr_rule)
			continue;

		ptr_rule->is_haveerrors = FALSE;

		r_obj_cleararray (ptr_rule->guids);
	}

	r_queuedlock_releaseshared (&lock_rules);
}

// caller holds lock_apply, or runs before any apply can start (-uninstall, remoteguard_cleanup)
static BOOLEAN wfp_destroyfilters_array_locked (
	_In_ HANDLE engine_handle,
	_Inout_ PR_ARRAY guids,
	_In_ BOOLEAN is_repeat,
	_In_ LPCWSTR file_name,
	_In_ ULONG line
);

BOOLEAN wfp_destroyfilters (
	_In_ HANDLE engine_handle
)
{
	PR_ARRAY guids;
	ULONG status;
	BOOLEAN committed;

	r_queuedlock_acquireshared (&lock_transaction);
	status = wfp_dumpfilters (engine_handle, &GUID_WfpProvider, &guids);
	r_queuedlock_releaseshared (&lock_transaction);

	if (status != ERROR_SUCCESS)
	{
		if (status == ERROR_NOT_FOUND)
			wfp_clearfilter_ids ();
		else
			r_log (LOG_LEVEL_ERROR, &GUID_TrayIcon, L"wfp_dumpfilters", status, L"wfp_destroyfilters could not enumerate existing filters, some may remain installed");

		return status == ERROR_NOT_FOUND;
	}

	// not repeated later: the filters stay the ones of the running protection
	committed = wfp_destroyfilters_array_locked (engine_handle, guids, FALSE, DBG_ARG);
	if (committed)
		wfp_clearfilter_ids ();

	r_obj_dereference (guids);

	return committed;
}

// for the filters of single apps and rules: what could not be deleted stays in
// s_pending_filter_deletes and is tried again from the filter queue
static VOID wfp_deletefilters_locked (
	_In_ HANDLE engine_handle,
	_Inout_ PR_ARRAY guids,
	_In_ LPCWSTR file_name,
	_In_ ULONG line
)
{
	BOOLEAN is_success;

	is_success = wfp_destroyfilters_array_locked (engine_handle, guids, TRUE, file_name, line);

	wfp_updatedeletepending ();

	if (!is_success)
		wfp_armretry ();
}

VOID wfp_destroyfilters_array (
	_In_ HANDLE engine_handle,
	_Inout_ PR_ARRAY guids,
	_In_ LPCWSTR file_name,
	_In_ ULONG line
)
{
	wfp_setbusy (TRUE);

	// one transaction at a time on the engine session: a full apply or an item build running
	// alongside would start its transaction into this one, or fail to start it
	r_queuedlock_acquireexclusive (&lock_apply);

	wfp_deletefilters_locked (engine_handle, guids, file_name, line);

	r_queuedlock_releaseexclusive (&lock_apply);
	wfp_setbusy (FALSE);
}

static BOOLEAN wfp_destroyfilters_array_locked (
	_In_ HANDLE engine_handle,
	_Inout_ PR_ARRAY guids,
	_In_ BOOLEAN is_repeat,
	_In_ LPCWSTR file_name,
	_In_ ULONG line
)
{
	PR_ARRAY failed = NULL;
	PR_ARRAY *pending;
	BOOLEAN committed = TRUE;

	r_queuedlock_acquireshared (&lock_transaction);
	engine_handle = wfp_getfilterhandle (engine_handle);
	pending = !is_repeat ? &failed : (s_trial_engine && engine_handle == s_trial_engine ? &s_pending_trial_deletes : &s_pending_filter_deletes);
	if (r_obj_isempty (*pending) && r_obj_isempty (guids))
	{
		r_queuedlock_releaseshared (&lock_transaction);
		return TRUE;
	}

	committed = wfp_deletefilterbatch (engine_handle, pending, guids, DBG_ARG_VAR);

	r_queuedlock_releaseshared (&lock_transaction);

	if (failed)
		r_obj_dereference (failed);

	return committed;
}

// the app ids of the rule being built (wfp_createrulefilters); a failure is kept as well, so a missing
// file is looked up once per rule
typedef struct _WFP_APPID_ENTRY
{
	ULONG app_hash;
	NTSTATUS status;
	FWP_BYTE_BLOB *byte_blob;
} WFP_APPID_ENTRY, *PWFP_APPID_ENTRY;

static __declspec (thread) PR_ARRAY s_appid_cache = NULL;

static VOID NTAPI wfp_appidcache_cleanentry (
	_In_ PVOID entry
)
{
	wfp_byteblob_free ((PVOID_PTR)&((PWFP_APPID_ENTRY)entry)->byte_blob);
}

// the caller owns *byte_blob either way
static NTSTATUS wfp_getappid (
	_Outptr_result_maybenull_ FWP_BYTE_BLOB **byte_blob,
	_In_ PITEM_APP ptr_app
)
{
	WFP_APPID_ENTRY entry = {0};
	PWFP_APPID_ENTRY cached = NULL;

	*byte_blob = NULL;

	if (!s_appid_cache)
		return wfp_getappidfromfilename ((PVOID_PTR)byte_blob, ptr_app->original_path, ptr_app->type);

	for (ULONG_PTR i = 0; i < r_obj_getarraysize (s_appid_cache); i++)
	{
		cached = (PWFP_APPID_ENTRY)r_obj_getarrayitem (s_appid_cache, i);

		if (cached->app_hash == ptr_app->app_hash)
			break;

		cached = NULL;
	}

	if (!cached)
	{
		entry.app_hash = ptr_app->app_hash;
		entry.status = wfp_getappidfromfilename ((PVOID_PTR)&entry.byte_blob, ptr_app->original_path, ptr_app->type);

		cached = (PWFP_APPID_ENTRY)r_obj_addarrayitem (s_appid_cache, &entry, NULL);
	}

	if (NT_SUCCESS (cached->status) && cached->byte_blob)
		wfp_byteblob_alloc ((PVOID_PTR)byte_blob, cached->byte_blob->data, cached->byte_blob->size);

	return cached->status;
}

// FALSE when the app cannot be expressed as a condition: the caller skips the whole filter. On success
// the caller owns *byte_blob (wfp_byteblob_free) and *ptr_app_ptr (dereference) and keeps both alive
// until FwpmFilterAdd0 has run: the condition value points into them
static BOOLEAN wfp_setappcondition (
	_In_ ULONG app_hash,
	_Inout_ FWPM_FILTER_CONDITION0 *fwfc,
	_Inout_ PUINT32 count,
	_Outptr_result_maybenull_ FWP_BYTE_BLOB **byte_blob,
	_Outptr_result_maybenull_ PITEM_APP *ptr_app_ptr,
	_Out_ PBOOLEAN is_packagemissing
)
{
	PITEM_APP ptr_app;
	NTSTATUS status;

	*ptr_app_ptr = NULL;
	*is_packagemissing = FALSE;

	ptr_app = rulesfile_getappitem (app_hash);

	if (!ptr_app)
	{
		r_log_v (LOG_LEVEL_WARNING, NULL, TEXT (__FUNCTION__), STATUS_NOT_FOUND, L"App \"%" TEXT (PR_ULONG) L"\" was not found!", app_hash);

		return FALSE;
	}

	// handed over right away, so every failure path below is covered by the caller's
	// dereference
	*ptr_app_ptr = ptr_app;

	if (ptr_app->type == DATA_APP_SERVICE)
	{
		// ptr_app->bytes is the security descriptor that packages_getserviceslist builds
		// from the service sid when it reads the services, it is not stored in rules.xml.
		// Validate it before trusting its self-reported length, otherwise a malformed
		// descriptor could make RtlLengthSecurityDescriptor report a length past the
		// buffer, which wfp_byteblob_alloc would then copy out of bounds
		if (ptr_app->bytes && RtlValidSecurityDescriptor (ptr_app->bytes->buffer))
		{
			wfp_byteblob_alloc ((PVOID_PTR)byte_blob, ptr_app->bytes->buffer, RtlLengthSecurityDescriptor (ptr_app->bytes->buffer));

			fwfc[*count].fieldKey = FWPM_CONDITION_ALE_USER_ID;
			fwfc[*count].matchType = FWP_MATCH_EQUAL;
			fwfc[*count].conditionValue.type = FWP_SECURITY_DESCRIPTOR_TYPE;
			fwfc[*count].conditionValue.sd = *byte_blob;

			*count += 1;
		}
		else
		{
			r_log (LOG_LEVEL_ERROR, NULL, TEXT (__FUNCTION__), STATUS_NOT_FOUND, r_obj_getstring (ptr_app->original_path));

			return FALSE;
		}
	}
	else if (ptr_app->type == DATA_APP_UWP) // win8+
	{
		// a SID of a package that is no longer registered for the current user makes
		// FWPM_CONDITION_ALE_PACKAGE_ID reject the filter with STATUS_NOT_FOUND on every apply
		BOOLEAN is_installed = packages_isinstalled (ptr_app);

		if (is_installed && ptr_app->bytes)
		{
			// the sid is used in place, not copied into byte_blob

			fwfc[*count].fieldKey = FWPM_CONDITION_ALE_PACKAGE_ID;
			fwfc[*count].matchType = FWP_MATCH_EQUAL;
			fwfc[*count].conditionValue.type = FWP_SID;
			fwfc[*count].conditionValue.sid = (SID*)ptr_app->bytes->buffer;

			*count += 1;
		}
		else
		{
			if (is_installed)
				r_log (LOG_LEVEL_ERROR, NULL, TEXT (__FUNCTION__), STATUS_NOT_FOUND, r_obj_getstring (ptr_app->original_path));
			else
				*is_packagemissing = packages_isabsent (ptr_app);

			return FALSE;
		}
	}
	else
	{
		status = wfp_getappid (byte_blob, ptr_app);

		if (NT_SUCCESS (status))
		{
			fwfc[*count].fieldKey = FWPM_CONDITION_ALE_APP_ID;
			fwfc[*count].matchType = FWP_MATCH_EQUAL;
			fwfc[*count].conditionValue.type = FWP_BYTE_BLOB_TYPE;
			fwfc[*count].conditionValue.byteBlob = *byte_blob;

			*count += 1;
		}
		else
		{
			if (status != STATUS_OBJECT_NAME_NOT_FOUND && status != STATUS_OBJECT_PATH_NOT_FOUND)
				r_log (LOG_LEVEL_ERROR, NULL, L"FwpmGetAppIdFromFileName", status, r_obj_getstring (ptr_app->original_path));

			return FALSE;
		}
	}

	return TRUE;
}

static VOID wfp_setportrange (
	_Out_ FWP_RANGE0 *range,
	_In_ UINT16 port_low,
	_In_ UINT16 port_high
)
{
	RtlZeroMemory (range, sizeof (FWP_RANGE0));

	range->valueLow.type = FWP_UINT16;
	range->valueLow.uint16 = port_low;

	range->valueHigh.type = FWP_UINT16;
	range->valueHigh.uint16 = port_high;
}

BOOLEAN wfp_createrulefilter (
	_In_ HANDLE engine_handle,
	_In_ ENUM_TYPE_DATA filter_type,
	_In_opt_ LPCWSTR filter_name,
	_In_opt_ ULONG app_hash,
	_In_opt_ PITEM_FILTER_CONFIG filter_config,
	_In_opt_ PR_STRINGREF rule_remote,
	_In_opt_ PR_STRINGREF rule_local,
	_In_ UINT8 weight,
	_In_ FWP_ACTION_TYPE action,
	_In_ UINT32 flags,
	_Inout_opt_ PR_ARRAY guids,
	_Inout_ PBOOLEAN is_packagemissing
)
{
	FWP_V4_ADDR_AND_MASK fwp_addr4_and_mask1, fwp_addr4_and_mask2;
	FWP_V6_ADDR_AND_MASK fwp_addr6_and_mask1, fwp_addr6_and_mask2;
	PR_STRINGREF rules[] = {rule_remote, rule_local};
	ITEM_ADDRESS addresses[2] = {0};
	BOOLEAN has_address[2] = {FALSE, FALSE};
	ADDRESS_FAMILY entry_af[2] = {AF_UNSPEC, AF_UNSPEC};
	FWPM_FILTER_CONDITION0 fwfc[0x08] = {0};
	FWP_RANGE0 fwp_range1, fwp_range2;
	FWP_RANGE0 fwp_portrange1, fwp_portrange2;
	FWP_BYTE_BLOB *byte_blob = NULL;
	PITEM_APP ptr_app = NULL;
	PR_STRING filter_name_v4 = NULL;
	PR_STRING filter_name_v6 = NULL;
	FWP_DIRECTION direction;
	ADDRESS_FAMILY af;
	UINT32 count = 0;
	UINT8 protocol;
	BOOLEAN is_mixedfamily;
	BOOLEAN is_missing;
	BOOLEAN is_success = FALSE;

	if (filter_config)
	{
		direction = filter_config->direction;
		protocol = filter_config->protocol;
		af = filter_config->af;
	}
	else
	{
		direction = FWP_DIRECTION_MAX;
		protocol = 0;
		af = AF_UNSPEC;
	}

	for (ULONG_PTR i = 0; i < RTL_NUMBER_OF (rules); i++)
	{
		if (r_obj_isstringempty (rules[i]))
			continue;

		if (!ruleparse_parserulestring (rules[i], &addresses[i]))
			goto CleanupExit;

		has_address[i] = TRUE;

		if (addresses[i].type == DATA_TYPE_IP)
		{
			if (addresses[i].format == NET_ADDRESS_IPV4)
				entry_af[i] = AF_INET;
			else if (addresses[i].format == NET_ADDRESS_IPV6)
				entry_af[i] = AF_INET6;
			else
				goto CleanupExit;
		}
	}

	// a remote and a local address of different families cannot be one WFP filter: one address condition
	// would end up on the wrong layer and FwpmFilterAdd0 rejects the whole filter. It is installed as one
	// filter per family instead.
	is_mixedfamily = has_address[0] && has_address[1] && entry_af[0] != AF_UNSPEC && entry_af[1] != AF_UNSPEC && entry_af[0] != entry_af[1];

	if (is_mixedfamily && filter_name)
	{
		filter_name_v4 = r_format_string (L"%s IPv4", filter_name);
		filter_name_v6 = r_format_string (L"%s IPv6", filter_name);
	}

	if (app_hash)
	{
		if (!wfp_setappcondition (app_hash, fwfc, &count, &byte_blob, &ptr_app, &is_missing))
		{
			if (is_missing)
			{
				*is_packagemissing = TRUE;
				is_success = TRUE;
			}

			goto CleanupExit;
		}
	}

	if (is_mixedfamily)
	{
		FWPM_FILTER_CONDITION0 fwfc_v4[0x08] = {0};
		FWPM_FILTER_CONDITION0 fwfc_v6[0x08] = {0};
		UINT32 count_v4 = count;
		UINT32 count_v6 = count;

		if (count)
		{
			RtlCopyMemory (fwfc_v4, fwfc, count * sizeof (FWPM_FILTER_CONDITION0));
			RtlCopyMemory (fwfc_v6, fwfc, count * sizeof (FWPM_FILTER_CONDITION0));
		}

		for (ULONG_PTR i = 0; i < RTL_NUMBER_OF (rules); i++)
		{
			FWPM_FILTER_CONDITION0 *target_fwfc;
			UINT32 *target_count;

			if (!has_address[i])
				continue;

			// both entries are DATA_TYPE_IP here (is_mixedfamily requires a resolved entry_af
			// for both, which only IP entries get), so there is no port-only case
			target_fwfc = (entry_af[i] == AF_INET) ? fwfc_v4 : fwfc_v6;
			target_count = (entry_af[i] == AF_INET) ? &count_v4 : &count_v6;

			if (addresses[i].is_range)
			{
				target_fwfc[*target_count].fieldKey = (i == 0) ? FWPM_CONDITION_IP_REMOTE_ADDRESS : FWPM_CONDITION_IP_LOCAL_ADDRESS;
				target_fwfc[*target_count].matchType = FWP_MATCH_RANGE;
				target_fwfc[*target_count].conditionValue.type = FWP_RANGE_TYPE;

				if (i == 0)
				{
					fwp_range1 = addresses[i].range;

					target_fwfc[*target_count].conditionValue.rangeValue = &fwp_range1;
				}
				else
				{
					fwp_range2 = addresses[i].range;

					target_fwfc[*target_count].conditionValue.rangeValue = &fwp_range2;
				}

				*target_count += 1;
			}
			else
			{
				target_fwfc[*target_count].fieldKey = (i == 0) ? FWPM_CONDITION_IP_REMOTE_ADDRESS : FWPM_CONDITION_IP_LOCAL_ADDRESS;
				target_fwfc[*target_count].matchType = FWP_MATCH_EQUAL;

				if (entry_af[i] == AF_INET)
				{
					target_fwfc[*target_count].conditionValue.type = FWP_V4_ADDR_MASK;

					if (i == 0)
					{
						fwp_addr4_and_mask1 = addresses[i].addr4;

						target_fwfc[*target_count].conditionValue.v4AddrMask = &fwp_addr4_and_mask1;
					}
					else
					{
						fwp_addr4_and_mask2 = addresses[i].addr4;

						target_fwfc[*target_count].conditionValue.v4AddrMask = &fwp_addr4_and_mask2;
					}
				}
				else
				{
					target_fwfc[*target_count].conditionValue.type = FWP_V6_ADDR_MASK;

					if (i == 0)
					{
						fwp_addr6_and_mask1 = addresses[i].addr6;

						target_fwfc[*target_count].conditionValue.v6AddrMask = &fwp_addr6_and_mask1;
					}
					else
					{
						fwp_addr6_and_mask2 = addresses[i].addr6;

						target_fwfc[*target_count].conditionValue.v6AddrMask = &fwp_addr6_and_mask2;
					}
				}

				*target_count += 1;
			}

			if (addresses[i].port)
			{
				target_fwfc[*target_count].fieldKey = (i == 0) ? FWPM_CONDITION_IP_REMOTE_PORT : FWPM_CONDITION_IP_LOCAL_PORT;

				if (addresses[i].port_end)
				{
					wfp_setportrange ((i == 0) ? &fwp_portrange1 : &fwp_portrange2, addresses[i].port, addresses[i].port_end);

					target_fwfc[*target_count].matchType = FWP_MATCH_RANGE;
					target_fwfc[*target_count].conditionValue.type = FWP_RANGE_TYPE;
					target_fwfc[*target_count].conditionValue.rangeValue = (i == 0) ? &fwp_portrange1 : &fwp_portrange2;
				}
				else
				{
					target_fwfc[*target_count].matchType = FWP_MATCH_EQUAL;
					target_fwfc[*target_count].conditionValue.type = FWP_UINT16;
					target_fwfc[*target_count].conditionValue.uint16 = addresses[i].port;
				}

				*target_count += 1;
			}
		}

		if (protocol)
		{
			fwfc_v4[count_v4].fieldKey = FWPM_CONDITION_IP_PROTOCOL;
			fwfc_v4[count_v4].matchType = FWP_MATCH_EQUAL;
			fwfc_v4[count_v4].conditionValue.type = FWP_UINT8;
			fwfc_v4[count_v4].conditionValue.uint8 = protocol;

			count_v4 += 1;

			fwfc_v6[count_v6].fieldKey = FWPM_CONDITION_IP_PROTOCOL;
			fwfc_v6[count_v6].matchType = FWP_MATCH_EQUAL;
			fwfc_v6[count_v6].conditionValue.type = FWP_UINT8;
			fwfc_v6[count_v6].conditionValue.uint8 = protocol;

			count_v6 += 1;
		}

		is_success = TRUE;

		if (direction == FWP_DIRECTION_OUTBOUND || direction == FWP_DIRECTION_MAX)
		{
			if (wfp_createfilter (engine_handle, filter_type, filter_name_v4 ? filter_name_v4->buffer : filter_name, fwfc_v4, count_v4, &FWPM_LAYER_ALE_AUTH_CONNECT_V4, NULL, weight, action, flags, guids) != ERROR_SUCCESS)
				is_success = FALSE;

			if (wfp_createfilter (engine_handle, filter_type, filter_name_v6 ? filter_name_v6->buffer : filter_name, fwfc_v6, count_v6, &FWPM_LAYER_ALE_AUTH_CONNECT_V6, NULL, weight, action, flags, guids) != ERROR_SUCCESS)
				is_success = FALSE;
		}

		if (direction == FWP_DIRECTION_INBOUND || direction == FWP_DIRECTION_MAX)
		{
			if (wfp_createfilter (engine_handle, filter_type, filter_name_v4 ? filter_name_v4->buffer : filter_name, fwfc_v4, count_v4, &FWPM_LAYER_ALE_AUTH_RECV_ACCEPT_V4, NULL, weight, action, flags, guids) != ERROR_SUCCESS)
				is_success = FALSE;

			if (wfp_createfilter (engine_handle, filter_type, filter_name_v6 ? filter_name_v6->buffer : filter_name, fwfc_v6, count_v6, &FWPM_LAYER_ALE_AUTH_RECV_ACCEPT_V6, NULL, weight, action, flags, guids) != ERROR_SUCCESS)
				is_success = FALSE;
		}
	}
	else
	{
		for (ULONG_PTR i = 0; i < RTL_NUMBER_OF (rules); i++)
		{
			if (!has_address[i])
				continue;

			if (addresses[i].is_range)
			{
				if (addresses[i].type == DATA_TYPE_PORT)
				{
					fwfc[count].fieldKey = (i == 0) ? FWPM_CONDITION_IP_REMOTE_PORT : FWPM_CONDITION_IP_LOCAL_PORT;
				}
				else
				{
					fwfc[count].fieldKey = (i == 0) ? FWPM_CONDITION_IP_REMOTE_ADDRESS : FWPM_CONDITION_IP_LOCAL_ADDRESS;

					// an address range belongs to one family like a single address does; with af
					// left at AF_UNSPEC an ipv4 range would also go to the ipv6 layers, where
					// FwpmFilterAdd0 rejects it (0x80320027)
					if (addresses[i].format == NET_ADDRESS_IPV4)
					{
						af = AF_INET;
					}
					else if (addresses[i].format == NET_ADDRESS_IPV6)
					{
						af = AF_INET6;
					}
				}

				fwfc[count].matchType = FWP_MATCH_RANGE;
				fwfc[count].conditionValue.type = FWP_RANGE_TYPE;

				if (i == 0)
				{
					fwp_range1 = addresses[i].range;

					fwfc[count].conditionValue.rangeValue = &fwp_range1;
				}
				else
				{
					fwp_range2 = addresses[i].range;

					fwfc[count].conditionValue.rangeValue = &fwp_range2;
				}

				count += 1;
			}
			else
			{
				if (addresses[i].type == DATA_TYPE_PORT)
				{
					fwfc[count].fieldKey = (i == 0) ? FWPM_CONDITION_IP_REMOTE_PORT : FWPM_CONDITION_IP_LOCAL_PORT;
					fwfc[count].matchType = FWP_MATCH_EQUAL;
					fwfc[count].conditionValue.type = FWP_UINT16;
					fwfc[count].conditionValue.uint16 = addresses[i].port;

					count += 1;
				}
				else if (addresses[i].type == DATA_TYPE_IP)
				{
					fwfc[count].fieldKey = (i == 0) ? FWPM_CONDITION_IP_REMOTE_ADDRESS : FWPM_CONDITION_IP_LOCAL_ADDRESS;
					fwfc[count].matchType = FWP_MATCH_EQUAL;

					if (addresses[i].format == NET_ADDRESS_IPV4)
					{
						af = AF_INET;

						fwfc[count].conditionValue.type = FWP_V4_ADDR_MASK;

						if (i == 0)
						{
							fwp_addr4_and_mask1 = addresses[i].addr4;

							fwfc[count].conditionValue.v4AddrMask = &fwp_addr4_and_mask1;
						}
						else
						{
							fwp_addr4_and_mask2 = addresses[i].addr4;

							fwfc[count].conditionValue.v4AddrMask = &fwp_addr4_and_mask2;
						}

						count += 1;
					}
					else if (addresses[i].format == NET_ADDRESS_IPV6)
					{
						af = AF_INET6;

						fwfc[count].conditionValue.type = FWP_V6_ADDR_MASK;

						if (i == 0)
						{
							fwp_addr6_and_mask1 = addresses[i].addr6;

							fwfc[count].conditionValue.v6AddrMask = &fwp_addr6_and_mask1;
						}
						else
						{
							fwp_addr6_and_mask2 = addresses[i].addr6;

							fwfc[count].conditionValue.v6AddrMask = &fwp_addr6_and_mask2;
						}

						count += 1;
					}
					else
					{
						goto CleanupExit; // unreachable: format already validated in the pre-parse pass above
					}
				}
				else
				{
					goto CleanupExit;
				}
			}

			if (addresses[i].type == DATA_TYPE_IP)
			{
				if (addresses[i].port)
				{
					fwfc[count].fieldKey = (i == 0) ? FWPM_CONDITION_IP_REMOTE_PORT : FWPM_CONDITION_IP_LOCAL_PORT;

					if (addresses[i].port_end)
					{
						wfp_setportrange ((i == 0) ? &fwp_portrange1 : &fwp_portrange2, addresses[i].port, addresses[i].port_end);

						fwfc[count].matchType = FWP_MATCH_RANGE;
						fwfc[count].conditionValue.type = FWP_RANGE_TYPE;
						fwfc[count].conditionValue.rangeValue = (i == 0) ? &fwp_portrange1 : &fwp_portrange2;
					}
					else
					{
						fwfc[count].matchType = FWP_MATCH_EQUAL;
						fwfc[count].conditionValue.type = FWP_UINT16;
						fwfc[count].conditionValue.uint16 = addresses[i].port;
					}

					count += 1;
				}
			}
		}

		if (protocol)
		{
			fwfc[count].fieldKey = FWPM_CONDITION_IP_PROTOCOL;
			fwfc[count].matchType = FWP_MATCH_EQUAL;
			fwfc[count].conditionValue.type = FWP_UINT8;
			fwfc[count].conditionValue.uint8 = protocol;

			count += 1;
		}

		is_success = TRUE;

		if (direction == FWP_DIRECTION_OUTBOUND || direction == FWP_DIRECTION_MAX)
		{
			if (af == AF_INET || af == AF_UNSPEC)
			{
				if (wfp_createfilter (engine_handle, filter_type, filter_name, fwfc, count, &FWPM_LAYER_ALE_AUTH_CONNECT_V4, NULL, weight, action, flags, guids) != ERROR_SUCCESS)
					is_success = FALSE;
			}

			if (af == AF_INET6 || af == AF_UNSPEC)
			{
				if (wfp_createfilter (engine_handle, filter_type, filter_name, fwfc, count, &FWPM_LAYER_ALE_AUTH_CONNECT_V6, NULL, weight, action, flags, guids) != ERROR_SUCCESS)
					is_success = FALSE;
			}
		}

		if (direction == FWP_DIRECTION_INBOUND || direction == FWP_DIRECTION_MAX)
		{
			if (af == AF_INET || af == AF_UNSPEC)
			{
				if (wfp_createfilter (engine_handle, filter_type, filter_name, fwfc, count, &FWPM_LAYER_ALE_AUTH_RECV_ACCEPT_V4, NULL, weight, action, flags, guids) != ERROR_SUCCESS)
					is_success = FALSE;
			}

			if (af == AF_INET6 || af == AF_UNSPEC)
			{
				if (wfp_createfilter (engine_handle, filter_type, filter_name, fwfc, count, &FWPM_LAYER_ALE_AUTH_RECV_ACCEPT_V6, NULL, weight, action, flags, guids) != ERROR_SUCCESS)
					is_success = FALSE;
			}
		}
	}

CleanupExit:

	if (filter_name_v4)
		r_obj_dereference (filter_name_v4);

	if (filter_name_v6)
		r_obj_dereference (filter_name_v6);

	if (byte_blob)
		wfp_byteblob_free ((PVOID_PTR)&byte_blob);

	if (ptr_app)
		r_obj_dereference (ptr_app);

	return is_success;
}

// WFP ORs conditions with the same key (the spans in FWPM_CONDITION_IP_REMOTE_ADDRESS) and ANDs
// different keys (app, protocol)
static BOOLEAN wfp_createzonefilter_ex (
	_In_ HANDLE engine_handle,
	_In_ ENUM_TYPE_DATA filter_type,
	_In_opt_ LPCWSTR filter_name,
	_In_reads_opt_ (shared_count) const FWPM_FILTER_CONDITION0 *shared,
	_In_ UINT32 shared_count,
	_In_ FWP_DIRECTION direction,
	_In_ ADDRESS_FAMILY af,
	_In_ PITEM_ZONE ptr_zone,
	_In_ UINT8 weight,
	_In_ FWP_ACTION_TYPE action,
	_In_ UINT32 flags,
	_Inout_opt_ PR_ARRAY guids
)
{
	FWPM_FILTER_CONDITION0 *conditions = NULL;
	FWP_RANGE0 *ranges = NULL;
	PITEM_ZONE_RANGE4 items4;
	PITEM_ZONE_RANGE6 items6;
	UINT32 count;
	ULONG_PTR entries;
	BOOLEAN is_success = TRUE;

	entries = r_obj_getarraysize (ptr_zone->ranges4);

	if (entries && (af == AF_INET || af == AF_UNSPEC))
	{
		items4 = (PITEM_ZONE_RANGE4)r_obj_getarrayitem (ptr_zone->ranges4, 0);

		conditions = (FWPM_FILTER_CONDITION0 *)r_mem_allocate ((shared_count + entries) * sizeof (FWPM_FILTER_CONDITION0));
		ranges = (FWP_RANGE0 *)r_mem_allocate (entries * sizeof (FWP_RANGE0));

		RtlZeroMemory (conditions, (shared_count + entries) * sizeof (FWPM_FILTER_CONDITION0));
		RtlZeroMemory (ranges, entries * sizeof (FWP_RANGE0));

		RtlCopyMemory (conditions, shared, shared_count * sizeof (FWPM_FILTER_CONDITION0));

		count = shared_count;

		for (ULONG_PTR i = 0; i < entries; i += 1)
		{
			ranges[i].valueLow.type = FWP_UINT32;
			ranges[i].valueLow.uint32 = items4[i].low;
			ranges[i].valueHigh.type = FWP_UINT32;
			ranges[i].valueHigh.uint32 = items4[i].high;

			conditions[count].fieldKey = FWPM_CONDITION_IP_REMOTE_ADDRESS;
			conditions[count].matchType = FWP_MATCH_RANGE;
			conditions[count].conditionValue.type = FWP_RANGE_TYPE;
			conditions[count].conditionValue.rangeValue = &ranges[i];

			count += 1;
		}

		if (direction == FWP_DIRECTION_OUTBOUND || direction == FWP_DIRECTION_MAX)
		{
			if (wfp_createfilter (engine_handle, filter_type, filter_name, conditions, count, &FWPM_LAYER_ALE_AUTH_CONNECT_V4, NULL, weight, action, flags, guids) != ERROR_SUCCESS)
				is_success = FALSE;
		}

		if (direction == FWP_DIRECTION_INBOUND || direction == FWP_DIRECTION_MAX)
		{
			if (wfp_createfilter (engine_handle, filter_type, filter_name, conditions, count, &FWPM_LAYER_ALE_AUTH_RECV_ACCEPT_V4, NULL, weight, action, flags, guids) != ERROR_SUCCESS)
				is_success = FALSE;
		}

		SAFE_DELETE_MEMORY (conditions);
		SAFE_DELETE_MEMORY (ranges);
	}

	entries = r_obj_getarraysize (ptr_zone->ranges6);

	if (entries && (af == AF_INET6 || af == AF_UNSPEC))
	{
		items6 = (PITEM_ZONE_RANGE6)r_obj_getarrayitem (ptr_zone->ranges6, 0);

		conditions = (FWPM_FILTER_CONDITION0 *)r_mem_allocate ((shared_count + entries) * sizeof (FWPM_FILTER_CONDITION0));
		ranges = (FWP_RANGE0 *)r_mem_allocate (entries * sizeof (FWP_RANGE0));

		RtlZeroMemory (conditions, (shared_count + entries) * sizeof (FWPM_FILTER_CONDITION0));
		RtlZeroMemory (ranges, entries * sizeof (FWP_RANGE0));

		RtlCopyMemory (conditions, shared, shared_count * sizeof (FWPM_FILTER_CONDITION0));

		count = shared_count;

		for (ULONG_PTR i = 0; i < entries; i += 1)
		{
			// pointing straight into the zone's array: the caller holds a reference to
			// ptr_zone for the whole call, and FwpmFilterAdd0 copies the values out
			ranges[i].valueLow.type = FWP_BYTE_ARRAY16_TYPE;
			ranges[i].valueLow.byteArray16 = (FWP_BYTE_ARRAY16 *)items6[i].low;
			ranges[i].valueHigh.type = FWP_BYTE_ARRAY16_TYPE;
			ranges[i].valueHigh.byteArray16 = (FWP_BYTE_ARRAY16 *)items6[i].high;

			conditions[count].fieldKey = FWPM_CONDITION_IP_REMOTE_ADDRESS;
			conditions[count].matchType = FWP_MATCH_RANGE;
			conditions[count].conditionValue.type = FWP_RANGE_TYPE;
			conditions[count].conditionValue.rangeValue = &ranges[i];

			count += 1;
		}

		if (direction == FWP_DIRECTION_OUTBOUND || direction == FWP_DIRECTION_MAX)
		{
			if (wfp_createfilter (engine_handle, filter_type, filter_name, conditions, count, &FWPM_LAYER_ALE_AUTH_CONNECT_V6, NULL, weight, action, flags, guids) != ERROR_SUCCESS)
				is_success = FALSE;
		}

		if (direction == FWP_DIRECTION_INBOUND || direction == FWP_DIRECTION_MAX)
		{
			if (wfp_createfilter (engine_handle, filter_type, filter_name, conditions, count, &FWPM_LAYER_ALE_AUTH_RECV_ACCEPT_V6, NULL, weight, action, flags, guids) != ERROR_SUCCESS)
				is_success = FALSE;
		}

		SAFE_DELETE_MEMORY (conditions);
		SAFE_DELETE_MEMORY (ranges);
	}

	return is_success;
}

// the field key of an app condition depends on its kind (file: ALE_APP_ID, service: ALE_USER_ID, uwp:
// ALE_PACKAGE_ID); conditions with the same key are OR-ed, different keys AND-ed, so two kinds in one
// filter would never match
#define ZONE_APP_KINDS 3

static ULONG wfp_zoneappkind (
	_In_ const FWPM_FILTER_CONDITION0 *condition
)
{
	if (IsEqualGUID (&condition->fieldKey, &FWPM_CONDITION_ALE_USER_ID))
		return 1;

	if (IsEqualGUID (&condition->fieldKey, &FWPM_CONDITION_ALE_PACKAGE_ID))
		return 2;

	return 0;
}

BOOLEAN wfp_createzonefilter (
	_In_ HANDLE engine_handle,
	_In_ ENUM_TYPE_DATA filter_type,
	_In_opt_ LPCWSTR filter_name,
	_In_opt_ PR_HASHTABLE apps,
	_In_opt_ PITEM_FILTER_CONFIG filter_config,
	_In_ PITEM_ZONE ptr_zone,
	_In_ UINT8 weight,
	_In_ FWP_ACTION_TYPE action,
	_In_ UINT32 flags,
	_Inout_opt_ PR_ARRAY guids,
	_Inout_ PBOOLEAN is_packagemissing
)
{
	FWPM_FILTER_CONDITION0 *kind_conditions[ZONE_APP_KINDS] = {0};
	UINT32 kind_count[ZONE_APP_KINDS] = {0};
	FWPM_FILTER_CONDITION0 protocol_condition = {0};
	FWPM_FILTER_CONDITION0 app_condition;
	FWP_BYTE_BLOB **byte_blobs = NULL;
	PITEM_APP *app_refs = NULL;
	FWP_DIRECTION direction;
	ADDRESS_FAMILY af;
	ULONG_PTR apps_count;
	ULONG_PTR enum_key = 0;
	ULONG_PTR taken = 0;
	ULONG hash_code;
	UINT32 app_count;
	UINT8 protocol;
	ULONG kind;
	BOOLEAN is_missing;
	BOOLEAN is_success = TRUE;

	if (filter_config)
	{
		direction = filter_config->direction;
		protocol = filter_config->protocol;
		af = filter_config->af;
	}
	else
	{
		direction = FWP_DIRECTION_MAX;
		protocol = 0;
		af = AF_UNSPEC;
	}

	if (protocol)
	{
		protocol_condition.fieldKey = FWPM_CONDITION_IP_PROTOCOL;
		protocol_condition.matchType = FWP_MATCH_EQUAL;
		protocol_condition.conditionValue.type = FWP_UINT8;
		protocol_condition.conditionValue.uint8 = protocol;
	}

	apps_count = apps ? r_obj_gethashtablesize (apps) : 0;

	if (!apps_count)
		return wfp_createzonefilter_ex (engine_handle, filter_type, filter_name, &protocol_condition, protocol ? 1 : 0, direction, af, ptr_zone, weight, action, flags, guids);

	// one slot per app plus the protocol, per kind; the blobs and app references back the
	// condition values (sd blob, app id blob, package sid) until the filters are added
	for (ULONG i = 0; i < ZONE_APP_KINDS; i++)
		kind_conditions[i] = (FWPM_FILTER_CONDITION0 *)r_mem_allocate ((apps_count + 1) * sizeof (FWPM_FILTER_CONDITION0));

	byte_blobs = (FWP_BYTE_BLOB **)r_mem_allocate (apps_count * sizeof (FWP_BYTE_BLOB *));
	app_refs = (PITEM_APP *)r_mem_allocate (apps_count * sizeof (PITEM_APP));

	RtlZeroMemory (byte_blobs, apps_count * sizeof (FWP_BYTE_BLOB *));
	RtlZeroMemory (app_refs, apps_count * sizeof (PITEM_APP));

	while (taken < apps_count && r_obj_enumhashtable (apps, NULL, &hash_code, &enum_key))
	{
		RtlZeroMemory (&app_condition, sizeof (app_condition));
		app_count = 0;

		if (!wfp_setappcondition (hash_code, &app_condition, &app_count, &byte_blobs[taken], &app_refs[taken], &is_missing) || !app_count)
		{
			if (is_missing)
				*is_packagemissing = TRUE;
			else
				is_success = FALSE;
		}
		else
		{
			kind = wfp_zoneappkind (&app_condition);
			kind_conditions[kind][kind_count[kind]++] = app_condition;
		}

		// kept even on failure: wfp_setappcondition may hand out a reference before failing
		taken += 1;
	}

	for (ULONG i = 0; i < ZONE_APP_KINDS; i++)
	{
		if (!kind_count[i])
			continue;

		if (protocol)
			kind_conditions[i][kind_count[i]++] = protocol_condition;

		if (!wfp_createzonefilter_ex (engine_handle, filter_type, filter_name, kind_conditions[i], kind_count[i], direction, af, ptr_zone, weight, action, flags, guids))
			is_success = FALSE;
	}

	for (ULONG_PTR i = 0; i < taken; i++)
	{
		if (byte_blobs[i])
			wfp_byteblob_free ((PVOID_PTR)&byte_blobs[i]);

		if (app_refs[i])
			r_obj_dereference (app_refs[i]);
	}

	for (ULONG i = 0; i < ZONE_APP_KINDS; i++)
		r_mem_free (kind_conditions[i]);

	r_mem_free (byte_blobs);
	r_mem_free (app_refs);

	return is_success;
}

static VOID wfp_skipruledividers (
	_Inout_ PR_STRINGREF remaining_part
)
{
	while (remaining_part->length != 0 && remaining_part->buffer[0] == DIVIDER_RULE[0])
	{
		remaining_part->buffer += 1;
		remaining_part->length -= sizeof (WCHAR);
	}
}

// only a list without any entry yields one empty entry, which stands for any address; an empty piece
// between dividers is dropped, so it cannot widen a rule to every address
static VOID wfp_nextruleentry (
	_Inout_ PR_STRINGREF remaining_part,
	_Out_ PR_STRINGREF entry
)
{
	wfp_skipruledividers (remaining_part);

	if (remaining_part->length == 0)
	{
		r_obj_initializestringrefempty (entry);

		return;
	}

	r_str_splitatchar (remaining_part, DIVIDER_RULE[0], entry, remaining_part);

	wfp_skipruledividers (remaining_part);
}

static ADDRESS_FAMILY wfp_getentryfamily (
	_In_ PR_STRINGREF entry
)
{
	ITEM_ADDRESS address = {0};

	if (r_obj_isstringempty (entry))
		return AF_UNSPEC;

	if (!ruleparse_parserulestring (entry, &address) || address.type != DATA_TYPE_IP)
		return AF_UNSPEC;

	if (address.format == NET_ADDRESS_IPV4)
		return AF_INET;

	if (address.format == NET_ADDRESS_IPV6)
		return AF_INET6;

	return AF_UNSPEC;
}

static BOOLEAN wfp_ismixedpair (
	_In_ PR_STRINGREF rule_remote,
	_In_ PR_STRINGREF rule_local
)
{
	ADDRESS_FAMILY af_remote;
	ADDRESS_FAMILY af_local;

	af_remote = wfp_getentryfamily (rule_remote);

	if (af_remote == AF_UNSPEC)
		return FALSE;

	af_local = wfp_getentryfamily (rule_local);

	return af_local != AF_UNSPEC && af_local != af_remote;
}

static BOOLEAN wfp_hassamefamilypair (
	_In_ PR_STRINGREF remote_list,
	_In_ PR_STRINGREF local_list
)
{
	R_STRINGREF remote_remaining_part, local_remaining_part, rule_remote_part, rule_local_part;

	r_obj_initializestringref2 (&remote_remaining_part, remote_list);

	do
	{
		wfp_nextruleentry (&remote_remaining_part, &rule_remote_part);

		r_obj_initializestringref2 (&local_remaining_part, local_list);

		do
		{
			wfp_nextruleentry (&local_remaining_part, &rule_local_part);

			if (!wfp_ismixedpair (&rule_remote_part, &rule_local_part))
				return TRUE;
		}
		while (local_remaining_part.length != 0);
	}
	while (remote_remaining_part.length != 0);

	return FALSE;
}

static BOOLEAN wfp_isrulelisted (
	_In_ PITEM_RULE ptr_rule
)
{
	BOOLEAN is_listed = FALSE;

	r_queuedlock_acquireshared (&lock_rules);

	for (ULONG_PTR i = 0; i < r_obj_getlistsize (g_rules_list) && !is_listed; i++)
		is_listed = (r_obj_getlistitem (g_rules_list, i) == ptr_rule);

	r_queuedlock_releaseshared (&lock_rules);

	return is_listed;
}

typedef BOOLEAN (*PWFP_CREATE_ROUTINE) (
	_In_ HANDLE engine_handle,
	_In_ PR_LIST rules,
	_In_ LPCWSTR file_name,
	_In_ ULONG line,
	_In_ BOOLEAN is_intransact
);

static BOOLEAN wfp_createsinglefilters (
	_In_ PWFP_CREATE_ROUTINE create_routine,
	_Inout_ PR_LIST *queue,
	_In_ HANDLE engine_handle,
	_In_ PR_LIST rules,
	_In_ LPCWSTR file_name,
	_In_ ULONG line
)
{
	PR_LIST single;
	PVOID item;
	BOOLEAN is_success = TRUE;

	for (ULONG_PTR i = 0; i < r_obj_getlistsize (rules); i++)
	{
		item = r_obj_getlistitem (rules, i);

		if (!item)
			continue;

		single = r_obj_createlist (1, NULL);

		r_obj_addlistitem (single, item, NULL);

		if (!create_routine (engine_handle, single, file_name, line, FALSE))
		{
			is_success = FALSE;

			if (s_is_buildnotstarted)
			{
				r_obj_clearlist (single);

				for (ULONG_PTR j = i + 1; j < r_obj_getlistsize (rules); j++)
					r_obj_addlistitem (single, r_obj_getlistitem (rules, j), NULL);

				wfp_retryitems (queue, single);

				r_obj_dereference (single);

				break;
			}
		}

		r_obj_dereference (single);
	}

	return is_success;
}

BOOLEAN wfp_createrulefilters (
	_In_ HANDLE engine_handle,
	_In_ PR_LIST rules,
	_In_ LPCWSTR file_name,
	_In_ ULONG line,
	_In_ BOOLEAN is_intransact
)
{
	R_STRINGREF local_remaining_part, remote_remaining_part, rule_local_part, rule_remote_part;
	R_STRINGREF local_list, remote_list;
	PITEM_RULE ptr_rule;
	PR_STRING rule_name_string;
	PR_STRING rule_zone;
	PR_STRING rule_remote;
	PR_STRING rule_local;
	PR_HASHTABLE rule_apps;
	LPCWSTR rule_name;
	PR_ARRAY guids;
	PR_ARRAY old_counts;
	LPCGUID guid;
	ULONG_PTR enum_key;
	ULONG_PTR count;
	ULONG_PTR offset;
	ULONG hash_code;
	HANDLE session_handle = engine_handle;
	BOOLEAN is_selfmanaged;
	BOOLEAN is_skipmixed;
	BOOLEAN is_onlyunresolved;
	BOOLEAN is_packagemissing;
	BOOLEAN is_split = FALSE;
	BOOLEAN is_txnopen = FALSE;
	BOOLEAN is_txnfailed = FALSE;
	BOOLEAN is_success = TRUE;

	if (r_obj_isempty2 (rules))
		return FALSE;

	// is_selfmanaged decides once whether this call owns lock_apply, lock_transaction and
	// the old-filter cleanup; is_txnopen tracks separately whether the transaction start
	// succeeded. The lock release at the end depends on is_selfmanaged only, so a failed
	// wfp_transact_start cannot leak lock_transaction.
	is_selfmanaged = !is_intransact;

	guids = r_obj_createarray (sizeof (GUID), 0x10, NULL);

	// how many of the merged old guids belonged to each rule (by list index), so a failed
	// commit can hand every rule back the filters that are then still installed
	old_counts = r_obj_createarray (sizeof (ULONG_PTR), r_obj_getlistsize (rules), NULL);

	if (is_selfmanaged)
	{
		// Standalone partial applies and full reapplies share one exclusive gate. A
		// check-then-act on wfp_isfiltersapplying() would race with a full reapply starting
		// right after the check and could orphan the previous kernel filters.
		wfp_setbusy (TRUE);
		r_queuedlock_acquireexclusive (&lock_apply);

		// the filters may have been switched off while this call waited for the lock; without
		// the provider every filter would fail and mark the rule as broken
		if (wfp_isfiltersabsent ())
		{
			for (ULONG_PTR i = 0; i < r_obj_getlistsize (rules); i++)
			{
				ptr_rule = (PITEM_RULE)r_obj_getlistitem (rules, i);

				if (ptr_rule)
					r_obj_cleararray (ptr_rule->guids);
			}

			r_queuedlock_releaseexclusive (&lock_apply);

			wfp_setbusy (FALSE);

			r_obj_dereference (old_counts);
			r_obj_dereference (guids);

			return TRUE;
		}

		// on trial (remote lockout guard) the new filters belong in the dynamic session
		engine_handle = wfp_getfilterhandle (engine_handle);

		for (ULONG_PTR i = 0; i < r_obj_getlistsize (rules); i++)
		{
			ptr_rule = (PITEM_RULE)r_obj_getlistitem (rules, i);

			count = 0;

			if (ptr_rule && !r_obj_isempty2 (ptr_rule->guids))
			{
				count = ptr_rule->guids->count;

				r_obj_addarrayitems (guids, ptr_rule->guids->items, ptr_rule->guids->count);

				r_obj_cleararray (ptr_rule->guids);
			}

			r_obj_addarrayitem (old_counts, &count, NULL);
		}

		if (!r_obj_isempty2 (guids))
		{
			for (ULONG_PTR i = 0; i < r_obj_getarraysize (guids); i++)
			{
				guid = (LPCGUID)r_obj_getarrayitem (guids, i);

				if (guid)
					acl_setfiltersecurity (engine_handle, guid, FALSE, DBG_ARG_VAR);
			}
		}

		r_queuedlock_acquireshared (&lock_transaction);

		is_txnopen = wfp_transact_start_ex (engine_handle, DBG_ARG_VAR, &is_txnfailed);

		s_is_buildnotstarted = is_txnfailed;
	}

	// never a rebuild outside a transaction: without one the old filters would go for good
	// before the new ones are known to come in
	if (!is_txnfailed && !r_obj_isempty2 (guids))
	{
		for (ULONG_PTR i = 0; i < r_obj_getarraysize (guids); i++)
		{
			guid = (LPCGUID)r_obj_getarrayitem (guids, i);

			if (guid)
				wfp_deletefilter (engine_handle, guid, DBG_ARG_VAR);
		}
	}

	for (ULONG_PTR i = 0; !is_txnfailed && i < r_obj_getlistsize (rules); i++)
	{
		ptr_rule = (PITEM_RULE)r_obj_getlistitem (rules, i);

		if (!ptr_rule)
			continue;

		ptr_rule->is_haveerrors = FALSE;
		is_packagemissing = FALSE;

		r_obj_cleararray (ptr_rule->guids);

		// A rule deleted or replaced by a reload meanwhile only loses its old filters: nothing would
		// remove new ones before the next full apply.
		if (!ptr_rule->is_enabled)
			continue;

		if (is_selfmanaged && !wfp_isrulelisted (ptr_rule))
		{
			r_queuedlock_acquireshared (&lock_rules);
			rule_name_string = r_obj_referencesafe (ptr_rule->name);
			r_queuedlock_releaseshared (&lock_rules);

			r_log_v (LOG_LEVEL_INFO, NULL, TEXT (__FUNCTION__), 0, L"%s is no longer in the list, no filters built", r_obj_getstringordefault (rule_name_string, L"<unknown rule>"));

			if (rule_name_string)
				r_obj_dereference (rule_name_string);

			continue;
		}

		// the editor replaces these fields under lock_rules exclusive: own references and a
		// copy of the app set keep them valid through the build below
		r_queuedlock_acquireshared (&lock_rules);

		is_onlyunresolved = rulesfile_hasonlyunresolvedapps (ptr_rule);

		rule_name_string = r_obj_referencesafe (ptr_rule->name);
		rule_zone = r_obj_referencesafe (ptr_rule->zone);
		rule_remote = r_obj_referencesafe (ptr_rule->rule_remote);
		rule_local = r_obj_referencesafe (ptr_rule->rule_local);

		rule_apps = r_obj_createhashtable (sizeof (SHORT), 0x02, NULL);

		enum_key = 0;

		while (ptr_rule->apps && r_obj_enumhashtable (ptr_rule->apps, NULL, &hash_code, &enum_key))
			r_obj_addhashtableitem (rule_apps, hash_code, NULL);

		r_queuedlock_releaseshared (&lock_rules);

		// the rule is limited to apps, but none of them exists now: a filter without an app
		// condition would cover every program
		if (is_onlyunresolved)
		{
			ptr_rule->is_haveerrors = TRUE;

			goto CleanupRule;
		}

		rule_name = r_obj_getstring (rule_name_string);

		if (!r_obj_isstringempty (rule_zone))
		{
			PITEM_ZONE ptr_zone;

			ptr_zone = zone_getitem (&rule_zone->sr);

			if (ptr_zone)
			{
				if (!wfp_createzonefilter (engine_handle, ptr_rule->type, rule_name, r_obj_isempty (rule_apps) ? NULL : rule_apps, &ptr_rule->config, ptr_zone, ptr_rule->weight, ptr_rule->action, 0, ptr_rule->guids, &is_packagemissing))
					ptr_rule->is_haveerrors = TRUE;

				r_obj_dereference (ptr_zone);
			}
			else
			{
				// A missing zone leaves the rule inert. An address-free filter would match beyond that source.
				r_log_v (LOG_LEVEL_INFO, NULL, TEXT (__FUNCTION__), STATUS_NOT_FOUND, L"Zone \"%s\" of rule \"%s\" is not available", rule_zone->buffer, rule_name);
			}

			goto CleanupRule;
		}

		if (!r_obj_isstringempty (rule_remote))
		{
			r_obj_initializestringref2 (&remote_list, &rule_remote->sr);
		}
		else
		{
			r_obj_initializestringrefempty (&remote_list);
		}

		if (!r_obj_isstringempty (rule_local))
		{
			r_obj_initializestringref2 (&local_list, &rule_local->sr);
		}
		else
		{
			r_obj_initializestringrefempty (&local_list);
		}

		// Every remote entry pairs with every local entry, as in the Windows Firewall; an
		// empty list is one empty entry (no condition on that side). A pair with an IPv4 and
		// an IPv6 address can never match and is skipped, unless no pair of the rule shares a
		// family: then wfp_createrulefilter installs it as one filter per family.
		is_skipmixed = wfp_hassamefamilypair (&remote_list, &local_list);

		s_appid_cache = r_obj_createarray (sizeof (WFP_APPID_ENTRY), 0x04, &wfp_appidcache_cleanentry);

		r_obj_initializestringref2 (&remote_remaining_part, &remote_list);

		do
		{
			wfp_nextruleentry (&remote_remaining_part, &rule_remote_part);

			r_obj_initializestringref2 (&local_remaining_part, &local_list);

			do
			{
				wfp_nextruleentry (&local_remaining_part, &rule_local_part);

				if (is_skipmixed && wfp_ismixedpair (&rule_remote_part, &rule_local_part))
					continue;

				if (ptr_rule->is_fordriver)
				{
					if (!wfp_createrulefilter (engine_handle, ptr_rule->type, rule_name, config.ntoskrnl_hash, &ptr_rule->config, &rule_remote_part, &rule_local_part, ptr_rule->weight, ptr_rule->action, 0, ptr_rule->guids, &is_packagemissing))
						ptr_rule->is_haveerrors = TRUE;
				}

				if (ptr_rule->is_forservice)
				{
					if (!wfp_createrulefilter (engine_handle, ptr_rule->type, rule_name, config.svchost_hash, &ptr_rule->config, &rule_remote_part, &rule_local_part, ptr_rule->weight, ptr_rule->action, 0, ptr_rule->guids, &is_packagemissing))
						ptr_rule->is_haveerrors = TRUE;
				}

				if (!r_obj_isempty (rule_apps))
				{
					enum_key = 0;

					while (r_obj_enumhashtable (rule_apps, NULL, &hash_code, &enum_key))
					{
						if ((ptr_rule->is_fordriver || ptr_rule->is_forservice) && rulesfile_issystemhash (hash_code))
							continue;

						if (!wfp_createrulefilter (engine_handle, ptr_rule->type, rule_name, hash_code, &ptr_rule->config, &rule_remote_part, &rule_local_part, ptr_rule->weight, ptr_rule->action, 0, ptr_rule->guids, &is_packagemissing))
							ptr_rule->is_haveerrors = TRUE;
					}
				}
				else
				{
					if (!wfp_createrulefilter (engine_handle, ptr_rule->type, rule_name, 0, &ptr_rule->config, &rule_remote_part, &rule_local_part, ptr_rule->weight, ptr_rule->action, 0, ptr_rule->guids, &is_packagemissing))
						ptr_rule->is_haveerrors = TRUE;
				}
			}
			while (local_remaining_part.length != 0);
		}
		while (remote_remaining_part.length != 0);

		r_obj_clearreference ((PVOID_PTR)&s_appid_cache);

CleanupRule:

		// a missing package only marks the rule in the list
		if (ptr_rule->is_haveerrors)
			is_success = FALSE;
		else if (is_packagemissing)
			ptr_rule->is_haveerrors = TRUE;

		r_obj_dereference (rule_apps);

		if (rule_local)
			r_obj_dereference (rule_local);

		if (rule_remote)
			r_obj_dereference (rule_remote);

		if (rule_zone)
			r_obj_dereference (rule_zone);

		if (rule_name_string)
			r_obj_dereference (rule_name_string);
	}

	if (is_selfmanaged)
	{
		if (is_txnfailed || (is_txnopen && !wfp_transact_commit (engine_handle, DBG_ARG_VAR)))
		{
			// not started or rolled back: none of the new filters exist and the old
			// ones are still installed, so hand each rule its old guids back and flag it
			// instead of letting it look active without a kernel filter
			offset = 0;

			for (ULONG_PTR i = 0; i < r_obj_getlistsize (rules); i++)
			{
				ptr_rule = (PITEM_RULE)r_obj_getlistitem (rules, i);
				count = *(PULONG_PTR)r_obj_getarrayitem (old_counts, i);

				if (ptr_rule)
				{
					r_obj_cleararray (ptr_rule->guids);

					if (count)
						r_obj_addarrayitems (ptr_rule->guids, r_obj_getarrayitem (guids, offset), count);

					if (ptr_rule->is_enabled)
						ptr_rule->is_haveerrors = TRUE;
				}

				offset += count;
			}

			is_success = FALSE;

			// one failed entry takes the healthy ones of the batch with it: each gets its own transaction below
			is_split = !is_txnfailed && s_transaction_failed && r_obj_getlistsize (rules) > 1;

			if (!is_split)
			{
				r_log (LOG_LEVEL_CRITICAL, wfp_gettrayguid (), L"wfp_createrulefilters", STATUS_UNSUCCESSFUL, is_txnfailed ? L"the filter transaction could not start - the previous rule filters stay in place" : L"the filter transaction could not be committed - the previous rule filters stay in place");

				wfp_retryitems (&s_filter_queue_rules, rules);
			}
		}

		for (ULONG_PTR i = 0; i < r_obj_getlistsize (rules); i++)
		{
			ptr_rule = (PITEM_RULE)r_obj_getlistitem (rules, i);

			// also a disabled rule: after a failed commit it owns its old filters again
			if (ptr_rule)
			{
				for (ULONG_PTR j = 0; j < r_obj_getarraysize (ptr_rule->guids); j++)
				{
					guid = (LPCGUID)r_obj_getarrayitem (ptr_rule->guids, j);

					if (guid)
						acl_setfiltersecurity (engine_handle, guid, TRUE, DBG_ARG_VAR);
				}
			}
		}

		// lock_transaction was acquired above whenever is_selfmanaged is TRUE, whatever
		// is_txnopen ended up as, so the release must not depend on is_txnopen
		r_queuedlock_releaseshared (&lock_transaction);
		r_queuedlock_releaseexclusive (&lock_apply);
		wfp_setbusy (FALSE);
	}

	r_obj_dereference (old_counts);
	r_obj_dereference (guids);

	if (is_split)
		return wfp_createsinglefilters (&wfp_createrulefilters, &s_filter_queue_rules, session_handle, rules, file_name, line);

	return is_success;
}

// the rule trial in remoteguard.c reverts from a thread pool timer while the ui thread may be stuck.
// The rules are switched off already, so a rebuild from the filter queue removes what could not be
// removed here.
BOOLEAN wfp_removerulefilters (
	_In_ HANDLE engine_handle,
	_In_ PR_LIST rules
)
{
	PITEM_RULE ptr_rule;
	PR_ARRAY guids;
	LPCGUID guid;
	BOOLEAN is_success;

	guids = r_obj_createarray (sizeof (GUID), 0x10, NULL);

	wfp_setbusy (TRUE);
	r_queuedlock_acquireexclusive (&lock_apply);

	engine_handle = wfp_getfilterhandle (engine_handle);

	for (ULONG_PTR i = 0; i < r_obj_getlistsize (rules); i++)
	{
		ptr_rule = (PITEM_RULE)r_obj_getlistitem (rules, i);

		if (!ptr_rule || r_obj_isempty2 (ptr_rule->guids))
			continue;

		r_obj_addarrayitems (guids, ptr_rule->guids->items, ptr_rule->guids->count);
	}

	for (ULONG_PTR i = 0; i < r_obj_getarraysize (guids); i++)
	{
		guid = (LPCGUID)r_obj_getarrayitem (guids, i);

		if (guid)
			acl_setfiltersecurity (engine_handle, guid, FALSE, DBG_ARG);
	}

	r_queuedlock_acquireshared (&lock_transaction);

	is_success = wfp_transact_start (engine_handle, DBG_ARG);

	if (is_success)
	{
		for (ULONG_PTR i = 0; i < r_obj_getarraysize (guids); i++)
		{
			guid = (LPCGUID)r_obj_getarrayitem (guids, i);

			if (guid)
				wfp_deletefilter (engine_handle, guid, DBG_ARG);
		}

		is_success = wfp_transact_commit (engine_handle, DBG_ARG);
	}

	if (is_success)
	{
		for (ULONG_PTR i = 0; i < r_obj_getlistsize (rules); i++)
		{
			ptr_rule = (PITEM_RULE)r_obj_getlistitem (rules, i);

			if (ptr_rule)
				r_obj_cleararray (ptr_rule->guids);
		}
	}
	else
	{
		for (ULONG_PTR i = 0; i < r_obj_getarraysize (guids); i++)
		{
			guid = (LPCGUID)r_obj_getarrayitem (guids, i);

			if (guid)
				acl_setfiltersecurity (engine_handle, guid, TRUE, DBG_ARG);
		}
	}

	r_queuedlock_releaseshared (&lock_transaction);
	r_queuedlock_releaseexclusive (&lock_apply);
	wfp_setbusy (FALSE);

	if (!is_success)
		wfp_retryitems (&s_filter_queue_rules, rules);

	r_obj_dereference (guids);

	return is_success;
}

BOOLEAN wfp_createappfilters (
	_In_ HANDLE engine_handle,
	_In_ PR_LIST rules,
	_In_ LPCWSTR file_name,
	_In_ ULONG line,
	_In_ BOOLEAN is_intransact
)
{
	PITEM_APP ptr_app;
	PR_STRING string;
	PR_ARRAY guids;
	PR_ARRAY old_counts;
	PR_ARRAY old_errors;
	LPCGUID guid;
	ULONG_PTR count;
	ULONG_PTR offset;
	HANDLE session_handle = engine_handle;
	BOOLEAN was_haveerrors;
	BOOLEAN is_packagemissing;
	BOOLEAN is_selfmanaged;
	BOOLEAN is_split = FALSE;
	BOOLEAN is_txnopen = FALSE;
	BOOLEAN is_txnfailed = FALSE;
	BOOLEAN is_success = TRUE;

	if (r_obj_isempty2 (rules))
		return FALSE;

	is_selfmanaged = !is_intransact;

	guids = r_obj_createarray (sizeof (GUID), 0x10, NULL);

	// per list index: how many of the merged old guids belonged to that app
	old_counts = r_obj_createarray (sizeof (ULONG_PTR), r_obj_getlistsize (rules), NULL);

	// per list index: whether the app was marked as failed before this build
	old_errors = r_obj_createarray (sizeof (BOOLEAN), r_obj_getlistsize (rules), NULL);

	if (is_selfmanaged)
	{
		wfp_setbusy (TRUE);
		r_queuedlock_acquireexclusive (&lock_apply);

		// the filters may have been switched off while this call waited for the lock
		if (wfp_isfiltersabsent ())
		{
			for (ULONG_PTR i = 0; i < r_obj_getlistsize (rules); i++)
			{
				ptr_app = (PITEM_APP)r_obj_getlistitem (rules, i);

				if (ptr_app)
					r_obj_cleararray (ptr_app->guids);
			}

			r_queuedlock_releaseexclusive (&lock_apply);

			wfp_setbusy (FALSE);

			r_obj_dereference (old_errors);
			r_obj_dereference (old_counts);
			r_obj_dereference (guids);

			return TRUE;
		}

		// on trial (remote lockout guard) the new filters belong in the dynamic session
		engine_handle = wfp_getfilterhandle (engine_handle);

		for (ULONG_PTR i = 0; i < r_obj_getlistsize (rules); i++)
		{
			ptr_app = (PITEM_APP)r_obj_getlistitem (rules, i);

			count = 0;

			if (ptr_app && !r_obj_isempty (ptr_app->guids))
			{
				count = ptr_app->guids->count;

				r_obj_addarrayitems (guids, ptr_app->guids->items, ptr_app->guids->count);

				r_obj_cleararray (ptr_app->guids);
			}

			r_obj_addarrayitem (old_counts, &count, NULL);
		}

		for (ULONG_PTR i = 0; i < r_obj_getarraysize (guids); i++)
		{
			guid = (LPCGUID)r_obj_getarrayitem (guids, i);

			if (guid)
				acl_setfiltersecurity (engine_handle, guid, FALSE, DBG_ARG_VAR);
		}

		r_queuedlock_acquireshared (&lock_transaction);

		is_txnopen = wfp_transact_start_ex (engine_handle, DBG_ARG_VAR, &is_txnfailed);

		s_is_buildnotstarted = is_txnfailed;
	}

	// no rebuild outside a transaction: without one the old filters would go before the new ones come in
	for (ULONG_PTR i = 0; !is_txnfailed && i < r_obj_getarraysize (guids); i++)
	{
		guid = (LPCGUID)r_obj_getarrayitem (guids, i);

		if (guid)
			wfp_deletefilter (engine_handle, guid, DBG_ARG_VAR);
	}

	for (ULONG_PTR i = 0; i < r_obj_getlistsize (rules); i++)
	{
		ptr_app = (PITEM_APP)r_obj_getlistitem (rules, i);

		// the mark of an earlier failed build goes with the filters it is about
		was_haveerrors = ptr_app ? !!ptr_app->is_haveerrors : FALSE;

		r_obj_addarrayitem (old_errors, &was_haveerrors, NULL);

		if (!ptr_app || is_txnfailed)
			continue;

		ptr_app->is_haveerrors = FALSE;

		if (!ptr_app->is_enabled)
			continue;

		if (is_selfmanaged && !rulesfile_isapplisted (ptr_app))
		{
			r_log_v (LOG_LEVEL_INFO, NULL, TEXT (__FUNCTION__), 0, L"%s is no longer in the list, no filters built", r_obj_getstringordefault (ptr_app->original_path, L"<unknown app>"));
		}
		else
		{
			string = appinfo_getdisplayname (ptr_app);
			is_packagemissing = FALSE;

			if (!wfp_createrulefilter (engine_handle, ptr_app->type, r_obj_getstringordefault (string, L"<unknown app>"), ptr_app->app_hash, NULL, NULL, NULL, FWW_APP, FWP_ACTION_PERMIT, 0, ptr_app->guids, &is_packagemissing))
			{
				ptr_app->is_haveerrors = TRUE;
				is_success = FALSE;
			}
			else if (is_packagemissing)
			{
				ptr_app->is_haveerrors = TRUE;
			}

			if (string)
				r_obj_dereference (string);
		}
	}

	if (is_selfmanaged)
	{
		if (is_txnfailed || (is_txnopen && !wfp_transact_commit (engine_handle, DBG_ARG_VAR)))
		{
			// not started or rolled back: the new filters do not exist and the old ones are still installed,
			// so give every app its old guids back and flag the enabled ones
			offset = 0;

			for (ULONG_PTR i = 0; i < r_obj_getlistsize (rules); i++)
			{
				ptr_app = (PITEM_APP)r_obj_getlistitem (rules, i);
				count = *(PULONG_PTR)r_obj_getarrayitem (old_counts, i);

				if (ptr_app)
				{
					r_obj_cleararray (ptr_app->guids);

					if (count)
						r_obj_addarrayitems (ptr_app->guids, r_obj_getarrayitem (guids, offset), count);

					if (ptr_app->is_enabled)
						ptr_app->is_haveerrors = TRUE;
				}

				offset += count;
			}

			is_success = FALSE;

			is_split = !is_txnfailed && s_transaction_failed && r_obj_getlistsize (rules) > 1;

			if (!is_split)
			{
				r_log (LOG_LEVEL_CRITICAL, wfp_gettrayguid (), L"wfp_createappfilters", STATUS_UNSUCCESSFUL, is_txnfailed ? L"the filter transaction could not start - the previous app filters stay in place" : L"the filter transaction could not be committed - the previous app filters stay in place");

				wfp_retryitems (&s_filter_queue_apps, rules);
			}
		}

		for (ULONG_PTR i = 0; i < r_obj_getlistsize (rules); i++)
		{
			ptr_app = (PITEM_APP)r_obj_getlistitem (rules, i);

			if (ptr_app)
			{
				for (ULONG_PTR j = 0; j < r_obj_getarraysize (ptr_app->guids); j++)
				{
					guid = (LPCGUID)r_obj_getarrayitem (ptr_app->guids, j);

					if (guid)
						acl_setfiltersecurity (engine_handle, guid, TRUE, DBG_ARG_VAR);
				}
			}
		}

		// released whenever is_selfmanaged acquired it above, whatever is_txnopen is
		r_queuedlock_releaseshared (&lock_transaction);
		r_queuedlock_releaseexclusive (&lock_apply);
		wfp_setbusy (FALSE);

		wfp_lockdown_refresh ();

		// the row of an app whose mark changed is drawn again on the ui thread (a full apply
		// cleared every mark before, in wfp_clearfilter_ids)
		for (ULONG_PTR i = 0; i < r_obj_getlistsize (rules); i++)
		{
			ptr_app = (PITEM_APP)r_obj_getlistitem (rules, i);

			if (ptr_app && !!ptr_app->is_haveerrors != *(PBOOLEAN)r_obj_getarrayitem (old_errors, i))
				events_post (WM_MODEL_APPS, MODEL_CHANGE_CHANGED, ptr_app->app_hash);
		}
	}

	r_obj_dereference (old_errors);
	r_obj_dereference (old_counts);
	r_obj_dereference (guids);

	if (is_split)
		return wfp_createsinglefilters (&wfp_createappfilters, &s_filter_queue_apps, session_handle, rules, file_name, line);

	return is_success;
}

static R_QUEUED_LOCK lock_filterqueue = PR_QUEUED_LOCK_INIT;

// under lock_filterqueue
static PTP_TIMER s_filter_queue_timer = NULL;
static ULONG64 s_filter_queue_due = 0; // tick count, 0 while no timer is set
static BOOLEAN s_is_retryarmed = FALSE; // the timer was set by wfp_armretry
static BOOLEAN s_is_filterqueueclosed = FALSE;

// after a full apply or removal: nothing is left of what failed before. The caller holds lock_apply.
static VOID wfp_forgetfailures ()
{
	r_obj_clearreference ((PVOID_PTR)&s_pending_filter_deletes);
	r_obj_clearreference ((PVOID_PTR)&s_pending_trial_deletes);

	wfp_updatedeletepending ();

	_InterlockedExchange (&s_filter_failed_rounds, 0);
}

static VOID wfp_flushqueuedfilters_locked ()
{
	PR_LIST apps_todo;
	PR_LIST rules_todo;
	PR_ARRAY guids;

	r_queuedlock_acquireexclusive (&lock_filterqueue);

	apps_todo = s_filter_queue_apps;
	rules_todo = s_filter_queue_rules;

	s_filter_queue_apps = NULL;
	s_filter_queue_rules = NULL;

	r_queuedlock_releaseexclusive (&lock_filterqueue);

	if (apps_todo)
	{
		if (!wfp_isfiltersabsent ())
			wfp_createappfilters (wfp_getenginehandle (), apps_todo, DBG_ARG, FALSE);

		for (ULONG_PTR i = 0; i < r_obj_getlistsize (apps_todo); i++)
		{
			PITEM_APP ptr_app = (PITEM_APP)r_obj_getlistitem (apps_todo, i);

			if (ptr_app)
				r_obj_dereference (ptr_app);
		}

		r_obj_dereference (apps_todo);
	}

	if (rules_todo)
	{
		if (!wfp_isfiltersabsent ())
			wfp_createrulefilters (wfp_getenginehandle (), rules_todo, DBG_ARG, FALSE);

		for (ULONG_PTR i = 0; i < r_obj_getlistsize (rules_todo); i++)
		{
			PITEM_RULE ptr_rule = (PITEM_RULE)r_obj_getlistitem (rules_todo, i);

			if (ptr_rule)
				r_obj_dereference (ptr_rule);
		}

		r_obj_dereference (rules_todo);
	}

	if (s_is_deletepending)
	{
		guids = r_obj_createarray (sizeof (GUID), 1, NULL);

		wfp_setbusy (TRUE);
		r_queuedlock_acquireexclusive (&lock_apply);

		if (wfp_isfiltersabsent ())
			wfp_forgetfailures ();
		else
			wfp_deletefilters_locked (wfp_getenginehandle (), guids, DBG_ARG);

		r_queuedlock_releaseexclusive (&lock_apply);
		wfp_setbusy (FALSE);

		r_obj_dereference (guids);
	}

	r_queuedlock_acquireshared (&lock_filterqueue);

	if (!s_filter_queue_apps && !s_filter_queue_rules && !s_is_deletepending)
		_InterlockedExchange (&s_filter_failed_rounds, 0);

	r_queuedlock_releaseshared (&lock_filterqueue);
}

static VOID NTAPI wfp_filterqueue_timercallback (
	_Inout_ PTP_CALLBACK_INSTANCE instance,
	_Inout_opt_ PVOID context,
	_Inout_ PTP_TIMER timer
)
{
	UNREFERENCED_PARAMETER (instance);
	UNREFERENCED_PARAMETER (context);
	UNREFERENCED_PARAMETER (timer);

	r_queuedlock_acquireexclusive (&lock_filterqueue);
	s_filter_queue_due = 0;
	s_is_retryround = s_is_retryarmed;
	r_queuedlock_releaseexclusive (&lock_filterqueue);

	wfp_flushqueuedfilters_locked ();

	s_is_retryround = FALSE;
}

// the caller holds lock_filterqueue
static BOOLEAN wfp_filterqueue_settimer_locked (
	_In_ ULONG msec
)
{
	PTP_TIMER timer;

	if (s_is_filterqueueclosed)
		return FALSE;

	timer = r_threadpooltimer_ensure (&s_filter_queue_timer, &wfp_filterqueue_timercallback, NULL);

	if (!timer)
		return FALSE;

	s_filter_queue_due = GetTickCount64 () + msec;
	s_is_retryarmed = FALSE;

	r_threadpooltimer_arm (timer, -max ((LONGLONG)msec * 10000, 1)); // relative, 100ns units

	return TRUE;
}

static BOOLEAN wfp_filterqueue_settimer (
	_In_ ULONG msec
)
{
	BOOLEAN is_success;

	r_queuedlock_acquireexclusive (&lock_filterqueue);
	is_success = wfp_filterqueue_settimer_locked (msec);
	r_queuedlock_releaseexclusive (&lock_filterqueue);

	return is_success;
}

static VOID wfp_filterqueue_resettimer ()
{
	if (!wfp_filterqueue_settimer (WFP_FILTER_QUEUE_DEBOUNCE_MSEC))
		wfp_flushqueuedfilters_locked ();
}

VOID wfp_flushqueuedfilters_soon ()
{
	// without a timer the queue has been applied already (wfp_filterqueue_resettimer)
	wfp_filterqueue_settimer (0);
}

// A round that is due earlier stays and takes the failed items along; several failures of one round
// count once.
static VOID wfp_armretry ()
{
	ULONG rounds;
	ULONG delay;

	r_queuedlock_acquireexclusive (&lock_filterqueue);

	rounds = wfp_getfailedrounds ((ULONG)s_filter_failed_rounds, s_is_retryround);
	delay = wfp_getretrydelay (rounds);

	if (!s_filter_queue_due || s_filter_queue_due > GetTickCount64 () + delay)
	{
		if (wfp_filterqueue_settimer_locked (delay))
		{
			s_is_retryarmed = TRUE;

			_InterlockedExchange (&s_filter_failed_rounds, (LONG)rounds);
		}
	}

	r_queuedlock_releaseexclusive (&lock_filterqueue);
}

static VOID wfp_addqueueitem (
	_Inout_ PR_LIST *queue,
	_In_ PVOID item
)
{
	BOOLEAN is_queued = FALSE;

	r_queuedlock_acquireexclusive (&lock_filterqueue);

	if (!*queue)
		*queue = r_obj_createlist (0x04, NULL);

	for (ULONG_PTR i = 0; i < r_obj_getlistsize (*queue); i++)
	{
		if (r_obj_getlistitem (*queue, i) == item)
		{
			is_queued = TRUE;
			break;
		}
	}

	if (!is_queued)
		r_obj_addlistitem (*queue, r_obj_reference (item), NULL);

	r_queuedlock_releaseexclusive (&lock_filterqueue);
}

static VOID wfp_retryitems (
	_Inout_ PR_LIST *queue,
	_In_ PR_LIST items
)
{
	PVOID item;

	for (ULONG_PTR i = 0; i < r_obj_getlistsize (items); i++)
	{
		item = r_obj_getlistitem (items, i);

		if (item)
			wfp_addqueueitem (queue, item);
	}

	wfp_armretry ();
}

VOID wfp_queueappfilters (
	_In_ PITEM_APP ptr_app
)
{
	wfp_addqueueitem (&s_filter_queue_apps, ptr_app);

	wfp_filterqueue_resettimer ();
}

VOID wfp_queuerulefilters (
	_In_ PITEM_RULE ptr_rule
)
{
	wfp_addqueueitem (&s_filter_queue_rules, ptr_rule);

	wfp_filterqueue_resettimer ();
}

VOID wfp_flushqueuedfilters ()
{
	r_queuedlock_acquireexclusive (&lock_filterqueue);
	s_filter_queue_due = 0;
	r_threadpooltimer_cancel (s_filter_queue_timer);
	r_queuedlock_releaseexclusive (&lock_filterqueue);

	wfp_flushqueuedfilters_locked ();
}

VOID wfp_destroyfilterqueuetimer ()
{
	r_queuedlock_acquireexclusive (&lock_filterqueue);
	s_is_filterqueueclosed = TRUE;
	r_queuedlock_releaseexclusive (&lock_filterqueue);

	// not under the lock: this waits for a running callback, which takes it
	r_threadpooltimer_destroy (&s_filter_queue_timer);
}

BOOLEAN wfp_createglobalfilters (
	_In_ HANDLE engine_handle,
	_In_ LPCWSTR file_name,
	_In_ ULONG line,
	_In_ BOOLEAN is_intransact
)
{
	R_STRINGREF loopback_list[] = {
		PR_STRINGREF_INIT (L"0.0.0.0/8"),
		PR_STRINGREF_INIT (L"10.0.0.0/8"),
		PR_STRINGREF_INIT (L"100.64.0.0/10"),
		PR_STRINGREF_INIT (L"127.0.0.0/8"),
		PR_STRINGREF_INIT (L"169.254.0.0/16"),
		PR_STRINGREF_INIT (L"172.16.0.0/12"),
		PR_STRINGREF_INIT (L"192.0.0.0/24"),
		PR_STRINGREF_INIT (L"192.0.2.0/24"),
		PR_STRINGREF_INIT (L"192.88.99.0/24"),
		PR_STRINGREF_INIT (L"192.168.0.0/16"),
		PR_STRINGREF_INIT (L"198.18.0.0/15"),
		PR_STRINGREF_INIT (L"198.51.100.0/24"),
		PR_STRINGREF_INIT (L"203.0.113.0/24"),
		PR_STRINGREF_INIT (L"224.0.0.0/4"),
		PR_STRINGREF_INIT (L"240.0.0.0/4"),
		PR_STRINGREF_INIT (L"255.255.255.255/32"),
		PR_STRINGREF_INIT (L"[::]/0"),
		PR_STRINGREF_INIT (L"[::]/128"),
		PR_STRINGREF_INIT (L"[::1]/128"),
		PR_STRINGREF_INIT (L"[::FFFF:0:0]/96"),
		PR_STRINGREF_INIT (L"[::FFFF:0:0:0]/96"),
		PR_STRINGREF_INIT (L"[64:FF9B::]/96"),
		PR_STRINGREF_INIT (L"[100::]/64"),
		PR_STRINGREF_INIT (L"[2001::]/32"),
		PR_STRINGREF_INIT (L"[2001:20::]/28"),
		PR_STRINGREF_INIT (L"[2001:DB8::]/32"),
		PR_STRINGREF_INIT (L"[2002::]/16"),
		PR_STRINGREF_INIT (L"[FC00::]/7"),
		PR_STRINGREF_INIT (L"[FE80::]/10"),
		PR_STRINGREF_INIT (L"[FF00::]/8")
	};

	FWPM_FILTER_CONDITION0 fwfc[0x04] = {0};
	ITEM_ADDRESS address;
	PR_ARRAY old_ids = NULL;
	LPCGUID guid;
	FWP_ACTION_TYPE action;
	BOOLEAN is_outboundblocked;
	BOOLEAN is_selfmanaged;
	BOOLEAN is_txnopen = FALSE;
	BOOLEAN is_txnfailed = FALSE;
	BOOLEAN is_success = TRUE;

	is_selfmanaged = !is_intransact;

	if (is_selfmanaged)
	{
		wfp_setbusy (TRUE);
		r_queuedlock_acquireexclusive (&lock_apply);

		// the filters may have been switched off while this call waited for the lock
		if (wfp_isfiltersabsent ())
		{
			r_obj_cleararray (g_filter_ids);

			r_queuedlock_releaseexclusive (&lock_apply);

			wfp_setbusy (FALSE);

			return TRUE;
		}

		// on trial (remote lockout guard) the new filters belong in the dynamic session
		engine_handle = wfp_getfilterhandle (engine_handle);

		if (!r_obj_isempty (g_filter_ids))
		{
			for (ULONG_PTR i = 0; i < r_obj_getarraysize (g_filter_ids); i++)
			{
				guid = (LPCGUID)r_obj_getarrayitem (g_filter_ids, i);

				if (guid)
					acl_setfiltersecurity (engine_handle, guid, FALSE, DBG_ARG_VAR);
			}

			// kept so a failed commit can restore the ids of the filters that stay installed
			old_ids = r_obj_createarray (sizeof (GUID), g_filter_ids->count, NULL);

			r_obj_addarrayitems (old_ids, g_filter_ids->items, g_filter_ids->count);
		}

		r_queuedlock_acquireshared (&lock_transaction);

		is_txnopen = wfp_transact_start_ex (engine_handle, DBG_ARG_VAR, &is_txnfailed);
	}

	// no rebuild outside a transaction: the installed internal filters and their ids stay as they are
	if (is_txnfailed)
		goto CommitExit;

	if (!r_obj_isempty (g_filter_ids))
	{
		for (ULONG_PTR i = 0; i < r_obj_getarraysize (g_filter_ids); i++)
		{
			guid = (LPCGUID)r_obj_getarrayitem (g_filter_ids, i);

			if (guid)
				wfp_deletefilter (engine_handle, guid, DBG_ARG_VAR);
		}

		r_obj_cleararray (g_filter_ids);
	}

	if (r_config_getboolean (CFG_ALLOW_LOOPBACK_CONNECTIONS, TRUE, NULL))
	{
		fwfc[0].fieldKey = FWPM_CONDITION_FLAGS;
		fwfc[0].matchType = FWP_MATCH_FLAGS_ALL_SET;
		fwfc[0].conditionValue.type = FWP_UINT32;
		fwfc[0].conditionValue.uint32 = FWP_CONDITION_FLAG_IS_LOOPBACK;

		fwfc[0].matchType = FWP_MATCH_FLAGS_ANY_SET;
		fwfc[0].conditionValue.uint32 |= FWP_CONDITION_FLAG_IS_APPCONTAINER_LOOPBACK;

		if (wfp_createfilter (engine_handle, DATA_FILTER_GENERAL, FWN_LOOPBACK, fwfc, 1, &FWPM_LAYER_ALE_AUTH_CONNECT_V4, NULL, FWW_IMPORTANT, FWP_ACTION_PERMIT, 0, g_filter_ids) != ERROR_SUCCESS)
			is_success = FALSE;

		if (wfp_createfilter (engine_handle, DATA_FILTER_GENERAL, FWN_LOOPBACK, fwfc, 1, &FWPM_LAYER_ALE_AUTH_CONNECT_V6, NULL, FWW_IMPORTANT, FWP_ACTION_PERMIT, 0, g_filter_ids) != ERROR_SUCCESS)
			is_success = FALSE;

		if (wfp_createfilter (engine_handle, DATA_FILTER_GENERAL, FWN_LOOPBACK, fwfc, 1, &FWPM_LAYER_ALE_AUTH_RECV_ACCEPT_V4, NULL, FWW_IMPORTANT, FWP_ACTION_PERMIT, 0, g_filter_ids) != ERROR_SUCCESS)
			is_success = FALSE;

		if (wfp_createfilter (engine_handle, DATA_FILTER_GENERAL, FWN_LOOPBACK, fwfc, 1, &FWPM_LAYER_ALE_AUTH_RECV_ACCEPT_V6, NULL, FWW_IMPORTANT, FWP_ACTION_PERMIT, 0, g_filter_ids) != ERROR_SUCCESS)
			is_success = FALSE;

		for (ULONG_PTR i = 0; i < RTL_NUMBER_OF (loopback_list); i++)
		{
			if (!ruleparse_parserulestring (&loopback_list[i], &address))
				continue;

			fwfc[1].matchType = FWP_MATCH_EQUAL;

			if (address.format == NET_ADDRESS_IPV4)
			{
				fwfc[1].conditionValue.type = FWP_V4_ADDR_MASK;
				fwfc[1].conditionValue.v4AddrMask = &address.addr4;

				fwfc[1].fieldKey = FWPM_CONDITION_IP_REMOTE_ADDRESS;

				if (wfp_createfilter (engine_handle, DATA_FILTER_GENERAL, FWN_LOOPBACK, fwfc, 2, &FWPM_LAYER_ALE_AUTH_CONNECT_V4, NULL, FWW_IMPORTANT, FWP_ACTION_PERMIT, 0, g_filter_ids) != ERROR_SUCCESS)
					is_success = FALSE;

				fwfc[1].fieldKey = FWPM_CONDITION_IP_LOCAL_ADDRESS;

				if (wfp_createfilter (engine_handle, DATA_FILTER_GENERAL, FWN_LOOPBACK, fwfc, 2, &FWPM_LAYER_ALE_AUTH_RECV_ACCEPT_V4, NULL, FWW_IMPORTANT, FWP_ACTION_PERMIT, 0, g_filter_ids) != ERROR_SUCCESS)
					is_success = FALSE;
			}
			else if (address.format == NET_ADDRESS_IPV6)
			{
				fwfc[1].conditionValue.type = FWP_V6_ADDR_MASK;
				fwfc[1].conditionValue.v6AddrMask = &address.addr6;

				fwfc[1].fieldKey = FWPM_CONDITION_IP_REMOTE_ADDRESS;

				if (wfp_createfilter (engine_handle, DATA_FILTER_GENERAL, FWN_LOOPBACK, fwfc, 2, &FWPM_LAYER_ALE_AUTH_CONNECT_V6, NULL, FWW_IMPORTANT, FWP_ACTION_PERMIT, 0, g_filter_ids) != ERROR_SUCCESS)
					is_success = FALSE;

				fwfc[1].fieldKey = FWPM_CONDITION_IP_LOCAL_ADDRESS;

				if (wfp_createfilter (engine_handle, DATA_FILTER_GENERAL, FWN_LOOPBACK, fwfc, 2, &FWPM_LAYER_ALE_AUTH_RECV_ACCEPT_V6, NULL, FWW_IMPORTANT, FWP_ACTION_PERMIT, 0, g_filter_ids) != ERROR_SUCCESS)
					is_success = FALSE;
			}
			else
			{
			}
		}
	}

	if (r_config_getboolean (CFG_ALLOW_IPV6, TRUE, NULL))
	{
		fwfc[0].fieldKey = FWPM_CONDITION_IP_PROTOCOL;
		fwfc[0].matchType = FWP_MATCH_EQUAL;
		fwfc[0].conditionValue.type = FWP_UINT8;
		fwfc[0].conditionValue.uint8 = IPPROTO_IPV6; // ipv6 header

		if (wfp_createfilter (engine_handle, DATA_FILTER_GENERAL, L"Allow6to4", fwfc, 1, &FWPM_LAYER_ALE_AUTH_RECV_ACCEPT_V4, NULL, FWW_IMPORTANT, FWP_ACTION_PERMIT, 0, g_filter_ids) != ERROR_SUCCESS)
			is_success = FALSE;

		// on ale layers the icmp type field is the local port for tcp and udp, so the protocol is required
		fwfc[0].fieldKey = FWPM_CONDITION_IP_PROTOCOL;
		fwfc[0].matchType = FWP_MATCH_EQUAL;
		fwfc[0].conditionValue.type = FWP_UINT8;
		fwfc[0].conditionValue.uint8 = IPPROTO_ICMPV6;

		fwfc[1].fieldKey = FWPM_CONDITION_ICMP_TYPE;
		fwfc[1].matchType = FWP_MATCH_EQUAL;
		fwfc[1].conditionValue.type = FWP_UINT16;
		fwfc[1].conditionValue.uint16 = 0x85; // router solicitation

		if (wfp_createfilter (engine_handle, DATA_FILTER_GENERAL, L"AllowIcmpV6Type133", fwfc, 2, &FWPM_LAYER_ALE_AUTH_RECV_ACCEPT_V6, NULL, FWW_IMPORTANT, FWP_ACTION_PERMIT, 0, g_filter_ids) != ERROR_SUCCESS)
			is_success = FALSE;

		fwfc[1].conditionValue.uint16 = 0x86; // router advertisement

		if (wfp_createfilter (engine_handle, DATA_FILTER_GENERAL, L"AllowIcmpV6Type134", fwfc, 2, &FWPM_LAYER_ALE_AUTH_RECV_ACCEPT_V6, NULL, FWW_IMPORTANT, FWP_ACTION_PERMIT, 0, g_filter_ids) != ERROR_SUCCESS)
			is_success = FALSE;

		fwfc[1].conditionValue.uint16 = 0x87; // neighbor solicitation

		if (wfp_createfilter (engine_handle, DATA_FILTER_GENERAL, L"AllowIcmpV6Type135", fwfc, 2, &FWPM_LAYER_ALE_AUTH_RECV_ACCEPT_V6, NULL, FWW_IMPORTANT, FWP_ACTION_PERMIT, 0, g_filter_ids) != ERROR_SUCCESS)
			is_success = FALSE;

		fwfc[1].conditionValue.uint16 = 0x88; // neighbor advertisement

		if (wfp_createfilter (engine_handle, DATA_FILTER_GENERAL, L"AllowIcmpV6Type136", fwfc, 2, &FWPM_LAYER_ALE_AUTH_RECV_ACCEPT_V6, NULL, FWW_IMPORTANT, FWP_ACTION_PERMIT, 0, g_filter_ids) != ERROR_SUCCESS)
			is_success = FALSE;
	}

	if (r_config_getboolean (CFG_USE_STEALTH_MODE, TRUE, NULL))
	{
		fwfc[0].fieldKey = FWPM_CONDITION_FLAGS;
		fwfc[0].matchType = FWP_MATCH_FLAGS_NONE_SET;
		fwfc[0].conditionValue.type = FWP_UINT32;
		fwfc[0].conditionValue.uint32 = FWP_CONDITION_FLAG_IS_LOOPBACK;

		fwfc[0].conditionValue.uint32 |= FWP_CONDITION_FLAG_IS_APPCONTAINER_LOOPBACK;

		fwfc[1].fieldKey = FWPM_CONDITION_ICMP_TYPE;
		fwfc[1].matchType = FWP_MATCH_EQUAL;
		fwfc[1].conditionValue.type = FWP_UINT16;
		fwfc[1].conditionValue.uint16 = 0x03; // destination unreachable (icmp)

		if (wfp_createfilter (engine_handle, DATA_FILTER_GENERAL, FWN_ICMP_ERROR, fwfc, 2, &FWPM_LAYER_OUTBOUND_ICMP_ERROR_V4, NULL, FWW_HIGHEST, FWP_ACTION_BLOCK, 0, g_filter_ids) != ERROR_SUCCESS)
			is_success = FALSE;

		fwfc[1].conditionValue.uint16 = 0x01; // destination unreachable (icmpv6, where 3 is time exceeded)

		if (wfp_createfilter (engine_handle, DATA_FILTER_GENERAL, FWN_ICMP_ERROR, fwfc, 2, &FWPM_LAYER_OUTBOUND_ICMP_ERROR_V6, NULL, FWW_HIGHEST, FWP_ACTION_BLOCK, 0, g_filter_ids) != ERROR_SUCCESS)
			is_success = FALSE;

		fwfc[0].conditionValue.uint32 |= FWP_CONDITION_FLAG_IS_IPSEC_SECURED;

		if (wfp_createfilter (
			engine_handle,
			DATA_FILTER_GENERAL,
			FWN_TCP_RST_ONCLOSE,
			fwfc,
			1,
			&FWPM_LAYER_INBOUND_TRANSPORT_V4_DISCARD,
			&FWPM_CALLOUT_WFP_TRANSPORT_LAYER_V4_SILENT_DROP,
			FWW_HIGHEST,
			FWP_ACTION_CALLOUT_TERMINATING,
			0,
			g_filter_ids
		) != ERROR_SUCCESS)
		{
			is_success = FALSE;
		}

		if (wfp_createfilter (
			engine_handle,
			DATA_FILTER_GENERAL,
			FWN_TCP_RST_ONCLOSE,
			fwfc,
			1,
			&FWPM_LAYER_INBOUND_TRANSPORT_V6_DISCARD,
			&FWPM_CALLOUT_WFP_TRANSPORT_LAYER_V6_SILENT_DROP,
			FWW_HIGHEST,
			FWP_ACTION_CALLOUT_TERMINATING,
			0,
			g_filter_ids
		) != ERROR_SUCCESS)
		{
			is_success = FALSE;
		}
	}

	// boot-time filters are enforced even before the BFE service starts
	if (r_config_getboolean (CFG_INSTALL_BOOTTIME_FILTERS, TRUE, NULL) && wfp_ispersistent ())
	{
		fwfc[0].fieldKey = FWPM_CONDITION_FLAGS;
		fwfc[0].matchType = FWP_MATCH_FLAGS_ALL_SET;
		fwfc[0].conditionValue.type = FWP_UINT32;
		fwfc[0].conditionValue.uint32 = FWP_CONDITION_FLAG_IS_LOOPBACK;

		fwfc[0].matchType = FWP_MATCH_FLAGS_ANY_SET;
		fwfc[0].conditionValue.uint32 |= FWP_CONDITION_FLAG_IS_APPCONTAINER_LOOPBACK;

		if (wfp_createfilter (engine_handle, DATA_FILTER_GENERAL, FWN_BOOTTIME, fwfc, 1, &FWPM_LAYER_IPFORWARD_V4, NULL, FWW_IMPORTANT, FWP_ACTION_PERMIT, FWPM_FILTER_FLAG_BOOTTIME, g_filter_ids) != ERROR_SUCCESS)
			is_success = FALSE;

		if (wfp_createfilter (engine_handle, DATA_FILTER_GENERAL, FWN_BOOTTIME, fwfc, 1, &FWPM_LAYER_IPFORWARD_V6, NULL, FWW_IMPORTANT, FWP_ACTION_PERMIT, FWPM_FILTER_FLAG_BOOTTIME, g_filter_ids) != ERROR_SUCCESS)
			is_success = FALSE;

		if (wfp_createfilter (engine_handle, DATA_FILTER_GENERAL, FWN_BOOTTIME, fwfc, 1, &FWPM_LAYER_ALE_AUTH_RECV_ACCEPT_V4, NULL, FWW_IMPORTANT, FWP_ACTION_PERMIT, FWPM_FILTER_FLAG_BOOTTIME, g_filter_ids) != ERROR_SUCCESS)
			is_success = FALSE;

		if (wfp_createfilter (engine_handle, DATA_FILTER_GENERAL, FWN_BOOTTIME, fwfc, 1, &FWPM_LAYER_ALE_AUTH_RECV_ACCEPT_V6, NULL, FWW_IMPORTANT, FWP_ACTION_PERMIT, FWPM_FILTER_FLAG_BOOTTIME, g_filter_ids) != ERROR_SUCCESS)
			is_success = FALSE;

		if (wfp_createfilter (engine_handle, DATA_FILTER_GENERAL, FWN_BOOTTIME, fwfc, 1, &FWPM_LAYER_INBOUND_ICMP_ERROR_V4, NULL, FWW_IMPORTANT, FWP_ACTION_PERMIT, FWPM_FILTER_FLAG_BOOTTIME, g_filter_ids) != ERROR_SUCCESS)
			is_success = FALSE;

		if (wfp_createfilter (engine_handle, DATA_FILTER_GENERAL, FWN_BOOTTIME, fwfc, 1, &FWPM_LAYER_INBOUND_ICMP_ERROR_V6, NULL, FWW_IMPORTANT, FWP_ACTION_PERMIT, FWPM_FILTER_FLAG_BOOTTIME, g_filter_ids) != ERROR_SUCCESS)
			is_success = FALSE;

		if (wfp_createfilter (engine_handle, DATA_FILTER_GENERAL, FWN_BOOTTIME, fwfc, 1, &FWPM_LAYER_OUTBOUND_ICMP_ERROR_V4, NULL, FWW_IMPORTANT, FWP_ACTION_PERMIT, FWPM_FILTER_FLAG_BOOTTIME, g_filter_ids) != ERROR_SUCCESS)
			is_success = FALSE;

		if (wfp_createfilter (engine_handle, DATA_FILTER_GENERAL, FWN_BOOTTIME, fwfc, 1, &FWPM_LAYER_OUTBOUND_ICMP_ERROR_V6, NULL, FWW_IMPORTANT, FWP_ACTION_PERMIT, FWPM_FILTER_FLAG_BOOTTIME, g_filter_ids) != ERROR_SUCCESS)
			is_success = FALSE;

		// outbound connections are not covered at boot time by default: whatever starts before BFE loads the
		// persistent filters goes out unfiltered. Should BFE never start, the boot-time set stays in force.
		is_outboundblocked = r_config_getboolean (CFG_INSTALL_BOOTTIME_OUTBOUND_BLOCK, FALSE, NULL) && r_config_getboolean (CFG_BLOCK_OUTBOUND_CONNECTIONS, TRUE, NULL);

		// fwfc[0] still matches loopback, see above
		if (is_outboundblocked && r_config_getboolean (CFG_ALLOW_LOOPBACK_CONNECTIONS, TRUE, NULL))
		{
			if (wfp_createfilter (engine_handle, DATA_FILTER_GENERAL, FWN_BOOTTIME, fwfc, 1, &FWPM_LAYER_ALE_AUTH_CONNECT_V4, NULL, FWW_IMPORTANT, FWP_ACTION_PERMIT, FWPM_FILTER_FLAG_BOOTTIME, g_filter_ids) != ERROR_SUCCESS)
				is_success = FALSE;

			if (wfp_createfilter (engine_handle, DATA_FILTER_GENERAL, FWN_BOOTTIME, fwfc, 1, &FWPM_LAYER_ALE_AUTH_CONNECT_V6, NULL, FWW_IMPORTANT, FWP_ACTION_PERMIT, FWPM_FILTER_FLAG_BOOTTIME, g_filter_ids) != ERROR_SUCCESS)
				is_success = FALSE;
		}

		// dhcp keeps working until BFE takes over: udp from the client to the server port only,
		// at the lowest weight, where the conditions alone rank it above the plain boot-time
		// blocks of that weight. The server's answer comes from another address than the broadcast
		// went to, so it is authorized on its own and needs the recv/accept permit, which the
		// boot-time recv/accept block below would otherwise drop.
		fwfc[0].fieldKey = FWPM_CONDITION_IP_PROTOCOL;
		fwfc[0].matchType = FWP_MATCH_EQUAL;
		fwfc[0].conditionValue.type = FWP_UINT8;
		fwfc[0].conditionValue.uint8 = IPPROTO_UDP;

		fwfc[1].fieldKey = FWPM_CONDITION_IP_LOCAL_PORT;
		fwfc[1].matchType = FWP_MATCH_EQUAL;
		fwfc[1].conditionValue.type = FWP_UINT16;
		fwfc[1].conditionValue.uint16 = 68; // dhcp client

		fwfc[2].fieldKey = FWPM_CONDITION_IP_REMOTE_PORT;
		fwfc[2].matchType = FWP_MATCH_EQUAL;
		fwfc[2].conditionValue.type = FWP_UINT16;
		fwfc[2].conditionValue.uint16 = 67; // dhcp server

		if (wfp_createfilter (engine_handle, DATA_FILTER_GENERAL, FWN_BOOTTIME, fwfc, 3, &FWPM_LAYER_ALE_AUTH_RECV_ACCEPT_V4, NULL, FWW_LOWEST, FWP_ACTION_PERMIT, FWPM_FILTER_FLAG_BOOTTIME, g_filter_ids) != ERROR_SUCCESS)
			is_success = FALSE;

		if (is_outboundblocked)
		{
			if (wfp_createfilter (engine_handle, DATA_FILTER_GENERAL, FWN_BOOTTIME, fwfc, 3, &FWPM_LAYER_ALE_AUTH_CONNECT_V4, NULL, FWW_LOWEST, FWP_ACTION_PERMIT, FWPM_FILTER_FLAG_BOOTTIME, g_filter_ids) != ERROR_SUCCESS)
				is_success = FALSE;
		}

		fwfc[1].conditionValue.uint16 = 546; // dhcpv6 client
		fwfc[2].conditionValue.uint16 = 547; // dhcpv6 server

		if (wfp_createfilter (engine_handle, DATA_FILTER_GENERAL, FWN_BOOTTIME, fwfc, 3, &FWPM_LAYER_ALE_AUTH_RECV_ACCEPT_V6, NULL, FWW_LOWEST, FWP_ACTION_PERMIT, FWPM_FILTER_FLAG_BOOTTIME, g_filter_ids) != ERROR_SUCCESS)
			is_success = FALSE;

		if (is_outboundblocked)
		{
			if (wfp_createfilter (engine_handle, DATA_FILTER_GENERAL, FWN_BOOTTIME, fwfc, 3, &FWPM_LAYER_ALE_AUTH_CONNECT_V6, NULL, FWW_LOWEST, FWP_ACTION_PERMIT, FWPM_FILTER_FLAG_BOOTTIME, g_filter_ids) != ERROR_SUCCESS)
				is_success = FALSE;

			if (wfp_createfilter (engine_handle, DATA_FILTER_GENERAL, FWN_BOOTTIME, NULL, 0, &FWPM_LAYER_ALE_AUTH_CONNECT_V4, NULL, FWW_LOWEST, FWP_ACTION_BLOCK, FWPM_FILTER_FLAG_BOOTTIME, g_filter_ids) != ERROR_SUCCESS)
				is_success = FALSE;

			if (wfp_createfilter (engine_handle, DATA_FILTER_GENERAL, FWN_BOOTTIME, NULL, 0, &FWPM_LAYER_ALE_AUTH_CONNECT_V6, NULL, FWW_LOWEST, FWP_ACTION_BLOCK, FWPM_FILTER_FLAG_BOOTTIME, g_filter_ids) != ERROR_SUCCESS)
				is_success = FALSE;
		}

		if (wfp_createfilter (engine_handle, DATA_FILTER_GENERAL, FWN_BOOTTIME, NULL, 0, &FWPM_LAYER_ALE_AUTH_RECV_ACCEPT_V4, NULL, FWW_LOWEST, FWP_ACTION_BLOCK, FWPM_FILTER_FLAG_BOOTTIME, g_filter_ids) != ERROR_SUCCESS)
			is_success = FALSE;

		if (wfp_createfilter (engine_handle, DATA_FILTER_GENERAL, FWN_BOOTTIME, NULL, 0, &FWPM_LAYER_ALE_AUTH_RECV_ACCEPT_V6, NULL, FWW_LOWEST, FWP_ACTION_BLOCK, FWPM_FILTER_FLAG_BOOTTIME, g_filter_ids) != ERROR_SUCCESS)
			is_success = FALSE;

		if (wfp_createfilter (engine_handle, DATA_FILTER_GENERAL, FWN_BOOTTIME, NULL, 0, &FWPM_LAYER_INBOUND_ICMP_ERROR_V4, NULL, FWW_LOWEST, FWP_ACTION_BLOCK, FWPM_FILTER_FLAG_BOOTTIME, g_filter_ids) != ERROR_SUCCESS)
			is_success = FALSE;

		if (wfp_createfilter (engine_handle, DATA_FILTER_GENERAL, FWN_BOOTTIME, NULL, 0, &FWPM_LAYER_INBOUND_ICMP_ERROR_V6, NULL, FWW_LOWEST, FWP_ACTION_BLOCK, FWPM_FILTER_FLAG_BOOTTIME, g_filter_ids) != ERROR_SUCCESS)
			is_success = FALSE;

		if (wfp_createfilter (engine_handle, DATA_FILTER_GENERAL, FWN_BOOTTIME, NULL, 0, &FWPM_LAYER_OUTBOUND_ICMP_ERROR_V4, NULL, FWW_LOWEST, FWP_ACTION_BLOCK, FWPM_FILTER_FLAG_BOOTTIME, g_filter_ids) != ERROR_SUCCESS)
			is_success = FALSE;

		if (wfp_createfilter (engine_handle, DATA_FILTER_GENERAL, FWN_BOOTTIME, NULL, 0, &FWPM_LAYER_OUTBOUND_ICMP_ERROR_V6, NULL, FWW_LOWEST, FWP_ACTION_BLOCK, FWPM_FILTER_FLAG_BOOTTIME, g_filter_ids) != ERROR_SUCCESS)
			is_success = FALSE;

		fwfc[0].fieldKey = FWPM_CONDITION_FLAGS;
		fwfc[0].matchType = FWP_MATCH_FLAGS_NONE_SET;
		fwfc[0].conditionValue.type = FWP_UINT32;
		fwfc[0].conditionValue.uint32 = FWP_CONDITION_FLAG_IS_OUTBOUND_PASS_THRU | FWP_CONDITION_FLAG_IS_INBOUND_PASS_THRU;

		if (wfp_createfilter (engine_handle, DATA_FILTER_GENERAL, FWN_BOOTTIME, fwfc, 1, &FWPM_LAYER_IPFORWARD_V4, NULL, FWW_APP, FWP_ACTION_BLOCK, FWPM_FILTER_FLAG_BOOTTIME, g_filter_ids) != ERROR_SUCCESS)
			is_success = FALSE;

		if (wfp_createfilter (engine_handle, DATA_FILTER_GENERAL, FWN_BOOTTIME, fwfc, 1, &FWPM_LAYER_IPFORWARD_V6, NULL, FWW_APP, FWP_ACTION_BLOCK, FWPM_FILTER_FLAG_BOOTTIME, g_filter_ids) != ERROR_SUCCESS)
			is_success = FALSE;
	}

	action = r_config_getboolean (CFG_BLOCK_OUTBOUND_CONNECTIONS, TRUE, NULL) ? FWP_ACTION_BLOCK : FWP_ACTION_PERMIT;

	if (action == FWP_ACTION_BLOCK)
	{
		// terminating callout, so a hard permit filter cannot let a blocked app connect out
		if (wfp_createfilter (
			engine_handle,
			DATA_FILTER_GENERAL,
			FWN_BLOCK_CONNECTION,
			NULL,
			0,
			&FWPM_LAYER_ALE_AUTH_CONNECT_V4,
			&FWPM_CALLOUT_TCP_TEMPLATES_CONNECT_LAYER_V4,
			FWW_LOWEST,
			FWP_ACTION_CALLOUT_TERMINATING,
			0,
			g_filter_ids
		) != ERROR_SUCCESS)
		{
			is_success = FALSE;
		}

		if (wfp_createfilter (
			engine_handle,
			DATA_FILTER_GENERAL,
			FWN_BLOCK_CONNECTION,
			NULL,
			0,
			&FWPM_LAYER_ALE_AUTH_CONNECT_V6,
			&FWPM_CALLOUT_TCP_TEMPLATES_CONNECT_LAYER_V6,
			FWW_LOWEST,
			FWP_ACTION_CALLOUT_TERMINATING,
			0,
			g_filter_ids
		) != ERROR_SUCCESS)
		{
			is_success = FALSE;
		}
	}

	if (wfp_createfilter (engine_handle, DATA_FILTER_GENERAL, FWN_BLOCK_CONNECTION, NULL, 0, &FWPM_LAYER_ALE_AUTH_CONNECT_V4, NULL, FWW_LOWEST, action, 0, g_filter_ids) != ERROR_SUCCESS)
		is_success = FALSE;

	if (wfp_createfilter (engine_handle, DATA_FILTER_GENERAL, FWN_BLOCK_CONNECTION, NULL, 0, &FWPM_LAYER_ALE_AUTH_CONNECT_V6, NULL, FWW_LOWEST, action, 0, g_filter_ids) != ERROR_SUCCESS)
		is_success = FALSE;

	action = (r_config_getboolean (CFG_USE_STEALTH_MODE, TRUE, NULL) || r_config_getboolean (CFG_BLOCK_INBOUND_CONNECTIONS, TRUE, NULL)) ? FWP_ACTION_BLOCK : FWP_ACTION_PERMIT;

	if (wfp_createfilter (engine_handle, DATA_FILTER_GENERAL, FWN_BLOCK_RECVACCEPT, NULL, 0, &FWPM_LAYER_ALE_AUTH_RECV_ACCEPT_V4, NULL, FWW_LOWEST, action, 0, g_filter_ids) != ERROR_SUCCESS)
		is_success = FALSE;

	if (wfp_createfilter (engine_handle, DATA_FILTER_GENERAL, FWN_BLOCK_RECVACCEPT, NULL, 0, &FWPM_LAYER_ALE_AUTH_RECV_ACCEPT_V6, NULL, FWW_LOWEST, action, 0, g_filter_ids) != ERROR_SUCCESS)
		is_success = FALSE;

	if (!is_success)
		r_log (LOG_LEVEL_CRITICAL, &GUID_TrayIcon, L"wfp_createglobalfilters", STATUS_UNSUCCESSFUL, L"one or more internal filters (loopback/ipv6/stealth/boottime/deny-all fallback) failed to install");

CommitExit:

	if (is_selfmanaged)
	{
		if (is_txnfailed || (is_txnopen && !wfp_transact_commit (engine_handle, DBG_ARG_VAR)))
		{
			// not started or rolled back: the new internal filters do not exist and the old ones are still
			// installed, so track those again instead of the never-committed ids
			r_obj_cleararray (g_filter_ids);

			if (old_ids)
				r_obj_addarrayitems (g_filter_ids, old_ids->items, old_ids->count);

			is_success = FALSE;

			r_log (LOG_LEVEL_CRITICAL, &GUID_TrayIcon, L"wfp_createglobalfilters", STATUS_UNSUCCESSFUL, is_txnfailed ? L"the filter transaction could not start - the previous internal filters stay in place" : L"the filter transaction could not be committed - the previous internal filters stay in place");
		}

		for (ULONG_PTR i = 0; i < r_obj_getarraysize (g_filter_ids); i++)
		{
			guid = (LPCGUID)r_obj_getarrayitem (g_filter_ids, i);

			if (guid)
				acl_setfiltersecurity (engine_handle, guid, TRUE, DBG_ARG_VAR);
		}

		// released whenever is_selfmanaged acquired it above
		r_queuedlock_releaseshared (&lock_transaction);
		r_queuedlock_releaseexclusive (&lock_apply);
		wfp_setbusy (FALSE);
	}

	if (old_ids)
		r_obj_dereference (old_ids);

	return is_success;
}

_Success_ (return == ERROR_SUCCESS)
ULONG wfp_dumpcallouts (
	_In_ HANDLE engine_handle,
	_In_ LPCGUID provider_id,
	_Outptr_ PR_ARRAY_PTR out_buffer
)
{
	FWPM_CALLOUT0 **callouts_enum = NULL, *callout;
	HANDLE enum_handle = NULL;
	PR_ARRAY guids = NULL;
	UINT32 return_count;
	ULONG status;

	*out_buffer = NULL;

	status = FwpmCalloutCreateEnumHandle0 (engine_handle, NULL, &enum_handle);

	if (status != ERROR_SUCCESS)
		return status;

	if (!enum_handle)
		return ERROR_NOT_FOUND;

	status = FwpmCalloutEnum0 (engine_handle, enum_handle, UINT32_MAX, &callouts_enum, &return_count);

	if (status != ERROR_SUCCESS)
		goto CleanupExit;

	if (!callouts_enum || !return_count)
	{
		status = ERROR_NOT_FOUND;

		goto CleanupExit;
	}

	guids = r_obj_createarray (sizeof (GUID), return_count, NULL);

	for (UINT32 i = 0; i < return_count; i++)
	{
		callout = callouts_enum[i];

		if (!callout || !callout->providerKey)
			continue;

		if (IsEqualGUID (callout->providerKey, provider_id))
			r_obj_addarrayitem (guids, &callout->calloutKey, NULL);
	}

	if (r_obj_isempty2 (guids))
		status = ERROR_NOT_FOUND;

CleanupExit:

	if (status == ERROR_SUCCESS)
	{
		*out_buffer = guids;
	}
	else
	{
		if (guids)
			r_obj_dereference (guids);

		*out_buffer = NULL;
	}

	if (enum_handle)
		FwpmCalloutDestroyEnumHandle0 (engine_handle, enum_handle);

	if (callouts_enum)
		FwpmFreeMemory0 ((PVOID_PTR)&callouts_enum);

	return status;
}

static BOOLEAN wfp_hasfilterkey (
	_In_ PR_ARRAY guids,
	_In_ LPCGUID filter_key
)
{
	LPCGUID guid;

	for (ULONG_PTR i = 0; i < r_obj_getarraysize (guids); i++)
	{
		guid = (LPCGUID)r_obj_getarrayitem (guids, i);

		if (guid && IsEqualGUID (guid, filter_key))
			return TRUE;
	}

	return FALSE;
}

static ULONG wfp_addfilterkeys (
	_In_ HANDLE engine_handle,
	_In_opt_ const FWPM_FILTER_ENUM_TEMPLATE0 *enum_template,
	_In_ LPCGUID provider_id,
	_Inout_ PR_ARRAY guids
)
{
	FWPM_FILTER0 **filters_enum = NULL;
	FWPM_FILTER0 *filter;
	HANDLE enum_handle = NULL;
	UINT32 return_count = 0;
	ULONG status;

	status = FwpmFilterCreateEnumHandle0 (engine_handle, enum_template, &enum_handle);

	if (status != ERROR_SUCCESS)
	{
		r_log (LOG_LEVEL_ERROR, &GUID_TrayIcon, L"FwpmFilterCreateEnumHandle0", status, NULL);

		return status;
	}

	status = FwpmFilterEnum0 (engine_handle, enum_handle, UINT32_MAX, &filters_enum, &return_count);

	if (status != ERROR_SUCCESS)
	{
		r_log (LOG_LEVEL_ERROR, &GUID_TrayIcon, L"FwpmFilterEnum0", status, NULL);
	}
	else if (filters_enum)
	{
		for (UINT32 i = 0; i < return_count; i++)
		{
			filter = filters_enum[i];

			if (!filter || !filter->providerKey || !IsEqualGUID (filter->providerKey, provider_id))
				continue;

			if (enum_template && wfp_hasfilterkey (guids, &filter->filterKey))
				continue;

			r_obj_addarrayitem (guids, &filter->filterKey, NULL);
		}
	}

	FwpmFilterDestroyEnumHandle0 (engine_handle, enum_handle);

	if (filters_enum)
		FwpmFreeMemory0 ((PVOID_PTR)&filters_enum);

	return status;
}

_Success_ (return == ERROR_SUCCESS)
ULONG wfp_dumpfilters (
	_In_ HANDLE engine_handle,
	_In_ LPCGUID provider_id,
	_Outptr_ PR_ARRAY_PTR out_buffer
)
{
	// an enumeration without template leaves out the boot-time filters on these layers
	LPCGUID boottime_layers[] = {
		&FWPM_LAYER_ALE_AUTH_CONNECT_V4,
		&FWPM_LAYER_ALE_AUTH_CONNECT_V6,
		&FWPM_LAYER_ALE_AUTH_RECV_ACCEPT_V4,
		&FWPM_LAYER_ALE_AUTH_RECV_ACCEPT_V6,
	};

	FWPM_FILTER_ENUM_TEMPLATE0 enum_template = {0};
	PR_ARRAY guids;
	ULONG status;

	guids = r_obj_createarray (sizeof (GUID), 0x100, NULL);

	status = wfp_addfilterkeys (engine_handle, NULL, provider_id, guids);

	if (status == ERROR_SUCCESS)
	{
		enum_template.providerKey = (GUID *)provider_id;
		enum_template.enumType = FWP_FILTER_ENUM_OVERLAPPING;
		enum_template.flags = FWP_FILTER_ENUM_FLAG_BOOTTIME_ONLY;
		enum_template.actionMask = 0xFFFFFFFF;

		// An incomplete inventory must not be used to replace or remove the provider.
		for (ULONG_PTR i = 0; i < RTL_NUMBER_OF (boottime_layers); i++)
		{
			enum_template.layerKey = *boottime_layers[i];

			status = wfp_addfilterkeys (engine_handle, &enum_template, provider_id, guids);
			if (status != ERROR_SUCCESS)
				break;
		}

		if (status == ERROR_SUCCESS && r_obj_isempty2 (guids))
			status = ERROR_NOT_FOUND;
	}

	if (status == ERROR_SUCCESS)
	{
		*out_buffer = guids;
	}
	else
	{
		r_obj_dereference (guids);

		*out_buffer = NULL;
	}

	return status;
}

// The lockdown filters live in a dynamic session of their own (FWPM_SESSION_FLAG_DYNAMIC), under a
// non-persistent provider of their own, in bwall classic's sublayer. BFE drops them with the session, so
// they never outlive this process and are never boot-time filters. The separate provider keeps them out
// of wfp_installfilters, which deletes and rebuilds everything under GUID_WfpProvider, so a full
// re-apply leaves no gap in the lockdown. Explicit 64-bit weights order lockdown and normal filters
// within the sublayer.
static HANDLE s_lockdown_engine = NULL;
static PR_ARRAY s_lockdown_guids = NULL; // filters of the current mode, in s_lockdown_engine
static R_QUEUED_LOCK lock_lockdown = PR_QUEUED_LOCK_INIT;

// set from closing the session before the filters go off (wfp_applythread) until sublayer and
// provider are removed: a mode switch meanwhile would open a new session in the sublayer about to
// go, which then could not be removed. Under lock_lockdown.
static BOOLEAN s_lockdown_isremoving = FALSE;

// a scope is one more condition group on every lockdown filter: FWPM_CONDITION_IP_REMOTE_ADDRESS with
// one range per span, OR-ed among each other and AND-ed with the rest. The internet is the exact
// complement of the LAN spans, written out as ranges because WFP cannot negate an OR-ed group. Outside
// the scope no lockdown filter matches, so that traffic is decided as in "Normal".
typedef struct LOCKDOWN_SPAN4
{
	UINT32 low; // host byte order, like FWP_UINT32 addresses everywhere in WFP
	UINT32 high;
} LOCKDOWN_SPAN4, *PLOCKDOWN_SPAN4;

// every IPv6 boundary sits in the first two bytes: low continues with 0x00, high with 0xFF
typedef struct LOCKDOWN_SPAN6
{
	UINT8 low[2];
	UINT8 high[2];
} LOCKDOWN_SPAN6, *PLOCKDOWN_SPAN6;

static CONST LOCKDOWN_SPAN4 s_lockdown_lan4[] = {
	{0x0A000000, 0x0AFFFFFF}, // 10.0.0.0/8
	{0xA9FE0000, 0xA9FEFFFF}, // 169.254.0.0/16
	{0xAC100000, 0xAC1FFFFF}, // 172.16.0.0/12
	{0xC0A80000, 0xC0A8FFFF}, // 192.168.0.0/16
	{0xE0000000, 0xEFFFFFFF}, // 224.0.0.0/4 multicast
	{0xFFFFFFFF, 0xFFFFFFFF}, // 255.255.255.255 limited broadcast
};

static CONST LOCKDOWN_SPAN4 s_lockdown_wan4[] = {
	{0x00000000, 0x09FFFFFF}, // 0.0.0.0 - 9.255.255.255
	{0x0B000000, 0xA9FDFFFF}, // 11.0.0.0 - 169.253.255.255 (CGNAT 100.64/10 included)
	{0xA9FF0000, 0xAC0FFFFF}, // 169.255.0.0 - 172.15.255.255
	{0xAC200000, 0xC0A7FFFF}, // 172.32.0.0 - 192.167.255.255
	{0xC0A90000, 0xDFFFFFFF}, // 192.169.0.0 - 223.255.255.255
	{0xF0000000, 0xFFFFFFFE}, // 240.0.0.0 - 255.255.255.254
};

static CONST LOCKDOWN_SPAN6 s_lockdown_lan6[] = {
	{{0xFC, 0x00}, {0xFD, 0xFF}}, // fc00::/7 unique local
	{{0xFE, 0x80}, {0xFE, 0xBF}}, // fe80::/10 link-local
	{{0xFF, 0x00}, {0xFF, 0xFF}}, // ff00::/8 multicast
};

static CONST LOCKDOWN_SPAN6 s_lockdown_wan6[] = {
	{{0x00, 0x00}, {0xFB, 0xFF}}, // :: - fbff:ffff:...
	{{0xFE, 0x00}, {0xFE, 0x7F}}, // fe00:: - fe7f:ffff:...
	{{0xFE, 0xC0}, {0xFE, 0xFF}}, // fec0:: - feff:ffff:... (the deprecated site-local included)
};

#define LOCKDOWN_SPANS_MAX 6

C_ASSERT (RTL_NUMBER_OF (s_lockdown_lan4) <= LOCKDOWN_SPANS_MAX && RTL_NUMBER_OF (s_lockdown_wan4) <= LOCKDOWN_SPANS_MAX);
C_ASSERT (RTL_NUMBER_OF (s_lockdown_lan6) <= LOCKDOWN_SPANS_MAX && RTL_NUMBER_OF (s_lockdown_wan6) <= LOCKDOWN_SPANS_MAX);

// storage the scope conditions point into, kept alive until FwpmFilterAdd0 has copied them
typedef struct LOCKDOWN_SCOPE_BUFFER
{
	FWP_RANGE0 ranges[LOCKDOWN_SPANS_MAX];
	FWP_BYTE_ARRAY16 bytes[LOCKDOWN_SPANS_MAX * 2];
} LOCKDOWN_SCOPE_BUFFER, *PLOCKDOWN_SCOPE_BUFFER;

static UINT32 wfp_lockdown_setscope (
	_In_ ENUM_LOCKDOWN_SCOPE scope,
	_In_ LPCGUID layer_id,
	_Out_writes_ (LOCKDOWN_SPANS_MAX) FWPM_FILTER_CONDITION0 *fwfc,
	_Out_ PLOCKDOWN_SCOPE_BUFFER buffer
)
{
	const LOCKDOWN_SPAN4 *spans4 = NULL;
	const LOCKDOWN_SPAN6 *spans6 = NULL;
	ULONG_PTR count = 0;
	BOOLEAN is_v6;

	RtlZeroMemory (buffer, sizeof (LOCKDOWN_SCOPE_BUFFER));

	if (scope != LOCKDOWN_SCOPE_INTERNET && scope != LOCKDOWN_SCOPE_LAN)
		return 0;

	is_v6 = (IsEqualGUID (layer_id, &FWPM_LAYER_ALE_AUTH_CONNECT_V6) || IsEqualGUID (layer_id, &FWPM_LAYER_ALE_AUTH_RECV_ACCEPT_V6));

	if (is_v6)
	{
		spans6 = (scope == LOCKDOWN_SCOPE_LAN) ? s_lockdown_lan6 : s_lockdown_wan6;
		count = (scope == LOCKDOWN_SCOPE_LAN) ? RTL_NUMBER_OF (s_lockdown_lan6) : RTL_NUMBER_OF (s_lockdown_wan6);
	}
	else
	{
		spans4 = (scope == LOCKDOWN_SCOPE_LAN) ? s_lockdown_lan4 : s_lockdown_wan4;
		count = (scope == LOCKDOWN_SCOPE_LAN) ? RTL_NUMBER_OF (s_lockdown_lan4) : RTL_NUMBER_OF (s_lockdown_wan4);
	}

	for (ULONG_PTR i = 0; i < count; i++)
	{
		if (spans6)
		{
			FWP_BYTE_ARRAY16 *low = &buffer->bytes[i * 2];
			FWP_BYTE_ARRAY16 *high = &buffer->bytes[i * 2 + 1];

			RtlFillMemory (high->byteArray16, sizeof (high->byteArray16), 0xFF);

			low->byteArray16[0] = spans6[i].low[0];
			low->byteArray16[1] = spans6[i].low[1];
			high->byteArray16[0] = spans6[i].high[0];
			high->byteArray16[1] = spans6[i].high[1];

			buffer->ranges[i].valueLow.type = FWP_BYTE_ARRAY16_TYPE;
			buffer->ranges[i].valueLow.byteArray16 = low;
			buffer->ranges[i].valueHigh.type = FWP_BYTE_ARRAY16_TYPE;
			buffer->ranges[i].valueHigh.byteArray16 = high;
		}
		else if (spans4)
		{
			buffer->ranges[i].valueLow.type = FWP_UINT32;
			buffer->ranges[i].valueLow.uint32 = spans4[i].low;
			buffer->ranges[i].valueHigh.type = FWP_UINT32;
			buffer->ranges[i].valueHigh.uint32 = spans4[i].high;
		}

		RtlZeroMemory (&fwfc[i], sizeof (FWPM_FILTER_CONDITION0));

		fwfc[i].fieldKey = FWPM_CONDITION_IP_REMOTE_ADDRESS;
		fwfc[i].matchType = FWP_MATCH_RANGE;
		fwfc[i].conditionValue.type = FWP_RANGE_TYPE;
		fwfc[i].conditionValue.rangeValue = &buffer->ranges[i];
	}

	return (UINT32)count;
}

static BOOLEAN wfp_lockdown_openhandle ()
{
	FWPM_SESSION0 session = {0};
	FWPM_PROVIDER0 provider = {0};
	HANDLE hengine = NULL;
	ULONG status;

	if (s_lockdown_engine)
		return TRUE;

	session.displayData.name = r_app_getname ();
	session.displayData.description = L"NetworkAccess";
	session.txnWaitTimeoutInMSec = TRANSACTION_TIMEOUT;
	session.flags = FWPM_SESSION_FLAG_DYNAMIC;

	status = FwpmEngineOpen0 (NULL, RPC_C_AUTHN_DEFAULT, NULL, &session, &hengine);

	if (status != ERROR_SUCCESS)
	{
		r_log (LOG_LEVEL_ERROR, &GUID_TrayIcon, L"FwpmEngineOpen0", status, L"lockdown session");

		return FALSE;
	}

	// not persistent: a dynamic session must not add persistent objects (they would outlive
	// a crash, see s_trial_engine above)
	provider.displayData.name = r_app_getname ();
	provider.displayData.description = L"NetworkAccess";
	provider.providerKey = GUID_WfpProviderLockdown;

	status = FwpmProviderAdd0 (hengine, &provider, NULL);

	if (status != ERROR_SUCCESS && status != FWP_E_ALREADY_EXISTS)
	{
		r_log (LOG_LEVEL_ERROR, &GUID_TrayIcon, L"FwpmProviderAdd0", status, L"lockdown provider");

		FwpmEngineClose0 (hengine);

		return FALSE;
	}

	s_lockdown_engine = hengine;

	return TRUE;
}

static VOID wfp_lockdown_close_locked ()
{
	if (s_lockdown_engine)
	{
		// the session takes its provider and every filter with it
		FwpmEngineClose0 (s_lockdown_engine);

		s_lockdown_engine = NULL;
	}

	if (s_lockdown_guids)
		r_obj_cleararray (s_lockdown_guids);

	_InterlockedExchange (&config.lockdown_mode, LOCKDOWN_NORMAL);
	_InterlockedExchange (&config.lockdown_scope, LOCKDOWN_SCOPE_ALL);
}

static BOOLEAN wfp_lockdown_addfilter (
	_In_ HANDLE engine_handle,
	_In_ LPCWSTR filter_name,
	_In_reads_opt_ (count) FWPM_FILTER_CONDITION0 *lpcond,
	_In_ UINT32 count,
	_In_ LPCGUID layer_id,
	_In_ ENUM_LOCKDOWN_SCOPE scope,
	_In_ UINT64 weight,
	_In_ FWP_ACTION_TYPE action,
	_Inout_ PR_ARRAY guids
)
{
	FWPM_FILTER_CONDITION0 fwfc[0x10] = {0};
	LOCKDOWN_SCOPE_BUFFER scope_buffer;
	FWPM_FILTER0 filter = {0};
	WCHAR filter_description[0x80];
	PR_STRING layer_name;
	NTSTATUS guid_status;
	UINT64 filter_weight;
	UINT64 filter_id;
	ULONG status;

	if (count > RTL_NUMBER_OF (fwfc) - LOCKDOWN_SPANS_MAX)
		return FALSE;

	if (!lpcond)
		count = 0;

	if (count)
		RtlCopyMemory (fwfc, lpcond, count * sizeof (FWPM_FILTER_CONDITION0));

	count += wfp_lockdown_setscope (scope, layer_id, &fwfc[count], &scope_buffer);

	r_str_printf (filter_description, RTL_NUMBER_OF (filter_description), L"NetworkAccess\\%s", filter_name);

	guid_status = r_math_generateguid (&filter.filterKey);

	if (!NT_SUCCESS (guid_status))
	{
		r_log (LOG_LEVEL_ERROR, &GUID_TrayIcon, L"UuidCreate", guid_status, filter_description);

		return FALSE;
	}

	filter.displayData.name = r_app_getname ();
	filter.displayData.description = filter_description;

	// never FWPM_FILTER_FLAG_PERSISTENT, and never boot-time
	if (action == FWP_ACTION_BLOCK)
		filter.flags |= FWPM_FILTER_FLAG_CLEAR_ACTION_RIGHT;

	filter.flags |= FWPM_FILTER_FLAG_INDEXED;

	filter.providerKey = (LPGUID)&GUID_WfpProviderLockdown;

	RtlCopyMemory (&filter.subLayerKey, &GUID_WfpSublayer, sizeof (GUID));
	RtlCopyMemory (&filter.layerKey, layer_id, sizeof (GUID));

	filter_weight = weight;

	filter.weight.type = FWP_UINT64;
	filter.weight.uint64 = &filter_weight;

	filter.action.type = action;

	if (count)
	{
		filter.numFilterConditions = count;
		filter.filterCondition = fwfc;
	}

	status = FwpmFilterAdd0 (engine_handle, &filter, NULL, &filter_id);

	if (status != ERROR_SUCCESS)
	{
		layer_name = wfp_getlayername (layer_id);

		r_log_v (LOG_LEVEL_ERROR, &GUID_TrayIcon, L"FwpmFilterAdd0", status, L"%s\\%s", r_obj_getstringordefault (layer_name, L"<unknown layer>"), filter_description);

		if (layer_name)
			r_obj_dereference (layer_name);

		return FALSE;
	}

	r_obj_addarrayitem (guids, &filter.filterKey, NULL);

	return TRUE;
}

static BOOLEAN wfp_lockdown_addfilters (
	_In_ HANDLE engine_handle,
	_In_ LPCWSTR filter_name,
	_In_reads_opt_ (count) FWPM_FILTER_CONDITION0 *lpcond,
	_In_ UINT32 count,
	_In_reads_ (layers_count) LPCGUID *layers,
	_In_ ULONG_PTR layers_count,
	_In_ ENUM_LOCKDOWN_SCOPE scope,
	_In_ UINT64 weight,
	_In_ FWP_ACTION_TYPE action,
	_Inout_ PR_ARRAY guids
)
{
	BOOLEAN is_success = TRUE;

	for (ULONG_PTR i = 0; i < layers_count; i++)
	{
		if (!wfp_lockdown_addfilter (engine_handle, filter_name, lpcond, count, layers[i], scope, weight, action, guids))
			is_success = FALSE;
	}

	return is_success;
}

// an app that cannot be expressed as a condition (file gone, package uninstalled) is skipped as in the
// normal filter set; that is no error of the lockdown
static BOOLEAN wfp_lockdown_addapppermits (
	_In_ HANDLE engine_handle,
	_In_ ULONG app_hash,
	_In_reads_opt_ (extra_count) FWPM_FILTER_CONDITION0 *extra_cond,
	_In_ UINT32 extra_count,
	_In_reads_ (layers_count) LPCGUID *layers,
	_In_ ULONG_PTR layers_count,
	_In_ ENUM_LOCKDOWN_SCOPE scope,
	_In_opt_ LPCWSTR filter_name,
	_Inout_ PR_ARRAY guids
)
{
	FWPM_FILTER_CONDITION0 fwfc[0x06] = {0};
	FWP_BYTE_BLOB *byte_blob = NULL;
	PITEM_APP ptr_app = NULL;
	PR_STRING display_name = NULL;
	UINT32 count = 0;
	BOOLEAN is_missing;
	BOOLEAN is_success = TRUE;

	if (extra_count > RTL_NUMBER_OF (fwfc) - 1)
		return FALSE;

	if (wfp_setappcondition (app_hash, fwfc, &count, &byte_blob, &ptr_app, &is_missing))
	{
		for (UINT32 i = 0; i < extra_count; i++)
			fwfc[count++] = extra_cond[i];

		if (!filter_name && ptr_app)
			display_name = appinfo_getdisplayname (ptr_app);

		is_success = wfp_lockdown_addfilters (engine_handle, filter_name ? filter_name : r_obj_getstringordefault (display_name, L"<unknown app>"), fwfc, count, layers, layers_count, scope, FWW64_RESTRICTED_PERMIT, FWP_ACTION_PERMIT, guids);
	}

	if (display_name)
		r_obj_dereference (display_name);

	if (byte_blob)
		wfp_byteblob_free ((PVOID_PTR)&byte_blob);

	if (ptr_app)
		r_obj_dereference (ptr_app);

	return is_success;
}

static BOOLEAN wfp_lockdown_createfilters (
	_In_ HANDLE engine_handle,
	_In_ ENUM_LOCKDOWN_MODE mode,
	_In_ ENUM_LOCKDOWN_SCOPE scope,
	_Inout_ PR_ARRAY guids
)
{
	LPCGUID layers_connect[] = {&FWPM_LAYER_ALE_AUTH_CONNECT_V4, &FWPM_LAYER_ALE_AUTH_CONNECT_V6};
	LPCGUID layers_recvaccept[] = {&FWPM_LAYER_ALE_AUTH_RECV_ACCEPT_V4, &FWPM_LAYER_ALE_AUTH_RECV_ACCEPT_V6};
	LPCGUID layers_all[] = {&FWPM_LAYER_ALE_AUTH_CONNECT_V4, &FWPM_LAYER_ALE_AUTH_CONNECT_V6, &FWPM_LAYER_ALE_AUTH_RECV_ACCEPT_V4, &FWPM_LAYER_ALE_AUTH_RECV_ACCEPT_V6};
	LPCGUID layer_connect_v4[] = {&FWPM_LAYER_ALE_AUTH_CONNECT_V4};
	LPCGUID layer_connect_v6[] = {&FWPM_LAYER_ALE_AUTH_CONNECT_V6};
	LPCGUID layer_recvaccept_v4[] = {&FWPM_LAYER_ALE_AUTH_RECV_ACCEPT_V4};
	LPCGUID layer_recvaccept_v6[] = {&FWPM_LAYER_ALE_AUTH_RECV_ACCEPT_V6};
	FWPM_FILTER_CONDITION0 fwfc[0x04] = {0};
	PITEM_APP ptr_app = NULL;
	PR_ARRAY app_hashes;
	ULONG_PTR enum_key = 0;
	ULONG app_hash;
	UINT64 weight_block;
	BOOLEAN is_inbound, is_outbound;
	BOOLEAN is_success = TRUE;

	if (mode == LOCKDOWN_RESTRICTED)
	{
		is_inbound = TRUE;
		is_outbound = TRUE;

		weight_block = FWW64_RESTRICTED_BLOCK;

		// the flagged apps that are allowed at all; a flagged but unchecked app stays blocked
		app_hashes = r_obj_createarray (sizeof (ULONG), 0x10, NULL);

		r_queuedlock_acquireshared (&lock_apps);

		while (r_obj_enumhashtablepointer (g_apps_table, (PVOID_PTR)&ptr_app, NULL, &enum_key))
		{
			if (ptr_app->is_lockdownallowed && ptr_app->is_enabled)
				r_obj_addarrayitem (app_hashes, &ptr_app->app_hash, NULL);
		}

		r_queuedlock_releaseshared (&lock_apps);

		for (ULONG_PTR i = 0; i < r_obj_getarraysize (app_hashes); i++)
		{
			app_hash = *(PULONG)r_obj_getarrayitem (app_hashes, i);

			if (!wfp_lockdown_addapppermits (engine_handle, app_hash, NULL, 0, layers_all, RTL_NUMBER_OF (layers_all), scope, NULL, guids))
				is_success = FALSE;
		}

		r_obj_dereference (app_hashes);

		// normal block rules and blocklists stay above these permits
		if (config.svchost_hash)
		{
			fwfc[0].fieldKey = FWPM_CONDITION_IP_REMOTE_PORT;
			fwfc[0].matchType = FWP_MATCH_EQUAL;
			fwfc[0].conditionValue.type = FWP_UINT16;
			fwfc[0].conditionValue.uint16 = 53; // dns, udp and tcp

			if (!wfp_lockdown_addapppermits (engine_handle, config.svchost_hash, fwfc, 1, layers_connect, RTL_NUMBER_OF (layers_connect), scope, L"AllowDns", guids))
				is_success = FALSE;

			// Windows resolves names over HTTPS (443) or TLS (853) where encrypted DNS is set up; only
			// the DNS client gets these ports, not every service in svchost
			fwfc[0].conditionValue.uint16 = 443;

			fwfc[1].fieldKey = FWPM_CONDITION_IP_REMOTE_PORT;
			fwfc[1].matchType = FWP_MATCH_EQUAL;
			fwfc[1].conditionValue.type = FWP_UINT16;
			fwfc[1].conditionValue.uint16 = 853;

			fwfc[2].fieldKey = FWPM_CONDITION_IP_PROTOCOL;
			fwfc[2].matchType = FWP_MATCH_EQUAL;
			fwfc[2].conditionValue.type = FWP_UINT8;
			fwfc[2].conditionValue.uint8 = IPPROTO_TCP;

			if (!wfp_lockdown_addapppermits (engine_handle, r_str_gethash (L"Dnscache", TRUE), fwfc, 3, layers_connect, RTL_NUMBER_OF (layers_connect), scope, L"AllowDns", guids))
				is_success = FALSE;

			fwfc[0].fieldKey = FWPM_CONDITION_IP_PROTOCOL;
			fwfc[0].matchType = FWP_MATCH_EQUAL;
			fwfc[0].conditionValue.type = FWP_UINT8;
			fwfc[0].conditionValue.uint8 = IPPROTO_UDP;

			fwfc[1].fieldKey = FWPM_CONDITION_IP_LOCAL_PORT;
			fwfc[1].matchType = FWP_MATCH_EQUAL;
			fwfc[1].conditionValue.type = FWP_UINT16;
			fwfc[1].conditionValue.uint16 = 68; // dhcp client

			fwfc[2].fieldKey = FWPM_CONDITION_IP_REMOTE_PORT;
			fwfc[2].matchType = FWP_MATCH_EQUAL;
			fwfc[2].conditionValue.type = FWP_UINT16;
			fwfc[2].conditionValue.uint16 = 67; // dhcp server

			if (!wfp_lockdown_addapppermits (engine_handle, config.svchost_hash, fwfc, 3, layer_connect_v4, 1, scope, L"AllowDhcp", guids))
				is_success = FALSE;

			if (!wfp_lockdown_addapppermits (engine_handle, config.svchost_hash, fwfc, 3, layer_recvaccept_v4, 1, scope, L"AllowDhcp", guids))
				is_success = FALSE;

			fwfc[1].conditionValue.uint16 = 546; // dhcpv6 client
			fwfc[2].conditionValue.uint16 = 547; // dhcpv6 server

			if (!wfp_lockdown_addapppermits (engine_handle, config.svchost_hash, fwfc, 3, layer_connect_v6, 1, scope, L"AllowDhcp", guids))
				is_success = FALSE;

			if (!wfp_lockdown_addapppermits (engine_handle, config.svchost_hash, fwfc, 3, layer_recvaccept_v6, 1, scope, L"AllowDhcp", guids))
				is_success = FALSE;
		}
	}
	else
	{
		is_inbound = (mode == LOCKDOWN_BLOCK_INBOUND || mode == LOCKDOWN_BLOCK_ALL);
		is_outbound = (mode == LOCKDOWN_BLOCK_OUTBOUND || mode == LOCKDOWN_BLOCK_ALL);

		weight_block = FWW64_LOCKDOWN_BLOCK;

		// With inbound blocked the machine must still get its address: DHCP answers come from
		// another address than the request went to and are authorized as inbound (same reason
		// as the boot-time permit in wfp_createglobalfilters), and IPv6 needs neighbor and
		// router discovery. Right above the block; with outbound blocked as well the requests
		// themselves stay blocked.
		if (is_inbound)
		{
			fwfc[0].fieldKey = FWPM_CONDITION_IP_PROTOCOL;
			fwfc[0].matchType = FWP_MATCH_EQUAL;
			fwfc[0].conditionValue.type = FWP_UINT8;
			fwfc[0].conditionValue.uint8 = IPPROTO_UDP;

			fwfc[1].fieldKey = FWPM_CONDITION_IP_LOCAL_PORT;
			fwfc[1].matchType = FWP_MATCH_EQUAL;
			fwfc[1].conditionValue.type = FWP_UINT16;
			fwfc[1].conditionValue.uint16 = 68; // dhcp client

			fwfc[2].fieldKey = FWPM_CONDITION_IP_REMOTE_PORT;
			fwfc[2].matchType = FWP_MATCH_EQUAL;
			fwfc[2].conditionValue.type = FWP_UINT16;
			fwfc[2].conditionValue.uint16 = 67; // dhcp server

			if (!wfp_lockdown_addfilter (engine_handle, L"AllowDhcp", fwfc, 3, &FWPM_LAYER_ALE_AUTH_RECV_ACCEPT_V4, scope, FWW64_LOCKDOWN_PERMIT, FWP_ACTION_PERMIT, guids))
				is_success = FALSE;

			fwfc[1].conditionValue.uint16 = 546; // dhcpv6 client
			fwfc[2].conditionValue.uint16 = 547; // dhcpv6 server

			if (!wfp_lockdown_addfilter (engine_handle, L"AllowDhcp", fwfc, 3, &FWPM_LAYER_ALE_AUTH_RECV_ACCEPT_V6, scope, FWW64_LOCKDOWN_PERMIT, FWP_ACTION_PERMIT, guids))
				is_success = FALSE;

			fwfc[0].conditionValue.uint8 = IPPROTO_ICMPV6;

			fwfc[1].fieldKey = FWPM_CONDITION_ICMP_TYPE;
			fwfc[1].matchType = FWP_MATCH_RANGE;
			fwfc[1].conditionValue.type = FWP_RANGE_TYPE;

			{
				FWP_RANGE0 icmp_range = {0};

				icmp_range.valueLow.type = FWP_UINT16;
				icmp_range.valueLow.uint16 = 0x85; // router solicitation
				icmp_range.valueHigh.type = FWP_UINT16;
				icmp_range.valueHigh.uint16 = 0x88; // neighbor advertisement

				fwfc[1].conditionValue.rangeValue = &icmp_range;

				if (!wfp_lockdown_addfilter (engine_handle, L"AllowNeighborDiscovery", fwfc, 2, &FWPM_LAYER_ALE_AUTH_RECV_ACCEPT_V6, scope, FWW64_LOCKDOWN_PERMIT, FWP_ACTION_PERMIT, guids))
					is_success = FALSE;
			}
		}
	}

	// everything but loopback, using the same flags the internal loopback permit matches on
	fwfc[0].fieldKey = FWPM_CONDITION_FLAGS;
	fwfc[0].matchType = FWP_MATCH_FLAGS_NONE_SET;
	fwfc[0].conditionValue.type = FWP_UINT32;
	fwfc[0].conditionValue.uint32 = FWP_CONDITION_FLAG_IS_LOOPBACK;

	fwfc[0].conditionValue.uint32 |= FWP_CONDITION_FLAG_IS_APPCONTAINER_LOOPBACK;

	if (is_outbound)
	{
		if (!wfp_lockdown_addfilters (engine_handle, L"BlockConnection", fwfc, 1, layers_connect, RTL_NUMBER_OF (layers_connect), scope, weight_block, FWP_ACTION_BLOCK, guids))
			is_success = FALSE;
	}

	if (is_inbound)
	{
		if (!wfp_lockdown_addfilters (engine_handle, L"BlockRecvAccept", fwfc, 1, layers_recvaccept, RTL_NUMBER_OF (layers_recvaccept), scope, weight_block, FWP_ACTION_BLOCK, guids))
			is_success = FALSE;
	}

	return is_success;
}

static BOOLEAN wfp_lockdown_apply_locked (
	_In_ ENUM_LOCKDOWN_MODE mode,
	_In_ ENUM_LOCKDOWN_SCOPE scope
)
{
	PR_ARRAY new_guids;
	LPCGUID guid;
	BOOLEAN is_success = FALSE;

	if (mode < LOCKDOWN_NORMAL || mode >= LOCKDOWN_MODE_COUNT)
		return FALSE;

	if (scope < LOCKDOWN_SCOPE_ALL || scope >= LOCKDOWN_SCOPE_COUNT)
		return FALSE;

	// back to normal: the session goes and takes every lockdown filter with it
	if (mode == LOCKDOWN_NORMAL)
	{
		wfp_lockdown_close_locked ();

		return TRUE;
	}

	// the filters sit in bwall classic's sublayer, which only exists while the filters are on
	if (s_lockdown_isremoving || !wfp_isfiltersinstalled () || !wfp_lockdown_openhandle ())
	{
		return FALSE;
	}

	if (!s_lockdown_guids)
		s_lockdown_guids = r_obj_createarray (sizeof (GUID), 0x10, NULL);

	new_guids = r_obj_createarray (sizeof (GUID), 0x10, NULL);

	for (ULONG_PTR i = 0; i < r_obj_getarraysize (s_lockdown_guids); i++)
	{
		guid = (LPCGUID)r_obj_getarrayitem (s_lockdown_guids, i);

		if (guid)
			acl_setfiltersecurity (s_lockdown_engine, guid, FALSE, DBG_ARG);
	}

	// old and new filters swap in one transaction, so there is no moment without a lockdown
	// and none with both; a failure anywhere keeps the previous mode's filters
	if (wfp_transact_start (s_lockdown_engine, DBG_ARG))
	{
		for (ULONG_PTR i = 0; i < r_obj_getarraysize (s_lockdown_guids); i++)
		{
			guid = (LPCGUID)r_obj_getarrayitem (s_lockdown_guids, i);

			if (guid)
				wfp_deletefilter (s_lockdown_engine, guid, DBG_ARG);
		}

		if (wfp_lockdown_createfilters (s_lockdown_engine, mode, scope, new_guids))
		{
			is_success = wfp_transact_commit (s_lockdown_engine, DBG_ARG); // aborts by itself on failure
		}
		else
		{
			FwpmTransactionAbort0 (s_lockdown_engine);
		}
	}

	if (is_success)
	{
		r_obj_movereference ((PVOID_PTR)&s_lockdown_guids, new_guids);

		_InterlockedExchange (&config.lockdown_mode, mode);
		_InterlockedExchange (&config.lockdown_scope, scope);
	}
	else
	{
		r_obj_dereference (new_guids);

		r_log_v (LOG_LEVEL_ERROR, &GUID_TrayIcon, L"wfp_lockdown_apply", STATUS_UNSUCCESSFUL, L"mode %d (scope %d) could not be applied, mode %d (scope %d) stays", mode, scope, config.lockdown_mode, config.lockdown_scope);
	}

	for (ULONG_PTR i = 0; i < r_obj_getarraysize (s_lockdown_guids); i++)
	{
		guid = (LPCGUID)r_obj_getarrayitem (s_lockdown_guids, i);

		if (guid)
			acl_setfiltersecurity (s_lockdown_engine, guid, TRUE, DBG_ARG);
	}

	return is_success;
}

BOOLEAN wfp_lockdown_apply (
	_In_ ENUM_LOCKDOWN_MODE mode,
	_In_ ENUM_LOCKDOWN_SCOPE scope
)
{
	BOOLEAN applied;

	r_queuedlock_acquireexclusive (&lock_lockdown);
	applied = wfp_lockdown_apply_locked (mode, scope);
	r_queuedlock_releaseexclusive (&lock_lockdown);

	return applied;
}

VOID wfp_lockdown_refresh ()
{
	r_queuedlock_acquireexclusive (&lock_lockdown);

	if (config.lockdown_mode == LOCKDOWN_RESTRICTED)
		wfp_lockdown_apply_locked (LOCKDOWN_RESTRICTED, (ENUM_LOCKDOWN_SCOPE)config.lockdown_scope);

	r_queuedlock_releaseexclusive (&lock_lockdown);
}

VOID wfp_lockdown_close ()
{
	r_queuedlock_acquireexclusive (&lock_lockdown);

	wfp_lockdown_close_locked ();

	r_queuedlock_releaseexclusive (&lock_lockdown);
}

static VOID wfp_lockdown_setremoving (
	_In_ BOOLEAN is_removing
)
{
	r_queuedlock_acquireexclusive (&lock_lockdown);

	if (is_removing)
		wfp_lockdown_close_locked ();

	s_lockdown_isremoving = is_removing;

	r_queuedlock_releaseexclusive (&lock_lockdown);
}

VOID NTAPI wfp_applythread (
	_In_ PVOID arglist
)
{
	PITEM_CONTEXT context;
	ENUM_TRIAL_ACTION trial_action;
	HANDLE engine_handle;
	HWND hwnd;
	BOOLEAN is_install;
	BOOLEAN is_last;
	BOOLEAN is_skip = FALSE;
	BOOLEAN is_installed = FALSE;
	BOOLEAN is_confirmfailed = FALSE;
	BOOLEAN was_removed;

	// Full installs/removals and standalone partial applies must not overlap.
	r_queuedlock_acquireexclusive (&lock_apply);

	context = (PITEM_CONTEXT)arglist;
	engine_handle = wfp_getenginehandle ();
	hwnd = context->hwnd;
	is_install = !!context->is_install;
	trial_action = context->trial_action;

	// remote lockout guard (remoteguard.c): config.is_filterstrial only ever changes here,
	// under lock_apply
	switch (trial_action)
	{
		case TRIAL_START:
		{
			// a dynamic session that cannot be opened means no trial, and the guard exists so
			// that the filters are never switched on without one
			if (wfp_opentrialhandle ())
			{
				config.is_filterstrial = TRUE;
			}
			else
			{
				is_skip = TRUE;
			}

			break;
		}

		case TRIAL_CONFIRM:
		{
			// the full install below replaces the trial filters with persistent ones through
			// the normal handle, the trial session is closed once that is done
			if (config.is_filterstrial)
			{
				config.is_filterstrial = FALSE;
			}
			else
			{
				is_skip = TRUE; // already reverted, e.g. switched off in the meantime
			}

			break;
		}

		case TRIAL_REVERT:
		default:
		{
			// switching the filters off while they are on trial is a revert as well
			if (trial_action == TRIAL_REVERT || (!is_install && config.is_filterstrial))
			{
				trial_action = TRIAL_REVERT;

				if (config.is_filterstrial)
				{
					config.is_filterstrial = FALSE;

					// the trial filters vanish with their session; only then can the
					// uninstall below remove the sublayer they referenced.
					wfp_closetrialhandle ();

					is_install = FALSE;
				}
				else
				{
					is_skip = TRUE;
				}
			}

			break;
		}
	}

	if (!is_skip)
	{
		if (config.is_neteventset)
			netevents_unsubscribe (engine_handle);

		if (is_install)
		{
			was_removed = !!InterlockedExchange (&s_is_filtersremoved, FALSE);

			// provider and sublayer always go through the normal handle; on trial they have
			// to stay persistent so that the confirmed filters can later be added below them
			if (wfp_initialize (context->hwnd, engine_handle))
				wfp_installfilters_ex (wfp_getfilterhandle (engine_handle), &is_installed);

			InterlockedExchange (&s_wfp_installcommitted, is_installed);

			if (is_installed)
				wfp_forgetfailures ();
			else if (was_removed || wfp_hasnofilters (engine_handle))
				InterlockedExchange (&s_is_filtersremoved, TRUE);

			if (trial_action == TRIAL_CONFIRM)
			{
				if (is_installed)
				{
					wfp_closetrialhandle ();
				}
				else
				{
					// the trial filters are the only ones in place: they stay, still on trial
					config.is_filterstrial = TRUE;

					is_confirmfailed = TRUE;
				}
			}
		}
		else
		{
			InterlockedExchange (&s_wfp_installcommitted, FALSE);

			// the lockdown filters reference the sublayer that goes away below
			wfp_lockdown_setremoving (TRUE);

			// without the provider nothing of ours is left (another process removed it, see
			// main_resyncfilters), only the ids to forget
			if (s_is_filtersremoved || !wfp_isfiltersabsent ())
			{
				if (wfp_destroyfilters (engine_handle))
				{
					wfp_forgetfailures ();

					if (wfp_uninitialize (engine_handle, TRUE))
					{
						InterlockedExchange (&s_is_filtersremoved, FALSE);
					}
					else
					{
						InterlockedExchange (&s_is_filtersremoved, TRUE);

						r_log (LOG_LEVEL_CRITICAL, &GUID_TrayIcon, L"wfp_uninitialize", STATUS_UNSUCCESSFUL, L"the filters are gone, but the filter provider could not be removed");
					}
				}
				else
				{
					r_log (LOG_LEVEL_CRITICAL, &GUID_TrayIcon, L"wfp_destroyfilters", STATUS_UNSUCCESSFUL, L"the filters could not be removed, they stay active");

					// deletions left from before a trial
					if (s_is_deletepending)
						wfp_armretry ();
				}
			}
			else
			{
				wfp_clearfilter_ids ();
			}

			wfp_lockdown_setremoving (FALSE);
		}

		if (config.is_neteventset)
			netevents_subscribe (context->hwnd, engine_handle);
	}

	is_last = (_InterlockedDecrement (&g_wfp_queue_count) == 0);

	events_post (WM_MODEL_FILTERS, MODEL_CHANGE_RESET, is_last);

	r_freelist_deleteitem (&g_context_free_list, context);

	r_queuedlock_releaseexclusive (&lock_apply);
	wfp_setbusy (FALSE);

	// after the lock: a failed save shows its error, and while that waits for the user no other
	// apply may wait for lock_apply
	rulesfile_save (hwnd);

	// a trial only started when its filters are in place; the dynamic session alone is not enough
	if (trial_action != TRIAL_NONE)
		remoteguard_onapplied (hwnd, trial_action, (trial_action == TRIAL_START) ? is_installed : (!is_skip && !is_confirmfailed));
}

static VOID NTAPI wfp_removethread (
	_In_ PVOID arglist
)
{
	PITEM_CONTEXT context;
	PITEM_APP ptr_app;
	PITEM_RULE ptr_rule;
	PR_ARRAY guids;
	PR_LIST apps;
	PR_LIST rules;

	context = (PITEM_CONTEXT)arglist;
	apps = (PR_LIST)context->base_address;
	rules = (PR_LIST)context->lparam;

	guids = r_obj_createarray (sizeof (GUID), 0x10, NULL);

	wfp_setbusy (TRUE);
	r_queuedlock_acquireexclusive (&lock_apply);

	for (ULONG_PTR i = 0; apps && i < r_obj_getlistsize (apps); i++)
	{
		ptr_app = (PITEM_APP)r_obj_getlistitem (apps, i);

		if (ptr_app)
			rulesfile_takeappfilters_locked (ptr_app, guids);
	}

	for (ULONG_PTR i = 0; rules && i < r_obj_getlistsize (rules); i++)
	{
		ptr_rule = (PITEM_RULE)r_obj_getlistitem (rules, i);

		if (ptr_rule && !r_obj_isempty (ptr_rule->guids))
		{
			r_obj_addarrayitems (guids, ptr_rule->guids->items, ptr_rule->guids->count);

			r_obj_cleararray (ptr_rule->guids);
		}
	}

	if (!r_obj_isempty2 (guids) && !wfp_isfiltersabsent ())
		wfp_deletefilters_locked (wfp_getenginehandle (), guids, DBG_ARG);

	r_queuedlock_releaseexclusive (&lock_apply);
	wfp_setbusy (FALSE);

	// a removed app loses its "Trusted apps only" permit as well; this is the worker thread,
	// where the wait for lock_lockdown holds up no window
	wfp_lockdown_refresh ();

	r_obj_dereference (guids);

	if (apps)
		r_obj_dereference (apps);

	if (rules)
		r_obj_dereference (rules);

	r_freelist_deleteitem (&g_context_free_list, context);
}

VOID wfp_removeitems (
	_In_opt_ PR_LIST apps,
	_In_opt_ PR_LIST rules
)
{
	PITEM_CONTEXT context;

	if ((!apps || !r_obj_getlistsize (apps)) && (!rules || !r_obj_getlistsize (rules)))
		return;

	context = (PITEM_CONTEXT)r_freelist_allocateitem (&g_context_free_list);

	context->hwnd = NULL;
	context->base_address = apps ? r_obj_reference (apps) : NULL;
	context->lparam = (LPARAM)(rules ? r_obj_reference (rules) : NULL);
	context->trial_action = TRIAL_NONE;

	r_workqueue_queueitem (&g_wfp_queue, &wfp_removethread, context);
}

VOID wfp_firewallenable (
	_In_ BOOLEAN is_enable
)
{
	NET_FW_PROFILE_TYPE2 profile_types[] = {NET_FW_PROFILE2_DOMAIN, NET_FW_PROFILE2_PRIVATE, NET_FW_PROFILE2_PUBLIC};
	INetFwPolicy2 *INetFwPolicy = NULL;
	HRESULT status;

	status = CoCreateInstance (&CLSID_NetFwPolicy2, NULL, CLSCTX_INPROC_SERVER, &IID_INetFwPolicy2, (PVOID_PTR)&INetFwPolicy);

	if (FAILED (status))
	{
		r_log (LOG_LEVEL_INFO, NULL, L"CoCreateInstance", status, L"IID_INetFwPolicy2");

		return;
	}

	for (ULONG_PTR i = 0; i < RTL_NUMBER_OF (profile_types); i++)
	{
		status = INetFwPolicy2_put_FirewallEnabled (INetFwPolicy, profile_types[i], is_enable ? VARIANT_TRUE : VARIANT_FALSE);

		if (FAILED (status))
			r_log_v (LOG_LEVEL_INFO, NULL, L"INetFwPolicy2_put_FirewallEnabled", status, L"%d", profile_types[i]);
	}

	INetFwPolicy2_Release (INetFwPolicy);
}

_Ret_maybenull_
static PR_STRING wfp_getlinktarget (
	_In_ PR_STRING path
)
{
	PR_STRING target = NULL;
	PR_STRING next;

	if (appinfo_isnetworkpath (path))
		return NULL;

	for (ULONG i = 0; i < WFP_MAX_LINKS; i++)
	{
		next = r_path_getlinktarget (target ? &target->sr : &path->sr);

		if (!next)
			return target;

		if (target)
			r_obj_dereference (target);

		target = next;

		// opening it would sign in to that server with the elevated token
		if (appinfo_isnetworkpath (target))
			break;
	}

	r_obj_dereference (target);

	return NULL;
}

_Success_ (NT_SUCCESS (return))
NTSTATUS wfp_getappidfromfilename (
	_Out_ PVOID_PTR byte_blob,
	_In_ PR_STRING path,
	_In_ ENUM_TYPE_DATA type
)
{
	R_STRINGREF path_skip_root;
	PR_STRING original_path;
	PR_STRING path_root;
	PR_STRING target;
	NTSTATUS status;

	*byte_blob = NULL;

	if (type == DATA_APP_REGULAR || type == DATA_APP_NETWORK || type == DATA_APP_SERVICE)
	{
		if (r_str_gethash2 (&path->sr, TRUE) == config.ntoskrnl_hash)
		{
			wfp_byteblob_alloc (byte_blob, path->buffer, path->length + sizeof (UNICODE_NULL));

			return STATUS_SUCCESS;
		}
		else
		{
			// the kernel names a program started through a symbolic link by the target, never by the link
			target = wfp_getlinktarget (path);

			if (target)
			{
				// ".." in a link counts from the real folder, so the joined path is only right without linked folders
				status = r_path_ntpathfromdos (&path->sr, TRUE, TRUE, &original_path);

				if (NT_SUCCESS (status))
				{
					wfp_byteblob_alloc (byte_blob, original_path->buffer, original_path->length + sizeof (UNICODE_NULL));

					r_obj_dereference (original_path);
				}
				else
				{
					status = wfp_getappidfromfilename (byte_blob, target, type);
				}

				r_obj_dereference (target);

				return status;
			}

			status = r_path_ntpathfromdos (&path->sr, TRUE, FALSE, &original_path);

			if (!NT_SUCCESS (status))
			{
				// the file is inaccessible or missing (possibly a low-level driver blocks access),
				// so build the nt path from the root instead. STATUS_OBJECT_PATH_NOT_FOUND means
				// the whole folder is missing, e.g. an app unpacked to a ram disk after bwall classic
				// started; it still gets its filter by path
				if (status == STATUS_OBJECT_NAME_NOT_FOUND || status == STATUS_OBJECT_PATH_NOT_FOUND || status == STATUS_FILE_IS_A_DIRECTORY || status == STATUS_ACCESS_DENIED)
				{
					if (!appinfo_isvalidpath (path))
					{
						return status;
					}
					else
					{
						path_root = r_obj_createstring2 (&path->sr);

						PathStripToRootW (path_root->buffer);

						r_str_trimtonullterminator (&path_root->sr);

						status = r_path_ntpathfromdos (&path_root->sr, FALSE, FALSE, &original_path);

						if (!NT_SUCCESS (status))
						{
							r_obj_dereference (path_root);

							return status;
						}

						r_obj_initializestringref (&path_skip_root, PathSkipRootW (path->buffer));

						r_obj_movereference ((PVOID_PTR)&original_path, r_obj_concatstringrefs (2, &original_path->sr, &path_skip_root));

						r_str_tolower (&original_path->sr); // app ids are lower case, like FwpmGetAppIdFromFileName0 returns them

						r_obj_dereference (path_root);
					}
				}
				else
				{
					return status;
				}
			}

			wfp_byteblob_alloc (byte_blob, original_path->buffer, original_path->length + sizeof (UNICODE_NULL));

			r_obj_dereference (original_path);

			return STATUS_SUCCESS;
		}
	}
	else if (type == DATA_APP_DEVICE || type == DATA_APP_PICO)
	{
		original_path = r_obj_createstring2 (&path->sr);

		if (type == DATA_APP_DEVICE)
			r_str_tolower (&original_path->sr); // app ids are lower case, like FwpmGetAppIdFromFileName0 returns them

		wfp_byteblob_alloc (byte_blob, original_path->buffer, original_path->length + sizeof (UNICODE_NULL));

		r_obj_dereference (original_path);

		return STATUS_SUCCESS;
	}

	return STATUS_FILE_NOT_AVAILABLE;
}

VOID wfp_byteblob_alloc (
	_Out_ PVOID_PTR byte_blob,
	_In_ LPCVOID data,
	_In_ ULONG_PTR bytes_count
)
{
	FWP_BYTE_BLOB *blob;

	blob = (FWP_BYTE_BLOB*)r_mem_allocate (sizeof (FWP_BYTE_BLOB) + bytes_count);

	blob->size = (UINT32)(UINT_PTR)bytes_count;
	blob->data = PTR_ADD_OFFSET (blob, sizeof (FWP_BYTE_BLOB));

	RtlCopyMemory (blob->data, data, bytes_count);

	*byte_blob = blob;
}

VOID wfp_byteblob_free (
	_Inout_ PVOID_PTR byte_blob
)
{
	FWP_BYTE_BLOB *original_blob;

	original_blob = (FWP_BYTE_BLOB*)*byte_blob;
	*byte_blob = NULL;

	if (original_blob)
		r_mem_free (original_blob);
}
