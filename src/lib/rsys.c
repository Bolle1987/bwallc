// rsys.c
// project sdk library
//
// Copyright (c) 2012-2025 Henry++

#include "routine.h"

static BOOLEAN r_str_isformattemplate (
	_In_ PR_STRINGREF string
)
{
	// a message table entry is a finished sentence only when it has no unfilled slot left.
	// both flavours count: printf conversions (%p/%s/%d/%x/%c/%u/%l...) used by ntdll's
	// hard-error texts, and FormatMessage inserts (%1..%9). "%%" is an escaped percent sign
	// and "%0"/"% " are formatting directives, none of which leave a visible hole.
	for (SIZE_T i = 0; i + 1 < (string->length / sizeof (WCHAR)); i++)
	{
		if (string->buffer[i] != L'%')
			continue;

		switch (string->buffer[i + 1])
		{
			case L'%':
			case L'0':
			case L' ':
			case L'\r':
			case L'\n':
			{
				i += 1; // consume the escaped pair, so "%%s" is not read as an "%s" slot

				break;
			}

			default:
			{
				return TRUE;
			}
		}
	}

	return FALSE;
}

_Success_ (NT_SUCCESS (return))
NTSTATUS r_sys_formatmessage (
	_In_ ULONG error_code,
	_In_ PVOID hinst,
	_In_opt_ ULONG lang_id,
	_Out_ PR_STRING_PTR out_buffer
)
{
	PMESSAGE_RESOURCE_ENTRY entry;
	PR_STRING string;
	R_BYTEREF bytes;
	LCID locale_id;
	NTSTATUS status;

	// RT_MESSAGETABLE
	status = RtlFindMessage (hinst, 0xB, lang_id, error_code, &entry);

	if (!NT_SUCCESS (status))
	{
		r_locale_getlcid (FALSE, &locale_id);

		status = RtlFindMessage (hinst, 0xB, locale_id, error_code, &entry);
	}

	if (!NT_SUCCESS (status))
		status = RtlFindMessage (hinst, 0xB, MAKELANGID (LANG_ENGLISH, SUBLANG_ENGLISH_US), error_code, &entry);

	if (NT_SUCCESS (status))
	{
		if (entry->Flags & MESSAGE_RESOURCE_UNICODE)
		{
			string = r_obj_createstring ((LPCWSTR)entry->Text);
		}
		else if (entry->Flags & MESSAGE_RESOURCE_UTF8)
		{
			r_obj_initializebyteref_ex (&bytes, entry->Text, entry->Length);

			r_str_utf8toutf16 (&bytes, &string);
		}
		else
		{
			r_obj_initializebyteref_ex (&bytes, entry->Text, entry->Length);

			r_str_multibyte2unicode (&bytes, &string);
		}

		// ntdll's hard-error texts carry printf placeholders, others FormatMessage inserts (%1, %2); only the
		// raiser of the status has the values, so such a template counts as no usable message
		if (string && r_str_isformattemplate (&string->sr))
		{
			r_obj_dereference (string);

			*out_buffer = NULL;

			return STATUS_NOT_FOUND;
		}

		*out_buffer = string;
	}
	else
	{
		*out_buffer = NULL;
	}

	return status;
}

PR_TOKEN_ATTRIBUTES r_sys_getcurrenttoken ()
{
	static R_INITONCE init_once = PR_INITONCE_INIT;
	static R_TOKEN_ATTRIBUTES attributes = {0};

	TOKEN_ELEVATION elevation = {0};
	PTOKEN_USER token_user = NULL;
	HANDLE token_handle = NULL;
	ULONG return_length;
	NTSTATUS status;

	if (r_initonce_begin (&init_once))
	{
		// a pseudo handle, it is not closed
		token_handle = NtCurrentProcessToken ();

		status = NtQueryInformationToken (token_handle, TokenElevation, &elevation, sizeof (TOKEN_ELEVATION), &return_length);

		if (NT_SUCCESS (status))
			attributes.is_elevated = !!elevation.TokenIsElevated;

		status = r_sys_querytokeninformation (token_handle, TokenUser, &token_user);

		if (NT_SUCCESS (status))
		{
			attributes.token_sid = r_mem_allocateandcopy (token_user->User.Sid, RtlLengthSid (token_user->User.Sid));

			r_mem_free (token_user);
		}

		r_initonce_end (&init_once);
	}

	return &attributes;
}

_Success_ (NT_SUCCESS (return))
NTSTATUS r_sys_getenvironmentvariable (
	_In_opt_ PVOID environment,
	_In_ PR_STRINGREF name_sr,
	_Out_ PR_STRING_PTR out_buffer
)
{
	UNICODE_STRING value_us = {0};
	UNICODE_STRING name_us;
	NTSTATUS status;

	r_obj_initializeunicodestring2 (&name_us, name_sr);

	value_us.Length = 0x100 * sizeof (WCHAR);
	value_us.MaximumLength = value_us.Length + sizeof (UNICODE_NULL);
	value_us.Buffer = r_mem_allocate (value_us.MaximumLength);

	status = RtlQueryEnvironmentVariable_U (environment, &name_us, &value_us);

	if (status == STATUS_BUFFER_TOO_SMALL)
	{
		value_us.MaximumLength = value_us.Length + sizeof (UNICODE_NULL) > UNICODE_STRING_MAX_BYTES ? value_us.Length : value_us.Length + sizeof (UNICODE_NULL);
		value_us.Buffer = r_mem_reallocate (value_us.Buffer, value_us.MaximumLength);

		status = RtlQueryEnvironmentVariable_U (environment, &name_us, &value_us);
	}

	if (NT_SUCCESS (status))
	{
		*out_buffer = r_obj_createstring3 (&value_us);
	}
	else
	{
		*out_buffer = NULL;
	}

	r_mem_free (value_us.Buffer);

	return status;
}

_Ret_maybenull_
PR_STRING r_sys_getkernelfilename (
	_In_ BOOLEAN is_ntpathtodos
)
{
	UCHAR buffer[FIELD_OFFSET (RTL_PROCESS_MODULES, Modules) + sizeof (RTL_PROCESS_MODULE_INFORMATION)] = {0};
	PRTL_PROCESS_MODULES modules;
	R_BYTEREF br;
	PR_STRING string;
	ULONG length;
	NTSTATUS status;

	modules = (PRTL_PROCESS_MODULES)buffer;
	length = sizeof (buffer);

	status = NtQuerySystemInformation (SystemModuleInformation, modules, length, &length);

	if (status != STATUS_SUCCESS && status != STATUS_INFO_LENGTH_MISMATCH)
		return NULL;

	if (status == STATUS_SUCCESS && modules->NumberOfModules < 1)
		return NULL;

	r_obj_initializebyteref (&br, modules->Modules[0].FullPathName);

	r_str_utf8toutf16 (&br, &string);

	if (is_ntpathtodos)
		string = r_path_dospathfromnt (&string->sr);

	return string;
}

_Success_ (NT_SUCCESS (return))
NTSTATUS r_sys_getmodulehandle (
	_In_ LPWSTR lib_name,
	_Out_ PVOID_PTR out_buffer
)
{
	UNICODE_STRING us;
	PVOID dll_handle;
	NTSTATUS status;

	r_obj_initializeunicodestring (&us, lib_name);

	status = LdrGetDllHandleEx (LDR_GET_DLL_HANDLE_EX_UNCHANGED_REFCOUNT, NULL, NULL, &us, &dll_handle);

	if (NT_SUCCESS (status))
	{
		*out_buffer = dll_handle;
	}
	else
	{
		*out_buffer = NULL;
	}

	return status;
}

