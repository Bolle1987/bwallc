// options_frame.c
// bwall classic user interface, from Henry++'s routine library
//
// Copyright (c) 2012-2025 Henry++

#include "lib/routine.h"
#include "ui/options/options_frame.h"
#include "res/resource.h"
#include "app/app_frame.h"
#include "app/autorun.h"
#include "app/messagebox.h"
#include "app/messages.h"
#include "app/skipuac.h"
#include "core/config_keys.h"
#include "ui/help.h"
#include "ui/options/options_scroll.h"
#include "ui/theme/theme.h"


static struct
{
	DLGPROC wnd_proc;
	PR_ARRAY page_list;
	HWND hwnd;
	POINT reopen_pos;
	LONG page_height; // dialog units
	INT reopen_ctrl_id;
	BOOLEAN is_reopen;
} options_global = {0};

VOID options_frame_initialize ()
{
	options_global.page_list = r_obj_createarray (sizeof (R_OPTIONS_PAGE), 4, NULL);
}

PR_ARRAY options_frame_getpagelist ()
{
	return options_global.page_list;
}

HWND options_frame_getwindow ()
{
	return options_global.hwnd;
}

VOID options_frame_reopen (
	_In_ INT ctrl_id
)
{
	RECT rect;

	if (!options_global.hwnd || !GetWindowRect (options_global.hwnd, &rect))
		return;

	options_global.reopen_pos.x = rect.left;
	options_global.reopen_pos.y = rect.top;
	options_global.reopen_ctrl_id = ctrl_id;
	options_global.is_reopen = TRUE;

	EndDialog (options_global.hwnd, 0);
}

BOOLEAN options_frame_isicons ()
{
	return r_config_getboolean (CFG_OPTIONS_ICONS, TRUE, NULL);
}

VOID options_frame_seticons (
	_In_ BOOLEAN is_icons
)
{
	HWND hnav;

	r_config_setboolean (CFG_OPTIONS_ICONS, is_icons, NULL);

	if (!options_global.hwnd)
		return;

	options_frame_fitnavwidth (options_global.hwnd);

	hnav = GetDlgItem (options_global.hwnd, IDC_NAV);

	if (hnav)
		InvalidateRect (hnav, NULL, TRUE);
}

VOID options_frame_addpage (
	_In_ INT dlg_id,
	_In_ LPWSTR locale_id,
	_In_opt_ INT icon_id
)
{
	options_frame_addpageex (dlg_id, locale_id, icon_id, 0);
}

VOID options_frame_addpageex (
	_In_ INT dlg_id,
	_In_ LPWSTR locale_id,
	_In_opt_ INT icon_id,
	_In_ ULONG flags
)
{
	R_OPTIONS_PAGE options_page = {0};

	options_page.locale_id = locale_id;
	options_page.dlg_id = dlg_id;
	options_page.icon_id = icon_id;
	options_page.flags = flags;

	r_obj_addarrayitem (options_global.page_list, &options_page, NULL);
}

static VOID options_frame_showresetbutton (
	_In_ HWND hwnd,
	_In_opt_ PR_OPTIONS_PAGE ptr_page
)
{
	HWND hreset;

	hreset = GetDlgItem (hwnd, IDC_RESET);

	if (!hreset || !ptr_page)
		return;

	ShowWindow (hreset, (ptr_page->flags & R_OPTIONS_PAGE_NORESET) ? SW_HIDE : SW_SHOWNA);
}

VOID options_frame_adjustchild (
	_In_ HWND hwnd,
	_In_ INT ctrl_id,
	_In_ HWND hchild
)
{
	RECT rc_tree;
	RECT rc_child;

	// the window size: a page with a scroll bar is wider than its client area (options_scroll_fit)
	if (!GetWindowRect (GetDlgItem (hwnd, ctrl_id), &rc_tree) || !GetWindowRect (hchild, &rc_child))
		return;

	MapWindowPoints (HWND_DESKTOP, hwnd, (PPOINT)&rc_tree, 2);

	SetWindowPos (
		hchild,
		NULL,
		(rc_tree.left * 2) + r_calc_rectwidth (&rc_tree),
		rc_tree.top,
		r_calc_rectwidth (&rc_child),
		r_calc_rectheight (&rc_child),
		SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED | SWP_NOOWNERZORDER
	);
}

// width of the navigation tree in the template, dialog units
#define PR_OPTIONS_NAV_WIDTH 108
#define PR_OPTIONS_NAV_MINWIDTH 64

#define R_OPTIONS_NAV_SUBCLASS_ID 0x4E47

static VOID options_frame_destroynavicons ()
{
	PR_OPTIONS_PAGE ptr_page;

	for (ULONG_PTR i = 0; i < r_obj_getarraysize (options_global.page_list); i++)
	{
		ptr_page = r_obj_getarrayitem (options_global.page_list, i);

		if (ptr_page && ptr_page->hicon)
		{
			DestroyIcon (ptr_page->hicon);

			ptr_page->hicon = NULL;
		}
	}
}

static VOID options_frame_loadnavicons (
	_In_ HWND hwnd
)
{
	PR_OPTIONS_PAGE ptr_page;
	HBITMAP hbitmap;
	LONG icon_size;

	options_frame_destroynavicons ();

	icon_size = r_dc_getdpi (R_TABSTYLE_NAVICONSIZE, r_dc_getwindowdpi (hwnd));

	for (ULONG_PTR i = 0; i < r_obj_getarraysize (options_global.page_list); i++)
	{
		ptr_page = r_obj_getarrayitem (options_global.page_list, i);

		if (!ptr_page || !ptr_page->icon_id)
			continue;

		hbitmap = NULL;

		if (NT_SUCCESS (r_res_loadimage (r_sys_getimagebase (), L"PNG", MAKEINTRESOURCE (ptr_page->icon_id), &GUID_ContainerFormatPng, icon_size, icon_size, &hbitmap)) && hbitmap)
		{
			ptr_page->hicon = r_dc_bitmaptoicon (hbitmap, icon_size, icon_size);

			DeleteObject (hbitmap);
		}
	}
}

