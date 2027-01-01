// Copyright (c) 2027 Bolle - https://github.com/Bolle1987
// simplewall: Copyright (c) 2016-2026 Henry++

#include "lib/routine.h"
#include "core/rulesfile.h"
#include "res/resource.h"
#include "app/app_frame.h"
#include "app/messagebox.h"
#include "app/messages.h"
#include "core/appinfo.h"
#include "core/apptimer.h"
#include "core/autorule.h"
#include "core/blocklist.h"
#include "core/config_keys.h"
#include "core/events.h"
#include "core/filtersoff.h"
#include "core/model.h"
#include "core/packages.h"
#include "core/rules_xml.h"
#include "core/state.h"
#include "wfp/netevents.h"
#include "wfp/wfp.h"
#include "ui/colors.h"
#include "ui/listview.h"
#include "ui/workitems.h"

BOOLEAN rulesfile_getappinfo_isundeletable (
	_In_ PITEM_APP ptr_app
)
{
	return (ptr_app->is_undeletable != 0);
}

BOOLEAN rulesfile_getappinfo_issilent (
	_In_ PITEM_APP ptr_app
)
{
	return (ptr_app->is_silent != 0);
}

BOOLEAN rulesfile_getappinfo_islogexcluded (
	_In_ PITEM_APP ptr_app
)
{
	return (ptr_app->is_logexcluded != 0);
}

BOOLEAN rulesfile_getappinfo_islockdownallowed (
	_In_ PITEM_APP ptr_app
)
{
	return (ptr_app->is_lockdownallowed != 0);
}

BOOLEAN rulesfile_getappinfo_isnetworkhidden (
	_In_ PITEM_APP ptr_app
)
{
	return (ptr_app->is_networkhidden != 0);
}

BOOLEAN rulesfile_getappinfo_isnotifyonconnect (
	_In_ PITEM_APP ptr_app
)
{
	return (ptr_app->is_notifyonconnect != 0);
}

_Ret_maybenull_
PR_STRING rulesfile_getappinfobyhash_path (
	_In_ ULONG app_hash
)
{
	PITEM_APP ptr_app;
	PR_STRING real_path = NULL;

	ptr_app = rulesfile_getappitem (app_hash);

	if (!ptr_app)
		return NULL;

	if (ptr_app->real_path)
		real_path = r_obj_reference (ptr_app->real_path);

	r_obj_dereference (ptr_app);

	return real_path;
}

_Success_ (return)
BOOLEAN rulesfile_getappinfobyhash_timestamp (
	_In_ ULONG app_hash,
	_Out_ PLONG64 timestamp
)
{
	PITEM_APP ptr_app;

	*timestamp = 0;

	ptr_app = rulesfile_getappitem (app_hash);

	if (!ptr_app)
		return FALSE;

	*timestamp = ptr_app->timestamp;

	r_obj_dereference (ptr_app);

	return TRUE;
}

_Success_ (return)
BOOLEAN rulesfile_getappinfobyhash_lastconnect (
	_In_ ULONG app_hash,
	_Out_ PLONG64 last_connect
)
{
	PITEM_APP ptr_app;

	*last_connect = 0;

	ptr_app = rulesfile_getappitem (app_hash);

	if (!ptr_app)
		return FALSE;

	*last_connect = ptr_app->last_connect;

	r_obj_dereference (ptr_app);

	return TRUE;
}

LONG64 rulesfile_getappinfobyhash_timer (
	_In_ ULONG app_hash
)
{
	PITEM_APP ptr_app;
	LONG64 timer;

	ptr_app = rulesfile_getappitem (app_hash);

	if (!ptr_app)
		return 0;

	timer = ptr_app->timer;

	r_obj_dereference (ptr_app);

	return timer;
}

INT rulesfile_getappinfobyhash_listviewid (
	_In_ ULONG app_hash
)
{
	PITEM_APP ptr_app;
	INT listview_id;

	ptr_app = rulesfile_getappitem (app_hash);

	if (!ptr_app)
		return 0;

	listview_id = listview_getbytype (ptr_app->type);

	r_obj_dereference (ptr_app);

	return listview_id;
}

BOOLEAN rulesfile_getappinfobyhash_isenabled (
	_In_ ULONG app_hash
)
{
	PITEM_APP ptr_app;
	BOOLEAN is_enabled;

	ptr_app = rulesfile_getappitem (app_hash);

	if (!ptr_app)
		return FALSE;

	is_enabled = (ptr_app->is_enabled != 0);

	r_obj_dereference (ptr_app);

	return is_enabled;
}

VOID rulesfile_setappinfo_bytesdata (
	_In_ PITEM_APP ptr_app,
	_In_opt_ PR_BYTE bytes
)
{
	r_obj_movereference ((PVOID_PTR)&ptr_app->bytes, bytes);
}

// the debounced save reads the comment under lock_apps shared on a pool thread, and the old
// string is freed right here
VOID rulesfile_setappinfo_comment (
	_In_ PITEM_APP ptr_app,
	_In_opt_ PR_STRING comment
)
{
	r_queuedlock_acquireexclusive (&lock_apps);
	r_obj_movereference ((PVOID_PTR)&ptr_app->comment, comment);
	r_queuedlock_releaseexclusive (&lock_apps);
}

VOID rulesfile_setappinfo_hash (
	_In_ PITEM_APP ptr_app,
	_In_opt_ PR_STRING hash
)
{
	r_obj_movereference ((PVOID_PTR)&ptr_app->hash, hash);
}

VOID rulesfile_setappinfo_timestamp (
	_In_ PITEM_APP ptr_app,
	_In_ LONG64 timestamp
)
{
	ptr_app->timestamp = timestamp;
}

VOID rulesfile_setappinfo_lastconnect (
	_In_ PITEM_APP ptr_app,
	_In_ LONG64 last_connect
)
{
	ptr_app->last_connect = last_connect;
}

VOID rulesfile_setappinfo_timer (
	_In_ PITEM_APP ptr_app,
	_In_ LONG64 timestamp
)
{
	PR_ARRAY guids;

	if (timestamp <= r_unixtime_now ())
	{
		guids = r_obj_createarray (sizeof (GUID), 0x10, NULL);

		rulesfile_takeappfilters (ptr_app, guids);

		wfp_destroyfilters_array (wfp_getenginehandle (), guids, DBG_ARG);

		r_obj_dereference (guids);

		ptr_app->timer = 0;
	}
	else
	{
		ptr_app->timer = timestamp;
		ptr_app->is_enabled = TRUE;
	}

	events_post (WM_MODEL_APPS, MODEL_CHANGE_CHANGED, ptr_app->app_hash);
}

VOID rulesfile_setappinfo_disable (
	_In_ PITEM_APP ptr_app
)
{
	PR_ARRAY guids;

	apptimer_reset (ptr_app);
	guids = r_obj_createarray (sizeof (GUID), 0x10, NULL);

	rulesfile_takeappfilters (ptr_app, guids);

	wfp_destroyfilters_array (wfp_getenginehandle (), guids, DBG_ARG);

	r_obj_dereference (guids);

	// "Trusted apps only" permits only allowed apps; this runs on the file monitor thread, where
	// the wait for lock_lockdown holds up no window
	wfp_lockdown_refresh ();

	events_post (WM_MODEL_APPS, MODEL_CHANGE_CHANGED, ptr_app->app_hash);
}

VOID rulesfile_setappinfo_isenabled (
	_In_ PITEM_APP ptr_app,
	_In_ BOOLEAN is_enabled
)
{
	ptr_app->is_enabled = (is_enabled ? TRUE : FALSE);

	if (ptr_app->is_enabled)
		_InterlockedExchange (&ptr_app->is_filechanged, 0);

	events_post (WM_MODEL_APPS, MODEL_CHANGE_CHANGED, ptr_app->app_hash);
}

VOID rulesfile_setappinfo_issilent (
	_In_ PITEM_APP ptr_app,
	_In_ BOOLEAN is_silent
)
{
	ptr_app->is_silent = (is_silent ? TRUE : FALSE);

	if (ptr_app->is_silent)
		rulesfile_freeappnotification (ptr_app);
}

VOID rulesfile_freeappnotification (
	_Inout_ PITEM_APP ptr_app
)
{
	// same lock as notifications_addobject, the log workers queue the alert under it
	r_queuedlock_acquireexclusive (&lock_apps);

	if (ptr_app->notification)
		r_obj_clearreference ((PVOID_PTR)&ptr_app->notification);

	r_queuedlock_releaseexclusive (&lock_apps);

	// the alert window belongs to the ui thread, which moves it on or closes it
	events_post (WM_MODEL_NOTIFICATIONS, MODEL_CHANGE_REMOVED, ptr_app->app_hash);
}

VOID rulesfile_setappinfo_isundeletable (
	_In_ PITEM_APP ptr_app,
	_In_ BOOLEAN is_undeletable
)
{
	ptr_app->is_undeletable = (is_undeletable ? TRUE : FALSE);
}

VOID rulesfile_setappinfo_islogexcluded (
	_In_ PITEM_APP ptr_app,
	_In_ BOOLEAN is_logexcluded
)
{
	ptr_app->is_logexcluded = (is_logexcluded ? TRUE : FALSE);
}

VOID rulesfile_setappinfo_islockdownallowed (
	_In_ PITEM_APP ptr_app,
	_In_ BOOLEAN is_lockdownallowed
)
{
	ptr_app->is_lockdownallowed = (is_lockdownallowed ? TRUE : FALSE);
}

VOID rulesfile_setappinfo_isnetworkhidden (
	_In_ PITEM_APP ptr_app,
	_In_ BOOLEAN is_networkhidden
)
{
	ptr_app->is_networkhidden = (is_networkhidden ? TRUE : FALSE);
}

VOID rulesfile_setappinfo_isnotifyonconnect (
	_In_ PITEM_APP ptr_app,
	_In_ BOOLEAN is_notifyonconnect
)
{
	ptr_app->is_notifyonconnect = (is_notifyonconnect ? TRUE : FALSE);
}

// the tooltip reads autorule_id and autorule_time from the ui thread while a log worker may
// set them
VOID rulesfile_setappinfo_autoruleid (
	_In_ PITEM_APP ptr_app,
	_In_ ULONG autorule_id
)
{
	_InterlockedExchange ((volatile LONG *)&ptr_app->autorule_id, (LONG)autorule_id);
}

VOID rulesfile_setappinfo_autoruletime (
	_In_ PITEM_APP ptr_app,
	_In_ LONG64 autorule_time
)
{
	_InterlockedExchange64 (&ptr_app->autorule_time, autorule_time);
}

VOID rulesfile_setappinfo_isautoruleoverride (
	_In_ PITEM_APP ptr_app,
	_In_ BOOLEAN is_autoruleoverride
)
{
	ptr_app->is_autoruleoverride = (is_autoruleoverride ? TRUE : FALSE);
}

VOID rulesfile_setappinfobyhash_isundeletable (
	_In_ ULONG app_hash
)
{
	PITEM_APP ptr_app;

	ptr_app = rulesfile_getappitem (app_hash);

	if (!ptr_app)
		return;

	rulesfile_setappinfo_isundeletable (ptr_app, TRUE);

	r_obj_dereference (ptr_app);
}

INT rulesfile_getruleinfobyid_listviewid (
	_In_ ULONG_PTR index
)
{
	PITEM_RULE ptr_rule;
	INT listview_id;

	ptr_rule = rulesfile_getrulebyid (index);

	if (!ptr_rule)
		return 0;

	listview_id = listview_getbytype (ptr_rule->type);

	r_obj_dereference (ptr_rule);

	return listview_id;
}

BOOLEAN rulesfile_getruleinfobyid_isreadonly (
	_In_ ULONG_PTR index
)
{
	PITEM_RULE ptr_rule;
	BOOLEAN is_readonly;

	ptr_rule = rulesfile_getrulebyid (index);

	if (!ptr_rule)
		return FALSE;

	is_readonly = !!ptr_rule->is_readonly;

	r_obj_dereference (ptr_rule);

	return is_readonly;
}

_Ret_maybenull_
PITEM_APP rulesfile_addapplication (
	_In_ ENUM_TYPE_DATA type,
	_In_ PR_STRING path,
	_In_opt_ PR_STRING display_name,
	_In_opt_ PR_STRING real_path
)
{
	return rulesfile_addapplication_ex (type, path, display_name, real_path, NULL, FALSE, FALSE, NULL);
}

NTSTATUS rulesfile_getstoredcasepath (
	_In_ PR_STRINGREF path,
	_Out_writes_ (buffer_length) LPWSTR buffer,
	_In_ SIZE_T buffer_length
)
{
	WIN32_FIND_DATAW find_data;
	HANDLE hfind;
	SIZE_T length;
	SIZE_T part_start;
	SIZE_T part_end;
	SIZE_T name_length;
	SIZE_T offset;
	WCHAR letter;

	if (buffer_length)
		buffer[0] = UNICODE_NULL;

	length = path->length / sizeof (WCHAR);

	if (length < 4)
		return STATUS_NOT_SUPPORTED;

	if (length >= buffer_length)
		return STATUS_BUFFER_TOO_SMALL;

	letter = r_str_upper (path->buffer[0]);

	if (letter < L'A' || letter > L'Z' || path->buffer[1] != L':' || path->buffer[2] != OBJ_NAME_PATH_SEPARATOR)
		return STATUS_NOT_SUPPORTED;

	for (SIZE_T i = 0; i < length; i++)
	{
		if (wcschr (L"*?<>\"/", path->buffer[i]))
			return STATUS_NOT_SUPPORTED;
	}

	buffer[0] = letter;
	buffer[1] = L':';
	offset = 2;

	for (part_start = 3; part_start < length; part_start = part_end + 1)
	{
		part_end = part_start;

		while (part_end < length && path->buffer[part_end] != OBJ_NAME_PATH_SEPARATOR)
			part_end += 1;

		if (part_end == part_start)
			return STATUS_NOT_SUPPORTED;

		if (path->buffer[part_start] == L'.' && (part_end - part_start == 1 || (part_end - part_start == 2 && path->buffer[part_start + 1] == L'.')))
			return STATUS_NOT_SUPPORTED;

		// the parts before stand in the stored case already, the next one as given
		buffer[offset] = OBJ_NAME_PATH_SEPARATOR;
		RtlCopyMemory (buffer + offset + 1, path->buffer + part_start, (part_end - part_start) * sizeof (WCHAR));
		buffer[offset + 1 + part_end - part_start] = UNICODE_NULL;

		hfind = FindFirstFileExW (buffer, FindExInfoBasic, &find_data, FindExSearchNameMatch, NULL, 0);

		if (hfind == INVALID_HANDLE_VALUE)
			return STATUS_OBJECT_NAME_NOT_FOUND;

		FindClose (hfind);

		name_length = wcsnlen (find_data.cFileName, RTL_NUMBER_OF (find_data.cFileName));

		if (name_length != part_end - part_start)
			return STATUS_NOT_SUPPORTED;

		RtlCopyMemory (buffer + offset + 1, find_data.cFileName, name_length * sizeof (WCHAR));

		offset += 1 + name_length;
	}

	buffer[offset] = UNICODE_NULL;

	if (offset != length || CompareStringOrdinal (buffer, (INT)offset, path->buffer, (INT)length, TRUE) != CSTR_EQUAL)
	{
		buffer[0] = UNICODE_NULL;

		return STATUS_NOT_SUPPORTED;
	}

	return STATUS_SUCCESS;
}

