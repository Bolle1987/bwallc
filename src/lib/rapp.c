// rapp.c
// project sdk library
//
// Copyright (c) 2012-2025 Henry++

#include "rapp.h"

static BOOLEAN s_is_datadirectoryrejected = FALSE;
static PR_STRING s_rejected_datadirectory = NULL;
static NTSTATUS s_rejected_datadirectory_status = STATUS_SUCCESS;
static PR_STRING s_found_datadirectory = NULL; // set while the user has to decide on it

VOID r_app_setinfo (
	_In_ PR_APP_INFO info
)
{
	app_global.info = *info;
}

#define R_APP_PORTABLE_MARKER_FILE L"portable.dat"

static CHAR r_app_asciilower (
	_In_ CHAR ch
)
{
	return (ch >= 'A' && ch <= 'Z') ? (CHAR)(ch - 'A' + 'a') : ch;
}

static R_PORTABLE_MARKER r_app_matchportablemarkerline (
	_In_reads_bytes_ (length) LPCSTR line,
	_In_ ULONG_PTR length,
	_In_ LPCWSTR name
)
{
	static CHAR fixed[] = "-fixed";
	static CHAR moving[] = "-moving";

	ULONG_PTR name_length;
	ULONG_PTR rest_length;
	LPCSTR rest;
	LPCSTR suffix;

	name_length = wcslen (name);

	if (length < name_length)
		return PortableMarkerPortable;

	for (ULONG_PTR i = 0; i < name_length; i++)
	{
		if (name[i] > 0x7F || r_app_asciilower (line[i]) != r_app_asciilower ((CHAR)name[i]))
			return PortableMarkerPortable;
	}

	rest = line + name_length;
	rest_length = length - name_length;

	if (rest_length == sizeof (fixed) - 1)
	{
		suffix = fixed;
	}
	else if (rest_length == sizeof (moving) - 1)
	{
		suffix = moving;
	}
	else
	{
		return PortableMarkerPortable;
	}

	for (ULONG_PTR i = 0; i < rest_length; i++)
	{
		if (r_app_asciilower (rest[i]) != suffix[i])
			return PortableMarkerPortable;
	}

	return (suffix == fixed) ? PortableMarkerFixed : PortableMarkerMoving;
}

static ULONG_PTR r_app_portablemarkerprefix (
	_In_reads_bytes_ (length) LPCSTR buffer,
	_In_ ULONG_PTR length
)
{
	return length >= 3 && RtlEqualMemory (buffer, "\xEF\xBB\xBF", 3) ? 3 : 0;
}

static R_PORTABLE_MARKER r_app_nextportablemarkerline (
	_In_reads_bytes_ (length) LPCSTR buffer,
	_In_ ULONG_PTR length,
	_In_ LPCWSTR name,
	_Inout_ PULONG_PTR offset
)
{
	ULONG_PTR start = *offset;
	ULONG_PTR end = start;

	while (end < length && buffer[end] != '\n')
		end++;

	*offset = end < length ? end + 1 : end;

	if (end > start && buffer[end - 1] == '\r')
		end--;

	return r_app_matchportablemarkerline (buffer + start, end - start, name);
}

R_PORTABLE_MARKER r_app_parseportablemarker (
	_In_reads_bytes_ (length) LPCSTR buffer,
	_In_ ULONG_PTR length,
	_In_ LPCWSTR name
)
{
	ULONG_PTR offset = r_app_portablemarkerprefix (buffer, length);
	R_PORTABLE_MARKER marker = PortableMarkerPortable;
	R_PORTABLE_MARKER line;

	while (offset < length)
	{
		line = r_app_nextportablemarkerline (buffer, length, name, &offset);

		if (line == PortableMarkerMoving)
			return line;

		if (line == PortableMarkerFixed)
			marker = line;
	}

	return marker;
}

PR_BYTE r_app_makeportablemarker (
	_In_reads_bytes_ (length) LPCSTR buffer,
	_In_ ULONG_PTR length,
	_In_ LPCWSTR name,
	_In_ R_PORTABLE_MARKER marker
)
{
	ULONG_PTR prefix = r_app_portablemarkerprefix (buffer, length);
	ULONG_PTR offset = prefix;
	ULONG_PTR written = prefix;
	ULONG_PTR name_length = wcslen (name);
	ULONG_PTR start;
	BOOLEAN has_lf = FALSE;
	BOOLEAN has_crlf = FALSE;
	R_PORTABLE_MARKER line;
	PR_BYTE bytes = r_obj_createbyte_ex (NULL, length + name_length + 16);
	LPCSTR suffix;
	LPCSTR newline;

	if (prefix)
		RtlCopyMemory (bytes->buffer, buffer, prefix);

	while (offset < length)
	{
		start = offset;
		line = r_app_nextportablemarkerline (buffer, length, name, &offset);

		if (buffer[offset - 1] == '\n')
		{
			has_lf = TRUE;

			if (offset - start >= 2 && buffer[offset - 2] == '\r')
				has_crlf = TRUE;
		}

		if (line == PortableMarkerPortable)
		{
			RtlCopyMemory (bytes->buffer + written, buffer + start, offset - start);
			written += offset - start;
		}
	}

	if (marker == PortableMarkerFixed || marker == PortableMarkerMoving)
	{
		newline = has_lf && !has_crlf ? "\n" : "\r\n";

		if (written > prefix && bytes->buffer[written - 1] != '\n')
		{
			RtlCopyMemory (bytes->buffer + written, newline, strlen (newline));
			written += strlen (newline);
		}

		for (ULONG_PTR i = 0; i < name_length; i++)
			bytes->buffer[written++] = (name[i] > 0x7F) ? '_' : r_app_asciilower ((CHAR)name[i]);

		suffix = (marker == PortableMarkerFixed) ? "-fixed" : "-moving";
		RtlCopyMemory (bytes->buffer + written, suffix, strlen (suffix));
		written += strlen (suffix);
		RtlCopyMemory (bytes->buffer + written, newline, strlen (newline));
		written += strlen (newline);
	}

	r_obj_setbytelength (bytes, written);

	return bytes;
}

_Success_ (NT_SUCCESS (return))
static NTSTATUS r_app_readportablemarkerfile (
	_In_ PR_STRINGREF path,
	_Out_ PR_BYTE_PTR out_buffer
)
{
	LARGE_INTEGER size;
	HANDLE hfile;
	NTSTATUS status;

	*out_buffer = NULL;

	status = r_fs_openfile (path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, 0, FALSE, &hfile);

	if (!NT_SUCCESS (status))
		return status;

	status = r_fs_getsize (NULL, hfile, &size);

	if (NT_SUCCESS (status))
	{
		if (!size.QuadPart)
		{
			*out_buffer = r_obj_createbyte_ex (NULL, 0);
			r_obj_setbytelength (*out_buffer, 0);
		}
		else
		{
			status = r_fs_readbytes (hfile, out_buffer);

			if (NT_SUCCESS (status) && (*out_buffer)->length != (ULONG_PTR)size.QuadPart)
			{
				r_obj_dereference (*out_buffer);
				*out_buffer = NULL;
				status = STATUS_END_OF_FILE;
			}
		}
	}

	NtClose (hfile);

	return status;
}

