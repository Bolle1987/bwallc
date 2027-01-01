// Copyright (c) 2027 Bolle - https://github.com/Bolle1987
// simplewall: Copyright (c) 2016-2026 Henry++

#include "lib/routine.h"
#include "ui/imagelists.h"
#include "res/resource.h"
#include "core/config_keys.h"
#include "core/model.h"
#include "core/state.h"
#include "ui/lockdown.h"
#include "ui/toolbar.h"
#include "ui/userrules.h"

static HIMAGELIST s_imagelists_userrules[3] = {0};

// [0] off, [1] on, as white silhouettes
static HBITMAP s_imagelists_shieldlight[2] = {0};

// Premultiplied, as menus draw their images.
static ULONG imagelists_getsilhouettepixel (
	_In_ ULONG pixel
)
{
	ULONG red = (pixel >> 16) & 0xFF;
	ULONG green = (pixel >> 8) & 0xFF;
	ULONG blue = pixel & 0xFF;
	ULONG high;
	ULONG low;
	ULONG saturation;
	ULONG weight;
	ULONG alpha;

	high = max (red, max (green, blue));
	low = min (red, min (green, blue));

	saturation = high ? (high - low) * 255 / high : 255;
	weight = max (saturation, 255 - high);
	weight = (weight > 48) ? min ((weight - 48) * 255 / 112, 255) : 0;

	alpha = (pixel >> 24) * weight / 255;

	return (alpha << 24) | (alpha << 16) | (alpha << 8) | alpha;
}

_Ret_maybenull_
static HBITMAP imagelists_createsilhouette (
	_In_opt_ HBITMAP hsource
)
{
	DIBSECTION dib = {0};
	HBITMAP hbitmap;
	PULONG source_bits;
	PULONG bits = NULL;
	LONG height;
	LONG width;

	if (!hsource || GetObjectW (hsource, sizeof (dib), &dib) != sizeof (dib) || !dib.dsBm.bmBits || dib.dsBm.bmBitsPixel != 32)
		return NULL;

	width = dib.dsBm.bmWidth;
	height = abs (dib.dsBm.bmHeight);

	// the same top-down layout as the images of r_res_loadimage
	hbitmap = r_dc_createbitmap (NULL, width, height, (PVOID_PTR)&bits);

	if (!hbitmap || !bits)
	{
		SAFE_DELETE_OBJECT (hbitmap);

		return NULL;
	}

	source_bits = (PULONG)dib.dsBm.bmBits;

	for (SIZE_T i = 0; i < (SIZE_T)width * (SIZE_T)height; i++)
		bits[i] = imagelists_getsilhouettepixel (source_bits[i]);

	return hbitmap;
}

_Ret_maybenull_
static HBITMAP imagelists_createpair (
	_In_ LONG size,
	_In_ ULONG first_id,
	_In_ ULONG second_id
)
{
	BITMAPINFO bmi = {0};
	ULONG ids[] = {first_id, second_id};
	HBITMAP hbitmap;
	HBITMAP hsource;
	PULONG source_bits;
	PULONG bits = NULL;
	HDC hdc;
	LONG width;
	LONG gap;

	gap = size / 4;
	width = 2 * size + gap;

	bmi.bmiHeader.biSize = sizeof (BITMAPINFOHEADER);
	bmi.bmiHeader.biWidth = width;
	bmi.bmiHeader.biHeight = -size; // top-down
	bmi.bmiHeader.biPlanes = 1;
	bmi.bmiHeader.biBitCount = 32;
	bmi.bmiHeader.biCompression = BI_RGB;

	hbitmap = CreateDIBSection (NULL, &bmi, DIB_RGB_COLORS, (PVOID*)&bits, NULL, 0);

	if (!hbitmap || !bits)
		return NULL;

	RtlZeroMemory (bits, (SIZE_T)width * (SIZE_T)size * sizeof (ULONG));

	source_bits = (PULONG)r_mem_allocate ((SIZE_T)size * (SIZE_T)size * sizeof (ULONG));

	hdc = GetDC (NULL);

	bmi.bmiHeader.biWidth = size;

	for (ULONG_PTR i = 0; i < RTL_NUMBER_OF (ids); i++)
	{
		hsource = NULL;

		if (!NT_SUCCESS (r_res_loadimage (r_sys_getimagebase (), L"PNG", MAKEINTRESOURCE (ids[i]), &GUID_ContainerFormatPng, size, size, &hsource)) || !hsource)
			continue;

		if (hdc && GetDIBits (hdc, hsource, 0, (UINT)size, source_bits, &bmi, DIB_RGB_COLORS) == size)
		{
			for (LONG y = 0; y < size; y++)
				RtlCopyMemory (bits + (SIZE_T)y * width + i * (SIZE_T)(size + gap), source_bits + (SIZE_T)y * size, (SIZE_T)size * sizeof (ULONG));
		}

		DeleteObject (hsource);
	}

	if (hdc)
		ReleaseDC (NULL, hdc);

	r_mem_free (source_bits);

	return hbitmap;
}

