// Copyright (c) 2027 Bolle - https://github.com/Bolle1987

#include "lib/routine.h"
#include "core/filemonitor.h"
#include "res/resource.h"
#include "app/app_frame.h"
#include "core/appinfo.h"
#include "core/autorule.h"
#include "core/config_keys.h"
#include "core/filtersoff.h"
#include "core/model.h"
#include "core/rulesfile.h"
#include "core/state.h"
#include "ui/session.h"

// Wait alertably for the requested interval or the stop event so directory-watch completion
// routines can run on this thread.
VOID filemonitor_wait (
	_In_ ULONG milliseconds
)
{
	if (g_monitor_stop_event)
	{
		WaitForSingleObjectEx (g_monitor_stop_event, milliseconds, TRUE);

		return;
	}

	SleepEx (milliseconds, TRUE);
}

BOOLEAN filemonitor_isstopping ()
{
	return !!_InterlockedCompareExchange (&g_monitor_is_stopping, 0, 0);
}

VOID filemonitor_enable ()
{
	NTSTATUS status;

	if (r_config_getboolean (CFG_ENABLE_APP_MONITOR, FALSE, NULL) && !filtersoff_isappmonitorpaused ())
	{
		// a thread that was asked to stop but has not finished its pass yet is taken back into
		// service rather than being started a second time
		if (config.hmonitor_thread)
		{
			if (filemonitor_takeback (&g_monitor_is_stopping))
			{
				if (r_sys_waitforsingleobject (config.hmonitor_thread, 0) != STATUS_WAIT_0)
				{
					if (g_monitor_stop_event)
						NtResetEvent (g_monitor_stop_event, NULL);

					return;
				}
			}
			else
			{
				status = r_sys_waitforsingleobject (config.hmonitor_thread, MONITOR_STOP_TIMEOUT_MSEC);

				if (status != STATUS_WAIT_0)
				{
					r_log (LOG_LEVEL_WARNING, NULL, TEXT (__FUNCTION__), status, L"file monitor did not stop in time and is not started again");

					return;
				}
			}

			NtClose (config.hmonitor_thread);

			config.hmonitor_thread = NULL;
		}

		if (!g_monitor_stop_event)
		{
			status = NtCreateEvent (&g_monitor_stop_event, EVENT_ALL_ACCESS, NULL, NotificationEvent, FALSE);

			if (!NT_SUCCESS (status))
			{
				r_log (LOG_LEVEL_WARNING, NULL, L"NtCreateEvent", status, NULL);

				g_monitor_stop_event = NULL;
			}
		}
		else
		{
			NtResetEvent (g_monitor_stop_event, NULL);
		}

		_InterlockedExchange (&g_monitor_is_stopping, MONITOR_STATE_RUNNING);

		if (NT_SUCCESS (r_sys_createthread (&config.hmonitor_thread, NtCurrentProcess (), &filemonitor_thread, NULL, NULL, L"FileMonitor")))
			NtResumeThread (config.hmonitor_thread, NULL);
	}
	else
	{
		filemonitor_stop ();
	}
}

// safe to call when the thread does not run
VOID filemonitor_stop ()
{
	NTSTATUS status;

	if (!config.hmonitor_thread)
		return;

	// ask the thread to leave instead of terminating it, a thread killed while it holds
	// lock_apps would leave the app table locked for good. The thread polls the stop flag
	// and is woken from its sleep through g_monitor_stop_event; on the way out it cancels and
	// closes its directory watches itself.
	_InterlockedCompareExchange (&g_monitor_is_stopping, MONITOR_STATE_STOPPING, MONITOR_STATE_RUNNING);

	if (g_monitor_stop_event)
		NtSetEvent (g_monitor_stop_event, NULL);

	status = r_sys_waitforsingleobject (config.hmonitor_thread, MONITOR_STOP_TIMEOUT_MSEC);

	if (status == STATUS_WAIT_0)
	{
		NtClose (config.hmonitor_thread);

		config.hmonitor_thread = NULL;
	}
	else
	{
		// Keep the handle after a timeout so a later enable can reuse or reap the thread.
		r_log (LOG_LEVEL_INFO, NULL, TEXT (__FUNCTION__), status, L"file monitor did not stop in time, it exits on its own");
	}
}

// everything below runs on the FileMonitor thread only (the completion routines are APCs queued to
// this thread and run inside its alertable wait), so the lists need no lock