R_PORTABLE_MARKER r_app_readportablemarker (
	_In_ PR_STRINGREF path,
	_In_ LPCWSTR name
)
{
	R_PORTABLE_MARKER marker;
	PR_BYTE bytes;
	NTSTATUS status;

	if (!r_fs_exists (path))
		return PortableMarkerNone;

	status = r_app_readportablemarkerfile (path, &bytes);

	// a marker that exists but cannot be read still means portable
	if (!NT_SUCCESS (status))
		return PortableMarkerPortable;

	marker = r_app_parseportablemarker (bytes->buffer, bytes->length, name);

	r_obj_dereference (bytes);

	return marker;
}

_Success_ (NT_SUCCESS (return))
static NTSTATUS r_app_writeportablemarker_unlocked (
	_In_ PR_STRINGREF path,
	_In_ LPCWSTR name,
	_In_ R_PORTABLE_MARKER marker
)
{
	PR_BYTE bytes = NULL;
	PR_BYTE content;
	PR_STRING directory;
	PR_STRING tmp_base;
	NTSTATUS status;

	status = r_app_readportablemarkerfile (path, &bytes);

	if (!NT_SUCCESS (status) && status != STATUS_OBJECT_NAME_NOT_FOUND)
		return status;

	content = r_app_makeportablemarker (bytes ? bytes->buffer : "", bytes ? bytes->length : 0, name, marker);

	if (bytes)
		r_obj_dereference (bytes);

	directory = r_path_getbasedirectory (path);

	tmp_base = r_format_string (L"%s\\%s-%s", directory ? directory->buffer : L".", name, R_APP_PORTABLE_MARKER_FILE);

	if (directory)
		r_obj_dereference (directory);

	if (tmp_base)
	{
		status = r_fs_writefileatomic (path, &tmp_base->sr, content->buffer, content->length);

		r_obj_dereference (tmp_base);
	}
	else
	{
		status = STATUS_NO_MEMORY;
	}

	r_obj_dereference (content);

	return status;
}

_Success_ (NT_SUCCESS (return))
NTSTATUS r_app_writeportablemarker (
	_In_ PR_STRINGREF path,
	_In_ LPCWSTR name,
	_In_ R_PORTABLE_MARKER marker
)
{
	PR_STRING lock_path;
	HANDLE lock;
	ULONGLONG started;
	DWORD error;
	NTSTATUS status;

	lock_path = r_format_string (L"%.*s.lock", (INT)(path->length / sizeof (WCHAR)), path->buffer);
	started = GetTickCount64 ();

	// The same file lock is used by every app and installer sharing this marker.
	for (;;)
	{
		lock = CreateFileW (lock_path->buffer, GENERIC_READ | GENERIC_WRITE | DELETE, 0, NULL,
			CREATE_NEW, FILE_ATTRIBUTE_NORMAL | FILE_FLAG_DELETE_ON_CLOSE, NULL);

		if (lock != INVALID_HANDLE_VALUE)
			break;

		error = GetLastError ();

		if (error == ERROR_FILE_EXISTS || error == ERROR_ALREADY_EXISTS)
		{
			lock = CreateFileW (lock_path->buffer, GENERIC_READ, 0, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);

			if (lock != INVALID_HANDLE_VALUE)
				break;

			error = GetLastError ();
		}

		if ((error != ERROR_FILE_NOT_FOUND && error != ERROR_SHARING_VIOLATION && error != ERROR_LOCK_VIOLATION)
			|| GetTickCount64 () - started >= 5000)
		{
			r_obj_dereference (lock_path);
			return r_sys_doserrortontstatus (error);
		}

		Sleep (50);
	}

	r_obj_dereference (lock_path);
	status = r_app_writeportablemarker_unlocked (path, name, marker);
	CloseHandle (lock);

	return status;
}

static PR_STRING r_app_getportablemarkerpath ()
{
	return r_obj_concatstrings (3, r_app_getdirectory ()->buffer, L"\\", R_APP_PORTABLE_MARKER_FILE);
}

R_PORTABLE_MARKER r_app_getportablemarker ()
{
	R_PORTABLE_MARKER marker;
	PR_STRING path;

	path = r_app_getportablemarkerpath ();

	marker = r_app_readportablemarker (&path->sr, r_app_getnameshort ());

	r_obj_dereference (path);

	return marker;
}

_Success_ (NT_SUCCESS (return))
NTSTATUS r_app_setportablemarker (
	_In_ R_PORTABLE_MARKER marker
)
{
	PR_STRING path;
	NTSTATUS status;

	path = r_app_getportablemarkerpath ();

	status = r_app_writeportablemarker (&path->sr, r_app_getnameshort (), marker);

	r_obj_dereference (path);

	return status;
}

BOOLEAN r_app_isportable ()
{
	static R_INITONCE init_once = PR_INITONCE_INIT;
	static BOOLEAN is_portable = FALSE;

	if (r_initonce_begin (&init_once))
	{
		if (app_global.info.is_portable_switch)
		{
			is_portable = TRUE;
		}
		else
		{
			// portable.dat next to the exe is the only marker; a "<name-short>.ini" next to the exe alone does
			// not mean portable. "<name>-moving" is left by the installer after a switch to installed mode
			// (datalocation_takeover).
			is_portable = (r_app_getportablemarker () == PortableMarkerPortable);
		}

		r_initonce_end (&init_once);
	}

	return is_portable;
}

VOID r_app_initialize_controls ()
{
	INITCOMMONCONTROLSEX icex = {0};

	icex.dwSize = sizeof (icex);
	icex.dwICC = ICC_STANDARD_CLASSES | ICC_LINK_CLASS | ICC_LISTVIEW_CLASSES | ICC_TREEVIEW_CLASSES | ICC_WIN95_CLASSES;

	InitCommonControlsEx (&icex);
}

VOID r_app_initialize_dll ()
{
	// prevents dll planting in the application directory
	SetDllDirectoryW (L"");

	SetSearchPathMode (BASE_SEARCH_PATH_ENABLE_SAFE_SEARCHMODE | BASE_SEARCH_PATH_PERMANENT);

	SetDefaultDllDirectories (LOAD_LIBRARY_SEARCH_USER_DIRS | LOAD_LIBRARY_SEARCH_SYSTEM32);
}

