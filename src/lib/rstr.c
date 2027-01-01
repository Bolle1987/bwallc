// rstr.c
// project sdk library
//
// Copyright (c) 2012-2025 Henry++

#include "routine.h"

VOID r_str_append (
	_Inout_updates_z_ (buffer_length) LPWSTR buffer,
	_In_ _In_range_ (1, PR_SIZE_MAX_STRING_LENGTH) ULONG_PTR buffer_length,
	_In_ LPCWSTR string
)
{
	ULONG_PTR dest_length;

	if (buffer_length <= PR_SIZE_MAX_STRING_LENGTH)
	{
		dest_length = r_str_getlength_ex (buffer, buffer_length);

		r_str_copy (buffer + dest_length, buffer_length - dest_length, string);
	}
}

VOID r_str_appendformat (
	_Inout_updates_z_ (buffer_length) LPWSTR buffer,
	_In_ _In_range_ (1, PR_SIZE_MAX_STRING_LENGTH) ULONG_PTR buffer_length,
	_In_ _Printf_format_string_ LPCWSTR format,
	...
)
{
	va_list arg_ptr;
	ULONG_PTR dest_length;

	if (buffer_length > PR_SIZE_MAX_STRING_LENGTH)
		return;

	dest_length = r_str_getlength_ex (buffer, buffer_length);

	va_start (arg_ptr, format);
	r_str_printf_v (buffer + dest_length, buffer_length - dest_length, format, arg_ptr);
	va_end (arg_ptr);
}

// Modified Windows/UTF-16 adaptation of Martin Pool's strnatcmp:
// r_str_compareleft, r_str_compareright and r_str_compare.
// Uses local character helpers; the original notice follows unchanged.
/* -*- mode: c; c-file-style: "k&r" -*-

  strnatcmp.c -- Perform 'natural order' comparisons of strings in C.
  Copyright (C) 2000, 2004 by Martin Pool <mbp sourcefrog net>

  This software is provided 'as-is', without any express or implied
  warranty.  In no event will the authors be held liable for any damages
  arising from the use of this software.

  Permission is granted to anyone to use this software for any purpose,
  including commercial applications, and to alter it and redistribute it
  freely, subject to the following restrictions:

  1. The origin of this software must not be misrepresented; you must not
     claim that you wrote the original software. If you use this software
     in a product, an acknowledgment in the product documentation would be
     appreciated but is not required.
  2. Altered source versions must be plainly marked as such, and must not be
     misrepresented as being the original software.
  3. This notice may not be removed or altered from any source distribution.
*/

FORCEINLINE LONG r_str_compareleft (
	_In_ PCWSTR A,
	_In_ PCWSTR B
)
{
	for (; ; A++, B++)
	{
		if (!r_str_isdigit (*A) && !r_str_isdigit (*B))
		{
			return 0;
		}
		else if (!r_str_isdigit (*A))
		{
			return -1;
		}
		else if (!r_str_isdigit (*B))
		{
			return 1;
		}
		else if (*A < *B)
		{
			return -1;
		}
		else if (*A > *B)
		{
			return 1;
		}
	}

	return 0;
}

FORCEINLINE LONG r_str_compareright (
	_In_ PCWSTR A,
	_In_ PCWSTR B
)
{
	LONG bias = 0;

	for (; ; A++, B++)
	{
		if (!r_str_isdigit (*A) && !r_str_isdigit (*B))
		{
			return bias;
		}
		else if (!r_str_isdigit (*A))
		{
			return -1;
		}
		else if (!r_str_isdigit (*B))
		{
			return 1;
		}
		else if (*A < *B)
		{
			if (bias == 0)
				bias = -1;
		}
		else if (*A > *B)
		{
			if (bias == 0)
				bias = 1;
		}
		else if (!*A && !*B)
		{
			return bias;
		}
	}

	return 0;
}

LONG r_str_compare (
	_In_ LPCWSTR string1,
	_In_ LPCWSTR string2,
	_In_ BOOLEAN is_ignorecase
)
{
	WCHAR ca;
	WCHAR cb;
	ULONG_PTR ai = 0;
	ULONG_PTR bi = 0;
	LONG result;

	while (TRUE)
	{
		ca = string1[ai];
		cb = string2[bi];

		while (ca == L' ')
			ca = string1[++ai];

		while (cb == L' ')
			cb = string2[++bi];

		if (r_str_isdigit (ca) && r_str_isdigit (cb))
		{
			if (ca == L'0' || cb == L'0')
			{
				result = r_str_compareleft (string1 + ai, string2 + bi);

				if (result != 0)
					return result;
			}
			else
			{
				result = r_str_compareright (string1 + ai, string2 + bi);

				if (result != 0)
					return result;
			}
		}

		if (!ca && !cb)
		{
			return 0;
		}

		if (is_ignorecase)
		{
			ca = r_str_upper (ca);
			cb = r_str_upper (cb);
		}

		if (ca < cb)
		{
			return -1;
		}
		else if (ca > cb)
		{
			return 1;
		}

		ai += 1;
		bi += 1;
	}
}

VOID r_str_copy (
	_Out_writes_z_ (buffer_length) LPWSTR buffer,
	_In_ _In_range_ (1, PR_SIZE_MAX_STRING_LENGTH) ULONG_PTR buffer_length,
	_In_ LPCWSTR string
)
{
	if (!buffer_length || buffer_length > PR_SIZE_MAX_STRING_LENGTH)
		return;

	while (buffer_length && (*string != UNICODE_NULL))
	{
		*buffer++ = *string++;
		buffer_length -= 1;
	}

	if (!buffer_length)
		buffer -= 1;

	*buffer = UNICODE_NULL;
}

