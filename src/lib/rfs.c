// rfs.c
// project sdk library
//
// Copyright (c) 2012-2025 Henry++

#include "routine.h"

_Success_ (NT_SUCCESS (return))
NTSTATUS r_fs_clearfile (
	_In_ HANDLE hfile
)
{
	LARGE_INTEGER size = {0};
	NTSTATUS status;

	status = r_fs_setsize (hfile, &size);

	if (!NT_SUCCESS (status))
		return status;

	r_fs_setpos (hfile, size.QuadPart);

	return r_fs_flushfile (hfile);
}

_Success_ (NT_SUCCESS (return))
NTSTATUS r_fs_createdirectory (
	_In_ PR_STRINGREF path
)
{
	R_STRINGREF separator = PR_STRINGREF_INIT (L"\\");
	R_STRINGREF directory_part;
	R_STRINGREF remaining_part;
	R_STRINGREF basename_part;
	PR_STRING directory_path = NULL;
	PR_STRING directory_name;
	HANDLE hfile;
	NTSTATUS status = STATUS_UNSUCCESSFUL;

	if (r_fs_isdirectory (path))
		return STATUS_SUCCESS;

	r_obj_initializestringref2 (&remaining_part, path);

	while (remaining_part.length != 0)
	{
		r_str_splitatlastchar (&remaining_part, OBJ_NAME_PATH_SEPARATOR, &directory_part, &basename_part);

		if (directory_part.length != 0)
		{
			if (r_fs_isdirectory (&directory_part))
			{
				directory_path = r_obj_createstring2 (&directory_part);

				break;
			}
		}

		remaining_part = directory_part;
	}

	if (r_obj_isstringempty (directory_path))
		return STATUS_UNSUCCESSFUL;

	r_obj_initializestringref_ex (
		&remaining_part,
		PTR_ADD_OFFSET (path->buffer, directory_path->length + sizeof (OBJ_NAME_PATH_SEPARATOR)),
		path->length - directory_path->length - sizeof (OBJ_NAME_PATH_SEPARATOR)
	);

	while (remaining_part.length != 0)
	{
		r_str_splitatchar (&remaining_part, OBJ_NAME_PATH_SEPARATOR, &directory_part, &remaining_part);

		if (directory_part.length != 0)
		{
			if (r_obj_isstringempty (directory_path))
			{
				r_obj_movereference (&directory_path, r_obj_createstring2 (&directory_part));
			}
			else
			{
				directory_name = r_obj_concatstringrefs (
					3,
					&directory_path->sr,
					&separator,
					&directory_part
				);

				if (!r_fs_isdirectory (&directory_name->sr))
				{
					status = r_fs_createfile (
						&directory_name->sr,
						FILE_CREATE,
						FILE_LIST_DIRECTORY,
						FILE_SHARE_READ | FILE_SHARE_WRITE,
						FILE_ATTRIBUTE_NORMAL,
						FILE_OPEN_FOR_BACKUP_INTENT,
						TRUE,
						NULL,
						&hfile
					);

					if (NT_SUCCESS (status))
						NtClose (hfile);
				}

				r_obj_movereference (&directory_path, directory_name);
			}
		}
	}

	r_obj_dereference (directory_path);

	return status;
}

_Success_ (NT_SUCCESS (return))
NTSTATUS r_fs_createfile (
	_In_ PR_STRINGREF path,
	_In_ ULONG create_disposition,
	_In_ ACCESS_MASK desired_access,
	_In_opt_ ULONG share_access,
	_In_opt_ ULONG file_attributes,
	_In_opt_ ULONG create_option,
	_In_ BOOLEAN is_directory,
	_In_opt_ PLARGE_INTEGER allocation_size,
	_Out_ PHANDLE out_buffer
)
{
	OBJECT_ATTRIBUTES oa = {0};
	IO_STATUS_BLOCK isb;
	UNICODE_STRING nt_path;
	HANDLE hfile;
	NTSTATUS status;

	status = r_fs_dospathnametontpathname (path, &nt_path);

	if (!NT_SUCCESS (status))
	{
		*out_buffer = NULL;

		return status;
	}

	InitializeObjectAttributes (&oa, &nt_path, OBJ_CASE_INSENSITIVE, NULL, NULL);

	create_option |= is_directory ? FILE_DIRECTORY_FILE : FILE_NON_DIRECTORY_FILE;

	status = NtCreateFile (
		&hfile,
		desired_access | SYNCHRONIZE | FILE_READ_ATTRIBUTES,
		&oa,
		&isb,
		allocation_size,
		file_attributes ? file_attributes : FILE_ATTRIBUTE_NORMAL,
		share_access,
		create_disposition,
		FILE_SYNCHRONOUS_IO_NONALERT | create_option,
		NULL,
		0
	);

	if (NT_SUCCESS (status))
	{
		*out_buffer = hfile;
	}
	else
	{
		*out_buffer = NULL;
	}

	RtlFreeUnicodeString (&nt_path);

	return status;
}

