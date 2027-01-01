// Copyright (c) 2027 Bolle - https://github.com/Bolle1987

#include "lib/routine.h"
#include "ui/help.h"
#include "app.h"
#include "app/messagebox.h"
#include "res/resource.h"
#include "core/model.h"
#include "ui/listview.h"

typedef struct HELP_ANCHOR
{
	ULONG kind; // HELP_CONTEXT_*
	INT id;
	LPCWSTR anchor;
} HELP_ANCHOR;

typedef struct HELP_OPEN_CONTEXT
{
	BOOLEAN is_online;
	PR_STRING target;
	PR_STRING url;
} HELP_OPEN_CONTEXT, *PHELP_OPEN_CONTEXT;

// scripts/check_manual_anchors.py reads this table: one entry per line, the anchor as a string
// literal
static CONST HELP_ANCHOR s_help_anchors[] = {
	{HELP_CONTEXT_TAB, IDC_APPS_PROGRAM, L"tab-apps"},
	{HELP_CONTEXT_TAB, IDC_APPS_UWP, L"tab-uwp"},
	{HELP_CONTEXT_TAB, IDC_APPS_SERVICE, L"tab-services"},
	{HELP_CONTEXT_TAB, IDC_APPS_TRUSTED, L"tab-trusted"},
	{HELP_CONTEXT_TAB, IDC_RULES_SYSTEM, L"tab-system"},
	{HELP_CONTEXT_TAB, IDC_RULES_CUSTOM, L"tab-user"},
	{HELP_CONTEXT_TAB, IDC_AUTORULES, L"tab-user"},
	{HELP_CONTEXT_TAB, IDC_RULES_BLOCKLIST, L"tab-blocklist"},
	{HELP_CONTEXT_TAB, IDC_LOG, L"tab-log"},
	{HELP_CONTEXT_TAB, IDC_NETWORK, L"tab-network"},

	{HELP_CONTEXT_DIALOG, IDD_OPTIONS_GENERAL, L"options-general"},
	{HELP_CONTEXT_DIALOG, IDD_OPTIONS_INTERFACE, L"options-interface"},
	{HELP_CONTEXT_DIALOG, IDD_OPTIONS_RULES, L"options-rules"},
	{HELP_CONTEXT_DIALOG, IDD_OPTIONS_PROTOCOLS, L"options-protocols"},
	{HELP_CONTEXT_DIALOG, IDD_OPTIONS_BLOCKLIST_SOURCES, L"options-blocklist"},
	{HELP_CONTEXT_DIALOG, IDD_OPTIONS_NOTIFICATIONS, L"options-notifications"},
	{HELP_CONTEXT_DIALOG, IDD_OPTIONS_LOGGING, L"options-logging"},
	{HELP_CONTEXT_DIALOG, IDD_OPTIONS_SEARCH, L"options-search"},
	{HELP_CONTEXT_DIALOG, IDD_OPTIONS_SHORTCUTS, L"options-shortcuts"},
	{HELP_CONTEXT_DIALOG, IDD_OPTIONS_SECURITY, L"options-security"},
	{HELP_CONTEXT_DIALOG, IDD_RESETALL, L"reset-all"},
	{HELP_CONTEXT_DIALOG, IDD_BLOCKLIST_ADDSOURCE, L"options-blocklist"},
	{HELP_CONTEXT_DIALOG, IDD_SEARCHSERVICE_EDIT, L"options-search"},
	{HELP_CONTEXT_DIALOG, IDD_SHORTCUT_EDIT, L"options-shortcuts"},

	{HELP_CONTEXT_DIALOG, IDD_EDITOR_GENERAL, L"rule-editor"},
	{HELP_CONTEXT_DIALOG, IDD_EDITOR_RULE, L"rule-editor-addresses"},
	{HELP_CONTEXT_DIALOG, IDD_EDITOR_APPS, L"rule-editor-apps"},
	{HELP_CONTEXT_DIALOG, IDD_EDITOR_ADDRULE, L"rule-syntax"},
	{HELP_CONTEXT_DIALOG, IDD_AUTORULE_GENERAL, L"program-rule-editor"},
	{HELP_CONTEXT_DIALOG, IDD_AUTORULE_PUBLISHER, L"program-rule-signature"},
	{HELP_CONTEXT_DIALOG, IDD_AUTORULE_HASH, L"program-rule-hash"},
	{HELP_CONTEXT_DIALOG, IDD_EDITOR_APPINFO, L"app-properties"},
	{HELP_CONTEXT_DIALOG, IDD_EDITOR_APPRULES, L"app-properties"},
	{HELP_CONTEXT_DIALOG, IDD_NOTIFICATION, L"network-alert"},
	{HELP_CONTEXT_DIALOG, IDD_TRUSTED_ADD, L"trusted-add"},
	{HELP_CONTEXT_DIALOG, IDD_ABOUT, L"about"},

	{HELP_CONTEXT_MENU, IDM_LOCKDOWN_NORMAL, L"lockdown"},
	{HELP_CONTEXT_MENU, IDM_LOCKDOWN_RESTRICTED, L"lockdown"},
	{HELP_CONTEXT_MENU, IDM_LOCKDOWN_INBOUND, L"lockdown"},
	{HELP_CONTEXT_MENU, IDM_LOCKDOWN_OUTBOUND, L"lockdown"},
	{HELP_CONTEXT_MENU, IDM_LOCKDOWN_ALL, L"lockdown"},
	{HELP_CONTEXT_MENU, IDM_LOCKDOWN_WAN, L"lockdown"},
	{HELP_CONTEXT_MENU, IDM_LOCKDOWN_LAN, L"lockdown"},
	{HELP_CONTEXT_MENU, IDM_LOCKDOWN_WANLAN, L"lockdown"},
	{HELP_CONTEXT_MENU, IDM_LOCKDOWN_AUTOREVERT_NEVER, L"lockdown"},
	{HELP_CONTEXT_MENU, IDM_LOCKDOWN_AUTOREVERT_15MIN, L"lockdown"},
	{HELP_CONTEXT_MENU, IDM_LOCKDOWN_AUTOREVERT_1HOUR, L"lockdown"},
	{HELP_CONTEXT_MENU, 0, L"menus"},
};

