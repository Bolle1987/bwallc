// rlayout.c
// project sdk library
//
// Copyright (c) 2012-2025 Henry++

#include "routine.h"

VOID r_layout_initializemanager (
	_Out_ PR_LAYOUT_MANAGER layout_manager,
	_In_ HWND hwnd
)
{
	R_RECTANGLE client_rect;
	R_RECTANGLE rect;
	LONG dpi_value;

	RtlZeroMemory (layout_manager, sizeof (R_LAYOUT_MANAGER));

	dpi_value = r_dc_getwindowdpi (hwnd);

	// the manager has to stay usable even when the size queries below fail,
	// otherwise the first WM_SIZE dereferences a NULL list.
	layout_manager->root_item.hwnd = hwnd;
	layout_manager->dpi_value = dpi_value;
	layout_manager->list = r_obj_createlist (1, &r_mem_free);

	if (!r_wnd_getposition (hwnd, &rect))
		return;

	if (!r_wnd_getclientsize (hwnd, &client_rect))
		return;

	r_dc_getsizedpivalue (&rect.size, dpi_value, FALSE);
	r_dc_getsizedpivalue (&client_rect.size, dpi_value, FALSE);

	r_wnd_copyrectangle (&layout_manager->root_item.rect, &client_rect);

	layout_manager->root_item.defer_handle = NULL;
	layout_manager->root_item.parent_item = NULL;
	layout_manager->root_item.number_of_children = 0;
	layout_manager->root_item.flags = 0;

	layout_manager->original_size = rect.size;

	r_wnd_addstyle (
		hwnd,
		0,
		WS_MINIMIZEBOX | WS_MAXIMIZEBOX | WS_SIZEBOX,
		WS_MINIMIZEBOX | WS_MAXIMIZEBOX | WS_SIZEBOX,
		GWL_STYLE
	);

	r_layout_enumcontrols (layout_manager, &layout_manager->root_item, hwnd);
}

VOID r_layout_destroymanager (
	_Inout_ PR_LAYOUT_MANAGER layout_manager
)
{
	SAFE_DELETE_REFERENCE (layout_manager->list);
}

_Ret_maybenull_
PR_LAYOUT_ITEM r_layout_additem (
	_Inout_ PR_LAYOUT_MANAGER layout_manager,
	_In_ PR_LAYOUT_ITEM parent_item,
	_In_ HWND hwnd,
	_In_ ULONG flags
)
{
	PR_LAYOUT_ITEM layout_item;
	RECT rect;

	if (!GetWindowRect (hwnd, &rect))
		return NULL;

	flags |= r_layout_getcontrolflags (hwnd);

	layout_item = r_mem_allocate (sizeof (R_LAYOUT_ITEM));

	layout_item->parent_item = parent_item;
	layout_item->hwnd = hwnd;
	layout_item->flags = flags;

	MapWindowPoints (HWND_DESKTOP, parent_item->hwnd, (PPOINT)&rect, 2);

	r_wnd_recttorectangle (&layout_item->rect, &rect);

	r_dc_getsizedpivalue (&layout_item->rect.position, layout_manager->dpi_value, FALSE);
	r_dc_getsizedpivalue (&layout_item->rect.size, layout_manager->dpi_value, FALSE);

	r_wnd_copyrectangle (&layout_item->prev_rect, &layout_item->rect);

	r_layout_setitemanchor (layout_item);

	layout_item->parent_item->number_of_children += 1;

	r_obj_addlistitem (layout_manager->list, layout_item, NULL);

	return layout_item;
}

BOOL CALLBACK r_layout_enumcontrolscallback (
	_In_ HWND hwnd,
	_In_ LPARAM lparam
)
{
	PR_LAYOUT_ENUM layout_enum;
	PR_LAYOUT_ITEM layout_item;

	layout_enum = (PR_LAYOUT_ENUM)lparam;

	if (!IsWindow (hwnd) || r_wnd_ismenu (hwnd))
		return TRUE;

	// Ensure child is a direct descendent of parent (mandatory for DeferWindowPos).
	if (GetParent (hwnd) != layout_enum->root_hwnd)
		return TRUE;

	layout_item = r_layout_additem (layout_enum->layout_manager, layout_enum->layout_item, hwnd, 0);

	if (layout_item)
	{
		if (r_wnd_isdialog (hwnd))
			r_layout_enumcontrols (layout_enum->layout_manager, layout_item, hwnd);
	}

	return TRUE;
}

