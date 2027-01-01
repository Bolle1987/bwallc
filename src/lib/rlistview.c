// rlistview.c
// project sdk library
//
// Copyright (c) 2012-2025 Henry++

#include "routine.h"

INT r_listview_addcolumn (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id,
	_In_ INT column_id,
	_In_opt_ LPWSTR title,
	_In_opt_ INT width,
	_In_opt_ INT fmt
)
{
	LVCOLUMNW lvc = {0};
	LONG client_width;

	lvc.mask = LVCF_SUBITEM;
	lvc.iSubItem = column_id;

	if (title)
	{
		lvc.mask |= LVCF_TEXT;

		lvc.pszText = title;
	}

	if (width)
	{
		if (width < LVSCW_AUTOSIZE_USEHEADER)
		{
			client_width = r_ctrl_getwidth (hwnd, ctrl_id);

			if (client_width)
			{
				width = PR_CALC_PERCENTVAL (-width, client_width);
			}
			else
			{
				width = -width;
			}
		}

		lvc.mask |= LVCF_WIDTH;

		lvc.cx = width;
	}

	if (fmt)
	{
		lvc.mask |= LVCF_FMT;

		lvc.fmt = fmt;
	}

	return (INT)r_wnd_sendmessage (hwnd, ctrl_id, LVM_INSERTCOLUMN, (WPARAM)column_id, (LPARAM)&lvc);
}

INT r_listview_addgroup (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id,
	_In_ INT group_id,
	_In_opt_ LPWSTR title,
	_In_opt_ UINT align,
	_In_opt_ UINT state,
	_In_opt_ UINT state_mask
)
{
	LVGROUP lvg = {0};

	lvg.cbSize = sizeof (lvg);
	lvg.mask = LVGF_GROUPID;
	lvg.iGroupId = group_id;

	if (title)
	{
		lvg.mask |= LVGF_HEADER;

		lvg.pszHeader = title;
	}

	if (align)
	{
		lvg.mask |= LVGF_ALIGN;

		lvg.uAlign = align;
	}

	if (state || state_mask)
	{
		lvg.mask |= LVGF_STATE;

		lvg.state = state;
		lvg.stateMask = state_mask;
	}

	return (INT)r_wnd_sendmessage (hwnd, ctrl_id, LVM_INSERTGROUP, (WPARAM)group_id, (LPARAM)&lvg);
}

_Success_ (return != INT_ERROR)
INT r_listview_additem (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id,
	_In_ INT item_id,
	_In_opt_ LPWSTR string,
	_In_ INT image_id,
	_In_ INT group_id,
	_In_ LPARAM lparam
)
{
	LVITEMW lvi = {0};

	lvi.iItem = item_id;
	lvi.iSubItem = 0;

	if (string)
	{
		lvi.mask |= LVIF_TEXT;

		lvi.pszText = string;
	}

	if (image_id != I_DEFAULT)
	{
		lvi.mask |= LVIF_IMAGE;

		lvi.iImage = image_id;
	}

	if (group_id != I_DEFAULT)
	{
		lvi.mask |= LVIF_GROUPID;

		lvi.iGroupId = group_id;
	}

	if (lparam != I_DEFAULT)
	{
		lvi.mask |= LVIF_PARAM;

		lvi.lParam = lparam;
	}

	return (INT)r_wnd_sendmessage (hwnd, ctrl_id, LVM_INSERTITEM, 0, (LPARAM)&lvi);
}

VOID r_listview_deleteallcolumns (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id
)
{
	INT column_count;

	column_count = r_listview_getcolumncount (hwnd, ctrl_id);

	if (!column_count)
		return;

	for (INT i = column_count; i >= 0; i--)
		r_wnd_sendmessage (hwnd, ctrl_id, LVM_DELETECOLUMN, (WPARAM)i, 0);
}

_Success_ (return != INT_ERROR)
INT r_listview_finditem (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id,
	_In_ INT start_pos,
	_In_ LPARAM lparam
)
{
	LVFINDINFOW lvfi = {0};

	lvfi.flags = LVFI_PARAM;
	lvfi.lParam = lparam;

	return (INT)r_wnd_sendmessage (hwnd, ctrl_id, LVM_FINDITEM, (WPARAM)start_pos, (LPARAM)&lvfi);
}