VOID r_str_copystring (
	_Out_writes_z_ (buffer_length) LPWSTR buffer,
	_In_ _In_range_ (1, PR_SIZE_MAX_STRING_LENGTH) ULONG_PTR buffer_length,
	_In_ PR_STRINGREF string
)
{
	ULONG_PTR length;

	length = r_str_getlength2 (string) + 1;

	if (length > buffer_length)
		length = buffer_length;

	r_str_copy (buffer, length, string->buffer);
}

_Success_ (NT_SUCCESS (return))
NTSTATUS r_str_environmentexpandstring (
	_In_opt_ PVOID environment,
	_In_ PR_STRINGREF name,
	_Out_ PR_STRING_PTR out_buffer
)
{
	UNICODE_STRING output_string;
	UNICODE_STRING input_string;
	PR_STRING buffer_string;
	ULONG buffer_length;
	NTSTATUS status;

	r_obj_initializeunicodestring2 (&input_string, name);

	buffer_length = 256 * sizeof (WCHAR);
	buffer_string = r_obj_createstring_ex (NULL, buffer_length);

	r_obj_initializeunicodestring_ex (&output_string, buffer_string->buffer, 0, buffer_length);

	status = RtlExpandEnvironmentStrings_U (environment, &input_string, &output_string, &buffer_length);

	if (status == STATUS_BUFFER_TOO_SMALL)
	{
		r_obj_movereference (&buffer_string, r_obj_createstring_ex (NULL, buffer_length));

		r_obj_initializeunicodestring_ex (&output_string, buffer_string->buffer, 0, buffer_length);

		status = RtlExpandEnvironmentStrings_U (environment, &input_string, &output_string, &buffer_length);
	}

	if (NT_SUCCESS (status))
	{
		r_str_setlength (&buffer_string->sr, output_string.Length); // terminate

		*out_buffer = buffer_string;
	}
	else
	{
		*out_buffer = NULL;

		r_obj_dereference (buffer_string);
	}

	return status;
}

PR_STRING r_str_environmentunexpandstring (
	_In_ PR_STRINGREF path
)
{
	PR_STRINGREF sr;
	PR_STRING string = NULL;
	PR_STRING buffer;
	ULONG length = 512;

	if (r_str_isnullterminated (path))
	{
		sr = path;
	}
	else
	{
		string = r_obj_createstring2 (path);

		sr = &string->sr;
	}

	buffer = r_obj_createstring_ex (NULL, length * sizeof (WCHAR));

	if (PathUnExpandEnvStringsW (sr->buffer, buffer->buffer, length))
	{
		r_str_trimtonullterminator (&buffer->sr);
	}
	else
	{
		r_obj_movereference (&buffer, r_obj_createstring2 (path));
	}

	if (string)
		r_obj_dereference (string);

	return buffer;
}

_Success_ (return != SIZE_MAX)
ULONG_PTR r_str_findchar (
	_In_ PR_STRINGREF string,
	_In_ WCHAR character,
	_In_ BOOLEAN is_ignorecase
)
{
	LPWSTR buffer;
	ULONG_PTR length;
	WCHAR chr;

	if (!string->length)
		return SIZE_MAX;

	buffer = string->buffer;
	length = r_str_getlength2 (string);

	if (is_ignorecase)
		character = r_str_upper (character);

	do
	{
		if (is_ignorecase)
		{
			chr = r_str_upper (*buffer);
		}
		else
		{
			chr = *buffer;
		}

		if (chr == character)
			return r_str_getlength2 (string) - length;

		buffer += 1;
	}
	while (--length);

	return SIZE_MAX;
}

_Success_ (return != SIZE_MAX)
ULONG_PTR r_str_findlastchar (
	_In_ PR_STRINGREF string,
	_In_ WCHAR character,
	_In_ BOOLEAN is_ignorecase
)
{
	LPWSTR buffer;
	ULONG_PTR length;
	WCHAR chr;

	if (!string->length)
		return SIZE_MAX;

	buffer = PTR_ADD_OFFSET (string->buffer, string->length);
	length = r_str_getlength2 (string);

	if (is_ignorecase)
		character = r_str_upper (character);

	buffer -= 1;

	do
	{
		if (is_ignorecase)
		{
			chr = r_str_upper (*buffer);
		}
		else
		{
			chr = *buffer;
		}

		if (chr == character)
			return length - 1;

		buffer -= 1;
	}
	while (--length);

	return SIZE_MAX;
}

_Success_ (return != SIZE_MAX)
ULONG_PTR r_str_findstring (
	_In_ PR_STRINGREF string,
	_In_ PR_STRINGREF sub_string,
	_In_ BOOLEAN is_ignorecase
)
{
	R_STRINGREF sr1;
	R_STRINGREF sr2;
	ULONG_PTR length1;
	ULONG_PTR length2;
	WCHAR chr1;
	WCHAR chr2;

	length1 = r_str_getlength2 (string);
	length2 = r_str_getlength2 (sub_string);

	if (length2 > length1)
		return SIZE_MAX;

	if (length2 == 0)
		return 0;

	r_obj_initializestringref_ex (&sr1, string->buffer, sub_string->length - sizeof (WCHAR));
	r_obj_initializestringref_ex (&sr2, sub_string->buffer, sub_string->length - sizeof (WCHAR));

	if (is_ignorecase)
	{
		chr2 = r_str_upper (*sr2.buffer++);
	}
	else
	{
		chr2 = *sr2.buffer++;
	}

	for (ULONG_PTR i = length1 - length2 + 1; i != 0; i--)
	{
		if (is_ignorecase)
		{
			chr1 = r_str_upper (*sr1.buffer++);
		}
		else
		{
			chr1 = *sr1.buffer++;
		}

		if (chr2 == chr1)
		{
			if (r_str_isequal (&sr1, &sr2, is_ignorecase))
				return (ULONG_PTR)(sr1.buffer - string->buffer - 1);
		}
	}

	return SIZE_MAX;
}