typedef struct MONITOR_CONTEXT
{
	PR_LIST files; // PMONITOR_FILE
	PR_LIST directories; // PMONITOR_DIRECTORY
} MONITOR_CONTEXT, *PMONITOR_CONTEXT;

typedef struct MONITOR_DIRECTORY
{
	OVERLAPPED overlapped; // first member: the completion routine only gets this pointer back

	PMONITOR_CONTEXT context;
	PR_STRING path;
	HANDLE hdir;

	ULONG64 next_open_tick; // earliest retry after the folder could not be opened

	BOOLEAN is_watchable; // Local fixed drive or RAM disk. Other paths are polled.
	BOOLEAN is_pending; // a ReadDirectoryChangesW request is outstanding
	BOOLEAN is_closing;
	BOOLEAN is_keep;
	BOOLEAN is_opened_before;
	BOOLEAN is_logged;

	ULONG buffer[MONITOR_BUFFER_SIZE / sizeof (ULONG)]; // FILE_NOTIFY_INFORMATION needs DWORD alignment
} MONITOR_DIRECTORY, *PMONITOR_DIRECTORY;

typedef struct MONITOR_FILE
{
	PITEM_APP ptr_app; // referenced
	PR_STRING path; // referenced
	R_STRINGREF name; // file name part of "path"
	PMONITOR_DIRECTORY directory; // NULL: polled only

	ULONG64 first_change_tick; // first change of the current burst of writes, 0 = none
	ULONG64 due_tick; // hash once this has passed, 0 = nothing to do

	ULONG retry_count;

	BOOLEAN is_unreadablelogged;
	BOOLEAN is_keep;
} MONITOR_FILE, *PMONITOR_FILE;

static VOID filemonitor_markfile (
	_Inout_ PMONITOR_FILE file,
	_In_ ULONG64 current_tick
)
{
	ULONG64 due_tick;

	if (!file->first_change_tick)
		file->first_change_tick = current_tick;

	due_tick = current_tick + MONITOR_SETTLE_MSEC;

	if (due_tick > file->first_change_tick + MONITOR_SETTLE_MAX_MSEC)
		due_tick = file->first_change_tick + MONITOR_SETTLE_MAX_MSEC;

	file->due_tick = due_tick;
}

static VOID filemonitor_markdirectory (
	_In_ PMONITOR_DIRECTORY directory,
	_In_ ULONG64 current_tick
)
{
	PMONITOR_FILE file;

	for (ULONG_PTR i = 0; i < r_obj_getlistsize (directory->context->files); i++)
	{
		file = (PMONITOR_FILE)r_obj_getlistitem (directory->context->files, i);

		if (file && file->directory == directory)
			filemonitor_markfile (file, current_tick);
	}
}

static VOID CALLBACK filemonitor_oncompletion (
	_In_ DWORD error_code,
	_In_ DWORD bytes_count,
	_In_ LPOVERLAPPED overlapped
);

static BOOLEAN filemonitor_readdirectory (
	_Inout_ PMONITOR_DIRECTORY directory
)
{
	RtlZeroMemory (&directory->overlapped, sizeof (OVERLAPPED));

	// a file name change covers updaters that write a new file and rename it over the
	// old one, size and last write cover the ones that rewrite it in place
	if (!ReadDirectoryChangesW (directory->hdir, directory->buffer, sizeof (directory->buffer), FALSE, FILE_NOTIFY_CHANGE_FILE_NAME | FILE_NOTIFY_CHANGE_SIZE | FILE_NOTIFY_CHANGE_LAST_WRITE, NULL, &directory->overlapped, &filemonitor_oncompletion))
		return FALSE;

	directory->is_pending = TRUE;

	return TRUE;
}

static VOID filemonitor_closehandle (
	_Inout_ PMONITOR_DIRECTORY directory
)
{
	if (!directory->hdir)
		return;

	if (directory->is_pending)
	{
		CancelIoEx (directory->hdir, &directory->overlapped);

		// the cancelled request still queues its completion routine to this thread, and it
		// refers to the buffer and OVERLAPPED of this very entry, so wait for it before the
		// entry can go away
		for (ULONG i = 0; directory->is_pending && i < 50; i++)
			SleepEx (100, TRUE);
	}

	CloseHandle (directory->hdir);

	directory->hdir = NULL;
}

