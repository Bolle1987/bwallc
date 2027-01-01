// Copyright (c) 2027 Bolle - https://github.com/Bolle1987
// simplewall: Copyright (c) 2016-2026 Henry++

#include "lib/routine.h"
#include "ui/tooltips.h"
#include "res/resource.h"
#include "core/appinfo.h"
#include "core/apptimer.h"
#include "core/autorule.h"
#include "core/model.h"
#include "core/rulesfile.h"
#include "core/state.h"
#include "ui/editor/autoruleui.h"
#include "ui/editor/editor.h"
#include "ui/netmon.h"
#include "ui/userrules.h"

VOID tooltips_getappstring (
	_Inout_ PR_STRINGBUILDER buffer,
	_In_ ULONG app_hash,
	_In_opt_ PITEM_NETWORK ptr_network,
	_In_opt_ PITEM_LOG ptr_log
)
{
	PITEM_APP_INFO ptr_app_info;
	R_STRINGBUILDER sb;
	PR_STRING path = NULL;
	PITEM_APP ptr_app;
	PR_STRING string, value;
	PR_STRING version_info = NULL, signature_info = NULL;

	ptr_app = rulesfile_getappitem (app_hash);

	if (ptr_app)
	{
		if (ptr_app->real_path)
		{
			path = ptr_app->real_path;
		}
		else if (ptr_app->display_name)
		{
			path = ptr_app->display_name;
		}
		else
		{
			path = ptr_app->original_path;
		}
	}
	else if (ptr_network)
	{
		path = ptr_network->path;
	}
	else if (ptr_log)
	{
		if (ptr_log->path)
			path = ptr_log->path;
	}

	if (ptr_log)
		r_obj_appendstringbuilderformat (buffer, L"#%d - ", _InterlockedCompareExchange (&ptr_log->log_id, 0, 0));

	if (path)
	{
		r_obj_appendstringbuilder2 (buffer, &path->sr);
		r_obj_appendstringbuilder (buffer, SZ_CRLF);
	}

	r_obj_initializestringbuilder (&sb, 0);

	if (ptr_app)
	{
		if (ptr_app->display_name)
		{
			r_obj_appendstringbuilder (&sb, SZ_TAB);
			r_obj_appendstringbuilder2 (&sb, &ptr_app->display_name->sr);
			r_obj_appendstringbuilder (&sb, SZ_CRLF);
		}
	}

	ptr_app_info = appinfo_getbyhash (app_hash);

	if (ptr_app_info)
	{
		// both fields are replaced by worker threads (file queue / notification queue)
		// while this runs, so take referenced copies under lock_appinfo and use those
		r_queuedlock_acquireshared (&lock_appinfo);

		if (!r_obj_isstringempty (ptr_app_info->version_info))
			version_info = r_obj_reference (ptr_app_info->version_info);

		if (!r_obj_isstringempty (ptr_app_info->signature_info))
			signature_info = r_obj_reference (ptr_app_info->signature_info);

		r_queuedlock_releaseshared (&lock_appinfo);

		r_obj_dereference (ptr_app_info);
	}

	if (version_info)
	{
		r_obj_appendstringbuilder (&sb, SZ_TAB);
		r_obj_appendstringbuilder2 (&sb, &version_info->sr);
		r_obj_appendstringbuilder (&sb, SZ_CRLF);

		r_obj_dereference (version_info);
	}

	if (!r_obj_isstringempty2 (sb.string))
	{
		string = r_obj_concatstrings (
			2,
			r_locale_getstring (IDS_FILE),
			L":\r\n"
		);

		r_obj_insertstringbuilder2 (&sb, 0, &string->sr);
		r_obj_appendstringbuilder2 (buffer, &sb.string->sr);

		r_obj_dereference (string);
	}

	if (ptr_app)
	{
		if (!r_obj_isstringempty (ptr_app->comment))
		{
			string = r_obj_concatstrings (
				2,
				r_locale_getstring (IDS_COMMENT),
				L":\r\n"
			);

			r_obj_appendstringbuilder2 (buffer, &string->sr);

			r_obj_appendstringbuilder (buffer, SZ_TAB);
			r_obj_appendstringbuilder2 (buffer, &ptr_app->comment->sr);
			r_obj_appendstringbuilder (buffer, SZ_CRLF);

			r_obj_dereference (string);
		}
	}

	if (signature_info)
	{
		string = r_obj_concatstrings (
			4,
			r_locale_getstring (IDS_SIGNATURE),
			L":\r\n" SZ_TAB,
			signature_info->buffer,
			SZ_CRLF
		);

		r_obj_appendstringbuilder2 (buffer, &string->sr);

		r_obj_dereference (string);
		r_obj_dereference (signature_info);
	}

	r_obj_deletestringbuilder (&sb);

	if (ptr_app)
	{
		if (apptimer_isset (ptr_app))
		{
			value = apptimer_formatinterval (ptr_app->timer - r_unixtime_now ());

			if (value)
			{
				string = r_obj_concatstrings (
					4,
					r_locale_getstring (IDS_TIMELEFT),
					L":" SZ_TAB_CRLF,
					value->buffer,
					SZ_CRLF
				);

				r_obj_appendstringbuilder2 (buffer, &string->sr);

				r_obj_dereference (string);
				r_obj_dereference (value);
			}
		}
	}

	value = rulesfile_appexpandrules (app_hash, SZ_TAB_CRLF);

	if (value)
	{
		string = r_obj_concatstrings (
			4,
			r_locale_getstring (IDS_RULE),
			L":" SZ_TAB_CRLF,
			value->buffer,
			SZ_CRLF
		);

		r_obj_appendstringbuilder2 (buffer, &string->sr);

		r_obj_dereference (string);
		r_obj_dereference (value);
	}

	if (ptr_app)
	{
		r_obj_initializestringbuilder (&sb, 0);

		if (ptr_app->type == DATA_APP_NETWORK)
		{
			r_obj_appendstringbuilder (&sb, SZ_TAB);
			r_obj_appendstringbuilder (&sb, r_locale_getstring (IDS_HIGHLIGHT_NETWORK));
			r_obj_appendstringbuilder (&sb, SZ_CRLF);
		}
		else if (ptr_app->type == DATA_APP_PICO)
		{
			r_obj_appendstringbuilder (&sb, SZ_TAB);
			r_obj_appendstringbuilder (&sb, r_locale_getstring (IDS_HIGHLIGHT_PICO));
			r_obj_appendstringbuilder (&sb, SZ_CRLF);
		}

		if (rulesfile_isappfromsystem (ptr_app->real_path, app_hash))
		{
			r_obj_appendstringbuilder (&sb, SZ_TAB);
			r_obj_appendstringbuilder (&sb, r_locale_getstring (IDS_HIGHLIGHT_SYSTEM));
			r_obj_appendstringbuilder (&sb, SZ_CRLF);
		}

		if (netmon_isapphaveconnection (app_hash))
		{
			r_obj_appendstringbuilder (&sb, SZ_TAB);
			r_obj_appendstringbuilder (&sb, r_locale_getstring (IDS_HIGHLIGHT_CONNECTION));
			r_obj_appendstringbuilder (&sb, SZ_CRLF);
		}

		if (ptr_app->is_silent)
		{
			r_obj_appendstringbuilder (&sb, SZ_TAB);
			r_obj_appendstringbuilder (&sb, r_locale_getstring (IDS_HIGHLIGHT_SILENT));
			r_obj_appendstringbuilder (&sb, SZ_CRLF);
		}

		if (ptr_app->is_logexcluded)
		{
			r_obj_appendstringbuilder (&sb, SZ_TAB);
			r_obj_appendstringbuilder (&sb, r_locale_getstring (IDS_HIGHLIGHT_LOGEXCLUDED));
			r_obj_appendstringbuilder (&sb, SZ_CRLF);
		}

		if (ptr_app->is_lockdownallowed)
		{
			r_obj_appendstringbuilder (&sb, SZ_TAB);
			r_obj_appendstringbuilder (&sb, r_locale_getstring (IDS_HIGHLIGHT_LOCKDOWNALLOWED));
			r_obj_appendstringbuilder (&sb, SZ_CRLF);
		}

		if (ptr_app->is_networkhidden)
		{
			r_obj_appendstringbuilder (&sb, SZ_TAB);
			r_obj_appendstringbuilder (&sb, r_locale_getstring (IDS_HIGHLIGHT_NETWORKHIDDEN));
			r_obj_appendstringbuilder (&sb, SZ_CRLF);
		}

		if (ptr_app->is_notifyonconnect)
		{
			r_obj_appendstringbuilder (&sb, SZ_TAB);
			r_obj_appendstringbuilder (&sb, r_locale_getstring (IDS_HIGHLIGHT_NOTIFYONCONNECT));
			r_obj_appendstringbuilder (&sb, SZ_CRLF);
		}

		if (ptr_app->is_undeletable)
		{
			r_obj_appendstringbuilder (&sb, SZ_TAB);
			r_obj_appendstringbuilder (&sb, r_locale_getstring (IDS_DISABLEREMOVAL));
			r_obj_appendstringbuilder (&sb, SZ_CRLF);
		}

		value = autorule_getsourcetext (ptr_app);

		if (value)
		{
			r_obj_appendstringbuilder (&sb, SZ_TAB);
			r_obj_appendstringbuilder2 (&sb, &value->sr);
			r_obj_appendstringbuilder (&sb, SZ_CRLF);

			r_obj_dereference (value);
		}

		if (!rulesfile_isappexists (ptr_app))
		{
			r_obj_appendstringbuilder (&sb, SZ_TAB);
			r_obj_appendstringbuilder (&sb, r_locale_getstring (IDS_HIGHLIGHT_INVALID));
			r_obj_appendstringbuilder (&sb, SZ_CRLF);
		}

		string = r_obj_finalstringbuilder (&sb);

		if (!r_obj_isstringempty2 (string))
		{
			r_obj_insertstringbuilderformat (&sb, 0, L"%s:\r\n", r_locale_getstring (IDS_NOTES));

			r_obj_appendstringbuilder2 (buffer, &sb.string->sr);
		}

		r_obj_deletestringbuilder (&sb);

		r_obj_dereference (ptr_app);
	}

	if (ptr_log)
	{
		r_obj_appendstringbuilder (buffer, r_locale_getstring (IDS_TITLE_ADVANCED));
		r_obj_appendstringbuilder (buffer, L":\r\n");

		r_obj_appendstringbuilder (buffer, SZ_TAB);

		r_obj_appendstringbuilder (buffer, r_locale_getstring (IDS_FILTER));
		r_obj_appendstringbuilder (buffer, L": ");

		if (ptr_log->filter_name)
		{
			r_obj_appendstringbuilder2 (buffer, &ptr_log->filter_name->sr);
		}
		else
		{
			r_obj_appendstringbuilder (buffer, r_locale_getstring (IDS_STATUS_EMPTY));
		}

		r_obj_appendstringbuilder (buffer, SZ_CRLF SZ_TAB);

		r_obj_appendstringbuilder (buffer, r_locale_getstring (IDS_LAYER));
		r_obj_appendstringbuilder (buffer, L": ");

		if (ptr_log->layer_name)
		{
			r_obj_appendstringbuilder2 (buffer, &ptr_log->layer_name->sr);
		}
		else
		{
			r_obj_appendstringbuilder (buffer, r_locale_getstring (IDS_STATUS_EMPTY));
		}

		r_obj_appendstringbuilder (buffer, SZ_CRLF);
	}
}

