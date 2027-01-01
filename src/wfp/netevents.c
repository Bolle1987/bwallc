// Copyright (c) 2027 Bolle - https://github.com/Bolle1987
// simplewall: Copyright (c) 2016-2026 Henry++

#include "lib/routine.h"
#include "wfp/netevents.h"
#include "res/resource.h"
#include "app/app_frame.h"
#include "app/messagebox.h"
#include "app/messages.h"
#include "core/appinfo.h"
#include "core/autorule.h"
#include "core/config_keys.h"
#include "core/events.h"
#include "core/filtersoff.h"
#include "core/logfile.h"
#include "core/model.h"
#include "core/netaddr.h"
#include "core/packages.h"
#include "core/rules_xml.h"
#include "core/rulesfile.h"
#include "core/state.h"
#include "wfp/layers.h"
#include "wfp/wfp.h"
#include "ui/logview.h"
#include "ui/netmon.h"
#include "ui/notifications.h"

// the callback never waits for free capacity or logs an overflow itself; a worker reports the dropped
// count
#define NETEVENTS_QUEUE_CAPACITY 8192
static volatile LONG s_log_queued = 0;
static volatile LONG64 s_log_dropped = 0;
static volatile LONG64 s_log_last_warning = 0;

static BOOLEAN netevents_reservequeue ()
{
	if (InterlockedIncrement (&s_log_queued) <= NETEVENTS_QUEUE_CAPACITY)
		return TRUE;

	InterlockedDecrement (&s_log_queued);
	InterlockedIncrement64 (&s_log_dropped);
	return FALSE;
}

static VOID netevents_reportdropped ()
{
	LONG64 now = (LONG64)GetTickCount64 ();
	LONG64 previous = InterlockedCompareExchange64 (&s_log_last_warning, 0, 0);
	LONG64 dropped;

	if (now - previous < 30000 || !InterlockedCompareExchange64 (&s_log_dropped, 0, 0))
		return;
	if (InterlockedCompareExchange64 (&s_log_last_warning, now, previous) != previous)
		return;

	dropped = InterlockedExchange64 (&s_log_dropped, 0);
	if (dropped)
		r_log_v (LOG_LEVEL_WARNING, NULL, L"netevents_queue", 0, L"%lld events dropped because the log queue was full", dropped);
}

static VOID netevents_subscribe_note (
	_Inout_updates_ (buffer_length) LPWSTR buffer,
	_In_ ULONG_PTR buffer_length,
	_In_ LPCWSTR version,
	_In_ NTSTATUS status,
	_Inout_ PNTSTATUS first_status
)
{
	if (status != ERROR_SUCCESS && *first_status == ERROR_SUCCESS)
		*first_status = status;

	r_str_appendformat (buffer, buffer_length, L"%sv%s 0x%lX", buffer[0] ? L", " : L"", version, (ULONG)status);
}

VOID netevents_showsubscribeerror (
	_In_ HWND hwnd,
	_In_ ULONG kind,
	_In_ NTSTATUS status
)
{
	static BOOLEAN is_shown = FALSE;
	static BOOLEAN is_pending = FALSE;
	static ULONG pending_kind;
	static NTSTATUS pending_status;

	LPCWSTR hint;

	// a dialog is open: its message loop delivers the next failure, which waits for it to close
	// instead of stacking a second dialog on top. Only the newest one waits.
	if (is_shown)
	{
		pending_kind = kind;
		pending_status = status;
		is_pending = TRUE;

		return;
	}

	is_shown = TRUE;

	while (TRUE)
	{
		if (kind == NETEVENTS_ERROR_LIBRARY)
		{
			messagebox_error (hwnd, r_locale_getstring (IDS_FWPUCLNT_FAILED), status, NULL, ET_NATIVE);
		}
		else
		{
			// here ERROR_DISK_FULL does not mean a full disk: the base filtering engine reports an exhausted
			// internal limit with it
			hint = (status == ERROR_DISK_FULL) ? r_locale_getstring (IDS_LOGSUBSCRIBE_DISKFULL_HINT) : NULL;

			messagebox_errortext (hwnd, r_locale_getstring (IDS_LOGSUBSCRIBE_FAILED), status, hint, NULL, ET_WINDOWS);
		}

		if (!is_pending)
			break;

		kind = pending_kind;
		status = pending_status;
		is_pending = FALSE;
	}

	is_shown = FALSE;
}

// The apply worker subscribes while it holds lock_apply, and a dialog on its thread would stop
// every apply, and every ui path that waits for lock_apply, until the user closes it. Another
// thread therefore hands the dialog to the ui thread, which shows it owned by the main window.
static VOID netevents_reportsubscribeerror (
	_In_ HWND hwnd,
	_In_ ULONG kind,
	_In_ NTSTATUS status
)
{
	if (events_isuithread ())
	{
		netevents_showsubscribeerror (hwnd, kind, status);
	}
	else if (!PostMessageW (hwnd, WM_NETEVENTS_SUBSCRIBEFAILED, (WPARAM)kind, (LPARAM)(ULONG)status))
	{
		r_log (LOG_LEVEL_WARNING, NULL, TEXT (__FUNCTION__), status, NULL);
	}
}