static VOID CALLBACK filemonitor_oncompletion (
	_In_ DWORD error_code,
	_In_ DWORD bytes_count,
	_In_ LPOVERLAPPED overlapped
)
{
	PFILE_NOTIFY_INFORMATION notify_info;
	PMONITOR_DIRECTORY directory;
	PMONITOR_FILE file;
	R_STRINGREF name;
	ULONG64 current_tick;
	ULONG offset;

	directory = CONTAINING_RECORD (overlapped, MONITOR_DIRECTORY, overlapped);

	directory->is_pending = FALSE;

	if (directory->is_closing || error_code == ERROR_OPERATION_ABORTED)
		return;

	current_tick = r_sys_gettickcount64 ();

	if (error_code != ERROR_SUCCESS || !bytes_count)
	{
		// ERROR_NOTIFY_ENUM_DIR or an empty result: more changes than the buffer held, so
		// check all of this folder's apps
		filemonitor_markdirectory (directory, current_tick);

		if (error_code != ERROR_SUCCESS && error_code != ERROR_NOTIFY_ENUM_DIR)
		{
			// the folder itself went away or became unreadable: drop the watch, the next
			// sync tries to open it again and its apps are polled until then
			filemonitor_closehandle (directory);

			directory->next_open_tick = current_tick;

			return;
		}
	}
	else
	{
		offset = 0;

		do
		{
			notify_info = (PFILE_NOTIFY_INFORMATION)PTR_ADD_OFFSET (directory->buffer, offset);

			if (offset + FIELD_OFFSET (FILE_NOTIFY_INFORMATION, FileName) + notify_info->FileNameLength > bytes_count)
				break;

			r_obj_initializestringref_ex (&name, notify_info->FileName, notify_info->FileNameLength);

			// a write through the 8.3 name reports that name, so one of those counts for every
			// file of the folder
			if (filemonitor_isshortname (&name))
			{
				filemonitor_markdirectory (directory, current_tick);
			}
			else
			{
				for (ULONG_PTR i = 0; i < r_obj_getlistsize (directory->context->files); i++)
				{
					file = (PMONITOR_FILE)r_obj_getlistitem (directory->context->files, i);

					if (file && file->directory == directory && r_str_isequal (&file->name, &name, TRUE))
						filemonitor_markfile (file, current_tick);
				}
			}

			offset += notify_info->NextEntryOffset;
		}
		while (notify_info->NextEntryOffset && offset < bytes_count);
	}

	if (!filemonitor_readdirectory (directory))
	{
		filemonitor_markdirectory (directory, current_tick);

		filemonitor_closehandle (directory);

		directory->next_open_tick = current_tick;
	}
}

static BOOLEAN filemonitor_iswatchable (
	_In_ PR_STRING path
)
{
	WCHAR root[4];
	LPCWSTR buffer;
	ULONG_PTR length;
	UINT drive_type;

	buffer = path->buffer;
	length = r_str_getlength2 (&path->sr);

	if (r_path_getnametype (&path->sr) == RtlPathTypeUncAbsolute)
		return FALSE;

	// "\\?\C:\...", while "\\?\UNC\server\share\..." fails the drive letter check below
	if (length >= 4 && buffer[0] == L'\\' && buffer[1] == L'\\' && buffer[2] == L'?' && buffer[3] == L'\\')
	{
		buffer += 4;
		length -= 4;
	}

	if (length < 2 || buffer[1] != L':')
		return FALSE;

	root[0] = buffer[0];
	root[1] = L':';
	root[2] = L'\\';
	root[3] = UNICODE_NULL;

	drive_type = GetDriveTypeW (root);

	return (drive_type == DRIVE_FIXED || drive_type == DRIVE_RAMDISK);
}

// FALSE only when neither the id nor the name can be read
static BOOLEAN filemonitor_getidentity (
	_In_ HANDLE hdir,
	_Out_ PFILE_ID_INFO id_info,
	_Out_ PBOOLEAN is_id,
	_Out_writes_ (name_length) LPWSTR name,
	_In_ ULONG name_length,
	_Out_ PBOOLEAN is_name
)
{
	ULONG length;

	*is_id = !!GetFileInformationByHandleEx (hdir, FileIdInfo, id_info, sizeof (FILE_ID_INFO));

	length = GetFinalPathNameByHandleW (hdir, name, name_length, FILE_NAME_NORMALIZED | VOLUME_NAME_NT);

	*is_name = (length != 0 && length < name_length);

	return *is_id || *is_name;
}