_Ret_maybenull_
PITEM_APP rulesfile_addapplication_ex (
	_In_ ENUM_TYPE_DATA type,
	_In_ PR_STRING path,
	_In_opt_ PR_STRING display_name,
	_In_opt_ PR_STRING real_path,
	_Inout_opt_ PAUTORULE_MATCH autorule_match,
	_In_ BOOLEAN is_matchgiven,
	_In_ BOOLEAN is_storedcase,
	_Out_opt_ PBOOLEAN is_added_ptr
)
{
	WCHAR path_full[0x400];
	WCHAR path_case[0x400];
	R_STRINGREF path_sr;
	PITEM_APP ptr_app;
	PITEM_APP ptr_existing;
	ULONG app_hash;
	BOOLEAN is_ntoskrnl;
	BOOLEAN is_paused;

	if (autorule_match && !is_matchgiven)
		RtlZeroMemory (autorule_match, sizeof (AUTORULE_MATCH));

	if (is_added_ptr)
		*is_added_ptr = FALSE;

	// a share is not checked for a folder: a connection of another user brings such a path in, and the
	// query would sign in to that server with this process's token
	if (r_obj_isstringempty2 (path) || (appinfo_isvalidpath (path) && !appinfo_isnetworkpath (path) && r_fs_isdirectory (&path->sr)))
		return NULL;

	r_obj_initializestringref2 (&path_sr, &path->sr);

	// resolve 8.3 short paths, so the same app is not added twice. A long form that does not
	// fit returns the needed size and leaves the buffer unwritten, so the short path stays.
	// The long form is asked of the file system as well, so not for a share.
	if (r_str_findchar (&path_sr, L'~', FALSE) != SIZE_MAX && !appinfo_isnetworkpath (path))
	{
		ULONG length = GetLongPathNameW (path_sr.buffer, path_full, RTL_NUMBER_OF (path_full));

		if (length && length < RTL_NUMBER_OF (path_full))
			r_obj_initializestringref (&path_sr, path_full);
	}

	app_hash = r_str_gethash2 (&path_sr, TRUE);

	ptr_existing = rulesfile_getappitem (app_hash);

	if (ptr_existing)
	{
		// another path under the same hash is a collision, not this app: it gets no entry rather
		// than taking over that one
		if (appinfo_isapppath (ptr_existing, &path_sr))
			return ptr_existing;

		r_obj_dereference (ptr_existing);

		return NULL;
	}

	// path_sr may point into path_full, so the stored case gets a buffer of its own
	if (is_storedcase && !appinfo_isnetworkpath (path) && NT_SUCCESS (rulesfile_getstoredcasepath (&path_sr, path_case, RTL_NUMBER_OF (path_case))))
		r_obj_initializestringref (&path_sr, path_case);

	ptr_app = (PITEM_APP)r_obj_allocate (sizeof (ITEM_APP), &rulesfile_dereferenceapp);
	is_ntoskrnl = (app_hash == config.ntoskrnl_hash);

	ptr_app->app_hash = app_hash;

	if (type == DATA_UNKNOWN)
	{
		if (r_str_isstartswith2 (&path_sr, L"S-1-", TRUE)) // uwp (win8+)
			type = DATA_APP_UWP;
	}

	if (type == DATA_APP_SERVICE || type == DATA_APP_UWP)
	{
		ptr_app->type = type;

		if (display_name)
			ptr_app->display_name = r_obj_createstring2 (&display_name->sr);

		if (real_path)
			ptr_app->real_path = r_obj_createstring2 (&real_path->sr);
	}
	else if (r_str_isstartswith2 (&path_sr, L"\\device\\", TRUE))
	{
		ptr_app->type = DATA_APP_DEVICE;
		ptr_app->real_path = r_obj_createstring2 (&path_sr);
	}
	else
	{
		if (!is_ntoskrnl && r_str_findchar (&path_sr, OBJ_NAME_PATH_SEPARATOR, FALSE) == SIZE_MAX)
		{
			ptr_app->type = DATA_APP_PICO;
		}
		else
		{
			ptr_app->type = appinfo_isnetworkpath (path) ? DATA_APP_NETWORK : DATA_APP_REGULAR;
		}

		ptr_app->real_path = r_obj_createstring2 (is_ntoskrnl ? &config.ntoskrnl_path->sr : &path_sr);
	}

	ptr_app->original_path = r_obj_createstring2 (&path_sr);

	if (is_ntoskrnl)
	{
		r_str_tolower (&ptr_app->original_path->sr);

		ptr_app->original_path->buffer[0] = r_str_upper (ptr_app->original_path->buffer[0]);
	}

	{
		ptr_app->short_name = r_path_getbasenamestring (&path_sr);
	}

	ptr_app->guids = r_obj_createarray (sizeof (GUID), 0x02, NULL);
	ptr_app->timestamp = r_unixtime_now ();

	// a first attempt while the path rules are paused with the filters off stays undecided; the
	// startup scan decides it once they are back (filtersoff.h)
	is_paused = (autorule_match && !is_matchgiven && filtersoff_isautorulespaused ());

	if (is_paused)
		filtersoff_setscanpending ();

	// decided before the entry is published, so no other log worker ever sees it undecided
	// and shows a notification for it (autorule.h). Runs without lock_apps, it takes
	// lock_autorules.
	if (autorule_match && (is_matchgiven ? (autorule_match->rule != NULL) : (!is_paused && autorule_evaluate (ptr_app, autorule_match))))
	{
		autorule_setdecision (ptr_app, autorule_match);
	}
	else if (autorule_match && !is_matchgiven)
	{
		// a first attempt no rule decided: its alert may suggest a rule for all versions, set
		// before any other log worker can show the alert
		autorule_findnewversion (ptr_app);
	}

	// the insert can reallocate g_apps_table while another thread (e.g. the editor dialog)
	// enumerates it under a shared lock, so it has to be exclusive. The lock is taken here,
	// not by the callers, because the lookups above already acquire it shared; wrapping this
	// call in lock_apps at a call site would self-deadlock.
	r_queuedlock_acquireexclusive (&lock_apps);

	// two log workers can add the same new app at once; the second one gets the first
	// entry, never an object outside the table
	ptr_existing = (PITEM_APP)r_obj_findhashtablepointer (g_apps_table, app_hash);

	if (!ptr_existing)
		r_obj_addhashtablepointer (g_apps_table, app_hash, ptr_app);

	r_queuedlock_releaseexclusive (&lock_apps);

	if (ptr_existing)
	{
		r_obj_dereference (ptr_app);

		if (autorule_match)
			autorule_deletematch (autorule_match);

		if (appinfo_isapppath (ptr_existing, &path_sr))
			return ptr_existing;

		r_obj_dereference (ptr_existing);

		return NULL;
	}

	if (is_added_ptr)
		*is_added_ptr = TRUE;

	// the row; dropped during a rebuild of the tables (events_suspend), which fills the lists
	// afterwards
	events_post (WM_MODEL_APPS, MODEL_CHANGE_ADDED, app_hash);

	if (!r_obj_isstringempty (ptr_app->real_path) && appinfo_isvalidbinary (ptr_app->real_path))
		workitems_getfileinformation (ptr_app->real_path, app_hash, ptr_app->type);

	return (PITEM_APP)r_obj_reference (ptr_app);
}

BOOLEAN rulesfile_truncaterule (
	_Inout_ PR_STRING string
)
{
	SIZE_T length;

	if (r_str_getlength2 (&string->sr) <= RULE_RULE_CCH_MAX)
		return FALSE;

	// Leading empty entries must not displace the first address and leave only a wildcard.
	r_str_trimstring2 (&string->sr, DIVIDER_RULE, PR_TRIM_START_ONLY);

	if (r_str_getlength2 (&string->sr) <= RULE_RULE_CCH_MAX)
		return TRUE;

	// a cut inside the last entry would leave another valid address or port ("8080" -> "808"),
	// so the string ends before the last divider within the limit
	length = RULE_RULE_CCH_MAX;

	while (length && string->buffer[length] != DIVIDER_RULE[0])
		length -= 1;

	// a first entry that long is no valid address or port either way
	if (!length)
		length = RULE_RULE_CCH_MAX;

	r_str_setlength (&string->sr, length * sizeof (WCHAR));

	return TRUE;
}

PITEM_RULE rulesfile_addrule (
	_In_opt_ PR_STRING name,
	_In_opt_ PR_STRING rule_remote,
	_In_opt_ PR_STRING rule_local,
	_In_ FWP_DIRECTION direction,
	_In_ FWP_ACTION_TYPE action,
	_In_ UINT8 protocol,
	_In_ ADDRESS_FAMILY af
)
{
	PITEM_RULE ptr_rule;
	LPCWSTR proto;

	ptr_rule = (PITEM_RULE)r_obj_allocate (sizeof (ITEM_RULE), &rulesfile_dereferencerule);

	ptr_rule->apps = r_obj_createhashtable (sizeof (SHORT), 0x02, NULL);
	ptr_rule->guids = r_obj_createarray (sizeof (GUID), 0x02, NULL);

	ptr_rule->type = DATA_RULE_USER;

	ptr_rule->name = !r_obj_isstringempty (name) ? r_obj_createstring2 (&name->sr) : r_obj_createstring (L"<noname>");

	if (r_str_getlength2 (&ptr_rule->name->sr) > RULE_NAME_CCH_MAX)
		r_str_setlength (&ptr_rule->name->sr, RULE_NAME_CCH_MAX * sizeof (WCHAR));

	ptr_rule->rule_hash = r_str_gethash2 (&ptr_rule->name->sr, TRUE);

	if (rule_remote)
	{
		ptr_rule->rule_remote = r_obj_createstring2 (&rule_remote->sr);

		if (rulesfile_truncaterule (ptr_rule->rule_remote))
			r_log (LOG_LEVEL_WARNING, NULL, TEXT (__FUNCTION__), STATUS_BUFFER_OVERFLOW, ptr_rule->name->buffer);
	}

	if (rule_local)
	{
		ptr_rule->rule_local = r_obj_createstring2 (&rule_local->sr);

		if (rulesfile_truncaterule (ptr_rule->rule_local))
			r_log (LOG_LEVEL_WARNING, NULL, TEXT (__FUNCTION__), STATUS_BUFFER_OVERFLOW, ptr_rule->name->buffer);
	}

	ptr_rule->direction = direction;
	ptr_rule->action = action;
	ptr_rule->protocol = protocol;
	ptr_rule->af = af;

	proto = rules_xml_getprotoname (protocol, af, NULL);

	ptr_rule->protocol_str = proto ? r_obj_createstring (proto) : NULL;

	return ptr_rule;
}

_Ret_maybenull_
PITEM_RULE_CONFIG rulesfile_addruleconfigtable (
	_In_ PR_HASHTABLE hashtable,
	_In_ ULONG rule_hash,
	_In_ PR_STRING rule_name,
	_In_ BOOLEAN is_enabled
)
{
	ITEM_RULE_CONFIG entry = {0};
	PITEM_RULE_CONFIG ptr_config;

	entry.name = r_obj_reference (rule_name);
	entry.is_enabled = is_enabled;

	ptr_config = (PITEM_RULE_CONFIG)r_obj_addhashtableitem (hashtable, rule_hash, &entry);

	// nothing was stored because the hash already exists, so release the reference taken above
	if (!ptr_config)
		r_obj_dereference (rule_name);

	return ptr_config;
}

_Ret_maybenull_
PITEM_APP rulesfile_getappitem (
	_In_ ULONG app_hash
)
{
	PITEM_APP ptr_app;

	if (!app_hash)
		return NULL;

	r_queuedlock_acquireshared (&lock_apps);
	ptr_app = (PITEM_APP)r_obj_findhashtablepointer (g_apps_table, app_hash);
	r_queuedlock_releaseshared (&lock_apps);

	return ptr_app;
}

BOOLEAN rulesfile_isapplisted (
	_In_ PITEM_APP ptr_app
)
{
	PITEM_APP ptr_listed;
	BOOLEAN is_listed;

	ptr_listed = rulesfile_getappitem (ptr_app->app_hash);
	is_listed = (ptr_listed == ptr_app);

	if (ptr_listed)
		r_obj_dereference (ptr_listed);

	return is_listed;
}

_Ret_maybenull_
PITEM_RULE rulesfile_getrulebyid (
	_In_ ULONG_PTR index
)
{
	PITEM_RULE ptr_rule = NULL;

	// List-view insertion can call this lookup synchronously through LVN_GETDISPINFO.
	// Inserts run after the enumeration releases lock_rules.
	r_queuedlock_acquireshared (&lock_rules);

	// the index comes from a menu slot (menus_getruleindex) and the list may have changed
	// since, so the bounds are checked here instead of trusting the caller
	if (index < r_obj_getlistsize (g_rules_list))
		ptr_rule = (PITEM_RULE)r_obj_getlistitem (g_rules_list, index);

	r_queuedlock_releaseshared (&lock_rules);

	return (PITEM_RULE)r_obj_referencesafe (ptr_rule);
}

_Ret_maybenull_
PITEM_RULE rulesfile_getrulebyhash (
	_In_ ULONG rule_hash
)
{
	PITEM_RULE ptr_rule;

	if (!rule_hash)
		return NULL;

	r_queuedlock_acquireshared (&lock_rules);

	for (ULONG_PTR i = 0; i < r_obj_getlistsize (g_rules_list); i++)
	{
		ptr_rule = (PITEM_RULE)r_obj_getlistitem (g_rules_list, i);

		if (ptr_rule && ptr_rule->is_readonly && ptr_rule->rule_hash == rule_hash)
		{
			r_queuedlock_releaseshared (&lock_rules);

			return (PITEM_RULE)r_obj_reference (ptr_rule);
		}
	}

	r_queuedlock_releaseshared (&lock_rules);

	return NULL;
}

_Ret_maybenull_
PITEM_LOG rulesfile_getlogitem (
	_In_ ULONG log_hash
)
{
	PITEM_LOG ptr_log;

	r_queuedlock_acquireshared (&lock_loglist);
	ptr_log = (PITEM_LOG)r_obj_findhashtablepointer (g_log_table, log_hash);
	r_queuedlock_releaseshared (&lock_loglist);

	return ptr_log;
}

_Success_ (return != 0)
COLORREF rulesfile_getappcolor (
	_In_ INT listview_id,
	_In_ ULONG app_hash,
	_In_ BOOLEAN is_systemapp,
	_In_ BOOLEAN is_validconnection
)
{
	PITEM_APP ptr_app;
	ULONG color_hash = 0;
	BOOLEAN is_networklist, is_profilelist;

	ptr_app = rulesfile_getappitem (app_hash);

	is_profilelist = (listview_id >= IDC_APPS_PROGRAM && listview_id <= IDC_RULES_CUSTOM);
	is_networklist = (listview_id == IDC_NETWORK || listview_id == IDC_LOG);

	if (ptr_app && !is_networklist)
	{
		if (r_config_getboolean (CFG_HIGHLIGHT_INVALID, TRUE, CFG_SECTION_COLORS) && !rulesfile_isappexists (ptr_app))
		{
			color_hash = config.color_invalid;

			goto CleanupExit;
		}
	}

	if (r_config_getboolean (CFG_HIGHLIGHT_CONNECTION, TRUE, CFG_SECTION_COLORS) && is_validconnection)
	{
		color_hash = config.color_network;

		goto CleanupExit;
	}

	if (r_config_getboolean (CFG_HIGHLIGHT_SIGNED, TRUE, CFG_SECTION_COLORS) && appinfo_isappsigned (app_hash))
	{
		color_hash = config.color_signed;

		goto CleanupExit;
	}

	if (ptr_app)
	{
		if (!is_profilelist && (r_config_getboolean (CFG_HIGHLIGHT_SPECIAL, TRUE, CFG_SECTION_COLORS) && rulesfile_isapphaverule (app_hash, FALSE)))
		{
			color_hash = config.color_special;

			goto CleanupExit;
		}

		if (r_config_getboolean (CFG_HIGHLIGHT_PICO, TRUE, CFG_SECTION_COLORS) && ptr_app->type == DATA_APP_PICO)
		{
			color_hash = config.color_pico;

			goto CleanupExit;
		}

		if (r_config_getboolean (CFG_HIGHLIGHT_UNDELETE, TRUE, CFG_SECTION_COLORS) && ptr_app->is_undeletable)
		{
			color_hash = config.color_nonremovable;

			goto CleanupExit;
		}
	}

	if (r_config_getboolean (CFG_HIGHLIGHT_SYSTEM, TRUE, CFG_SECTION_COLORS) && is_systemapp)
	{
		color_hash = config.color_system;

		goto CleanupExit;
	}

CleanupExit:

	if (ptr_app)
		r_obj_dereference (ptr_app);

	return color_hash ? colors_getvalue (color_hash) : 0;
}