VOID r_app_initialize_locale ()
{
	PR_STRING string;
	LANGID ui_language;

	r_obj_clearreference (&app_global.locale.default_name);

	// the first language follows the Windows display language, not the regional format
	// (LOCALE_USER_DEFAULT): German Windows with English number formats starts in German
	ui_language = GetUserDefaultUILanguage ();

	// Windows names Brazilian Portuguese just "Portuguese", the language file has its own section
	if (ui_language == MAKELANGID (LANG_PORTUGUESE, SUBLANG_PORTUGUESE_BRAZILIAN))
	{
		string = r_obj_createstring (L"Portuguese (Brazil)");
	}
	else
	{
		string = r_locale_getinfo (MAKELCID (ui_language, SORT_DEFAULT), LOCALE_SENGLISHLANGUAGENAME);
	}

	if (!string)
		string = r_locale_getinfo (LOCALE_USER_DEFAULT, LOCALE_SENGLISHLANGUAGENAME);

	if (!string)
		string = r_locale_getinfo (LOCALE_SYSTEM_DEFAULT, LOCALE_SENGLISHLANGUAGENAME);

	app_global.locale.default_name = string;
}

VOID r_app_initialize_mitigations ()
{
	PROCESS_MITIGATION_POLICY_INFORMATION policy = {0};
	NTSTATUS status;

	// failures are ignored below: a policy the system does not support just stays off
	policy.Policy = ProcessSignaturePolicy;
	policy.SignaturePolicy.Flags = 0;
	policy.SignaturePolicy.MicrosoftSignedOnly = TRUE;

	status = NtSetInformationProcess (NtCurrentProcess (), ProcessMitigationPolicy, &policy, sizeof (policy));

	policy.Policy = ProcessExtensionPointDisablePolicy;
	policy.ExtensionPointDisablePolicy.Flags = 0;
	policy.ExtensionPointDisablePolicy.DisableExtensionPoints = TRUE;

	status = NtSetInformationProcess (NtCurrentProcess (), ProcessMitigationPolicy, &policy, sizeof (policy));

	policy.Policy = ProcessDynamicCodePolicy;
	policy.DynamicCodePolicy.Flags = 0;
	policy.DynamicCodePolicy.ProhibitDynamicCode = TRUE;

	status = NtSetInformationProcess (NtCurrentProcess (), ProcessMitigationPolicy, &policy, sizeof (policy));
}

PR_STRING r_app_getdirectory ()
{
	static R_INITONCE init_once = PR_INITONCE_INIT;
	static PR_STRING cached_path = NULL;

	R_STRINGREF sr;

	if (r_initonce_begin (&init_once))
	{
		r_obj_initializestringref (&sr, r_sys_getimagepath ());

		cached_path = r_path_getbasedirectory (&sr);

		r_initonce_end (&init_once);
	}

	return cached_path;
}

_Ret_maybenull_
PR_STRING r_app_getconfigpath ()
{
	static R_INITONCE init_once = PR_INITONCE_INIT;
	static PR_STRING cached_result = NULL;

	WCHAR relative_path[128];
	PR_STRING string;
	PR_STRING path;
	HRESULT status;

	if (s_is_datadirectoryrejected || s_found_datadirectory)
		return NULL;

	if (r_initonce_begin (&init_once))
	{
		if (r_app_isportable ())
		{
			path = r_app_getdirectory ();

			if (path)
			{
				string = r_format_string (L"%s\\%s.ini", path->buffer, r_app_getnameshort ());

				cached_result = string;
			}
		}
		else
		{
			r_str_printf (relative_path, RTL_NUMBER_OF (relative_path), L"\\%s\\%s.ini", r_app_getnameshort (), r_app_getnameshort ());

			// same folder as r_app_getdatadirectory, see there
			status = r_path_getknownfolder (&FOLDERID_ProgramData, 0, relative_path, &string);

			if (SUCCEEDED (status))
				cached_result = string;
		}

		r_initonce_end (&init_once);
	}

	return cached_result;
}

static BOOLEAN r_app_iscrashfolderusable (
	_In_ PR_STRING path,
	_In_ BOOLEAN is_create
)
{
	NTSTATUS status;

	status = r_safepath_checkfolder (path, is_create);

	return NT_SUCCESS (status) || (!is_create && (status == STATUS_OBJECT_NAME_NOT_FOUND || status == STATUS_OBJECT_PATH_NOT_FOUND));
}

_Ret_maybenull_
PR_STRING r_app_getcrashdirectory (
	_In_ BOOLEAN is_create
)
{
	static R_INITONCE init_once = PR_INITONCE_INIT;
	static R_QUEUED_LOCK cached_lock = PR_QUEUED_LOCK_INIT; // guards both cached paths below
	static PR_STRING cached_path = NULL;
	static PR_STRING cached_custom_path = NULL;

	PR_STRING data_dir;
	PR_STRING custom_path;
	PR_STRING result;

	// re-checked on every call (unlike the default path below) so a path the user
	// just saved in the options dialog takes effect immediately, without a restart
	custom_path = r_config_getstringexpand (CFG_CRASH_DUMPS_PATH, NULL, NULL);

	if (custom_path && !r_str_isempty (custom_path->buffer) && r_app_iscrashfolderusable (custom_path, is_create))
	{
		r_queuedlock_acquireexclusive (&cached_lock);

		// callers only receive a raw pointer and may still hold it (e.g. across a modal
		// dialog), so keep the existing object alive whenever the path did not change
		if (!cached_custom_path || !r_str_isequal (&cached_custom_path->sr, &custom_path->sr, TRUE))
			r_obj_movereference ((PVOID_PTR)&cached_custom_path, r_obj_reference (custom_path));

		result = cached_custom_path;

		r_queuedlock_releaseexclusive (&cached_lock);

		r_obj_dereference (custom_path);

		return result;
	}

	if (custom_path)
		r_obj_dereference (custom_path);

	if (r_initonce_begin (&init_once))
	{
		data_dir = r_app_getdatadirectory ();

		if (data_dir)
			cached_path = r_format_string (L"%s\\dumps", data_dir->buffer);

		r_initonce_end (&init_once);
	}

	r_queuedlock_acquireshared (&cached_lock);
	result = cached_path;
	r_queuedlock_releaseshared (&cached_lock);

	if (!result)
		return NULL;

	if (is_create && !r_fs_exists (&result->sr))
	{
		if (!NT_SUCCESS (r_fs_createdirectory (&result->sr)))
		{
			// the data directory can be read-only in portable mode (e.g. run from a
			// read-only medium); fall back to a location that is always writable instead of
			// silently losing the crash report
			WCHAR relative_path[128];
			PR_STRING fallback_path;
			HRESULT status;

			r_str_printf (relative_path, RTL_NUMBER_OF (relative_path), L"\\%s\\dumps", r_app_getnameshort ());

			status = r_path_getknownfolder (&FOLDERID_RoamingAppData, 0, relative_path, &fallback_path);

			if (SUCCEEDED (status))
			{
				// the profile is open to every program of the user without admin rights, which
				// could make the folder or its parent a link elsewhere and have the elevated
				// process write its dump there; a link means no fallback
				if (r_app_iscrashfolderusable (fallback_path, TRUE))
				{
					r_queuedlock_acquireexclusive (&cached_lock);

					// the replaced object is deliberately kept alive (once per process): other
					// callers received it as a raw pointer and may still be using it
					if (cached_path == result)
					{
						cached_path = fallback_path;
					}
					else
					{
						r_obj_dereference (fallback_path); // another caller switched first
					}

					result = cached_path;

					r_queuedlock_releaseexclusive (&cached_lock);
				}
				else
				{
					r_obj_dereference (fallback_path);
				}
			}
		}
	}

	return result;
}