VOID r_layout_enumcontrols (
	_Inout_ PR_LAYOUT_MANAGER layout_manager,
	_In_ PR_LAYOUT_ITEM layout_item,
	_In_ HWND hwnd
)
{
	R_LAYOUT_ENUM layout_enum = {0};

	layout_enum.layout_manager = layout_manager;
	layout_enum.layout_item = layout_item;
	layout_enum.root_hwnd = hwnd;

	EnumChildWindows (hwnd, &r_layout_enumcontrolscallback, (LPARAM)&layout_enum);
}

ULONG r_layout_getcontrolflags (
	_In_ HWND hwnd
)
{
	PR_STRING class_name;
	ULONG flags = 0;

	class_name = r_wnd_getclassname (hwnd);

	if (!class_name)
		return 0;

	if (r_str_isequal2 (&class_name->sr, WC_STATICW, TRUE))
	{
		flags = PR_LAYOUT_FORCE_INVALIDATE;
	}
	else if (r_str_isequal2 (&class_name->sr, STATUSCLASSNAMEW, TRUE))
	{
		flags = PR_LAYOUT_SEND_NOTIFY | PR_LAYOUT_NO_ANCHOR;
	}
	else if (r_str_isequal2 (&class_name->sr, REBARCLASSNAMEW, TRUE))
	{
		flags = PR_LAYOUT_SEND_NOTIFY | PR_LAYOUT_NO_ANCHOR;
	}

	return flags;
}

BOOLEAN r_layout_resize (
	_Inout_ PR_LAYOUT_MANAGER layout_manager,
	_In_ WPARAM wparam
)
{
	PR_LAYOUT_ITEM layout_item;
	R_RECTANGLE rect;
	LONG dpi_value;

	if (wparam != SIZE_RESTORED && wparam != SIZE_MAXIMIZED)
		return FALSE;

	if (!r_wnd_getclientsize (layout_manager->root_item.hwnd, &rect))
		return FALSE;

	dpi_value = r_dc_getwindowdpi (layout_manager->root_item.hwnd);

	layout_manager->dpi_value = dpi_value;

	r_dc_getsizedpivalue (&rect.size, dpi_value, FALSE);

	r_wnd_copyrectangle (&layout_manager->root_item.prev_rect, &layout_manager->root_item.rect);
	r_wnd_copyrectangle (&layout_manager->root_item.rect, &rect);

	for (ULONG_PTR i = 0; i < r_obj_getlistsize (layout_manager->list); i++)
	{
		layout_item = r_obj_getlistitem (layout_manager->list, i);

		if (!layout_item)
			continue;

		if (layout_item->flags & PR_LAYOUT_SEND_NOTIFY)
		{
			PostMessageW (layout_item->hwnd, WM_SIZE, 0, 0);

			InvalidateRect (layout_item->hwnd, NULL, FALSE);
		}

		if (!(layout_item->flags & PR_LAYOUT_NO_ANCHOR))
			r_layout_resizeitem (layout_manager, layout_item);
	}

	for (ULONG_PTR i = 0; i < r_obj_getlistsize (layout_manager->list); i++)
	{
		layout_item = r_obj_getlistitem (layout_manager->list, i);

		if (!layout_item)
			continue;

		if (layout_item->defer_handle)
		{
			EndDeferWindowPos (layout_item->defer_handle);

			layout_item->defer_handle = NULL;
		}

		layout_item->flags &= ~PR_LAYOUT_RESIZED;

		if (layout_item->flags & PR_LAYOUT_FORCE_INVALIDATE)
			InvalidateRect (layout_item->hwnd, NULL, FALSE);
	}

	if (layout_manager->root_item.defer_handle)
	{
		EndDeferWindowPos (layout_manager->root_item.defer_handle);

		layout_manager->root_item.defer_handle = NULL;
	}

	return TRUE;
}

