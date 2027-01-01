// rtoolbar.c
// project sdk library
//
// Copyright (c) 2012-2025 Henry++

#include "routine.h"

VOID r_rebar_insertband (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id,
	_In_ ULONG band_id,
	_In_ HWND hchild,
	_In_opt_ ULONG style,
	_In_ ULONG width,
	_In_ ULONG height
)
{
	REBARBANDINFOW rbi = {0};
	REBARINFO ri = {0};

	rbi.cbSize = sizeof (rbi);
	rbi.fMask = RBBIM_CHILD | RBBIM_CHILDSIZE | RBBIM_ID;
	rbi.wID = band_id;
	rbi.hwndChild = hchild;
	rbi.cxMinChild = width;
	rbi.cyMinChild = height;

	if (style)
	{
		rbi.fMask |= RBBIM_STYLE;

		rbi.fStyle = style;
	}

	ri.cbSize = sizeof (REBARINFO);

	r_wnd_sendmessage (hwnd, ctrl_id, RB_SETBARINFO, 0, (LPARAM)&ri);

	r_wnd_sendmessage (hwnd, ctrl_id, RB_INSERTBAND, (WPARAM)INT_ERROR, (LPARAM)&rbi);
}

BOOLEAN r_toolbar_addbutton (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id,
	_In_ UINT command_id,
	_In_ INT style,
	_In_opt_ LPCWSTR string,
	_In_ INT state,
	_In_ INT image_id
)
{
	TBBUTTON tbi = {0};
	INT button_id;

	tbi.idCommand = command_id;
	tbi.fsStyle = (BYTE)style;
	tbi.iString = (INT_PTR)(PVOID)string;
	tbi.fsState = (BYTE)state;
	tbi.iBitmap = image_id;

	button_id = r_toolbar_getbuttoncount (hwnd, ctrl_id);

	return (r_wnd_sendmessage (hwnd, ctrl_id, TB_INSERTBUTTON, (WPARAM)button_id, (LPARAM)&tbi) == TRUE);
}

_Ret_maybenull_
PR_STRING r_toolbar_gettext (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id,
	_In_ UINT command_id
)
{
	PR_STRING string;
	LRESULT length;

	length = r_wnd_sendmessage (hwnd, ctrl_id, TB_GETBUTTONTEXT, (WPARAM)command_id, 0);

	if (length == INT_ERROR)
		return NULL;

	// TB_GETBUTTONTEXT takes no buffer size and the text may have grown since the length query
	// above: keep a safety margin and trim afterwards
	string = r_obj_createstring_ex (NULL, (length + PR_SIZE_TEXT_MARGIN) * sizeof (WCHAR));

	r_wnd_sendmessage (hwnd, ctrl_id, TB_GETBUTTONTEXT, (WPARAM)command_id, (LPARAM)string->buffer);

	r_str_trimtonullterminator (&string->sr);

	return string;
}

BOOLEAN r_toolbar_setbutton (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id,
	_In_ UINT_PTR command_id,
	_In_opt_ LPCWSTR string,
	_In_opt_ INT style,
	_In_opt_ INT state,
	_In_ INT image_id
)
{
	TBBUTTONINFOW tbi = {0};

	tbi.cbSize = sizeof (tbi);

	if (string)
	{
		tbi.dwMask |= TBIF_TEXT;

		tbi.pszText = (LPWSTR)string; // the toolbar only reads the text
	}

	if (style)
	{
		tbi.dwMask |= TBIF_STYLE;

		tbi.fsStyle = (BYTE)style;
	}

	if (state)
	{
		tbi.dwMask |= TBIF_STATE;

		tbi.fsState = (BYTE)state;
	}

	if (image_id != I_IMAGENONE)
	{
		tbi.dwMask |= TBIF_IMAGE;

		tbi.iImage = image_id;
	}

	return (r_wnd_sendmessage (hwnd, ctrl_id, TB_SETBUTTONINFO, command_id, (LPARAM)&tbi) != 0);
}

VOID r_toolbar_setstyle (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id,
	_In_opt_ ULONG ex_style
)
{
	HWND hctrl;

	hctrl = r_ctrl_getdlgitem (hwnd, ctrl_id);

	if (hctrl)
		SetWindowTheme (hctrl, L"Explorer", NULL);

	hctrl = r_toolbar_gettooltips (hwnd, ctrl_id);

	if (hctrl)
		r_ctrl_settipstyle (hctrl, FALSE);

	r_wnd_sendmessage (hwnd, ctrl_id, TB_BUTTONSTRUCTSIZE, (WPARAM)sizeof (TBBUTTON), 0);

	if (ex_style)
		r_wnd_sendmessage (hwnd, ctrl_id, TB_SETEXTENDEDSTYLE, 0, (LPARAM)ex_style);
}
