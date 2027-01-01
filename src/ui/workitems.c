// Copyright (c) 2027 Bolle - https://github.com/Bolle1987
// simplewall: Copyright (c) 2016-2026 Henry++

#include "lib/routine.h"
#include "ui/workitems.h"
#include "res/resource.h"
#include "app/messages.h"
#include "core/appinfo.h"
#include "core/config_keys.h"
#include "core/events.h"
#include "core/model.h"
#include "core/netaddr.h"
#include "core/rulesfile.h"
#include "core/state.h"
#include "core/verify.h"
#include "ui/icons.h"
#include "ui/notifications.h"

VOID workitems_getfileinformation (
	_In_ PR_STRING path,
	_In_ ULONG app_hash,
	_In_ ENUM_TYPE_DATA type
)
{
	PITEM_APP_INFO ptr_app_info;

	if (r_obj_isstringempty (path))
		return;

	ptr_app_info = appinfo_getbyhash (app_hash);

	if (ptr_app_info)
	{
		// an entry of another path under the same hash is left alone: the hash is easy to collide,
		// and the request for this path must not let the file of the other one be opened
		if (ptr_app_info->is_loaded || !r_str_isequal (&ptr_app_info->path->sr, &path->sr, TRUE))
		{
			r_obj_dereference (ptr_app_info);
			return;
		}
	}
	else
	{
		ptr_app_info = (PITEM_APP_INFO)r_obj_allocate (sizeof (ITEM_APP_INFO), &rulesfile_dereferenceappinfo);

		ptr_app_info->path = r_obj_reference (path);
		ptr_app_info->app_hash = app_hash;
		ptr_app_info->type = type;

		r_queuedlock_acquireexclusive (&lock_cache_information);
		r_obj_addhashtablepointer (g_cache_information, app_hash, r_obj_reference (ptr_app_info));
		r_queuedlock_releaseexclusive (&lock_cache_information);
	}

	// the queue item takes over the reference
	if (appinfo_isvalidbinary (path))
	{
		r_workqueue_queueitem (&g_file_queue, &workitems_fileinformation, ptr_app_info);
	}
	else
	{
		r_obj_dereference (ptr_app_info);
	}
}

VOID workitems_queueresolver (
	_In_ INT listview_id,
	_In_ ULONG hash_code,
	_In_ PVOID base_address
)
{
	PITEM_CONTEXT context;

	context = (PITEM_CONTEXT)r_freelist_allocateitem (&g_context_free_list);

	context->hwnd = NULL;
	context->listview_id = listview_id;
	context->lparam = hash_code;
	context->base_address = r_obj_reference (base_address);

	r_workqueue_queueitem (&g_resolver_queue, &workitems_resolveinformation, context);
}

VOID NTAPI workitems_fileinformation (
	_In_ PVOID arglist
)
{
	PITEM_APP_INFO ptr_app_info;
	PR_STRING string;
	HANDLE hfile;
	NTSTATUS status;

	ptr_app_info = (PITEM_APP_INFO)arglist;

	// the queue item owns one reference (taken in workitems_getfileinformation), every return
	// path has to release it
	if (ptr_app_info->is_loaded)
	{
		r_obj_dereference (ptr_app_info);

		return;
	}

	// checked here, not where the item is queued: the rules file sets the flags of an entry only
	// after adding it. Left unloaded, so a later request tries again (rulesfile_loadnetworkinfo).
	if (!appinfo_isautoopenallowed (ptr_app_info->path, ptr_app_info->app_hash))
	{
		r_obj_dereference (ptr_app_info);

		return;
	}

	status = r_fs_openfile (&ptr_app_info->path->sr, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE | FILE_SHARE_WRITE, 0, FALSE, &hfile);

	if (!NT_SUCCESS (status))
	{
		if (status != STATUS_OBJECT_NAME_NOT_FOUND && status != STATUS_OBJECT_PATH_NOT_FOUND && status != STATUS_ACCESS_DENIED)
			r_log (LOG_LEVEL_ERROR, NULL, L"r_fs_openfile", status, ptr_app_info->path->buffer);

		r_obj_dereference (ptr_app_info);

		return;
	}

	appinfo_getfileicon (ptr_app_info);

	if (r_config_getboolean (CFG_CERTIFICATES_ENABLED, TRUE, NULL))
		verify_getfilesignatureinfo (ptr_app_info, hfile);

	status = verify_getfileversioninfo (ptr_app_info);

	// a file that is open for writing elsewhere is left without a version
	if (!NT_SUCCESS (status) && status != STATUS_RESOURCE_DATA_NOT_FOUND && status != STATUS_SHARING_VIOLATION)
		r_log (LOG_LEVEL_WARNING, NULL, L"verify_getfileversioninfo", status, ptr_app_info->path->buffer);

	if (r_config_getboolean (CFG_HASHES_ENABLED, FALSE, NULL))
	{
		status = verify_getfilehashinfo (hfile, ptr_app_info->app_hash, &string);

		// an app missing from the table (a log or connection entry) has no hash to keep
		if (!NT_SUCCESS (status) && status != STATUS_NOT_FOUND)
			r_log (LOG_LEVEL_ERROR, NULL, L"verify_getfilehashinfo", status, ptr_app_info->path->buffer);

		if (string)
			r_obj_dereference (string); // only stored inside the app entry, the returned reference is ours
	}

	events_post_once (WM_MODEL_APPS, MODEL_CHANGE_REDRAW);

	ptr_app_info->is_loaded = TRUE;

	r_obj_dereference (ptr_app_info);

	NtClose (hfile);
}

