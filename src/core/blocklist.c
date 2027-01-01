// Copyright (c) 2027 Bolle - https://github.com/Bolle1987

#include "lib/routine.h"
#include "core/blocklist.h"
#include "app/messages.h"
#include "core/config_keys.h"
#include "core/events.h"
#include "core/model.h"
#include "core/ruleparse.h"
#include "core/rules_xml.h"
#include "core/rulesfile.h"
#include "core/state.h"
#include "core/zone.h"
#include "wfp/wfp.h"

#define BLOCKLIST_FOLDER_NAME L"blocklist"

// custom urls live next to the presets in [bwallc\blocklist]: "custom_list" holds the codes
// (";"-separated, insertion order), "<code>_name"/"<code>_url" the entry itself and the
// usual "<code>"/"<code>_rulecount"/... keys are shared with the presets
#define BLOCKLIST_CUSTOM_DIVIDER L";"
#define BLOCKLIST_CUSTOM_CODE_PREFIX L"custom_"
#define BLOCKLIST_NAME_CCH_MAX 64
#define BLOCKLIST_URL_CCH_MAX 512
#define BLOCKLIST_FILENAME_CCH_MAX 40 // the part of an own source's file name taken from its name

// how often the schedule is re-evaluated while the app runs; the actual daily/weekly
// decision is made against the persisted timestamps, so a coarse poll is enough
#define BLOCKLIST_SCHEDULE_POLL_MSEC (15 * 60 * 1000)

// Give the adapter and DNS resolver time to initialize. The startup-only mode has no periodic retry.
#define BLOCKLIST_STARTUP_DELAY_MSEC (5 * 1000)

// a failed scheduled attempt (offline, DNS down) is not retried before this has passed,
// otherwise every poll tick would start a new download
#define BLOCKLIST_SCHEDULE_RETRY_SEC (60 * 60)

// another program may hold a cache file open for writing for a moment
#define BLOCKLIST_OPEN_WAITS 3 // for all sources of one load together
#define BLOCKLIST_OPEN_RETRY_MSEC 200
#define BLOCKLIST_PREFIX4_MIN 8
#define BLOCKLIST_RANGE4_MAX (1UL << (32 - BLOCKLIST_PREFIX4_MIN))

typedef struct BLOCKLIST_PRESET
{
	LPCWSTR code;
	LPCWSTR name;
	LPCWSTR url;
	BOOLEAN default_enabled;
} BLOCKLIST_PRESET, *PBLOCKLIST_PRESET;

// generic line-based sources: one IP/CIDR per line, "#"/";" mark the rest of the line as
// a comment (leading full-line comments as well as a trailing "1.2.3.0/24 ; SBL12345"
// style suffix are both handled the same way, see blocklist_extractaddress)
static const BLOCKLIST_PRESET s_blocklist_presets[] = {
	{L"firehol_level1", L"FireHOL Level-1", L"https://iplists.firehol.org/files/firehol_level1.netset", TRUE},
	{L"spamhaus_drop", L"Spamhaus DROP", L"https://www.spamhaus.org/drop/drop.txt", TRUE}, // includes the former EDROP list
	{L"spamhaus_dropv6", L"Spamhaus DROPv6", L"https://www.spamhaus.org/drop/dropv6.txt", TRUE}, // the ipv6 counterpart of DROP; the other presets are ipv4 only
	{L"emergingthreats", L"Emerging Threats", L"https://rules.emergingthreats.net/fwrules/emerging-Block-IPs.txt", TRUE},
	{L"windowsspyblocker", L"WindowsSpyBlocker (spy)", L"https://raw.githubusercontent.com/crazy-max/WindowsSpyBlocker/master/data/firewall/spy.txt", TRUE},
};

#define BLOCKLIST_PRESET_COUNT (RTL_NUMBER_OF (s_blocklist_presets))

typedef struct BLOCKLIST_UPDATE_INFO
{
	HANDLE hthread;
	volatile LONG is_cancelled;
	volatile LONG is_paused;
	volatile LONG is_running;

	HINTERNET hsession;

	PR_LIST sources; // snapshot taken by blocklist_updateasync, owned by the thread
} BLOCKLIST_UPDATE_INFO, *PBLOCKLIST_UPDATE_INFO;

static BLOCKLIST_UPDATE_INFO s_blocklist_update_info = {0};
static R_QUEUED_LOCK s_blocklist_commit_lock = PR_QUEUED_LOCK_INIT;
static ULONG_PTR s_blocklist_reload_generation = 0;

_Ret_maybenull_
PR_STRING blocklist_getfolder (
	_In_ BOOLEAN is_ensurecreated
)
{
	PR_STRING data_dir, folder;
	R_STRINGREF separator_sr = PR_STRINGREF_INIT (L"\\");
	R_STRINGREF folder_sr = PR_STRINGREF_INIT (BLOCKLIST_FOLDER_NAME);

	// cached, unreferenced pointer owned by rapp; dereferencing it would free the global
	// data directory string
	data_dir = r_app_getdatadirectory ();

	if (!data_dir)
		return NULL;

	folder = r_obj_concatstringrefs (3, &data_dir->sr, &separator_sr, &folder_sr);

	if (!folder)
		return NULL;

	if (is_ensurecreated)
		r_fs_createdirectory (&folder->sr);

	return folder;
}

// an own source's code as blocklist_custom_makecode writes it: the prefix and eight hex digits.
// The code names config keys and the cache file, so one edited by hand that could lead out of
// the folder is no code.
static BOOLEAN blocklist_iscustomcode (
	_In_ PR_STRINGREF code
)
{
	ULONG_PTR prefix_length = RTL_NUMBER_OF (BLOCKLIST_CUSTOM_CODE_PREFIX) - 1;
	WCHAR chr;

	if (code->length / sizeof (WCHAR) != prefix_length + 8)
		return FALSE;

	if (!r_str_isstartswith2 (code, BLOCKLIST_CUSTOM_CODE_PREFIX, TRUE))
		return FALSE;

	for (ULONG_PTR i = prefix_length; i < prefix_length + 8; i++)
	{
		chr = code->buffer[i];

		if (!((chr >= L'0' && chr <= L'9') || (chr >= L'A' && chr <= L'F') || (chr >= L'a' && chr <= L'f')))
			return FALSE;
	}

	return TRUE;
}

static BOOLEAN blocklist_isownfilename (
	_In_ PR_STRING file
)
{
	R_STRINGREF name_sr;
	R_STRINGREF dash_sr = PR_STRINGREF_INIT (L"-");
	R_STRINGREF rest_sr;

	r_obj_initializestringref (&name_sr, (LPWSTR)r_app_getnameshort ());

	if (!r_str_isstartswith (&file->sr, &name_sr, TRUE))
		return FALSE;

	rest_sr.buffer = PTR_ADD_OFFSET (file->buffer, name_sr.length);
	rest_sr.length = file->length - name_sr.length;

	return r_str_isstartswith (&rest_sr, &dash_sr, FALSE);
}

_Ret_maybenull_
PR_STRING blocklist_getsourcepath (
	_In_ LPCWSTR code
)
{
	R_STRINGREF code_sr;
	PR_STRING folder, path, file = NULL;
	WCHAR key_name[128];

	folder = blocklist_getfolder (FALSE);

	if (!folder)
		return NULL;

	r_obj_initializestringref (&code_sr, (LPWSTR)code);

	// an own source has the file name it was given when added (blocklist_custom_makefilename);
	// a source set up by hand in bwallc.ini has none and uses its code
	if (blocklist_iscustomcode (&code_sr))
	{
		r_str_printf (key_name, RTL_NUMBER_OF (key_name), L"%s" CFG_BLOCKLIST_FILE_SUFFIX, code);

		file = r_config_getstring (key_name, NULL, CFG_SECTION_BLOCKLIST);

		// a name edited by hand must not lead out of the folder, and other programs may share it,
		// so it starts with "bwallc-" as every name blocklist_custom_makefilename gives
		if (file && (r_obj_isstringempty2 (file) || wcspbrk (file->buffer, L"\\/:") || wcsstr (file->buffer, L"..") || !blocklist_isownfilename (file)))
		{
			r_obj_dereference (file);
			file = NULL;
		}
	}

	if (file)
	{
		path = r_format_string (L"%s\\%s", folder->buffer, file->buffer);

		r_obj_dereference (file);
	}
	else
	{
		path = r_format_string (L"%s\\%s-%s.txt", folder->buffer, r_app_getnameshort (), code);
	}

	r_obj_dereference (folder);

	return path;
}

// TRUE when file_name is the list file of a source other than code, a preset (downloaded or not)
// as well as an own source
static BOOLEAN blocklist_isfilenametaken (
	_In_ LPCWSTR code,
	_In_ PR_STRINGREF file_name
)
{
	PBLOCKLIST_SOURCE source;
	R_STRINGREF code_sr;
	R_STRINGREF base_sr;
	PR_STRING path;
	PR_LIST sources;
	BOOLEAN is_taken = FALSE;

	sources = blocklist_getsources ();

	if (!sources)
		return FALSE;

	r_obj_initializestringref (&code_sr, (LPWSTR)code);

	for (ULONG_PTR i = 0; i < r_obj_getlistsize (sources) && !is_taken; i++)
	{
		source = r_obj_getlistitem (sources, i);

		if (!source || r_str_isequal (&source->code->sr, &code_sr, TRUE))
			continue;

		path = blocklist_getsourcepath (source->code->buffer);

		if (!path)
			continue;

		r_obj_initializestringref (&base_sr, r_path_getbasename (&path->sr));

		is_taken = r_str_isequal (&base_sr, file_name, TRUE);

		r_obj_dereference (path);
	}

	r_obj_dereference (sources);

	return is_taken;
}

// "<name-short>-" and the source's name made safe for a file name; "list" stands in for a source
// without a name. The folder is shared with the other portable programs, so the name carries the
// short name, as the cache files of the presets do (blocklist_getsourcepath). A name another source
// or another file already has gets " (2)", " (3)" and so on. The source's own current file counts
// as free, so adding it again keeps its name.
_Ret_maybenull_
static PR_STRING blocklist_custom_makefilename (
	_In_ LPCWSTR code,
	_In_opt_ PR_STRINGREF name
)
{
	R_STRINGBUILDER sb;
	R_STRINGREF own_sr;
	PR_STRING string, file_name = NULL, folder, path, own_path;
	LPCWSTR base;
	WCHAR ch;
	BOOLEAN is_free;

	folder = blocklist_getfolder (FALSE);

	if (!folder)
		return NULL;

	r_obj_initializestringbuilder (&sb, 0x40);

	for (ULONG_PTR i = 0; name && i < name->length / sizeof (WCHAR) && i < BLOCKLIST_FILENAME_CCH_MAX; i++)
	{
		ch = name->buffer[i];

		// what a file name cannot hold, and the dividers of bwallc.ini
		if (ch < L' ' || wcschr (L"\\/:*?\"<>|;=", ch))
			ch = L'_';

		r_obj_appendstringbuilder_ex (&sb, &ch, sizeof (WCHAR));
	}

	string = r_obj_finalstringbuilder (&sb);

	// Windows drops dots and spaces at the end of a file name
	r_str_trimstring2 (&string->sr, L" .", 0);

	base = r_obj_isstringempty2 (string) ? L"list" : string->buffer;

	own_path = blocklist_getsourcepath (code);

	if (own_path)
		r_obj_initializestringref (&own_sr, r_path_getbasename (&own_path->sr));

	for (ULONG n = 1; n < 1000; n++)
	{
		file_name = (n == 1) ? r_format_string (L"%s-%s.txt", r_app_getnameshort (), base) : r_format_string (L"%s-%s (%lu).txt", r_app_getnameshort (), base, n);

		if (!file_name)
			break;

		path = r_format_string (L"%s\\%s", folder->buffer, file_name->buffer);

		is_free = (own_path && r_str_isequal (&own_sr, &file_name->sr, TRUE)) || (!blocklist_isfilenametaken (code, &file_name->sr) && path && !r_fs_exists (&path->sr));

		if (path)
			r_obj_dereference (path);

		if (is_free)
			break;

		r_obj_dereference (file_name);
		file_name = NULL;
	}

	if (own_path)
		r_obj_dereference (own_path);

	r_obj_deletestringbuilder (&sb);
	r_obj_dereference (folder);

	return file_name;
}