// a localized printf format is data: accept it only with exactly one "%d" and nothing else
static LPCWSTR tooltips_getsafecountformat (
	_In_opt_ LPCWSTR format
)
{
	ULONG_PTR count = 0;

	if (!format)
		return L"(+%d)";

	for (LPCWSTR ptr = format; *ptr; ptr++)
	{
		if (*ptr != L'%')
			continue;

		ptr += 1;

		if (*ptr == L'%')
			continue; // escaped percent sign, consumes no argument

		if (*ptr != L'd' || ++count > 1)
			return L"(+%d)";
	}

	return (count == 1) ? format : L"(+%d)";
}

static ULONG_PTR tooltips_appendrule (
	_Inout_ PR_STRINGBUILDER sb,
	_In_ PITEM_RULE ptr_rule,
	_In_ LONG_PTR lparam,
	_In_ ULONG_PTR apps_limit
)
{
	PR_STRING string1, string2;
	ULONG_PTR apps_shown = 0;
	ULONG_PTR apps_rest = 0;

	string1 = rulesfile_rulesexpandrules (ptr_rule->rule_remote);
	string2 = rulesfile_rulesexpandrules (ptr_rule->rule_local);

	r_obj_appendstringbuilderformat (
		sb,
		L"%s (#%" TEXT (PR_LONG_PTR) L")\r\n%s (%s):\r\n%s%s\r\n%s (%s):\r\n%s%s",
		r_obj_getstringordefault (ptr_rule->name, r_locale_getstring (IDS_STATUS_EMPTY)),
		lparam,
		r_locale_getstring (IDS_RULE),
		r_locale_getstring (IDS_DIRECTION_REMOTE),
		SZ_TAB,
		r_obj_getstringordefault (string1, r_locale_getstring (IDS_STATUS_EMPTY)),
		r_locale_getstring (IDS_RULE),
		r_locale_getstring (IDS_DIRECTION_LOCAL),
		SZ_TAB,
		r_obj_getstringordefault (string2, r_locale_getstring (IDS_STATUS_EMPTY))
	);

	if (string1)
		r_obj_dereference (string1);

	if (string2)
		r_obj_dereference (string2);

	if (rulesfile_isforallapps (ptr_rule))
		string1 = r_obj_createstring (r_locale_getstring (IDS_RULE_APPS_ALL));
	else if (r_obj_isempty (ptr_rule->apps))
		string1 = r_obj_createstring (r_locale_getstring (IDS_RULE_APPS_MISSING));
	else
		string1 = rulesfile_rulesexpandapps_ex (ptr_rule, TRUE, SZ_TAB_CRLF, apps_limit, &apps_shown, &apps_rest);

	if (string1)
	{
		string2 = r_obj_concatstrings (
			4,
			SZ_CRLF,
			r_locale_getstring (IDS_TAB_APPS),
			L":\r\n" SZ_TAB,
			string1->buffer
		);

		r_obj_appendstringbuilder2 (sb, &string2->sr);

		if (apps_rest)
		{
			r_obj_appendstringbuilder (sb, SZ_TAB_CRLF);
			r_obj_appendstringbuilderformat (sb, tooltips_getsafecountformat (r_locale_getstring (IDS_TOOLTIP_MOREAPPS)), (LONG)apps_rest);
		}

		r_obj_appendstringbuilder (sb, SZ_CRLF);

		r_obj_dereference (string1);
		r_obj_dereference (string2);
	}

	if (!r_obj_isstringempty (ptr_rule->comment))
	{
		string1 = r_obj_concatstrings (
			3,
			SZ_CRLF,
			r_locale_getstring (IDS_COMMENT),
			L":\r\n" SZ_TAB
		);

		r_obj_appendstringbuilder2 (sb, &string1->sr);
		r_obj_appendstringbuilder2 (sb, &ptr_rule->comment->sr);

		r_obj_dereference (string1);
	}

	if (ptr_rule->is_readonly && ptr_rule->type == DATA_RULE_USER)
	{
		string2 = r_obj_concatstrings (
			4,
			SZ_CRLF,
			r_locale_getstring (IDS_NOTES),
			L":\r\n" SZ_TAB,
			r_locale_getstring (IDS_INTERNAL_RULE)
		);

		r_obj_appendstringbuilder2 (sb, &string2->sr);

		r_obj_dereference (string2);
	}

	return apps_shown;
}

