// Copyright (c) 2027 Bolle - https://github.com/Bolle1987
// simplewall: Copyright (c) 2016-2026 Henry++

#include "lib/routine.h"
#include "core/logfile.h"
#include "res/resource.h"
#include "app/messages.h"
#include "core/appinfo.h"
#include "core/config_keys.h"
#include "core/events.h"
#include "core/model.h"
#include "core/netaddr.h"
#include "core/rules_xml.h"
#include "core/rulesfile.h"
#include "core/state.h"

// Path of the file behind config.hlogfile, set and cleared together with the handle under
// lock_logfile. A reload of the ini can change LogPath while the file stays open, so rotating
// and clearing go by this path instead of the configured one.
static PR_STRING s_log_path = NULL;

// After a failed rollover the full file is written on and the next attempt waits, protected by lock_logfile.
#define LOGFILE_ROTATE_RETRY_MSEC 60000

static ULONG64 s_log_rotate_time = 0;

static NTSTATUS logfile_openpath (
	_In_ PR_STRING log_path,
	_Out_ PHANDLE out_handle
)
{
	return r_safepath_openfile (log_path, FILE_OPEN_IF, GENERIC_READ | GENERIC_WRITE, 0, out_handle);
}

VOID logfile_init (
	_In_ BOOLEAN is_install
)
{
	HANDLE current_handle, new_handle;
	PR_STRING log_path, open_path;
	NTSTATUS status;

	// Close and replace under lock_logfile: logfile_write keeps the same lock for the whole
	// duration of a write, so the handle cannot be closed (and its slot reused by an
	// unrelated file) while one of the log workers is still writing into it.
	r_queuedlock_acquireexclusive (&lock_logfile);

	current_handle = _InterlockedCompareExchangePointer ((volatile PVOID_PTR)&config.hlogfile, NULL, config.hlogfile);

	if (current_handle)
		NtClose (current_handle);

	open_path = s_log_path;
	s_log_path = NULL;
	s_log_rotate_time = 0;

	r_queuedlock_releaseexclusive (&lock_logfile);

	if (open_path)
		r_obj_dereference (open_path);

	// "Clear log" also depends on whether the file is open (logfile_hascontent)
	if (!is_install || !r_config_getboolean (CFG_LOG_ENABLED, FALSE, NULL))
	{
		logfile_postfilestate ();

		return;
	}

	log_path = logfile_getpath ();

	if (!log_path)
	{
		logfile_postfilestate ();

		return;
	}

	// only the actual writer creates the directory; logfile_getpath is also used for plain
	// path display and must stay free of side effects
	status = logfile_openpath (log_path, &new_handle);

	if (NT_SUCCESS (status))
	{
		logfile_initfile (new_handle);

		r_queuedlock_acquireexclusive (&lock_logfile);

		current_handle = _InterlockedCompareExchangePointer ((volatile PVOID_PTR)&config.hlogfile, new_handle, NULL);

		if (!current_handle)
			r_obj_movereference ((PVOID_PTR)&s_log_path, r_obj_reference (log_path));

		r_queuedlock_releaseexclusive (&lock_logfile);

		if (current_handle)
			NtClose (new_handle);
	}
	else
	{
		r_log (LOG_LEVEL_ERROR, &GUID_TrayIcon, L"logfile_openpath", status, log_path->buffer);
	}

	r_obj_dereference (log_path);

	logfile_postfilestate ();
}

NTSTATUS logfile_initfile (
	_In_ HANDLE hfile
)
{
	BYTE bom[] = {0xFF, 0xFE};
	LONG64 file_size;
	NTSTATUS status;

	status = r_fs_getsize2 (NULL, hfile, &file_size);

	// A failed size query also yields zero, which would make an existing log look empty.
	if (!NT_SUCCESS (status))
	{
		r_log (LOG_LEVEL_WARNING, &GUID_TrayIcon, L"r_fs_getsize", status, NULL);
		return status;
	}

	if (file_size == 0)
	{
		status = r_fs_writefile (hfile, bom, sizeof (bom));

		if (NT_SUCCESS (status))
			status = r_fs_writefile (hfile, SZ_LOG_TITLE, (ULONG)(r_str_getlength (SZ_LOG_TITLE) * sizeof (WCHAR)));

		if (!NT_SUCCESS (status))
			r_log (LOG_LEVEL_WARNING, &GUID_TrayIcon, L"r_fs_writefile", status, NULL);
	}
	else
	{
		r_fs_setpos (hfile, file_size);
	}

	return status;
}

