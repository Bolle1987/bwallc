// rreg.c
// project sdk library
//
// Copyright (c) 2012-2025 Henry++

#include "routine.h"

HANDLE r_reg_getroothandle (
	_In_ HANDLE hroot
)
{
	static R_INITONCE init_once = PR_INITONCE_INIT;
	static HANDLE hkeyhkcr = NULL;
	static HANDLE hkeyhkcu = NULL;
	static HANDLE hkeyhklm = NULL;
	static HANDLE hkeyhku = NULL;
	static HANDLE hkeyhcc = NULL;

	NTSTATUS status;

	if (r_initonce_begin (&init_once))
	{
		status = r_reg_openkey (NULL, L"\\Registry\\Machine\\Software\\CLASSES", 0, MAXIMUM_ALLOWED, &hkeyhkcr);

		if (!NT_SUCCESS (status))
			RtlRaiseStatus (status);

		status = RtlOpenCurrentUser (MAXIMUM_ALLOWED, &hkeyhkcu);

		if (!NT_SUCCESS (status))
			RtlRaiseStatus (status);

		status = r_reg_openkey (NULL, L"\\Registry\\Machine", 0, MAXIMUM_ALLOWED, &hkeyhklm);

		if (!NT_SUCCESS (status))
			RtlRaiseStatus (status);

		status = r_reg_openkey (NULL, L"\\Registry\\User", 0, MAXIMUM_ALLOWED, &hkeyhku);

		if (!NT_SUCCESS (status))
			RtlRaiseStatus (status);

		status = r_reg_openkey (NULL, L"\\Registry\\Machine\\System\\CurrentControlSet\\Hardware Profiles\\Current", 0, MAXIMUM_ALLOWED, &hkeyhcc);

		if (!NT_SUCCESS (status))
			RtlRaiseStatus (status);

		// HKEY_DYN_DATA is left out: "\Registry\DynData" does not exist on NT based
		// systems (STATUS_OBJECT_NAME_NOT_FOUND)

		r_initonce_end (&init_once);
	}

	switch ((ULONG_PTR)hroot)
	{
		case HKEY_CLASSES_ROOT:
		{
			return hkeyhkcr;
		}

		case HKEY_CURRENT_USER:
		{
			return hkeyhkcu;
		}

		case HKEY_LOCAL_MACHINE:
		{
			return hkeyhklm;
		}

		case HKEY_USERS:
		{
			return hkeyhku;
		}

		case HKEY_CURRENT_CONFIG:
		{
			return hkeyhcc;
		}
	}

	return hroot;
}

_Success_ (NT_SUCCESS (return))
NTSTATUS r_reg_openkey (
	_In_opt_ HANDLE hroot,
	_In_opt_ LPCWSTR path,
	_In_ ULONG flags,
	_In_ ACCESS_MASK desired_access,
	_Out_ PHANDLE out_buffer
)
{
	OBJECT_ATTRIBUTES oa = {0};
	UNICODE_STRING us;
	HANDLE hroot_handle = NULL;
	HANDLE hkey;
	NTSTATUS status;

	if (hroot)
		hroot_handle = r_reg_getroothandle (hroot);

	r_obj_initializeunicodestring (&us, (LPWSTR)path);

	InitializeObjectAttributes (&oa, &us, OBJ_CASE_INSENSITIVE, hroot_handle, NULL);

	if (flags & REG_OPTION_OPEN_LINK)
		oa.Attributes |= OBJ_OPENLINK;

	status = NtOpenKeyEx (&hkey, desired_access, &oa, flags);

	if (NT_SUCCESS (status))
	{
		*out_buffer = hkey;
	}
	else
	{
		*out_buffer = NULL;
	}

	return status;
}

_Success_ (NT_SUCCESS (return))
NTSTATUS r_reg_deletevalue (
	_In_ HANDLE hkey,
	_In_opt_ LPWSTR value_name
)
{
	UNICODE_STRING us;
	NTSTATUS status;

	r_obj_initializeunicodestring (&us, value_name);

	status = NtDeleteValueKey (hkey, &us);

	return status;
}