_Ret_maybenull_
PR_STRING tooltips_getbylparam (
	_In_ HWND hwnd,
	_In_ INT listview_id,
	_In_ LONG_PTR lparam,
	_In_ ULONG_PTR max_length
)
{
	PR_STRING string1;
	PITEM_NETWORK ptr_network;
	R_STRINGBUILDER sb;
	PITEM_RULE ptr_rule;
	PITEM_LOG ptr_log;
	ULONG_PTR apps_limit;
	ULONG_PTR apps_shown;

	r_obj_initializestringbuilder (&sb, 0);

	switch (listview_id)
	{
		case IDC_APPS_PROGRAM:
		case IDC_APPS_SERVICE:
		case IDC_APPS_UWP:
		case IDC_APPS_TRUSTED:
		case IDC_RULE_APPS_ID:
		{
			tooltips_getappstring (&sb, (ULONG)lparam, NULL, NULL);
			break;
		}

		case IDC_AUTORULES:
		{
			r_obj_deletestringbuilder (&sb);

			return autoruleui_gettooltip ((ULONG)lparam);
		}

		case IDC_RULES_BLOCKLIST:
		case IDC_RULES_SYSTEM:
		case IDC_RULES_CUSTOM:
		case IDC_APP_RULES_ID:
		{
			if (listview_id == IDC_RULES_CUSTOM && userrules_ispathrow ((ULONG_PTR)lparam))
			{
				r_obj_deletestringbuilder (&sb);

				return autoruleui_gettooltip ((ULONG)((ULONG_PTR)lparam & ~USERRULES_PATHROW));
			}

			ptr_rule = (listview_id == IDC_APP_RULES_ID) ? editor_getapprule (hwnd, (ULONG_PTR)lparam) : rulesfile_getrulebyid (lparam);

			if (!ptr_rule)
				break;

			apps_limit = MAXULONG_PTR;

			while (TRUE)
			{
				apps_shown = tooltips_appendrule (&sb, ptr_rule, lparam, apps_limit);

				// Remove whole app entries to reduce truncation in the list view's fixed buffer.
				// The remaining fields can still exceed the buffer.
				if (!max_length || !apps_shown || (sb.string->length / sizeof (WCHAR)) < max_length)
					break;

				apps_limit = apps_shown - 1;

				r_obj_deletestringbuilder (&sb);
				r_obj_initializestringbuilder (&sb, 0);
			}

			r_obj_dereference (ptr_rule);

			break;
		}

		case IDC_NETWORK:
		{
			ptr_network = netmon_getitem ((ULONG)lparam);

			if (!ptr_network)
				break;

			tooltips_getappstring (&sb, ptr_network->app_hash, ptr_network, NULL);

			r_obj_dereference (ptr_network);

			break;
		}

		case IDC_LOG:
		{
			ptr_log = rulesfile_getlogitem ((ULONG)lparam);

			if (!ptr_log)
				break;

			tooltips_getappstring (&sb, ptr_log->app_hash, NULL, ptr_log);

			r_obj_dereference (ptr_log);

			break;
		}
	}

	string1 = r_obj_finalstringbuilder (&sb);

	if (!r_obj_isstringempty2 (string1))
		return string1;

	r_obj_deletestringbuilder (&sb);

	return NULL;
}