static NTSTATUS r_fs_renamehandle (
	_In_ HANDLE hfile,
	_In_ PUNICODE_STRING nt_path,
	_In_ BOOLEAN is_failifexists
)
{
	PFILE_RENAME_INFORMATION rename_info;
	IO_STATUS_BLOCK isb;
	ULONG length;
	NTSTATUS status;

	length = sizeof (FILE_RENAME_INFORMATION) + nt_path->Length + sizeof (UNICODE_NULL);

	rename_info = r_mem_allocate (length);

	rename_info->ReplaceIfExists = is_failifexists ? FALSE : TRUE;
	rename_info->RootDirectory = NULL;
	rename_info->FileNameLength = nt_path->Length;

	RtlCopyMemory (rename_info->FileName, nt_path->Buffer, nt_path->Length);

	status = NtSetInformationFile (hfile, &isb, rename_info, length, FileRenameInformation);

	r_mem_free (rename_info);

	return status;
}

_Success_ (NT_SUCCESS (return))
static NTSTATUS r_fs_createreplacement (
	_In_ PR_STRINGREF temp_base,
	_In_ ULONG attributes,
	_Out_ PHANDLE out_buffer
)
{
	PR_STRING path;
	NTSTATUS status;
	INT count = (INT)(temp_base->length / sizeof (WCHAR));

	*out_buffer = NULL;

	for (ULONG attempt = 0; attempt < 128; attempt++)
	{
		path = attempt ? r_format_string (L"%.*s.%lu.tmp", count, temp_base->buffer, attempt - 1) :
			r_format_string (L"%.*s.tmp", count, temp_base->buffer);

		if (!path)
			return STATUS_NO_MEMORY;

		status = r_fs_createfile (&path->sr, FILE_CREATE, FILE_GENERIC_WRITE | DELETE, 0, attributes, FILE_OPEN_REPARSE_POINT, FALSE, NULL, out_buffer);

		r_obj_dereference (path);

		if (status != STATUS_OBJECT_NAME_COLLISION && status != STATUS_FILE_IS_A_DIRECTORY)
			return status;
	}

	return STATUS_OBJECT_NAME_COLLISION;
}

static NTSTATUS r_fs_checkreplacement (
	_In_ HANDLE hfile,
	_In_ ULONGLONG length
)
{
	LARGE_INTEGER size;
	NTSTATUS status;

	status = r_fs_flushfile (hfile);

	if (NT_SUCCESS (status))
	{
		status = r_fs_getsize (NULL, hfile, &size);

		if (NT_SUCCESS (status) && (ULONGLONG)size.QuadPart != length)
			status = STATUS_DATA_ERROR;
	}

	return status;
}

NTSTATUS r_fs_finishreplacement (
	_In_ HANDLE hfile,
	_In_ PR_STRINGREF path,
	_In_ NTSTATUS status
)
{
	UNICODE_STRING nt_path;

	if (NT_SUCCESS (status))
	{
		status = r_fs_dospathnametontpathname (path, &nt_path);

		if (NT_SUCCESS (status))
		{
			status = r_fs_renamehandle (hfile, &nt_path, FALSE);

			RtlFreeUnicodeString (&nt_path);
		}
	}

	if (!NT_SUCCESS (status))
		r_fs_deletefile (NULL, hfile);

	NtClose (hfile);

	return status;
}

_Success_ (NT_SUCCESS (return))
NTSTATUS r_fs_stagefile (
	_In_ PR_STRINGREF temp_base,
	_In_reads_bytes_ (length) PVOID buffer,
	_In_ ULONG_PTR length,
	_Out_ PHANDLE out_file
)
{
	HANDLE hfile;
	NTSTATUS status;

	*out_file = NULL;

	if (length > ULONG_MAX)
		return STATUS_FILE_TOO_LARGE;

	status = r_fs_createreplacement (temp_base, FILE_ATTRIBUTE_NORMAL, &hfile);

	if (!NT_SUCCESS (status))
		return status;

	if (length)
		status = r_fs_writefile (hfile, buffer, (ULONG)length);

	if (NT_SUCCESS (status))
		status = r_fs_checkreplacement (hfile, length);

	if (!NT_SUCCESS (status))
		return r_fs_finishreplacement (hfile, temp_base, status);

	*out_file = hfile;

	return STATUS_SUCCESS;
}

_Success_ (NT_SUCCESS (return))
NTSTATUS r_fs_writefileatomic (
	_In_ PR_STRINGREF path,
	_In_ PR_STRINGREF temp_base,
	_In_reads_bytes_ (length) PVOID buffer,
	_In_ ULONG_PTR length
)
{
	HANDLE hfile;
	NTSTATUS status;

	status = r_fs_stagefile (temp_base, buffer, length, &hfile);

	if (!NT_SUCCESS (status))
		return status;

	return r_fs_finishreplacement (hfile, path, status);
}

