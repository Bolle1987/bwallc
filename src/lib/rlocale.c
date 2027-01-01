// rlocale.c
// project sdk library
//
// Copyright (c) 2012-2025 Henry++

#include "rapp.h"

_Ret_maybenull_
PR_STRING r_locale_getinfo (
	_In_ LCID locale,
	_In_ LCTYPE locale_type
)
{
	PR_STRING string;
	ULONG return_length;

	return_length = GetLocaleInfoW (locale, locale_type, NULL, 0);

	if (!return_length)
		return NULL;

	string = r_obj_createstring_ex (NULL, return_length * sizeof (WCHAR) - sizeof (UNICODE_NULL));

	return_length = GetLocaleInfoW (locale, locale_type, string->buffer, return_length);

	if (return_length)
		return string;

	r_obj_dereference (string);

	return NULL;
}

NTSTATUS r_locale_getlcid (
	_In_ BOOLEAN is_userprofile,
	_Out_ PLCID out_buffer
)
{
	LCID locale_id = is_userprofile ? LOCALE_USER_DEFAULT : LOCALE_SYSTEM_DEFAULT;
	NTSTATUS status;

	status = NtQueryDefaultLocale (is_userprofile, &locale_id);

	if (NT_SUCCESS (status))
	{
		*out_buffer = locale_id;
	}
	else
	{
		*out_buffer = is_userprofile ? LOCALE_USER_DEFAULT : LOCALE_SYSTEM_DEFAULT;
	}

	return status;
}

static VOID r_locale_unescape (
	_Inout_ PR_STRING string
)
{
	ULONG_PTR length;

	length = string->length / sizeof (WCHAR);

	for (ULONG_PTR i = 0; i + 1 < length; i++)
	{
		if (string->buffer[i] == L'\\' && string->buffer[i + 1] == L'n')
		{
			string->buffer[i] = L'\r';
			string->buffer[i + 1] = L'\n';

			i += 1;
		}
	}
}

VOID r_locale_initialize ()
{
	PR_HASHTABLE locale_table;
	PR_STRING language_path;
	PR_STRING language_name;
	PR_STRING new_name;
	PR_STRING value;
	PR_LIST locale_names;
	ULONG_PTR enum_key = 0;

	language_name = r_config_getstring (CFG_LANGUAGE, NULL, NULL);

	if (language_name)
	{
		if (r_str_isstartswith (&language_name->sr, &app_global.locale.resource_name->sr, TRUE))
		{
			new_name = app_global.locale.resource_name;
		}
		else
		{
			new_name = language_name;
		}
	}
	else
	{
		new_name = app_global.locale.default_name;
	}

	language_path = r_app_getlocalepath ();

	locale_names = r_obj_createlist (4, &r_obj_dereference);

	r_parseini (language_path, &locale_table, locale_names);

	while (r_obj_enumhashtablepointer (locale_table, (PVOID_PTR)&value, NULL, &enum_key))
	{
		if (value)
			r_locale_unescape (value);
	}

	// r_parseini lists every section: "[Meta]" holds the LngVersion and is no language, and the section
	// named like the built-in language only overrides its strings, since the built-in entry stands for it
	for (ULONG_PTR i = r_obj_getlistsize (locale_names); i > 0; i--)
	{
		PR_STRING section_name = r_obj_getlistitem (locale_names, i - 1);

		if (!section_name)
			continue;

		if (r_str_isequal2 (&section_name->sr, L"Meta", TRUE) ||
			(app_global.locale.resource_name && r_str_isequal (&section_name->sr, &app_global.locale.resource_name->sr, TRUE)))
		{
			r_obj_removelistitem (locale_names, i - 1);
		}
	}

	// the name belongs to the same state as the table below, so it is swapped under the same
	// lock; readers must never see a name from one locale and a table from another
	r_queuedlock_acquireexclusive (&app_global.locale.lock);

	r_obj_swapreference (&app_global.locale.current_name, new_name);

	r_obj_movereference (&app_global.locale.available_list, locale_names);
	r_obj_movereference (&app_global.locale.table, locale_table);

	r_queuedlock_releaseexclusive (&app_global.locale.lock);

	if (language_name)
		r_obj_dereference (language_name);
}