VOID r_sys_getsystemroot (
	_Out_ PR_STRINGREF path
)
{
	static R_STRINGREF system_root = {0};

	R_STRINGREF local_system_root;

	if (system_root.buffer)
	{
		r_obj_initializestringref2 (path, &system_root);

		return;
	}

	r_obj_initializestringref (&local_system_root, USER_SHARED_DATA->NtSystemRoot);

	if (local_system_root.buffer[r_str_getlength2 (&local_system_root) - 1] == OBJ_NAME_PATH_SEPARATOR)
		local_system_root.length -= sizeof (WCHAR);

	r_obj_initializestringref2 (path, &local_system_root);

	system_root.length = local_system_root.length;
	MemoryBarrier ();
	system_root.buffer = local_system_root.buffer;
}

PR_STRING r_sys_getsystemdirectory ()
{
	static R_INITONCE init_once = PR_INITONCE_INIT;
	static PR_STRING cached_path = NULL;

	R_STRINGREF system_root;
	R_STRINGREF system_path;

	if (r_initonce_begin (&init_once))
	{
		r_sys_getsystemroot (&system_root);

		r_obj_initializestringref (&system_path, L"\\system32");

		cached_path = r_obj_concatstringrefs (
			2,
			&system_root,
			&system_path
		);

		r_initonce_end (&init_once);
	}

	return cached_path;
}

BOOLEAN r_sys_getopt (
	_In_ LPCWSTR args,
	_In_ LPWSTR name,
	_Outptr_opt_result_maybenull_ PR_STRING_PTR out_value
)
{
	R_STRINGREF key_name;
	R_STRINGREF key_value;
	R_STRINGREF name_sr;
	LPWSTR* arga;
	LPWSTR buffer;
	ULONG_PTR option_length;
	INT numargs;
	BOOLEAN is_namefound = FALSE;

	if (out_value)
		*out_value = NULL;

	arga = CommandLineToArgvW (args, &numargs);

	if (!arga)
		return FALSE;

	r_obj_initializestringref (&name_sr, name);

	for (INT i = 0; i < numargs; i++)
	{
		r_obj_initializestringref (&key_name, arga[i]);

		if (key_name.length < (2 * sizeof (WCHAR)))
			continue;

		if (*key_name.buffer != L'/' && *key_name.buffer != L'-')
			continue;

		r_str_skiplength (&key_name, sizeof (WCHAR));

		if (*key_name.buffer == L'-')
			r_str_skiplength (&key_name, sizeof (WCHAR));

		// a longer option ("-installer" for "install") is another one
		if (!r_str_isstartswith (&key_name, &name_sr, TRUE))
			continue;

		option_length = r_str_getlength2 (&name_sr);

		if (key_name.buffer[option_length] != UNICODE_NULL && key_name.buffer[option_length] != L':' && key_name.buffer[option_length] != L'=')
			continue;

		is_namefound = TRUE;

		r_obj_initializestringrefempty (&key_value);

		if (key_name.buffer[option_length] != UNICODE_NULL)
		{
			if (out_value)
			{
				r_obj_initializestringref2 (&key_value, &key_name);

				r_str_skiplength (&key_value, (option_length + 1) * sizeof (WCHAR));
			}
		}
		else
		{
			if (out_value)
			{
				if (numargs > (i + 1))
				{
					buffer = arga[i + 1];

					if (*buffer == L'/' || *buffer == L'-' || *buffer == L' ')
						continue;

					r_obj_initializestringref (&key_value, buffer);
				}
			}
		}

		if (out_value)
		{
			if (!r_obj_isstringempty2 (&key_value))
			{
				*out_value = r_obj_createstring2 (&key_value);
			}
			else
			{
				continue;
			}

			break;
		}
		else
		{
			break;
		}
	}

	LocalFree (arga);

	return is_namefound;
}

_Success_ (NT_SUCCESS (return))
NTSTATUS r_sys_getservicesid (
	_In_ LPWSTR name,
	_Out_ PR_BYTE_PTR out_buffer
)
{
	UNICODE_STRING service_name;
	ULONG sid_length = 0;
	PR_BYTE sid;
	NTSTATUS status;

	r_obj_initializeunicodestring (&service_name, name);

	status = RtlCreateServiceSid (&service_name, NULL, &sid_length);

	if (status != STATUS_BUFFER_TOO_SMALL)
	{
		*out_buffer = NULL;

		return status;
	}

	sid = r_obj_createbyte_ex (NULL, sid_length);

	status = RtlCreateServiceSid (&service_name, sid->buffer, &sid_length);

	if (NT_SUCCESS (status))
	{
		*out_buffer = sid;
	}
	else
	{
		*out_buffer = NULL;

		r_obj_dereference (sid);
	}

	return status;
}

ULONG64 r_sys_gettickcount64 ()
{
	ULARGE_INTEGER tick_count = {0};

	tick_count.QuadPart = USER_SHARED_DATA->TickCountQuad;

	return (UInt32x32To64 (tick_count.LowPart, USER_SHARED_DATA->TickCountMultiplier) >> 24) + (UInt32x32To64 (tick_count.HighPart, USER_SHARED_DATA->TickCountMultiplier) << 8);
}

_Success_ (NT_SUCCESS (return))
NTSTATUS r_sys_getusername (
	_In_ PSID sid,
	_In_ BOOLEAN is_withdomain,
	_Out_ PR_STRING_PTR out_buffer
)
{
	PLSA_REFERENCED_DOMAIN_LIST domains = NULL;
	PLSA_TRANSLATED_NAME names = NULL;
	PLSA_TRUST_INFORMATION trust_info;
	LSA_OBJECT_ATTRIBUTES oa = {0};
	LSA_HANDLE policy_handle = NULL;
	R_STRINGBUILDER sb = {0};
	BOOLEAN is_hasdomain;
	BOOLEAN is_hasname;
	NTSTATUS status;

	InitializeObjectAttributes (&oa, NULL, 0, NULL, NULL);

	status = LsaOpenPolicy (NULL, &oa, POLICY_LOOKUP_NAMES, &policy_handle);

	if (!NT_SUCCESS (status))
		goto CleanupExit;

	status = LsaLookupSids (policy_handle, 1, &sid, &domains, &names);

	if (!NT_SUCCESS (status))
		goto CleanupExit;

	if (names[0].Use != SidTypeInvalid && names[0].Use != SidTypeUnknown)
	{
		r_obj_initializestringbuilder (&sb, 256);

		is_hasdomain = is_withdomain && (domains && names[0].DomainIndex >= 0);
		is_hasname = (names[0].Name.Buffer != NULL);

		if (is_hasdomain)
		{
			trust_info = &domains->Domains[names[0].DomainIndex];

			if (trust_info->Name.Buffer)
			{
				r_obj_appendstringbuilder3 (&sb, &trust_info->Name);

				if (is_hasname)
					r_obj_appendstringbuilder (&sb, L"\\");
			}
		}

		if (is_hasname)
			r_obj_appendstringbuilder3 (&sb, &names[0].Name);
	}
	else
	{
		status = STATUS_NONE_MAPPED;
	}

CleanupExit:

	if (NT_SUCCESS (status))
	{
		*out_buffer = r_obj_finalstringbuilder (&sb);
	}
	else
	{
		*out_buffer = NULL;

		r_obj_deletestringbuilder (&sb);
	}

	if (domains)
		LsaFreeMemory (domains);

	if (names)
		LsaFreeMemory (names);

	if (policy_handle)
		LsaClose (policy_handle);

	return status;
}

