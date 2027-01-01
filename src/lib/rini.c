// rini.c
// project sdk library
//
// Copyright (c) 2012-2025 Henry++

#include "routine.h"

_Ret_maybenull_
PR_STRING r_parseini_readfile (
	_In_ PR_STRING path
)
{
	LARGE_INTEGER file_size;
	PR_STRING string = NULL;
	HANDLE hfile;
	PBYTE bytes;
	PBYTE data;
	DWORD readed = 0;
	ULONG data_length;
	UINT code_page;
	INT length;

	hfile = CreateFileW (path->buffer, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);

	if (hfile == INVALID_HANDLE_VALUE)
		return NULL;

	// the language file is well below this; anything larger is not an ini file of bwall classic
	if (!GetFileSizeEx (hfile, &file_size) || file_size.QuadPart <= 0 || file_size.QuadPart > 0x4000000)
	{
		CloseHandle (hfile);

		return NULL;
	}

	bytes = r_mem_allocate ((ULONG_PTR)file_size.QuadPart);

	if (!ReadFile (hfile, bytes, (DWORD)file_size.QuadPart, &readed, NULL) || readed != (DWORD)file_size.QuadPart)
	{
		r_mem_free (bytes);
		CloseHandle (hfile);

		return NULL;
	}

	CloseHandle (hfile);

	if (readed >= 2 && bytes[0] == 0xFF && bytes[1] == 0xFE)
	{
		string = r_obj_createstring_ex ((LPCWSTR)(bytes + 2), (readed - 2) & ~(ULONG_PTR)1);
	}
	else
	{
		data = bytes;
		data_length = readed;
		code_page = CP_ACP;

		if (readed >= 3 && bytes[0] == 0xEF && bytes[1] == 0xBB && bytes[2] == 0xBF)
		{
			data += 3;
			data_length -= 3;
			code_page = CP_UTF8;
		}

		length = data_length ? MultiByteToWideChar (code_page, 0, (LPCCH)data, (INT)data_length, NULL, 0) : 0;

		if (length > 0)
		{
			string = r_obj_createstring_ex (NULL, (ULONG_PTR)length * sizeof (WCHAR));

			MultiByteToWideChar (code_page, 0, (LPCCH)data, (INT)data_length, string->buffer, length);
		}
	}

	r_mem_free (bytes);

	return string;
}

// parsed here instead of through GetPrivateProfileSection, which returns at most 32767 characters of a
// section. As with that API, the first section and the first key of a name win, blank lines and lines
// starting with ";" or "#" are skipped, and an empty value is stored as NULL.
_Success_ (return)
BOOLEAN r_parseini (
	_In_ PR_STRING path,
	_Out_ PR_HASHTABLE_PTR out_buffer,
	_Inout_opt_ PR_LIST section_list
)
{
	R_STRINGREF whitespace = PR_STRINGREF_INIT (L" \t\r");
	R_STRINGREF delimeter = PR_STRINGREF_INIT (L"\\");
	R_STRINGREF remaining;
	R_STRINGREF line;
	R_STRINGREF section_name = {0};
	R_STRINGREF key_string;
	R_STRINGREF value_string;
	PR_HASHTABLE hashtable;
	PR_HASHTABLE sections_seen;
	PR_STRING content;
	PR_STRING hash_string;
	PR_STRING value;
	ULONG_PTR hash_code;
	BOOLEAN is_section = FALSE;
	BOOLEAN is_listed = FALSE;

	hashtable = r_obj_createhashtablepointer (16);

	*out_buffer = hashtable;

	content = r_parseini_readfile (path);

	if (!content)
		return FALSE;

	// a section name that comes a second time is skipped, like GetPrivateProfileSection does
	sections_seen = r_obj_createhashtablepointer (8);

	r_obj_initializestringref2 (&remaining, &content->sr);

	while (remaining.length)
	{
		r_str_splitatchar (&remaining, L'\n', &line, &remaining);

		r_str_trimstring (&line, &whitespace, 0);

		if (!line.length || line.buffer[0] == L';' || line.buffer[0] == L'#')
			continue;

		if (line.buffer[0] == L'[')
		{
			is_section = FALSE;
			is_listed = FALSE;

			if (line.length < 3 * sizeof (WCHAR) || line.buffer[line.length / sizeof (WCHAR) - 1] != L']')
				continue;

			r_obj_initializestringref_ex (&section_name, line.buffer + 1, line.length - 2 * sizeof (WCHAR));

			hash_code = r_str_gethash2 (&section_name, TRUE);

			if (!hash_code || r_obj_findhashtable (sections_seen, hash_code))
				continue;

			r_obj_addhashtablepointer (sections_seen, hash_code, NULL);

			is_section = TRUE;

			continue;
		}

		if (!is_section)
			continue;

		if (!r_str_splitatchar (&line, L'=', &key_string, &value_string))
			continue;

		r_str_trimstring (&key_string, &whitespace, 0);

		if (!key_string.length)
			continue;

		// the section counts as found only once it has an entry
		if (!is_listed)
		{
			if (section_list)
				r_obj_addlistitem (section_list, r_obj_createstring2 (&section_name), NULL);

			is_listed = TRUE;
		}

		hash_string = r_obj_concatstringrefs (3, &section_name, &delimeter, &key_string);

		hash_code = r_str_gethash2 (&hash_string->sr, TRUE);

		if (hash_code && !r_obj_findhashtable (hashtable, hash_code))
		{
			value = value_string.length ? r_obj_createstring2 (&value_string) : NULL;

			r_obj_addhashtablepointer (hashtable, hash_code, value);
		}

		r_obj_dereference (hash_string);
	}

	r_obj_dereference (sections_seen);
	r_obj_dereference (content);

	return TRUE;
}