BOOLEAN blocklist_islocal (
	_In_ PR_STRINGREF url
)
{
	return (url->length / sizeof (WCHAR) >= 3 && url->buffer[1] == L':' && url->buffer[2] == L'\\') || r_str_isstartswith2 (url, L"\\\\", TRUE);
}

// A downloaded list is cached as the raw UTF-16 of the download, without a byte order mark.
// A local list is copied as it is, and any cache file may have been edited by hand, so the
// encoding is detected: a byte order mark, a NUL byte in the first character (UTF-16 without
// a mark; a text list starts with a printable character), valid UTF-8, otherwise the ANSI
// code page.
_Ret_maybenull_
static PR_STRING blocklist_decodecontent (
	_In_ PR_BYTE bytes
)
{
	R_BYTEREF data;
	PR_STRING content = NULL;
	PUCHAR buffer;
	ULONG_PTR length;
	ULONG_PTR offset = 0;
	NTSTATUS status;
	BOOLEAN is_utf16 = FALSE;
	BOOLEAN is_bigendian = FALSE;

	buffer = (PUCHAR)bytes->buffer;
	length = bytes->length;

	if (length >= 2)
	{
		if (buffer[0] == 0xFF && buffer[1] == 0xFE)
		{
			is_utf16 = TRUE;
			offset = 2;
		}
		else if (buffer[0] == 0xFE && buffer[1] == 0xFF)
		{
			is_utf16 = TRUE;
			is_bigendian = TRUE;
			offset = 2;
		}
		else if (buffer[0] != 0 && buffer[1] == 0)
		{
			is_utf16 = TRUE;
		}
		else if (buffer[0] == 0 && buffer[1] != 0)
		{
			is_utf16 = TRUE;
			is_bigendian = TRUE;
		}
	}

	if (is_utf16)
	{
		content = r_obj_createstring_ex ((LPCWSTR)(buffer + offset), (length - offset) & ~(ULONG_PTR)1);

		if (content && is_bigendian)
		{
			for (ULONG_PTR i = 0; i < content->length / sizeof (WCHAR); i++)
				content->buffer[i] = r_byteswap_ushort (content->buffer[i]);
		}

		return content;
	}

	if (length >= 3 && buffer[0] == 0xEF && buffer[1] == 0xBB && buffer[2] == 0xBF)
		offset = 3;

	r_obj_initializebyteref_ex (&data, bytes->buffer + offset, length - offset);

	status = r_str_utf8toutf16 (&data, &content);

	if (status == STATUS_SUCCESS)
		return content;

	// STATUS_SOME_NOT_MAPPED counts as success but means the bytes are not UTF-8
	if (content)
	{
		r_obj_dereference (content);
		content = NULL;
	}

	status = r_str_multibyte2unicode (&data, &content);

	if (!NT_SUCCESS (status))
		return NULL;

	return content;
}

static NTSTATUS blocklist_copylocal (
	_In_ PR_STRING file_name,
	_In_ PR_STRINGREF file_path
)
{
	PR_STRING path, folder;
	NTSTATUS status;

	folder = blocklist_getfolder (TRUE);

	if (!folder)
		return STATUS_NO_MEMORY;

	path = r_format_string (L"%s\\%s", folder->buffer, file_name->buffer);

	r_obj_dereference (folder);

	if (!path)
		return STATUS_NO_MEMORY;

	status = r_fs_copyfileatomic (file_path, &path->sr, PR_SIZE_BUFFER_OVERFLOW);

	r_obj_dereference (path);

	return status;
}

static BOOLEAN blocklist_extractaddress (
	_In_ PR_STRINGREF line,
	_Out_ PR_STRINGREF out_address
)
{
	SIZE_T length;

	// r_obj_initializestringref (NULL) would measure a NULL buffer, so clear explicitly
	r_obj_initializestringref_ex (out_address, NULL, 0);

	length = 0;

	for (SIZE_T i = 0; i < line->length / sizeof (WCHAR); i++)
	{
		WCHAR ch = line->buffer[i];

		if (ch == L'#' || ch == L';' || ch == L' ' || ch == L'\t' || ch == L',')
			break;

		length += 1;
	}

	if (length == 0)
		return FALSE;

	out_address->buffer = line->buffer;
	out_address->length = length * sizeof (WCHAR);

	return TRUE;
}

// DShield-style "start<TAB>end<TAB>..." and "start - end" lines list a range as two addresses. Taking only the
// first token (as blocklist_extractaddress does) would block a single .0 address instead
// of the whole block, so when the next token is an address as well, both are joined into the
// "start-end" range syntax ruleparse_parserulestring understands.
// Returns FALSE for every other line shape; the caller then keeps the single address.
static BOOLEAN blocklist_extractrange (
	_In_ PR_STRINGREF line,
	_In_ PR_STRINGREF first,
	_Out_writes_ (buffer_length) LPWSTR buffer,
	_In_ SIZE_T buffer_length,
	_Out_ PBOOLEAN is_dashed
)
{
	SIZE_T line_length;
	SIZE_T start;
	SIZE_T end;
	BOOLEAN is_address = FALSE;

	*is_dashed = FALSE;

	line_length = line->length / sizeof (WCHAR);
	start = first->length / sizeof (WCHAR);

	// the first token must be a bare address; a cidr or an existing range has no second half
	for (SIZE_T i = 0; i < start; i++)
	{
		if (first->buffer[i] == L'/' || first->buffer[i] == L'-')
			return FALSE;
	}

	// only whitespace and one dash may separate the two; a "#"/";"/"," ends the address part
	if (start >= line_length || (line->buffer[start] != L' ' && line->buffer[start] != L'\t'))
		return FALSE;

	while (start < line_length && (line->buffer[start] == L' ' || line->buffer[start] == L'\t'))
		start += 1;

	if (start < line_length && line->buffer[start] == DIVIDER_RULE_RANGE)
	{
		*is_dashed = TRUE;

		start += 1;

		while (start < line_length && (line->buffer[start] == L' ' || line->buffer[start] == L'\t'))
			start += 1;
	}

	end = start;

	while (end < line_length)
	{
		WCHAR ch = line->buffer[end];

		if (ch == L'.' || ch == L':')
		{
			is_address = TRUE;
		}
		else if (!r_str_isdigit (ch) && !((ch >= L'a' && ch <= L'f') || (ch >= L'A' && ch <= L'F')))
		{
			break;
		}

		end += 1;
	}

	// the second token has to end where a token ends, not in the middle of a hostname
	if (!is_address || end == start || (end < line_length && line->buffer[end] != L' ' && line->buffer[end] != L'\t' && line->buffer[end] != L'#' && line->buffer[end] != L';' && line->buffer[end] != L','))
		return FALSE;

	if ((first->length / sizeof (WCHAR)) + 1 + (end - start) >= buffer_length)
		return FALSE;

	r_str_printf (buffer, buffer_length, L"%.*s%c%.*s", (int)(first->length / sizeof (WCHAR)), first->buffer, DIVIDER_RULE_RANGE, (int)(end - start), line->buffer + start);

	return TRUE;
}

// The address a source is downloaded from. A plain http:// source is fetched over https: its
// content becomes a block filter for every app, and an unencrypted download can be altered on
// the way. A source on this machine (localhost, 127.0.0.1, [::1]) is fetched as it is.
static PR_STRING blocklist_getdownloadurl (
	_In_ LPCWSTR url
)
{
	R_STRINGREF host_sr;
	ULONG_PTR length;

	r_obj_initializestringref (&host_sr, (LPWSTR)url);

	if (!r_str_isstartswith2 (&host_sr, L"http://", TRUE))
		return r_obj_createstring (url);

	host_sr.buffer += 7;
	host_sr.length -= 7 * sizeof (WCHAR);

	// the authority ends at the path, the query or the fragment
	for (length = 0; length < host_sr.length / sizeof (WCHAR); length++)
	{
		if (host_sr.buffer[length] == L'/' || host_sr.buffer[length] == L'?' || host_sr.buffer[length] == L'#')
			break;
	}

	host_sr.length = length * sizeof (WCHAR);

	// without the user information
	length = r_str_findlastchar (&host_sr, L'@', FALSE);

	if (length != SIZE_MAX)
	{
		host_sr.buffer += length + 1;
		host_sr.length -= (length + 1) * sizeof (WCHAR);
	}

	// without the port; an ipv6 address keeps its brackets
	if (host_sr.length && host_sr.buffer[0] == L'[')
	{
		length = r_str_findchar (&host_sr, L']', FALSE);

		if (length != SIZE_MAX)
			host_sr.length = (length + 1) * sizeof (WCHAR);
	}
	else
	{
		length = r_str_findchar (&host_sr, L':', FALSE);

		if (length != SIZE_MAX)
			host_sr.length = length * sizeof (WCHAR);
	}

	if (r_str_isequal2 (&host_sr, L"localhost", TRUE) || r_str_isequal2 (&host_sr, L"127.0.0.1", FALSE) || r_str_isequal2 (&host_sr, L"[::1]", FALSE))
		return r_obj_createstring (url);

	return r_obj_concatstrings (2, L"https://", url + 7);
}

static BOOLEAN blocklist_isusablecontent (_In_ PR_STRING content);

_Success_ (NT_SUCCESS (return))
NTSTATUS blocklist_stagedownload (
	_In_ PR_STRING path,
	_In_ PR_STRING content,
	_Out_ PHANDLE out_file
)
{
	R_STRINGREF mark_sr = PR_STRINGREF_INIT (L"\xFEFF");
	PR_STRING folder;
	PR_STRING text;
	NTSTATUS status;

	*out_file = NULL;

	if (!blocklist_isusablecontent (content))
		return STATUS_DATA_ERROR;

	folder = blocklist_getfolder (TRUE);

	if (!folder)
		return STATUS_OBJECT_PATH_NOT_FOUND;

	r_obj_dereference (folder);

	// without the byte order mark, a list whose first two characters are not ASCII is read back as
	// UTF-8
	text = (content->buffer[0] == 0xFEFF) ? r_obj_reference (content) : r_obj_concatstringrefs (2, &mark_sr, &content->sr);

	status = r_fs_stagefile (&path->sr, text->buffer, text->length, out_file);

	r_obj_dereference (text);

	return status;
}

