// Copyright (c) 2027 Bolle - https://github.com/Bolle1987
// simplewall: Copyright (c) 2016-2026 Henry++

#include "lib/routine.h"

#include <appmodel.h>
#include <userenv.h>

#include "core/packages.h"
#include "res/resource.h"
#include "app/messagebox.h"
#include "app/messages.h"
#include "core/events.h"
#include "core/model.h"
#include "core/rulesfile.h"
#include "core/uwp.h"
#include "wfp/acl.h"

// registry paths built here combine a ~100 character root with a package full name, an
// appcontainer sid or a service name, all of which can get long; r_str_printf silently cuts
// off whatever does not fit
#define PACKAGE_REGISTRY_PATH_LENGTH 0x300

// DeriveAppContainerSidFromAppContainerName
#pragma comment(lib, "userenv.lib")

#define PACKAGE_MONITOR_STOP_TIMEOUT_MSEC 5000

#define PACKAGE_ALL_KEY L"Software\\Classes\\Local Settings\\Software\\Microsoft\\Windows\\CurrentVersion\\AppModel\\PackageRepository\\Packages"

// an account can install a staged package without a change of the list
#define PACKAGE_ANSWER_LIFETIME_MSEC 60000

static HANDLE s_package_monitor_stop_event = NULL;
static HANDLE s_package_monitor_thread = NULL;

// packages_isexists runs on the WFP net-event callback thread, and every unknown sid triggers a full
// registry rescan. The first miss rescans synchronously; further misses inside the coalescing window
// only extend it, and one more rescan follows when it elapses.
// s_package_rescan_leading_inflight gates the synchronous path (0 = idle);
// s_package_rescan_stragglers_pending says whether the window's rescan has anything to do.
static volatile LONG s_package_rescan_leading_inflight = 0;
static volatile LONG s_package_rescan_stragglers_pending = 0;

static R_QUEUED_LOCK lock_rescantimer = PR_QUEUED_LOCK_INIT;
static BOOLEAN s_is_rescantimerclosed = FALSE; // under lock_rescantimer
static PTP_TIMER s_package_rescan_timer = NULL;

// what Windows has on this computer, also the packages no account has installed
static R_QUEUED_LOCK lock_allpackages = PR_QUEUED_LOCK_INIT;
static PACKAGE_LIST s_allpackages = {0}; // under lock_allpackages

static VOID NTAPI packages_rescan_timercallback (
	_Inout_ PTP_CALLBACK_INSTANCE instance,
	_Inout_opt_ PVOID context,
	_Inout_ PTP_TIMER timer
)
{
	UNREFERENCED_PARAMETER (instance);
	UNREFERENCED_PARAMETER (context);
	UNREFERENCED_PARAMETER (timer);

	if (_InterlockedExchange (&s_package_rescan_stragglers_pending, 0))
		packages_getpackageslist (NULL);

	// window closed: the next miss takes the synchronous path again
	_InterlockedExchange (&s_package_rescan_leading_inflight, 0);
}

// (re)arms the coalescing window; FALSE if no threadpool timer could be allocated, so the
// caller rescans synchronously instead of waiting for a window that never closes; TRUE during
// the shutdown, where no rescan may follow
static BOOLEAN packages_rescan_armwindow ()
{
	PTP_TIMER timer = NULL;
	BOOLEAN is_closed;

	r_queuedlock_acquireexclusive (&lock_rescantimer);

	is_closed = s_is_rescantimerclosed;

	if (!is_closed)
	{
		timer = r_threadpooltimer_ensure (&s_package_rescan_timer, &packages_rescan_timercallback, NULL);

		if (timer)
			r_threadpooltimer_arm (timer, -((LONGLONG)PACKAGE_RESCAN_COALESCE_MSEC * 10000)); // relative, 100ns units
	}

	r_queuedlock_releaseexclusive (&lock_rescantimer);

	return timer || is_closed;
}

// call once at process shutdown
VOID packages_destroyrescantimer ()
{
	r_queuedlock_acquireexclusive (&lock_rescantimer);
	s_is_rescantimerclosed = TRUE;
	r_queuedlock_releaseexclusive (&lock_rescantimer);

	r_threadpooltimer_destroy (&s_package_rescan_timer);
}

BOOLEAN packages_isexists (
	_In_ PR_STRING package_sid
)
{
	ULONG app_hash;

	app_hash = r_str_gethash2 (&package_sid->sr, TRUE);

	if (rulesfile_isappfound (app_hash))
		return TRUE;

	if (_InterlockedCompareExchange (&s_package_rescan_leading_inflight, 1, 0) == 0)
	{
		packages_getpackageslist (NULL);

		if (!packages_rescan_armwindow ())
			_InterlockedExchange (&s_package_rescan_leading_inflight, 0); // no timer: one rescan per miss
	}
	else
	{
		_InterlockedExchange (&s_package_rescan_stragglers_pending, 1);

		if (!packages_rescan_armwindow ())
		{
			// no timer: resolve this miss right away, the window would never close
			packages_getpackageslist (NULL);

			_InterlockedExchange (&s_package_rescan_stragglers_pending, 0);
			_InterlockedExchange (&s_package_rescan_leading_inflight, 0);
		}
	}

	return rulesfile_isappfound (app_hash);
}

// original_path of a DATA_APP_UWP entry is always the package SID, also for one from the "by name"
// root (packages_getpackagebyname), so one lookup against the "by sid" root covers both
BOOLEAN packages_isinstalled (
	_In_ PITEM_APP ptr_app
)
{
	LPCWSTR reg_bysid = L"Software\\Classes\\Local Settings\\Software\\Microsoft\\Windows\\CurrentVersion\\AppContainer\\Mappings";
	WCHAR buffer[PACKAGE_REGISTRY_PATH_LENGTH];
	HANDLE hkey;
	NTSTATUS status;

	if (r_obj_isstringempty (ptr_app->original_path))
		return TRUE; // nothing to check against, so do not guess

	r_str_printf (buffer, RTL_NUMBER_OF (buffer), L"%s\\%s", reg_bysid, ptr_app->original_path->buffer);

	status = r_reg_openkey (HKEY_CURRENT_USER, buffer, 0, KEY_READ, &hkey);

	if (NT_SUCCESS (status))
	{
		NtClose (hkey);

		return TRUE;
	}

	// only a missing key proves the package is gone; any other failure (access denied,
	// registry unavailable) says nothing about the package
	if (status != STATUS_OBJECT_NAME_NOT_FOUND && status != STATUS_OBJECT_PATH_NOT_FOUND)
	{
		r_log (LOG_LEVEL_WARNING, NULL, TEXT (__FUNCTION__), status, buffer);

		return TRUE;
	}

	return FALSE;
}