VOID netevents_subscribe (
	_In_opt_ HWND hwnd,
	_In_ HANDLE engine_handle
)
{
	static R_INITONCE init_once = PR_INITONCE_INIT;
	static FWPMNES4 _FwpmNetEventSubscribe4 = NULL;
	static FWPMNES3 _FwpmNetEventSubscribe3 = NULL;
	static FWPMNES2 _FwpmNetEventSubscribe2 = NULL;

	FWPM_NET_EVENT_ENUM_TEMPLATE0 enum_template = {0};
	FWPM_NET_EVENT_SUBSCRIPTION0 subscription = {0};
	HANDLE current_handle, new_handle = NULL;
	HINSTANCE hfwpuclnt;
	WCHAR attempts[128] = {0};
	LPCWSTR hint;
	NTSTATUS first_status = ERROR_SUCCESS;
	NTSTATUS status;
	BOOLEAN is_libraryfailed = FALSE;

	current_handle =_InterlockedCompareExchangePointer ((volatile PVOID_PTR)&config.hnetevent, NULL, NULL);

	if (current_handle)
		return;

	if (r_initonce_begin (&init_once))
	{
		status = r_sys_loadlibrary2 (L"fwpuclnt.dll", 0, &hfwpuclnt);

		if (NT_SUCCESS (status))
		{
			_FwpmNetEventSubscribe4 = (FWPMNES4)r_sys_getprocaddress (hfwpuclnt, "FwpmNetEventSubscribe4", 0);
			_FwpmNetEventSubscribe3 = (FWPMNES3)r_sys_getprocaddress (hfwpuclnt, "FwpmNetEventSubscribe3", 0);
			_FwpmNetEventSubscribe2 = (FWPMNES2)r_sys_getprocaddress (hfwpuclnt, "FwpmNetEventSubscribe2", 0);

			// fwpuclnt.dll stays loaded, the cached function pointers point into it
		}
		else
		{
			is_libraryfailed = TRUE;

			if (hwnd)
			{
				netevents_reportsubscribeerror (hwnd, NETEVENTS_ERROR_LIBRARY, status);
			}
			else
			{
				r_log (LOG_LEVEL_WARNING, NULL, L"r_sys_loadlibrary", status, L"fwpuclnt.dll");
			}
		}

		r_initonce_end (&init_once);
	}

	subscription.sessionKey = config.session_key;
	subscription.enumTemplate = &enum_template;

	status = ERROR_SERVICE_NOT_ACTIVE;

	// every fallback below overwrites status, but the failure of the newest version is the one
	// that matters on a current system, and the older ones may fail for a different reason.
	// Keep the first failure for the message and the hint, and every attempt for the log.

	// win10rs5+
	if (_FwpmNetEventSubscribe4)
	{
		status = _FwpmNetEventSubscribe4 (engine_handle, &subscription, &netevents_callback4, NULL, &new_handle);
		netevents_subscribe_note (attempts, RTL_NUMBER_OF (attempts), L"4", status, &first_status);
	}

	// win10rs4+
	if ((status != ERROR_SUCCESS) && _FwpmNetEventSubscribe3)
	{
		status = _FwpmNetEventSubscribe3 (engine_handle, &subscription, &netevents_callback3, NULL, &new_handle);
		netevents_subscribe_note (attempts, RTL_NUMBER_OF (attempts), L"3", status, &first_status);
	}

	// win10th1+
	if ((status != ERROR_SUCCESS) && _FwpmNetEventSubscribe2)
	{
		status = _FwpmNetEventSubscribe2 (engine_handle, &subscription, &netevents_callback2, NULL, &new_handle);
		netevents_subscribe_note (attempts, RTL_NUMBER_OF (attempts), L"2", status, &first_status);
	}

	if (status != ERROR_SUCCESS)
	{
		// If no subscribe API was called, report the fallback status.
		if (first_status == ERROR_SUCCESS)
			first_status = status;

		r_log (LOG_LEVEL_WARNING, NULL, L"FwpmNetEventSubscribe", first_status, attempts);

		// the load failure of this very call was just reported, a second dialog would say the same
		if (is_libraryfailed)
		{
		}
		else if (hwnd)
		{
			netevents_reportsubscribeerror (hwnd, NETEVENTS_ERROR_SUBSCRIBE, first_status);
		}
		else
		{
			// ERROR_DISK_FULL is an exhausted limit of the engine
			hint = (first_status == ERROR_DISK_FULL) ? r_locale_getstring (IDS_LOGSUBSCRIBE_DISKFULL_HINT) : NULL;

			r_log (LOG_LEVEL_WARNING, NULL, L"FwpmNetEventSubscribe", first_status, hint);
		}
	}

	// the toolbar belongs to the ui thread; the apply thread subscribes as well and must not send
	// to it while the ui thread may wait for lock_apply (toolbar_onmodelevent)
	if (events_isuithread ())
	{
		r_toolbar_enablebutton (config.hrebar, IDC_TOOLBAR, IDM_ENABLENOTIFICATIONS_CHK, (status == ERROR_SUCCESS));
	}
	else
	{
		events_post (WM_MODEL_NETEVENTS, MODEL_CHANGE_CHANGED, (status == ERROR_SUCCESS));
	}

	current_handle = _InterlockedCompareExchangePointer ((volatile PVOID_PTR)&config.hnetevent, new_handle, NULL);

	if (current_handle)
	{
		if (new_handle)
			FwpmNetEventUnsubscribe0 (engine_handle, new_handle);
	}

	if (r_config_getboolean (CFG_LOG_ENABLED, FALSE, NULL))
		logfile_init (TRUE);
}

VOID netevents_unsubscribe (
	_In_ HANDLE engine_handle
)
{
	HANDLE current_handle;
	ULONG status;

	logfile_init (FALSE);

	current_handle = _InterlockedCompareExchangePointer ((volatile PVOID_PTR)&config.hnetevent, NULL, config.hnetevent);

	if (!current_handle)
		return;

	status = FwpmNetEventUnsubscribe0 (engine_handle, current_handle);

	if (status != ERROR_SUCCESS)
		r_log (LOG_LEVEL_WARNING, NULL, L"FwpmNetEventUnsubscribe", status, NULL);
}

VOID netevents_setoption (
	_In_ HANDLE engine_handle
)
{
	FWP_VALUE0 val;
	UINT32 mask = 0;
	ULONG status;

	if (!r_config_getboolean (CFG_EXCLUDE_INBOUND, FALSE, NULL))
		mask |= FWPM_NET_EVENT_KEYWORD_INBOUND_MCAST | FWPM_NET_EVENT_KEYWORD_INBOUND_BCAST;

	// also while an app is flagged "Report allowed connections"; netevents_callback then lets through only
	// that app's allowed events
	if (!r_config_getboolean (CFG_EXCLUDE_CLASSIFY_ALLOW, TRUE, NULL) || config.is_connectnotify)
		mask |= FWPM_NET_EVENT_KEYWORD_CLASSIFY_ALLOW;

	if (r_sys_isosversiongreaterorequal (WINDOWS_10_19H1) && !r_config_getboolean (CFG_EXCLUDE_PORT_SCANNING_DROP, FALSE, NULL))
		mask |= FWPM_NET_EVENT_KEYWORD_PORT_SCANNING_DROP;

	RtlZeroMemory (&val, sizeof (FWP_VALUE0));

	val.type = FWP_UINT32;
	val.uint32 = mask;

	status = FwpmEngineSetOption0 (engine_handle, FWPM_ENGINE_NET_EVENT_MATCH_ANY_KEYWORDS, &val);

	if (status != ERROR_SUCCESS)
		r_log (LOG_LEVEL_WARNING, NULL, L"FwpmEngineSetOption0", status, L"FWPM_ENGINE_NET_EVENT_MATCH_ANY_KEYWORDS");

	RtlZeroMemory (&val, sizeof (FWP_VALUE0));

	val.type = FWP_UINT32;
	val.uint32 = !r_config_getboolean (CFG_EXCLUDE_IPSEC_CONNECTIONS, FALSE, NULL);

	status = FwpmEngineSetOption0 (engine_handle, FWPM_ENGINE_MONITOR_IPSEC_CONNECTIONS, &val);

	if (status != ERROR_SUCCESS)
		r_log (LOG_LEVEL_WARNING, NULL, L"FwpmEngineSetOption0", status, L"FWPM_ENGINE_MONITOR_IPSEC_CONNECTIONS");
}

