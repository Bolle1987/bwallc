// rimagelist.c
// project sdk library
//
// Copyright (c) 2012-2025 Henry++

#include "routine.h"

_Success_ (SUCCEEDED (return))
HRESULT r_imagelist_create (
	_In_ LONG width,
	_In_ LONG height,
	_In_ ULONG flags,
	_In_ LONG initial_count,
	_In_ LONG grow_count,
	_Out_ HIMAGELIST_PTR out_buffer
)
{
	IImageList2* imagelist = NULL;
	COLORREF clr_prev;
	HRESULT status;

	status = ImageList_CoCreateInstance (&CLSID_ImageList, NULL, &IID_IImageList2, &imagelist);

	if (FAILED (status))
	{
		*out_buffer = NULL;

		return status;
	}

	status = IImageList2_Initialize (imagelist, width, height, flags, initial_count, grow_count);

	if (SUCCEEDED (status))
	{
		IImageList2_SetBkColor (imagelist, CLR_NONE, &clr_prev);

		*out_buffer = IImageListToHIMAGELIST (imagelist);
	}
	else
	{
		*out_buffer = NULL;
	}

	return status;
}

VOID r_imagelist_destroy (
	_In_ HIMAGELIST himg
)
{
	IImageList2_Release ((IImageList2*)himg);
}

_Success_ (SUCCEEDED (return))
HRESULT r_imagelist_add (
	_In_ HIMAGELIST himg,
	_In_ HBITMAP hbitmap,
	_In_opt_ HBITMAP hmask,
	_Out_opt_ PLONG out_index
)
{
	LONG index = INT_ERROR;
	HRESULT status;

	status = IImageList2_Add ((IImageList2*)himg, hbitmap, hmask, &index);

	if (SUCCEEDED (status))
	{
		if (out_index)
			*out_index = index;
	}
	else
	{
		if (out_index)
			*out_index = INT_ERROR;
	}

	return status;
}

_Success_ (SUCCEEDED (return))
HRESULT r_imagelist_draw (
	_In_ HIMAGELIST himg,
	_In_ LONG index,
	_In_ HDC hdc,
	_In_ LONG x,
	_In_ LONG y,
	_In_ LONG width,
	_In_ LONG height,
	_In_opt_ COLORREF bg_clr,
	_In_opt_ COLORREF fore_clr,
	_In_ ULONG style,
	_In_ BOOLEAN is_enabled
)
{
	IMAGELISTDRAWPARAMS ildp = {0};
	HRESULT status;

	ildp.cbSize = sizeof (IMAGELISTDRAWPARAMS);
	ildp.himl = himg;
	ildp.hdcDst = hdc;
	ildp.i = index;
	ildp.x = x;
	ildp.y = y;
	ildp.cx = width;
	ildp.cy = height;
	ildp.rgbBk = bg_clr ? bg_clr : CLR_DEFAULT;
	ildp.rgbFg = fore_clr ? fore_clr : CLR_DEFAULT;
	ildp.fStyle = style;
	ildp.fState = is_enabled ? ILS_NORMAL : ILS_SATURATE;

	status = IImageList2_Draw ((IImageList2*)himg, &ildp);

	return status;
}

_Success_ (SUCCEEDED (return))
HRESULT r_imagelist_getsize (
	_In_ HIMAGELIST himg,
	_Out_ PLONG out_width,
	_Out_ PLONG out_height
)
{
	*out_width = 0;
	*out_height = 0;

	return IImageList2_GetIconSize ((IImageList2*)himg, out_width, out_height);
}

_Success_ (SUCCEEDED (return))
HRESULT r_imagelist_getsystem (
	_In_ LONG icons_size,
	_Out_ HIMAGELIST_PTR out_buffer
)
{
	HIMAGELIST himg = NULL;
	HRESULT status;

	status = SHGetImageList (icons_size, &IID_IImageList2, &himg);

	if (SUCCEEDED (status))
	{
		*out_buffer = himg;
	}
	else
	{
		*out_buffer = NULL;
	}

	return status;
}

_Success_ (SUCCEEDED (return))
HRESULT r_imagelist_setsize (
	_In_ HIMAGELIST himg,
	_In_ LONG size
)
{
	return IImageList2_SetIconSize ((IImageList2*)himg, size, size);
}