// workitems_fileinformation skips an entry once it is_loaded, so a switch of "Show file icons" comes
// here: only the icon is determined again, signature, version and hash stay
VOID NTAPI workitems_fileicon (
	_In_ PVOID arglist
)
{
	PITEM_APP_INFO ptr_app_info;

	ptr_app_info = (PITEM_APP_INFO)arglist;

	appinfo_getfileicon (ptr_app_info);

	events_post_once (WM_MODEL_APPS, MODEL_CHANGE_REDRAW);

	r_obj_dereference (ptr_app_info); // the reference commands_seticonshidden took for the queue
}

VOID NTAPI workitems_notifyinformation (
	_In_ PVOID arglist
)
{
	NOTIFY_INFO info = {0};
	PR_STRING address_str = NULL, host_str = NULL, signature_str = NULL;
	PITEM_APP_INFO ptr_app_info;
	PITEM_CONTEXT context;
	PITEM_LOG ptr_log;
	HANDLE hfile;
	HICON hicon = NULL;
	HWND hwnd;
	LONG signature_status = TRUST_E_SUBJECT_FORM_UNKNOWN;
	BOOLEAN is_openallowed;
	NTSTATUS status;

	context = (PITEM_CONTEXT)arglist;

	ptr_log = (PITEM_LOG)context->base_address;
	hwnd = context->hwnd;

	// the results go to the window together with the alert they belong to; the window applies
	// them only while it still shows that alert (WM_NOTIFY_SETINFO)
	info.app_hash = ptr_log->app_hash;
	info.generation = (ULONG)context->lparam;

	r_freelist_deleteitem (&g_context_free_list, context);

	// a file on a share is not opened for an entry nobody decided on yet
	is_openallowed = appinfo_isautoopenallowed (ptr_log->path, ptr_log->app_hash);

	if (r_config_getboolean (CFG_NETWORK_RESOLUTIONS_ENABLED, TRUE, NULL))
	{
		host_str = netaddr_resolveaddress_interlocked ((volatile PVOID_PTR)&ptr_log->remote_host_str, ptr_log->af, &ptr_log->remote_addr, TRUE);
		host_str = r_obj_reference (host_str);
	}

	if (is_openallowed && r_config_getboolean (CFG_CERTIFICATES_ENABLED, TRUE, NULL))
	{
		ptr_app_info = appinfo_getbyhash (ptr_log->app_hash);

		if (ptr_app_info)
		{
			if (appinfo_isvalidbinary (ptr_app_info->path) && appinfo_isautoopenallowed (ptr_app_info->path, ptr_app_info->app_hash))
			{
				status = r_fs_openfile (&ptr_app_info->path->sr, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE | FILE_SHARE_WRITE, 0, FALSE, &hfile);

				if (NT_SUCCESS (status))
				{
					signature_status = verify_getfilesignatureinfo (ptr_app_info, hfile);

					NtClose (hfile);
				}
			}

			r_obj_dereference (ptr_app_info);
		}
	}

	// without a file icon the window shows the default one
	if (is_openallowed)
		hicon = icons_getsafeapp_hicon (ptr_log->app_hash);

	if (r_wnd_isvisible (hwnd, FALSE) && ptr_log->app_hash == notifications_getapp_id (hwnd))
	{
		info.hicon = hicon;
		info.is_icon = TRUE;

		if (r_wnd_sendmessage (hwnd, 0, WM_NOTIFY_SETINFO, 0, (LPARAM)&info))
			hicon = NULL; // the window took it

		info.hicon = NULL;
		info.is_icon = FALSE;

		if (is_openallowed)
		{
			if (signature_status == ERROR_SUCCESS)
				signature_str = appinfo_getsignaturestring (ptr_log->app_hash);

			if (signature_str)
			{
				r_obj_movereference ((PVOID_PTR)&signature_str, r_obj_concatstrings (2, L"\x2713 ", signature_str->buffer));
			}
			else
			{
				r_obj_movereference ((PVOID_PTR)&signature_str, r_locale_getstring_ex (signature_status == TRUST_E_NOSIGNATURE ? IDS_SIGN_UNSIGNED : IDS_SIGN_UNKNOWN));
			}
		}
		else
		{
			signature_str = r_obj_createstring (L"-");
		}

		address_str = netaddr_formataddress (ptr_log->af, 0, &ptr_log->remote_addr, 0, 0);

		if (r_obj_isstringempty (address_str))
			r_obj_movereference ((PVOID_PTR)&address_str, r_obj_createstring (L"-"));

		if (r_obj_isstringempty (host_str))
			r_obj_movereference ((PVOID_PTR)&host_str, r_obj_createstring (L"-"));

		info.signature = signature_str ? signature_str->buffer : L"";
		info.address = address_str ? address_str->buffer : L"";
		info.host = host_str ? host_str->buffer : L"";

		r_wnd_sendmessage (hwnd, 0, WM_NOTIFY_SETINFO, 0, (LPARAM)&info);
	}

	if (hicon)
		DestroyIcon (hicon);

	if (address_str)
		r_obj_dereference (address_str);

	if (signature_str)
		r_obj_dereference (signature_str);

	if (host_str)
		r_obj_dereference (host_str);

	r_obj_dereference (ptr_log);
}

