// Copyright (c) 2027 Bolle - https://github.com/Bolle1987

#include "lib/routine.h"
#include "core/updatecheck.h"
#include "app.h"

#define UPDATECHECK_HOST L"raw.githubusercontent.com"
#define UPDATECHECK_ROOT L"/" APP_GITHUB_USER L"/" APP_GITHUB_REPO L"/main/"
#define UPDATECHECK_TIMEOUT_MSEC 10000
#define UPDATECHECK_TOTAL_TIMEOUT_MSEC 60000
#define UPDATECHECK_PARTS 3

static BOOLEAN updatecheck_isversion (
	_In_ LPCWSTR version,
	_Out_writes_ (UPDATECHECK_PARTS) PULONG parts
)
{
	for (ULONG i = 0; i < UPDATECHECK_PARTS; i++)
	{
		ULONG value = 0;

		if (*version < L'0' || *version > L'9')
			return FALSE;

		if (*version == L'0' && version[1] >= L'0' && version[1] <= L'9')
			return FALSE;

		while (*version >= L'0' && *version <= L'9')
		{
			ULONG digit = *version - L'0';

			if (value > (ULONG_MAX - digit) / 10)
				return FALSE;

			value = value * 10 + digit;
			version += 1;
		}

		parts[i] = value;

		if (i + 1 < UPDATECHECK_PARTS && *version++ != L'.')
			return FALSE;
	}

	return !*version;
}

VOID updatecheck_shortversion (
	_In_ LPCWSTR version,
	_Out_writes_z_ (UPDATECHECK_VERSION_LENGTH) LPWSTR buffer
)
{
	SIZE_T length;

	wcsncpy_s (buffer, UPDATECHECK_VERSION_LENGTH, version, _TRUNCATE);

	length = wcslen (buffer);

	if (length > 2 && wcscmp (buffer + length - 2, L".0") == 0 && wcschr (buffer, L'.') != buffer + length - 2)
		buffer[length - 2] = UNICODE_NULL;
}

VOID updatecheck_evaluate (
	_In_reads_bytes_ (length) const BYTE *data,
	_In_ ULONG length,
	_In_ LPCWSTR current_version,
	_Out_ PUPDATECHECK_RESULT result
)
{
	static const CHAR prefix[] = "manifest=bwallc-update;\nbwallc=";
	static const CHAR suffix[] = ";\n";
	ULONG new_parts[UPDATECHECK_PARTS];
	ULONG current_parts[UPDATECHECK_PARTS];
	WCHAR version[UPDATECHECK_VERSION_LENGTH];
	ULONG size;

	RtlZeroMemory (result, sizeof (UPDATECHECK_RESULT));

	result->state = UPDATECHECK_BADRESPONSE;
	result->code = HTTP_STATUS_OK;

	if (length <= sizeof (prefix) + sizeof (suffix) - 2 || length > UPDATECHECK_DATA_LIMIT)
		return;

	size = length - (sizeof (prefix) + sizeof (suffix) - 2);

	if (size >= RTL_NUMBER_OF (version) || memcmp (data, prefix, sizeof (prefix) - 1) ||
		memcmp (data + length - (sizeof (suffix) - 1), suffix, sizeof (suffix) - 1))
		return;

	for (ULONG i = 0; i < size; i++)
	{
		version[i] = data[sizeof (prefix) - 1 + i];

		if (!version[i])
			return;
	}

	version[size] = UNICODE_NULL;

	if (!updatecheck_isversion (version, new_parts) || !updatecheck_isversion (current_version, current_parts))
		return;

	result->state = UPDATECHECK_LATEST;

	for (ULONG i = 0; i < UPDATECHECK_PARTS; i++)
	{
		if (new_parts[i] == current_parts[i])
			continue;

		if (new_parts[i] > current_parts[i])
		{
			result->state = UPDATECHECK_AVAILABLE;

			updatecheck_shortversion (version, result->version);
		}

		return;
	}
}

