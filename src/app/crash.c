// Copyright (c) 2027 Bolle - https://github.com/Bolle1987
// simplewall: Copyright (c) 2021-2026 Henry++

#include "lib/routine.h"
#include "app/crash.h"

// the dumps folder is shared with the other portable programs of the folder, so only
// "<name-short>-*.dmp" counts
static VOID crash_enumdumps (
	_In_ PR_STRING path,
	_In_opt_ HANDLE hdirectory,
	_In_ PR_FILE_ENUM_CALLBACK callback,
	_In_ PVOID context
)
{
	PR_STRING mask;

	mask = r_format_string (L"%s-*.dmp", r_app_getnameshort ());

	r_fs_enumfiles (&path->sr, hdirectory, mask->buffer, callback, context);

	r_obj_dereference (mask);
}

static BOOLEAN crash_getfinalpath (
	_In_ HANDLE hfile,
	_Out_writes_ (length) LPWSTR buffer,
	_In_ ULONG length
)
{
	ULONG result;

	result = GetFinalPathNameByHandleW (hfile, buffer, length, FILE_NAME_NORMALIZED | VOLUME_NAME_NT);

	return result && result < length;
}

typedef struct APP_CRASHDUMPS_PURGE_CONTEXT
{
	LONG64 min_unixtime;
	WCHAR folder_path[0x400]; // final path of the folder, held open meanwhile
} APP_CRASHDUMPS_PURGE_CONTEXT, *PAPP_CRASHDUMPS_PURGE_CONTEXT;

// Deletes the dump only when it is a plain file with one name whose final path lies directly in
// the folder, and only through its own handle: a link put in place of the dump leads elsewhere.
static VOID crash_deletedump (
	_In_ PR_STRING path,
	_In_ PAPP_CRASHDUMPS_PURGE_CONTEXT context
)
{
	BY_HANDLE_FILE_INFORMATION info;
	R_STRINGREF final_sr;
	R_STRINGREF folder_sr;
	R_STRINGREF parent_sr;
	R_STRINGREF name_sr;
	WCHAR final_path[0x400];
	HANDLE hfile;
	NTSTATUS status;

	status = r_fs_openfile (&path->sr, DELETE | FILE_WRITE_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, FILE_OPEN_REPARSE_POINT, FALSE, &hfile);

	if (!NT_SUCCESS (status))
		return;

	// a second name would make the read-only mark of a file elsewhere go as well
	if (!GetFileInformationByHandle (hfile, &info) || (info.dwFileAttributes & (FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_DIRECTORY)) || info.nNumberOfLinks != 1)
		goto CleanupExit;

	if (!crash_getfinalpath (hfile, final_path, RTL_NUMBER_OF (final_path)))
		goto CleanupExit;

	r_obj_initializestringref (&final_sr, final_path);
	r_obj_initializestringref (&folder_sr, context->folder_path);

	if (!r_str_splitatlastchar (&final_sr, OBJ_NAME_PATH_SEPARATOR, &parent_sr, &name_sr) || !name_sr.length || !r_str_isequal (&parent_sr, &folder_sr, TRUE))
		goto CleanupExit;

	// dumps are written read-only; the mark goes through this handle as well
	r_fs_deletefile (NULL, hfile);

CleanupExit:

	NtClose (hfile);
}

static BOOLEAN NTAPI crash_purgedumps_callback (
	_In_ PR_STRING path,
	_In_ ULONG attributes,
	_In_ PLARGE_INTEGER creation_time,
	_In_ PLARGE_INTEGER lastwrite_time,
	_In_opt_ PVOID context
)
{
	PAPP_CRASHDUMPS_PURGE_CONTEXT ptr_context = (PAPP_CRASHDUMPS_PURGE_CONTEXT)context;

	UNREFERENCED_PARAMETER (creation_time);

	if (attributes & FILE_ATTRIBUTE_DIRECTORY)
		return TRUE;

	if (ptr_context && r_unixtime_from_largeinteger (lastwrite_time) < ptr_context->min_unixtime)
		crash_deletedump (path, ptr_context);

	return TRUE;
}