static VOID NTAPI packages_cleanupentry (
	_In_ PVOID object_body
)
{
	PPACKAGE_ENTRY ptr_entry = (PPACKAGE_ENTRY)object_body;

	if (ptr_entry->full_name)
		r_obj_clearreference (&ptr_entry->full_name);
}

// NULL when the list cannot be read or a name in it gives no SID
_Ret_maybenull_
static PR_ARRAY packages_readall (
	_In_ HANDLE hkey,
	_Out_ PULONG out_sid_length
)
{
	WCHAR family_name[PACKAGE_FAMILY_NAME_MAX_LENGTH + 1];
	PACKAGE_ENTRY entry;
	UINT32 family_length;
	ULONG sid_length = 0;
	PR_ARRAY entries;
	PR_STRING name;
	PSID derived;
	ULONG index = 0;
	BOOLEAN is_derived = TRUE;
	NTSTATUS status;

	*out_sid_length = 0;

	entries = r_obj_createarray (sizeof (PACKAGE_ENTRY), 256, &packages_cleanupentry);

	while (is_derived)
	{
		status = r_reg_enumkey (hkey, index, &name, NULL);

		if (!NT_SUCCESS (status))
			break;

		RtlZeroMemory (&entry, sizeof (entry));

		family_length = RTL_NUMBER_OF (family_name);
		is_derived = FALSE;

		if (PackageFamilyNameFromFullName (name->buffer, &family_length, family_name) == ERROR_SUCCESS && SUCCEEDED (DeriveAppContainerSidFromAppContainerName (family_name, &derived)))
		{
			is_derived = NT_SUCCESS (RtlCopySid (sizeof (entry.sid), entry.sid, derived));

			FreeSid (derived);
		}

		if (is_derived)
		{
			entry.full_name = name;

			if (!index)
				sid_length = RtlLengthSid (entry.sid);
			else if (sid_length != RtlLengthSid (entry.sid))
				sid_length = 0;

			r_obj_addarrayitem (entries, &entry, NULL);
		}
		else
		{
			r_obj_dereference (name);
		}

		index += 1;
	}

	if (is_derived && index && status == STATUS_NO_MORE_ENTRIES)
	{
		*out_sid_length = sid_length;

		return entries;
	}

	r_log (LOG_LEVEL_WARNING, NULL, TEXT (__FUNCTION__), is_derived ? status : STATUS_INVALID_SID, PACKAGE_ALL_KEY);

	r_obj_dereference (entries);

	return NULL;
}

VOID packages_updatelist (
	_Inout_ PPACKAGE_LIST list,
	_In_opt_ HANDLE hkey,
	_In_ PFILETIME write_time,
	_In_ NTSTATUS status
)
{
	if (list->is_set && list->status == status && CompareFileTime (&list->write_time, write_time) == 0)
		return;

	if (list->entries)
		r_obj_clearreference (&list->entries);

	if (hkey && NT_SUCCESS (status))
		list->entries = packages_readall (hkey, &list->sid_length);
	else
		r_log (LOG_LEVEL_WARNING, NULL, TEXT (__FUNCTION__), status, PACKAGE_ALL_KEY);

	list->write_time = *write_time;
	list->status = status;
	list->is_set = TRUE;
}

_Success_ (return)
BOOLEAN packages_getanswer (
	_In_ PPACKAGE_LIST list,
	_In_ PSID sid,
	_In_ ULONG64 tick,
	_Out_ PBOOLEAN out_absent,
	_Inout_ PR_LIST names
)
{
	PPACKAGE_ENTRY ptr_entry;

	*out_absent = FALSE;

	// a process with a package identity of its own derives longer SIDs, which never match
	if (!list->entries || list->sid_length != RtlLengthSid (sid))
		return TRUE;

	for (ULONG_PTR i = 0; i < r_obj_getarraysize (list->entries); i++)
	{
		ptr_entry = r_obj_getarrayitem (list->entries, i);

		if (!RtlEqualSid (ptr_entry->sid, sid))
			continue;

		if (ptr_entry->is_answered && tick - ptr_entry->answer_tick < PACKAGE_ANSWER_LIFETIME_MSEC)
		{
			*out_absent = ptr_entry->is_absent;

			return TRUE;
		}

		r_obj_addlistitem (names, r_obj_reference (ptr_entry->full_name), NULL);
	}

	if (r_obj_getlistsize (names))
		return FALSE;

	*out_absent = TRUE;

	return TRUE;
}

BOOLEAN packages_setfailed (
	_Inout_ PPACKAGE_LIST list,
	_In_ PR_STRING full_name,
	_In_ BOOLEAN is_failed
)
{
	PPACKAGE_ENTRY ptr_entry;
	BOOLEAN is_new;

	if (!list->entries)
		return is_failed;

	for (ULONG_PTR i = 0; i < r_obj_getarraysize (list->entries); i++)
	{
		ptr_entry = r_obj_getarrayitem (list->entries, i);

		if (!r_str_isequal (&ptr_entry->full_name->sr, &full_name->sr, TRUE))
			continue;

		is_new = is_failed && !ptr_entry->is_failed;

		ptr_entry->is_failed = is_failed;

		return is_new;
	}

	return is_failed;
}

VOID packages_setanswer (
	_Inout_ PPACKAGE_LIST list,
	_In_ PFILETIME write_time,
	_In_ PSID sid,
	_In_ ULONG64 tick,
	_In_ BOOLEAN is_absent
)
{
	PPACKAGE_ENTRY ptr_entry;

	if (!list->entries || CompareFileTime (&list->write_time, write_time) != 0)
		return;

	for (ULONG_PTR i = 0; i < r_obj_getarraysize (list->entries); i++)
	{
		ptr_entry = r_obj_getarrayitem (list->entries, i);

		if (!RtlEqualSid (ptr_entry->sid, sid))
			continue;

		ptr_entry->answer_tick = tick;
		ptr_entry->is_absent = is_absent;
		ptr_entry->is_answered = TRUE;
	}
}

