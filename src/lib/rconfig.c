// rconfig.c
// project sdk library
//
// Copyright (c) 2012-2025 Henry++

#include "rapp.h"

VOID r_config_initialize ()
{
	PR_HASHTABLE config_table;
	PR_STRING path;

	path = r_app_getconfigpath ();
	r_queuedlock_acquireexclusive (&app_global.config.lock);

	if (path)
	{
		r_parseini (path, &config_table, NULL);
	}
	else
	{
		config_table = r_obj_createhashtablepointer (16);
	}

	r_obj_movereference (&app_global.config.table, config_table);
	r_queuedlock_releaseexclusive (&app_global.config.lock);
}

BOOLEAN r_config_getboolean (
	_In_ LPCWSTR key_name,
	_In_opt_ BOOLEAN def_value,
	_In_opt_ LPCWSTR section_name
)
{
	PR_STRING string;
	BOOLEAN result;

	string = r_config_getstring (key_name, def_value ? L"true" : L"false", section_name);

	if (!string)
		return FALSE;

	result = r_str_toboolean (&string->sr);

	r_obj_dereference (string);

	return result;
}

BOOLEAN r_config_invertboolean (
	_In_ LPCWSTR key_name,
	_In_ BOOLEAN def_value,
	_In_opt_ LPCWSTR section_name
)
{
	// The read and the write are two independent config accesses, each taking
	// app_global.config.lock on its own. Without this additional lock two concurrent
	// inversions can read the same old value and one of the two toggles is lost.
	static R_QUEUED_LOCK invert_lock = PR_QUEUED_LOCK_INIT;

	BOOLEAN value;

	r_queuedlock_acquireexclusive (&invert_lock);

	value = !r_config_getboolean (key_name, def_value, section_name);

	r_config_setboolean (key_name, value, section_name);
	value = r_config_getboolean (key_name, def_value, section_name);

	r_queuedlock_releaseexclusive (&invert_lock);

	return value;
}

LONG r_config_getlong (
	_In_ LPCWSTR key_name,
	_In_opt_ LONG def_value,
	_In_opt_ LPCWSTR section_name
)
{
	WCHAR number_string[64];
	PR_STRING string;
	LONG value;

	r_str_fromlong (number_string, RTL_NUMBER_OF (number_string), def_value);

	string = r_config_getstring (key_name, number_string, section_name);

	if (!string)
		return 0;

	value = r_str_tolong (&string->sr);

	r_obj_dereference (string);

	return value;
}

LONG64 r_config_getlong64 (
	_In_ LPCWSTR key_name,
	_In_opt_ LONG64 def_value,
	_In_opt_ LPCWSTR section_name
)
{
	WCHAR number_string[64];
	PR_STRING string;
	LONG64 value;

	r_str_fromlong64 (number_string, RTL_NUMBER_OF (number_string), def_value);

	string = r_config_getstring (key_name, number_string, section_name);

	if (!string)
		return 0;

	value = r_str_tolong64 (&string->sr);

	r_obj_dereference (string);

	return value;
}

ULONG r_config_getulong (
	_In_ LPCWSTR key_name,
	_In_opt_ ULONG def_value,
	_In_opt_ LPCWSTR section_name
)
{
	WCHAR number_string[64];
	PR_STRING string;
	ULONG result;

	r_str_fromulong (number_string, RTL_NUMBER_OF (number_string), def_value);

	string = r_config_getstring (key_name, number_string, section_name);

	if (!string)
		return 0;

	result = r_str_toulong (&string->sr);

	r_obj_dereference (string);

	return result;
}

VOID r_config_getfont (
	_In_ LPCWSTR key_name,
	_Inout_ PLOGFONT logfont,
	_In_ LONG dpi_value,
	_In_opt_ LPCWSTR section_name
)
{
	PR_STRING font_config;
	R_STRINGREF remaining_part;
	R_STRINGREF first_part;
	LONG font_size;

	font_config = r_config_getstring (key_name, NULL, section_name);

	if (font_config)
	{
		r_obj_initializestringref2 (&remaining_part, &font_config->sr);

		if (r_str_splitatchar (&remaining_part, L';', &first_part, &remaining_part))
			r_str_copystring (logfont->lfFaceName, RTL_NUMBER_OF (logfont->lfFaceName), &first_part);

		r_str_splitatchar (&remaining_part, L';', &first_part, &remaining_part);

		font_size = r_str_tolong (&first_part);

		if (font_size)
			logfont->lfHeight = r_dc_fontsizetoheight (font_size, dpi_value);

		r_str_splitatchar (&remaining_part, L';', &first_part, &remaining_part);

		logfont->lfWeight = r_str_tolong (&first_part);

		r_obj_dereference (font_config);
	}

	logfont->lfCharSet = DEFAULT_CHARSET;
	logfont->lfQuality = DEFAULT_QUALITY;
	logfont->lfPitchAndFamily = DEFAULT_PITCH;

	r_dc_getdefaultfont (logfont, dpi_value, FALSE);
}