VOID netevents_refreshconnectnotify (
	VOID
)
{
	BOOLEAN is_active;

	is_active = rulesfile_isanyappnotifyonconnect ();

	if (is_active == config.is_connectnotify)
		return;

	config.is_connectnotify = is_active;

	// before the engine is up, wfp_initialize sets the mask itself
	if (config.is_neteventset)
		netevents_setoption (wfp_getenginehandle ());
}

static BOOLEAN netevents_isconnectnotify (
	_In_ PITEM_LOG_CALLBACK log
)
{
	PR_STRING sid_string = NULL, path, string;
	PITEM_APP ptr_app;
	ULONG app_hash = 0;
	BOOLEAN is_notify = FALSE;

	if ((log->flags & FWPM_NET_EVENT_FLAG_PACKAGE_ID_SET) == FWPM_NET_EVENT_FLAG_PACKAGE_ID_SET && log->package_id)
	{
		if (RtlValidSid (log->package_id) && !RtlEqualSid (log->package_id, &SeNobodySid))
		{
			if (NT_SUCCESS (r_str_fromsid (log->package_id, &sid_string)))
			{
				if (packages_isexists (sid_string))
					app_hash = r_str_gethash2 (&sid_string->sr, TRUE);

				r_obj_dereference (sid_string);
			}
		}
	}

	if (!app_hash && (log->flags & FWPM_NET_EVENT_FLAG_APP_ID_SET) == FWPM_NET_EVENT_FLAG_APP_ID_SET && log->app_id)
	{
		string = r_obj_createstring ((LPCWSTR)(log->app_id));
		path = r_path_dospathfromnt (&string->sr);

		app_hash = r_str_gethash2 (&path->sr, TRUE);

		r_obj_dereference (path);
		r_obj_dereference (string);
	}

	ptr_app = rulesfile_getappitem (app_hash);

	if (ptr_app)
	{
		is_notify = ptr_app->is_notifyonconnect && ptr_app->type != DATA_APP_SERVICE;

		r_obj_dereference (ptr_app);
	}

	return is_notify;
}