PR_STRING r_app_getlocalepath ()
{
	static R_INITONCE init_once = PR_INITONCE_INIT;
	static PR_STRING cached_path = NULL;

	if (r_initonce_begin (&init_once))
	{
		cached_path = r_format_string (L"%s\\%s.lng", r_app_getdirectory ()->buffer, r_app_getnameshort ());

		r_initonce_end (&init_once);
	}

	return cached_path;
}

_Ret_maybenull_
PR_STRING r_app_getlogpath ()
{
	PR_STRING data_dir;
	PR_STRING log_dir;
	PR_STRING default_path;
	PR_STRING result;

	// re-derived on every call, so an "ErrorLogPath" override takes effect without a restart. The "logs"
	// folder is created by r_log_getfilehandle right before it writes, not here: this getter is also called
	// just to show the path or enable menu items.
	data_dir = r_app_getdatadirectory ();

	if (!data_dir)
		return NULL;

	log_dir = r_format_string (L"%s\\logs", data_dir->buffer);

	// the folder is shared with the other portable programs of the folder, the name says whose
	default_path = r_format_string (L"%s\\%s.log", log_dir->buffer, r_app_getnameshort ());

	r_obj_dereference (log_dir);

	result = r_config_getstringexpand (CFG_ERROR_LOG_PATH, default_path->buffer, NULL);

	r_obj_dereference (default_path);

	return result;
}

// owner administrators; full control for SYSTEM and administrators, read and execute for users;
// nothing inherited from above
#define R_APP_DATADIRECTORY_SDDL L"O:BAD:P(A;OICI;FA;;;SY)(A;OICI;FA;;;BA)(A;OICI;0x1200a9;;;BU)"

typedef struct R_APP_TRUST_CONTEXT
{
	PSID default_owner;
	BOOLEAN is_trusted;
} R_APP_TRUST_CONTEXT, *PR_APP_TRUST_CONTEXT;

static BOOLEAN r_app_istrustedowner (
	_In_ HANDLE hfile,
	_In_ PSID default_owner
)
{
	PSECURITY_DESCRIPTOR security_descriptor = NULL;
	PSID owner = NULL;
	BOOLEAN is_trusted = FALSE;

	if (GetSecurityInfo (hfile, SE_FILE_OBJECT, OWNER_SECURITY_INFORMATION, &owner, NULL, NULL, NULL, &security_descriptor) != ERROR_SUCCESS)
		return FALSE;

	if (owner && IsValidSid (owner))
		is_trusted = IsWellKnownSid (owner, WinBuiltinAdministratorsSid) || IsWellKnownSid (owner, WinLocalSystemSid) || EqualSid (owner, default_owner);

	LocalFree (security_descriptor);

	return is_trusted;
}

static BOOLEAN r_app_istrustedtree (
	_In_ PR_STRINGREF path,
	_In_ BOOLEAN is_directory,
	_In_ PSID default_owner
);

static BOOLEAN NTAPI r_app_istrustedtree_callback (
	_In_ PR_STRING path,
	_In_ ULONG attributes,
	_In_ PLARGE_INTEGER creation_time,
	_In_ PLARGE_INTEGER lastwrite_time,
	_In_opt_ PVOID context
)
{
	PR_APP_TRUST_CONTEXT trust_context = context;

	UNREFERENCED_PARAMETER (creation_time);
	UNREFERENCED_PARAMETER (lastwrite_time);

	if (!trust_context || !trust_context->is_trusted)
		return FALSE;

	// a link is not followed: it counts as untrusted on its own
	if ((attributes & FILE_ATTRIBUTE_REPARSE_POINT) || !r_app_istrustedtree (&path->sr, !!(attributes & FILE_ATTRIBUTE_DIRECTORY), trust_context->default_owner))
	{
		trust_context->is_trusted = FALSE;

		return FALSE;
	}

	return TRUE;
}

static BOOLEAN r_app_istrustedtree (
	_In_ PR_STRINGREF path,
	_In_ BOOLEAN is_directory,
	_In_ PSID default_owner
)
{
	FILE_BASIC_INFORMATION basic_info = {0};
	R_APP_TRUST_CONTEXT context = {0};
	IO_STATUS_BLOCK isb;
	HANDLE hfile;
	NTSTATUS status;

	status = r_fs_openfile (
		path,
		READ_CONTROL | (is_directory ? FILE_LIST_DIRECTORY : 0),
		FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
		FILE_OPEN_REPARSE_POINT,
		is_directory,
		&hfile
	);

	if (!NT_SUCCESS (status))
		return FALSE;

	status = NtQueryInformationFile (hfile, &isb, &basic_info, sizeof (basic_info), FileBasicInformation);

	if (NT_SUCCESS (status) && !(basic_info.FileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) && r_app_istrustedowner (hfile, default_owner))
	{
		context.default_owner = default_owner;
		context.is_trusted = TRUE;

		if (is_directory)
		{
			status = r_fs_enumfiles (path, hfile, NULL, &r_app_istrustedtree_callback, &context);

			if (!NT_SUCCESS (status))
				context.is_trusted = FALSE;
		}
	}

	NtClose (hfile);

	return context.is_trusted;
}

// An existing data folder gets the final dacl on itself first, through a handle to the folder
// itself (never a link's target) and without touching what is below: with the rights inherited
// from %ProgramData% a user could otherwise still put a file or junction into it between the
// check of r_app_istrustedtree and r_app_securedatadirectory, which would then make it look like
// one of the administrators'. A link, or a folder whose dacl cannot be set, is left to the check.
static VOID r_app_lockdatadirectory (
	_In_ PR_STRING path,
	_In_ PSECURITY_DESCRIPTOR security_descriptor
)
{
	FILE_BASIC_INFORMATION basic_info = {0};
	IO_STATUS_BLOCK isb;
	HANDLE hfile;
	NTSTATUS status;

	status = r_fs_openfile (&path->sr, READ_CONTROL | WRITE_DAC | FILE_READ_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, FILE_OPEN_REPARSE_POINT, TRUE, &hfile);

	if (!NT_SUCCESS (status))
		return;

	status = NtQueryInformationFile (hfile, &isb, &basic_info, sizeof (basic_info), FileBasicInformation);

	// the native call sets the dacl of this object only, it does not walk the folders below;
	// r_app_securedatadirectory protects it from inheritance afterwards
	if (NT_SUCCESS (status) && !(basic_info.FileAttributes & FILE_ATTRIBUTE_REPARSE_POINT))
		NtSetSecurityObject (hfile, DACL_SECURITY_INFORMATION, security_descriptor);

	NtClose (hfile);
}