static NTSTATUS r_fs_copyfile_internal (
	_In_ PR_STRINGREF path_from,
	_In_ PR_STRINGREF path_to,
	_In_ BOOLEAN is_failifexists,
	_In_ BOOLEAN is_atomic,
	_In_ ULONGLONG limit
)
{
	FILETIME creation_time;
	FILETIME access_time;
	FILETIME write_time;
	HANDLE hfile_src;
	HANDLE hfile_dst;
	ULONGLONG total = 0;
	PBYTE buffer;
	ULONG_PTR readed;
	ULONG attributes;
	ULONG length;
	NTSTATUS status;

	status = r_fs_getattributes (path_from, &attributes);

	if (!NT_SUCCESS (status))
		return status;

	status = r_fs_openfile (path_from, FILE_GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, 0, FALSE, &hfile_src);

	if (!NT_SUCCESS (status))
		return status;

	status = r_fs_gettimestamp (hfile_src, &creation_time, &access_time, &write_time);

	if (!NT_SUCCESS (status))
	{
		NtClose (hfile_src);

		return status;
	}

	if (is_atomic)
	{
		status = r_fs_createreplacement (path_to, attributes, &hfile_dst);
	}
	else
	{
		status = r_fs_createfile (
			path_to,
			is_failifexists ? FILE_CREATE : FILE_OVERWRITE_IF,
			FILE_GENERIC_WRITE,
			FILE_SHARE_READ,
			attributes,
			FILE_SEQUENTIAL_ONLY,
			FALSE,
			NULL,
			&hfile_dst
		);
	}

	if (!NT_SUCCESS (status))
	{
		NtClose (hfile_src);

		return status;
	}

	length = PR_SIZE_BUFFER;
	buffer = r_mem_allocate (length);

	while (TRUE)
	{
		status = r_fs_readfile (hfile_src, buffer, length, &readed);

		if (!NT_SUCCESS (status) || readed == 0)
			break;

		total += readed;

		if (is_atomic && total > limit)
		{
			status = STATUS_FILE_TOO_LARGE;
			break;
		}

		status = r_fs_writefile (hfile_dst, buffer, (ULONG)readed);

		if (!NT_SUCCESS (status))
			break;
	}

	if (status == STATUS_END_OF_FILE)
		status = STATUS_SUCCESS;

	if (NT_SUCCESS (status))
		r_fs_settimestamp (hfile_dst, &creation_time, &access_time, &write_time);

	r_mem_free (buffer);
	NtClose (hfile_src);

	if (is_atomic)
	{
		if (NT_SUCCESS (status))
			status = r_fs_checkreplacement (hfile_dst, total);

		return r_fs_finishreplacement (hfile_dst, path_to, status);
	}

	if (!NT_SUCCESS (status))
		r_fs_deletefile (NULL, hfile_dst);

	NtClose (hfile_dst);

	return status;
}

_Success_ (NT_SUCCESS (return))
NTSTATUS r_fs_copyfile (
	_In_ PR_STRINGREF path_from,
	_In_ PR_STRINGREF path_to,
	_In_ BOOLEAN is_failifexists
)
{
	return r_fs_copyfile_internal (path_from, path_to, is_failifexists, FALSE, 0);
}

_Success_ (NT_SUCCESS (return))
NTSTATUS r_fs_copyfileatomic (
	_In_ PR_STRINGREF path_from,
	_In_ PR_STRINGREF path_to,
	_In_ ULONGLONG limit
)
{
	return r_fs_copyfile_internal (path_from, path_to, FALSE, TRUE, limit);
}

BOOLEAN NTAPI r_fs_recursivedirectorydelete_callback (
	_In_ PR_STRING path,
	_In_ ULONG attributes,
	_In_ PLARGE_INTEGER creation_time,
	_In_ PLARGE_INTEGER lastwrite_time,
	_In_opt_ PVOID context
)
{
	UNREFERENCED_PARAMETER (creation_time);
	UNREFERENCED_PARAMETER (lastwrite_time);
	UNREFERENCED_PARAMETER (context);

	if (attributes & FILE_ATTRIBUTE_DIRECTORY)
	{
		r_fs_deletedirectory (&path->sr, TRUE);
	}
	else
	{
		if (attributes & FILE_ATTRIBUTE_READONLY && r_sys_isosversionlower (WINDOWS_10_RS5))
			r_fs_setattributes (NULL, &path->sr, attributes & ~FILE_ATTRIBUTE_READONLY);

		r_fs_deletefile (&path->sr, NULL);
	}

	return TRUE;
}

_Success_ (NT_SUCCESS (return))
NTSTATUS r_fs_deletedirectory (
	_In_ PR_STRINGREF path,
	_In_ BOOLEAN is_recurse
)
{
	FILE_DISPOSITION_INFORMATION fdi = {0};
	FILE_DISPOSITION_INFO_EX fdi_ex = {0};
	IO_STATUS_BLOCK isb;
	HANDLE hdirectory;
	NTSTATUS status;

	status = r_fs_createfile (
		path,
		FILE_OPEN,
		FILE_WRITE_ATTRIBUTES | FILE_READ_ATTRIBUTES | FILE_LIST_DIRECTORY | DELETE,
		FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
		FILE_ATTRIBUTE_NORMAL,
		FILE_OPEN_FOR_BACKUP_INTENT | FILE_OPEN_REPARSE_POINT,
		TRUE,
		NULL,
		&hdirectory
	);

	if (!NT_SUCCESS (status))
	{
		if (status == STATUS_OBJECT_NAME_NOT_FOUND)
			status = STATUS_SUCCESS;

		return status;
	}

	r_fs_setattributes (hdirectory, NULL, FILE_ATTRIBUTE_NORMAL);

	if (is_recurse)
		r_fs_enumfiles (path, hdirectory, NULL, &r_fs_recursivedirectorydelete_callback, NULL);

	if (r_sys_isosversiongreaterorequal (WINDOWS_10_RS5))
	{
		fdi_ex.Flags = FILE_DISPOSITION_FLAG_DELETE | FILE_DISPOSITION_FLAG_POSIX_SEMANTICS | FILE_DISPOSITION_FLAG_IGNORE_READONLY_ATTRIBUTE;

		status = NtSetInformationFile (hdirectory, &isb, &fdi_ex, sizeof (fdi_ex), FileDispositionInformationEx);
	}
	else
	{
		status = STATUS_UNSUCCESSFUL;
	}

	if (!NT_SUCCESS (status))
	{
		fdi.FileDelete = TRUE;

		status = NtSetInformationFile (hdirectory, &isb, &fdi, sizeof (fdi), FileDispositionInformation);
	}

	NtClose (hdirectory);

	return status;
}