static VOID imagelists_inituserrules (
	_In_ ULONG index,
	_In_ LONG size
)
{
	ULONG pairs[][2] = {
		{IDP_ALLOW, IDP_USERRULES_ADDRESS},
		{IDP_BLOCK, IDP_USERRULES_ADDRESS},
		{IDP_ALLOW, IDP_USERRULES_PATH},
		{IDP_BLOCK, IDP_USERRULES_PATH},
	};
	HBITMAP hbitmap;
	LONG width;

	C_ASSERT (RTL_NUMBER_OF (pairs) == USERRULES_IMAGE_COUNT);

	width = 2 * size + size / 4;

	// a new size drops the images; the handle stays, the lists keep using it
	if (s_imagelists_userrules[index])
	{
		ImageList_SetIconSize (s_imagelists_userrules[index], width, size);
	}
	else
	{
		r_imagelist_create (width, size, ILC_COLOR32 | ILC_HIGHQUALITYSCALE, USERRULES_IMAGE_COUNT, USERRULES_IMAGE_COUNT, &s_imagelists_userrules[index]);
	}

	if (!s_imagelists_userrules[index])
		return;

	for (ULONG_PTR i = 0; i < RTL_NUMBER_OF (pairs); i++)
	{
		hbitmap = imagelists_createpair (size, pairs[i][0], pairs[i][1]);

		// a missing image would shift the following USERRULES_IMAGE_* by one
		if (!hbitmap || FAILED (r_imagelist_add (s_imagelists_userrules[index], hbitmap, NULL, NULL)))
			r_log_v (LOG_LEVEL_ERROR, NULL, L"imagelists_createpair", STATUS_UNSUCCESSFUL, L"userrules #%" TEXT (PR_ULONG_PTR), i);

		if (hbitmap)
			DeleteObject (hbitmap); // the imagelist keeps its own copy
	}
}

_Ret_maybenull_
HIMAGELIST imagelists_getuserrules (
	_In_ LONG icon_size
)
{
	if (icon_size == ICON_SIZE_MEDIUM)
		return s_imagelists_userrules[1];

	return (icon_size == SHIL_SMALL || icon_size == SHIL_SYSSMALL) ? s_imagelists_userrules[0] : s_imagelists_userrules[2];
}

_Ret_maybenull_
HBITMAP imagelists_getshieldlight (
	_In_ BOOLEAN is_enabled
)
{
	return s_imagelists_shieldlight[is_enabled ? 1 : 0];
}

VOID imagelists_destroyuserrules ()
{
	for (ULONG_PTR i = 0; i < RTL_NUMBER_OF (s_imagelists_userrules); i++)
	{
		if (s_imagelists_userrules[i])
		{
			r_imagelist_destroy (s_imagelists_userrules[i]);

			s_imagelists_userrules[i] = NULL;
		}
	}
}

