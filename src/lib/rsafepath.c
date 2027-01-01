// Copyright (c) 2027 Bolle - https://github.com/Bolle1987

#include "rapp.h"

#pragma comment(lib, "pathcch.lib")

#include <pathcch.h>

#define SAFEPATH_SHARE_ALL (FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE)

_Ret_maybenull_
static PR_STRING r_safepath_getfullpath (
	_In_ LPCWSTR path
)
{
	PR_STRING string;
	ULONG length;
	ULONG result;

	length = GetFullPathNameW (path, 0, NULL, NULL);

	if (length <= 1)
		return NULL;

	string = r_obj_createstring_ex (NULL, (length - 1) * sizeof (WCHAR));

	result = GetFullPathNameW (path, length, string->buffer, NULL);

	if (!result || result >= length)
	{
		r_obj_dereference (string);

		return NULL;
	}

	r_str_setlength (&string->sr, result * sizeof (WCHAR));

	return string;
}

_Ret_maybenull_
static PR_STRING r_safepath_getfinalpath (
	_In_ HANDLE hfile
)
{
	// some network servers refuse the lookup of the long names
	const ULONG flags[] = {FILE_NAME_NORMALIZED, FILE_NAME_OPENED};

	PR_STRING string;
	ULONG length;
	ULONG result;

	for (ULONG_PTR i = 0; i < RTL_NUMBER_OF (flags); i++)
	{
		length = GetFinalPathNameByHandleW (hfile, NULL, 0, flags[i] | VOLUME_NAME_NT);

		if (length <= 1)
			continue;

		string = r_obj_createstring_ex (NULL, (length - 1) * sizeof (WCHAR));

		result = GetFinalPathNameByHandleW (hfile, string->buffer, length, flags[i] | VOLUME_NAME_NT);

		if (result && result < length)
		{
			r_str_setlength (&string->sr, result * sizeof (WCHAR));

			return string;
		}

		r_obj_dereference (string);
	}

	return NULL;
}

static BOOLEAN r_safepath_ischild (
	_In_ PR_STRING path,
	_In_ PR_STRING folder
)
{
	R_STRINGREF folder_sr;
	R_STRINGREF parent_sr;
	R_STRINGREF name_sr;

	if (!r_str_splitatlastchar (&path->sr, OBJ_NAME_PATH_SEPARATOR, &parent_sr, &name_sr) || !name_sr.length)
		return FALSE;

	r_obj_initializestringref2 (&folder_sr, &folder->sr);

	while (folder_sr.length && folder_sr.buffer[folder_sr.length / sizeof (WCHAR) - 1] == OBJ_NAME_PATH_SEPARATOR)
		folder_sr.length -= sizeof (WCHAR);

	return r_str_isequal (&parent_sr, &folder_sr, TRUE);
}

BOOLEAN r_safepath_islink (
	_In_ HANDLE hfile
)
{
	FILE_ATTRIBUTE_TAG_INFO info;

	// a link that cannot be told apart counts as one
	if (!GetFileInformationByHandleEx (hfile, FileAttributeTagInfo, &info, sizeof (info)))
		return TRUE;

	return (info.FileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) && IsReparseTagNameSurrogate (info.ReparseTag);
}

ULONG r_safepath_getlinkcount (
	_In_ HANDLE hfile
)
{
	BY_HANDLE_FILE_INFORMATION info;

	return GetFileInformationByHandle (hfile, &info) ? info.nNumberOfLinks : 0;
}

BOOLEAN r_safepath_islinkpath (
	_In_ PR_STRINGREF path
)
{
	HANDLE hfile;
	ULONG attributes;
	BOOLEAN is_link;

	if (!NT_SUCCESS (r_fs_getattributes (path, &attributes)) || !(attributes & FILE_ATTRIBUTE_REPARSE_POINT))
		return FALSE;

	if (!NT_SUCCESS (r_fs_openfile (path, FILE_READ_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, FILE_OPEN_FOR_BACKUP_INTENT | FILE_OPEN_REPARSE_POINT, !!(attributes & FILE_ATTRIBUTE_DIRECTORY), &hfile)))
		return TRUE;

	is_link = r_safepath_islink (hfile);

	NtClose (hfile);

	return is_link;
}