_Success_ (NT_SUCCESS (return))
NTSTATUS r_fs_deletefile (
	_In_opt_ PR_STRINGREF path,
	_In_opt_ HANDLE hfile
)
{
	FILE_DISPOSITION_INFORMATION fdi = {0};
	FILE_DISPOSITION_INFO_EX fdi_ex = {0};
	IO_STATUS_BLOCK isb;
	HANDLE hfile_new = NULL;
	NTSTATUS status;

	if (!path && !hfile)
		return STATUS_INVALID_PARAMETER;

	if (path && !hfile)
	{
		status = r_fs_openfile (path, DELETE, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, 0, FALSE, &hfile_new);

		if (!NT_SUCCESS (status))
		{
			if (status == STATUS_OBJECT_NAME_NOT_FOUND)
				status = STATUS_SUCCESS;

			return status;
		}

		hfile = hfile_new;
	}

	r_fs_setattributes (hfile, NULL, FILE_ATTRIBUTE_NORMAL);

	if (r_sys_isosversiongreaterorequal (WINDOWS_10_RS5))
	{
		fdi_ex.Flags = FILE_DISPOSITION_FLAG_DELETE | FILE_DISPOSITION_FLAG_POSIX_SEMANTICS | FILE_DISPOSITION_FLAG_IGNORE_READONLY_ATTRIBUTE;

		status = NtSetInformationFile (hfile, &isb, &fdi_ex, sizeof (fdi_ex), FileDispositionInformationEx);
	}
	else
	{
		status = STATUS_UNSUCCESSFUL;
	}

	if (!NT_SUCCESS (status))
	{
		fdi.FileDelete = TRUE;

		status = NtSetInformationFile (hfile, &isb, &fdi, sizeof (fdi), FileDispositionInformation);
	}

	if (hfile_new)
		NtClose (hfile_new);

	return status;
}

_Success_ (NT_SUCCESS (return))
NTSTATUS r_fs_dospathnametontpathname (
	_In_ PR_STRINGREF path,
	_Out_ PUNICODE_STRING out_buffer
)
{
	static R_INITONCE init_once = PR_INITONCE_INIT;
	static RDLPN2NPN _RtlDosLongPathNameToNtPathName_I_WithStatus = NULL;

	PR_STRING string = NULL;
	PR_STRINGREF sr;
	PVOID hntdll;
	NTSTATUS status;

	if (r_initonce_begin (&init_once))
	{
		// win10rs1+
		if (r_sys_isosversiongreaterorequal (WINDOWS_10_RS1) && NtCurrentPeb ()->IsLongPathAwareProcess)
		{
			status = r_sys_loadlibrary2 (L"ntdll.dll", 0, &hntdll);

			if (NT_SUCCESS (status))
			{
				_RtlDosLongPathNameToNtPathName_I_WithStatus = (RDLPN2NPN)r_sys_getprocaddress (hntdll, "RtlDosLongPathNameToNtPathName_U_WithStatus", 0);

				r_sys_freelibrary (hntdll);
			}
		}

		r_initonce_end (&init_once);
	}

	if (r_str_isnullterminated (path))
	{
		sr = path;
	}
	else
	{
		string = r_obj_createstring2 (path);

		sr = &string->sr;
	}

	if (_RtlDosLongPathNameToNtPathName_I_WithStatus)
	{
		status = _RtlDosLongPathNameToNtPathName_I_WithStatus (sr->buffer, out_buffer, NULL, NULL);
	}
	else
	{
		status = RtlDosPathNameToNtPathName_U_WithStatus (sr->buffer, out_buffer, NULL, NULL);
	}

	if (string)
		r_obj_dereference (string);

	return status;
}