INT r_listview_getcolumncount (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id
)
{
	HWND hhdr;

	hhdr = r_listview_getheader (hwnd, ctrl_id);

	if (!hhdr)
		return 0;

	return (INT)r_wnd_sendmessage (hhdr, 0, HDM_GETITEMCOUNT, 0, 0);
}

_Ret_maybenull_
PR_STRING r_listview_getcolumntext (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id,
	_In_ INT column_id
)
{
	LVCOLUMNW lvc = {0};
	PR_STRING string;
	ULONG allocated_count = 256;

	string = r_obj_createstring_ex (NULL, allocated_count * sizeof (WCHAR));

	lvc.mask = LVCF_TEXT;

	lvc.pszText = string->buffer;
	lvc.cchTextMax = (INT)allocated_count + 1;

	if (!(INT)r_wnd_sendmessage (hwnd, ctrl_id, LVM_GETCOLUMN, (WPARAM)column_id, (LPARAM)&lvc))
	{
		r_obj_dereference (string);

		return NULL;
	}

	r_str_trimtonullterminator (&string->sr);

	if (!r_obj_isstringempty2 (string))
		return string;

	r_obj_dereference (string);

	return NULL;
}

INT r_listview_getitemcheckedcount (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id
)
{
	INT checks_count = 0;
	INT total_count;

	total_count = r_listview_getitemcount (hwnd, ctrl_id);

	for (INT i = 0; i < total_count; i++)
	{
		if (r_listview_isitemchecked (hwnd, ctrl_id, i))
			checks_count += 1;
	}

	return checks_count;
}

INT r_listview_getitemgroup (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id,
	_In_ INT item_id
)
{
	LVITEMW lvi = {0};

	lvi.mask = LVIF_GROUPID;
	lvi.iItem = item_id;

	r_wnd_sendmessage (hwnd, ctrl_id, LVM_GETITEM, 0, (LPARAM)&lvi);

	return lvi.iGroupId;
}

INT r_listview_getgroupatheader (
	_In_ HWND hlistview,
	_In_ LPPOINT point
)
{
	LVHITTESTINFO lvht = {0};
	LVGROUP lvg;
	RECT header_rect;
	RECT group_rect;
	INT count;

	lvht.pt = *point;

	// wparam -1: the extended flags of the hit
	SendMessageW (hlistview, LVM_HITTEST, (WPARAM)-1, (LPARAM)&lvht);

	if (!(lvht.flags & LVHT_EX_GROUP_HEADER))
		return INT_ERROR;

	// The hit test does not name the group, so by the rects of the headers. An empty group is not
	// shown but still reports the header rect of the next shown group; its group rect has no
	// height, which tells it apart.
	count = (INT)SendMessageW (hlistview, LVM_GETGROUPCOUNT, 0, 0);

	for (INT i = 0; i < count; i++)
	{
		RtlZeroMemory (&lvg, sizeof (lvg));

		lvg.cbSize = sizeof (lvg);
		lvg.mask = LVGF_GROUPID | LVGF_STATE;
		lvg.stateMask = LVGS_HIDDEN;

		if (!SendMessageW (hlistview, LVM_GETGROUPINFOBYINDEX, (WPARAM)i, (LPARAM)&lvg) || (lvg.state & LVGS_HIDDEN))
			continue;

		header_rect.top = LVGGR_HEADER;
		group_rect.top = LVGGR_GROUP;

		if (!SendMessageW (hlistview, LVM_GETGROUPRECT, (WPARAM)lvg.iGroupId, (LPARAM)&header_rect) || !PtInRect (&header_rect, *point))
			continue;

		if (!SendMessageW (hlistview, LVM_GETGROUPRECT, (WPARAM)lvg.iGroupId, (LPARAM)&group_rect) || group_rect.bottom <= group_rect.top)
			continue;

		return lvg.iGroupId;
	}

	return INT_ERROR;
}