// in HKLM, which only administrators may write; setup removes it with the folder
#define R_APP_PROOF_VALUE L"DataFolderId"

static VOID r_app_getproofkey (
	_Out_writes_ (length) LPWSTR buffer,
	_In_ ULONG length
)
{
	r_str_printf (buffer, length, L"SOFTWARE\\%s", r_app_getnameshort ());
}

// Owner and rights of a found folder prove nothing: whoever could write to it before may still hold a
// handle, or have set clean rights before moving it here. Only a folder this program created is kept.
static BOOLEAN r_app_isprovendirectory (
	_In_ PR_STRING path
)
{
	WCHAR key[128];
	WCHAR proof[64];
	PR_STRING id;
	ULONG size = sizeof (proof);
	BOOLEAN is_proven;

	r_app_getproofkey (key, RTL_NUMBER_OF (key));

	if (RegGetValueW (HKEY_LOCAL_MACHINE, key, R_APP_PROOF_VALUE, RRF_RT_REG_SZ, NULL, proof, &size) != ERROR_SUCCESS)
		return FALSE;

	id = r_safepath_getfolderid (path);

	if (!id)
		return FALSE;

	is_proven = (r_str_compare (id->buffer, proof, TRUE) == 0);

	r_obj_dereference (id);

	return is_proven;
}

static NTSTATUS r_app_writeproof (
	_In_ PR_STRING path
)
{
	WCHAR key[128];
	PR_STRING id;
	ULONG error;

	id = r_safepath_getfolderid (path);

	if (!id)
		return STATUS_UNSUCCESSFUL;

	r_app_getproofkey (key, RTL_NUMBER_OF (key));

	error = RegSetKeyValueW (HKEY_LOCAL_MACHINE, key, R_APP_PROOF_VALUE, REG_SZ, id->buffer, (ULONG)(id->length + sizeof (UNICODE_NULL)));

	r_obj_dereference (id);

	return (error == ERROR_SUCCESS) ? STATUS_SUCCESS : r_sys_doserrortontstatus (error);
}

BOOLEAN r_app_hasdata (
	_In_ PR_STRING path
)
{
	static const LPCWSTR suffixes[] = {L"-rules.xml", L".ini"};

	PR_STRING file_path;
	ULONG attributes;
	ULONG error;

	attributes = GetFileAttributesW (path->buffer);

	if (attributes == INVALID_FILE_ATTRIBUTES || !(attributes & FILE_ATTRIBUTE_DIRECTORY) || (attributes & FILE_ATTRIBUTE_REPARSE_POINT))
		return FALSE;

	for (ULONG i = 0; i < RTL_NUMBER_OF (suffixes); i++)
	{
		file_path = r_format_string (L"%s\\%s%s", path->buffer, r_app_getnameshort (), suffixes[i]);

		error = (GetFileAttributesW (file_path->buffer) == INVALID_FILE_ATTRIBUTES) ? GetLastError () : ERROR_SUCCESS;

		r_obj_dereference (file_path);

		if (error != ERROR_FILE_NOT_FOUND)
			return TRUE;
	}

	return FALSE;
}

static BOOLEAN r_app_ishardlinked (
	_In_ PR_STRING path
)
{
	HANDLE hfile;
	ULONG count;

	if (!NT_SUCCESS (r_fs_openfile (&path->sr, FILE_READ_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, FILE_OPEN_REPARSE_POINT, FALSE, &hfile)))
		return FALSE;

	count = r_safepath_getlinkcount (hfile);

	NtClose (hfile);

	return count > 1;
}

// anybody may have created the folder, and a path of 32767 characters has room for a deeper tree than the stack
#define R_APP_FOUND_DEPTH_MAX 32

typedef struct R_APP_LINKS_CONTEXT
{
	ULONG depth;
	BOOLEAN is_link;
} R_APP_LINKS_CONTEXT, *PR_APP_LINKS_CONTEXT;

static BOOLEAN NTAPI r_app_haslinks_callback (
	_In_ PR_STRING path,
	_In_ ULONG attributes,
	_In_ PLARGE_INTEGER creation_time,
	_In_ PLARGE_INTEGER lastwrite_time,
	_In_opt_ PVOID context
)
{
	PR_APP_LINKS_CONTEXT links_context = context;

	UNREFERENCED_PARAMETER (creation_time);
	UNREFERENCED_PARAMETER (lastwrite_time);

	if (!links_context)
		return FALSE;

	if (attributes & FILE_ATTRIBUTE_REPARSE_POINT)
	{
		links_context->is_link = TRUE;
	}
	else if (!(attributes & FILE_ATTRIBUTE_DIRECTORY))
	{
		links_context->is_link = r_app_ishardlinked (path);
	}
	else if (links_context->depth >= R_APP_FOUND_DEPTH_MAX)
	{
		links_context->is_link = TRUE;
	}
	else
	{
		links_context->depth += 1;

		r_fs_enumfiles (&path->sr, NULL, NULL, &r_app_haslinks_callback, links_context);

		links_context->depth -= 1;
	}

	return !links_context->is_link;
}

// TRUE as well for a tree that is too deep to be checked
BOOLEAN r_app_haslinks (
	_In_ PR_STRING path
)
{
	R_APP_LINKS_CONTEXT context = {0};

	r_fs_enumfiles (&path->sr, NULL, NULL, &r_app_haslinks_callback, &context);

	return context.is_link;
}