static BOOLEAN blocklist_iscurrentdownload (
	_In_ PBLOCKLIST_SOURCE source,
	_In_ PR_STRING path
)
{
	PR_LIST sources;
	PBLOCKLIST_SOURCE current;
	PR_STRING current_path;
	BOOLEAN matches = FALSE;

	sources = blocklist_getsources ();

	if (!sources)
		return FALSE;

	for (ULONG_PTR i = 0; i < r_obj_getlistsize (sources); i++)
	{
		current = r_obj_getlistitem (sources, i);

		if (!current || !current->is_enabled || current->is_local ||
			!r_str_isequal (&current->code->sr, &source->code->sr, TRUE) ||
			!r_str_isequal (&current->url->sr, &source->url->sr, FALSE))
			continue;

		current_path = blocklist_getsourcepath (current->code->buffer);

		if (current_path)
		{
			matches = r_str_isequal (&current_path->sr, &path->sr, FALSE);
			r_obj_dereference (current_path);
		}

		break;
	}

	r_obj_dereference (sources);

	return matches;
}

NTSTATUS blocklist_commitdownload (
	_In_ PBLOCKLIST_SOURCE source,
	_In_ PR_STRING path,
	_In_ HANDLE hfile
)
{
	WCHAR key_name[128];
	NTSTATUS status = STATUS_CANCELLED;

	r_queuedlock_acquireexclusive (&s_blocklist_commit_lock);

	if (!_InterlockedCompareExchange (&s_blocklist_update_info.is_cancelled, 0, 0) && blocklist_iscurrentdownload (source, path))
		status = STATUS_SUCCESS;

	status = r_fs_finishreplacement (hfile, &path->sr, status);

	if (NT_SUCCESS (status))
	{
		r_str_printf (key_name, RTL_NUMBER_OF (key_name), L"%s" CFG_BLOCKLIST_LASTSUCCESS_SUFFIX, source->code->buffer);
		r_config_setlong64 (key_name, r_unixtime_now (), CFG_SECTION_BLOCKLIST);
	}

	r_queuedlock_releaseexclusive (&s_blocklist_commit_lock);

	return status;
}

static BOOLEAN blocklist_downloadsource (
	_In_ PBLOCKLIST_UPDATE_INFO update_info,
	_In_ PBLOCKLIST_SOURCE source
)
{
	R_DOWNLOAD_INFO download_info;
	PR_STRING url_string, path;
	HANDLE hfile;
	BOOLEAN is_success = FALSE;
	NTSTATUS status;

	url_string = blocklist_getdownloadurl (source->url->buffer);

	if (!url_string)
		return FALSE;

	path = blocklist_getsourcepath (source->code->buffer);

	if (!path)
	{
		r_obj_dereference (url_string);
		return FALSE;
	}

	r_inet_initializedownload (&download_info, NULL, NULL, NULL);

	status = r_inet_begindownload (update_info->hsession, &url_string->sr, &download_info);

	r_obj_dereference (url_string);

	if (!_InterlockedCompareExchange (&update_info->is_cancelled, 0, 0))
	{
		if (status != STATUS_SUCCESS || !download_info.string || r_obj_isstringempty2 (download_info.string))
		{
			r_log (LOG_LEVEL_WARNING, NULL, TEXT (__FUNCTION__), status, source->code->buffer);
		}
		else
		{
			status = blocklist_stagedownload (path, download_info.string, &hfile);

			if (NT_SUCCESS (status))
				status = blocklist_commitdownload (source, path, hfile);

			if (NT_SUCCESS (status))
				is_success = TRUE;
			else if (status == STATUS_DATA_ERROR)
				r_log (LOG_LEVEL_WARNING, NULL, TEXT (__FUNCTION__), status, source->code->buffer);
			else if (!NT_SUCCESS (status) && status != STATUS_CANCELLED)
				r_log (LOG_LEVEL_ERROR, NULL, TEXT (__FUNCTION__), status, path->buffer);
		}
	}

	r_obj_dereference (path);
	r_inet_destroydownload (&download_info);

	return is_success;
}

static BOOLEAN blocklist_isequalprefix6 (
	_In_reads_ (16) const UINT8* addr1,
	_In_reads_ (16) const UINT8* addr2,
	_In_ UINT8 prefix_length
)
{
	ULONG_PTR length = prefix_length / 8;
	UINT8 mask;

	if (length && !RtlEqualMemory (addr1, addr2, length))
		return FALSE;

	if (length >= 16 || !(prefix_length % 8))
		return TRUE;

	mask = (UINT8)(0xFF << (8 - prefix_length % 8));

	return ((addr1[length] ^ addr2[length]) & mask) == 0;
}

// A blocklist entry becomes a block filter as soon as it is loaded, and there is no
// per-rule "internet only" scope. Server-oriented lists (FireHOL level1 ships fullbogons)
// must not bring RFC1918, loopback, link-local, CGNAT or multicast ranges into the filter set,
// or enabling the firewall cuts the machine off its own LAN. The entry overlaps a reserved
// block when both agree on the shorter of the two prefixes.
BOOLEAN blocklist_isreservedrange (
	_In_ PITEM_ADDRESS address
)
{
	typedef struct RESERVED_V4 { ULONG addr; ULONG mask; } RESERVED_V4;

	static const RESERVED_V4 reserved_v4[] = {
		{0x00000000, 0xFF000000}, // 0.0.0.0/8 "this" network
		{0x0A000000, 0xFF000000}, // 10.0.0.0/8 private
		{0x64400000, 0xFFC00000}, // 100.64.0.0/10 carrier-grade nat
		{0x7F000000, 0xFF000000}, // 127.0.0.0/8 loopback
		{0xA9FE0000, 0xFFFF0000}, // 169.254.0.0/16 link-local
		{0xAC100000, 0xFFF00000}, // 172.16.0.0/12 private
		{0xC0000000, 0xFFFFFF00}, // 192.0.0.0/24 ietf protocol assignments
		{0xC0A80000, 0xFFFF0000}, // 192.168.0.0/16 private
		{0xC6120000, 0xFFFE0000}, // 198.18.0.0/15 benchmarking
		{0xE0000000, 0xE0000000}, // 224.0.0.0/3 multicast + reserved + broadcast
	};

	typedef struct RESERVED_V6 { UINT8 addr[16]; UINT8 prefix_length; } RESERVED_V6;

	static const RESERVED_V6 reserved_v6[] = {
		{{0}, 128}, // ::/128 unspecified
		{{0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1}, 128}, // ::1/128 loopback
		{{0xFC}, 7}, // fc00::/7 unique local
		{{0xFE, 0x80}, 10}, // fe80::/10 link-local
		{{0xFF}, 8}, // ff00::/8 multicast
	};

	if (address->type != DATA_TYPE_IP)
		return FALSE;

	// "start-end" lines (see blocklist_extractrange): overlap means the range starts
	// before a reserved block ends and ends after it starts
	if (address->is_range)
	{
		if (address->format == NET_ADDRESS_IPV4)
		{
			ULONG low = address->range.valueLow.uint32;
			ULONG high = address->range.valueHigh.uint32;
			ULONG reserved_low;

			if (high - low >= BLOCKLIST_RANGE4_MAX)
				return TRUE;

			for (ULONG_PTR i = 0; i < RTL_NUMBER_OF (reserved_v4); i++)
			{
				reserved_low = reserved_v4[i].addr & reserved_v4[i].mask;

				if (low <= (reserved_low | ~reserved_v4[i].mask) && high >= reserved_low)
					return TRUE;
			}

			return FALSE;
		}

		// anything that crosses a /8 is dropped, as for the prefixes below
		if (address->format != NET_ADDRESS_IPV6 || address->addr6_low[0] != address->addr6_high[0])
			return TRUE;

		for (ULONG_PTR i = 0; i < RTL_NUMBER_OF (reserved_v6); i++)
		{
			if ((memcmp (address->addr6_low, reserved_v6[i].addr, FWP_V6_ADDR_SIZE) <= 0 && memcmp (address->addr6_high, reserved_v6[i].addr, FWP_V6_ADDR_SIZE) >= 0) ||
				blocklist_isequalprefix6 (address->addr6_low, reserved_v6[i].addr, reserved_v6[i].prefix_length))
				return TRUE;
		}

		return FALSE;
	}

	if (address->format == NET_ADDRESS_IPV4)
	{
		ULONG mask;

		for (ULONG_PTR i = 0; i < RTL_NUMBER_OF (reserved_v4); i++)
		{
			mask = min (address->addr4.mask, reserved_v4[i].mask);

			if ((address->addr4.addr & mask) == (reserved_v4[i].addr & mask))
				return TRUE;
		}
	}
	else if (address->format == NET_ADDRESS_IPV6)
	{
		// anything wider than /8 is dropped as well
		if (address->addr6.prefixLength < 8)
			return TRUE;

		for (ULONG_PTR i = 0; i < RTL_NUMBER_OF (reserved_v6); i++)
		{
			if (blocklist_isequalprefix6 (address->addr6.addr, reserved_v6[i].addr, min (address->addr6.prefixLength, reserved_v6[i].prefix_length)))
				return TRUE;
		}
	}

	return FALSE;
}

// ParseNetworkString takes a network only without host bits. A length below the shortest one a registry
// gives out (/8, IPv6 /19) is cut off or mistyped and would block a large part of the internet.
static BOOLEAN blocklist_parsehostbits (
	_In_ PR_STRINGREF address,
	_Out_ PITEM_ADDRESS parsed_address
)
{
	R_STRINGREF host_sr;
	R_STRINGREF prefix_sr;
	ULONG prefix = 0;
	ULONG bits;

	RtlZeroMemory (parsed_address, sizeof (ITEM_ADDRESS));

	if (!r_str_splitatchar (address, L'/', &host_sr, &prefix_sr) || !host_sr.length || !prefix_sr.length || prefix_sr.length > 3 * sizeof (WCHAR))
		return FALSE;

	for (ULONG_PTR i = 0; i < r_str_getlength2 (&prefix_sr); i++)
	{
		if (!r_str_isdigit (prefix_sr.buffer[i]))
			return FALSE;

		prefix = prefix * 10 + (prefix_sr.buffer[i] - L'0');
	}

	if (!ruleparse_parserulestring (&host_sr, parsed_address) || parsed_address->type != DATA_TYPE_IP || parsed_address->is_range || parsed_address->port)
		return FALSE;

	if (parsed_address->format == NET_ADDRESS_IPV4)
	{
		if (prefix < BLOCKLIST_PREFIX4_MIN || prefix > 32)
			return FALSE;

		parsed_address->addr4.mask = 0xFFFFFFFF << (32 - prefix);
		parsed_address->addr4.addr &= parsed_address->addr4.mask;

		return TRUE;
	}

	if (parsed_address->format != NET_ADDRESS_IPV6 || prefix < 19 || prefix > 128)
		return FALSE;

	parsed_address->addr6.prefixLength = (UINT8)prefix;

	for (ULONG i = 0; i < FWP_V6_ADDR_SIZE; i++)
	{
		bits = (prefix > i * 8) ? min (prefix - i * 8, 8) : 0;

		parsed_address->addr6.addr[i] &= (UINT8)(0xFF00 >> bits);
	}

	return TRUE;
}