VOID r_locale_apply (
	_In_ PVOID hwnd,
	_In_ INT ctrl_id,
	_In_opt_ UINT menu_id
)
{
	PR_STRING locale_name;
	PR_STRING current_name;
	ULONG_PTR locale_index;
	INT item_id;
	BOOLEAN is_menu;

	is_menu = (menu_id != 0);

	if (is_menu)
	{
		locale_index = (menu_id == ctrl_id) ? SIZE_MAX : (UINT_PTR)ctrl_id - (UINT_PTR)menu_id - 2;
	}
	else
	{
		item_id = r_combobox_getcurrentitem (hwnd, ctrl_id);

		if (item_id == CB_ERR)
			return;

		locale_index = r_combobox_getitemlparam (hwnd, ctrl_id, item_id);
	}

	// the list lookup and the name swap belong under the locale lock; the configuration
	// write below must stay outside it (it takes the configuration lock of its own)
	r_queuedlock_acquireexclusive (&app_global.locale.lock);

	if (locale_index == SIZE_MAX)
	{
		r_obj_swapreference (&app_global.locale.current_name, app_global.locale.resource_name);
	}
	else
	{
		locale_name = r_obj_getlistitem (app_global.locale.available_list, locale_index);

		r_obj_swapreference (&app_global.locale.current_name, locale_name);
	}

	current_name = r_obj_referencesafe (app_global.locale.current_name);

	r_queuedlock_releaseexclusive (&app_global.locale.lock);

	r_config_setstring (CFG_LANGUAGE, r_obj_getstring (current_name), NULL);

	if (current_name)
		r_obj_dereference (current_name);

	if (app_global.info.locale_callback)
		app_global.info.locale_callback ();
}

// always returns a new reference, which the caller dereferences
static PR_STRING r_locale_getdisplayname (
	_In_ PR_STRING locale_name
)
{
	PR_STRING hash_string;
	PR_STRING value_string;
	PR_STRING result;
	ULONG hash_code;

	if (!app_global.locale.table || !locale_name)
		return r_obj_referencesafe (locale_name);

	hash_string = r_format_string (L"%s\\%s", locale_name->buffer, L"LOCALE_NATIVE_NAME");

	hash_code = r_str_gethash2 (&hash_string->sr, TRUE);

	value_string = r_obj_findhashtablepointer (app_global.locale.table, hash_code); // referenced

	r_obj_dereference (hash_string);

	if (!value_string)
		return r_obj_reference (locale_name);

	if (r_str_isequal (&value_string->sr, &locale_name->sr, TRUE))
	{
		result = r_obj_reference (locale_name);
	}
	else
	{
		result = r_format_string (L"%s (%s)", locale_name->buffer, value_string->buffer);
	}

	r_obj_dereference (value_string);

	return result;
}