_Success_ (NT_SUCCESS (return))
NTSTATUS r_fs_enumfiles (
	_In_ PR_STRINGREF path,
	_In_opt_ HANDLE hdirectory,
	_In_opt_ LPWSTR search_pattern,
	_In_ PR_FILE_ENUM_CALLBACK enum_callback,
	_In_opt_ PVOID context
)
{
	R_STRINGREF separator = PR_STRINGREF_INIT (L"\\");
	R_STRINGREF file_name_sr;
	PFILE_DIRECTORY_INFORMATION directory_info;
	UNICODE_STRING pattern = {0};
	IO_STATUS_BLOCK isb;
	HANDLE hdirectory_new = NULL;
	PR_STRING file_name;
	PR_STRING path_full;
	PVOID buffer;
	ULONG buffer_length = 0x400;
	ULONG i;
	BOOLEAN is_firsttime = TRUE;
	BOOLEAN is_break = FALSE;
	NTSTATUS status;

	if (!hdirectory)
	{
		status = r_fs_openfile (
			path,
			GENERIC_READ | FILE_LIST_DIRECTORY,
			FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
			0,
			TRUE,
			&hdirectory_new
		);

		if (!NT_SUCCESS (status))
			return status;

		hdirectory = hdirectory_new;
	}

	if (search_pattern)
		r_obj_initializeunicodestring (&pattern, search_pattern);

	buffer = r_mem_allocate (buffer_length);

	while (TRUE)
	{
		while (TRUE)
		{
			status = NtQueryDirectoryFile (hdirectory, NULL, NULL, NULL, &isb, buffer, buffer_length, FileDirectoryInformation, FALSE, &pattern, is_firsttime);

			// the isb is on the stack, so the operation has to complete before continuing
			if (status == STATUS_PENDING)
			{
				status = r_sys_waitforsingleobject (hdirectory, INFINITE);

				if (NT_SUCCESS (status))
					status = isb.Status;
			}

			if (status == STATUS_BUFFER_OVERFLOW || status == STATUS_INFO_LENGTH_MISMATCH)
			{
				buffer_length *= 2;

				buffer = r_mem_reallocate (buffer, buffer_length);
			}
			else
			{
				break;
			}
		}

		if (status == STATUS_NO_MORE_FILES)
		{
			status = STATUS_SUCCESS;

			break;
		}

		if (!NT_SUCCESS (status))
			break;

		i = 0;

		while (TRUE)
		{
			directory_info = PTR_ADD_OFFSET (buffer, i);

			// FileName is a counted array (FileNameLength) without a null
			// terminator, never treat it as a null-terminated string.
			r_obj_initializestringref_ex (&file_name_sr, directory_info->FileName, directory_info->FileNameLength);

			if (file_name_sr.length)
			{
				if (!r_str_isequal2 (&file_name_sr, L".", TRUE) && !r_str_isequal2 (&file_name_sr, L"..", TRUE))
				{
					file_name = r_obj_createstring_ex (file_name_sr.buffer, file_name_sr.length);

					path_full = r_obj_concatstringrefs (
						3,
						path,
						&separator,
						&file_name->sr
					);

					if (!enum_callback (path_full, directory_info->FileAttributes, &directory_info->CreationTime, &directory_info->LastWriteTime, context))
						is_break = TRUE;

					r_obj_dereference (path_full);
					r_obj_dereference (file_name);
				}
			}

			if (is_break)
				break;

			if (directory_info->NextEntryOffset != 0)
			{
				i += directory_info->NextEntryOffset;
			}
			else
			{
				break;
			}
		}

		is_firsttime = FALSE;
	}

	if (hdirectory_new)
		NtClose (hdirectory_new);

	r_mem_free (buffer);

	return status;
}

_Success_ (return)
BOOLEAN r_fs_exists (
	_In_ PR_STRINGREF path
)
{
	ULONG attributes;
	NTSTATUS status;

	status = r_fs_getattributes (path, &attributes);

	if (NT_SUCCESS (status) || status == STATUS_SHARING_VIOLATION || status == STATUS_ACCESS_DENIED)
		return TRUE;

	return FALSE;
}

_Success_ (NT_SUCCESS (return))
NTSTATUS r_fs_flushfile (
	_In_ HANDLE hfile
)
{
	IO_STATUS_BLOCK isb;
	NTSTATUS status;

	{
		status = NtFlushBuffersFile (hfile, &isb);
	}

	return status;
}

_Success_ (NT_SUCCESS (return))
NTSTATUS r_fs_getattributes (
	_In_ PR_STRINGREF path,
	_Out_ PULONG out_buffer
)
{
	FILE_BASIC_INFORMATION info = {0};
	OBJECT_ATTRIBUTES oa = {0};
	UNICODE_STRING nt_path;
	NTSTATUS status;

	status = r_fs_dospathnametontpathname (path, &nt_path);

	if (!NT_SUCCESS (status))
	{
		*out_buffer = 0;

		return status;
	}

	InitializeObjectAttributes (&oa, &nt_path, OBJ_CASE_INSENSITIVE, NULL, NULL);

	status = NtQueryAttributesFile (&oa, &info);

	if (NT_SUCCESS (status))
	{
		*out_buffer = info.FileAttributes;
	}
	else
	{
		*out_buffer = 0;
	}

	RtlFreeUnicodeString (&nt_path);

	return status;
}