// the handle follows the folder when it is renamed, and a folder created again under the old name
// differs in both id and name. When one of them matches or cannot be read, it counts as the same
// folder.
static BOOLEAN filemonitor_isatpath (
	_In_ PMONITOR_DIRECTORY directory
)
{
	FILE_ID_INFO watched_id = {0};
	FILE_ID_INFO current_id = {0};
	WCHAR watched_name[0x400];
	WCHAR current_name[0x400];
	HANDLE hdir;
	BOOLEAN is_watched_id, is_watched_name;
	BOOLEAN is_current_id, is_current_name;
	BOOLEAN is_same;

	if (!filemonitor_getidentity (directory->hdir, &watched_id, &is_watched_id, watched_name, RTL_NUMBER_OF (watched_name), &is_watched_name))
		return TRUE;

	hdir = CreateFileW (directory->path->buffer, FILE_READ_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, NULL);

	if (hdir == INVALID_HANDLE_VALUE)
		return (GetLastError () != ERROR_FILE_NOT_FOUND && GetLastError () != ERROR_PATH_NOT_FOUND);

	filemonitor_getidentity (hdir, &current_id, &is_current_id, current_name, RTL_NUMBER_OF (current_name), &is_current_name);

	CloseHandle (hdir);

	is_same = !is_watched_id || !is_current_id || (watched_id.VolumeSerialNumber == current_id.VolumeSerialNumber && RtlEqualMemory (&watched_id.FileId, &current_id.FileId, sizeof (FILE_ID_128)));

	if (!is_same)
		is_same = !is_watched_name || !is_current_name || (_wcsicmp (watched_name, current_name) == 0);

	return is_same;
}

static VOID filemonitor_opendirectory (
	_Inout_ PMONITOR_DIRECTORY directory,
	_In_ ULONG64 current_tick
)
{
	HANDLE hdir;
	ULONG error_code;

	if (directory->hdir || !directory->is_watchable || current_tick < directory->next_open_tick)
		return;

	hdir = CreateFileW (directory->path->buffer, FILE_LIST_DIRECTORY, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OVERLAPPED, NULL);

	if (hdir == INVALID_HANDLE_VALUE)
	{
		error_code = GetLastError ();

		// its apps are polled meanwhile; a folder that is created again later is picked up
		directory->next_open_tick = current_tick + MONITOR_REOPEN_MSEC;

		if (!directory->is_logged)
		{
			r_log (LOG_LEVEL_INFO, NULL, TEXT (__FUNCTION__), error_code, directory->path->buffer);

			directory->is_logged = TRUE;
		}

		return;
	}

	directory->hdir = hdir;

	if (!filemonitor_readdirectory (directory))
	{
		error_code = GetLastError ();

		CloseHandle (hdir);

		directory->hdir = NULL;
		directory->next_open_tick = current_tick + MONITOR_REOPEN_MSEC;

		if (!directory->is_logged)
		{
			r_log (LOG_LEVEL_INFO, NULL, L"ReadDirectoryChangesW", error_code, directory->path->buffer);

			directory->is_logged = TRUE;
		}

		return;
	}

	// changes made while the folder had no watch were missed, so check its apps once
	if (directory->is_opened_before)
		filemonitor_markdirectory (directory, current_tick);

	directory->is_opened_before = TRUE;
	directory->is_logged = FALSE;
}

// Returns FALSE if the entry had to be left allocated (its cancelled request never came back).
static BOOLEAN filemonitor_freedirectory (
	_In_ PMONITOR_DIRECTORY directory
)
{
	directory->is_closing = TRUE;

	filemonitor_closehandle (directory);

	if (directory->is_pending)
	{
		// the completion routine may still run later and touches this entry, so it is
		// deliberately leaked instead of freed
		r_log (LOG_LEVEL_INFO, NULL, TEXT (__FUNCTION__), STATUS_TIMEOUT, directory->path->buffer);

		return FALSE;
	}

	r_obj_dereference (directory->path);

	r_mem_free (directory);

	return TRUE;
}

