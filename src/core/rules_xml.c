// Copyright (c) 2027 Bolle - https://github.com/Bolle1987
// simplewall: Copyright (c) 2019-2026 Henry++

#include "lib/routine.h"
#include "core/apptimer.h"
#include "core/rules_xml.h"
#include "res/resource.h"
#include "core/appinfo.h"
#include "core/autorule.h"
#include "core/config_keys.h"
#include "core/model.h"
#include "core/rulesfile.h"
#include "core/state.h"
#include "wfp/wfp.h"

_Success_ (SUCCEEDED (return))
HRESULT rules_xml_initialize (
	_Out_ PDB_INFORMATION db_info,
	_In_ BOOLEAN is_reader
)
{
	RtlZeroMemory (db_info, sizeof (DB_INFORMATION));

	return r_xml_initializelibrary (&db_info->xml_library, is_reader);
}

VOID rules_xml_destroy (
	_Inout_ PDB_INFORMATION db_info
)
{
	if (db_info->bytes)
		r_obj_clearreference ((PVOID_PTR)&db_info->bytes);

	// The internal rules container allocates its header hash in rules_xml_decodebody.
	if (db_info->hash)
		r_obj_clearreference ((PVOID_PTR)&db_info->hash);

	r_xml_destroylibrary (&db_info->xml_library);
}

_Success_ (NT_SUCCESS (return))
NTSTATUS rules_xml_gethash (
	_In_ PR_BYTEREF bytes,
	_Out_ PR_BYTE_PTR out_buffer
)
{
	R_CRYPT_CONTEXT hash_context;
	NTSTATUS status;

	*out_buffer = NULL;

	status = r_crypt_createhashcontext (&hash_context, BCRYPT_SHA256_ALGORITHM);

	if (!NT_SUCCESS (status))
		return status;

	status = r_crypt_hashbuffer (&hash_context, bytes->buffer, (ULONG)bytes->length);

	if (NT_SUCCESS (status))
		status = r_crypt_finalhashcontext (&hash_context, NULL, out_buffer);

	r_crypt_destroycryptcontext (&hash_context);

	return status;
}

_Success_ (NT_SUCCESS (return))
NTSTATUS rules_xml_ishashvalid (
	_In_ PR_BYTEREF buffer,
	_In_ PR_BYTEREF hash_bytes
)
{
	PR_BYTE new_hash_bytes = NULL;
	UCHAR difference;
	NTSTATUS status;

	status = rules_xml_gethash (buffer, &new_hash_bytes);

	if (!NT_SUCCESS (status))
		return status;

	// Reject truncated or padded hashes. Accumulate differences across all bytes of equal-length hashes.
	if (hash_bytes->length != new_hash_bytes->length)
	{
		status = STATUS_INVALID_IMAGE_HASH;
	}
	else
	{
		difference = 0;

		for (ULONG_PTR i = 0; i < new_hash_bytes->length; i++)
			difference |= (UCHAR)hash_bytes->buffer[i] ^ (UCHAR)new_hash_bytes->buffer[i];

		status = (difference == 0) ? STATUS_SUCCESS : STATUS_INVALID_IMAGE_HASH;
	}

	r_obj_dereference (new_hash_bytes);

	return status;
}

_Success_ (NT_SUCCESS (return))
NTSTATUS rules_xml_openfrombuffer (
	_Inout_ PDB_INFORMATION db_info,
	_In_ PR_STORAGE storage,
	_In_ ENUM_TYPE_XML type
)
{
	r_obj_movereference ((PVOID_PTR)&db_info->bytes, r_obj_createbyte4 (storage));

	if (!db_info->bytes)
		return STATUS_NO_DATA_DETECTED;

	return rules_xml_decodebuffer (db_info, type);
}

_Success_ (NT_SUCCESS (return))
NTSTATUS rules_xml_openfromfile (
	_Inout_ PDB_INFORMATION db_info,
	_In_ PR_STRING path,
	_In_ ENUM_TYPE_XML type
)
{
	HANDLE hfile;
	NTSTATUS status;

	if (db_info->bytes)
		r_obj_clearreference ((PVOID_PTR)&db_info->bytes);

	status = r_fs_openfile (&path->sr, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, 0, FALSE, &hfile);

	if (!NT_SUCCESS (status))
		return status;

	status = r_fs_readbytes (hfile, &db_info->bytes);

	if (NT_SUCCESS (status))
		status = rules_xml_decodebuffer (db_info, type);

	NtClose (hfile);

	return status;
}

static VOID rules_xml_logdropped (
	_Inout_ PDB_INFORMATION db_info,
	_In_ NTSTATUS status,
	_In_opt_ PR_STRING name
)
{
	db_info->is_altered = TRUE;

	r_log (LOG_LEVEL_WARNING, NULL, TEXT (__FUNCTION__), status, r_obj_getstring (name));
}

// FALSE: anything but true, false, 1, 0 or no value at all
static BOOLEAN rules_xml_readboolean (
	_Inout_ PDB_INFORMATION db_info,
	_In_ LPCWSTR attrib_name,
	_Out_ PBOOLEAN value
)
{
	R_STRINGREF text;

	*value = FALSE;

	if (r_xml_getattribute (&db_info->xml_library, attrib_name, &text) != S_OK)
		return TRUE;

	*value = r_str_isequal2 (&text, L"true", TRUE) || r_str_isequal2 (&text, L"1", TRUE);

	return *value || r_str_isequal2 (&text, L"false", TRUE) || r_str_isequal2 (&text, L"0", TRUE);
}

static VOID rules_xml_logunknownvalue (
	_Inout_ PDB_INFORMATION db_info,
	_In_opt_ PR_STRING name,
	_In_ LPCWSTR attrib_name
)
{
	db_info->is_altered = TRUE;

	r_log_v (LOG_LEVEL_WARNING, NULL, TEXT (__FUNCTION__), STATUS_INVALID_PARAMETER, L"%s: %s", r_obj_getstringordefault (name, L"<noname>"), attrib_name);
}

static BOOLEAN rules_xml_readswitch (
	_Inout_ PDB_INFORMATION db_info,
	_In_opt_ PR_STRING name,
	_In_ LPCWSTR attrib_name,
	_In_ BOOLEAN default_value
)
{
	BOOLEAN value;

	if (rules_xml_readboolean (db_info, attrib_name, &value))
		return value;

	rules_xml_logunknownvalue (db_info, name, attrib_name);

	return default_value;
}

static BOOLEAN rules_xml_readnumber (
	_Inout_ PDB_INFORMATION db_info,
	_In_ LPCWSTR attrib_name,
	_Out_ PLONG64 value
)
{
	R_STRINGREF text;
	ULONG base;

	*value = 0;

	if (r_xml_getattribute (&db_info->xml_library, attrib_name, &text) != S_OK)
		return TRUE;

	if (r_obj_isstringempty2 (&text) || !iswxdigit (text.buffer[r_str_getlength2 (&text) - 1]))
		return FALSE;

	return r_str_tointeger64 (&text, 0, &base, value) && (base == 10 || base == 16);
}

// A mistyped attribute may have been a condition, or the one that blocks: an allow entry is switched off.
// Both lines always write "is_enabled" of a rule: where it is missing, the mistyped attribute may be the one, and
// a block entry is switched on.
static BOOLEAN rules_xml_readenabled (
	_Inout_ PDB_INFORMATION db_info,
	_In_opt_ PR_STRING name,
	_In_reads_ (count) const LPCWSTR attributes[],
	_In_ ULONG count,
	_In_ BOOLEAN is_block
)
{
	PR_STRING string;
	R_STRINGREF sr;
	BOOLEAN is_enabled;

	is_enabled = rules_xml_readswitch (db_info, name, L"is_enabled", is_block);

	string = r_xml_findotherattribute (&db_info->xml_library, attributes, count);

	if (!string)
		return is_enabled;

	rules_xml_logunknownvalue (db_info, name, string->buffer);

	if (!is_block)
	{
		is_enabled = FALSE;
	}
	else if (r_xml_getattribute (&db_info->xml_library, L"is_enabled", &sr) != S_OK)
	{
		is_enabled = TRUE;
	}

	r_obj_dereference (string);

	return is_enabled;
}