INT r_listview_getkeyboardmenuitem (
	_In_ HWND hlistview,
	_Out_ LPPOINT point
)
{
	RECT rect;
	INT item_id;

	point->x = 0;
	point->y = 0;

	item_id = (INT)SendMessageW (hlistview, LVM_GETNEXTITEM, (WPARAM)-1, LVNI_FOCUSED | LVNI_SELECTED);

	if (item_id == INT_ERROR)
		item_id = (INT)SendMessageW (hlistview, LVM_GETNEXTITEM, (WPARAM)-1, LVNI_SELECTED);

	if (item_id != INT_ERROR)
	{
		SendMessageW (hlistview, LVM_ENSUREVISIBLE, (WPARAM)item_id, FALSE);

		rect.left = LVIR_LABEL;

		if (SendMessageW (hlistview, LVM_GETITEMRECT, (WPARAM)item_id, (LPARAM)&rect))
		{
			point->x = rect.left;
			point->y = rect.bottom;
		}
	}

	ClientToScreen (hlistview, point);

	return item_id;
}

PR_ARRAY r_listview_getrowsinview (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id
)
{
	LVGROUP lvg;
	PR_ARRAY rows;
	PINT groups;
	INT item_count;
	INT group_count;

	item_count = r_listview_getitemcount (hwnd, ctrl_id);

	rows = r_obj_createarray (sizeof (INT), (ULONG_PTR)max (item_count, 1), NULL);

	if (!r_listview_isgroupviewenabled (hwnd, ctrl_id))
	{
		for (INT i = 0; i < item_count; i++)
			r_obj_addarrayitem (rows, &i, NULL);

		return rows;
	}

	if (!item_count)
		return rows;

	groups = r_mem_allocate ((ULONG_PTR)item_count * sizeof (INT));

	for (INT i = 0; i < item_count; i++)
		groups[i] = r_listview_getitemgroup (hwnd, ctrl_id, i);

	// the groups show in the order of their indices, the rows of a group in the order of theirs
	group_count = (INT)r_wnd_sendmessage (hwnd, ctrl_id, LVM_GETGROUPCOUNT, 0, 0);

	for (INT i = 0; i < group_count; i++)
	{
		RtlZeroMemory (&lvg, sizeof (lvg));

		lvg.cbSize = sizeof (lvg);
		lvg.mask = LVGF_GROUPID | LVGF_STATE;
		lvg.stateMask = LVGS_HIDDEN | LVGS_COLLAPSED;

		if (!r_wnd_sendmessage (hwnd, ctrl_id, LVM_GETGROUPINFOBYINDEX, (WPARAM)i, (LPARAM)&lvg) || (lvg.state & (LVGS_HIDDEN | LVGS_COLLAPSED)))
			continue;

		for (INT j = 0; j < item_count; j++)
		{
			if (groups[j] == lvg.iGroupId)
				r_obj_addarrayitem (rows, &j, NULL);
		}
	}

	r_mem_free (groups);

	return rows;
}

BOOLEAN r_listview_getrowafterdelete (
	_In_reads_ (count) const BOOLEAN *is_deleted,
	_In_ INT count,
	_Out_ PINT position
)
{
	*position = INT_ERROR;

	for (INT i = count - 1; i >= 0; i--)
	{
		if (!is_deleted[i])
			continue;

		if (i + 1 < count)
			*position = i + 1;

		return TRUE;
	}

	return FALSE;
}

LPARAM r_listview_getitemlparam (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id,
	_In_ INT item_id
)
{
	LVITEMW lvi = {0};

	lvi.mask = LVIF_PARAM;
	lvi.iItem = item_id;

	r_wnd_sendmessage (hwnd, ctrl_id, LVM_GETITEM, 0, (LPARAM)&lvi);

	return lvi.lParam;
}