_Success_ (NT_SUCCESS (return))
NTSTATUS r_str_fromguid (
	_In_ LPCGUID guid,
	_In_ BOOLEAN is_uppercase,
	_Out_ PR_STRING_PTR out_buffer
)
{
	UNICODE_STRING us;
	PR_STRING string;
	NTSTATUS status;

	status = RtlStringFromGUID (guid, &us);

	if (NT_SUCCESS (status))
	{
		string = r_obj_createstring3 (&us);

		if (is_uppercase)
			r_str_toupper (&string->sr);

		*out_buffer = string;

		RtlFreeUnicodeString (&us);
	}
	else
	{
		*out_buffer = NULL;
	}

	return status;
}

PR_STRING r_str_fromhex (
	_In_reads_bytes_ (length) PUCHAR buffer,
	_In_ ULONG_PTR length,
	_In_ BOOLEAN is_uppercase
)
{
	static CHAR integer_char_table[] =
		"0123456789" // 0 - 9
		"abcdefghijklmnopqrstuvwxyz" // 10 - 35
		" !\"#$%&'()*+,-./" // 36 - 51
		":;<=>?@" // 52 - 58
		"[\\]^_`" // 59 - 64
		"{|}~"; // 65 - 68

	static CHAR integer_char_upper_table[] =
		"0123456789" // 0 - 9
		"ABCDEFGHIJKLMNOPQRSTUVWXYZ" // 10 - 35
		" !\"#$%&'()*+,-./" // 36 - 51
		":;<=>?@" // 52 - 58
		"[\\]^_`" // 59 - 64
		"{|}~"; // 65 - 68

	C_ASSERT (RTL_NUMBER_OF (integer_char_table) == RTL_NUMBER_OF (integer_char_upper_table));

	PR_STRING string;
	PCHAR table;

	table = is_uppercase ? integer_char_upper_table : integer_char_table;

	string = r_obj_createstring_ex (NULL, length * sizeof (WCHAR) * 2);

	for (ULONG_PTR i = 0; i < length; i++)
	{
		string->buffer[i * sizeof (WCHAR)] = table[buffer[i] >> 4];
		string->buffer[i * sizeof (WCHAR) + 1] = table[buffer[i] & 0xF];
	}

	return string;
}

_Success_ (NT_SUCCESS (return))
NTSTATUS r_str_fromsid (
	_In_ PSID sid,
	_Out_ PR_STRING_PTR out_buffer
)
{
	UNICODE_STRING us;
	PR_STRING string;
	NTSTATUS status;

	string = r_obj_createstring_ex (NULL, SECURITY_MAX_SID_STRING_CHARACTERS * sizeof (WCHAR));

	r_obj_initializeunicodestring2 (&us, &string->sr);

	status = RtlConvertSidToUnicodeString (&us, sid, FALSE);

	if (NT_SUCCESS (status))
	{
		*out_buffer = string;

		r_str_setlength (&string->sr, us.Length); // terminate
	}
	else
	{
		*out_buffer = NULL;

		r_obj_dereference (string);
	}

	return status;
}

ULONG r_str_gethash (
	_In_ LPCWSTR string,
	_In_ BOOLEAN is_ignorecase
)
{
	R_STRINGREF sr;

	r_obj_initializestringref (&sr, string);

	return r_str_gethash2 (&sr, is_ignorecase);
}

ULONG r_str_gethash2 (
	_In_ PR_STRINGREF string,
	_In_ BOOLEAN is_ignorecase
)
{
	return r_str_x65599 (string, is_ignorecase);
}

ULONG_PTR r_str_getbytelength (
	_In_ LPCSTR string
)
{
	return r_str_getbytelength_ex (string, PR_SIZE_MAX_STRING_LENGTH);
}

ULONG_PTR r_str_getbytelength_ex (
	_In_reads_or_z_ (max_length) LPCSTR string,
	_In_ _In_range_ (<= , PR_SIZE_MAX_STRING_LENGTH) ULONG_PTR max_length
)
{
	ULONG_PTR original_length;

	original_length = max_length;

	while (max_length && (*string != ANSI_NULL))
	{
		string += 1;

		max_length -= 1;
	}

	if (original_length == 0)
		return 0;

	return original_length - max_length;
}

ULONG_PTR r_str_getlength_ex (
	_In_reads_or_z_ (max_length) LPCWSTR string,
	_In_ _In_range_ (<= , PR_SIZE_MAX_STRING_LENGTH) ULONG_PTR max_length
)
{
	LPCWSTR p;
	ULONG_PTR i;
	ULONG unaligned;
	ULONG index;
	ULONG mask;
	R_INT128 b;
	R_INT128 z;

	if (!max_length)
		return 0;

	// SSE2
	if (USER_SHARED_DATA->ProcessorFeatures[PF_XMMI64_INSTRUCTIONS_AVAILABLE])
	{
		p = (LPCWSTR)((ULONG_PTR)string & ~0xE); // string should be 2 byte aligned
		unaligned = PtrToUlong (string) & 0xF;

		z = r_intrinsics_setzeroint128 ();

		if (unaligned != 0)
		{
			b = r_intrinsics_loadint128 ((PLONG)p);
			b = r_intrinsics_compareint128by16 (b, z);
			mask = r_intrinsics_movemaskint128by8 (b) >> unaligned;

			if (_BitScanForward (&index, mask))
				return min ((ULONG_PTR)index / sizeof (WCHAR), max_length);

			p += 16 / sizeof (WCHAR);
		}

		while (TRUE)
		{
			// the buffer is only guaranteed to be readable up to max_length,
			// so never start another block beyond it.
			if ((ULONG_PTR)(p - string) >= max_length)
				return max_length;

			b = r_intrinsics_loadint128u ((PLONG)p);
			b = r_intrinsics_compareint128by16 (b, z);
			mask = r_intrinsics_movemaskint128by8 (b);

			if (_BitScanForward (&index, mask))
				return min ((ULONG_PTR)(p - string) + index / sizeof (WCHAR), max_length);

			p += 16 / sizeof (WCHAR);
		}
	}
	else
	{
		for (i = 0; i < max_length; i++)
		{
			if (string[i] == UNICODE_NULL)
				break;
		}

		return i;
	}
}