ULONG r_sys_getwindowsversion ()
{
	static R_INITONCE init_once = PR_INITONCE_INIT;
	static ULONG windows_version = WINDOWS_ANCIENT;

	RTL_OSVERSIONINFOEXW version_info = {0};
	NTSTATUS status;

	if (r_initonce_begin (&init_once))
	{
		version_info.dwOSVersionInfoSize = sizeof (version_info);

		status = RtlGetVersion (&version_info);

		if (NT_SUCCESS (status))
		{
			if (version_info.dwMajorVersion == 10 && version_info.dwMinorVersion == 0)
			{
				if (version_info.dwBuildNumber > 26100)
				{
					windows_version = WINDOWS_NEW;
				}
				else if (version_info.dwBuildNumber >= 26100)
				{
					windows_version = WINDOWS_11_24H2;
				}
				else if (version_info.dwBuildNumber >= 22631)
				{
					windows_version = WINDOWS_11_23H2;
				}
				else if (version_info.dwBuildNumber >= 22621)
				{
					windows_version = WINDOWS_11_22H2;
				}
				else if (version_info.dwBuildNumber >= 22000)
				{
					windows_version = WINDOWS_11_21H2;
				}
				else if (version_info.dwBuildNumber >= 19045)
				{
					windows_version = WINDOWS_10_22H2;
				}
				else if (version_info.dwBuildNumber >= 19044)
				{
					windows_version = WINDOWS_10_21H2;
				}
				else if (version_info.dwBuildNumber >= 19043)
				{
					windows_version = WINDOWS_10_21H1;
				}
				else if (version_info.dwBuildNumber >= 19042)
				{
					windows_version = WINDOWS_10_20H2;
				}
				else if (version_info.dwBuildNumber >= 19041)
				{
					windows_version = WINDOWS_10_20H1;
				}
				else if (version_info.dwBuildNumber >= 18363)
				{
					windows_version = WINDOWS_10_19H2;
				}
				else if (version_info.dwBuildNumber >= 18362)
				{
					windows_version = WINDOWS_10_19H1;
				}
				else if (version_info.dwBuildNumber >= 17763)
				{
					windows_version = WINDOWS_10_RS5;
				}
				else if (version_info.dwBuildNumber >= 17134)
				{
					windows_version = WINDOWS_10_RS4;
				}
				else if (version_info.dwBuildNumber >= 16299)
				{
					windows_version = WINDOWS_10_RS3;
				}
				else if (version_info.dwBuildNumber >= 15063)
				{
					windows_version = WINDOWS_10_RS2;
				}
				else if (version_info.dwBuildNumber >= 14393)
				{
					windows_version = WINDOWS_10_RS1;
				}
				else if (version_info.dwBuildNumber >= 10586)
				{
					windows_version = WINDOWS_10_TH2;
				}
				else // 10240+
				{
					windows_version = WINDOWS_10_TH1;
				}
			}
			else
			{
				windows_version = WINDOWS_NEW;
			}
		}

		r_initonce_end (&init_once);
	}

	return windows_version;
}

BOOLEAN r_sys_isprocessimmersive (
	_In_ HANDLE hprocess
)
{
	return !!IsImmersiveProcess (hprocess);
}

_Success_ (NT_SUCCESS (return))
NTSTATUS r_sys_decompressbuffer (
	_In_ USHORT format,
	_In_ PR_BYTEREF buffer,
	_Out_ PR_BYTE_PTR out_buffer
)
{
	PR_BYTE tmp_buffer = NULL;
	ULONG_PTR allocation_length;
	ULONG return_length = 0;
	ULONG attempts = 6;
	NTSTATUS status;

	// xml usually shrinks to a quarter or less, so start at four times the input
	allocation_length = buffer->length * 4;

	do
	{
		if (allocation_length > PR_SIZE_BUFFER_OVERFLOW)
		{
			status = STATUS_INSUFFICIENT_RESOURCES;

			break;
		}

		r_obj_movereference (&tmp_buffer, r_obj_createbyte_ex (NULL, allocation_length));

		status = RtlDecompressBuffer (format, tmp_buffer->buffer, (ULONG)allocation_length, buffer->buffer, (ULONG)buffer->length, &return_length);

		// a too small output buffer does not always fail: depending on the data, lznt1
		// returns STATUS_SUCCESS with the output cut off at a chunk boundary instead of
		// STATUS_BAD_COMPRESSION_BUFFER, and a compressed rules file fails its hash check on the
		// next start (0xC0000428). Only trust a result that leaves at least one
		// full chunk (4096 bytes uncompressed) of the buffer unused.
		if (status != STATUS_BAD_COMPRESSION_BUFFER && !(NT_SUCCESS (status) && (allocation_length - return_length) < 4096))
			break;

		allocation_length *= 2;
	}
	while (--attempts);

	if (NT_SUCCESS (status))
	{
		tmp_buffer->length = return_length;

		*out_buffer = tmp_buffer;
	}
	else
	{
		*out_buffer = NULL;

		if (tmp_buffer)
			r_obj_dereference (tmp_buffer);
	}

	return status;
}