VOID NTAPI workitems_resolveinformation (
	_In_ PVOID arglist
)
{
	PITEM_NETWORK ptr_network;
	PITEM_CONTEXT context;
	PITEM_LOG ptr_log;
	BOOLEAN is_resolutionenabled;

	context = (PITEM_CONTEXT)arglist;

	is_resolutionenabled = r_config_getboolean (CFG_NETWORK_RESOLUTIONS_ENABLED, TRUE, NULL);

	switch (context->listview_id)
	{
		case IDC_LOG:
		{
			ptr_log = (PITEM_LOG)context->base_address;

			netaddr_resolveaddress_interlocked ((volatile PVOID_PTR)&ptr_log->remote_host_str, ptr_log->af, &ptr_log->remote_addr, is_resolutionenabled);
			netaddr_resolveaddress_interlocked ((volatile PVOID_PTR)&ptr_log->local_host_str, ptr_log->af, &ptr_log->local_addr, is_resolutionenabled);

			break;
		}

		case IDC_NETWORK:
		{
			ptr_network = (PITEM_NETWORK)context->base_address;

			netaddr_formataddress_interlocked ((volatile PVOID_PTR)&ptr_network->remote_addr_str, ptr_network->af, &ptr_network->remote_addr);
			netaddr_formataddress_interlocked ((volatile PVOID_PTR)&ptr_network->local_addr_str, ptr_network->af, &ptr_network->local_addr);
			netaddr_resolveaddress_interlocked ((volatile PVOID_PTR)&ptr_network->remote_host_str, ptr_network->af, &ptr_network->remote_addr, is_resolutionenabled);
			netaddr_resolveaddress_interlocked ((volatile PVOID_PTR)&ptr_network->local_host_str, ptr_network->af, &ptr_network->local_addr, is_resolutionenabled);

			break;
		}
	}

	if (context->listview_id == IDC_LOG)
	{
		events_post_once (WM_MODEL_LOG, MODEL_CHANGE_REDRAW);
	}
	else
	{
		events_post_once (WM_MODEL_NETWORK, MODEL_CHANGE_REDRAW);
	}

	r_obj_dereference (context->base_address);

	r_freelist_deleteitem (&g_context_free_list, context);
}