VOID rulesfile_getappcolors (
	_In_ INT listview_id,
	_In_ ULONG app_hash,
	_In_ BOOLEAN is_systemapp,
	_In_ BOOLEAN is_validconnection,
	_Out_ LPCOLORREF row_clr,
	_Out_ LPCOLORREF stripe_clr
)
{
	PITEM_APP ptr_app;
	ULONG row_hash = 0;
	ULONG stripe_hash = 0;
	BOOLEAN is_networklist;

	ptr_app = rulesfile_getappitem (app_hash);

	is_networklist = (listview_id == IDC_NETWORK || listview_id == IDC_LOG);

	if (ptr_app && !is_networklist && r_config_getboolean (CFG_HIGHLIGHT_INVALID, TRUE, CFG_SECTION_COLORS) && !rulesfile_isappexists (ptr_app))
	{
		row_hash = config.color_invalid;
	}
	else if (r_config_getboolean (CFG_HIGHLIGHT_CONNECTION, TRUE, CFG_SECTION_COLORS) && is_validconnection)
	{
		row_hash = config.color_network;
	}
	else if (ptr_app && r_config_getboolean (CFG_HIGHLIGHT_SPECIAL, TRUE, CFG_SECTION_COLORS) && rulesfile_isapphaverule (app_hash, FALSE))
	{
		row_hash = config.color_special;
	}

	if (r_config_getboolean (CFG_HIGHLIGHT_SIGNED, TRUE, CFG_SECTION_COLORS) && appinfo_isappsigned (app_hash))
	{
		stripe_hash = config.color_signed;
	}
	else if (ptr_app && r_config_getboolean (CFG_HIGHLIGHT_PICO, TRUE, CFG_SECTION_COLORS) && ptr_app->type == DATA_APP_PICO)
	{
		stripe_hash = config.color_pico;
	}
	else if (ptr_app && r_config_getboolean (CFG_HIGHLIGHT_UNDELETE, TRUE, CFG_SECTION_COLORS) && ptr_app->is_undeletable)
	{
		stripe_hash = config.color_nonremovable;
	}
	else if (r_config_getboolean (CFG_HIGHLIGHT_SYSTEM, TRUE, CFG_SECTION_COLORS) && is_systemapp)
	{
		stripe_hash = config.color_system;
	}

	if (ptr_app)
		r_obj_dereference (ptr_app);

	*row_clr = row_hash ? colors_getvalue (row_hash) : 0;
	*stripe_clr = stripe_hash ? colors_getstripe (stripe_hash) : 0;
}

// A rule that can carry apps: every user rule, and the one rule a blocklist source creates
// (no apps = the source blocks for everything, apps = only for those). Anything that asks
// "which apps does a rule use" has to count both, or an app assigned only to a source looks
// unused and gets cleaned away while the source still refers to it.
BOOLEAN rulesfile_isruleappbound (
	_In_ PITEM_RULE ptr_rule
)
{
	if (ptr_rule->type == DATA_RULE_USER)
		return TRUE;

	return (ptr_rule->type == DATA_RULE_BLOCKLIST && !r_obj_isstringempty (ptr_rule->zone));
}

VOID rulesfile_freeapplication (
	_In_ ULONG app_hash
)
{
	// Membership changes belong to this function, not its callers. Remove the table
	// reference in its own short section; callers retain a separate reference to the
	// object they are deleting. The app's rules are cleaned by rulesfile_freeapplicationrules,
	// once for all apps a caller deletes in one go.
	r_queuedlock_acquireexclusive (&lock_apps);
	r_obj_removehashtableitem (g_apps_table, app_hash);
	r_queuedlock_releaseexclusive (&lock_apps);
}

VOID rulesfile_takeappfilters_locked (
	_In_ PITEM_APP ptr_app,
	_Inout_ PR_ARRAY guids
)
{
	// unchecked, so a queued build of the app (wfp_queueappfilters) adds nothing afterwards
	ptr_app->is_enabled = FALSE;

	if (!r_obj_isempty (ptr_app->guids))
	{
		r_obj_addarrayitems (guids, ptr_app->guids->items, ptr_app->guids->count);

		r_obj_cleararray (ptr_app->guids);
	}
}

VOID rulesfile_takeappfilters (
	_In_ PITEM_APP ptr_app,
	_Inout_ PR_ARRAY guids
)
{
	// A full apply writes new filter ids into the apps it found checked. Under lock_apply it
	// has either written them already, and they are taken here, or it finds the app unchecked.
	r_queuedlock_acquireexclusive (&lock_apply);

	rulesfile_takeappfilters_locked (ptr_app, guids);

	r_queuedlock_releaseexclusive (&lock_apply);
}

_Ret_maybenull_
PR_LIST rulesfile_removeappsfromrules (
	_In_ PR_ARRAY app_hashes,
	_Outptr_result_maybenull_ PR_ARRAY *switched_off_ptr
)
{
	PITEM_RULE ptr_rule;
	PR_LIST changed_rules = NULL;
	PR_ARRAY switched_off = NULL;
	ULONG app_hash;
	BOOLEAN was_enabled;
	BOOLEAN is_changed;

	*switched_off_ptr = NULL;

	if (r_obj_isempty (app_hashes))
		return NULL;

	r_queuedlock_acquireexclusive (&lock_rules);

	for (ULONG_PTR i = 0; i < r_obj_getlistsize (g_rules_list); i++)
	{
		ptr_rule = (PITEM_RULE)r_obj_getlistitem (g_rules_list, i);

		if (!ptr_rule || !rulesfile_isruleappbound (ptr_rule) || r_obj_isempty (ptr_rule->apps))
			continue;

		was_enabled = !!ptr_rule->is_enabled;
		is_changed = FALSE;

		for (ULONG_PTR j = 0; j < r_obj_getarraysize (app_hashes); j++)
		{
			if (r_obj_isempty (ptr_rule->apps))
				break;

			app_hash = *(PULONG)r_obj_getarrayitem (app_hashes, j);

			// a blocklist source is rebuilt from g_rules_config on every update and restart, so the
			// app has to leave there too (rulesfile_freeapplicationrules), otherwise it comes back
			// from its stored path. Dropping the last app switches a user rule or a source off
			// instead of letting it fall back to every program.
			if (r_obj_findhashtable (ptr_rule->apps, app_hash))
			{
				rulesfile_ruleremoveapp (ptr_rule, app_hash);

				is_changed = TRUE;
			}
		}

		if (is_changed)
		{
			if (!changed_rules)
				changed_rules = r_obj_createlist (6, &r_obj_dereference);

			r_obj_addlistitem (changed_rules, r_obj_reference (ptr_rule), NULL);
		}

		if (was_enabled && !ptr_rule->is_enabled)
		{
			if (!switched_off)
				switched_off = r_obj_createarray (sizeof (ULONG_PTR), 0x04, NULL);

			r_obj_addarrayitem (switched_off, &i, NULL);
		}
	}

	r_queuedlock_releaseexclusive (&lock_rules);

	*switched_off_ptr = switched_off;

	return changed_rules;
}

VOID rulesfile_freeapplicationrules (
	_In_ PR_ARRAY app_hashes
)
{
	PITEM_RULE ptr_rule;
	PR_LIST changed_rules;
	PR_ARRAY switched_off;
	BOOLEAN is_installed;

	changed_rules = rulesfile_removeappsfromrules (app_hashes, &switched_off);

	// the rows of the rules switched off, after the lock: the receiver looks each rule up
	// (rulesfile_getrulebyid takes lock_rules shared)
	if (switched_off)
	{
		for (ULONG_PTR i = 0; i < r_obj_getarraysize (switched_off); i++)
			events_post (WM_MODEL_RULES, MODEL_CHANGE_CHANGED, *(PULONG_PTR)r_obj_getarrayitem (switched_off, i));

		r_obj_dereference (switched_off);
	}

	if (!changed_rules)
		return;

	is_installed = wfp_isfiltersinstalled ();

	for (ULONG_PTR i = 0; i < r_obj_getlistsize (changed_rules); i++)
	{
		ptr_rule = (PITEM_RULE)r_obj_getlistitem (changed_rules, i);

		if (ptr_rule->type != DATA_RULE_USER)
		{
			rulesfile_ruleconfig_setapps (ptr_rule);
			rulesfile_ruleenable (ptr_rule, !!ptr_rule->is_enabled, TRUE);
		}

		// the purge of the app's own filters leaves the rule filters untouched: those of the
		// deleted app would keep its traffic allowed or blocked until the next full apply.
		// Rebuilt (or dropped, for a rule just switched off) on the pool, as a checkbox does.
		if (is_installed)
			wfp_queuerulefilters (ptr_rule);
	}

	r_obj_dereference (changed_rules);
}

BOOLEAN rulesfile_isanyappnotifyonconnect (
	VOID
)
{
	PITEM_APP ptr_app = NULL;
	ULONG_PTR enum_key = 0;
	BOOLEAN is_found = FALSE;

	r_queuedlock_acquireshared (&lock_apps);

	while (r_obj_enumhashtablepointer (g_apps_table, (PVOID_PTR)&ptr_app, NULL, &enum_key))
	{
		if (ptr_app->is_notifyonconnect && ptr_app->type != DATA_APP_SERVICE)
		{
			is_found = TRUE;
			break;
		}
	}

	r_queuedlock_releaseshared (&lock_apps);

	return is_found;
}

VOID rulesfile_getcount (
	_Out_ PITEM_STATUS status
)
{
	PITEM_APP ptr_app = NULL;
	PITEM_RULE ptr_rule;
	PR_HASHTABLE apps_with_rules;
	ULONG_PTR enum_key = 0;
	BOOLEAN is_used;

	RtlZeroMemory (status, sizeof (ITEM_STATUS));
	apps_with_rules = rulesfile_createappswithrules ();

	r_queuedlock_acquireshared (&lock_apps);

	while (r_obj_enumhashtablepointer (g_apps_table, (PVOID_PTR)&ptr_app, NULL, &enum_key))
	{
		is_used = (ptr_app->is_enabled || ptr_app->is_silent || ptr_app->is_logexcluded || ptr_app->is_lockdownallowed || ptr_app->is_networkhidden || ptr_app->is_notifyonconnect || ptr_app->is_undeletable || r_obj_findhashtable (apps_with_rules, ptr_app->app_hash));

		if (apptimer_isset (ptr_app))
			status->apps_timer_count += 1;

		if (ptr_app->is_networkhidden)
			status->apps_networkhidden_count += 1;

		if (!ptr_app->is_undeletable && (!rulesfile_isappexists (ptr_app) || !is_used) && !(ptr_app->type == DATA_APP_SERVICE || ptr_app->type == DATA_APP_UWP))
			status->apps_unused_count += 1;

		if (is_used)
			status->apps_count += 1;
	}

	r_queuedlock_releaseshared (&lock_apps);
	r_obj_dereference (apps_with_rules);

	r_queuedlock_acquireshared (&lock_rules);

	for (ULONG_PTR i = 0; i < r_obj_getlistsize (g_rules_list); i++)
	{
		ptr_rule = (PITEM_RULE)r_obj_getlistitem (g_rules_list, i);

		if (!ptr_rule)
			continue;

		if (ptr_rule->type == DATA_RULE_USER)
		{
			if (ptr_rule->is_enabled && !r_obj_isempty (ptr_rule->apps))
				status->rules_global_count += 1;

			if (ptr_rule->is_readonly)
			{
				status->rules_predefined_count += 1;
			}
			else
			{
				status->rules_user_count += 1;
			}

			status->rules_count += 1;
		}
	}

	r_queuedlock_releaseshared (&lock_rules);
}

_Success_ (return != 0)
COLORREF rulesfile_getrulecolor (
	_In_ ULONG_PTR rule_idx
)
{
	PITEM_RULE ptr_rule;
	COLORREF color;

	ptr_rule = rulesfile_getrulebyid (rule_idx);

	if (!ptr_rule)
		return 0;

	color = rulesfile_getrulecolor_ex (ptr_rule);

	r_obj_dereference (ptr_rule);

	return color;
}

_Success_ (return != 0)
COLORREF rulesfile_getrulecolor_ex (
	_In_ PITEM_RULE ptr_rule
)
{
	ULONG color_hash = 0;

	if (r_config_getboolean (CFG_HIGHLIGHT_INVALID, TRUE, CFG_SECTION_COLORS) && ptr_rule->is_enabled && ptr_rule->is_haveerrors)
	{
		color_hash = config.color_invalid;
	}
	else if (r_config_getboolean (CFG_HIGHLIGHT_SPECIAL, TRUE, CFG_SECTION_COLORS) && !rulesfile_isforallapps (ptr_rule))
	{
		color_hash = config.color_special;
	}

	return color_hash ? colors_getvalue (color_hash) : 0;
}

VOID rulesfile_ruleenable (
	_Inout_ PITEM_RULE ptr_rule,
	_In_ BOOLEAN is_enable,
	_In_ BOOLEAN is_createconfig
)
{
	PITEM_RULE_CONFIG ptr_config;

	ptr_rule->is_enabled = is_enable;

	if (!ptr_rule->is_readonly)
		return;

	// a blocklist rule and its source share one switch: switched off here, the source is not downloaded
	// any more either
	if (ptr_rule->type == DATA_RULE_BLOCKLIST && !r_obj_isstringempty (ptr_rule->zone))
		blocklist_setsourceenabled (&ptr_rule->zone->sr, is_enable);

	// g_rules_config stores the entries by value, so a raw entry pointer is only valid
	// while the lock is held (an insert can reallocate the table). Look up, create and
	// write in one exclusive section.
	r_queuedlock_acquireexclusive (&lock_rules_config);

	ptr_config = (PITEM_RULE_CONFIG)r_obj_findhashtable (g_rules_config, ptr_rule->rule_hash);

	if (!ptr_config && is_createconfig)
		ptr_config = rulesfile_addruleconfigtable (g_rules_config, ptr_rule->rule_hash, ptr_rule->name, is_enable);

	if (ptr_config)
		ptr_config->is_enabled = is_enable;

	r_queuedlock_releaseexclusive (&lock_rules_config);
}

// blocklist_reload rebuilds the rule of a blocklist source from g_rules_config after every download
// without reading rules.xml again, so an app assignment changed in the editor is kept only here
VOID rulesfile_ruleconfig_setapps (
	_In_ PITEM_RULE ptr_rule
)
{
	PITEM_RULE_CONFIG ptr_config;
	PR_STRING apps_string;

	apps_string = rulesfile_hasstoredapps (ptr_rule) ? rulesfile_rulesexpandapps (ptr_rule, DIVIDER_APP) : NULL;

	r_queuedlock_acquireexclusive (&lock_rules_config);

	ptr_config = (PITEM_RULE_CONFIG)r_obj_findhashtable (g_rules_config, ptr_rule->rule_hash);

	if (!ptr_config)
		ptr_config = rulesfile_addruleconfigtable (g_rules_config, ptr_rule->rule_hash, ptr_rule->name, !!ptr_rule->is_enabled);

	if (ptr_config)
	{
		r_obj_movereference ((PVOID_PTR)&ptr_config->apps, apps_string);

		apps_string = NULL;
	}

	r_queuedlock_releaseexclusive (&lock_rules_config);

	if (apps_string)
		r_obj_dereference (apps_string);
}

VOID rulesfile_ruleremoveapp (
	_In_ PITEM_RULE ptr_rule,
	_In_ ULONG app_hash
)
{
	if (!ptr_rule->apps || !r_obj_removehashtableitem (ptr_rule->apps, app_hash))
		return;

	// the caller refreshes the row of a rule switched off here (rulesfile_freeapplicationrules)
	if (ptr_rule->is_enabled && r_obj_isempty (ptr_rule->apps))
	{
		ptr_rule->is_enabled = FALSE;
		ptr_rule->is_haveerrors = FALSE;
	}
}