VOID rules_xml_parse_app (
	_Inout_ PDB_INFORMATION db_info
)
{
	static const LPCWSTR attributes[] = {
		L"path", L"hash", L"comment", L"timestamp", L"last_connect", L"timer", L"autorule", L"autorule_time", L"autorule_override",
		L"is_undeletable", L"is_silent", L"is_logexcluded", L"is_lockdownallowed", L"is_networkhidden", L"is_notifyonconnect", L"is_enabled"
	};

	PITEM_APP ptr_app;
	PR_STRING path, string;
	LONG64 timer, timestamp;
	ULONG autorule_id;
	BOOLEAN is_enabled;

	path = r_xml_getattribute_string (&db_info->xml_library, L"path");

	if (r_obj_isstringempty (path))
	{
		rules_xml_logdropped (db_info, STATUS_OBJECT_NAME_INVALID, NULL);

		return;
	}

	// the system folders come from the system configuration, not from the process environment
	if (r_str_findchar (&path->sr, L'%', FALSE) != SIZE_MAX)
	{
		if (autorule_expandvariables (&path->sr, &string))
			r_obj_movereference ((PVOID_PTR)&path, string);
	}

	if (r_str_isstartswith2 (&path->sr, L"\\device\\", TRUE))
		r_obj_movereference ((PVOID_PTR)&path, r_path_dospathfromnt (&path->sr));

	if (!r_obj_isstringempty2 (path))
	{
		ptr_app = rulesfile_addapplication (DATA_UNKNOWN, path, NULL, NULL);

		if (ptr_app)
		{
			{
				is_enabled = rules_xml_readenabled (db_info, path, attributes, RTL_NUMBER_OF (attributes), FALSE);

				if (!rules_xml_readnumber (db_info, L"timer", &timer))
				{
					rules_xml_logunknownvalue (db_info, path, L"timer");

					is_enabled = FALSE;
				}

				rulesfile_setappinfo_isenabled (ptr_app, is_enabled);
				rulesfile_setappinfo_issilent (ptr_app, rules_xml_readswitch (db_info, path, L"is_silent", FALSE));
				rulesfile_setappinfo_isundeletable (ptr_app, rules_xml_readswitch (db_info, path, L"is_undeletable", FALSE));
				rulesfile_setappinfo_islogexcluded (ptr_app, rules_xml_readswitch (db_info, path, L"is_logexcluded", FALSE));
				rulesfile_setappinfo_islockdownallowed (ptr_app, rules_xml_readswitch (db_info, path, L"is_lockdownallowed", FALSE));
				rulesfile_setappinfo_isnetworkhidden (ptr_app, rules_xml_readswitch (db_info, path, L"is_networkhidden", FALSE));
				rulesfile_setappinfo_isnotifyonconnect (ptr_app, rules_xml_readswitch (db_info, path, L"is_notifyonconnect", FALSE));

				timestamp = r_xml_getattribute_long64 (&db_info->xml_library, L"timestamp");

				if (timestamp)
					rulesfile_setappinfo_timestamp (ptr_app, timestamp);

				timestamp = r_xml_getattribute_long64 (&db_info->xml_library, L"last_connect");

				if (timestamp)
					rulesfile_setappinfo_lastconnect (ptr_app, timestamp);

				if (timer && ptr_app->is_enabled)
					rulesfile_setappinfo_timer (ptr_app, timer);

				autorule_id = (ULONG)r_xml_getattribute_long (&db_info->xml_library, L"autorule");

				if (autorule_id)
				{
					rulesfile_setappinfo_autoruleid (ptr_app, autorule_id);

					timestamp = r_xml_getattribute_long64 (&db_info->xml_library, L"autorule_time");

					rulesfile_setappinfo_autoruletime (ptr_app, timestamp);

					// the flags just read are the ones the rule decided
					autorule_setstate (ptr_app);
				}

				// decided by hand after the rule with this id
				autorule_id = (ULONG)r_xml_getattribute_long (&db_info->xml_library, L"autorule_override");

				if (autorule_id)
				{
					rulesfile_setappinfo_autoruleid (ptr_app, autorule_id);
					rulesfile_setappinfo_isautoruleoverride (ptr_app, TRUE);
				}

				string = r_xml_getattribute_string (&db_info->xml_library, L"hash");

				if (string)
				{
					if (!r_obj_isstringempty2 (string))
					{
						rulesfile_setappinfo_hash (ptr_app, string);
					}
					else
					{
						r_obj_dereference (string);
					}
				}

				string = r_xml_getattribute_string (&db_info->xml_library, L"comment");

				if (string)
				{
					if (!r_obj_isstringempty2 (string))
					{
						rulesfile_setappinfo_comment (ptr_app, string);
					}
					else
					{
						r_obj_dereference (string);
					}
				}

				r_obj_dereference (ptr_app);
			}
		}
		else
		{
			rules_xml_logdropped (db_info, STATUS_OBJECT_NAME_INVALID, path);
		}
	}
	else
	{
		rules_xml_logdropped (db_info, STATUS_OBJECT_NAME_INVALID, NULL);
	}

	r_obj_dereference (path);
}

// a path that does not become an app (rulesfile_addapplication refuses a folder, an entry of another
// path holds its hash) goes to apps_unresolved as it was stored, so the save keeps it
VOID rules_xml_setruleapps (
	_Inout_ PITEM_RULE ptr_rule,
	_In_ PR_STRINGREF apps
)
{
	PR_STRING path_string = NULL;
	R_STRINGREF first_part, sr;
	R_STRINGBUILDER unresolved_sb;
	PITEM_APP ptr_app;
	ULONG app_hash;

	r_obj_initializestringbuilder (&unresolved_sb, 0);

	r_obj_initializestringref2 (&sr, apps);

	while (sr.length != 0)
	{
		r_str_splitatchar (&sr, DIVIDER_APP[0], &first_part, &sr);

		// the system folders come from the system configuration, not from the process environment
		if (!autorule_expandvariables (&first_part, &path_string))
			path_string = r_obj_createstring2 (&first_part);

		app_hash = r_str_gethash2 (&path_string->sr, TRUE);

		if (app_hash)
		{
			if ((ptr_rule->is_fordriver || ptr_rule->is_forservice) && rulesfile_issystemhash (app_hash))
			{
				r_obj_dereference (path_string);
				continue;
			}

			ptr_app = rulesfile_getappitem (app_hash);

			// an entry of another path under this hash is not the app of the rule
			if (ptr_app && !appinfo_isapppath (ptr_app, &path_string->sr))
				r_obj_clearreference ((PVOID_PTR)&ptr_app);
			else if (!ptr_app)
				ptr_app = rulesfile_addapplication (DATA_UNKNOWN, path_string, NULL, NULL);

			if (ptr_app)
			{
				app_hash = ptr_app->app_hash;

				r_obj_dereference (ptr_app);
			}
			else
			{
				// no hash of an app that does not exist: its filter would fail and the
				// rule would not count as one without apps
				app_hash = 0;

				if (!r_obj_isstringempty2 (unresolved_sb.string))
					r_obj_appendstringbuilder (&unresolved_sb, DIVIDER_APP);

				r_obj_appendstringbuilder2 (&unresolved_sb, &first_part);
			}

			if (app_hash)
			{
				r_obj_addhashtableitem (ptr_rule->apps, app_hash, NULL);

				if (ptr_rule->type == DATA_RULE_SYSTEM)
					rulesfile_setappinfobyhash_isundeletable (app_hash);
			}
		}

		r_obj_dereference (path_string);
	}

	if (!r_obj_isstringempty2 (unresolved_sb.string))
	{
		r_obj_movereference ((PVOID_PTR)&ptr_rule->apps_unresolved, r_obj_finalstringbuilder (&unresolved_sb));
	}
	else
	{
		r_obj_deletestringbuilder (&unresolved_sb);
	}
}

static BOOLEAN rules_xml_readaction (
	_Inout_ PDB_INFORMATION db_info,
	_Out_ FWP_ACTION_TYPE *action
)
{
	LONG64 number;
	BOOLEAN is_block;
	BOOLEAN is_known;

	is_known = rules_xml_readboolean (db_info, L"is_block", &is_block);

	if (!is_known && rules_xml_readnumber (db_info, L"is_block", &number) && number)
		is_block = TRUE;

	*action = is_block ? FWP_ACTION_BLOCK : FWP_ACTION_PERMIT;

	return is_known;
}