// returns STATUS_NO_MORE_ENTRIES when no more items
_Success_ (NT_SUCCESS (return))
NTSTATUS r_reg_enumkey (
	_In_ HANDLE hkey,
	_In_ ULONG index,
	_Out_ PR_STRING_PTR out_name,
	_Out_opt_ PLONG64 out_timestamp
)
{
	PKEY_NODE_INFORMATION buffer;
	ULONG buffer_length = 0x100;
	NTSTATUS status;

	buffer = r_mem_allocate (buffer_length);

	status = NtEnumerateKey (hkey, index, KeyNodeInformation, buffer, buffer_length, &buffer_length);

	if (status == STATUS_BUFFER_OVERFLOW || status == STATUS_BUFFER_TOO_SMALL)
	{
		buffer = r_mem_reallocate (buffer, buffer_length);

		status = NtEnumerateKey (hkey, index, KeyNodeInformation, buffer, buffer_length, &buffer_length);
	}

	if (NT_SUCCESS (status))
	{
		*out_name = r_obj_createstring_ex (buffer->Name, buffer->NameLength);

		if (out_timestamp)
			*out_timestamp = r_unixtime_from_largeinteger (&buffer->LastWriteTime);
	}
	else
	{
		*out_name = NULL;

		if (out_timestamp)
			*out_timestamp = 0;
	}

	r_mem_free (buffer);

	return status;
}

_Success_ (NT_SUCCESS (return))
NTSTATUS r_reg_queryinfo (
	_In_ HANDLE hkey,
	_Out_opt_ PULONG out_length,
	_Out_opt_ PLONG64 out_timestamp
)
{
	KEY_FULL_INFORMATION full_info = {0};
	ULONG length = 0;
	NTSTATUS status;

	status = NtQueryKey (hkey, KeyFullInformation, &full_info, sizeof (KEY_FULL_INFORMATION), &length);

	if (NT_SUCCESS (status))
	{
		if (out_length)
			*out_length = full_info.MaxValueNameLength / sizeof (WCHAR);

		if (out_timestamp)
			*out_timestamp = r_unixtime_from_largeinteger (&full_info.LastWriteTime);
	}
	else
	{
		if (out_length)
			*out_length = 0;

		if (out_timestamp)
			*out_timestamp = 0;
	}

	return status;
}

_Success_ (NT_SUCCESS (return))
NTSTATUS r_reg_querybinary (
	_In_ HANDLE hkey,
	_In_opt_ LPWSTR value_name,
	_Out_ PR_BYTE_PTR out_buffer
)
{
	PR_BYTE bytes;
	ULONG buffer_length;
	ULONG type;
	NTSTATUS status;

	status = r_reg_queryvalue (hkey, value_name, NULL, 0, &buffer_length, &type);

	if (!NT_SUCCESS (status))
	{
		*out_buffer = NULL;

		return status;
	}

	if (type != REG_BINARY)
	{
		*out_buffer = NULL;

		return STATUS_OBJECT_TYPE_MISMATCH;
	}

	bytes = r_obj_createbyte_ex (NULL, buffer_length);

	status = r_reg_queryvalue (hkey, value_name, bytes->buffer, buffer_length, &buffer_length, NULL);

	if (NT_SUCCESS (status))
	{
		*out_buffer = bytes;
	}
	else
	{
		*out_buffer = NULL;

		r_obj_dereference (bytes);
	}

	return status;
}

_Success_ (NT_SUCCESS (return))
NTSTATUS r_reg_querystring (
	_In_ HANDLE hkey,
	_In_opt_ LPWSTR value_name,
	_Out_ PR_STRING_PTR out_string,
	_Out_opt_ PULONG out_type
)
{
	PR_STRING expanded_string;
	PR_STRING string;
	ULONG buffer_length;
	ULONG type;
	NTSTATUS status;

	status = r_reg_queryvalue (hkey, value_name, NULL, 0, &buffer_length, &type);

	if (!NT_SUCCESS (status))
	{
		*out_string = NULL;

		if (out_type)
			*out_type = type;

		return status;
	}

	if (out_type)
		*out_type = type;

	if (type != REG_SZ && type != REG_EXPAND_SZ && type != REG_MULTI_SZ)
	{
		*out_string = NULL;

		return STATUS_OBJECT_TYPE_MISMATCH;
	}

	// Room for the whole data in full characters. The terminator slot that
	// r_obj_createstring_ex always adds stays outside of what the query may write,
	// so a value stored without its own terminator (or with an odd length) still
	// ends up terminated below instead of overwriting the terminator.
	string = r_obj_createstring_ex (NULL, ALIGN_UP_BY (buffer_length, sizeof (WCHAR)));

	status = r_reg_queryvalue (hkey, value_name, string->buffer, (ULONG)string->length, &buffer_length, &type);

	if (status == STATUS_BUFFER_TOO_SMALL)
	{
		r_obj_movereference (&string, r_obj_createstring_ex (NULL, ALIGN_UP_BY (buffer_length, sizeof (WCHAR))));

		status = r_reg_queryvalue (hkey, value_name, string->buffer, (ULONG)string->length, &buffer_length, &type);
	}

	if (NT_SUCCESS (status))
	{
		// the value may have shrunk since the size query; an odd trailing byte is dropped
		string->length = buffer_length & ~(ULONG)(sizeof (WCHAR) - 1);

		// the stored terminator is not part of the string (an empty value may lack it)
		if (string->length >= sizeof (WCHAR) && string->buffer[string->length / sizeof (WCHAR) - 1] == UNICODE_NULL)
			string->length -= sizeof (WCHAR);

		r_str_writenullterminator (&string->sr);

		// REG_MULTI_SZ keeps its inner separators, a plain string ends at its first NUL
		if (type != REG_MULTI_SZ)
			r_str_trimtonullterminator (&string->sr);

		if (type == REG_EXPAND_SZ)
		{
			status = r_str_environmentexpandstring (NULL, &string->sr, &expanded_string);

			if (NT_SUCCESS (status))
				r_obj_movereference (&string, expanded_string);
		}

		*out_string = string;
	}
	else
	{
		*out_string = NULL;

		r_obj_dereference (string);
	}

	return status;
}

