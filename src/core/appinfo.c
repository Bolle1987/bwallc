// Copyright (c) 2027 Bolle - https://github.com/Bolle1987
// simplewall: Copyright (c) 2016-2026 Henry++

#include "lib/routine.h"
#include "core/appinfo.h"
#include "res/resource.h"
#include "core/config_keys.h"
#include "core/model.h"
#include "core/rulesfile.h"
#include "core/state.h"
#include "ui/icons.h"

_Ret_maybenull_
PITEM_APP_INFO appinfo_getbyhash (
	_In_ ULONG app_hash
)
{
	PITEM_APP_INFO ptr_app_info;

	r_queuedlock_acquireshared (&lock_cache_information);
	ptr_app_info = (PITEM_APP_INFO)r_obj_findhashtablepointer (g_cache_information, app_hash);
	r_queuedlock_releaseshared (&lock_cache_information);

	return ptr_app_info;
}

LONG appinfo_geticonid (
	_In_ ULONG app_hash,
	_In_opt_ INT listview_id
)
{
	PITEM_APP_INFO ptr_app_info;
	LONG icon_id = 0;

	ptr_app_info = appinfo_getbyhash (app_hash);

	if (ptr_app_info)
	{
		icon_id = ptr_app_info->icon_id;

		r_obj_dereference (ptr_app_info);
	}

	if (!icon_id)
		icon_id = icons_getdefaultapp_id ((listview_id == IDC_APPS_UWP) ? DATA_APP_UWP : DATA_APP_REGULAR);

	return icon_id;
}

_Ret_maybenull_
PR_STRING appinfo_getsignaturestring (
	_In_ ULONG app_hash
)
{
	PITEM_APP_INFO ptr_app_info;
	PR_STRING string;

	ptr_app_info = appinfo_getbyhash (app_hash);

	if (!ptr_app_info)
		return NULL;

	// signature_info is replaced by the g_file_queue and the notification queue while this
	// runs, so read and reference it under lock_appinfo
	r_queuedlock_acquireshared (&lock_appinfo);

	string = !r_obj_isstringempty (ptr_app_info->signature_info) ? r_obj_reference (ptr_app_info->signature_info) : NULL;

	r_queuedlock_releaseshared (&lock_appinfo);

	r_obj_dereference (ptr_app_info);

	return string;
}

BOOLEAN appinfo_isappsigned (
	_In_ ULONG app_hash
)
{
	PR_STRING string;
	BOOLEAN is_signed = FALSE;

	string = appinfo_getsignaturestring (app_hash);

	if (string)
	{
		is_signed = !r_obj_isstringempty2 (string);

		r_obj_dereference (string);
	}

	return is_signed;
}

BOOLEAN appinfo_isvalidbinary (
	_In_opt_ PR_STRING path
)
{
	if (!path)
		return FALSE;

	if (!appinfo_isvalidpath (path))
		return FALSE;

	return r_str_isendsswith2 (&path->sr, L".exe", TRUE);
}

BOOLEAN appinfo_isvalidpath (
	_In_opt_ PR_STRING path
)
{
	RTL_PATH_TYPE path_type;

	if (r_obj_isstringempty (path))
		return FALSE;

	// keep the length guard before r_path_getnametype. Like RtlDetermineDosPathNameType_U,
	// which it mirrors, it reads fixed offsets up to buffer[3] without a bounds check.
	if (path->length <= (4 * sizeof (WCHAR)))
		return FALSE;

	path_type = r_path_getnametype (&path->sr);

	if (path_type == RtlPathTypeDriveAbsolute)
		return TRUE;

	if (path_type == RtlPathTypeUncAbsolute)
		return TRUE;

	// "\\?\C:\..." and "\\?\UNC\server\share\..." are classified as local device paths, as is
	// the "\\.\..." device namespace (PhysicalDriveN, pipe, Volume{GUID}). buffer[2] accepts
	// only the "\\?\" form.
	if (path_type == RtlPathTypeLocalDevice && path->buffer[2] == L'?')
		return TRUE;

	return FALSE;
}

BOOLEAN appinfo_isnetworkpath (
	_In_opt_ PR_STRING path
)
{
	R_STRINGREF device;
	PR_STRING string;
	BOOLEAN is_network;

	if (r_obj_isstringempty (path))
		return FALSE;

	string = r_obj_createstring2 (&path->sr);

	r_str_replacechar (&string->sr, L'/', L'\\');

	if (r_str_isstartswith2 (&string->sr, L"\\\\?\\", FALSE) || r_str_isstartswith2 (&string->sr, L"\\\\.\\", FALSE) || r_str_isstartswith2 (&string->sr, L"\\??\\", FALSE))
	{
		r_obj_initializestringref (&device, string->buffer + 4);

		// "UNC", "GLOBALROOT" and "Global" all lead to shares, and ".." can turn a drive into one of them
		if (wcsstr (device.buffer, L"\\.."))
			is_network = TRUE;
		else if (iswascii (device.buffer[0]) && iswalpha (device.buffer[0]) && device.buffer[1] == L':')
			is_network = r_path_isnetwork (&device);
		else
			is_network = !r_str_isstartswith2 (&device, L"Volume{", TRUE);
	}
	else
	{
		is_network = r_str_isstartswith2 (&string->sr, L"\\\\", FALSE) || r_path_isnetwork (&string->sr);
	}

	r_obj_dereference (string);

	return is_network;
}

