// rinet.c
// project sdk library
//
// Copyright (c) 2012-2025 Henry++

#include "routine.h"

#define R_DOWNLOAD_TIMEOUT_MSEC (10 * 60 * 1000)

_Ret_maybenull_
HINTERNET r_inet_createsession (
	_In_opt_ PR_STRING useragent,
	_In_opt_ PR_STRING proxy
)
{
	PR_STRING proxy_name;
	HINTERNET hsession = NULL;
	ULONG protocols;

	if (!r_obj_isstringempty (proxy))
	{
		proxy_name = r_inet_getproxyname (&proxy->sr);

		if (proxy_name)
		{
			hsession = WinHttpOpen (r_obj_getstring (useragent), WINHTTP_ACCESS_TYPE_NAMED_PROXY, proxy_name->buffer, WINHTTP_NO_PROXY_BYPASS, 0);

			r_obj_dereference (proxy_name);
		}
	}
	else
	{
		// the proxy settings of Windows, with their bypass list, a proxy per protocol and PAC
		hsession = WinHttpOpen (
			r_obj_getstring (useragent),
			WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
			WINHTTP_NO_PROXY_NAME,
			WINHTTP_NO_PROXY_BYPASS,
			0
		);
	}

	if (!hsession)
		return NULL;

	protocols = WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_2 | WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_3;

	WinHttpSetOption (hsession, WINHTTP_OPTION_DECOMPRESSION, &(ULONG){WINHTTP_DECOMPRESSION_FLAG_GZIP | WINHTTP_DECOMPRESSION_FLAG_DEFLATE}, sizeof (ULONG));

	WinHttpSetOption (hsession, WINHTTP_OPTION_SECURE_PROTOCOLS, &(ULONG){protocols}, sizeof (ULONG));

	WinHttpSetOption (hsession, WINHTTP_OPTION_REDIRECT_POLICY, &(ULONG){WINHTTP_OPTION_REDIRECT_POLICY_DISALLOW_HTTPS_TO_HTTP}, sizeof (ULONG));

	// win10+
	WinHttpSetOption (hsession, WINHTTP_OPTION_ENABLE_HTTP_PROTOCOL, &(ULONG){WINHTTP_PROTOCOL_FLAG_HTTP2}, sizeof (ULONG));

	if (r_sys_isosversiongreaterorequal (WINDOWS_11))
	{
		WinHttpSetOption (hsession, WINHTTP_OPTION_DISABLE_GLOBAL_POOLING, &(ULONG){TRUE}, sizeof (ULONG));

		WinHttpSetOption (hsession, WINHTTP_OPTION_TLS_FALSE_START, &(ULONG){TRUE}, sizeof (ULONG));
	}

	return hsession;
}

_Success_ (return == ERROR_SUCCESS)
ULONG r_inet_openurl (
	_In_ HINTERNET hsession,
	_In_ PR_STRINGREF url,
	_Out_ LPHINTERNET hconnect_ptr,
	_Out_ LPHINTERNET hrequest_ptr,
	_Out_opt_ PULONG total_length_ptr
)
{
	R_URLPARTS url_parts;
	HINTERNET hrequest = NULL;
	HINTERNET hconnect;
	ULONG flags = WINHTTP_FLAG_REFRESH;
	ULONG attempts = 6;
	BOOL is_valid;
	ULONG status = ERROR_WINHTTP_INTERNAL_ERROR;

	*hconnect_ptr = NULL;
	*hrequest_ptr = NULL;

	if (total_length_ptr)
		*total_length_ptr = 0;

	if (!r_inet_queryurlparts (url, PR_URLPARTS_SCHEME | PR_URLPARTS_HOST | PR_URLPARTS_PORT | PR_URLPARTS_PATH, &url_parts))
		return NtLastError ();

	hconnect = WinHttpConnect (hsession, url_parts.host->buffer, url_parts.port, 0);

	if (!hconnect)
	{
		status = NtLastError ();

		goto CleanupExit;
	}

	if (url_parts.scheme == INTERNET_SCHEME_HTTPS)
		flags |= WINHTTP_FLAG_SECURE;

	hrequest = WinHttpOpenRequest (hconnect, NULL, url_parts.path->buffer, NULL, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, flags);

	if (!hrequest)
	{
		status = NtLastError ();

		goto CleanupExit; // closes hconnect, so it must not be closed here as well
	}

	WinHttpSetOption (hrequest, WINHTTP_OPTION_DISABLE_FEATURE, &(ULONG){WINHTTP_DISABLE_KEEP_ALIVE}, sizeof (ULONG));

	do
	{
		is_valid = WinHttpSendRequest (hrequest, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, WINHTTP_IGNORE_REQUEST_TOTAL_LENGTH, 0);

		if (!is_valid)
		{
			status = NtLastError ();

			if (status == ERROR_WINHTTP_RESEND_REQUEST)
			{
				continue;
			}
			else if (status == ERROR_WINHTTP_CONNECTION_ERROR)
			{
				is_valid = WinHttpSetOption (hsession, WINHTTP_OPTION_SECURE_PROTOCOLS, &(ULONG){WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_2}, sizeof (ULONG));

				if (!is_valid)
					break;
			}
			else
			{
				// ERROR_WINHTTP_SECURE_FAILURE ends here too: a retry with SECURITY_FLAG_IGNORE_UNKNOWN_CA would
				// accept any self-signed certificate, and a man in the middle could serve forged blocklists

				break;
			}
		}
		else
		{
			if (WinHttpReceiveResponse (hrequest, NULL))
			{
				if (r_inet_querystatuscode (hrequest) != HTTP_STATUS_OK)
				{
					status = ERROR_WINHTTP_INVALID_SERVER_RESPONSE;

					break;
				}

				*hconnect_ptr = hconnect;
				*hrequest_ptr = hrequest;

				if (total_length_ptr)
					*total_length_ptr = r_inet_querycontentlength (hrequest);

				status = ERROR_SUCCESS;

				goto CleanupExit;
			}
			else
			{
				// without this the status stays uninitialized when the
				// response fails after a successful send.
				status = NtLastError ();
			}
		}
	}
	while (--attempts);

CleanupExit:

	if (status != ERROR_SUCCESS)
	{
		if (hrequest)
			r_inet_close (hrequest);

		if (hconnect)
			r_inet_close (hconnect);
	}

	r_inet_destroyurlparts (&url_parts);

	return status;
}