VOID r_locale_enum (
	_In_ PVOID hwnd,
	_In_ INT ctrl_id,
	_In_opt_ UINT menu_id
)
{
	PR_STRING locale_name;
	PR_STRING display_name;
	HMENU hsubmenu = NULL;
	ULONG_PTR locale_count;
	UINT index;
	UINT menu_index;
	BOOLEAN is_current;
	BOOLEAN is_menu;

	is_menu = (menu_id != 0);

	if (is_menu)
	{
		hsubmenu = GetSubMenu (hwnd, ctrl_id);

		r_menu_clearitems (hsubmenu);

		r_menu_additem (hsubmenu, menu_id, r_obj_getstringorempty (app_global.locale.resource_name));

		r_menu_checkitem (hsubmenu, menu_id, menu_id, MF_BYCOMMAND, menu_id);

		r_menu_enableitem (hwnd, ctrl_id, FALSE, FALSE);
	}
	else
	{
		r_combobox_clear (hwnd, ctrl_id);

		r_combobox_insertitem (hwnd, ctrl_id, 0, r_obj_getstringorempty (app_global.locale.resource_name), (LPARAM)SIZE_MAX);

		r_combobox_setcurrentitem (hwnd, ctrl_id, 0);

		r_ctrl_enable (hwnd, ctrl_id, FALSE);
	}

	locale_count = r_locale_getcount ();

	if (!locale_count)
		return;

	if (is_menu)
	{
		r_menu_enableitem (hwnd, ctrl_id, FALSE, TRUE);

		r_menu_additem (hsubmenu, 0, NULL);
	}
	else
	{
		r_ctrl_enable (hwnd, ctrl_id, TRUE);
	}

	index = 1;

	r_queuedlock_acquireshared (&app_global.locale.lock);

	for (ULONG_PTR i = 0; i < locale_count; i++)
	{
		locale_name = r_obj_getlistitem (app_global.locale.available_list, i);

		if (!locale_name)
			continue;

		is_current = (!r_obj_isstringempty (app_global.locale.current_name) && (r_str_isequal (&app_global.locale.current_name->sr, &locale_name->sr, TRUE)));

		display_name = r_locale_getdisplayname (locale_name);

		if (is_menu)
		{
			menu_index = menu_id + (INT)(INT_PTR)i + 2;

			r_menu_additem (hsubmenu, menu_index, display_name->buffer);

			if (is_current)
				r_menu_checkitem (hsubmenu, menu_id, menu_id + (INT)(INT_PTR)locale_count + 1, MF_BYCOMMAND, menu_index);
		}
		else
		{
			r_combobox_insertitem (hwnd, ctrl_id, index, display_name->buffer, i);

			if (is_current)
				r_combobox_setcurrentitem (hwnd, ctrl_id, index);
		}

		r_obj_dereference (display_name);

		index += 1;
	}

	r_queuedlock_releaseshared (&app_global.locale.lock);
}

ULONG_PTR r_locale_getcount ()
{
	ULONG_PTR count = 0;

	if (!app_global.locale.available_list)
		r_locale_initialize ();

	if (app_global.locale.available_list)
	{
		r_queuedlock_acquireshared (&app_global.locale.lock);
		count = r_obj_getlistsize (app_global.locale.available_list);
		r_queuedlock_releaseshared (&app_global.locale.lock);
	}

	return count;
}

VOID r_locale_setfallbackmap (
	_In_ CONST R_LOCALE_FALLBACK_ENTRY *map,
	_In_ ULONG count
)
{
	app_global.locale.fallback_map = map;
	app_global.locale.fallback_map_count = count;
}

// the returned pointer is static program data and stays valid for the process lifetime
_Ret_maybenull_
LPCWSTR r_locale_resolvefallback (
	_In_ LPWSTR name
)
{
	R_STRINGREF name_sr;

	if (!app_global.locale.fallback_map || !app_global.locale.fallback_map_count)
		return NULL;

	r_obj_initializestringref (&name_sr, name);

	for (ULONG i = 0; i < app_global.locale.fallback_map_count; i++)
	{
		if (r_str_isequal2 (&name_sr, (LPWSTR)app_global.locale.fallback_map[i].name, TRUE))
			return app_global.locale.fallback_map[i].value;
	}

	return NULL;
}