static BOOLEAN blocklist_isaddresslike (
	_In_ PR_STRINGREF text
)
{
	ULONG_PTR length = r_str_getlength2 (text);
	ULONG dots = 0;
	ULONG colons = 0;
	BOOLEAN is_decimal = TRUE;
	WCHAR ch;

	if (length > 1 && (text->buffer[length - 1] == L'.' || (text->buffer[length - 1] == L':' && text->buffer[length - 2] != L':')))
		length -= 1;

	for (ULONG_PTR i = 0; i < length; i++)
	{
		ch = text->buffer[i];

		if (ch == L'.')
			dots += 1;
		else if (ch == L':')
			colons += 1;
		else if (!r_str_isdigit (ch))
			is_decimal = FALSE;

		if (i && ch == L':' && text->buffer[i - 1] == L':')
			return TRUE;
	}

	return (is_decimal && dots >= 3 && !colons) || colons >= 6;
}

// The downloader and loader must agree on the line formats they accept.
BOOLEAN blocklist_parseentry (
	_In_ PR_STRINGREF line,
	_Out_ PITEM_ADDRESS parsed_address
)
{
	R_STRINGREF address, range_sr, first_sr, last_sr;
	WCHAR range_buffer[LEN_IP_MAX * 2];
	BOOLEAN is_dashed;

	if (!blocklist_extractaddress (line, &address))
		return FALSE;

	if (blocklist_extractrange (line, &address, range_buffer, RTL_NUMBER_OF (range_buffer), &is_dashed))
	{
		r_obj_initializestringref (&range_sr, range_buffer);

		if (ruleparse_parserulestring (&range_sr, parsed_address))
			return TRUE;

		// a range that cannot be read; a date, a time or a host name behind the dash is a note
		if (is_dashed && r_str_splitatchar (&range_sr, DIVIDER_RULE_RANGE, &first_sr, &last_sr) && blocklist_isaddresslike (&last_sr))
			return FALSE;
	}

	if (!ruleparse_parserulestring (&address, parsed_address) && !blocklist_parsehostbits (&address, parsed_address))
		return FALSE;

	return parsed_address->type != DATA_TYPE_IP || parsed_address->is_range || parsed_address->format != NET_ADDRESS_IPV4 || parsed_address->addr4.mask >= 0xFFFFFFFF << (32 - BLOCKLIST_PREFIX4_MIN);
}

BOOLEAN blocklist_isskippedaddress (
	_In_ PR_STRINGREF line
)
{
	R_STRINGREF address;
	ULONG_PTR length;
	ULONG colons = 0;
	BOOLEAN is_dotted = FALSE;
	BOOLEAN is_ipv4 = TRUE;
	WCHAR ch;

	if (!blocklist_extractaddress (line, &address))
		return FALSE;

	length = r_str_getlength2 (&address);

	for (ULONG_PTR i = 0; i < length; i++)
	{
		ch = address.buffer[i];

		if (ch == L'.')
			is_dotted = TRUE;
		else if (ch == L':')
			colons += 1;
		else if (ch == L'[' || ch == L']' || (ch >= L'a' && ch <= L'f') || (ch >= L'A' && ch <= L'F'))
			is_ipv4 = FALSE;
		else if (ch != L'/' && ch != L'-' && !r_str_isdigit (ch))
			return FALSE;
	}

	return (is_ipv4 && is_dotted && r_str_isdigit (address.buffer[0])) || colons > 1;
}

static VOID blocklist_trimwhitespace (
	_Inout_ PR_STRINGREF text
)
{
	R_STRINGREF whitespace = PR_STRINGREF_INIT (L"\r\n \t\xFEFF");

	while (text->length && r_str_findchar (&whitespace, text->buffer[0], FALSE) != SIZE_MAX)
		r_str_skiplength (text, sizeof (WCHAR));

	while (text->length && r_str_findchar (&whitespace, text->buffer[r_str_getlength2 (text) - 1], FALSE) != SIZE_MAX)
		text->length -= sizeof (WCHAR);
}

// An empty or error response must not replace a working cache. Require an entry
// that the same parser and zone builder can actually turn into a block condition.
static BOOLEAN blocklist_isusablecontent (
	_In_ PR_STRING content
)
{
	R_STRINGREF remaining = content->sr;
	R_STRINGREF line;
	ITEM_ADDRESS address;
	PR_STRING name;
	PITEM_ZONE zone;
	BOOLEAN usable = FALSE;

	blocklist_trimwhitespace (&remaining);
	if (!remaining.length || remaining.buffer[0] == L'<')
		return FALSE;

	name = r_obj_createstring (L"validation");
	zone = zone_create (name, name);
	r_obj_dereference (name);
	if (!zone)
		return FALSE;

	while (remaining.length)
	{
		r_str_splitatchar (&remaining, L'\n', &line, &remaining);
		blocklist_trimwhitespace (&line);
		if (!line.length || line.buffer[0] == L'#' || line.buffer[0] == L';')
			continue;
		if (blocklist_parseentry (&line, &address) && !blocklist_isreservedrange (&address) && zone_addaddress (zone, &address))
		{
			usable = TRUE;
			break;
		}
	}

	r_obj_dereference (zone);
	return usable;
}

static VOID blocklist_publishrule (
	_In_ PITEM_RULE ptr_rule,
	_In_opt_ PR_ARRAY free_slots,
	_Inout_ PULONG_PTR free_pos
)
{
	PULONG_PTR free_slot;

	r_queuedlock_acquireexclusive (&lock_rules);

	free_slot = (free_slots && *free_pos < r_obj_getarraysize (free_slots)) ? r_obj_getarrayitem (free_slots, *free_pos) : NULL;

	if (free_slot)
	{
		r_obj_setlistitem (g_rules_list, *free_slot, ptr_rule);
		*free_pos += 1;
	}
	else
	{
		r_obj_addlistitem (g_rules_list, ptr_rule, NULL);
	}

	r_queuedlock_releaseexclusive (&lock_rules);
}

static BOOLEAN blocklist_keepprevious (
	_In_ PBLOCKLIST_SOURCE source,
	_In_opt_ PR_LIST previous_rules,
	_In_opt_ PR_ARRAY free_slots,
	_Inout_ PULONG_PTR free_pos,
	_Inout_ PR_LIST zones
)
{
	PITEM_ZONE ptr_zone;
	PITEM_RULE ptr_rule;

	for (ULONG_PTR i = 0; previous_rules && i < r_obj_getlistsize (previous_rules); i++)
	{
		ptr_rule = r_obj_getlistitem (previous_rules, i);

		if (!ptr_rule->zone || !r_str_isequal (&ptr_rule->zone->sr, &source->code->sr, TRUE))
			continue;

		ptr_zone = zone_getitem (&source->code->sr);

		if (!ptr_zone)
			return FALSE;

		ptr_rule->is_enabled = source->is_enabled;
		blocklist_publishrule (r_obj_reference (ptr_rule), free_slots, free_pos);
		r_obj_addlistitem (zones, ptr_zone, NULL);

		return TRUE;
	}

	return FALSE;
}