_Ret_maybenull_
PR_STRING r_listview_getitemtext (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id,
	_In_ INT item_id,
	_In_ INT subitem_id
)
{
	LVITEMW lvi = {0};
	PR_STRING string = NULL;
	ULONG allocated_count = 0xFF;
	ULONG count = allocated_count;

	while (count >= allocated_count)
	{
		allocated_count *= 2;

		r_obj_movereference (&string, r_obj_createstring_ex (NULL, allocated_count * sizeof (WCHAR)));

		lvi.iSubItem = subitem_id;
		lvi.pszText = string->buffer;
		lvi.cchTextMax = (INT)allocated_count + 1;

		count = (ULONG)r_wnd_sendmessage (hwnd, ctrl_id, LVM_GETITEMTEXT, (WPARAM)item_id, (LPARAM)&lvi);
	}

	r_str_trimtonullterminator (&string->sr);

	if (!r_obj_isstringempty2 (string))
		return string;

	r_obj_dereference (string);

	return NULL;
}

BOOLEAN r_listview_setcolumn (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id,
	_In_ INT column_id,
	_In_opt_ LPWSTR string,
	_In_opt_ INT width
)
{
	LVCOLUMNW lvc = {0};
	LONG client_width;

	if (!string && !width)
		return FALSE;

	if (string)
	{
		lvc.mask |= LVCF_TEXT;

		lvc.pszText = string;
	}

	if (width)
	{
		if (width < LVSCW_AUTOSIZE_USEHEADER)
		{
			client_width = r_ctrl_getwidth (hwnd, ctrl_id);

			if (client_width)
			{
				width = (INT)PR_CALC_PERCENTVAL (-width, client_width);
			}
			else
			{
				width = -width;
			}
		}

		lvc.mask |= LVCF_WIDTH;

		lvc.cx = width;
	}

	return (r_wnd_sendmessage (hwnd, ctrl_id, LVM_SETCOLUMN, (WPARAM)column_id, (LPARAM)&lvc) == TRUE);
}

BOOLEAN r_listview_setcolumnsortindex (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id,
	_In_ INT column_id,
	_In_ INT arrow
)
{
	HDITEMW hdi = {0};
	HWND hheader;

	hheader = r_listview_getheader (hwnd, ctrl_id);

	if (!hheader)
		return FALSE;

	hdi.mask = HDI_FORMAT;

	if (!r_wnd_sendmessage (hheader, 0, HDM_GETITEM, (WPARAM)column_id, (LPARAM)&hdi))
		return FALSE;

	if (arrow == 1)
	{
		hdi.fmt = (hdi.fmt & ~HDF_SORTDOWN) | HDF_SORTUP;
	}
	else if (arrow == -1)
	{
		hdi.fmt = (hdi.fmt & ~HDF_SORTUP) | HDF_SORTDOWN;
	}
	else
	{
		hdi.fmt = hdi.fmt & ~(HDF_SORTDOWN | HDF_SORTUP);
	}

	return (r_wnd_sendmessage (hheader, 0, HDM_SETITEM, (WPARAM)column_id, (LPARAM)&hdi) != 0);
}

_Success_ (return)
BOOLEAN r_listview_setitem (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id,
	_In_ INT item_id,
	_In_ INT subitem_id,
	_In_opt_ LPWSTR string,
	_In_ INT image_id,
	_In_ INT group_id,
	_In_ LPARAM lparam
)
{
	LVITEMW lvi = {0};

	lvi.iItem = item_id;
	lvi.iSubItem = subitem_id;

	if (string)
	{
		lvi.mask |= LVIF_TEXT;

		lvi.pszText = string;
	}

	if (subitem_id == 0)
	{
		if (image_id != I_DEFAULT)
		{
			lvi.mask |= LVIF_IMAGE;

			lvi.iImage = image_id;
		}

		if (group_id != I_DEFAULT)
		{
			lvi.mask |= LVIF_GROUPID;

			lvi.iGroupId = group_id;
		}

		if (lparam != I_DEFAULT)
		{
			lvi.mask |= LVIF_PARAM;

			lvi.lParam = lparam;
		}
	}

	return (r_wnd_sendmessage (hwnd, ctrl_id, LVM_SETITEM, 0, (LPARAM)&lvi) == TRUE);
}

BOOLEAN r_listview_setitemstate (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id,
	_In_ INT item_id,
	_In_ ULONG state,
	_In_opt_ ULONG state_mask
)
{
	LVITEMW lvi = {0};

	lvi.state = state;
	lvi.stateMask = state_mask;

	return (r_wnd_sendmessage (hwnd, ctrl_id, LVM_SETITEMSTATE, (WPARAM)item_id, (LPARAM)&lvi) == TRUE);
}