// Ignoring case, two characters are equal when their upper case forms are, the rule NTFS uses
// for file names. The other case-insensitive helpers and the hash fold the same way.
BOOLEAN r_str_isequal (
	_In_ PR_STRINGREF string1,
	_In_ PR_STRINGREF string2,
	_In_ BOOLEAN is_ignorecase
)
{
	LPWSTR buffer1;
	LPWSTR buffer2;
	ULONG_PTR length1;
	ULONG_PTR length2;
	ULONG_PTR length;
	R_INT128 b1;
	R_INT128 b2;
	WCHAR chr1;
	WCHAR chr2;

	length1 = string1->length;
	length2 = string2->length;

	assert (!(length1 & 0x01));
	assert (!(length2 & 0x01));

	if (length1 != length2)
		return FALSE;

	buffer1 = string1->buffer;
	buffer2 = string2->buffer;

	// SSE2
	if (USER_SHARED_DATA->ProcessorFeatures[PF_XMMI64_INSTRUCTIONS_AVAILABLE])
	{
		length = length1 / 16;

		if (length != 0)
		{
			do
			{
				b1 = r_intrinsics_loadint128u ((PLONG)buffer1);
				b2 = r_intrinsics_loadint128u ((PLONG)buffer2);
				b1 = r_intrinsics_compareint128by32 (b1, b2);

				if (r_intrinsics_movemaskint128by8 (b1) != 0xFFFF)
				{
					if (!is_ignorecase)
					{
						return FALSE;
					}
					else
					{
						length1 = length * 16 + (length1 & 15);
						length1 /= sizeof (WCHAR);

						goto CompareCharacters;
					}
				}

				buffer1 += 16 / sizeof (WCHAR);
				buffer2 += 16 / sizeof (WCHAR);
			}
			while (--length != 0);
		}

		length1 = (length1 & 15) / sizeof (WCHAR);
	}
	else
	{
		length = length1 / sizeof (ULONG_PTR);

		if (length != 0)
		{
			do
			{
				if (*(PULONG_PTR)buffer1 != *(PULONG_PTR)buffer2)
				{
					if (!is_ignorecase)
					{
						return FALSE;
					}
					else
					{
						length1 = length * sizeof (ULONG_PTR) + (length1 & (sizeof (ULONG_PTR) - 1));
						length1 /= sizeof (WCHAR);

						goto CompareCharacters;
					}
				}

				buffer1 += sizeof (ULONG_PTR) / sizeof (WCHAR);
				buffer2 += sizeof (ULONG_PTR) / sizeof (WCHAR);
			}
			while (--length != 0);
		}

		length1 = (length1 & (sizeof (ULONG_PTR) - 1)) / sizeof (WCHAR);
	}

CompareCharacters:
	if (length1 != 0)
	{
		do
		{
			if (is_ignorecase)
			{
				chr1 = r_str_upper (*buffer1);
				chr2 = r_str_upper (*buffer2);
			}
			else
			{
				chr1 = *buffer1;
				chr2 = *buffer2;
			}

			if (chr1 != chr2)
				return FALSE;

			buffer1 += 1;
			buffer2 += 1;
		}
		while (--length1 != 0);
	}

	return TRUE;
}

BOOLEAN r_str_isequal2 (
	_In_ PR_STRINGREF string1,
	_In_ LPWSTR string2,
	_In_ BOOLEAN is_ignorecase
)
{
	R_STRINGREF sr;

	r_obj_initializestringref (&sr, string2);

	return r_str_isequal (string1, &sr, is_ignorecase);
}

BOOLEAN r_str_isnumeric (
	_In_ PR_STRINGREF string
)
{
	ULONG_PTR length;

	if (!string->length)
		return FALSE;

	length = r_str_getlength2 (string);

	for (ULONG_PTR i = 0; i < length; i++)
	{
		if (!r_str_isdigit (string->buffer[i]))
			return FALSE;
	}

	return TRUE;
}

BOOLEAN r_str_isstringformat (
	_In_opt_ LPCWSTR format,
	_In_ ULONG count
)
{
	ULONG found = 0;

	if (!format)
		return FALSE;

	for (LPCWSTR ptr = format; *ptr; ptr++)
	{
		if (*ptr != L'%')
			continue;

		ptr += 1;

		if (*ptr == L'%')
			continue;

		if (*ptr != L's' || ++found > count)
			return FALSE;
	}

	return (found == count);
}

// one letter per argument into buffer, 's' or 'd'; FALSE for any other conversion
static BOOLEAN r_str_getformatkinds (
	_In_ LPCWSTR format,
	_Out_writes_ (length) LPWSTR buffer,
	_In_ ULONG_PTR length
)
{
	ULONG_PTR count = 0;
	ULONG digits;
	WCHAR kind;

	for (LPCWSTR ptr = format; *ptr; ptr++)
	{
		if (*ptr != L'%')
			continue;

		ptr += 1;

		if (*ptr == L'%')
			continue;

		while (*ptr == L'-' || *ptr == L'+' || *ptr == L' ' || *ptr == L'#' || *ptr == L'0')
			ptr += 1;

		// a long width would make the output huge, '*' takes an argument of its own
		for (digits = 0; *ptr >= L'0' && *ptr <= L'9'; digits++)
			ptr += 1;

		if (digits > 2)
			return FALSE;

		if (*ptr == L'.')
		{
			ptr += 1;

			for (digits = 0; *ptr >= L'0' && *ptr <= L'9'; digits++)
				ptr += 1;

			if (digits > 2)
				return FALSE;
		}

		if (*ptr == L'l')
			ptr += 1;

		switch (*ptr)
		{
			case L's':
			{
				kind = L's';
				break;
			}

			case L'd':
			case L'i':
			case L'u':
			case L'x':
			case L'X':
			case L'o':
			{
				kind = L'd';
				break;
			}

			default:
			{
				return FALSE;
			}
		}

		if (count + 1 >= length)
			return FALSE;

		buffer[count++] = kind;
	}

	buffer[count] = UNICODE_NULL;

	return TRUE;
}

