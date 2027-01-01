// Copyright (c) 2027 Bolle - https://github.com/Bolle1987
// simplewall: Copyright (c) 2016-2026 Henry++

#include "lib/routine.h"
#include "ui/icons.h"
#include "core/appinfo.h"
#include "core/config_keys.h"
#include "core/model.h"
#include "core/rulesfile.h"
#include "core/state.h"

PICON_INFORMATION icons_getdefault ()
{
	static R_INITONCE init_once = PR_INITONCE_INIT;
	static ICON_INFORMATION icon_info = {0};

	PR_STRING path;

	if (r_initonce_begin (&init_once))
	{
		icons_loadfromfile (config.svchost_path, DATA_UNKNOWN, &icon_info.app_icon_id, &icon_info.app_hicon, FALSE);

		if (!icon_info.app_hicon)
			r_log (LOG_LEVEL_WARNING, NULL, L"icons_loadfromfile", 0, L"default app icon");

		path = r_obj_concatstrings (
			2,
			r_sys_getsystemdirectory ()->buffer,
			L"\\shell32.dll"
		);

		icons_loadfromfile (path, DATA_UNKNOWN, &icon_info.service_icon_id, &icon_info.service_hicon, FALSE);

		if (!icon_info.service_hicon)
			r_log (LOG_LEVEL_WARNING, NULL, L"icons_loadfromfile", 0, path->buffer);

		r_obj_dereference (path);

		path = r_obj_concatstrings (
			2,
			r_sys_getsystemdirectory ()->buffer,
			L"\\wsreset.exe"
		);

		icons_loadfromfile (path, DATA_UNKNOWN, &icon_info.uwp_icon_id, &icon_info.uwp_hicon, FALSE);

		if (!icon_info.uwp_hicon)
			r_log (LOG_LEVEL_WARNING, NULL, L"icons_loadfromfile", 0, path->buffer);

		r_obj_dereference (path);

		r_initonce_end (&init_once);
	}

	return &icon_info;
}

_Ret_maybenull_
HICON icons_getdefaultapp_hicon ()
{
	PICON_INFORMATION icon_info;

	icon_info = icons_getdefault ();

	return icon_info->app_hicon ? CopyIcon (icon_info->app_hicon) : NULL;
}

_Ret_maybenull_
HICON icons_getdefaulttype_hicon (
	_In_ ENUM_TYPE_DATA type,
	_In_ PICON_INFORMATION icon_info
)
{
	if (type == DATA_APP_SERVICE)
	{
		if (icon_info->service_hicon)
			return CopyIcon (icon_info->service_hicon);
	}
	else if (type == DATA_APP_UWP)
	{
		if (icon_info->uwp_hicon)
			return CopyIcon (icon_info->uwp_hicon);
	}

	return icon_info->app_hicon ? CopyIcon (icon_info->app_hicon) : NULL;
}

LONG icons_getdefaultapp_id (
	_In_ ENUM_TYPE_DATA type
)
{
	PICON_INFORMATION icon_info;

	icon_info = icons_getdefault ();

	if (type == DATA_APP_SERVICE)
	{
		return icon_info->service_icon_id;
	}
	else if (type == DATA_APP_UWP)
	{
		return icon_info->uwp_icon_id;
	}

	return icon_info->app_icon_id;
}

_Ret_maybenull_
HICON icons_getsafeapp_hicon (
	_In_ ULONG app_hash
)
{
	PICON_INFORMATION icon_info;
	PITEM_APP ptr_app;
	HICON hicon;
	LONG icon_id;

	icon_info = icons_getdefault ();
	ptr_app = rulesfile_getappitem (app_hash);

	if (!ptr_app)
		return icon_info->app_hicon ? CopyIcon (icon_info->app_hicon) : NULL;

	if (r_obj_isstringempty (ptr_app->real_path))
	{
		r_obj_dereference (ptr_app);

		return NULL;
	}

	if (r_config_getboolean (CFG_ICONS_HIDDEN, FALSE, NULL) || !appinfo_isvalidbinary (ptr_app->real_path))
	{
		hicon = icons_getdefaulttype_hicon (ptr_app->type, icon_info);

		r_obj_dereference (ptr_app);

		return hicon;
	}

	icons_loadfromfile (ptr_app->real_path, ptr_app->type, &icon_id, &hicon, TRUE);

	if (!icon_id || ((ptr_app->type == DATA_APP_SERVICE || ptr_app->type == DATA_APP_UWP) && icon_id == icon_info->app_icon_id))
	{
		if (hicon)
			DestroyIcon (hicon);

		hicon = icons_getdefaulttype_hicon (ptr_app->type, icon_info);
	}

	r_obj_dereference (ptr_app);

	return hicon;
}

VOID icons_loaddefaults (
	_In_ ENUM_TYPE_DATA type,
	_Inout_opt_ HICON_PTR out_hicon,
	_Inout_opt_ PLONG out_icon_id
)
{
	PICON_INFORMATION icon_info;

	icon_info = icons_getdefault ();

	if (out_hicon)
	{
		if (*out_hicon == NULL)
			*out_hicon = icons_getdefaulttype_hicon (type, icon_info);
	}

	if (out_icon_id)
	{
		if (*out_icon_id == 0 || (*out_icon_id == icon_info->app_icon_id && (type == DATA_APP_SERVICE || type == DATA_APP_UWP)))
		{
			if (type == DATA_APP_SERVICE)
			{
				*out_icon_id = icon_info->service_icon_id;
			}
			else if (type == DATA_APP_UWP)
			{
				*out_icon_id = icon_info->uwp_icon_id;
			}
			else
			{
				*out_icon_id = icon_info->app_icon_id;
			}
		}
	}
}

VOID icons_loadfromfile (
	_In_opt_ PR_STRING path,
	_In_ ENUM_TYPE_DATA type,
	_Out_opt_ PLONG out_icon_id,
	_Out_opt_ HICON_PTR out_hicon,
	_In_ BOOLEAN is_loaddefaults
)
{
	if (!out_icon_id && !out_hicon)
		return;

	if (out_icon_id)
		*out_icon_id = 0;

	if (out_hicon)
		*out_hicon = NULL;

	if (!r_obj_isstringempty (path))
		r_path_geticon (&path->sr, out_icon_id, out_hicon);

	if (is_loaddefaults)
		icons_loaddefaults (type, out_hicon, out_icon_id);
}