VOID CALLBACK netevents_callback (
	_In_ PITEM_LOG_CALLBACK log
)
{
	PR_STRING filter_name = NULL, layer_name, path, sid_string = NULL;
	FWPM_FILTER0 *filter_ptr = NULL;
	FWPM_LAYER0 *layer_ptr = NULL;
	PITEM_LOG ptr_log;
	HANDLE engine_handle;
	WCHAR buffer[0x80];
	GUID layer_guid;
	ULONG filter_weight = 0;
	BOOLEAN is_myprovider = FALSE;
	BOOLEAN is_lockdown = FALSE;
	ULONG status;

	if ((log->filter_id) == 0 || (log->layer_id) == 0)
		return;

	// with allowed events excluded they only arrive for "Report allowed connections", and only that
	// app's events go on, to the balloon but not to the filter log (netevents_logthread)
	if (log->is_allow && r_config_getboolean (CFG_EXCLUDE_CLASSIFY_ALLOW, TRUE, NULL))
	{
		if (!config.is_connectnotify || !netevents_isconnectnotify (log))
			return;
	}

	engine_handle = wfp_getenginehandle ();

	if (!engine_handle)
		return;

	status = FwpmLayerGetById0 (engine_handle, log->layer_id, &layer_ptr);

	if (status != ERROR_SUCCESS || !layer_ptr)
	{
		if (status != ERROR_SUCCESS && status != FWP_E_LAYER_NOT_FOUND)
		{
			r_log (LOG_LEVEL_WARNING, NULL, L"FwpmLayerGetById0", status, NULL);
		}
		else
		{
			r_log (LOG_LEVEL_INFO, NULL, L"FwpmLayerGetById0", status, L"net event dropped (layer not found)");
		}

		return;
	}

	if (IsEqualGUID (&layer_ptr->layerKey, &FWPM_LAYER_ALE_FLOW_ESTABLISHED_V4) || IsEqualGUID (&layer_ptr->layerKey, &FWPM_LAYER_ALE_FLOW_ESTABLISHED_V6))
	{
		FwpmFreeMemory0 ((PVOID_PTR)&layer_ptr);
		return;
	}

	{
		// msFwpDirection names the packet that triggered the classify, which can differ from the direction of
		// the connection during a re-authorization (OUT on RECV_ACCEPT for an inbound flow); the ALE layer
		// defines it unambiguously. Where layers_getdirection has no answer, the event's own direction stays.
		FWP_DIRECTION layer_direction;

		if (layers_getdirection (&layer_ptr->layerKey, &layer_direction))
			log->direction = layer_direction;
	}

	RtlCopyMemory (&layer_guid, &layer_ptr->layerKey, sizeof (GUID));

	FwpmFreeMemory0 ((PVOID_PTR)&layer_ptr);

	status = FwpmFilterGetById0 (engine_handle, log->filter_id, &filter_ptr);

	if (status != ERROR_SUCCESS || !filter_ptr) // FwpmFilterGetById0 can return ERROR_SUCCESS and still leave filter_ptr at NULL, so both have to be checked
	{
		if (status != ERROR_SUCCESS && status != FWP_E_FILTER_NOT_FOUND)
		{
			r_log (LOG_LEVEL_WARNING, NULL, L"FwpmFilterGetById0", status, NULL);
		}
		else
		{
			r_log (LOG_LEVEL_INFO, NULL, L"FwpmFilterGetById0", status, L"net event dropped (filter not found)");
		}

		return;
	}

	layer_name = wfp_getlayername (&layer_guid);

	if (!r_str_isempty (filter_ptr->displayData.description))
	{
		filter_name = r_obj_createstring (filter_ptr->displayData.description);
	}
	else if (!r_str_isempty (filter_ptr->displayData.name))
	{
		filter_name = r_obj_createstring (filter_ptr->displayData.name);
	}

	if (filter_ptr->weight.type == FWP_UINT8)
	{
		filter_weight = (ULONG)(filter_ptr->weight.uint8);
	}
	else if (filter_ptr->weight.type == FWP_UINT16)
	{
		filter_weight = (ULONG)(filter_ptr->weight.uint16);
	}
	else if (filter_ptr->weight.type == FWP_UINT32)
	{
		filter_weight = (ULONG)(filter_ptr->weight.uint32);
	}
	else if (filter_ptr->weight.type == FWP_UINT64 && filter_ptr->weight.uint64)
	{
		// FWP_UINT64 is stored by pointer
		filter_weight = (ULONG)(*(filter_ptr->weight.uint64));
	}

	// a missing providerKey counts as somebody else's: is_myprovider gates both the notification and the
	// ui log, so only what is positively ours may pass
	if (filter_ptr->providerKey)
	{
		if (IsEqualGUID (filter_ptr->providerKey, &GUID_WfpProvider))
		{
			is_myprovider = TRUE;
		}
		else if (IsEqualGUID (filter_ptr->providerKey, &GUID_WfpProviderLockdown))
		{
			// the lockdown filters are bwall classic's own as well, just in a provider of their own
			is_myprovider = TRUE;
			is_lockdown = TRUE;
		}
	}

	FwpmFreeMemory0 ((PVOID_PTR)&filter_ptr);

	ptr_log = (PITEM_LOG)r_obj_allocate (sizeof (ITEM_LOG), &rulesfile_dereferencelog);

	ptr_log->timestamp = r_unixtime_from_filetime (&log->timestamp);

	// drop an invalid or "nobody" package sid, the process is then not an appcontainer
	if ((log->flags & FWPM_NET_EVENT_FLAG_PACKAGE_ID_SET) == FWPM_NET_EVENT_FLAG_PACKAGE_ID_SET && log->package_id)
	{
		if (!RtlValidSid (log->package_id)) // WFP may report the flag set with a bogus sid for a regular (non-appcontainer) process
		{
			log->flags &= ~(FWPM_NET_EVENT_FLAG_PACKAGE_ID_SET);
			log->package_id = NULL;
		}
		else if (RtlEqualSid (log->package_id, &SeNobodySid))
		{
			log->flags &= ~(FWPM_NET_EVENT_FLAG_PACKAGE_ID_SET);
			log->package_id = NULL;
		}
	}

	// win8+
	if ((log->flags & FWPM_NET_EVENT_FLAG_PACKAGE_ID_SET) == FWPM_NET_EVENT_FLAG_PACKAGE_ID_SET && log->package_id)
	{
		if (NT_SUCCESS (r_str_fromsid (log->package_id, &sid_string)))
		{
			if (!packages_isexists (sid_string))
				r_obj_clearreference ((PVOID_PTR)&sid_string);
		}
	}

	// app identity: the package sid of an installed package, else the win32 form of the nt path
	if ((log->flags & FWPM_NET_EVENT_FLAG_PACKAGE_ID_SET) == FWPM_NET_EVENT_FLAG_PACKAGE_ID_SET && sid_string)
	{
		r_obj_swapreference ((PVOID_PTR)&ptr_log->path, sid_string);

		ptr_log->app_hash = r_str_gethash2 (&ptr_log->path->sr, TRUE);
	}
	else if ((log->flags & FWPM_NET_EVENT_FLAG_APP_ID_SET) == FWPM_NET_EVENT_FLAG_APP_ID_SET && log->app_id)
	{
		path = r_obj_createstring ((LPCWSTR)(log->app_id));

		r_obj_movereference ((PVOID_PTR)&ptr_log->path, r_path_dospathfromnt (&path->sr));

		ptr_log->app_hash = r_str_gethash2 (&ptr_log->path->sr, TRUE);

		r_obj_dereference (path);
	}
	else
	{
		ptr_log->app_hash = 0;
	}

	if ((log->flags & FWPM_NET_EVENT_FLAG_USER_ID_SET) == FWPM_NET_EVENT_FLAG_USER_ID_SET && log->user_id)
		r_sys_getusername (log->user_id, TRUE, &ptr_log->username);

	if ((log->flags & FWPM_NET_EVENT_FLAG_IP_VERSION_SET) == FWPM_NET_EVENT_FLAG_IP_VERSION_SET)
	{
		if (log->version == FWP_IP_VERSION_V4)
		{
			ptr_log->af = AF_INET;

			if ((log->flags & FWPM_NET_EVENT_FLAG_REMOTE_ADDR_SET) == FWPM_NET_EVENT_FLAG_REMOTE_ADDR_SET)
				ptr_log->remote_addr.S_un.S_addr = r_byteswap_ulong (log->remote_addr4);

			if ((log->flags & FWPM_NET_EVENT_FLAG_LOCAL_ADDR_SET) == FWPM_NET_EVENT_FLAG_LOCAL_ADDR_SET)
				ptr_log->local_addr.S_un.S_addr = r_byteswap_ulong (log->local_addr4);
		}
		else if (log->version == FWP_IP_VERSION_V6)
		{
			ptr_log->af = AF_INET6;

			if ((log->flags & FWPM_NET_EVENT_FLAG_REMOTE_ADDR_SET) == FWPM_NET_EVENT_FLAG_REMOTE_ADDR_SET && log->remote_addr6)
				RtlCopyMemory (ptr_log->remote_addr6.u.Byte, log->remote_addr6->byteArray16, FWP_V6_ADDR_SIZE);

			if ((log->flags & FWPM_NET_EVENT_FLAG_LOCAL_ADDR_SET) == FWPM_NET_EVENT_FLAG_LOCAL_ADDR_SET && log->local_addr6)
				RtlCopyMemory (ptr_log->local_addr6.u.Byte, log->local_addr6->byteArray16, FWP_V6_ADDR_SIZE);
		}
		else
		{
		}
	}

	if ((log->flags & FWPM_NET_EVENT_FLAG_REMOTE_PORT_SET) == FWPM_NET_EVENT_FLAG_REMOTE_PORT_SET)
		ptr_log->remote_port = log->remote_port;

	if ((log->flags & FWPM_NET_EVENT_FLAG_LOCAL_PORT_SET) == FWPM_NET_EVENT_FLAG_LOCAL_PORT_SET)
		ptr_log->local_port = log->local_port;

	if ((log->flags & FWPM_NET_EVENT_FLAG_IP_PROTOCOL_SET) == FWPM_NET_EVENT_FLAG_IP_PROTOCOL_SET)
	{
		ptr_log->protocol = log->protocol;

		r_str_printf (buffer, RTL_NUMBER_OF (buffer), L"<unknown protocol> (%" TEXT (PRIu8) L")", ptr_log->protocol);

		ptr_log->protocol_str = r_obj_createstring (rules_xml_getprotoname (ptr_log->protocol, ptr_log->af, buffer));
	}

	ptr_log->is_loopback = log->is_loopback;

	ptr_log->is_allow = log->is_allow;

	ptr_log->is_custom = (filter_weight == FWW_RULE_USER) || (filter_weight == FWW_RULE_USER_BLOCK);
	ptr_log->is_system = (filter_weight == FWW_HIGHEST) || (filter_weight == FWW_IMPORTANT);
	ptr_log->is_blocklist = (filter_weight == FWW_RULE_BLOCKLIST);

	ptr_log->direction = (FWP_DIRECTION)log->direction;
	ptr_log->filter_id = log->filter_id;

	ptr_log->is_myprovider = is_myprovider;
	ptr_log->is_lockdown = is_lockdown;

	ptr_log->filter_name = filter_name;
	ptr_log->layer_name = layer_name;

	if (netevents_reservequeue ())
	{
		r_workqueue_queueitem (&g_log_queue, &netevents_logthread, ptr_log);
	}
	else
	{
		r_obj_dereference (ptr_log);
	}

	if (sid_string)
		r_obj_dereference (sid_string);
}