static NTSTATUS updatecheck_fetch (
	_In_ HINTERNET connection,
	_In_ LPCWSTR path,
	_In_ ULONG flags,
	_Out_writes_bytes_to_ (capacity, *length) PBYTE data,
	_In_ ULONG capacity,
	_Out_ PULONG length,
	_Inout_ PUPDATECHECK_RESULT result
)
{
	HINTERNET request;
	ULONG64 start_tick = GetTickCount64 ();
	ULONG received;
	NTSTATUS status = STATUS_UNSUCCESSFUL;

	*length = 0;
	result->state = UPDATECHECK_NOCONNECTION;

	request = WinHttpOpenRequest (connection, L"GET", path, NULL, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, flags);

	if (!request ||
		!WinHttpSetOption (request, WINHTTP_OPTION_DISABLE_FEATURE, &(ULONG){WINHTTP_DISABLE_REDIRECTS}, sizeof (ULONG)) ||
		!WinHttpSendRequest (request, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) ||
		!WinHttpReceiveResponse (request, NULL))
		goto CleanupExit;

	result->code = r_inet_querystatuscode (request);

	if (result->code != HTTP_STATUS_OK)
	{
		result->state = UPDATECHECK_BADRESPONSE;
		goto CleanupExit;
	}

	while (*length < capacity)
	{
		// WinHttpReadData returns only once the whole length asked for has arrived
		if (!WinHttpQueryDataAvailable (request, &received))
			goto CleanupExit;

		if (received && !WinHttpReadData (request, data + *length, min (capacity - *length, received), &received))
			goto CleanupExit;

		if (!received)
		{
			status = STATUS_SUCCESS;
			goto CleanupExit;
		}

		*length += received;

		if (GetTickCount64 () - start_tick >= UPDATECHECK_TOTAL_TIMEOUT_MSEC)
		{
			SetLastError (ERROR_WINHTTP_TIMEOUT);
			goto CleanupExit;
		}
	}

	result->state = UPDATECHECK_BADRESPONSE;

CleanupExit:

	if (!NT_SUCCESS (status) && result->state == UPDATECHECK_NOCONNECTION)
		result->code = GetLastError ();

	if (request)
		r_inet_close (request);

	return status;
}

VOID updatecheck_query (
	_Inout_ PUPDATECHECK_REQUEST request,
	_Out_ PUPDATECHECK_RESULT result
)
{
	HINTERNET hsession;
	HINTERNET hconnect;
	PR_STRING useragent;
	LPCWSTR host = UPDATECHECK_HOST;
	INTERNET_PORT port = INTERNET_DEFAULT_HTTPS_PORT;
	ULONG flags = WINHTTP_FLAG_REFRESH | WINHTTP_FLAG_SECURE;
	ULONG length, manifest_length;
	BOOLEAN check_key = request->other_issuer;

	request->other_issuer = FALSE;

	RtlZeroMemory (result, sizeof (UPDATECHECK_RESULT));

	result->state = UPDATECHECK_NOCONNECTION;


	useragent = r_app_getuseragent ();

	PR_STRING proxy = r_app_getproxyconfiguration ();

	hsession = r_inet_createsession (useragent, proxy);

	if (proxy)
		r_obj_dereference (proxy);

	r_obj_dereference (useragent);

	if (!hsession)
	{
		result->code = GetLastError ();
		return;
	}

	if (!WinHttpSetTimeouts (hsession, UPDATECHECK_TIMEOUT_MSEC, UPDATECHECK_TIMEOUT_MSEC, UPDATECHECK_TIMEOUT_MSEC, UPDATECHECK_TIMEOUT_MSEC))
	{
		result->code = GetLastError ();
		r_inet_close (hsession);
		return;
	}

	hconnect = WinHttpConnect (hsession, host, port, 0);

	if (!hconnect)
	{
		result->code = GetLastError ();
	}
	else
	{
		if (check_key)
		{
			BYTE key[UPDATECHECK_KEY_LIMIT + 1];

			if (NT_SUCCESS (updatecheck_fetch (hconnect, UPDATECHECK_ROOT L"signing-key.asc", flags, key, sizeof (key), &length, result)))
			{
				result->state = UPDATECHECK_BADRESPONSE;
				updatesignature_checkother (request, key, length, result);
			}
		}
		else if (NT_SUCCESS (updatecheck_fetch (hconnect, UPDATECHECK_ROOT L"VERSION", flags, request->data, sizeof (request->data), &request->length, result)))
		{
			if (NT_SUCCESS (updatesignature_verify (request->data, request->length, &manifest_length, &request->other_issuer)))
				updatecheck_evaluate (request->data, manifest_length, APP_VERSION, result);
			else
				result->state = UPDATECHECK_BADSIGNATURE;
		}

		r_inet_close (hconnect);
	}

	r_inet_close (hsession);
}