BOOLEAN packages_isabsent (
	_In_ PITEM_APP ptr_app
)
{
	FILETIME write_time = {0};
	PR_BYTE package_sid;
	PR_STRING full_name;
	PR_LIST names;
	HANDLE hkey = NULL;
	BOOLEAN has_user;
	BOOLEAN is_absent;
	BOOLEAN is_known;
	BOOLEAN is_new;
	HRESULT hr;
	NTSTATUS status;

	if (r_obj_isstringempty (ptr_app->original_path))
		return FALSE;

	package_sid = r_str_tosid (ptr_app->original_path);

	if (!package_sid)
		return FALSE;

	status = r_reg_openkey (HKEY_LOCAL_MACHINE, PACKAGE_ALL_KEY, 0, KEY_READ, &hkey);

	if (NT_SUCCESS (status))
		status = r_sys_doserrortontstatus (RegQueryInfoKeyW (hkey, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, &write_time));

	names = r_obj_createlist (4, &r_obj_dereference);

	r_queuedlock_acquireexclusive (&lock_allpackages);

	packages_updatelist (&s_allpackages, hkey, &write_time, status);

	is_known = packages_getanswer (&s_allpackages, (PSID)package_sid->buffer, GetTickCount64 (), &is_absent, names);

	r_queuedlock_releaseexclusive (&lock_allpackages);

	if (hkey)
		NtClose (hkey);

	if (!is_known)
	{
		is_absent = TRUE;

		for (ULONG_PTR i = 0; is_absent && i < r_obj_getlistsize (names); i++)
		{
			full_name = r_obj_getlistitem (names, i);
			hr = uwp_hasuser (full_name, &has_user);

			r_queuedlock_acquireexclusive (&lock_allpackages);

			is_new = packages_setfailed (&s_allpackages, full_name, FAILED (hr));

			r_queuedlock_releaseexclusive (&lock_allpackages);

			if (is_new)
				r_log (LOG_LEVEL_WARNING, NULL, TEXT (__FUNCTION__), hr, full_name->buffer);

			is_absent = SUCCEEDED (hr) && !has_user;
		}

		r_queuedlock_acquireexclusive (&lock_allpackages);

		packages_setanswer (&s_allpackages, &write_time, (PSID)package_sid->buffer, GetTickCount64 (), is_absent);

		r_queuedlock_releaseexclusive (&lock_allpackages);
	}

	r_obj_dereference (names);
	r_obj_dereference (package_sid);

	return is_absent;
}

VOID packages_parsepath (
	_Inout_ PR_STRING_PTR package_root_folder
)
{
	R_STRINGREF appx_names[] = {
		PR_STRINGREF_INIT (L"AppxManifest.xml"),
		PR_STRINGREF_INIT (L"VSAppxManifest.xml"),
	};

	R_STRINGREF separator_sr = PR_STRINGREF_INIT (L"\\");
	R_XML_LIBRARY xml_library = {0};
	PR_STRING manifest_path = NULL, path_string, result_path = NULL;
	R_STRINGREF executable_sr;
	BOOLEAN is_success = FALSE;
	HRESULT status;

	path_string = *package_root_folder;

	for (ULONG_PTR i = 0; i < RTL_NUMBER_OF (appx_names); i++)
	{
		r_obj_movereference ((PVOID_PTR)&manifest_path, r_obj_concatstringrefs (3, &path_string->sr, &separator_sr, &appx_names[i]));

		if (r_fs_exists (&manifest_path->sr))
		{
			is_success = TRUE;
			break;
		}
	}

	if (!is_success)
		goto CleanupExit;

	status = r_xml_initializelibrary (&xml_library, TRUE);

	if (FAILED (status))
		goto CleanupExit;

	status = r_xml_parsefile (&xml_library, manifest_path->buffer);

	if (FAILED (status))
		goto CleanupExit;

	// r_xml_findchildbytagname_fromroot matches the document root only, so anchor at <Package>
	// first; <Applications> is one of its direct children
	if (r_xml_findchildbytagname_fromroot (&xml_library, L"Package") && r_xml_findchildbytagname (&xml_library, L"Applications"))
	{
		while (r_xml_enumchilditemsbytagname (&xml_library, L"Application"))
		{
			if (FAILED (r_xml_getattribute (&xml_library, L"Executable", &executable_sr)))
				continue;

			r_obj_movereference ((PVOID_PTR)&result_path, r_obj_concatstringrefs (3, &path_string->sr, &separator_sr, &executable_sr));

			if (r_fs_exists (&result_path->sr))
			{
				r_obj_swapreference ((PVOID_PTR)package_root_folder, result_path);
				break;
			}
		}
	}

CleanupExit:

	if (manifest_path)
		r_obj_dereference (manifest_path);

	if (result_path)
		r_obj_dereference (result_path);

	r_xml_destroylibrary (&xml_library);
}

// identity_name is the name part of the package full name
static PR_STRING packages_getresourceuri (
	_In_ PR_STRING identity_name,
	_In_ LPCWSTR resource
)
{
	R_STRINGREF resource_sr;

	r_obj_initializestringref (&resource_sr, (LPWSTR)resource);

	if (resource[0] == L'/' && resource[1] == L'/')
		return r_format_string (L"ms-resource:%s", resource);

	if (resource[0] == L'/')
		return r_format_string (L"ms-resource://%s%s", identity_name->buffer, resource);

	if (r_str_findchar (&resource_sr, L'/', FALSE) != SIZE_MAX)
		return r_format_string (L"ms-resource://%s/%s", identity_name->buffer, resource);

	return r_format_string (L"ms-resource://%s/resources/%s", identity_name->buffer, resource);
}