FORCEINLINE BOOLEAN netevents_eventtolog (
	_Out_ PITEM_LOG_CALLBACK log,
	_In_ ULONG version,
	_In_ LPCVOID event_data
)
{
	RtlSecureZeroMemory (log, sizeof (ITEM_LOG_CALLBACK));

	switch (version)
	{
		case WINDOWS_10_RS5:
		{
			const FWPM_NET_EVENT5 *evt = (const FWPM_NET_EVENT5*)event_data;

			if (evt->type == FWPM_NET_EVENT_TYPE_CLASSIFY_DROP && evt->classifyDrop)
			{
				log->layer_id = evt->classifyDrop->layerId;
				log->filter_id = evt->classifyDrop->filterId;
				log->direction = evt->classifyDrop->msFwpDirection;
				log->is_loopback = !!evt->classifyDrop->isLoopback;
			}
			else if (evt->type == FWPM_NET_EVENT_TYPE_IPSEC_KERNEL_DROP && evt->ipsecDrop)
			{
				log->layer_id = evt->ipsecDrop->layerId;
				log->filter_id = evt->ipsecDrop->filterId;
				log->direction = evt->ipsecDrop->direction;
			}
			else if (evt->type == FWPM_NET_EVENT_TYPE_CLASSIFY_ALLOW && evt->classifyAllow)
			{
				log->layer_id = evt->classifyAllow->layerId;
				log->filter_id = evt->classifyAllow->filterId;
				log->direction = evt->classifyAllow->msFwpDirection;
				log->is_loopback = !!evt->classifyAllow->isLoopback;

				log->is_allow = TRUE;
			}
			else if (evt->type == FWPM_NET_EVENT_TYPE_CLASSIFY_DROP_MAC && evt->classifyDropMac)
			{
				log->layer_id = evt->classifyDropMac->layerId;
				log->filter_id = evt->classifyDropMac->filterId;
				log->direction = evt->classifyDropMac->msFwpDirection;
				log->is_loopback = !!evt->classifyDropMac->isLoopback;
			}
			else
			{
				return FALSE;
			}

			switch (log->direction)
			{
				case FWP_DIRECTION_IN:
				case FWP_DIRECTION_INBOUND:
				{
					log->direction = FWP_DIRECTION_INBOUND;
					break;
				}

				case FWP_DIRECTION_OUT:
				case FWP_DIRECTION_OUTBOUND:
				{
					log->direction = FWP_DIRECTION_OUTBOUND;
					break;
				}

				default:
				{
					return FALSE;
				}
			}

			log->flags = evt->header.flags;

			RtlCopyMemory (&log->timestamp, &evt->header.timeStamp, sizeof (FILETIME));

			if ((evt->header.flags & FWPM_NET_EVENT_FLAG_APP_ID_SET) == FWPM_NET_EVENT_FLAG_APP_ID_SET)
				log->app_id = evt->header.appId.data;

			if ((evt->header.flags & FWPM_NET_EVENT_FLAG_PACKAGE_ID_SET) == FWPM_NET_EVENT_FLAG_PACKAGE_ID_SET)
				log->package_id = evt->header.packageSid;

			if ((evt->header.flags & FWPM_NET_EVENT_FLAG_USER_ID_SET) == FWPM_NET_EVENT_FLAG_USER_ID_SET)
				log->user_id = (PSID)(evt->header.userId);

			if ((evt->header.flags & FWPM_NET_EVENT_FLAG_IP_PROTOCOL_SET) == FWPM_NET_EVENT_FLAG_IP_PROTOCOL_SET)
				log->protocol = evt->header.ipProtocol;

			if ((evt->header.flags & FWPM_NET_EVENT_FLAG_REMOTE_PORT_SET) == FWPM_NET_EVENT_FLAG_REMOTE_PORT_SET)
				log->remote_port = evt->header.remotePort;

			if ((evt->header.flags & FWPM_NET_EVENT_FLAG_LOCAL_PORT_SET) == FWPM_NET_EVENT_FLAG_LOCAL_PORT_SET)
				log->local_port = evt->header.localPort;

			if ((evt->header.flags & FWPM_NET_EVENT_FLAG_IP_VERSION_SET) == FWPM_NET_EVENT_FLAG_IP_VERSION_SET)
			{
				log->version = evt->header.ipVersion;

				if (evt->header.ipVersion == FWP_IP_VERSION_V4)
				{
					if ((evt->header.flags & FWPM_NET_EVENT_FLAG_REMOTE_ADDR_SET) == FWPM_NET_EVENT_FLAG_REMOTE_ADDR_SET)
						log->remote_addr4 = evt->header.remoteAddrV4;

					if ((evt->header.flags & FWPM_NET_EVENT_FLAG_LOCAL_ADDR_SET) == FWPM_NET_EVENT_FLAG_LOCAL_ADDR_SET)
						log->local_addr4 = evt->header.localAddrV4;
				}
				else if (evt->header.ipVersion == FWP_IP_VERSION_V6)
				{
					if ((evt->header.flags & FWPM_NET_EVENT_FLAG_REMOTE_ADDR_SET) == FWPM_NET_EVENT_FLAG_REMOTE_ADDR_SET)
						log->remote_addr6 = &evt->header.remoteAddrV6;

					if ((evt->header.flags & FWPM_NET_EVENT_FLAG_LOCAL_ADDR_SET) == FWPM_NET_EVENT_FLAG_LOCAL_ADDR_SET)
						log->local_addr6 = &evt->header.localAddrV6;
				}
				else
				{
					log->version = FWP_IP_VERSION_NONE;
				}
			}
			else
			{
				log->version = FWP_IP_VERSION_NONE;
			}

			return TRUE;
		}

		case WINDOWS_10_RS4:
		{
			const FWPM_NET_EVENT4 *evt = (const FWPM_NET_EVENT4*)event_data;

			if (evt->type == FWPM_NET_EVENT_TYPE_CLASSIFY_DROP && evt->classifyDrop)
			{
				log->layer_id = evt->classifyDrop->layerId;
				log->filter_id = evt->classifyDrop->filterId;
				log->direction = evt->classifyDrop->msFwpDirection;
				log->is_loopback = !!evt->classifyDrop->isLoopback;
			}
			else if (evt->type == FWPM_NET_EVENT_TYPE_IPSEC_KERNEL_DROP && evt->ipsecDrop)
			{
				log->layer_id = evt->ipsecDrop->layerId;
				log->filter_id = evt->ipsecDrop->filterId;
				log->direction = evt->ipsecDrop->direction;
			}
			else if (evt->type == FWPM_NET_EVENT_TYPE_CLASSIFY_ALLOW && evt->classifyAllow)
			{
				log->layer_id = evt->classifyAllow->layerId;
				log->filter_id = evt->classifyAllow->filterId;
				log->direction = evt->classifyAllow->msFwpDirection;
				log->is_loopback = !!evt->classifyAllow->isLoopback;

				log->is_allow = TRUE;
			}
			else if (evt->type == FWPM_NET_EVENT_TYPE_CLASSIFY_DROP_MAC && evt->classifyDropMac)
			{
				log->layer_id = evt->classifyDropMac->layerId;
				log->filter_id = evt->classifyDropMac->filterId;
				log->direction = evt->classifyDropMac->msFwpDirection;
				log->is_loopback = !!evt->classifyDropMac->isLoopback;
			}
			else
			{
				return FALSE;
			}

			switch (log->direction)
			{
				case FWP_DIRECTION_IN:
				case FWP_DIRECTION_INBOUND:
				{
					log->direction = FWP_DIRECTION_INBOUND;
					break;
				}

				case FWP_DIRECTION_OUT:
				case FWP_DIRECTION_OUTBOUND:
				{
					log->direction = FWP_DIRECTION_OUTBOUND;
					break;
				}

				default:
				{
					return FALSE;
				}
			}

			log->flags = evt->header.flags;

			RtlCopyMemory (&log->timestamp, &evt->header.timeStamp, sizeof (FILETIME));

			if ((evt->header.flags & FWPM_NET_EVENT_FLAG_APP_ID_SET) == FWPM_NET_EVENT_FLAG_APP_ID_SET)
				log->app_id = evt->header.appId.data;

			if ((evt->header.flags & FWPM_NET_EVENT_FLAG_PACKAGE_ID_SET) == FWPM_NET_EVENT_FLAG_PACKAGE_ID_SET)
				log->package_id = evt->header.packageSid;

			if ((evt->header.flags & FWPM_NET_EVENT_FLAG_USER_ID_SET) == FWPM_NET_EVENT_FLAG_USER_ID_SET)
				log->user_id = (PSID)(evt->header.userId);

			if ((evt->header.flags & FWPM_NET_EVENT_FLAG_IP_PROTOCOL_SET) == FWPM_NET_EVENT_FLAG_IP_PROTOCOL_SET)
				log->protocol = evt->header.ipProtocol;

			if ((evt->header.flags & FWPM_NET_EVENT_FLAG_REMOTE_PORT_SET) == FWPM_NET_EVENT_FLAG_REMOTE_PORT_SET)
				log->remote_port = evt->header.remotePort;

			if ((evt->header.flags & FWPM_NET_EVENT_FLAG_LOCAL_PORT_SET) == FWPM_NET_EVENT_FLAG_LOCAL_PORT_SET)
				log->local_port = evt->header.localPort;

			if ((evt->header.flags & FWPM_NET_EVENT_FLAG_IP_VERSION_SET) == FWPM_NET_EVENT_FLAG_IP_VERSION_SET)
			{
				log->version = evt->header.ipVersion;

				if (evt->header.ipVersion == FWP_IP_VERSION_V4)
				{
					if ((evt->header.flags & FWPM_NET_EVENT_FLAG_REMOTE_ADDR_SET) == FWPM_NET_EVENT_FLAG_REMOTE_ADDR_SET)
						log->remote_addr4 = evt->header.remoteAddrV4;

					if ((evt->header.flags & FWPM_NET_EVENT_FLAG_LOCAL_ADDR_SET) == FWPM_NET_EVENT_FLAG_LOCAL_ADDR_SET)
						log->local_addr4 = evt->header.localAddrV4;
				}
				else if (evt->header.ipVersion == FWP_IP_VERSION_V6)
				{
					if ((evt->header.flags & FWPM_NET_EVENT_FLAG_REMOTE_ADDR_SET) == FWPM_NET_EVENT_FLAG_REMOTE_ADDR_SET)
						log->remote_addr6 = &evt->header.remoteAddrV6;

					if ((evt->header.flags & FWPM_NET_EVENT_FLAG_LOCAL_ADDR_SET) == FWPM_NET_EVENT_FLAG_LOCAL_ADDR_SET)
						log->local_addr6 = &evt->header.localAddrV6;
				}
				else
				{
					log->version = FWP_IP_VERSION_NONE;
				}
			}
			else
			{
				log->version = FWP_IP_VERSION_NONE;
			}

			return TRUE;
		}

		case WINDOWS_10_TH1:
		{
			const FWPM_NET_EVENT3 *evt = (const FWPM_NET_EVENT3*)event_data;

			if (evt->type == FWPM_NET_EVENT_TYPE_CLASSIFY_DROP && evt->classifyDrop)
			{
				log->layer_id = evt->classifyDrop->layerId;
				log->filter_id = evt->classifyDrop->filterId;
				log->direction = evt->classifyDrop->msFwpDirection;
				log->is_loopback = !!evt->classifyDrop->isLoopback;
			}
			else if (evt->type == FWPM_NET_EVENT_TYPE_IPSEC_KERNEL_DROP && evt->ipsecDrop)
			{
				log->layer_id = evt->ipsecDrop->layerId;
				log->filter_id = evt->ipsecDrop->filterId;
				log->direction = evt->ipsecDrop->direction;
			}
			else if (evt->type == FWPM_NET_EVENT_TYPE_CLASSIFY_ALLOW && evt->classifyAllow)
			{
				log->layer_id = evt->classifyAllow->layerId;
				log->filter_id = evt->classifyAllow->filterId;
				log->direction = evt->classifyAllow->msFwpDirection;
				log->is_loopback = !!evt->classifyAllow->isLoopback;

				log->is_allow = TRUE;
			}
			else if (evt->type == FWPM_NET_EVENT_TYPE_CLASSIFY_DROP_MAC && evt->classifyDropMac)
			{
				log->layer_id = evt->classifyDropMac->layerId;
				log->filter_id = evt->classifyDropMac->filterId;
				log->direction = evt->classifyDropMac->msFwpDirection;
				log->is_loopback = !!evt->classifyDropMac->isLoopback;
			}
			else
			{
				return FALSE;
			}

			switch (log->direction)
			{
				case FWP_DIRECTION_IN:
				case FWP_DIRECTION_INBOUND:
				{
					log->direction = FWP_DIRECTION_INBOUND;
					break;
				}

				case FWP_DIRECTION_OUT:
				case FWP_DIRECTION_OUTBOUND:
				{
					log->direction = FWP_DIRECTION_OUTBOUND;
					break;
				}

				default:
				{
					return FALSE;
				}
			}

			log->flags = evt->header.flags;

			RtlCopyMemory (&log->timestamp, &evt->header.timeStamp, sizeof (FILETIME));

			if ((evt->header.flags & FWPM_NET_EVENT_FLAG_APP_ID_SET) == FWPM_NET_EVENT_FLAG_APP_ID_SET)
				log->app_id = evt->header.appId.data;

			if ((evt->header.flags & FWPM_NET_EVENT_FLAG_PACKAGE_ID_SET) == FWPM_NET_EVENT_FLAG_PACKAGE_ID_SET)
				log->package_id = evt->header.packageSid;

			if ((evt->header.flags & FWPM_NET_EVENT_FLAG_USER_ID_SET) == FWPM_NET_EVENT_FLAG_USER_ID_SET)
				log->user_id = (PSID)(evt->header.userId);

			if ((evt->header.flags & FWPM_NET_EVENT_FLAG_IP_PROTOCOL_SET) == FWPM_NET_EVENT_FLAG_IP_PROTOCOL_SET)
				log->protocol = evt->header.ipProtocol;

			if ((evt->header.flags & FWPM_NET_EVENT_FLAG_REMOTE_PORT_SET) == FWPM_NET_EVENT_FLAG_REMOTE_PORT_SET)
				log->remote_port = evt->header.remotePort;

			if ((evt->header.flags & FWPM_NET_EVENT_FLAG_LOCAL_PORT_SET) == FWPM_NET_EVENT_FLAG_LOCAL_PORT_SET)
				log->local_port = evt->header.localPort;

			if ((evt->header.flags & FWPM_NET_EVENT_FLAG_IP_VERSION_SET) == FWPM_NET_EVENT_FLAG_IP_VERSION_SET)
			{
				log->version = evt->header.ipVersion;

				if (evt->header.ipVersion == FWP_IP_VERSION_V4)
				{
					if ((evt->header.flags & FWPM_NET_EVENT_FLAG_REMOTE_ADDR_SET) == FWPM_NET_EVENT_FLAG_REMOTE_ADDR_SET)
						log->remote_addr4 = evt->header.remoteAddrV4;

					if ((evt->header.flags & FWPM_NET_EVENT_FLAG_LOCAL_ADDR_SET) == FWPM_NET_EVENT_FLAG_LOCAL_ADDR_SET)
						log->local_addr4 = evt->header.localAddrV4;
				}
				else if (evt->header.ipVersion == FWP_IP_VERSION_V6)
				{
					if ((evt->header.flags & FWPM_NET_EVENT_FLAG_REMOTE_ADDR_SET) == FWPM_NET_EVENT_FLAG_REMOTE_ADDR_SET)
						log->remote_addr6 = &evt->header.remoteAddrV6;

					if ((evt->header.flags & FWPM_NET_EVENT_FLAG_LOCAL_ADDR_SET) == FWPM_NET_EVENT_FLAG_LOCAL_ADDR_SET)
						log->local_addr6 = &evt->header.localAddrV6;
				}
				else
				{
					log->version = FWP_IP_VERSION_NONE;
				}
			}
			else
			{
				log->version = FWP_IP_VERSION_NONE;
			}

			return TRUE;
		}

		default:
		{
			r_log (LOG_LEVEL_INFO, NULL, TEXT (__FUNCTION__), STATUS_UNKNOWN_REVISION, NULL);

			return FALSE;
		}
	}
}

