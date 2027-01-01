// rtab.c
// project sdk library
//
// Copyright (c) 2012-2025 Henry++

#include "routine.h"

VOID r_tab_adjustchild (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id,
	_In_ HWND hchild
)
{
	RECT tab_rect;
	RECT new_rect;
	HWND htab;

	htab = r_ctrl_getdlgitem (hwnd, ctrl_id);

	if (!htab)
		return;

	if (!GetClientRect (htab, &new_rect) || !GetWindowRect (htab, &tab_rect))
		return;

	MapWindowPoints (HWND_DESKTOP, hwnd, (PPOINT)&tab_rect, 2);

	OffsetRect (&new_rect, tab_rect.left, tab_rect.top);

	r_wnd_sendmessage (hwnd, ctrl_id, TCM_ADJUSTRECT, FALSE, (LPARAM)&new_rect);

	SetWindowPos (
		hchild,
		NULL,
		new_rect.left,
		new_rect.top,
		r_calc_rectwidth (&new_rect),
		r_calc_rectheight (&new_rect),
		SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOOWNERZORDER
	);
}

INT r_tab_additem (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id,
	_In_ INT item_id,
	_In_opt_ LPWSTR string,
	_In_ INT image_id,
	_In_ LPARAM lparam
)
{
	TCITEMW tci = {0};

	if (string)
	{
		tci.mask |= TCIF_TEXT;
		tci.pszText = string;
	}

	if (image_id != I_DEFAULT)
	{
		tci.mask |= TCIF_IMAGE;
		tci.iImage = image_id;
	}

	if (lparam != I_DEFAULT)
	{
		tci.mask |= TCIF_PARAM;
		tci.lParam = lparam;
	}

	if (item_id == INT_ERROR)
		item_id = r_tab_getitemcount (hwnd, ctrl_id);

	return (INT)r_wnd_sendmessage (hwnd, ctrl_id, TCM_INSERTITEM, (WPARAM)item_id, (LPARAM)&tci);
}

LPARAM r_tab_getitemlparam (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id,
	_In_ INT item_id
)
{
	TCITEMW tci = {0};

	tci.mask = TCIF_PARAM;

	if (r_wnd_sendmessage (hwnd, ctrl_id, TCM_GETITEM, (WPARAM)item_id, (LPARAM)&tci))
		return tci.lParam;

	return 0;
}

_Ret_maybenull_
PR_STRING r_tab_getitemtext (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id,
	_In_ INT item_id
)
{
	TCITEMW tci = {0};
	PR_STRING string;
	ULONG length = 256;

	// TCM_GETITEM cuts the text to the buffer without saying so: a text that fills the buffer
	// is read again with a larger one
	while (TRUE)
	{
		string = r_obj_createstring_ex (NULL, length * sizeof (WCHAR));

		tci.mask = TCIF_TEXT;
		tci.pszText = string->buffer;
		tci.cchTextMax = length;

		if (!r_wnd_sendmessage (hwnd, ctrl_id, TCM_GETITEM, (WPARAM)item_id, (LPARAM)&tci))
			break;

		r_str_trimtonullterminator (&string->sr);

		if (string->length / sizeof (WCHAR) + 1 < length || length >= 0x8000)
			return string;

		r_obj_dereference (string);

		length *= 2;
	}

	r_obj_dereference (string);

	return NULL;
}

INT r_tab_setitem (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id,
	_In_ INT item_id,
	_In_opt_ LPWSTR string,
	_In_ INT image_id,
	_In_ LPARAM lparam
)
{
	TCITEMW tci = {0};

	if (string)
	{
		tci.mask |= TCIF_TEXT;

		tci.pszText = string;
	}

	if (image_id != I_DEFAULT)
	{
		tci.mask |= TCIF_IMAGE;

		tci.iImage = image_id;
	}

	if (lparam != I_DEFAULT)
	{
		tci.mask |= TCIF_PARAM;

		tci.lParam = lparam;
	}

	return (INT)r_wnd_sendmessage (hwnd, ctrl_id, TCM_SETITEM, (WPARAM)item_id, (LPARAM)&tci);
}

BOOLEAN r_tab_selectitem (
	_In_ HWND hwnd,
	_In_ INT ctrl_id,
	_In_ INT item_id
)
{
	NMHDR hdr = {0};

	hdr.hwndFrom = GetDlgItem (hwnd, ctrl_id);
	hdr.idFrom = (UINT_PTR)(UINT)ctrl_id;

#pragma warning(push)
#pragma warning(disable: 26454)
	hdr.code = TCN_SELCHANGING;

	r_wnd_sendmessage (hwnd, 0, WM_NOTIFY, (WPARAM)ctrl_id, (LPARAM)&hdr);

	r_wnd_sendmessage (hwnd, ctrl_id, TCM_SETCURSEL, (WPARAM)item_id, 0);

	hdr.code = TCN_SELCHANGE;

	r_wnd_sendmessage (hwnd, 0, WM_NOTIFY, (WPARAM)ctrl_id, (LPARAM)&hdr);
#pragma warning(pop)

	// TCN_SELCHANGING can refuse the change
	return (r_tab_getcurrentitem (hwnd, ctrl_id) == item_id);
}