_Success_ (NT_SUCCESS (return))
NTSTATUS r_inet_readrequest (
	_In_ HINTERNET hrequest,
	_Out_writes_bytes_ (buffer_length) PVOID buffer,
	_In_ ULONG buffer_length,
	_Out_opt_ PULONG readed_ptr,
	_Inout_opt_ PULONG total_readed_ptr
)
{
	ULONG available;
	ULONG readed = 0;

	if (readed_ptr)
		*readed_ptr = 0;

	// WinHttpReadData returns only once the whole length asked for has arrived. A failed call is not the
	// end of the data: the caller tells them apart
	if (!WinHttpQueryDataAvailable (hrequest, &available))
		return NTSTATUS_FROM_WIN32 (GetLastError ());

	if (!available)
		return STATUS_END_OF_FILE;

	if (!WinHttpReadData (hrequest, buffer, min (buffer_length, available), &readed))
		return NTSTATUS_FROM_WIN32 (GetLastError ());

	if (!readed)
		return STATUS_END_OF_FILE;

	if (readed_ptr)
		*readed_ptr = readed;

	if (total_readed_ptr)
		*total_readed_ptr += readed;

	return STATUS_SUCCESS;
}

NTSTATUS r_inet_getdownloadstatus (
	_In_ NTSTATUS read_status,
	_In_ ULONG total_readed,
	_In_ ULONG total_length
)
{
	if (read_status != STATUS_END_OF_FILE)
		return read_status;

	if (total_length && total_readed != total_length)
		return STATUS_PARTIAL_COPY;

	return STATUS_SUCCESS;
}

NTSTATUS r_inet_getdownloadsizestatus (
	_In_ ULONG length
)
{
	if (length > PR_SIZE_DOWNLOAD_MAX)
		return STATUS_FILE_TOO_LARGE;

	return STATUS_SUCCESS;
}

_Success_ (return != 0)
ULONG r_inet_querycontentlength (
	_In_ HINTERNET hrequest
)
{
	ULONG content_length = 0;
	ULONG size;

	size = sizeof (ULONG);

	if (WinHttpQueryHeaders (
		hrequest,
		WINHTTP_QUERY_CONTENT_LENGTH | WINHTTP_QUERY_FLAG_NUMBER,
		WINHTTP_HEADER_NAME_BY_INDEX,
		&content_length,
		&size,
		WINHTTP_NO_HEADER_INDEX))
	{
		return content_length;
	}

	return 0;
}

_Success_ (return != 0)
ULONG r_inet_querystatuscode (
	_In_ HINTERNET hrequest
)
{
	ULONG status = 0;
	ULONG size;

	size = sizeof (ULONG);

	if (WinHttpQueryHeaders (
		hrequest,
		WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
		WINHTTP_HEADER_NAME_BY_INDEX,
		&status,
		&size,
		WINHTTP_NO_HEADER_INDEX))
	{
		return status;
	}

	return 0;
}