VOID rules_xml_parse_rule (
	_Inout_ PDB_INFORMATION db_info,
	_In_ ENUM_TYPE_DATA type
)
{
	static const LPCWSTR attributes[] = {
		L"name", L"rule", L"rule_local", L"comment", L"dir", L"protocol", L"version", L"apps", L"is_block", L"is_enabled", L"is_services", L"is_kernel", L"os_version"
	};

	PR_STRING comment, config_apps = NULL, rule_name, rule_local, rule_remote, string;
	PITEM_RULE_CONFIG ptr_config;
	R_STRINGREF sr;
	R_STRINGBUILDER sb;
	PITEM_RULE ptr_rule;
	FWP_DIRECTION direction;
	FWP_ACTION_TYPE action;
	ADDRESS_FAMILY af;
	UINT8 protocol;
	LONG64 value;
	BOOLEAN is_services;
	BOOLEAN is_kernel;
	BOOLEAN is_internal;
	BOOLEAN is_unknown = FALSE;
	NTSTATUS status;

	status = r_xml_getattribute (&db_info->xml_library, L"os_version", &sr);

	if (SUCCEEDED (status) && !rulesfile_isrulesupportedbyos (&sr))
	{
		if (type == DATA_RULE_USER)
		{
			db_info->is_altered = TRUE;

			rule_name = r_xml_getattribute_string (&db_info->xml_library, L"name");

			r_log (LOG_LEVEL_WARNING, NULL, TEXT (__FUNCTION__), STATUS_NOT_SUPPORTED, r_obj_getstringordefault (rule_name, L"<noname>"));

			if (rule_name)
				r_obj_dereference (rule_name);
		}

		return;
	}

	rule_name = r_xml_getattribute_string (&db_info->xml_library, L"name");

	if (!rule_name)
	{
		db_info->is_altered = TRUE;

		r_log (LOG_LEVEL_WARNING, NULL, TEXT (__FUNCTION__), STATUS_OBJECT_NAME_INVALID, NULL);

		return;
	}

	rule_remote = r_xml_getattribute_string (&db_info->xml_library, L"rule");
	rule_local = r_xml_getattribute_string (&db_info->xml_library, L"rule_local");
	comment = r_xml_getattribute_string (&db_info->xml_library, L"comment");

	if (!rules_xml_readaction (db_info, &action))
	{
		rules_xml_logunknownvalue (db_info, rule_name, L"is_block");

		is_unknown = TRUE;
	}

	// an unknown direction, protocol or address family becomes "all": a block rule stays on and
	// blocks more, any other rule is switched off below
	if (!rules_xml_readnumber (db_info, L"dir", &value) || (value != FWP_DIRECTION_OUTBOUND && value != FWP_DIRECTION_INBOUND && value != FWP_DIRECTION_MAX))
	{
		is_unknown = TRUE;

		rules_xml_logunknownvalue (db_info, rule_name, L"dir");

		value = FWP_DIRECTION_MAX;
	}

	direction = (FWP_DIRECTION)value;

	if (!rules_xml_readnumber (db_info, L"protocol", &value) || value < 0 || value > MAXUINT8)
	{
		is_unknown = TRUE;

		rules_xml_logunknownvalue (db_info, rule_name, L"protocol");

		value = 0;
	}

	protocol = (UINT8)value;

	if (!rules_xml_readnumber (db_info, L"version", &value) || (value != AF_UNSPEC && value != AF_INET && value != AF_INET6))
	{
		is_unknown = TRUE;

		rules_xml_logunknownvalue (db_info, rule_name, L"version");

		value = AF_UNSPEC;
	}

	af = (ADDRESS_FAMILY)value;

	if (!rules_xml_readboolean (db_info, L"is_services", &is_services))
	{
		is_unknown = TRUE;

		rules_xml_logunknownvalue (db_info, rule_name, L"is_services");
	}

	if (!rules_xml_readboolean (db_info, L"is_kernel", &is_kernel))
	{
		is_unknown = TRUE;

		rules_xml_logunknownvalue (db_info, rule_name, L"is_kernel");
	}

	ptr_rule = rulesfile_addrule (rule_name, rule_remote, rule_local, direction, action, protocol, af);

	if ((rule_remote && ptr_rule->rule_remote->length != rule_remote->length) || (rule_local && ptr_rule->rule_local->length != rule_local->length))
		db_info->is_altered = TRUE;

	if (!r_obj_isstringempty (comment))
	{
		r_obj_movereference ((PVOID_PTR)&ptr_rule->comment, comment);
	}
	else
	{
		if (comment)
			r_obj_dereference (comment);
	}

	ptr_rule->is_forservice = is_services && type != DATA_RULE_USER;
	ptr_rule->is_fordriver = is_kernel && type != DATA_RULE_USER;

	if (type == DATA_RULE_USER)
	{
		ptr_rule->is_enabled = rules_xml_readenabled (db_info, rule_name, attributes, RTL_NUMBER_OF (attributes), action == FWP_ACTION_BLOCK);
	}
	else
	{
		ptr_rule->is_enabled = rules_xml_readswitch (db_info, rule_name, L"is_enabled", action == FWP_ACTION_BLOCK);
	}

	ptr_rule->type = (type == DATA_RULE_SYSTEM_USER) ? DATA_RULE_USER : type;
	ptr_rule->is_readonly = (type != DATA_RULE_USER);

	if (type == DATA_RULE_BLOCKLIST)
	{
		ptr_rule->weight = FWW_RULE_BLOCKLIST;
	}
	else if (type == DATA_RULE_SYSTEM || type == DATA_RULE_SYSTEM_USER)
	{
		ptr_rule->weight = FWW_RULE_SYSTEM;
	}
	else if (type == DATA_RULE_USER)
	{
		ptr_rule->weight = (ptr_rule->action == FWP_ACTION_BLOCK) ? FWW_RULE_USER_BLOCK : FWW_RULE_USER;
	}

	ptr_rule->is_enabled_default = ptr_rule->is_enabled;

	is_internal = (type == DATA_RULE_BLOCKLIST || type == DATA_RULE_SYSTEM || type == DATA_RULE_SYSTEM_USER);

	if (is_internal)
	{
		// read the config entry under the lock and keep an own reference to its
		// apps string: a parallel table clear could free the entry once the lock is
		// released.
		r_queuedlock_acquireshared (&lock_rules_config);

		ptr_config = (PITEM_RULE_CONFIG)r_obj_findhashtable (g_rules_config, ptr_rule->rule_hash);

		if (ptr_config)
		{
			ptr_rule->is_enabled = ptr_config->is_enabled;

			if (!r_obj_isstringempty (ptr_config->apps))
				config_apps = r_obj_reference (ptr_config->apps);
		}

		r_queuedlock_releaseshared (&lock_rules_config);
	}

	r_obj_initializestringbuilder (&sb, 0);

	string = r_xml_getattribute_string (&db_info->xml_library, L"apps");

	if (!r_obj_isstringempty (string))
	{
		r_obj_appendstringbuilder2 (&sb, &string->sr);

		r_obj_dereference (string);
	}

	if (config_apps)
	{
		if (!r_obj_isstringempty2 (sb.string))
			r_obj_appendstringbuilder (&sb, DIVIDER_APP);

		r_obj_appendstringbuilder2 (&sb, &config_apps->sr);
	}

	// the marks are not saved with a user rule: next to apps they become entries of the list, so the
	// rule means the same after the next save; without apps it covers every app anyway
	if (type == DATA_RULE_USER && !r_obj_isstringempty2 (sb.string))
	{
		if (is_services)
			r_obj_appendstringbuilder (&sb, DIVIDER_APP L"%SystemRoot%\\System32\\svchost.exe");

		if (is_kernel)
			r_obj_appendstringbuilder (&sb, DIVIDER_APP PROC_SYSTEM_NAME);
	}

	string = r_obj_finalstringbuilder (&sb);

	if (!r_obj_isstringempty2 (string))
	{
		rules_xml_setruleapps (ptr_rule, &string->sr);

		if (ptr_rule->is_enabled && r_obj_isempty (ptr_rule->apps))
			ptr_rule->is_enabled = FALSE;
	}

	if (is_unknown && ptr_rule->action != FWP_ACTION_BLOCK)
		ptr_rule->is_enabled = FALSE;

	r_queuedlock_acquireexclusive (&lock_rules);
	r_obj_addlistitem (g_rules_list, ptr_rule, NULL);
	r_queuedlock_releaseexclusive (&lock_rules);

	r_obj_deletestringbuilder (&sb);

	if (config_apps)
		r_obj_dereference (config_apps);

	if (rule_remote)
		r_obj_dereference (rule_remote);

	if (rule_local)
		r_obj_dereference (rule_local);

	r_obj_dereference (rule_name);
}

// rule_hash is built from the name truncated to RULE_NAME_CCH_MAX (rulesfile_addrule), so the name
// is truncated here too, or the configuration override of a long name would never be found again
FORCEINLINE ULONG rules_xml_getrulenamehash (
	_In_ PR_STRING rule_name
)
{
	R_STRINGREF sr;

	r_obj_initializestringref2 (&sr, &rule_name->sr);

	if (r_str_getlength2 (&sr) > RULE_NAME_CCH_MAX)
		sr.length = RULE_NAME_CCH_MAX * sizeof (WCHAR);

	return r_str_gethash2 (&sr, TRUE);
}

VOID rules_xml_parse_ruleconfig (
	_Inout_ PDB_INFORMATION db_info
)
{
	PITEM_RULE_CONFIG ptr_config;
	PR_STRING apps_string, rule_name;
	ULONG rule_hash;
	BOOLEAN is_enabled;
	BOOLEAN is_known;

	rule_name = r_xml_getattribute_string (&db_info->xml_library, L"name");

	if (!rule_name)
	{
		rules_xml_logdropped (db_info, STATUS_OBJECT_NAME_INVALID, NULL);

		return;
	}

	rule_hash = rules_xml_getrulenamehash (rule_name);

	if (!rule_hash)
	{
		rules_xml_logdropped (db_info, STATUS_OBJECT_NAME_INVALID, rule_name);

		r_obj_dereference (rule_name);

		return;
	}

	// read the attributes up front, so lookup, insert and initialization run under
	// one exclusive lock. Otherwise a concurrent writer could insert the same hash in
	// between, or another thread could see the new entry with an uninitialized "apps".
	is_enabled = rules_xml_readswitch (db_info, rule_name, L"is_enabled", FALSE);

	apps_string = r_xml_getattribute_string (&db_info->xml_library, L"apps");

	r_queuedlock_acquireexclusive (&lock_rules_config);

	ptr_config = (PITEM_RULE_CONFIG)r_obj_findhashtable (g_rules_config, rule_hash);

	is_known = (ptr_config != NULL);

	if (!ptr_config)
	{
		ptr_config = rulesfile_addruleconfigtable (g_rules_config, rule_hash, rule_name, is_enabled);

		if (ptr_config)
		{
			ptr_config->apps = apps_string;

			apps_string = NULL;
		}
	}

	r_queuedlock_releaseexclusive (&lock_rules_config);

	if (is_known)
		rules_xml_logdropped (db_info, STATUS_OBJECT_NAME_COLLISION, rule_name);

	if (apps_string)
		r_obj_dereference (apps_string);

	r_obj_dereference (rule_name);
}

