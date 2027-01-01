// rtreeview.c
// project sdk library
//
// Copyright (c) 2012-2025 Henry++

#include "routine.h"

HTREEITEM r_treeview_additem (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id,
	_In_opt_ LPWSTR string,
	_In_ INT image_id,
	_In_ INT state,
	_In_opt_ HTREEITEM hparent,
	_In_ LPARAM lparam
)
{
	TVINSERTSTRUCTW tvi = {0};

	tvi.itemex.mask = TVIF_STATE;
	tvi.itemex.state = state;
	tvi.itemex.stateMask = state;

	if (string)
	{
		tvi.itemex.mask |= TVIF_TEXT;

		tvi.itemex.pszText = string;
	}

	if (hparent)
		tvi.hParent = hparent;

	if (image_id != I_DEFAULT)
	{
		tvi.itemex.mask |= TVIF_IMAGE | TVIF_SELECTEDIMAGE;

		tvi.itemex.iImage = image_id;
		tvi.itemex.iSelectedImage = image_id;
	}

	if (lparam != I_DEFAULT)
	{
		tvi.itemex.mask |= TVIF_PARAM;

		tvi.itemex.lParam = lparam;
	}

	return (HTREEITEM)r_wnd_sendmessage (hwnd, ctrl_id, TVM_INSERTITEM, 0, (LPARAM)&tvi);
}

LPARAM r_treeview_getitemlparam (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id,
	_In_ HTREEITEM hitem
)
{
	TVITEMEX tvi = {0};

	tvi.mask = TVIF_PARAM;
	tvi.hItem = hitem;

	r_wnd_sendmessage (hwnd, ctrl_id, TVM_GETITEM, 0, (LPARAM)&tvi);

	return tvi.lParam;
}

_Ret_maybenull_
HTREEITEM r_treeview_getnextitem (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id,
	_In_opt_ HTREEITEM item_id,
	_In_opt_ ULONG retrieve_id
)
{
	// TVM_GETNEXTITEM takes the item handle itself, not a TVITEM pointer.
	return (HTREEITEM)r_wnd_sendmessage (hwnd, ctrl_id, TVM_GETNEXTITEM, retrieve_id, (LPARAM)item_id);
}

_Success_ (return)
BOOLEAN r_treeview_setitem (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id,
	_In_ HTREEITEM hitem,
	_In_opt_ LPWSTR string,
	_In_ INT image_id,
	_In_ LPARAM lparam
)
{
	TVITEMEX tvi = {0};

	tvi.hItem = hitem;

	if (string)
	{
		tvi.mask |= TVIF_TEXT;

		tvi.pszText = string;
	}

	if (image_id != I_DEFAULT)
	{
		tvi.mask |= TVIF_IMAGE | TVIF_SELECTEDIMAGE;

		tvi.iImage = image_id;
		tvi.iSelectedImage = image_id;
	}

	if (lparam != I_DEFAULT)
	{
		tvi.mask |= TVIF_PARAM;

		tvi.lParam = lparam;
	}

	return (r_wnd_sendmessage (hwnd, ctrl_id, TVM_SETITEM, 0, (LPARAM)&tvi) == TRUE);
}

VOID r_treeview_setstyle (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id,
	_In_opt_ ULONG ex_style,
	_In_opt_ ULONG height,
	_In_opt_ ULONG indent
)
{
	HWND hctrl;

	hctrl = r_ctrl_getdlgitem (hwnd, ctrl_id);

	if (hctrl)
		SetWindowTheme (hctrl, L"Explorer", NULL);

	hctrl = r_treeview_gettooltips (hwnd, ctrl_id);

	if (hctrl)
		r_ctrl_settipstyle (hctrl, FALSE);

	if (ex_style)
		r_wnd_sendmessage (hwnd, ctrl_id, TVM_SETEXTENDEDSTYLE, 0, (LPARAM)ex_style);

	if (height)
		r_wnd_sendmessage (hwnd, ctrl_id, TVM_SETITEMHEIGHT, (WPARAM)height, 0);

	if (indent)
		r_wnd_sendmessage (hwnd, ctrl_id, TVM_SETINDENT, (WPARAM)indent, 0);
}