static BOOLEAN r_safepath_isparentof (
	_In_ PR_STRINGREF path,
	_In_ PR_STRING child
)
{
	if (!r_str_isstartswith (&child->sr, path, TRUE))
		return FALSE;

	return child->length == path->length || child->buffer[path->length / sizeof (WCHAR)] == OBJ_NAME_PATH_SEPARATOR;
}

// Links on the way to the program or to %ProgramData% are part of the installation of Windows: whoever
// may set one there needs no log file to take over the program.
static BOOLEAN r_safepath_isfixedfolder (
	_In_ PR_STRINGREF path
)
{
	PR_STRING folder;
	BOOLEAN is_fixed;

	folder = r_app_getdirectory ();

	if (folder && r_safepath_isparentof (path, folder))
		return TRUE;

	if (FAILED (r_path_getknownfolder (&FOLDERID_ProgramData, 0, NULL, &folder)))
		return FALSE;

	is_fixed = r_safepath_isparentof (path, folder);

	r_obj_dereference (folder);

	return is_fixed;
}

_Success_ (NT_SUCCESS (return))
static NTSTATUS r_safepath_resolve (
	_In_ PR_STRING path,
	_In_ BOOLEAN is_create,
	_Outptr_ PR_STRING_PTR out_path
)
{
	PR_STRING part = NULL;
	PR_STRING parent = NULL;
	PR_STRING real = NULL;
	LPCWSTR root_end;
	HANDLE hfile = NULL;
	ULONG_PTR root_length;
	ULONG_PTR total;
	ULONG_PTR length;
	NTSTATUS status;
	BOOLEAN is_root;

	*out_path = NULL;

	if (FAILED (PathCchSkipRoot (path->buffer, &root_end)))
		return STATUS_OBJECT_PATH_INVALID;

	root_length = root_end - path->buffer;
	total = r_str_getlength2 (&path->sr);

	while (total > root_length && path->buffer[total - 1] == OBJ_NAME_PATH_SEPARATOR)
		total -= 1;

	length = root_length;

	for (;;)
	{
		is_root = (length == root_length);

		r_obj_movereference ((PVOID_PTR)&part, r_obj_createstring_ex (path->buffer, length * sizeof (WCHAR)));

		if (is_root || r_safepath_isfixedfolder (&part->sr))
		{
			status = r_fs_openfile (&part->sr, 0, SAFEPATH_SHARE_ALL, 0, TRUE, &hfile);

			if (!NT_SUCCESS (status))
				goto CleanupExit;

			real = r_safepath_getfinalpath (hfile);
		}
		else
		{
			status = r_fs_openfile (&part->sr, 0, SAFEPATH_SHARE_ALL, FILE_OPEN_REPARSE_POINT, TRUE, &hfile);

			if (status == STATUS_OBJECT_NAME_NOT_FOUND && is_create)
			{
				if (!CreateDirectoryW (part->buffer, NULL) && GetLastError () != ERROR_ALREADY_EXISTS)
				{
					status = r_sys_doserrortontstatus (GetLastError ());

					goto CleanupExit;
				}

				status = r_fs_openfile (&part->sr, 0, SAFEPATH_SHARE_ALL, FILE_OPEN_REPARSE_POINT, TRUE, &hfile);
			}

			if (!NT_SUCCESS (status))
				goto CleanupExit;

			if (r_safepath_islink (hfile))
			{
				status = STATUS_UNTRUSTED_MOUNT_POINT;

				goto CleanupExit;
			}

			real = r_safepath_getfinalpath (hfile);

			if (real && parent && !r_safepath_ischild (real, parent))
			{
				status = STATUS_UNTRUSTED_MOUNT_POINT;

				goto CleanupExit;
			}
		}

		if (!real)
		{
			status = STATUS_OBJECT_PATH_INVALID;

			goto CleanupExit;
		}

		NtClose (hfile);
		hfile = NULL;

		r_obj_movereference ((PVOID_PTR)&parent, real);
		real = NULL;

		if (length >= total)
			break;

		if (!is_root)
			length += 1;

		while (length < total && path->buffer[length] != OBJ_NAME_PATH_SEPARATOR)
			length += 1;
	}

	*out_path = parent;
	parent = NULL;

	status = STATUS_SUCCESS;

CleanupExit:

	if (hfile)
		NtClose (hfile);

	if (real)
		r_obj_dereference (real);

	if (parent)
		r_obj_dereference (parent);

	if (part)
		r_obj_dereference (part);

	return status;
}