VOID rules_xml_parse_autorule (
	_Inout_ PDB_INFORMATION db_info
)
{
	static const LPCWSTR attributes[] = {
		L"id", L"name", L"comment", L"path", L"action", L"publisher", L"binding", L"issuer_name", L"issuer", L"issuer_org", L"pca_name", L"pca_key",
		L"signer", L"filename", L"product", L"version_min", L"check", L"hashes", L"reference", L"timestamp", L"is_lockdownallowed", L"is_enabled"
	};

	AUTORULE_PUBLISHER publisher = {0};
	PITEM_AUTORULE ptr_rule;
	PR_STRING name;
	PR_STRING comment;
	PR_STRING path;
	PR_STRING action;
	BOOLEAN is_block;

	name = r_xml_getattribute_string (&db_info->xml_library, L"name");
	comment = r_xml_getattribute_string (&db_info->xml_library, L"comment");
	path = r_xml_getattribute_string (&db_info->xml_library, L"path");
	action = r_xml_getattribute_string (&db_info->xml_library, L"action");

	publisher.subject = r_xml_getattribute_string (&db_info->xml_library, L"publisher");
	publisher.binding = r_xml_getattribute_string (&db_info->xml_library, L"binding");
	publisher.issuer_name = r_xml_getattribute_string (&db_info->xml_library, L"issuer_name");
	publisher.issuer_thumbprint = r_xml_getattribute_string (&db_info->xml_library, L"issuer");
	publisher.issuer_org = r_xml_getattribute_string (&db_info->xml_library, L"issuer_org");
	publisher.pca_key = r_xml_getattribute_string (&db_info->xml_library, L"pca_key");
	publisher.pca_name = r_xml_getattribute_string (&db_info->xml_library, L"pca_name");
	publisher.signer_thumbprint = r_xml_getattribute_string (&db_info->xml_library, L"signer");
	publisher.original_filename = r_xml_getattribute_string (&db_info->xml_library, L"filename");
	publisher.product_name = r_xml_getattribute_string (&db_info->xml_library, L"product");
	publisher.version_min = r_xml_getattribute_string (&db_info->xml_library, L"version_min");
	publisher.check = r_xml_getattribute_string (&db_info->xml_library, L"check");
	publisher.hashes = r_xml_getattribute_string (&db_info->xml_library, L"hashes");
	publisher.reference = r_xml_getattribute_string (&db_info->xml_library, L"reference");

	// anything but an explicit "allow" blocks, the safe direction for a damaged entry
	is_block = !(action && r_str_isequal2 (&action->sr, L"allow", TRUE));

	if (is_block && !(action && r_str_isequal2 (&action->sr, L"block", TRUE)))
		rules_xml_logunknownvalue (db_info, name, L"action");

	ptr_rule = autorule_create (
		name,
		comment,
		path,
		&publisher,
		(ULONG)r_xml_getattribute_long (&db_info->xml_library, L"id"),
		r_xml_getattribute_long64 (&db_info->xml_library, L"timestamp"),
		rules_xml_readenabled (db_info, name, attributes, RTL_NUMBER_OF (attributes), is_block),
		is_block,
		rules_xml_readswitch (db_info, name, L"is_lockdownallowed", FALSE)
	);

	autorule_deletepublisher (&publisher);

	autorule_add (ptr_rule);

	// Keep invalid rules in the file, but report why they cannot apply. Valid rules can also warn.
	switch (ptr_rule->rule_status)
	{
		case AUTORULE_STATUS_PATTERN:
		{
			r_log_v (
				LOG_LEVEL_WARNING,
				NULL,
				L"app_autorule_load",
				STATUS_OBJECT_NAME_INVALID,
				L"rule %" TEXT (PR_ULONG) L" [%s] is not applied, invalid path pattern (%s): %s",
				ptr_rule->rule_id,
				ptr_rule->name->buffer,
				autorule_getpatternstatusname (ptr_rule->pattern_status),
				r_obj_getstringordefault (ptr_rule->path_pattern, L"<none>")
			);

			break;
		}

		case AUTORULE_STATUS_PUBLISHER:
		{
			r_log_v (
				LOG_LEVEL_WARNING,
				NULL,
				L"app_autorule_load",
				STATUS_OBJECT_NAME_INVALID,
				L"rule %" TEXT (PR_ULONG) L" [%s] is not applied, incomplete or invalid publisher condition: %s",
				ptr_rule->rule_id,
				ptr_rule->name->buffer,
				r_obj_getstringordefault (ptr_rule->publisher.subject, L"<no publisher>")
			);

			break;
		}

		case AUTORULE_STATUS_CHECK:
		{
			r_log_v (
				LOG_LEVEL_WARNING,
				NULL,
				L"app_autorule_load",
				STATUS_OBJECT_NAME_INVALID,
				L"rule %" TEXT (PR_ULONG) L" [%s] is not applied, the check \"%s\" is unknown or does not fit its conditions",
				ptr_rule->rule_id,
				ptr_rule->name->buffer,
				r_obj_getstringordefault (ptr_rule->publisher.check, L"")
			);

			break;
		}

		case AUTORULE_STATUS_HASH:
		{
			r_log_v (
				LOG_LEVEL_WARNING,
				NULL,
				L"app_autorule_load",
				STATUS_OBJECT_NAME_INVALID,
				L"rule %" TEXT (PR_ULONG) L" [%s] is not applied, the list of allowed files is missing, empty or damaged (at most %d SHA-256 values): %s",
				ptr_rule->rule_id,
				ptr_rule->name->buffer,
				AUTORULE_HASHES_MAX,
				r_obj_getstringordefault (ptr_rule->publisher.hashes, L"<none>")
			);

			break;
		}

		case AUTORULE_STATUS_NOCONDITION:
		{
			r_log_v (
				LOG_LEVEL_WARNING,
				NULL,
				L"app_autorule_load",
				STATUS_OBJECT_NAME_INVALID,
				L"rule %" TEXT (PR_ULONG) L" [%s] is not applied, it has neither a path pattern nor a publisher condition",
				ptr_rule->rule_id,
				ptr_rule->name->buffer
			);

			break;
		}

		case AUTORULE_STATUS_FILEWILDCARD:
		{
			r_log_v (
				LOG_LEVEL_WARNING,
				NULL,
				L"app_autorule_load",
				STATUS_OBJECT_NAME_INVALID,
				L"rule %" TEXT (PR_ULONG) L" [%s] is not applied, a wildcard in the file name needs a publisher condition: %s",
				ptr_rule->rule_id,
				ptr_rule->name->buffer,
				ptr_rule->path_pattern->buffer
			);

			break;
		}

		case AUTORULE_STATUS_USERWRITABLE:
		{
			r_log_v (
				LOG_LEVEL_WARNING,
				NULL,
				L"app_autorule_load",
				STATUS_OBJECT_NAME_INVALID,
				L"rule %" TEXT (PR_ULONG) L" [%s] is not applied, a folder normal users can write to needs a publisher condition or a file hash (option %s): %s",
				ptr_rule->rule_id,
				ptr_rule->name->buffer,
				CFG_AUTO_RULES_WRITABLE_NEEDS_CHECK,
				ptr_rule->path_pattern->buffer
			);

			break;
		}

		case AUTORULE_STATUS_OK:
		{
			// applied, only warned about while CFG_AUTO_RULES_WRITABLE_NEEDS_CHECK is off
			if (!ptr_rule->is_block && !ptr_rule->is_publisher && !ptr_rule->is_hash && ptr_rule->is_userwritable)
			{
				r_log_v (
					LOG_LEVEL_WARNING,
					NULL,
					L"app_autorule_load",
					0,
					L"rule %" TEXT (PR_ULONG) L" [%s] points to a folder normal users can write to, without a publisher condition: %s",
					ptr_rule->rule_id,
					ptr_rule->name->buffer,
					ptr_rule->path_pattern->buffer
				);
			}

			break;
		}
	}

	r_obj_dereference (ptr_rule);

	if (name)
		r_obj_dereference (name);

	if (comment)
		r_obj_dereference (comment);

	if (path)
		r_obj_dereference (path);

	if (action)
		r_obj_dereference (action);
}