_Success_ (NT_SUCCESS (return))
NTSTATUS r_fs_getsecurityinfo (
	_In_opt_ HANDLE hfile,
	_In_opt_ PR_STRINGREF path,
	_Out_ PSECURITY_DESCRIPTOR_PTR out_sd,
	_Out_opt_ PACL_PTR out_dacl
)
{
	PSECURITY_DESCRIPTOR security_descriptor;
	PACL dacl = NULL;
	HANDLE hfile_new = NULL;
	ULONG buffer_length = 0x100;
	ULONG required_length;
	BOOLEAN is_defaulted;
	BOOLEAN is_present = FALSE;
	NTSTATUS status;

	if (!hfile && !path)
		return STATUS_INVALID_PARAMETER;

	if (!hfile && path)
	{
		status = r_fs_openfile (path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, 0, FALSE, &hfile_new);

		if (!NT_SUCCESS (status))
			return status;

		hfile = hfile_new;
	}

	security_descriptor = r_mem_allocate (buffer_length);

	status = NtQuerySecurityObject (hfile, DACL_SECURITY_INFORMATION, security_descriptor, buffer_length, &required_length);

	if (status == STATUS_BUFFER_TOO_SMALL)
	{
		buffer_length = required_length;
		security_descriptor = r_mem_reallocate (security_descriptor, buffer_length);

		status = NtQuerySecurityObject (hfile, DACL_SECURITY_INFORMATION, security_descriptor, buffer_length, &buffer_length);
	}

	if (NT_SUCCESS (status) && out_dacl)
		status = RtlGetDaclSecurityDescriptor (security_descriptor, &is_present, &dacl, &is_defaulted);

	if (NT_SUCCESS (status))
	{
		*out_sd = security_descriptor;

		if (out_dacl)
			*out_dacl = dacl;
	}
	else
	{
		*out_sd = NULL;

		if (out_dacl)
			*out_dacl = NULL;

		r_mem_free (security_descriptor);
	}

	if (hfile_new)
		NtClose (hfile_new);

	return status;
}

_Success_ (NT_SUCCESS (return))
NTSTATUS r_fs_getsize (
	_In_opt_ PR_STRINGREF path,
	_In_opt_ HANDLE hfile,
	_Out_ PLARGE_INTEGER out_buffer
)
{
	FILE_STANDARD_INFORMATION info = {0};
	IO_STATUS_BLOCK isb;
	HANDLE hfile_new = NULL;
	NTSTATUS status;

	RtlZeroMemory (out_buffer, sizeof (LARGE_INTEGER));

	if (!hfile && !path)
		return STATUS_INVALID_PARAMETER_MIX;

	if (!hfile && path)
	{
		status = r_fs_openfile (path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, 0, FALSE, &hfile_new);

		if (!NT_SUCCESS (status))
			return status;

		hfile = hfile_new;
	}

	status = NtQueryInformationFile (hfile, &isb, &info, sizeof (info), FileStandardInformation);

	if (NT_SUCCESS (status))
		RtlCopyMemory (out_buffer, &info.EndOfFile, sizeof (LARGE_INTEGER));

	if (hfile_new)
		NtClose (hfile_new);

	return status;
}

_Success_ (NT_SUCCESS (return))
NTSTATUS r_fs_getsize2 (
	_In_opt_ PR_STRINGREF path,
	_In_opt_ HANDLE hfile,
	_Out_ PLONG64 out_buffer
)
{
	LARGE_INTEGER li;
	NTSTATUS status;

	status = r_fs_getsize (path, hfile, &li);

	if (NT_SUCCESS (status))
	{
		*out_buffer = li.QuadPart;
	}
	else
	{
		*out_buffer = 0;
	}

	return status;
}

_Success_ (NT_SUCCESS (return))
NTSTATUS r_fs_gettimestamp (
	_In_ HANDLE hfile,
	_Out_opt_ PFILETIME creation_time,
	_Out_opt_ PFILETIME access_time,
	_Out_opt_ PFILETIME write_time
)
{
	FILE_BASIC_INFORMATION info = {0};
	IO_STATUS_BLOCK isb;
	NTSTATUS status;

	status = NtQueryInformationFile (hfile, &isb, &info, sizeof (info), FileBasicInformation);

	if (NT_SUCCESS (status))
	{
		if (creation_time)
		{
			creation_time->dwHighDateTime = info.CreationTime.HighPart;
			creation_time->dwLowDateTime = info.CreationTime.LowPart;
		}

		if (access_time)
		{
			access_time->dwHighDateTime = info.LastAccessTime.HighPart;
			access_time->dwLowDateTime = info.LastAccessTime.LowPart;
		}

		if (write_time)
		{
			write_time->dwHighDateTime = info.LastWriteTime.HighPart;
			write_time->dwLowDateTime = info.LastWriteTime.LowPart;
		}
	}
	else
	{
		if (creation_time)
			RtlZeroMemory (creation_time, sizeof (FILETIME));

		if (access_time)
			RtlZeroMemory (access_time, sizeof (FILETIME));

		if (write_time)
			RtlZeroMemory (write_time, sizeof (FILETIME));
	}

	return status;
}

_Success_ (return)
BOOLEAN r_fs_isdirectory (
	_In_ PR_STRINGREF path
)
{
	ULONG attributes;
	NTSTATUS status;

	status = r_fs_getattributes (path, &attributes);

	if (NT_SUCCESS (status) && attributes & FILE_ATTRIBUTE_DIRECTORY)
		return TRUE;

	return FALSE;
}