#define PR_OPTIONS_RESETPAGE_WIDTH 30
#define PR_OPTIONS_RESETPAGE_HEIGHT 20 // room for the 24 px icon

// device pixels
static LONG options_frame_getnavtextwidth (
	_In_ HWND htree,
	_In_opt_ HTREEITEM hitem_only
)
{
	TVITEMW item = {0};
	WCHAR text[128];
	SIZE size;
	HTREEITEM hitem;
	HGDIOBJ hold_font = NULL;
	HFONT hfont;
	HDC hdc;
	LONG width = 0;

	hdc = GetDC (htree);

	if (!hdc)
		return 0;

	hfont = (HFONT)SendMessageW (htree, WM_GETFONT, 0, 0);

	if (hfont)
		hold_font = SelectObject (hdc, hfont);

	hitem = hitem_only ? hitem_only : (HTREEITEM)SendMessageW (htree, TVM_GETNEXTITEM, TVGN_ROOT, 0);

	while (hitem)
	{
		item.mask = TVIF_HANDLE | TVIF_TEXT;
		item.hItem = hitem;
		item.pszText = text;
		item.cchTextMax = RTL_NUMBER_OF (text);

		text[0] = UNICODE_NULL;

		if (SendMessageW (htree, TVM_GETITEMW, 0, (LPARAM)&item) && text[0])
		{
			text[RTL_NUMBER_OF (text) - 1] = UNICODE_NULL;

			if (GetTextExtentPoint32W (hdc, text, lstrlenW (text), &size))
				width = max (width, size.cx);
		}

		if (hitem_only)
			break;

		hitem = (HTREEITEM)SendMessageW (htree, TVM_GETNEXTITEM, TVGN_NEXT, (LPARAM)hitem);
	}

	if (hold_font)
		SelectObject (hdc, hold_font);

	ReleaseDC (htree, hdc);

	return width;
}