LPCWSTR help_getanchor (
	_In_ ULONG kind,
	_In_ INT id
)
{
	LPCWSTR fallback = NULL;

	for (ULONG_PTR i = 0; i < RTL_NUMBER_OF (s_help_anchors); i++)
	{
		if (s_help_anchors[i].kind != kind)
			continue;

		if (s_help_anchors[i].id == id)
			return s_help_anchors[i].anchor;

		// id 0 of a kind stands for every id the table does not name
		if (!s_help_anchors[i].id)
			fallback = s_help_anchors[i].anchor;
	}

	return fallback;
}

static PR_STRING help_getmanualpath ()
{
	return r_obj_concatstrings (4, r_app_getdirectory ()->buffer, L"\\", r_app_getnameshort (), L"-manual.html");
}

static VOID help_appendquery (
	_Inout_ PR_STRINGBUILDER sb,
	_In_opt_ LPCWSTR anchor,
	_In_ BOOLEAN is_local
)
{
	BOOLEAN is_german = r_locale_iscurrent (L"German");

	r_obj_appendstringbuilder (sb, is_german ? L"?lang=de" : L"?lang=en");

	if (anchor)
	{
		r_obj_appendstringbuilder (sb, is_local ? (is_german ? L"#de-" : L"#en-") : L"#");
		r_obj_appendstringbuilder (sb, anchor);
	}
}

static PR_STRING help_getonlineurl (
	_In_opt_ LPCWSTR anchor
)
{
	R_STRINGBUILDER sb;
	PR_STRING result;

	r_obj_initializestringbuilder (&sb, 256);

	r_obj_appendstringbuilder (&sb, APP_MANUAL_URL);

	help_appendquery (&sb, anchor, FALSE);

	result = r_obj_reference (r_obj_finalstringbuilder (&sb));

	r_obj_deletestringbuilder (&sb);

	return result;
}