BOOLEAN appinfo_isautoopenallowed (
	_In_opt_ PR_STRING path,
	_In_ ULONG app_hash
)
{
	PITEM_APP ptr_app;
	BOOLEAN is_allowed;

	if (!appinfo_isnetworkpath (path))
		return TRUE;

	ptr_app = rulesfile_getappitem (app_hash);

	if (!ptr_app)
		return FALSE;

	// the decision on another path under the same hash does not count for this one
	is_allowed = appinfo_isapppath (ptr_app, &path->sr) && rulesfile_isappused (ptr_app);

	r_obj_dereference (ptr_app);

	return is_allowed;
}

BOOLEAN appinfo_isapppath (
	_In_ PITEM_APP ptr_app,
	_In_ PR_STRINGREF path
)
{
	if (!path->length)
		return FALSE;

	if (!r_obj_isstringempty (ptr_app->original_path) && r_str_isequal (&ptr_app->original_path->sr, path, TRUE))
		return TRUE;

	return !r_obj_isstringempty (ptr_app->real_path) && r_str_isequal (&ptr_app->real_path->sr, path, TRUE);
}

_Ret_maybenull_
PR_STRING appinfo_getdisplayname (
	_In_ PITEM_APP ptr_app
)
{
	if (ptr_app->app_hash == config.ntoskrnl_hash)
	{
		if (!r_obj_isstringempty (ptr_app->original_path))
			return r_obj_reference (ptr_app->original_path);
	}

	switch (ptr_app->type)
	{
		case DATA_APP_SERVICE:
		{
			if (!r_obj_isstringempty (ptr_app->original_path))
				return r_obj_reference (ptr_app->original_path);

			break;
		}

		case DATA_APP_UWP:
		{
			if (!r_obj_isstringempty (ptr_app->display_name))
				return r_obj_reference (ptr_app->display_name);

			if (!r_obj_isstringempty (ptr_app->real_path))
				return r_obj_reference (ptr_app->real_path);

			if (!r_obj_isstringempty (ptr_app->original_path))
				return r_obj_reference (ptr_app->original_path);

			break;
		}

		default:
		{
			break;
		}
	}

	if (!r_obj_isstringempty (ptr_app->short_name))
		return r_obj_reference (ptr_app->short_name);

	if (!r_obj_isstringempty (ptr_app->real_path))
		return r_obj_reference (ptr_app->real_path);

	return NULL;
}

_Ret_maybenull_
PR_STRING appinfo_getpath (
	_In_ PITEM_APP ptr_app
)
{
	PR_STRING path = NULL, string;

	if (ptr_app->type == DATA_APP_SERVICE || ptr_app->type == DATA_APP_UWP)
	{
		// display_name (a readable service or package name instead of a raw SID) is assigned
		// last, so it wins over real_path whenever it is set
		if (ptr_app->real_path)
			r_obj_movereference ((PVOID_PTR)&path, r_obj_reference (ptr_app->real_path));

		if (ptr_app->display_name)
			r_obj_movereference ((PVOID_PTR)&path, r_obj_reference (ptr_app->display_name));
	}
	else
	{
		if (ptr_app->original_path)
			r_obj_movereference ((PVOID_PTR)&path, r_obj_reference (ptr_app->original_path));

		if (ptr_app->real_path)
			r_obj_movereference ((PVOID_PTR)&path, r_obj_reference (ptr_app->real_path));
	}

	if (path)
	{
		string = r_str_environmentunexpandstring (&path->sr);

		r_obj_movereference ((PVOID_PTR)&path, r_path_compact (&string->sr, 0x40));

		r_obj_dereference (string);
	}

	return path;
}

VOID appinfo_getfileicon (
	_Inout_ PITEM_APP_INFO ptr_app_info
)
{
	LONG icon_id = 0;

	if (r_config_getboolean (CFG_ICONS_HIDDEN, FALSE, NULL) || !appinfo_isvalidbinary (ptr_app_info->path))
	{
		icons_loadfromfile (NULL, ptr_app_info->type, &icon_id, NULL, TRUE);
	}
	else
	{
		icons_loadfromfile (ptr_app_info->path, ptr_app_info->type, &icon_id, NULL, TRUE);
	}

	ptr_app_info->icon_id = icon_id;
}
