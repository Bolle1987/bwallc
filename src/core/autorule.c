// Copyright (c) 2027 Bolle - https://github.com/Bolle1987

#include "lib/routine.h"
#include "core/autorule.h"
#include "res/resource.h"
#include "app/app_frame.h"
#include "app/messages.h"
#include "core/appinfo.h"
#include "core/apptimer.h"
#include "core/config_keys.h"
#include "core/events.h"
#include "core/model.h"
#include "core/rulesfile.h"
#include "core/state.h"
#include "core/verify.h"
#include "wfp/wfp.h"

#include <authz.h>

#pragma comment(lib, "authz.lib")

LPCWSTR autorule_getpatternstatusname (
	_In_ ENUM_AUTORULE_PATTERN status
)
{
	switch (status)
	{
		case AUTORULE_PATTERN_OK:
			return L"ok";

		case AUTORULE_PATTERN_EMPTY:
			return L"empty";

		case AUTORULE_PATTERN_ENVIRONMENT:
			return L"environment";

		case AUTORULE_PATTERN_RELATIVE:
			return L"relative";

		case AUTORULE_PATTERN_DOTSEGMENT:
			return L"dotsegment";

		case AUTORULE_PATTERN_INVALIDCHAR:
			return L"invalidchar";

		case AUTORULE_PATTERN_TRAILING:
			return L"trailing";

		case AUTORULE_PATTERN_EXTENSION:
			return L"extension";

		case AUTORULE_PATTERN_WILDCARD:
			return L"wildcard";

		case AUTORULE_PATTERN_TOOLONG:
			return L"toolong";
	}

	return L"unknown";
}

FORCEINLINE BOOLEAN autorule_isdriveletter (
	_In_ WCHAR chr
)
{
	return (chr >= L'A' && chr <= L'Z') || (chr >= L'a' && chr <= L'z');
}

FORCEINLINE BOOLEAN autorule_isdriveroot (
	_In_ LPCWSTR buffer,
	_In_ ULONG_PTR length
)
{
	return length >= 3 && autorule_isdriveletter (buffer[0]) && buffer[1] == L':' && buffer[2] == OBJ_NAME_PATH_SEPARATOR;
}

static BOOLEAN autorule_isequalchars (
	_In_reads_ (length) LPCWSTR buffer1,
	_In_reads_ (length) LPCWSTR buffer2,
	_In_ ULONG_PTR length
)
{
	for (ULONG_PTR i = 0; i < length; i++)
	{
		if (buffer1[i] != buffer2[i] && r_str_upper (buffer1[i]) != r_str_upper (buffer2[i]))
			return FALSE;
	}

	return TRUE;
}

// a pattern segment holds at most one "*"
static BOOLEAN autorule_matchsegment (
	_In_reads_ (pattern_length) LPCWSTR pattern,
	_In_ ULONG_PTR pattern_length,
	_In_reads_ (segment_length) LPCWSTR segment,
	_In_ ULONG_PTR segment_length
)
{
	ULONG_PTR prefix_length = SIZE_MAX;
	ULONG_PTR suffix_length;

	for (ULONG_PTR i = 0; i < pattern_length; i++)
	{
		if (pattern[i] == L'*')
		{
			prefix_length = i;
			break;
		}
	}

	if (prefix_length == SIZE_MAX)
		return (pattern_length == segment_length) && autorule_isequalchars (pattern, segment, segment_length);

	suffix_length = pattern_length - prefix_length - 1;

	// "a*a" must not match "a": prefix and suffix may not overlap
	if (segment_length < prefix_length + suffix_length)
		return FALSE;

	if (!autorule_isequalchars (pattern, segment, prefix_length))
		return FALSE;

	return autorule_isequalchars (pattern + prefix_length + 1, segment + segment_length - suffix_length, suffix_length);
}

ENUM_AUTORULE_PATTERN autorule_normalizepattern (
	_In_ PR_STRINGREF pattern,
	_Outptr_result_maybenull_ PR_STRING_PTR out_buffer,
	_Out_opt_ PULONG out_wildcards
)
{
	R_STRINGREF extension_sr = PR_STRINGREF_INIT (L".exe");
	ENUM_AUTORULE_PATTERN result = AUTORULE_PATTERN_OK;
	PR_STRING expanded = NULL;
	PR_STRING normalized = NULL;
	LPWSTR buffer;
	LPWSTR output;
	ULONG_PTR length;
	ULONG_PTR position;
	ULONG_PTR start;
	ULONG_PTR segment_length;
	ULONG_PTR star_position;
	ULONG_PTR out_length;
	ULONG_PTR last_start = 0;
	ULONG_PTR last_length = 0;
	ULONG segments = 0;
	ULONG wildcards = 0;
	ULONG stars;
	WCHAR chr;

	*out_buffer = NULL;

	if (out_wildcards)
		*out_wildcards = 0;

	if (!pattern->length)
		return AUTORULE_PATTERN_EMPTY;

	if (r_str_findchar (pattern, L'%', FALSE) != SIZE_MAX)
	{
		if (!autorule_expandvariables (pattern, &expanded))
			return AUTORULE_PATTERN_ENVIRONMENT;

		// an unknown variable stays as it is
		if (r_str_findchar (&expanded->sr, L'%', FALSE) != SIZE_MAX)
		{
			r_obj_dereference (expanded);

			return AUTORULE_PATTERN_ENVIRONMENT;
		}
	}
	else
	{
		expanded = r_obj_createstring2 (pattern);
	}

	r_str_replacechar (&expanded->sr, L'/', OBJ_NAME_PATH_SEPARATOR);

	buffer = expanded->buffer;
	length = expanded->sr.length / sizeof (WCHAR);

	if (!length)
	{
		result = AUTORULE_PATTERN_EMPTY;
		goto CleanupExit;
	}

	if (length > AUTORULE_PATTERN_CCH_MAX)
	{
		result = AUTORULE_PATTERN_TOOLONG;
		goto CleanupExit;
	}

	// a unc path or "\\?\" starts with a separator and fails here as well
	if (!autorule_isdriveroot (buffer, length))
	{
		result = AUTORULE_PATTERN_RELATIVE;
		goto CleanupExit;
	}

	normalized = r_obj_createstring_ex (NULL, length * sizeof (WCHAR));
	output = normalized->buffer;

	output[0] = r_str_upper (buffer[0]);
	output[1] = L':';
	out_length = 2;

	position = 3;

	while (position <= length)
	{
		start = position;

		while (position < length && buffer[position] != OBJ_NAME_PATH_SEPARATOR)
			position += 1;

		segment_length = position - start;
		position += 1;

		if (!segment_length)
			continue;

		if ((segment_length == 1 && buffer[start] == L'.') || (segment_length == 2 && buffer[start] == L'.' && buffer[start + 1] == L'.'))
		{
			result = AUTORULE_PATTERN_DOTSEGMENT;
			goto CleanupExit;
		}

		stars = 0;

		for (ULONG_PTR i = start; i < start + segment_length; i++)
		{
			chr = buffer[i];

			if (chr == L'*')
			{
				stars += 1;
			}
			else if (chr == L'?')
			{
				result = AUTORULE_PATTERN_WILDCARD;
				goto CleanupExit;
			}
			else if (chr < 0x20 || chr == L':' || chr == L'"' || chr == L'<' || chr == L'>' || chr == L'|')
			{
				result = AUTORULE_PATTERN_INVALIDCHAR;
				goto CleanupExit;
			}
		}

		chr = buffer[start + segment_length - 1];

		// windows strips these when it opens the file, so a pattern would never see them
		if (chr == L'.' || chr == L' ')
		{
			result = AUTORULE_PATTERN_TRAILING;
			goto CleanupExit;
		}

		if (stars > 1 || (stars && segments == 0))
		{
			result = AUTORULE_PATTERN_WILDCARD;
			goto CleanupExit;
		}

		if (stars)
			wildcards += 1;

		segments += 1;

		last_start = out_length + 1;
		last_length = segment_length;

		output[out_length++] = OBJ_NAME_PATH_SEPARATOR;

		RtlCopyMemory (&output[out_length], &buffer[start], segment_length * sizeof (WCHAR));

		out_length += segment_length;
	}

	// a trailing separator leaves the file name out
	if (!segments || buffer[length - 1] == OBJ_NAME_PATH_SEPARATOR)
	{
		result = AUTORULE_PATTERN_EXTENSION;
		goto CleanupExit;
	}

	// the extension is literal, a "*" may only stand before it
	if (last_length < extension_sr.length / sizeof (WCHAR) ||
		!autorule_isequalchars (&output[last_start + last_length - 4], extension_sr.buffer, 4))
	{
		result = AUTORULE_PATTERN_EXTENSION;
		goto CleanupExit;
	}

	star_position = SIZE_MAX;

	for (ULONG_PTR i = 0; i < last_length; i++)
	{
		if (output[last_start + i] == L'*')
			star_position = i;
	}

	if (star_position != SIZE_MAX && star_position >= last_length - 4)
	{
		result = AUTORULE_PATTERN_EXTENSION;
		goto CleanupExit;
	}

	if (wildcards > AUTORULE_WILDCARD_SEGMENTS_MAX)
	{
		result = AUTORULE_PATTERN_WILDCARD;
		goto CleanupExit;
	}

	r_str_setlength (&normalized->sr, out_length * sizeof (WCHAR));

	*out_buffer = normalized;
	normalized = NULL;

	if (out_wildcards)
		*out_wildcards = wildcards;

CleanupExit:

	if (normalized)
		r_obj_dereference (normalized);

	r_obj_dereference (expanded);

	return result;
}

BOOLEAN autorule_matchpath (
	_In_ PR_STRINGREF pattern,
	_In_ PR_STRINGREF path
)
{
	LPCWSTR pattern_buffer;
	LPCWSTR path_buffer;
	ULONG_PTR pattern_length;
	ULONG_PTR path_length;
	ULONG_PTR pattern_pos;
	ULONG_PTR path_pos;
	ULONG_PTR pattern_start;
	ULONG_PTR path_start;
	ULONG_PTR segment_length;

	pattern_buffer = pattern->buffer;
	pattern_length = pattern->length / sizeof (WCHAR);

	path_buffer = path->buffer;
	path_length = path->length / sizeof (WCHAR);

	if (!autorule_isdriveroot (pattern_buffer, pattern_length) || !autorule_isdriveroot (path_buffer, path_length))
		return FALSE;

	if (r_str_upper (pattern_buffer[0]) != r_str_upper (path_buffer[0]))
		return FALSE;

	pattern_pos = 3;
	path_pos = 3;

	while (pattern_pos <= pattern_length && path_pos <= path_length)
	{
		pattern_start = pattern_pos;

		while (pattern_pos < pattern_length && pattern_buffer[pattern_pos] != OBJ_NAME_PATH_SEPARATOR)
			pattern_pos += 1;

		path_start = path_pos;

		while (path_pos < path_length && path_buffer[path_pos] != OBJ_NAME_PATH_SEPARATOR)
		{
			// a path that is not canonical never matches: no alternate data stream, no "/"
			if (path_buffer[path_pos] == L':' || path_buffer[path_pos] == L'/')
				return FALSE;

			path_pos += 1;
		}

		segment_length = path_pos - path_start;

		if (!segment_length)
			return FALSE;

		if ((segment_length == 1 && path_buffer[path_start] == L'.') || (segment_length == 2 && path_buffer[path_start] == L'.' && path_buffer[path_start + 1] == L'.'))
			return FALSE;

		if (!autorule_matchsegment (&pattern_buffer[pattern_start], pattern_pos - pattern_start, &path_buffer[path_start], segment_length))
			return FALSE;

		// both ended in the same step: same number of segments
		if (pattern_pos >= pattern_length && path_pos >= path_length)
			return TRUE;

		pattern_pos += 1;
		path_pos += 1;
	}

	return FALSE;
}

// length in characters of the literal folder part of a normalized pattern: everything
// before the first segment with a "*", or the folder of the file name when there is none
static ULONG_PTR autorule_getprefixlength (
	_In_ PR_STRINGREF pattern
)
{
	ULONG_PTR length;
	ULONG_PTR separator = 2; // "X:"

	length = pattern->length / sizeof (WCHAR);

	for (ULONG_PTR i = 3; i < length; i++)
	{
		if (pattern->buffer[i] == L'*')
			return separator;

		if (pattern->buffer[i] == OBJ_NAME_PATH_SEPARATOR)
			separator = i;
	}

	return separator;
}

// 8.3 names in the literal part ("PROGRA~1") would never match the long image path
static VOID autorule_resolveprefix (
	_Inout_ PR_STRING_PTR pattern
)
{
	WCHAR buffer[0x400];
	PR_STRING prefix;
	PR_STRING new_pattern;
	R_STRINGREF long_sr;
	R_STRINGREF rest_sr;
	ULONG_PTR prefix_length;
	ULONG length;

	prefix_length = autorule_getprefixlength (&(*pattern)->sr);

	prefix = r_obj_createstring_ex ((*pattern)->buffer, prefix_length * sizeof (WCHAR));

	if (r_str_findchar (&prefix->sr, L'~', FALSE) != SIZE_MAX)
	{
		// GetLongPathNameW needs an existing path: the nearest existing parent is resolved,
		// the missing rest stays as written
		while (TRUE)
		{
			length = GetLongPathNameW (prefix->buffer, buffer, RTL_NUMBER_OF (buffer));

			if (length)
				break;

			prefix_length = r_str_findlastchar (&prefix->sr, OBJ_NAME_PATH_SEPARATOR, FALSE);

			if (prefix_length == SIZE_MAX || prefix_length <= 2)
				break;

			r_str_setlength (&prefix->sr, prefix_length * sizeof (WCHAR));
		}

		if (length && length < RTL_NUMBER_OF (buffer) && autorule_isdriveroot (buffer, length))
		{
			long_sr.buffer = buffer;
			long_sr.length = length * sizeof (WCHAR);

			rest_sr.buffer = (*pattern)->buffer + prefix_length;
			rest_sr.length = (*pattern)->sr.length - prefix_length * sizeof (WCHAR);

			new_pattern = r_obj_concatstringrefs (2, &long_sr, &rest_sr);

			r_obj_movereference ((PVOID_PTR)pattern, new_pattern);
		}
	}

	r_obj_dereference (prefix);
}

// An access check as a normal program of this user would get it. bwall classic runs elevated, so its own
// token cannot answer that:
// - elevated through UAC: the linked token, the filtered one the user's other programs run with
//   (all of his groups, Administrators only as deny-only, no privileges beyond the basic ones);
// - no linked token (UAC off, the built-in Administrator, bwall classic not elevated): the own token with
//   Administrators as deny-only and without privileges. Such a user's programs may run elevated
//   anyway; what is asked here is whether a place can be changed without admin rights, by him or
//   by a program of another standard user.
// bwall classic enables backup, restore and take ownership for itself, none of them may count here.
typedef struct AUTORULE_ACCESS
{
	AUTHZ_RESOURCE_MANAGER_HANDLE hmanager;
	AUTHZ_CLIENT_CONTEXT_HANDLE hcontext;
} AUTORULE_ACCESS, *PAUTORULE_ACCESS;

static VOID autorule_deleteaccess (
	_Inout_ PAUTORULE_ACCESS access
)
{
	if (access->hcontext)
	{
		AuthzFreeContext (access->hcontext);
		access->hcontext = NULL;
	}

	if (access->hmanager)
	{
		AuthzFreeResourceManager (access->hmanager);
		access->hmanager = NULL;
	}
}

_Success_ (return)
static BOOLEAN autorule_initaccess (
	_Out_ PAUTORULE_ACCESS access
)
{
	BYTE admin_sid[SECURITY_MAX_SID_SIZE];
	TOKEN_LINKED_TOKEN linked_token = {0};
	TOKEN_ELEVATION_TYPE elevation_type;
	SID_AND_ATTRIBUTES disable_sid;
	HANDLE htoken = NULL;
	HANDLE huser = NULL;
	ULONG return_length;
	ULONG sid_length;
	LUID luid = {0};
	BOOLEAN is_success = FALSE;

	RtlZeroMemory (access, sizeof (AUTORULE_ACCESS));

	if (!OpenProcessToken (NtCurrentProcess (), TOKEN_QUERY | TOKEN_DUPLICATE, &htoken))
		goto CleanupExit;

	if (!GetTokenInformation (htoken, TokenElevationType, &elevation_type, sizeof (elevation_type), &return_length))
		goto CleanupExit;

	if (elevation_type == TokenElevationTypeFull)
	{
		if (!GetTokenInformation (htoken, TokenLinkedToken, &linked_token, sizeof (linked_token), &return_length) || !linked_token.LinkedToken)
			goto CleanupExit;

		huser = linked_token.LinkedToken;
	}
	else
	{
		sid_length = sizeof (admin_sid);

		if (!CreateWellKnownSid (WinBuiltinAdministratorsSid, NULL, admin_sid, &sid_length))
			goto CleanupExit;

		disable_sid.Sid = admin_sid;
		disable_sid.Attributes = 0;

		if (!CreateRestrictedToken (htoken, DISABLE_MAX_PRIVILEGE, 1, &disable_sid, 0, NULL, 0, NULL, &huser))
		{
			huser = NULL;
			goto CleanupExit;
		}
	}

	if (!AuthzInitializeResourceManager (AUTHZ_RM_FLAG_NO_AUDIT, NULL, NULL, NULL, NULL, &access->hmanager))
	{
		access->hmanager = NULL;
		goto CleanupExit;
	}

	if (!AuthzInitializeContextFromToken (0, huser, access->hmanager, NULL, luid, NULL, &access->hcontext))
	{
		access->hcontext = NULL;
		goto CleanupExit;
	}

	is_success = TRUE;

CleanupExit:

	if (!is_success)
		autorule_deleteaccess (access);

	if (huser)
		NtClose (huser);

	if (htoken)
		NtClose (htoken);

	return is_success;
}

static BOOLEAN autorule_istrustedowner (
	_In_ PSID owner
)
{
	// NT SERVICE\TrustedInstaller, S-1-5-80-956008885-3418522649-1831038044-1853292631-2271478464
	static struct
	{
		BYTE revision;
		BYTE sub_authority_count;
		SID_IDENTIFIER_AUTHORITY identifier_authority;
		ULONG sub_authority[6];
	} trustedinstaller_sid = {SID_REVISION, 6, SECURITY_NT_AUTHORITY, {SECURITY_SERVICE_ID_BASE_RID, 956008885, 3418522649, 1831038044, 1853292631, 2271478464}};

	static const WELL_KNOWN_SID_TYPE owner_types[] = {WinLocalSystemSid, WinBuiltinAdministratorsSid};

	BYTE sid_buffer[SECURITY_MAX_SID_SIZE];
	ULONG sid_length;

	if (!owner || !IsValidSid (owner))
		return FALSE;

	if (EqualSid (owner, (PSID)&trustedinstaller_sid))
		return TRUE;

	for (ULONG_PTR i = 0; i < RTL_NUMBER_OF (owner_types); i++)
	{
		sid_length = sizeof (sid_buffer);

		if (CreateWellKnownSid (owner_types[i], NULL, sid_buffer, &sid_length) && EqualSid (owner, sid_buffer))
			return TRUE;
	}

	return FALSE;
}

// The rights the allow entries of dacl give to anyone but SYSTEM, Administrators, TrustedInstaller
// and the placeholders CREATOR OWNER and OWNER RIGHTS (the owner is checked on its own): other
// users, service SIDs, app containers (ALL APPLICATION PACKAGES), which the access check for the
// user does not see. Entries that only pass down to children do not count; an allow entry of a
// type not read here counts as all rights.
static ACCESS_MASK autorule_getotheraccess (
	_In_opt_ PACL dacl
)
{
	static const WELL_KNOWN_SID_TYPE placeholder_types[] = {WinCreatorOwnerSid, WinCreatorOwnerRightsSid};

	GENERIC_MAPPING mapping = {FILE_GENERIC_READ, FILE_GENERIC_WRITE, FILE_GENERIC_EXECUTE, FILE_ALL_ACCESS};
	BYTE sid_buffer[SECURITY_MAX_SID_SIZE];
	PACE_HEADER ace_header;
	ACCESS_MASK result = 0;
	ACCESS_MASK mask;
	ULONG sid_length;
	PSID sid;
	BOOLEAN is_trusted;

	// no dacl: everyone has every right
	if (!dacl)
		return FILE_ALL_ACCESS;

	for (ULONG i = 0; i < dacl->AceCount; i++)
	{
		if (!GetAce (dacl, i, (PVOID_PTR)&ace_header))
			return FILE_ALL_ACCESS;

		if (ace_header->AceFlags & INHERIT_ONLY_ACE)
			continue;

		switch (ace_header->AceType)
		{
			case ACCESS_DENIED_ACE_TYPE:
			case ACCESS_DENIED_CALLBACK_ACE_TYPE:
			case ACCESS_DENIED_OBJECT_ACE_TYPE:
			case ACCESS_DENIED_CALLBACK_OBJECT_ACE_TYPE:
			{
				continue;
			}

			case ACCESS_ALLOWED_ACE_TYPE:
			case ACCESS_ALLOWED_CALLBACK_ACE_TYPE:
			{
				// both start with the header, the mask and the sid
				mask = ((PACCESS_ALLOWED_ACE)ace_header)->Mask;
				sid = &((PACCESS_ALLOWED_ACE)ace_header)->SidStart;

				break;
			}

			default:
			{
				return FILE_ALL_ACCESS;
			}
		}

		if (!IsValidSid (sid))
			return FILE_ALL_ACCESS;

		is_trusted = autorule_istrustedowner (sid);

		for (ULONG_PTR j = 0; j < RTL_NUMBER_OF (placeholder_types) && !is_trusted; j++)
		{
			sid_length = sizeof (sid_buffer);

			if (CreateWellKnownSid (placeholder_types[j], NULL, sid_buffer, &sid_length) && EqualSid (sid, sid_buffer))
				is_trusted = TRUE;
		}

		if (is_trusted)
			continue;

		MapGenericMask (&mask, &mapping);

		result |= mask;
	}

	return result;
}