static PMONITOR_DIRECTORY filemonitor_getdirectory (
	_In_ PMONITOR_CONTEXT context,
	_In_ PR_STRING file_path
)
{
	PMONITOR_DIRECTORY directory;
	PR_STRING path;

	path = filemonitor_getparentpath (&file_path->sr);

	if (!path)
		return NULL;

	for (ULONG_PTR i = 0; i < r_obj_getlistsize (context->directories); i++)
	{
		directory = (PMONITOR_DIRECTORY)r_obj_getlistitem (context->directories, i);

		if (directory && r_str_isequal (&directory->path->sr, &path->sr, TRUE))
		{
			r_obj_dereference (path);

			return directory;
		}
	}

	directory = (PMONITOR_DIRECTORY)r_mem_allocate (sizeof (MONITOR_DIRECTORY));

	directory->context = context;
	directory->path = path;
	directory->is_watchable = filemonitor_iswatchable (path);

	r_obj_addlistitem (context->directories, directory, NULL);

	return directory;
}

static VOID filemonitor_freefile (
	_In_ PMONITOR_FILE file
)
{
	r_obj_dereference (file->ptr_app);
	r_obj_dereference (file->path);

	r_mem_free (file);
}

static VOID filemonitor_sync (
	_In_ PMONITOR_CONTEXT context,
	_In_ BOOLEAN is_initial
)
{
	PMONITOR_DIRECTORY directory;
	PMONITOR_FILE file;
	PITEM_APP ptr_app = NULL;
	PR_LIST apps;
	PR_LIST paths;
	PR_STRING path;
	ULONG_PTR enum_key = 0;
	ULONG64 current_tick;
	BOOLEAN is_found;

	current_tick = r_sys_gettickcount64 ();

	// referenced snapshot under the shared lock, everything else outside of it
	apps = r_obj_createlist (0x20, &r_obj_dereference);
	paths = r_obj_createlist (0x20, &r_obj_dereference);

	r_queuedlock_acquireshared (&lock_apps);

	while (r_obj_enumhashtablepointer (g_apps_table, (PVOID_PTR)&ptr_app, NULL, &enum_key))
	{
		if (!ptr_app->hash || !appinfo_isvalidbinary (ptr_app->real_path))
			continue;

		r_obj_addlistitem (apps, r_obj_reference (ptr_app), NULL);
		r_obj_addlistitem (paths, r_obj_reference (ptr_app->real_path), NULL);
	}

	r_queuedlock_releaseshared (&lock_apps);

	for (ULONG_PTR i = 0; i < r_obj_getlistsize (context->files); i++)
	{
		file = (PMONITOR_FILE)r_obj_getlistitem (context->files, i);

		if (file)
			file->is_keep = FALSE;
	}

	for (ULONG_PTR i = 0; i < r_obj_getlistsize (apps); i++)
	{
		ptr_app = (PITEM_APP)r_obj_getlistitem (apps, i);
		path = (PR_STRING)r_obj_getlistitem (paths, i);

		if (!ptr_app || !path)
			continue;

		// rulesfile_isappused() consults lock_rules. Do it after the apps-table snapshot
		// lock has been released so the two container locks are never inverted.
		if (!rulesfile_isappused (ptr_app))
			continue;

		is_found = FALSE;

		for (ULONG_PTR j = 0; j < r_obj_getlistsize (context->files); j++)
		{
			file = (PMONITOR_FILE)r_obj_getlistitem (context->files, j);

			if (file && file->ptr_app == ptr_app && r_str_isequal (&file->path->sr, &path->sr, TRUE))
			{
				file->is_keep = TRUE;
				is_found = TRUE;

				break;
			}
		}

		if (is_found)
			continue;

		file = (PMONITOR_FILE)r_mem_allocate (sizeof (MONITOR_FILE));

		file->ptr_app = r_obj_reference (ptr_app);
		file->path = r_obj_reference (path);
		file->directory = filemonitor_getdirectory (context, path);
		file->is_keep = TRUE;

		r_obj_initializestringref (&file->name, r_path_getbasename (&file->path->sr));

		// the first sync checks every file once, so changes made while the monitor was not
		// running are caught right away
		if (is_initial)
			file->due_tick = current_tick;

		r_obj_addlistitem (context->files, file, NULL);
	}

	r_obj_dereference (paths);
	r_obj_dereference (apps);

	// no alertable wait in between, so no completion routine sees the list half updated
	for (ULONG_PTR i = r_obj_getlistsize (context->files); i > 0; i--)
	{
		file = (PMONITOR_FILE)r_obj_getlistitem (context->files, i - 1);

		if (!file || file->is_keep)
			continue;

		r_obj_removelistitem (context->files, i - 1);

		filemonitor_freefile (file);
	}

	for (ULONG_PTR i = 0; i < r_obj_getlistsize (context->directories); i++)
	{
		directory = (PMONITOR_DIRECTORY)r_obj_getlistitem (context->directories, i);

		if (directory)
			directory->is_keep = FALSE;
	}

	for (ULONG_PTR i = 0; i < r_obj_getlistsize (context->files); i++)
	{
		file = (PMONITOR_FILE)r_obj_getlistitem (context->files, i);

		if (file && file->directory)
			file->directory->is_keep = TRUE;
	}

	for (ULONG_PTR i = r_obj_getlistsize (context->directories); i > 0; i--)
	{
		directory = (PMONITOR_DIRECTORY)r_obj_getlistitem (context->directories, i - 1);

		if (!directory || directory->is_keep)
			continue;

		r_obj_removelistitem (context->directories, i - 1);

		filemonitor_freedirectory (directory);
	}

	for (ULONG_PTR i = 0; i < r_obj_getlistsize (context->directories); i++)
	{
		directory = (PMONITOR_DIRECTORY)r_obj_getlistitem (context->directories, i);

		if (!directory)
			continue;

		// a watched folder renamed and created again under its name: the watch follows the old
		// folder, so it is opened again on the new one, which checks its apps once
		if (directory->hdir && !filemonitor_isatpath (directory))
		{
			filemonitor_closehandle (directory);

			// a cancelled request that has not come back still owns the buffer
			directory->next_open_tick = directory->is_pending ? current_tick + MONITOR_REOPEN_MSEC : current_tick;
		}

		filemonitor_opendirectory (directory, current_tick);
	}
}