BOOLEAN r_str_isformatlike (
	_In_opt_ LPCWSTR format,
	_In_ LPCWSTR reference
)
{
	WCHAR format_kinds[16];
	WCHAR reference_kinds[16];

	if (!format)
		return FALSE;

	if (!r_str_getformatkinds (format, format_kinds, RTL_NUMBER_OF (format_kinds)))
		return FALSE;

	if (!r_str_getformatkinds (reference, reference_kinds, RTL_NUMBER_OF (reference_kinds)))
		return FALSE;

	return (wcscmp (format_kinds, reference_kinds) == 0);
}

BOOLEAN r_str_isstartswith (
	_In_ PR_STRINGREF string,
	_In_ PR_STRINGREF prefix,
	_In_ BOOLEAN is_ignorecase
)
{
	R_STRINGREF sr;

	if (string->length < prefix->length)
		return FALSE;

	r_obj_initializestringref_ex (&sr, string->buffer, prefix->length);

	return r_str_isequal (&sr, prefix, is_ignorecase);
}

BOOLEAN r_str_isendsswith (
	_In_ PR_STRINGREF string,
	_In_ PR_STRINGREF suffix,
	_In_ BOOLEAN is_ignorecase
)
{
	R_STRINGREF sr;

	if (suffix->length > string->length)
		return FALSE;

	r_obj_initializestringref_ex (
		&sr,
		PTR_ADD_OFFSET (string->buffer, string->length - suffix->length),
		suffix->length
	);

	return r_str_isequal (&sr, suffix, is_ignorecase);
}

VOID r_str_printf (
	_Out_writes_z_ (buffer_length) LPWSTR buffer,
	_In_ _In_range_ (1, PR_SIZE_MAX_STRING_LENGTH) ULONG_PTR buffer_length,
	_In_ _Printf_format_string_ LPCWSTR format,
	...
)
{
	va_list arg_ptr;

	if (buffer_length > PR_SIZE_MAX_STRING_LENGTH)
	{
		*buffer = UNICODE_NULL;

		return;
	}

	va_start (arg_ptr, format);
	r_str_printf_v (buffer, buffer_length, format, arg_ptr);
	va_end (arg_ptr);
}

VOID r_str_printf_v (
	_Out_writes_z_ (buffer_length) LPWSTR buffer,
	_In_ _In_range_ (1, PR_SIZE_MAX_STRING_LENGTH) ULONG_PTR buffer_length,
	_In_ _Printf_format_string_ LPCWSTR format,
	_In_ va_list arg_ptr
)
{
	ULONG_PTR max_length;
	ULONG_PTR format_size;

	if (!buffer_length)
		return;

	if (buffer_length > PR_SIZE_MAX_STRING_LENGTH)
	{
		*buffer = UNICODE_NULL;

		return;
	}

	max_length = buffer_length - 1;

#pragma warning(push)
#pragma warning(disable: _UCRT_DISABLED_WARNINGS)
	format_size = _vsnwprintf_l (buffer, max_length, format, NULL, arg_ptr);
#pragma warning(pop)

	if (format_size == -1 || format_size >= max_length)
	{
		buffer += max_length;

		*buffer = UNICODE_NULL;
	}
}

VOID r_str_replacechar (
	_Inout_ PR_STRINGREF string,
	_In_ WCHAR char_from,
	_In_ WCHAR char_to
)
{
	ULONG_PTR length;

	if (!string->length)
		return;

	length = r_str_getlength2 (string);

	for (ULONG_PTR i = 0; i < length; i++)
	{
		if (string->buffer[i] == char_from)
			string->buffer[i] = char_to;
	}
}

BOOLEAN r_str_splitatchar (
	_In_ PR_STRINGREF string,
	_In_ WCHAR separator,
	_Out_ PR_STRINGREF first_part,
	_Out_ PR_STRINGREF second_part
)
{
	R_STRINGREF input;
	ULONG_PTR index;

	index = r_str_findchar (string, separator, FALSE);

	if (index == SIZE_MAX)
	{
		r_obj_initializestringref2 (first_part, string);
		r_obj_initializestringrefempty (second_part);

		return FALSE;
	}

	// get a copy of the input because first_part/second_part may alias string
	r_obj_initializestringref2 (&input, string);

	r_obj_initializestringref_ex (first_part, input.buffer, index * sizeof (WCHAR));

	r_obj_initializestringref_ex (
		second_part,
		PTR_ADD_OFFSET (input.buffer, index * sizeof (WCHAR) + sizeof (UNICODE_NULL)),
		input.length - index * sizeof (WCHAR) - sizeof (UNICODE_NULL)
	);

	return TRUE;
}