ULONG logfile_gethash (
	_In_ PITEM_LOG ptr_log
)
{
	// 0x200 leaves room for two full-length ipv6 strings plus every numeric field; a truncated
	// key would let two different connections share one hash
	WCHAR buffer[0x200];

	// The fixed suffix distinguishes composed log keys from plain application strings before hashing.
	// is_allow and filter_id are part of the key because an allowed and a blocked attempt of
	// the same connection are two different events and must not deduplicate each other.
	r_str_printf (
		buffer,
		RTL_NUMBER_OF (buffer),
		L"%" TEXT (PRIu8) L"_%" TEXT (PR_ULONG) L"_%" TEXT (PRIu8) L"_%" TEXT (PRIu8) L"_%" TEXT (PRIu16) L"_%" TEXT (PRIu16) L"_%s_%s_%" TEXT (PRIu8) L"_%" TEXT (PR_ULONG64) L"_*#JFS$_(@$)@($+&+_@_LF",
		ptr_log->af,
		ptr_log->app_hash,
		ptr_log->protocol,
		ptr_log->direction,
		ptr_log->remote_port,
		ptr_log->local_port,
		r_obj_getstring (ptr_log->remote_addr_str),
		r_obj_getstring (ptr_log->local_addr_str),
		(BYTE)(!!ptr_log->is_allow),
		ptr_log->filter_id
	);

	return r_str_gethash (buffer, TRUE);
}

_Ret_maybenull_
PR_STRING logfile_getpath ()
{
	PR_STRING data_dir;
	PR_STRING log_dir;
	PR_STRING default_path;
	PR_STRING result;

	// path computation only: also called just to display the path, regardless of IsLogEnabled, so it
	// must not create the directory; logfile_init does that before opening the file
	data_dir = r_app_getdatadirectory ();

	if (!data_dir)
		return r_config_getstringexpand (CFG_LOG_PATH, NULL, NULL);

	log_dir = r_format_string (L"%s\\logs", data_dir->buffer);

	default_path = r_format_string (L"%s\\%s.csv", log_dir->buffer, r_app_getnameshort ());

	r_obj_dereference (log_dir);

	result = r_config_getstringexpand (CFG_LOG_PATH, default_path->buffer, NULL);

	r_obj_dereference (default_path);

	return result;
}

_Ret_maybenull_
PR_STRING logfile_getviewer ()
{
	R_STRINGREF sr;
	PR_STRING path;

	path = r_config_getstringexpand (CFG_LOG_VIEWER, LOG_VIEWER_DEFAULT, NULL);

	if (!path || !r_fs_exists (&path->sr))
	{
		if (path)
			r_obj_dereference (path);

		r_obj_initializestringref (&sr, LOG_VIEWER_DEFAULT);

		r_str_environmentexpandstring (NULL, &sr, &path);
	}

	return path;
}

BOOLEAN logfile_islimitreached (
	_In_ HANDLE hfile
)
{
	LONG64 file_size, limit;
	NTSTATUS status;

	limit = r_config_getlong64 (CFG_LOG_SIZE_LIMIT_KB, LOG_SIZE_LIMIT_DEFAULT, NULL);

	if (!limit)
		return FALSE;

	status = r_fs_getsize2 (NULL, hfile, &file_size);

	// when the size is unknown, do not clear the log on a guess
	if (!NT_SUCCESS (status))
		return FALSE;

	return (file_size >= (r_calc_kilobytes2bytes64 (limit)));
}

NTSTATUS logfile_clear (
	_In_opt_ HANDLE hfile
)
{
	PR_STRING log_path;
	NTSTATUS status;

	// When the caller still holds an open handle, truncating through that handle is the whole
	// job. Deleting the path on top of it would only unlink a file that stays open (and is kept
	// alive) behind our back, so the next write would land in a file nobody can see any more.
	if (hfile)
	{
		status = r_fs_clearfile (hfile);

		return NT_SUCCESS (status) ? logfile_initfile (hfile) : status;
	}

	log_path = logfile_getpath ();

	if (!log_path)
		return STATUS_SUCCESS;

	status = r_fs_exists (&log_path->sr) ? r_safepath_deletefile (log_path) : STATUS_SUCCESS;

	r_obj_dereference (log_path);

	return status;
}