// STATUS_UNTRUSTED_MOUNT_POINT when the way to the folder leads over a link. Its owner proves nothing:
// a folder this program created can be turned into a junction by whoever may write to it.
_Success_ (NT_SUCCESS (return))
NTSTATUS r_safepath_checkfolder (
	_In_ PR_STRING path,
	_In_ BOOLEAN is_create
)
{
	PR_STRING full_path;
	PR_STRING real_path;
	NTSTATUS status;

	full_path = r_safepath_getfullpath (path->buffer);

	if (!full_path)
		return STATUS_OBJECT_PATH_INVALID;

	status = r_safepath_resolve (full_path, is_create, &real_path);

	if (NT_SUCCESS (status))
		r_obj_dereference (real_path);

	r_obj_dereference (full_path);

	return status;
}

// Opens a file whose folder passes r_safepath_checkfolder and which is itself neither a link nor a
// file with a second name. A disposition that empties the file would do so before the check.
_Success_ (NT_SUCCESS (return))
NTSTATUS r_safepath_openfile (
	_In_ PR_STRING path,
	_In_ ULONG create_disposition,
	_In_ ACCESS_MASK desired_access,
	_In_ ULONG create_option,
	_Out_ PHANDLE out_handle
)
{
	PR_STRING full_path;
	PR_STRING folder = NULL;
	PR_STRING folder_path = NULL;
	PR_STRING final_path;
	HANDLE hfile;
	NTSTATUS status;

	*out_handle = NULL;

	full_path = r_safepath_getfullpath (path->buffer);

	if (!full_path)
		return STATUS_OBJECT_PATH_INVALID;

	folder = r_path_getbasedirectory (&full_path->sr);

	if (!folder)
	{
		status = STATUS_OBJECT_PATH_INVALID;

		goto CleanupExit;
	}

	// "C:" alone would be the current folder of the drive
	if (folder->length == 2 * sizeof (WCHAR) && folder->buffer[1] == L':')
		r_obj_movereference ((PVOID_PTR)&folder, r_obj_concatstrings (2, folder->buffer, L"\\"));

	status = r_safepath_resolve (folder, create_disposition != FILE_OPEN, &folder_path);

	if (!NT_SUCCESS (status))
		goto CleanupExit;

	status = r_fs_createfile (&full_path->sr, create_disposition, desired_access, SAFEPATH_SHARE_ALL, FILE_ATTRIBUTE_NORMAL, create_option | FILE_OPEN_REPARSE_POINT, FALSE, NULL, &hfile);

	if (!NT_SUCCESS (status))
		goto CleanupExit;

	final_path = r_safepath_getfinalpath (hfile);

	if (final_path && r_safepath_ischild (final_path, folder_path) && !r_safepath_islink (hfile) && r_safepath_getlinkcount (hfile) == 1)
	{
		*out_handle = hfile;
	}
	else
	{
		status = STATUS_UNTRUSTED_MOUNT_POINT;

		NtClose (hfile);
	}

	if (final_path)
		r_obj_dereference (final_path);

CleanupExit:

	if (folder_path)
		r_obj_dereference (folder_path);

	if (folder)
		r_obj_dereference (folder);

	r_obj_dereference (full_path);

	return status;
}