VOID imagelists_init (
	_In_opt_ HWND hwnd,
	_In_ LONG dpi_value
)
{
	ULONG toolbar_ids[] = {IDP_SHIELD_ENABLE, IDP_SHIELD_DISABLE, IDP_OPTIONS, IDP_NOTIFICATIONS, IDP_NOTIFICATIONS_OFF, IDP_NOTIFICATIONS_MUTE, IDP_NOTIFICATIONS_FULLSCREEN, IDP_NOTIFICATIONS_FULLSCREEN_MUTE, IDP_FILELOG_ON, IDP_FILELOG_OFF, IDP_DONATE, IDP_LOCKDOWN_NORMAL, IDP_LOCKDOWN_RESTRICTED, IDP_LOCKDOWN_INBOUND, IDP_LOCKDOWN_OUTBOUND, IDP_LOCKDOWN_ALL};
	ULONG rules_ids[] = {IDP_ALLOW, IDP_BLOCK};
	ULONG tray_ids[] = {IDP_TAB_APPS, IDP_NOTIFICATIONS, IDP_NOTIFICATIONS_OFF, IDP_WARNING, IDP_TAB_SERVICES, IDP_CROSS, IDP_LOGOPEN, IDP_LOGOPEN_OFF, IDP_LOGCLEAR, IDP_LOGCLEAR_OFF, IDP_FILELOG_ON, IDP_FILELOG_OFF};
	HBITMAP hbitmap;
	LONG size_large, size_medium, size_small, size_toolbar;
	NTSTATUS status;

	C_ASSERT (RTL_NUMBER_OF (toolbar_ids) == TOOLBAR_IMAGE_COUNT);
	C_ASSERT (RTL_NUMBER_OF (tray_ids) == TRAY_IMAGE_COUNT);
	C_ASSERT (TOOLBAR_IMAGE_LOCKDOWN_ALL - TOOLBAR_IMAGE_LOCKDOWN_NORMAL == LOCKDOWN_BLOCK_ALL - LOCKDOWN_NORMAL);

	SAFE_DELETE_OBJECT (config.hbmp_enable);
	SAFE_DELETE_OBJECT (config.hbmp_disable);
	SAFE_DELETE_OBJECT (config.hbmp_allow);
	SAFE_DELETE_OBJECT (config.hbmp_block);
	SAFE_DELETE_OBJECT (config.hbmp_resetall);

	for (ULONG_PTR i = 0; i < RTL_NUMBER_OF (config.hbmp_tray); i++)
		SAFE_DELETE_OBJECT (config.hbmp_tray[i]);

	size_small = r_dc_getsystemmetrics (SM_CXSMICON, dpi_value);
	size_large = r_dc_getsystemmetrics (SM_CXICON, dpi_value);
	size_medium = r_dc_getdpi (ICON_SIZE_MEDIUM_PX, dpi_value);

	size_toolbar = r_calc_clamp (r_dc_getdpi (PR_SIZE_ITEMHEIGHT, dpi_value), size_small, size_large);

	r_res_loadimage (r_sys_getimagebase (), L"PNG", MAKEINTRESOURCE (IDP_SHIELD_ENABLE), &GUID_ContainerFormatPng, size_small, size_small, &config.hbmp_enable);
	r_res_loadimage (r_sys_getimagebase (), L"PNG", MAKEINTRESOURCE (IDP_SHIELD_DISABLE), &GUID_ContainerFormatPng, size_small, size_small, &config.hbmp_disable);

	SAFE_DELETE_OBJECT (s_imagelists_shieldlight[0]);
	SAFE_DELETE_OBJECT (s_imagelists_shieldlight[1]);

	s_imagelists_shieldlight[0] = imagelists_createsilhouette (config.hbmp_disable);
	s_imagelists_shieldlight[1] = imagelists_createsilhouette (config.hbmp_enable);

	r_res_loadimage (r_sys_getimagebase (), L"PNG", MAKEINTRESOURCE (IDP_ALLOW), &GUID_ContainerFormatPng, size_small, size_small, &config.hbmp_allow);
	r_res_loadimage (r_sys_getimagebase (), L"PNG", MAKEINTRESOURCE (IDP_BLOCK), &GUID_ContainerFormatPng, size_small, size_small, &config.hbmp_block);

	r_res_loadimage (r_sys_getimagebase (), L"PNG", MAKEINTRESOURCE (IDP_DRAW_ERASER), &GUID_ContainerFormatPng, size_small, size_small, &config.hbmp_resetall);

	if (hwnd && config.hbmp_resetall && GetMenu (hwnd))
	{
		MENUITEMINFOW mii = {0};

		mii.cbSize = sizeof (mii);
		mii.fMask = MIIM_BITMAP;
		mii.hbmpItem = config.hbmp_resetall;

		SetMenuItemInfoW (GetMenu (hwnd), IDM_RESETALL, FALSE, &mii);
	}

	for (ULONG_PTR i = 0; i < RTL_NUMBER_OF (tray_ids); i++)
		r_res_loadimage (r_sys_getimagebase (), L"PNG", MAKEINTRESOURCE (tray_ids[i]), &GUID_ContainerFormatPng, size_small, size_small, &config.hbmp_tray[i]);

	lockdown_loadimages (dpi_value);

	if (config.himg_toolbar)
	{
		r_imagelist_setsize (config.himg_toolbar, size_toolbar);
	}
	else
	{
		r_imagelist_create (size_toolbar, size_toolbar, ILC_COLOR32 | ILC_HIGHQUALITYSCALE, RTL_NUMBER_OF (toolbar_ids), RTL_NUMBER_OF (toolbar_ids), &config.himg_toolbar);
	}

	if (config.himg_toolbar)
	{
		for (ULONG_PTR i = 0; i < RTL_NUMBER_OF (toolbar_ids); i++)
		{
			status = r_res_loadimage (r_sys_getimagebase (), L"PNG", MAKEINTRESOURCE (toolbar_ids[i]), &GUID_ContainerFormatPng, size_toolbar, size_toolbar, &hbitmap);

			if (NT_SUCCESS (status))
			{
				r_imagelist_add (config.himg_toolbar, hbitmap, NULL, NULL);

				DeleteObject (hbitmap); // the imagelist keeps its own copy
			}
			else
			{
				// a skipped image shifts every following TOOLBAR_IMAGE_* index by one
				r_log_v (LOG_LEVEL_ERROR, NULL, L"r_res_loadimage", status, L"toolbar #%" TEXT (PR_ULONG_PTR), i);
			}
		}
	}

	if (config.htoolbar)
		r_toolbar_setimagelist (config.htoolbar, 0, config.himg_toolbar);

	if (config.himg_rules_small)
	{
		r_imagelist_setsize (config.himg_rules_small, size_small);
	}
	else
	{
		r_imagelist_create (size_small, size_small, ILC_COLOR32 | ILC_HIGHQUALITYSCALE, RTL_NUMBER_OF (rules_ids), RTL_NUMBER_OF (rules_ids), &config.himg_rules_small);
	}

	if (config.himg_rules_small)
	{
		for (ULONG_PTR i = 0; i < RTL_NUMBER_OF (rules_ids); i++)
		{
			status = r_res_loadimage (r_sys_getimagebase (), L"PNG", MAKEINTRESOURCE (rules_ids[i]), &GUID_ContainerFormatPng, size_small, size_small, &hbitmap);

			if (NT_SUCCESS (status))
			{
				r_imagelist_add (config.himg_rules_small, hbitmap, NULL, NULL);

				DeleteObject (hbitmap); // the imagelist keeps its own copy
			}
		}
	}

	if (config.himg_rules_medium)
	{
		r_imagelist_setsize (config.himg_rules_medium, size_medium);
	}
	else
	{
		r_imagelist_create (size_medium, size_medium, ILC_COLOR32 | ILC_HIGHQUALITYSCALE, RTL_NUMBER_OF (rules_ids), RTL_NUMBER_OF (rules_ids), &config.himg_rules_medium);
	}

	if (config.himg_rules_medium)
	{
		for (ULONG_PTR i = 0; i < RTL_NUMBER_OF (rules_ids); i++)
		{
			status = r_res_loadimage (r_sys_getimagebase (), L"PNG", MAKEINTRESOURCE (rules_ids[i]), &GUID_ContainerFormatPng, size_medium, size_medium, &hbitmap);

			if (NT_SUCCESS (status))
			{
				r_imagelist_add (config.himg_rules_medium, hbitmap, NULL, NULL);

				DeleteObject (hbitmap); // the imagelist keeps its own copy
			}
		}
	}

	// filled on demand (imagelists_syncmedium); a new size drops the images of the old dpi
	if (config.himg_apps_medium)
	{
		r_imagelist_setsize (config.himg_apps_medium, size_medium);
	}
	else
	{
		r_imagelist_create (size_medium, size_medium, ILC_COLOR32 | ILC_HIGHQUALITYSCALE, 64, 64, &config.himg_apps_medium);
	}

	if (config.himg_rules_large)
	{
		r_imagelist_setsize (config.himg_rules_large, size_large);
	}
	else
	{
		r_imagelist_create (size_large, size_large, ILC_COLOR32 | ILC_HIGHQUALITYSCALE, RTL_NUMBER_OF (rules_ids), RTL_NUMBER_OF (rules_ids), &config.himg_rules_large);
	}

	if (config.himg_rules_large)
	{
		for (ULONG_PTR i = 0; i < RTL_NUMBER_OF (rules_ids); i++)
		{
			status = r_res_loadimage (r_sys_getimagebase (), L"PNG", MAKEINTRESOURCE (rules_ids[i]), &GUID_ContainerFormatPng, size_large, size_large, &hbitmap);

			if (NT_SUCCESS (status))
			{
				r_imagelist_add (config.himg_rules_large, hbitmap, NULL, NULL);

				DeleteObject (hbitmap); // the imagelist keeps its own copy
			}
		}
	}

	imagelists_inituserrules (0, size_small);
	imagelists_inituserrules (1, size_medium);
	imagelists_inituserrules (2, size_large);
}