// FALSE: another program holds the cache file, try again
static BOOLEAN blocklist_loadsource (
	_In_ PBLOCKLIST_SOURCE source,
	_In_opt_ PR_LIST previous_rules,
	_In_opt_ PR_ARRAY free_slots,
	_Inout_ PULONG_PTR free_pos,
	_Inout_ PR_LIST zones,
	_In_ BOOLEAN is_last
)
{
	PR_STRING path, content = NULL;
	PR_BYTE bytes = NULL;
	PITEM_ZONE ptr_zone;
	R_STRINGREF remaining, line;
	ITEM_ADDRESS parsed_address;
	LARGE_INTEGER file_size;
	PITEM_RULE ptr_rule;
	HANDLE hfile;
	NTSTATUS status;
	LONG count;
	LONG skipped;
	LONG truncated;
	BOOLEAN is_missing;

	path = blocklist_getsourcepath (source->code->buffer);

	if (!path)
		return TRUE;

	status = r_fs_openfile (&path->sr, FILE_GENERIC_READ, FILE_SHARE_READ, FILE_SYNCHRONOUS_IO_NONALERT, FALSE, &hfile);

	r_obj_dereference (path);

	if (NT_SUCCESS (status))
	{
		status = r_fs_getsize (NULL, hfile, &file_size);

		// r_fs_readbytes fails on an empty file. An empty cache is a list without an
		// address: the source keeps its rule, its counts go to 0 and the warning below
		// is logged.
		if (NT_SUCCESS (status) && !file_size.QuadPart)
		{
			content = r_obj_referenceemptystring ();
		}
		else if (NT_SUCCESS (status))
		{
			status = r_fs_readbytes (hfile, &bytes);
		}

		NtClose (hfile);

		if (NT_SUCCESS (status) && bytes)
		{
			content = blocklist_decodecontent (bytes);

			r_obj_dereference (bytes);
		}
	}

	if (!is_last && (status == STATUS_SHARING_VIOLATION || status == STATUS_FILE_LOCK_CONFLICT))
		return FALSE;

	// without the folder every list is gone at once: the loaded ones stay
	if (!NT_SUCCESS (status) && status != STATUS_OBJECT_NAME_NOT_FOUND && blocklist_keepprevious (source, previous_rules, free_slots, free_pos, zones))
	{
		r_log_v (LOG_LEVEL_WARNING, NULL, TEXT (__FUNCTION__), status, L"%s: cache unreadable", source->code->buffer);

		return TRUE;
	}

	is_missing = (status == STATUS_OBJECT_NAME_NOT_FOUND || status == STATUS_OBJECT_PATH_NOT_FOUND);

	// a cache file deleted by hand: no rule, no zone, no filter for the source, and its
	// count and last download go back to "never downloaded" so the options do not show
	// the old numbers. Only for a missing file: an existing one that could not be read
	// (locked by a scanner, say) keeps its state for the next load or update.
	if (!content && is_missing && (source->rule_count || source->skipped_count || source->truncated_count || source->last_success))
	{
		WCHAR key_name[128];

		r_str_printf (key_name, RTL_NUMBER_OF (key_name), L"%s" CFG_BLOCKLIST_RULECOUNT_SUFFIX, source->code->buffer);
		r_config_setlong (key_name, 0, CFG_SECTION_BLOCKLIST);

		r_str_printf (key_name, RTL_NUMBER_OF (key_name), L"%s" CFG_BLOCKLIST_SKIPPED_SUFFIX, source->code->buffer);
		r_config_setlong (key_name, 0, CFG_SECTION_BLOCKLIST);

		r_str_printf (key_name, RTL_NUMBER_OF (key_name), L"%s" CFG_BLOCKLIST_TRUNCATED_SUFFIX, source->code->buffer);
		r_config_setlong (key_name, 0, CFG_SECTION_BLOCKLIST);

		r_str_printf (key_name, RTL_NUMBER_OF (key_name), L"%s" CFG_BLOCKLIST_LASTSUCCESS_SUFFIX, source->code->buffer);
		r_config_setlong64 (key_name, 0, CFG_SECTION_BLOCKLIST);

		r_log_v (LOG_LEVEL_INFO, NULL, TEXT (__FUNCTION__), 0, L"%s: cache file missing, source reset to not downloaded", source->code->buffer);
	}

	if (!content)
	{
		if (!NT_SUCCESS (status) && !is_missing)
			r_log_v (LOG_LEVEL_WARNING, NULL, TEXT (__FUNCTION__), status, L"%s: cache unreadable", source->code->buffer);

		return TRUE;
	}

	count = 0;
	skipped = 0;
	truncated = 0;

	// One rule references the source zone. WFP groups the address spans by app kind, family, and direction.
	ptr_zone = zone_create (source->code, source->name);

	if (!ptr_zone)
	{
		r_obj_dereference (content);

		return TRUE;
	}

	r_obj_initializestringref2 (&remaining, &content->sr);

	while (remaining.length != 0)
	{
		r_str_splitatchar (&remaining, L'\n', &line, &remaining);

		blocklist_trimwhitespace (&line);

		if (line.length == 0 || line.buffer[0] == L'#' || line.buffer[0] == L';')
			continue;

		if (!blocklist_parseentry (&line, &parsed_address))
		{
			if (blocklist_isskippedaddress (&line))
				skipped += 1;

			continue;
		}

		if (blocklist_isreservedrange (&parsed_address))
		{
			skipped += 1;
			continue;
		}

		// counted apart from "skipped": these are valid addresses the zone had no room for,
		// which the user has to hear about (see the warning below)
		if (zone_getentrycount (ptr_zone) >= ZONE_ENTRIES_MAX)
		{
			truncated += 1;
			continue;
		}

		// the parsed address goes straight into the zone's span list, without a rule object,
		// g_rules_list slot, listview row or WFP filter of its own
		if (zone_addaddress (ptr_zone, &parsed_address))
		{
			count += 1;
		}
		else
		{
			skipped += 1;
		}
	}

	r_obj_dereference (content);

	{
		PITEM_RULE_CONFIG ptr_config;
		PR_STRING config_apps = NULL;

		ptr_zone->parsed = count;

		zone_finalize (ptr_zone);

		r_log_v (LOG_LEVEL_INFO, NULL, TEXT (__FUNCTION__), 0, L"%s: zone with %d addresses merged into %" TEXT (PR_ULONG_PTR) L" conditions, %d skipped", source->code->buffer, count, zone_getentrycount (ptr_zone), skipped);

		// Source rules stay out of rules_custom. Source settings hold the enable state and rules_config
		// holds any app assignment. With no app restriction, the rule applies globally.
		ptr_rule = rulesfile_addrule (source->name, NULL, NULL, (FWP_DIRECTION)0, FWP_ACTION_BLOCK, 0, AF_UNSPEC);

		if (ptr_rule)
		{
			ptr_rule->type = DATA_RULE_BLOCKLIST;
			ptr_rule->is_readonly = TRUE;
			ptr_rule->is_enabled_default = TRUE;
			ptr_rule->weight = FWW_RULE_BLOCKLIST;

			r_obj_movereference ((PVOID_PTR)&ptr_rule->zone, r_obj_reference (source->code));

			// the override in rules_xml.c only runs for rules parsed out of the xml, so a blocklist
			// rule created here takes its enable state and apps from g_rules_config itself
			r_queuedlock_acquireexclusive (&lock_rules_config);

			ptr_config = (PITEM_RULE_CONFIG)r_obj_findhashtable (g_rules_config, ptr_rule->rule_hash);

			// The options checkbox and the rule checkbox share the source setting in bwallc.ini.
			ptr_rule->is_enabled = source->is_enabled;

			if (ptr_config)
			{
				// mirrored, so an exported rules file carries the same state
				ptr_config->is_enabled = source->is_enabled;

				if (!r_obj_isstringempty (ptr_config->apps))
					config_apps = r_obj_reference (ptr_config->apps);
			}

			r_queuedlock_releaseexclusive (&lock_rules_config);

			if (config_apps)
			{
				rules_xml_setruleapps (ptr_rule, &config_apps->sr);

				r_obj_dereference (config_apps);
			}

			blocklist_publishrule (ptr_rule, free_slots, free_pos);
		}

		r_obj_addlistitem (zones, ptr_zone, NULL);
	}

	{
		WCHAR key_name[128];

		r_str_printf (key_name, RTL_NUMBER_OF (key_name), L"%s" CFG_BLOCKLIST_RULECOUNT_SUFFIX, source->code->buffer);
		r_config_setlong (key_name, count, CFG_SECTION_BLOCKLIST);

		r_str_printf (key_name, RTL_NUMBER_OF (key_name), L"%s" CFG_BLOCKLIST_SKIPPED_SUFFIX, source->code->buffer);
		r_config_setlong (key_name, skipped, CFG_SECTION_BLOCKLIST);

		// read back by the sources list, which shows both cases next to the rule count
		r_str_printf (key_name, RTL_NUMBER_OF (key_name), L"%s" CFG_BLOCKLIST_TRUNCATED_SUFFIX, source->code->buffer);
		r_config_setlong (key_name, truncated, CFG_SECTION_BLOCKLIST);
	}

	if (truncated)
		r_log_v (LOG_LEVEL_WARNING, NULL, TEXT (__FUNCTION__), 0, L"%s: list exceeds %d entries, %d addresses were not loaded", source->code->buffer, ZONE_ENTRIES_MAX, truncated);

	// a downloaded file that yields nothing usable is almost always a format the loader
	// does not understand (e.g. lines starting with an AS number, which parses as a port)
	if (!count && !truncated)
		r_log_v (LOG_LEVEL_WARNING, NULL, TEXT (__FUNCTION__), 0, L"%s: no usable address found in the list (%d skipped) - unsupported format?", source->code->buffer, skipped);

	return TRUE;
}

// free_slots holds g_rules_list indices that blocklist_reload just emptied. Refilling them
// keeps g_rules_list from growing on every update and keeps every other rule at its index,
// which its listview row is built from (listview_createcontext). NULL means "append", as on
// the initial rules file load.
static VOID blocklist_load_ex (
	_In_opt_ PR_ARRAY free_slots,
	_In_opt_ PR_LIST previous_rules
)
{
	ULONG_PTR free_pos = 0;
	PBLOCKLIST_SOURCE source;
	PR_LIST sources;
	PR_LIST zones;
	BOOLEAN is_locked;

	sources = blocklist_getsources ();

	if (!sources)
		return;

	zones = r_obj_createlist (0x08, &r_obj_dereference);

	for (ULONG attempt = 0; attempt <= BLOCKLIST_OPEN_WAITS; attempt++)
	{
		is_locked = FALSE;

		for (ULONG_PTR i = 0; i < r_obj_getlistsize (sources); i++)
		{
			source = r_obj_getlistitem (sources, i);

			// an unchecked source is loaded from its cache as well: its rule stays in the blocklist
			// tab under the disabled rules (no filter, no more downloads), so it can be switched on
			// there again. A source that was never downloaded has no cache and gets no row.
			if (!source)
				continue;

			if (blocklist_loadsource (source, previous_rules, free_slots, &free_pos, zones, attempt == BLOCKLIST_OPEN_WAITS))
			{
				r_obj_setlistitem (sources, i, NULL);
			}
			else
			{
				is_locked = TRUE;
			}
		}

		if (!is_locked)
			break;

		r_sys_sleep (BLOCKLIST_OPEN_RETRY_MSEC);
	}

	// Publish the completed list in one swap. Each lookup references a zone from the list visible then.
	zone_replaceall (zones);

	r_obj_dereference (sources);
}

VOID blocklist_load (
	VOID
)
{
	blocklist_load_ex (NULL, NULL);
}

VOID blocklist_reload (
	VOID
)
{
	PR_ARRAY free_slots;
	PR_LIST previous_rules;
	PITEM_RULE ptr_rule;

	free_slots = r_obj_createarray (sizeof (ULONG_PTR), 0x200, NULL);
	previous_rules = r_obj_createlist (0x08, &r_obj_dereference);

	r_queuedlock_acquireexclusive (&lock_rules);

	for (ULONG_PTR i = 0; i < r_obj_getlistsize (g_rules_list); i++)
	{
		ptr_rule = r_obj_getlistitem (g_rules_list, i);

		if (!ptr_rule || ptr_rule->type != DATA_RULE_BLOCKLIST)
			continue;

		// Retain the old rule for a transient read failure, then release its list ownership.
		// The reload reuses the empty slot.
		r_obj_addlistitem (previous_rules, r_obj_reference (ptr_rule), NULL);
		r_obj_setlistitem (g_rules_list, i, NULL);
		r_obj_addarrayitem (free_slots, &i, NULL);
	}

	r_queuedlock_releaseexclusive (&lock_rules);

	blocklist_load_ex (free_slots, previous_rules);

	r_obj_dereference (previous_rules);

	r_obj_dereference (free_slots);
}

static VOID NTAPI blocklist_source_cleanup (
	_In_ PVOID object_body
)
{
	PBLOCKLIST_SOURCE source = object_body;

	if (source->code)
		r_obj_dereference (source->code);

	if (source->name)
		r_obj_dereference (source->name);

	if (source->url)
		r_obj_dereference (source->url);
}

static VOID blocklist_source_readstate (
	_Inout_ PBLOCKLIST_SOURCE source,
	_In_ BOOLEAN default_enabled
)
{
	WCHAR key_name[128];

	source->is_enabled = r_config_getboolean (source->code->buffer, default_enabled, CFG_SECTION_BLOCKLIST);
	source->is_enabled_default = default_enabled;

	r_str_printf (key_name, RTL_NUMBER_OF (key_name), L"%s" CFG_BLOCKLIST_RULECOUNT_SUFFIX, source->code->buffer);
	source->rule_count = r_config_getlong (key_name, 0, CFG_SECTION_BLOCKLIST);

	r_str_printf (key_name, RTL_NUMBER_OF (key_name), L"%s" CFG_BLOCKLIST_SKIPPED_SUFFIX, source->code->buffer);
	source->skipped_count = r_config_getlong (key_name, 0, CFG_SECTION_BLOCKLIST);

	r_str_printf (key_name, RTL_NUMBER_OF (key_name), L"%s" CFG_BLOCKLIST_TRUNCATED_SUFFIX, source->code->buffer);
	source->truncated_count = r_config_getlong (key_name, 0, CFG_SECTION_BLOCKLIST);

	r_str_printf (key_name, RTL_NUMBER_OF (key_name), L"%s" CFG_BLOCKLIST_LASTSUCCESS_SUFFIX, source->code->buffer);
	source->last_success = r_config_getlong64 (key_name, 0, CFG_SECTION_BLOCKLIST);
}