_Success_ (NT_SUCCESS (return))
NTSTATUS r_reg_queryulong (
	_In_ HANDLE hkey,
	_In_opt_ LPWSTR value_name,
	_Out_ PULONG out_buffer
)
{
	ULONG buffer_length;
	ULONG buffer = 0;
	ULONG type;
	NTSTATUS status;

	status = r_reg_queryvalue (hkey, value_name, &buffer, sizeof (buffer), &buffer_length, &type);

	if (!NT_SUCCESS (status))
	{
		*out_buffer = 0;

		return status;
	}

	if (type != REG_DWORD || buffer_length != sizeof (buffer))
	{
		*out_buffer = 0;

		return STATUS_OBJECT_TYPE_MISMATCH;
	}

	*out_buffer = buffer;

	return status;
}

_Success_ (NT_SUCCESS (return))
NTSTATUS r_reg_queryvalue (
	_In_ HANDLE hkey,
	_In_opt_ LPWSTR value_name,
	_Out_writes_bytes_opt_ (buffer_length) PVOID out_buffer,
	_In_ ULONG buffer_length,
	_Out_opt_ PULONG out_length,
	_Out_opt_ PULONG out_type
)
{
	PKEY_VALUE_PARTIAL_INFORMATION value_info;
	UNICODE_STRING us;
	ULONG return_length;
	NTSTATUS status;

	r_obj_initializeunicodestring (&us, value_name);

	status = NtQueryValueKey (hkey, &us, KeyValuePartialInformation, NULL, 0, &return_length);

	if (status != STATUS_BUFFER_OVERFLOW && status != STATUS_BUFFER_TOO_SMALL)
	{
		if (out_buffer)
			RtlZeroMemory (out_buffer, min (buffer_length, sizeof (UNICODE_NULL)));

		if (out_length)
			*out_length = 0;

		if (out_type)
			*out_type = REG_NONE;

		return status;
	}

	value_info = r_mem_allocate (return_length);

	status = NtQueryValueKey (hkey, &us, KeyValuePartialInformation, value_info, return_length, &return_length);

	if (NT_SUCCESS (status))
	{
		if (out_length)
			*out_length = value_info->DataLength;

		if (out_type)
			*out_type = value_info->Type;

		if (out_buffer)
		{
			// the value may have grown between the size query and this read, so
			// never copy more than the caller's buffer can hold.
			if (value_info->DataLength > buffer_length)
			{
				RtlZeroMemory (out_buffer, buffer_length);

				status = STATUS_BUFFER_TOO_SMALL;
			}
			else
			{
				RtlCopyMemory (out_buffer, value_info->Data, value_info->DataLength);
			}
		}
	}
	else
	{
		if (out_buffer)
			RtlZeroMemory (out_buffer, min (buffer_length, sizeof (UNICODE_NULL)));

		if (out_length)
			*out_length = 0;

		if (out_type)
			*out_type = REG_NONE;
	}

	r_mem_free (value_info);

	return status;
}

_Success_ (NT_SUCCESS (return))
NTSTATUS r_reg_setvalue (
	_In_ HANDLE hkey,
	_In_opt_ LPWSTR value_name,
	_In_ ULONG type,
	_In_reads_bytes_opt_ (buffer_length) PVOID buffer,
	_In_ ULONG buffer_length
)
{
	UNICODE_STRING us;
	NTSTATUS status;

	r_obj_initializeunicodestring (&us, value_name);

	status = NtSetValueKey (hkey, &us, 0, type, buffer, buffer_length);

	return status;
}