VOID r_listview_setitemvisible (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id,
	_In_ INT item_id
)
{
	r_listview_setitemstate (hwnd, ctrl_id, INT_ERROR, 0, LVIS_SELECTED | LVIS_FOCUSED);

	r_listview_setitemstate (hwnd, ctrl_id, item_id, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);

	r_listview_ensurevisible (hwnd, ctrl_id, item_id);
}

_Success_ (return != INT_ERROR)
INT r_listview_setgroup (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id,
	_In_ INT group_id,
	_In_opt_ LPWSTR title,
	_In_opt_ UINT state,
	_In_opt_ UINT state_mask
)
{
	LVGROUP lvg = {0};

	lvg.cbSize = sizeof (lvg);

	if (title)
	{
		lvg.mask |= LVGF_HEADER;
		lvg.pszHeader = title;
	}

	if (state || state_mask)
	{
		lvg.mask |= LVGF_STATE;
		lvg.state = state;
		lvg.stateMask = state_mask;
	}

	return (LONG)r_wnd_sendmessage (hwnd, ctrl_id, LVM_SETGROUPINFO, (WPARAM)group_id, (LPARAM)&lvg);
}

// A visible info tip freezes the list's hot tracking: while it is up, hot row and LVM_HITTEST
// stay on the row the tip belongs to, wherever the cursor goes, until TTDT_AUTOPOP ends the tip.
// Waiting until the cursor reaches the tip is not enough, because the tip starts about one
// cursor height below the resting point (most of a row at 100 % scaling). So the tip is taken
// down as soon as the cursor leaves the tip's row. That row is the hot row, compared by geometry
// (LVM_GETITEMRECT) because the hit test is what the tip distorts; without a hot row the tip's
// own window rect is the limit. SetWindowSubclass chains with the theme's GWLP_WNDPROC subclass.
// The pop counter (LISTVIEW_TIP_PROP_POPS) is only read by the sandbox test TooltipHover.
#define LISTVIEW_TIP_SUBCLASS_ID 0x7469 // 'ti'
#define LISTVIEW_TIP_PROP_POPS L"bwall.lvtip.pops"
#define LISTVIEW_TIP_PROP_ROW L"bwall.lvtip.row" // row under the cursor + 1, 0 = none