VOID r_app_getdatestamp (
	_Out_writes_ (16) LPWSTR stamp
)
{
	SYSTEMTIME st;

	r_unixtime_to_localsystemtime (r_unixtime_now (), &st);

	r_str_printf (stamp, 16, L"%04d%02d%02d-%02d%02d%02d", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
}

// On failure the folder must not be used. With out_found a folder that holds rules or settings but is
// not trusted fails without a change. Logs nothing: r_log would come back to r_app_getdatadirectory
// and write into the folder.
static NTSTATUS r_app_preparedatadirectory (
	_In_ PR_STRING path,
	_Out_opt_ PBOOLEAN out_found,
	_Outptr_result_maybenull_ PR_STRING_PTR out_retired
)
{
	WCHAR stamp[16];
	PSECURITY_DESCRIPTOR security_descriptor = NULL;
	SECURITY_ATTRIBUTES sa = {0};
	PTOKEN_OWNER token_owner = NULL;
	PR_STRING retired_path = NULL;
	ULONG error;
	NTSTATUS status;
	BOOLEAN is_trusted = FALSE;
	BOOLEAN is_create = FALSE;
	BOOLEAN is_retired = FALSE;

	if (out_found)
		*out_found = FALSE;

	*out_retired = NULL;

	status = r_sys_querytokeninformation (NtCurrentProcessToken (), TokenOwner, &token_owner);

	if (!NT_SUCCESS (status))
		return status;

	if (!ConvertStringSecurityDescriptorToSecurityDescriptorW (R_APP_DATADIRECTORY_SDDL, SDDL_REVISION_1, &security_descriptor, NULL))
	{
		status = r_sys_doserrortontstatus (GetLastError ());

		r_mem_free (token_owner);

		return status;
	}

	// the attributes of a link itself, not of its target
	if (GetFileAttributesW (path->buffer) == INVALID_FILE_ATTRIBUTES)
	{
		error = GetLastError ();

		if (error != ERROR_FILE_NOT_FOUND && error != ERROR_PATH_NOT_FOUND)
		{
			status = r_sys_doserrortontstatus (error);

			goto CleanupExit;
		}

		is_create = TRUE;
	}
	else
	{
		if (r_app_isprovendirectory (path))
		{
			r_app_lockdatadirectory (path, security_descriptor);

			is_trusted = r_app_istrustedtree (&path->sr, TRUE, token_owner->Owner);
		}

		if (!is_trusted && out_found && r_app_hasdata (path) && !r_app_haslinks (path))
		{
			*out_found = TRUE;

			status = STATUS_CANCELLED;

			goto CleanupExit;
		}

		if (!is_trusted)
		{
			r_app_getdatestamp (stamp);

			retired_path = r_format_string (L"%s-old-%s", path->buffer, stamp);

			// renames a link itself, not its target
			if (!MoveFileExW (path->buffer, retired_path->buffer, 0))
			{
				status = r_sys_doserrortontstatus (GetLastError ());

				goto CleanupExit;
			}

			is_retired = TRUE;
			is_create = TRUE;
		}
	}

	if (is_create)
	{
		sa.nLength = sizeof (sa);
		sa.lpSecurityDescriptor = security_descriptor;
		sa.bInheritHandle = FALSE;

		// fails if the name was taken in the meantime
		if (!CreateDirectoryW (path->buffer, &sa))
		{
			status = r_sys_doserrortontstatus (GetLastError ());

			goto CleanupExit;
		}

		status = r_app_writeproof (path);

		if (!NT_SUCCESS (status))
		{
			RemoveDirectoryW (path->buffer);

			goto CleanupExit;
		}
	}

	status = STATUS_SUCCESS;

CleanupExit:

	// without a new folder the old one keeps its name; it is still not used
	if (!NT_SUCCESS (status) && is_retired && MoveFileExW (retired_path->buffer, path->buffer, 0))
		is_retired = FALSE;

	if (is_retired)
	{
		*out_retired = retired_path;
	}
	else if (retired_path)
	{
		r_obj_dereference (retired_path);
	}

	if (security_descriptor)
		LocalFree (security_descriptor);

	r_mem_free (token_owner);

	return status;
}

static VOID r_app_securedatadirectory (
	_In_ PR_STRING path
)
{
	PSECURITY_DESCRIPTOR security_descriptor = NULL;
	PSID owner = NULL;
	PACL dacl = NULL;
	BOOL is_present = FALSE;
	BOOL is_defaulted = FALSE;
	ULONG status;

	if (!r_sys_iselevated ())
		return;

	if (!ConvertStringSecurityDescriptorToSecurityDescriptorW (R_APP_DATADIRECTORY_SDDL, SDDL_REVISION_1, &security_descriptor, NULL))
	{
		r_log (LOG_LEVEL_ERROR, NULL, L"ConvertStringSecurityDescriptorToSecurityDescriptorW", GetLastError (), path->buffer);

		return;
	}

	if (GetSecurityDescriptorOwner (security_descriptor, &owner, &is_defaulted) && GetSecurityDescriptorDacl (security_descriptor, &is_present, &dacl, &is_defaulted))
	{
		status = TreeSetNamedSecurityInfoW (
			path->buffer,
			SE_FILE_OBJECT,
			OWNER_SECURITY_INFORMATION | DACL_SECURITY_INFORMATION | PROTECTED_DACL_SECURITY_INFORMATION,
			owner,
			NULL,
			dacl,
			NULL,
			TREE_SEC_INFO_RESET,
			NULL,
			ProgressInvokeNever,
			NULL
		);

		if (status != ERROR_SUCCESS)
			r_log (LOG_LEVEL_ERROR, NULL, L"TreeSetNamedSecurityInfoW", status, path->buffer);
	}

	LocalFree (security_descriptor);
}

_Success_ (NT_SUCCESS (return))
NTSTATUS r_app_preparesecuredirectory (
	_In_ PR_STRING path,
	_Outptr_result_maybenull_ PR_STRING_PTR out_retired
)
{
	NTSTATUS status;

	*out_retired = NULL;

	if (!r_sys_iselevated ())
		return STATUS_ACCESS_DENIED;

	status = r_app_preparedatadirectory (path, NULL, out_retired);

	if (NT_SUCCESS (status))
		r_app_securedatadirectory (path);

	return status;
}

typedef struct R_APP_SECURE_CONTEXT
{
	PSECURITY_DESCRIPTOR security_descriptor;
	ULONG depth;
	NTSTATUS status;
} R_APP_SECURE_CONTEXT, *PR_APP_SECURE_CONTEXT;

static NTSTATUS r_app_secureentry (
	_In_ PR_STRING path,
	_In_ BOOLEAN is_directory,
	_In_ PSECURITY_DESCRIPTOR security_descriptor,
	_In_ ULONG depth
);

static BOOLEAN NTAPI r_app_secureentry_callback (
	_In_ PR_STRING path,
	_In_ ULONG attributes,
	_In_ PLARGE_INTEGER creation_time,
	_In_ PLARGE_INTEGER lastwrite_time,
	_In_opt_ PVOID context
)
{
	PR_APP_SECURE_CONTEXT secure_context = context;

	UNREFERENCED_PARAMETER (creation_time);
	UNREFERENCED_PARAMETER (lastwrite_time);

	if (!secure_context)
		return FALSE;

	secure_context->status = r_app_secureentry (path, !!(attributes & FILE_ATTRIBUTE_DIRECTORY), secure_context->security_descriptor, secure_context->depth);

	return NT_SUCCESS (secure_context->status);
}

// A folder is closed to everybody else before its entries are listed, and the native call changes only
// the opened entry, so no link that turns up meanwhile is followed. The rights of a file with a second
// name would also apply outside of the folder.
static NTSTATUS r_app_secureentry (
	_In_ PR_STRING path,
	_In_ BOOLEAN is_directory,
	_In_ PSECURITY_DESCRIPTOR security_descriptor,
	_In_ ULONG depth
)
{
	R_APP_SECURE_CONTEXT context = {0};
	HANDLE hfile;
	NTSTATUS status;

	status = r_fs_openfile (
		&path->sr,
		READ_CONTROL | WRITE_DAC | WRITE_OWNER | FILE_READ_ATTRIBUTES,
		FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
		FILE_OPEN_REPARSE_POINT,
		is_directory,
		&hfile
	);

	if (!NT_SUCCESS (status))
		return status;

	if (r_safepath_islink (hfile) || (!is_directory && r_safepath_getlinkcount (hfile) != 1))
	{
		status = STATUS_UNTRUSTED_MOUNT_POINT;
	}
	else
	{
		status = NtSetSecurityObject (hfile, OWNER_SECURITY_INFORMATION | DACL_SECURITY_INFORMATION | PROTECTED_DACL_SECURITY_INFORMATION, security_descriptor);
	}

	NtClose (hfile);

	if (!NT_SUCCESS (status) || !is_directory)
		return status;

	if (depth > R_APP_FOUND_DEPTH_MAX)
		return STATUS_NAME_TOO_LONG;

	context.security_descriptor = security_descriptor;
	context.depth = depth + 1;
	context.status = STATUS_SUCCESS;

	status = r_fs_enumfiles (&path->sr, NULL, NULL, &r_app_secureentry_callback, &context);

	return NT_SUCCESS (context.status) ? status : context.status;
}

_Success_ (NT_SUCCESS (return))
NTSTATUS r_app_secureentries (
	_In_ PR_STRING path
)
{
	PSECURITY_DESCRIPTOR security_descriptor;
	NTSTATUS status;

	if (!ConvertStringSecurityDescriptorToSecurityDescriptorW (R_APP_DATADIRECTORY_SDDL, SDDL_REVISION_1, &security_descriptor, NULL))
		return r_sys_doserrortontstatus (GetLastError ());

	status = r_app_secureentry (path, TRUE, security_descriptor, 0);

	LocalFree (security_descriptor);

	return status;
}

// the proof comes last: until then the next start asks about the folder again
static NTSTATUS r_app_adoptdatadirectory (
	_In_ PR_STRING path
)
{
	static const LPCWSTR key_names[] = {CFG_LOG_PATH, CFG_ERROR_LOG_PATH, CFG_CRASH_DUMPS_PATH};
	static const LPCWSTR suffixes[] = {L".ini", L".ini.lkg"};

	PR_STRING config_path;
	NTSTATUS status;

	status = r_app_secureentries (path);

	if (!NT_SUCCESS (status))
		return status;

	for (ULONG i = 0; i < RTL_NUMBER_OF (suffixes); i++)
	{
		config_path = r_format_string (L"%s\\%s%s", path->buffer, r_app_getnameshort (), suffixes[i]);

		status = r_config_removekeys (config_path, key_names, RTL_NUMBER_OF (key_names));

		r_obj_dereference (config_path);

		if (!NT_SUCCESS (status))
			return status;
	}

	return r_app_writeproof (path);
}

_Ret_maybenull_
PR_STRING r_app_getfounddatadirectory ()
{
	return s_found_datadirectory;
}

_Success_ (NT_SUCCESS (return))
NTSTATUS r_app_settledatadirectory (
	_In_ BOOLEAN is_take
)
{
	PR_STRING retired_path = NULL;
	PR_STRING path;
	NTSTATUS status;

	path = s_found_datadirectory;

	if (!path)
		return STATUS_SUCCESS;

	status = is_take ? r_app_adoptdatadirectory (path) : r_app_preparedatadirectory (path, NULL, &retired_path);

	if (NT_SUCCESS (status))
	{
		s_found_datadirectory = NULL;

		r_config_initialize ();

		r_app_securedatadirectory (path);
	}

	if (retired_path)
	{
		r_log (LOG_LEVEL_WARNING, NULL, L"r_app_preparedatadirectory", status, retired_path->buffer);

		r_obj_dereference (retired_path);
	}

	return status;
}

_Ret_maybenull_
PR_STRING r_app_getdatadirectory ()
{
	static R_INITONCE init_once = PR_INITONCE_INIT;
	static PR_STRING cached_path = NULL;

	WCHAR relative_path[128];
	PR_STRING retired_path = NULL;
	PR_STRING rejected_path;
	NTSTATUS status;
	BOOLEAN is_found;
	BOOLEAN is_secure = FALSE;

	if (r_initonce_begin (&init_once))
	{
		if (r_app_isportable ())
		{
			cached_path = r_app_getdirectory ();
		}
		else
		{
			r_str_printf (relative_path, RTL_NUMBER_OF (relative_path), L"\\%s", r_app_getnameshort ());

			r_path_getknownfolder (&FOLDERID_ProgramData, 0, relative_path, &cached_path);

			is_secure = TRUE;
		}

		r_initonce_end (&init_once);
	}

	// after r_initonce_end: r_log in there comes back here for the log folder. A planted folder
	// is replaced before anything is created or written there.
	if (is_secure && cached_path && r_sys_iselevated ())
	{
		status = r_app_preparedatadirectory (cached_path, &is_found, &retired_path);

		if (is_found)
		{
			s_found_datadirectory = cached_path;

			// it may have been read from the folder already
			r_config_initialize ();
		}
		else if (NT_SUCCESS (status))
		{
			r_app_securedatadirectory (cached_path);

			if (retired_path)
			{
				// the configuration may have come from the folder moved aside
				r_config_initialize ();

				r_log (LOG_LEVEL_WARNING, NULL, L"r_app_preparedatadirectory", 0, retired_path->buffer);

				r_obj_dereference (retired_path);
			}
		}
		else
		{
			rejected_path = cached_path;

			cached_path = NULL;
			s_is_datadirectoryrejected = TRUE;

			r_config_initialize ();

			r_log (LOG_LEVEL_ERROR, NULL, L"r_app_preparedatadirectory", status, rejected_path->buffer);

			if (retired_path)
			{
				r_log (LOG_LEVEL_WARNING, NULL, L"r_app_preparedatadirectory", 0, retired_path->buffer);

				r_obj_movereference ((PVOID_PTR)&rejected_path, r_format_string (L"%s\r\n%s", rejected_path->buffer, retired_path->buffer));

				r_obj_dereference (retired_path);
			}

			// kept for r_app_getrejecteddatadirectory: without the folder the configuration is
			// empty, so the log line above is usually not written
			s_rejected_datadirectory_status = status;
			s_rejected_datadirectory = rejected_path;
		}
	}

	if (s_found_datadirectory)
		return NULL;

	if (cached_path && !r_fs_exists (&cached_path->sr))
		r_fs_createdirectory (&cached_path->sr);

	return cached_path;
}

// returns a new reference; a second line names the folder that could not be moved back
_Ret_maybenull_
PR_STRING r_app_getrejecteddatadirectory (
	_Out_ PNTSTATUS out_status
)
{
	*out_status = s_rejected_datadirectory_status;

	if (!s_rejected_datadirectory)
		return NULL;

	return r_obj_reference (s_rejected_datadirectory);
}

_Ret_maybenull_
PR_STRING r_app_getproxyconfiguration ()
{
	PR_STRING proxy_string;

	proxy_string = r_config_getstring (CFG_PROXY, NULL, NULL);

	if (r_obj_isstringempty (proxy_string))
		SAFE_DELETE_REFERENCE (proxy_string);

	return proxy_string;
}

// read on every call like the proxy, so a changed value counts for the next session; only the
// default agent is cached
PR_STRING r_app_getuseragent ()
{
	static R_INITONCE init_once = PR_INITONCE_INIT;
	static PR_STRING default_agent = NULL;
	PR_STRING agent_string;

	agent_string = r_config_getstring (CFG_USER_AGENT, NULL, NULL);

	if (!r_obj_isstringempty (agent_string))
		return agent_string;

	SAFE_DELETE_REFERENCE (agent_string);

	if (r_initonce_begin (&init_once))
	{
		// the short name: a product token of a user agent has no spaces
		default_agent = r_obj_concatstrings (
			6,
			r_app_getnameshort (),
			L"/",
			r_app_getversion (),
			L" (+",
			r_app_getwebsite_url (),
			L")"
		);

		r_initonce_end (&init_once);
	}

	return r_obj_reference (default_agent);
}

VOID r_window_restoreposition (
	_In_ HWND hwnd,
	_In_ LPCWSTR window_name
)
{
	R_RECTANGLE rectangle_new = {0};
	R_RECTANGLE rectangle_current;
	LONG_PTR style;
	LONG dpi_value;

	if (!r_wnd_getposition (hwnd, &rectangle_current))
		return;

	style = r_wnd_getstyle (hwnd, GWL_STYLE);

	r_config_getsize (CFG_POSITION, &rectangle_new.position, &rectangle_current.position, window_name);

	if (style & WS_SIZEBOX)
	{
		dpi_value = r_dc_getwindowdpi (hwnd);

		r_dc_getsizedpivalue (&rectangle_current.size, dpi_value, FALSE);

		r_config_getsize (CFG_SIZE, &rectangle_new.size, &rectangle_current.size, window_name);

		r_dc_getsizedpivalue (&rectangle_new.size, dpi_value, TRUE);
	}
	else
	{
		rectangle_new.size = rectangle_current.size;
	}

	r_wnd_adjustrectangletoworkingarea (&rectangle_new, NULL);

	r_wnd_setposition (hwnd, &rectangle_new.position, (style & WS_SIZEBOX) ? &rectangle_new.size : NULL);

	// the move to another monitor was still held to the minimum height of the one before
	if ((style & WS_SIZEBOX) && r_wnd_getposition (hwnd, &rectangle_new))
	{
		r_wnd_adjustrectangletoworkingarea (&rectangle_new, NULL);

		r_wnd_setposition (hwnd, &rectangle_new.position, &rectangle_new.size);
	}

	if (style & WS_MAXIMIZEBOX)
	{
		// The main window restores its maximized state separately.
		if (r_str_compare (window_name, CFG_SECTION_WINDOW, TRUE) != 0)
		{
			if (r_config_getboolean (CFG_MAXIMIZED, FALSE, window_name))
				ShowWindow (hwnd, SW_SHOWMAXIMIZED);
		}
	}
}

VOID r_window_saveposition (
	_In_ HWND hwnd,
	_In_ LPCWSTR window_name
)
{
	WINDOWPLACEMENT placement = {0};
	MONITORINFO monitor_info = {0};
	R_RECTANGLE rectangle;
	HMONITOR hmonitor;
	LONG_PTR style;
	BOOLEAN is_maximized;

	placement.length = sizeof (placement);

	if (!GetWindowPlacement (hwnd, &placement))
		return;

	style = r_wnd_getstyle (hwnd, GWL_STYLE);

	is_maximized = (placement.showCmd == SW_MAXIMIZE) || (placement.showCmd == SW_SHOWMINIMIZED && (placement.flags & WPF_RESTORETOMAXIMIZED));

	if (style & WS_MAXIMIZEBOX)
		r_config_setboolean (CFG_MAXIMIZED, is_maximized, window_name);

	r_wnd_recttorectangle (&rectangle, &placement.rcNormalPosition);

	hmonitor = MonitorFromRect (&placement.rcNormalPosition, MONITOR_DEFAULTTOPRIMARY);

	monitor_info.cbSize = sizeof (monitor_info);

	// The rectangle is in workspace coordinates. Convert the values back to screen coordinates.
	if (GetMonitorInfoW (hmonitor, &monitor_info))
	{
		rectangle.left += monitor_info.rcWork.left - monitor_info.rcMonitor.left;
		rectangle.top += monitor_info.rcWork.top - monitor_info.rcMonitor.top;
	}

	if (!is_maximized)
		r_config_setsize (CFG_POSITION, &rectangle.position, window_name);
}

VOID r_window_mergesize (
	_Inout_ PR_SIZE saved,
	_In_ PR_SIZE before,
	_In_ PR_SIZE after
)
{
	if (after->cx != before->cx)
		saved->cx = after->cx;

	if (after->cy != before->cy)
		saved->cy = after->cy;
}

static BOOLEAN r_window_getnormalsize (
	_In_ HWND hwnd,
	_Out_ PR_SIZE size
)
{
	WINDOWPLACEMENT placement = {0};

	size->cx = size->cy = 0;

	placement.length = sizeof (placement);

	if (!GetWindowPlacement (hwnd, &placement))
		return FALSE;

	size->cx = r_calc_rectwidth (&placement.rcNormalPosition);
	size->cy = r_calc_rectheight (&placement.rcNormalPosition);

	r_dc_getsizedpivalue (size, r_dc_getwindowdpi (hwnd), FALSE);

	return TRUE;
}

BOOLEAN r_window_savesize (
	_In_ HWND hwnd,
	_In_ UINT msg,
	_In_ LPCWSTR window_name,
	_In_ PR_SIZE default_size
)
{
	// one sizing loop at a time, ui thread only
	static R_SIZE size_before = {0};
	static BOOLEAN is_sized = FALSE;

	R_SIZE size_unsaved;
	R_SIZE size_after;
	R_SIZE size_saved;

	switch (msg)
	{
		case WM_ENTERSIZEMOVE:
		{
			is_sized = FALSE;

			r_window_getnormalsize (hwnd, &size_before);

			break;
		}

		// only for a border the user drags: not for a move, a new dpi or a size set by a program
		case WM_SIZING:
		{
			is_sized = TRUE;
			break;
		}

		case WM_EXITSIZEMOVE:
		{
			if (!is_sized)
				break;

			is_sized = FALSE;

			if (!size_before.cx || !r_window_getnormalsize (hwnd, &size_after))
				break;

			if (size_after.cx == size_before.cx && size_after.cy == size_before.cy)
				break;

			// the side that was not dragged may be cut to a small screen
			size_unsaved.cx = max (size_before.cx, default_size->cx);
			size_unsaved.cy = max (size_before.cy, default_size->cy);

			r_config_getsize (CFG_SIZE, &size_saved, &size_unsaved, window_name);

			r_window_mergesize (&size_saved, &size_before, &size_after);

			r_config_setsize (CFG_SIZE, &size_saved, window_name);

			return TRUE;
		}
	}

	return FALSE;
}