_Success_ (NT_SUCCESS (return))
NTSTATUS rules_xml_decodebody (
	_Inout_ PDB_INFORMATION db_info
)
{
	PR_BYTE new_bytes;
	NTSTATUS status;

	if (db_info->bytes->length < DB_CONTAINER_HEADER_LENGTH || !RtlEqualMemory (db_info->bytes->buffer, db_container_fourcc, sizeof (db_container_fourcc)))
		return STATUS_FILE_CORRUPT_ERROR;

	r_obj_skipbytelength (&db_info->bytes->sr, sizeof (db_container_fourcc));

	r_obj_movereference ((PVOID_PTR)&db_info->hash, r_obj_createbyte_ex (db_info->bytes->buffer, DB_CONTAINER_SHA256_LENGTH));

	r_obj_skipbytelength (&db_info->bytes->sr, DB_CONTAINER_SHA256_LENGTH);

	status = r_sys_decompressbuffer (COMPRESSION_FORMAT_LZNT1, &db_info->bytes->sr, &new_bytes);

	if (!NT_SUCCESS (status))
		return status;

	r_obj_movereference ((PVOID_PTR)&db_info->bytes, new_bytes);

	return rules_xml_ishashvalid (&db_info->bytes->sr, &db_info->hash->sr);
}

_Success_ (NT_SUCCESS (return))
NTSTATUS rules_xml_decodebuffer (
	_Inout_ PDB_INFORMATION db_info,
	_In_ ENUM_TYPE_XML type
)
{
	NTSTATUS status;

	db_info->is_noroot = FALSE;
	db_info->is_altered = FALSE;

	if (r_obj_isbyteempty2 (db_info->bytes))
		return STATUS_NO_DATA_DETECTED;

	if (db_info->bytes->length >= PR_SIZE_BUFFER_OVERFLOW)
		return STATUS_BUFFER_OVERFLOW;

	if (type == XML_TYPE_RULES_INTERNAL)
	{
		status = rules_xml_decodebody (db_info);

		if (!NT_SUCCESS (status))
			return status;
	}

	status = r_xml_parsestring (&db_info->xml_library, db_info->bytes->buffer, (ULONG)db_info->bytes->length);

	if (FAILED (status))
		return status;

	if (!r_xml_findchildbytagname_fromroot (&db_info->xml_library, L"root"))
	{
		db_info->is_noroot = TRUE;

		return STATUS_DATA_ERROR;
	}

	db_info->version = r_xml_getattribute_long (&db_info->xml_library, L"version");
	db_info->type = (ENUM_TYPE_XML)r_xml_getattribute_long (&db_info->xml_library, L"type");

	if (db_info->type != type)
		return STATUS_OBJECT_TYPE_MISMATCH;

	if (db_info->version != XML_VERSION)
		return STATUS_REVISION_MISMATCH;

	// the parse stops quietly at the first error, so a file cut off or damaged after <root> would
	// load in part and count as valid: its next save would drop the rest and overwrite the .lkg
	if (FAILED (r_xml_readtoend (&db_info->xml_library)))
		return STATUS_DATA_ERROR;

	return STATUS_SUCCESS;
}

// r_xml_findchildbytagname only searches the direct children of the reader's
// current position and never rewinds. Re-anchor at <root> before every section
// lookup, so each one finds its tag regardless of the on-disk section order (the
// parse order here differs from the write order in rules_xml_savetofile).
static BOOLEAN rules_xml_findsection (
	_Inout_ PDB_INFORMATION db_info,
	_In_ LPWSTR tag_name
)
{
	if (!r_xml_findchildbytagname_fromroot (&db_info->xml_library, L"root"))
		return FALSE;

	return r_xml_findchildbytagname (&db_info->xml_library, tag_name);
}

static BOOLEAN rules_xml_findusersection (
	_Inout_ PDB_INFORMATION db_info,
	_In_ LPWSTR tag_name
)
{
	static const LPCWSTR items[] = {L"item"};

	PR_STRING name;

	if (!rules_xml_findsection (db_info, tag_name))
		return FALSE;

	name = r_xml_findotherchild (&db_info->xml_library, items, RTL_NUMBER_OF (items));

	if (name)
	{
		rules_xml_logdropped (db_info, STATUS_OBJECT_NAME_NOT_FOUND, name);

		r_obj_dereference (name);
	}

	return rules_xml_findsection (db_info, tag_name);
}

static VOID rules_xml_logsecondsection (
	_Inout_ PDB_INFORMATION db_info,
	_In_ LPWSTR tag_name
)
{
	if (r_xml_findchildbytagname (&db_info->xml_library, tag_name))
	{
		db_info->is_altered = TRUE;

		r_log (LOG_LEVEL_WARNING, NULL, TEXT (__FUNCTION__), STATUS_OBJECT_NAME_COLLISION, tag_name);
	}
}

static ULONG_PTR rules_xml_findinvalidchar (
	_In_ PR_STRINGREF text,
	_In_ ULONG_PTR start
)
{
	ULONG_PTR length;
	WCHAR chr;

	length = r_str_getlength2 (text);

	for (ULONG_PTR i = start; i < length; i++)
	{
		chr = text->buffer[i];

		if (IS_HIGH_SURROGATE (chr) && i + 1 < length && IS_LOW_SURROGATE (text->buffer[i + 1]))
		{
			i += 1;
			continue;
		}

		if ((chr < L' ' && chr != L'\t' && chr != L'\r' && chr != L'\n') || IS_HIGH_SURROGATE (chr) || IS_LOW_SURROGATE (chr) || chr >= 0xFFFE)
			return i;
	}

	return SIZE_MAX;
}

// one character that XML does not allow would fail the whole save
static VOID rules_xml_setattributestring (
	_Inout_ PDB_INFORMATION db_info,
	_In_ LPCWSTR name,
	_In_opt_ PR_STRING value
)
{
	PR_STRING string;
	ULONG_PTR pos;

	if (r_obj_isstringempty (value))
		return;

	pos = rules_xml_findinvalidchar (&value->sr, 0);

	if (pos == SIZE_MAX)
	{
		r_xml_setattribute (&db_info->xml_library, name, value->buffer);

		return;
	}

	string = r_obj_createstring2 (&value->sr);

	for (; pos != SIZE_MAX; pos = rules_xml_findinvalidchar (&string->sr, pos + 1))
		string->buffer[pos] = 0xFFFD;

	r_log (LOG_LEVEL_WARNING, NULL, TEXT (__FUNCTION__), STATUS_UNMAPPABLE_CHARACTER, string->buffer);

	r_xml_setattribute (&db_info->xml_library, name, string->buffer);

	r_obj_dereference (string);
}

_Success_ (NT_SUCCESS (return))
NTSTATUS rules_xml_parse (
	_Inout_ PDB_INFORMATION db_info,
	_In_ ENUM_TYPE_XML type
)
{
	static const LPCWSTR sections[] = {L"apps", L"autorules", L"rules_config", L"rules_custom"};

	PR_STRING name;

	if (!r_xml_findchildbytagname_fromroot (&db_info->xml_library, L"root"))
		return STATUS_DATA_ERROR;

	switch (type)
	{
		case XML_TYPE_RULES:
		{
			name = r_xml_findotherchild (&db_info->xml_library, sections, RTL_NUMBER_OF (sections));

			if (name)
			{
				rules_xml_logdropped (db_info, STATUS_OBJECT_NAME_NOT_FOUND, name);

				r_obj_dereference (name);
			}

			if (rules_xml_findusersection (db_info, L"apps"))
			{
				while (r_xml_enumchilditemsbytagname (&db_info->xml_library, L"item"))
				{
					rules_xml_parse_app (db_info);
				}

				rules_xml_logsecondsection (db_info, L"apps");
			}

			if (rules_xml_findusersection (db_info, L"autorules"))
			{
				while (r_xml_enumchilditemsbytagname (&db_info->xml_library, L"item"))
				{
					rules_xml_parse_autorule (db_info);
				}

				rules_xml_logsecondsection (db_info, L"autorules");
			}

			if (rules_xml_findusersection (db_info, L"rules_config"))
			{
				while (r_xml_enumchilditemsbytagname (&db_info->xml_library, L"item"))
				{
					rules_xml_parse_ruleconfig (db_info);
				}

				rules_xml_logsecondsection (db_info, L"rules_config");
			}

			if (rules_xml_findusersection (db_info, L"rules_custom"))
			{
				while (r_xml_enumchilditemsbytagname (&db_info->xml_library, L"item"))
				{
					rules_xml_parse_rule (db_info, DATA_RULE_USER);
				}

				rules_xml_logsecondsection (db_info, L"rules_custom");
			}

			break;
		}

		case XML_TYPE_RULES_INTERNAL:
		{
			if (rules_xml_findsection (db_info, L"rules_system"))
			{
				while (r_xml_enumchilditemsbytagname (&db_info->xml_library, L"item"))
				{
					rules_xml_parse_rule (db_info, DATA_RULE_SYSTEM);
				}
			}

			if (rules_xml_findsection (db_info, L"rules_custom"))
			{
				while (r_xml_enumchilditemsbytagname (&db_info->xml_library, L"item"))
				{
					rules_xml_parse_rule (db_info, DATA_RULE_SYSTEM_USER);
				}
			}

			break;
		}
	}

	return STATUS_SUCCESS;
}

static ULONG rules_xml_countsection (
	_Inout_ PDB_INFORMATION db_info,
	_In_ LPWSTR tag_name
)
{
	ULONG count = 0;

	if (!rules_xml_findsection (db_info, tag_name))
		return 0;

	while (r_xml_enumchilditemsbytagname (&db_info->xml_library, L"item"))
		count += 1;

	return count;
}