_Ret_maybenull_
PR_STRING r_locale_getstring_ex (
	_In_ LPWSTR uid
)
{
	static R_INITONCE init_once = PR_INITONCE_INIT;

	PR_STRING hash_string = NULL;
	PR_STRING value_string;
	LPCWSTR fallback_value;
	ULONG hash_code;
	BOOLEAN is_resource = FALSE;

	// a failure before app_frame_initialize_components (e.g. COM) has no locale to load yet, only
	// the built-in English text
	if (!app_global.locale.resource_name)
	{
		fallback_value = r_locale_resolvefallback (uid);

		if (!fallback_value)
			return NULL;

		value_string = r_obj_createstring (fallback_value);

		r_locale_unescape (value_string);

		return value_string;
	}

	if (r_initonce_begin (&init_once))
	{
		if (r_obj_isempty (app_global.locale.table))
			r_locale_initialize ();

		r_initonce_end (&init_once);
	}

	if (!app_global.locale.table)
		return NULL;

	value_string = NULL;
	hash_code = 0;

	// current_name is swapped under the same lock as the table, so both are read inside it
	r_queuedlock_acquireshared (&app_global.locale.lock);

	if (app_global.locale.current_name)
	{
		hash_string = r_format_string (L"%s\\%s", app_global.locale.current_name->buffer, uid);

		hash_code = r_str_gethash2 (&hash_string->sr, TRUE);

		value_string = r_obj_findhashtablepointer (app_global.locale.table, hash_code);
	}

	if (!value_string && app_global.locale.resource_name)
	{
		if (hash_string)
			r_obj_dereference (hash_string);

		hash_string = r_format_string (L"%s\\%s", app_global.locale.resource_name->buffer, uid);

		hash_code = r_str_gethash2 (&hash_string->sr, TRUE);

		value_string = r_obj_findhashtablepointer (app_global.locale.table, hash_code);

		is_resource = TRUE;
	}

	r_queuedlock_releaseshared (&app_global.locale.lock);

	if (!value_string && is_resource)
	{
		fallback_value = r_locale_resolvefallback (uid);

		if (fallback_value)
		{
			value_string = r_obj_createstring (fallback_value);

			r_locale_unescape (value_string);

			r_queuedlock_acquireexclusive (&app_global.locale.lock);

			// another thread may have added the very same entry meanwhile
			if (!r_obj_findhashtable (app_global.locale.table, hash_code))
				r_obj_addhashtablepointer (app_global.locale.table, hash_code, r_obj_reference (value_string));

			r_queuedlock_releaseexclusive (&app_global.locale.lock);
		}
	}

	if (hash_string)
		r_obj_dereference (hash_string);

	return value_string;
}

LPWSTR r_locale_getstring (
	_In_ LPWSTR uid
)
{
	// Keeps the latest returned string alive per id, even if the locale table is replaced.
	// A later lookup of this id can replace that reference; callers do not own the raw buffer.
	static R_QUEUED_LOCK keepalive_lock = PR_QUEUED_LOCK_INIT;
	static PR_HASHTABLE keepalive_table = NULL;

	PR_OBJECT_POINTER object_ptr;
	PR_STRING string;
	LPWSTR result;
	ULONG_PTR hash_code;

	string = r_locale_getstring_ex (uid);

	if (!string)
		return NULL;

	result = string->buffer;

	// key by the id's own content (not its pointer), so the same IDS_* name
	// keeps one keepalive entry regardless of which translation unit's copy
	// of the string literal a particular caller happens to hold
	hash_code = r_str_gethash (uid, TRUE);

	r_queuedlock_acquireexclusive (&keepalive_lock);

	if (!keepalive_table)
		keepalive_table = r_obj_createhashtablepointer (16);

	object_ptr = r_obj_findhashtable (keepalive_table, hash_code);

	if (!object_ptr)
		object_ptr = r_obj_addhashtablepointer (keepalive_table, hash_code, NULL);

	if (object_ptr && object_ptr->object_body != string)
	{
		r_obj_movereference (&object_ptr->object_body, string);
	}
	else
	{
		r_obj_dereference (string);
	}

	r_queuedlock_releaseexclusive (&keepalive_lock);

	return result;
}

LPCWSTR r_locale_getformat (
	_In_ LPWSTR uid,
	_In_ LPCWSTR reference
)
{
	LPCWSTR format;

	format = r_locale_getstring (uid);

	if (r_str_isformatlike (format, reference))
		return format;

	format = r_locale_resolvefallback (uid);

	if (r_str_isformatlike (format, reference))
		return format;

	return reference;
}

BOOLEAN r_locale_iscurrent (
	_In_ LPCWSTR name
)
{
	BOOLEAN is_current = FALSE;

	r_queuedlock_acquireshared (&app_global.locale.lock);

	if (app_global.locale.current_name)
		is_current = r_str_isequal2 (&app_global.locale.current_name->sr, (LPWSTR)name, TRUE);

	r_queuedlock_releaseshared (&app_global.locale.lock);

	return is_current;
}