VOID r_inet_initializedownload (
	_Out_ PR_DOWNLOAD_INFO download_info,
	_In_opt_ HANDLE hfile,
	_In_opt_ PR_INET_DOWNLOAD_CALLBACK download_callback,
	_In_opt_ PVOID lparam
)
{
	download_info->is_savetofile = (hfile != NULL);

	if (download_info->is_savetofile)
	{
		download_info->hfile = hfile;
	}
	else
	{
		download_info->string = NULL;
	}

	download_info->download_callback = download_callback;
	download_info->lparam = lparam;
}

NTSTATUS r_inet_begindownload (
	_In_ HINTERNET hsession,
	_In_ PR_STRINGREF url,
	_Inout_ PR_DOWNLOAD_INFO download_info
)
{
	R_STRINGBUILDER sb;
	HINTERNET hconnect;
	HINTERNET hrequest;
	PR_BYTE content_bytes;
	PR_STRING string;
	ULONG allocated_length;
	ULONG total_readed = 0;
	ULONG total_length;
	ULONG readed_length;
	ULONG64 start_tick;
	NTSTATUS read_status;
	NTSTATUS status;

	start_tick = GetTickCount64 ();

	status = r_inet_openurl (hsession, url, &hconnect, &hrequest, &total_length);

	if (status != ERROR_SUCCESS)
		return status;

	status = r_inet_getdownloadsizestatus (total_length);

	if (!NT_SUCCESS (status))
	{
		r_inet_close (hrequest);
		r_inet_close (hconnect);

		return status;
	}

	if (!download_info->is_savetofile)
		r_obj_initializestringbuilder (&sb, PR_SIZE_BUFFER);

	allocated_length = PR_SIZE_BUFFER;
	content_bytes = r_obj_createbyte_ex (NULL, allocated_length);

	while ((read_status = r_inet_readrequest (hrequest, content_bytes->buffer, allocated_length, &readed_length, &total_readed)) == STATUS_SUCCESS)
	{
		r_sys_setthreadexecutionstate (ES_SYSTEM_REQUIRED | ES_AWAYMODE_REQUIRED | ES_CONTINUOUS);

		if (GetTickCount64 () - start_tick >= R_DOWNLOAD_TIMEOUT_MSEC)
		{
			status = ERROR_WINHTTP_TIMEOUT;

			break;
		}

		// without a Content-Length only the data read so far shows the size
		status = r_inet_getdownloadsizestatus (total_readed);

		if (!NT_SUCCESS (status))
			break;

		r_obj_setbytelength_ex (content_bytes, readed_length, allocated_length);

		if (download_info->is_savetofile)
		{
			status = r_fs_writefile (download_info->hfile, content_bytes->buffer, readed_length);

			if (!NT_SUCCESS (status))
				break;
		}
		else
		{
			status = r_str_multibyte2unicode (&content_bytes->sr, &string);

			if (NT_SUCCESS (status))
			{
				r_obj_appendstringbuilder2 (&sb, &string->sr);

				r_obj_dereference (string);
			}
			else
			{
				break;
			}
		}

		if (download_info->download_callback)
		{
			if (!download_info->download_callback (total_readed, max (total_readed, total_length), download_info->lparam))
			{
				status = STATUS_CANCELLED;

				break;
			}
		}
	}

	if (status == STATUS_SUCCESS)
		status = r_inet_getdownloadstatus (read_status, total_readed, total_length);

	if (!download_info->is_savetofile)
	{
		if (status == STATUS_SUCCESS)
		{
			download_info->string = r_obj_finalstringbuilder (&sb);
		}
		else
		{
			r_obj_deletestringbuilder (&sb);

			download_info->string = NULL;
		}
	}

	r_sys_setthreadexecutionstate (ES_CONTINUOUS);

	r_obj_dereference (content_bytes);

	r_inet_close (hrequest);
	r_inet_close (hconnect);

	return status;
}

VOID r_inet_destroydownload (
	_Inout_ PR_DOWNLOAD_INFO download_info
)
{
	if (download_info->is_savetofile)
	{
		SAFE_DELETE_HANDLE (download_info->hfile);
	}
	else
	{
		SAFE_DELETE_REFERENCE (download_info->string);
	}
}