VOID options_frame_fitnavwidth (
	_In_ HWND hwnd
)
{
	MONITORINFO monitor_info = {0};
	RECT rect_base = {0, 0, PR_OPTIONS_NAV_MINWIDTH, 0};
	RECT rect_window;
	RECT rect_tree;
	RECT rect_client;
	RECT rect_child;
	HWND htree;
	HWND hreset;
	HWND hchild;
	LONG tree_width;
	LONG width;
	LONG delta;
	LONG window_width;
	LONG left;
	BOOLEAN is_monitor;

	htree = GetDlgItem (hwnd, IDC_NAV);
	hreset = GetDlgItem (hwnd, IDC_RESET);

	if (!htree || !GetWindowRect (htree, &rect_tree) || !GetWindowRect (hwnd, &rect_window))
		return;

	tree_width = r_calc_rectwidth (&rect_tree);

	MapDialogRect (hwnd, &rect_base);

	width = options_frame_getnavtextwidth (htree, NULL) + theme_getoptionsnavroom (htree);

	// the entries are drawn in the client area: the frame of the tree comes on top
	if (GetClientRect (htree, &rect_client))
		width += max (tree_width - r_calc_rectwidth (&rect_client), 0);

	width = max (width, rect_base.right);

	monitor_info.cbSize = sizeof (monitor_info);

	is_monitor = !!GetMonitorInfoW (MonitorFromWindow (hwnd, MONITOR_DEFAULTTONEAREST), &monitor_info);

	if (is_monitor)
		width = max (min (width, tree_width + r_calc_rectwidth (&monitor_info.rcWork) - r_calc_rectwidth (&rect_window)), rect_base.right);

	delta = width - tree_width;

	if (!delta)
		return;

	window_width = r_calc_rectwidth (&rect_window) + delta;
	left = rect_window.left;

	if (is_monitor && left + window_width > monitor_info.rcWork.right)
		left = max (monitor_info.rcWork.left, monitor_info.rcWork.right - window_width);

	SetWindowPos (hwnd, NULL, left, rect_window.top, window_width, r_calc_rectheight (&rect_window), SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOOWNERZORDER);

	for (hchild = GetWindow (hwnd, GW_CHILD); hchild; hchild = GetWindow (hchild, GW_HWNDNEXT))
	{
		if (hchild == htree || hchild == hreset || !GetWindowRect (hchild, &rect_child))
			continue;

		MapWindowPoints (NULL, hwnd, (LPPOINT)&rect_child, 2);

		SetWindowPos (hchild, NULL, rect_child.left + delta, rect_child.top, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
	}

	SetWindowPos (htree, NULL, 0, 0, width, r_calc_rectheight (&rect_tree), SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);

	InvalidateRect (hwnd, NULL, TRUE);
}

static VOID options_frame_fitnav (
	_In_ HWND hwnd
)
{
	RECT rect_tree;
	RECT rect_close;
	RECT rect_reset;
	RECT rect_hint;
	HWND htree;
	HWND hreset;
	HWND hclose;
	HWND hline;
	HWND hhint;
	LONG reset_top;
	LONG height;
	LONG gap;
	LONG line_width;
	LONG hint_left;

	htree = GetDlgItem (hwnd, IDC_NAV);
	hreset = GetDlgItem (hwnd, IDC_RESET);

	if (!htree || !hreset)
		return;

	if (!GetWindowRect (htree, &rect_tree))
		return;

	MapWindowPoints (NULL, hwnd, (LPPOINT)&rect_tree, 2);

	gap = r_dc_getdpi (6, r_dc_getwindowdpi (hwnd));

	hclose = GetDlgItem (hwnd, IDC_CLOSE);

	if (hclose && GetWindowRect (hclose, &rect_close) && GetWindowRect (hreset, &rect_reset))
	{
		MapWindowPoints (NULL, hwnd, (LPPOINT)&rect_close, 2);

		reset_top = rect_close.top + (r_calc_rectheight (&rect_close) - r_calc_rectheight (&rect_reset)) / 2;

		SetWindowPos (hreset, NULL, rect_tree.left, reset_top, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);

		height = min (reset_top, rect_close.top) - gap - rect_tree.top;

		if (height > 0)
		{
			SetWindowPos (htree, NULL, 0, 0, r_calc_rectwidth (&rect_tree), height, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);

			rect_tree.bottom = rect_tree.top + height;
		}

		// the separator line goes on below the navigation down to the bottom of the button row;
		// the tree draws it only as far as it reaches (theme_drawoptionsnav)
		line_width = max (r_dc_getdpi (1, r_dc_getwindowdpi (hwnd)), 1);

		hline = GetDlgItem (hwnd, IDC_OPTIONS_NAVLINE);

		if (!hline)
			hline = CreateWindowExW (0, WC_STATIC, NULL, WS_CHILD | WS_VISIBLE | SS_OWNERDRAW, 0, 0, 0, 0, hwnd, (HMENU)(INT_PTR)IDC_OPTIONS_NAVLINE, r_sys_getimagebase (), NULL);

		if (hline)
			SetWindowPos (hline, NULL, rect_tree.right - line_width, rect_tree.bottom, line_width, max (rect_close.bottom - rect_tree.bottom, 0), SWP_NOZORDER | SWP_NOACTIVATE);

		hhint = GetDlgItem (hwnd, IDC_OPTIONS_HINT);

		if (hhint && GetWindowRect (hhint, &rect_hint))
		{
			MapWindowPoints (NULL, hwnd, (LPPOINT)&rect_hint, 2);

			hint_left = rect_tree.right + rect_tree.left;

			SetWindowPos (hhint, NULL, hint_left, rect_hint.top, max (rect_close.left - gap - hint_left, 0), r_calc_rectheight (&rect_hint), SWP_NOZORDER | SWP_NOACTIVATE);
		}
	}

	// no face of its own, the icon alone on the window background (theme_drawflatbutton)
	SetPropW (hreset, L"r_flat", (HANDLE)1);
}

static VOID options_frame_fitheight (
	_In_ HWND hwnd
)
{
	options_scroll_fit (hwnd, options_global.page_height, options_global.page_height + 38);
	options_frame_fitnav (hwnd);
}

static PR_OPTIONS_RESETALL_CALLBACKS s_options_resetall_callbacks = NULL;

VOID options_frame_setresetall (
	_In_opt_ PR_OPTIONS_RESETALL_CALLBACKS callbacks
)
{
	s_options_resetall_callbacks = callbacks;
}

static BOOLEAN options_frame_resetall_ask (
	_In_opt_ HWND hwnd
)
{
	PR_STRING question;
	INT result;

	if (s_options_resetall_callbacks)
		return s_options_resetall_callbacks->ask (hwnd);

	question = r_format_string (L"%s\r\n\r\n%s", r_locale_getstring (IDS_QUESTION_RESET), r_locale_getstring (IDS_QUESTION_RESET_BACKUP));

	result = messagebox_show (hwnd, MB_YESNO | MB_ICONWARNING, NULL, question->buffer);

	r_obj_dereference (question);

	return (result == IDYES);
}

// the pages have to exist (the options window, visible or not)
static VOID options_frame_resetall_run (
	_In_ HWND hwnd
)
{
	PR_OPTIONS_PAGE ptr_page;
	PR_STRING path;
	HWND hwindow;
	ULONG attributes;
	NTSTATUS status;

	path = r_app_getconfigpath ();
	status = path ? r_fs_getattributes (&path->sr, &attributes) : STATUS_OBJECT_PATH_NOT_FOUND;

	if (status == STATUS_OBJECT_NAME_NOT_FOUND)
		status = STATUS_SUCCESS;
	else if (NT_SUCCESS (status))
		status = r_path_makebackup (path, s_options_resetall_callbacks == NULL);

	if (!NT_SUCCESS (status))
	{
		messagebox_error (hwnd, r_locale_getstring (IDS_TITLE_BACKUP), status, r_obj_getstring (path), ET_NATIVE);
		return;
	}

	for (ULONG_PTR i = 0; i < r_obj_getarraysize (options_global.page_list); i++)
	{
		ptr_page = r_obj_getarrayitem (options_global.page_list, i);

		if (!ptr_page->hwnd)
			continue;

		if (s_options_resetall_callbacks && !s_options_resetall_callbacks->is_page (ptr_page->dlg_id))
			continue;

		r_wnd_sendmessage (ptr_page->hwnd, 0, RM_CONFIG_RESET, (WPARAM)ptr_page->dlg_id, TRUE);
	}

	if (s_options_resetall_callbacks)
		s_options_resetall_callbacks->reset_other ();

	r_config_initialize ();
	r_locale_initialize ();

	// without a choice everything goes; with one the page "General" sets autostart and the UAC
	// task back itself
	if (!s_options_resetall_callbacks)
	{
		autorun_enable (NULL, FALSE);

		skipuac_enable (NULL, FALSE);
	}

	hwindow = app_frame_gethwnd ();

	if (hwindow)
	{
		r_wnd_sendmessage (hwindow, 0, RM_INITIALIZE, 0, 0);
		r_wnd_sendmessage (hwindow, 0, RM_LOCALIZE, 0, 0);

		r_wnd_sendmessage (hwindow, 0, RM_CONFIG_RESET, 0, 0);
	}

	for (ULONG_PTR i = 0; i < r_obj_getarraysize (options_global.page_list); i++)
	{
		ptr_page = r_obj_getarrayitem (options_global.page_list, i);

		if (!ptr_page->hwnd)
			continue;

		if (r_wnd_isvisible (ptr_page->hwnd, FALSE))
			r_wnd_sendmessage (ptr_page->hwnd, 0, RM_LOCALIZE, (WPARAM)ptr_page->dlg_id, 0);

		r_wnd_sendmessage (ptr_page->hwnd, 0, RM_INITIALIZE, (WPARAM)ptr_page->dlg_id, 0);
	}
}

static BOOLEAN s_r_options_is_resetall_pending = FALSE;

VOID options_frame_resetall (
	_In_opt_ HWND hparent,
	_In_opt_ DLGPROC dlg_proc
)
{
	HWND hoptions;

	hoptions = options_frame_getwindow ();

	if (hoptions)
	{
		r_wnd_toggle (hoptions, TRUE);

		PostMessageW (hoptions, WM_COMMAND, MAKEWPARAM (IDC_RESETALL, BN_CLICKED), 0);

		return;
	}

	if (!options_frame_resetall_ask (hparent))
		return;

	s_r_options_is_resetall_pending = TRUE;

	options_frame_createwindow (hparent, dlg_proc, 0);

	s_r_options_is_resetall_pending = FALSE;
}

VOID options_frame_createwindow (
	_In_opt_ HWND hparent,
	_In_opt_ DLGPROC dlg_proc,
	_In_opt_ LONG dlg_id
)
{
	static R_INITONCE init_once = PR_INITONCE_INIT;
	static SHORT width = 0;
	static SHORT height = 0;

	LPDLGTEMPLATEEX dlg_template;
	PR_OPTIONS_PAGE ptr_page;
	R_STORAGE dlg_buffer;
	PBYTE buffer_ptr;
	PVOID buffer;
	HWND hoptions;
	ULONG_PTR size;
	WORD controls;
	NTSTATUS status;

	assert (!r_obj_isempty (options_global.page_list));

	hoptions = options_frame_getwindow ();

	if (hoptions)
	{
		r_wnd_toggle (hoptions, TRUE);

		return;
	}

	if (r_initonce_begin (&init_once))
	{
		for (ULONG_PTR i = 0; i < r_obj_getarraysize (options_global.page_list); i++)
		{
			ptr_page = r_obj_getarrayitem (options_global.page_list, i);

			if (!ptr_page->dlg_id)
				continue;

			status = r_res_loadresource (r_sys_getimagebase (), RT_DIALOG, MAKEINTRESOURCE (ptr_page->dlg_id), 0, &dlg_buffer);

			if (!NT_SUCCESS (status))
				continue;

			dlg_template = (LPDLGTEMPLATEEX)dlg_buffer.buffer;

			if (dlg_template->style & WS_CHILD)
			{
				if (width < dlg_template->cx)
					width = dlg_template->cx;

				if (height < dlg_template->cy)
					height = dlg_template->cy;
			}
		}

		options_global.page_height = height;

		height += 38;

		width += PR_OPTIONS_NAV_WIDTH + 24; // 8 margin, tree, 8 gap, page, 8 margin

		r_initonce_end (&init_once);
	}

	controls = 4; // tree, "Reset this page", footer, "Close"

	// the slack holds the class and font names plus the alignment padding
	size = ((sizeof (DLGTEMPLATEEX) + (sizeof (WORD) * 8)) + ((sizeof (DLGITEMTEMPLATEEX) + (sizeof (WORD) * 3)) * controls)) + 256;

	buffer = r_mem_allocate (size);
	buffer_ptr = buffer;

	if (dlg_id)
		r_config_setlong (CFG_OPTIONS_LAST_PAGE, dlg_id, NULL);

	if (dlg_proc)
		options_global.wnd_proc = dlg_proc;

	// dlgVer
	r_util_templatewriteshort (&buffer_ptr, 1);

	// signature
	r_util_templatewriteshort (&buffer_ptr, USHRT_MAX);

	// helpID
	r_util_templatewriteulong (&buffer_ptr, 0);

	// exStyle
	r_util_templatewriteulong (&buffer_ptr, WS_EX_APPWINDOW | WS_EX_CONTROLPARENT);

	// style
	r_util_templatewriteulong (&buffer_ptr, WS_CLIPSIBLINGS | WS_CLIPCHILDREN | WS_POPUP | WS_BORDER | WS_SYSMENU | WS_CAPTION | DS_SHELLFONT | DS_MODALFRAME);

	// cDlgItems
	r_util_templatewriteshort (&buffer_ptr, controls);

	// x
	r_util_templatewriteshort (&buffer_ptr, 0);

	// y
	r_util_templatewriteshort (&buffer_ptr, 0);

	// cx
	r_util_templatewriteshort (&buffer_ptr, width);

	// cy
	r_util_templatewriteshort (&buffer_ptr, height);

	// menu
	r_util_templatewritestring (&buffer_ptr, L"");

	// windowClass
	r_util_templatewritestring (&buffer_ptr, L"");

	// title
	r_util_templatewritestring (&buffer_ptr, L"");

	 // pointsize
	r_util_templatewriteshort (&buffer_ptr, 8);

	// weight
	r_util_templatewriteshort (&buffer_ptr, FW_NORMAL);

	// bItalic
	r_util_templatewriteshort (&buffer_ptr, FALSE);

	// font
	r_util_templatewritestring (&buffer_ptr, L"MS Shell Dlg 2");

	r_util_templatewritecontrol (
		&buffer_ptr,
		IDC_NAV,
		WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_CLIPSIBLINGS | WS_CLIPCHILDREN | TVS_SHOWSELALWAYS | \
		TVS_FULLROWSELECT | TVS_TRACKSELECT | TVS_INFOTIP | TVS_NOHSCROLL | TVS_NONEVENHEIGHT, // odd half rows (RM_LOCALIZE)
		8,
		6,
		PR_OPTIONS_NAV_WIDTH,
		height - 34, // down to the button row (options_frame_fitnav)
		WC_TREEVIEW
	);

	r_util_templatewritecontrol (
		&buffer_ptr,
		IDC_RESET,
		WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS | WS_CLIPCHILDREN | WS_TABSTOP | BS_PUSHBUTTON | BS_ICON,
		PR_OPTIONS_NAV_WIDTH + 16,
		(height - 22),
		PR_OPTIONS_RESETPAGE_WIDTH,
		PR_OPTIONS_RESETPAGE_HEIGHT,
		WC_BUTTON
	);

	r_util_templatewritecontrol (
		&buffer_ptr,
		IDC_OPTIONS_HINT,
		WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS | SS_LEFT | SS_CENTERIMAGE | SS_NOPREFIX, // placed by options_frame_fitnav
		PR_OPTIONS_NAV_WIDTH + 16,
		(height - 22),
		(width - 58 - 4) - (PR_OPTIONS_NAV_WIDTH + 16),
		14,
		WC_STATIC
	);

	r_util_templatewritecontrol (
		&buffer_ptr,
		IDC_CLOSE,
		WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS | WS_CLIPCHILDREN | WS_TABSTOP | BS_PUSHBUTTON,
		(width - 58),
		(height - 22),
		50,
		14,
		WC_BUTTON
	);

	// again after a language change (options_frame_reopen)
	do
	{
		DialogBoxIndirectParamW (r_sys_getimagebase (), buffer, hparent, &options_frame_dlgproc, 0);
	}
	while (options_global.is_reopen);

	r_mem_free (buffer);
}

INT_PTR CALLBACK options_frame_dlgproc (
	_In_ HWND hwnd,
	_In_ UINT msg,
	_In_ WPARAM wparam,
	_In_ LPARAM lparam
)
{
	switch (msg)
	{
		case WM_INITDIALOG:
		{
			PR_OPTIONS_PAGE ptr_page;
			LONG icon_small;
			LONG icon_large;
			LONG dpi_value;
			LONG dlg_id;
			HTREEITEM hitem;

			options_global.hwnd = hwnd;

			// the background of the navigation follows the dialog (theme_enumchildwindows)
			SetPropW (GetDlgItem (hwnd, IDC_NAV), L"r_nav", (HANDLE)1);

			SetWindowSubclass (GetDlgItem (hwnd, IDC_NAV), &theme_optionsnav_subclassproc, R_OPTIONS_NAV_SUBCLASS_ID, 0);

			dpi_value = r_dc_getwindowdpi (hwnd);

			icon_small = r_dc_getsystemmetrics (SM_CXSMICON, dpi_value);
			icon_large = r_dc_getsystemmetrics (SM_CXICON, dpi_value);

			r_wnd_seticon (
				hwnd,
				r_sys_loadsharedicon (r_sys_getimagebase (), MAKEINTRESOURCE (IDI_MAIN), icon_small),
				r_sys_loadsharedicon (r_sys_getimagebase (), MAKEINTRESOURCE (IDI_MAIN), icon_large)
			);

			// above the main window it stays anyway (its owner); above every other window, such as
			// the browser with the manual, only when the main window is ("Always on top")
			r_wnd_top (hwnd, r_config_getboolean (CFG_ALWAYS_ON_TOP, FALSE, NULL));

			if (options_global.is_reopen)
			{
				SetWindowPos (hwnd, NULL, options_global.reopen_pos.x, options_global.reopen_pos.y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
			}
			else
			{
				r_wnd_center (hwnd, GetParent (hwnd));
			}

			dlg_id = r_config_getlong (CFG_OPTIONS_LAST_PAGE, 0, NULL);

			for (ULONG_PTR i = 0; i < r_obj_getarraysize (options_global.page_list); i++)
			{
				ptr_page = r_obj_getarrayitem (options_global.page_list, i);

				if (!ptr_page->dlg_id)
					continue;

				ptr_page->hwnd = r_wnd_createwindow (r_sys_getimagebase (), MAKEINTRESOURCE (ptr_page->dlg_id), hwnd, options_global.wnd_proc, 0);

				if (!ptr_page->hwnd)
					continue;

				options_scroll_remember (ptr_page->hwnd);

				BringWindowToTop (ptr_page->hwnd);

				r_wnd_sendmessage (ptr_page->hwnd, 0, RM_INITIALIZE, (WPARAM)ptr_page->dlg_id, 0);

				hitem = r_treeview_additem (hwnd, IDC_NAV, r_locale_getstring (ptr_page->locale_id), I_DEFAULT, 0, NULL, (LPARAM)ptr_page);

				// the standard height of the tree is half a row (RM_LOCALIZE): an entry takes two
				// of them, one with a gap before it three, the upper one staying empty
				// (theme_drawoptionsnav)
				if (hitem)
				{
					TVITEMEXW item = {0};

					item.mask = TVIF_HANDLE | TVIF_INTEGRAL;
					item.hItem = hitem;
					item.iIntegral = (ptr_page->flags & R_OPTIONS_PAGE_GAPBEFORE) ? 3 : 2;

					r_wnd_sendmessage (hwnd, IDC_NAV, TVM_SETITEMW, 0, (LPARAM)&item);
				}

				if (dlg_id && ptr_page->dlg_id == dlg_id)
					r_treeview_selectitem (hwnd, IDC_NAV, hitem);

				options_frame_adjustchild (hwnd, IDC_NAV, ptr_page->hwnd);
			}

			hitem = (HTREEITEM)r_wnd_sendmessage (hwnd, IDC_NAV, TVM_GETNEXTITEM, TVGN_CARET, 0);

			if (hitem)
				options_frame_showresetbutton (hwnd, (PR_OPTIONS_PAGE)r_treeview_getitemlparam (hwnd, IDC_NAV, hitem));

			if (options_global.is_reopen)
			{
				options_global.is_reopen = FALSE;

				ptr_page = hitem ? (PR_OPTIONS_PAGE)r_treeview_getitemlparam (hwnd, IDC_NAV, hitem) : NULL;

				if (ptr_page && ptr_page->hwnd && GetDlgItem (ptr_page->hwnd, options_global.reopen_ctrl_id))
					PostMessageW (hwnd, WM_NEXTDLGCTL, (WPARAM)GetDlgItem (ptr_page->hwnd, options_global.reopen_ctrl_id), TRUE);
			}

			r_wnd_sendmessage (hwnd, 0, RM_LOCALIZE, 0, 0);

			theme_initialize (hwnd, r_theme_isenabled ());

			options_scroll_watchfocus (TRUE);

			// created for "Reset all" from the settings menu (options_frame_resetall, already asked):
			// reset the pages and end here. A modal dialog shows only after its queue ran empty,
			// so it never appears.
			if (s_r_options_is_resetall_pending)
			{
				s_r_options_is_resetall_pending = FALSE;

				options_frame_resetall_run (hwnd);

				EndDialog (hwnd, 0);
			}

			break;
		}

		case RM_LOCALIZE:
		{
			PR_OPTIONS_PAGE ptr_page;
			HTREEITEM hitem;
			LONG dpi_value;

			r_ctrl_setstring (hwnd, 0, r_locale_getstring (IDS_OPTIONS));

			dpi_value = r_dc_getwindowdpi (hwnd);

			r_treeview_setstyle (
				hwnd,
				IDC_NAV,
				TVS_EX_AUTOHSCROLL | TVS_EX_DOUBLEBUFFER | TVS_EX_FADEINOUTEXPANDOS,
				(r_dc_getdpi (PR_OPTIONS_NAV_ITEMHEIGHT, dpi_value) + 1) / 2,
				r_dc_getdpi (PR_SIZE_TREEINDENT, dpi_value)
			);

			r_wnd_sendmessage (hwnd, IDC_NAV, TVM_SETBKCOLOR, 0, (LPARAM)theme_getoptionsnavcolor (r_theme_isenabled ()));

			hitem = r_treeview_getnextitem (hwnd, IDC_NAV, NULL, TVGN_ROOT);

			while (hitem)
			{
				ptr_page = (PR_OPTIONS_PAGE)r_treeview_getitemlparam (hwnd, IDC_NAV, hitem);

				if (ptr_page)
				{
					r_treeview_setitem (hwnd, IDC_NAV, hitem, r_locale_getstring (ptr_page->locale_id), I_DEFAULT, I_DEFAULT);

					if (ptr_page->hwnd)
					{
						if (r_wnd_isvisible (ptr_page->hwnd, FALSE))
							r_wnd_sendmessage (ptr_page->hwnd, 0, RM_LOCALIZE, (WPARAM)ptr_page->dlg_id, 0);
					}
				}

				hitem = r_treeview_getnextitem (hwnd, IDC_NAV, hitem, TVGN_NEXT);
			}

			r_ctrl_setstringformat (hwnd, IDC_RESET, L"%s\u2026", r_locale_getstring (IDS_RESETPAGE));

			// the caption stays for screen readers and is the tooltip; this block also runs on
			// WM_DPICHANGED
			{
				HBITMAP hbitmap = NULL;
				HICON hicon;
				HICON hicon_old;
				LONG icon_size;

				icon_size = r_dc_getdpi (24, dpi_value);

				if (NT_SUCCESS (r_res_loadimage (r_sys_getimagebase (), L"PNG", MAKEINTRESOURCE (IDP_UNDO), &GUID_ContainerFormatPng, icon_size, icon_size, &hbitmap)) && hbitmap)
				{
					hicon = r_dc_bitmaptoicon (hbitmap, icon_size, icon_size);

					if (hicon)
					{
						hicon_old = (HICON)SendDlgItemMessageW (hwnd, IDC_RESET, BM_SETIMAGE, IMAGE_ICON, (LPARAM)hicon);

						if (hicon_old && hicon_old != hicon)
							DestroyIcon (hicon_old);
					}

					DeleteObject (hbitmap);
				}
			}

			{
				WCHAR tip_text[128];
				TTTOOLINFOW tool_info = {0};
				HWND htip;

				htip = (HWND)GetPropW (hwnd, L"r_resettip");

				if (!htip)
				{
					htip = r_ctrl_createtip (hwnd);

					if (htip)
						SetPropW (hwnd, L"r_resettip", htip);
				}

				if (htip && GetDlgItemTextW (hwnd, IDC_RESET, tip_text, RTL_NUMBER_OF (tip_text)))
				{
					tool_info.cbSize = sizeof (tool_info);
					tool_info.hwnd = hwnd;
					tool_info.uId = (UINT_PTR)GetDlgItem (hwnd, IDC_RESET);

					SendMessageW (htip, TTM_DELTOOL, 0, (LPARAM)&tool_info);

					r_ctrl_settiptext (htip, hwnd, IDC_RESET, tip_text);
				}
			}

			options_frame_loadnavicons (hwnd);

			options_frame_fitnavwidth (hwnd);
			options_frame_fitheight (hwnd);

			r_ctrl_setstring (hwnd, IDC_CLOSE, r_locale_getstring (IDS_CLOSE));

			break;
		}

		case WM_DPICHANGED:
		{
			r_wnd_message_dpichanged (hwnd, wparam, lparam);

			r_wnd_sendmessage (hwnd, 0, RM_LOCALIZE, 0, 0);

			break;
		}

		case WM_SETTINGCHANGE:
		{
			r_wnd_message_settingchange (hwnd, wparam, lparam);

			if (wparam == SPI_SETWORKAREA)
				options_frame_fitheight (hwnd);

			break;
		}

		case WM_EXITSIZEMOVE:
		{
			if (options_scroll_isothermonitor (hwnd))
				options_frame_fitheight (hwnd);

			break;
		}

		case WM_MOUSEWHEEL:
		{
			PR_OPTIONS_PAGE ptr_page;

			for (ULONG_PTR i = 0; i < r_obj_getarraysize (options_global.page_list); i++)
			{
				ptr_page = r_obj_getarrayitem (options_global.page_list, i);

				if (ptr_page->hwnd && r_wnd_isvisible (ptr_page->hwnd, FALSE) && options_scroll_onwheel (ptr_page->hwnd, wparam))
				{
					SetWindowLongPtrW (hwnd, DWLP_MSGRESULT, 0);

					return TRUE;
				}
			}

			break;
		}

		case WM_CLOSE:
		{
			EndDialog (hwnd, 0);
			break;
		}

		case WM_DESTROY:
		{
			PR_OPTIONS_PAGE ptr_page;

			options_scroll_watchfocus (FALSE);

			for (ULONG_PTR i = 0; i < r_obj_getarraysize (options_global.page_list); i++)
			{
				ptr_page = r_obj_getarrayitem (options_global.page_list, i);

				if (ptr_page->hwnd)
				{
					DestroyWindow (ptr_page->hwnd);

					ptr_page->hwnd = NULL;
				}
			}

			options_global.hwnd = NULL;

			options_frame_destroynavicons ();

			{
				HICON hicon = (HICON)SendDlgItemMessageW (hwnd, IDC_RESET, BM_GETIMAGE, IMAGE_ICON, 0);

				if (hicon)
					DestroyIcon (hicon);

				RemovePropW (hwnd, L"r_resettip");
				RemovePropW (GetDlgItem (hwnd, IDC_RESET), L"r_flat");
				RemovePropW (GetDlgItem (hwnd, IDC_NAV), L"r_nav");
			}

			r_wnd_top (app_frame_gethwnd (), r_config_getboolean (CFG_ALWAYS_ON_TOP, FALSE, NULL));

			break;
		}

		case WM_DRAWITEM:
		{
			LPDRAWITEMSTRUCT draw_info = (LPDRAWITEMSTRUCT)lparam;

			if (!draw_info || draw_info->CtlID != IDC_OPTIONS_NAVLINE)
				break;

			r_dc_fillrect (draw_info->hDC, &draw_info->rcItem, theme_getoptionsnavlinecolor (r_theme_isenabled (), r_theme_ishighcontrast ()));

			SetWindowLongPtrW (hwnd, DWLP_MSGRESULT, TRUE);

			return TRUE;
		}

		case WM_NOTIFY:
		{
			LPNMHDR lphdr;
			INT ctrl_id;

			lphdr = (LPNMHDR)lparam;
			ctrl_id = (INT)(INT_PTR)lphdr->idFrom;

			switch (lphdr->code)
			{
				case NM_CUSTOMDRAW:
				{
					if (ctrl_id != IDC_NAV)
						break;

					SetWindowLongPtrW (hwnd, DWLP_MSGRESULT, theme_drawoptionsnav ((LPNMTVCUSTOMDRAW)lparam));

					return TRUE;
				}

				case TVN_GETINFOTIP:
				{
					LPNMTVGETINFOTIPW lpnmtip;
					RECT rect;

					if (ctrl_id != IDC_NAV)
						break;

					lpnmtip = (LPNMTVGETINFOTIPW)lparam;

					if (!lpnmtip->pszText || lpnmtip->cchTextMax <= 0 || !GetClientRect (lphdr->hwndFrom, &rect))
						break;

					if (options_frame_getnavtextwidth (lphdr->hwndFrom, lpnmtip->hItem) + theme_getoptionsnavroom (lphdr->hwndFrom) <= rect.right)
						break;

					{
						TVITEMW item = {0};

						item.mask = TVIF_HANDLE | TVIF_TEXT;
						item.hItem = lpnmtip->hItem;
						item.pszText = lpnmtip->pszText;
						item.cchTextMax = lpnmtip->cchTextMax;

						SendMessageW (lphdr->hwndFrom, TVM_GETITEMW, 0, (LPARAM)&item);
					}

					break;
				}

				case TVN_SELCHANGING:
				{
					LPNMTREEVIEWW lpnmtv;
					PR_OPTIONS_PAGE ptr_page_old;
					PR_OPTIONS_PAGE ptr_page_new;

					lpnmtv = (LPNMTREEVIEWW)lparam;

					ptr_page_old = (PR_OPTIONS_PAGE)lpnmtv->itemOld.lParam;
					ptr_page_new = (PR_OPTIONS_PAGE)lpnmtv->itemNew.lParam;

					if (ptr_page_old && ptr_page_old->hwnd && r_wnd_isvisible (ptr_page_old->hwnd, FALSE))
						ShowWindow (ptr_page_old->hwnd, SW_HIDE);

					// the footer belongs to the old page, the new one sets its own on RM_LOCALIZE
					r_ctrl_setstring (hwnd, IDC_OPTIONS_HINT, L"");

					options_frame_showresetbutton (hwnd, ptr_page_new);

					if (!ptr_page_new || !ptr_page_new->hwnd || r_wnd_isvisible (ptr_page_new->hwnd, FALSE))
						break;

					r_config_setlong (CFG_OPTIONS_LAST_PAGE, ptr_page_new->dlg_id, NULL);

					options_frame_adjustchild (hwnd, IDC_NAV, ptr_page_new->hwnd);

					r_wnd_sendmessage (ptr_page_new->hwnd, 0, RM_LOCALIZE, (WPARAM)ptr_page_new->dlg_id, 0);

					ShowWindow (ptr_page_new->hwnd, SW_SHOW);

					break;
				}
			}

			break;
		}

		case WM_HELP:
		{
			PR_OPTIONS_PAGE ptr_page;
			LONG dlg_id = 0;

			// F1 on a page reaches the frame (the pages are its children)
			for (ULONG_PTR i = 0; i < r_obj_getarraysize (options_global.page_list); i++)
			{
				ptr_page = r_obj_getarrayitem (options_global.page_list, i);

				if (ptr_page->hwnd && r_wnd_isvisible (ptr_page->hwnd, FALSE))
				{
					dlg_id = ptr_page->dlg_id;
					break;
				}
			}

			help_opencontext (HELP_CONTEXT_DIALOG, dlg_id);

			SetWindowLongPtrW (hwnd, DWLP_MSGRESULT, TRUE);

			return TRUE;
		}

		case WM_COMMAND:
		{
			switch (LOWORD (wparam))
			{
				case IDCANCEL:
				case IDC_CLOSE:
				{
					EndDialog (hwnd, 0);
					break;
				}

				case IDC_RESET:
				{
					PR_OPTIONS_PAGE ptr_page = NULL;
					WCHAR question[0x200];
					WCHAR hint[RM_CONFIG_RESET_HINT_LENGTH];
					LPCWSTR format = L"Reset page \"%s\" to defaults?";
					ULONG_PTR count = 0;

					HTREEITEM hitem;

					hitem = (HTREEITEM)r_wnd_sendmessage (hwnd, IDC_NAV, TVM_GETNEXTITEM, TVGN_CARET, 0);

					if (hitem)
						ptr_page = (PR_OPTIONS_PAGE)r_treeview_getitemlparam (hwnd, IDC_NAV, hitem);

					if (!ptr_page || !ptr_page->hwnd || (ptr_page->flags & R_OPTIONS_PAGE_NORESET))
						break;

					format = r_locale_getstring (IDS_QUESTION_RESETPAGE);

					// a localized printf format is data: accept it only with exactly one "%s"
					for (LPCWSTR ptr = format; ptr && *ptr; ptr++)
					{
						if (*ptr != L'%')
							continue;

						ptr += 1;

						if (*ptr == L'%')
							continue;

						if (*ptr != L's' || ++count > 1)
						{
							count = 0;
							break;
						}
					}

					if (count != 1)
						format = L"Reset page \"%s\" to defaults?";

					r_str_printf (question, RTL_NUMBER_OF (question), format, r_locale_getstring (ptr_page->locale_id));

					hint[0] = UNICODE_NULL;

					r_wnd_sendmessage (ptr_page->hwnd, 0, RM_CONFIG_RESET_HINT, (WPARAM)ptr_page->dlg_id, (LPARAM)hint);

					hint[RTL_NUMBER_OF (hint) - 1] = UNICODE_NULL;

					if (hint[0])
					{
						if (messagebox_show (hwnd, MB_YESNO | MB_DEFBUTTON2 | MB_ICONWARNING, question, hint) != IDYES)
							break;
					}
					else if (messagebox_show (hwnd, MB_YESNO | MB_DEFBUTTON2 | MB_ICONWARNING, NULL, question) != IDYES)
					{
						break;
					}

					r_wnd_sendmessage (ptr_page->hwnd, 0, RM_CONFIG_RESET, (WPARAM)ptr_page->dlg_id, 0);
					r_wnd_sendmessage (ptr_page->hwnd, 0, RM_LOCALIZE, (WPARAM)ptr_page->dlg_id, 0);

					break;
				}

				case IDC_RESETALL:
				{
					if (options_frame_resetall_ask (hwnd))
						options_frame_resetall_run (hwnd);

					break;
				}
			}

			break;
		}
	}

	return FALSE;
}
