// rpath.c
// project sdk library
//
// Copyright (c) 2012-2025 Henry++

#include "routine.h"

#include <pathcch.h>

#define SYMLINK_FLAG_RELATIVE 1

PR_STRING r_path_compact (
	_In_ PR_STRINGREF path,
	_In_ ULONG length
)
{
	R_STRINGREF ellipsis = PR_STRINGREF_INIT (L"\u2026");
	R_STRINGREF prefix;
	R_STRINGREF tail;
	ULONG_PTR path_length = r_str_getlength2 (path);
	ULONG_PTR tail_start = path_length;
	ULONG_PTR tail_length;
	ULONG_PTR prefix_length;

	if (path_length <= length)
		return r_obj_createstring2 (path);

	if (length <= 2)
		return r_obj_createstring_ex (ellipsis.buffer, length == 2 ? sizeof (WCHAR) : 0);

	while (tail_start && path->buffer[tail_start - 1] != L'\\' && path->buffer[tail_start - 1] != L'/')
		tail_start -= 1;

	tail_length = path_length - tail_start + 1;

	if (tail_start && tail_length <= length - 2)
	{
		prefix_length = length - 2 - tail_length;
		if (prefix_length && IS_HIGH_SURROGATE (path->buffer[prefix_length - 1]))
			prefix_length -= 1;

		r_obj_initializestringref_ex (&prefix, path->buffer, prefix_length * sizeof (WCHAR));
		r_obj_initializestringref_ex (&tail, path->buffer + tail_start - 1, tail_length * sizeof (WCHAR));

		return r_obj_concatstringrefs (3, &prefix, &ellipsis, &tail);
	}

	if (tail_start && length >= 4)
	{
		tail_length = length - 3;
		if (IS_HIGH_SURROGATE (path->buffer[tail_start + tail_length - 2]))
			tail_length -= 1;

		r_obj_initializestringref_ex (&tail, path->buffer + tail_start - 1, tail_length * sizeof (WCHAR));

		return r_obj_concatstringrefs (3, &ellipsis, &tail, &ellipsis);
	}

	prefix_length = length - 2;
	if (IS_HIGH_SURROGATE (path->buffer[prefix_length - 1]))
		prefix_length -= 1;

	r_obj_initializestringref_ex (&prefix, path->buffer, prefix_length * sizeof (WCHAR));

	return r_obj_concatstringrefs (2, &prefix, &ellipsis);
}

