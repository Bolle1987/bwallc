// Copyright (c) 2027 Bolle - https://github.com/Bolle1987

#include "lib/routine.h"
#include "ui/options/options_scroll.h"
#include "res/resource.h"
#include "ui/options/options_frame.h"

// a page: its size in dialog units as its template has it
#define OPTIONS_SCROLL_PROP_WIDTH L"bwall_dlu_cx"
#define OPTIONS_SCROLL_PROP_HEIGHT L"bwall_dlu_cy"
#define OPTIONS_SCROLL_PROP_WHEEL_REMAINDER L"bwall_wheel_remainder"

// the window: the width added for a scroll bar, the dpi it was measured at and the monitor the
// height was fitted to
#define OPTIONS_SCROLL_PROP_BAR L"bwall_bar_cx"
#define OPTIONS_SCROLL_PROP_BARDPI L"bwall_bar_dpi"
#define OPTIONS_SCROLL_PROP_MONITOR L"bwall_monitor"

#define OPTIONS_SCROLL_WHEEL_SUBCLASS_ID 0x5357

// a step of the arrows and of one line of the wheel: a row of check boxes, dialog units
#define OPTIONS_SCROLL_LINE 12

// the room kept in view above a control that takes the focus (the title of its card) and below
// it, dialog units
#define OPTIONS_SCROLL_MARGIN_ABOVE 18
#define OPTIONS_SCROLL_MARGIN_BELOW 8

static HWINEVENTHOOK s_options_scroll_focushook = NULL;
static LONG s_options_scroll_focususers = 0;

static LONG options_scroll_dluheight (
	_In_ HWND hwnd,
	_In_ LONG height
)
{
	RECT rect = {0, 0, 0, height};

	MapDialogRect (hwnd, &rect);

	return rect.bottom;
}

static VOID options_scroll_rectinparent (
	_In_ HWND hwnd,
	_In_ HWND hparent,
	_Out_ PRECT rect
)
{
	if (!GetWindowRect (hwnd, rect))
	{
		SetRectEmpty (rect);

		return;
	}

	MapWindowPoints (HWND_DESKTOP, hparent, (PPOINT)rect, 2);
}

static LRESULT CALLBACK options_scroll_wheel_subclassproc (
	_In_ HWND hwnd,
	_In_ UINT msg,
	_In_ WPARAM wparam,
	_In_ LPARAM lparam,
	_In_ UINT_PTR subclass_id,
	_In_ DWORD_PTR ref_data
);

static BOOL CALLBACK options_scroll_enumchildwindows (
	_In_ HWND hwnd,
	_In_ LPARAM context
)
{
	PR_STRING class_name;
	LONG_PTR style;

	UNREFERENCED_PARAMETER (context);

	class_name = r_wnd_getclassname (hwnd);

	if (!class_name)
		return TRUE;

	if (r_str_isequal2 (&class_name->sr, WC_COMBOBOX, TRUE) || r_str_isequal2 (&class_name->sr, TRACKBAR_CLASS, TRUE))
		SetWindowSubclass (hwnd, &options_scroll_wheel_subclassproc, OPTIONS_SCROLL_WHEEL_SUBCLASS_ID, FALSE);

	// a multi-line edit takes the wheel even with nothing to scroll
	if (r_str_isequal2 (&class_name->sr, WC_EDITW, TRUE))
	{
		style = r_wnd_getstyle (hwnd, GWL_STYLE);

		if ((style & ES_MULTILINE) && !(style & WS_VSCROLL))
			SetWindowSubclass (hwnd, &options_scroll_wheel_subclassproc, OPTIONS_SCROLL_WHEEL_SUBCLASS_ID, TRUE);
	}

	r_obj_dereference (class_name);

	return TRUE;
}

VOID options_scroll_remember (
	_In_ HWND hpage
)
{
	RECT rect_unit = {0, 0, 1000, 1000};
	RECT rect;

	if (!GetClientRect (hpage, &rect))
		return;

	MapDialogRect (hpage, &rect_unit);

	rect_unit.right = max (rect_unit.right, 1);
	rect_unit.bottom = max (rect_unit.bottom, 1);

	SetPropW (hpage, OPTIONS_SCROLL_PROP_WIDTH, (HANDLE)(ULONG_PTR)(((LONG64)rect.right * 1000 + rect_unit.right / 2) / rect_unit.right));
	SetPropW (hpage, OPTIONS_SCROLL_PROP_HEIGHT, (HANDLE)(ULONG_PTR)(((LONG64)rect.bottom * 1000 + rect_unit.bottom / 2) / rect_unit.bottom));

	EnumChildWindows (hpage, &options_scroll_enumchildwindows, 0);
}