static LRESULT CALLBACK r_listview_tipsubclassproc (
	_In_ HWND hwnd,
	_In_ UINT msg,
	_In_ WPARAM wparam,
	_In_ LPARAM lparam,
	_In_ UINT_PTR subclass_id,
	_In_ DWORD_PTR ref_data
)
{
	switch (msg)
	{
		case WM_MOUSEMOVE:
		{
			POINT pt;
			RECT rect;
			HWND htip;
			INT item_id;

			htip = (HWND)SendMessageW (hwnd, LVM_GETTOOLTIPS, 0, 0);

			if (!htip)
				break;

			pt.x = GET_X_LPARAM (lparam);
			pt.y = GET_Y_LPARAM (lparam);

			if (!IsWindowVisible (htip))
			{
				LVHITTESTINFO lvht = {0};

				// the whole list is one tool to the tip, so its delay would run only once from
				// entering the list, and a cursor sweeping across rows would get a tip without
				// resting anywhere. Each new row restarts the delay (deactivating drops the tip's
				// timers). With the tip up the hit test is distorted, but then the row check
				// below takes over.
				lvht.pt = pt;

				item_id = (INT)SendMessageW (hwnd, LVM_HITTEST, 0, (LPARAM)&lvht);

				if ((ULONG_PTR)GetPropW (hwnd, LISTVIEW_TIP_PROP_ROW) != (ULONG_PTR)(item_id + 1))
				{
					SetPropW (hwnd, LISTVIEW_TIP_PROP_ROW, (HANDLE)(ULONG_PTR)(item_id + 1));

					SendMessageW (htip, TTM_ACTIVATE, FALSE, 0);
					SendMessageW (htip, TTM_ACTIVATE, TRUE, 0);
				}

				break;
			}

			item_id = (INT)SendMessageW (hwnd, LVM_GETHOTITEM, 0, 0);

			rect.left = LVIR_BOUNDS;

			if (item_id >= 0 && SendMessageW (hwnd, LVM_GETITEMRECT, (WPARAM)item_id, (LPARAM)&rect))
			{
				if (PtInRect (&rect, pt))
					break; // still on the tip's row
			}
			else
			{
				if (!GetWindowRect (htip, &rect))
					break;

				ClientToScreen (hwnd, &pt);

				if (!PtInRect (&rect, pt))
					break;
			}

			// taken down before the list handles the move, so it sets the new hot row right away
			SendMessageW (htip, TTM_POP, 0, 0);

			// the list moves its hot row on only when the cursor really moves; after scrolling under
			// a resting cursor the tip would come back for the old row and go again, over and over
			{
				LVHITTESTINFO lvht = {0};

				lvht.pt.x = GET_X_LPARAM (lparam);
				lvht.pt.y = GET_Y_LPARAM (lparam);

				item_id = (INT)SendMessageW (hwnd, LVM_HITTEST, 0, (LPARAM)&lvht);

				SendMessageW (hwnd, LVM_SETHOTITEM, (WPARAM)item_id, 0);
			}

			SetPropW (hwnd, LISTVIEW_TIP_PROP_POPS, (HANDLE)((ULONG_PTR)GetPropW (hwnd, LISTVIEW_TIP_PROP_POPS) + 1));

			break;
		}

		case WM_MOUSEWHEEL:
		{
			// a wheel scroll under a resting cursor: the tip of the old row goes at once and the row
			// now under the cursor becomes the hot row, so the tip comes once, after its delay, for
			// that row instead of staying up for the old one and coming back when the scroll stops
			LVHITTESTINFO lvht = {0};
			LRESULT result;
			HWND htip;
			INT item_id;

			result = DefSubclassProc (hwnd, msg, wparam, lparam);

			htip = (HWND)SendMessageW (hwnd, LVM_GETTOOLTIPS, 0, 0);

			if (!htip || !GetCursorPos (&lvht.pt) || !ScreenToClient (hwnd, &lvht.pt))
				return result;

			if (IsWindowVisible (htip))
			{
				SendMessageW (htip, TTM_POP, 0, 0);
				SetPropW (hwnd, LISTVIEW_TIP_PROP_POPS, (HANDLE)((ULONG_PTR)GetPropW (hwnd, LISTVIEW_TIP_PROP_POPS) + 1));
			}

			item_id = (INT)SendMessageW (hwnd, LVM_HITTEST, 0, (LPARAM)&lvht);

			SendMessageW (hwnd, LVM_SETHOTITEM, (WPARAM)item_id, 0);

			// start the delay again even on the same row: the scroll moved the content under it
			SetPropW (hwnd, LISTVIEW_TIP_PROP_ROW, (HANDLE)(ULONG_PTR)(item_id + 1));

			SendMessageW (htip, TTM_ACTIVATE, FALSE, 0);
			SendMessageW (htip, TTM_ACTIVATE, TRUE, 0);

			return result;
		}

		case WM_NCDESTROY:
		{
			RemovePropW (hwnd, LISTVIEW_TIP_PROP_POPS);
			RemovePropW (hwnd, LISTVIEW_TIP_PROP_ROW);

			RemoveWindowSubclass (hwnd, &r_listview_tipsubclassproc, subclass_id);

			break;
		}
	}

	return DefSubclassProc (hwnd, msg, wparam, lparam);
}

// A click on the header of a collapsible group folds it in or out. The own group headers
// (theme_controls.c theme_drawlistviewgroup) draw the chevron on the left and paint over the collapse
// button of Windows on the right, so the list alone would only select the rows of the group.
// High contrast draws Windows' own header and keeps its own clicks.
#define LISTVIEW_GROUP_SUBCLASS_ID 0x6772 // 'gr'
#define LISTVIEW_GROUP_PROP_DOWN L"r_groupdown" // set while a header click is held back from the list