NTSTATUS r_sys_doserrortontstatus (
	_In_ ULONG error_code
)
{
	if (NT_CUSTOMER (error_code))
		return error_code;

	switch (error_code)
	{
		case ERROR_SUCCESS:
		{
			return STATUS_SUCCESS;
		}

		case ERROR_INVALID_FUNCTION:
		{
			return STATUS_ILLEGAL_FUNCTION;
		}

		case ERROR_FILE_NOT_FOUND:
		{
			return STATUS_NO_SUCH_FILE;
		}

		case ERROR_PATH_NOT_FOUND:
		{
			return STATUS_OBJECT_PATH_NOT_FOUND;
		}

		case ERROR_ACCESS_DENIED:
		{
			return STATUS_ACCESS_DENIED;
		}

		case ERROR_INVALID_HANDLE:
		{
			return STATUS_INVALID_HANDLE;
		}

		case ERROR_INVALID_DATA:
		{
			return STATUS_DATA_ERROR;
		}

		case ERROR_NO_MORE_FILES:
		{
			return STATUS_NO_MORE_FILES;
		}

		case ERROR_BAD_LENGTH:
		{
			return STATUS_INFO_LENGTH_MISMATCH;
		}

		case ERROR_SHARING_VIOLATION:
		{
			return STATUS_SHARING_VIOLATION;
		}

		case ERROR_HANDLE_EOF:
		{
			return STATUS_END_OF_FILE;
		}

		case ERROR_NOT_SUPPORTED:
		{
			return STATUS_NOT_SUPPORTED;
		}

		case ERROR_INVALID_PARAMETER:
		{
			return STATUS_INVALID_PARAMETER;
		}

		case ERROR_INSUFFICIENT_BUFFER:
		{
			return STATUS_BUFFER_TOO_SMALL;
		}

		case ERROR_INVALID_NAME:
		{
			return STATUS_OBJECT_NAME_INVALID;
		}

		case ERROR_MOD_NOT_FOUND:
		{
			return STATUS_DLL_NOT_FOUND;
		}

		case ERROR_PROC_NOT_FOUND:
		{
			return STATUS_PROCEDURE_NOT_FOUND;
		}

		case ERROR_NOT_LOCKED:
		{
			return STATUS_NOT_LOCKED;
		}

		case ERROR_BAD_PATHNAME:
		{
			return STATUS_OBJECT_PATH_INVALID;
		}

		case ERROR_ALREADY_EXISTS:
		{
			return STATUS_OBJECT_NAME_COLLISION;
		}

		case ERROR_DELETE_PENDING:
		{
			return STATUS_DELETE_PENDING;
		}

		case ERROR_MORE_DATA:
		{
			return STATUS_MORE_ENTRIES;
		}

		case ERROR_NO_MORE_ITEMS:
		{
			return STATUS_NO_MORE_ENTRIES;
		}

		case ERROR_PARTIAL_COPY:
		{
			return STATUS_PARTIAL_COPY;
		}

		case ERROR_INVALID_IMAGE_HASH:
		{
			return STATUS_INVALID_IMAGE_HASH;
		}

		case ERROR_NOINTERFACE:
		{
			return STATUS_NOINTERFACE;
		}

		case ERROR_SERVICE_NOTIFICATION:
		{
			return STATUS_SERVICE_NOTIFICATION;
		}

		case ERROR_ALERTED:
		{
			return STATUS_ALERTED;
		}

		case ERROR_ELEVATION_REQUIRED:
		{
			return STATUS_ELEVATION_REQUIRED;
		}

		case ERROR_REPARSE:
		{
			return STATUS_REPARSE;
		}

		case ERROR_REPARSE_OBJECT:
		{
			return STATUS_REPARSE_OBJECT;
		}

		case ERROR_NOACCESS:
		{
			return STATUS_ACCESS_VIOLATION;
		}

		case ERROR_STACK_OVERFLOW:
		{
			return STATUS_STACK_OVERFLOW;
		}

		case ERROR_DEPENDENT_SERVICES_RUNNING:
		{
			return STATUS_UNSATISFIED_DEPENDENCIES;
		}

		case ERROR_SERVICE_ALREADY_RUNNING:
		{
			return STATUS_IMAGE_ALREADY_LOADED;
		}

		case ERROR_SERVICE_DISABLED:
		{
			return STATUS_ACCOUNT_DISABLED;
		}

		case ERROR_SERVICE_DOES_NOT_EXIST:
		{
			return STATUS_OBJECT_NAME_NOT_FOUND;
		}

		case ERROR_SERVICE_EXISTS:
		{
			return STATUS_OBJECT_NAME_COLLISION;
		}

		case ERROR_DUPLICATE_SERVICE_NAME:
		{
			return STATUS_OBJECT_NAME_EXISTS;
		}

		case ERROR_DLL_INIT_FAILED:
		{
			return STATUS_DLL_INIT_FAILED;
		}

		case ERROR_NOT_FOUND:
		{
			return STATUS_NOT_FOUND;
		}

		case ERROR_CANCELLED:
		{
			return STATUS_CANCELLED;
		}

		case ERROR_SERVICE_NOT_FOUND:
		{
			return STATUS_OBJECT_PATH_INVALID;
		}

		case ERROR_NOT_ALL_ASSIGNED:
		{
			return STATUS_NOT_ALL_ASSIGNED;
		}

		case ERROR_SOME_NOT_MAPPED:
		{
			return STATUS_SOME_NOT_MAPPED;
		}

		case ERROR_PRIVILEGE_NOT_HELD:
		{
			return STATUS_PRIVILEGE_NOT_HELD;
		}

		case ERROR_LOGON_FAILURE:
		{
			return STATUS_LOGON_FAILURE;
		}

		case ERROR_NONE_MAPPED:
		{
			return STATUS_NONE_MAPPED;
		}

		case ERROR_NO_SUCH_DOMAIN:
		{
			return STATUS_NO_SUCH_DOMAIN;
		}

		case ERROR_INTERNAL_ERROR:
		{
			return STATUS_INTERNAL_ERROR;
		}

		case ERROR_INVALID_WINDOW_HANDLE:
		{
			return STATUS_INVALID_HANDLE;
		}

		case ERROR_NO_SYSTEM_RESOURCES:
		{
			return STATUS_INSUFFICIENT_RESOURCES;
		}

		case ERROR_TIMEOUT:
		{
			return STATUS_TIMEOUT;
		}

		case ERROR_RESOURCE_TYPE_NOT_FOUND:
		{
			return STATUS_RESOURCE_TYPE_NOT_FOUND;
		}

		case ERROR_RESOURCE_NAME_NOT_FOUND:
		{
			return STATUS_RESOURCE_NAME_NOT_FOUND;
		}

		case ERROR_RESOURCE_LANG_NOT_FOUND:
		{
			return STATUS_RESOURCE_LANG_NOT_FOUND;
		}

		case ERROR_NOT_ENOUGH_QUOTA:
		{
			return STATUS_QUOTA_EXCEEDED;
		}

		case ERROR_INVALID_TIME:
		{
			return STATUS_INVALID_PARAMETER;
		}

		case ERROR_WMI_GUID_NOT_FOUND:
		{
			return STATUS_WMI_GUID_NOT_FOUND;
		}

		case ERROR_WMI_INSTANCE_NOT_FOUND:
		{
			return STATUS_WMI_INSTANCE_NOT_FOUND;
		}

		case ERROR_ACTIVE_CONNECTIONS:
		{
			return STATUS_ALREADY_DISCONNECTED;
		}

		case ERROR_CTX_CLOSE_PENDING:
		{
			return STATUS_CTX_CLOSE_PENDING;
		}

		case ERROR_SERVICES_FAILED_AUTOSTART:
		{
			return STATUS_SERVICES_FAILED_AUTOSTART;
		}

		case ERROR_INVALID_SERVICE_CONTROL:
		{
			return STATUS_INVALID_DEVICE_REQUEST;
		}

		case ERROR_MUI_FILE_NOT_FOUND:
		{
			return STATUS_MUI_FILE_NOT_FOUND;
		}

		case ERROR_MUI_INVALID_FILE:
		{
			return STATUS_MUI_INVALID_FILE;
		}

		case ERROR_MUI_INVALID_RC_CONFIG:
		{
			return STATUS_MUI_INVALID_RC_CONFIG;
		}

		case ERROR_MUI_INVALID_LOCALE_NAME:
		{
			return STATUS_MUI_INVALID_LOCALE_NAME;
		}

		case ERROR_MUI_INVALID_ULTIMATEFALLBACK_NAME:
		{
			return STATUS_MUI_INVALID_ULTIMATEFALLBACK_NAME;
		}

		case ERROR_MUI_FILE_NOT_LOADED:
		{
			return STATUS_MUI_FILE_NOT_LOADED;
		}

		case ERROR_RESOURCE_ENUM_USER_STOP:
		{
			return STATUS_RESOURCE_ENUM_USER_STOP;
		}

		case NTE_INVALID_HANDLE:
		{
			return STATUS_INVALID_HANDLE;
		}

		case NTE_INVALID_PARAMETER:
		{
			return STATUS_INVALID_PARAMETER;
		}

		case NTE_BUFFER_TOO_SMALL:
		{
			return STATUS_BUFFER_TOO_SMALL;
		}

		default:
		{
			return NTSTATUS_FROM_WIN32 (error_code);
		}
	}
}

_Success_ (NT_SUCCESS (return))
NTSTATUS r_sys_enumprocesses (
	_Out_ PSYSTEM_PROCESS_INFORMATION_PTR out_buffer
)
{
	PVOID buffer;
	ULONG length;
	NTSTATUS status;

	length = PR_SIZE_BUFFER;
	buffer = r_mem_allocate (length);

	while (TRUE)
	{
		status = NtQuerySystemInformation (SystemProcessInformation, buffer, length, &length);

		if (status == STATUS_BUFFER_TOO_SMALL || status == STATUS_INFO_LENGTH_MISMATCH)
		{
			buffer = r_mem_reallocate (buffer, length);
		}
		else
		{
			break;
		}
	}

	if (NT_SUCCESS (status))
	{
		*out_buffer = buffer;
	}
	else
	{
		*out_buffer = NULL;

		r_mem_free (buffer);
	}

	return status;
}