_Success_ (NT_SUCCESS (return))
NTSTATUS r_fs_movefile (
	_In_ PR_STRINGREF path_from,
	_In_ PR_STRINGREF path_to,
	_In_ BOOLEAN is_failifexists
)
{
	UNICODE_STRING nt_path;
	HANDLE hfile = NULL;
	ULONG attributes;
	NTSTATUS status;

	status = r_fs_dospathnametontpathname (path_to, &nt_path);

	if (!NT_SUCCESS (status))
		return status;

	status = r_fs_getattributes (path_from, &attributes);

	if (!NT_SUCCESS (status))
		goto CleanupExit;

	status = r_fs_createfile (
		path_from,
		FILE_OPEN,
		FILE_GENERIC_READ | DELETE,
		FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
		0,
		((attributes & FILE_ATTRIBUTE_DIRECTORY) ? 0 : FILE_SEQUENTIAL_ONLY) | ((attributes & FILE_ATTRIBUTE_REPARSE_POINT) ? FILE_OPEN_REPARSE_POINT : 0),
		(attributes & FILE_ATTRIBUTE_DIRECTORY) ? TRUE : FALSE,
		NULL,
		&hfile
	);

	if (!NT_SUCCESS (status))
		goto CleanupExit;

	status = r_fs_renamehandle (hfile, &nt_path, is_failifexists);

	if (status == STATUS_NOT_SAME_DEVICE)
	{
		status = r_fs_copyfile (path_from, path_to, is_failifexists);

		if (NT_SUCCESS (status))
			r_fs_deletefile (NULL, hfile);
	}

CleanupExit:

	RtlFreeUnicodeString (&nt_path);

	if (hfile)
		NtClose (hfile);

	return status;
}

_Success_ (NT_SUCCESS (return))
NTSTATUS r_fs_openfile (
	_In_ PR_STRINGREF path,
	_In_ ACCESS_MASK desired_access,
	_In_opt_ ULONG share_access,
	_In_opt_ ULONG open_options,
	_In_ BOOLEAN is_directory,
	_Out_ PHANDLE out_buffer
)
{
	OBJECT_ATTRIBUTES oa = {0};
	IO_STATUS_BLOCK isb;
	UNICODE_STRING nt_path;
	HANDLE hfile;
	ULONG create_option = 0;
	NTSTATUS status;

	status = r_fs_dospathnametontpathname (path, &nt_path);

	if (!NT_SUCCESS (status))
	{
		*out_buffer = NULL;

		return status;
	}

	InitializeObjectAttributes (&oa, &nt_path, OBJ_CASE_INSENSITIVE, NULL, NULL);

	create_option |= is_directory ? FILE_DIRECTORY_FILE : FILE_NON_DIRECTORY_FILE;

	if (open_options)
		create_option |= open_options;

	status = NtOpenFile (
		&hfile,
		desired_access | SYNCHRONIZE | FILE_READ_ATTRIBUTES,
		&oa,
		&isb,
		share_access,
		FILE_SYNCHRONOUS_IO_NONALERT | create_option
	);

	if (NT_SUCCESS (status))
	{
		*out_buffer = hfile;
	}
	else
	{
		*out_buffer = NULL;
	}

	RtlFreeUnicodeString (&nt_path);

	return status;
}

_Success_ (NT_SUCCESS (return))
NTSTATUS r_fs_readfile (
	_In_ HANDLE hfile,
	_Out_writes_bytes_ (length) PVOID buffer,
	_In_ ULONG length,
	_Out_opt_ PULONG_PTR out_readed
)
{
	IO_STATUS_BLOCK isb;
	NTSTATUS status;

	if (out_readed)
		*out_readed = 0;

	status = NtReadFile (hfile, NULL, NULL, NULL, &isb, buffer, length, NULL, NULL);

	if (status == STATUS_PENDING)
	{
		// STATUS_PENDING: the file object is asynchronous, so wait for the operation to finish
		r_sys_waitforsingleobject (hfile, INFINITE);

		status = isb.Status;
	}

	if (out_readed)
		*out_readed = isb.Information;

	return status;
}