// a missing file counts as deleted, as with r_fs_deletefile
_Success_ (NT_SUCCESS (return))
NTSTATUS r_safepath_deletefile (
	_In_ PR_STRING path
)
{
	HANDLE hfile;
	NTSTATUS status;

	status = r_safepath_openfile (path, FILE_OPEN, DELETE | FILE_WRITE_ATTRIBUTES, 0, &hfile);

	if (status == STATUS_OBJECT_NAME_NOT_FOUND || status == STATUS_OBJECT_PATH_NOT_FOUND)
		return STATUS_SUCCESS;

	if (!NT_SUCCESS (status))
		return status;

	status = r_fs_deletefile (NULL, hfile);

	NtClose (hfile);

	return status;
}

// Renames within the folder of the file and replaces what has the new name.
_Success_ (NT_SUCCESS (return))
NTSTATUS r_safepath_renamefile (
	_In_ PR_STRING path,
	_In_ LPCWSTR name
)
{
	PFILE_RENAME_INFORMATION rename_info;
	IO_STATUS_BLOCK isb;
	HANDLE hfile;
	ULONG name_length;
	ULONG length;
	NTSTATUS status;

	if (!name[0] || wcspbrk (name, L"\\/:"))
		return STATUS_OBJECT_NAME_INVALID;

	status = r_safepath_openfile (path, FILE_OPEN, DELETE, 0, &hfile);

	if (!NT_SUCCESS (status))
		return status;

	name_length = (ULONG)(r_str_getlength (name) * sizeof (WCHAR));
	length = sizeof (FILE_RENAME_INFORMATION) + name_length;

	rename_info = r_mem_allocate (length);

	// a name without a folder and without a root handle stays in the folder of the file
	rename_info->FileNameLength = name_length;

	RtlCopyMemory (rename_info->FileName, name, name_length);

	((PFILE_RENAME_INFORMATION_EX)rename_info)->Flags = FILE_RENAME_REPLACE_IF_EXISTS | FILE_RENAME_POSIX_SEMANTICS | FILE_RENAME_IGNORE_READONLY_ATTRIBUTE;

	status = NtSetInformationFile (hfile, &isb, rename_info, length, FileRenameInformationEx);

	if (!NT_SUCCESS (status))
	{
		((PFILE_RENAME_INFORMATION_EX)rename_info)->Flags = 0;
		rename_info->ReplaceIfExists = TRUE;

		status = NtSetInformationFile (hfile, &isb, rename_info, length, FileRenameInformation);
	}

	r_mem_free (rename_info);

	NtClose (hfile);

	return status;
}

// Volume and file id of the folder itself, never of a link's target, as 48 hex digits; setup writes
// the same form (FolderId in installer.iss).
_Ret_maybenull_
PR_STRING r_safepath_getfolderid (
	_In_ PR_STRING path
)
{
	FILE_ID_INFO info;
	ULONG parts[sizeof (FILE_ID_INFO) / sizeof (ULONG)];
	HANDLE hfile;
	BOOL is_success;

	if (!NT_SUCCESS (r_fs_openfile (&path->sr, 0, SAFEPATH_SHARE_ALL, FILE_OPEN_REPARSE_POINT, TRUE, &hfile)))
		return NULL;

	is_success = GetFileInformationByHandleEx (hfile, FileIdInfo, &info, sizeof (info));

	NtClose (hfile);

	if (!is_success)
		return NULL;

	C_ASSERT (sizeof (parts) == 24);

	RtlCopyMemory (parts, &info, sizeof (parts));

	return r_format_string (L"%08X%08X%08X%08X%08X%08X", parts[0], parts[1], parts[2], parts[3], parts[4], parts[5]);
}