// for an entry an automatic rule allowed, only when filemonitor_reevaluate found no allow rule for
// the new content
static VOID filemonitor_onfilechanged (
	_In_ PITEM_APP ptr_app,
	_In_ PR_STRING path,
	_In_ PR_STRING old_hash,
	_In_ PR_STRING new_hash,
	_In_ BOOLEAN is_enabled
)
{
	WCHAR title[0x100];
	PR_STRING display_name;
	PR_STRING string;
	LPCWSTR action;
	HWND hwnd;
	ULONG icon_id;
	BOOLEAN is_revoke;
	BOOLEAN is_revoked;

	is_revoke = r_config_getboolean (CFG_APP_MONITOR_REVOKE_ON_CHANGE, TRUE, NULL);
	is_revoked = (is_revoke && is_enabled);

	if (is_revoke)
	{
		if (is_revoked)
			_InterlockedExchange (&ptr_app->is_filechanged, 1);

		rulesfile_setappinfo_disable (ptr_app);
	}

	// the new hash (and the revoked access) have to survive a restart, otherwise the
	// first check after the next start reports the same change again
	rulesfile_save_queue (NULL);

	if (is_revoked)
	{
		action = L"access revoked";
	}
	else if (is_enabled)
	{
		action = L"access kept (only report)";
	}
	else
	{
		action = L"app was not allowed";
	}

	string = r_format_string (L"%s has changed, %s (old SHA-256 %s, new SHA-256 %s)", path->buffer, action, old_hash->buffer, new_hash->buffer);

	r_log (LOG_LEVEL_WARNING, NULL, TEXT (__FUNCTION__), 0, string ? string->buffer : path->buffer);

	if (string)
		r_obj_dereference (string);

	if (!is_enabled)
		return;

	hwnd = app_frame_gethwnd ();

	if (!hwnd)
		return;

	icon_id = NIIF_WARNING;

	if (!r_config_getboolean (CFG_NOTIFICATIONS_SOUND, TRUE, NULL))
		icon_id |= NIIF_NOSOUND;

	display_name = appinfo_getdisplayname (ptr_app);

	r_str_printf (title, RTL_NUMBER_OF (title), L"%s - %s", r_app_getname (), r_obj_getstringordefault (display_name, L"<noname>"));

	r_tray_popup (hwnd, &GUID_TrayIcon, icon_id, title, r_locale_getstring (is_revoked ? IDS_NOTIFY_FILECHANGED_REVOKED : IDS_NOTIFY_FILECHANGED));

	if (display_name)
		r_obj_dereference (display_name);
}