_Success_ (NT_SUCCESS (return))
NTSTATUS rules_xml_countitems (
	_In_ PR_STRING path,
	_Out_ PULONG out_apps_count,
	_Out_ PULONG out_rules_count
)
{
	DB_INFORMATION db_info;
	NTSTATUS status;

	*out_apps_count = 0;
	*out_rules_count = 0;

	status = rules_xml_initialize (&db_info, TRUE);

	if (FAILED (status))
		return status;

	status = rules_xml_openfromfile (&db_info, path, XML_TYPE_RULES);

	if (NT_SUCCESS (status))
	{
		*out_apps_count = rules_xml_countsection (&db_info, L"apps");
		*out_rules_count = rules_xml_countsection (&db_info, L"rules_custom") + rules_xml_countsection (&db_info, L"autorules");
	}

	rules_xml_destroy (&db_info);

	return status;
}

_Success_ (NT_SUCCESS (return))
NTSTATUS rules_xml_savetofile (
	_Inout_ PDB_INFORMATION db_info,
	_In_ PR_STRING path,
	_In_ ENUM_TYPE_XML type,
	_In_ LONG64 timestamp,
	_In_opt_ const BY_HANDLE_FILE_INFORMATION* approved
)
{
	NTSTATUS status;

	status = r_xml_createstream (&db_info->xml_library, NULL, 0x400);

	if (FAILED (status))
		return status;

	r_xml_writestartdocument (&db_info->xml_library);
	r_xml_writestartelement (&db_info->xml_library, L"root");

	r_xml_setattribute_long (&db_info->xml_library, L"version", XML_VERSION);
	r_xml_setattribute_long (&db_info->xml_library, L"type", type);
	r_xml_setattribute_long64 (&db_info->xml_library, L"timestamp", timestamp);

	rules_xml_save_app (db_info);
	rules_xml_save_rule (db_info);
	rules_xml_save_ruleconfig (db_info);
	rules_xml_save_autorules (db_info);

	r_xml_writewhitespace (&db_info->xml_library, L"\r\n");
	r_xml_writeendelement (&db_info->xml_library);
	r_xml_writewhitespace (&db_info->xml_library, L"\r\n");

	status = r_xml_writeenddocument (&db_info->xml_library);

	if (FAILED (status))
		return status;

	return rules_xml_save_streamtofile (db_info, path, approved);
}

static NTSTATUS rules_xml_setreadonly (
	_In_ PR_STRING path,
	_In_ const BY_HANDLE_FILE_INFORMATION* approved,
	_In_ BOOLEAN restore,
	_Out_opt_ PBOOLEAN removed
)
{
	BY_HANDLE_FILE_INFORMATION info;
	HANDLE file;
	NTSTATUS status;

	if (removed)
		*removed = FALSE;

	status = r_fs_openfile (&path->sr, FILE_READ_ATTRIBUTES | FILE_WRITE_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, FILE_OPEN_REPARSE_POINT, FALSE, &file);

	if (!NT_SUCCESS (status))
		return status;

	if (!GetFileInformationByHandle (file, &info))
	{
		status = r_sys_doserrortontstatus (GetLastError ());
	}
	else if (info.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)
	{
		status = STATUS_REPARSE_POINT_ENCOUNTERED;
	}
	else if (info.dwVolumeSerialNumber != approved->dwVolumeSerialNumber ||
		info.nFileIndexLow != approved->nFileIndexLow || info.nFileIndexHigh != approved->nFileIndexHigh)
	{
		status = STATUS_FILE_RENAMED;
	}
	else if (restore)
	{
		status = r_fs_setattributes (file, NULL, info.dwFileAttributes | FILE_ATTRIBUTE_READONLY);
	}
	else if (info.dwFileAttributes & FILE_ATTRIBUTE_READONLY)
	{
		status = r_fs_setattributes (file, NULL, info.dwFileAttributes & ~FILE_ATTRIBUTE_READONLY);

		if (removed)
			*removed = NT_SUCCESS (status);
	}

	NtClose (file);

	return status;
}

_Success_ (NT_SUCCESS (return))
NTSTATUS rules_xml_save_streamtofile (
	_Inout_ PDB_INFORMATION db_info,
	_In_ PR_STRING path,
	_In_opt_ const BY_HANDLE_FILE_INFORMATION* approved
)
{
	PR_STRING temp_path;
	PR_BYTE new_bytes;
	BOOLEAN removed_readonly = FALSE;
	HANDLE hfile;
	NTSTATUS status;

	// serialize before touching the target file, so a failure cannot leave an
	// empty rules.xml behind
	status = r_xml_readstream (&db_info->xml_library, &new_bytes);

	if (FAILED (status))
		return status;

	if (new_bytes->length > ULONG_MAX)
	{
		r_obj_dereference (new_bytes);

		return STATUS_BUFFER_OVERFLOW;
	}

	// write into a sibling temporary file and replace the target only after the
	// content has been written and flushed completely
	for (ULONG attempt = 0; ; attempt++)
	{
		temp_path = r_format_string (L"%s.%lu.tmp", path->buffer, attempt);
		status = r_fs_createfile (&temp_path->sr, FILE_CREATE, GENERIC_WRITE, FILE_SHARE_READ, FILE_ATTRIBUTE_NORMAL, 0, FALSE, NULL, &hfile);

		if (status != STATUS_OBJECT_NAME_COLLISION || attempt == 999)
			break;

		r_obj_dereference (temp_path);
	}

	if (NT_SUCCESS (status))
	{
		status = r_fs_writefile (hfile, new_bytes->buffer, (ULONG)new_bytes->length);

		if (NT_SUCCESS (status))
			status = r_fs_flushfile (hfile);

		NtClose (hfile);

		if (NT_SUCCESS (status) && approved)
			status = rules_xml_setreadonly (path, approved, FALSE, &removed_readonly);

		if (NT_SUCCESS (status))
		{
			status = r_fs_movefile (&temp_path->sr, &path->sr, FALSE);

			if (!NT_SUCCESS (status) && approved && removed_readonly)
			{
				NTSTATUS restore_status = rules_xml_setreadonly (path, approved, TRUE, NULL);

				if (!NT_SUCCESS (restore_status))
					r_log (LOG_LEVEL_ERROR, NULL, L"rules_xml_setreadonly", restore_status, path->buffer);
			}
		}

		if (!NT_SUCCESS (status))
			r_fs_deletefile (&temp_path->sr, NULL);
	}

	r_obj_dereference (temp_path);
	r_obj_dereference (new_bytes);

	return status;
}

FORCEINLINE VOID rules_xml_writeelementstart (
	_Inout_ PDB_INFORMATION db_info,
	_In_ LPCWSTR name
)
{
	r_xml_writewhitespace (&db_info->xml_library, L"\r\n\t");
	r_xml_writestartelement (&db_info->xml_library, name);
}

FORCEINLINE VOID rules_xml_writeelementend (
	_Inout_ PDB_INFORMATION db_info
)
{
	r_xml_writewhitespace (&db_info->xml_library, L"\r\n\t");
	r_xml_writeendelement (&db_info->xml_library);
}