// a SHIL_* or ICON_SIZE_MEDIUM
LONG imagelists_geticonsize ()
{
	LONG icon_size;

	icon_size = r_config_getlong (CFG_ICON_SIZE, SHIL_SMALL, NULL);

	if (icon_size == ICON_SIZE_MEDIUM)
		return icon_size;

	return r_calc_clamp (icon_size, SHIL_LARGE, SHIL_LAST);
}

// item by item: CheckMenuRadioItem walks a range of command ids, and IDM_SIZE_MEDIUM (a later id)
// is not between the others
VOID imagelists_checksizemenu (
	_In_ HMENU hmenu,
	_In_ LONG icon_size
)
{
	UINT menu_ids[] = {IDM_SIZE_SMALL, IDM_SIZE_MEDIUM, IDM_SIZE_LARGE, IDM_SIZE_EXTRALARGE};
	UINT check_id;

	if (icon_size == SHIL_EXTRALARGE)
	{
		check_id = IDM_SIZE_EXTRALARGE;
	}
	else if (icon_size == SHIL_LARGE)
	{
		check_id = IDM_SIZE_LARGE;
	}
	else if (icon_size == ICON_SIZE_MEDIUM)
	{
		check_id = IDM_SIZE_MEDIUM;
	}
	else
	{
		check_id = IDM_SIZE_SMALL;
	}

	for (ULONG_PTR i = 0; i < RTL_NUMBER_OF (menu_ids); i++)
	{
		if (menu_ids[i] == check_id)
		{
			CheckMenuRadioItem (hmenu, check_id, check_id, check_id, MF_BYCOMMAND);
		}
		else
		{
			CheckMenuItem (hmenu, menu_ids[i], MF_BYCOMMAND | MF_UNCHECKED);
		}
	}
}