// called with lock_logfile held; returns the new handle, or NULL when nothing was rotated. When the
// new file cannot start, the full log is moved back.
static HANDLE logfile_rotate ()
{
	PR_STRING log_path, old_path;
	HANDLE new_handle = NULL;
	NTSTATUS status;

	log_path = s_log_path;

	if (!log_path)
		return NULL;

	// the log is opened with FILE_SHARE_DELETE, so it can be renamed while still open
	status = r_path_rotatefile (log_path, &old_path);

	if (NT_SUCCESS (status))
	{
		status = logfile_openpath (log_path, &new_handle);

		if (NT_SUCCESS (status))
		{
			status = logfile_initfile (new_handle);

			if (!NT_SUCCESS (status))
			{
				NtClose (new_handle);
			}
		}

		if (!NT_SUCCESS (status))
		{
			new_handle = NULL;

			r_safepath_renamefile (old_path, r_path_getbasename (&log_path->sr));
		}

		r_obj_dereference (old_path);
	}

	if (!NT_SUCCESS (status))
		r_log (LOG_LEVEL_WARNING, &GUID_TrayIcon, L"logfile_rotate", status, log_path->buffer);

	return new_handle;
}

// opened again by its path: the old handle may follow a rotated copy that could not be moved back.
// Called with lock_logfile held; returns the new handle, or NULL to keep writing to the old one.
static HANDLE logfile_restart ()
{
	HANDLE new_handle;
	NTSTATUS status;

	if (!s_log_path)
		return NULL;

	status = logfile_openpath (s_log_path, &new_handle);

	if (!NT_SUCCESS (status))
	{
		r_log (LOG_LEVEL_WARNING, &GUID_TrayIcon, L"logfile_restart", status, s_log_path->buffer);

		return NULL;
	}

	status = logfile_clear (new_handle);

	if (!NT_SUCCESS (status))
	{
		r_log (LOG_LEVEL_WARNING, &GUID_TrayIcon, L"logfile_restart", status, s_log_path->buffer);

		NtClose (new_handle);

		return NULL;
	}

	return new_handle;
}

BOOLEAN logfile_hascontent ()
{
	PR_STRING log_path = NULL;
	HANDLE current_handle;
	LONG64 file_size = 0;
	BOOLEAN is_found = FALSE;

	// under lock_logfile: a log worker may rotate and close the handle at any time
	r_queuedlock_acquireshared (&lock_logfile);

	current_handle = _InterlockedCompareExchangePointer ((volatile PVOID_PTR)&config.hlogfile, NULL, NULL);

	if (current_handle && NT_SUCCESS (r_fs_getsize2 (NULL, current_handle, &file_size)))
		is_found = (file_size > (LONG64)(sizeof (WCHAR) + r_str_getlength (SZ_LOG_TITLE) * sizeof (WCHAR))); // more than bom and header

	if (current_handle && s_log_path)
		log_path = r_obj_reference (s_log_path);

	r_queuedlock_releaseshared (&lock_logfile);

	if (is_found)
	{
		if (log_path)
			r_obj_dereference (log_path);

		return TRUE;
	}

	if (!log_path)
		log_path = logfile_getpath ();

	if (!log_path)
		return FALSE;

	is_found = (!current_handle && r_fs_exists (&log_path->sr)) || r_path_hasrotatedfile (log_path);

	r_obj_dereference (log_path);

	return is_found;
}

NTSTATUS logfile_clearfile (
	_Outptr_result_maybenull_ PR_STRING_PTR out_failed
)
{
	PR_STRING log_path = NULL;
	PR_STRING rotated_path;
	HANDLE current_handle;
	NTSTATUS rotated_status;
	NTSTATUS status;

	*out_failed = NULL;

	r_queuedlock_acquireexclusive (&lock_logfile);

	current_handle = _InterlockedCompareExchangePointer ((volatile PVOID_PTR)&config.hlogfile, NULL, NULL);

	status = logfile_clear (current_handle);

	if (current_handle && s_log_path)
		log_path = r_obj_reference (s_log_path);

	r_queuedlock_releaseexclusive (&lock_logfile);

	if (!log_path)
		log_path = logfile_getpath ();

	if (!log_path)
		return status;

	rotated_status = r_path_deleterotatedfiles (log_path, &rotated_path);

	if (NT_SUCCESS (status))
	{
		status = rotated_status;
		*out_failed = rotated_path;

		r_obj_dereference (log_path);
	}
	else
	{
		*out_failed = log_path;

		if (rotated_path)
			r_obj_dereference (rotated_path);
	}

	logfile_postfilestate ();

	return status;
}

