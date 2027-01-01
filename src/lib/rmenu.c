// rmenu.c
// project sdk library
//
// Copyright (c) 2012-2025 Henry++

#include "routine.h"

VOID r_menu_additem_ex (
	_In_ HMENU hmenu,
	_In_opt_ UINT item_id,
	_In_opt_ LPWSTR string,
	_In_opt_ UINT state
)
{
	MENUITEMINFO mii = {0};

	mii.cbSize = sizeof (mii);
	mii.fMask = MIIM_FTYPE;

	if (item_id && string)
	{
		mii.fMask |= MIIM_ID | MIIM_STRING;

		mii.fType = MF_STRING;
		mii.dwTypeData = string;
		mii.wID = item_id;

		if (state)
		{
			mii.fMask |= MIIM_STATE;

			if (state & MF_DISABLED)
				state |= MF_GRAYED;

			mii.fState = state;
		}
	}
	else
	{
		mii.fMask |= MIIM_STATE;

		mii.fType = MF_SEPARATOR;
		mii.fState = MF_GRAYED | MF_DISABLED;
	}

	InsertMenuItemW (hmenu, MAXUINT, TRUE, &mii);
}

VOID r_menu_addsubmenu (
	_In_ HMENU hmenu,
	_In_ UINT pos,
	_In_ HMENU hsubmenu,
	_In_opt_ LPWSTR string
)
{
	MENUITEMINFO mii = {0};

	mii.cbSize = sizeof (mii);
	mii.fMask = MIIM_FTYPE | MIIM_SUBMENU;
	mii.hSubMenu = hsubmenu;

	if (string)
	{
		mii.fMask |= MIIM_STRING;

		mii.dwTypeData = string;
	}

	InsertMenuItemW (hmenu, pos, TRUE, &mii);
}

VOID r_menu_checkitem (
	_In_ HMENU hmenu,
	_In_ UINT item_id_start,
	_In_opt_ UINT item_id_end,
	_In_ UINT position_flag,
	_In_ UINT check_id
)
{
	if (item_id_end)
	{
		CheckMenuRadioItem (
			hmenu,
			min (item_id_start, item_id_end),
			max (item_id_start, item_id_end),
			check_id,
			position_flag
		);
	}
	else
	{
		CheckMenuItem (
			hmenu,
			item_id_start,
			position_flag | (check_id ? MF_CHECKED : MF_UNCHECKED)
		);
	}
}

VOID r_menu_clearitems (
	_In_ HMENU hmenu
)
{
	while (DeleteMenu (hmenu, 0, MF_BYPOSITION))
		;
}

_Ret_maybenull_
PR_STRING r_menu_getitemtext (
	_In_ HMENU hmenu,
	_In_ UINT item_id,
	_In_ BOOLEAN is_byposition
)
{
	MENUITEMINFO mii = {0};
	PR_STRING string;
	ULONG length = 128;

	string = r_obj_createstring_ex (NULL, length * sizeof (WCHAR));

	mii.cbSize = sizeof (mii);
	mii.fMask = MIIM_STRING;
	mii.dwTypeData = string->buffer;
	mii.cch = length;

	if (GetMenuItemInfoW (hmenu, item_id, is_byposition, &mii))
	{
		r_str_trimtonullterminator (&string->sr);
	}
	else
	{
		r_obj_clearreference (&string);
	}

	return string;
}

VOID r_menu_setitemtext (
	_In_ HMENU hmenu,
	_In_ UINT item_id,
	_In_ BOOLEAN is_byposition,
	_In_ LPCWSTR string
)
{
	MENUITEMINFO mii = {0};

	mii.cbSize = sizeof (mii);
	mii.fMask = MIIM_STRING;
	mii.dwTypeData = (LPWSTR)string; // only read for MIIM_STRING

	SetMenuItemInfoW (hmenu, item_id, is_byposition, &mii);
}

VOID r_menu_setitemtextformat (
	_In_ HMENU hmenu,
	_In_ UINT item_id,
	_In_ BOOLEAN is_byposition,
	_In_ _Printf_format_string_ LPCWSTR format,
	...
)
{
	va_list arg_ptr;
	PR_STRING string;

	va_start (arg_ptr, format);
	string = r_format_string_v (format, arg_ptr);
	va_end (arg_ptr);

	r_menu_setitemtext (hmenu, item_id, is_byposition, string->buffer);

	r_obj_dereference (string);
}

// RemoveMenu does not destroy the popup of an entry
static VOID r_menu_reinsertitems (
	_In_ HMENU hmenu
)
{
	MENUITEMINFO mii;
	WCHAR text[256];
	INT count;

	count = GetMenuItemCount (hmenu);

	for (INT i = 0; i < count; i++)
	{
		RtlZeroMemory (&mii, sizeof (mii));

		mii.cbSize = sizeof (mii);
		mii.fMask = MIIM_FTYPE | MIIM_STATE | MIIM_ID | MIIM_SUBMENU | MIIM_CHECKMARKS | MIIM_DATA | MIIM_BITMAP | MIIM_STRING;
		mii.dwTypeData = text;
		mii.cch = RTL_NUMBER_OF (text);

		if (!GetMenuItemInfoW (hmenu, (UINT)i, TRUE, &mii))
			continue;

		if (mii.fType & MFT_SEPARATOR)
		{
			mii.fMask &= ~MIIM_STRING;
			mii.dwTypeData = NULL;
		}

		RemoveMenu (hmenu, (UINT)i, MF_BYPOSITION);
		InsertMenuItemW (hmenu, (UINT)i, TRUE, &mii);

		if (mii.hSubMenu)
			r_menu_reinsertitems (mii.hSubMenu);
	}
}

// a text set with MIIM_STRING keeps the stored size of the entry and the popup keeps its width;
// only an entry inserted anew is measured again
VOID r_menu_remeasure (
	_In_ HMENU hmenu
)
{
	HMENU hsubmenu;
	INT count;

	count = GetMenuItemCount (hmenu);

	for (INT i = 0; i < count; i++)
	{
		hsubmenu = GetSubMenu (hmenu, i);

		if (hsubmenu)
			r_menu_reinsertitems (hsubmenu);
	}
}

INT r_menu_popup (
	_In_ HMENU hmenu,
	_In_ HWND hwnd,
	_In_opt_ PPOINT point,
	_In_opt_ LPARAM context
)
{
	POINT pt;
	INT command_id;

	if (!point)
	{
		GetCursorPos (&pt);

		point = &pt;
	}

	command_id = TrackPopupMenuEx (
		hmenu,
		TPM_NONOTIFY | TPM_RETURNCMD | TPM_RIGHTBUTTON | TPM_LEFTBUTTON,
		point->x,
		point->y,
		hwnd,
		NULL
	);

	if (command_id)
		r_ctrl_sendcommand (hwnd, command_id, context);

	return command_id;
}
