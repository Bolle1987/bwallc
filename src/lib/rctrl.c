// rctrl.c
// project sdk library
//
// Copyright (c) 2012-2025 Henry++

#include "routine.h"

BOOLEAN r_ctrl_isenabled (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id
)
{
	HWND htarget;

	htarget = r_ctrl_getdlgitem (hwnd, ctrl_id);

	if (!htarget)
		return FALSE;

	return !!IsWindowEnabled (htarget);
}

INT r_ctrl_isradiochecked (
	_In_ HWND hwnd,
	_In_ INT start_id,
	_In_ INT end_id
)
{
	for (INT i = start_id; i <= end_id; i++)
	{
		if (r_ctrl_isbuttonchecked (hwnd, i))
			return i;
	}

	return 0;
}

_Ret_maybenull_
HWND r_ctrl_createtip (
	_In_opt_ HWND hparent
)
{
	HWND htip;

	htip = CreateWindowExW (
		WS_EX_TOPMOST,
		TOOLTIPS_CLASS,
		NULL,
		WS_CHILD | WS_POPUP | TTS_NOPREFIX | TTS_ALWAYSTIP,
		CW_USEDEFAULT,
		CW_USEDEFAULT,
		CW_USEDEFAULT,
		CW_USEDEFAULT,
		hparent,
		NULL,
		r_sys_getimagebase (),
		NULL
	);

	if (!htip)
		return NULL;

	r_ctrl_settipstyle (htip, FALSE);

	return htip;
}

BOOLEAN r_ctrl_enable (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id,
	_In_ BOOLEAN is_enable
)
{
	HWND htarget;

	htarget = r_ctrl_getdlgitem (hwnd, ctrl_id);

	if (!htarget)
		return FALSE;

	return !!EnableWindow (htarget, is_enable);
}

_Ret_maybenull_
PR_STRING r_ctrl_getstring (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id
)
{
	PR_STRING string;
	ULONG return_length;
	ULONG length;

	length = r_ctrl_getstringlength (hwnd, ctrl_id);

	if (!length)
		return NULL;

	string = r_obj_createstring_ex (NULL, length * sizeof (WCHAR));

	return_length = (ULONG)r_wnd_sendmessage (hwnd, ctrl_id, WM_GETTEXT, (WPARAM)length + 1, (LPARAM)string->buffer);

	if (return_length)
	{
		r_str_trimtonullterminator (&string->sr);

		return string;
	}

	r_obj_dereference (string);

	return NULL;
}

_Success_ (return != 0)
LONG r_ctrl_getwidth (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id
)
{
	RECT rect;
	HWND htarget;

	htarget = r_ctrl_getdlgitem (hwnd, ctrl_id);

	if (!htarget)
		return 0;

	if (GetClientRect (htarget, &rect))
		return rect.right;

	return 0;
}

VOID r_ctrl_setbuttonmargins (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id,
	_In_ LONG dpi_value
)
{
	BUTTON_SPLITINFO bsi = {0};
	RECT rect;
	HWND hctrl;
	LONG padding;

	padding = r_dc_getdpi (4, dpi_value);

	SetRect (&rect, padding, 0, padding, 0);

	r_wnd_sendmessage (hwnd, ctrl_id, BCM_SETTEXTMARGIN, 0, (LPARAM)&rect);

	hctrl = r_ctrl_getdlgitem (hwnd, ctrl_id);

	if (hctrl)
	{
		if (r_wnd_getstyle (hctrl, GWL_STYLE) & BS_SPLITBUTTON)
		{
			bsi.mask = BCSIF_SIZE;

			bsi.size.cx = r_dc_getsystemmetrics (SM_CXSMICON, dpi_value) + (padding / 2);

			r_wnd_sendmessage (hwnd, ctrl_id, BCM_SETSPLITINFO, 0, (LPARAM)&bsi);
		}
	}
}

VOID r_ctrl_setstringformat (
	_In_ HWND hwnd,
	_In_ INT ctrl_id,
	_In_ _Printf_format_string_ LPCWSTR format,
	...
)
{
	va_list arg_ptr;
	PR_STRING string;

	va_start (arg_ptr, format);
	string = r_format_string_v (format, arg_ptr);
	va_end (arg_ptr);

	r_ctrl_setstring (hwnd, ctrl_id, string->buffer);

	r_obj_dereference (string);
}

VOID r_ctrl_setstringlength (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id,
	_In_ PR_STRINGREF string
)
{
	PR_STRING tmp_string;

	if (!r_str_isnullterminated (string))
	{
		tmp_string = r_obj_createstring2 (string);

		r_ctrl_setstring (hwnd, ctrl_id, tmp_string->buffer);

		r_obj_dereference (tmp_string);
	}
	else
	{
		r_ctrl_setstring (hwnd, ctrl_id, string->buffer);
	}
}