_Ret_maybenull_
PR_STRING rulesfile_appexpandrules (
	_In_ ULONG app_hash,
	_In_ LPCWSTR delimeter
)
{
	R_STRINGREF delimeter_sr;
	PITEM_RULE ptr_rule;
	R_STRINGBUILDER sb;
	PR_STRING string;

	r_obj_initializestringbuilder (&sb, 0);

	r_obj_initializestringref (&delimeter_sr, delimeter);

	r_queuedlock_acquireshared (&lock_rules);

	for (ULONG_PTR i = 0; i < r_obj_getlistsize (g_rules_list); i++)
	{
		ptr_rule = (PITEM_RULE)r_obj_getlistitem (g_rules_list, i);

		if (ptr_rule && ptr_rule->is_enabled && ptr_rule->type == DATA_RULE_USER && r_obj_findhashtable (ptr_rule->apps, app_hash))
		{
			r_obj_appendstringbuilder2 (&sb, &ptr_rule->name->sr);

			if (ptr_rule->is_readonly)
				r_obj_appendstringbuilder (&sb, SZ_RULE_INTERNAL_MENU);

			r_obj_appendstringbuilder2 (&sb, &delimeter_sr);
		}
	}

	r_queuedlock_releaseshared (&lock_rules);

	string = r_obj_finalstringbuilder (&sb);

	r_str_trimstring (&string->sr, &delimeter_sr, 0);

	if (!r_obj_isstringempty2 (string))
		return string;

	r_obj_deletestringbuilder (&sb);

	return NULL;
}

BOOLEAN rulesfile_hasstoredapps (
	_In_ PITEM_RULE ptr_rule
)
{
	return !r_obj_isempty (ptr_rule->apps) || !r_obj_isstringempty (ptr_rule->apps_unresolved);
}

// The marks for services and drivers do not limit a rule: its filters cover every app until apps are
// assigned. A rule whose stored apps are all missing is inert, not open for every app.
BOOLEAN rulesfile_isforallapps (
	_In_ PITEM_RULE ptr_rule
)
{
	return !rulesfile_hasstoredapps (ptr_rule);
}

// the app list of such a rule is empty although the rule is not meant for every app: it must not be
// applied as a global rule
BOOLEAN rulesfile_hasonlyunresolvedapps (
	_In_ PITEM_RULE ptr_rule
)
{
	return r_obj_isempty (ptr_rule->apps) && !r_obj_isstringempty (ptr_rule->apps_unresolved);
}

_Ret_maybenull_
PR_STRING rulesfile_rulesexpandapps (
	_In_ PITEM_RULE ptr_rule,
	_In_ LPCWSTR delimeter
)
{
	return rulesfile_rulesexpandapps_ex (ptr_rule, FALSE, delimeter, MAXULONG_PTR, NULL, NULL);
}

_Ret_maybenull_
PR_STRING rulesfile_rulesexpandapps_ex (
	_In_ PITEM_RULE ptr_rule,
	_In_ BOOLEAN is_fordisplay,
	_In_ LPCWSTR delimeter,
	_In_ ULONG_PTR max_count,
	_Out_opt_ PULONG_PTR out_count,
	_Out_opt_ PULONG_PTR out_rest
)
{
	R_STRINGREF delimeter_sr;
	R_STRINGBUILDER sb;
	PITEM_APP ptr_app;
	PR_STRING string;
	ULONG_PTR enum_key = 0;
	ULONG_PTR count = 0;
	ULONG_PTR rest = 0;
	ULONG hash_code;

	if (out_count)
		*out_count = 0;

	if (out_rest)
		*out_rest = 0;

	r_obj_initializestringbuilder (&sb, 0);

	r_obj_initializestringref (&delimeter_sr, delimeter);

	if (is_fordisplay)
	{
		if (ptr_rule->is_fordriver)
		{
			if (count < max_count)
			{
				string = r_obj_concatstrings (2, PROC_SYSTEM_NAME, delimeter);

				r_obj_appendstringbuilder2 (&sb, &string->sr);

				r_obj_dereference (string);

				count += 1;
			}
			else
			{
				rest += 1;
			}
		}

		if (ptr_rule->is_forservice)
		{
			if (count < max_count)
			{
				string = r_obj_concatstrings (2, r_obj_getstring (config.svchost_path), delimeter);

				r_obj_appendstringbuilder2 (&sb, &string->sr);

				r_obj_dereference (string);

				count += 1;
			}
			else
			{
				rest += 1;
			}
		}
	}

	while (r_obj_enumhashtable (ptr_rule->apps, NULL, &hash_code, &enum_key))
	{
		ptr_app = rulesfile_getappitem (hash_code);

		if (!ptr_app)
			continue;

		if (count >= max_count)
		{
			rest += 1;

			r_obj_dereference (ptr_app);

			continue;
		}

		string = NULL;

		if (is_fordisplay && ptr_app->type == DATA_APP_UWP && ptr_app->display_name)
			string = r_path_compact (&ptr_app->display_name->sr, 0x40);

		if (!string && is_fordisplay && ptr_app->original_path)
			string = r_path_compact (&ptr_app->original_path->sr, 0x40);

		if (!string)
			string = r_obj_referencesafe (ptr_app->original_path);

		if (string)
		{
			r_obj_appendstringbuilder2 (&sb, &string->sr);
			r_obj_appendstringbuilder2 (&sb, &delimeter_sr);

			r_obj_dereference (string);

			count += 1;
		}

		r_obj_dereference (ptr_app);
	}

	if (!is_fordisplay && !r_obj_isstringempty (ptr_rule->apps_unresolved))
	{
		r_obj_appendstringbuilder2 (&sb, &ptr_rule->apps_unresolved->sr);
		r_obj_appendstringbuilder2 (&sb, &delimeter_sr);
	}

	if (out_count)
		*out_count = count;

	if (out_rest)
		*out_rest = rest;

	string = r_obj_finalstringbuilder (&sb);

	r_str_trimstring (&string->sr, &delimeter_sr, PR_TRIM_END_ONLY);

	if (!r_obj_isstringempty2 (string))
		return string;

	r_obj_deletestringbuilder (&sb);

	return NULL;
}

_Ret_maybenull_
PR_STRING rulesfile_rulesexpandrules (
	_In_opt_ PR_STRING rule
)
{
	R_STRINGREF delimeter_sr, first_part, remaining_part;
	R_STRINGBUILDER sb;
	PR_STRING string;

	if (r_obj_isstringempty (rule))
		return NULL;

	r_obj_initializestringbuilder (&sb, 0);

	r_obj_initializestringref (&delimeter_sr, SZ_CRLF SZ_TAB);
	r_obj_initializestringref2 (&remaining_part, &rule->sr);

	while (remaining_part.length != 0)
	{
		r_str_splitatchar (&remaining_part, DIVIDER_RULE[0], &first_part, &remaining_part);

		r_obj_appendstringbuilder2 (&sb, &first_part);
		r_obj_appendstringbuilder2 (&sb, &delimeter_sr);
	}

	string = r_obj_finalstringbuilder (&sb);

	r_str_trimstring (&string->sr, &delimeter_sr, 0);

	if (!r_obj_isstringempty2 (string))
		return string;

	r_obj_deletestringbuilder (&sb);

	return NULL;
}

BOOLEAN rulesfile_isappfromsystem (
	_In_opt_ PR_STRING path,
	_In_ ULONG app_hash
)
{
	ULONG_PTR length;

	if (rulesfile_issystemhash (app_hash))
		return TRUE;

	if (path && r_str_isstartswith (&path->sr, &config.windows_dir, TRUE))
	{
		// the folder itself, not a sibling whose name starts with it (windows_dir has no
		// trailing backslash)
		length = r_str_getlength2 (&config.windows_dir);

		if (r_str_getlength2 (&path->sr) > length && path->buffer[length] == OBJ_NAME_PATH_SEPARATOR)
			return TRUE;
	}

	return FALSE;
}

BOOLEAN rulesfile_isapphavedrive (
	_In_ INT letter
)
{
	PR_ARRAY app_hashes;
	PITEM_APP ptr_app = NULL;
	PULONG app_hash;
	ULONG_PTR enum_key = 0;
	INT drive_id;
	BOOLEAN is_havedrive = FALSE;

	app_hashes = r_obj_createarray (sizeof (ULONG), 0x10, NULL);

	// snapshot candidate hashes under lock_apps, then release it before asking the rule
	// side, so lock_rules is never taken inside lock_apps
	r_queuedlock_acquireshared (&lock_apps);

	while (r_obj_enumhashtablepointer (g_apps_table, (PVOID_PTR)&ptr_app, NULL, &enum_key))
	{
		if (r_obj_isstringempty (ptr_app->original_path))
			continue;

		drive_id = (ptr_app->type == DATA_APP_REGULAR) ? r_path_getdrivenumber (&ptr_app->original_path->sr) : INT_ERROR;

		if (ptr_app->type == DATA_APP_DEVICE || (drive_id != INT_ERROR && drive_id == letter))
			r_obj_addarrayitem (app_hashes, &ptr_app->app_hash, NULL);
	}

	r_queuedlock_releaseshared (&lock_apps);

	for (ULONG_PTR i = 0; i < r_obj_getarraysize (app_hashes); i++)
	{
		app_hash = (PULONG)r_obj_getarrayitem (app_hashes, i);

		if (!app_hash)
			continue;

		is_havedrive = rulesfile_getappinfobyhash_isenabled (*app_hash);

		if (is_havedrive)
			break;

		if (rulesfile_isapphaverule (*app_hash, FALSE))
		{
			is_havedrive = TRUE;
			break;
		}
	}

	r_obj_dereference (app_hashes);

	return is_havedrive;
}

BOOLEAN rulesfile_isapphaverule (
	_In_ ULONG app_hash,
	_In_ BOOLEAN is_countdisabled
)
{
	PITEM_RULE ptr_rule;
	BOOLEAN is_haverule = FALSE;

	r_queuedlock_acquireshared (&lock_rules);

	for (ULONG_PTR i = 0; i < r_obj_getlistsize (g_rules_list); i++)
	{
		ptr_rule = (PITEM_RULE)r_obj_getlistitem (g_rules_list, i);

		if (ptr_rule && rulesfile_isruleappbound (ptr_rule) && (is_countdisabled || ptr_rule->is_enabled))
		{
			if (r_obj_findhashtable (ptr_rule->apps, app_hash))
			{
				is_haverule = TRUE;
				break;
			}
		}
	}

	r_queuedlock_releaseshared (&lock_rules);

	return is_haverule;
}

PR_HASHTABLE rulesfile_createappswithrules ()
{
	PITEM_RULE ptr_rule;
	PR_HASHTABLE apps_with_rules;
	ULONG_PTR enum_key;
	ULONG app_hash;

	apps_with_rules = r_obj_createhashtable (sizeof (SHORT), 0x10, NULL);

	// build the rule-side snapshot before callers enter lock_apps, so apps-table
	// enumerators do not take lock_rules through rulesfile_isappused()
	r_queuedlock_acquireshared (&lock_rules);

	for (ULONG_PTR i = 0; i < r_obj_getlistsize (g_rules_list); i++)
	{
		ptr_rule = (PITEM_RULE)r_obj_getlistitem (g_rules_list, i);

		if (!ptr_rule || !rulesfile_isruleappbound (ptr_rule))
			continue;

		enum_key = 0;

		while (r_obj_enumhashtable (ptr_rule->apps, NULL, &app_hash, &enum_key))
		{
			if (!r_obj_findhashtable (apps_with_rules, app_hash))
				r_obj_addhashtableitem (apps_with_rules, app_hash, NULL);
		}
	}

	r_queuedlock_releaseshared (&lock_rules);

	return apps_with_rules;
}

static BOOLEAN rulesfile_isservicekeyexists (
	_In_ PR_STRING service_name
)
{
	PR_STRING reg_key;
	HANDLE hkey;
	NTSTATUS status;

	reg_key = r_obj_concatstrings (2, L"SYSTEM\\CurrentControlSet\\Services\\", service_name->buffer);

	if (!reg_key)
		return TRUE; // cannot check, assume it exists

	status = r_reg_openkey (HKEY_LOCAL_MACHINE, reg_key->buffer, 0, KEY_READ, &hkey);

	if (NT_SUCCESS (status))
	{
		NtClose (hkey);
	}
	else if (status != STATUS_OBJECT_NAME_NOT_FOUND && status != STATUS_OBJECT_PATH_NOT_FOUND)
	{
		// only a missing key proves the service is gone; any other failure (access denied,
		// registry unavailable) says nothing about it, and the entry must not be purged
		r_log (LOG_LEVEL_WARNING, NULL, TEXT (__FUNCTION__), status, reg_key->buffer);

		status = STATUS_SUCCESS;
	}

	r_obj_dereference (reg_key);

	return NT_SUCCESS (status);
}

BOOLEAN rulesfile_isappexists (
	_In_ PITEM_APP ptr_app
)
{
	if (ptr_app->is_undeletable)
		return TRUE;

	if (ptr_app->is_enabled && ptr_app->is_haveerrors)
		return FALSE;

	switch (ptr_app->type)
	{
		case DATA_APP_REGULAR:
		{
			if (ptr_app->real_path && !r_fs_exists (&ptr_app->real_path->sr))
				return FALSE;

			return TRUE;
		}

		case DATA_APP_UWP:
		{
			// a package can be uninstalled after it was discovered, and filters for its
			// AppContainer then fail with STATUS_NOT_FOUND
			return packages_isinstalled (ptr_app);
		}

		case DATA_APP_SERVICE:
		{
			if (r_obj_isstringempty (ptr_app->original_path))
				return TRUE; // no service name recorded, assume it exists

			return rulesfile_isservicekeyexists (ptr_app->original_path);
		}

		case DATA_APP_DEVICE:
		case DATA_APP_NETWORK:
		case DATA_APP_PICO:
		{
			return TRUE;
		}

		default:
		{
			return FALSE;
		}
	}
}

BOOLEAN rulesfile_isappfound (
	_In_ ULONG app_hash
)
{
	BOOLEAN is_found;

	r_queuedlock_acquireshared (&lock_apps);
	is_found = (r_obj_findhashtable (g_apps_table, app_hash) != NULL);
	r_queuedlock_releaseshared (&lock_apps);

	return is_found;
}

BOOLEAN rulesfile_isappunused (
	_In_ PITEM_APP ptr_app,
	_In_ PR_HASHTABLE apps_with_rules
)
{
	if (ptr_app->is_undeletable)
		return FALSE;

	// an app with a pending, unanswered network alert awaits a user decision and is not
	// unused; purging it would silently close that alert
	if (ptr_app->notification)
		return FALSE;

	if (!rulesfile_isappexists (ptr_app))
		return TRUE;

	// an entry switched off by hand after an automatic rule is a decision as well; removed, it
	// would come back through the rule on its next attempt
	if (ptr_app->is_autoruleoverride || autorule_isoverridden (ptr_app, apps_with_rules))
		return FALSE;

	return !(ptr_app->is_enabled || ptr_app->is_silent || ptr_app->is_logexcluded || ptr_app->is_lockdownallowed || ptr_app->is_networkhidden || ptr_app->is_notifyonconnect || r_obj_findhashtable (apps_with_rules, ptr_app->app_hash));
}

BOOLEAN rulesfile_isappused (
	_In_ PITEM_APP ptr_app
)
{
	return (ptr_app->is_enabled || ptr_app->is_silent || ptr_app->is_logexcluded || ptr_app->is_lockdownallowed || ptr_app->is_networkhidden || ptr_app->is_notifyonconnect || ptr_app->is_undeletable || rulesfile_isapphaverule (ptr_app->app_hash, TRUE)) ? TRUE : FALSE;
}

BOOLEAN rulesfile_issystemhash (
	_In_ ULONG app_hash
)
{
	return (app_hash == config.ntoskrnl_hash || app_hash == config.svchost_hash);
}

BOOLEAN rulesfile_isrulesupportedbyos (
	_In_ PR_STRINGREF os_version
)
{
	static PR_STRING version_string = NULL;

	PR_STRING current_version, new_version;

	current_version = (PR_STRING)_InterlockedCompareExchangePointer ((volatile PVOID_PTR)&version_string, NULL, NULL);

	if (!current_version)
	{
		new_version = r_format_string (L"%d.%d", NtCurrentPeb ()->OSMajorVersion, NtCurrentPeb ()->OSMinorVersion);

		current_version = (PR_STRING)_InterlockedCompareExchangePointer ((volatile PVOID_PTR)&version_string, new_version, NULL);

		if (!current_version)
		{
			current_version = new_version;
		}
		else
		{
			r_obj_dereference (new_version);
		}
	}

	return (r_str_versioncompare (&current_version->sr, os_version) != INT_ERROR);
}