// win10th1+ callback
VOID CALLBACK netevents_callback2 (
	_Inout_ PVOID context,
	_In_ const FWPM_NET_EVENT3* event_data
)
{
	ITEM_LOG_CALLBACK log;

	if (netevents_eventtolog (&log, WINDOWS_10_TH1, event_data))
		netevents_callback (&log);
}

// win10rs4+ callback
VOID CALLBACK netevents_callback3 (
	_Inout_ PVOID context,
	_In_ const FWPM_NET_EVENT4* event_data
)
{
	ITEM_LOG_CALLBACK log;

	if (netevents_eventtolog (&log, WINDOWS_10_RS4, event_data))
		netevents_callback (&log);
}

// win10rs5+ callback
VOID CALLBACK netevents_callback4 (
	_Inout_ PVOID context,
	_In_ const FWPM_NET_EVENT5* event_data
)
{
	ITEM_LOG_CALLBACK log;

	if (netevents_eventtolog (&log, WINDOWS_10_RS5, event_data))
		netevents_callback (&log);
}

static BOOLEAN netevents_isservicesidenabled (
	_In_ PR_STRING service_name
)
{
	SC_HANDLE hsvcmgr, hsvc;
	SERVICE_SID_INFO sid_info = {0};
	ULONG return_length;
	BOOLEAN is_enabled = FALSE;

	hsvcmgr = OpenSCManagerW (NULL, NULL, SC_MANAGER_CONNECT);

	if (!hsvcmgr)
		return FALSE;

	hsvc = OpenServiceW (hsvcmgr, service_name->buffer, SERVICE_QUERY_CONFIG);

	if (hsvc)
	{
		if (QueryServiceConfig2W (hsvc, SERVICE_CONFIG_SERVICE_SID_INFO, (PBYTE)&sid_info, sizeof (sid_info), &return_length))
			is_enabled = (sid_info.dwServiceSidType != SERVICE_SID_TYPE_NONE);

		CloseServiceHandle (hsvc);
	}

	CloseServiceHandle (hsvcmgr);

	return is_enabled;
}