_Ret_maybenull_
_Ret_maybenull_
PR_STRING blocklist_getsourceurl (
	_In_ PR_STRINGREF code
)
{
	PBLOCKLIST_SOURCE source;
	PR_STRING url = NULL;
	PR_LIST sources;

	if (!code->length)
		return NULL;

	sources = blocklist_getsources ();

	if (!sources)
		return NULL;

	for (ULONG_PTR i = 0; i < r_obj_getlistsize (sources); i++)
	{
		source = r_obj_getlistitem (sources, i);

		if (source && source->url && r_str_isequal (&source->code->sr, code, TRUE))
		{
			url = r_obj_reference (source->url);
			break;
		}
	}

	r_obj_dereference (sources);

	return url;
}

PR_LIST blocklist_getsources (
	VOID
)
{
	PBLOCKLIST_SOURCE source;
	PR_LIST sources;
	PR_STRING custom_list, name, url;
	R_STRINGREF remaining, code_sr;
	WCHAR key_name[128];

	sources = r_obj_createlist (BLOCKLIST_PRESET_COUNT + 4, &r_obj_dereference);

	if (!sources)
		return NULL;

	for (ULONG_PTR i = 0; i < BLOCKLIST_PRESET_COUNT; i++)
	{
		source = r_obj_allocate (sizeof (BLOCKLIST_SOURCE), &blocklist_source_cleanup);

		if (!source)
			continue;

		source->code = r_obj_createstring (s_blocklist_presets[i].code);
		source->name = r_obj_createstring (s_blocklist_presets[i].name);
		source->url = r_obj_createstring (s_blocklist_presets[i].url);
		source->is_custom = FALSE;
		source->is_local = FALSE;

		if (!source->code || !source->name || !source->url)
		{
			r_obj_dereference (source);
			continue;
		}

		blocklist_source_readstate (source, s_blocklist_presets[i].default_enabled);

		r_obj_addlistitem (sources, source, NULL);
	}

	custom_list = r_config_getstring (CFG_BLOCKLIST_CUSTOM_LIST, NULL, CFG_SECTION_BLOCKLIST);

	if (custom_list)
	{
		r_obj_initializestringref2 (&remaining, &custom_list->sr);

		while (remaining.length != 0 && r_obj_getlistsize (sources) < BLOCKLIST_MAX_SOURCES)
		{
			r_str_splitatchar (&remaining, BLOCKLIST_CUSTOM_DIVIDER[0], &code_sr, &remaining);

			if (code_sr.length == 0)
				continue;

			// a code that is not ours (hand-edited ini) must not end up as a config key or file name
			if (!blocklist_iscustomcode (&code_sr))
				continue;

			r_str_printf (key_name, RTL_NUMBER_OF (key_name), L"%.*s" CFG_BLOCKLIST_URL_SUFFIX, (int)(code_sr.length / sizeof (WCHAR)), code_sr.buffer);
			url = r_config_getstring (key_name, NULL, CFG_SECTION_BLOCKLIST);

			if (!url || r_obj_isstringempty2 (url))
			{
				if (url)
					r_obj_dereference (url);

				continue; // dangling list entry (keys removed by hand)
			}

			r_str_printf (key_name, RTL_NUMBER_OF (key_name), L"%.*s" CFG_BLOCKLIST_NAME_SUFFIX, (int)(code_sr.length / sizeof (WCHAR)), code_sr.buffer);
			name = r_config_getstring (key_name, NULL, CFG_SECTION_BLOCKLIST);

			if (!name || r_obj_isstringempty2 (name))
			{
				if (name)
					r_obj_dereference (name);

				name = r_obj_reference (url); // no name given: show the url
			}

			source = r_obj_allocate (sizeof (BLOCKLIST_SOURCE), &blocklist_source_cleanup);

			if (!source)
			{
				r_obj_dereference (name);
				r_obj_dereference (url);

				continue;
			}

			source->code = r_obj_createstring2 (&code_sr);
			source->name = name;
			source->url = url;
			source->is_custom = TRUE;
			source->is_local = blocklist_islocal (&url->sr);

			if (!source->code)
			{
				r_obj_dereference (source);
				continue;
			}

			blocklist_source_readstate (source, TRUE);

			r_obj_addlistitem (sources, source, NULL);
		}

		r_obj_dereference (custom_list);
	}

	return sources;
}

VOID blocklist_setsourceenabled (
	_In_ PR_STRINGREF code,
	_In_ BOOLEAN is_enabled
)
{
	WCHAR key_name[128];

	if (code->length / sizeof (WCHAR) >= RTL_NUMBER_OF (key_name))
		return;

	r_str_printf (key_name, RTL_NUMBER_OF (key_name), L"%.*s", (int)(code->length / sizeof (WCHAR)), code->buffer);

	r_queuedlock_acquireexclusive (&s_blocklist_commit_lock);
	r_config_setboolean (key_name, is_enabled, CFG_SECTION_BLOCKLIST);
	r_queuedlock_releaseexclusive (&s_blocklist_commit_lock);
}

// custom sources are keyed by a hash of the (case-folded) url: adding the same url twice
// yields the same code, which is how duplicates are detected, and the code survives a
// rename of the entry
static BOOLEAN blocklist_custom_makecode (
	_In_ PR_STRINGREF url,
	_Out_writes_ (buffer_length) LPWSTR buffer,
	_In_ ULONG_PTR buffer_length
)
{
	PR_STRING folded;
	ULONG hash;

	folded = r_obj_createstring2 (url);

	if (!folded)
		return FALSE;

	r_str_tolower (&folded->sr);

	hash = r_str_gethash (folded->buffer, FALSE);

	r_obj_dereference (folded);

	r_str_printf (buffer, buffer_length, L"%s%08X", BLOCKLIST_CUSTOM_CODE_PREFIX, hash);

	return TRUE;
}

BOOLEAN blocklist_addcustom (
	_In_ PR_STRINGREF name,
	_In_ PR_STRINGREF url
)
{
	PR_LIST sources;
	PBLOCKLIST_SOURCE source;
	PR_STRING custom_list, new_list, value, file_name;
	PR_STRING old_path = NULL, new_path = NULL;
	R_STRINGREF divider_sr = PR_STRINGREF_INIT (BLOCKLIST_CUSTOM_DIVIDER);
	R_STRINGREF code_sr;
	WCHAR code[64];
	WCHAR key_name[128];
	NTSTATUS status;
	BOOLEAN is_duplicate = FALSE;
	BOOLEAN is_local;

	if (url->length == 0 || url->length / sizeof (WCHAR) > BLOCKLIST_URL_CCH_MAX || name->length / sizeof (WCHAR) > BLOCKLIST_NAME_CCH_MAX)
	{
		r_log (LOG_LEVEL_WARNING, NULL, TEXT (__FUNCTION__), 0, L"Custom source rejected: empty or too long");
		return FALSE;
	}

	is_local = blocklist_islocal (url);

	if (!is_local && !r_str_isstartswith2 (url, L"https://", TRUE) && !r_str_isstartswith2 (url, L"http://", TRUE))
	{
		r_log (LOG_LEVEL_WARNING, NULL, TEXT (__FUNCTION__), 0, L"Custom source rejected: not an http(s) url");
		return FALSE;
	}

	if (is_local && (!r_fs_exists (url) || r_fs_isdirectory (url)))
	{
		r_log (LOG_LEVEL_WARNING, NULL, TEXT (__FUNCTION__), 0, L"Custom source rejected: the file does not exist");
		return FALSE;
	}

	// ";" is the list divider and "=" / newlines would break the ini line; a path may contain
	// spaces, a url may not
	for (ULONG_PTR i = 0; i < url->length / sizeof (WCHAR); i++)
	{
		if (url->buffer[i] == L';' || url->buffer[i] == L'=' || url->buffer[i] < L' ' || (!is_local && url->buffer[i] == L' '))
		{
			r_log (LOG_LEVEL_WARNING, NULL, TEXT (__FUNCTION__), 0, L"Custom source rejected: a character the list cannot store");
			return FALSE;
		}
	}

	for (ULONG_PTR i = 0; i < name->length / sizeof (WCHAR); i++)
	{
		if (name->buffer[i] == L'=' || name->buffer[i] < L' ')
		{
			r_log (LOG_LEVEL_WARNING, NULL, TEXT (__FUNCTION__), 0, L"Custom source rejected: a character the list cannot store");
			return FALSE;
		}
	}

	if (!blocklist_custom_makecode (url, code, RTL_NUMBER_OF (code)))
		return FALSE;

	r_obj_initializestringref (&code_sr, code);

	sources = blocklist_getsources ();

	if (!sources)
		return FALSE;

	for (ULONG_PTR i = 0; i < r_obj_getlistsize (sources); i++)
	{
		source = r_obj_getlistitem (sources, i);

		if (source && (r_str_isequal (&source->code->sr, &code_sr, TRUE) || r_str_isequal (&source->url->sr, url, TRUE)))
		{
			is_duplicate = TRUE;
			break;
		}
	}

	if (!is_duplicate && r_obj_getlistsize (sources) >= BLOCKLIST_MAX_SOURCES)
	{
		r_log (LOG_LEVEL_WARNING, NULL, TEXT (__FUNCTION__), 0, L"Custom source rejected: the list is full");

		r_obj_dereference (sources);
		return FALSE;
	}

	r_obj_dereference (sources);

	// the same file chosen again is how a new version of it gets in: its copy is replaced and
	// the entry stays
	if (is_duplicate && !is_local)
	{
		r_log (LOG_LEVEL_WARNING, NULL, TEXT (__FUNCTION__), 0, L"Custom source rejected: already in the list");
		return FALSE;
	}

	// without a name a file is shown by its file name, a url by itself
	if (name->length)
	{
		value = r_obj_createstring2 (name);
	}
	else if (is_local)
	{
		value = r_path_getbasenamestring (url);
	}
	else
	{
		value = NULL;
	}

	// The list file is named after the source. A local file added again under another name gets
	// the new file name: the copy goes there first, the old one is deleted only after that worked.
	file_name = (!is_duplicate || name->length) ? blocklist_custom_makefilename (code, value ? &value->sr : NULL) : NULL;

	if (is_local)
	{
		old_path = blocklist_getsourcepath (code);

		if (!file_name && old_path)
			file_name = r_path_getbasenamestring (&old_path->sr);

		status = file_name ? blocklist_copylocal (file_name, url) : STATUS_NO_MEMORY;

		if (!NT_SUCCESS (status))
		{
			r_log (LOG_LEVEL_WARNING, NULL, TEXT (__FUNCTION__), status, code);

			SAFE_DELETE_REFERENCE (old_path);
			SAFE_DELETE_REFERENCE (file_name);
			SAFE_DELETE_REFERENCE (value);

			return FALSE;
		}
	}

	r_queuedlock_acquireexclusive (&s_blocklist_commit_lock);

	if (file_name)
	{
		r_str_printf (key_name, RTL_NUMBER_OF (key_name), L"%s" CFG_BLOCKLIST_FILE_SUFFIX, code);
		r_config_setstring (key_name, file_name->buffer, CFG_SECTION_BLOCKLIST);

		r_obj_dereference (file_name);
	}

	if (is_local)
	{
		new_path = blocklist_getsourcepath (code);

		if (old_path && new_path && !r_str_isequal (&old_path->sr, &new_path->sr, TRUE) && r_fs_exists (&old_path->sr))
			r_fs_deletefile (&old_path->sr, NULL);

		SAFE_DELETE_REFERENCE (old_path);
		SAFE_DELETE_REFERENCE (new_path);

		r_str_printf (key_name, RTL_NUMBER_OF (key_name), L"%s" CFG_BLOCKLIST_LASTSUCCESS_SUFFIX, code);
		r_config_setlong64 (key_name, r_unixtime_now (), CFG_SECTION_BLOCKLIST);
	}

	if (is_duplicate)
	{
		if (name->length && value)
		{
			r_str_printf (key_name, RTL_NUMBER_OF (key_name), L"%s" CFG_BLOCKLIST_NAME_SUFFIX, code);
			r_config_setstring (key_name, value->buffer, CFG_SECTION_BLOCKLIST);
		}

		if (value)
			r_obj_dereference (value);

		r_queuedlock_releaseexclusive (&s_blocklist_commit_lock);

		r_log_v (LOG_LEVEL_INFO, NULL, TEXT (__FUNCTION__), 0, L"Local blocklist source copied again: %s", code);

		return TRUE;
	}

	r_str_printf (key_name, RTL_NUMBER_OF (key_name), L"%s" CFG_BLOCKLIST_NAME_SUFFIX, code);
	r_config_setstring (key_name, value ? value->buffer : L"", CFG_SECTION_BLOCKLIST);

	if (value)
		r_obj_dereference (value);

	value = r_obj_createstring2 (url);

	if (!value)
	{
		r_queuedlock_releaseexclusive (&s_blocklist_commit_lock);
		return FALSE;
	}

	r_str_printf (key_name, RTL_NUMBER_OF (key_name), L"%s" CFG_BLOCKLIST_URL_SUFFIX, code);
	r_config_setstring (key_name, value->buffer, CFG_SECTION_BLOCKLIST);

	r_obj_dereference (value);

	r_config_setboolean (code, TRUE, CFG_SECTION_BLOCKLIST);

	custom_list = r_config_getstring (CFG_BLOCKLIST_CUSTOM_LIST, NULL, CFG_SECTION_BLOCKLIST);

	if (custom_list && !r_obj_isstringempty2 (custom_list))
	{
		new_list = r_obj_concatstringrefs (3, &custom_list->sr, &divider_sr, &code_sr);
	}
	else
	{
		new_list = r_obj_createstring2 (&code_sr);
	}

	if (custom_list)
		r_obj_dereference (custom_list);

	if (!new_list)
	{
		r_queuedlock_releaseexclusive (&s_blocklist_commit_lock);
		return FALSE;
	}

	r_config_setstring (CFG_BLOCKLIST_CUSTOM_LIST, new_list->buffer, CFG_SECTION_BLOCKLIST);

	r_obj_dereference (new_list);
	r_queuedlock_releaseexclusive (&s_blocklist_commit_lock);

	r_log_v (LOG_LEVEL_INFO, NULL, TEXT (__FUNCTION__), 0, L"Custom blocklist source added: %s", code);

	return TRUE;
}