BOOLEAN r_str_splitatlastchar (
	_In_ PR_STRINGREF string,
	_In_ WCHAR separator,
	_Out_ PR_STRINGREF first_part,
	_Out_ PR_STRINGREF second_part
)
{
	R_STRINGREF input;
	ULONG_PTR index;

	index = r_str_findlastchar (string, separator, FALSE);

	if (index == SIZE_MAX)
	{
		r_obj_initializestringref2 (first_part, string);
		r_obj_initializestringrefempty (second_part);

		return FALSE;
	}

	// get a copy of the input because first_part/second_part may alias string
	r_obj_initializestringref2 (&input, string);

	r_obj_initializestringref_ex (first_part, input.buffer, index * sizeof (WCHAR));

	r_obj_initializestringref_ex (
		second_part,
		PTR_ADD_OFFSET (input.buffer, index * sizeof (WCHAR) + sizeof (UNICODE_NULL)),
		input.length - index * sizeof (WCHAR) - sizeof (UNICODE_NULL)
	);

	return TRUE;
}

_Ret_maybenull_
PR_BYTE r_str_tosid (
	_In_ PR_STRING sid_string
)
{
	PR_BYTE bytes;
	PSID sid;
	ULONG length;

	if (!ConvertStringSidToSidW (sid_string->buffer, &sid))
		return NULL;

	length = RtlLengthSid (sid);
	bytes = r_obj_createbyte_ex (NULL, length);

	RtlCopyMemory (bytes->buffer, sid, length);

	LocalFree (sid);

	return bytes;
}

BOOLEAN r_str_toboolean (
	_In_ PR_STRINGREF string
)
{
	R_STRINGREF value = PR_STRINGREF_INIT (L"true");

	if (r_str_tolong (string) != 0)
		return TRUE;

	return r_str_isequal (string, &value, TRUE);
}

_Success_ (return != 0)
LONG r_str_tolong (
	_In_ PR_STRINGREF string
)
{
	LONG64 value;
	LONG number;

	if (r_str_tointeger64 (string, 0, NULL, &value))
	{
		if (SUCCEEDED (LongLongToLong (value, &number)))
			return number;
	}

	return 0;
}

_Success_ (return != 0)
LONG64 r_str_tolong64 (
	_In_ PR_STRINGREF string
)
{
	LONG64 value;

	if (r_str_tointeger64 (string, 0, NULL, &value))
		return value;

	return 0;
}

_Success_ (return != 0)
ULONG r_str_toulong (
	_In_ PR_STRINGREF string
)
{
	LONG64 value;
	ULONG number;

	if (r_str_tointeger64 (string, 0, NULL, &value))
	{
		if (SUCCEEDED (LongLongToULong (value, &number)))
			return number;
	}

	return 0;
}

_Success_ (return != 0)
ULONG64 r_str_toulong64 (
	_In_ PR_STRINGREF string
)
{
	LONG64 value;
	ULONG64 number;

	if (r_str_tointeger64 (string, 0, NULL, &value))
	{
		if (SUCCEEDED (LongLongToULongLong (value, &number)))
			return number;
	}

	return 0;
}

_Success_ (return)
BOOLEAN r_str_tointeger64 (
	_In_ PR_STRINGREF string,
	_In_opt_ ULONG base,
	_Out_opt_ PULONG new_base_ptr,
	_Out_ PLONG64 integer_ptr
)
{
	R_STRINGREF sr;
	ULONG64 result;
	ULONG base_used;
	BOOLEAN is_negative = FALSE;
	BOOLEAN is_valid;

	*integer_ptr = 0;

	if (new_base_ptr)
		*new_base_ptr = 0;

	r_obj_initializestringref2 (&sr, string);

	if (sr.length != 0 && (sr.buffer[0] == L'-' || sr.buffer[0] == L'+'))
	{
		if (sr.buffer[0] == L'-')
			is_negative = TRUE;

		r_str_skiplength (&sr, sizeof (WCHAR));
	}

	if (base)
	{
		base_used = base;
	}
	else
	{
		base_used = 10;

		if (sr.length >= 2 * sizeof (WCHAR) && sr.buffer[0] == L'0')
		{
			switch (r_str_lower (sr.buffer[1]))
			{
				case L'x':
				{
					base_used = 16;
					break;
				}

				case L'o':
				{
					base_used = 8;
					break;
				}

				case L'b':
				{
					base_used = 2;
					break;
				}

				case L't':
				{
					base_used = 3;
					break;
				}

				case L'q':
				{
					base_used = 4;
					break;
				}

				case L'w':
				{
					base_used = 12;
					break;
				}

				case L'r':
				{
					base_used = 32;
					break;
				}
			}

			if (base_used != 10)
				r_str_skiplength (&sr, 2 * sizeof (WCHAR));
		}
	}

	is_valid = r_str_touinteger64 (&sr, base_used, &result);

	*integer_ptr = is_negative ? -(LONG64)result : result;

	if (new_base_ptr)
		*new_base_ptr = base_used;

	return is_valid;
}

BOOLEAN r_str_touinteger64 (
	_In_ PR_STRINGREF string,
	_In_ ULONG base,
	_Out_ PULONG64 integer_ptr
)
{
	const ULONG char_to_integer[256] =
	{
		-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, // 0 - 15
		-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, // 16 - 31
		36, 37, 38, 39, 40, 41, 42, 43, 44, 45, 46, 47, 48, 49, 50, 51, // ' ' - '/'
		0, 1, 2, 3, 4, 5, 6, 7, 8, 9, // '0' - '9'
		52, 53, 54, 55, 56, 57, 58, // ':' - '@'
		10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31, 32, 33, 34, 35, // 'A' - 'Z'
		59, 60, 61, 62, 63, 64, // '[' - '`'
		10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31, 32, 33, 34, 35, // 'a' - 'z'
		65, 66, 67, 68, -1, // '{' - 127
		-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, // 128 - 143
		-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, // 144 - 159
		-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, // 160 - 175
		-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, // 176 - 191
		-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, // 192 - 207
		-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, // 208 - 223
		-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, // 224 - 239
		-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1 // 240 - 255
	};

	ULONG64 result = 0;
	ULONG_PTR length;
	WCHAR chr;
	ULONG value;
	BOOLEAN is_valid = TRUE;

	length = r_str_getlength2 (string);

	for (ULONG_PTR i = 0; i < length; i++)
	{
		chr = string->buffer[i];

		// a non-ascii character must not be truncated into the lookup table,
		// otherwise it can be mistaken for a valid digit.
		if (chr > 0xFF)
		{
			is_valid = FALSE;

			continue;
		}

		value = char_to_integer[(UCHAR)chr];

		if (value < base)
		{
			// detect accumulation overflow before it happens: a wrapped multiplication
			// can still yield a larger value, so comparing afterwards misses it
			if (result > (MAXULONG64 - value) / base)
			{
				is_valid = FALSE;
			}
			else
			{
				result = result * base + value;
			}
		}
		else
		{
			is_valid = FALSE;
		}
	}

	*integer_ptr = result;

	return is_valid;
}