VOID options_scroll_forget (
	_In_ HWND hpage
)
{
	RemovePropW (hpage, OPTIONS_SCROLL_PROP_WIDTH);
	RemovePropW (hpage, OPTIONS_SCROLL_PROP_HEIGHT);
	RemovePropW (hpage, OPTIONS_SCROLL_PROP_WHEEL_REMAINDER);
}

BOOLEAN options_scroll_isscrolling (
	_In_ HWND hpage
)
{
	return !!(r_wnd_getstyle (hpage, GWL_STYLE) & WS_VSCROLL);
}

static VOID options_scroll_getinfo (
	_In_ HWND hpage,
	_Out_ LPSCROLLINFO info
)
{
	RtlZeroMemory (info, sizeof (SCROLLINFO));

	info->cbSize = sizeof (SCROLLINFO);
	info->fMask = SIF_ALL;

	GetScrollInfo (hpage, SB_VERT, info);
}

LONG options_scroll_getposition (
	_In_ HWND hpage
)
{
	SCROLLINFO info;

	if (!options_scroll_isscrolling (hpage))
		return 0;

	options_scroll_getinfo (hpage, &info);

	return info.nPos;
}

// the controls of the page moved by delta pixels upwards; without a rectangle every child moves,
// also those out of view
static VOID options_scroll_movecontrols (
	_In_ HWND hpage,
	_In_ LONG delta
)
{
	RECT rect;

	if (!delta)
		return;

	// nothing to scroll on the screen
	if (!IsWindowVisible (hpage))
	{
		for (HWND hctrl = GetWindow (hpage, GW_CHILD); hctrl; hctrl = GetWindow (hctrl, GW_HWNDNEXT))
		{
			options_scroll_rectinparent (hctrl, hpage, &rect);

			SetWindowPos (hctrl, NULL, rect.left, rect.top - delta, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
		}

		return;
	}

	ScrollWindowEx (hpage, 0, -delta, NULL, NULL, NULL, NULL, SW_SCROLLCHILDREN | SW_INVALIDATE | SW_ERASE);

	UpdateWindow (hpage);
}

static VOID options_scroll_scrollto (
	_In_ HWND hpage,
	_In_ LONG target
)
{
	SCROLLINFO info;
	LONG most;
	LONG delta;

	if (!options_scroll_isscrolling (hpage))
		return;

	options_scroll_getinfo (hpage, &info);

	most = max (info.nMax - (LONG)info.nPage + 1, 0);
	target = min (max (target, 0), most);
	delta = target - info.nPos;

	if (!delta)
		return;

	info.fMask = SIF_POS;
	info.nPos = target;

	SetScrollInfo (hpage, SB_VERT, &info, TRUE);

	options_scroll_movecontrols (hpage, delta);
}

VOID options_scroll_reset (
	_In_ HWND hpage
)
{
	options_scroll_scrollto (hpage, 0);
}

VOID options_scroll_onscroll (
	_In_ HWND hpage,
	_In_ WPARAM wparam
)
{
	SCROLLINFO info;
	LONG line;
	LONG target;

	options_scroll_getinfo (hpage, &info);

	line = options_scroll_dluheight (hpage, OPTIONS_SCROLL_LINE);

	switch (LOWORD (wparam))
	{
		case SB_LINEUP:
		{
			target = info.nPos - line;
			break;
		}

		case SB_LINEDOWN:
		{
			target = info.nPos + line;
			break;
		}

		case SB_PAGEUP:
		{
			target = info.nPos - (LONG)info.nPage;
			break;
		}

		case SB_PAGEDOWN:
		{
			target = info.nPos + (LONG)info.nPage;
			break;
		}

		case SB_THUMBTRACK:
		case SB_THUMBPOSITION:
		{
			target = info.nTrackPos;
			break;
		}

		case SB_TOP:
		{
			target = 0;
			break;
		}

		case SB_BOTTOM:
		{
			target = LONG_MAX;
			break;
		}

		default:
		{
			return;
		}
	}

	options_scroll_scrollto (hpage, target);
}

BOOLEAN options_scroll_onwheel (
	_In_ HWND hpage,
	_In_ WPARAM wparam
)
{
	SCROLLINFO info;
	UINT lines = 3;
	LONG delta;
	LONG step;
	LONG distance;

	if (!options_scroll_isscrolling (hpage))
		return FALSE;

	delta = GET_WHEEL_DELTA_WPARAM (wparam);

	SystemParametersInfoW (SPI_GETWHEELSCROLLLINES, 0, &lines, 0);

	// "One screen at a time" in the mouse settings
	if (lines == WHEEL_PAGESCROLL)
	{
		options_scroll_getinfo (hpage, &info);

		step = (LONG)info.nPage;
	}
	else
	{
		step = (LONG)lines * options_scroll_dluheight (hpage, OPTIONS_SCROLL_LINE);
	}

	distance = delta * step;

	if (distance % WHEEL_DELTA)
	{
		distance += PtrToLong (RemovePropW (hpage, OPTIONS_SCROLL_PROP_WHEEL_REMAINDER));

		if (distance % WHEEL_DELTA)
			SetPropW (hpage, OPTIONS_SCROLL_PROP_WHEEL_REMAINDER, LongToPtr (distance % WHEEL_DELTA));
	}

	options_scroll_scrollto (hpage, options_scroll_getposition (hpage) - distance / WHEEL_DELTA);

	return TRUE;
}

BOOLEAN options_scroll_onmessage (
	_In_ HWND hpage,
	_In_ UINT msg,
	_In_ WPARAM wparam,
	_In_ LPARAM lparam
)
{
	switch (msg)
	{
		case WM_VSCROLL:
		{
			// otherwise the bar of a control
			if (lparam)
				return FALSE;

			options_scroll_onscroll (hpage, wparam);

			return TRUE;
		}

		case WM_MOUSEWHEEL:
		{
			if (!options_scroll_onwheel (hpage, wparam))
				return FALSE;

			SetWindowLongPtrW (hpage, DWLP_MSGRESULT, 0);

			return TRUE;
		}

		case WM_DPICHANGED_BEFOREPARENT:
		{
			options_scroll_reset (hpage);
			break;
		}
	}

	return FALSE;
}

VOID options_scroll_setrange (
	_In_ HWND hpage,
	_In_ LONG content,
	_In_ LONG room
)
{
	SCROLLINFO info = {0};
	LONG before;

	if (content <= room)
	{
		RemovePropW (hpage, OPTIONS_SCROLL_PROP_WHEEL_REMAINDER);
		options_scroll_scrollto (hpage, 0);

		ShowScrollBar (hpage, SB_VERT, FALSE);

		return;
	}

	before = options_scroll_getposition (hpage);

	info.cbSize = sizeof (info);
	info.fMask = SIF_RANGE | SIF_PAGE | SIF_POS;
	info.nMin = 0;
	info.nMax = content - 1;
	info.nPage = (UINT)room;
	info.nPos = before;

	SetScrollInfo (hpage, SB_VERT, &info, TRUE);
	ShowScrollBar (hpage, SB_VERT, TRUE);

	// a smaller range keeps the bar in it; the controls follow
	options_scroll_movecontrols (hpage, options_scroll_getposition (hpage) - before);
}

static VOID options_scroll_fitpage (
	_In_ HWND hwnd,
	_In_ HWND hpage,
	_In_ LONG top,
	_In_ LONG room,
	_In_ LONG bar
)
{
	RECT rect_size;
	RECT rect_page;

	rect_size.left = 0;
	rect_size.top = 0;
	rect_size.right = PtrToLong (GetPropW (hpage, OPTIONS_SCROLL_PROP_WIDTH));
	rect_size.bottom = PtrToLong (GetPropW (hpage, OPTIONS_SCROLL_PROP_HEIGHT));

	if (!rect_size.bottom)
		return;

	MapDialogRect (hpage, &rect_size);

	options_scroll_rectinparent (hpage, hwnd, &rect_page);

	if (rect_size.bottom <= room || !bar)
	{
		options_scroll_setrange (hpage, 0, 0);

		SetWindowPos (hpage, NULL, rect_page.left, top, rect_size.right, rect_size.bottom, SWP_NOZORDER | SWP_NOACTIVATE);

		return;
	}

	SetWindowPos (hpage, NULL, rect_page.left, top, rect_size.right + bar, room, SWP_NOZORDER | SWP_NOACTIVATE);

	options_scroll_setrange (hpage, rect_size.bottom, room);
}

VOID options_scroll_fit (
	_In_ HWND hwnd,
	_In_ LONG page_height,
	_In_ LONG frame_height
)
{
	MONITORINFO monitor_info = {0};
	PR_OPTIONS_PAGE ptr_page;
	PR_ARRAY page_list;
	RECT rect_window;
	RECT rect_client;
	RECT rect_ctrl;
	HMONITOR hmonitor;
	HWND hclose;
	HWND hnav;
	HWND hhint;
	LONG dpi_value;
	LONG full;
	LONG row;
	LONG page_area;
	LONG height;
	LONG shrink;
	LONG bar;
	LONG before;
	LONG before_dpi;
	LONG widen;
	LONG width;
	LONG left;
	LONG top;
	BOOLEAN is_monitor;

	hclose = GetDlgItem (hwnd, IDC_CLOSE);
	hnav = GetDlgItem (hwnd, IDC_NAV);

	if (!hclose || !hnav || !GetWindowRect (hwnd, &rect_window) || !GetClientRect (hwnd, &rect_client))
		return;

	dpi_value = r_dc_getwindowdpi (hwnd);

	full = options_scroll_dluheight (hwnd, frame_height) + r_calc_rectheight (&rect_window) - r_calc_rectheight (&rect_client);
	row = options_scroll_dluheight (hwnd, frame_height - 22);
	page_area = options_scroll_dluheight (hwnd, page_height);

	hmonitor = MonitorFromWindow (hwnd, MONITOR_DEFAULTTONEAREST);

	monitor_info.cbSize = sizeof (monitor_info);

	is_monitor = !!GetMonitorInfoW (hmonitor, &monitor_info);

	height = is_monitor ? min (full, r_calc_rectheight (&monitor_info.rcWork)) : full;
	shrink = full - height;

	// the bar was measured at the dpi it had; the window has been scaled since
	bar = (shrink > 0) ? r_dc_getsystemmetrics (SM_CXVSCROLL, dpi_value) : 0;

	before_dpi = PtrToLong (GetPropW (hwnd, OPTIONS_SCROLL_PROP_BARDPI));
	before = before_dpi ? MulDiv (PtrToLong (GetPropW (hwnd, OPTIONS_SCROLL_PROP_BAR)), dpi_value, before_dpi) : 0;

	widen = bar - before;

	SetPropW (hwnd, OPTIONS_SCROLL_PROP_BAR, (HANDLE)(LONG_PTR)bar);
	SetPropW (hwnd, OPTIONS_SCROLL_PROP_BARDPI, (HANDLE)(LONG_PTR)dpi_value);
	SetPropW (hwnd, OPTIONS_SCROLL_PROP_MONITOR, (HANDLE)hmonitor);

	width = r_calc_rectwidth (&rect_window) + widen;
	left = rect_window.left;
	top = rect_window.top;

	if (is_monitor)
	{
		if (widen > 0 && left + width > monitor_info.rcWork.right)
			left = max (monitor_info.rcWork.left, monitor_info.rcWork.right - width);

		if (height != r_calc_rectheight (&rect_window) || shrink > 0)
			top = max (min (top, monitor_info.rcWork.bottom - height), monitor_info.rcWork.top);
	}

	if (left != rect_window.left || top != rect_window.top || width != r_calc_rectwidth (&rect_window) || height != r_calc_rectheight (&rect_window))
		SetWindowPos (hwnd, NULL, left, top, width, height, SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOOWNERZORDER);

	options_scroll_rectinparent (hclose, hwnd, &rect_ctrl);

	SetWindowPos (hclose, NULL, rect_ctrl.left + widen, row - shrink, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);

	hhint = GetDlgItem (hwnd, IDC_OPTIONS_HINT);

	if (hhint)
	{
		options_scroll_rectinparent (hhint, hwnd, &rect_ctrl);

		SetWindowPos (hhint, NULL, rect_ctrl.left, row - shrink, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
	}

	options_scroll_rectinparent (hnav, hwnd, &rect_ctrl);

	page_list = options_frame_getpagelist ();

	for (ULONG_PTR i = 0; i < r_obj_getarraysize (page_list); i++)
	{
		ptr_page = r_obj_getarrayitem (page_list, i);

		if (ptr_page->hwnd)
			options_scroll_fitpage (hwnd, ptr_page->hwnd, rect_ctrl.top, page_area - shrink, bar);
	}
}

BOOLEAN options_scroll_isothermonitor (
	_In_ HWND hwnd
)
{
	return GetPropW (hwnd, OPTIONS_SCROLL_PROP_MONITOR) != (HANDLE)MonitorFromWindow (hwnd, MONITOR_DEFAULTTONEAREST);
}

static VOID CALLBACK options_scroll_focus_eventproc (
	_In_ HWINEVENTHOOK hook,
	_In_ DWORD event,
	_In_ HWND hwnd,
	_In_ LONG object_id,
	_In_ LONG child_id,
	_In_ DWORD thread_id,
	_In_ DWORD event_time
)
{
	RECT rect;
	RECT rect_client;
	HWND hcontrol;
	HWND hparent;
	LONG above;
	LONG below;
	LONG position;

	UNREFERENCED_PARAMETER (hook);
	UNREFERENCED_PARAMETER (event);
	UNREFERENCED_PARAMETER (child_id);
	UNREFERENCED_PARAMETER (thread_id);
	UNREFERENCED_PARAMETER (event_time);

	if (object_id != OBJID_CLIENT || !hwnd)
		return;

	// what the mouse is pressed on is in view and must not move away under the pointer
	if (GetKeyState (VK_LBUTTON) < 0)
		return;

	// the control of the page itself: the edit of a combo box belongs to the combo box
	hcontrol = hwnd;

	while (TRUE)
	{
		hparent = GetParent (hcontrol);

		if (!hparent)
			return;

		if (GetPropW (hparent, OPTIONS_SCROLL_PROP_HEIGHT))
			break;

		hcontrol = hparent;
	}

	if (!options_scroll_isscrolling (hparent) || !GetClientRect (hparent, &rect_client))
		return;

	options_scroll_rectinparent (hcontrol, hparent, &rect);

	above = options_scroll_dluheight (hparent, OPTIONS_SCROLL_MARGIN_ABOVE);
	below = options_scroll_dluheight (hparent, OPTIONS_SCROLL_MARGIN_BELOW);
	position = options_scroll_getposition (hparent);

	if (rect.top < above || r_calc_rectheight (&rect) + above + below > rect_client.bottom)
	{
		options_scroll_scrollto (hparent, position + rect.top - above);
	}
	else if (rect.bottom > rect_client.bottom - below)
	{
		options_scroll_scrollto (hparent, position + rect.bottom - rect_client.bottom + below);
	}
}

VOID options_scroll_watchfocus (
	_In_ BOOLEAN is_on
)
{
	s_options_scroll_focususers += is_on ? 1 : -1;

	if (is_on && !s_options_scroll_focushook)
	{
		s_options_scroll_focushook = SetWinEventHook (EVENT_OBJECT_FOCUS, EVENT_OBJECT_FOCUS, NULL, &options_scroll_focus_eventproc, GetCurrentProcessId (), GetCurrentThreadId (), WINEVENT_OUTOFCONTEXT);
	}
	else if (!s_options_scroll_focususers && s_options_scroll_focushook)
	{
		UnhookWinEvent (s_options_scroll_focushook);

		s_options_scroll_focushook = NULL;
	}
}

static LRESULT CALLBACK options_scroll_wheel_subclassproc (
	_In_ HWND hwnd,
	_In_ UINT msg,
	_In_ WPARAM wparam,
	_In_ LPARAM lparam,
	_In_ UINT_PTR subclass_id,
	_In_ DWORD_PTR ref_data
)
{
	HWND hfocus;
	HWND hpage;

	switch (msg)
	{
		case WM_MOUSEWHEEL:
		{
			hfocus = GetFocus ();
			hpage = GetParent (hwnd);

			if (hpage && options_scroll_isscrolling (hpage) && (ref_data || (hfocus != hwnd && !IsChild (hwnd, hfocus))))
				return SendMessageW (hpage, msg, wparam, lparam);

			break;
		}

		case WM_NCDESTROY:
		{
			RemoveWindowSubclass (hwnd, &options_scroll_wheel_subclassproc, subclass_id);
			break;
		}
	}

	return DefSubclassProc (hwnd, msg, wparam, lparam);
}