PR_STRING help_geturl (
	_In_ PR_STRING path,
	_In_opt_ LPCWSTR anchor
)
{
	R_STRINGBUILDER sb;
	PR_STRING result;
	LPCWSTR buffer;
	LPCWSTR prefix;
	LPSTR utf8;
	INT length;
	WCHAR plain;
	BYTE chr;

	buffer = path->buffer;

	if (_wcsnicmp (buffer, L"\\\\?\\UNC\\", 8) == 0)
	{
		buffer += 8;
		prefix = L"file://";
	}
	else
	{
		if (_wcsnicmp (buffer, L"\\\\?\\", 4) == 0)
			buffer += 4;

		prefix = (buffer[0] == L'\\' && buffer[1] == L'\\') ? L"file:" : L"file:///";
	}

	r_obj_initializestringbuilder (&sb, 256);

	r_obj_appendstringbuilder (&sb, prefix);

	length = WideCharToMultiByte (CP_UTF8, 0, buffer, -1, NULL, 0, NULL, NULL);

	if (length > 0)
	{
		utf8 = r_mem_allocate (length);

		WideCharToMultiByte (CP_UTF8, 0, buffer, -1, utf8, length, NULL, NULL);

		for (INT i = 0; i < length - 1; i++)
		{
			chr = (BYTE)utf8[i];

			if (chr == '\\' || chr == '/')
			{
				r_obj_appendstringbuilder (&sb, L"/");
			}
			else if ((chr >= 'A' && chr <= 'Z') || (chr >= 'a' && chr <= 'z') || (chr >= '0' && chr <= '9') || chr == '-' || chr == '.' || chr == '_' || chr == '~' || chr == ':')
			{
				plain = (WCHAR)chr;

				r_obj_appendstringbuilder_ex (&sb, &plain, sizeof (WCHAR));
			}
			else
			{
				r_obj_appendstringbuilderformat (&sb, L"%%%02X", chr);
			}
		}

		r_mem_free (utf8);
	}

	help_appendquery (&sb, anchor, TRUE);

	result = r_obj_reference (r_obj_finalstringbuilder (&sb));

	r_obj_deletestringbuilder (&sb);

	return result;
}

_Success_ (return)
static BOOLEAN help_getbrowser (
	_In_ BOOLEAN is_online,
	_Out_writes_ (executable_length) LPWSTR executable,
	_In_ ULONG executable_length,
	_Out_writes_ (command_length) LPWSTR command,
	_In_ ULONG command_length
)
{
	static CONST LPCWSTR associations[] = {L"https", L"http", L".html"};
	ULONG_PTR count = is_online ? 1 : RTL_NUMBER_OF (associations);
	ASSOCF flags;
	ULONG length;

	for (ULONG_PTR i = 0; i < count; i++)
	{
		flags = ASSOCF_NOTRUNCATE | ((associations[i][0] == L'.') ? ASSOCF_NONE : ASSOCF_IS_PROTOCOL);

		length = executable_length;

		if (FAILED (AssocQueryStringW (flags, ASSOCSTR_EXECUTABLE, associations[i], L"open", executable, &length)) || !executable[0])
			continue;

		if (_wcsicmp (PathFindFileNameW (executable), L"OpenWith.exe") == 0)
			continue;

		length = command_length;

		if (FAILED (AssocQueryStringW (flags, ASSOCSTR_COMMAND, associations[i], L"open", command, &length)) || !command[0])
			continue;

		return TRUE;
	}

	return FALSE;
}