// the parts stay escaped: WinHttpOpenRequest takes the path in that form, and a decoded "%2F", "%3F"
// or "%23" would ask for another object. A url without a scheme (a proxy given as "host:port") counts
// as https.
_Success_ (return)
BOOLEAN r_inet_queryurlparts (
	_In_ PR_STRINGREF url,
	_In_ ULONG flags,
	_Out_ PR_URLPARTS url_parts
)
{
	static R_STRINGREF scheme_sr = PR_STRINGREF_INIT (L"://");
	static R_STRINGREF https_sr = PR_STRINGREF_INIT (L"https://");
	static R_STRINGREF slash_sr = PR_STRINGREF_INIT (L"/");

	URL_COMPONENTS url_comp = {0};
	R_STRINGREF path_sr;
	R_STRINGREF extra_sr;
	PR_STRING url_fixed = NULL;
	ULONG_PTR fragment_idx;
	ULONG error = ERROR_SUCCESS;

	RtlZeroMemory (url_parts, sizeof (R_URLPARTS));

	if (r_str_findstring (url, &scheme_sr, FALSE) == SIZE_MAX)
	{
		url_fixed = r_obj_concatstringrefs (2, &https_sr, url);

		url = &url_fixed->sr;
	}

	url_comp.dwStructSize = sizeof (url_comp);

	// a length without a buffer asks for a pointer into the url, so no part has a size limit
	url_comp.dwHostNameLength = ULONG_MAX;
	url_comp.dwUrlPathLength = ULONG_MAX;
	url_comp.dwExtraInfoLength = ULONG_MAX;
	url_comp.dwUserNameLength = ULONG_MAX;
	url_comp.dwPasswordLength = ULONG_MAX;

	if (!WinHttpCrackUrl (url->buffer, (ULONG)r_str_getlength2 (url), 0, &url_comp))
	{
		error = GetLastError ();

		goto CleanupExit;
	}

	// WinHttpCrackUrl also knows ftp, which no request here can serve
	if (url_comp.nScheme != INTERNET_SCHEME_HTTP && url_comp.nScheme != INTERNET_SCHEME_HTTPS)
	{
		error = ERROR_WINHTTP_UNRECOGNIZED_SCHEME;

		goto CleanupExit;
	}

	if (!url_comp.dwHostNameLength)
	{
		error = ERROR_WINHTTP_INVALID_URL;

		goto CleanupExit;
	}

	if (flags & PR_URLPARTS_SCHEME)
		url_parts->scheme = url_comp.nScheme;

	if (flags & PR_URLPARTS_PORT)
		url_parts->port = url_comp.nPort;

	if (flags & PR_URLPARTS_HOST)
		url_parts->host = r_obj_createstring_ex (url_comp.lpszHostName, url_comp.dwHostNameLength * sizeof (WCHAR));

	if (flags & PR_URLPARTS_PATH)
	{
		r_obj_initializestringref_ex (&path_sr, url_comp.lpszUrlPath, url_comp.dwUrlPathLength * sizeof (WCHAR));
		r_obj_initializestringref_ex (&extra_sr, url_comp.lpszExtraInfo, url_comp.dwExtraInfoLength * sizeof (WCHAR));

		fragment_idx = r_str_findchar (&extra_sr, L'#', FALSE);

		if (fragment_idx != SIZE_MAX)
			extra_sr.length = fragment_idx * sizeof (WCHAR);

		if (path_sr.length)
		{
			url_parts->path = r_obj_concatstringrefs (2, &path_sr, &extra_sr);
		}
		else
		{
			url_parts->path = r_obj_concatstringrefs (2, &slash_sr, &extra_sr);
		}
	}

	if (flags & PR_URLPARTS_USER)
		url_parts->user = r_obj_createstring_ex (url_comp.lpszUserName, url_comp.dwUserNameLength * sizeof (WCHAR));

	if (flags & PR_URLPARTS_PASS)
		url_parts->pass = r_obj_createstring_ex (url_comp.lpszPassword, url_comp.dwPasswordLength * sizeof (WCHAR));

CleanupExit:

	if (url_fixed)
		r_obj_dereference (url_fixed);

	if (error != ERROR_SUCCESS)
	{
		r_inet_destroyurlparts (url_parts);

		// r_inet_openurl reports it
		SetLastError (error);

		return FALSE;
	}

	return TRUE;
}

_Ret_maybenull_
PR_STRING r_inet_getproxyname (
	_In_ PR_STRINGREF proxy
)
{
	R_URLPARTS proxy_parts;
	PR_STRING proxy_name;

	if (!r_inet_queryurlparts (proxy, PR_URLPARTS_HOST | PR_URLPARTS_PORT, &proxy_parts))
		return NULL;

	if (r_str_findchar (&proxy_parts.host->sr, L':', FALSE) != SIZE_MAX && proxy_parts.host->buffer[0] != L'[')
	{
		proxy_name = r_format_string (L"[%s]:%" TEXT (PRIu16), proxy_parts.host->buffer, proxy_parts.port);
	}
	else
	{
		proxy_name = r_format_string (L"%s:%" TEXT (PRIu16), proxy_parts.host->buffer, proxy_parts.port);
	}

	r_inet_destroyurlparts (&proxy_parts);

	return proxy_name;
}

VOID r_inet_destroyurlparts (
	_Inout_ PR_URLPARTS url_parts
)
{
	SAFE_DELETE_REFERENCE (url_parts->host);
	SAFE_DELETE_REFERENCE (url_parts->path);
	SAFE_DELETE_REFERENCE (url_parts->user);
	SAFE_DELETE_REFERENCE (url_parts->pass);
}