BOOLEAN blocklist_removecustom (
	_In_ PR_STRINGREF code
)
{
	static LPCWSTR suffixes[] = {
		CFG_BLOCKLIST_URL_SUFFIX,
		CFG_BLOCKLIST_NAME_SUFFIX,
		CFG_BLOCKLIST_FILE_SUFFIX,
		CFG_BLOCKLIST_RULECOUNT_SUFFIX,
		CFG_BLOCKLIST_SKIPPED_SUFFIX,
		CFG_BLOCKLIST_TRUNCATED_SUFFIX,
		CFG_BLOCKLIST_LASTSUCCESS_SUFFIX,
		L"", // the switch of the source
	};

	PR_STRING custom_list, path;
	R_STRINGBUILDER sb;
	R_STRINGREF remaining, part;
	R_STRINGREF divider_sr = PR_STRINGREF_INIT (BLOCKLIST_CUSTOM_DIVIDER);
	WCHAR key_name[128];
	BOOLEAN is_found = FALSE;

	if (!blocklist_iscustomcode (code))
		return FALSE; // presets cannot be removed, only disabled

	custom_list = r_config_getstring (CFG_BLOCKLIST_CUSTOM_LIST, NULL, CFG_SECTION_BLOCKLIST);

	if (!custom_list)
		return FALSE;

	r_obj_initializestringbuilder (&sb, 0);
	r_obj_initializestringref2 (&remaining, &custom_list->sr);

	while (remaining.length != 0)
	{
		r_str_splitatchar (&remaining, BLOCKLIST_CUSTOM_DIVIDER[0], &part, &remaining);

		if (part.length == 0)
			continue;

		if (r_str_isequal (&part, code, TRUE))
		{
			is_found = TRUE;
			continue;
		}

		if (!r_obj_isstringempty2 (sb.string))
			r_obj_appendstringbuilder2 (&sb, &divider_sr);

		r_obj_appendstringbuilder2 (&sb, &part);
	}

	r_obj_dereference (custom_list);

	custom_list = r_obj_finalstringbuilder (&sb);

	if (!is_found)
	{
		if (custom_list)
			r_obj_dereference (custom_list);

		return FALSE;
	}

	r_queuedlock_acquireexclusive (&s_blocklist_commit_lock);

	// the last one takes the key along
	r_config_setstring (CFG_BLOCKLIST_CUSTOM_LIST, r_obj_getstring (custom_list), CFG_SECTION_BLOCKLIST);

	if (custom_list)
		r_obj_dereference (custom_list);

	r_str_printf (key_name, RTL_NUMBER_OF (key_name), L"%.*s", (int)(code->length / sizeof (WCHAR)), code->buffer);
	path = blocklist_getsourcepath (key_name);

	if (path)
	{
		if (r_fs_exists (&path->sr))
			r_fs_deletefile (&path->sr, NULL);

		r_obj_dereference (path);
	}

	// after blocklist_getsourcepath, which still needed the file name: every key of the source
	// goes, its switch too, so the same url added again starts like a new source
	for (ULONG_PTR i = 0; i < RTL_NUMBER_OF (suffixes); i++)
	{
		r_str_printf (key_name, RTL_NUMBER_OF (key_name), L"%.*s%s", (int)(code->length / sizeof (WCHAR)), code->buffer, suffixes[i]);
		r_config_setstring (key_name, NULL, CFG_SECTION_BLOCKLIST);
	}

	r_str_printf (key_name, RTL_NUMBER_OF (key_name), L"%.*s", (int)(code->length / sizeof (WCHAR)), code->buffer);

	r_queuedlock_releaseexclusive (&s_blocklist_commit_lock);

	r_log_v (LOG_LEVEL_INFO, NULL, TEXT (__FUNCTION__), 0, L"Custom blocklist source removed: %s", key_name);

	return TRUE;
}

VOID blocklist_clearsource (
	_In_ PR_STRINGREF code
)
{
	PR_STRING path;
	WCHAR key_name[128];
	INT code_length;

	if (code->length / sizeof (WCHAR) >= RTL_NUMBER_OF (key_name) - 16)
		return;

	code_length = (INT)(code->length / sizeof (WCHAR));

	r_str_printf (key_name, RTL_NUMBER_OF (key_name), L"%.*s" CFG_BLOCKLIST_RULECOUNT_SUFFIX, code_length, code->buffer);
	r_config_setlong (key_name, 0, CFG_SECTION_BLOCKLIST);

	r_str_printf (key_name, RTL_NUMBER_OF (key_name), L"%.*s" CFG_BLOCKLIST_SKIPPED_SUFFIX, code_length, code->buffer);
	r_config_setlong (key_name, 0, CFG_SECTION_BLOCKLIST);

	r_str_printf (key_name, RTL_NUMBER_OF (key_name), L"%.*s" CFG_BLOCKLIST_TRUNCATED_SUFFIX, code_length, code->buffer);
	r_config_setlong (key_name, 0, CFG_SECTION_BLOCKLIST);

	r_str_printf (key_name, RTL_NUMBER_OF (key_name), L"%.*s" CFG_BLOCKLIST_LASTSUCCESS_SUFFIX, code_length, code->buffer);
	r_config_setlong64 (key_name, 0, CFG_SECTION_BLOCKLIST);

	r_str_printf (key_name, RTL_NUMBER_OF (key_name), L"%.*s", code_length, code->buffer);
	path = blocklist_getsourcepath (key_name);

	if (path)
	{
		if (r_fs_exists (&path->sr))
			r_fs_deletefile (&path->sr, NULL);

		r_obj_dereference (path);
	}

	r_log_v (LOG_LEVEL_INFO, NULL, TEXT (__FUNCTION__), 0, L"Blocklist source reset, cache deleted: %s", key_name);
}

VOID blocklist_keepcustom (
	VOID
)
{
	PR_STRING custom_list, value;
	R_STRINGREF remaining, code_sr;
	WCHAR key_name[128];

	custom_list = r_config_getstring (CFG_BLOCKLIST_CUSTOM_LIST, NULL, CFG_SECTION_BLOCKLIST);

	if (!custom_list)
		return;

	// r_config_setstring writes through to the ini even when the value did not change
	r_config_setstring (CFG_BLOCKLIST_CUSTOM_LIST, custom_list->buffer, CFG_SECTION_BLOCKLIST);

	r_obj_initializestringref2 (&remaining, &custom_list->sr);

	while (remaining.length != 0)
	{
		r_str_splitatchar (&remaining, BLOCKLIST_CUSTOM_DIVIDER[0], &code_sr, &remaining);

		if (code_sr.length == 0)
			continue;

		// same guard as blocklist_getsources: only our own codes become config keys
		if (!blocklist_iscustomcode (&code_sr))
			continue;

		r_str_printf (key_name, RTL_NUMBER_OF (key_name), L"%.*s" CFG_BLOCKLIST_URL_SUFFIX, (int)(code_sr.length / sizeof (WCHAR)), code_sr.buffer);
		value = r_config_getstring (key_name, NULL, CFG_SECTION_BLOCKLIST);

		if (value)
		{
			r_config_setstring (key_name, value->buffer, CFG_SECTION_BLOCKLIST);
			r_obj_dereference (value);
		}

		r_str_printf (key_name, RTL_NUMBER_OF (key_name), L"%.*s" CFG_BLOCKLIST_NAME_SUFFIX, (int)(code_sr.length / sizeof (WCHAR)), code_sr.buffer);
		value = r_config_getstring (key_name, NULL, CFG_SECTION_BLOCKLIST);

		if (value)
		{
			r_config_setstring (key_name, value->buffer, CFG_SECTION_BLOCKLIST);
			r_obj_dereference (value);
		}

		r_str_printf (key_name, RTL_NUMBER_OF (key_name), L"%.*s" CFG_BLOCKLIST_FILE_SUFFIX, (int)(code_sr.length / sizeof (WCHAR)), code_sr.buffer);
		value = r_config_getstring (key_name, NULL, CFG_SECTION_BLOCKLIST);

		if (value)
		{
			r_config_setstring (key_name, value->buffer, CFG_SECTION_BLOCKLIST);
			r_obj_dereference (value);
		}
	}

	r_obj_dereference (custom_list);
}