VOID r_ctrl_settiptext (
	_In_ HWND htip,
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id,
	_In_ LPWSTR string
)
{
	TTTOOLINFOW tool_info = {0};

	tool_info.cbSize = sizeof (tool_info);
	tool_info.uFlags = TTF_IDISHWND | TTF_SUBCLASS | TTF_PARSELINKS;
	tool_info.hwnd = hwnd;
	tool_info.hinst = r_sys_getimagebase ();
	tool_info.uId = (UINT_PTR)r_ctrl_getdlgitem (hwnd, ctrl_id);
	tool_info.lpszText = string;

	GetClientRect (hwnd, &tool_info.rect);

	r_wnd_sendmessage (htip, 0, TTM_ADDTOOL, 0, (LPARAM)&tool_info);
}

VOID r_ctrl_settipstyle (
	_In_ HWND htip,
	_In_ BOOLEAN is_instant
)
{
	if (r_sys_isosversiongreaterorequal (WINDOWS_10_RS5))
	{
		if (r_theme_isenabled ())
			r_theme_setdarkmode (htip, TRUE);
	}

	// 0 means instant, default is -1
	r_wnd_sendmessage (htip, 0, TTM_SETDELAYTIME, TTDT_INITIAL, is_instant ? 0 : -1);

	r_wnd_sendmessage (htip, 0, TTM_SETDELAYTIME, TTDT_AUTOPOP, MAXSHORT);

	// allow newlines (-1 doesn't work)
	r_wnd_sendmessage (htip, 0, TTM_SETMAXTIPWIDTH, 0, MAXSHORT);

	r_wnd_top (htip, TRUE);
}

VOID r_ctrl_showballoontip (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id,
	_In_ INT icon_id,
	_In_opt_ LPCWSTR title,
	_In_opt_ LPCWSTR string
)
{
	EDITBALLOONTIP ebt = {0};

	ebt.cbStruct = sizeof (ebt);
	ebt.ttiIcon = icon_id;
	ebt.pszTitle = title;
	ebt.pszText = string;

	r_wnd_sendmessage (hwnd, ctrl_id, EM_SHOWBALLOONTIP, 0, (LPARAM)&ebt);
}

_Ret_maybenull_
PR_STRING r_combobox_getitemtext (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id,
	_In_ INT item_id
)
{
	PR_STRING string;
	LONG_PTR length;

	length = r_wnd_sendmessage (hwnd, ctrl_id, CB_GETLBTEXTLEN, (WPARAM)item_id, 0);

	if (length == CB_ERR)
		return NULL;

	// CB_GETLBTEXT takes no buffer size and the text may have grown since the length query above, so keep
	// a safety margin and trim afterwards
	string = r_obj_createstring_ex (NULL, (length + PR_SIZE_TEXT_MARGIN) * sizeof (WCHAR));

	if (r_wnd_sendmessage (hwnd, ctrl_id, CB_GETLBTEXT, (WPARAM)item_id, (LPARAM)string->buffer) == CB_ERR)
	{
		r_obj_dereference (string);

		return NULL;
	}

	r_str_trimtonullterminator (&string->sr);

	return string;
}

BOOLEAN r_combobox_setcurrentitembylparam (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id,
	_In_ LPARAM lparam
)
{
	LPARAM param;
	INT count;

	count = r_combobox_getcount (hwnd, ctrl_id);

	for (INT i = 0; i < count; i++)
	{
		param = r_wnd_sendmessage (hwnd, ctrl_id, CB_GETITEMDATA, (WPARAM)i, 0);

		if (param == lparam)
		{
			r_combobox_setcurrentitem (hwnd, ctrl_id, i);

			return TRUE;
		}
	}

	return FALSE;
}

LONG r_status_getheight (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id
)
{
	RECT rect;
	HWND hctrl;

	hctrl = r_ctrl_getdlgitem (hwnd, ctrl_id);

	if (!hctrl)
		return 0;

	if (GetClientRect (hctrl, &rect))
		return rect.bottom;

	return 0;
}

_Ret_maybenull_
PR_STRING r_status_gettext (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id,
	_In_ LONG part_id,
	_Out_opt_ PLONG out_style
)
{
	PR_STRING string;
	LRESULT length;

	length = r_wnd_sendmessage (hwnd, ctrl_id, SB_GETTEXTLENGTH, part_id, 0);

	if (!length)
	{
		if (out_style)
			*out_style = 0;

		return NULL;
	}

	if (out_style)
		*out_style = HIWORD (length);

	// SB_GETTEXT takes no buffer size and the text may have grown since the length query above, so keep
	// a safety margin and trim afterwards
	string = r_obj_createstring_ex (NULL, (LOWORD (length) + PR_SIZE_TEXT_MARGIN) * sizeof (WCHAR));

	r_wnd_sendmessage (hwnd, ctrl_id, SB_GETTEXT, part_id, (LPARAM)string->buffer);

	r_str_trimtonullterminator (&string->sr);

	return string;
}