VOID r_str_tolower (
	_Inout_ PR_STRINGREF string
)
{
	ULONG_PTR length;

	if (!string->length)
		return;

	length = r_str_getlength2 (string);

	for (ULONG_PTR i = 0; i < length; i++)
	{
		string->buffer[i] = r_str_lower (string->buffer[i]);
	}
}

VOID r_str_toupper (
	_Inout_ PR_STRINGREF string
)
{
	ULONG_PTR length;

	if (!string->length)
		return;

	length = r_str_getlength2 (string);

	for (ULONG_PTR i = 0; i < length; i++)
	{
		string->buffer[i] = r_str_upper (string->buffer[i]);
	}
}

VOID r_str_trimstring (
	_Inout_ PR_STRINGREF string,
	_In_ PR_STRINGREF charset,
	_In_opt_ ULONG flags
)
{
	LPCWSTR buffer;
	WCHAR chr;
	ULONG_PTR trim_count;
	ULONG_PTR length;
	BOOLEAN chr_table_complete = TRUE;
	BOOLEAN chr_table[256] = {0};

	if (r_obj_isstringempty2 (string) || r_obj_isstringempty2 (charset))
		return;

	if (charset->length == sizeof (WCHAR))
	{
		chr = charset->buffer[0];

		if (!(flags & PR_TRIM_END_ONLY))
		{
			trim_count = 0;

			buffer = string->buffer;
			length = r_str_getlength2 (string);

			while (length-- != 0)
			{
				if (*buffer++ != chr)
					break;

				trim_count += 1;
			}

			if (trim_count)
				r_str_skiplength (string, trim_count * sizeof (WCHAR));
		}

		if (!(flags & PR_TRIM_START_ONLY))
		{
			trim_count = 0;

			buffer = PTR_ADD_OFFSET (string->buffer, string->length - sizeof (WCHAR));
			length = r_str_getlength2 (string);

			while (length-- != 0)
			{
				if (*buffer-- != chr)
					break;

				trim_count += 1;
			}

			if (trim_count)
				string->length -= trim_count * sizeof (WCHAR);
		}

		r_str_writenullterminator (string);

		return;
	}

	for (ULONG_PTR i = 0; i < r_str_getlength2 (charset); i++)
	{
		chr = charset->buffer[i];
		chr_table[chr & 0xFF] = TRUE;

		if (chr >= RTL_NUMBER_OF (chr_table))
			chr_table_complete = FALSE;
	}

	if (!(flags & PR_TRIM_END_ONLY))
	{
		trim_count = 0;

		buffer = string->buffer;
		length = r_str_getlength2 (string);

		while (length-- != 0)
		{
			chr = *buffer++;

			if (!chr_table[chr & 0xFF])
				break;

			if (!chr_table_complete)
			{
				for (ULONG_PTR i = 0; i < r_str_getlength2 (charset); i++)
				{
					if (charset->buffer[i] == chr)
						goto CharFound;
				}

				break;
			}

CharFound:

			trim_count += 1;
		}

		if (trim_count)
			r_str_skiplength (string, trim_count * sizeof (WCHAR));
	}

	if (!(flags & PR_TRIM_START_ONLY))
	{
		trim_count = 0;

		buffer = PTR_ADD_OFFSET (string->buffer, string->length - sizeof (WCHAR));
		length = r_str_getlength2 (string);

		while (length-- != 0)
		{
			chr = *buffer--;

			if (!chr_table[chr & 0xFF])
				break;

			if (!chr_table_complete)
			{
				for (ULONG_PTR i = 0; i < r_str_getlength2 (charset); i++)
				{
					if (charset->buffer[i] == chr)
						goto CharFound2;
				}

				break;
			}

CharFound2:
			trim_count += 1;
		}

		if (trim_count)
			string->length -= trim_count * sizeof (WCHAR);
	}

	r_str_writenullterminator (string);
}

_Success_ (NT_SUCCESS (return))
NTSTATUS r_str_multibyte2unicode (
	_In_ PR_BYTEREF string,
	_Out_ PR_STRING_PTR out_buffer
)
{
	PR_STRING out_string;
	ULONG out_length;
	NTSTATUS status;

	status = RtlMultiByteToUnicodeSize (&out_length, string->buffer, (ULONG)string->length);

	if (!NT_SUCCESS (status))
	{
		*out_buffer = NULL;

		return status;
	}

	out_string = r_obj_createstring_ex (NULL, out_length);

	status = RtlMultiByteToUnicodeN (out_string->buffer, (ULONG)out_string->length, NULL, string->buffer, (ULONG)string->length);

	if (NT_SUCCESS (status))
	{
		// RtlMultiByteToUnicodeN doesn't null terminate the string.
		*(LPWSTR)PTR_ADD_OFFSET (out_string->buffer, out_length) = UNICODE_NULL;

		*out_buffer = out_string;
	}
	else
	{
		*out_buffer = NULL;

		r_obj_dereference (out_string);
	}

	return status;
}

