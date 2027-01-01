// rres.c
// project sdk library
//
// Copyright (c) 2012-2025 Henry++

#include "routine.h"

_Success_ (NT_SUCCESS (return))
NTSTATUS r_res_loadresource (
	_In_ PVOID hinst,
	_In_ LPCWSTR type,
	_In_ LPCWSTR name,
	_In_opt_ ULONG lang_id,
	_Out_ PR_STORAGE out_buffer
)
{
	PIMAGE_RESOURCE_DATA_ENTRY resource_data;
	LDR_RESOURCE_INFO resource_info = {0};
	ULONG length;
	PVOID buffer;
	NTSTATUS status;

	resource_info.Type = (ULONG_PTR)type;
	resource_info.Name = (ULONG_PTR)name;
	resource_info.Language = lang_id ? lang_id : MAKELANGID (LANG_NEUTRAL, SUBLANG_NEUTRAL);

	status = LdrFindResource_U (hinst, &resource_info, RESOURCE_DATA_LEVEL, &resource_data);

	if (!NT_SUCCESS (status))
	{
		r_obj_initializestorage (out_buffer, NULL, 0);

		return status;
	}

	status = LdrAccessResource (hinst, resource_data, &buffer, &length);

	if (NT_SUCCESS (status))
	{
		r_obj_initializestorage (out_buffer, buffer, length);
	}
	else
	{
		r_obj_initializestorage (out_buffer, NULL, 0);
	}

	return status;
}

_Success_ (NT_SUCCESS (return))
NTSTATUS r_res_loadimage (
	_In_ PVOID hinst,
	_In_ LPCWSTR type,
	_In_ LPCWSTR name,
	_In_ LPCGUID format,
	_In_ LONG width,
	_In_ LONG height,
	_Out_ HBITMAP_PTR out_buffer
)
{
	IWICFormatConverter* wicFormatConverter = NULL;
	IWICBitmapFrameDecode* wicBitmapFrame = NULL;
	IWICBitmapDecoder* wicBitmapDecoder = NULL;
	IWICBitmapSource* wicBitmapSource = NULL;
	IWICImagingFactory2* wicFactory = NULL;
	IWICBitmapScaler* wicScaler = NULL;
	IWICStream* wicBitmapStream = NULL;
	WICPixelFormatGUID pixelFormat;
	PVOID bitmap_buffer = NULL;
	HBITMAP hbitmap = NULL;
	R_STORAGE buffer;
	UINT height_src = 0;
	UINT width_src = 0;
	NTSTATUS status;

	status = r_res_loadresource (hinst, type, name, 0, &buffer);

	if (!NT_SUCCESS (status))
	{
		*out_buffer = NULL;

		return status;
	}

	status = CoCreateInstance (
		&CLSID_WICImagingFactory2,
		NULL,
		CLSCTX_INPROC_SERVER,
		&IID_IWICImagingFactory,
		&wicFactory
	);

	if (FAILED (status))
		goto CleanupExit;

	status = IWICImagingFactory_CreateStream (wicFactory, &wicBitmapStream);

	if (FAILED (status))
		goto CleanupExit;

	status = IWICStream_InitializeFromMemory (wicBitmapStream, buffer.buffer, buffer.length);

	if (FAILED (status))
		goto CleanupExit;

	status = IWICImagingFactory_CreateDecoder (wicFactory, format, &GUID_VendorMicrosoft, &wicBitmapDecoder);

	if (FAILED (status))
		goto CleanupExit;

	status = IWICBitmapDecoder_Initialize (wicBitmapDecoder, (IStream*)wicBitmapStream, WICDecodeMetadataCacheOnDemand);

	if (FAILED (status))
		goto CleanupExit;

	status = IWICBitmapDecoder_GetFrame (wicBitmapDecoder, 0, &wicBitmapFrame);

	if (FAILED (status))
		goto CleanupExit;

	status = IWICBitmapFrameDecode_GetPixelFormat (wicBitmapFrame, &pixelFormat);

	if (FAILED (status))
		goto CleanupExit;

	if (IsEqualGUID (&pixelFormat, &GUID_WICPixelFormat32bppBGRA)) // CreateDIBSection format
	{
		status = IWICBitmapFrameDecode_QueryInterface (wicBitmapFrame, &IID_IWICBitmapSource, &wicBitmapSource);

		if (FAILED (status))
			goto CleanupExit;
	}
	else
	{
		status = IWICImagingFactory_CreateFormatConverter (wicFactory, &wicFormatConverter);

		if (FAILED (status))
			goto CleanupExit;

		status = IWICFormatConverter_Initialize (
			wicFormatConverter,
			(IWICBitmapSource*)wicBitmapFrame,
			&GUID_WICPixelFormat32bppBGRA,
			WICBitmapDitherTypeNone,
			NULL,
			0.0F,
			WICBitmapPaletteTypeCustom
		);

		if (FAILED (status))
			goto CleanupExit;

		status = IWICFormatConverter_QueryInterface (wicFormatConverter, &IID_IWICBitmapSource, &wicBitmapSource);

		if (FAILED (status))
			goto CleanupExit;
	}

	hbitmap = r_dc_createbitmap (NULL, width, height, &bitmap_buffer);

	if (!hbitmap)
	{
		status = E_FAIL;

		goto CleanupExit;
	}

	status = IWICBitmapSource_GetSize (wicBitmapSource, &width_src, &height_src);

	if (SUCCEEDED (status) && width_src == width && height_src == height)
	{
		status = IWICBitmapSource_CopyPixels (wicBitmapSource, NULL, width * sizeof (RGBQUAD), width * height * sizeof (RGBQUAD), bitmap_buffer);
	}
	else
	{
		status = IWICImagingFactory_CreateBitmapScaler (wicFactory, &wicScaler);

		if (SUCCEEDED (status))
		{
			status = IWICBitmapScaler_Initialize (
				wicScaler,
				wicBitmapSource,
				width,
				height,
				WICBitmapInterpolationModeHighQualityCubic
			);

			if (SUCCEEDED (status))
				status = IWICBitmapScaler_CopyPixels (wicScaler, NULL, width * sizeof (RGBQUAD), width * height * sizeof (RGBQUAD), bitmap_buffer);
		}
	}

CleanupExit:

	if (wicFormatConverter)
		IWICFormatConverter_Release (wicFormatConverter);

	if (wicBitmapSource)
		IWICBitmapSource_Release (wicBitmapSource);

	if (wicScaler)
		IWICBitmapScaler_Release (wicScaler);

	if (wicBitmapDecoder)
		IWICBitmapDecoder_Release (wicBitmapDecoder);

	if (wicBitmapFrame)
		IWICBitmapFrameDecode_Release (wicBitmapFrame);

	if (wicBitmapStream)
		IWICStream_Release (wicBitmapStream);

	if (wicFactory)
		IWICImagingFactory_Release (wicFactory);

	if (SUCCEEDED (status))
	{
		*out_buffer = hbitmap;
	}
	else
	{
		*out_buffer = NULL;

		if (hbitmap)
			DeleteObject (hbitmap);
	}

	return status;
}