VOID rulesfile_initialize ()
{
	PR_STRING path;

	path = r_app_getdatadirectory ();

	// the callers assume the data paths are set
	if (!path)
	{
		r_log (LOG_LEVEL_ERROR, NULL, TEXT (__FUNCTION__), STATUS_OBJECT_PATH_NOT_FOUND, L"data directory not available, using the program folder");

		path = r_app_getdirectory ();
	}

	r_obj_movereference ((PVOID_PTR)&g_rulesfile_info.rules_path_lkg, r_format_string (L"%s\\" XML_RULES_FILE_LKG_FORMAT, path->buffer, r_app_getnameshort ()));
	r_obj_movereference ((PVOID_PTR)&g_rulesfile_info.rules_path, r_format_string (L"%s\\" XML_RULES_FILE_FORMAT, path->buffer, r_app_getnameshort ()));
	r_obj_movereference ((PVOID_PTR)&g_rulesfile_info.config_path_lkg, r_format_string (L"%s\\%s.ini.lkg", path->buffer, r_app_getnameshort ()));
}

static BOOLEAN rulesfile_isautoruleapp (
	_In_ PITEM_APP ptr_app,
	_In_ PR_HASHTABLE apps_with_rules
)
{
	if (!ptr_app->autorule_id || ptr_app->is_autoruleoverride)
		return FALSE;

	return !autorule_isoverridden (ptr_app, apps_with_rules);
}

// apps_with_rules (rulesfile_createappswithrules) is required while lock_apps is held; without it,
// entries of automatic rules follow the startup option like any other
BOOLEAN rulesfile_ispurgemissingapp (
	_In_ PITEM_APP ptr_app,
	_In_ BOOLEAN is_forced,
	_In_opt_ PR_HASHTABLE apps_with_rules
)
{
	if (ptr_app->is_undeletable)
		return FALSE;

	if (ptr_app->type == DATA_APP_REGULAR)
	{
		if (!is_forced && !r_config_getboolean (CFG_PURGE_MISSING_APPS_ON_STARTUP, FALSE, NULL))
		{
			if (!apps_with_rules || !rulesfile_isautoruleapp (ptr_app, apps_with_rules))
				return FALSE;
		}

		// a missing drive counts as a missing file; the rule creates the entry again on the
		// next attempt once the drive is back
		return (!r_obj_isstringempty (ptr_app->real_path) && !r_fs_exists (&ptr_app->real_path->sr));
	}

	if (ptr_app->type == DATA_APP_UWP)
	{
		if (!is_forced && !r_config_getboolean (CFG_PURGE_MISSING_UWP_ON_STARTUP, FALSE, NULL))
			return FALSE;

		return !rulesfile_isappexists (ptr_app);
	}

	if (ptr_app->type == DATA_APP_SERVICE)
	{
		if (!is_forced && !r_config_getboolean (CFG_PURGE_MISSING_SERVICES_ON_STARTUP, FALSE, NULL))
			return FALSE;

		return !rulesfile_isappexists (ptr_app);
	}

	// A service name can be classified as Pico once the service is no longer enumerated.
	// Treat a bare Pico name without a service key as a missing service.
	if (ptr_app->type == DATA_APP_PICO)
	{
		if (!is_forced && !r_config_getboolean (CFG_PURGE_MISSING_SERVICES_ON_STARTUP, FALSE, NULL))
			return FALSE;

		if (r_obj_isstringempty (ptr_app->original_path))
			return FALSE;

		if (r_str_findchar (&ptr_app->original_path->sr, OBJ_NAME_PATH_SEPARATOR, FALSE) != SIZE_MAX || r_str_findchar (&ptr_app->original_path->sr, L'/', FALSE) != SIZE_MAX)
			return FALSE;

		return !rulesfile_isservicekeyexists (ptr_app->original_path);
	}

	return FALSE;
}

VOID rulesfile_purgemissingapps (
	_In_opt_ HWND hwnd
)
{
	PITEM_APP ptr_app = NULL;
	PR_HASHTABLE apps_with_rules;
	PR_ARRAY app_hashes;
	PR_ARRAY freed_hashes;
	ULONG_PTR enum_key = 0;
	PULONG app_hash;
	BOOLEAN is_changed = FALSE;

	app_hashes = r_obj_createarray (sizeof (ULONG), 0x10, NULL);
	freed_hashes = r_obj_createarray (sizeof (ULONG), 0x10, NULL);
	apps_with_rules = rulesfile_createappswithrules ();

	r_queuedlock_acquireshared (&lock_apps);

	while (r_obj_enumhashtablepointer (g_apps_table, (PVOID_PTR)&ptr_app, NULL, &enum_key))
	{
		if (!rulesfile_ispurgemissingapp (ptr_app, FALSE, apps_with_rules))
			continue;

		r_obj_addarrayitem (app_hashes, &ptr_app->app_hash, NULL);
	}

	r_queuedlock_releaseshared (&lock_apps);

	for (ULONG_PTR i = 0; i < r_obj_getarraysize (app_hashes); i++)
	{
		app_hash = (PULONG)r_obj_getarrayitem (app_hashes, i);

		if (!app_hash)
			continue;

		ptr_app = rulesfile_getappitem (*app_hash);

		if (!ptr_app)
			continue;

		if (!rulesfile_ispurgemissingapp (ptr_app, FALSE, apps_with_rules))
		{
			r_obj_dereference (ptr_app);
			continue;
		}

		if (ptr_app->autorule_id && !ptr_app->is_autoruleoverride && !r_obj_isstringempty (ptr_app->real_path))
			r_log_v (LOG_LEVEL_INFO, NULL, L"app_autorule_purge", 0, L"entry of rule %" TEXT (PR_ULONG) L" removed, its file is gone: %s", ptr_app->autorule_id, ptr_app->real_path->buffer);

		rulesfile_freeappnotification (ptr_app);
		apptimer_reset (ptr_app);

		rulesfile_freeapplication (*app_hash);

		events_post (WM_MODEL_APPS, MODEL_CHANGE_REMOVED, *app_hash);

		r_obj_addarrayitem (freed_hashes, app_hash, NULL);

		r_obj_dereference (ptr_app);

		is_changed = TRUE;
	}

	rulesfile_freeapplicationrules (freed_hashes);

	if (is_changed)
		rulesfile_save (hwnd);

	r_obj_dereference (apps_with_rules);
	r_obj_dereference (freed_hashes);
	r_obj_dereference (app_hashes);
}

static BOOLEAN rulesfile_isunusedapp (
	_In_ PITEM_APP ptr_app,
	_In_ PR_HASHTABLE apps_with_rules
)
{
	// unused uwp apps and services are dropped on every save already (rules_xml_save_app)
	if (ptr_app->type != DATA_APP_REGULAR)
		return FALSE;

	// an entry switched off by hand after an automatic rule is a decision as well; removed, it
	// would come back through the rule on its next attempt
	if (ptr_app->is_autoruleoverride || autorule_isoverridden (ptr_app, apps_with_rules))
		return FALSE;

	return !(ptr_app->is_enabled || ptr_app->is_silent || ptr_app->is_logexcluded || ptr_app->is_lockdownallowed || ptr_app->is_networkhidden || ptr_app->is_notifyonconnect || ptr_app->is_undeletable || r_obj_findhashtable (apps_with_rules, ptr_app->app_hash));
}

VOID rulesfile_removeunusedapps (
	_In_opt_ HWND hwnd
)
{
	PITEM_APP ptr_app = NULL;
	PR_HASHTABLE apps_with_rules;
	PR_ARRAY app_hashes;
	PR_ARRAY freed_hashes;
	ULONG_PTR enum_key = 0;
	PULONG app_hash;
	BOOLEAN is_changed = FALSE;

	app_hashes = r_obj_createarray (sizeof (ULONG), 0x10, NULL);
	freed_hashes = r_obj_createarray (sizeof (ULONG), 0x10, NULL);
	apps_with_rules = rulesfile_createappswithrules ();

	r_queuedlock_acquireshared (&lock_apps);

	while (r_obj_enumhashtablepointer (g_apps_table, (PVOID_PTR)&ptr_app, NULL, &enum_key))
	{
		if (!rulesfile_isunusedapp (ptr_app, apps_with_rules))
			continue;

		r_obj_addarrayitem (app_hashes, &ptr_app->app_hash, NULL);
	}

	r_queuedlock_releaseshared (&lock_apps);

	for (ULONG_PTR i = 0; i < r_obj_getarraysize (app_hashes); i++)
	{
		app_hash = (PULONG)r_obj_getarrayitem (app_hashes, i);

		if (!app_hash)
			continue;

		ptr_app = rulesfile_getappitem (*app_hash);

		if (!ptr_app)
			continue;

		if (!rulesfile_isunusedapp (ptr_app, apps_with_rules))
		{
			r_obj_dereference (ptr_app);
			continue;
		}

		rulesfile_freeappnotification (ptr_app);
		apptimer_reset (ptr_app);

		rulesfile_freeapplication (*app_hash);

		events_post (WM_MODEL_APPS, MODEL_CHANGE_REMOVED, *app_hash);

		r_obj_addarrayitem (freed_hashes, app_hash, NULL);

		r_obj_dereference (ptr_app);

		is_changed = TRUE;
	}

	rulesfile_freeapplicationrules (freed_hashes);

	if (is_changed)
		rulesfile_save (hwnd);

	r_obj_dereference (apps_with_rules);
	r_obj_dereference (freed_hashes);
	r_obj_dereference (app_hashes);
}

NTSTATUS rulesfile_load_fromresource (
	_Out_ PDB_INFORMATION db_info,
	_In_ LPCWSTR resource_name
)
{
	R_STORAGE storage;
	NTSTATUS status;

	status = rules_xml_initialize (db_info, TRUE);

	if (NT_SUCCESS (status))
	{
		status = r_res_loadresource (r_sys_getimagebase (), RT_RCDATA, resource_name, 0, &storage);

		if (NT_SUCCESS (status))
			status = rules_xml_openfrombuffer (db_info, &storage, XML_TYPE_RULES_INTERNAL);
	}

	return status;
}

// later calls keep the value of the first, so the loaded system rules and the "System" tab agree
BOOLEAN rulesfile_isinternalrulesdisabled ()
{
	static volatile LONG s_is_disabled = -1;
	LONG value;
	LONG stored;

	value = _InterlockedCompareExchange (&s_is_disabled, -1, -1);

	if (value == -1)
	{
		value = r_config_getboolean (CFG_INTERNAL_RULES_DISABLED, FALSE, NULL) ? 1 : 0;

		// a concurrent first call may have stored its value already; keep that one
		stored = _InterlockedCompareExchange (&s_is_disabled, value, -1);

		if (stored != -1)
			value = stored;
	}

	return value == 1;
}

VOID rulesfile_load_fallback ()
{
	PITEM_APP ptr_app;

	if (!rulesfile_isappfound (config.my_hash))
	{
		ptr_app = rulesfile_addapplication (DATA_UNKNOWN, config.my_path, NULL, NULL);

		if (ptr_app)
		{
			rulesfile_setappinfo_isenabled (ptr_app, TRUE);

			r_obj_dereference (ptr_app);
		}
	}

	if (!rulesfile_isinternalrulesdisabled ())
	{
		if (!rulesfile_isappfound (config.ntoskrnl_hash) && !r_obj_isstringempty (config.system_path))
		{
			ptr_app = rulesfile_addapplication (DATA_UNKNOWN, config.system_path, NULL, NULL);

			if (ptr_app)
				r_obj_dereference (ptr_app);
		}

		if (!rulesfile_isappfound (config.svchost_hash) && !r_obj_isstringempty (config.svchost_path))
		{
			ptr_app = rulesfile_addapplication (DATA_UNKNOWN, config.svchost_path, NULL, NULL);

			if (ptr_app)
				r_obj_dereference (ptr_app);
		}
	}

	rulesfile_setappinfobyhash_isundeletable (config.ntoskrnl_hash);
	rulesfile_setappinfobyhash_isundeletable (config.svchost_hash);
	rulesfile_setappinfobyhash_isundeletable (config.my_hash);
}

// The system text of {Wrong Type} and {Data Error} does not say what happened, so the dialog
// names the format found and expected; rules_xml_decodebuffer reads it from <root> before it
// returns either status.
static VOID rulesfile_showloaderror (
	_In_ HWND hwnd,
	_In_ LPCWSTR title,
	_In_ NTSTATUS status,
	_In_ PDB_INFORMATION db_info,
	_In_ ENUM_TYPE_XML type,
	_In_opt_ LPCWSTR description
)
{
	WCHAR message[512];

	if (status == STATUS_OBJECT_TYPE_MISMATCH || status == STATUS_REVISION_MISMATCH)
	{
		r_str_printf (
			message,
			RTL_NUMBER_OF (message),
			r_locale_getstring (IDS_RULESFILE_FORMAT_MISMATCH),
			db_info->version,
			(LONG)db_info->type,
			(LONG)XML_VERSION,
			(LONG)type
		);

		messagebox_errortext (hwnd, title, status, message, description, ET_NATIVE);
	}
	else if (status == STATUS_DATA_ERROR && db_info->is_noroot)
	{
		messagebox_errortext (hwnd, title, status, r_locale_getstring (IDS_RULESFILE_NOT_BWALL), description, ET_NATIVE);
	}
	else
	{
		messagebox_error (hwnd, title, status, description, ET_NATIVE);
	}
}

// the internal rules come from the resource only. A rules_internal.xml in the data folder
// is not read, since any program able to write that folder could replace the system rules.
VOID rulesfile_load_internal (
	_In_opt_ HWND hwnd,
	_In_ LPCWSTR resource_name
)
{
	DB_INFORMATION db_info;
	NTSTATUS status;

	status = rulesfile_load_fromresource (&db_info, resource_name);

	if (NT_SUCCESS (status))
	{
		status = rules_xml_parse (&db_info, XML_TYPE_RULES_INTERNAL);

		if (!NT_SUCCESS (status))
			r_log (LOG_LEVEL_ERROR, NULL, L"rules_xml_parse", status, NULL);
	}
	else
	{
		if (hwnd)
		{
			rulesfile_showloaderror (hwnd, r_locale_getstring (IDS_RULESFILE_INTERNAL_FAILED), status, &db_info, XML_TYPE_RULES_INTERNAL, NULL);
		}
		else
		{
			r_log (LOG_LEVEL_ERROR, NULL, L"rulesfile_load_internal", status, NULL);
		}
	}

	rules_xml_destroy (&db_info);
}

static VOID rulesfile_refresh (
	_In_opt_ HWND hwnd
)
{
	r_queuedlock_acquireexclusive (&lock_apps);
	r_obj_clearhashtable (g_apps_table);
	r_queuedlock_releaseexclusive (&lock_apps);

	r_queuedlock_acquireexclusive (&lock_rules);
	r_obj_clearlist (g_rules_list);
	r_queuedlock_releaseexclusive (&lock_rules);

	r_queuedlock_acquireexclusive (&lock_rules_config);
	r_obj_clearhashtable (g_rules_config);
	r_queuedlock_releaseexclusive (&lock_rules_config);

	autorule_clear ();

	if (!hwnd)
		hwnd = app_frame_gethwnd ();

	packages_getserviceslist (hwnd);

	packages_getpackageslist (hwnd);
}

static BOOLEAN s_is_rulesfile_loaded_validly = FALSE;
static BOOLEAN s_is_rulesfile_altered = FALSE; // keep a copy of rules.xml before the next save drops what was not read
static BOOLEAN s_is_rulesfile_firstload = TRUE; // no in-memory state yet that a failed load would have to keep

static BOOLEAN rulesfile_isnotfound (
	_In_ NTSTATUS status
)
{
	return status == STATUS_OBJECT_NAME_NOT_FOUND || status == STATUS_OBJECT_PATH_NOT_FOUND;
}

// rules.xml is there but held by another program or closed to this account: the file itself may be
// fine, so it is not replaced by the older .lkg
static BOOLEAN rulesfile_islocked (
	_In_ NTSTATUS status
)
{
	return status == STATUS_SHARING_VIOLATION || status == STATUS_ACCESS_DENIED || status == STATUS_LOCK_NOT_GRANTED || status == STATUS_FILE_LOCK_CONFLICT;
}