// State of "Show log" and "Clear log" (the menus of the tray and of the file log button, which
// check it when they open). Checked on events only, never polled:
// the log workers post WM_LOGFILE_STATE after a write while "Clear log" is not known to be
// enabled, so only the first entry after a clear costs a message.
static volatile LONG s_log_filestate_posted = 0; // a WM_LOGFILE_STATE is pending
static volatile LONG s_log_filestate_content = -1; // last result of logfile_hascontent, -1 unknown

VOID logfile_postfilestate ()
{
	if (_InterlockedCompareExchange (&s_log_filestate_posted, 1, 0) != 0)
		return;

	if (!events_post (WM_LOGFILE_STATE, 0, 0))
		_InterlockedExchange (&s_log_filestate_posted, 0);
}

VOID logfile_updatefilestate (
	_Out_opt_ PBOOLEAN is_exists_ptr,
	_Out_opt_ PBOOLEAN is_content_ptr
)
{
	PR_STRING log_path;
	BOOLEAN is_exists = FALSE;
	BOOLEAN is_content;

	_InterlockedExchange (&s_log_filestate_posted, 0);

	// unknown first: a write that lands during the check below then posts again
	_InterlockedExchange (&s_log_filestate_content, -1);

	log_path = logfile_getpath ();

	if (log_path)
	{
		is_exists = r_fs_exists (&log_path->sr);

		r_obj_dereference (log_path);
	}

	is_content = logfile_hascontent ();

	_InterlockedCompareExchange (&s_log_filestate_content, is_content ? 1 : 0, -1);

	if (is_exists_ptr)
		*is_exists_ptr = is_exists;

	if (is_content_ptr)
		*is_content_ptr = is_content;
}

PR_STRING logfile_csvvalue (
	_In_opt_ LPCWSTR value
)
{
	PR_STRING string;
	SIZE_T length;
	SIZE_T quotes = 0;
	SIZE_T position = 0;
	BOOLEAN is_formula;

	// a text that is not loaded, such as a language string without a language file
	if (!value)
		value = L"";

	length = r_str_getlength (value);

	for (SIZE_T i = 0; i < length; i++)
	{
		if (value[i] == L'"')
			quotes += 1;
	}

	is_formula = length && (value[0] == L'=' || value[0] == L'+' || value[0] == L'-' || value[0] == L'@' || value[0] == L'\t' || value[0] == L'\r');

	string = r_obj_createstring_ex (NULL, (length + quotes + (is_formula ? 1 : 0)) * sizeof (WCHAR));

	if (is_formula)
		string->buffer[position++] = L'\'';

	for (SIZE_T i = 0; i < length; i++)
	{
		if (value[i] == L'"')
			string->buffer[position++] = L'"';

		string->buffer[position++] = value[i];
	}

	r_str_writenullterminator (&string->sr);

	return string;
}