// VerQueryValueW takes value lengths from the file, so a value counts only when all of it lies
// inside the root block, whose length r_res_copyversionblock checked against the resource
static BOOLEAN r_res_isvalueinblock (
	_In_ LPCVOID ver_block,
	_In_ LPCVOID buffer,
	_In_ ULONG_PTR length
)
{
	ULONG_PTR root_length;
	ULONG_PTR offset;

	root_length = *(PUSHORT)ver_block;

	if ((ULONG_PTR)buffer < (ULONG_PTR)ver_block)
		return FALSE;

	offset = (ULONG_PTR)buffer - (ULONG_PTR)ver_block;

	if (offset > root_length)
		return FALSE;

	return length <= root_length - offset;
}

_Ret_maybenull_
PR_STRING r_res_querystring (
	_In_ LPCVOID ver_block,
	_In_ LPCWSTR entry_name,
	_In_ LCID lcid
)
{
	const ULONG lcid_arr[] = {
		lcid,
		(lcid & 0xFFFF0000) + 1252,
		PR_LANG_TO_LCID (MAKELANGID (LANG_ENGLISH, SUBLANG_ENGLISH_US), 1200),
		PR_LANG_TO_LCID (MAKELANGID (LANG_ENGLISH, SUBLANG_ENGLISH_US), 1252),
		PR_LANG_TO_LCID (MAKELANGID (LANG_ENGLISH, SUBLANG_ENGLISH_US), 0),
	};

	PR_STRING string;

	for (ULONG_PTR i = 0; i < RTL_NUMBER_OF (lcid_arr); i++)
	{
		string = r_res_querystring_ex (ver_block, entry_name, lcid_arr[i]);

		if (string)
			return string;
	}

	return NULL;
}