VOID r_config_getsize (
	_In_ LPCWSTR key_name,
	_Out_ PR_SIZE size,
	_In_opt_ PR_SIZE def_value,
	_In_opt_ LPCWSTR section_name
)
{
	R_STRINGREF remaining_part;
	R_STRINGREF first_part;
	PR_STRING pair_config;

	size->cx = size->cy = 0;

	pair_config = r_config_getstring (key_name, NULL, section_name);

	if (pair_config)
	{
		r_obj_initializestringref2 (&remaining_part, &pair_config->sr);

		r_str_splitatchar (&remaining_part, L',', &first_part, &remaining_part);

		size->cx = r_str_tolong (&first_part);

		r_str_splitatchar (&remaining_part, L',', &first_part, &remaining_part);

		size->cy = r_str_tolong (&first_part);

		r_obj_dereference (pair_config);
	}

	if (def_value)
	{
		if (!size->cx)
			size->cx = def_value->cx;

		if (!size->cy)
			size->cy = def_value->cy;
	}
}

_Ret_maybenull_
PR_STRING r_config_getstringexpand (
	_In_ LPCWSTR key_name,
	_In_opt_ LPCWSTR def_value,
	_In_opt_ LPCWSTR section_name
)
{
	PR_STRING string;
	PR_STRING value;
	NTSTATUS status;

	value = r_config_getstring (key_name, def_value, section_name);

	if (!value)
		return NULL;

	status = r_str_environmentexpandstring (NULL, &value->sr, &string);

	if (!NT_SUCCESS (status))
		string = r_obj_createstring2 (&value->sr);

	r_obj_dereference (value);

	return string;
}

_Ret_maybenull_
PR_STRING r_config_getstring (
	_In_ LPCWSTR key_name,
	_In_opt_ LPCWSTR def_value,
	_In_opt_ LPCWSTR section_name
)
{
	static R_INITONCE init_once = PR_INITONCE_INIT;

	PR_OBJECT_POINTER object_ptr;
	PR_STRING section_string;
	PR_STRING value_string;
	ULONG hash_code;

	if (r_initonce_begin (&init_once))
	{
		if (!app_global.config.table)
			r_config_initialize ();

		r_initonce_end (&init_once);
	}

	if (!app_global.config.table)
		return NULL;

	if (section_name)
	{
		section_string = r_obj_concatstrings (
			5,
			r_app_getnameshort (),
			L"\\",
			section_name,
			L"\\",
			key_name
		);
	}
	else
	{
		section_string = r_obj_concatstrings (
			3,
			r_app_getnameshort (),
			L"\\",
			key_name
		);
	}

	hash_code = r_str_gethash2 (&section_string->sr, TRUE);

	r_obj_dereference (section_string);

	if (!hash_code)
		return NULL;

	// the whole lookup runs under the exclusive lock: object_ptr points into the hashtable
	// entries, which another thread may replace (setter) or free wholesale
	// (r_config_initialize), so the raw pointer must never leave the locked region
	r_queuedlock_acquireexclusive (&app_global.config.lock);

	object_ptr = r_obj_findhashtable (app_global.config.table, hash_code);

	if (!object_ptr)
		object_ptr = r_obj_addhashtablepointer (app_global.config.table, hash_code, NULL);

	if (object_ptr)
	{
		if (!object_ptr->object_body)
		{
			if (!r_str_isempty (def_value))
				r_obj_movereference (&object_ptr->object_body, r_obj_createstring (def_value));
		}

		value_string = r_obj_referencesafe (object_ptr->object_body);
	}
	else
	{
		value_string = NULL;
	}

	r_queuedlock_releaseexclusive (&app_global.config.lock);

	return value_string;
}