_Success_ (NT_SUCCESS (return))
NTSTATUS r_fs_readbytes (
	_In_ HANDLE hfile,
	_Out_ PR_BYTE_PTR out_buffer
)
{
	LARGE_INTEGER file_size;
	PR_BYTE buffer;
	PVOID buffer_ptr;
	ULONG_PTR length = 0;
	ULONG_PTR total_length;
	ULONG_PTR remaining;
	ULONG_PTR readed;
	ULONG allocated_length;
	NTSTATUS status;

	status = r_fs_getsize (NULL, hfile, &file_size);

	if (!NT_SUCCESS (status))
	{
		*out_buffer = NULL;

		return status;
	}

	if (!file_size.QuadPart || file_size.QuadPart > PR_SIZE_BUFFER_OVERFLOW)
	{
		*out_buffer = NULL;

		return STATUS_INSUFFICIENT_RESOURCES;
	}

	// the size is limited to PR_SIZE_BUFFER_OVERFLOW above, so it always fits
	// into ULONG_PTR, even on 32-bit builds.
	total_length = (ULONG_PTR)file_size.LowPart;

	buffer = r_obj_createbyte_ex (NULL, total_length);

	allocated_length = min (file_size.LowPart, PR_SIZE_BUFFER);
	buffer_ptr = r_mem_allocate (allocated_length);

	while (TRUE)
	{
		// never read or copy more than the allocated buffer can hold; the file
		// may have grown between the size query and the read (TOCTOU).
		remaining = total_length - length;

		if (!remaining)
			break;

		status = r_fs_readfile (hfile, buffer_ptr, min (allocated_length, (ULONG)remaining), &readed);

		if (status == STATUS_END_OF_FILE)
		{
			status = STATUS_SUCCESS;

			break;
		}

		if (!NT_SUCCESS (status) || !readed)
			break;

		if (readed > remaining)
			readed = remaining;

		RtlCopyMemory (PTR_ADD_OFFSET (buffer->buffer, length), buffer_ptr, readed);

		length += readed;
	}

	if (NT_SUCCESS (status))
	{
		*out_buffer = buffer;

		r_obj_setbytelength (buffer, length);
	}
	else
	{
		*out_buffer = NULL;

		r_obj_dereference (buffer);
	}

	r_mem_free (buffer_ptr);

	return status;
}

_Success_ (NT_SUCCESS (return))
NTSTATUS r_fs_setattributes (
	_In_opt_ HANDLE hfile,
	_In_opt_ PR_STRINGREF path,
	_In_ ULONG attributes
)
{
	FILE_BASIC_INFORMATION info = {0};
	IO_STATUS_BLOCK isb;
	HANDLE hfile_new = NULL;
	NTSTATUS status;

	if (!path && !hfile)
		return STATUS_INVALID_PARAMETER;

	if (path && !hfile)
	{
		status = r_fs_openfile (
			path,
			FILE_WRITE_ATTRIBUTES,
			FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
			FILE_OPEN_FOR_BACKUP_INTENT | FILE_OPEN_REPARSE_POINT,
			FALSE,
			&hfile_new
		);

		if (!NT_SUCCESS (status))
			return status;

		hfile = hfile_new;
	}

	info.FileAttributes = attributes | FILE_ATTRIBUTE_NORMAL;

	status = NtSetInformationFile (hfile, &isb, &info, sizeof (info), FileBasicInformation);

	if (hfile_new)
		NtClose (hfile_new);

	return status;
}

_Success_ (NT_SUCCESS (return))
NTSTATUS r_fs_setpos (
	_In_ HANDLE hfile,
	_In_ LONG64 new_pos
)
{
	FILE_POSITION_INFORMATION info = {0};
	IO_STATUS_BLOCK isb;
	NTSTATUS status;

	info.CurrentByteOffset.QuadPart = new_pos;

	status = NtSetInformationFile (hfile, &isb, &info, sizeof (info), FilePositionInformation);

	return status;
}

_Success_ (NT_SUCCESS (return))
NTSTATUS r_fs_setsize (
	_In_ HANDLE hfile,
	_In_ PLARGE_INTEGER new_size
)
{
	FILE_END_OF_FILE_INFORMATION info = {0};
	IO_STATUS_BLOCK isb;
	NTSTATUS status;

	RtlCopyMemory (&info.EndOfFile, new_size, sizeof (LARGE_INTEGER));

	status = NtSetInformationFile (hfile, &isb, &info, sizeof (info), FileEndOfFileInformation);

	return status;
}

_Success_ (NT_SUCCESS (return))
NTSTATUS r_fs_settimestamp (
	_In_ HANDLE hfile,
	_In_opt_ PFILETIME creation_time,
	_In_opt_ PFILETIME access_time,
	_In_opt_ PFILETIME write_time
)
{
	FILE_BASIC_INFORMATION info = {0};
	IO_STATUS_BLOCK isb;
	NTSTATUS status;

	if (creation_time)
	{
		info.CreationTime.HighPart = creation_time->dwHighDateTime;
		info.CreationTime.LowPart = creation_time->dwLowDateTime;
	}

	if (access_time)
	{
		info.LastAccessTime.HighPart = access_time->dwHighDateTime;
		info.LastAccessTime.LowPart = access_time->dwLowDateTime;
	}

	if (write_time)
	{
		info.LastWriteTime.HighPart = write_time->dwHighDateTime;
		info.LastWriteTime.LowPart = write_time->dwLowDateTime;
	}

	status = NtSetInformationFile (hfile, &isb, &info, sizeof (info), FileBasicInformation);

	return status;
}

_Success_ (NT_SUCCESS (return))
NTSTATUS r_fs_writefile (
	_In_ HANDLE hfile,
	_In_reads_bytes_ (length) PVOID buffer,
	_In_ ULONG length
)
{
	IO_STATUS_BLOCK isb;
	NTSTATUS status;

	status = NtWriteFile (hfile, NULL, NULL, NULL, &isb, buffer, length, NULL, NULL);

	if (status == STATUS_PENDING)
	{
		// STATUS_PENDING: the file object is asynchronous, so wait for the operation to finish
		r_sys_waitforsingleobject (hfile, INFINITE);

		status = isb.Status;
	}

	return status;
}