VOID logfile_write (
	_In_ PITEM_LOG ptr_log
)
{
	PR_STRING values[11] = {0};
	PR_STRING buffer, date_string, direction_string, local_port_string, remote_port_string, path = NULL;
	PITEM_APP ptr_app;
	HANDLE current_handle, new_handle;
	NTSTATUS status;

	// fast path only: the handle is re-read below under lock_logfile, because logfile_init(FALSE)
	// may close it at any moment while this runs on one of the log workers
	current_handle = _InterlockedCompareExchangePointer ((volatile PVOID_PTR)&config.hlogfile, NULL, NULL);

	if (!current_handle)
		return;

	ptr_app = rulesfile_getappitem (ptr_log->app_hash);

	if (ptr_app)
	{
		path = appinfo_getpath (ptr_app);

		r_obj_dereference (ptr_app);
	}

	direction_string = rules_xml_getdirectionname (ptr_log->direction, ptr_log->is_loopback, FALSE);

	date_string = r_format_unixtime (ptr_log->timestamp, FDTF_SHORTDATE | FDTF_LONGTIME);

	remote_port_string = netaddr_formatport (ptr_log->remote_port, ptr_log->protocol);
	local_port_string = netaddr_formatport (ptr_log->local_port, ptr_log->protocol);

	values[0] = logfile_csvvalue (r_obj_getstringordefault (date_string, r_locale_getstring (IDS_STATUS_EMPTY)));
	values[1] = logfile_csvvalue (r_obj_getstringordefault (ptr_log->username, r_locale_getstring (IDS_STATUS_EMPTY)));
	values[2] = logfile_csvvalue (r_obj_getstringordefault (path, r_locale_getstring (IDS_STATUS_EMPTY)));
	values[3] = logfile_csvvalue (r_obj_getstringordefault (ptr_log->local_addr_str, r_locale_getstring (IDS_STATUS_EMPTY)));
	values[4] = logfile_csvvalue (r_obj_getstringordefault (local_port_string, L"<unknown local port>"));
	values[5] = logfile_csvvalue (r_obj_getstringordefault (ptr_log->remote_addr_str, r_locale_getstring (IDS_STATUS_EMPTY)));
	values[6] = logfile_csvvalue (r_obj_getstringordefault (remote_port_string, L"<unknown remote port>"));
	values[7] = logfile_csvvalue (r_obj_getstringordefault (ptr_log->protocol_str, SZ_DIRECTION_ANY));
	values[8] = logfile_csvvalue (r_obj_getstringordefault (ptr_log->layer_name, L"<unknown layer>"));
	values[9] = logfile_csvvalue (r_obj_getstringordefault (ptr_log->filter_name, L"<unknown filter>"));
	values[10] = logfile_csvvalue (r_obj_getstringordefault (direction_string, L"<unknown direction>"));

	buffer = r_format_string (
		SZ_LOG_BODY,
		values[0]->buffer,
		values[1]->buffer,
		values[2]->buffer,
		values[3]->buffer,
		values[4]->buffer,
		values[5]->buffer,
		values[6]->buffer,
		values[7]->buffer,
		values[8]->buffer,
		values[9]->buffer,
		ptr_log->filter_id,
		values[10]->buffer,
		(ptr_log->is_allow ? SZ_STATE_ALLOW : SZ_STATE_BLOCK)
	);

	for (ULONG i = 0; i < RTL_NUMBER_OF (values); i++)
		r_obj_dereference (values[i]);

	// Limit check, rollover and the write itself have to be one atomic step: up to six log
	// workers run this concurrently, and the handle must stay alive for all of it.
	r_queuedlock_acquireexclusive (&lock_logfile);

	current_handle = _InterlockedCompareExchangePointer ((volatile PVOID_PTR)&config.hlogfile, NULL, NULL);

	if (current_handle)
	{
		if (GetTickCount64 () >= s_log_rotate_time && logfile_islimitreached (current_handle))
		{
			new_handle = logfile_rotate ();

			if (!new_handle)
				new_handle = logfile_restart ();

			if (new_handle)
			{
				_InterlockedExchangePointer ((volatile PVOID_PTR)&config.hlogfile, new_handle);

				NtClose (current_handle);

				current_handle = new_handle;
			}
			else
			{
				s_log_rotate_time = GetTickCount64 () + LOGFILE_ROTATE_RETRY_MSEC;
			}
		}

		status = r_fs_writefile (current_handle, buffer->buffer, (ULONG)buffer->length);
	}
	else
	{
		status = STATUS_SUCCESS; // logging was turned off in the meantime
	}

	r_queuedlock_releaseexclusive (&lock_logfile);

	if (!NT_SUCCESS (status))
	{
		r_log (LOG_LEVEL_WARNING, &GUID_TrayIcon, L"r_fs_writefile", status, NULL);
	}
	else if (current_handle && s_log_filestate_content != 1)
	{
		// runs on a log worker, so the state is checked by the ui thread
		logfile_postfilestate ();
	}

	if (direction_string)
		r_obj_dereference (direction_string);

	if (date_string)
		r_obj_dereference (date_string);

	if (path)
		r_obj_dereference (path);

	r_obj_dereference (local_port_string);
	r_obj_dereference (remote_port_string);

	r_obj_dereference (buffer);
}