VOID r_config_setboolean (
	_In_ LPCWSTR key_name,
	_In_ BOOLEAN value,
	_In_opt_ LPCWSTR section_name
)
{
	r_config_setstring (key_name, value ? L"true" : L"false", section_name);
}

VOID r_config_setlong (
	_In_ LPCWSTR key_name,
	_In_ LONG value,
	_In_opt_ LPCWSTR section_name
)
{
	WCHAR value_text[64];

	r_str_fromlong (value_text, RTL_NUMBER_OF (value_text), value);

	r_config_setstring (key_name, value_text, section_name);
}

VOID r_config_setlong64 (
	_In_ LPCWSTR key_name,
	_In_ LONG64 value,
	_In_opt_ LPCWSTR section_name
)
{
	WCHAR value_text[64];

	r_str_fromlong64 (value_text, RTL_NUMBER_OF (value_text), value);

	r_config_setstring (key_name, value_text, section_name);
}

VOID r_config_setulong (
	_In_ LPCWSTR key_name,
	_In_ ULONG value,
	_In_opt_ LPCWSTR section_name
)
{
	WCHAR value_text[64];

	r_str_fromulong (value_text, RTL_NUMBER_OF (value_text), value);

	r_config_setstring (key_name, value_text, section_name);
}

VOID r_config_setfont (
	_In_ LPCWSTR key_name,
	_In_ PLOGFONT logfont,
	_In_ LONG dpi_value,
	_In_opt_ LPCWSTR section_name
)
{
	WCHAR value_text[128];

	r_str_printf (
		value_text,
		RTL_NUMBER_OF (value_text),
		L"%s;%" TEXT (PR_LONG) L";%" TEXT (PR_LONG),
		logfont->lfFaceName,
		logfont->lfHeight ? r_dc_fontheighttosize (logfont->lfHeight, dpi_value) : 0,
		logfont->lfWeight
	);

	r_config_setstring (key_name, value_text, section_name);
}

VOID r_config_setsize (
	_In_ LPCWSTR key_name,
	_In_ PR_SIZE size,
	_In_opt_ LPCWSTR section_name
)
{
	WCHAR value_text[128];

	r_str_printf (
		value_text,
		RTL_NUMBER_OF (value_text),
		L"%" TEXT (PR_LONG) L",%" TEXT (PR_LONG),
		size->cx,
		size->cy
	);

	r_config_setstring (key_name, value_text, section_name);
}

VOID r_config_setstringexpand (
	_In_ LPCWSTR key_name,
	_In_opt_ LPWSTR value,
	_In_opt_ LPCWSTR section_name
)
{
	R_STRINGREF sr;
	PR_STRING string = NULL;

	if (value)
	{
		r_obj_initializestringref (&sr, value);

		string = r_str_environmentunexpandstring (&sr);
	}

	r_config_setstring (key_name, r_obj_getstring (string), section_name);

	if (string)
		r_obj_dereference (string);
}

// WritePrivateProfileStringW keeps the text in UTF-16 only in a file that starts with the
// UTF-16 BOM. A new file gets the ANSI code page, where every character outside of it becomes
// "?" (the UTF-8 code page of the manifest is ignored before Windows 10 1903). In a file with the
// UTF-8 BOM it does not find the first section behind the BOM and appends a second one of the
// same name, which r_parseini skips like GetPrivateProfileSection.

static NTSTATUS r_config_writebom (
	_In_ PR_STRING path
)
{
	static BYTE utf16_bom[] = {0xFF, 0xFE};

	LARGE_INTEGER file_size;
	HANDLE hfile;
	DWORD written;
	NTSTATUS status = STATUS_SUCCESS;

	hfile = CreateFileW (path->buffer, GENERIC_WRITE, FILE_SHARE_READ, NULL, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);

	if (hfile == INVALID_HANDLE_VALUE)
		return r_sys_doserrortontstatus (GetLastError ());

	// another writer may have been faster
	if (!GetFileSizeEx (hfile, &file_size))
	{
		status = r_sys_doserrortontstatus (GetLastError ());
	}
	else if (!file_size.QuadPart)
	{
		if (!WriteFile (hfile, utf16_bom, sizeof (utf16_bom), &written, NULL))
			status = r_sys_doserrortontstatus (GetLastError ());
	}

	CloseHandle (hfile);

	return status;
}