// a missing rules.xml has nothing to keep and is no error
NTSTATUS rulesfile_keepcopy (
	_In_ NTSTATUS status,
	_In_ LPCWSTR reason
)
{
	SYSTEMTIME st;
	PR_STRING data_dir;
	PR_STRING backups_dir;
	PR_STRING broken_path;
	NTSTATUS copy_status;

	if (!r_fs_exists (&g_rulesfile_info.rules_path->sr))
		return STATUS_SUCCESS;

	data_dir = r_app_getdatadirectory ();

	if (!data_dir)
		return STATUS_OBJECT_PATH_NOT_FOUND;

	backups_dir = r_format_string (L"%s\\backup", data_dir->buffer);

	if (!r_fs_exists (&backups_dir->sr))
		r_fs_createdirectory (&backups_dir->sr);

	r_unixtime_to_localsystemtime (r_unixtime_now (), &st);

	broken_path = r_format_string (
		L"%s\\%s-rules-%04d%02d%02d-%02d%02d%02d.broken.xml",
		backups_dir->buffer,
		r_app_getnameshort (),
		st.wYear, st.wMonth, st.wDay,
		st.wHour, st.wMinute, st.wSecond
	);

	copy_status = r_fs_copyfile (&g_rulesfile_info.rules_path->sr, &broken_path->sr, FALSE);

	if (NT_SUCCESS (copy_status))
	{
		r_log_v (LOG_LEVEL_WARNING, NULL, L"rulesfile_load", status, L"%s; the file was kept as %s", reason, broken_path->buffer);
	}
	else
	{
		r_log (LOG_LEVEL_WARNING, NULL, L"rulesfile_load", status, reason);
		r_log (LOG_LEVEL_WARNING, NULL, L"r_fs_copyfile", copy_status, broken_path->buffer);
	}

	r_obj_dereference (broken_path);
	r_obj_dereference (backups_dir);

	return copy_status;
}

// The file queue skips an entry on a share until the user has decided on it
// (appinfo_isautoopenallowed). The rules file sets the flags and rules of an entry only after
// adding it, so the request goes out once more when the whole file is read.
static VOID rulesfile_loadnetworkinfo ()
{
	PITEM_APP ptr_app = NULL;
	PR_LIST apps = NULL;
	ULONG_PTR enum_key = 0;

	r_queuedlock_acquireshared (&lock_apps);

	while (r_obj_enumhashtablepointer (g_apps_table, (PVOID_PTR)&ptr_app, NULL, &enum_key))
	{
		if (ptr_app->type != DATA_APP_NETWORK && !(ptr_app->real_path && r_str_isstartswith2 (&ptr_app->real_path->sr, L"\\\\?\\UNC\\", TRUE)))
			continue;

		if (!apps)
			apps = r_obj_createlist (4, &r_obj_dereference);

		r_obj_addlistitem (apps, r_obj_reference (ptr_app), NULL);
	}

	r_queuedlock_releaseshared (&lock_apps);

	if (!apps)
		return;

	// rulesfile_isappused takes lock_rules, which must not nest inside lock_apps
	for (ULONG_PTR i = 0; i < r_obj_getlistsize (apps); i++)
	{
		ptr_app = (PITEM_APP)r_obj_getlistitem (apps, i);

		if (ptr_app && appinfo_isvalidbinary (ptr_app->real_path) && rulesfile_isappused (ptr_app))
			workitems_getfileinformation (ptr_app->real_path, ptr_app->app_hash, ptr_app->type);
	}

	r_obj_dereference (apps);
}

NTSTATUS rulesfile_load (
	_In_opt_ HWND hwnd,
	_In_opt_ PR_STRING path_custom,
	_Out_opt_ PBOOLEAN is_rebuilt_ptr
)
{
	DB_INFORMATION db_info;
	BOOLEAN is_mainfile = FALSE;
	BOOLEAN is_update = FALSE;
	NTSTATUS backup_status;
	NTSTATUS parse_status;
	NTSTATUS status;

	// every entry read below would otherwise post its own WM_MODEL_APPS; the caller fills the
	// lists from the tables once this returns (is_rebuilt_ptr)
	events_suspend ();

	status = rules_xml_initialize (&db_info, TRUE);

	if (FAILED (status))
	{
		if (hwnd)
		{
			messagebox_error (hwnd, r_locale_getstring (IDS_XML_FAILED), status, NULL, ET_WINDOWS);
		}
		else
		{
			r_log (LOG_LEVEL_ERROR, NULL, L"rules_xml_initialize", status, NULL);
		}

		goto CleanupExit;
	}

	if (path_custom && r_fs_exists (&path_custom->sr))
	{
		status = rules_xml_openfromfile (&db_info, path_custom, XML_TYPE_RULES);
	}
	else
	{
		r_queuedlock_acquireshared (&lock_rulesfile);

		status = rules_xml_openfromfile (&db_info, g_rulesfile_info.rules_path, XML_TYPE_RULES);

		s_is_rulesfile_loaded_validly = NT_SUCCESS (status);
		is_mainfile = NT_SUCCESS (status);

		// a locked rules.xml keeps its status: the session goes read-only below
		if (!NT_SUCCESS (status) && !rulesfile_islocked (status))
		{
			backup_status = rules_xml_openfromfile (&db_info, g_rulesfile_info.rules_path_lkg, XML_TYPE_RULES);

			if (NT_SUCCESS (backup_status) && !rulesfile_isnotfound (status))
				s_is_rulesfile_altered = !NT_SUCCESS (rulesfile_keepcopy (status, L"rules file not readable, loaded the last known good copy"));

			// a missing backup must not hide the reason rules.xml failed: its "not found"
			// would read as a first start, and the next save would write an empty rules file
			// over the unreadable one
			if (NT_SUCCESS (backup_status) || !rulesfile_isnotfound (backup_status) || rulesfile_isnotfound (status))
				status = backup_status;
		}

		r_queuedlock_releaseshared (&lock_rulesfile);
	}

CleanupExit:

	// only rebuild the tables (apps, rules, g_rules_config) when the rules file was loaded or does not
	// exist yet; otherwise the next save would write an empty rules file over the user's rules. The first
	// load after the start has nothing in memory to keep: there an unreadable rules file (kept read-only
	// below) still gets the internal rules and blocklists.
	is_update = NT_SUCCESS (status) ||
		(!path_custom && (rulesfile_isnotfound (status) || s_is_rulesfile_firstload));

	s_is_rulesfile_firstload = FALSE;

	if (is_update)
		rulesfile_refresh (hwnd);

	if (NT_SUCCESS (status))
	{
		// the open above checked <root> already, so this is not expected to fail; the status of
		// the load stays the one of the open
		parse_status = rules_xml_parse (&db_info, XML_TYPE_RULES);

		if (!NT_SUCCESS (parse_status))
			r_log (LOG_LEVEL_ERROR, NULL, L"rules_xml_parse", parse_status, NULL);

		if (is_mainfile)
			s_is_rulesfile_altered = db_info.is_altered || !NT_SUCCESS (parse_status);

		// a later successful load (e.g. an import) makes saving possible again
		if (!NT_SUCCESS (g_rulesfile_info.load_error))
		{
			g_rulesfile_info.is_readonly = FALSE;
			g_rulesfile_info.load_error = STATUS_SUCCESS;
		}
	}
	else
	{
		if (status != STATUS_OBJECT_NAME_NOT_FOUND && status != STATUS_OBJECT_PATH_NOT_FOUND)
		{
			// the rules file on disk could not be read: keep it as it is for this session, a
			// save would replace the user's rules with the empty tables of this start
			if (!path_custom && !g_rulesfile_info.is_readonly)
			{
				g_rulesfile_info.is_readonly = TRUE;
				g_rulesfile_info.load_error = status;

				r_log (LOG_LEVEL_WARNING, NULL, L"rulesfile_load", status, L"rules file not saved this session");
			}

			if (hwnd)
			{
				rulesfile_showloaderror (
					hwnd,
					r_locale_getstring (!NT_SUCCESS (g_rulesfile_info.load_error) ? IDS_RULESFILE_LOAD_READONLY : IDS_RULESFILE_LOAD_FAILED),
					status,
					&db_info,
					XML_TYPE_RULES,
					!NT_SUCCESS (g_rulesfile_info.load_error) ? r_locale_getstring (IDS_RULESFILE_UNCHANGED) : NULL
				);
			}
			else
			{
				r_log (LOG_LEVEL_ERROR, NULL, TEXT (__FUNCTION__), status, NULL);
			}
		}
	}

	if (is_update)
	{
		if (!rulesfile_isinternalrulesdisabled ())
			rulesfile_load_internal (hwnd, MAKEINTRESOURCE (IDR_RULES_INTERNAL));

		blocklist_load ();

		rulesfile_load_fallback ();
	}

	netevents_refreshconnectnotify ();

	rules_xml_destroy (&db_info);

	if (is_update)
		rulesfile_loadnetworkinfo ();

	events_resume ();

	if (is_rebuilt_ptr)
		*is_rebuilt_ptr = is_update;

	return status;
}

// the backups go by the timestamp in the names of their copies, not by the file time: a copy keeps the
// time of its source, so an unchanged config would look older than the rules copy next to it. The
// backup folder is shared with the other portable programs, the masks only match this program's copies.
#define APP_RULESFILE_BACKUP_SUFFIX_LENGTH 4 // ".xml" or ".ini"
#define APP_RULESFILE_BACKUP_SCAN_MAX 2048

typedef struct APP_RULESFILE_BACKUP_ITEM
{
	LONG64 unixtime;
	ULONG sequence;
	WCHAR path[MAX_PATH];
} APP_RULESFILE_BACKUP_ITEM, *PAPP_RULESFILE_BACKUP_ITEM;

typedef struct APP_RULESFILE_BACKUP_SCAN_CONTEXT
{
	PAPP_RULESFILE_BACKUP_ITEM items;
	ULONG count;
	ULONG_PTR prefix_length;
} APP_RULESFILE_BACKUP_SCAN_CONTEXT, *PAPP_RULESFILE_BACKUP_SCAN_CONTEXT;

LONG64 rulesfile_parsebackupstamp (
	_In_reads_ (APP_RULESFILE_BACKUP_STAMP_LENGTH) LPCWSTR buffer
)
{
	SYSTEMTIME st = {0};

	for (ULONG i = 0; i < APP_RULESFILE_BACKUP_STAMP_LENGTH; i++)
	{
		if (i == 8 ? buffer[i] != L'-' : (buffer[i] < L'0' || buffer[i] > L'9'))
			return 0;
	}

	st.wYear = (buffer[0] - L'0') * 1000 + (buffer[1] - L'0') * 100 + (buffer[2] - L'0') * 10 + (buffer[3] - L'0');
	st.wMonth = (buffer[4] - L'0') * 10 + (buffer[5] - L'0');
	st.wDay = (buffer[6] - L'0') * 10 + (buffer[7] - L'0');
	st.wHour = (buffer[9] - L'0') * 10 + (buffer[10] - L'0');
	st.wMinute = (buffer[11] - L'0') * 10 + (buffer[12] - L'0');
	st.wSecond = (buffer[13] - L'0') * 10 + (buffer[14] - L'0');

	return r_unixtime_from_localsystemtime (&st);
}

BOOLEAN rulesfile_isbackupdue (
	_In_ LONG64 now,
	_In_ LONG64 last
)
{
	// a stamp from the future would hold back every backup until the clock reaches it
	if (last > now)
		return TRUE;

	return (now - last >= BACKUP_INTERVAL_SECONDS);
}

static BOOLEAN NTAPI rulesfile_scanbackups_callback (
	_In_ PR_STRING path,
	_In_ ULONG attributes,
	_In_ PLARGE_INTEGER creation_time,
	_In_ PLARGE_INTEGER lastwrite_time,
	_In_opt_ PVOID context
)
{
	PAPP_RULESFILE_BACKUP_SCAN_CONTEXT ptr_context = (PAPP_RULESFILE_BACKUP_SCAN_CONTEXT)context;
	LPCWSTR name;
	ULONG_PTR name_length, base_length;
	ULONG sequence = 0;
	LONG64 unixtime;

	UNREFERENCED_PARAMETER (creation_time);
	UNREFERENCED_PARAMETER (lastwrite_time);

	if ((attributes & FILE_ATTRIBUTE_DIRECTORY) || !ptr_context || ptr_context->count >= APP_RULESFILE_BACKUP_SCAN_MAX)
		return TRUE;

	// the mask also matches other text between prefix and suffix; such a file is left alone
	name = r_path_getbasename (&path->sr);

	base_length = ptr_context->prefix_length + APP_RULESFILE_BACKUP_STAMP_LENGTH;
	name_length = r_str_getlength (name);

	if (name_length == base_length + 5 + APP_RULESFILE_BACKUP_SUFFIX_LENGTH && name[base_length] == L'-')
	{
		for (ULONG_PTR i = base_length + 1; i <= base_length + 4; i++)
		{
			if (name[i] < L'0' || name[i] > L'9')
				return TRUE;

			sequence = sequence * 10 + (name[i] - L'0');
		}

		if (!sequence)
			return TRUE;
	}
	else if (name_length != base_length + APP_RULESFILE_BACKUP_SUFFIX_LENGTH)
	{
		return TRUE;
	}

	unixtime = rulesfile_parsebackupstamp (name + ptr_context->prefix_length);

	if (!unixtime)
		return TRUE;

	ptr_context->items[ptr_context->count].unixtime = unixtime;
	ptr_context->items[ptr_context->count].sequence = sequence;

	r_str_copy (ptr_context->items[ptr_context->count].path, RTL_NUMBER_OF (ptr_context->items[ptr_context->count].path), path->buffer);

	ptr_context->count += 1;

	return TRUE;
}

static INT __cdecl rulesfile_backupitem_compare (
	const void *entry_a,
	const void *entry_b
)
{
	PAPP_RULESFILE_BACKUP_ITEM item_a = (PAPP_RULESFILE_BACKUP_ITEM)entry_a;
	PAPP_RULESFILE_BACKUP_ITEM item_b = (PAPP_RULESFILE_BACKUP_ITEM)entry_b;

	if (item_a->unixtime > item_b->unixtime)
		return -1;

	if (item_a->unixtime < item_b->unixtime)
		return 1;

	return (INT)item_b->sequence - (INT)item_a->sequence;
}

static VOID rulesfile_scanbackups (
	_In_ PR_STRINGREF dir,
	_In_ LPCWSTR name_short,
	_In_ BOOLEAN is_rulesonly,
	_Inout_ PAPP_RULESFILE_BACKUP_SCAN_CONTEXT context
)
{
	PR_STRING mask;

	// r_fs_enumfiles fails when no file matches the mask, so its result is not checked: an
	// unreadable folder counts as one without backups
	mask = r_format_string (L"%s-rules-*.xml", name_short);

	context->prefix_length = r_str_getlength (name_short) + RTL_NUMBER_OF (L"-rules-") - 1;
	r_fs_enumfiles (dir, NULL, mask->buffer, &rulesfile_scanbackups_callback, context);

	r_obj_dereference (mask);

	if (!is_rulesonly)
	{
		mask = r_format_string (L"%s-*.ini", name_short);

		context->prefix_length = r_str_getlength (name_short) + RTL_NUMBER_OF (L"-") - 1;
		r_fs_enumfiles (dir, NULL, mask->buffer, &rulesfile_scanbackups_callback, context);

		r_obj_dereference (mask);
	}

	qsort (context->items, context->count, sizeof (APP_RULESFILE_BACKUP_ITEM), &rulesfile_backupitem_compare);
}