VOID rules_xml_save_app (
	_Inout_ PDB_INFORMATION db_info
)
{
	PITEM_APP ptr_app = NULL;
	PR_HASHTABLE apps_with_rules;
	PR_STRING expanded_path;
	ULONG_PTR enum_key = 0;
	BOOLEAN is_hashesenabled;
	BOOLEAN enabled;
	LONG64 deadline;
	BOOLEAN is_saveappswithenvironment;

	is_saveappswithenvironment = r_config_getboolean (CFG_SAVE_APPS_WITH_ENVIRONMENT, TRUE, NULL);
	is_hashesenabled = r_config_getboolean (CFG_HASHES_ENABLED, FALSE, NULL);
	apps_with_rules = rulesfile_createappswithrules ();

	rules_xml_writeelementstart (db_info, L"apps");

	r_queuedlock_acquireshared (&lock_apps);

	while (r_obj_enumhashtablepointer (g_apps_table, (PVOID_PTR)&ptr_app, NULL, &enum_key))
	{
		if (r_obj_isstringempty (ptr_app->original_path))
			continue;

		if (rules_xml_findinvalidchar (&ptr_app->original_path->sr, 0) != SIZE_MAX)
		{
			r_log (LOG_LEVEL_WARNING, NULL, TEXT (__FUNCTION__), STATUS_UNMAPPABLE_CHARACTER, ptr_app->original_path->buffer);

			continue;
		}

		apptimer_snapshot (ptr_app, &enabled, &deadline, NULL);

		// do not save unused uwp apps and services. Unused regular apps are removed once at
		// startup by rulesfile_removeunusedapps (IsAutoRemoveUnusedApps).
		if (!(enabled || ptr_app->is_silent || ptr_app->is_logexcluded || ptr_app->is_lockdownallowed || ptr_app->is_networkhidden || ptr_app->is_notifyonconnect || ptr_app->is_undeletable || r_obj_findhashtable (apps_with_rules, ptr_app->app_hash)) && (ptr_app->type == DATA_APP_SERVICE || ptr_app->type == DATA_APP_UWP))
		{
			continue;
		}

		r_xml_writewhitespace (&db_info->xml_library, L"\r\n\t\t");
		r_xml_writestartelement (&db_info->xml_library, L"item");

		if (is_saveappswithenvironment)
		{
			expanded_path = r_str_environmentunexpandstring (&ptr_app->original_path->sr);

			r_xml_setattribute (&db_info->xml_library, L"path", expanded_path->buffer);

			r_obj_dereference (expanded_path);
		}
		else
		{
			r_xml_setattribute (&db_info->xml_library, L"path", ptr_app->original_path->buffer);
		}

		if (is_hashesenabled)
			rules_xml_setattributestring (db_info, L"hash", ptr_app->hash);

		rules_xml_setattributestring (db_info, L"comment", ptr_app->comment);

		if (ptr_app->timestamp)
			r_xml_setattribute_long64 (&db_info->xml_library, L"timestamp", ptr_app->timestamp);

		if (ptr_app->last_connect)
			r_xml_setattribute_long64 (&db_info->xml_library, L"last_connect", ptr_app->last_connect);

		if (deadline)
			r_xml_setattribute_long64 (&db_info->xml_library, L"timer", deadline);

		// an entry changed by hand after its rule is saved as decided by hand (apps_with_rules:
		// lock_rules may not be taken under lock_apps)
		// autorule_override keeps the rule's id, the source text still names the rule
		if (autorule_isoverridden (ptr_app, apps_with_rules))
		{
			r_xml_setattribute_long (&db_info->xml_library, L"autorule_override", (LONG)ptr_app->autorule_id);
		}
		else if (ptr_app->autorule_id)
		{
			r_xml_setattribute_long (&db_info->xml_library, L"autorule", (LONG)ptr_app->autorule_id);
			r_xml_setattribute_long64 (&db_info->xml_library, L"autorule_time", ptr_app->autorule_time);
		}

		// flags are only written when set, a missing attribute reads as FALSE
		if (ptr_app->is_undeletable)
			r_xml_setattribute_boolean (&db_info->xml_library, L"is_undeletable", !!ptr_app->is_undeletable);

		if (ptr_app->is_silent)
			r_xml_setattribute_boolean (&db_info->xml_library, L"is_silent", !!ptr_app->is_silent);

		if (ptr_app->is_logexcluded)
			r_xml_setattribute_boolean (&db_info->xml_library, L"is_logexcluded", !!ptr_app->is_logexcluded);

		if (ptr_app->is_lockdownallowed)
			r_xml_setattribute_boolean (&db_info->xml_library, L"is_lockdownallowed", !!ptr_app->is_lockdownallowed);

		if (ptr_app->is_networkhidden)
			r_xml_setattribute_boolean (&db_info->xml_library, L"is_networkhidden", !!ptr_app->is_networkhidden);

		if (ptr_app->is_notifyonconnect)
			r_xml_setattribute_boolean (&db_info->xml_library, L"is_notifyonconnect", !!ptr_app->is_notifyonconnect);

		if (enabled)
			r_xml_setattribute_boolean (&db_info->xml_library, L"is_enabled", !!enabled);

		r_xml_writeendelement (&db_info->xml_library);
	}

	r_queuedlock_releaseshared (&lock_apps);
	r_obj_dereference (apps_with_rules);

	rules_xml_writeelementend (db_info);
}

VOID rules_xml_save_rule (
	_Inout_ PDB_INFORMATION db_info
)
{
	PITEM_RULE ptr_rule;
	PR_STRING apps_string;

	rules_xml_writeelementstart (db_info, L"rules_custom");

	r_queuedlock_acquireshared (&lock_rules);

	for (ULONG_PTR i = 0; i < r_obj_getlistsize (g_rules_list); i++)
	{
		ptr_rule = (PITEM_RULE)r_obj_getlistitem (g_rules_list, i);

		if (!ptr_rule || ptr_rule->is_readonly)
			continue;

		r_xml_writewhitespace (&db_info->xml_library, L"\r\n\t\t");
		r_xml_writestartelement (&db_info->xml_library, L"item");

		rules_xml_setattributestring (db_info, L"name", ptr_rule->name);
		rules_xml_setattributestring (db_info, L"rule", ptr_rule->rule_remote);
		rules_xml_setattributestring (db_info, L"rule_local", ptr_rule->rule_local);
		rules_xml_setattributestring (db_info, L"comment", ptr_rule->comment);

		if (ptr_rule->direction != FWP_DIRECTION_OUTBOUND)
			r_xml_setattribute_long (&db_info->xml_library, L"dir", ptr_rule->direction);

		if (ptr_rule->protocol != 0)
			r_xml_setattribute_long (&db_info->xml_library, L"protocol", ptr_rule->protocol);

		if (ptr_rule->af != AF_UNSPEC)
			r_xml_setattribute_long (&db_info->xml_library, L"version", ptr_rule->af);

		if (rulesfile_hasstoredapps (ptr_rule))
		{
			apps_string = rulesfile_rulesexpandapps (ptr_rule, DIVIDER_APP);

			if (apps_string)
			{
				// never leave an app out here: a rule without apps applies to all of them
				rules_xml_setattributestring (db_info, L"apps", apps_string);

				r_obj_dereference (apps_string);
			}
		}

		if (ptr_rule->action == FWP_ACTION_BLOCK)
			r_xml_setattribute_boolean (&db_info->xml_library, L"is_block", TRUE);

		r_xml_setattribute_boolean (&db_info->xml_library, L"is_enabled", !!ptr_rule->is_enabled);

		r_xml_writeendelement (&db_info->xml_library);
	}

	r_queuedlock_releaseshared (&lock_rules);

	rules_xml_writeelementend (db_info);
}

VOID rules_xml_save_ruleconfig (
	_Inout_ PDB_INFORMATION db_info
)
{
	PITEM_RULE_CONFIG ptr_config = NULL;
	PDB_RULECONFIG_ENTRY entry;
	PITEM_RULE ptr_rule;
	PR_ARRAY entries;
	DB_RULECONFIG_ENTRY new_entry;
	ULONG_PTR enum_key = 0;
	BOOLEAN is_enabled_default;

	rules_xml_writeelementstart (db_info, L"rules_config");

	entries = r_obj_createarray (sizeof (DB_RULECONFIG_ENTRY), 0x10, NULL);

	// snapshot the configuration under its own lock first. The loop below takes
	// lock_rules (via rulesfile_getrulebyhash), and nesting it inside lock_rules_config
	// would invert the lock order and keep raw hashtable pointers across the lookup.
	r_queuedlock_acquireshared (&lock_rules_config);

	while (r_obj_enumhashtable (g_rules_config, (PVOID_PTR)&ptr_config, NULL, &enum_key))
	{
		if (r_obj_isstringempty (ptr_config->name))
			continue;

		new_entry.name = r_obj_reference (ptr_config->name);
		new_entry.apps = r_obj_isstringempty (ptr_config->apps) ? NULL : r_obj_reference (ptr_config->apps);
		new_entry.is_enabled = ptr_config->is_enabled;

		r_obj_addarrayitem (entries, &new_entry, NULL);
	}

	r_queuedlock_releaseshared (&lock_rules_config);

	for (ULONG_PTR i = 0; i < r_obj_getarraysize (entries); i++)
	{
		entry = (PDB_RULECONFIG_ENTRY)r_obj_getarrayitem (entries, i);

		if (!entry)
			continue;

		ptr_rule = rulesfile_getrulebyhash (rules_xml_getrulenamehash (entry->name));

		if (ptr_rule)
		{
			is_enabled_default = !!ptr_rule->is_enabled_default;

			// a loaded rule holds the current assignment, it replaces the stored one. A system
			// rule keeps the stored string: the user cannot change its apps (the editor and the
			// menus only assign apps to user and blocklist rules), the loader still adds the
			// ones a hand-edited or imported rules.xml lists, and its own apps come from the
			// internal rules and do not belong here.
			if (entry->apps && ptr_rule->type != DATA_RULE_SYSTEM)
				r_obj_clearreference ((PVOID_PTR)&entry->apps);

			// a blocklist source's rule keeps its optional app restriction here too, since
			// it is rebuilt on every load and never written to rules_custom
			if ((ptr_rule->type == DATA_RULE_USER || ptr_rule->type == DATA_RULE_BLOCKLIST) && rulesfile_hasstoredapps (ptr_rule))
				entry->apps = rulesfile_rulesexpandapps (ptr_rule, DIVIDER_APP);

			r_obj_dereference (ptr_rule);

			// skip untouched configuration. Only a matching rule knows the default
			// state; without one (e.g. the internal rules file failed its hash check,
			// a blocklist source is not loaded) the entry is written with its stored
			// apps, so no user override gets lost.
			if (entry->is_enabled == is_enabled_default && !entry->apps)
			{
				r_obj_dereference (entry->name);

				continue;
			}
		}

		r_xml_writewhitespace (&db_info->xml_library, L"\r\n\t\t");
		r_xml_writestartelement (&db_info->xml_library, L"item");

		rules_xml_setattributestring (db_info, L"name", entry->name);

		if (entry->apps)
		{
			rules_xml_setattributestring (db_info, L"apps", entry->apps);

			r_obj_dereference (entry->apps);
		}

		r_xml_setattribute_boolean (&db_info->xml_library, L"is_enabled", entry->is_enabled);

		r_xml_writeendelement (&db_info->xml_library);

		r_obj_dereference (entry->name);
	}

	r_obj_dereference (entries);

	rules_xml_writeelementend (db_info);
}