_Ret_maybenull_
PVOID r_sys_getprocaddress (
	_In_ PVOID hinst,
	_In_opt_ LPSTR name,
	_In_opt_ ULONG ordinal
)
{
	ANSI_STRING procedure_name = {0};
	PANSI_STRING ptr = NULL;
	PVOID proc_address;
	NTSTATUS status;

	if (!name && !ordinal)
		return NULL;

	if (name)
	{
		RtlInitAnsiString (&procedure_name, name);

		ptr = &procedure_name;
	}

	status = LdrGetProcedureAddressEx (hinst, ptr, ordinal, &proc_address, 0);

	if (NT_SUCCESS (status))
		return proc_address;

	return NULL;
}

_Success_ (NT_SUCCESS (return))
NTSTATUS r_sys_getprocessimagepathbyid (
	_In_ HANDLE hprocess_id,
	_In_ BOOLEAN is_ntpathtodos,
	_Out_ PR_STRING_PTR out_buffer
)
{
	SYSTEM_PROCESS_ID_INFORMATION data = {0};
	PR_STRING path;
	NTSTATUS status;

	data.ProcessId = hprocess_id;

	data.ImageName.MaximumLength = 0x100;
	data.ImageName.Buffer = r_mem_allocate (data.ImageName.MaximumLength);

	status = NtQuerySystemInformation (SystemProcessIdInformation, &data, sizeof (SYSTEM_PROCESS_ID_INFORMATION), NULL);

	if (status == STATUS_INFO_LENGTH_MISMATCH)
	{
		// Required length is stored in MaximumLength.
		data.ImageName.Buffer = r_mem_reallocate (data.ImageName.Buffer, data.ImageName.MaximumLength);

		status = NtQuerySystemInformation (SystemProcessIdInformation, &data, sizeof (SYSTEM_PROCESS_ID_INFORMATION), NULL);
	}

	// Note: Some minimal/pico processes have UNICODE_NULL as their filename. (dmex)
	if (NT_SUCCESS (status))
	{
		if (data.ImageName.Length == 0)
			status = STATUS_UNSUCCESSFUL;
	}

	if (NT_SUCCESS (status))
	{
		path = r_obj_createstring3 (&data.ImageName);

		if (is_ntpathtodos)
		{
			*out_buffer = r_path_dospathfromnt (&path->sr);

			r_obj_dereference (path);
		}
		else
		{
			*out_buffer = path;
		}
	}
	else
	{
		*out_buffer = NULL;
	}

	r_mem_free (data.ImageName.Buffer);

	return status;
}

_Success_ (SUCCEEDED (return))
HRESULT r_sys_loadicon (
	_In_opt_ PVOID hinst,
	_In_ LPCWSTR icon_name,
	_In_ LONG icon_size,
	_Out_ HICON_PTR out_buffer
)
{
	HICON hicon;
	HRESULT status;

	status = LoadIconWithScaleDown (hinst, icon_name, icon_size, icon_size, &hicon);

	if (SUCCEEDED (status))
	{
		*out_buffer = hicon;
	}
	else
	{
		*out_buffer = NULL;
	}

	return status;
}

_Ret_maybenull_
HICON r_sys_loadsharedicon (
	_In_opt_ PVOID hinst,
	_In_ LPWSTR icon_name,
	_In_ LONG icon_size
)
{
	static R_INITONCE init_once = PR_INITONCE_INIT;
	static R_QUEUED_LOCK queued_lock = PR_QUEUED_LOCK_INIT;
	static PR_HASHTABLE shared_icons = NULL;

	R_OBJECT_POINTER object_data = {0};
	PR_OBJECT_POINTER object_ptr;
	HICON hicon;
	ULONG hash_code;
	ULONG name_hash;
	HRESULT status;

	if (r_initonce_begin (&init_once))
	{
		shared_icons = r_obj_createhashtable (sizeof (R_OBJECT_POINTER), 8, NULL);

		r_initonce_end (&init_once);
	}

	if (IS_INTRESOURCE (icon_name))
	{
		name_hash = PtrToUlong (icon_name);
	}
	else
	{
		name_hash = r_str_gethash (icon_name, TRUE);
	}

	hash_code = (name_hash ^ (PtrToUlong (hinst) >> 5) ^ (icon_size << 3) ^ icon_size);

	r_queuedlock_acquireshared (&queued_lock);

	object_ptr = r_obj_findhashtable (shared_icons, hash_code);

	// the entry array can be reallocated by a concurrent insert, so the body
	// has to be read while the lock is still being held.
	hicon = object_ptr ? (HICON)object_ptr->object_body : NULL;

	r_queuedlock_releaseshared (&queued_lock);

	if (hicon)
		return hicon;

	status = r_sys_loadicon (hinst, icon_name, icon_size, &hicon);

	if (FAILED (status))
		return NULL;

	object_data.object_body = hicon;

	r_queuedlock_acquireexclusive (&queued_lock);

	if (!r_obj_addhashtableitem (shared_icons, hash_code, &object_data))
	{
		// another thread may have inserted the very same icon in the meantime; then use
		// that one and destroy our own copy instead of leaking it.
		object_ptr = r_obj_findhashtable (shared_icons, hash_code);

		if (object_ptr)
		{
			DestroyIcon (hicon);

			hicon = (HICON)object_ptr->object_body;
		}
	}

	r_queuedlock_releaseexclusive (&queued_lock);

	return hicon;
}

_Success_ (NT_SUCCESS (return))
NTSTATUS r_sys_loadlibraryasresource (
	_In_ PR_STRINGREF lib_name,
	_Out_ PVOID_PTR out_buffer
)
{
	LARGE_INTEGER offset = {0};
	PVOID base_address = NULL;
	PR_STRING path;
	HANDLE hsection = NULL;
	HANDLE hfile;
	ULONG_PTR base_size = 0;
	NTSTATUS status;

	*out_buffer = NULL;

	if (r_fs_exists (lib_name))
	{
		path = r_obj_createstring2 (lib_name);
	}
	else
	{
		status = r_path_search (NULL, lib_name, NULL, &path);

		if (!NT_SUCCESS (status))
			return status;
	}

	status = r_fs_openfile (&path->sr, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, 0, FALSE, &hfile);

	if (!NT_SUCCESS (status))
	{
		r_obj_dereference (path);

		return status;
	}

	status = NtCreateSection (
		&hsection,
		SECTION_QUERY | SECTION_MAP_READ,
		NULL,
		NULL,
		PAGE_READONLY,
		SEC_IMAGE_NO_EXECUTE,
		hfile
	);

	if (!NT_SUCCESS (status))
		goto CleanupExit;

	status = NtMapViewOfSection (
		hsection,
		NtCurrentProcess (),
		&base_address,
		0,
		0,
		&offset,
		&base_size,
		ViewUnmap,
		r_sys_isosversiongreaterorequal (WINDOWS_10_RS2) ? MEM_MAPPED : 0,
		PAGE_READONLY
	);

	if (status == STATUS_IMAGE_NOT_AT_BASE)
		status = STATUS_SUCCESS;

	// Windows returns the address with bitwise OR|2 for use with LDR_IS_IMAGEMAPPING (dmex)
	if (NT_SUCCESS (status))
		*out_buffer = LDR_MAPPEDVIEW_TO_IMAGEMAPPING (base_address);

CleanupExit:

	r_obj_dereference (path);

	if (hsection)
		NtClose (hsection);

	NtClose (hfile);

	return status;
}