_Ret_maybenull_
PR_STRING packages_getmanifestdisplayname (
	_In_ PR_STRING package_root,
	_In_ PR_STRING package_name,
	_In_ PR_STRING identity_name
)
{
	R_STRINGREF manifest_sr = PR_STRINGREF_INIT (L"\\AppxManifest.xml");
	R_XML_LIBRARY xml_library = {0};
	PR_STRING manifest_path;
	PR_STRING display_name = NULL;
	PR_STRING resource_uri;
	PR_STRING source;
	XmlNodeType node_type;
	LPCWSTR value;
	UINT value_length;
	WCHAR buffer[1024] = {0};

	manifest_path = r_obj_concatstringrefs (2, &package_root->sr, &manifest_sr);

	if (SUCCEEDED (r_xml_initializelibrary (&xml_library, TRUE)) && SUCCEEDED (r_xml_parsefile (&xml_library, manifest_path->buffer)))
	{
		// <Package><Properties><DisplayName>text</DisplayName>; the text is the node after the element
		if (r_xml_findchildbytagname_fromroot (&xml_library, L"Package") && r_xml_findchildbytagname (&xml_library, L"Properties") && r_xml_findchildbytagname (&xml_library, L"DisplayName"))
		{
			if (SUCCEEDED (IXmlReader_Read (xml_library.reader, &node_type)) && node_type == XmlNodeType_Text)
			{
				if (SUCCEEDED (IXmlReader_GetValue (xml_library.reader, &value, &value_length)) && value_length)
					display_name = r_obj_createstring_ex (value, value_length * sizeof (WCHAR));
			}
		}
	}

	r_xml_destroylibrary (&xml_library);

	r_obj_dereference (manifest_path);

	if (!display_name || !r_str_isstartswith2 (&display_name->sr, L"ms-resource:", TRUE))
		return display_name;

	// a reference into the resources of the package, resolved by the shell in the language of the user
	resource_uri = packages_getresourceuri (identity_name, display_name->buffer + 12);
	source = r_format_string (L"@{%s?%s}", package_name->buffer, resource_uri->buffer);

	r_obj_clearreference ((PVOID_PTR)&display_name);

	if (SUCCEEDED (SHLoadIndirectString (source->buffer, buffer, RTL_NUMBER_OF (buffer), NULL)) && buffer[0])
		display_name = r_obj_createstring (buffer);

	r_obj_dereference (resource_uri);
	r_obj_dereference (source);

	return display_name;
}

BOOLEAN packages_isvalidsid (
	_In_reads_bytes_ (length) PVOID buffer,
	_In_ ULONG length
)
{
	if (length < (ULONG)FIELD_OFFSET (SID, SubAuthority))
		return FALSE;

	// RtlValidSid reads the header only, the length check keeps the SID functions in the buffer
	if (!RtlValidSid ((PSID)buffer))
		return FALSE;

	return RtlLengthSid ((PSID)buffer) == length;
}

BOOLEAN packages_isappcontainersid (
	_In_ PSID sid,
	_In_ LPCWSTR name
)
{
	PSID derived;
	BOOLEAN is_equal;

	if (FAILED (DeriveAppContainerSidFromAppContainerName (name, &derived)))
		return FALSE;

	is_equal = RtlEqualSid (sid, derived);

	FreeSid (derived);

	return is_equal;
}

// its PackageSid is taken only when it is the SID derived from the family name: the filters match the
// SID and the list shows the name, so both must belong to the same package
VOID packages_getpackagebyname (
	_In_ HANDLE hroot,
	_In_ LPCWSTR path,
	_In_ PR_STRING key_name
)
{
	WCHAR family_name[PACKAGE_FAMILY_NAME_MAX_LENGTH + 1];
	UINT32 family_length = RTL_NUMBER_OF (family_name);
	PR_STRING display_name = NULL, package_sid_string = NULL, real_path = NULL;
	PR_BYTE package_sid = NULL;
	PITEM_APP ptr_app;
	WCHAR buffer[PACKAGE_REGISTRY_PATH_LENGTH];
	HANDLE hsubkey = NULL;
	LONG64 timestamp;
	ULONG app_hash;
	NTSTATUS status;

	r_str_printf (buffer, RTL_NUMBER_OF (buffer), L"%s\\%s", path, key_name->buffer);

	status = r_reg_openkey (hroot, buffer, 0, KEY_READ, &hsubkey);

	if (!NT_SUCCESS (status))
	{
		r_log (LOG_LEVEL_ERROR, NULL, TEXT (__FUNCTION__), status, buffer);

		goto CleanupExit;
	}

	status = r_reg_querybinary (hsubkey, L"PackageSid", &package_sid);

	if (!NT_SUCCESS (status))
		goto CleanupExit;

	if (!packages_isvalidsid (package_sid->buffer, (ULONG)package_sid->length))
		goto CleanupExit;

	if (PackageFamilyNameFromFullName (key_name->buffer, &family_length, family_name) != ERROR_SUCCESS)
		goto CleanupExit;

	if (!packages_isappcontainersid ((PSID)(package_sid->buffer), family_name))
		goto CleanupExit;

	status = r_str_fromsid ((PSID)(package_sid->buffer), &package_sid_string);

	if (!NT_SUCCESS (status))
		goto CleanupExit;

	app_hash = r_str_gethash2 (&package_sid_string->sr, TRUE);

	if (rulesfile_isappfound (app_hash))
		goto CleanupExit;

	if (!uwp_getpackageinfo (key_name, &display_name, &real_path))
		goto CleanupExit;

	if (real_path)
		packages_parsepath (&real_path);

	ptr_app = rulesfile_addapplication (DATA_APP_UWP, package_sid_string, display_name, real_path);

	if (ptr_app)
	{
		status = r_reg_queryinfo (hsubkey, NULL, &timestamp);

		if (NT_SUCCESS (status))
			rulesfile_setappinfo_timestamp (ptr_app, timestamp);

		rulesfile_setappinfo_bytesdata (ptr_app, r_obj_reference (package_sid));

		r_obj_dereference (ptr_app);
	}

CleanupExit:

	if (package_sid_string)
		r_obj_dereference (package_sid_string);

	if (display_name)
		r_obj_dereference (display_name);

	if (package_sid)
		r_obj_dereference (package_sid);

	if (real_path)
		r_obj_dereference (real_path);

	if (hsubkey)
		NtClose (hsubkey);
}