// the address has no spaces or quotes (help_geturl), so it fits quoted and unquoted placeholders
static PR_STRING help_getarguments (
	_In_ LPCWSTR command,
	_In_ PR_STRING url
)
{
	R_STRINGBUILDER sb;
	PR_STRING result;
	LPCWSTR args;
	BOOLEAN is_placed = FALSE;

	args = PathGetArgsW (command);

	r_obj_initializestringbuilder (&sb, 256);

	for (LPCWSTR ptr = args; *ptr; ptr++)
	{
		if (ptr[0] == L'%' && (ptr[1] == L'1' || ptr[1] == L'L' || ptr[1] == L'l'))
		{
			r_obj_appendstringbuilder2 (&sb, &url->sr);

			is_placed = TRUE;
			ptr += 1;
		}
		else if (ptr[0] == L'%' && ptr[1] == L'*')
		{
			// the further arguments of the verb: there are none
			ptr += 1;
		}
		else
		{
			r_obj_appendstringbuilder_ex (&sb, ptr, sizeof (WCHAR));
		}
	}

	if (!is_placed)
	{
		if (sb.string->length)
			r_obj_appendstringbuilder (&sb, L" ");

		r_obj_appendstringbuilder2 (&sb, &url->sr);
	}

	result = r_obj_reference (r_obj_finalstringbuilder (&sb));

	r_obj_deletestringbuilder (&sb);

	return result;
}

static NTSTATUS NTAPI help_openthread (
	_In_ PVOID arglist
)
{
	PHELP_OPEN_CONTEXT context = (PHELP_OPEN_CONTEXT)arglist;
	WCHAR executable[MAX_PATH * 2] = {0};
	WCHAR command[2048] = {0};
	PR_STRING arguments;
	HRESULT status = HRESULT_FROM_WIN32 (ERROR_NO_ASSOCIATION);

	if (help_getbrowser (context->is_online, executable, RTL_NUMBER_OF (executable), command, RTL_NUMBER_OF (command)))
	{
		arguments = help_getarguments (command, context->url);

		status = r_shell_executeunelevated (executable, arguments->buffer);

		r_obj_dereference (arguments);
	}

	if (FAILED (status))
	{
		r_log (LOG_LEVEL_WARNING, NULL, L"help_openthread", status, context->target->buffer);
		messagebox_error (NULL, r_locale_getstring (IDS_MANUAL), HRESULT_FACILITY (status) == FACILITY_WIN32 ? HRESULT_CODE (status) : status, context->target->buffer, ET_WINDOWS);
	}

	r_obj_dereference (context->target);
	r_obj_dereference (context->url);

	r_mem_free (context);

	return STATUS_SUCCESS;
}

VOID help_openmanual (
	_In_opt_ LPCWSTR anchor
)
{
	PHELP_OPEN_CONTEXT context;
	PR_STRING path;
	NTSTATUS status;

	context = r_mem_allocate (sizeof (HELP_OPEN_CONTEXT));

	path = help_getmanualpath ();

	context->is_online = !r_fs_exists (&path->sr);

	if (!context->is_online)
	{
		context->target = path;
		context->url = help_geturl (path, anchor);
	}
	else
	{
		r_obj_dereference (path);

		context->url = help_getonlineurl (anchor);
		context->target = r_obj_reference (context->url);
	}

	status = r_sys_createthread (NULL, NtCurrentProcess (), &help_openthread, context, NULL, L"HelpThread");

	if (!NT_SUCCESS (status))
	{
		r_log (LOG_LEVEL_ERROR, NULL, L"r_sys_createthread", status, NULL);
		messagebox_error (NULL, r_locale_getstring (IDS_MANUAL), status, context->target->buffer, ET_NATIVE);

		r_obj_dereference (context->target);
		r_obj_dereference (context->url);

		r_mem_free (context);
	}
}

VOID help_opencontext (
	_In_ ULONG kind,
	_In_ INT id
)
{
	help_openmanual (help_getanchor (kind, id));
}

VOID help_openactivetab (
	_In_ HWND hwnd
)
{
	PITEM_TAB_CONTEXT tab_context;

	tab_context = listview_getcontext (hwnd, INT_ERROR);

	help_opencontext (HELP_CONTEXT_TAB, tab_context ? tab_context->listview_id : 0);
}