VOID rules_xml_save_autorules (
	_Inout_ PDB_INFORMATION db_info
)
{
	PITEM_AUTORULE ptr_rule;
	PR_LIST rules;

	rules_xml_writeelementstart (db_info, L"autorules");

	rules = autorule_getsnapshot ();

	for (ULONG_PTR i = 0; i < r_obj_getlistsize (rules); i++)
	{
		ptr_rule = (PITEM_AUTORULE)r_obj_getlistitem (rules, i);

		if (!ptr_rule)
			continue;

		r_xml_writewhitespace (&db_info->xml_library, L"\r\n\t\t");
		r_xml_writestartelement (&db_info->xml_library, L"item");

		r_xml_setattribute_long (&db_info->xml_library, L"id", (LONG)ptr_rule->rule_id);
		rules_xml_setattributestring (db_info, L"name", ptr_rule->name);
		r_xml_setattribute (&db_info->xml_library, L"action", ptr_rule->is_block ? L"block" : L"allow");

		// the pattern exactly as it was entered (environment variables stay), also when invalid
		rules_xml_setattributestring (db_info, L"path", ptr_rule->path_pattern);

		// the publisher condition as it was loaded or saved by the editor, also when invalid
		rules_xml_setattributestring (db_info, L"publisher", ptr_rule->publisher.subject);
		rules_xml_setattributestring (db_info, L"binding", ptr_rule->publisher.binding);
		rules_xml_setattributestring (db_info, L"issuer_name", ptr_rule->publisher.issuer_name);
		rules_xml_setattributestring (db_info, L"issuer", ptr_rule->publisher.issuer_thumbprint);
		rules_xml_setattributestring (db_info, L"issuer_org", ptr_rule->publisher.issuer_org);
		rules_xml_setattributestring (db_info, L"pca_name", ptr_rule->publisher.pca_name);
		rules_xml_setattributestring (db_info, L"pca_key", ptr_rule->publisher.pca_key);
		rules_xml_setattributestring (db_info, L"signer", ptr_rule->publisher.signer_thumbprint);
		rules_xml_setattributestring (db_info, L"filename", ptr_rule->publisher.original_filename);
		rules_xml_setattributestring (db_info, L"product", ptr_rule->publisher.product_name);
		rules_xml_setattributestring (db_info, L"version_min", ptr_rule->publisher.version_min);

		rules_xml_setattributestring (db_info, L"reference", ptr_rule->publisher.reference);

		// the allowed files of a hash rule as loaded or saved by the editor, also when damaged
		rules_xml_setattributestring (db_info, L"hashes", ptr_rule->publisher.hashes);

		if (!r_obj_isstringempty (ptr_rule->publisher.check))
		{
			rules_xml_setattributestring (db_info, L"check", ptr_rule->publisher.check);
		}
		else
		{
			r_xml_setattribute (&db_info->xml_library, L"check", ptr_rule->is_publisher ? L"signature" : (ptr_rule->is_hash ? L"hash" : L"path"));
		}

		rules_xml_setattributestring (db_info, L"comment", ptr_rule->comment);

		r_xml_setattribute_long64 (&db_info->xml_library, L"timestamp", ptr_rule->timestamp);

		if (ptr_rule->is_lockdownallowed)
			r_xml_setattribute_boolean (&db_info->xml_library, L"is_lockdownallowed", TRUE);

		r_xml_setattribute_boolean (&db_info->xml_library, L"is_enabled", !!ptr_rule->is_enabled);

		r_xml_writeendelement (&db_info->xml_library);
	}

	r_obj_dereference (rules);

	rules_xml_writeelementend (db_info);
}

_Ret_maybenull_
LPCWSTR rules_xml_getconnectionstatename (
	_In_ ULONG state
)
{
	switch (state)
	{
		case MIB_TCP_STATE_CLOSED:
			return L"Closed";

		case MIB_TCP_STATE_LISTEN:
			return L"Listen";

		case MIB_TCP_STATE_SYN_SENT:
			return L"SYN sent";

		case MIB_TCP_STATE_SYN_RCVD:
			return L"SYN received";

		case MIB_TCP_STATE_ESTAB:
			return L"Established";

		case MIB_TCP_STATE_FIN_WAIT1:
			return L"FIN wait 1";

		case MIB_TCP_STATE_FIN_WAIT2:
			return L"FIN wait 2";

		case MIB_TCP_STATE_CLOSE_WAIT:
			return L"Close wait";

		case MIB_TCP_STATE_CLOSING:
			return L"Closing";

		case MIB_TCP_STATE_LAST_ACK:
			return L"Last ACK";

		case MIB_TCP_STATE_TIME_WAIT:
			return L"Time wait";

		case MIB_TCP_STATE_DELETE_TCB:
			return L"Delete TCB";

		default:
			return NULL;
	}
}

_Ret_maybenull_
PR_STRING rules_xml_getdirectionname (
	_In_ FWP_DIRECTION direction,
	_In_ BOOLEAN is_loopback,
	_In_ BOOLEAN is_localized
)
{
	LPCWSTR text = NULL;

	switch (direction)
	{
		case FWP_DIRECTION_OUTBOUND:
		{
			text = is_localized ? r_locale_getstring (IDS_DIRECTION_1) : SZ_DIRECTION_OUT;
			break;
		}

		case FWP_DIRECTION_INBOUND:
		{
			text = is_localized ? r_locale_getstring (IDS_DIRECTION_2) : SZ_DIRECTION_IN;
			break;
		}

		case FWP_DIRECTION_MAX:
		{
			text = is_localized ? r_locale_getstring (IDS_DIRECTION_3) : SZ_DIRECTION_ANY;
			break;
		}

		default:
		{
			return NULL;
		}
	}

	if (!text)
		return NULL;

	if (is_loopback)
		return r_obj_concatstrings (2, text, L" (" SZ_DIRECTION_LOOPBACK L")");

	return r_obj_createstring (text);
}

LPCWSTR rules_xml_getprotoname (
	_In_ ULONG proto,
	_In_ ADDRESS_FAMILY af,
	_In_opt_ LPCWSTR default_value
)
{
	switch (proto)
	{
		// 0 means "any" protocol here, so it falls through to default_value
		case IPPROTO_HOPOPTS:
			break;

		case IPPROTO_ICMP:
			return L"icmp";

		case IPPROTO_IGMP:
			return L"igmp";

		case IPPROTO_GGP:
			return L"ggp";

		case IPPROTO_IPV4:
			return L"ipv4";

		case IPPROTO_ST:
			return L"st";

		case IPPROTO_TCP:
			return ((af == AF_INET6) ? L"tcp6" : L"tcp");

		case IPPROTO_CBT:
			return L"cbt";

		case IPPROTO_EGP:
			return L"egp";

		case IPPROTO_IGP:
			return L"igp";

		case IPPROTO_PUP:
			return L"pup";

		case IPPROTO_UDP:
			return ((af == AF_INET6) ? L"udp6" : L"udp");

		case IPPROTO_IDP:
			return L"xns-idp";

		case IPPROTO_RDP:
			return L"rdp";

		case IPPROTO_DCCP:
			return L"dccp";

		case IPPROTO_IPV6:
			return L"ipv6";

		case IPPROTO_ROUTING:
			return L"ipv6-route";

		case IPPROTO_FRAGMENT:
			return L"ipv6-frag";

		case IPPROTO_RSVP:
			return L"rsvp";

		case IPPROTO_GRE:
			return L"gre";

		case IPPROTO_ESP:
			return L"esp";

		case IPPROTO_AH:
			return L"ah";

		case IPPROTO_ICMPV6:
			return L"ipv6-icmp";

		case IPPROTO_NONE:
			return L"ipv6-nonxt";

		case IPPROTO_DSTOPTS:
			return L"ipv6-opts";

		case IPPROTO_ND:
			return L"nd";

		case IPPROTO_ICLFXBM:
			return L"wideband-monitoring";

		case IPPROTO_OSPF:
			return L"ospf";

		case IPPROTO_PIM:
			return L"pim";

		case IPPROTO_IPCOMP:
			return L"ipcomp";

		case IPPROTO_VRRP:
			return L"vrrp";

		case IPPROTO_PGM:
			return L"pgm";

		case IPPROTO_L2TP:
			return L"l2tp";

		case IPPROTO_SCTP:
			return L"sctp";

		case IPPROTO_MOBILITY:
			return L"mobility";

		case IPPROTO_UDPLITE:
			return L"udplite";

		case IPPROTO_MPLS_IN_IP:
			return L"mpls-in-ip";

		case IPPROTO_HIP:
			return L"hip";

		case IPPROTO_SHIM6:
			return L"shim6";

		case IPPROTO_RAW:
			return L"raw";
	}

	return default_value;
}