_Ret_maybenull_
PR_STRING r_res_querystring_ex (
	_In_ LPCVOID ver_block,
	_In_ LPCWSTR entry_name,
	_In_ LCID lcid
)
{
	WCHAR entry[128];
	PVOID buffer;
	PR_STRING string;
	ULONG length;

	r_str_printf (entry, RTL_NUMBER_OF (entry), L"\\StringFileInfo\\%08X\\%s", lcid, entry_name);

	if (!r_res_verqueryvalue (ver_block, entry, &buffer, &length))
		return NULL;

	if (length <= sizeof (UNICODE_NULL))
		return NULL;

	length -= 1;
	length *= sizeof (WCHAR);

	// a value reaching past the block is skipped, the next language gets its turn
	if (!r_res_isvalueinblock (ver_block, buffer, length))
		return NULL;

	string = r_obj_createstring_ex (buffer, length);

	return string;

}

LCID r_res_querytranslation (
	_In_ LPCVOID ver_block
)
{
	PR_VERSION_TRANSLATION buffer = NULL;
	ULONG length;

	if (r_res_verqueryvalue (ver_block, L"\\VarFileInfo\\Translation", &buffer, &length) && length >= sizeof (R_VERSION_TRANSLATION) && r_res_isvalueinblock (ver_block, buffer, sizeof (R_VERSION_TRANSLATION)))
		return PR_LANG_TO_LCID (buffer->lang_id, buffer->code_page);

	return PR_LANG_TO_LCID (MAKELANGID (LANG_ENGLISH, SUBLANG_ENGLISH_US), 1252);
}

_Ret_maybenull_
PR_BYTE r_res_copyversionblock (
	_In_ PR_STORAGE resource
)
{
	// wLength of the root VS_VERSIONINFO block, wValueLength, wType
	const ULONG header_length = 3 * sizeof (USHORT);

	PR_BYTE block;
	ULONG root_length;

	if (!resource->buffer || resource->length < header_length)
		return NULL;

	root_length = *(PUSHORT)resource->buffer;

	if (root_length < header_length || root_length > resource->length)
		return NULL;

	// twice the size plus a little, zero filled: the room GetFileVersionInfoSizeW reserves
	block = r_obj_createbyte_ex (NULL, (ULONG_PTR)resource->length * 2 + sizeof (ULONG));

	RtlZeroMemory (block->buffer, block->length);
	RtlCopyMemory (block->buffer, resource->buffer, resource->length);

	return block;
}

_Success_ (return)
BOOL r_res_verqueryvalue (
	_In_ LPCVOID block,
	_In_ LPCWSTR sub_block,
	_Out_ PVOID_PTR out_buffer,
	_Out_ PULONG out_length
)
{
	static R_INITONCE init_once = PR_INITONCE_INIT;
	static VQV _VerQueryValue = NULL;

	PVOID hversion;
	BOOL is_success;
	NTSTATUS status;

	if (r_initonce_begin (&init_once))
	{
		status = r_sys_loadlibrary2 (L"version.dll", 0, &hversion);

		if (NT_SUCCESS (status))
		{
			_VerQueryValue = (VQV)r_sys_getprocaddress (hversion, "VerQueryValueW", 0);

			// version.dll stays loaded, the cached function pointer points into it
		}

		r_initonce_end (&init_once);
	}

	*out_buffer = NULL;
	*out_length = 0;

	if (!_VerQueryValue)
		return FALSE;

	is_success = _VerQueryValue (block, sub_block, out_buffer, out_length);

	return is_success && *out_buffer;
}

_Success_ (return)
BOOLEAN r_res_queryversion (
	_In_ LPCVOID ver_block,
	_Out_ PVOID_PTR out_buffer
)
{
	ULONG length;

	if (!r_res_verqueryvalue (ver_block, L"\\", out_buffer, &length))
		return FALSE;

	// a truncated block answers with less than the structure the callers read
	if (length < sizeof (VS_FIXEDFILEINFO) || !r_res_isvalueinblock (ver_block, *out_buffer, sizeof (VS_FIXEDFILEINFO)))
	{
		*out_buffer = NULL;

		return FALSE;
	}

	return TRUE;
}
