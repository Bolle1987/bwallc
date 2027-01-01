// rformat.c
// project sdk library
//
// Copyright (c) 2012-2025 Henry++

#include "routine.h"

PR_STRING r_format_string (
	_In_ _Printf_format_string_ LPCWSTR format,
	...
)
{
	va_list arg_ptr;
	PR_STRING string;

	va_start (arg_ptr, format);
	string = r_format_string_v (format, arg_ptr);
	va_end (arg_ptr);

	return string;
}

PR_STRING r_format_string_v (
	_In_ _Printf_format_string_ LPCWSTR format,
	_In_ va_list arg_ptr
)
{
	PR_STRING string;
	LONG length;

	length = _vscwprintf_l (format, NULL, arg_ptr);

	if (length == 0 || length == -1)
		return r_obj_referenceemptystring ();

	string = r_obj_createstring_ex (NULL, length * sizeof (WCHAR));

#pragma warning(push)
#pragma warning(disable: _UCRT_DISABLED_WARNINGS)
	_vsnwprintf_l (string->buffer, length, format, NULL, arg_ptr);
#pragma warning(pop)

	return string;
}

_Success_ (SUCCEEDED (return))
HRESULT r_format_bytesize64 (
	_Out_writes_ (buffer_length) LPWSTR buffer,
	_In_ UINT buffer_length,
	_In_ ULONG64 bytes
)
{
	HRESULT status;

	status = StrFormatByteSizeEx (bytes, SFBS_FLAGS_ROUND_TO_NEAREST_DISPLAYED_DIGIT, buffer, buffer_length);

	if (FAILED (status))
		*buffer = UNICODE_NULL;

	return status;
}

static BOOLEAN r_format_isrtllocale ()
{
	DWORD reading_layout = 0;

	if (!GetLocaleInfoEx (LOCALE_NAME_USER_DEFAULT, LOCALE_IREADINGLAYOUT | LOCALE_RETURN_NUMBER, (LPWSTR)&reading_layout, sizeof (reading_layout) / sizeof (WCHAR)))
		return FALSE;

	return reading_layout == 1;
}

_Ret_maybenull_
PR_STRING r_format_filetime (
	_In_ PFILETIME file_time,
	_In_ ULONG flags
)
{
	PR_STRING string;
	ULONG buffer_length = 128;
	ULONG return_length;

	// without FDTF_NOAUTOREADINGORDER the shell puts invisible direction marks (U+200E/U+200F)
	// around the parts of the date and time. A left-to-right user locale does not need them, and
	// they would end up in copied rows, search urls and the file log; a right-to-left one keeps them.
	if (!(flags & (FDTF_LTRDATE | FDTF_RTLDATE | FDTF_NOAUTOREADINGORDER)) && !r_format_isrtllocale ())
		flags |= FDTF_NOAUTOREADINGORDER;

	string = r_obj_createstring_ex (NULL, buffer_length * sizeof (WCHAR));

	return_length = SHFormatDateTimeW (file_time, &flags, string->buffer, buffer_length);

	if (return_length)
	{
		r_str_setlength (&string->sr, return_length * sizeof (WCHAR));

		r_str_trimstring2 (&string->sr, L" ", 0);

		return string;
	}

	r_obj_dereference (string);

	return NULL;
}

_Ret_maybenull_
PR_STRING r_format_unixtime (
	_In_ LONG64 unixtime,
	_In_opt_ ULONG flags
)
{
	FILETIME file_time;
	PR_STRING string;

	r_unixtime_to_filetime (unixtime, &file_time);

	if (!flags)
		flags = FDTF_DEFAULT;

	string = r_format_filetime (&file_time, flags);

	return string;
}