// The security descriptor is read through a handle with backup semantics, so folders bwall classic
// itself may not open for reading (WindowsApps) can be checked as well.
_Success_ (return)
static BOOLEAN autorule_getaccess (
	_In_ PAUTORULE_ACCESS access,
	_In_ LPCWSTR path,
	_Out_ PACCESS_MASK granted_access,
	_Out_opt_ PACCESS_MASK other_access,
	_Out_ PBOOLEAN is_trustedowner
)
{
	PSECURITY_DESCRIPTOR security_descriptor = NULL;
	AUTHZ_ACCESS_REQUEST request = {0};
	AUTHZ_ACCESS_REPLY reply = {0};
	ACCESS_MASK granted = 0;
	PSID owner = NULL;
	PACL dacl = NULL;
	HANDLE hfile;
	ULONG error = ERROR_SUCCESS;
	BOOLEAN is_success = FALSE;

	*granted_access = 0;
	*is_trustedowner = FALSE;

	if (other_access)
		*other_access = 0;

	hfile = CreateFileW (path, READ_CONTROL, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, NULL);

	if (hfile == INVALID_HANDLE_VALUE)
		return FALSE;

	if (GetSecurityInfo (hfile, SE_FILE_OBJECT, OWNER_SECURITY_INFORMATION | GROUP_SECURITY_INFORMATION | DACL_SECURITY_INFORMATION, &owner, NULL, &dacl, NULL, &security_descriptor) != ERROR_SUCCESS)
	{
		security_descriptor = NULL;
		goto CleanupExit;
	}

	request.DesiredAccess = MAXIMUM_ALLOWED;

	reply.ResultListLength = 1;
	reply.GrantedAccessMask = &granted;
	reply.Error = &error;

	if (!AuthzAccessCheck (0, access->hcontext, &request, NULL, security_descriptor, NULL, 0, &reply, NULL))
		goto CleanupExit;

	// with nothing granted the reply says access denied, that is an answer as well
	*granted_access = (error == ERROR_SUCCESS) ? granted : 0;
	*is_trustedowner = autorule_istrustedowner (owner);

	if (other_access)
		*other_access = autorule_getotheraccess (dacl);

	is_success = TRUE;

CleanupExit:

	NtClose (hfile);

	if (security_descriptor)
		LocalFree (security_descriptor);

	return is_success;
}

// the most existing folders autorule_isuserwritable follows below "*" segments
#define AUTORULE_WRITABLE_FOLDERS_MAX 1024

// the rights on a folder that let the user put a file into it (on a folder the two data bits are
// FILE_ADD_FILE and FILE_ADD_SUBDIRECTORY), move it away (DELETE) or grant himself the rest
#define AUTORULE_WRITABLE_RIGHTS (FILE_WRITE_DATA | FILE_APPEND_DATA | DELETE | WRITE_DAC | WRITE_OWNER)

// the rights nobody but SYSTEM, Administrators and TrustedInstaller may have anywhere on the way to
// a program a publisher alone allows: adding, deleting or renaming files and folders, changing
// permissions or the owner
#define AUTORULE_PROTECTED_DENIED (FILE_ADD_FILE | FILE_ADD_SUBDIRECTORY | FILE_DELETE_CHILD | DELETE | WRITE_DAC | WRITE_OWNER)

// the same for the drive root, where users may create folders of their own: deleting or renaming
// what lies below it, changing its permissions or owner
#define AUTORULE_PROTECTED_DRIVE_DENIED (FILE_DELETE_CHILD | WRITE_DAC | WRITE_OWNER)

// the rights on a folder above that let the user move the folder below it aside: deleting or
// renaming a child, renaming the folder itself, or granting himself either
#define AUTORULE_MOVABLE_RIGHTS (FILE_DELETE_CHILD | DELETE | WRITE_DAC | WRITE_OWNER)

// rights of anyone but the administrators: classic may run under an account of its own, whose rights say
// nothing about the user at the screen
_Success_ (return)
static BOOLEAN autorule_getwritableaccess (
	_In_ PAUTORULE_ACCESS access,
	_In_ LPCWSTR path,
	_Out_ PACCESS_MASK writable
)
{
	ACCESS_MASK granted;
	ACCESS_MASK other;
	BOOLEAN is_trustedowner;

	*writable = 0;

	if (!autorule_getaccess (access, path, &granted, &other, &is_trustedowner))
		return FALSE;

	*writable = granted | other | (is_trustedowner ? 0 : WRITE_DAC);

	return TRUE;
}

// "X:" is the drive root; a check that cannot be made counts as having the rights
static BOOLEAN autorule_hasfolderrights (
	_In_ PAUTORULE_ACCESS access,
	_In_ PR_STRINGREF folder,
	_In_ ACCESS_MASK rights
)
{
	R_STRINGREF separator_sr = PR_STRINGREF_INIT (L"\\");
	ACCESS_MASK writable;
	PR_STRING path;
	BOOLEAN is_granted = TRUE;

	// "X:" needs its separator back to name the root
	if (folder->length == 2 * sizeof (WCHAR))
	{
		path = r_obj_concatstringrefs (2, folder, &separator_sr);
	}
	else
	{
		path = r_obj_createstring2 (folder);
	}

	if (autorule_getwritableaccess (access, path->buffer, &writable))
		is_granted = ((writable & rights) != 0);

	r_obj_dereference (path);

	return is_granted;
}

// whether the user of access may put a file into folder ("X:" is the drive root) or make himself
// that right, or move the folder away. Any folder above that he may rename, or whose rights or
// owner he may change, lets him move the whole tree aside and build another in its place, as may
// deleting a child of its parent. The drive root stays put; only deleting below it or taking it
// over counts (AUTORULE_PROTECTED_DRIVE_DENIED). A check that cannot be made counts as writable.
static BOOLEAN autorule_iswritablefolder (
	_In_ PAUTORULE_ACCESS access,
	_In_ PR_STRINGREF folder
)
{
	R_STRINGREF current_sr;
	R_STRINGREF parent_sr;
	ULONG_PTR length;

	if (autorule_hasfolderrights (access, folder, AUTORULE_WRITABLE_RIGHTS))
		return TRUE;

	r_obj_initializestringref2 (&current_sr, folder);

	while (TRUE)
	{
		length = r_str_findlastchar (&current_sr, OBJ_NAME_PATH_SEPARATOR, FALSE);

		if (length == SIZE_MAX)
			break;

		parent_sr.buffer = current_sr.buffer;
		parent_sr.length = length * sizeof (WCHAR);

		if (parent_sr.length == 2 * sizeof (WCHAR))
			return autorule_hasfolderrights (access, &parent_sr, AUTORULE_PROTECTED_DRIVE_DENIED);

		if (autorule_hasfolderrights (access, &parent_sr, AUTORULE_MOVABLE_RIGHTS))
			return TRUE;

		current_sr = parent_sr;
	}

	return FALSE;
}

// When file attributes identify a non-directory, treat reparse points and failed access checks as
// writable. Missing or unreadable attributes leave the decision to the folder checks.
static BOOLEAN autorule_iswritablefile (
	_In_ PAUTORULE_ACCESS access,
	_In_ PR_STRINGREF folder,
	_In_ PR_STRINGREF file
)
{
	R_STRINGREF separator_sr = PR_STRINGREF_INIT (L"\\");
	ACCESS_MASK writable;
	PR_STRING path;
	ULONG attributes;
	BOOLEAN is_writable = FALSE;

	path = r_obj_concatstringrefs (3, folder, &separator_sr, file);

	attributes = GetFileAttributesW (path->buffer);

	if (attributes != INVALID_FILE_ATTRIBUTES && !(attributes & FILE_ATTRIBUTE_DIRECTORY))
	{
		if ((attributes & FILE_ATTRIBUTE_REPARSE_POINT) || !autorule_getwritableaccess (access, path->buffer, &writable))
		{
			is_writable = TRUE;
		}
		else
		{
			is_writable = ((writable & (FILE_WRITE_DATA | FILE_APPEND_DATA | WRITE_DAC | WRITE_OWNER)) != 0);
		}
	}

	r_obj_dereference (path);

	return is_writable;
}