// TRUE when an allow rule still takes the new content; the entry then keeps its access and the hash
// that rule accepted. Runs without a lock, the signature or hash check can take a while.
static BOOLEAN filemonitor_reevaluate (
	_In_ PITEM_APP ptr_app,
	_In_ PR_STRING path,
	_In_ PR_STRING new_hash
)
{
	AUTORULE_MATCH match;
	PR_STRING hash;
	ULONG rule_id;

	rule_id = (ULONG)_InterlockedCompareExchange ((volatile LONG *)&ptr_app->autorule_id, 0, 0);

	// an entry changed by hand since is a manual one, it gets the revoke like any other
	if (!rule_id || autorule_isoverridden (ptr_app, NULL))
		return FALSE;

	if (!autorule_evaluate (ptr_app, &match) || match.rule->is_block)
	{
		r_log_v (LOG_LEVEL_INFO, NULL, L"app_autorule_monitor", 0, L"changed file not taken by an allow rule any more (was rule %" TEXT (PR_ULONG) L"): %s", rule_id, path->buffer);

		autorule_deletematch (&match);

		return FALSE;
	}

	// the hash the rule checked, which is the newer one should the file have changed again
	hash = match.file_hash ? match.file_hash : new_hash;

	r_queuedlock_acquireexclusive (&lock_apps);

	r_obj_movereference ((PVOID_PTR)&ptr_app->hash, r_obj_reference (hash));

	_InterlockedExchange ((volatile LONG *)&ptr_app->autorule_id, (LONG)match.rule->rule_id);

	r_queuedlock_releaseexclusive (&lock_apps);

	r_log_v (LOG_LEVEL_INFO, NULL, L"app_autorule_monitor", 0, L"changed file still allowed by rule %" TEXT (PR_ULONG) L" [%s], new SHA-256 %s: %s", match.rule->rule_id, match.rule->name->buffer, hash->buffer, path->buffer);

	autorule_deletematch (&match);

	rulesfile_save_queue (NULL);

	return TRUE;
}

static VOID filemonitor_checkfile (
	_Inout_ PMONITOR_FILE file,
	_In_ ULONG64 current_tick
)
{
	PITEM_APP ptr_app;
	PR_STRING old_hash = NULL;
	PR_STRING string;
	BOOLEAN is_changed;
	BOOLEAN is_enabled;
	NTSTATUS status;

	ptr_app = file->ptr_app;

	status = r_crypt_getfilehash (BCRYPT_SHA256_ALGORITHM, &file->path->sr, NULL, &string);

	if (!NT_SUCCESS (status))
	{
		// still locked by the updater, or not yet renamed into place: try again a little
		// later, and after MONITOR_RETRY_MAX attempts once more after the poll interval, since a
		// watched folder may report no further change (a removed app is dropped by the sync)
		file->first_change_tick = 0;

		if (++file->retry_count < MONITOR_RETRY_MAX)
		{
			file->due_tick = current_tick + MONITOR_SETTLE_MSEC;
		}
		else
		{
			file->due_tick = current_tick + r_calc_minutes2milliseconds (MONITOR_INTERVAL_MINUTES);
			file->retry_count = 0;

			if (!file->is_unreadablelogged && status != STATUS_OBJECT_NAME_NOT_FOUND && status != STATUS_OBJECT_PATH_NOT_FOUND)
			{
				r_log (LOG_LEVEL_WARNING, NULL, TEXT (__FUNCTION__), status, file->path->buffer);

				file->is_unreadablelogged = TRUE;
			}
		}

		return;
	}

	file->first_change_tick = 0;
	file->due_tick = 0;
	file->retry_count = 0;
	file->is_unreadablelogged = FALSE;

	r_queuedlock_acquireexclusive (&lock_apps);

	is_changed = (ptr_app->hash && !r_str_isequal (&ptr_app->hash->sr, &string->sr, TRUE));
	is_enabled = !!ptr_app->is_enabled;

	if (is_changed)
	{
		old_hash = ptr_app->hash; // takes over the entry's reference

		ptr_app->hash = r_obj_reference (string);
	}

	r_queuedlock_releaseexclusive (&lock_apps);

	if (is_changed)
	{
		if (!is_enabled || !filemonitor_reevaluate (ptr_app, file->path, string))
			filemonitor_onfilechanged (ptr_app, file->path, old_hash, string, is_enabled);

		r_obj_dereference (old_hash);
	}

	r_obj_dereference (string);
}