VOID r_layout_resizeitem (
	_Inout_ PR_LAYOUT_MANAGER layout_manager,
	_Inout_ PR_LAYOUT_ITEM layout_item
)
{
	R_RECTANGLE rectangle;
	RECT parent_rect;
	RECT prev_rect;
	RECT rect;
	HDWP defer_handle;
	LONG height;
	LONG width;
	LONG sx;
	LONG sy;

	if (layout_item->number_of_children > 0 && !layout_item->defer_handle)
		layout_item->defer_handle = BeginDeferWindowPos (layout_item->number_of_children);

	if (!layout_item->parent_item)
		return;

	// an intermediate node (an embedded child dialog) is reached once per
	// contained child control, but it must only be moved once per pass.
	if (layout_item->flags & PR_LAYOUT_RESIZED)
		return;

	layout_item->flags |= PR_LAYOUT_RESIZED;

	r_layout_resizeitem (layout_manager, layout_item->parent_item);

	r_wnd_rectangletorect (&prev_rect, &layout_item->parent_item->prev_rect);
	r_wnd_rectangletorect (&parent_rect, &layout_item->parent_item->rect);
	r_wnd_rectangletorect (&rect, &layout_item->rect);

	prev_rect.right -= layout_item->parent_item->prev_right_inset;
	parent_rect.right -= layout_item->parent_item->right_inset;

	if (layout_item->parent_item->min_height)
	{
		prev_rect.bottom = max (prev_rect.bottom, prev_rect.top + layout_item->parent_item->min_height);
		parent_rect.bottom = max (parent_rect.bottom, parent_rect.top + layout_item->parent_item->min_height);
	}

	r_wnd_copyrectangle (&layout_item->prev_rect, &layout_item->rect);

	layout_item->prev_right_inset = layout_item->right_inset;
	layout_item->right_inset = layout_item->next_right_inset;

	width = layout_item->parent_item->rect.width;
	height = layout_item->parent_item->rect.height;

	if ((layout_item->flags & PR_LAYOUT_ANCHOR_LEFT) && (layout_item->flags & PR_LAYOUT_ANCHOR_RIGHT))
	{
		rect.right += parent_rect.right - prev_rect.right;
	}
	else if (layout_item->flags & PR_LAYOUT_ANCHOR_LEFT)
	{
		// left is default
	}
	else if (layout_item->flags & PR_LAYOUT_ANCHOR_RIGHT)
	{
		rect.right += parent_rect.right - prev_rect.right;
		rect.left += parent_rect.right - prev_rect.right;
	}
	else
	{
		sx = ((parent_rect.right - parent_rect.left) / 2) - ((prev_rect.right - prev_rect.left) / 2);

		rect.right += sx;
		rect.left += sx;
	}

	if ((layout_item->flags & PR_LAYOUT_ANCHOR_TOP) && (layout_item->flags & PR_LAYOUT_ANCHOR_BOTTOM))
	{
		rect.bottom += parent_rect.bottom - prev_rect.bottom;
	}
	else if (layout_item->flags & PR_LAYOUT_ANCHOR_TOP)
	{
		// top is default
	}
	else if (layout_item->flags & PR_LAYOUT_ANCHOR_BOTTOM)
	{
		rect.bottom += parent_rect.bottom - prev_rect.bottom;
		rect.top += parent_rect.bottom - prev_rect.bottom;
	}
	else
	{
		sy = ((parent_rect.bottom - parent_rect.top) / 2) - ((prev_rect.bottom - prev_rect.top) / 2);

		rect.bottom += sy;
		rect.top += sy;
	}

	if (layout_item->flags & PR_LAYOUT_DOCK_LEFT)
		rect.left = parent_rect.left;

	if (layout_item->flags & PR_LAYOUT_DOCK_TOP)
		rect.top = parent_rect.top;

	if (layout_item->flags & PR_LAYOUT_DOCK_RIGHT)
		rect.right = parent_rect.right;

	if (layout_item->flags & PR_LAYOUT_DOCK_BOTTOM)
		rect.bottom = parent_rect.bottom;

	r_wnd_recttorectangle (&rectangle, &rect);
	r_wnd_copyrectangle (&layout_item->rect, &rectangle);

	r_dc_getsizedpivalue (&rectangle.position, layout_manager->dpi_value, TRUE);
	r_dc_getsizedpivalue (&rectangle.size, layout_manager->dpi_value, TRUE);

	if (layout_item->parent_item->min_height)
		rectangle.top -= GetScrollPos (layout_item->parent_item->hwnd, SB_VERT);

	defer_handle = DeferWindowPos (
		layout_item->parent_item->defer_handle,
		layout_item->hwnd,
		NULL,
		rectangle.left,
		rectangle.top,
		rectangle.width,
		rectangle.height,
		SWP_NOACTIVATE | SWP_NOZORDER | SWP_NOOWNERZORDER
	);

	if (defer_handle)
	{
		layout_item->parent_item->defer_handle = defer_handle;
	}
	else
	{
		// on failure the whole defer chain is already gone, so place the
		// window directly instead of silently dropping the move.
		layout_item->parent_item->defer_handle = NULL;

		SetWindowPos (
			layout_item->hwnd,
			NULL,
			rectangle.left,
			rectangle.top,
			rectangle.width,
			rectangle.height,
			SWP_NOACTIVATE | SWP_NOZORDER | SWP_NOOWNERZORDER
		);
	}
}