// taken only when its SID is the one derived from its Moniker (see packages_getpackagebyname)
VOID packages_getpackagebysid (
	_In_ HANDLE hroot,
	_In_ LPCWSTR path,
	_In_ PR_STRING key_name
)
{
	PR_STRING display_name = NULL, moniker = NULL, real_path = NULL;
	PR_BYTE package_sid = NULL;
	PITEM_APP ptr_app;
	WCHAR buffer[PACKAGE_REGISTRY_PATH_LENGTH];
	HANDLE hsubkey = NULL;
	LONG64 timestamp = 0;
	ULONG app_hash;
	NTSTATUS status;

	app_hash = r_str_gethash2 (&key_name->sr, TRUE);

	if (rulesfile_isappfound (app_hash))
		return;

	r_str_printf (buffer, RTL_NUMBER_OF (buffer), L"%s\\%s", path, key_name->buffer);

	status = r_reg_openkey (hroot, buffer, 0, KEY_READ, &hsubkey);

	if (!NT_SUCCESS (status))
	{
		r_log (LOG_LEVEL_ERROR, NULL, TEXT (__FUNCTION__), status, buffer);

		goto CleanupExit;
	}

	package_sid = r_str_tosid (key_name);

	if (!package_sid)
		goto CleanupExit;

	status = r_reg_querystring (hsubkey, L"Moniker", &moniker, NULL);

	if (!NT_SUCCESS (status))
		goto CleanupExit;

	if (!packages_isappcontainersid ((PSID)(package_sid->buffer), moniker->buffer))
		goto CleanupExit;

	if (!uwp_getpackageinfo (moniker, &display_name, &real_path))
		goto CleanupExit;

	if (real_path)
		packages_parsepath (&real_path);

	ptr_app = rulesfile_addapplication (DATA_APP_UWP, key_name, display_name, real_path);

	if (ptr_app)
	{
		status = r_reg_queryinfo (hsubkey, NULL, &timestamp);

		if (NT_SUCCESS (status))
			rulesfile_setappinfo_timestamp (ptr_app, timestamp);

		rulesfile_setappinfo_bytesdata (ptr_app, r_obj_reference (package_sid));

		r_obj_dereference (ptr_app);
	}

CleanupExit:

	if (display_name)
		r_obj_dereference (display_name);

	if (package_sid)
		r_obj_dereference (package_sid);

	if (real_path)
		r_obj_dereference (real_path);

	if (moniker)
		r_obj_dereference (moniker);

	if (hsubkey)
		NtClose (hsubkey);
}

// runs on its own thread: it only enumerates into g_apps_table, the main window refills the lists on
// WM_MODEL_PACKAGES. Errors are logged, a dialog has no place on this thread.
NTSTATUS NTAPI packages_threadproc (
	_In_ PVOID arglist
)
{
	HANDLE hpackages_key = NULL, hservices_key = NULL, event_handle1 = NULL, event_handle2 = NULL, hevents[3] = {0};
	// two notifications are outstanding at the same time, so each needs its own status
	// block; a shared one would be overwritten by whichever completes second
	IO_STATUS_BLOCK isb_services = {0}, isb_packages = {0};
	ULONG flags = REG_NOTIFY_CHANGE_NAME;
	ULONG event_count;
	NTSTATUS status;

	UNREFERENCED_PARAMETER (arglist);

	status = NtCreateEvent (&event_handle1, EVENT_ALL_ACCESS, NULL, NotificationEvent, FALSE);

	if (!NT_SUCCESS (status))
	{
		r_log (LOG_LEVEL_ERROR, NULL, L"NtCreateEvent", status, L"services monitor");
		return STATUS_SUCCESS;
	}

	status = NtCreateEvent (&event_handle2, EVENT_ALL_ACCESS, NULL, NotificationEvent, FALSE);

	if (!NT_SUCCESS (status))
	{
		r_log (LOG_LEVEL_ERROR, NULL, L"NtCreateEvent", status, L"services monitor");

		NtClose (event_handle1);

		return STATUS_SUCCESS;
	}

	hevents[0] = event_handle1;
	hevents[1] = event_handle2;

	// packages_monitor_start creates the stop event before this thread; if that failed,
	// leave it out of the wait array (a NULL handle would fail the whole wait), and the
	// thread then cannot be woken for a clean shutdown
	if (s_package_monitor_stop_event)
	{
		hevents[2] = s_package_monitor_stop_event;
		event_count = 3;
	}
	else
	{
		event_count = 2;
	}

	status = r_reg_openkey (HKEY_LOCAL_MACHINE, L"System\\CurrentControlSet\\Services", 0, KEY_NOTIFY, &hservices_key);

	if (!NT_SUCCESS (status))
	{
		r_log (LOG_LEVEL_ERROR, NULL, L"r_reg_openkey", status, L"services");

		hservices_key = NULL;
	}

	status = r_reg_openkey (HKEY_CURRENT_USER, L"Software\\Classes\\Local Settings\\Software\\Microsoft\\Windows\\CurrentVersion\\AppModel\\Repository\\Packages", 0, KEY_NOTIFY, &hpackages_key);

	if (!NT_SUCCESS (status))
	{
		r_log (LOG_LEVEL_ERROR, NULL, L"r_reg_openkey", status, L"packages");

		hpackages_key = NULL;
	}

	flags |= REG_NOTIFY_THREAD_AGNOSTIC;

	// a missing services key must not disable the independent uwp monitoring (and vice versa)
	if (hservices_key)
	{
		status = NtNotifyChangeKey (hservices_key, event_handle1, NULL, NULL, &isb_services, flags, TRUE, NULL, 0, TRUE);

		if (!NT_SUCCESS (status))
		{
			r_log (LOG_LEVEL_ERROR, NULL, L"NtNotifyChangeKey", status, L"services");

			NtClose (hservices_key);

			hservices_key = NULL;
		}
	}

	if (hpackages_key)
	{
		status = NtNotifyChangeKey (hpackages_key, event_handle2, NULL, NULL, &isb_packages, flags, TRUE, NULL, 0, TRUE);

		if (!NT_SUCCESS (status))
		{
			r_log (LOG_LEVEL_ERROR, NULL, L"NtNotifyChangeKey", status, L"packages");

			NtClose (hpackages_key);

			hpackages_key = NULL;
		}
	}

	while (hservices_key || hpackages_key)
	{
		status = r_sys_waitformultipleobjects (event_count, hevents, INFINITE, FALSE);

		// the stop event (STATUS_WAIT_2) and any unexpected wait result end the loop through
		// the last "else if" below

		if (status == STATUS_WAIT_0 && hservices_key)
		{
			packages_getserviceslist (NULL);

			events_post (WM_MODEL_PACKAGES, MODEL_CHANGE_RESET, DATA_APP_SERVICE);

			// re-arm
			status = NtNotifyChangeKey (hservices_key, event_handle1, NULL, NULL, &isb_services, flags, TRUE, NULL, 0, TRUE);

			if (!NT_SUCCESS (status))
			{
				r_log (LOG_LEVEL_ERROR, NULL, L"NtNotifyChangeKey", status, L"services");

				NtClose (hservices_key);

				hservices_key = NULL;
			}
		}
		else if (status == STATUS_WAIT_1 && hpackages_key)
		{
			packages_getpackageslist (NULL);

			events_post (WM_MODEL_PACKAGES, MODEL_CHANGE_RESET, DATA_APP_UWP);

			// re-arm
			status = NtNotifyChangeKey (hpackages_key, event_handle2, NULL, NULL, &isb_packages, flags, TRUE, NULL, 0, TRUE);

			if (!NT_SUCCESS (status))
			{
				r_log (LOG_LEVEL_ERROR, NULL, L"NtNotifyChangeKey", status, L"packages");

				NtClose (hpackages_key);

				hpackages_key = NULL;
			}
		}
		else if (status != STATUS_WAIT_0 && status != STATUS_WAIT_1)
		{
			break;
		}
	}

	if (hservices_key)
		NtClose (hservices_key);

	if (hpackages_key)
		NtClose (hpackages_key);

	NtClose (event_handle1);
	NtClose (event_handle2);

	return STATUS_SUCCESS;
}