NTSTATUS rulesfile_purgebackupsindir (
	_In_ PR_STRINGREF dir,
	_In_ LPCWSTR name_short,
	_In_ ULONG max_entries,
	_Out_ PULONG out_purged_count
)
{
	APP_RULESFILE_BACKUP_SCAN_CONTEXT context = {0};
	LONG64 counted_unixtime = 0;
	ULONG counted_sequence = 0;
	ULONG entry = 0;
	ULONG purged_count = 0;
	R_STRINGREF path_sr;
	NTSTATUS delete_status;
	NTSTATUS status = STATUS_SUCCESS;

	*out_purged_count = 0;

	if (!r_fs_exists (dir))
		return STATUS_SUCCESS;

	context.items = (PAPP_RULESFILE_BACKUP_ITEM)r_mem_allocate (APP_RULESFILE_BACKUP_SCAN_MAX * sizeof (APP_RULESFILE_BACKUP_ITEM));

	rulesfile_scanbackups (dir, name_short, FALSE, &context);

	for (ULONG i = 0; i < context.count; i++)
	{
		// the copies of one backup share the timestamp and sit next to each other after sorting
		if (i && (context.items[i].unixtime != context.items[i - 1].unixtime || context.items[i].sequence != context.items[i - 1].sequence))
			entry += 1;

		if (entry < max_entries)
			continue;

		r_obj_initializestringref (&path_sr, context.items[i].path);

		delete_status = r_fs_deletefile (&path_sr, NULL);

		if (!NT_SUCCESS (delete_status))
		{
			if (NT_SUCCESS (status))
				status = delete_status;

			continue;
		}

		if (!purged_count || context.items[i].unixtime != counted_unixtime || context.items[i].sequence != counted_sequence)
		{
			counted_unixtime = context.items[i].unixtime;
			counted_sequence = context.items[i].sequence;
			purged_count += 1;
		}
	}

	r_mem_free (context.items);

	*out_purged_count = purged_count;

	return status;
}

_Ret_maybenull_
static PR_BYTE rulesfile_readbytes (
	_In_ PR_STRING path
)
{
	PR_BYTE bytes = NULL;
	HANDLE hfile;

	if (!NT_SUCCESS (r_fs_openfile (&path->sr, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, 0, FALSE, &hfile)))
		return NULL;

	if (!NT_SUCCESS (r_fs_readbytes (hfile, &bytes)))
		bytes = NULL;

	NtClose (hfile);

	return bytes;
}

static ULONG_PTR rulesfile_findbytes (
	_In_ PR_BYTE bytes,
	_In_ ULONG_PTR from,
	_In_ ULONG_PTR to,
	_In_ LPCSTR text
)
{
	ULONG_PTR length;

	length = r_str_getbytelength (text);

	for (ULONG_PTR i = from; i + length <= to; i++)
	{
		if (RtlEqualMemory (bytes->buffer + i, text, length))
			return i;
	}

	return to;
}

static VOID rulesfile_getdocumentstamp (
	_In_ PR_BYTE bytes,
	_Out_ PULONG_PTR out_start,
	_Out_ PULONG_PTR out_end
)
{
	ULONG_PTR root;
	ULONG_PTR head_end;
	ULONG_PTR start;
	ULONG_PTR value_end;

	*out_start = 0;
	*out_end = 0;

	root = rulesfile_findbytes (bytes, 0, bytes->length, "<root");
	head_end = rulesfile_findbytes (bytes, root, bytes->length, ">");
	start = rulesfile_findbytes (bytes, root, head_end, " timestamp=\"");

	if (start == head_end)
		return;

	value_end = rulesfile_findbytes (bytes, start + RTL_NUMBER_OF (" timestamp=\"") - 1, head_end, "\"");

	if (value_end == head_end)
		return;

	*out_start = start;
	*out_end = value_end + 1;
}

static BOOLEAN rulesfile_issamerules (
	_In_ PR_STRING path,
	_In_ PR_STRING backup_path
)
{
	PR_BYTE bytes;
	PR_BYTE backup_bytes;
	ULONG_PTR start, end;
	ULONG_PTR backup_start, backup_end;
	BOOLEAN is_same = FALSE;

	bytes = rulesfile_readbytes (path);
	backup_bytes = rulesfile_readbytes (backup_path);

	if (bytes && backup_bytes)
	{
		rulesfile_getdocumentstamp (bytes, &start, &end);
		rulesfile_getdocumentstamp (backup_bytes, &backup_start, &backup_end);

		is_same = start == backup_start &&
			bytes->length - end == backup_bytes->length - backup_end &&
			RtlEqualMemory (bytes->buffer, backup_bytes->buffer, start) &&
			RtlEqualMemory (bytes->buffer + end, backup_bytes->buffer + backup_end, bytes->length - end);
	}

	if (backup_bytes)
		r_obj_dereference (backup_bytes);

	if (bytes)
		r_obj_dereference (bytes);

	return is_same;
}

_Ret_maybenull_
static PR_STRING rulesfile_getstablesettings (
	_In_ PR_STRING path,
	_In_ LPCWSTR name_short
)
{
	R_STRINGREF whitespace = PR_STRINGREF_INIT (L" \t\r");
	R_STRINGBUILDER sb;
	R_STRINGREF remaining;
	R_STRINGREF line;
	PR_STRING window_section;
	PR_STRING content;
	BOOLEAN is_window = FALSE;

	content = r_parseini_readfile (path);

	if (!content)
		return NULL;

	window_section = r_format_string (L"[%s\\%s]", name_short, CFG_SECTION_WINDOW);

	r_obj_initializestringbuilder (&sb, 256);
	r_obj_initializestringref2 (&remaining, &content->sr);

	while (remaining.length)
	{
		r_str_splitatchar (&remaining, L'\n', &line, &remaining);

		r_str_trimstring (&line, &whitespace, 0);

		if (!line.length)
			continue;

		if (line.buffer[0] == L'[')
			is_window = r_str_isequal (&line, &window_section->sr, TRUE);

		if (is_window || r_str_isstartswith2 (&line, CFG_BACKUP_TIMESTAMP L"=", TRUE) || r_str_isstartswith2 (&line, CFG_CHECK_UPDATES_LAST L"=", TRUE))
			continue;

		r_obj_appendstringbuilder2 (&sb, &line);
		r_obj_appendstringbuilder (&sb, L"\n");
	}

	r_obj_dereference (window_section);
	r_obj_dereference (content);

	return r_obj_finalstringbuilder (&sb);
}

static BOOLEAN rulesfile_issamesettings (
	_In_ PR_STRING path,
	_In_ PR_STRING backup_path,
	_In_ LPCWSTR name_short
)
{
	PR_STRING settings;
	PR_STRING backup_settings;
	BOOLEAN is_same;

	settings = rulesfile_getstablesettings (path, name_short);
	backup_settings = rulesfile_getstablesettings (backup_path, name_short);

	is_same = settings && backup_settings && r_str_isequal (&settings->sr, &backup_settings->sr, FALSE);

	if (backup_settings)
		r_obj_dereference (backup_settings);

	if (settings)
		r_obj_dereference (settings);

	return is_same;
}

BOOLEAN rulesfile_issameasnewestbackup (
	_In_ PR_STRINGREF dir,
	_In_ LPCWSTR name_short,
	_In_ PR_STRING rules_path,
	_In_opt_ PR_STRING config_path
)
{
	APP_RULESFILE_BACKUP_SCAN_CONTEXT context = {0};
	PR_STRING rules_backup;
	PR_STRING config_backup;
	LPCWSTR name;
	ULONG_PTR prefix_length;
	BOOLEAN is_same = FALSE;

	if (!r_fs_exists (dir))
		return FALSE;

	context.items = (PAPP_RULESFILE_BACKUP_ITEM)r_mem_allocate (APP_RULESFILE_BACKUP_SCAN_MAX * sizeof (APP_RULESFILE_BACKUP_ITEM));

	rulesfile_scanbackups (dir, name_short, TRUE, &context);

	if (context.count)
	{
		rules_backup = r_obj_createstring (context.items[0].path);

		is_same = rulesfile_issamerules (rules_path, rules_backup);

		if (is_same)
		{
			// "<name>-rules-<stamp>[-<sequence>].xml" goes with "<name>-<stamp>[-<sequence>].ini"
			name = r_path_getbasename (&rules_backup->sr);
			prefix_length = r_str_getlength (name_short) + RTL_NUMBER_OF (L"-rules-") - 1;

			config_backup = r_format_string (
				L"%s\\%s-%.*s.ini",
				dir->buffer,
				name_short,
				(INT)(r_str_getlength (name) - prefix_length - APP_RULESFILE_BACKUP_SUFFIX_LENGTH),
				name + prefix_length
			);

			if (config_path && r_fs_exists (&config_path->sr))
			{
				is_same = rulesfile_issamesettings (config_path, config_backup, name_short);
			}
			else
			{
				is_same = !r_fs_exists (&config_backup->sr);
			}

			r_obj_dereference (config_backup);
		}

		r_obj_dereference (rules_backup);
	}

	r_mem_free (context.items);

	return is_same;
}

static BOOLEAN s_has_backuped_this_session = FALSE;