static HBITMAP imagelists_scaleicon (
	_In_ IWICImagingFactory* wic_factory,
	_In_ HICON hicon,
	_In_ LONG size
)
{
	IWICBitmapScaler* wic_scaler = NULL;
	IWICBitmap* wic_bitmap = NULL;
	PVOID bitmap_buffer = NULL;
	HBITMAP hbitmap;
	HRESULT status;

	hbitmap = r_dc_createbitmap (NULL, size, size, &bitmap_buffer);

	if (!hbitmap)
		return NULL;

	status = IWICImagingFactory_CreateBitmapFromHICON (wic_factory, hicon, &wic_bitmap);

	if (SUCCEEDED (status))
		status = IWICImagingFactory_CreateBitmapScaler (wic_factory, &wic_scaler);

	if (SUCCEEDED (status))
	{
		status = IWICBitmapScaler_Initialize (
			wic_scaler,
			(IWICBitmapSource*)wic_bitmap,
			size,
			size,
			WICBitmapInterpolationModeHighQualityCubic
		);
	}

	if (SUCCEEDED (status))
		status = IWICBitmapScaler_CopyPixels (wic_scaler, NULL, size * sizeof (RGBQUAD), size * size * sizeof (RGBQUAD), bitmap_buffer);

	if (wic_scaler)
		IWICBitmapScaler_Release (wic_scaler);

	if (wic_bitmap)
		IWICBitmap_Release (wic_bitmap);

	if (FAILED (status))
	{
		DeleteObject (hbitmap);

		return NULL;
	}

	return hbitmap;
}