VOID packages_monitor_start (
	VOID
)
{
	R_ENVIRONMENT environment;
	NTSTATUS status;

	if (!s_package_monitor_stop_event)
	{
		status = NtCreateEvent (&s_package_monitor_stop_event, EVENT_ALL_ACCESS, NULL, NotificationEvent, FALSE);

		if (!NT_SUCCESS (status))
		{
			r_log (LOG_LEVEL_WARNING, NULL, L"NtCreateEvent", status, NULL);

			s_package_monitor_stop_event = NULL;
		}
	}
	else
	{
		NtResetEvent (s_package_monitor_stop_event, NULL);
	}

	r_sys_setenvironment (&environment, THREAD_PRIORITY_HIGHEST, IoPriorityHigh, MEMORY_PRIORITY_NORMAL);

	// r_sys_createthread creates the thread suspended and, when the thread handle is requested, leaves
	// resuming it to the caller; without the resume packages_monitor_stop waits out its whole timeout
	if (NT_SUCCESS (r_sys_createthread (&s_package_monitor_thread, NtCurrentProcess (), &packages_threadproc, NULL, &environment, L"ServicesMonitor")))
		NtResumeThread (s_package_monitor_thread, NULL);
}

VOID packages_monitor_stop (
	VOID
)
{
	if (!s_package_monitor_thread)
		return;

	if (s_package_monitor_stop_event)
		NtSetEvent (s_package_monitor_stop_event, NULL);

	r_sys_waitforsingleobject (s_package_monitor_thread, PACKAGE_MONITOR_STOP_TIMEOUT_MSEC);

	NtClose (s_package_monitor_thread);
	s_package_monitor_thread = NULL;
}

static LPCWSTR const s_package_keys[] = {
	L"Software\\Classes\\Local Settings\\Software\\Microsoft\\Windows\\CurrentVersion\\AppModel\\Repository\\Packages",
	L"Software\\Classes\\Local Settings\\Software\\Microsoft\\Windows\\CurrentVersion\\AppContainer\\Mappings",
};

static VOID packages_scanlist (
	_Inout_ PNTSTATUS errors
)
{
	PR_STRING name;
	HANDLE hkey;
	ULONG index = 0;
	NTSTATUS status;

	status = r_reg_openkey (HKEY_CURRENT_USER, s_package_keys[0], 0, KEY_READ, &hkey);

	if (!NT_SUCCESS (status))
	{
		if (status != STATUS_OBJECT_NAME_NOT_FOUND)
			errors[0] = status;
	}
	else
	{
		while (TRUE)
		{
			status = r_reg_enumkey (hkey, index, &name, NULL);

			if (!NT_SUCCESS (status))
				break;

			packages_getpackagebyname (HKEY_CURRENT_USER, s_package_keys[0], name);

			r_obj_dereference (name);

			index += 1;
		}

		NtClose (hkey);
	}

	status = r_reg_openkey (HKEY_CURRENT_USER, s_package_keys[1], 0, KEY_READ, &hkey);

	if (!NT_SUCCESS (status))
	{
		if (status != STATUS_OBJECT_NAME_NOT_FOUND)
			errors[1] = status;
	}
	else
	{
		index = 0;

		while (TRUE)
		{
			status = r_reg_enumkey (hkey, index, &name, NULL);

			if (!NT_SUCCESS (status))
				break;

			packages_getpackagebysid (HKEY_CURRENT_USER, s_package_keys[1], name);

			r_obj_dereference (name);

			index += 1;
		}

		NtClose (hkey);
	}
}

static VOID CALLBACK packages_scanworker (
	_Inout_ PTP_CALLBACK_INSTANCE instance,
	_Inout_opt_ PVOID context,
	_Inout_ PTP_WORK work
)
{
	UNREFERENCED_PARAMETER (instance);
	UNREFERENCED_PARAMETER (work);

	packages_scanlist ((PNTSTATUS)context);
}

VOID packages_getpackageslist (
	_In_opt_ HWND hwnd
)
{
	NTSTATUS errors[RTL_NUMBER_OF (s_package_keys)] = {0};
	PTP_WORK work;
	ULONG error_code;

	if (!hwnd)
	{
		packages_scanlist (errors);

		return;
	}

	work = CreateThreadpoolWork (&packages_scanworker, errors, NULL);

	if (!work)
	{
		error_code = GetLastError ();
		messagebox_error (hwnd, r_locale_getstring (IDS_PACKAGES_FAILED), error_code, L"PackageScan", ET_WINDOWS);

		return;
	}

	SubmitThreadpoolWork (work);
	WaitForThreadpoolWorkCallbacks (work, FALSE);
	CloseThreadpoolWork (work);

	for (ULONG_PTR i = 0; i < RTL_NUMBER_OF (errors); i++)
	{
		if (!NT_SUCCESS (errors[i]))
			messagebox_error (hwnd, r_locale_getstring (IDS_PACKAGES_FAILED), errors[i], s_package_keys[i], ET_NATIVE);
	}
}