static VOID netevents_resolveservice (
	_Inout_ PITEM_LOG ptr_log
)
{
	PR_STRING service_name, service_template;
	PITEM_APP ptr_app;
	ULONG service_hash;

	service_name = netmon_getservicebyport (ptr_log->protocol, ptr_log->local_port);

	if (!service_name)
		return;

	// a per-user service instance is kept under its template name (packages.c)
	service_template = packages_getservicetemplate (service_name->buffer);

	service_hash = r_str_gethash2 (service_template ? &service_template->sr : &service_name->sr, TRUE);

	ptr_app = rulesfile_getappitem (service_hash);

	if (ptr_app)
	{
		if (ptr_app->type == DATA_APP_SERVICE && netevents_isservicesidenabled (service_name))
			ptr_log->app_hash = service_hash;

		r_obj_dereference (ptr_app);
	}

	if (service_template)
		r_obj_dereference (service_template);

	r_obj_dereference (service_name);
}

VOID NTAPI netevents_logthread (
	_In_ PVOID arglist
)
{
	PITEM_APP ptr_app = NULL;
	PITEM_LOG ptr_log;
	AUTORULE_MATCH autorule_match;
	HWND hwnd;
	BOOLEAN is_exludeallow, is_exludeblocklist, is_exludestealth, is_logenabled, is_loguienabled, is_notexist, is_notificationenabled, is_logexcluded = FALSE, is_added = FALSE;

	InterlockedDecrement (&s_log_queued);
	netevents_reportdropped ();

	hwnd = app_frame_gethwnd ();

	ptr_log = (PITEM_LOG)arglist;

	if (ptr_log->app_hash == config.svchost_hash && ptr_log->is_myprovider && !ptr_log->is_allow)
		netevents_resolveservice (ptr_log);

	// with the filters off only another provider blocks (Windows Firewall); the option keeps those
	// attempts out of the list
	is_notexist = ptr_log->app_hash && !ptr_log->is_allow && !rulesfile_isappfound (ptr_log->app_hash) && !filtersoff_isnewappsskipped (ptr_log->is_myprovider);

	if (is_notexist)
	{
		// the automatic rules decide the new entry before rulesfile_addapplication_ex publishes it; the
		// row comes through its WM_MODEL_APPS on the ui thread
		ptr_app = rulesfile_addapplication_ex (DATA_UNKNOWN, ptr_log->path, NULL, NULL, &autorule_match, FALSE, TRUE, &is_added);

		if (ptr_app)
		{
			ptr_log->app_hash = ptr_app->app_hash;

			if (is_added)
				autorule_onappadded (ptr_app, &autorule_match, AUTORULE_TRIGGER_CONNECT, NULL);

			// WM_DESTROY flushes a pending save on orderly shutdown
			rulesfile_save_queue (hwnd);
		}

		autorule_deletematch (&autorule_match);
	}

	if (!ptr_app)
		ptr_app = rulesfile_getappitem (ptr_log->app_hash);

	// an entry of another path under the hash of this one is a collision: the event, its alert and
	// the decision on it must not go to that entry. A hash taken from a service name stays.
	if (ptr_app && !r_obj_isstringempty (ptr_log->path) && r_str_gethash2 (&ptr_log->path->sr, TRUE) == ptr_log->app_hash && !appinfo_isapppath (ptr_app, &ptr_log->path->sr))
		r_obj_clearreference ((PVOID_PTR)&ptr_app);

	// several log workers write this, hence interlocked
	if (ptr_app)
		_InterlockedExchange64 (&ptr_app->last_connect, r_unixtime_now ());

	is_notificationenabled = r_config_getboolean (CFG_NOTIFICATIONS_ENABLED, TRUE, NULL);
	is_loguienabled = r_config_getboolean (CFG_LOG_UI_ENABLED, FALSE, NULL);
	is_logenabled = r_config_getboolean (CFG_LOG_ENABLED, FALSE, NULL);
	is_exludeallow = !(ptr_log->is_allow && r_config_getboolean (CFG_EXCLUDE_CLASSIFY_ALLOW, TRUE, NULL));
	is_exludestealth = !(ptr_log->is_system && r_config_getboolean (CFG_EXCLUDE_STEALTH, TRUE, NULL));
	is_exludeblocklist = !(ptr_log->is_blocklist && r_config_getboolean (CFG_EXCLUDE_BLOCKLIST, TRUE, NULL)) && !(ptr_log->is_custom && r_config_getboolean (CFG_EXCLUDE_CUSTOM_RULES, TRUE, NULL));

	if (ptr_log->is_allow && ptr_app)
		logview_notifyconnect (hwnd, ptr_app, ptr_log);

	if ((is_logenabled || is_loguienabled || is_notificationenabled) && is_exludestealth && is_exludeallow)
	{
		ptr_log->remote_addr_str = netaddr_formataddress (ptr_log->af, ptr_log->protocol, &ptr_log->remote_addr, 0, 0);
		ptr_log->local_addr_str = netaddr_formataddress (ptr_log->af, ptr_log->protocol, &ptr_log->local_addr, 0, 0);

		// no alert for lockdown blocks: allowing the app would not let it through
		if (ptr_log->is_myprovider && !ptr_log->is_allow && !ptr_log->is_lockdown && is_notificationenabled && ptr_app && is_exludeblocklist)
		{
			if (!rulesfile_getappinfo_issilent (ptr_app) && !autorule_isnotifysuppressed (ptr_app))
				notifications_addobject (hwnd, ptr_log, ptr_app);
		}

		// apps excluded from the filter log are left out of both the file and the ui log;
		// notifications above and the filtering itself ignore the flag
		if (ptr_app)
			is_logexcluded = rulesfile_getappinfo_islogexcluded (ptr_app);

		if (is_logenabled && !is_logexcluded)
			logfile_write (ptr_log);

		if (ptr_log->is_myprovider && is_loguienabled && !is_logexcluded)
			logview_write (ptr_log);
	}

	if (ptr_app)
		r_obj_dereference (ptr_app);

	r_obj_dereference (ptr_log);
}