_Success_ (NT_SUCCESS (return))
NTSTATUS r_sys_loadlibrary (
	_In_ PR_STRINGREF lib_name,
	_In_opt_ ULONG lib_flags,
	_Out_ PVOID_PTR out_buffer
)
{
	UNICODE_STRING us;
	PVOID hmodule;
	ULONG flags;
	NTSTATUS status;

	if (lib_flags)
	{
		flags = lib_flags;
	}
	else
	{
		flags = LOAD_LIBRARY_SEARCH_USER_DIRS | LOAD_LIBRARY_SEARCH_SYSTEM32;
	}

	if (flags & (LOAD_LIBRARY_AS_DATAFILE | LOAD_LIBRARY_AS_DATAFILE_EXCLUSIVE | LOAD_LIBRARY_AS_IMAGE_RESOURCE))
	{
		status = r_sys_loadlibraryasresource (lib_name, &hmodule);
	}
	else
	{
		r_obj_initializeunicodestring2 (&us, lib_name);

		status = LdrLoadDll (NULL, &flags, &us, &hmodule);
	}

	if (NT_SUCCESS (status))
	{
		*out_buffer = hmodule;
	}
	else
	{
		*out_buffer = NULL;
	}

	return status;
}

_Success_ (NT_SUCCESS (return))
NTSTATUS r_sys_loadlibrarytype (
	_In_ R_ERROR_TYPE type,
	_Out_ PVOID_PTR out_buffer
)
{
	PVOID hmodule;
	R_STRINGREF name;
	NTSTATUS status;

	switch (type)
	{
		case ET_NONE:
		{
			*out_buffer = NULL;

			return STATUS_SUCCESS;
		}

		case ET_WINDOWS:
		{
			r_obj_initializestringref (&name, L"kernel32.dll");
			break;
		}

		case ET_NATIVE:
		{
			r_obj_initializestringref (&name, L"ntdll.dll");
			break;
		}

		case ET_WINHTTP:
		{
			r_obj_initializestringref (&name, L"winhttp.dll");
			break;
		}

		default:
		{
			*out_buffer = NULL;

			return STATUS_INVALID_INFO_CLASS;
		}
	}

	status = r_sys_loadlibraryasresource (&name, &hmodule);

	if (NT_SUCCESS (status))
	{
		*out_buffer = hmodule;
	}
	else
	{
		*out_buffer = NULL;
	}

	return status;
}

_Success_ (NT_SUCCESS (return))
NTSTATUS r_sys_openprocess (
	_In_opt_ HANDLE process_id,
	_In_ ACCESS_MASK desired_access,
	_Out_ PHANDLE out_buffer
)
{
	OBJECT_ATTRIBUTES oa = {0};
	CLIENT_ID client_id = {0};
	HANDLE hprocess;
	NTSTATUS status;

	InitializeObjectAttributes (&oa, NULL, 0, NULL, NULL);

	client_id.UniqueProcess = process_id;

	status = NtOpenProcess (&hprocess, desired_access, &oa, &client_id);

	if (NT_SUCCESS (status))
	{
		*out_buffer = hprocess;
	}
	else
	{
		*out_buffer = NULL;
	}

	return status;
}

_Success_ (NT_SUCCESS (return))
NTSTATUS r_sys_queryprocessstring (
	_In_ HANDLE process_handle,
	_In_ PROCESSINFOCLASS info_class,
	_Out_ PR_STRING_PTR out_buffer
)
{
	PVOID buffer;
	ULONG return_length;
	NTSTATUS status;

	status = NtQueryInformationProcess (process_handle, info_class, NULL, 0, &return_length);

	if (status != STATUS_BUFFER_OVERFLOW && status != STATUS_BUFFER_TOO_SMALL && status != STATUS_INFO_LENGTH_MISMATCH)
	{
		*out_buffer = NULL;

		return status;
	}

	buffer = r_mem_allocate (return_length);

	status = NtQueryInformationProcess (process_handle, info_class, buffer, return_length, &return_length);

	if (NT_SUCCESS (status))
	{
		*out_buffer = r_obj_createstring3 (buffer);
	}
	else
	{
		*out_buffer = NULL;
	}

	r_mem_free (buffer);

	return status;
}

_Success_ (SUCCEEDED (return))
HRESULT r_sys_registerrestart (
	_In_ BOOLEAN is_register
)
{
	HRESULT status;

	if (is_register)
	{
		status = RegisterApplicationRestart (r_sys_getcommandline (), RESTART_NO_CRASH | RESTART_NO_HANG | RESTART_NO_PATCH);
	}
	else
	{
		status = UnregisterApplicationRestart ();
	}

	return status;
}

// the caller closes *process_handle, which is NULL when the shell started no process
_Success_ (return == STATUS_SUCCESS)
static NTSTATUS r_sys_shellexecuterunas (
	_In_ LPCWSTR file_name,
	_In_opt_ LPCWSTR command_line,
	_In_opt_ LPCWSTR directory,
	_Out_opt_ PHANDLE process_handle
)
{
	SHELLEXECUTEINFO shex = {0};
	NTSTATUS status;

	if (process_handle)
		*process_handle = NULL;

	shex.cbSize = sizeof (shex);
	// SEE_MASK_NOASYNC: return only once the process was started
	shex.fMask = SEE_MASK_UNICODE | SEE_MASK_NOZONECHECKS | SEE_MASK_FLAG_NO_UI | SEE_MASK_NOASYNC;
	shex.lpVerb = L"runas";
	shex.nShow = SW_SHOW;
	shex.lpFile = file_name;
	shex.lpParameters = command_line;
	shex.lpDirectory = directory;

	if (process_handle)
		shex.fMask |= SEE_MASK_NOCLOSEPROCESS;

	if (ShellExecuteExW (&shex))
	{
		status = STATUS_SUCCESS;

		if (process_handle)
			*process_handle = shex.hProcess;
	}
	else
	{
		status = r_sys_doserrortontstatus (NtLastError ());
	}

	return status;
}

_Success_ (return == STATUS_SUCCESS)
NTSTATUS r_sys_runasadmin (
	_In_ LPCWSTR file_name,
	_In_opt_ LPCWSTR command_line,
	_In_opt_ LPCWSTR directory
)
{
	return r_sys_shellexecuterunas (file_name, command_line, directory, NULL);
}

_Success_ (return == STATUS_SUCCESS)
NTSTATUS r_sys_runasadminandwait (
	_In_ LPCWSTR file_name,
	_In_opt_ LPCWSTR command_line,
	_In_opt_ LPCWSTR directory,
	_Out_ PULONG exit_code
)
{
	HANDLE hprocess;
	NTSTATUS status;

	*exit_code = ERROR_FUNCTION_FAILED;

	status = r_sys_shellexecuterunas (file_name, command_line, directory, &hprocess);

	if (status != STATUS_SUCCESS)
		return status;

	// no process to wait for: exit_code stays ERROR_FUNCTION_FAILED, an unknown outcome is no success
	if (!hprocess)
		return STATUS_SUCCESS;

	WaitForSingleObject (hprocess, INFINITE);

	if (!GetExitCodeProcess (hprocess, exit_code))
		*exit_code = ERROR_FUNCTION_FAILED;

	CloseHandle (hprocess);

	return STATUS_SUCCESS;
}