// per-user service instances have a changing hexadecimal suffix; the caller checks
// SERVICE_USERSERVICE_INSTANCE before using the template
_Ret_maybenull_
PR_STRING packages_getservicetemplate (
	_In_ LPCWSTR service_name
)
{
	R_STRINGREF sr;
	ULONG_PTR separator;
	ULONG_PTR length;
	WCHAR chr;

	r_obj_initializestringref (&sr, (LPWSTR)service_name);

	length = sr.length / sizeof (WCHAR);
	separator = r_str_findlastchar (&sr, L'_', FALSE);

	if (separator == SIZE_MAX || separator == 0 || (separator + 1) >= length)
		return NULL;

	// the LUID suffix is pure hex; anything else is just a service whose name contains "_"
	for (ULONG_PTR i = separator + 1; i < length; i++)
	{
		chr = sr.buffer[i];

		if (!((chr >= L'0' && chr <= L'9') || (chr >= L'a' && chr <= L'f') || (chr >= L'A' && chr <= L'F')))
			return NULL;
	}

	return r_obj_createstring_ex (sr.buffer, separator * sizeof (WCHAR));
}

// read once per enumeration, a change shows with the next services list refresh
static UINT8 packages_getservicestarttype (
	_In_ SC_HANDLE hsvcmgr,
	_In_ LPCWSTR service_name
)
{
	SERVICE_DELAYED_AUTO_START_INFO delayed_info = {0};
	LPQUERY_SERVICE_CONFIGW service_config;
	SC_HANDLE hsvc;
	ULONG return_length = 0;
	UINT8 start_type = SERVICE_STARTTYPE_UNKNOWN;

	hsvc = OpenServiceW (hsvcmgr, service_name, SERVICE_QUERY_CONFIG);

	if (!hsvc)
		return SERVICE_STARTTYPE_UNKNOWN;

	if (!QueryServiceConfigW (hsvc, NULL, 0, &return_length) && NtLastError () == ERROR_INSUFFICIENT_BUFFER && return_length)
	{
		service_config = (LPQUERY_SERVICE_CONFIGW)r_mem_allocate (return_length);

		if (QueryServiceConfigW (hsvc, service_config, return_length, &return_length))
		{
			switch (service_config->dwStartType)
			{
				case SERVICE_BOOT_START:
				{
					start_type = SERVICE_STARTTYPE_BOOT;
					break;
				}

				case SERVICE_SYSTEM_START:
				{
					start_type = SERVICE_STARTTYPE_SYSTEM;
					break;
				}

				case SERVICE_AUTO_START:
				{
					start_type = SERVICE_STARTTYPE_AUTO;

					if (QueryServiceConfig2W (hsvc, SERVICE_CONFIG_DELAYED_AUTO_START_INFO, (PBYTE)&delayed_info, sizeof (delayed_info), &return_length) && delayed_info.fDelayedAutostart)
						start_type = SERVICE_STARTTYPE_AUTO_DELAYED;

					break;
				}

				case SERVICE_DEMAND_START:
				{
					start_type = SERVICE_STARTTYPE_MANUAL;
					break;
				}

				case SERVICE_DISABLED:
				{
					start_type = SERVICE_STARTTYPE_DISABLED;
					break;
				}
			}
		}

		r_mem_free (service_config);
	}

	CloseServiceHandle (hsvc);

	return start_type;
}

_Success_ (NT_SUCCESS (return))
NTSTATUS packages_queryservicepath (
	_In_ SC_HANDLE hsvcmgr,
	_In_ LPCWSTR service_name,
	_Out_ PR_STRING_PTR out_path
)
{
	LPQUERY_SERVICE_CONFIGW service_config = NULL;
	SC_HANDLE hsvc;
	ULONG return_length = 0;
	NTSTATUS status;

	*out_path = NULL;

	hsvc = OpenServiceW (hsvcmgr, service_name, SERVICE_QUERY_CONFIG);

	if (!hsvc)
		return r_sys_doserrortontstatus (NtLastError ());

	if (QueryServiceConfigW (hsvc, NULL, 0, &return_length) || NtLastError () != ERROR_INSUFFICIENT_BUFFER || !return_length)
	{
		status = r_sys_doserrortontstatus (NtLastError ());

		goto CleanupExit;
	}

	service_config = (LPQUERY_SERVICE_CONFIGW)r_mem_allocate (return_length);

	if (!QueryServiceConfigW (hsvc, service_config, return_length, &return_length))
	{
		status = r_sys_doserrortontstatus (NtLastError ());

		goto CleanupExit;
	}

	if (!service_config->lpBinaryPathName || !service_config->lpBinaryPathName[0])
	{
		status = r_sys_doserrortontstatus (ERROR_FILE_NOT_FOUND);

		goto CleanupExit;
	}

	*out_path = r_obj_createstring (service_config->lpBinaryPathName);

	status = STATUS_SUCCESS;

CleanupExit:

	if (service_config)
		r_mem_free (service_config);

	CloseServiceHandle (hsvc);

	return status;
}

VOID packages_parseservicepath (
	_Inout_ PR_STRING_PTR service_path
)
{
	PR_STRING converted_path, expanded_path;
	R_STRINGREF dummy_filename;

	if (NT_SUCCESS (r_str_environmentexpandstring (NULL, &(*service_path)->sr, &expanded_path)))
		r_obj_movereference ((PVOID_PTR)service_path, expanded_path);

	r_path_parsecommandlinefuzzy (&(*service_path)->sr, &dummy_filename, NULL, &converted_path);

	if (converted_path)
	{
		r_obj_movereference ((PVOID_PTR)service_path, converted_path);
	}
	else
	{
		r_obj_movereference ((PVOID_PTR)service_path, r_path_dospathfromnt (&(*service_path)->sr));
	}
}