static VOID rulesfile_formatbackupstamp (
	_In_ LONG64 timestamp,
	_Out_writes_ (APP_RULESFILE_BACKUP_STAMP_LENGTH + 1) LPWSTR buffer
)
{
	SYSTEMTIME st;

	r_unixtime_to_localsystemtime (timestamp, &st);

	r_str_printf (buffer, APP_RULESFILE_BACKUP_STAMP_LENGTH + 1, L"%04d%02d%02d-%02d%02d%02d", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
}

static LONG64 rulesfile_getbackuptimestamp ()
{
	PR_STRING value;
	LONG64 timestamp = 0;

	value = r_config_getstring (CFG_BACKUP_TIMESTAMP, NULL, NULL);

	if (value)
	{
		if (r_str_getlength2 (&value->sr) == APP_RULESFILE_BACKUP_STAMP_LENGTH)
			timestamp = rulesfile_parsebackupstamp (value->buffer);

		r_obj_dereference (value);
	}

	return timestamp;
}

// the *.lkg copies are hidden, and overwriting a hidden file fails unless the new one is hidden as
// well, so the copy goes over a plain file and is hidden again afterwards
static NTSTATUS rulesfile_copylkg (
	_In_ PR_STRINGREF source_path,
	_In_ PR_STRINGREF lkg_path
)
{
	NTSTATUS status;

	if (r_fs_exists (lkg_path))
		r_fs_setattributes (NULL, lkg_path, FILE_ATTRIBUTE_NORMAL);

	status = r_fs_copyfile (source_path, lkg_path, FALSE);

	if (NT_SUCCESS (status))
		r_fs_setattributes (NULL, lkg_path, FILE_ATTRIBUTE_HIDDEN);

	return status;
}

// the config is written to disk on every change (r_config_set*), so the copy is current; without a
// config file there is nothing to copy, and that is not an error
static NTSTATUS rulesfile_backupconfiglkg (
	_In_ PR_STRINGREF target_path
)
{
	PR_STRING config_path;

	config_path = r_app_getconfigpath ();

	if (!config_path || !r_fs_exists (&config_path->sr))
		return STATUS_SUCCESS;

	return rulesfile_copylkg (&config_path->sr, target_path);
}

NTSTATUS rulesfile_savearchive (
	_In_ PR_STRINGREF directory,
	_In_ LPCWSTR name,
	_In_ LPCWSTR stamp,
	_In_ PR_STRINGREF rules,
	_In_opt_ PR_STRINGREF config_path
)
{
	PR_STRING xml, ini;
	WCHAR suffix[6] = L"";
	NTSTATUS status = STATUS_OBJECT_NAME_COLLISION;

	for (ULONG i = 0; i <= 9999 && status == STATUS_OBJECT_NAME_COLLISION; i++)
	{
		if (i)
			r_str_printf (suffix, RTL_NUMBER_OF (suffix), L"-%04u", i);

		xml = r_format_string (L"%s\\%s-rules-%s%s.xml", directory->buffer, name, stamp, suffix);
		ini = r_format_string (L"%s\\%s-%s%s.ini", directory->buffer, name, stamp, suffix);

		if (!r_fs_exists (&ini->sr))
		{
			status = r_fs_copyfile (rules, &xml->sr, TRUE);

			if (NT_SUCCESS (status) && config_path)
			{
				status = r_fs_copyfile (config_path, &ini->sr, TRUE);
				if (!NT_SUCCESS (status))
					r_fs_deletefile (&xml->sr, NULL);
			}
		}

		r_obj_dereference (ini);
		r_obj_dereference (xml);
	}

	return status;
}

static NTSTATUS rulesfile_savehistory (
	_In_ LONG64 timestamp,
	_In_ BOOLEAN is_forced,
	_Out_ PBOOLEAN out_is_saved
)
{
	PR_STRING data_dir;
	PR_STRING backups_dir;
	PR_STRING config_path;
	WCHAR stamp[APP_RULESFILE_BACKUP_STAMP_LENGTH + 1];
	NTSTATUS status = STATUS_SUCCESS;

	*out_is_saved = FALSE;

	data_dir = r_app_getdatadirectory ();

	if (!data_dir)
		return STATUS_OBJECT_PATH_NOT_FOUND;

	backups_dir = r_format_string (L"%s\\backup", data_dir->buffer);

	config_path = r_app_getconfigpath ();

	if (config_path && !r_fs_exists (&config_path->sr))
		config_path = NULL;

	if (is_forced || !rulesfile_issameasnewestbackup (&backups_dir->sr, r_app_getnameshort (), g_rulesfile_info.rules_path, config_path))
	{
		// a folder that cannot be created shows up as failed copies below
		if (!r_fs_exists (&backups_dir->sr))
			r_fs_createdirectory (&backups_dir->sr);

		rulesfile_formatbackupstamp (timestamp, stamp);

		// the names must match the masks of rulesfile_purgebackupsindir
		status = rulesfile_savearchive (&backups_dir->sr, r_app_getnameshort (), stamp, &g_rulesfile_info.rules_path->sr, config_path ? &config_path->sr : NULL);

		if (NT_SUCCESS (status))
		{
			*out_is_saved = TRUE;
		}
		else
		{
			r_log (LOG_LEVEL_WARNING, NULL, L"rulesfile_savearchive", status, backups_dir->buffer);
		}
	}

	r_obj_dereference (backups_dir);

	return status;
}

static VOID rulesfile_finishhistory (
	_In_ LONG64 timestamp
)
{
	WCHAR stamp[APP_RULESFILE_BACKUP_STAMP_LENGTH + 1];
	PR_STRING data_dir;
	PR_STRING backups_dir;
	ULONG purged_count;
	NTSTATUS status;

	rulesfile_formatbackupstamp (timestamp, stamp);

	r_config_setstring (CFG_BACKUP_TIMESTAMP, stamp, NULL);

	data_dir = r_app_getdatadirectory ();

	if (!data_dir)
		return;

	backups_dir = r_format_string (L"%s\\backup", data_dir->buffer);

	status = rulesfile_purgebackupsindir (&backups_dir->sr, r_app_getnameshort (), BACKUP_MAX_ENTRIES, &purged_count);

	if (!NT_SUCCESS (status))
		r_log (LOG_LEVEL_WARNING, NULL, L"rulesfile_purgebackupsindir", status, backups_dir->buffer);

	r_obj_dereference (backups_dir);
}

VOID rulesfile_backupatstart ()
{
	LONG64 timestamp;
	BOOLEAN is_saved;

	if (!r_config_getboolean (CFG_BACKUP_ENABLED, FALSE, NULL) || !s_is_rulesfile_loaded_validly)
		return;

	timestamp = r_unixtime_now ();

	r_queuedlock_acquireshared (&lock_rulesfile);

	rulesfile_savehistory (timestamp, FALSE, &is_saved);

	r_queuedlock_releaseshared (&lock_rulesfile);

	if (is_saved)
		rulesfile_finishhistory (timestamp);
}

static HANDLE rulesfile_openreadonly (
	_In_ PR_STRING path,
	_Out_ BY_HANDLE_FILE_INFORMATION* info
)
{
	HANDLE file;
	NTSTATUS status;

	status = r_fs_openfile (&path->sr, FILE_READ_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, FILE_OPEN_REPARSE_POINT, FALSE, &file);

	if (!NT_SUCCESS (status))
		return NULL;

	if (GetFileInformationByHandle (file, info) && (info->dwFileAttributes & FILE_ATTRIBUTE_READONLY) &&
		!(info->dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) && (info->nFileIndexLow || info->nFileIndexHigh))
	{
		return file;
	}

	NtClose (file);

	return NULL;
}

static __declspec(thread) BOOLEAN s_is_interactive_save = FALSE;
static __declspec(thread) BOOLEAN s_is_confirming_readonly = FALSE;

static NTSTATUS rulesfile_saveinternal (
	_In_opt_ HWND hwnd,
	_In_ BOOLEAN is_history_forced,
	_Out_opt_ PBOOLEAN is_saved
)
{
	DB_INFORMATION db_info;
	LONG64 timestamp;
	BOOLEAN is_lkg_required;
	BOOLEAN is_configlkg_required;
	BOOLEAN is_write_failed;
	BY_HANDLE_FILE_INFORMATION original;
	const BY_HANDLE_FILE_INFORMATION* approved = NULL;
	BOOLEAN is_history_due;
	BOOLEAN is_history_saved = FALSE;
	NTSTATUS backup_status;
	NTSTATUS status;

	if (is_saved)
		*is_saved = FALSE;

	if (hwnd)
	{
		if (s_is_interactive_save)
			return STATUS_DEVICE_BUSY;

		s_is_interactive_save = TRUE;
	}

Retry:
	if (g_rulesfile_info.is_readonly)
	{
		status = STATUS_SUCCESS;

		goto CleanupExit;
	}

	status = rules_xml_initialize (&db_info, FALSE);

	if (FAILED (status))
	{
		if (hwnd)
		{
			messagebox_error (hwnd, r_locale_getstring (IDS_XML_FAILED), status, NULL, ET_WINDOWS);
		}
		else
		{
			r_log (LOG_LEVEL_ERROR, NULL, L"rules_xml_initialize", status, NULL);
		}

		goto CleanupExit;
	}

	timestamp = r_unixtime_now ();

	is_lkg_required = !r_fs_exists (&g_rulesfile_info.rules_path_lkg->sr) ||
		(!s_has_backuped_this_session && s_is_rulesfile_loaded_validly);

	is_configlkg_required = is_lkg_required || !r_fs_exists (&g_rulesfile_info.config_path_lkg->sr);

	is_history_due = !is_history_forced &&
		r_config_getboolean (CFG_BACKUP_ENABLED, FALSE, NULL) &&
		rulesfile_isbackupdue (timestamp, rulesfile_getbackuptimestamp ());

	r_queuedlock_acquireexclusive (&lock_rulesfile);

	status = s_is_rulesfile_altered ? rulesfile_keepcopy (STATUS_SUCCESS, L"rules file read only in part") : STATUS_SUCCESS;

	if (NT_SUCCESS (status))
	{
		s_is_rulesfile_altered = FALSE;

		status = rules_xml_savetofile (&db_info, g_rulesfile_info.rules_path, XML_TYPE_RULES, timestamp, approved);
	}

	is_write_failed = !NT_SUCCESS (status);

	if (is_saved)
		*is_saved = !is_write_failed;

	// keep the backup copies under the same lock as the write above: they open rules.xml for reading
	// right after it was written, and a concurrent save reopening it for writing would fail with
	// STATUS_SHARING_VIOLATION
	if (NT_SUCCESS (status))
	{
		if (is_lkg_required)
		{
			backup_status = rulesfile_copylkg (&g_rulesfile_info.rules_path->sr, &g_rulesfile_info.rules_path_lkg->sr);

			if (!NT_SUCCESS (backup_status))
				r_log (LOG_LEVEL_WARNING, NULL, L"rulesfile_copylkg", backup_status, g_rulesfile_info.rules_path_lkg->buffer);
		}

		if (is_configlkg_required)
		{
			backup_status = rulesfile_backupconfiglkg (&g_rulesfile_info.config_path_lkg->sr);

			if (!NT_SUCCESS (backup_status))
				r_log (LOG_LEVEL_WARNING, NULL, L"rulesfile_backupconfiglkg", backup_status, g_rulesfile_info.config_path_lkg->buffer);
		}

		if (is_history_forced || is_history_due)
			status = rulesfile_savehistory (timestamp, is_history_forced, &is_history_saved);
	}

	r_queuedlock_releaseexclusive (&lock_rulesfile);

	rules_xml_destroy (&db_info);

	if (!NT_SUCCESS (status))
	{
		if (!hwnd)
		{
			r_log (LOG_LEVEL_ERROR, NULL, L"rules_xml_savetofile", status, g_rulesfile_info.rules_path->buffer);
		}
		else if (!is_write_failed)
		{
			PR_STRING data_dir = r_app_getdatadirectory ();
			PR_STRING backups_dir = data_dir ? r_format_string (L"%s\\backup", data_dir->buffer) : NULL;

			messagebox_error (hwnd, r_locale_getstring (IDS_TITLE_BACKUP), status, r_obj_getstring (backups_dir), ET_NATIVE);

			SAFE_DELETE_REFERENCE (backups_dir);
		}
		else if (rulesfile_islocked (status) || status == STATUS_CANNOT_DELETE)
		{
			PR_STRING path = g_rulesfile_info.rules_path;
			HANDLE file = approved ? NULL : rulesfile_openreadonly (path, &original);

			if (file)
			{
				BOOLEAN confirmed;

				s_is_confirming_readonly = TRUE;
				confirmed = messagebox_confirm (hwnd, r_locale_getstring (IDS_RULESFILE_REMOVE_READONLY), path->buffer, NULL, TRUE);
				s_is_confirming_readonly = FALSE;

				NtClose (file);

				if (confirmed && path == g_rulesfile_info.rules_path)
				{
					approved = &original;
					goto Retry;
				}
			}
			else if (messagebox_retryerror (hwnd, r_locale_getstring (IDS_RULESFILE_SAVE_FAILED), status, path->buffer))
			{
				approved = NULL;
				goto Retry;
			}
		}
		else
		{
			messagebox_error (hwnd, r_locale_getstring (IDS_RULESFILE_SAVE_FAILED), status, g_rulesfile_info.rules_path->buffer, ET_NATIVE);
		}
	}

	if (NT_SUCCESS (status))
	{
		if (is_lkg_required)
			s_has_backuped_this_session = TRUE;

		if (is_history_saved)
			rulesfile_finishhistory (timestamp);
	}

CleanupExit:
	if (hwnd)
		s_is_interactive_save = FALSE;

	return status;
}

NTSTATUS rulesfile_save (
	_In_opt_ HWND hwnd
)
{
	return rulesfile_saveinternal (hwnd, FALSE, NULL);
}

// debounced: wherever the file on disk has to be current at once (exit, export), call
// rulesfile_save_flush
static PTP_TIMER s_rulesfile_save_timer = NULL;

static R_QUEUED_LOCK lock_savetimer = PR_QUEUED_LOCK_INIT;
static BOOLEAN s_is_savetimerclosed = FALSE; // under lock_savetimer

VOID NTAPI rulesfile_save_timercallback (
	_Inout_ PTP_CALLBACK_INSTANCE instance,
	_Inout_opt_ PVOID context,
	_Inout_ PTP_TIMER timer
)
{
	UNREFERENCED_PARAMETER (instance);
	UNREFERENCED_PARAMETER (context);
	UNREFERENCED_PARAMETER (timer);

	rulesfile_save (NULL);
}

VOID rulesfile_save_queue (
	_In_opt_ HWND hwnd
)
{
	PTP_TIMER timer = NULL;
	BOOLEAN is_closed;

	r_queuedlock_acquireexclusive (&lock_savetimer);

	is_closed = s_is_savetimerclosed;

	if (!is_closed)
	{
		timer = r_threadpooltimer_ensure (&s_rulesfile_save_timer, &rulesfile_save_timercallback, NULL);

		if (timer)
			r_threadpooltimer_arm (timer, -((LONGLONG)RULESFILE_SAVE_DEBOUNCE_MSEC * 10000)); // relative, 100ns units
	}

	r_queuedlock_releaseexclusive (&lock_savetimer);

	if (!timer && !is_closed)
		rulesfile_save (hwnd);
}

static VOID rulesfile_cancelsavetimer ()
{
	PTP_TIMER timer;

	timer = s_rulesfile_save_timer;

	if (timer)
	{
		r_threadpooltimer_cancel (timer);

		// a callback that is already running must finish before the flush saves,
		// otherwise the debounced save can overwrite the flushed state afterwards
		TpWaitForTimer (timer, TRUE);
	}
}

NTSTATUS rulesfile_save_flush (
	_In_opt_ HWND hwnd
)
{
	if (hwnd && s_is_interactive_save)
		return STATUS_DEVICE_BUSY;

	rulesfile_cancelsavetimer ();

	return rulesfile_save (hwnd);
}

VOID rulesfile_saveonsessionend (
	_In_ HWND hwnd
)
{
	if (!s_is_confirming_readonly)
		rulesfile_save_flush (s_is_interactive_save ? NULL : hwnd);
}

BOOLEAN rulesfile_saveonexit (
	_In_ HWND hwnd
)
{
	BOOLEAN is_saved;
	NTSTATUS status;

	if (s_is_interactive_save)
		return FALSE;

	rulesfile_cancelsavetimer ();

	status = rulesfile_saveinternal (hwnd, FALSE, &is_saved);

	if (NT_SUCCESS (status) || is_saved)
		return TRUE;

	if (!messagebox_confirm (hwnd, r_locale_getstring (IDS_RULESFILE_DISCARD_EXIT), NULL, NULL, TRUE))
		return FALSE;

	g_rulesfile_info.is_readonly = TRUE;

	return TRUE;
}

NTSTATUS rulesfile_backupnow (
	_In_opt_ HWND hwnd
)
{
	if (s_is_interactive_save)
		return STATUS_DEVICE_BUSY;

	rulesfile_cancelsavetimer ();

	return rulesfile_saveinternal (hwnd, TRUE, NULL);
}

VOID rulesfile_destroysavetimer ()
{
	r_queuedlock_acquireexclusive (&lock_savetimer);
	s_is_savetimerclosed = TRUE;
	r_queuedlock_releaseexclusive (&lock_savetimer);

	r_threadpooltimer_destroy (&s_rulesfile_save_timer);
}

VOID NTAPI rulesfile_dereferenceapp (
	_In_ PVOID entry
)
{
	PITEM_APP ptr_item = (PITEM_APP)entry;

	// a one-shot threadpool timer stays allocated after it fired (it is reused when the
	// entry gets a new timer), so the destructor has to release it
	if (ptr_item->htimer)
		apptimer_release (ptr_item);

	if (ptr_item->display_name)
		r_obj_dereference (ptr_item->display_name);

	if (ptr_item->original_path)
		r_obj_dereference (ptr_item->original_path);

	if (ptr_item->notification)
		r_obj_dereference (ptr_item->notification);

	if (ptr_item->short_name)
		r_obj_dereference (ptr_item->short_name);

	if (ptr_item->real_path)
		r_obj_dereference (ptr_item->real_path);

	if (ptr_item->comment)
		r_obj_dereference (ptr_item->comment);

	if (ptr_item->hash)
		r_obj_dereference (ptr_item->hash);

	if (ptr_item->bytes)
		r_obj_dereference (ptr_item->bytes);

	if (ptr_item->guids)
		r_obj_dereference (ptr_item->guids);
}

VOID NTAPI rulesfile_dereferenceappinfo (
	_In_ PVOID entry
)
{
	PITEM_APP_INFO ptr_item = (PITEM_APP_INFO)entry;

	if (ptr_item->signature_info)
		r_obj_dereference (ptr_item->signature_info);

	if (ptr_item->version_info)
		r_obj_dereference (ptr_item->version_info);

	if (ptr_item->path)
		r_obj_dereference (ptr_item->path);
}

VOID NTAPI rulesfile_dereferenceruleconfig (
	_In_ PVOID entry
)
{
	PITEM_RULE_CONFIG ptr_item = (PITEM_RULE_CONFIG)entry;

	if (ptr_item->name)
		r_obj_dereference (ptr_item->name);

	if (ptr_item->apps)
		r_obj_dereference (ptr_item->apps);
}

VOID NTAPI rulesfile_dereferencelog (
	_In_ PVOID entry
)
{
	PITEM_LOG ptr_item = (PITEM_LOG)entry;

	if (ptr_item->remote_host_str)
		r_obj_dereference (ptr_item->remote_host_str);

	if (ptr_item->local_host_str)
		r_obj_dereference (ptr_item->local_host_str);

	if (ptr_item->remote_addr_str)
		r_obj_dereference (ptr_item->remote_addr_str);

	if (ptr_item->local_addr_str)
		r_obj_dereference (ptr_item->local_addr_str);

	if (ptr_item->protocol_str)
		r_obj_dereference (ptr_item->protocol_str);

	if (ptr_item->filter_name)
		r_obj_dereference (ptr_item->filter_name);

	if (ptr_item->layer_name)
		r_obj_dereference (ptr_item->layer_name);

	if (ptr_item->username)
		r_obj_dereference (ptr_item->username);

	if (ptr_item->path)
		r_obj_dereference (ptr_item->path);
}

VOID NTAPI rulesfile_dereferencenetwork (
	_In_ PVOID entry
)
{
	PITEM_NETWORK ptr_item = (PITEM_NETWORK)entry;

	if (ptr_item->remote_host_str)
		r_obj_dereference (ptr_item->remote_host_str);

	if (ptr_item->local_host_str)
		r_obj_dereference (ptr_item->local_host_str);

	if (ptr_item->remote_addr_str)
		r_obj_dereference (ptr_item->remote_addr_str);

	if (ptr_item->local_addr_str)
		r_obj_dereference (ptr_item->local_addr_str);

	if (ptr_item->protocol_str)
		r_obj_dereference (ptr_item->protocol_str);

	if (ptr_item->path)
		r_obj_dereference (ptr_item->path);
}

VOID NTAPI rulesfile_dereferenceautorule (
	_In_ PVOID entry
)
{
	PITEM_AUTORULE ptr_item = (PITEM_AUTORULE)entry;

	if (ptr_item->name)
		r_obj_dereference (ptr_item->name);

	if (ptr_item->comment)
		r_obj_dereference (ptr_item->comment);

	if (ptr_item->path_pattern)
		r_obj_dereference (ptr_item->path_pattern);

	if (ptr_item->path_pattern_exp)
		r_obj_dereference (ptr_item->path_pattern_exp);

	if (ptr_item->hash_entries)
		r_obj_dereference (ptr_item->hash_entries);

	autorule_deletepublisher (&ptr_item->publisher);
}

VOID NTAPI rulesfile_dereferencerule (
	_In_ PVOID entry
)
{
	PITEM_RULE ptr_item = (PITEM_RULE)entry;

	if (ptr_item->protocol_str)
		r_obj_dereference (ptr_item->protocol_str);

	if (ptr_item->rule_remote)
		r_obj_dereference (ptr_item->rule_remote);

	if (ptr_item->rule_local)
		r_obj_dereference (ptr_item->rule_local);

	if (ptr_item->zone)
		r_obj_dereference (ptr_item->zone);

	if (ptr_item->comment)
		r_obj_dereference (ptr_item->comment);

	if (ptr_item->guids)
		r_obj_dereference (ptr_item->guids);

	if (ptr_item->apps)
		r_obj_dereference (ptr_item->apps);

	if (ptr_item->apps_unresolved)
		r_obj_dereference (ptr_item->apps_unresolved);

	if (ptr_item->name)
		r_obj_dereference (ptr_item->name);
}

BOOLEAN rulesfile_setruletoapp (
	_Inout_ PITEM_RULE ptr_rule,
	_In_ PITEM_APP ptr_app,
	_In_ BOOLEAN is_enable
)
{
	if ((ptr_rule->is_fordriver || ptr_rule->is_forservice) && rulesfile_issystemhash (ptr_app->app_hash))
		return FALSE;

	if (is_enable == (r_obj_findhashtable (ptr_rule->apps, ptr_app->app_hash) != NULL))
		return FALSE;

	if (is_enable)
	{
		r_obj_addhashtableitem (ptr_rule->apps, ptr_app->app_hash, NULL);

		rulesfile_ruleenable (ptr_rule, TRUE, TRUE);
	}
	else
	{
		r_obj_removehashtableitem (ptr_rule->apps, ptr_app->app_hash);

		if (r_obj_isempty (ptr_rule->apps))
			rulesfile_ruleenable (ptr_rule, FALSE, TRUE);
	}

	// the rule of a blocklist source is built again from g_rules_config after every download
	// (blocklist_reload), so the entry there has to know the new apps as well
	if (ptr_rule->type == DATA_RULE_BLOCKLIST && rulesfile_isruleappbound (ptr_rule))
		rulesfile_ruleconfig_setapps (ptr_rule);

	return TRUE;
}