BOOLEAN r_path_geticon (
	_In_ PR_STRINGREF path,
	_Out_opt_ PLONG out_icon_id,
	_Out_opt_ HICON_PTR out_hicon
)
{
	SHFILEINFO shfi = {0};
	PR_STRINGREF sr;
	PR_STRING string = NULL;
	UINT flags = SHGFI_LARGEICON;
	BOOLEAN is_success = FALSE;

	if (!out_icon_id && !out_hicon)
		return FALSE;

	if (out_icon_id)
	{
		flags |= SHGFI_SYSICONINDEX;

		*out_icon_id = 0;
	}

	if (out_hicon)
	{
		flags |= SHGFI_ICON;

		*out_hicon = NULL;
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

	if (SHGetFileInfoW (sr->buffer, 0, &shfi, sizeof (SHFILEINFO), flags))
	{
		if (out_icon_id)
			*out_icon_id = shfi.iIcon;

		if (out_hicon)
			*out_hicon = shfi.hIcon; // the caller destroys it

		is_success = TRUE;
	}

	if (string)
		r_obj_dereference (string);

	return is_success;
}

_Ret_maybenull_
PR_STRING r_path_getbasedirectory (
	_In_ PR_STRINGREF path
)
{
	R_STRINGREF directory_part;
	R_STRINGREF basename_part;

	if (!r_path_getpathinfo (path, &directory_part, &basename_part))
		return NULL;

	return r_obj_createstring2 (&directory_part);
}

LPWSTR r_path_getbasename (
	_In_ PR_STRINGREF path
)
{
	R_STRINGREF directory_part;
	R_STRINGREF basename_part;

	if (!r_path_getpathinfo (path, &directory_part, &basename_part))
		return path->buffer;

	return basename_part.buffer;
}

PR_STRING r_path_getbasenamestring (
	_In_ PR_STRINGREF path
)
{
	R_STRINGREF directory_part;
	R_STRINGREF basename_part;

	if (!r_path_getpathinfo (path, &directory_part, &basename_part))
		return r_obj_createstring2 (path);

	return r_obj_createstring2 (&basename_part);
}

_Success_ (SUCCEEDED (return))
HRESULT r_path_getknownfolder (
	_In_ LPCGUID rfid,
	_In_ ULONG flags,
	_In_opt_ LPCWSTR append,
	_Out_ PR_STRING_PTR out_buffer
)
{
	PR_STRING string;
	LPWSTR buffer;
	ULONG_PTR append_length;
	HRESULT status;

	status = SHGetKnownFolderPath (rfid, flags | KF_FLAG_DONT_VERIFY, NULL, &buffer);

	if (SUCCEEDED (status))
	{
		append_length = append ? r_str_getlength (append) * sizeof (WCHAR) : 0;

		string = r_obj_createstring_ex (buffer, (r_str_getlength (buffer) * sizeof (WCHAR)) + append_length);

		r_str_trimtonullterminator (&string->sr);

		if (append)
		{
			RtlCopyMemory (&string->buffer[r_str_getlength2 (&string->sr)], append, append_length + sizeof (UNICODE_NULL));

			string->length += append_length;
		}

		*out_buffer = string;

		CoTaskMemFree (buffer);
	}
	else
	{
		*out_buffer = NULL;
	}

	return status;
}

_Success_ (return)
BOOLEAN r_path_getpathinfo (
	_In_ PR_STRINGREF path,
	_Out_opt_ PR_STRINGREF directory,
	_Out_opt_ PR_STRINGREF basename
)
{
	R_STRINGREF directory_part;
	R_STRINGREF basename_part;
	BOOLEAN is_success;

	if (!directory && !basename)
		return FALSE;

	is_success = r_str_splitatlastchar (path, OBJ_NAME_PATH_SEPARATOR, &directory_part, &basename_part);

	if (directory)
		r_obj_initializestringref2 (directory, &directory_part);

	if (basename)
		r_obj_initializestringref2 (basename, &basename_part);

	return is_success;
}

RTL_PATH_TYPE r_path_getnametype (
	_In_ PR_STRINGREF path
)
{
	// RtlDetermineDosPathNameType_U
	if (path->buffer[0] == OBJ_NAME_PATH_SEPARATOR || path->buffer[0] == OBJ_NAME_ALTPATH_SEPARATOR)
	{
		if (path->buffer[1] == OBJ_NAME_PATH_SEPARATOR || path->buffer[1] == OBJ_NAME_ALTPATH_SEPARATOR)
		{
			if (path->buffer[2] == L'?' || path->buffer[2] == L'.')
			{
				if (path->buffer[3] == OBJ_NAME_PATH_SEPARATOR || path->buffer[3] == OBJ_NAME_ALTPATH_SEPARATOR)
					return RtlPathTypeLocalDevice;

				if (path->buffer[3] != UNICODE_NULL)
					return RtlPathTypeUncAbsolute;

				return RtlPathTypeRootLocalDevice;
			}

			return RtlPathTypeUncAbsolute;
		}

		return RtlPathTypeRooted;
	}
	else if (path->buffer[0] != UNICODE_NULL && path->buffer[1] == L':')
	{
		if (path->buffer[2] == OBJ_NAME_PATH_SEPARATOR || path->buffer[2] == OBJ_NAME_ALTPATH_SEPARATOR)
			return RtlPathTypeDriveAbsolute;

		return RtlPathTypeDriveRelative;
	}

	return RtlPathTypeRelative;
}

// is_fallback gives "<name>-old (2)<.ext>" for when the first copy cannot be replaced
PR_STRING r_path_getrotatedpath (
	_In_ PR_STRING path,
	_In_ BOOLEAN is_fallback
)
{
	LPCWSTR suffix;
	ULONG_PTR separator;
	ULONG_PTR dot;

	suffix = is_fallback ? L"-old (2)" : L"-old";

	separator = r_str_findlastchar (&path->sr, OBJ_NAME_PATH_SEPARATOR, FALSE);
	dot = r_str_findlastchar (&path->sr, L'.', FALSE);

	if (dot == SIZE_MAX || (separator != SIZE_MAX && dot < separator))
		return r_obj_concatstrings (2, path->buffer, suffix);

	return r_format_string (L"%.*s%s%s", (INT)dot, path->buffer, suffix, path->buffer + dot);
}

// on failure the log stays where it is, with the status of the first move
_Success_ (NT_SUCCESS (return))
NTSTATUS r_path_rotatefile (
	_In_ PR_STRING path,
	_Outptr_opt_result_maybenull_ PR_STRING_PTR out_path
)
{
	PR_STRING rotated_path;
	NTSTATUS status;
	NTSTATUS fallback_status;

	if (out_path)
		*out_path = NULL;

	rotated_path = r_path_getrotatedpath (path, FALSE);

	status = r_safepath_renamefile (path, r_path_getbasename (&rotated_path->sr));

	if (!NT_SUCCESS (status))
	{
		r_obj_movereference ((PVOID_PTR)&rotated_path, r_path_getrotatedpath (path, TRUE));

		fallback_status = r_safepath_renamefile (path, r_path_getbasename (&rotated_path->sr));

		if (NT_SUCCESS (fallback_status))
			status = fallback_status;
	}

	if (NT_SUCCESS (status) && out_path)
	{
		*out_path = rotated_path;
	}
	else
	{
		r_obj_dereference (rotated_path);
	}

	return status;
}

BOOLEAN r_path_hasrotatedfile (
	_In_ PR_STRING path
)
{
	PR_STRING rotated_path;
	BOOLEAN is_found = FALSE;

	for (ULONG i = 0; i < 2 && !is_found; i++)
	{
		rotated_path = r_path_getrotatedpath (path, i != 0);

		is_found = r_fs_exists (&rotated_path->sr);

		r_obj_dereference (rotated_path);
	}

	return is_found;
}

NTSTATUS r_path_deleterotatedfiles (
	_In_ PR_STRING path,
	_Outptr_result_maybenull_ PR_STRING_PTR out_failed
)
{
	PR_STRING rotated_path;
	NTSTATUS result = STATUS_SUCCESS;
	NTSTATUS status;

	*out_failed = NULL;

	for (ULONG i = 0; i < 2; i++)
	{
		rotated_path = r_path_getrotatedpath (path, i != 0);

		if (r_fs_exists (&rotated_path->sr))
		{
			status = r_safepath_deletefile (rotated_path);

			if (!NT_SUCCESS (status) && NT_SUCCESS (result))
			{
				result = status;
				*out_failed = r_obj_reference (rotated_path);
			}
		}

		r_obj_dereference (rotated_path);
	}

	return result;
}

_Success_ (NT_SUCCESS (return))
NTSTATUS r_path_makebackup (
	_In_ PR_STRING path,
	_In_ BOOLEAN is_removesourcefile
)
{
	SYSTEMTIME st;
	PR_STRING new_path;
	R_STRINGREF directory_part;
	R_STRINGREF basename_part;
	R_STRINGREF name_part;
	R_STRINGREF extension_part;
	PR_STRING directory;
	NTSTATUS status;

	r_obj_initializestringref2 (&directory_part, &path->sr);

	r_path_getpathinfo (&directory_part, &directory_part, &basename_part);

	if (!r_str_splitatlastchar (&basename_part, L'.', &name_part, &extension_part))
	{
		name_part = basename_part;
		extension_part.buffer = NULL;
		extension_part.length = 0;
	}

	directory = r_format_string (L"%.*s\\backup", (INT)(directory_part.length / sizeof (WCHAR)), directory_part.buffer);

	if (!r_fs_exists (&directory->sr))
		r_fs_createdirectory (&directory->sr);

	r_unixtime_to_localsystemtime (r_unixtime_now (), &st);

	for (ULONG attempt = 0; attempt < 1000; attempt++)
	{
		WCHAR suffix[16] = {0};

		if (attempt)
			r_str_printf (suffix, RTL_NUMBER_OF (suffix), L"-%04lu", attempt);

		new_path = r_format_string (
			L"%s\\%.*s-%04d%02d%02d-%02d%02d%02d%s%s%.*s",
			directory->buffer, (INT)(name_part.length / sizeof (WCHAR)), name_part.buffer,
			st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond,
			suffix, extension_part.length ? L"." : L"",
			(INT)(extension_part.length / sizeof (WCHAR)), extension_part.buffer ? extension_part.buffer : L""
		);

		status = is_removesourcefile ? r_fs_movefile (&path->sr, &new_path->sr, TRUE) : r_fs_copyfile (&path->sr, &new_path->sr, TRUE);

		r_obj_dereference (new_path);

		if (status != STATUS_OBJECT_NAME_COLLISION)
			break;
	}

	r_obj_dereference (directory);

	return status;
}

// Source: https://github.com/processhacker2/processhacker

_Success_ (return)
BOOLEAN r_path_parsecommandlinefuzzy (
	_In_ PR_STRINGREF args,
	_Out_ PR_STRINGREF out_path,
	_Out_opt_ PR_STRINGREF out_command_line,
	_Out_opt_ PR_STRING_PTR out_full_file_name
)
{
	R_STRINGREF whitespace = PR_STRINGREF_INIT (L" \t");
	R_STRINGREF remaining_part;
	R_STRINGREF current_part;
	R_STRINGREF arguments;
	R_STRINGREF temp = {0};
	R_STRINGREF prefix;
	R_STRINGREF args_sr;
	PR_STRING file_path = NULL;
	WCHAR original_char;
	LPWSTR extension;
	NTSTATUS status;

	r_obj_initializestringref2 (&args_sr, args);

	r_str_trimstring (&args_sr, &whitespace, 0);

	if (r_obj_isstringempty2 (&args_sr))
	{
		r_obj_initializestringrefempty (out_path);

		if (out_command_line)
			r_obj_initializestringrefempty (out_command_line);

		if (out_full_file_name)
			*out_full_file_name = NULL;

		return FALSE;
	}

	extension = (r_str_findchar (&args_sr, L'.', FALSE) == SIZE_MAX) ? L".exe" : NULL;

	if (*args_sr.buffer == L'"')
	{
		r_str_skiplength (&args_sr, sizeof (WCHAR));

		if (!r_str_splitatchar (&args_sr, L'"', &args_sr, &arguments))
		{
			r_str_skiplength (&args_sr, -(LONG_PTR)sizeof (WCHAR));

			if (out_command_line)
				r_obj_initializestringrefempty (out_command_line);

			if (out_full_file_name)
				*out_full_file_name = NULL;

			return FALSE;
		}

		r_str_trimstring (&arguments, &whitespace, PR_TRIM_START_ONLY);

		r_obj_initializestringref2 (out_path, &args_sr);

		if (out_command_line)
			r_obj_initializestringref2 (out_command_line, &arguments);

		if (out_full_file_name)
		{
			status = r_path_search (NULL, &args_sr, extension, &file_path);

			if (NT_SUCCESS (status))
			{
				*out_full_file_name = file_path;
			}
			else
			{
				*out_full_file_name = NULL;
			}
		}

		return TRUE;
	}

	// tries ever longer prefixes of the command line as the file name, without trimming each part:
	// a file name can carry spaces before its extension ("Internet  .exe")

	temp.buffer = r_mem_allocate (args_sr.length + sizeof (UNICODE_NULL));

	RtlCopyMemory (temp.buffer, args_sr.buffer, args_sr.length);

	temp.buffer[r_str_getlength2 (&args_sr)] = UNICODE_NULL;
	temp.length = args_sr.length;

	r_obj_initializestringref2 (&remaining_part, &temp);

	while (remaining_part.length != 0)
	{
		r_str_splitatchar (&remaining_part, L' ', &current_part, &remaining_part);

		// everything up to the end of the current part, terminated in place for the file system
		// calls and restored right after them, so every candidate comes from the unchanged
		// command line
		prefix.buffer = temp.buffer;
		prefix.length = (ULONG_PTR)PTR_SUB_OFFSET (current_part.buffer, temp.buffer) + current_part.length;

		original_char = prefix.buffer[r_str_getlength2 (&prefix)];

		r_str_writenullterminator (&prefix);

		if (r_fs_isdirectory (&prefix))
		{
			status = STATUS_FILE_IS_A_DIRECTORY;
		}
		else
		{
			status = r_path_search (NULL, &prefix, extension, &file_path);
		}

		prefix.buffer[r_str_getlength2 (&prefix)] = original_char;

		if (NT_SUCCESS (status))
		{
			out_path->buffer = args_sr.buffer;
			out_path->length = (ULONG_PTR)PTR_SUB_OFFSET (current_part.buffer, temp.buffer) + current_part.length;

			r_str_trimstring (&remaining_part, &whitespace, PR_TRIM_START_ONLY);

			if (out_command_line)
			{
				if (remaining_part.length)
				{
					out_command_line->buffer = PTR_ADD_OFFSET (args_sr.buffer, PTR_SUB_OFFSET (remaining_part.buffer, temp.buffer));
					out_command_line->length = args_sr.length - (ULONG_PTR)PTR_SUB_OFFSET (remaining_part.buffer, temp.buffer);
				}
				else
				{
					r_obj_initializestringrefempty (out_command_line);
				}
			}

			if (out_full_file_name)
			{
				*out_full_file_name = file_path;
			}
			else
			{
				if (file_path)
					r_obj_dereference (file_path);
			}

			r_mem_free (temp.buffer);

			return TRUE;
		}
	}

	r_mem_free (temp.buffer);

	r_obj_initializestringref2 (out_path, args);

	if (out_command_line)
		r_obj_initializestringrefempty (out_command_line);

	if (out_full_file_name)
		*out_full_file_name = NULL;

	return FALSE;
}

_Ret_maybenull_
PR_STRING r_path_resolvedeviceprefix (
	_In_ PR_STRINGREF path
)
{
	PROCESS_DEVICEMAP_INFORMATION_EX device_map = {0};

	OBJECT_ATTRIBUTES oa = {0};
	UNICODE_STRING device_name;
	UNICODE_STRING device_prefix;
	R_STRINGREF device_prefix_sr;
	WCHAR device_prefix_buffer[PR_DEVICE_PREFIX_LENGTH] = {0};
	WCHAR device_name_buffer[7] = L"\\??\\?:";
	PR_STRING string;
	HANDLE link_handle;
	ULONG_PTR prefix_length;
	ULONG flags;
	NTSTATUS status;

	status = NtQueryInformationProcess (NtCurrentProcess (), ProcessDeviceMap, &device_map, sizeof (device_map), NULL);

	if (!NT_SUCCESS (status))
		return NULL;

	flags = OBJ_CASE_INSENSITIVE | OBJ_DONT_REPARSE;

	for (ULONG i = 0; i < PR_DEVICE_COUNT; i++)
	{
		if (device_map.Query.DriveMap)
		{
			if (!(device_map.Query.DriveMap & (0x01 << i)))
				continue;
		}

		device_name_buffer[4] = L'A' + (WCHAR)i;

		r_obj_initializeunicodestring_ex (
			&device_name,
			device_name_buffer,
			(RTL_NUMBER_OF (device_name_buffer) - 1) * sizeof (WCHAR),
			RTL_NUMBER_OF (device_name_buffer) * sizeof (WCHAR)
		);

		InitializeObjectAttributes (&oa, &device_name, flags, NULL, NULL);

		status = NtOpenSymbolicLinkObject (&link_handle, SYMBOLIC_LINK_QUERY, &oa);

		if (NT_SUCCESS (status))
		{
			r_obj_initializeunicodestring_ex (&device_prefix, device_prefix_buffer, 0, RTL_NUMBER_OF (device_prefix_buffer) * sizeof (WCHAR));

			status = NtQuerySymbolicLinkObject (link_handle, &device_prefix, NULL);

			if (NT_SUCCESS (status))
			{
				r_obj_initializestringref3 (&device_prefix_sr, &device_prefix);

				if (r_str_isstartswith (path, &device_prefix_sr, TRUE))
				{
					prefix_length = r_str_getlength3 (&device_prefix);

					// To ensure we match the longest prefix, make sure the next character is a
					// backslash or the path is equal to the prefix.
					if (path->length == device_prefix.Length || path->buffer[prefix_length] == OBJ_NAME_PATH_SEPARATOR)
					{
						string = r_obj_createstring_ex (NULL, (2 * sizeof (WCHAR)) + path->length - device_prefix.Length);

						string->buffer[0] = L'A' + (WCHAR)i;
						string->buffer[1] = L':';

						RtlCopyMemory (&string->buffer[2], &path->buffer[prefix_length], path->length - device_prefix.Length);

						r_str_trimtonullterminator (&string->sr);

						NtClose (link_handle);

						return string;
					}
				}
			}

			NtClose (link_handle);
		}
	}

	return NULL;
}

// device map link resolution misses custom file systems (btrfs, for example), so the \\GLOBAL??
// objects are enumerated instead

_Ret_maybenull_
PR_STRING r_path_resolvedeviceprefix_workaround (
	_In_ PR_STRINGREF path
)
{
	WCHAR device_prefix_buffer[PR_DEVICE_PREFIX_LENGTH] = {0};
	POBJECT_DIRECTORY_INFORMATION directory_entry;
	POBJECT_DIRECTORY_INFORMATION directory_info;
	OBJECT_ATTRIBUTES oa = {0};
	UNICODE_STRING device_prefix;
	R_STRINGREF device_prefix_sr;
	PR_STRING string;
	HANDLE link_handle;
	HANDLE directory_handle;
	ULONG_PTR prefix_length;
	ULONG query_context = 0;
	ULONG buffer_length;
	ULONG i;
	ULONG flags;
	BOOLEAN is_firsttime = TRUE;
	NTSTATUS status;

	RtlInitUnicodeString (&device_prefix, L"\\GLOBAL??");

	InitializeObjectAttributes (&oa, &device_prefix, OBJ_CASE_INSENSITIVE, NULL, NULL);

	status = NtOpenDirectoryObject (&directory_handle, DIRECTORY_QUERY, &oa);

	if (!NT_SUCCESS (status))
		return NULL;

	flags = OBJ_CASE_INSENSITIVE | OBJ_DONT_REPARSE;

	buffer_length = sizeof (OBJECT_DIRECTORY_INFORMATION) + (512 * sizeof (WCHAR));
	directory_entry = r_mem_allocate (buffer_length);

	while (TRUE)
	{
		while (TRUE)
		{
			status = NtQueryDirectoryObject (directory_handle, directory_entry, buffer_length, FALSE, is_firsttime, &query_context, NULL);

			if (status != STATUS_MORE_ENTRIES)
				break;

			if (directory_entry[0].Name.Buffer)
				break;

			if (buffer_length > PR_SIZE_BUFFER_OVERFLOW)
			{
				status = STATUS_INSUFFICIENT_RESOURCES;

				break;
			}

			buffer_length *= 2;

			directory_entry = r_mem_reallocate (directory_entry, buffer_length);
		}

		if (!NT_SUCCESS (status))
			break;

		i = 0;

		while (TRUE)
		{
			directory_info = &directory_entry[i];

			if (!directory_info->Name.Buffer)
				break;

			if (directory_info->Name.Length == (2 * sizeof (WCHAR)) && directory_info->Name.Buffer[1] == L':')
			{
				InitializeObjectAttributes (&oa, &directory_info->Name, flags, directory_handle, NULL);

				status = NtOpenSymbolicLinkObject (&link_handle, SYMBOLIC_LINK_QUERY, &oa);

				if (NT_SUCCESS (status))
				{
					r_obj_initializeunicodestring_ex (&device_prefix, device_prefix_buffer, 0, RTL_NUMBER_OF (device_prefix_buffer) * sizeof (WCHAR));

					status = NtQuerySymbolicLinkObject (link_handle, &device_prefix, NULL);

					if (NT_SUCCESS (status))
					{
						r_obj_initializestringref3 (&device_prefix_sr, &device_prefix);

						if (r_str_isstartswith (path, &device_prefix_sr, TRUE))
						{
							prefix_length = r_str_getlength3 (&device_prefix);

							// To ensure we match the longest prefix, make sure the next character is a
							// backslash or the path is equal to the prefix.
							if (path->length == device_prefix.Length || path->buffer[prefix_length] == OBJ_NAME_PATH_SEPARATOR)
							{
								string = r_obj_createstring_ex (NULL, (2 * sizeof (WCHAR)) + path->length - device_prefix.Length);

								string->buffer[0] = directory_info->Name.Buffer[0];
								string->buffer[1] = L':';

								RtlCopyMemory (&string->buffer[2], &path->buffer[prefix_length], path->length - device_prefix.Length);

								r_str_trimtonullterminator (&string->sr);

								r_mem_free (directory_entry);

								NtClose (link_handle);
								NtClose (directory_handle);

								return string;
							}
						}
					}

					NtClose (link_handle);
				}
			}

			i += 1;
		}

		if (status != STATUS_MORE_ENTRIES)
			break;

		is_firsttime = FALSE;
	}

	if (directory_entry)
		r_mem_free (directory_entry);

	NtClose (directory_handle);

	return NULL;
}

_Ret_maybenull_
PR_STRING r_path_resolvenetworkprefix (
	_In_ PR_STRINGREF path
)
{
	R_STRINGREF services_part_sr = PR_STRINGREF_INIT (L"System\\CurrentControlSet\\Services\\");
	R_STRINGREF provider_part_sr = PR_STRINGREF_INIT (L"\\NetworkProvider");
	R_STRINGREF remaining_part;
	R_STRINGREF first_part;
	PR_STRING device_name_string;
	PR_STRING provider_order;
	PR_STRING service_key;
	PR_STRING string;
	HANDLE hsvckey;
	HANDLE hkey;
	ULONG_PTR prefix_length;
	NTSTATUS status;

	status = r_reg_openkey (HKEY_LOCAL_MACHINE, L"System\\CurrentControlSet\\Control\\NetworkProvider\\Order", 0, KEY_READ, &hkey);

	if (!NT_SUCCESS (status))
		return NULL;

	status = r_reg_querystring (hkey, L"ProviderOrder", &provider_order, NULL);

	if (NT_SUCCESS (status))
	{
		r_obj_initializestringref2 (&remaining_part, &provider_order->sr);

		while (remaining_part.length != 0)
		{
			r_str_splitatchar (&remaining_part, L',', &first_part, &remaining_part);

			if (first_part.length != 0)
			{
				service_key = r_obj_concatstringrefs (
					3,
					&services_part_sr,
					&first_part,
					&provider_part_sr
				);

				status = r_reg_openkey (HKEY_LOCAL_MACHINE, service_key->buffer, 0, KEY_READ, &hsvckey);

				if (NT_SUCCESS (status))
				{
					status = r_reg_querystring (hsvckey, L"DeviceName", &device_name_string, NULL);

					if (NT_SUCCESS (status))
					{
						if (r_str_isstartswith (path, &device_name_string->sr, TRUE))
						{
							prefix_length = r_str_getlength2 (&device_name_string->sr);

							// To ensure we match the longest prefix, make sure the next character is a
							// backslash. Don't resolve if the name *is* the prefix. Otherwise, we will end
							// up with a useless string like "\".
							if (path->length != device_name_string->length && path->buffer[prefix_length] == OBJ_NAME_PATH_SEPARATOR)
							{
								string = r_obj_createstring_ex (NULL, sizeof (WCHAR) + path->length - device_name_string->length);

								string->buffer[0] = OBJ_NAME_PATH_SEPARATOR;

								RtlCopyMemory (&string->buffer[1], &path->buffer[prefix_length], path->length - device_name_string->length);

								r_str_trimtonullterminator (&string->sr);

								r_obj_dereference (device_name_string);
								r_obj_dereference (provider_order);
								r_obj_dereference (service_key);

								NtClose (hsvckey);
								NtClose (hkey);

								return string;
							}
						}

						r_obj_dereference (device_name_string);
					}

					NtClose (hsvckey);
				}

				r_obj_dereference (service_key);
			}
		}

		r_obj_dereference (provider_order);
	}

	NtClose (hkey);

	return NULL;
}

PR_STRING r_path_dospathfromnt (
	_In_ PR_STRINGREF path
)
{
	R_STRINGREF system_root;
	PR_STRING string;
	LPWSTR ptr;
	ULONG_PTR path_length;

	path_length = r_str_getlength2 (path);

	// "\??\" refers to \GLOBAL??\. Just remove it.
	if (r_str_isstartswith2 (path, L"\\??\\", TRUE))
	{
		string = r_obj_createstring_ex (NULL, path->length - 4 * sizeof (WCHAR));

		RtlCopyMemory (string->buffer, &path->buffer[4], path->length - 4 * sizeof (WCHAR));

		return string;
	}
	else if (r_str_isstartswith2 (path, L"\\systemroot", TRUE))
	{
		r_sys_getsystemroot (&system_root);

		string = r_obj_createstring_ex (NULL, system_root.length + path->length - 11 * sizeof (WCHAR));

		RtlCopyMemory (string->buffer, system_root.buffer, system_root.length);

		ptr = PTR_ADD_OFFSET (string->buffer, system_root.length);

		RtlCopyMemory (ptr, &path->buffer[11], path->length - 11 * sizeof (WCHAR));

		return string;
	}
	else if (r_str_isstartswith2 (path, L"system32\\", TRUE))
	{
		r_sys_getsystemroot (&system_root);

		string = r_obj_createstring_ex (NULL, system_root.length + sizeof (UNICODE_NULL) + path->length);

		RtlCopyMemory (string->buffer, system_root.buffer, system_root.length);

		string->buffer[r_str_getlength2 (&system_root)] = OBJ_NAME_PATH_SEPARATOR;

		ptr = PTR_ADD_OFFSET (string->buffer, system_root.length + sizeof (WCHAR));

		RtlCopyMemory (ptr, path->buffer, path->length);

		return string;
	}
	else if (r_str_isstartswith2 (path, L"SysWOW64\\", TRUE))
	{
		r_sys_getsystemroot (&system_root);

		string = r_obj_createstring_ex (NULL, system_root.length + sizeof (UNICODE_NULL) + path->length);

		RtlCopyMemory (string->buffer, system_root.buffer, system_root.length);

		string->buffer[r_str_getlength2 (&system_root)] = OBJ_NAME_PATH_SEPARATOR;

		ptr = PTR_ADD_OFFSET (string->buffer, system_root.length + sizeof (UNICODE_NULL));

		RtlCopyMemory (ptr, path->buffer, path->length);

		return string;
	}
	else if (r_str_isstartswith2 (path, L"\\device\\", TRUE))
	{
		// network share
		if (r_str_isstartswith2 (path, L"\\device\\mup", TRUE))
		{
			if (path_length != 11 && path->buffer[11] == OBJ_NAME_PATH_SEPARATOR)
			{
				string = r_obj_concatstrings (
					2,
					L"\\",
					path->buffer + 11
				);

				return string;
			}
		}
		// network share
		else if (r_str_isstartswith2 (path, L"\\device\\lanmanredirector", TRUE))
		{
			if (path_length != 24 && path->buffer[24] == OBJ_NAME_PATH_SEPARATOR)
			{
				string = r_obj_concatstrings (
					2,
					L"\\",
					path->buffer + 24
				);

				return string;
			}
		}
		else
		{
			string = r_path_resolvedeviceprefix (path);

			if (string)
				return string;

			string = r_path_resolvedeviceprefix_workaround (path);

			if (string)
				return string;

			string = r_path_resolvenetworkprefix (path);

			if (string)
				return string;
		}
	}

	return r_obj_createstring2 (path);
}

_Ret_maybenull_
PR_STRING r_path_getlinktarget (
	_In_ PR_STRINGREF path
)
{
	struct
	{
		ULONG tag;
		USHORT data_length;
		USHORT reserved;
		USHORT target_offset;
		USHORT target_length;
		USHORT print_offset;
		USHORT print_length;
		ULONG flags;
		WCHAR names[1];
	} *link;
	IO_STATUS_BLOCK isb;
	PR_STRING directory;
	PR_STRING string = NULL;
	LPWSTR full_path;
	HANDLE hfile;
	ULONG names_offset;
	NTSTATUS status;

	status = r_fs_openfile (
		path,
		FILE_READ_ATTRIBUTES,
		FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
		FILE_OPEN_FOR_BACKUP_INTENT | FILE_OPEN_REPARSE_POINT,
		FALSE,
		&hfile
	);

	if (!NT_SUCCESS (status))
		return NULL;

	link = r_mem_allocate (MAXIMUM_REPARSE_DATA_BUFFER_SIZE);
	names_offset = (ULONG)((PBYTE)link->names - (PBYTE)link);

	status = NtFsControlFile (hfile, NULL, NULL, NULL, &isb, FSCTL_GET_REPARSE_POINT, NULL, 0, link, MAXIMUM_REPARSE_DATA_BUFFER_SIZE);

	NtClose (hfile);

	if (NT_SUCCESS (status) && link->tag == IO_REPARSE_TAG_SYMLINK && link->target_length && names_offset + link->target_offset + link->target_length <= isb.Information)
	{
		string = r_obj_createstring_ex (PTR_ADD_OFFSET (link->names, link->target_offset), link->target_length);

		if (link->flags & SYMLINK_FLAG_RELATIVE)
		{
			directory = r_path_getbasedirectory (path);

			if (directory && SUCCEEDED (PathAllocCombine (directory->buffer, string->buffer, PATHCCH_ALLOW_LONG_PATHS, &full_path)))
			{
				r_obj_movereference ((PVOID_PTR)&string, r_obj_createstring (full_path));

				LocalFree (full_path);
			}
			else
			{
				SAFE_DELETE_REFERENCE (string);
			}

			if (directory)
				r_obj_dereference (directory);
		}
		else if (r_str_isstartswith2 (&string->sr, L"\\??\\", FALSE))
		{
			if (r_str_getlength2 (&string->sr) > 5 && string->buffer[5] == L':')
				r_obj_movereference ((PVOID_PTR)&string, r_obj_createstring (string->buffer + 4));
			else
				string->buffer[1] = OBJ_NAME_PATH_SEPARATOR;
		}
	}

	r_mem_free (link);

	return string;
}

_Success_ (NT_SUCCESS (return))
NTSTATUS r_path_ntpathfromdos (
	_In_ PR_STRINGREF path,
	_In_ BOOLEAN is_lowercase,
	_In_ BOOLEAN is_followlink,
	_Out_ PR_STRING_PTR out_buffer
)
{
	POBJECT_NAME_INFORMATION obj_name_info;
	HANDLE hfile;
	PR_STRING string;
	ULONG buffer_length;
	ULONG attributes;
	ULONG attempts = 6;
	NTSTATUS status;

	r_fs_getattributes (path, &attributes);

	status = r_fs_openfile (
		path,
		is_followlink ? FILE_READ_ATTRIBUTES : GENERIC_READ,
		FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
		FILE_OPEN_FOR_BACKUP_INTENT | (is_followlink ? 0 : FILE_OPEN_REPARSE_POINT),
		attributes & FILE_ATTRIBUTE_DIRECTORY ? TRUE : FALSE,
		&hfile
	);

	if (!NT_SUCCESS (status))
	{
		*out_buffer = NULL;

		return status;
	}

	buffer_length = sizeof (OBJECT_NAME_INFORMATION) + (512 * sizeof (WCHAR));
	obj_name_info = r_mem_allocate (buffer_length);

	do
	{
		status = NtQueryObject (hfile, ObjectNameInformation, obj_name_info, buffer_length, &buffer_length);

		if (status == STATUS_BUFFER_OVERFLOW || status == STATUS_INFO_LENGTH_MISMATCH || status == STATUS_BUFFER_TOO_SMALL)
		{
			if (buffer_length > PR_SIZE_BUFFER_OVERFLOW)
			{
				status = STATUS_INSUFFICIENT_RESOURCES;

				break;
			}

			obj_name_info = r_mem_reallocate (obj_name_info, buffer_length);
		}
		else
		{
			break;
		}
	}
	while (--attempts);

	if (NT_SUCCESS (status))
	{
		string = r_obj_createstring3 (&obj_name_info->Name);

		if (is_lowercase)
			r_str_tolower (&string->sr);

		*out_buffer = string;
	}
	else
	{
		*out_buffer = NULL;
	}

	r_mem_free (obj_name_info);

	NtClose (hfile);

	return status;
}

_Success_ (NT_SUCCESS (return))
NTSTATUS r_path_search (
	_In_opt_ PR_STRINGREF path,
	_In_ PR_STRINGREF filename,
	_In_opt_ LPWSTR extension,
	_Out_ PR_STRING_PTR out_buffer
)
{
	R_STRINGREF env = PR_STRINGREF_INIT (L"%PATH%");
	UNICODE_STRING extension_us;
	UNICODE_STRING filename_us;
	UNICODE_STRING buffer = {0};
	UNICODE_STRING path_us;
	PR_STRING full_path = NULL;
	PR_STRING string = NULL;
	ULONG_PTR return_length = 0;
	ULONG flags = RTL_DOS_SEARCH_PATH_FLAG_DISALLOW_DOT_RELATIVE_PATH_SEARCH | RTL_DOS_SEARCH_PATH_FLAG_APPLY_DEFAULT_EXTENSION_WHEN_NOT_RELATIVE_PATH_EVEN_IF_FILE_HAS_EXTENSION;
	NTSTATUS status;

	if (path)
	{
		r_obj_initializeunicodestring2 (&path_us, path);
	}
	else
	{
		// works as RtlGetSearchPath
		status = r_str_environmentexpandstring (NULL, &env, &string);

		if (!NT_SUCCESS (status))
		{
			*out_buffer = NULL;

			return status;
		}

		r_obj_initializeunicodestring2 (&path_us, &string->sr);

		flags |= RTL_DOS_SEARCH_PATH_FLAG_APPLY_ISOLATION_REDIRECTION;
	}

	r_obj_initializeunicodestring2 (&filename_us, filename);
	r_obj_initializeunicodestring (&extension_us, extension);

	status = RtlDosSearchPath_Ustr (flags, &path_us, &filename_us, &extension_us, NULL, NULL, NULL, NULL, &return_length);

	// the size query returns STATUS_SUCCESS instead of STATUS_BUFFER_TOO_SMALL in some cases
	if (status == STATUS_SUCCESS || status == STATUS_BUFFER_TOO_SMALL)
	{
		full_path = r_obj_createstring_ex (NULL, return_length * sizeof (WCHAR));

		r_obj_initializeunicodestring_ex (&buffer, full_path->buffer, 0, (ULONG)full_path->length);

		// return can be STATUS_NO_SUCH_FILE
		status = RtlDosSearchPath_Ustr (flags, &path_us, &filename_us, &extension_us, &buffer, NULL, NULL, NULL, NULL);
	}

	if (NT_SUCCESS (status))
	{
		// RtlDosSearchPath_Ustr reports the written length without the trailing
		// null, while the allocation above includes it.
		if (full_path)
			r_str_setlength (&full_path->sr, buffer.Length); // terminate

		*out_buffer = full_path;
	}
	else
	{
		if (full_path)
			r_obj_dereference (full_path);

		*out_buffer = NULL;
	}

	if (string)
		r_obj_dereference (string);

	return status;
}