// the app lists use the indices of the system image list (appinfo_geticonid), which has no size
// between 16 and 32 px: this list keeps the same indices, filled up to icon_id from the 48 px list.
// ui thread only.
VOID imagelists_syncmedium (
	_In_ LONG icon_id
)
{
	IWICImagingFactory* wic_factory = NULL;
	HIMAGELIST himg_system = NULL;
	HBITMAP hbitmap;
	HICON hicon;
	LONG width = 0, height = 0;
	INT count;

	if (!config.himg_apps_medium || icon_id < 0)
		return;

	count = ImageList_GetImageCount (config.himg_apps_medium);

	if (icon_id < count)
		return;

	if (FAILED (r_imagelist_getsystem (SHIL_EXTRALARGE, &himg_system)) || !himg_system)
		return;

	if (FAILED (r_imagelist_getsize (config.himg_apps_medium, &width, &height)) || width <= 0)
		return;

	if (FAILED (CoCreateInstance (&CLSID_WICImagingFactory2, NULL, CLSCTX_INPROC_SERVER, &IID_IWICImagingFactory, &wic_factory)))
		return;

	// the indices must stay those of the system list: stop at the first icon that cannot be
	// taken over, the next call tries again from there
	for (; count <= icon_id; count++)
	{
		hicon = ImageList_GetIcon (himg_system, count, ILD_TRANSPARENT);

		if (!hicon)
			break;

		hbitmap = imagelists_scaleicon (wic_factory, hicon, width);

		DestroyIcon (hicon);

		if (!hbitmap)
			break;

		if (FAILED (r_imagelist_add (config.himg_apps_medium, hbitmap, NULL, NULL)))
		{
			DeleteObject (hbitmap);
			break;
		}

		DeleteObject (hbitmap); // the imagelist keeps its own copy
	}

	IWICImagingFactory_Release (wic_factory);
}