static NTSTATUS r_config_converttoutf16 (
	_In_ PR_STRING path
)
{
	static BYTE utf16_bom[] = {0xFF, 0xFE};

	LARGE_INTEGER file_size;
	PR_STRING temp_path;
	PR_STRING string;
	HANDLE hfile;
	PBYTE bytes;
	DWORD readed = 0;
	DWORD written;
	NTSTATUS status = STATUS_SUCCESS;
	INT length;

	hfile = CreateFileW (path->buffer, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);

	if (hfile == INVALID_HANDLE_VALUE)
		return r_sys_doserrortontstatus (GetLastError ());

	// the same limit as r_parseini
	if (!GetFileSizeEx (hfile, &file_size) || file_size.QuadPart < 3 || file_size.QuadPart > 0x4000000)
	{
		CloseHandle (hfile);

		return STATUS_FILE_INVALID;
	}

	bytes = r_mem_allocate ((ULONG_PTR)file_size.QuadPart);

	if (!ReadFile (hfile, bytes, (DWORD)file_size.QuadPart, &readed, NULL) || readed != (DWORD)file_size.QuadPart)
	{
		r_mem_free (bytes);
		CloseHandle (hfile);

		return STATUS_FILE_INVALID;
	}

	CloseHandle (hfile);

	length = readed > 3 ? MultiByteToWideChar (CP_UTF8, 0, (LPCCH)(bytes + 3), (INT)(readed - 3), NULL, 0) : 0;

	// text that cannot be converted is left as it is rather than lost
	if (readed > 3 && length <= 0)
	{
		r_mem_free (bytes);

		return STATUS_FILE_INVALID;
	}

	string = r_obj_createstring_ex (NULL, (ULONG_PTR)length * sizeof (WCHAR));

	if (length > 0)
		MultiByteToWideChar (CP_UTF8, 0, (LPCCH)(bytes + 3), (INT)(readed - 3), string->buffer, length);

	r_mem_free (bytes);

	for (ULONG attempt = 0; ; attempt++)
	{
		temp_path = r_format_string (L"%s.%lu.tmp", path->buffer, attempt);
		hfile = CreateFileW (temp_path->buffer, GENERIC_WRITE, 0, NULL, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, NULL);

		if (hfile != INVALID_HANDLE_VALUE || GetLastError () != ERROR_FILE_EXISTS || attempt == 999)
			break;

		r_obj_dereference (temp_path);
	}

	if (hfile == INVALID_HANDLE_VALUE)
	{
		status = r_sys_doserrortontstatus (GetLastError ());
	}
	else
	{
		if (!WriteFile (hfile, utf16_bom, sizeof (utf16_bom), &written, NULL) ||
			(string->length && !WriteFile (hfile, string->buffer, (DWORD)string->length, &written, NULL)) ||
			!FlushFileBuffers (hfile))
		{
			status = r_sys_doserrortontstatus (GetLastError ());
		}

		CloseHandle (hfile);

		if (NT_SUCCESS (status) && !MoveFileExW (temp_path->buffer, path->buffer, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
			status = r_sys_doserrortontstatus (GetLastError ());

		if (!NT_SUCCESS (status))
			DeleteFileW (temp_path->buffer);
	}

	r_obj_dereference (temp_path);
	r_obj_dereference (string);

	return status;
}

_Success_ (NT_SUCCESS (return))
NTSTATUS r_config_preparefile (
	_In_ PR_STRING path
)
{
	BYTE head[3] = {0};
	HANDLE hfile;
	DWORD readed = 0;
	ULONG error;
	BOOL is_read;

	// read only first: a file that needs nothing may be read-only
	hfile = CreateFileW (path->buffer, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);

	if (hfile == INVALID_HANDLE_VALUE)
	{
		error = GetLastError ();

		if (error != ERROR_FILE_NOT_FOUND)
			return r_sys_doserrortontstatus (error);

		return r_config_writebom (path);
	}

	is_read = ReadFile (hfile, head, sizeof (head), &readed, NULL);

	error = GetLastError ();

	CloseHandle (hfile);

	if (!is_read)
		return r_sys_doserrortontstatus (error);

	if (!readed)
		return r_config_writebom (path);

	if (readed == sizeof (head) && head[0] == 0xEF && head[1] == 0xBB && head[2] == 0xBF)
		return r_config_converttoutf16 (path);

	// UTF-16 already, or the ANSI code page, which both sides read the same way
	return STATUS_SUCCESS;
}

static NTSTATUS r_config_write (
	_In_opt_ LPCWSTR section_name,
	_In_ PR_CONFIG_VALUE values,
	_In_ ULONG count,
	_In_ BOOLEAN replace_section,
	_In_ BOOLEAN quiet
)
{
	WCHAR section[128];
	R_STRINGBUILDER sb;
	PR_STRING path, data = NULL;
	PR_OBJECT_POINTER entry;
	NTSTATUS status = STATUS_SUCCESS;

	if (!app_global.config.table)
		r_config_initialize ();

	if (!app_global.config.table)
		return STATUS_NO_MEMORY;

	if (section_name)
		r_str_printf (section, RTL_NUMBER_OF (section), L"%s\\%s", r_app_getnameshort (), section_name);
	else
		r_str_copy (section, RTL_NUMBER_OF (section), r_app_getnameshort ());

	if (replace_section)
	{
		r_obj_initializestringbuilder (&sb, 0x200);

		for (ULONG i = 0; i < count; i++)
		{
			if (values[i].value)
			{
				r_obj_appendstringbuilderformat (&sb, L"%s=%s", values[i].key, values[i].value);
				r_obj_appendstringbuilder_ex (&sb, L"", sizeof (WCHAR));
			}
		}

		data = r_obj_finalstringbuilder (&sb);
	}

	path = r_app_getconfigpath ();

	r_queuedlock_acquireexclusive (&app_global.config.lock);

	if (quiet && app_global.config.is_readonly)
		status = STATUS_MEDIA_WRITE_PROTECTED;
	else if (!app_global.config.is_readonly)
	{
		status = path ? r_config_preparefile (path) : STATUS_OBJECT_PATH_NOT_FOUND;

		if (NT_SUCCESS (status))
		{
			BOOL written = replace_section ?
				WritePrivateProfileSectionW (section, r_obj_isstringempty (data) ? NULL : data->buffer, path->buffer) :
				WritePrivateProfileStringW (section, values->key, values->value, path->buffer);

			if (!written)
			{
				DWORD error = GetLastError ();
				status = error ? r_sys_doserrortontstatus (error) : STATUS_UNSUCCESSFUL;
			}
		}
	}

	for (ULONG i = 0; NT_SUCCESS (status) && i < count; i++)
	{
		PR_STRING name = r_obj_concatstrings (3, section, L"\\", values[i].key);
		ULONG hash = r_str_gethash2 (&name->sr, TRUE);

		r_obj_dereference (name);
		entry = r_obj_findhashtable (app_global.config.table, hash);

		if (!entry)
			entry = r_obj_addhashtablepointer (app_global.config.table, hash, NULL);

		if (!entry)
			status = STATUS_NO_MEMORY;
		else if (values[i].value)
			r_obj_movereference (&entry->object_body, r_obj_createstring (values[i].value));
		else
			r_obj_clearreference (&entry->object_body);
	}

	r_queuedlock_releaseexclusive (&app_global.config.lock);

	if (data)
		r_obj_dereference (data);

	if (!NT_SUCCESS (status) && !quiet)
	{
		r_log (LOG_LEVEL_ERROR, NULL, TEXT (__FUNCTION__), status, r_obj_getstring (path));

		if (app_global.info.config_error)
			app_global.info.config_error (status);
	}

	return status;
}

NTSTATUS r_config_setsection (
	_In_ LPCWSTR section_name,
	_In_ PR_CONFIG_VALUE values,
	_In_ ULONG count
)
{
	return r_config_write (section_name, values, count, TRUE, FALSE);
}

NTSTATUS r_config_setstring (
	_In_ LPCWSTR key_name,
	_In_opt_ LPCWSTR value,
	_In_opt_ LPCWSTR section_name
)
{
	R_CONFIG_VALUE item = {key_name, value};

	return r_config_write (section_name, &item, 1, FALSE, FALSE);
}

NTSTATUS r_config_setlong64quiet (
	_In_ LPCWSTR key_name,
	_In_ LONG64 value,
	_In_opt_ LPCWSTR section_name
)
{
	WCHAR value_text[64];
	R_CONFIG_VALUE item = {key_name, value_text};

	r_str_fromlong64 (value_text, RTL_NUMBER_OF (value_text), value);

	return r_config_write (section_name, &item, 1, FALSE, TRUE);
}

_Success_ (NT_SUCCESS (return))
NTSTATUS r_config_removekeys (
	_In_ PR_STRING path,
	_In_reads_ (count) const LPCWSTR* key_names,
	_In_ ULONG count
)
{
	static WCHAR utf16_bom[] = {0xFEFF};

	R_STRINGREF whitespace = PR_STRINGREF_INIT (L" \t\r");
	R_STRINGREF delimeter = PR_STRINGREF_INIT (L"\\");
	R_STRINGREF section_name = {0};
	R_STRINGREF remaining;
	R_STRINGREF line;
	R_STRINGREF key_string;
	R_STRINGREF value_string;
	R_STRINGBUILDER sb;
	LARGE_INTEGER file_size;
	PR_STRING content;
	PR_STRING string;
	HANDLE hfile;
	ULONG hash_code;
	ULONG error;
	BOOLEAN is_found = FALSE;
	BOOLEAN is_match;
	NTSTATUS status = STATUS_SUCCESS;

	hfile = CreateFileW (path->buffer, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);

	if (hfile == INVALID_HANDLE_VALUE)
	{
		error = GetLastError ();

		return (error == ERROR_FILE_NOT_FOUND) ? STATUS_SUCCESS : r_sys_doserrortontstatus (error);
	}

	if (!GetFileSizeEx (hfile, &file_size))
	{
		status = r_sys_doserrortontstatus (GetLastError ());

		CloseHandle (hfile);

		return status;
	}

	content = r_parseini_readfile (path);

	CloseHandle (hfile);

	// up to three bytes are at most a byte order mark
	if (!content)
		return (file_size.QuadPart <= 3) ? STATUS_SUCCESS : STATUS_FILE_INVALID;

	r_obj_initializestringbuilder (&sb, content->length + sizeof (utf16_bom) + sizeof (UNICODE_NULL));

	r_obj_appendstringbuilder_ex (&sb, utf16_bom, sizeof (utf16_bom));

	r_obj_initializestringref2 (&remaining, &content->sr);

	while (remaining.length)
	{
		r_str_splitatchar (&remaining, L'\n', &line, &remaining);

		r_str_trimstring (&line, &whitespace, 0);

		is_match = FALSE;

		if (line.length >= 3 * sizeof (WCHAR) && line.buffer[0] == L'[' && line.buffer[line.length / sizeof (WCHAR) - 1] == L']')
		{
			r_obj_initializestringref_ex (&section_name, line.buffer + 1, line.length - 2 * sizeof (WCHAR));
		}
		else if (section_name.length && r_str_splitatchar (&line, L'=', &key_string, &value_string))
		{
			// r_str_trimstring would overwrite the separator in the line with a null
			while (key_string.length && (key_string.buffer[key_string.length / sizeof (WCHAR) - 1] == L' ' || key_string.buffer[key_string.length / sizeof (WCHAR) - 1] == L'\t'))
				key_string.length -= sizeof (WCHAR);

			string = r_obj_concatstringrefs (3, &section_name, &delimeter, &key_string);

			// r_config_getstring finds a value by this hash alone, so another name with the same hash counts too
			hash_code = r_str_gethash2 (&string->sr, TRUE);

			r_obj_dereference (string);

			for (ULONG i = 0; i < count && !is_match; i++)
			{
				string = r_obj_concatstrings (3, r_app_getnameshort (), L"\\", key_names[i]);

				is_match = (r_str_gethash2 (&string->sr, TRUE) == hash_code);

				r_obj_dereference (string);
			}
		}

		if (is_match)
		{
			is_found = TRUE;

			continue;
		}

		r_obj_appendstringbuilder2 (&sb, &line);
		r_obj_appendstringbuilder (&sb, L"\r\n");
	}

	string = r_obj_finalstringbuilder (&sb);

	if (is_found)
		status = r_fs_writefileatomic (&path->sr, &path->sr, string->buffer, string->length);

	r_obj_dereference (string);
	r_obj_dereference (content);

	return status;
}

VOID r_config_setreadonly ()
{
	app_global.config.is_readonly = TRUE;
}