NTSTATUS NTAPI r_sys_basethreadstart (
	_In_ PVOID arglist
)
{
	R_THREAD_CONTEXT context;
	PR_FREE_LIST free_list;
	HRESULT status;

	free_list = r_sys_getthreadfreelist ();

	context = *(PR_THREAD_CONTEXT)arglist;

	r_freelist_deleteitem (free_list, arglist);

	status = CoInitializeEx (NULL, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);

	context.base_address (context.arglist);

	if (status == S_OK || status == S_FALSE)
		CoUninitialize ();

	RtlExitUserThread (status);

	return STATUS_SUCCESS;
}

_Success_ (NT_SUCCESS (return))
NTSTATUS r_sys_freelibrary (
	_In_ PVOID dll_handle
)
{
	NTSTATUS status;

	if (LDR_IS_IMAGEMAPPING (dll_handle))
	{
		status = NtUnmapViewOfSection (NtCurrentProcess (), LDR_IMAGEMAPPING_TO_MAPPEDVIEW (dll_handle));
	}
	else
	{
		status = LdrUnloadDll (dll_handle);
	}

	return status;
}

PR_FREE_LIST r_sys_getthreadfreelist ()
{
	static R_INITONCE init_once = PR_INITONCE_INIT;
	static R_FREE_LIST free_list = {0};

	if (r_initonce_begin (&init_once))
	{
		r_freelist_initialize (&free_list, sizeof (R_THREAD_CONTEXT), 32);

		r_initonce_end (&init_once);
	}

	return &free_list;
}

_Success_ (NT_SUCCESS (return))
NTSTATUS r_sys_createthread (
	_Out_opt_ PHANDLE thread_handle,
	_In_ HANDLE hprocess,
	_In_ PUSER_THREAD_START_ROUTINE base_address,
	_In_opt_ PVOID arglist,
	_In_opt_ PR_ENVIRONMENT environment,
	_In_opt_ LPCWSTR thread_name
)
{
	PR_THREAD_CONTEXT context;
	PR_FREE_LIST free_list;
	HANDLE hthread;
	ULONG flags = THREAD_CREATE_FLAGS_CREATE_SUSPENDED;
	NTSTATUS status;

	free_list = r_sys_getthreadfreelist ();

	context = r_freelist_allocateitem (free_list);

	context->base_address = base_address;
	context->arglist = arglist;

	status = NtCreateThreadEx (&hthread, THREAD_ALL_ACCESS, NULL, hprocess, &r_sys_basethreadstart, context, flags, 0, 0, 0, NULL);

	if (NT_SUCCESS (status))
	{
		if (environment)
			r_sys_setthreadenvironment (hthread, environment);

		// win10rs1+
		if (thread_name)
			r_sys_setthreadname (hthread, thread_name);

		if (thread_handle)
		{
			*thread_handle = hthread;
		}
		else
		{
			NtResumeThread (hthread, NULL);

			NtClose (hthread);
		}
	}
	else
	{
		if (thread_handle)
			*thread_handle = NULL;

		r_freelist_deleteitem (free_list, context);
	}

	return status;
}

_Ret_maybenull_
PR_STRING r_sys_querytaginformation (
	_In_ HANDLE hprocess,
	_In_ LPCVOID tag
)
{
	static R_INITONCE init_once = PR_INITONCE_INIT;
	static IQTI _I_QueryTagInformation = NULL;

	TAG_INFO_NAME_FROM_TAG tag_query = {0};
	PR_STRING service_name_string;
	PVOID hsechost;
	NTSTATUS status;

	if (r_initonce_begin (&init_once))
	{
		status = r_sys_loadlibrary2 (L"sechost.dll", 0, &hsechost);

		if (NT_SUCCESS (status))
		{
			_I_QueryTagInformation = (IQTI)r_sys_getprocaddress (hsechost, "I_QueryTagInformation", 0);

			r_sys_freelibrary (hsechost);
		}

		r_initonce_end (&init_once);
	}

	if (!_I_QueryTagInformation)
		return NULL;

	tag_query.InParams.dwPid = HandleToULong (hprocess);
	tag_query.InParams.dwTag = PtrToUlong (tag);

	_I_QueryTagInformation (NULL, TagInfoLevelNameFromTag, &tag_query);

	if (tag_query.OutParams.pszName)
	{
		service_name_string = r_obj_createstring (tag_query.OutParams.pszName);

		LocalFree (tag_query.OutParams.pszName);

		return service_name_string;
	}

	return NULL;
}

_Success_ (NT_SUCCESS (return))
NTSTATUS r_sys_querytokeninformation (
	_In_ HANDLE token_handle,
	_In_ TOKEN_INFORMATION_CLASS token_class,
	_Out_ PVOID_PTR token_info
)
{
	PVOID buffer;
	ULONG buffer_length = 128;
	ULONG return_length;
	NTSTATUS status;

	buffer = r_mem_allocate (buffer_length);

	status = NtQueryInformationToken (token_handle, token_class, buffer, buffer_length, &return_length);

	if (status == STATUS_BUFFER_OVERFLOW || status == STATUS_BUFFER_TOO_SMALL)
	{
		buffer_length = return_length;
		buffer = r_mem_reallocate (buffer, buffer_length);

		status = NtQueryInformationToken (token_handle, token_class, buffer, buffer_length, &return_length);
	}

	if (NT_SUCCESS (status))
	{
		*token_info = buffer;
	}
	else
	{
		*token_info = NULL;

		r_mem_free (buffer);
	}

	return status;
}

_Success_ (NT_SUCCESS (return))
NTSTATUS r_sys_queryprocessenvironment (
	_In_ HANDLE process_handle,
	_Out_ PR_ENVIRONMENT environment
)
{
	PAGE_PRIORITY_INFORMATION page_priority = {0};
	PROCESS_PRIORITY_CLASS priority_class = {0};
	IO_PRIORITY_HINT io_priority = {0};
	NTSTATUS status;

	status = NtQueryInformationProcess (process_handle, ProcessPriorityClass, &priority_class, sizeof (priority_class), NULL);

	if (NT_SUCCESS (status))
	{
		environment->base_priority = priority_class.PriorityClass;
	}
	else
	{
		environment->base_priority = PROCESS_PRIORITY_CLASS_UNKNOWN;
	}

	status = NtQueryInformationProcess (process_handle, ProcessIoPriority, &io_priority, sizeof (io_priority), NULL);

	if (NT_SUCCESS (status))
	{
		environment->io_priority = io_priority;
	}
	else
	{
		environment->io_priority = IoPriorityVeryLow;
	}

	status = NtQueryInformationProcess (process_handle, ProcessPagePriority, &page_priority, sizeof (page_priority), NULL);

	if (NT_SUCCESS (status))
	{
		environment->page_priority = page_priority.PagePriority;
	}
	else
	{
		environment->page_priority = MEMORY_PRIORITY_LOWEST;
	}

	return status;
}

_Success_ (NT_SUCCESS (return))
NTSTATUS r_sys_querythreadenvironment (
	_In_ HANDLE thread_handle,
	_Out_ PR_ENVIRONMENT environment
)
{
	PAGE_PRIORITY_INFORMATION page_priority = {0};
	IO_PRIORITY_HINT io_priority = {0};
	KPRIORITY base_priority = 0;
	NTSTATUS status;

	status = NtQueryInformationThread (thread_handle, ThreadBasePriority, &base_priority, sizeof (base_priority), NULL);

	if (NT_SUCCESS (status))
	{
		environment->base_priority = base_priority;
	}
	else
	{
		environment->base_priority = THREAD_PRIORITY_NORMAL;
	}

	status = NtQueryInformationThread (thread_handle, ThreadIoPriority, &io_priority, sizeof (io_priority), NULL);

	if (NT_SUCCESS (status))
	{
		environment->io_priority = io_priority;
	}
	else
	{
		environment->io_priority = IoPriorityVeryLow;
	}

	status = NtQueryInformationThread (thread_handle, ThreadPagePriority, &page_priority, sizeof (page_priority), NULL);

	if (NT_SUCCESS (status))
	{
		environment->page_priority = page_priority.PagePriority;
	}
	else
	{
		environment->page_priority = MEMORY_PRIORITY_LOWEST;
	}

	return status;
}

