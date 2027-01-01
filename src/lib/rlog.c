// rlog.c
// project sdk library
//
// Copyright (c) 2012-2025 Henry++

#include "rapp.h"

BOOLEAN r_log_isenabled (
	_In_ R_LOG_LEVEL log_level_check
)
{
	R_LOG_LEVEL log_level;

	log_level = r_config_getlong (CFG_ERROR_LEVEL, LOG_LEVEL_DISABLED, NULL);

	if (log_level == LOG_LEVEL_DISABLED)
		return FALSE;

	if (log_level > log_level_check)
		return FALSE;

	return TRUE;
}

// KB
#define R_ERRORLOG_SIZE_LIMIT_DEFAULT 1024

BOOLEAN r_log_islimitreached (
	_In_ LONG64 file_size
)
{
	LONG64 limit;

	limit = r_config_getlong64 (CFG_ERROR_LOG_SIZE_LIMIT_KB, R_ERRORLOG_SIZE_LIMIT_DEFAULT, NULL);

	if (!limit)
		return FALSE;

	return (file_size >= r_calc_kilobytes2bytes64 (limit));
}

_Ret_maybenull_
HANDLE r_log_getfilehandle ()
{
	LARGE_INTEGER file_size;
	BYTE bom[] = {0xFF, 0xFE};
	PR_STRING log_path;
	HANDLE hfile;
	NTSTATUS status;
	BOOLEAN is_rotated = FALSE;

	log_path = r_app_getlogpath ();

	if (!log_path)
		return NULL;

	// only the actual writer creates the directory; r_app_getlogpath itself is also
	// used for plain existence/path checks and must stay side-effect free
open_file:
	status = r_safepath_openfile (log_path, FILE_OPEN_IF, GENERIC_WRITE, FILE_WRITE_THROUGH | FILE_SEQUENTIAL_ONLY, &hfile);

	if (NT_SUCCESS (status))
	{
		status = r_fs_getsize (NULL, hfile, &file_size);

		if (NT_SUCCESS (status))
		{
			if (file_size.QuadPart && r_log_islimitreached (file_size.QuadPart))
			{
				if (!is_rotated)
				{
					is_rotated = TRUE;

					NtClose (hfile);

					// when neither rotated copy can take it, the reopened file is still over the limit
					// and is started over below
					r_path_rotatefile (log_path, NULL);

					goto open_file;
				}

				if (NT_SUCCESS (r_fs_clearfile (hfile)))
					file_size.QuadPart = 0;
			}

			if (!file_size.QuadPart)
			{
				r_fs_writefile (hfile, bom, sizeof (bom));

				r_fs_writefile (hfile, PR_DEBUG_HEADER, (ULONG)(r_str_getlength (PR_DEBUG_HEADER) * sizeof (WCHAR)));
			}
			else
			{
				r_fs_setpos (hfile, file_size.QuadPart);
			}
		}
	}

	// r_app_getlogpath returns a new reference on every call
	r_obj_dereference (log_path);

	return hfile;
}

VOID r_log (
	_In_ R_LOG_LEVEL log_level,
	_In_opt_ LPCGUID tray_guid,
	_In_ LPCWSTR title,
	_In_ LONG error_code,
	_In_opt_ LPCWSTR description
)
{
	// serializes the open/seek-to-end/write/close sequence below. Without it two threads
	// (typically the wfp callback thread and the ui thread) can determine the same file
	// offset and overwrite each other's entry
	static R_QUEUED_LOCK log_lock = PR_QUEUED_LOCK_INIT;

	PR_STRING error_string;
	PR_STRING date_string;
	LPCWSTR level_string;
	HANDLE hfile;
	LONG64 timestamp;

	if (!r_log_isenabled (log_level))
		return;

	timestamp = r_unixtime_now ();
	date_string = r_format_unixtime (timestamp, FDTF_SHORTDATE | FDTF_LONGTIME | FDTF_NOAUTOREADINGORDER);

	level_string = r_log_leveltostring (log_level);

	r_debug (L"[%s], %s, 0x%08" TEXT (PRIX32) L", %s\r\n", level_string, title, error_code, description);

	error_string = r_format_string (
		PR_DEBUG_BODY,
		level_string,
		r_obj_getstring (date_string),
		HandleToULong (NtCurrentProcessId ()),
		title,
		error_code,
		description,
		r_app_getversion (),
		NtCurrentPeb ()->OSMajorVersion,
		NtCurrentPeb ()->OSMinorVersion,
		NtCurrentPeb ()->OSBuildNumber
	);

	if (error_string)
	{
		r_queuedlock_acquireexclusive (&log_lock);

		hfile = r_log_getfilehandle ();

		if (hfile)
		{
			r_fs_writefile (hfile, error_string->buffer, (ULONG)error_string->length);

			NtClose (hfile);
		}

		r_queuedlock_releaseexclusive (&log_lock);

		r_obj_dereference (error_string);
	}

	if (date_string)
		r_obj_dereference (date_string);

	if (tray_guid && app_global.info.log_callback)
		app_global.info.log_callback (log_level, tray_guid, timestamp);
}

VOID r_log_v (
	_In_ R_LOG_LEVEL log_level,
	_In_opt_ LPCGUID tray_guid,
	_In_ LPCWSTR title,
	_In_ LONG error_code,
	_In_ _Printf_format_string_ LPCWSTR format,
	...
)
{
	WCHAR string[512];
	va_list arg_ptr;

	va_start (arg_ptr, format);
	r_str_printf_v (string, RTL_NUMBER_OF (string), format, arg_ptr);
	va_end (arg_ptr);

	r_log (log_level, tray_guid, title, error_code, string);
}

LPCWSTR r_log_leveltostring (
	_In_ R_LOG_LEVEL log_level
)
{
	switch (log_level)
	{
		case LOG_LEVEL_DISABLED:
		{
			return L"Disabled";
		}

		case LOG_LEVEL_DEBUG:
		{
			return L"Debug";
		}

		case LOG_LEVEL_INFO:
		{
			return L"Info";
		}

		case LOG_LEVEL_WARNING:
		{
			return L"Warning";
		}

		case LOG_LEVEL_ERROR:
		{
			return L"Error";
		}

		case LOG_LEVEL_CRITICAL:
		{
			return L"Critical";
		}
	}

	return NULL;
}

ULONG r_log_leveltrayicon (
	_In_ R_LOG_LEVEL log_level
)
{
	switch (log_level)
	{
		case LOG_LEVEL_DEBUG:
		case LOG_LEVEL_INFO:
		{
			return NIIF_INFO;
		}

		case LOG_LEVEL_WARNING:
		{
			return NIIF_WARNING;
		}

		case LOG_LEVEL_ERROR:
		case LOG_LEVEL_CRITICAL:
		{
			return NIIF_ERROR;
		}

		case LOG_LEVEL_DISABLED:
		default:
		{
			return NIIF_NONE;
		}
	}
}