_Success_ (NT_SUCCESS (return))
NTSTATUS r_str_utf8toutf16 (
	_In_ PR_BYTEREF string,
	_Out_ PR_STRING_PTR out_buffer
)
{
	PR_STRING out_string;
	ULONG out_length;
	NTSTATUS status;

	status = RtlUTF8ToUnicodeN (NULL, 0, &out_length, string->buffer, (ULONG)string->length);

	if (!NT_SUCCESS (status))
	{
		*out_buffer = NULL;

		return status;
	}

	out_string = r_obj_createstring_ex (NULL, out_length);

	status = RtlUTF8ToUnicodeN (out_string->buffer, (ULONG)out_string->length, NULL, string->buffer, (ULONG)string->length);

	if (NT_SUCCESS (status))
	{
		// RtlUTF8ToUnicodeN doesn't null terminate the string.
		*(LPWSTR)PTR_ADD_OFFSET (out_string->buffer, out_length) = UNICODE_NULL;

		*out_buffer = out_string;
	}
	else
	{
		*out_buffer = NULL;

		r_obj_dereference (out_string);
	}

	return status;
}

_Success_ (NT_SUCCESS (return))
NTSTATUS r_str_utf16toutf8 (
	_In_ PR_STRINGREF string,
	_Out_ PR_BYTE_PTR out_buffer
)
{
	PR_BYTE out_string;
	ULONG out_length;
	NTSTATUS status;

	status = RtlUnicodeToUTF8N (NULL, 0, &out_length, string->buffer, (ULONG)string->length);

	if (!NT_SUCCESS (status))
	{
		*out_buffer = NULL;

		return status;
	}

	out_string = r_obj_createbyte_ex (NULL, out_length);

	// the byte count is not optional here: with NULL, ntdll writes to address 0
	status = RtlUnicodeToUTF8N (out_string->buffer, (ULONG)out_string->length, &out_length, string->buffer, (ULONG)string->length);

	if (NT_SUCCESS (status))
	{
		*out_buffer = out_string;
	}
	else
	{
		*out_buffer = NULL;

		r_obj_dereference (out_string);
	}

	return status;
}

VOID r_str_setlength_ex (
	_Inout_ PR_STRINGREF string,
	_In_ ULONG_PTR new_length,
	_In_ ULONG_PTR allocated_length
)
{
	if (allocated_length < new_length)
		new_length = allocated_length;

	if (new_length & 0x01)
		new_length += 1;

	string->length = new_length;

	r_str_writenullterminator (string);
}

ULONG64 r_str_versiontoulong64 (
	_In_ PR_STRINGREF version
)
{
	R_STRINGREF remaining_part;
	R_STRINGREF first_part;
	ULONG major_number;
	ULONG minor_number;
	ULONG build_number;
	ULONG revision_number;

	r_str_splitatchar (version, L'.', &first_part, &remaining_part);
	major_number = r_str_toulong (&first_part);

	r_str_splitatchar (&remaining_part, L'.', &first_part, &remaining_part);
	minor_number = r_str_toulong (&first_part);

	r_str_splitatchar (&remaining_part, L'.', &first_part, &remaining_part);
	build_number = r_str_toulong (&first_part);

	r_str_splitatchar (&remaining_part, L'.', &first_part, &remaining_part);
	revision_number = r_str_toulong (&first_part);

	return PR_MAKE_VERSION_ULONG64 (major_number, minor_number, build_number, revision_number);
}

LONG r_str_versioncompare (
	_In_ PR_STRINGREF v1,
	_In_ PR_STRINGREF v2
)
{
	ULONG64 value_v1;
	ULONG64 value_v2;

	if (r_str_isnumeric (v1) && r_str_isnumeric (v2))
	{
		value_v1 = r_str_toulong64 (v1);
		value_v2 = r_str_toulong64 (v2);
	}
	else
	{
		value_v1 = r_str_versiontoulong64 (v1);
		value_v2 = r_str_versiontoulong64 (v2);
	}

	if (value_v1 > value_v2)
	{
		return 1;
	}
	else if (value_v1 < value_v2)
	{
		return -1;
	}

	return 0;
}

// Case folding of the case-insensitive hash. Two characters that r_str_isequal (..., TRUE)
// treats as equal (same r_str_upper) must fold to the same value, so every character goes
// through r_str_upper. Below 0x80 it only maps a-z to A-Z, so ASCII skips the call and
// hashes as with a plain a-z to A-Z fold.
FORCEINLINE WCHAR r_str_x65599_fold (
	_In_ WCHAR chr
)
{
	if (chr >= 0x80)
		return r_str_upper (chr);

	if (chr >= L'a' && chr <= L'z')
		chr = chr - L'a' + L'A';

	return chr;
}

ULONG r_str_x65599 (
	_In_ PR_STRINGREF string,
	_In_ BOOLEAN is_ignorecase
)
{
	LPWSTR end_buffer;
	ULONG hash_code = 0;

	if (!string->length)
		return 0;

	end_buffer = string->buffer + r_str_getlength2 (string);

	// This is the fastest implementation (copied from ReactOS) (dmex)
	if (is_ignorecase)
	{
		for (LPWSTR buffer = string->buffer; buffer != end_buffer; buffer++)
		{
			hash_code = ((65599 * (hash_code)) + (ULONG)r_str_x65599_fold (*buffer));
		}
	}
	else
	{
		for (LPWSTR buffer = string->buffer; buffer != end_buffer; buffer++)
		{
			hash_code = ((65599 * (hash_code)) + (ULONG)(*buffer));
		}
	}

	return hash_code;
}