_Success_ (NT_SUCCESS (return))
NTSTATUS r_sys_setprocessprivilege (
	_In_ HANDLE process_handle,
	_In_reads_ (count) PULONG privileges,
	_In_ ULONG count,
	_In_ BOOLEAN is_enable
)
{
	PTOKEN_PRIVILEGES token_privileges;
	LARGE_INTEGER li = {0};
	PVOID privileges_buffer;
	HANDLE token_handle;
	NTSTATUS status;

	status = NtOpenProcessToken (process_handle, TOKEN_ADJUST_PRIVILEGES, &token_handle);

	if (!NT_SUCCESS (status))
		return status;

	privileges_buffer = r_mem_allocate (FIELD_OFFSET (TOKEN_PRIVILEGES, Privileges) + (sizeof (LUID_AND_ATTRIBUTES) * count));

	token_privileges = privileges_buffer;
	token_privileges->PrivilegeCount = count;

	for (ULONG_PTR i = 0; i < count; i++)
	{
		li.QuadPart = privileges[i];

		token_privileges->Privileges[i].Luid.LowPart = li.LowPart;
		token_privileges->Privileges[i].Luid.HighPart = li.HighPart;

		token_privileges->Privileges[i].Attributes = is_enable ? SE_PRIVILEGE_ENABLED : SE_PRIVILEGE_REMOVED;
	}

	// can be STATUS_NOT_ALL_ASSIGNED
	status = NtAdjustPrivilegesToken (token_handle, FALSE, token_privileges, 0, NULL, NULL);

	r_mem_free (privileges_buffer);

	NtClose (token_handle);

	return status;
}

_Success_ (NT_SUCCESS (return))
NTSTATUS r_sys_setprocessenvironment (
	_In_ HANDLE process_handle,
	_In_ PR_ENVIRONMENT new_environment
)
{
	PROCESS_PRIORITY_CLASS_EX priority_class_ex = {0};
	PAGE_PRIORITY_INFORMATION page_priority = {0};
	PROCESS_PRIORITY_CLASS priority_class = {0};
	R_ENVIRONMENT current_environment;
	IO_PRIORITY_HINT io_priority;
	NTSTATUS status = STATUS_UNSUCCESSFUL;

	r_sys_queryprocessenvironment (process_handle, &current_environment);

	if (current_environment.base_priority != new_environment->base_priority)
	{
		if (r_sys_isosversiongreaterorequal (WINDOWS_11_22H2))
		{
			priority_class_ex.PriorityClass = (UCHAR)(new_environment->base_priority);
			priority_class_ex.PriorityClassValid = TRUE;

			status = NtSetInformationProcess (process_handle, ProcessPriorityClassEx, &priority_class_ex, sizeof (priority_class_ex));
		}
		else
		{
			priority_class.PriorityClass = (UCHAR)(new_environment->base_priority);
			priority_class.Foreground = FALSE;

			status = NtSetInformationProcess (process_handle, ProcessPriorityClass, &priority_class, sizeof (priority_class));
		}
	}

	if (current_environment.io_priority != new_environment->io_priority)
	{
		io_priority = new_environment->io_priority;

		status = NtSetInformationProcess (process_handle, ProcessIoPriority, &io_priority, sizeof (io_priority));
	}

	if (current_environment.page_priority != new_environment->page_priority)
	{
		page_priority.PagePriority = new_environment->page_priority;

		status = NtSetInformationProcess (process_handle, ProcessPagePriority, &page_priority, sizeof (page_priority));
	}

	return status;
}

_Success_ (NT_SUCCESS (return))
NTSTATUS r_sys_setthreadenvironment (
	_In_ HANDLE thread_handle,
	_In_ PR_ENVIRONMENT new_environment
)
{
	PAGE_PRIORITY_INFORMATION page_priority = {0};
	R_ENVIRONMENT current_environment;
	IO_PRIORITY_HINT io_priority;
	KPRIORITY base_priority;
	NTSTATUS status = STATUS_UNSUCCESSFUL;

	r_sys_querythreadenvironment (thread_handle, &current_environment);

	if (current_environment.base_priority != new_environment->base_priority)
	{
		base_priority = new_environment->base_priority;

		status = NtSetInformationThread (thread_handle, ThreadBasePriority, &base_priority, sizeof (base_priority));
	}

	if (current_environment.io_priority != new_environment->io_priority)
	{
		io_priority = new_environment->io_priority;

		status = NtSetInformationThread (thread_handle, ThreadIoPriority, &io_priority, sizeof (io_priority));
	}

	if (current_environment.page_priority != new_environment->page_priority)
	{
		page_priority.PagePriority = new_environment->page_priority;

		status = NtSetInformationThread (thread_handle, ThreadPagePriority, &page_priority, sizeof (page_priority));
	}

	return status;
}

_Success_ (NT_SUCCESS (return))
NTSTATUS r_sys_setthreadname (
	_In_ HANDLE thread_handle,
	_In_ LPCWSTR thread_name
)
{
	THREAD_NAME_INFORMATION tni = {0};
	NTSTATUS status;

	status = RtlInitUnicodeStringEx (&tni.ThreadName, thread_name);

	if (!NT_SUCCESS (status))
		return status;

	// win10+
	status = NtSetInformationThread (thread_handle, ThreadNameInformation, &tni, sizeof (tni));

	return status;
}

_Success_ (NT_SUCCESS (return))
NTSTATUS r_sys_sleep (
	_In_ ULONG milliseconds
)
{
	static R_INITONCE init_once = PR_INITONCE_INIT;
	static RDE _RtlDelayExecution = NULL;

	LARGE_INTEGER timeout;
	PVOID ntdll;
	NTSTATUS status;

	if (r_initonce_begin (&init_once))
	{
		status = r_sys_loadlibrary2 (L"ntdll.dll", 0, &ntdll);

		if (NT_SUCCESS (status))
		{
			// win10+
			_RtlDelayExecution = (RDE)r_sys_getprocaddress (ntdll, "RtlDelayExecution", 0);

			r_sys_freelibrary (ntdll);
		}

		r_initonce_end (&init_once);
	}

	if (_RtlDelayExecution)
		return _RtlDelayExecution (FALSE, r_calc_millisecondstolargeinteger (&timeout, milliseconds));

	return NtDelayExecution (FALSE, r_calc_millisecondstolargeinteger (&timeout, milliseconds));
}

NTSTATUS r_sys_waitformultipleobjects (
	_In_ ULONG count,
	_In_reads_ (count) PVOID_PTR hevents,
	_In_ ULONG milliseconds,
	_In_ BOOLEAN is_waitall
)
{
	LARGE_INTEGER timeout;
	NTSTATUS status;

	status = NtWaitForMultipleObjects (count, hevents, is_waitall ? WaitAll : WaitAny, FALSE, r_calc_millisecondstolargeinteger (&timeout, milliseconds));

	return status;
}

NTSTATUS r_sys_waitforsingleobject (
	_In_ HANDLE hevent,
	_In_ ULONG milliseconds
)
{
	LARGE_INTEGER timeout;
	NTSTATUS status;

	status = NtWaitForSingleObject (hevent, FALSE, r_calc_millisecondstolargeinteger (&timeout, milliseconds));

	return status;
}