static LRESULT CALLBACK r_listview_groupsubclassproc (
	_In_ HWND hwnd,
	_In_ UINT msg,
	_In_ WPARAM wparam,
	_In_ LPARAM lparam,
	_In_ UINT_PTR subclass_id,
	_In_ DWORD_PTR ref_data
)
{
	UNREFERENCED_PARAMETER (ref_data);

	switch (msg)
	{
		case WM_LBUTTONDOWN:
		case WM_LBUTTONDBLCLK:
		{
			LVGROUP lvg = {0};
			POINT point;
			UINT state;
			INT group_id;

			if (r_theme_ishighcontrast ())
				break;

			point.x = GET_X_LPARAM (lparam);
			point.y = GET_Y_LPARAM (lparam);

			group_id = r_listview_getgroupatheader (hwnd, &point);

			if (group_id == INT_ERROR)
				break;

			state = (UINT)SendMessageW (hwnd, LVM_GETGROUPSTATE, (WPARAM)group_id, (LPARAM)(LVGS_COLLAPSIBLE | LVGS_COLLAPSED));

			if (!(state & LVGS_COLLAPSIBLE))
				break;

			lvg.cbSize = sizeof (lvg);
			lvg.mask = LVGF_STATE;
			lvg.stateMask = LVGS_COLLAPSED;
			lvg.state = (state & LVGS_COLLAPSED) ^ LVGS_COLLAPSED;

			SendMessageW (hwnd, LVM_SETGROUPINFO, (WPARAM)group_id, (LPARAM)&lvg);

			// the list never sees the click: it selects the rows of the group on the release,
			// so that is held back as well (WM_LBUTTONUP)
			SetPropW (hwnd, LISTVIEW_GROUP_PROP_DOWN, (HANDLE)1);

			return 0;
		}

		case WM_LBUTTONUP:
		{
			if (RemovePropW (hwnd, LISTVIEW_GROUP_PROP_DOWN))
				return 0;

			break;
		}

		case WM_NCDESTROY:
		{
			RemovePropW (hwnd, LISTVIEW_GROUP_PROP_DOWN);
			RemoveWindowSubclass (hwnd, &r_listview_groupsubclassproc, subclass_id);
			break;
		}
	}

	return DefSubclassProc (hwnd, msg, wparam, lparam);
}

VOID r_listview_setstyle (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id,
	_In_opt_ LONG_PTR ex_style,
	_In_ BOOL is_groupview
)
{
	HWND hctrl;

	hctrl = r_ctrl_getdlgitem (hwnd, ctrl_id);

	if (hctrl)
	{
		SetWindowTheme (hctrl, L"Explorer", NULL);

		// setstyle runs again on theme/option changes; SetWindowSubclass with the same id only
		// updates the existing entry, so the list is never hooked twice
		SetWindowSubclass (hctrl, &r_listview_tipsubclassproc, LISTVIEW_TIP_SUBCLASS_ID, 0);
		SetWindowSubclass (hctrl, &r_listview_groupsubclassproc, LISTVIEW_GROUP_SUBCLASS_ID, 0);
	}

	hctrl = r_listview_gettooltips (hwnd, ctrl_id);

	if (hctrl)
		r_ctrl_settipstyle (hctrl, FALSE);

	if (ex_style)
		r_wnd_sendmessage (hwnd, ctrl_id, LVM_SETEXTENDEDLISTVIEWSTYLE, 0, (LPARAM)ex_style);

	r_wnd_sendmessage (hwnd, ctrl_id, LVM_ENABLEGROUPVIEW, (WPARAM)is_groupview, 0);

	// the tip waits a moment before showing instead of popping up on every row the mouse
	// merely passes over (a visible tip also freezes hot tracking, see r_listview_tipsubclassproc)
	hctrl = r_listview_gettooltips (hwnd, ctrl_id); // again, the style change may have created it

	if (hctrl)
	{
		r_wnd_sendmessage (hctrl, 0, TTM_SETDELAYTIME, TTDT_INITIAL, 400);
		r_wnd_sendmessage (hctrl, 0, TTM_SETDELAYTIME, TTDT_RESHOW, 200);
	}
}