VOID packages_getserviceslist (
	_In_opt_ HWND hwnd
)
{
	PR_STRING name_string, service_name, service_path, service_template;
	LPENUM_SERVICE_STATUS_PROCESS service, services;
	PVOID buffer, service_sd = NULL;
	WCHAR general_key[PACKAGE_REGISTRY_PATH_LENGTH];
	PR_BYTE service_sid;
	EXPLICIT_ACCESS ea;
	PITEM_APP ptr_app;
	SC_HANDLE hsvcmgr;
	HANDLE hkey;
	LONG64 service_timestamp;
	ULONG buffer_size, return_length, services_returned, sd_length;
	ULONG service_type = SERVICE_WIN32_OWN_PROCESS | SERVICE_WIN32_SHARE_PROCESS | SERVICE_INTERACTIVE_PROCESS | SERVICE_USER_SERVICE | SERVICE_USERSERVICE_INSTANCE;
	NTSTATUS status;

	hsvcmgr = OpenSCManagerW (NULL, NULL, SC_MANAGER_CONNECT | SC_MANAGER_ENUMERATE_SERVICE);

	if (!hsvcmgr)
	{
		if (hwnd)
			messagebox_error (hwnd, r_locale_getstring (IDS_SERVICES_FAILED), NtLastError (), L"OpenSCManagerW", ET_WINDOWS);

		return;
	}

	buffer_size = PR_SIZE_BUFFER;
	buffer = r_mem_allocate (buffer_size);

	if (!EnumServicesStatusExW (hsvcmgr, SC_ENUM_PROCESS_INFO, service_type, SERVICE_STATE_ALL, (PBYTE)buffer, buffer_size, &return_length, &services_returned, NULL, NULL))
	{
		if (NtLastError () == ERROR_MORE_DATA)
		{
			buffer_size += return_length;
			buffer = r_mem_reallocate (buffer, buffer_size);

			if (!EnumServicesStatusExW (hsvcmgr, SC_ENUM_PROCESS_INFO, service_type, SERVICE_STATE_ALL, (PBYTE)buffer, buffer_size, &return_length, &services_returned, NULL, NULL))
			{
				r_mem_free (buffer);

				buffer = NULL;
			}
		}
		else
		{
			r_mem_free (buffer);

			buffer = NULL;
		}
	}

	if (!buffer)
	{
		CloseServiceHandle (hsvcmgr);

		return;
	}

	services = (LPENUM_SERVICE_STATUS_PROCESS)buffer;

	for (ULONG i = 0; i < services_returned; i++)
	{
		service = &services[i];

		service_template = (service->ServiceStatusProcess.dwServiceType & SERVICE_USERSERVICE_INSTANCE) ?
			packages_getservicetemplate (service->lpServiceName) : NULL;

		// A known per-user instance is not skipped: its stored security descriptor still
		// carries the previous logon's service SID and would never match again, so it is
		// refreshed below. Known ordinary services only get their startup type read again.
		if (!service_template)
		{
			ptr_app = rulesfile_getappitem (r_str_gethash (service->lpServiceName, TRUE));

			if (ptr_app)
			{
				if (ptr_app->type == DATA_APP_SERVICE)
					ptr_app->service_starttype = packages_getservicestarttype (hsvcmgr, service->lpServiceName);

				r_obj_dereference (ptr_app);

				continue;
			}
		}

		hkey = NULL;
		service_path = NULL;

		r_str_printf (general_key, RTL_NUMBER_OF (general_key), L"SYSTEM\\CurrentControlSet\\Services\\%s", service->lpServiceName);

		status = r_reg_openkey (HKEY_LOCAL_MACHINE, general_key, 0, KEY_READ, &hkey);

		// a per-user instance does not always have its own registry key, the template does
		if (!NT_SUCCESS (status) && service_template)
		{
			r_str_printf (general_key, RTL_NUMBER_OF (general_key), L"SYSTEM\\CurrentControlSet\\Services\\%s", service_template->buffer);

			status = r_reg_openkey (HKEY_LOCAL_MACHINE, general_key, 0, KEY_READ, &hkey);
		}

		if (!NT_SUCCESS (status))
			hkey = NULL;

		if (hkey)
		{
			status = r_reg_querystring (hkey, L"ImagePath", &service_path, NULL);

			if (NT_SUCCESS (status) && r_obj_isstringempty (service_path))
				r_obj_clearreference ((PVOID_PTR)&service_path);
		}

		if (!service_path)
		{
			status = packages_queryservicepath (hsvcmgr, service->lpServiceName, &service_path);

			if (!NT_SUCCESS (status))
				r_log (LOG_LEVEL_ERROR, NULL, TEXT (__FUNCTION__), status, service->lpServiceName);
		}

		if (service_path)
		{
			packages_parseservicepath (&service_path);

			status = r_sys_getservicesid (service->lpServiceName, &service_sid);

			if (NT_SUCCESS (status))
			{
				// when evaluating SECURITY_DESCRIPTOR conditions, the filter engine checks for FWP_ACTRL_MATCH_FILTER access.
				// if the DACL grants access, it does not mean that the traffic is allowed; it just means that the condition
				// evaluates to true. likewise if it denies access, the condition evaluates to FALSE.
				acl_setexplicitaccess (&ea, NO_INHERITANCE, GRANT_ACCESS, FWP_ACTRL_MATCH_FILTER, (PSID)(service_sid->buffer));

				// BuildSecurityDescriptorW returns the self-relative descriptor expected by the service entry.
				status = BuildSecurityDescriptorW (NULL, NULL, 1, &ea, 0, NULL, NULL, &sd_length, &service_sd);

				if (status == ERROR_SUCCESS && service_sd)
				{
					// the SID above comes from the real instance name, because that is what the
					// running instance's token carries; only the rules file key uses the template, so
					// the stored decision survives the next logon
					service_name = service_template ? r_obj_createstring2 (&service_template->sr) : r_obj_createstring (service->lpServiceName);
					name_string = r_obj_createstring (service->lpDisplayName);

					ptr_app = rulesfile_addapplication (DATA_APP_SERVICE, service_name, name_string, service_path);

					if (ptr_app)
					{
						if (hkey && NT_SUCCESS (r_reg_queryinfo (hkey, NULL, &service_timestamp)))
							rulesfile_setappinfo_timestamp (ptr_app, service_timestamp);

						rulesfile_setappinfo_bytesdata (ptr_app, r_obj_createbyte_ex ((LPCSTR)service_sd, sd_length));

						ptr_app->service_starttype = packages_getservicestarttype (hsvcmgr, service->lpServiceName);

						r_obj_dereference (ptr_app);
					}

					r_obj_dereference (service_name);
					r_obj_dereference (name_string);

					LocalFree (service_sd);
				}

				r_obj_dereference (service_sid);
			}

			r_obj_dereference (service_path);
		}

		if (hkey)
			NtClose (hkey);

		if (service_template)
			r_obj_dereference (service_template);
	}

	CloseServiceHandle (hsvcmgr);

	r_mem_free (buffer);
}