VOID r_layout_resizeminimumsize (
	_In_ PR_LAYOUT_MANAGER layout_manager,
	_Inout_ LPARAM lparam
)
{
	PMINMAXINFO minmax;
	R_SIZE point;

	minmax = (PMINMAXINFO)lparam;

	point = layout_manager->original_size;

	r_dc_getsizedpivalue (&point, layout_manager->dpi_value, TRUE);

	minmax->ptMinTrackSize.x = point.cx;
	minmax->ptMinTrackSize.y = point.cy;
}

VOID r_layout_setitemanchor (
	_Inout_ PR_LAYOUT_ITEM layout_item
)
{
	LONG horz_break;
	LONG vert_break;
	LONG height;
	LONG width;

	if (layout_item->flags & (PR_LAYOUT_NO_ANCHOR | PR_LAYOUT_ANCHOR_ALL))
		return;

	width = layout_item->parent_item->rect.width;
	height = layout_item->parent_item->rect.height;

	horz_break = PR_CALC_PERCENTVAL (48, width);
	vert_break = PR_CALC_PERCENTVAL (78, height);

	if (layout_item->rect.left < horz_break)
		layout_item->flags |= PR_LAYOUT_ANCHOR_LEFT;

	if (layout_item->rect.top < vert_break)
		layout_item->flags |= PR_LAYOUT_ANCHOR_TOP;

	if ((layout_item->rect.left + layout_item->rect.width) > horz_break)
		layout_item->flags |= PR_LAYOUT_ANCHOR_RIGHT;

	if ((layout_item->rect.top + layout_item->rect.height) > vert_break)
		layout_item->flags |= PR_LAYOUT_ANCHOR_BOTTOM;
}

VOID r_layout_setoriginalsize (
	_Inout_ PR_LAYOUT_MANAGER layout_manager,
	_In_ LONG width,
	_In_ LONG height
)
{
	layout_manager->original_size.cx = width;
	layout_manager->original_size.cy = height;
}

_Ret_maybenull_
static PR_LAYOUT_ITEM r_layout_finditem (
	_In_ PR_LAYOUT_MANAGER layout_manager,
	_In_ HWND hwnd
)
{
	PR_LAYOUT_ITEM layout_item;

	for (ULONG_PTR i = 0; i < r_obj_getlistsize (layout_manager->list); i++)
	{
		layout_item = r_obj_getlistitem (layout_manager->list, i);

		if (layout_item && layout_item->hwnd == hwnd)
			return layout_item;
	}

	return NULL;
}

VOID r_layout_setminheight (
	_Inout_ PR_LAYOUT_MANAGER layout_manager,
	_In_ HWND hwnd
)
{
	PR_LAYOUT_ITEM layout_item;

	layout_item = r_layout_finditem (layout_manager, hwnd);

	if (layout_item)
		layout_item->min_height = layout_item->rect.height;
}

VOID r_layout_setrightinset (
	_Inout_ PR_LAYOUT_MANAGER layout_manager,
	_In_ HWND hwnd,
	_In_ LONG right_inset
)
{
	PR_LAYOUT_ITEM layout_item;

	layout_item = r_layout_finditem (layout_manager, hwnd);

	if (layout_item)
		layout_item->next_right_inset = right_inset;
}

BOOLEAN r_layout_setwindowanchor (
	_Inout_ PR_LAYOUT_MANAGER layout_manager,
	_In_ HWND hwnd,
	_In_ ULONG anchor
)
{
	PR_LAYOUT_ITEM layout_item;

	layout_item = r_layout_finditem (layout_manager, hwnd);

	if (!layout_item)
		return FALSE;

	layout_item->flags &= ~(PR_LAYOUT_ANCHOR_ALL);
	layout_item->flags |= anchor;

	return TRUE;
}