// Whether the user could create a file in folder followed by the folder segments in rest, or
// change the existing file there (file NULL when the name has a "*"): the nearest existing
// folder on the way decides; at a "*" segment the folder above it (a new folder the segment
// matches) and every existing folder the segment matches. The file only counts where every
// folder segment exists. folder exists, "X:" at the start. budget limits the folders followed
// below "*" segments; beyond it the pattern counts as writable.
static BOOLEAN autorule_iswritablebelow (
	_In_ PAUTORULE_ACCESS access,
	_In_ PR_STRINGREF folder,
	_In_ PR_STRINGREF rest,
	_In_opt_ PR_STRINGREF file,
	_Inout_ PULONG budget
)
{
	R_STRINGREF separator_sr = PR_STRINGREF_INIT (L"\\");
	R_STRINGREF prefix_sr = PR_STRINGREF_INIT (L"\\\\?\\");
	R_STRINGREF mask_sr = PR_STRINGREF_INIT (L"\\*");
	R_STRINGREF remaining_sr;
	R_STRINGREF segment_sr;
	R_STRINGREF name_sr;
	WIN32_FIND_DATAW find_data;
	PR_STRING current;
	PR_STRING search_path;
	PR_STRING path;
	HANDLE hfind;
	ULONG attributes;
	BOOLEAN is_writable;
	BOOLEAN is_complete = TRUE;

	current = r_obj_createstring2 (folder);
	remaining_sr = *rest;

	while (remaining_sr.length)
	{
		// the last segment leaves remaining_sr empty
		r_str_splitatchar (&remaining_sr, OBJ_NAME_PATH_SEPARATOR, &segment_sr, &remaining_sr);

		if (r_str_findchar (&segment_sr, L'*', FALSE) == SIZE_MAX)
		{
			path = r_obj_concatstringrefs (3, &current->sr, &separator_sr, &segment_sr);

			attributes = GetFileAttributesW (path->buffer);

			if (attributes == INVALID_FILE_ATTRIBUTES || !(attributes & FILE_ATTRIBUTE_DIRECTORY))
			{
				r_obj_dereference (path);

				is_complete = FALSE;

				break;
			}

			// a junction or link on the way: its target is not what the pattern names, and the
			// rights checked would be those of the target
			if (attributes & FILE_ATTRIBUTE_REPARSE_POINT)
			{
				r_obj_dereference (path);
				r_obj_dereference (current);

				return TRUE;
			}

			r_obj_movereference ((PVOID_PTR)&current, path);

			continue;
		}

		is_writable = autorule_iswritablefolder (access, &current->sr);

		if (!is_writable)
		{
			// "\\?\" lifts MAX_PATH
			search_path = r_obj_concatstringrefs (3, &prefix_sr, &current->sr, &mask_sr);

			hfind = FindFirstFileExW (search_path->buffer, FindExInfoBasic, &find_data, FindExSearchNameMatch, NULL, FIND_FIRST_EX_LARGE_FETCH);

			r_obj_dereference (search_path);

			if (hfind == INVALID_HANDLE_VALUE)
			{
				is_writable = TRUE;
			}
			else
			{
				do
				{
					if (!(find_data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || (find_data.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT))
						continue;

					r_obj_initializestringref (&name_sr, find_data.cFileName);

					if (r_str_isequal2 (&name_sr, L".", FALSE) || r_str_isequal2 (&name_sr, L"..", FALSE))
						continue;

					if (!autorule_matchsegment (segment_sr.buffer, segment_sr.length / sizeof (WCHAR), name_sr.buffer, name_sr.length / sizeof (WCHAR)))
						continue;

					if (!*budget)
					{
						is_writable = TRUE;
						break;
					}

					*budget -= 1;

					path = r_obj_concatstringrefs (3, &current->sr, &separator_sr, &name_sr);

					is_writable = autorule_iswritablebelow (access, &path->sr, &remaining_sr, file, budget);

					r_obj_dereference (path);

					if (is_writable)
						break;
				}
				while (FindNextFileW (hfind, &find_data));

				FindClose (hfind);
			}
		}

		r_obj_dereference (current);

		return is_writable;
	}

	is_writable = autorule_iswritablefolder (access, &current->sr);

	if (!is_writable && is_complete && file)
		is_writable = autorule_iswritablefile (access, &current->sr, file);

	r_obj_dereference (current);

	return is_writable;
}

// below a "*" segment every existing folder it matches counts ("C:\Users\*\AppData\..." is
// writable through the user's own profile); a failed access check counts as writable
static BOOLEAN autorule_isuserwritable (
	_In_ PR_STRINGREF pattern
)
{
	AUTORULE_ACCESS access;
	R_STRINGREF folder_sr;
	R_STRINGREF rest_sr;
	R_STRINGREF file_sr;
	ULONG_PTR length;
	ULONG budget = AUTORULE_WRITABLE_FOLDERS_MAX;
	BOOLEAN is_writable;

	if (!autorule_initaccess (&access))
		return TRUE;

	folder_sr.buffer = pattern->buffer;
	folder_sr.length = 2 * sizeof (WCHAR);

	// the folder segments after "X:\" and the file name after them
	length = r_str_findlastchar (pattern, OBJ_NAME_PATH_SEPARATOR, FALSE);

	rest_sr.buffer = pattern->buffer + 3;
	rest_sr.length = (length != SIZE_MAX && length > 3) ? (length - 3) * sizeof (WCHAR) : 0;

	file_sr.buffer = pattern->buffer + ((length != SIZE_MAX) ? length + 1 : 0);
	file_sr.length = pattern->length - (ULONG_PTR)((PBYTE)file_sr.buffer - (PBYTE)pattern->buffer);

	is_writable = autorule_iswritablebelow (&access, &folder_sr, &rest_sr, (file_sr.length && r_str_findchar (&file_sr, L'*', FALSE) == SIZE_MAX) ? &file_sr : NULL, &budget);

	autorule_deleteaccess (&access);

	return is_writable;
}

// "X:\folder\file" without empty, "." or ".." segments and without "/" or ":" after the drive:
// the form of the image path the kernel reports
static BOOLEAN autorule_iscanonicalpath (
	_In_ PR_STRINGREF path
)
{
	LPCWSTR buffer;
	ULONG_PTR length;
	ULONG_PTR start = 3;
	ULONG_PTR segment_length;

	buffer = path->buffer;
	length = path->length / sizeof (WCHAR);

	if (length < 4 || !autorule_isdriveroot (buffer, length))
		return FALSE;

	for (ULONG_PTR i = 3; i <= length; i++)
	{
		if (i < length && buffer[i] != OBJ_NAME_PATH_SEPARATOR)
		{
			if (buffer[i] == L':' || buffer[i] == L'/')
				return FALSE;

			continue;
		}

		segment_length = i - start;

		if (!segment_length)
			return FALSE;

		if ((segment_length == 1 && buffer[start] == L'.') || (segment_length == 2 && buffer[start] == L'.' && buffer[start + 1] == L'.'))
			return FALSE;

		start = i + 1;
	}

	return TRUE;
}

// A folder of the system configuration as HKLM has it (the process environment is not asked, a
// program could have started bwall classic with any %ProgramFiles%): REG_SZ only, "X:\folder" without a
// trailing separator, in the canonical form of an image path. NULL otherwise.
_Ret_maybenull_
static PR_STRING autorule_getrootfolder (
	_In_ HANDLE hkey,
	_In_ LPWSTR value_name
)
{
	PR_STRING value = NULL;
	ULONG_PTR length;
	ULONG type = 0;

	if (!NT_SUCCESS (r_reg_querystring (hkey, value_name, &value, &type)) || !value)
		return NULL;

	length = r_str_getlength2 (&value->sr);

	while (length > 3 && value->buffer[length - 1] == OBJ_NAME_PATH_SEPARATOR)
		length -= 1;

	r_str_setlength (&value->sr, length * sizeof (WCHAR));

	if (type != REG_SZ || length <= 3 || !autorule_iscanonicalpath (&value->sr))
	{
		r_obj_dereference (value);

		return NULL;
	}

	return value;
}

// The system folders a pattern may name. A program that starts bwall classic chooses its environment and
// could point these variables anywhere, so their values come from HKLM (REG_SZ, or REG_EXPAND_SZ
// starting with %SystemDrive% or %SystemRoot% as Windows writes it) or, without a key, from the
// Windows folder the system reports.
typedef struct AUTORULE_SYSTEM_VARIABLE
{
	LPCWSTR name;
	LPCWSTR key;
	LPCWSTR value;
	BOOLEAN is_drive; // only the drive of the Windows folder ("C:")
} AUTORULE_SYSTEM_VARIABLE, *PAUTORULE_SYSTEM_VARIABLE;

#define AUTORULE_KEY_CURRENTVERSION L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion"
#define AUTORULE_KEY_PROFILELIST L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\ProfileList"

static const AUTORULE_SYSTEM_VARIABLE s_autorule_systemvariables[] = {
	{L"ProgramFiles", AUTORULE_KEY_CURRENTVERSION, L"ProgramFilesDir", FALSE},
	{L"ProgramFiles(x86)", AUTORULE_KEY_CURRENTVERSION, L"ProgramFilesDir (x86)", FALSE},
	{L"ProgramW6432", AUTORULE_KEY_CURRENTVERSION, L"ProgramW6432Dir", FALSE},
	{L"CommonProgramFiles", AUTORULE_KEY_CURRENTVERSION, L"CommonFilesDir", FALSE},
	{L"CommonProgramFiles(x86)", AUTORULE_KEY_CURRENTVERSION, L"CommonFilesDir (x86)", FALSE},
	{L"CommonProgramW6432", AUTORULE_KEY_CURRENTVERSION, L"CommonW6432Dir", FALSE},
	{L"ProgramData", AUTORULE_KEY_PROFILELIST, L"ProgramData", FALSE},
	{L"ALLUSERSPROFILE", AUTORULE_KEY_PROFILELIST, L"ProgramData", FALSE},
	{L"PUBLIC", AUTORULE_KEY_PROFILELIST, L"Public", FALSE},
	{L"SystemRoot", NULL, NULL, FALSE},
	{L"windir", NULL, NULL, FALSE},
	{L"SystemDrive", NULL, NULL, TRUE},
};

// the Windows folder as the system reports it (not %SystemRoot%), NULL when it is not canonical
_Ret_maybenull_
static PR_STRING autorule_getwindowsfolder ()
{
	WCHAR buffer[MAX_PATH];
	PR_STRING string;
	ULONG length;

	length = GetSystemWindowsDirectoryW (buffer, RTL_NUMBER_OF (buffer));

	if (!length || length >= RTL_NUMBER_OF (buffer))
		return NULL;

	string = r_obj_createstring_ex (buffer, length * sizeof (WCHAR));

	if (!autorule_iscanonicalpath (&string->sr))
	{
		r_obj_dereference (string);

		return NULL;
	}

	return string;
}

// the folder of a system variable, "X:\folder" without a trailing separator ("X:" for is_drive),
// NULL when it cannot be read
_Ret_maybenull_
static PR_STRING autorule_getsystemfolder (
	_In_ const AUTORULE_SYSTEM_VARIABLE *variable
)
{
	static const LPCWSTR prefixes[] = {L"%SystemDrive%", L"%SystemRoot%"};

	WCHAR buffer[0x200];
	R_STRINGREF first_sr;
	R_STRINGREF rest_sr;
	PR_STRING windows_folder;
	PR_STRING result = NULL;
	ULONG_PTR prefix_length;
	ULONG_PTR length;
	ULONG size;
	ULONG type = REG_NONE;

	windows_folder = autorule_getwindowsfolder ();

	if (!windows_folder)
		return NULL;

	if (!variable->key)
	{
		if (variable->is_drive)
			r_str_setlength (&windows_folder->sr, 2 * sizeof (WCHAR));

		return windows_folder;
	}

	size = sizeof (buffer);

	if (RegGetValueW (HKEY_LOCAL_MACHINE, variable->key, variable->value, RRF_RT_REG_SZ | RRF_RT_REG_EXPAND_SZ | RRF_NOEXPAND, &type, buffer, &size) != ERROR_SUCCESS)
		goto CleanupExit;

	r_obj_initializestringref (&rest_sr, buffer);

	first_sr.buffer = NULL;
	first_sr.length = 0;

	if (type == REG_EXPAND_SZ)
	{
		for (ULONG_PTR i = 0; i < RTL_NUMBER_OF (prefixes); i++)
		{
			prefix_length = wcslen (prefixes[i]);

			if (rest_sr.length / sizeof (WCHAR) < prefix_length || _wcsnicmp (buffer, prefixes[i], prefix_length) != 0)
				continue;

			// "%SystemDrive%" the drive only, "%SystemRoot%" the whole folder
			first_sr = windows_folder->sr;

			if (i == 0)
				first_sr.length = 2 * sizeof (WCHAR);

			r_str_skiplength (&rest_sr, prefix_length * sizeof (WCHAR));

			break;
		}
	}

	result = r_obj_concatstringrefs (2, &first_sr, &rest_sr);

	length = r_str_getlength2 (&result->sr);

	while (length > 3 && result->buffer[length - 1] == OBJ_NAME_PATH_SEPARATOR)
		length -= 1;

	r_str_setlength (&result->sr, length * sizeof (WCHAR));

	// any other variable, a relative or a drive root value is not taken
	if (length <= 3 || r_str_findchar (&result->sr, L'%', FALSE) != SIZE_MAX || !autorule_iscanonicalpath (&result->sr))
		r_obj_clearreference ((PVOID_PTR)&result);

CleanupExit:

	r_obj_dereference (windows_folder);

	return result;
}

_Success_ (return)
BOOLEAN autorule_expandvariables (
	_In_ PR_STRINGREF string,
	_Outptr_ PR_STRING_PTR out_buffer
)
{
	R_STRINGBUILDER sb;
	R_STRINGREF variable_sr;
	R_STRINGREF name_sr;
	PR_STRING value;
	LPWSTR buffer;
	ULONG_PTR length;
	ULONG_PTR position = 0;
	ULONG_PTR start;
	ULONG_PTR end;
	BOOLEAN is_system;

	*out_buffer = NULL;

	buffer = string->buffer;
	length = string->length / sizeof (WCHAR);

	r_obj_initializestringbuilder (&sb, string->length);

	while (position < length)
	{
		start = position;

		while (position < length && buffer[position] != L'%')
			position += 1;

		if (position > start)
			r_obj_appendstringbuilder_ex (&sb, &buffer[start], (position - start) * sizeof (WCHAR));

		if (position >= length)
			break;

		end = position + 1;

		while (end < length && buffer[end] != L'%')
			end += 1;

		// a "%" without a closing one stays text
		if (end >= length)
		{
			r_obj_appendstringbuilder_ex (&sb, &buffer[position], (length - position) * sizeof (WCHAR));
			break;
		}

		variable_sr.buffer = &buffer[position];
		variable_sr.length = (end - position + 1) * sizeof (WCHAR);

		name_sr.buffer = &buffer[position + 1];
		name_sr.length = (end - position - 1) * sizeof (WCHAR);

		value = NULL;
		is_system = FALSE;

		for (ULONG_PTR i = 0; i < RTL_NUMBER_OF (s_autorule_systemvariables); i++)
		{
			if (r_str_isequal2 (&name_sr, (LPWSTR)s_autorule_systemvariables[i].name, TRUE))
			{
				value = autorule_getsystemfolder (&s_autorule_systemvariables[i]);
				is_system = TRUE;

				break;
			}
		}

		// any other variable on its own, so no value is expanded a second time
		if (!is_system)
		{
			if (!NT_SUCCESS (r_str_environmentexpandstring (NULL, &variable_sr, &value)))
				value = NULL;
		}

		if (!value)
		{
			r_obj_deletestringbuilder (&sb);

			return FALSE;
		}

		r_obj_appendstringbuilder2 (&sb, &value->sr);

		r_obj_dereference (value);

		position = end + 1;
	}

	*out_buffer = r_obj_reference (r_obj_finalstringbuilder (&sb));

	r_obj_deletestringbuilder (&sb);

	return TRUE;
}

PR_STRING autorule_unexpandpath (
	_In_ PR_STRING path
)
{
	static LPCWSTR variables[] = {
		L"%TEMP%",
		L"%LOCALAPPDATA%",
		L"%APPDATA%",
		L"%ProgramData%",
		L"%ProgramFiles(x86)%",
		L"%ProgramFiles%",
		L"%USERPROFILE%",
		L"%SystemRoot%",
	};

	WCHAR buffer[0x400];
	R_STRINGREF variable_sr;
	R_STRINGREF rest_sr;
	R_STRINGREF path_sr;
	R_STRINGREF value_sr;
	PR_STRING value;
	LPCWSTR best_variable = NULL;
	ULONG_PTR best_length = 0;
	ULONG_PTR path_length;
	ULONG_PTR length;
	ULONG long_length;

	path_length = r_str_getlength2 (&path->sr);

	for (ULONG_PTR i = 0; i < RTL_NUMBER_OF (variables); i++)
	{
		r_obj_initializestringref (&variable_sr, (LPWSTR)variables[i]);

		value = NULL;

		if (!autorule_expandvariables (&variable_sr, &value))
			continue;

		// an unknown variable stays as it is
		if (r_str_findchar (&value->sr, L'%', FALSE) != SIZE_MAX)
		{
			r_obj_dereference (value);
			continue;
		}

		long_length = GetLongPathNameW (value->buffer, buffer, RTL_NUMBER_OF (buffer));

		if (long_length && long_length < RTL_NUMBER_OF (buffer))
			r_obj_movereference ((PVOID_PTR)&value, r_obj_createstring (buffer));

		length = r_str_getlength2 (&value->sr);

		while (length && value->buffer[length - 1] == OBJ_NAME_PATH_SEPARATOR)
			length -= 1;

		if (length > 3 && length > best_length && length < path_length && path->buffer[length] == OBJ_NAME_PATH_SEPARATOR)
		{
			// not _wcsnicmp: in the C locale it folds only A-Z, a user folder may have an umlaut
			r_obj_initializestringref_ex (&path_sr, path->buffer, length * sizeof (WCHAR));
			r_obj_initializestringref_ex (&value_sr, value->buffer, length * sizeof (WCHAR));

			if (r_str_isequal (&path_sr, &value_sr, TRUE))
			{
				best_variable = variables[i];
				best_length = length;
			}
		}

		r_obj_dereference (value);
	}

	if (!best_variable)
		return r_obj_reference (path);

	r_obj_initializestringref (&variable_sr, (LPWSTR)best_variable);

	rest_sr.buffer = path->buffer + best_length;
	rest_sr.length = path->sr.length - best_length * sizeof (WCHAR);

	return r_obj_concatstringrefs (2, &variable_sr, &rest_sr);
}

// The length (characters) of the protected root path lies below, 0 for none: the Program Files
// folders (x64/ARM64, x86 and Arm) and the folder the store installs to, as HKLM names them.
static ULONG_PTR autorule_getprotectedroot (
	_In_ PR_STRINGREF path
)
{
	static struct
	{
		LPWSTR key;
		LPWSTR value;
	} roots[] = {
		{L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion", L"ProgramFilesDir"},
		{L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion", L"ProgramFilesDir (x86)"},
		{L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion", L"ProgramFilesDir (Arm)"},
		{L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Appx", L"PackageRoot"},
	};

	PR_STRING root;
	HANDLE hkey;
	ULONG_PTR path_length;
	ULONG_PTR length;
	ULONG_PTR result = 0;

	path_length = path->length / sizeof (WCHAR);

	for (ULONG_PTR i = 0; i < RTL_NUMBER_OF (roots) && !result; i++)
	{
		if (!NT_SUCCESS (r_reg_openkey (HKEY_LOCAL_MACHINE, roots[i].key, 0, KEY_READ, &hkey)))
			continue;

		root = autorule_getrootfolder (hkey, roots[i].value);

		NtClose (hkey);

		if (!root)
			continue;

		length = r_str_getlength2 (&root->sr);

		if (path_length > length + 1 && path->buffer[length] == OBJ_NAME_PATH_SEPARATOR && autorule_isequalchars (path->buffer, root->buffer, length))
			result = length;

		r_obj_dereference (root);
	}

	return result;
}

BOOLEAN autorule_isprotectedplace (
	_In_ PR_STRINGREF path
)
{
	AUTORULE_ACCESS access;
	ACCESS_MASK granted;
	ACCESS_MASK other;
	PR_STRING string;
	ULONG_PTR length;
	BOOLEAN is_trustedowner;
	BOOLEAN is_protected = FALSE;

	if (!autorule_iscanonicalpath (path))
		return FALSE;

	if (!autorule_getprotectedroot (path))
		return FALSE;

	if (!autorule_initaccess (&access))
		return FALSE;

	// shortened in place from the file up to the folder below the drive root
	string = r_obj_createstring2 (path);

	length = r_str_getlength2 (&string->sr);

	while (TRUE)
	{
		string->buffer[length] = UNICODE_NULL;

		if (!autorule_getaccess (&access, string->buffer, &granted, &other, &is_trustedowner))
			goto CleanupExit;

		if (!is_trustedowner || ((granted | other) & AUTORULE_PROTECTED_DENIED))
			goto CleanupExit;

		length = r_str_findlastchar (&string->sr, OBJ_NAME_PATH_SEPARATOR, FALSE);

		// the separator of "X:\" is at 2 in a canonical path
		if (length == SIZE_MAX || length <= 2)
			break;

		string->sr.length = length * sizeof (WCHAR);
	}

	if (length != 2)
		goto CleanupExit;

	// "X:\"
	string->buffer[3] = UNICODE_NULL;

	if (!autorule_getaccess (&access, string->buffer, &granted, &other, &is_trustedowner))
		goto CleanupExit;

	is_protected = is_trustedowner && !((granted | other) & AUTORULE_PROTECTED_DRIVE_DENIED);

CleanupExit:

	r_obj_dereference (string);

	autorule_deleteaccess (&access);

	return is_protected;
}

VOID autorule_deletepublisher (
	_Inout_ PAUTORULE_PUBLISHER publisher
)
{
	PR_STRING *strings[] = {
		&publisher->subject,
		&publisher->binding,
		&publisher->issuer_name,
		&publisher->issuer_thumbprint,
		&publisher->issuer_org,
		&publisher->pca_key,
		&publisher->pca_name,
		&publisher->signer_thumbprint,
		&publisher->original_filename,
		&publisher->product_name,
		&publisher->version_min,
		&publisher->check,
		&publisher->hashes,
		&publisher->reference,
	};

	for (ULONG_PTR i = 0; i < RTL_NUMBER_OF (strings); i++)
	{
		if (*strings[i])
			r_obj_clearreference ((PVOID_PTR)strings[i]);
	}
}

VOID autorule_deletesignature (
	_Inout_ PAUTORULE_SIGNATURE signature
)
{
	PR_STRING *strings[] = {
		&signature->subject,
		&signature->issuer_name,
		&signature->signer_thumbprint,
		&signature->issuer_thumbprint,
		&signature->issuer_org,
		&signature->pca_key,
		&signature->pca_name,
		&signature->original_filename,
		&signature->internal_name,
		&signature->product_name,
		&signature->file_hash,
		&signature->content_hash,
	};

	for (ULONG_PTR i = 0; i < RTL_NUMBER_OF (strings); i++)
	{
		if (*strings[i])
			r_obj_clearreference ((PVOID_PTR)strings[i]);
	}
}

_Success_ (return)
BOOLEAN autorule_parseversion (
	_In_ PR_STRINGREF string,
	_Out_ PULONG64 version
)
{
	ULONG parts[4] = {0};
	ULONG_PTR length;
	ULONG count = 0;
	ULONG value = 0;
	WCHAR chr;
	BOOLEAN is_digit = FALSE;

	*version = 0;

	length = string->length / sizeof (WCHAR);

	// the end counts as one more dot
	for (ULONG_PTR i = 0; i <= length; i++)
	{
		chr = (i < length) ? string->buffer[i] : L'.';

		if (chr >= L'0' && chr <= L'9')
		{
			value = value * 10 + (chr - L'0');

			if (value > 0xFFFF)
				return FALSE;

			is_digit = TRUE;
		}
		else if (chr == L'.')
		{
			if (!is_digit || count >= RTL_NUMBER_OF (parts))
				return FALSE;

			parts[count++] = value;

			value = 0;
			is_digit = FALSE;
		}
		else
		{
			return FALSE;
		}
	}

	*version = ((ULONG64)parts[0] << 48) | ((ULONG64)parts[1] << 32) | ((ULONG64)parts[2] << 16) | (ULONG64)parts[3];

	return TRUE;
}

PR_STRING autorule_formatversion (
	_In_ ULONG64 version
)
{
	return r_format_string (
		L"%" TEXT (PR_ULONG) L".%" TEXT (PR_ULONG) L".%" TEXT (PR_ULONG) L".%" TEXT (PR_ULONG),
		(ULONG)((version >> 48) & 0xFFFF),
		(ULONG)((version >> 32) & 0xFFFF),
		(ULONG)((version >> 16) & 0xFFFF),
		(ULONG)(version & 0xFFFF)
	);
}

_Ret_maybenull_
PR_STRING autorule_getsubjectname (
	_In_opt_ PR_STRING subject
)
{
	R_STRINGBUILDER sb;
	R_STRINGREF value_sr;
	PR_STRING string;
	LPCWSTR buffer;
	ULONG_PTR length;
	ULONG_PTR end;

	if (!subject || !r_str_isstartswith2 (&subject->sr, L"CN=", FALSE))
		return NULL;

	buffer = subject->buffer + 3;
	length = r_str_getlength2 (&subject->sr) - 3;

	if (!length)
		return NULL;

	// a quoted value, a quote inside it doubled (verify_getsubject in verify.c)
	if (buffer[0] == L'"')
	{
		r_obj_initializestringbuilder (&sb, 0x40);

		for (ULONG_PTR i = 1; i < length; i++)
		{
			if (buffer[i] == L'"')
			{
				if (i + 1 < length && buffer[i + 1] == L'"')
				{
					r_obj_appendstringbuilder (&sb, L"\"");

					i += 1;

					continue;
				}

				break;
			}

			value_sr.buffer = (LPWSTR)&buffer[i];
			value_sr.length = sizeof (WCHAR);

			r_obj_appendstringbuilder2 (&sb, &value_sr);
		}

		string = r_obj_createstring2 (&sb.string->sr);

		r_obj_deletestringbuilder (&sb);

		return string;
	}

	// an unquoted value holds no comma
	for (end = 0; end < length && buffer[end] != L','; end++);

	return r_obj_createstring_ex ((LPWSTR)buffer, end * sizeof (WCHAR));
}

static BOOLEAN autorule_isthumbprint (
	_In_ PR_STRING string
)
{
	WCHAR chr;

	if (r_str_getlength2 (&string->sr) != 64)
		return FALSE;

	for (ULONG_PTR i = 0; i < 64; i++)
	{
		chr = string->buffer[i];

		if (!((chr >= L'0' && chr <= L'9') || (chr >= L'a' && chr <= L'f') || (chr >= L'A' && chr <= L'F')))
			return FALSE;
	}

	return TRUE;
}

static BOOLEAN autorule_isplainname (
	_In_ PR_STRING string
)
{
	WCHAR chr;

	for (ULONG_PTR i = 0; i < r_str_getlength2 (&string->sr); i++)
	{
		chr = string->buffer[i];

		if (chr < 0x20 || wcschr (L"\\/:*?\"<>|", chr))
			return FALSE;
	}

	return TRUE;
}

static VOID NTAPI autorule_cleanhashentry (
	_In_ PVOID entry
)
{
	PAUTORULE_HASHENTRY hash_entry = (PAUTORULE_HASHENTRY)entry;

	if (hash_entry->hash)
		r_obj_clearreference ((PVOID_PTR)&hash_entry->hash);

	if (hash_entry->file_name)
		r_obj_clearreference ((PVOID_PTR)&hash_entry->file_name);

	if (hash_entry->file_version)
		r_obj_clearreference ((PVOID_PTR)&hash_entry->file_version);
}

PR_ARRAY autorule_createhashes ()
{
	return r_obj_createarray (sizeof (AUTORULE_HASHENTRY), 0x04, &autorule_cleanhashentry);
}

ULONG_PTR autorule_findhash (
	_In_ PR_ARRAY entries,
	_In_ PR_STRINGREF hash
)
{
	PAUTORULE_HASHENTRY entry;

	for (ULONG_PTR i = 0; i < r_obj_getarraysize (entries); i++)
	{
		entry = (PAUTORULE_HASHENTRY)r_obj_getarrayitem (entries, i);

		if (entry && entry->hash && r_str_isequal (&entry->hash->sr, hash, TRUE))
			return i;
	}

	return SIZE_MAX;
}

BOOLEAN autorule_addhash (
	_Inout_ PR_ARRAY entries,
	_In_ PR_STRING hash,
	_In_opt_ PR_STRING file_name,
	_In_opt_ PR_STRING file_version
)
{
	AUTORULE_HASHENTRY entry = {0};

	if (autorule_findhash (entries, &hash->sr) != SIZE_MAX)
		return FALSE;

	entry.hash = r_obj_reference (hash);

	if (!r_obj_isstringempty (file_name))
		entry.file_name = r_obj_reference (file_name);

	if (!r_obj_isstringempty (file_version))
		entry.file_version = r_obj_reference (file_version);

	r_obj_addarrayitem (entries, &entry, NULL);

	return TRUE;
}

// "<SHA-256>[:<file name>[:<version>]]", added to entries; a hash in the list already is taken once
static BOOLEAN autorule_parsehashentry (
	_Inout_ PR_ARRAY entries,
	_In_reads_ (length) LPCWSTR buffer,
	_In_ ULONG_PTR length
)
{
	R_STRINGREF parts[3] = {0};
	PR_STRING file_version = NULL;
	PR_STRING file_name = NULL;
	PR_STRING hash;
	ULONG_PTR start = 0;
	ULONG part_count = 0;
	WCHAR chr;

	if (r_obj_getarraysize (entries) >= AUTORULE_HASHES_MAX)
		return FALSE;

	for (ULONG_PTR i = 0; i <= length; i++)
	{
		if (i < length && buffer[i] != L':')
		{
			if (buffer[i] < 0x20)
				return FALSE;

			continue;
		}

		if (part_count >= RTL_NUMBER_OF (parts))
			return FALSE;

		parts[part_count].buffer = (LPWSTR)&buffer[start];
		parts[part_count].length = (i - start) * sizeof (WCHAR);

		part_count += 1;

		start = i + 1;
	}

	if (parts[0].length != AUTORULE_HASH_CCH * sizeof (WCHAR))
		return FALSE;

	for (ULONG_PTR i = 0; i < AUTORULE_HASH_CCH; i++)
	{
		chr = parts[0].buffer[i];

		if (!((chr >= L'0' && chr <= L'9') || (chr >= L'a' && chr <= L'f') || (chr >= L'A' && chr <= L'F')))
			return FALSE;
	}

	if (parts[1].length)
	{
		file_name = r_obj_createstring2 (&parts[1]);

		if (!autorule_isplainname (file_name))
		{
			r_obj_dereference (file_name);

			return FALSE;
		}
	}

	if (parts[2].length)
		file_version = r_obj_createstring2 (&parts[2]);

	hash = r_obj_createstring2 (&parts[0]);

	r_str_toupper (&hash->sr);

	autorule_addhash (entries, hash, file_name, file_version);

	r_obj_dereference (hash);

	if (file_name)
		r_obj_dereference (file_name);

	if (file_version)
		r_obj_dereference (file_version);

	return TRUE;
}

_Success_ (return)
BOOLEAN autorule_parsehashes (
	_In_ PR_STRINGREF string,
	_Outptr_opt_ PR_ARRAY_PTR out_entries
)
{
	PR_ARRAY entries;
	ULONG_PTR length;
	ULONG_PTR start = 0;
	BOOLEAN is_valid = TRUE;

	if (out_entries)
		*out_entries = NULL;

	length = string->length / sizeof (WCHAR);

	if (!length)
		return FALSE;

	entries = autorule_createhashes ();

	for (ULONG_PTR i = 0; i <= length && is_valid; i++)
	{
		if (i < length && string->buffer[i] != L'|')
			continue;

		// an empty entry ("||", a "|" at either end) fails on its hash
		is_valid = autorule_parsehashentry (entries, &string->buffer[start], i - start);

		start = i + 1;
	}

	if (!is_valid || !r_obj_getarraysize (entries))
	{
		r_obj_dereference (entries);

		return FALSE;
	}

	if (out_entries)
	{
		*out_entries = entries;
	}
	else
	{
		r_obj_dereference (entries);
	}

	return TRUE;
}

_Ret_maybenull_
PR_STRING autorule_formathashes (
	_In_ PR_ARRAY entries
)
{
	R_STRINGBUILDER sb;
	PAUTORULE_HASHENTRY entry;
	BOOLEAN is_first = TRUE;

	if (!entries || !r_obj_getarraysize (entries))
		return NULL;

	r_obj_initializestringbuilder (&sb, 0x100);

	for (ULONG_PTR i = 0; i < r_obj_getarraysize (entries); i++)
	{
		entry = (PAUTORULE_HASHENTRY)r_obj_getarrayitem (entries, i);

		if (!entry || !entry->hash)
			continue;

		if (!is_first)
			r_obj_appendstringbuilder (&sb, L"|");

		is_first = FALSE;

		r_obj_appendstringbuilder2 (&sb, &entry->hash->sr);
		r_obj_appendstringbuilder (&sb, L":");

		// the separators can never be part of a name or version, they would break the list
		if (entry->file_name && autorule_isplainname (entry->file_name))
			r_obj_appendstringbuilder2 (&sb, &entry->file_name->sr);

		r_obj_appendstringbuilder (&sb, L":");

		if (entry->file_version && r_str_findchar (&entry->file_version->sr, L':', FALSE) == SIZE_MAX && r_str_findchar (&entry->file_version->sr, L'|', FALSE) == SIZE_MAX)
			r_obj_appendstringbuilder2 (&sb, &entry->file_version->sr);
	}

	if (is_first)
	{
		r_obj_deletestringbuilder (&sb);

		return NULL;
	}

	return r_obj_finalstringbuilder (&sb);
}

VOID autorule_checkhash (
	_In_ PR_STRINGREF path,
	_Inout_ PAUTORULE_SIGNATURE signature
)
{
	ULONG64 start_tick;

	if (signature->content_hash)
		r_obj_clearreference ((PVOID_PTR)&signature->content_hash);

	start_tick = GetTickCount64 ();

	signature->hash_status = verify_hashfile_forrule (path, &signature->content_hash, NULL);
	signature->hash_elapsed_ms = (ULONG)(GetTickCount64 () - start_tick);
	signature->is_hashchecked = TRUE;
}

BOOLEAN autorule_copypublisher (
	_Out_ PAUTORULE_PUBLISHER destination,
	_In_ PAUTORULE_PUBLISHER source
)
{
	PR_STRING *sources[] = {
		&source->subject,
		&source->binding,
		&source->issuer_name,
		&source->issuer_thumbprint,
		&source->issuer_org,
		&source->pca_key,
		&source->pca_name,
		&source->signer_thumbprint,
		&source->original_filename,
		&source->product_name,
		&source->version_min,
	};

	PR_STRING *destinations[] = {
		&destination->subject,
		&destination->binding,
		&destination->issuer_name,
		&destination->issuer_thumbprint,
		&destination->issuer_org,
		&destination->pca_key,
		&destination->pca_name,
		&destination->signer_thumbprint,
		&destination->original_filename,
		&destination->product_name,
		&destination->version_min,
	};

	BOOLEAN is_found = FALSE;

	RtlZeroMemory (destination, sizeof (AUTORULE_PUBLISHER));

	for (ULONG_PTR i = 0; i < RTL_NUMBER_OF (sources); i++)
	{
		if (!r_obj_isstringempty (*sources[i]))
		{
			*destinations[i] = r_obj_reference (*sources[i]);

			is_found = TRUE;
		}
	}

	// the check type, the hashes (the condition of check "hash") and the reference are no
	// publisher condition
	if (!r_obj_isstringempty (source->check))
		destination->check = r_obj_reference (source->check);

	if (!r_obj_isstringempty (source->hashes))
		destination->hashes = r_obj_reference (source->hashes);

	if (!r_obj_isstringempty (source->reference))
		destination->reference = r_obj_reference (source->reference);

	return is_found;
}

static BOOLEAN autorule_checkpublisher (
	_Inout_ PITEM_AUTORULE ptr_rule
)
{
	PAUTORULE_PUBLISHER publisher;

	publisher = &ptr_rule->publisher;

	if (!publisher->subject || r_str_getlength2 (&publisher->subject->sr) > AUTORULE_PATTERN_CCH_MAX)
		return FALSE;

	if (!publisher->binding || r_str_isequal2 (&publisher->binding->sr, L"publisher", TRUE))
	{
		ptr_rule->binding = AUTORULE_BINDING_PUBLISHER;
	}
	else if (r_str_isequal2 (&publisher->binding->sr, L"certificate", TRUE))
	{
		ptr_rule->binding = AUTORULE_BINDING_CERTIFICATE;
	}
	else
	{
		return FALSE;
	}

	if (publisher->issuer_thumbprint && !autorule_isthumbprint (publisher->issuer_thumbprint))
		return FALSE;

	if (publisher->signer_thumbprint && !autorule_isthumbprint (publisher->signer_thumbprint))
		return FALSE;

	// a PCA without the organization of the issuing CA would take issuing CAs of any operator
	if (publisher->pca_key && (!autorule_isthumbprint (publisher->pca_key) || r_obj_isstringempty (publisher->issuer_org)))
		return FALSE;

	if (ptr_rule->binding == AUTORULE_BINDING_PUBLISHER && !publisher->issuer_thumbprint)
		return FALSE;

	if (ptr_rule->binding == AUTORULE_BINDING_CERTIFICATE && !publisher->signer_thumbprint)
		return FALSE;

	if (publisher->original_filename && !autorule_isplainname (publisher->original_filename))
		return FALSE;

	if (publisher->version_min && !autorule_parseversion (&publisher->version_min->sr, &ptr_rule->version_min))
		return FALSE;

	return TRUE;
}

PITEM_AUTORULE autorule_create (
	_In_opt_ PR_STRING name,
	_In_opt_ PR_STRING comment,
	_In_opt_ PR_STRING path_pattern,
	_In_opt_ PAUTORULE_PUBLISHER publisher,
	_In_ ULONG rule_id,
	_In_ LONG64 timestamp,
	_In_ BOOLEAN is_enabled,
	_In_ BOOLEAN is_block,
	_In_ BOOLEAN is_lockdownallowed
)
{
	PITEM_AUTORULE ptr_rule;
	ULONG_PTR separator;
	BOOLEAN is_publisherok = FALSE;
	BOOLEAN is_checkok = TRUE;

	ptr_rule = (PITEM_AUTORULE)r_obj_allocate (sizeof (ITEM_AUTORULE), &rulesfile_dereferenceautorule);

	ptr_rule->name = name ? r_obj_reference (name) : r_obj_referenceemptystring ();

	if (r_str_getlength2 (&ptr_rule->name->sr) > RULE_NAME_CCH_MAX)
		r_obj_movereference ((PVOID_PTR)&ptr_rule->name, r_obj_createstring_ex (ptr_rule->name->buffer, RULE_NAME_CCH_MAX * sizeof (WCHAR)));

	if (!r_obj_isstringempty (comment))
		ptr_rule->comment = r_obj_reference (comment);

	ptr_rule->rule_id = rule_id;
	ptr_rule->timestamp = timestamp ? timestamp : r_unixtime_now ();

	ptr_rule->is_enabled = !!is_enabled;
	ptr_rule->is_block = !!is_block;
	ptr_rule->is_lockdownallowed = !!is_lockdownallowed;

	if (r_obj_isstringempty (path_pattern))
	{
		ptr_rule->pattern_status = AUTORULE_PATTERN_EMPTY;
	}
	else
	{
		ptr_rule->path_pattern = r_obj_reference (path_pattern);
		ptr_rule->pattern_status = autorule_normalizepattern (&path_pattern->sr, &ptr_rule->path_pattern_exp, &ptr_rule->wildcard_count);

		if (ptr_rule->path_pattern_exp)
		{
			autorule_resolveprefix (&ptr_rule->path_pattern_exp);

			separator = r_str_findlastchar (&ptr_rule->path_pattern_exp->sr, OBJ_NAME_PATH_SEPARATOR, FALSE);

			for (ULONG_PTR i = separator + 1; i < r_str_getlength2 (&ptr_rule->path_pattern_exp->sr); i++)
			{
				if (ptr_rule->path_pattern_exp->buffer[i] == L'*')
					ptr_rule->is_filewildcard = TRUE;
			}

			// matters for an allow rule with check "path" only (AUTORULE_STATUS_USERWRITABLE or a warning)
			ptr_rule->is_userwritable = autorule_isuserwritable (&ptr_rule->path_pattern_exp->sr);
		}
	}

	if (publisher)
	{
		// Only publisher fields mark the signature condition as present.
		ptr_rule->is_publisher = autorule_copypublisher (&ptr_rule->publisher, publisher);

		if (ptr_rule->is_publisher)
			is_publisherok = autorule_checkpublisher (ptr_rule);
	}

	// the check type fits the conditions: "signature" with a publisher condition and without hashes,
	// "hash" without publisher values (a missing or damaged list is AUTORULE_STATUS_HASH), "path"
	// with neither; missing, the one the conditions stand for
	if (ptr_rule->publisher.check)
	{
		if (r_str_isequal2 (&ptr_rule->publisher.check->sr, L"signature", TRUE))
		{
			is_checkok = ptr_rule->is_publisher && !ptr_rule->publisher.hashes;
		}
		else if (r_str_isequal2 (&ptr_rule->publisher.check->sr, L"hash", TRUE))
		{
			ptr_rule->is_hash = TRUE;

			is_checkok = !ptr_rule->is_publisher;
		}
		else if (r_str_isequal2 (&ptr_rule->publisher.check->sr, L"path", TRUE))
		{
			is_checkok = !ptr_rule->is_publisher && !ptr_rule->publisher.hashes;
		}
		else
		{
			// anything of a later version
			is_checkok = FALSE;
		}
	}
	else if (ptr_rule->publisher.hashes)
	{
		ptr_rule->is_hash = TRUE;

		is_checkok = !ptr_rule->is_publisher;
	}

	if (ptr_rule->is_hash && ptr_rule->publisher.hashes)
		autorule_parsehashes (&ptr_rule->publisher.hashes->sr, &ptr_rule->hash_entries);

	if (ptr_rule->path_pattern && ptr_rule->pattern_status != AUTORULE_PATTERN_OK)
	{
		ptr_rule->rule_status = AUTORULE_STATUS_PATTERN;
	}
	else if (!is_checkok)
	{
		ptr_rule->rule_status = AUTORULE_STATUS_CHECK;
	}
	else if (ptr_rule->is_publisher && !is_publisherok)
	{
		ptr_rule->rule_status = AUTORULE_STATUS_PUBLISHER;
	}
	else if (ptr_rule->is_hash && !ptr_rule->hash_entries)
	{
		ptr_rule->rule_status = AUTORULE_STATUS_HASH;
	}
	else if (!ptr_rule->path_pattern_exp && !ptr_rule->is_publisher && !ptr_rule->is_hash)
	{
		ptr_rule->rule_status = AUTORULE_STATUS_NOCONDITION;
	}
	else if (!ptr_rule->is_block && ptr_rule->is_filewildcard && !ptr_rule->is_publisher && !ptr_rule->is_hash)
	{
		// a "*" in the file name takes any program there, so only a signed one or the
		// exact bytes of a hash
		ptr_rule->rule_status = AUTORULE_STATUS_FILEWILDCARD;
	}
	else if (!ptr_rule->is_block && ptr_rule->is_userwritable && !ptr_rule->is_publisher && !ptr_rule->is_hash && autorule_iswritablecheckrequired ())
	{
		// any program of the user could place a matching file there, so only a signed
		// one or the exact bytes of a hash; with the option off only warned about
		ptr_rule->rule_status = AUTORULE_STATUS_USERWRITABLE;
	}
	else
	{
		ptr_rule->rule_status = AUTORULE_STATUS_OK;
	}

	return ptr_rule;
}

// the lowest rule_id from 1 that no listed rule has; the caller holds lock_autorules
static ULONG autorule_getfreeid ()
{
	PITEM_AUTORULE ptr_other;
	ULONG_PTR count;
	BOOLEAN is_taken;

	count = r_obj_getlistsize (g_autorules_list);

	// with count rules one of the ids 1 to count + 1 is free
	for (ULONG rule_id = 1; rule_id <= count + 1 && rule_id <= AUTORULE_ID_MAX; rule_id++)
	{
		is_taken = FALSE;

		for (ULONG_PTR i = 0; i < count; i++)
		{
			ptr_other = (PITEM_AUTORULE)r_obj_getlistitem (g_autorules_list, i);

			if (ptr_other && ptr_other->rule_id == rule_id)
			{
				is_taken = TRUE;
				break;
			}
		}

		if (!is_taken)
			return rule_id;
	}

	return AUTORULE_ID_MAX;
}

VOID autorule_add (
	_In_ PITEM_AUTORULE ptr_rule
)
{
	PITEM_AUTORULE ptr_other;
	ULONG max_id = 0;
	BOOLEAN is_taken = (ptr_rule->rule_id == 0 || ptr_rule->rule_id > AUTORULE_ID_MAX);

	r_queuedlock_acquireexclusive (&lock_autorules);

	for (ULONG_PTR i = 0; i < r_obj_getlistsize (g_autorules_list); i++)
	{
		ptr_other = (PITEM_AUTORULE)r_obj_getlistitem (g_autorules_list, i);

		if (!ptr_other)
			continue;

		if (ptr_other->rule_id == ptr_rule->rule_id)
			is_taken = TRUE;

		if (ptr_other->rule_id > max_id && ptr_other->rule_id <= AUTORULE_ID_MAX)
			max_id = ptr_other->rule_id;
	}

	// the object is not shared yet, so it may still be changed here
	if (is_taken)
	{
		if (max_id < AUTORULE_ID_MAX)
		{
			ptr_rule->rule_id = max_id + 1;
		}
		else
		{
			// past the largest id the lowest free one
			ptr_rule->rule_id = autorule_getfreeid ();
		}
	}

	r_obj_addlistitem (g_autorules_list, r_obj_reference (ptr_rule), NULL);

	r_queuedlock_releaseexclusive (&lock_autorules);
}

VOID autorule_clear ()
{
	r_queuedlock_acquireexclusive (&lock_autorules);
	r_obj_clearlist (g_autorules_list);
	r_queuedlock_releaseexclusive (&lock_autorules);
}

PR_LIST autorule_getsnapshot ()
{
	PITEM_AUTORULE ptr_rule;
	PR_LIST list;

	r_queuedlock_acquireshared (&lock_autorules);

	list = r_obj_createlist (r_obj_getlistsize (g_autorules_list) + 1, &r_obj_dereference);

	for (ULONG_PTR i = 0; i < r_obj_getlistsize (g_autorules_list); i++)
	{
		ptr_rule = (PITEM_AUTORULE)r_obj_getlistitem (g_autorules_list, i);

		if (ptr_rule)
			r_obj_addlistitem (list, r_obj_reference (ptr_rule), NULL);
	}

	r_queuedlock_releaseshared (&lock_autorules);

	return list;
}

_Ret_maybenull_
PITEM_AUTORULE autorule_getbyid (
	_In_ ULONG rule_id
)
{
	PITEM_AUTORULE ptr_rule;
	PITEM_AUTORULE result = NULL;

	if (!rule_id)
		return NULL;

	r_queuedlock_acquireshared (&lock_autorules);

	for (ULONG_PTR i = 0; i < r_obj_getlistsize (g_autorules_list); i++)
	{
		ptr_rule = (PITEM_AUTORULE)r_obj_getlistitem (g_autorules_list, i);

		if (ptr_rule && ptr_rule->rule_id == rule_id)
		{
			result = r_obj_reference (ptr_rule);
			break;
		}
	}

	r_queuedlock_releaseshared (&lock_autorules);

	return result;
}

static BOOLEAN autorule_iscandidate (
	_In_ ULONG app_hash
)
{
	return app_hash && !rulesfile_issystemhash (app_hash) && app_hash != config.my_hash;
}

// Signed general purpose tools that download, upload, copy or unpack files, run scripts or other
// programs, compile or load code, change the network configuration or open remote sessions on
// request. An allow rule with a publisher condition takes one only when it names the tool itself
// (the literal file name of its pattern or the step "File name" of "How narrow?"). Compared by
// autorule_findtool: "pwsh" also stands for "pwsh.dll", the OriginalFilename of pwsh.exe.
// ".NET Host" is OriginalFilename and InternalName of dotnet.exe.
static LPCWSTR s_autorule_blockedtools[] = {
	L".NET Host",
	L"addinprocess",
	L"addinprocess32",
	L"appinstaller",
	L"appvlp",
	L"aspnet_compiler",
	L"bash",
	L"bitsadmin",
	L"cdb",
	L"certoc",
	L"certreq",
	L"certutil",
	L"cmd",
	L"cmdl32",
	L"cmstp",
	L"configsecuritypolicy",
	L"conhost",
	L"csc",
	L"cscript",
	L"curl",
	L"datasvcutil",
	L"desktopimgdownldr",
	L"dfsvc",
	L"diantz",
	L"dllhost",
	L"dotnet",
	L"esentutl",
	L"expand",
	L"extrac32",
	L"findstr",
	L"finger",
	L"forfiles",
	L"fsi",
	L"fsianycpu",
	L"ftp",
	L"hh",
	L"ie4uinit",
	L"ieexec",
	L"imewdbld",
	L"infdefaultinstall",
	L"installutil",
	L"jsc",
	L"makecab",
	L"mavinject",
	L"microsoft.workflow.compiler",
	L"mmc",
	L"mpcmdrun",
	L"msbuild",
	L"msdeploy",
	L"msdt",
	L"mshta",
	L"msiexec",
	L"mstsc",
	L"msxsl",
	L"net",
	L"net1",
	L"netsh",
	L"ngen",
	L"nslookup",
	L"ntsd",
	L"odbcconf",
	L"pcalua",
	L"powershell",
	L"powershell_ise",
	L"presentationhost",
	L"print",
	L"pwsh",
	L"rcsi",
	L"regasm",
	L"register-cimprovider",
	L"regsvcs",
	L"regsvr32",
	L"replace",
	L"robocopy",
	L"rpcping",
	L"rundll32",
	L"runscripthelper",
	L"scp",
	L"scrcons",
	L"scriptrunner",
	L"settingsynchost",
	L"sftp",
	L"sqlps",
	L"sqltoolsps",
	L"ssh",
	L"syncappvpublishingserver",
	L"tar",
	L"telnet",
	L"tftp",
	L"tracker",
	L"vbc",
	L"wab",
	L"wget",
	L"windbg",
	L"winget",
	L"winrs",
	L"wmic",
	L"wscript",
	L"wsl",
	L"wslhost",
	L"wsreset",
	L"wt",
	L"wuauclt",
	L"xcopy",
	L"xwizard",
};

// Signed runtimes that run the code they are given ("python" also takes "python3.12" and
// "pythonw"). The editor warns before one is allowed, and an allow rule with a publisher
// condition that names no file (neither a literal file name in the pattern nor the step "File name"
// of "How narrow?") never takes one.
static LPCWSTR s_autorule_interpreters[] = {
	L"autohotkey",
	L"autohotkey32",
	L"autohotkey64",
	L"autohotkeyu64",
	L"bun",
	L"cscript",
	L"deno",
	L"dotnet",
	L"electron",
	L"java",
	L"javaw",
	L"lua",
	L"luajit",
	L"node",
	L"nodejs",
	L"perl",
	L"php",
	L"php-cgi",
	L"powershell",
	L"pwsh",
	L"py",
	L"pyw",
	L"python",
	L"rscript",
	L"ruby",
	L"rubyw",
	L"tclsh",
	L"wish",
	L"wscript",
};

static VOID autorule_getfilename (
	_In_ PR_STRINGREF name,
	_Out_ PR_STRINGREF file_name
)
{
	ULONG_PTR separator;

	*file_name = *name;

	separator = r_str_findlastchar (name, OBJ_NAME_PATH_SEPARATOR, FALSE);

	if (separator != SIZE_MAX)
		r_str_skiplength (file_name, (separator + 1) * sizeof (WCHAR));
}

_Ret_maybenull_
static LPCWSTR autorule_findtool (
	_In_ PR_STRINGREF name,
	_In_reads_ (count) LPCWSTR* list,
	_In_ ULONG_PTR count,
	_In_ BOOLEAN is_python
)
{
	R_STRINGREF file_name;
	ULONG_PTR name_length;
	ULONG_PTR length;

	autorule_getfilename (name, &file_name);

	name_length = file_name.length / sizeof (WCHAR);

	if (!name_length)
		return NULL;

	if (is_python && name_length >= 6 && autorule_isequalchars (file_name.buffer, L"python", 6))
		return L"python";

	for (ULONG_PTR i = 0; i < count; i++)
	{
		length = wcslen (list[i]);

		if (name_length < length || !autorule_isequalchars (file_name.buffer, list[i], length))
			continue;

		if (name_length == length || file_name.buffer[length] == L'.')
			return list[i];
	}

	return NULL;
}

FORCEINLINE LPCWSTR autorule_findblockedtool (
	_In_ PR_STRINGREF name
)
{
	return autorule_findtool (name, s_autorule_blockedtools, RTL_NUMBER_OF (s_autorule_blockedtools), FALSE);
}

FORCEINLINE LPCWSTR autorule_findinterpreter (
	_In_ PR_STRINGREF name
)
{
	return autorule_findtool (name, s_autorule_interpreters, RTL_NUMBER_OF (s_autorule_interpreters), TRUE);
}

// The names a file goes by: its own file name and, from a valid signature, the signed
// OriginalFilename and InternalName. A renamed copy still carries the latter two. Without a
// version resource (or without these fields) only the file name is compared: a name that cannot
// be read is no hit, and no error either.
static ULONG autorule_getfilenames (
	_In_ PR_STRINGREF path,
	_In_opt_ PAUTORULE_SIGNATURE signature,
	_Out_writes_ (3) PR_STRINGREF names
)
{
	ULONG count = 0;

	autorule_getfilename (path, &names[count++]);

	if (signature && signature->original_filename)
		names[count++] = signature->original_filename->sr;

	if (signature && signature->internal_name)
		names[count++] = signature->internal_name->sr;

	return count;
}

_Ret_maybenull_
static LPCWSTR autorule_getblockedname (
	_In_ PR_STRINGREF path,
	_In_opt_ PAUTORULE_SIGNATURE signature,
	_In_reads_ (rule_count) PR_STRINGREF rule_names,
	_In_ ULONG rule_count,
	_In_ BOOLEAN is_interpreterblocked
)
{
	R_STRINGREF names[3];
	LPCWSTR tool;
	ULONG count;
	BOOLEAN is_named;

	count = autorule_getfilenames (path, signature, names);

	for (ULONG i = 0; i < count; i++)
	{
		tool = autorule_findblockedtool (&names[i]);

		if (tool)
		{
			is_named = FALSE;

			for (ULONG j = 0; j < rule_count; j++)
			{
				if (autorule_findblockedtool (&rule_names[j]) == tool)
					is_named = TRUE;
			}

			if (!is_named)
				return tool;
		}

		if (is_interpreterblocked)
		{
			tool = autorule_findinterpreter (&names[i]);

			if (tool)
				return tool;
		}
	}

	return NULL;
}

_Success_ (return)
BOOLEAN autorule_isblockedtool (
	_In_ PR_STRINGREF path,
	_In_opt_ PAUTORULE_SIGNATURE signature,
	_In_ BOOLEAN is_interpreterblocked,
	_Out_writes_opt_ (tool_name_length) LPWSTR tool_name,
	_In_ ULONG tool_name_length
)
{
	LPCWSTR tool;

	tool = autorule_getblockedname (path, signature, NULL, 0, is_interpreterblocked);

	if (!tool)
		return FALSE;

	if (tool_name)
	{
		// ".NET Host" is no file name
		if (tool[0] == L'.')
		{
			r_str_copy (tool_name, tool_name_length, L"dotnet.exe");
		}
		else
		{
			r_str_printf (tool_name, tool_name_length, L"%s.exe", tool);
		}
	}

	return TRUE;
}

BOOLEAN autorule_isinterpreter (
	_In_ PR_STRINGREF name
)
{
	return (autorule_findinterpreter (name) != NULL);
}

static BOOLEAN autorule_isblockedfor (
	_In_ PITEM_AUTORULE ptr_rule,
	_In_ PR_STRINGREF path,
	_In_ PAUTORULE_SIGNATURE signature
)
{
	R_STRINGREF rule_names[2];
	ULONG rule_count = 0;

	if (ptr_rule->path_pattern_exp && !ptr_rule->is_filewildcard)
		autorule_getfilename (&ptr_rule->path_pattern_exp->sr, &rule_names[rule_count++]);

	if (ptr_rule->publisher.original_filename)
		rule_names[rule_count++] = ptr_rule->publisher.original_filename->sr;

	return (autorule_getblockedname (path, signature, rule_names, rule_count, (rule_count == 0)) != NULL);
}

static BOOLEAN autorule_issameissuer (
	_In_opt_ PR_STRING issuer_thumbprint,
	_In_opt_ PR_STRING issuer_org,
	_In_opt_ PR_STRING pca_key,
	_In_ PAUTORULE_SIGNATURE signature
)
{
	if (!r_obj_isstringempty (issuer_thumbprint) && !r_obj_isstringempty (signature->issuer_thumbprint) && r_str_isequal (&issuer_thumbprint->sr, &signature->issuer_thumbprint->sr, TRUE))
		return TRUE;

	if (r_obj_isstringempty (pca_key) || r_obj_isstringempty (signature->pca_key) || !r_str_isequal (&pca_key->sr, &signature->pca_key->sr, TRUE))
		return FALSE;

	return !r_obj_isstringempty (issuer_org) && !r_obj_isstringempty (signature->issuer_org) && r_str_isequal (&issuer_org->sr, &signature->issuer_org->sr, FALSE);
}

static BOOLEAN autorule_ispublishermatch (
	_In_ PITEM_AUTORULE ptr_rule,
	_In_ PAUTORULE_SIGNATURE signature
)
{
	if (!signature->subject || !r_str_isequal (&ptr_rule->publisher.subject->sr, &signature->subject->sr, FALSE))
		return FALSE;

	if (ptr_rule->binding == AUTORULE_BINDING_CERTIFICATE)
		return signature->signer_thumbprint && r_str_isequal (&ptr_rule->publisher.signer_thumbprint->sr, &signature->signer_thumbprint->sr, TRUE);

	return autorule_issameissuer (ptr_rule->publisher.issuer_thumbprint, ptr_rule->publisher.issuer_org, ptr_rule->publisher.pca_key, signature);
}

// a hash check made before stays in signature
static VOID autorule_checksignature (
	_In_ PR_STRINGREF path,
	_Inout_ PAUTORULE_SIGNATURE signature
)
{
	AUTORULE_SIGNATURE checked;

	verify_file_forrule (path, r_config_getboolean (CFG_OCSP_ENABLED, FALSE, NULL), &checked);

	// verify_file_forrule starts from zero, the hash fields are taken over as they are
	checked.content_hash = signature->content_hash;
	checked.hash_status = signature->hash_status;
	checked.hash_elapsed_ms = signature->hash_elapsed_ms;
	checked.is_hashchecked = signature->is_hashchecked;

	*signature = checked;
}

// hashed once per file, at most AUTORULE_HASH_FILESIZE_MAX bytes
static BOOLEAN autorule_ishashmatch (
	_In_ PITEM_AUTORULE ptr_rule,
	_In_ PR_STRINGREF path,
	_Inout_ PAUTORULE_SIGNATURE signature
)
{
	if (!ptr_rule->hash_entries)
		return FALSE;

	// as for a publisher: only the canonical image path the kernel reports
	if (!autorule_iscanonicalpath (path) || !r_str_isendsswith2 (path, L".exe", TRUE))
		return FALSE;

	if (!signature->is_hashchecked)
		autorule_checkhash (path, signature);

	if (!signature->content_hash)
		return FALSE;

	return (autorule_findhash (ptr_rule->hash_entries, &signature->content_hash->sr) != SIZE_MAX);
}

BOOLEAN autorule_matchfile (
	_In_ PITEM_AUTORULE ptr_rule,
	_In_ PR_STRINGREF path,
	_Inout_ PAUTORULE_SIGNATURE signature
)
{
	BOOLEAN is_publisheronly;

	if (ptr_rule->rule_status != AUTORULE_STATUS_OK)
		return FALSE;

	if (ptr_rule->path_pattern_exp && !autorule_matchpath (&ptr_rule->path_pattern_exp->sr, path))
		return FALSE;

	if (ptr_rule->is_hash)
		return autorule_ishashmatch (ptr_rule, path, signature);

	if (!ptr_rule->is_publisher)
		return TRUE;

	// the image path the kernel reports is canonical, anything else is not decided by a publisher
	if (!autorule_iscanonicalpath (path) || !r_str_isendsswith2 (path, L".exe", TRUE))
		return FALSE;

	// a publisher alone (no pattern, no step "File name") allows only programs where normal
	// users cannot put or change files; the cheap part of that before the signature. A block rule
	// may block anywhere, and tools as well.
	is_publisheronly = !ptr_rule->is_block && !ptr_rule->path_pattern_exp && !ptr_rule->publisher.original_filename;

	if (is_publisheronly && !autorule_getprotectedroot (path))
		return FALSE;

	if (!signature->is_checked)
		autorule_checksignature (path, signature);

	// unsigned, expired without a timestamp, revoked (with the OCSP option) or changed
	if (signature->status != ERROR_SUCCESS)
		return FALSE;

	if (!autorule_ispublishermatch (ptr_rule, signature))
		return FALSE;

	if (ptr_rule->publisher.original_filename && (!signature->original_filename || !r_str_isequal (&ptr_rule->publisher.original_filename->sr, &signature->original_filename->sr, TRUE)))
		return FALSE;

	if (ptr_rule->publisher.product_name && (!signature->product_name || !r_str_isequal (&ptr_rule->publisher.product_name->sr, &signature->product_name->sr, TRUE)))
		return FALSE;

	// an older version, or one without a version resource, would be a downgrade
	if (ptr_rule->version_min && (!signature->is_versioninfo || signature->file_version < ptr_rule->version_min))
		return FALSE;

	if (!ptr_rule->is_block && autorule_isblockedfor (ptr_rule, path, signature))
		return FALSE;

	if (is_publisheronly)
	{
		if (!signature->is_placechecked)
		{
			signature->is_protectedplace = autorule_isprotectedplace (path);
			signature->is_placechecked = TRUE;
		}

		if (!signature->is_protectedplace)
			return FALSE;
	}

	return TRUE;
}

static ULONG autorule_getconditions (
	_In_ PITEM_AUTORULE ptr_rule
)
{
	ULONG count = 0;

	if (ptr_rule->path_pattern_exp)
		count += 1;

	if (ptr_rule->is_publisher || ptr_rule->is_hash)
		count += 1;

	if (ptr_rule->publisher.original_filename)
		count += 1;

	if (ptr_rule->publisher.product_name)
		count += 1;

	if (ptr_rule->version_min)
		count += 1;

	return count;
}

static ULONG autorule_getcheckrank (
	_In_ PITEM_AUTORULE ptr_rule
)
{
	if (ptr_rule->is_hash)
		return 2;

	return (ptr_rule->binding == AUTORULE_BINDING_CERTIFICATE) ? 1 : 0;
}

// > 0 when rule1 is more specific than rule2
static LONG autorule_compare (
	_In_ PITEM_AUTORULE rule1,
	_In_ PITEM_AUTORULE rule2
)
{
	ULONG conditions1;
	ULONG conditions2;
	ULONG rank1;
	ULONG rank2;

	conditions1 = autorule_getconditions (rule1);
	conditions2 = autorule_getconditions (rule2);

	if (conditions1 != conditions2)
		return (conditions1 > conditions2) ? 1 : -1;

	if ((rule1->is_publisher || rule1->is_hash) && (rule2->is_publisher || rule2->is_hash))
	{
		rank1 = autorule_getcheckrank (rule1);
		rank2 = autorule_getcheckrank (rule2);

		if (rank1 != rank2)
			return (rank1 > rank2) ? 1 : -1;
	}

	if (!rule1->path_pattern_exp != !rule2->path_pattern_exp)
		return rule1->path_pattern_exp ? 1 : -1;

	if (rule1->wildcard_count != rule2->wildcard_count)
		return (rule1->wildcard_count < rule2->wildcard_count) ? 1 : -1;

	if (rule1->rule_id != rule2->rule_id)
		return (rule1->rule_id < rule2->rule_id) ? 1 : -1;

	return 0;
}

// a missing and an empty string are the same
static BOOLEAN autorule_isequalstring (
	_In_opt_ PR_STRING string1,
	_In_opt_ PR_STRING string2,
	_In_ BOOLEAN is_ignorecase
)
{
	if (r_obj_isstringempty (string1) || r_obj_isstringempty (string2))
		return r_obj_isstringempty (string1) && r_obj_isstringempty (string2);

	return r_str_isequal (&string1->sr, &string2->sr, is_ignorecase);
}

_Ret_maybenull_
PR_STRING autorule_getanchorname (
	_In_ PAUTORULE_PUBLISHER publisher
)
{
	if (!r_obj_isstringempty (publisher->pca_key))
		return r_obj_isstringempty (publisher->pca_name) ? NULL : publisher->pca_name;

	return r_obj_isstringempty (publisher->issuer_name) ? NULL : publisher->issuer_name;
}

// the same allowed files in any order; a damaged list only as the same text
static BOOLEAN autorule_issamehashes (
	_In_ PITEM_AUTORULE rule1,
	_In_ PITEM_AUTORULE rule2
)
{
	PAUTORULE_HASHENTRY entry;

	if (!rule1->hash_entries || !rule2->hash_entries)
		return !rule1->hash_entries && !rule2->hash_entries && autorule_isequalstring (rule1->publisher.hashes, rule2->publisher.hashes, TRUE);

	// either list holds a hash only once (autorule_parsehashes)
	if (r_obj_getarraysize (rule1->hash_entries) != r_obj_getarraysize (rule2->hash_entries))
		return FALSE;

	for (ULONG_PTR i = 0; i < r_obj_getarraysize (rule1->hash_entries); i++)
	{
		entry = (PAUTORULE_HASHENTRY)r_obj_getarrayitem (rule1->hash_entries, i);

		if (!entry || !entry->hash || autorule_findhash (rule2->hash_entries, &entry->hash->sr) == SIZE_MAX)
			return FALSE;
	}

	return TRUE;
}

BOOLEAN autorule_issamerule (
	_In_ PITEM_AUTORULE rule1,
	_In_ PITEM_AUTORULE rule2
)
{
	if (!rule1->is_block != !rule2->is_block)
		return FALSE;

	// the pattern as it applies, so "%LOCALAPPDATA%\..." and the folder written out are the same;
	// an invalid one as it was entered
	if (rule1->path_pattern_exp && rule2->path_pattern_exp)
	{
		if (!r_str_isequal (&rule1->path_pattern_exp->sr, &rule2->path_pattern_exp->sr, TRUE))
			return FALSE;
	}
	else if (rule1->path_pattern_exp || rule2->path_pattern_exp || !autorule_isequalstring (rule1->path_pattern, rule2->path_pattern, TRUE))
	{
		return FALSE;
	}

	if (!rule1->is_hash != !rule2->is_hash || !rule1->is_publisher != !rule2->is_publisher)
		return FALSE;

	if (rule1->is_hash)
		return autorule_issamehashes (rule1, rule2);

	if (!rule1->is_publisher)
		return TRUE;

	// Use the runtime matcher's case-sensitive comparison for the subject.
	if (!autorule_isequalstring (rule1->publisher.subject, rule2->publisher.subject, FALSE))
		return FALSE;

	if (rule1->binding != rule2->binding || rule1->version_min != rule2->version_min)
		return FALSE;

	if (!autorule_isequalstring (autorule_getanchorname (&rule1->publisher), autorule_getanchorname (&rule2->publisher), TRUE))
		return FALSE;

	if (!autorule_isequalstring (rule1->publisher.original_filename, rule2->publisher.original_filename, TRUE))
		return FALSE;

	return autorule_isequalstring (rule1->publisher.product_name, rule2->publisher.product_name, TRUE);
}

_Ret_maybenull_
PITEM_AUTORULE autorule_findsamerule (
	_In_ PITEM_AUTORULE ptr_rule,
	_In_ ULONG exclude_id
)
{
	PITEM_AUTORULE ptr_other;
	PITEM_AUTORULE result = NULL;
	PR_LIST rules;

	rules = autorule_getsnapshot ();

	for (ULONG_PTR i = 0; i < r_obj_getlistsize (rules); i++)
	{
		ptr_other = (PITEM_AUTORULE)r_obj_getlistitem (rules, i);

		if (!ptr_other || ptr_other == ptr_rule || (exclude_id && ptr_other->rule_id == exclude_id))
			continue;

		if (autorule_issamerule (ptr_rule, ptr_other))
		{
			result = r_obj_reference (ptr_other);
			break;
		}
	}

	r_obj_dereference (rules);

	return result;
}

BOOLEAN autorule_issamesignaturevalues (
	_In_ PITEM_AUTORULE ptr_rule,
	_In_ PAUTORULE_SIGNATURE signature
)
{
	PAUTORULE_PUBLISHER publisher;

	publisher = &ptr_rule->publisher;

	if (!ptr_rule->is_publisher || signature->status != ERROR_SUCCESS)
		return FALSE;

	if (r_obj_isstringempty (publisher->subject) || r_obj_isstringempty (signature->subject) || !r_str_isequal (&publisher->subject->sr, &signature->subject->sr, FALSE))
		return FALSE;

	if (ptr_rule->binding == AUTORULE_BINDING_CERTIFICATE)
	{
		if (r_obj_isstringempty (publisher->signer_thumbprint) || r_obj_isstringempty (signature->signer_thumbprint) || !r_str_isequal (&publisher->signer_thumbprint->sr, &signature->signer_thumbprint->sr, TRUE))
			return FALSE;
	}
	else
	{
		if (!autorule_issameissuer (publisher->issuer_thumbprint, publisher->issuer_org, publisher->pca_key, signature))
			return FALSE;
	}

	if (!r_obj_isstringempty (publisher->original_filename) && !autorule_isequalstring (publisher->original_filename, signature->original_filename, TRUE))
		return FALSE;

	if (!r_obj_isstringempty (publisher->product_name) && !autorule_isequalstring (publisher->product_name, signature->product_name, TRUE))
		return FALSE;

	return TRUE;
}

BOOLEAN autorule_isupdatablesignature (
	_In_ PITEM_AUTORULE ptr_rule,
	_In_ PAUTORULE_SIGNATURE signature
)
{
	if (!ptr_rule->is_publisher || signature->status != ERROR_SUCCESS)
		return FALSE;

	if (r_obj_isstringempty (ptr_rule->publisher.subject) || r_obj_isstringempty (signature->subject) || !r_str_isequal (&ptr_rule->publisher.subject->sr, &signature->subject->sr, FALSE))
		return FALSE;

	// an older version would be a downgrade
	if (ptr_rule->version_min && (!signature->is_versioninfo || signature->file_version < ptr_rule->version_min))
		return FALSE;

	return !autorule_issamesignaturevalues (ptr_rule, signature);
}

static VOID autorule_logsignature (
	_In_ PR_STRING path,
	_In_ PAUTORULE_SIGNATURE signature
)
{
	if (signature->is_checked)
	{
		r_log_v (
			LOG_LEVEL_INFO,
			NULL,
			L"app_autorule_verify",
			0,
			L"signature %s (0x%08" TEXT (PRIX32) L")%s, %" TEXT (PR_ULONG) L" ms, signer [%s], issuer [%s], pca [%s]: %s",
			(signature->status == ERROR_SUCCESS) ? L"valid" : L"not valid",
			(UINT32)signature->status,
			signature->is_catalog ? L", catalog" : L"",
			signature->elapsed_ms,
			r_obj_getstringordefault (signature->subject, L"-"),
			r_obj_getstringordefault (signature->issuer_name, L"-"),
			r_obj_getstringordefault (signature->pca_name, L"-"),
			path->buffer
		);
	}

	if (signature->is_hashchecked)
	{
		r_log_v (
			LOG_LEVEL_INFO,
			NULL,
			L"app_autorule_hash",
			0,
			L"hash %s (0x%08" TEXT (PRIX32) L"), %" TEXT (PR_ULONG) L" ms, sha-256 [%s]: %s",
			signature->content_hash ? L"read" : ((signature->hash_status == STATUS_FILE_TOO_LARGE) ? L"not read, file too large" : L"not read"),
			(UINT32)signature->hash_status,
			signature->hash_elapsed_ms,
			r_obj_getstringordefault (signature->content_hash, L"-"),
			path->buffer
		);
	}
}

// signature may come checked already (one check per file)
static BOOLEAN autorule_evaluatepath (
	_In_ PR_STRING path,
	_In_ ULONG app_hash,
	_Inout_ PAUTORULE_SIGNATURE signature,
	_Out_ PAUTORULE_MATCH match
)
{
	PITEM_AUTORULE best_allow = NULL;
	PITEM_AUTORULE best_block = NULL;
	PITEM_AUTORULE ptr_rule;
	PR_LIST rules;

	RtlZeroMemory (match, sizeof (AUTORULE_MATCH));

	if (r_obj_isstringempty (path) || !autorule_iscandidate (app_hash))
		return FALSE;

	rules = autorule_getsnapshot ();

	for (ULONG_PTR i = 0; i < r_obj_getlistsize (rules); i++)
	{
		ptr_rule = (PITEM_AUTORULE)r_obj_getlistitem (rules, i);

		if (!ptr_rule || !ptr_rule->is_enabled || ptr_rule->rule_status != AUTORULE_STATUS_OK)
			continue;

		// the signature is checked here on the first rule that needs it, without any lock
		if (!autorule_matchfile (ptr_rule, &path->sr, signature))
			continue;

		if (ptr_rule->is_block)
		{
			if (!best_block || autorule_compare (ptr_rule, best_block) > 0)
				best_block = ptr_rule;
		}
		else
		{
			if (!best_allow || autorule_compare (ptr_rule, best_allow) > 0)
				best_allow = ptr_rule;
		}
	}

	if (best_block)
	{
		match->rule = r_obj_reference (best_block);

		if (best_allow)
			match->conflict = r_obj_reference (best_allow);
	}
	else if (best_allow)
	{
		match->rule = r_obj_reference (best_allow);
	}

	// the content the deciding rule accepted, for the app monitor
	if (match->rule && match->rule->is_publisher && signature->is_checked && signature->status == ERROR_SUCCESS && signature->file_hash)
	{
		match->file_hash = r_obj_reference (signature->file_hash);
	}
	else if (match->rule && match->rule->is_hash && signature->content_hash)
	{
		match->file_hash = r_obj_reference (signature->content_hash);
	}

	// the file may become the rule's reference (autorule_onappadded)
	if (match->rule && match->rule->is_publisher && signature->is_checked)
		match->is_samevalues = autorule_issamesignaturevalues (match->rule, signature);

	r_obj_dereference (rules);

	return (match->rule != NULL);
}

BOOLEAN autorule_evaluate (
	_In_ PITEM_APP ptr_app,
	_Out_ PAUTORULE_MATCH match
)
{
	AUTORULE_SIGNATURE signature = {0};
	BOOLEAN is_match;

	RtlZeroMemory (match, sizeof (AUTORULE_MATCH));

	if (ptr_app->type != DATA_APP_REGULAR || r_obj_isstringempty (ptr_app->original_path))
		return FALSE;

	is_match = autorule_evaluatepath (ptr_app->original_path, ptr_app->app_hash, &signature, match);

	autorule_logsignature (ptr_app->original_path, &signature);

	autorule_deletesignature (&signature);

	return is_match;
}

VOID autorule_deletematch (
	_Inout_ PAUTORULE_MATCH match
)
{
	if (match->rule)
		r_obj_clearreference ((PVOID_PTR)&match->rule);

	if (match->conflict)
		r_obj_clearreference ((PVOID_PTR)&match->conflict);

	if (match->file_hash)
		r_obj_clearreference ((PVOID_PTR)&match->file_hash);
}

VOID autorule_setdecision (
	_Inout_ PITEM_APP ptr_app,
	_In_ PAUTORULE_MATCH match
)
{
	if (!match->rule)
		return;

	// the same result as the notification's buttons (notifications_command): allow, or block
	// without asking again
	ptr_app->is_enabled = !match->rule->is_block;
	ptr_app->is_silent = !!match->rule->is_block;

	if (!match->rule->is_block && match->rule->is_lockdownallowed)
		ptr_app->is_lockdownallowed = TRUE;

	ptr_app->autorule_id = match->rule->rule_id;
	ptr_app->autorule_time = r_unixtime_now ();

	// the entry is not in the table yet, no lock needed
	if (match->file_hash)
		r_obj_movereference ((PVOID_PTR)&ptr_app->hash, r_obj_reference (match->file_hash));

	autorule_setstate (ptr_app);
}

static UINT8 autorule_getstate (
	_In_ PITEM_APP ptr_app
)
{
	UINT8 state = 0;

	if (ptr_app->is_enabled)
		state |= AUTORULE_STATE_ENABLED;

	if (ptr_app->is_silent)
		state |= AUTORULE_STATE_SILENT;

	if (ptr_app->is_lockdownallowed)
		state |= AUTORULE_STATE_LOCKDOWNALLOWED;

	return state;
}

VOID autorule_setstate (
	_Inout_ PITEM_APP ptr_app
)
{
	ptr_app->autorule_state = autorule_getstate (ptr_app);
}

BOOLEAN autorule_isoverridden (
	_In_ PITEM_APP ptr_app,
	_In_opt_ PR_HASHTABLE apps_with_rules
)
{
	// loaded as autorule_override: autorule_id still names the rule, for the source text
	if (ptr_app->is_autoruleoverride)
		return TRUE;

	if (!_InterlockedCompareExchange ((volatile LONG *)&ptr_app->autorule_id, 0, 0))
		return FALSE;

	if (autorule_getstate (ptr_app) != ptr_app->autorule_state || apptimer_isset (ptr_app))
		return TRUE;

	if (apps_with_rules)
		return (r_obj_findhashtable (apps_with_rules, ptr_app->app_hash) != NULL);

	return rulesfile_isapphaverule (ptr_app->app_hash, TRUE);
}

static VOID autorule_log (
	_In_ PITEM_APP ptr_app,
	_In_ PAUTORULE_MATCH match,
	_In_ ENUM_AUTORULE_TRIGGER trigger
)
{
	PITEM_AUTORULE ptr_rule;
	LPCWSTR path;

	ptr_rule = match->rule;
	path = ptr_app->original_path->buffer;

	r_log_v (
		LOG_LEVEL_INFO,
		NULL,
		L"app_autorule_apply",
		0,
		L"%s, rule %" TEXT (PR_ULONG) L" [%s], %s: %s",
		ptr_rule->is_block ? L"block" : L"allow",
		ptr_rule->rule_id,
		ptr_rule->name->buffer,
		(trigger == AUTORULE_TRIGGER_STARTUP) ? L"startup" : ((trigger == AUTORULE_TRIGGER_APPLY) ? L"apply" : L"connect"),
		path
	);

	if (match->conflict)
	{
		r_log_v (
			LOG_LEVEL_WARNING,
			NULL,
			L"app_autorule_apply",
			0,
			L"conflict, block rule %" TEXT (PR_ULONG) L" [%s] wins over allow rule %" TEXT (PR_ULONG) L" [%s]: %s",
			ptr_rule->rule_id,
			ptr_rule->name->buffer,
			match->conflict->rule_id,
			match->conflict->name->buffer,
			path
		);
	}

	// Only allow rules require a signature or hash for filename wildcards and, when configured,
	// writable paths.
	if (ptr_rule->is_block || ptr_rule->is_publisher || ptr_rule->is_hash)
		return;

	if (ptr_rule->is_userwritable)
	{
		r_log_v (
			LOG_LEVEL_WARNING,
			NULL,
			L"app_autorule_check",
			0,
			L"rule %" TEXT (PR_ULONG) L" [%s] allows a file in a folder normal users can write to, without a publisher condition: %s",
			ptr_rule->rule_id,
			ptr_rule->name->buffer,
			path
		);
	}
}

static LPCWSTR autorule_getsafeformat (
	_In_opt_ LPCWSTR format,
	_In_ ULONG expected,
	_In_ LPCWSTR fallback
)
{
	ULONG count = 0;

	if (!format)
		return fallback;

	for (LPCWSTR ptr = format; *ptr; ptr++)
	{
		if (*ptr != L'%')
			continue;

		ptr += 1;

		if (*ptr == L'%')
			continue; // escaped percent sign, consumes no argument

		if (*ptr != L's' || ++count > expected)
			return fallback;
	}

	return (count == expected) ? format : fallback;
}

static VOID autorule_showconflict (
	_In_ PITEM_APP ptr_app,
	_In_ PAUTORULE_MATCH match
)
{
	WCHAR title[128];
	PR_STRING display_name;
	PR_STRING text;
	HWND hwnd;
	ULONG icon_id = NIIF_WARNING;

	hwnd = app_frame_gethwnd ();

	if (!hwnd)
		return;

	if (!r_config_getboolean (CFG_NOTIFICATIONS_SOUND, TRUE, NULL))
		icon_id |= NIIF_NOSOUND;

	display_name = appinfo_getdisplayname (ptr_app);

	r_str_printf (title, RTL_NUMBER_OF (title), L"%s - %s", r_app_getname (), r_obj_getstringordefault (display_name, L"<noname>"));

	text = r_format_string (
		autorule_getsafeformat (r_locale_getstring (IDS_AUTORULE_CONFLICT), 2, L"Blocked because of the conflicting rules \"%s\" and \"%s\"."),
		match->conflict->name->buffer,
		match->rule->name->buffer
	);

	r_tray_popup (hwnd, &GUID_TrayIcon, icon_id, title, text->buffer);

	r_obj_dereference (text);

	if (display_name)
		r_obj_dereference (display_name);
}

typedef struct AUTORULE_NOTICE_ITEM
{
	PITEM_AUTORULE rule; // referenced
	PR_STRING app_name; // the first entry, for a notice about a single one
	ULONG count;
} AUTORULE_NOTICE_ITEM, *PAUTORULE_NOTICE_ITEM;

BOOLEAN autorule_isnoticeenabled ()
{
	return r_config_getboolean (CFG_NOTIFICATIONS_AUTO_RULES, FALSE, NULL);
}

VOID autorule_initnotice (
	_Out_ PAUTORULE_NOTICE notice
)
{
	notice->items = r_obj_createarray (sizeof (AUTORULE_NOTICE_ITEM), 0x04, NULL);
}

static VOID autorule_addnotice (
	_Inout_ PAUTORULE_NOTICE notice,
	_In_ PITEM_APP ptr_app,
	_In_ PITEM_AUTORULE ptr_rule
)
{
	AUTORULE_NOTICE_ITEM new_item = {0};
	PAUTORULE_NOTICE_ITEM item;

	for (ULONG_PTR i = 0; i < r_obj_getarraysize (notice->items); i++)
	{
		item = (PAUTORULE_NOTICE_ITEM)r_obj_getarrayitem (notice->items, i);

		if (item && item->rule->rule_id == ptr_rule->rule_id)
		{
			item->count += 1;
			return;
		}
	}

	new_item.rule = r_obj_reference (ptr_rule);
	new_item.app_name = appinfo_getdisplayname (ptr_app);
	new_item.count = 1;

	r_obj_addarrayitem (notice->items, &new_item, NULL);
}

static PR_STRING autorule_formatnotice (
	_In_ PAUTORULE_NOTICE_ITEM item
)
{
	WCHAR count_string[16];

	if (item->count == 1)
	{
		return r_format_string (
			autorule_getsafeformat (r_locale_getstring (item->rule->is_block ? IDS_AUTORULE_NOTIFY_BLOCK : IDS_AUTORULE_NOTIFY_ALLOW), 2, item->rule->is_block ? L"%s blocked by rule \"%s\"." : L"%s allowed by rule \"%s\"."),
			r_obj_getstringordefault (item->app_name, L"<noname>"),
			item->rule->name->buffer
		);
	}

	r_str_fromulong (count_string, RTL_NUMBER_OF (count_string), item->count);

	return r_format_string (
		autorule_getsafeformat (r_locale_getstring (item->rule->is_block ? IDS_AUTORULE_NOTIFY_BLOCK_MANY : IDS_AUTORULE_NOTIFY_ALLOW_MANY), 2, item->rule->is_block ? L"%s apps blocked by rule \"%s\"." : L"%s apps allowed by rule \"%s\"."),
		count_string,
		item->rule->name->buffer
	);
}

VOID autorule_flushnotice (
	_Inout_ PAUTORULE_NOTICE notice
)
{
	R_STRINGBUILDER sb;
	PAUTORULE_NOTICE_ITEM item;
	PR_STRING string;
	HWND hwnd;
	ULONG icon_id = NIIF_INFO;

	if (!notice->items || !r_obj_getarraysize (notice->items))
		return;

	hwnd = app_frame_gethwnd ();

	if (hwnd && autorule_isnoticeenabled ())
	{
		r_obj_initializestringbuilder (&sb, 0x80);

		for (ULONG_PTR i = 0; i < r_obj_getarraysize (notice->items); i++)
		{
			item = (PAUTORULE_NOTICE_ITEM)r_obj_getarrayitem (notice->items, i);

			if (!item)
				continue;

			string = autorule_formatnotice (item);

			if (i)
				r_obj_appendstringbuilder (&sb, L"\r\n");

			r_obj_appendstringbuilder2 (&sb, &string->sr);

			r_obj_dereference (string);
		}

		string = r_obj_finalstringbuilder (&sb);

		if (!r_config_getboolean (CFG_NOTIFICATIONS_SOUND, TRUE, NULL))
			icon_id |= NIIF_NOSOUND;

		r_tray_popup (hwnd, &GUID_TrayIcon, icon_id, r_app_getname (), string->buffer);

		// the balloon itself cannot be read back, the error log can
		r_log_v (LOG_LEVEL_INFO, NULL, L"app_autorule_notify", 0, L"%s", string->buffer);

		r_obj_deletestringbuilder (&sb);
	}

	autorule_deletenotice (notice);

	notice->items = r_obj_createarray (sizeof (AUTORULE_NOTICE_ITEM), 0x04, NULL);
}

VOID autorule_deletenotice (
	_Inout_ PAUTORULE_NOTICE notice
)
{
	PAUTORULE_NOTICE_ITEM item;

	if (!notice->items)
		return;

	for (ULONG_PTR i = 0; i < r_obj_getarraysize (notice->items); i++)
	{
		item = (PAUTORULE_NOTICE_ITEM)r_obj_getarrayitem (notice->items, i);

		if (!item)
			continue;

		r_obj_dereference (item->rule);

		if (item->app_name)
			r_obj_dereference (item->app_name);
	}

	r_obj_clearreference ((PVOID_PTR)&notice->items);
}

// the same rule apart from its reference file, a copy autorule_movereference made
static BOOLEAN autorule_isreferencecopy (
	_In_ PITEM_AUTORULE rule1,
	_In_ PITEM_AUTORULE rule2
)
{
	PR_STRING strings1[] = {
		rule1->name,
		rule1->comment,
		rule1->path_pattern,
		rule1->publisher.subject,
		rule1->publisher.binding,
		rule1->publisher.issuer_name,
		rule1->publisher.issuer_thumbprint,
		rule1->publisher.issuer_org,
		rule1->publisher.pca_key,
		rule1->publisher.pca_name,
		rule1->publisher.signer_thumbprint,
		rule1->publisher.original_filename,
		rule1->publisher.product_name,
		rule1->publisher.version_min,
		rule1->publisher.check,
		rule1->publisher.hashes,
	};

	PR_STRING strings2[] = {
		rule2->name,
		rule2->comment,
		rule2->path_pattern,
		rule2->publisher.subject,
		rule2->publisher.binding,
		rule2->publisher.issuer_name,
		rule2->publisher.issuer_thumbprint,
		rule2->publisher.issuer_org,
		rule2->publisher.pca_key,
		rule2->publisher.pca_name,
		rule2->publisher.signer_thumbprint,
		rule2->publisher.original_filename,
		rule2->publisher.product_name,
		rule2->publisher.version_min,
		rule2->publisher.check,
		rule2->publisher.hashes,
	};

	if (rule1->rule_id != rule2->rule_id || rule1->timestamp != rule2->timestamp || rule1->rule_status != rule2->rule_status)
		return FALSE;

	if (!rule1->is_enabled != !rule2->is_enabled || !rule1->is_block != !rule2->is_block || !rule1->is_lockdownallowed != !rule2->is_lockdownallowed)
		return FALSE;

	for (ULONG_PTR i = 0; i < RTL_NUMBER_OF (strings1); i++)
	{
		if (!autorule_isequalstring (strings1[i], strings2[i], FALSE))
			return FALSE;
	}

	return TRUE;
}

// puts new_rule in place of the listed object old_rule; FALSE when old_rule is not listed (any
// more), a rule saved in between stays
static BOOLEAN autorule_replacelisted (
	_In_ PITEM_AUTORULE old_rule,
	_In_ PITEM_AUTORULE new_rule
)
{
	BOOLEAN is_replaced = FALSE;

	r_queuedlock_acquireexclusive (&lock_autorules);

	for (ULONG_PTR i = 0; i < r_obj_getlistsize (g_autorules_list); i++)
	{
		if ((PITEM_AUTORULE)r_obj_getlistitem (g_autorules_list, i) == old_rule)
		{
			// the list dereferences the old object, a snapshot still holding it keeps it alive
			r_obj_setlistitem (g_autorules_list, i, r_obj_reference (new_rule));

			is_replaced = TRUE;

			break;
		}
	}

	r_queuedlock_releaseexclusive (&lock_autorules);

	return is_replaced;
}

static BOOLEAN autorule_getwritetime (
	_In_ PR_STRING path,
	_Out_ PULARGE_INTEGER write_time
)
{
	WIN32_FILE_ATTRIBUTE_DATA data;

	write_time->QuadPart = 0;

	if (!GetFileAttributesExW (path->buffer, GetFileExInfoStandard, &data))
		return FALSE;

	write_time->LowPart = data.ftLastWriteTime.dwLowDateTime;
	write_time->HighPart = data.ftLastWriteTime.dwHighDateTime;

	return TRUE;
}

// A file ptr_rule decided with the values it saved becomes the reference of the listed rule, in
// place of a reference that is gone or older (with several versions found at the start, the
// newest). The listed rule is replaced by a copy, a listed rule is never changed; only while it is
// still ptr_rule or such a copy of it, so a rule saved in the editor in between stays.
static VOID autorule_movereference (
	_In_ PITEM_AUTORULE ptr_rule,
	_In_ PR_STRING path
)
{
	AUTORULE_PUBLISHER publisher;
	ULARGE_INTEGER old_time;
	ULARGE_INTEGER new_time;
	PITEM_AUTORULE ptr_listed;
	PITEM_AUTORULE new_rule;
	PR_STRING expanded = NULL;
	BOOLEAN is_kept = FALSE;

	if (!autorule_getwritetime (path, &new_time))
		return;

	ptr_listed = autorule_getbyid (ptr_rule->rule_id);

	if (!ptr_listed)
		return;

	if (ptr_listed != ptr_rule && !autorule_isreferencecopy (ptr_listed, ptr_rule))
	{
		r_obj_dereference (ptr_listed);
		return;
	}

	if (!r_obj_isstringempty (ptr_listed->publisher.reference) && autorule_expandvariables (&ptr_listed->publisher.reference->sr, &expanded))
	{
		is_kept = r_str_isequal (&expanded->sr, &path->sr, TRUE) || (autorule_getwritetime (expanded, &old_time) && old_time.QuadPart >= new_time.QuadPart);

		r_obj_dereference (expanded);
	}

	if (is_kept)
	{
		r_obj_dereference (ptr_listed);
		return;
	}

	autorule_copypublisher (&publisher, &ptr_listed->publisher);

	r_obj_movereference ((PVOID_PTR)&publisher.reference, autorule_unexpandpath (path));

	new_rule = autorule_create (
		ptr_listed->name,
		ptr_listed->comment,
		ptr_listed->path_pattern,
		&publisher,
		ptr_listed->rule_id,
		ptr_listed->timestamp,
		!!ptr_listed->is_enabled,
		!!ptr_listed->is_block,
		!!ptr_listed->is_lockdownallowed
	);

	autorule_deletepublisher (&publisher);

	if (autorule_replacelisted (ptr_listed, new_rule))
	{
		r_log_v (
			LOG_LEVEL_INFO,
			NULL,
			L"app_autorule_reference",
			0,
			L"rule %" TEXT (PR_ULONG) L" [%s] takes its reference from the file it decided, was %s: %s",
			new_rule->rule_id,
			new_rule->name->buffer,
			r_obj_getstringordefault (ptr_listed->publisher.reference, L"-"),
			new_rule->publisher.reference->buffer
		);
	}

	r_obj_dereference (new_rule);
	r_obj_dereference (ptr_listed);
}

VOID autorule_onappadded (
	_In_ PITEM_APP ptr_app,
	_In_ PAUTORULE_MATCH match,
	_In_ ENUM_AUTORULE_TRIGGER trigger,
	_Inout_opt_ PAUTORULE_NOTICE notice
)
{
	AUTORULE_NOTICE single_notice = {0};

	if (!match->rule)
		return;

	autorule_log (ptr_app, match, trigger);

	// a new version the rule takes as it is: its reference follows (a rule applied in the editor
	// keeps the reference chosen there)
	if (match->is_samevalues && trigger != AUTORULE_TRIGGER_APPLY && !r_obj_isstringempty (ptr_app->original_path))
		autorule_movereference (match->rule, ptr_app->original_path);

	// the conflict is told whatever the notice option says, and it says more than the notice
	if (match->conflict)
	{
		autorule_showconflict (ptr_app, match);
	}
	else if (autorule_isnoticeenabled ())
	{
		if (notice)
		{
			autorule_addnotice (notice, ptr_app, match->rule);
		}
		else
		{
			autorule_initnotice (&single_notice);
			autorule_addnotice (&single_notice, ptr_app, match->rule);
			autorule_flushnotice (&single_notice);
			autorule_deletenotice (&single_notice);
		}
	}

	// a silent entry needs no filter: without one the default block applies. The startup scan
	// decides in the background, when the full install at startup may have run already; the
	// queue creates the filter only while filters are installed (wfp_flushqueuedfilters_locked),
	// so a rule applied while they are off leaves it to the next install.
	if (ptr_app->is_enabled && (trigger != AUTORULE_TRIGGER_APPLY || wfp_isfiltersinstalled ()))
		wfp_queueappfilters (ptr_app);

	// an entry trusted by its rule brings the "Trusted apps" tab and its row, posted to the main
	// window. The startup scan updates the tab once at its end (autoruleui_ondecided).
	if (ptr_app->is_lockdownallowed && trigger != AUTORULE_TRIGGER_STARTUP)
		events_post (WM_TRUSTED_UPDATETAB, 0, 0);
}

BOOLEAN autorule_isnotifysuppressed (
	_In_ PITEM_APP ptr_app
)
{
	return ptr_app->autorule_id && ptr_app->is_enabled && !autorule_isoverridden (ptr_app, NULL);
}

#define AUTORULE_VERSION_SEGMENTS_MAX 64

// 0 when there are more than count_max segments
static ULONG autorule_splitsegments (
	_In_ PR_STRINGREF path,
	_Out_writes_ (count_max) PR_STRINGREF segments,
	_In_ ULONG count_max
)
{
	R_STRINGREF remaining_sr;
	R_STRINGREF first_sr;
	R_STRINGREF rest_sr;
	ULONG count = 0;

	remaining_sr = *path;

	while (remaining_sr.length)
	{
		if (count >= count_max)
			return 0;

		if (r_str_splitatchar (&remaining_sr, OBJ_NAME_PATH_SEPARATOR, &first_sr, &rest_sr))
		{
			segments[count++] = first_sr;
			remaining_sr = rest_sr;
		}
		else
		{
			segments[count++] = remaining_sr;
			remaining_sr.length = 0;
		}
	}

	return count;
}

_Ret_maybenull_
PR_STRING autorule_getversionpattern (
	_In_ PR_STRINGREF new_path,
	_In_ PR_STRINGREF old_path
)
{
	R_STRINGREF new_segments[AUTORULE_VERSION_SEGMENTS_MAX];
	R_STRINGREF old_segments[AUTORULE_VERSION_SEGMENTS_MAX];
	R_STRINGBUILDER sb;
	R_STRINGREF prefix_sr;
	PR_STRING string;
	ULONG_PTR prefix_length = 0;
	ULONG_PTR length;
	ULONG count;
	ULONG first;
	ULONG differ = 0;

	count = autorule_splitsegments (new_path, new_segments, RTL_NUMBER_OF (new_segments));

	if (count < 3 || count != autorule_splitsegments (old_path, old_segments, RTL_NUMBER_OF (old_segments)))
		return NULL;

	// the drive and the first folder after it stay literal, as in the folder chain of the editor
	first = (new_segments[0].length == 2 * sizeof (WCHAR) && new_segments[0].buffer[1] == L':') ? 2 : 1;

	for (ULONG i = 0; i < count; i++)
	{
		if (r_str_isequal (&new_segments[i], &old_segments[i], TRUE))
			continue;

		if (differ || i < first || i + 1 >= count)
			return NULL;

		differ = i;
	}

	if (!differ)
		return NULL;

	// the folder up to its first digit, as a click in the folder chain of the editor makes it
	length = new_segments[differ].length / sizeof (WCHAR);

	while (prefix_length < length && (new_segments[differ].buffer[prefix_length] < L'0' || new_segments[differ].buffer[prefix_length] > L'9'))
		prefix_length += 1;

	prefix_sr.buffer = new_segments[differ].buffer;
	prefix_sr.length = prefix_length * sizeof (WCHAR);

	if (prefix_length == length || !r_str_isstartswith (&old_segments[differ], &prefix_sr, TRUE))
		prefix_sr.length = 0;

	r_obj_initializestringbuilder (&sb, new_path->length / sizeof (WCHAR) + 1);

	for (ULONG i = 0; i < count; i++)
	{
		if (i)
			r_obj_appendstringbuilder (&sb, L"\\");

		if (i == differ)
		{
			if (prefix_sr.length)
				r_obj_appendstringbuilder2 (&sb, &prefix_sr);

			r_obj_appendstringbuilder (&sb, L"*");
		}
		else
		{
			r_obj_appendstringbuilder2 (&sb, &new_segments[i]);
		}
	}

	string = r_obj_createstring2 (&sb.string->sr);

	r_obj_deletestringbuilder (&sb);

	return string;
}

_Ret_maybenull_
PR_STRING autorule_extendpattern (
	_In_ PR_STRINGREF pattern,
	_In_ PR_STRINGREF path
)
{
	R_STRINGREF pattern_segments[AUTORULE_VERSION_SEGMENTS_MAX];
	R_STRINGREF path_segments[AUTORULE_VERSION_SEGMENTS_MAX];
	R_STRINGBUILDER sb;
	R_STRINGREF prefix_sr;
	PR_STRING string;
	ULONG_PTR prefix_length = 0;
	ULONG_PTR length;
	ULONG count;
	ULONG first;
	ULONG differ = 0;

	count = autorule_splitsegments (path, path_segments, RTL_NUMBER_OF (path_segments));

	if (count < 3 || count != autorule_splitsegments (pattern, pattern_segments, RTL_NUMBER_OF (pattern_segments)))
		return NULL;

	// the drive (or the variable in front) and the first folder after it stay as they are
	first = (path_segments[0].length == 2 * sizeof (WCHAR) && path_segments[0].buffer[1] == L':') ? 2 : 1;

	for (ULONG i = 0; i < count; i++)
	{
		if (autorule_matchsegment (pattern_segments[i].buffer, pattern_segments[i].length / sizeof (WCHAR), path_segments[i].buffer, path_segments[i].length / sizeof (WCHAR)))
			continue;

		if (differ || i < first || i + 1 >= count)
			return NULL;

		differ = i;
	}

	if (!differ)
		return NULL;

	// the folder of path up to its first digit, kept when the pattern's folder starts with it
	length = path_segments[differ].length / sizeof (WCHAR);

	while (prefix_length < length && (path_segments[differ].buffer[prefix_length] < L'0' || path_segments[differ].buffer[prefix_length] > L'9'))
		prefix_length += 1;

	prefix_sr.buffer = path_segments[differ].buffer;
	prefix_sr.length = prefix_length * sizeof (WCHAR);

	if (prefix_length == length || !r_str_isstartswith (&pattern_segments[differ], &prefix_sr, TRUE))
		prefix_sr.length = 0;

	r_obj_initializestringbuilder (&sb, pattern->length / sizeof (WCHAR) + 1);

	for (ULONG i = 0; i < count; i++)
	{
		if (i)
			r_obj_appendstringbuilder (&sb, L"\\");

		if (i == differ)
		{
			if (prefix_sr.length)
				r_obj_appendstringbuilder2 (&sb, &prefix_sr);

			r_obj_appendstringbuilder (&sb, L"*");
		}
		else
		{
			r_obj_appendstringbuilder2 (&sb, &pattern_segments[i]);
		}
	}

	string = r_obj_createstring2 (&sb.string->sr);

	r_obj_deletestringbuilder (&sb);

	return string;
}

_Ret_maybenull_
PR_STRING autorule_getextendedpattern (
	_In_ PITEM_AUTORULE ptr_rule,
	_In_ PR_STRING path
)
{
	ENUM_AUTORULE_PATTERN status;
	PR_STRING normalized = NULL;
	PR_STRING unexpanded;
	PR_STRING pattern;

	if (!ptr_rule->path_pattern_exp || autorule_matchpath (&ptr_rule->path_pattern_exp->sr, &path->sr))
		return NULL;

	// as it was entered, so its variables stay
	unexpanded = autorule_unexpandpath (path);

	pattern = autorule_extendpattern (&ptr_rule->path_pattern->sr, &unexpanded->sr);

	r_obj_dereference (unexpanded);

	if (!pattern)
		pattern = autorule_extendpattern (&ptr_rule->path_pattern_exp->sr, &path->sr);

	if (!pattern)
		return NULL;

	// still a valid pattern (at most two "*") that takes the file
	status = autorule_normalizepattern (&pattern->sr, &normalized, NULL);

	if (status != AUTORULE_PATTERN_OK || !autorule_matchpath (&normalized->sr, &path->sr))
		r_obj_clearreference ((PVOID_PTR)&pattern);

	if (normalized)
		r_obj_dereference (normalized);

	return pattern;
}

BOOLEAN autorule_isnewversionenabled ()
{
	return r_config_getboolean (CFG_NOTIFICATIONS_NEW_VERSION, TRUE, NULL);
}

static BOOLEAN autorule_issamepublisher (
	_In_ PAUTORULE_SIGNATURE new_signature,
	_In_ PAUTORULE_SIGNATURE old_signature
)
{
	if (new_signature->status != ERROR_SUCCESS || old_signature->status != ERROR_SUCCESS)
		return FALSE;

	if (r_obj_isstringempty (new_signature->subject) || r_obj_isstringempty (old_signature->subject))
		return FALSE;

	if (!r_str_isequal (&new_signature->subject->sr, &old_signature->subject->sr, FALSE))
		return FALSE;

	return autorule_issameissuer (new_signature->issuer_thumbprint, new_signature->issuer_org, new_signature->pca_key, old_signature);
}

static BOOLEAN autorule_isusableallowrule (
	_In_ PITEM_AUTORULE ptr_rule
)
{
	return ptr_rule->is_enabled && !ptr_rule->is_block && ptr_rule->rule_status == AUTORULE_STATUS_OK;
}

// with rule_id only that rule, when it is usable; referenced
_Ret_maybenull_
static PITEM_AUTORULE autorule_findallowrule (
	_In_ PR_LIST rules,
	_In_opt_ PR_STRING path,
	_In_ ULONG rule_id
)
{
	PITEM_AUTORULE ptr_rule;
	PITEM_AUTORULE best_rule = NULL;

	for (ULONG_PTR i = 0; i < r_obj_getlistsize (rules); i++)
	{
		ptr_rule = (PITEM_AUTORULE)r_obj_getlistitem (rules, i);

		if (!ptr_rule || !autorule_isusableallowrule (ptr_rule))
			continue;

		if (rule_id)
		{
			if (ptr_rule->rule_id == rule_id)
				return r_obj_reference (ptr_rule);

			continue;
		}

		if (!path || !ptr_rule->path_pattern_exp || !autorule_matchpath (&ptr_rule->path_pattern_exp->sr, &path->sr))
			continue;

		if (!best_rule || autorule_compare (ptr_rule, best_rule) > 0)
			best_rule = ptr_rule;
	}

	return best_rule ? r_obj_reference (best_rule) : NULL;
}

// checks the signature or the hash of the new file
static VOID autorule_suggestrule (
	_Inout_ PITEM_APP ptr_app,
	_In_ PITEM_AUTORULE ptr_rule,
	_In_opt_ PITEM_APP ptr_found,
	_In_ BOOLEAN is_cover
)
{
	AUTORULE_SIGNATURE signature = {0};
	PITEM_AUTORULE ptr_candidate = NULL;
	PR_STRING pattern = NULL;
	LPCWSTR reason = NULL;
	BOOLEAN is_suggested = FALSE;
	BOOLEAN is_newfile = FALSE;

	if (!is_cover)
	{
		pattern = autorule_getextendedpattern (ptr_rule, ptr_app->original_path);

		if (!pattern)
			reason = L"its pattern cannot be widened to";
	}

	if (!reason)
	{
		// the rule as it would be after the change, to see whether its check takes the new file
		ptr_candidate = autorule_create (ptr_rule->name, ptr_rule->comment, pattern ? pattern : ptr_rule->path_pattern, &ptr_rule->publisher, ptr_rule->rule_id, ptr_rule->timestamp, TRUE, FALSE, !!ptr_rule->is_lockdownallowed);

		if (ptr_candidate->rule_status != AUTORULE_STATUS_OK)
		{
			reason = L"the widened rule would not apply to";
		}
		else if (autorule_matchfile (ptr_candidate, &ptr_app->original_path->sr, &signature))
		{
			// the pattern alone was missing; a rule that took the path would have decided
			is_suggested = !is_cover;
		}
		else if (ptr_rule->is_hash)
		{
			is_newfile = signature.content_hash && ptr_rule->hash_entries && r_obj_getarraysize (ptr_rule->hash_entries) < AUTORULE_HASHES_MAX;
			is_suggested = is_newfile;
		}
		else if (ptr_rule->is_publisher)
		{
			// matchfile may have stopped before the signature (place of a rule with a publisher alone)
			if (!signature.is_checked)
				autorule_checksignature (&ptr_app->original_path->sr, &signature);

			is_newfile = autorule_isupdatablesignature (ptr_rule, &signature);
			is_suggested = is_newfile;
		}

		if (!is_suggested && !reason)
			reason = L"its check does not take";
	}

	if (is_suggested)
	{
		_InterlockedExchange (&ptr_app->is_newversionfile, is_newfile);
		_InterlockedExchange (&ptr_app->newversion_hash, ptr_found ? (LONG)ptr_found->app_hash : 0);
		_InterlockedExchange (&ptr_app->newversion_rule, (LONG)ptr_rule->rule_id);
	}

	// the check of the same file by autorule_evaluate is logged already
	r_log_v (
		LOG_LEVEL_INFO,
		NULL,
		L"app_autorule_newversion",
		0,
		is_suggested ? L"suggested rule %" TEXT (PR_ULONG) L" [%s]%s%s%s, no new rule: %s" : L"not suggested, rule %" TEXT (PR_ULONG) L" [%s] takes the path or an older version, %s%s%s: %s",
		ptr_rule->rule_id,
		ptr_rule->name->buffer,
		is_suggested ? (pattern ? L" widened to " : L"") : reason,
		is_suggested ? (pattern ? pattern->buffer : L"") : L"",
		is_suggested ? (is_newfile ? L" with the new file" : L"") : L" the file",
		ptr_app->original_path->buffer
	);

	autorule_deletesignature (&signature);

	if (ptr_candidate)
		r_obj_dereference (ptr_candidate);

	if (pattern)
		r_obj_dereference (pattern);
}

VOID autorule_findnewversion (
	_Inout_ PITEM_APP ptr_app
)
{
	AUTORULE_SIGNATURE new_signature = {0};
	AUTORULE_SIGNATURE old_signature = {0};
	PITEM_AUTORULE ptr_rule;
	PITEM_APP ptr_other = NULL;
	PITEM_APP ptr_found = NULL;
	PR_STRING pattern = NULL;
	PR_STRING string;
	PR_LIST rules;
	ULONG_PTR enum_key = 0;
	ULONG rule_id = 0;
	BOOLEAN is_publisher;
	BOOLEAN is_suggested;

	if (ptr_app->type != DATA_APP_REGULAR || r_obj_isstringempty (ptr_app->original_path) || !autorule_iscandidate (ptr_app->app_hash))
		return;

	if (!autorule_isnewversionenabled ())
		return;

	rules = autorule_getsnapshot ();

	// a rule that takes the path already never gets a second one beside it
	ptr_rule = autorule_findallowrule (rules, ptr_app->original_path, 0);

	if (ptr_rule)
	{
		autorule_suggestrule (ptr_app, ptr_rule, NULL, TRUE);

		r_obj_dereference (ptr_rule);
		r_obj_dereference (rules);

		return;
	}

	// the newest allowed entry that looks like an older version
	r_queuedlock_acquireshared (&lock_apps);

	while (r_obj_enumhashtablepointer (g_apps_table, (PVOID_PTR)&ptr_other, NULL, &enum_key))
	{
		if (ptr_other->type != DATA_APP_REGULAR || !ptr_other->is_enabled || r_obj_isstringempty (ptr_other->original_path) || ptr_other->app_hash == ptr_app->app_hash)
			continue;

		if (ptr_found && ptr_other->timestamp <= ptr_found->timestamp)
			continue;

		string = autorule_getversionpattern (&ptr_app->original_path->sr, &ptr_other->original_path->sr);

		if (!string)
			continue;

		r_obj_movereference ((PVOID_PTR)&pattern, string);
		r_obj_movereference ((PVOID_PTR)&ptr_found, r_obj_reference (ptr_other));
	}

	r_queuedlock_releaseshared (&lock_apps);

	if (!ptr_found)
	{
		r_obj_dereference (rules);
		return;
	}

	// the rule of the older version: the one that allowed it (not changed by hand since), else one
	// whose pattern takes its path; it is widened instead of a second rule
	if (!autorule_isoverridden (ptr_found, NULL))
		rule_id = ptr_found->autorule_id;

	ptr_rule = rule_id ? autorule_findallowrule (rules, NULL, rule_id) : NULL;

	if (!ptr_rule)
		ptr_rule = autorule_findallowrule (rules, ptr_found->original_path, 0);

	r_obj_dereference (rules);

	if (ptr_rule)
	{
		// a rule without a pattern takes the new path as it is
		autorule_suggestrule (ptr_app, ptr_rule, ptr_found, !ptr_rule->path_pattern_exp);

		r_obj_dereference (ptr_rule);
		r_obj_dereference (pattern);
		r_obj_dereference (ptr_found);

		return;
	}

	verify_file_forrule (&ptr_app->original_path->sr, FALSE, &new_signature);
	verify_file_forrule (&ptr_found->original_path->sr, FALSE, &old_signature);

	is_publisher = autorule_issamepublisher (&new_signature, &old_signature);
	is_suggested = TRUE;

	// without the publisher the rule is the pattern alone, which in a folder normal users can
	// write to would let in any file put there (and with a check required in such a folder, a
	// hash changes with every version, so a rule for all versions could not work there)
	if (!is_publisher)
	{
		ptr_rule = autorule_create (NULL, NULL, pattern, NULL, 0, 0, TRUE, FALSE, FALSE);

		is_suggested = (ptr_rule->pattern_status == AUTORULE_PATTERN_OK && !ptr_rule->is_userwritable);

		r_obj_dereference (ptr_rule);
	}

	if (is_suggested)
	{
		_InterlockedExchange (&ptr_app->is_newversionpublisher, is_publisher);
		_InterlockedExchange (&ptr_app->newversion_hash, (LONG)ptr_found->app_hash);
	}

	r_log_v (
		LOG_LEVEL_INFO,
		NULL,
		L"app_autorule_newversion",
		0,
		L"%s %s, pattern %s, %s: %s",
		is_suggested ? L"suggested, new version of" : L"not suggested (unsigned in a folder normal users can write to), new version of",
		ptr_found->original_path->buffer,
		pattern->buffer,
		is_publisher ? L"same publisher" : L"no common publisher",
		ptr_app->original_path->buffer
	);

	autorule_deletesignature (&new_signature);
	autorule_deletesignature (&old_signature);

	r_obj_dereference (pattern);
	r_obj_dereference (ptr_found);
}

typedef struct AUTORULE_SCAN_CONTEXT
{
	PITEM_AUTORULE rule;
	PR_LIST files; // the paths found, referenced
	ULONG found;
	BOOLEAN is_capped;
} AUTORULE_SCAN_CONTEXT, *PAUTORULE_SCAN_CONTEXT;

static VOID autorule_scanfile (
	_Inout_ PAUTORULE_SCAN_CONTEXT context,
	_In_ PR_STRING path
)
{
	if (context->found >= AUTORULE_STARTSCAN_MAX)
	{
		context->is_capped = TRUE;
		return;
	}

	context->found += 1;

	r_obj_addlistitem (context->files, r_obj_reference (path), NULL);
}

static VOID autorule_scanfolder (
	_Inout_ PAUTORULE_SCAN_CONTEXT context,
	_In_ PR_STRINGREF folder,
	_In_ PR_STRINGREF rest
)
{
	R_STRINGREF separator_sr = PR_STRINGREF_INIT (L"\\");
	R_STRINGREF prefix_sr = PR_STRINGREF_INIT (L"\\\\?\\");
	R_STRINGREF mask_sr = PR_STRINGREF_INIT (L"\\*");
	R_STRINGREF segment_sr;
	R_STRINGREF next_sr;
	R_STRINGREF name_sr;
	WIN32_FIND_DATAW find_data;
	PR_STRING search_path;
	PR_STRING path;
	HANDLE hfind;
	BOOLEAN is_last;
	BOOLEAN is_directory;

	if (context->is_capped || !rest->length)
		return;

	is_last = !r_str_splitatchar (rest, OBJ_NAME_PATH_SEPARATOR, &segment_sr, &next_sr);

	if (is_last)
	{
		segment_sr = *rest;
		next_sr.buffer = NULL;
		next_sr.length = 0;
	}

	if (r_str_findchar (&segment_sr, L'*', FALSE) == SIZE_MAX)
	{
		path = r_obj_concatstringrefs (3, folder, &separator_sr, &segment_sr);

		if (!is_last)
		{
			autorule_scanfolder (context, &path->sr, &next_sr);
		}
		else if (r_fs_exists (&path->sr) && !r_fs_isdirectory (&path->sr))
		{
			autorule_scanfile (context, path);
		}

		r_obj_dereference (path);

		return;
	}

	// "\\?\" lifts MAX_PATH; the entries keep the plain dos path, as the image path has it
	search_path = r_obj_concatstringrefs (3, &prefix_sr, folder, &mask_sr);

	hfind = FindFirstFileExW (search_path->buffer, FindExInfoBasic, &find_data, FindExSearchNameMatch, NULL, FIND_FIRST_EX_LARGE_FETCH);

	r_obj_dereference (search_path);

	if (hfind == INVALID_HANDLE_VALUE)
		return;

	do
	{
		if (context->is_capped)
			break;

		if (find_data.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)
			continue;

		is_directory = !!(find_data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY);

		if (is_directory == is_last)
			continue;

		r_obj_initializestringref (&name_sr, find_data.cFileName);

		if (r_str_isequal2 (&name_sr, L".", FALSE) || r_str_isequal2 (&name_sr, L"..", FALSE))
			continue;

		if (!autorule_matchsegment (segment_sr.buffer, segment_sr.length / sizeof (WCHAR), name_sr.buffer, name_sr.length / sizeof (WCHAR)))
			continue;

		path = r_obj_concatstringrefs (3, folder, &separator_sr, &name_sr);

		if (is_last)
		{
			autorule_scanfile (context, path);
		}
		else
		{
			autorule_scanfolder (context, &path->sr, &next_sr);
		}

		r_obj_dereference (path);
	}
	while (FindNextFileW (hfind, &find_data));

	FindClose (hfind);
}

static VOID autorule_scanrule (
	_Inout_ PAUTORULE_SCAN_CONTEXT context
)
{
	R_STRINGREF folder_sr;
	R_STRINGREF rest_sr;

	folder_sr.buffer = context->rule->path_pattern_exp->buffer;
	folder_sr.length = 2 * sizeof (WCHAR);

	rest_sr.buffer = context->rule->path_pattern_exp->buffer + 3;
	rest_sr.length = context->rule->path_pattern_exp->sr.length - 3 * sizeof (WCHAR);

	autorule_scanfolder (context, &folder_sr, &rest_sr);
}

static BOOLEAN autorule_isundecided (
	_In_ PITEM_APP ptr_app
)
{
	if (ptr_app->is_enabled || ptr_app->is_silent || ptr_app->is_autoruleoverride || apptimer_isset (ptr_app))
		return FALSE;

	// a rule's entry switched off by hand in an earlier session that saved no override yet
	if (ptr_app->autorule_id)
		return FALSE;

	return !rulesfile_isapphaverule (ptr_app->app_hash, TRUE);
}

// ui thread: the entry's row and notification change
static BOOLEAN autorule_decideexisting (
	_In_ PITEM_APP ptr_app,
	_In_ PAUTORULE_MATCH match,
	_In_ ENUM_AUTORULE_TRIGGER trigger,
	_Inout_opt_ PAUTORULE_NOTICE notice
)
{
	LONG64 timestamp;

	if (!match->rule || ptr_app->type != DATA_APP_REGULAR || !autorule_isundecided (ptr_app))
		return FALSE;

	// the entry is in the list already, so through the rulesfile_setappinfo_* setters (listview,
	// pending alert)
	rulesfile_setappinfo_issilent (ptr_app, (BOOLEAN)match->rule->is_block);
	rulesfile_setappinfo_isenabled (ptr_app, !match->rule->is_block);

	if (!match->rule->is_block)
	{
		if (match->rule->is_lockdownallowed)
			rulesfile_setappinfo_islockdownallowed (ptr_app, TRUE);

		rulesfile_freeappnotification (ptr_app);
	}

	timestamp = r_unixtime_now ();

	rulesfile_setappinfo_autoruleid (ptr_app, match->rule->rule_id);
	rulesfile_setappinfo_autoruletime (ptr_app, timestamp);

	// the file monitor swaps the hash under lock_apps as well (verify_getfilehashinfo)
	if (match->file_hash)
	{
		r_queuedlock_acquireexclusive (&lock_apps);

		r_obj_movereference ((PVOID_PTR)&ptr_app->hash, r_obj_reference (match->file_hash));

		r_queuedlock_releaseexclusive (&lock_apps);
	}

	autorule_setstate (ptr_app);

	autorule_onappadded (ptr_app, match, trigger, notice);

	return TRUE;
}

// decisions applied per WM_AUTORULE_DECIDED, so the window stays responsive with many
#define AUTORULE_APPLY_CHUNK 32

static PAUTORULE_JOB autorule_createjob (
	_In_opt_ PITEM_AUTORULE ptr_rule,
	_In_ ENUM_AUTORULE_TRIGGER trigger
)
{
	PAUTORULE_JOB job;

	job = (PAUTORULE_JOB)r_mem_allocate (sizeof (AUTORULE_JOB));

	job->rule = ptr_rule ? r_obj_reference (ptr_rule) : NULL;
	job->decisions = r_obj_createarray (sizeof (AUTORULE_DECISION), 0x10, NULL);
	job->trigger = trigger;

	autorule_initnotice (&job->notice);

	return job;
}

VOID autorule_deletejob (
	_In_ PAUTORULE_JOB job
)
{
	PAUTORULE_DECISION decision;

	for (ULONG_PTR i = 0; i < r_obj_getarraysize (job->decisions); i++)
	{
		decision = (PAUTORULE_DECISION)r_obj_getarrayitem (job->decisions, i);

		if (!decision)
			continue;

		r_obj_dereference (decision->path);

		autorule_deletematch (&decision->match);
	}

	r_obj_dereference (job->decisions);

	autorule_deletenotice (&job->notice);

	if (job->rule)
		r_obj_dereference (job->rule);

	r_mem_free (job);
}

static BOOLEAN autorule_isjobpath (
	_In_ PAUTORULE_JOB job,
	_In_ PR_STRING path
)
{
	PAUTORULE_DECISION decision;

	for (ULONG_PTR i = 0; i < r_obj_getarraysize (job->decisions); i++)
	{
		decision = (PAUTORULE_DECISION)r_obj_getarrayitem (job->decisions, i);

		if (decision && r_str_isequal (&decision->path->sr, &path->sr, TRUE))
			return TRUE;
	}

	return FALSE;
}

static VOID autorule_adddecision (
	_Inout_ PAUTORULE_JOB job,
	_In_ PR_STRING path,
	_Inout_ PAUTORULE_SIGNATURE signature
)
{
	AUTORULE_DECISION decision = {0};

	if (!autorule_evaluatepath (path, r_str_gethash2 (&path->sr, TRUE), signature, &decision.match))
	{
		autorule_deletematch (&decision.match);
		return;
	}

	decision.path = r_obj_reference (path);

	r_obj_addarrayitem (job->decisions, &decision, NULL);
}

// to the main window, dropped when there is nothing to hand over or no window any more. The job
// is the one payload of these messages that is allocated: a window destroyed with the message
// still in its queue leaves it to the end of the process.
static VOID autorule_postjob (
	_In_ PAUTORULE_JOB job
)
{
	if (!r_obj_getarraysize (job->decisions) || !events_post (WM_AUTORULE_DECIDED, 0, (ULONG_PTR)job))
		autorule_deletejob (job);
}

// the files of the regular entries without a decision (flags only, autorule_isopenfile looks
// closer), at most AUTORULE_STARTSCAN_MAX; TRUE when there were more
static BOOLEAN autorule_getopenentries (
	_Inout_ PR_LIST files
)
{
	PITEM_APP ptr_app = NULL;
	ULONG_PTR enum_key = 0;
	BOOLEAN is_capped = FALSE;

	r_queuedlock_acquireshared (&lock_apps);

	while (r_obj_enumhashtablepointer (g_apps_table, (PVOID_PTR)&ptr_app, NULL, &enum_key))
	{
		if (ptr_app->type == DATA_APP_REGULAR && !r_obj_isstringempty (ptr_app->original_path) && !ptr_app->is_enabled && !ptr_app->is_silent)
		{
			if (r_obj_getlistsize (files) >= AUTORULE_STARTSCAN_MAX)
			{
				is_capped = TRUE;
				break;
			}

			r_obj_addlistitem (files, r_obj_reference (ptr_app->original_path), NULL);
		}
	}

	r_queuedlock_releaseshared (&lock_apps);

	return is_capped;
}

static VOID autorule_logcapped (
	_In_ LPCWSTR function_name,
	_In_ PITEM_AUTORULE ptr_rule
)
{
	if (ptr_rule->path_pattern_exp)
	{
		r_log_v (
			LOG_LEVEL_WARNING,
			NULL,
			function_name,
			0,
			L"rule %" TEXT (PR_ULONG) L" [%s]: more than %d files match, the scan stopped after %d: %s",
			ptr_rule->rule_id,
			ptr_rule->name->buffer,
			AUTORULE_STARTSCAN_MAX,
			AUTORULE_STARTSCAN_MAX,
			ptr_rule->path_pattern_exp->buffer
		);
	}
	else
	{
		r_log_v (
			LOG_LEVEL_WARNING,
			NULL,
			function_name,
			0,
			L"rule %" TEXT (PR_ULONG) L" [%s]: more than %d entries wait for a decision, the check stopped after %d",
			ptr_rule->rule_id,
			ptr_rule->name->buffer,
			AUTORULE_STARTSCAN_MAX,
			AUTORULE_STARTSCAN_MAX
		);
	}
}

static VOID autorule_decidefile (
	_Inout_ PAUTORULE_JOB job,
	_In_ PR_STRING path
)
{
	AUTORULE_SIGNATURE signature = {0};
	BOOLEAN is_match = TRUE;

	// a saved rule offers only the files it decides itself (with a publisher condition or a hash,
	// those whose signature or hash fits)
	if (job->rule)
		is_match = autorule_matchfile (job->rule, &path->sr, &signature);

	if (is_match)
		autorule_adddecision (job, path, &signature);

	autorule_logsignature (path, &signature);

	autorule_deletesignature (&signature);
}

static VOID NTAPI autorule_startupscanthread (
	_In_opt_ PVOID arglist
)
{
	AUTORULE_SCAN_CONTEXT context;
	PAUTORULE_JOB job;
	PITEM_AUTORULE ptr_rule;
	PR_STRING path;
	PR_LIST paths;
	PR_LIST rules;
	ULONG app_hash;
	BOOLEAN is_opencapped;

	job = (PAUTORULE_JOB)arglist;

	if (!job)
		return;

	// the paths under lock_apps, the rest without it (rulesfile_isapphaverule takes lock_rules)
	paths = r_obj_createlist (0x10, &r_obj_dereference);

	is_opencapped = autorule_getopenentries (paths);

	for (ULONG_PTR i = 0; i < r_obj_getlistsize (paths); i++)
	{
		path = (PR_STRING)r_obj_getlistitem (paths, i);

		if (path && autorule_isopenfile (path))
			autorule_decidefile (job, path);
	}

	r_obj_dereference (paths);

	rules = autorule_getsnapshot ();

	for (ULONG_PTR i = 0; i < r_obj_getlistsize (rules); i++)
	{
		ptr_rule = (PITEM_AUTORULE)r_obj_getlistitem (rules, i);

		if (!ptr_rule || !ptr_rule->is_enabled || ptr_rule->rule_status != AUTORULE_STATUS_OK)
			continue;

		// a rule without a pattern has nothing to look for on disk
		if (!ptr_rule->path_pattern_exp)
		{
			if (is_opencapped)
				autorule_logcapped (L"autorule_startupscan", ptr_rule);

			continue;
		}

		RtlZeroMemory (&context, sizeof (context));

		context.rule = ptr_rule;
		context.files = r_obj_createlist (0x10, &r_obj_dereference);

		autorule_scanrule (&context);

		if (context.is_capped)
			autorule_logcapped (L"autorule_startupscan", ptr_rule);

		for (ULONG_PTR j = 0; j < r_obj_getlistsize (context.files); j++)
		{
			path = (PR_STRING)r_obj_getlistitem (context.files, j);

			if (!path)
				continue;

			app_hash = r_str_gethash2 (&path->sr, TRUE);

			// entries that exist were decided (or left alone) above; a network path would become
			// a DATA_APP_NETWORK entry no rule decides; two rules may find the same file
			if (!autorule_iscandidate (app_hash) || rulesfile_isappfound (app_hash) || appinfo_isnetworkpath (path) || autorule_isjobpath (job, path))
				continue;

			autorule_decidefile (job, path);
		}

		r_obj_dereference (context.files);
	}

	r_obj_dereference (rules);

	autorule_postjob (job);
}

VOID autorule_startupscan (
	VOID
)
{
	PITEM_AUTORULE ptr_rule;
	PR_LIST rules;
	BOOLEAN is_active = FALSE;

	rules = autorule_getsnapshot ();

	for (ULONG_PTR i = 0; i < r_obj_getlistsize (rules); i++)
	{
		ptr_rule = (PITEM_AUTORULE)r_obj_getlistitem (rules, i);

		if (ptr_rule && ptr_rule->is_enabled && ptr_rule->rule_status == AUTORULE_STATUS_OK)
		{
			is_active = TRUE;
			break;
		}
	}

	r_obj_dereference (rules);

	if (is_active)
		r_workqueue_queueitem (&g_file_queue, &autorule_startupscanthread, autorule_createjob (NULL, AUTORULE_TRIGGER_STARTUP));
}

static VOID NTAPI autorule_applythread (
	_In_opt_ PVOID arglist
)
{
	PAUTORULE_JOB job;
	PR_STRING path;
	PR_LIST files;
	BOOLEAN is_capped;

	job = (PAUTORULE_JOB)arglist;

	if (!job)
		return;

	files = r_obj_createlist (0x10, &r_obj_dereference);

	if (job->rule->path_pattern_exp)
	{
		autorule_findfiles (job->rule, files, &is_capped);
	}
	else
	{
		is_capped = autorule_getopenentries (files);
	}

	if (is_capped)
		autorule_logcapped (L"autorule_queueapply", job->rule);

	for (ULONG_PTR i = 0; i < r_obj_getlistsize (files); i++)
	{
		path = (PR_STRING)r_obj_getlistitem (files, i);

		if (path && autorule_isopenfile (path) && !autorule_isjobpath (job, path))
			autorule_decidefile (job, path);
	}

	r_obj_dereference (files);

	autorule_postjob (job);
}

VOID autorule_queueapply (
	_In_ PITEM_AUTORULE ptr_rule
)
{
	if (!ptr_rule->is_enabled || ptr_rule->rule_status != AUTORULE_STATUS_OK)
		return;

	r_workqueue_queueitem (&g_file_queue, &autorule_applythread, autorule_createjob (ptr_rule, AUTORULE_TRIGGER_APPLY));
}

VOID autorule_findfiles (
	_In_ PITEM_AUTORULE ptr_rule,
	_Inout_ PR_LIST files,
	_Out_opt_ PBOOLEAN is_capped
)
{
	AUTORULE_SCAN_CONTEXT context = {0};

	if (is_capped)
		*is_capped = FALSE;

	if (!ptr_rule->path_pattern_exp)
		return;

	context.rule = ptr_rule;
	context.files = files;

	autorule_scanrule (&context);

	if (is_capped)
		*is_capped = context.is_capped;
}

BOOLEAN autorule_isopenfile (
	_In_ PR_STRING path
)
{
	PITEM_APP ptr_app;
	ULONG app_hash;
	BOOLEAN is_open;

	app_hash = r_str_gethash2 (&path->sr, TRUE);

	if (!autorule_iscandidate (app_hash) || appinfo_isnetworkpath (path))
		return FALSE;

	ptr_app = rulesfile_getappitem (app_hash);

	if (!ptr_app)
		return TRUE;

	// an entry of another path under the same hash closes the file
	is_open = appinfo_isapppath (ptr_app, &path->sr) && (ptr_app->type == DATA_APP_REGULAR) && autorule_isundecided (ptr_app);

	r_obj_dereference (ptr_app);

	return is_open;
}

BOOLEAN autorule_iscurrentrule (
	_In_ PITEM_AUTORULE ptr_rule
)
{
	PITEM_AUTORULE ptr_current;
	BOOLEAN is_current;

	ptr_current = autorule_getbyid (ptr_rule->rule_id);

	if (!ptr_current)
		return FALSE;

	is_current = (ptr_current == ptr_rule || autorule_isreferencecopy (ptr_current, ptr_rule)) && ptr_current->is_enabled && ptr_current->rule_status == AUTORULE_STATUS_OK;

	r_obj_dereference (ptr_current);

	return is_current;
}

VOID autorule_applydecisions (
	_Inout_ PAUTORULE_JOB job
)
{
	PAUTORULE_DECISION decision;
	PITEM_APP ptr_app;
	PR_LIST allowed;
	ULONG_PTR count = 0;
	BOOLEAN is_added;

	// the entries allowed here, their filters at once (below)
	allowed = r_obj_createlist (0x10, &r_obj_dereference);

	for (; job->next < r_obj_getarraysize (job->decisions) && count < AUTORULE_APPLY_CHUNK; job->next++)
	{
		decision = (PAUTORULE_DECISION)r_obj_getarrayitem (job->decisions, job->next);

		count += 1;

		// decided by hand or by its first attempt in the meantime, or the rule changed
		if (!decision || !decision->match.rule || !autorule_isopenfile (decision->path) || !autorule_iscurrentrule (decision->match.rule))
			continue;

		ptr_app = rulesfile_getappitem (r_str_gethash2 (&decision->path->sr, TRUE));

		if (ptr_app)
		{
			// the decision belongs to the file it was made for, not to another path under its hash
			if (appinfo_isapppath (ptr_app, &decision->path->sr) && autorule_decideexisting (ptr_app, &decision->match, job->trigger, &job->notice))
			{
				job->decided += 1;

				if (ptr_app->is_lockdownallowed)
					job->is_trusted = TRUE;

				if (ptr_app->is_enabled)
					r_obj_addlistitem (allowed, r_obj_reference (ptr_app), NULL);
			}

			r_obj_dereference (ptr_app);

			continue;
		}

		is_added = FALSE;

		// rulesfile_addapplication_ex takes the decision as it is (and drops it for an entry another
		// thread added first)
		ptr_app = rulesfile_addapplication_ex (DATA_UNKNOWN, decision->path, NULL, NULL, &decision->match, TRUE, TRUE, &is_added);

		if (ptr_app)
		{
			if (is_added && decision->match.rule)
			{
				autorule_onappadded (ptr_app, &decision->match, job->trigger, &job->notice);

				job->decided += 1;

				if (ptr_app->is_lockdownallowed)
					job->is_trusted = TRUE;

				if (ptr_app->is_enabled)
					r_obj_addlistitem (allowed, r_obj_reference (ptr_app), NULL);
			}

			r_obj_dereference (ptr_app);
		}
	}

	// Request an early background flush for the startup scan. The UI thread does not wait on lock_apply.
	if (job->trigger == AUTORULE_TRIGGER_STARTUP && r_obj_getlistsize (allowed))
		wfp_flushqueuedfilters_soon ();

	r_obj_dereference (allowed);
}

ULONG autorule_countapps (
	_In_ PITEM_AUTORULE ptr_rule
)
{
	PITEM_APP ptr_app = NULL;
	ULONG_PTR enum_key = 0;
	ULONG count = 0;

	if (!ptr_rule->path_pattern_exp && !ptr_rule->is_publisher && !ptr_rule->is_hash)
		return 0;

	r_queuedlock_acquireshared (&lock_apps);

	while (r_obj_enumhashtablepointer (g_apps_table, (PVOID_PTR)&ptr_app, NULL, &enum_key))
	{
		if (ptr_rule->is_publisher || ptr_rule->is_hash)
		{
			// the entries it decided whose flags are still the ones the rule left (the rest of
			// autorule_isoverridden would take lock_rules inside lock_apps)
			if (ptr_app->autorule_id == ptr_rule->rule_id && !ptr_app->is_autoruleoverride && autorule_getstate (ptr_app) == ptr_app->autorule_state)
				count += 1;
		}
		else if (ptr_app->type == DATA_APP_REGULAR && ptr_app->original_path && autorule_matchpath (&ptr_rule->path_pattern_exp->sr, &ptr_app->original_path->sr))
		{
			count += 1;
		}
	}

	r_queuedlock_releaseshared (&lock_apps);

	return count;
}

VOID autorule_getruleapps (
	_In_ ULONG rule_id,
	_Inout_ PR_ARRAY app_hashes
)
{
	PITEM_APP ptr_app = NULL;
	PR_HASHTABLE apps_with_rules;
	ULONG_PTR enum_key = 0;

	// lock_rules must not be taken inside lock_apps, so the entries with own rules come first
	apps_with_rules = rulesfile_createappswithrules ();

	r_queuedlock_acquireshared (&lock_apps);

	while (r_obj_enumhashtablepointer (g_apps_table, (PVOID_PTR)&ptr_app, NULL, &enum_key))
	{
		if (ptr_app->autorule_id == rule_id && !autorule_isoverridden (ptr_app, apps_with_rules))
			r_obj_addarrayitem (app_hashes, &ptr_app->app_hash, NULL);
	}

	r_queuedlock_releaseshared (&lock_apps);

	r_obj_dereference (apps_with_rules);
}

VOID autorule_replace (
	_In_ PITEM_AUTORULE ptr_rule
)
{
	PITEM_AUTORULE ptr_other;

	r_queuedlock_acquireexclusive (&lock_autorules);

	for (ULONG_PTR i = 0; i < r_obj_getlistsize (g_autorules_list); i++)
	{
		ptr_other = (PITEM_AUTORULE)r_obj_getlistitem (g_autorules_list, i);

		if (ptr_other && ptr_other->rule_id == ptr_rule->rule_id)
		{
			// the list dereferences the old object, a snapshot still holding it keeps it alive
			r_obj_setlistitem (g_autorules_list, i, r_obj_reference (ptr_rule));

			r_queuedlock_releaseexclusive (&lock_autorules);

			return;
		}
	}

	r_queuedlock_releaseexclusive (&lock_autorules);

	autorule_add (ptr_rule);
}

VOID autorule_remove (
	_In_ ULONG rule_id
)
{
	PITEM_AUTORULE ptr_rule;

	r_queuedlock_acquireexclusive (&lock_autorules);

	for (ULONG_PTR i = 0; i < r_obj_getlistsize (g_autorules_list); i++)
	{
		ptr_rule = (PITEM_AUTORULE)r_obj_getlistitem (g_autorules_list, i);

		if (ptr_rule && ptr_rule->rule_id == rule_id)
		{
			r_obj_removelistitem (g_autorules_list, i);
			break;
		}
	}

	r_queuedlock_releaseexclusive (&lock_autorules);
}

PITEM_AUTORULE autorule_createcopy (
	_In_ PITEM_AUTORULE ptr_rule,
	_In_ BOOLEAN is_enabled
)
{
	return autorule_create (ptr_rule->name, ptr_rule->comment, ptr_rule->path_pattern, &ptr_rule->publisher, ptr_rule->rule_id, ptr_rule->timestamp, is_enabled, !!ptr_rule->is_block, !!ptr_rule->is_lockdownallowed);
}

BOOLEAN autorule_iswritablecheckrequired ()
{
	return r_config_getboolean (CFG_AUTO_RULES_WRITABLE_NEEDS_CHECK, TRUE, NULL);
}

BOOLEAN autorule_refreshstatus (
	VOID
)
{
	PITEM_AUTORULE ptr_rule;
	PITEM_AUTORULE new_rule;
	PR_LIST rules;
	BOOLEAN is_replaced;
	BOOLEAN is_changed = FALSE;

	rules = autorule_getsnapshot ();

	for (ULONG_PTR i = 0; i < r_obj_getlistsize (rules); i++)
	{
		ptr_rule = (PITEM_AUTORULE)r_obj_getlistitem (rules, i);

		// only an allow rule with check "path" in a writable folder can change; the copy checks
		// the folder again, so its status is compared rather than assumed
		if (!ptr_rule || ptr_rule->is_block || !ptr_rule->is_userwritable || ptr_rule->is_publisher || ptr_rule->is_hash)
			continue;

		new_rule = autorule_createcopy (ptr_rule, !!ptr_rule->is_enabled);

		// created outside the lock (the folder check reads the disk); put in place only while the
		// listed object is still the one copied
		is_replaced = (new_rule->rule_status != ptr_rule->rule_status) && autorule_replacelisted (ptr_rule, new_rule);

		if (is_replaced)
		{
			is_changed = TRUE;

			r_log_v (
				new_rule->rule_status == AUTORULE_STATUS_OK ? LOG_LEVEL_WARNING : LOG_LEVEL_INFO,
				NULL,
				L"app_autorule_option",
				0,
				L"rule %" TEXT (PR_ULONG) L" [%s] %s, option %s %s: %s",
				new_rule->rule_id,
				new_rule->name->buffer,
				new_rule->rule_status == AUTORULE_STATUS_OK ? L"applies again without a publisher condition" : L"is not applied any more",
				CFG_AUTO_RULES_WRITABLE_NEEDS_CHECK,
				autorule_iswritablecheckrequired () ? L"on" : L"off",
				new_rule->path_pattern->buffer
			);
		}

		r_obj_dereference (new_rule);
	}

	r_obj_dereference (rules);

	return is_changed;
}

_Ret_maybenull_
PR_STRING autorule_getsourcetext (
	_In_ PITEM_APP ptr_app
)
{
	PITEM_AUTORULE ptr_rule;
	PR_STRING date_string = NULL;
	PR_STRING rule_name;
	PR_STRING string;
	LPCWSTR text;
	LONG64 timestamp;
	ULONG rule_id;
	BOOLEAN is_override;

	rule_id = (ULONG)_InterlockedCompareExchange ((volatile LONG *)&ptr_app->autorule_id, 0, 0);

	if (!rule_id)
		return NULL;

	ptr_rule = autorule_getbyid (rule_id);

	// a deleted or unnamed rule is named by its number
	if (ptr_rule && !r_obj_isstringempty (ptr_rule->name))
	{
		rule_name = r_obj_reference (ptr_rule->name);
	}
	else
	{
		rule_name = r_format_string (L"#%" TEXT (PR_ULONG), rule_id);
	}

	is_override = autorule_isoverridden (ptr_app, NULL);

	if (is_override && !ptr_rule)
	{
		// changed by hand, and the rule is gone as well
		text = r_locale_getstring (IDS_AUTORULE_OVERRIDE_NONAME);

		string = r_obj_createstring (text ? text : L"Decided by hand");
	}
	else if (is_override)
	{
		// changed by hand since: the rule is still named, but it no longer decides
		string = r_format_string (
			autorule_getsafeformat (r_locale_getstring (IDS_AUTORULE_OVERRIDE), 1, L"Decided by hand (rule \"%s\" does not apply here)"),
			rule_name->buffer
		);
	}
	else
	{
		string = r_format_string (L"%s \"%s\"", r_locale_getstring (IDS_AUTORULE_SOURCE), rule_name->buffer);

		timestamp = _InterlockedCompareExchange64 (&ptr_app->autorule_time, 0, 0);

		if (timestamp)
			date_string = r_format_unixtime (timestamp, FDTF_SHORTDATE | FDTF_SHORTTIME);
	}

	r_obj_dereference (rule_name);

	if (date_string)
	{
		r_obj_movereference ((PVOID_PTR)&string, r_format_string (L"%s (%s)", string->buffer, date_string->buffer));

		r_obj_dereference (date_string);
	}

	if (ptr_rule)
		r_obj_dereference (ptr_rule);

	return string;
}

BOOLEAN autorule_selftest_signature ()
{
	ULONG privileges[] = {SE_BACKUP_PRIVILEGE};
	WCHAR tool_name[64] = {0};
	WCHAR tool_name_alone[64] = {0};
	AUTORULE_SIGNATURE signature;
	PR_STRING data_dir;
	PR_STRING output_path;
	PR_STRING version;
	PR_STRING path = NULL;
	PR_STRING line;
	LPCWSTR cmdline;
	HANDLE hfile;
	BOOLEAN is_blocked;
	BOOLEAN is_blockedalone;

	cmdline = GetCommandLineW ();

	if (!r_sys_getopt (cmdline, L"selftest-signature", &path) || !path)
		return FALSE;

	data_dir = r_app_getdatadirectory ();

	if (!data_dir)
	{
		r_obj_dereference (path);

		return FALSE;
	}

	output_path = r_format_string (L"%s\\selftest-signature.txt", data_dir->buffer);

	if (!NT_SUCCESS (r_fs_createfile (&output_path->sr, FILE_OVERWRITE_IF, GENERIC_WRITE, FILE_SHARE_READ, FILE_ATTRIBUTE_NORMAL, 0, FALSE, NULL, &hfile)))
	{
		r_obj_dereference (output_path);
		r_obj_dereference (path);

		return FALSE;
	}

	// as the program has it after main_initialize: the place check reads permissions with backup
	// semantics
	r_sys_setprocessprivilege (NtCurrentProcess (), privileges, RTL_NUMBER_OF (privileges), TRUE);

	verify_file_forrule (&path->sr, r_sys_getopt (cmdline, L"selftest-revocation", NULL), &signature);

	version = signature.is_versioninfo ? autorule_formatversion (signature.file_version) : NULL;

	is_blocked = autorule_isblockedtool (&path->sr, &signature, FALSE, tool_name, RTL_NUMBER_OF (tool_name));

	// a rule with a publisher alone: interpreters are blocked as well
	is_blockedalone = autorule_isblockedtool (&path->sr, &signature, TRUE, tool_name_alone, RTL_NUMBER_OF (tool_name_alone));

	line = r_format_string (
		L"path=%s\r\nstatus=0x%08" TEXT (PRIX32) L"\r\ncatalog=%d\r\nms=%" TEXT (PR_ULONG) L"\r\nsubject=%s\r\nissuer_name=%s\r\nsigner=%s\r\nissuer=%s\r\nissuer_org=%s\r\npca_name=%s\r\npca_key=%s\r\nfilename=%s\r\ninternalname=%s\r\nproduct=%s\r\nversion=%s\r\nhash=%s\r\nblockedtool=%s\r\nblockedalone=%s\r\ninterpreter=%d\r\nprotectedroot=%d\r\nprotectedplace=%d\r\n",
		path->buffer,
		(UINT32)signature.status,
		signature.is_catalog,
		signature.elapsed_ms,
		r_obj_getstringordefault (signature.subject, L""),
		r_obj_getstringordefault (signature.issuer_name, L""),
		r_obj_getstringordefault (signature.signer_thumbprint, L""),
		r_obj_getstringordefault (signature.issuer_thumbprint, L""),
		r_obj_getstringordefault (signature.issuer_org, L""),
		r_obj_getstringordefault (signature.pca_name, L""),
		r_obj_getstringordefault (signature.pca_key, L""),
		r_obj_getstringordefault (signature.original_filename, L""),
		r_obj_getstringordefault (signature.internal_name, L""),
		r_obj_getstringordefault (signature.product_name, L""),
		version ? version->buffer : L"",
		r_obj_getstringordefault (signature.file_hash, L""),
		is_blocked ? tool_name : L"",
		is_blockedalone ? tool_name_alone : L"",
		autorule_isinterpreter (&path->sr),
		(autorule_getprotectedroot (&path->sr) != 0),
		autorule_isprotectedplace (&path->sr)
	);

	r_fs_writefile (hfile, line->buffer, (ULONG)line->length);

	r_fs_flushfile (hfile);

	NtClose (hfile);

	r_obj_dereference (line);

	if (version)
		r_obj_dereference (version);

	autorule_deletesignature (&signature);

	r_obj_dereference (output_path);
	r_obj_dereference (path);

	return TRUE;
}