VOID blocklist_finishreset (
	VOID
)
{
	r_queuedlock_acquireexclusive (&s_blocklist_commit_lock);
	r_config_setlong64 (CFG_BLOCKLIST_LAST_SUCCESS, 0, CFG_SECTION_BLOCKLIST);
	r_config_setlong64 (CFG_BLOCKLIST_LAST_ATTEMPT, 0, CFG_SECTION_BLOCKLIST);
	_InterlockedExchange (&s_blocklist_update_info.is_paused, 0);
	r_queuedlock_releaseexclusive (&s_blocklist_commit_lock);
}

BOOLEAN blocklist_isupdating (
	VOID
)
{
	return _InterlockedCompareExchange (&s_blocklist_update_info.is_paused, 0, 0) || _InterlockedCompareExchange (&s_blocklist_update_info.is_running, 0, 0);
}

_Ret_maybenull_
PITEM_RULE blocklist_getsourcerule (
	_In_ PR_STRINGREF code,
	_Out_opt_ PULONG_PTR rule_idx_ptr
)
{
	PITEM_RULE ptr_rule;
	PITEM_RULE result = NULL;

	if (rule_idx_ptr)
		*rule_idx_ptr = 0;

	r_queuedlock_acquireshared (&lock_rules);

	for (ULONG_PTR i = 0; i < r_obj_getlistsize (g_rules_list); i++)
	{
		ptr_rule = r_obj_getlistitem (g_rules_list, i);

		if (!ptr_rule || ptr_rule->type != DATA_RULE_BLOCKLIST || r_obj_isstringempty (ptr_rule->zone))
			continue;

		if (!r_str_isequal (&ptr_rule->zone->sr, code, TRUE))
			continue;

		result = r_obj_reference (ptr_rule);

		if (rule_idx_ptr)
			*rule_idx_ptr = i;

		break;
	}

	r_queuedlock_releaseshared (&lock_rules);

	return result;
}

BOOLEAN blocklist_isanyenabled (
	VOID
)
{
	PBLOCKLIST_SOURCE source;
	PR_LIST sources;
	BOOLEAN is_enabled = FALSE;

	sources = blocklist_getsources ();

	if (!sources)
		return FALSE;

	for (ULONG_PTR i = 0; i < r_obj_getlistsize (sources); i++)
	{
		source = r_obj_getlistitem (sources, i);

		if (source && source->is_enabled)
		{
			is_enabled = TRUE;
			break;
		}
	}

	r_obj_dereference (sources);

	return is_enabled;
}

static ULONG_PTR blocklist_nextreload (
	VOID
)
{
	if (++s_blocklist_reload_generation == 0)
		++s_blocklist_reload_generation;

	return s_blocklist_reload_generation;
}

ULONG_PTR blocklist_claimreload (
	_In_ ULONG_PTR generation
)
{
	ULONG_PTR claimed = 0;

	r_queuedlock_acquireexclusive (&s_blocklist_commit_lock);

	if (!generation || generation == s_blocklist_reload_generation)
		claimed = blocklist_nextreload ();

	r_queuedlock_releaseexclusive (&s_blocklist_commit_lock);

	return claimed;
}

VOID blocklist_cancelupdate (
	VOID
)
{
	r_queuedlock_acquireexclusive (&s_blocklist_commit_lock);
	blocklist_nextreload ();
	_InterlockedExchange (&s_blocklist_update_info.is_paused, 1);
	_InterlockedExchange (&s_blocklist_update_info.is_cancelled, 1);
	r_queuedlock_releaseexclusive (&s_blocklist_commit_lock);
}

static NTSTATUS NTAPI blocklist_updatethread (
	_In_ PVOID arglist
)
{
	PBLOCKLIST_UPDATE_INFO update_info = arglist;
	PBLOCKLIST_SOURCE source;
	PR_STRING useragent;
	PR_STRING proxy;
	BOOLEAN is_anysuccess = FALSE;

	useragent = r_app_getuseragent ();
	proxy = r_app_getproxyconfiguration ();

	update_info->hsession = r_inet_createsession (useragent, proxy);

	r_obj_dereference (useragent);

	if (proxy)
		r_obj_dereference (proxy);

	if (update_info->hsession && update_info->sources)
	{
		for (ULONG_PTR i = 0; i < r_obj_getlistsize (update_info->sources); i++)
		{
			if (_InterlockedCompareExchange (&update_info->is_cancelled, 0, 0))
				break;

			source = r_obj_getlistitem (update_info->sources, i);

			// a local list has nothing to download; the reload at the end reads its copy again
			if (!source || !source->is_enabled || source->is_local)
				continue;

			if (blocklist_downloadsource (update_info, source))
				is_anysuccess = TRUE;
		}
	}

	if (update_info->hsession)
	{
		r_inet_close (update_info->hsession);
		update_info->hsession = NULL;
	}

	if (update_info->sources)
	{
		r_obj_dereference (update_info->sources);
		update_info->sources = NULL;
	}

	blocklist_finishupdate (is_anysuccess);

	return STATUS_SUCCESS;
}

ULONG_PTR blocklist_finishupdate (
	_In_ BOOLEAN is_anysuccess
)
{
	ULONG_PTR generation = 0;
	BOOLEAN is_cancelled;

	r_queuedlock_acquireexclusive (&s_blocklist_commit_lock);

	is_cancelled = !!_InterlockedCompareExchange (&s_blocklist_update_info.is_cancelled, 0, 0);

	if (is_anysuccess && !is_cancelled)
		r_config_setlong64 (CFG_BLOCKLIST_LAST_SUCCESS, r_unixtime_now (), CFG_SECTION_BLOCKLIST);

	_InterlockedExchange (&s_blocklist_update_info.is_running, 0);

	if (!is_cancelled)
	{
		generation = blocklist_nextreload ();
		events_post (WM_MODEL_BLOCKLIST, MODEL_CHANGE_RESET, generation);
	}

	r_queuedlock_releaseexclusive (&s_blocklist_commit_lock);

	return generation;
}

VOID blocklist_updateasync (
	VOID
)
{
	r_queuedlock_acquireexclusive (&s_blocklist_commit_lock);

	if (blocklist_isupdating ())
	{
		r_queuedlock_releaseexclusive (&s_blocklist_commit_lock);
		return;
	}

	_InterlockedExchange (&s_blocklist_update_info.is_running, 1);
	_InterlockedExchange (&s_blocklist_update_info.is_cancelled, 0);
	s_blocklist_update_info.sources = blocklist_getsources ();

	r_queuedlock_releaseexclusive (&s_blocklist_commit_lock);

	events_post (WM_MODEL_BLOCKLIST, MODEL_CHANGE_CHANGED, 0);

	if (s_blocklist_update_info.hthread)
	{
		NtClose (s_blocklist_update_info.hthread);
		s_blocklist_update_info.hthread = NULL;
	}

	// r_sys_createthread hands back a suspended thread whenever a handle is requested
	if (NT_SUCCESS (r_sys_createthread (&s_blocklist_update_info.hthread, NtCurrentProcess (), &blocklist_updatethread, &s_blocklist_update_info, NULL, L"BlocklistUpdateThread")))
	{
		NtResumeThread (s_blocklist_update_info.hthread, NULL);
	}
	else
	{
		if (s_blocklist_update_info.sources)
		{
			r_obj_dereference (s_blocklist_update_info.sources);
			s_blocklist_update_info.sources = NULL;
		}

		blocklist_finishupdate (FALSE);
	}
}

VOID blocklist_checkschedule (
	_In_ BOOLEAN is_startup
)
{
	LONG64 now, last_success, last_attempt, period;
	LONG interval;

	if (blocklist_isupdating ())
		return;

	interval = r_calc_clamp (r_config_getlong (CFG_BLOCKLIST_UPDATE_INTERVAL, BLOCKLIST_UPDATE_INTERVAL_MANUAL, NULL), BLOCKLIST_UPDATE_INTERVAL_MANUAL, BLOCKLIST_UPDATE_INTERVAL_WEEKLY);

	if (interval == BLOCKLIST_UPDATE_INTERVAL_MANUAL)
		return;

	now = r_unixtime_now ();

	if (interval == BLOCKLIST_UPDATE_INTERVAL_STARTUP)
	{
		if (!is_startup)
			return;
	}
	else
	{
		period = (interval == BLOCKLIST_UPDATE_INTERVAL_WEEKLY) ? (7 * 24 * 60 * 60) : (24 * 60 * 60);

		last_success = r_config_getlong64 (CFG_BLOCKLIST_LAST_SUCCESS, 0, CFG_SECTION_BLOCKLIST);
		last_attempt = r_config_getlong64 (CFG_BLOCKLIST_LAST_ATTEMPT, 0, CFG_SECTION_BLOCKLIST);

		// a clock set back into the past would otherwise postpone the next update by years
		if (last_success > now || last_attempt > now)
		{
			last_success = 0;
			last_attempt = 0;
		}

		if (now - last_success < period)
			return;

		if (now - last_attempt < BLOCKLIST_SCHEDULE_RETRY_SEC)
			return;
	}

	r_config_setlong64 (CFG_BLOCKLIST_LAST_ATTEMPT, now, CFG_SECTION_BLOCKLIST);

	r_log_v (LOG_LEVEL_INFO, NULL, TEXT (__FUNCTION__), 0, L"Scheduled blocklist update started (interval %d, startup %d)", interval, is_startup);

	blocklist_updateasync ();
}

VOID blocklist_startschedule (
	_In_ HWND hwnd
)
{
	SetTimer (hwnd, TIMERID_BLOCKLIST_SCHEDULE, BLOCKLIST_SCHEDULE_POLL_MSEC, NULL);

	SetTimer (hwnd, TIMERID_BLOCKLIST_STARTUP_DELAY, BLOCKLIST_STARTUP_DELAY_MSEC, NULL);
}

BOOLEAN blocklist_ontimer (
	_In_ HWND hwnd,
	_In_ ULONG_PTR timer_id
)
{
	if (timer_id == TIMERID_BLOCKLIST_SCHEDULE)
	{
		blocklist_checkschedule (FALSE);

		return TRUE;
	}

	if (timer_id == TIMERID_BLOCKLIST_STARTUP_DELAY)
	{
		KillTimer (hwnd, TIMERID_BLOCKLIST_STARTUP_DELAY);

		blocklist_checkschedule (TRUE);

		return TRUE;
	}

	return FALSE;
}