NTSTATUS NTAPI filemonitor_thread (
	_In_opt_ PVOID context
)
{
	MONITOR_CONTEXT monitor_context = {0};
	PMONITOR_DIRECTORY directory;
	PMONITOR_FILE file;
	ULONG64 current_tick;
	ULONG64 next_sync_tick;
	ULONG64 next_poll_tick;
	ULONG64 next_poll_watched_tick;
	ULONG64 wake_tick;
	BOOLEAN is_watched_due;
	BOOLEAN is_initial = TRUE;

	UNREFERENCED_PARAMETER (context);

	monitor_context.files = r_obj_createlist (0x20, NULL);
	monitor_context.directories = r_obj_createlist (0x10, NULL);

	current_tick = r_sys_gettickcount64 ();

	next_sync_tick = current_tick;

	// the first sync already checks every file, so polling starts one interval later
	next_poll_tick = current_tick + r_calc_minutes2milliseconds (MONITOR_INTERVAL_MINUTES);
	next_poll_watched_tick = current_tick + r_calc_minutes2milliseconds (MONITOR_INTERVAL_WATCHED_MINUTES);

	while (!filemonitor_leave (&g_monitor_is_stopping))
	{
		current_tick = r_sys_gettickcount64 ();

		if (current_tick >= next_sync_tick)
		{
			filemonitor_sync (&monitor_context, is_initial);

			is_initial = FALSE;
			next_sync_tick = current_tick + MONITOR_SYNC_MSEC;
		}

		// Periodic polling also covers writes through hard links outside watched folders. A locked session
		// puts this pass off until it is unlocked. Event-driven and previously scheduled checks still run.
		if (current_tick >= next_poll_tick && !session_islocked ())
		{
			is_watched_due = (current_tick >= next_poll_watched_tick);

			for (ULONG_PTR i = 0; i < r_obj_getlistsize (monitor_context.files); i++)
			{
				file = (PMONITOR_FILE)r_obj_getlistitem (monitor_context.files, i);

				if (file && !file->due_tick && (is_watched_due || !file->directory || !file->directory->hdir))
					file->due_tick = current_tick;
			}

			next_poll_tick = current_tick + r_calc_minutes2milliseconds (MONITOR_INTERVAL_MINUTES);

			if (is_watched_due)
				next_poll_watched_tick = current_tick + r_calc_minutes2milliseconds (MONITOR_INTERVAL_WATCHED_MINUTES);
		}

		wake_tick = (next_poll_tick > current_tick) ? min (next_sync_tick, next_poll_tick) : next_sync_tick;

		for (ULONG_PTR i = 0; i < r_obj_getlistsize (monitor_context.files); i++)
		{
			if (filemonitor_isstopping ())
				break;

			file = (PMONITOR_FILE)r_obj_getlistitem (monitor_context.files, i);

			if (!file || !file->due_tick)
				continue;

			if (file->due_tick <= current_tick)
				filemonitor_checkfile (file, current_tick);

			if (file->due_tick && file->due_tick < wake_tick)
				wake_tick = file->due_tick;
		}

		current_tick = r_sys_gettickcount64 ();

		// completion routines of the watches run in here and may bring a check forward,
		// the loop then simply comes round again
		filemonitor_wait ((wake_tick > current_tick) ? (ULONG)min (wake_tick - current_tick, MONITOR_SYNC_MSEC) : 0);
	}

	// close every watch before the thread ends, their completion routines run on this
	// thread and refer to the entries
	for (ULONG_PTR i = 0; i < r_obj_getlistsize (monitor_context.directories); i++)
	{
		directory = (PMONITOR_DIRECTORY)r_obj_getlistitem (monitor_context.directories, i);

		if (directory)
			directory->is_closing = TRUE;
	}

	for (ULONG_PTR i = 0; i < r_obj_getlistsize (monitor_context.directories); i++)
	{
		directory = (PMONITOR_DIRECTORY)r_obj_getlistitem (monitor_context.directories, i);

		if (directory)
			filemonitor_freedirectory (directory);
	}

	for (ULONG_PTR i = 0; i < r_obj_getlistsize (monitor_context.files); i++)
	{
		file = (PMONITOR_FILE)r_obj_getlistitem (monitor_context.files, i);

		if (file)
			filemonitor_freefile (file);
	}

	r_obj_dereference (monitor_context.directories);
	r_obj_dereference (monitor_context.files);

	return STATUS_SUCCESS;
}