// The folder may be one a user can write to, and this runs elevated, so nothing is deleted by path:
// the folder is held open without delete sharing, so it cannot be renamed meanwhile, and a folder
// that is itself a link is not purged (crash_deletedump).
VOID crash_purgedumps (
	_In_ LONG retention_days
)
{
	APP_CRASHDUMPS_PURGE_CONTEXT context;
	BY_HANDLE_FILE_INFORMATION info;
	PR_STRING path;
	HANDLE hdirectory;
	NTSTATUS status;

	if (retention_days <= 0)
		return;

	path = r_app_getcrashdirectory (FALSE);

	if (!path || !r_fs_exists (&path->sr))
		return;

	status = r_fs_openfile (&path->sr, FILE_LIST_DIRECTORY, FILE_SHARE_READ | FILE_SHARE_WRITE, FILE_OPEN_REPARSE_POINT, TRUE, &hdirectory);

	if (!NT_SUCCESS (status))
		return;

	context.min_unixtime = r_unixtime_now () - r_calc_days2seconds (retention_days);

	if (GetFileInformationByHandle (hdirectory, &info) && !(info.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) && crash_getfinalpath (hdirectory, context.folder_path, RTL_NUMBER_OF (context.folder_path)))
		crash_enumdumps (path, hdirectory, &crash_purgedumps_callback, &context);

	NtClose (hdirectory);
}

typedef struct APP_CRASHDUMPS_CHECK_CONTEXT
{
	LONG64 min_unixtime;
	BOOLEAN is_old;
} APP_CRASHDUMPS_CHECK_CONTEXT, *PAPP_CRASHDUMPS_CHECK_CONTEXT;

static BOOLEAN NTAPI crash_haspurgeabledumps_callback (
	_In_ PR_STRING path,
	_In_ ULONG attributes,
	_In_ PLARGE_INTEGER creation_time,
	_In_ PLARGE_INTEGER lastwrite_time,
	_In_opt_ PVOID context
)
{
	PAPP_CRASHDUMPS_CHECK_CONTEXT ptr_context = (PAPP_CRASHDUMPS_CHECK_CONTEXT)context;

	UNREFERENCED_PARAMETER (path);
	UNREFERENCED_PARAMETER (creation_time);

	if ((attributes & FILE_ATTRIBUTE_DIRECTORY) || !ptr_context)
		return TRUE;

	if (r_unixtime_from_largeinteger (lastwrite_time) < ptr_context->min_unixtime)
	{
		ptr_context->is_old = TRUE;
		return FALSE;
	}

	return TRUE;
}

BOOLEAN crash_haspurgeabledumps (
	_In_ LONG retention_days
)
{
	APP_CRASHDUMPS_CHECK_CONTEXT context = {0};
	PR_STRING path;

	if (retention_days <= 0)
		return FALSE;

	path = r_app_getcrashdirectory (FALSE);

	if (!path || !r_fs_exists (&path->sr))
		return FALSE;

	context.min_unixtime = r_unixtime_now () - r_calc_days2seconds (retention_days);

	crash_enumdumps (path, NULL, &crash_haspurgeabledumps_callback, &context);

	return context.is_old;
}

static BOOLEAN NTAPI crash_dumpsexist_callback (
	_In_ PR_STRING path,
	_In_ ULONG attributes,
	_In_ PLARGE_INTEGER creation_time,
	_In_ PLARGE_INTEGER lastwrite_time,
	_In_opt_ PVOID context
)
{
	PBOOLEAN ptr_has_dumps = (PBOOLEAN)context;

	UNREFERENCED_PARAMETER (path);
	UNREFERENCED_PARAMETER (creation_time);
	UNREFERENCED_PARAMETER (lastwrite_time);

	if (attributes & FILE_ATTRIBUTE_DIRECTORY)
		return TRUE;

	if (ptr_has_dumps)
		*ptr_has_dumps = TRUE;

	return TRUE; // FALSE would end the enumeration at the first dump
}

BOOLEAN crash_dumpsexist ()
{
	PR_STRING path;
	BOOLEAN has_dumps = FALSE;

	path = r_app_getcrashdirectory (FALSE);

	if (!path || !r_fs_exists (&path->sr))
		return FALSE;

	crash_enumdumps (path, NULL, &crash_dumpsexist_callback, &has_dumps);

	return has_dumps;
}
