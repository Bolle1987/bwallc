// Copyright (c) 2027 Bolle - https://github.com/Bolle1987
// simplewall: Copyright (c) 2021-2026 Henry++
// Copyright (c) 2012-2026 dmex

#include "lib/routine.h"
#include "ui/search.h"
#include "res/resource.h"
#include "app/app_frame.h"
#include "app/messages.h"
#include "core/appinfo.h"
#include "core/autorule.h"
#include "core/config_keys.h"
#include "core/model.h"
#include "core/rulesfile.h"
#include "core/state.h"
#include "ui/editor/editor.h"
#include "ui/listview.h"
#include "ui/netmon.h"
#include "ui/shortcuts.h"
#include "ui/theme/theme.h"
#include "ui/userrules.h"

// fixed values to match the dark theme of the edit control, which GetSysColor does not expose
#define SEARCH_COLOR_DARK_BORDER RGB (0x5A, 0x5A, 0x5A)

// the box was shown by Ctrl+F while "Always show the search bar" is off
static BOOLEAN s_search_is_temporary = FALSE;
#define SEARCH_COLOR_DARK_HOT RGB (78, 78, 78)
#define SEARCH_COLOR_DARK_PUSHED RGB (99, 99, 99)
#define SEARCH_COLOR_LIGHT_HOT RGB (205, 232, 255)
#define SEARCH_COLOR_LIGHT_PUSHED RGB (153, 209, 255)

#define SEARCH_ICON_FAINT_ALPHA 80

VOID search_initialize (
	_Inout_ PSEARCH_CONTEXT context
)
{
	RECT rect;
	HTHEME htheme;
	LONG cx_border;
	HRESULT status;

	if (!GetWindowRect (context->hwnd, &rect))
		return;

	cx_border = r_dc_getsystemmetrics (SM_CXBORDER, context->dpi_value);

	context->cx_width = r_dc_getsystemmetrics (SM_CXSMICON, context->dpi_value) + r_dc_getdpi (4, context->dpi_value);
	context->cx_border = cx_border;

	if (IsThemeActive ())
	{
		htheme = r_dc_openthemedata (context->hwnd, VSCLASS_EDIT, context->dpi_value);

		if (htheme)
		{
			status = GetThemeInt (htheme, 0, 0, TMT_BORDERSIZE, &context->cx_border);

			if (FAILED (status))
				context->cx_border = cx_border;

			CloseThemeData (htheme);
		}
	}
}

VOID search_create (
	_In_ HWND hwnd
)
{
	PSEARCH_CONTEXT context;
	WCHAR buffer[0x80];

	context = (PSEARCH_CONTEXT)r_mem_allocate (sizeof (SEARCH_CONTEXT));

	BringWindowToTop (hwnd);

	context->hwnd = hwnd;
	context->dpi_value = r_dc_getwindowdpi (hwnd);

	search_initialize (context);

	r_wnd_replacecontext (context->hwnd, SHORT_MAX, context);

	context->wnd_proc = (WNDPROC)GetWindowLongPtrW (context->hwnd, GWLP_WNDPROC);
	SetWindowLongPtrW (context->hwnd, GWLP_WNDPROC, (LONG_PTR)&search_subclassproc);

	r_str_printf (buffer, RTL_NUMBER_OF (buffer), L"%s\u2026", r_locale_getstring (IDS_FIND));

	r_edit_setcuebanner (context->hwnd, 0, buffer);

	search_themechanged (context->hwnd, context);
}

// r_res_loadimage gives straight, not premultiplied BGRA, so fading scales the alpha channel only
static HICON search_loadicon (
	_In_ INT resource_id,
	_In_ LONG width,
	_In_ LONG height,
	_In_ BYTE alpha
)
{
	DIBSECTION dib = {0};
	HBITMAP hbitmap;
	HICON hicon;
	PBYTE bits;
	LONG i;

	if (!NT_SUCCESS (r_res_loadimage (r_sys_getimagebase (), L"PNG", MAKEINTRESOURCE (resource_id), &GUID_ContainerFormatPng, width, height, &hbitmap)))
		return NULL;

	if (alpha != 255 && GetObjectW (hbitmap, sizeof (dib), &dib) == sizeof (dib) && dib.dsBm.bmBits)
	{
		bits = dib.dsBm.bmBits;

		for (i = 0; i < width * height; i++)
			bits[i * 4 + 3] = (BYTE)(bits[i * 4 + 3] * alpha / 255);
	}

	hicon = r_dc_bitmaptoicon (hbitmap, width, height);

	DeleteObject (hbitmap);

	return hicon;
}

static VOID search_replaceicon (
	_Inout_ HICON* hicon_ptr,
	_In_opt_ HICON hicon_new
)
{
	if (!hicon_new)
		return;

	if (*hicon_ptr)
		DestroyIcon (*hicon_ptr);

	*hicon_ptr = hicon_new;
}

VOID search_initializeimages (
	_In_ PSEARCH_CONTEXT context
)
{
	LONG width;
	LONG height;

	context->image_width = r_dc_getsystemmetrics (SM_CXSMICON, context->dpi_value) + r_dc_getdpi (4, context->dpi_value);
	context->image_height = r_dc_getsystemmetrics (SM_CYSMICON, context->dpi_value) + r_dc_getdpi (4, context->dpi_value);

	width = context->image_width;
	height = context->image_height;

	search_replaceicon (&context->hicon_light, search_loadicon (IDP_SEARCH_LIGHT, width, height, 255));
	search_replaceicon (&context->hicon_dark, search_loadicon (IDP_SEARCH_DARK, width, height, 255));
	search_replaceicon (&context->hicon_light_faint, search_loadicon (IDP_SEARCH_LIGHT, width, height, SEARCH_ICON_FAINT_ALPHA));
	search_replaceicon (&context->hicon_dark_faint, search_loadicon (IDP_SEARCH_DARK, width, height, SEARCH_ICON_FAINT_ALPHA));
}

VOID search_themechanged (
	_In_ HWND hwnd,
	_Inout_ PSEARCH_CONTEXT context
)
{
	search_initialize (context);
	search_initializeimages (context);

	CallWindowProcW (context->wnd_proc, hwnd, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN, MAKELPARAM (0, 0));

	SetWindowPos (hwnd, NULL, 0, 0, 0, 0, SWP_NOACTIVATE | SWP_NOMOVE | SWP_NOSIZE | SWP_FRAMECHANGED);

	RedrawWindow (hwnd, NULL, NULL, RDW_FRAME | RDW_INVALIDATE);
}

// the search box is no band of the rebar but a child window of it, shown and hidden as a window
static BOOLEAN search_isshown (
	_In_ HWND hsearch
)
{
	return !!(GetWindowLongPtrW (hsearch, GWL_STYLE) & WS_VISIBLE);
}

static VOID search_showband (
	_In_ HWND hwnd,
	_In_ HWND hsearch,
	_In_ LONG dpi_value,
	_In_ BOOLEAN is_show
)
{
	UNREFERENCED_PARAMETER (dpi_value);

	if (is_show)
	{
		toolbar_setsearchposition (hwnd);

		ShowWindow (hsearch, SW_SHOWNA);

		if (r_wnd_isvisible (hwnd, FALSE))
			SetFocus (hsearch);
	}
	else
	{
		r_ctrl_setstring (hsearch, 0, L"");

		ShowWindow (hsearch, SW_HIDE);
	}
}

VOID search_setvisible (
	_In_ HWND hwnd,
	_In_ HWND hsearch,
	_In_ LONG dpi_value
)
{
	s_search_is_temporary = FALSE;

	search_showband (hwnd, hsearch, dpi_value, r_config_getboolean (CFG_SHOW_SEARCH_BAR, TRUE, NULL));
}

// owned by the main window, so a theme switch reaches it (theme_initialize)
static HWND s_search_htip = NULL;

VOID search_settip (
	_In_ HWND hwnd,
	_In_ LPCWSTR text
)
{
	TTTOOLINFOW tool_info = {0};

	if (!config.hsearchbar || !config.hrebar)
		return;

	if (!s_search_htip)
	{
		s_search_htip = r_ctrl_createtip (hwnd);

		if (s_search_htip)
			r_ctrl_settiptext (s_search_htip, config.hrebar, IDC_SEARCH, (LPWSTR)text);

		return;
	}

	tool_info.cbSize = sizeof (tool_info);
	tool_info.hwnd = config.hrebar;
	tool_info.uId = (UINT_PTR)config.hsearchbar;
	tool_info.hinst = r_sys_getimagebase ();
	tool_info.lpszText = (LPWSTR)text;

	SendMessageW (s_search_htip, TTM_UPDATETIPTEXTW, 0, (LPARAM)&tool_info);
}

VOID search_open (
	_In_ HWND hwnd,
	_In_ HWND hsearch
)
{
	if (!search_isshown (hsearch))
	{
		s_search_is_temporary = TRUE;

		search_showband (hwnd, hsearch, r_dc_getwindowdpi (hwnd), TRUE);
	}

	SetFocus (hsearch);

	r_ctrl_setselection (hsearch, 0, MAKELPARAM (0, -1));
}

static VOID search_hidetemporary (
	_In_ HWND hsearch
)
{
	HWND hmain;

	if (!s_search_is_temporary || r_ctrl_getstringlength (hsearch, 0) || GetFocus () == hsearch)
		return;

	hmain = app_frame_gethwnd ();

	if (!hmain)
		return;

	s_search_is_temporary = FALSE;

	search_showband (hmain, hsearch, r_dc_getwindowdpi (hmain), FALSE);
}

LONG search_getradius (
	_In_ PSEARCH_CONTEXT context,
	_In_ LONG height
)
{
	UNREFERENCED_PARAMETER (height);

	if (!config.hsearchbar || context->hwnd != config.hsearchbar)
		return 0;

	return r_dc_getdpi (R_TABSTYLE_BLOCKRADIUS, context->dpi_value);
}

VOID search_drawwindow (
	_Inout_ PSEARCH_CONTEXT context,
	_In_ LPCRECT wnd_rect,
	_In_ BOOLEAN is_active
)
{
	COLORREF bg_clr, field_clr, border_clr;
	LONG radius;

	radius = search_getradius (context, wnd_rect->bottom - wnd_rect->top);

	if (r_theme_ishighcontrast ())
	{
		bg_clr = GetSysColor (COLOR_BTNFACE);
		field_clr = GetSysColor (COLOR_WINDOW);
		border_clr = GetSysColor (is_active ? COLOR_HOTLIGHT : COLOR_WINDOWTEXT);
	}
	else if (r_theme_isenabled ())
	{
		bg_clr = WND_BACKGROUND_CLR;
		field_clr = WND_BACKGROUND2_CLR; // WM_CTLCOLOREDIT of the dark theme
		border_clr = SEARCH_COLOR_DARK_BORDER;
	}
	else
	{
		bg_clr = GetSysColor (COLOR_BTNFACE);
		field_clr = GetSysColor (COLOR_WINDOW);
		border_clr = theme_getlightshade (50);
	}

	r_dc_fillrect (context->hdc, wnd_rect, bg_clr);

	// the corners outside a round frame show the parent's background, drawn into the buffer with
	// the client area of the box as origin, because the themed rebar is not a flat color
	if (radius > 0)
	{
		POINT client_origin = {0};
		POINT old_origin;
		RECT window_rect;
		RECT area_rect;

		if (GetWindowRect (context->hwnd, &window_rect) && ClientToScreen (context->hwnd, &client_origin))
		{
			client_origin.x -= window_rect.left;
			client_origin.y -= window_rect.top;

			SetRect (&area_rect, -client_origin.x, -client_origin.y, wnd_rect->right - client_origin.x, wnd_rect->bottom - client_origin.y);

			SetViewportOrgEx (context->hdc, client_origin.x, client_origin.y, &old_origin);

			DrawThemeParentBackground (context->hwnd, context->hdc, &area_rect);

			SetViewportOrgEx (context->hdc, old_origin.x, old_origin.y, NULL);
		}
	}

	r_dc_fillroundrect (context->hdc, wnd_rect, radius, field_clr, border_clr);

	if (!r_theme_ishighcontrast () && GetFocus () == context->hwnd)
	{
		RECT line_rect;

		SetRect (&line_rect, wnd_rect->left + radius, wnd_rect->bottom - r_dc_getdpi (2, context->dpi_value), wnd_rect->right - radius, wnd_rect->bottom);

		r_dc_fillrect (context->hdc, &line_rect, theme_geteditfocuscolor ());
	}
}

VOID search_drawbutton (
	_Inout_ PSEARCH_CONTEXT context,
	_In_ HWND hwnd,
	_In_ LPCRECT wnd_rect
)
{
	RECT btn_rect;
	RECT face_rect;
	HICON hicon;
	LONG icon_x, icon_y;

	search_getbuttonrect (context, wnd_rect, &btn_rect);

	icon_x = btn_rect.left + ((btn_rect.right - btn_rect.left) - context->image_width) / 2;
	icon_y = btn_rect.top + ((btn_rect.bottom - btn_rect.top) - context->image_height) / 2;

	face_rect.left = icon_x;
	face_rect.top = icon_y;
	face_rect.right = icon_x + context->image_width;
	face_rect.bottom = icon_y + context->image_height;

	// high contrast is never dark (r_theme_isenabled): the colors of the scheme only
	if (r_theme_ishighcontrast ())
	{
		if (context->is_pushed)
		{
			r_dc_fillroundrect (context->hdc, &face_rect, context->image_width / 2, GetSysColor (COLOR_HIGHLIGHT), GetSysColor (COLOR_HIGHLIGHT));
		}
		else if (context->is_buttonhot)
		{
			r_dc_fillroundrect (context->hdc, &face_rect, context->image_width / 2, GetSysColor (COLOR_WINDOW), GetSysColor (COLOR_HOTLIGHT));
		}

		hicon = (r_dc_getcolorbrightness (GetSysColor (context->is_pushed ? COLOR_HIGHLIGHT : COLOR_WINDOW)) == RGB (0xFF, 0xFF, 0xFF)) ? context->hicon_light : context->hicon_dark;

		DrawIconEx (context->hdc, icon_x, icon_y, hicon, context->image_width, context->image_height, 0, NULL, DI_NORMAL);

		return;
	}

	if (!GetWindowTextLengthW (hwnd))
	{
		hicon = r_theme_isenabled () ? context->hicon_light_faint : context->hicon_dark_faint;

		if (hicon)
		{
			DrawIconEx (context->hdc, icon_x, icon_y, hicon, context->image_width, context->image_height, 0, NULL, DI_NORMAL);

			return;
		}
	}

	if (context->is_pushed)
	{
		r_dc_fillroundrect (context->hdc, &face_rect, context->image_width / 2, r_theme_isenabled () ? SEARCH_COLOR_DARK_PUSHED : SEARCH_COLOR_LIGHT_PUSHED, r_theme_isenabled () ? SEARCH_COLOR_DARK_PUSHED : SEARCH_COLOR_LIGHT_PUSHED);
	}
	else if (context->is_buttonhot)
	{
		r_dc_fillroundrect (context->hdc, &face_rect, context->image_width / 2, r_theme_isenabled () ? SEARCH_COLOR_DARK_HOT : SEARCH_COLOR_LIGHT_HOT, r_theme_isenabled () ? SEARCH_COLOR_DARK_HOT : SEARCH_COLOR_LIGHT_HOT);
	}

	hicon = r_theme_isenabled () ? context->hicon_light : context->hicon_dark;

	DrawIconEx (context->hdc, icon_x, icon_y, hicon, context->image_width, context->image_height, 0, NULL, DI_NORMAL);
}

VOID search_getbuttonrect (
	_In_ PSEARCH_CONTEXT context,
	_In_ LPCRECT wnd_rect,
	_Out_ PRECT btn_rect
)
{
	LONG radius;

	radius = search_getradius (context, wnd_rect->bottom - wnd_rect->top);

	CopyRect (btn_rect, wnd_rect);

	btn_rect->left = wnd_rect->left + context->cx_border + max (radius / 2, r_dc_getdpi (2, context->dpi_value));
	btn_rect->right = btn_rect->left + context->cx_width;
	btn_rect->top += context->cx_border;
	btn_rect->bottom -= context->cx_border;

	// a very narrow control would otherwise produce an inverted rect
	if (btn_rect->right > wnd_rect->right)
		btn_rect->right = wnd_rect->right;

	if (btn_rect->left > btn_rect->right)
		btn_rect->left = btn_rect->right;

	if (btn_rect->bottom < btn_rect->top)
		btn_rect->bottom = btn_rect->top;
}

static LONG search_gettextheight (
	_In_ PSEARCH_CONTEXT context
)
{
	TEXTMETRICW tm = {0};
	HGDIOBJ hold_font;
	HFONT hfont;
	HDC hdc;
	LONG height;

	height = r_dc_getdpi (16, context->dpi_value);

	hdc = GetDC (context->hwnd);

	if (!hdc)
		return height;

	hfont = (HFONT)CallWindowProcW (context->wnd_proc, context->hwnd, WM_GETFONT, 0, 0);

	hold_font = hfont ? SelectObject (hdc, hfont) : NULL;

	if (GetTextMetricsW (hdc, &tm))
		height = tm.tmHeight;

	if (hold_font)
		SelectObject (hdc, hold_font);

	ReleaseDC (context->hwnd, hdc);

	return height;
}

BOOLEAN search_isstringfound (
	_In_opt_ PR_STRINGREF string,
	_In_ PR_STRINGREF search_string,
	_Inout_ PITEM_LISTVIEW_CONTEXT context,
	_Inout_ PBOOLEAN is_changed
)
{
	// an empty field is neutral: it neither matches nor un-hides an item that an earlier,
	// non-empty field has already ruled out
	if (r_obj_isstringempty (string))
		return FALSE;

	if (r_str_findstring (string, search_string, TRUE) != SIZE_MAX)
	{
		if (context->is_hidden)
		{
			context->is_hidden = FALSE;

			*is_changed = TRUE;
		}

		return TRUE;
	}
	else
	{
		if (!context->is_hidden)
		{
			context->is_hidden = TRUE;

			*is_changed = TRUE;
		}
	}

	return FALSE;
}

BOOLEAN search_applyfiltercallback (
	_In_ HWND hwnd,
	_In_ INT listview_id,
	_In_opt_ PR_STRING search_string
)
{
	PITEM_LISTVIEW_CONTEXT context;
	INT item_count;
	BOOLEAN is_changed = FALSE;

	item_count = r_listview_getitemcount (hwnd, listview_id);

	if (!item_count)
		return FALSE;

	for (INT i = 0; i < item_count; i++)
	{
		context = (PITEM_LISTVIEW_CONTEXT)r_listview_getitemlparam (hwnd, listview_id, i);

		if (!context)
			continue;

		if (search_applyfilteritem (hwnd, listview_id, i, context, search_string))
			is_changed = TRUE;
	}

	if (is_changed)
		listview_updateby_id (hwnd, listview_id, PR_UPDATE_NOSETVIEW | PR_UPDATE_FORCE);

	return is_changed;
}

static BOOLEAN search_isautorulefound (
	_In_ ULONG rule_id,
	_Inout_ PITEM_LISTVIEW_CONTEXT context,
	_In_ PR_STRING search_string,
	_Inout_ PBOOLEAN is_changed
)
{
	PITEM_AUTORULE ptr_autorule;
	BOOLEAN is_found;

	ptr_autorule = autorule_getbyid (rule_id);

	if (!ptr_autorule)
		return TRUE; // gone: TRUE leaves the row as it is

	is_found = (ptr_autorule->name && search_isstringfound (&ptr_autorule->name->sr, &search_string->sr, context, is_changed)) ||
		(ptr_autorule->path_pattern && search_isstringfound (&ptr_autorule->path_pattern->sr, &search_string->sr, context, is_changed)) ||
		(ptr_autorule->publisher.subject && search_isstringfound (&ptr_autorule->publisher.subject->sr, &search_string->sr, context, is_changed)) ||
		(!r_obj_isstringempty (ptr_autorule->comment) && search_isstringfound (&ptr_autorule->comment->sr, &search_string->sr, context, is_changed));

	r_obj_dereference (ptr_autorule);

	return is_found;
}

BOOLEAN search_applyfilteritem (
	_In_ HWND hwnd,
	_In_ INT listview_id,
	_In_ INT item_id,
	_Inout_ PITEM_LISTVIEW_CONTEXT context,
	_In_opt_ PR_STRING search_string
)
{
	PITEM_NETWORK ptr_network = NULL;
	PITEM_RULE ptr_rule = NULL;
	PITEM_APP ptr_app = NULL;
	PITEM_LOG ptr_log = NULL;
	PR_STRING string;
	BOOLEAN is_changed = FALSE;

	if (context->is_hidden)
	{
		context->is_hidden = FALSE;

		is_changed = TRUE;
	}

	if (listview_id == IDC_RULE_APPS_ID && r_ctrl_isbuttonchecked (hwnd, IDC_SHOW_SELECTION_ONLY) && !r_listview_isitemchecked (hwnd, listview_id, item_id))
	{
		context->is_hidden = TRUE;
		is_changed = TRUE;

		goto CleanupExit;
	}

	if (r_obj_isstringempty (search_string))
		goto CleanupExit;

	switch (listview_id)
	{
		case IDC_APPS_PROGRAM:
		case IDC_APPS_SERVICE:
		case IDC_APPS_UWP:
		case IDC_APPS_TRUSTED:
		case IDC_RULE_APPS_ID:
		{
			if (listview_id == IDC_RULE_APPS_ID && editor_ismissingrow (context->id_code))
			{
				string = editor_getmissingpath (hwnd, context->id_code);

				if (string)
				{
					search_isstringfound (&string->sr, &search_string->sr, context, &is_changed);

					r_obj_dereference (string);
				}

				goto CleanupExit;
			}

			ptr_app = rulesfile_getappitem ((ULONG)context->id_code);

			if (!ptr_app)
				goto CleanupExit;

			{
				BOOLEAN is_found;

				string = appinfo_getdisplayname (ptr_app);

				if (string)
				{
					is_found = search_isstringfound (&string->sr, &search_string->sr, context, &is_changed);

					r_obj_dereference (string);

					if (is_found)
						goto CleanupExit;
				}
			}

			if (ptr_app->real_path && search_isstringfound (&ptr_app->real_path->sr, &search_string->sr, context, &is_changed))
				goto CleanupExit;

			if (!r_obj_isstringempty (ptr_app->comment) && search_isstringfound (&ptr_app->comment->sr, &search_string->sr, context, &is_changed))
				goto CleanupExit;

			break;
		}

		case IDC_RULES_BLOCKLIST:
		case IDC_RULES_SYSTEM:
		case IDC_RULES_CUSTOM:
		case IDC_APP_RULES_ID:
		{
			if (listview_id == IDC_RULES_CUSTOM && userrules_ispathrow (context->id_code))
			{
				if (search_isautorulefound ((ULONG)(context->id_code & ~USERRULES_PATHROW), context, search_string, &is_changed))
					goto CleanupExit;

				break;
			}

			ptr_rule = (listview_id == IDC_APP_RULES_ID) ? editor_getapprule (hwnd, context->id_code) : rulesfile_getrulebyid (context->id_code);

			if (!ptr_rule)
				goto CleanupExit;

			if (ptr_rule->name && search_isstringfound (&ptr_rule->name->sr, &search_string->sr, context, &is_changed))
				goto CleanupExit;

			if (ptr_rule->rule_remote && search_isstringfound (&ptr_rule->rule_remote->sr, &search_string->sr, context, &is_changed))
				goto CleanupExit;

			if (ptr_rule->rule_local && search_isstringfound (&ptr_rule->rule_local->sr, &search_string->sr, context, &is_changed))
				goto CleanupExit;

			if (ptr_rule->protocol_str && search_isstringfound (&ptr_rule->protocol_str->sr, &search_string->sr, context, &is_changed))
				goto CleanupExit;

			if (!r_obj_isstringempty (ptr_rule->comment) && search_isstringfound (&ptr_rule->comment->sr, &search_string->sr, context, &is_changed))
				goto CleanupExit;

			break;
		}

		case IDC_AUTORULES:
		{
			if (search_isautorulefound ((ULONG)context->id_code, context, search_string, &is_changed))
				goto CleanupExit;

			break;
		}

		case IDC_NETWORK:
		{
			ptr_network = netmon_getitem ((ULONG)context->id_code);

			if (!ptr_network)
				goto CleanupExit;

			if (ptr_network->path && search_isstringfound (&ptr_network->path->sr, &search_string->sr, context, &is_changed))
				goto CleanupExit;

			string = (PR_STRING)_InterlockedCompareExchangePointer ((volatile PVOID_PTR)&ptr_network->local_addr_str, NULL, NULL);

			if (string)
			{
				if (search_isstringfound (&string->sr, &search_string->sr, context, &is_changed))
					goto CleanupExit;
			}

			string = (PR_STRING)_InterlockedCompareExchangePointer ((volatile PVOID_PTR)&ptr_network->local_host_str, NULL, NULL);

			if (string)
			{
				if (search_isstringfound (&string->sr, &search_string->sr, context, &is_changed))
					goto CleanupExit;
			}

			string = (PR_STRING)_InterlockedCompareExchangePointer ((volatile PVOID_PTR)&ptr_network->remote_addr_str, NULL, NULL);

			if (string)
			{
				if (search_isstringfound (&string->sr, &search_string->sr, context, &is_changed))
					goto CleanupExit;
			}

			string = (PR_STRING)_InterlockedCompareExchangePointer ((volatile PVOID_PTR)&ptr_network->remote_host_str, NULL, NULL);

			if (string)
			{
				if (search_isstringfound (&string->sr, &search_string->sr, context, &is_changed))
					goto CleanupExit;
			}

			if (ptr_network->protocol_str && search_isstringfound (&ptr_network->protocol_str->sr, &search_string->sr, context, &is_changed))
				goto CleanupExit;

			break;
		}

		case IDC_LOG:
		{
			ptr_log = rulesfile_getlogitem ((ULONG)context->id_code);

			if (!ptr_log)
				goto CleanupExit;

			if (ptr_log->path && search_isstringfound (&ptr_log->path->sr, &search_string->sr, context, &is_changed))
				goto CleanupExit;

			if (ptr_log->filter_name && search_isstringfound (&ptr_log->filter_name->sr, &search_string->sr, context, &is_changed))
				goto CleanupExit;

			if (ptr_log->layer_name && search_isstringfound (&ptr_log->layer_name->sr, &search_string->sr, context, &is_changed))
				goto CleanupExit;

			if (ptr_log->username && search_isstringfound (&ptr_log->username->sr, &search_string->sr, context, &is_changed))
				goto CleanupExit;

			string = (PR_STRING)_InterlockedCompareExchangePointer ((volatile PVOID_PTR)&ptr_log->local_addr_str, NULL, NULL);

			if (string)
			{
				if (search_isstringfound (&string->sr, &search_string->sr, context, &is_changed))
					goto CleanupExit;
			}

			string = (PR_STRING)_InterlockedCompareExchangePointer ((volatile PVOID_PTR)&ptr_log->local_host_str, NULL, NULL);

			if (string)
			{
				if (search_isstringfound (&string->sr, &search_string->sr, context, &is_changed))
					goto CleanupExit;
			}

			string = (PR_STRING)_InterlockedCompareExchangePointer ((volatile PVOID_PTR)&ptr_log->remote_addr_str, NULL, NULL);

			if (string)
			{
				if (search_isstringfound (&string->sr, &search_string->sr, context, &is_changed))
					goto CleanupExit;
			}

			string = (PR_STRING)_InterlockedCompareExchangePointer ((volatile PVOID_PTR)&ptr_log->remote_host_str, NULL, NULL);

			if (string)
			{
				if (search_isstringfound (&string->sr, &search_string->sr, context, &is_changed))
					goto CleanupExit;
			}

			if (ptr_log->protocol_str && search_isstringfound (&ptr_log->protocol_str->sr, &search_string->sr, context, &is_changed))
				goto CleanupExit;

			break;
		}
	}

CleanupExit:

	if (is_changed)
		r_listview_setitem (hwnd, listview_id, item_id, 0, NULL, I_IMAGECALLBACK, I_GROUPIDCALLBACK, I_DEFAULT);

	if (ptr_network)
		r_obj_dereference (ptr_network);

	if (ptr_rule)
		r_obj_dereference (ptr_rule);

	if (ptr_app)
		r_obj_dereference (ptr_app);

	if (ptr_log)
		r_obj_dereference (ptr_log);

	return is_changed;
}

VOID search_applyfilter (
	_In_ HWND hwnd,
	_In_ INT listview_id,
	_In_opt_ PR_STRING search_string
)
{
	// keep in step with the enumeration in search_applyfilteritem
	switch (listview_id)
	{
		case IDC_APPS_PROGRAM:
		case IDC_APPS_SERVICE:
		case IDC_APPS_UWP:
		case IDC_APPS_TRUSTED:
		case IDC_RULES_BLOCKLIST:
		case IDC_RULES_SYSTEM:
		case IDC_RULES_CUSTOM:
		case IDC_AUTORULES:
		case IDC_NETWORK:
		case IDC_LOG:
		case IDC_RULE_APPS_ID:
		case IDC_APP_RULES_ID:
			break;

		default:
			return;
	}

	search_applyfiltercallback (hwnd, listview_id, search_string);

	if (userrules_islistview (listview_id) && userrules_getview () == USERRULES_VIEW_SEPARATE)
	{
		search_applyfiltercallback (hwnd, userrules_getotherlist (listview_id), search_string);

		userrules_update (hwnd);
	}
}


static BOOLEAN s_search_filter_pending = FALSE;
static INT s_search_filter_listviewid = 0;
static HWND s_search_filter_hwnd = NULL;

VOID search_queuefilter (
	_In_ HWND hwnd,
	_In_ INT listview_id
)
{
	// a still pending filter belongs to the listview that was active when it was queued.
	// a tab switch inside the debounce window would otherwise apply the old keystrokes to
	// the newly selected listview, so flush the pending one against its own listview first
	if (s_search_filter_pending && s_search_filter_hwnd && (s_search_filter_hwnd != hwnd || s_search_filter_listviewid != listview_id))
		search_flushfilter (s_search_filter_hwnd);

	s_search_filter_pending = TRUE;
	s_search_filter_listviewid = listview_id;
	s_search_filter_hwnd = hwnd;

	// re-arming a running timer with the same id restarts its countdown, so only the last keystroke
	// within the delay filters; config.search_string is read at flush time
	SetTimer (hwnd, TIMERID_SEARCH_FILTER, SEARCH_FILTER_DEBOUNCE_MSEC, NULL);
}

VOID search_flushfilter (
	_In_ HWND hwnd
)
{
	if (!s_search_filter_pending)
		return;

	KillTimer (hwnd, TIMERID_SEARCH_FILTER);

	s_search_filter_pending = FALSE;

	search_applyfilter (s_search_filter_hwnd ? s_search_filter_hwnd : hwnd, s_search_filter_listviewid, config.search_string);

	s_search_filter_hwnd = NULL;
}

BOOLEAN search_ontimer (
	_In_ HWND hwnd,
	_In_ UINT_PTR timer_id
)
{
	if (timer_id != TIMERID_SEARCH_FILTER)
		return FALSE;

	KillTimer (hwnd, TIMERID_SEARCH_FILTER);

	if (s_search_filter_pending)
	{
		s_search_filter_pending = FALSE;

		search_applyfilter (s_search_filter_hwnd ? s_search_filter_hwnd : hwnd, s_search_filter_listviewid, config.search_string);

		s_search_filter_hwnd = NULL;
	}

	return TRUE;
}

VOID search_createbufferedcontext (
	_Inout_ PSEARCH_CONTEXT context,
	_In_ HDC hdc,
	_In_ LPCRECT buf_rect
)
{
	context->hdc = CreateCompatibleDC (hdc);

	if (!context->hdc)
		return;

	CopyRect (&context->rect, buf_rect);

	context->hbitmap = CreateCompatibleBitmap (hdc, context->rect.right, context->rect.bottom);

	context->old_bitmap = (HBITMAP)SelectObject (context->hdc, context->hbitmap);
}

VOID search_destroybufferedcontext (
	_Inout_ PSEARCH_CONTEXT context
)
{
	if (context->hdc && context->old_bitmap)
		SelectObject (context->hdc, context->old_bitmap);

	SAFE_DELETE_OBJECT (context->hbitmap);

	SAFE_DELETE_DC (context->hdc);
}

#define SEARCH_MENU_UNDO 1
#define SEARCH_MENU_CUT 2
#define SEARCH_MENU_COPY 3
#define SEARCH_MENU_PASTE 4
#define SEARCH_MENU_DELETE 5
#define SEARCH_MENU_SELECTALL 6
#define SEARCH_MENU_SHOWALWAYS 7

static VOID search_formatmenuitem (
	_Out_writes_ (buffer_size) LPWSTR buffer,
	_In_ ULONG_PTR buffer_size,
	_In_ LPWSTR locale_id,
	_In_ BYTE modifiers,
	_In_ WORD key
)
{
	WCHAR keys[64];

	shortcuts_formatkey (modifiers, key, keys, RTL_NUMBER_OF (keys));

	r_str_printf (buffer, buffer_size, L"%s\t%s", r_locale_getstring (locale_id), keys);
}

static VOID search_showcontextmenu (
	_In_ HWND hwnd,
	_In_ LPARAM lparam
)
{
	WCHAR buffer[128];
	HMENU hmenu;
	HWND hmain;
	POINT point;
	RECT rect;
	DWORD start = 0;
	DWORD end = 0;
	LONG_PTR style;
	INT length;
	INT command_id;
	BOOLEAN is_readonly;
	BOOLEAN is_password;
	BOOLEAN is_selection;
	BOOLEAN is_showalways;

	hmain = app_frame_gethwnd ();

	if (!hmain)
		return;

	if (GetFocus () != hwnd)
		SetFocus (hwnd);

	hmenu = CreatePopupMenu ();

	if (!hmenu)
		return;

	style = GetWindowLongPtrW (hwnd, GWL_STYLE);

	is_readonly = !!(style & ES_READONLY);
	is_password = !!(style & ES_PASSWORD);

	SendMessageW (hwnd, EM_GETSEL, (WPARAM)&start, (LPARAM)&end);

	length = GetWindowTextLengthW (hwnd);
	is_selection = (start != end);
	is_showalways = r_config_getboolean (CFG_SHOW_SEARCH_BAR, TRUE, NULL);

	search_formatmenuitem (buffer, RTL_NUMBER_OF (buffer), IDS_UNDO, FCONTROL, 'Z');
	r_menu_additem (hmenu, SEARCH_MENU_UNDO, buffer);

	r_menu_addseparator (hmenu);

	search_formatmenuitem (buffer, RTL_NUMBER_OF (buffer), IDS_CUT, FCONTROL, 'X');
	r_menu_additem (hmenu, SEARCH_MENU_CUT, buffer);

	search_formatmenuitem (buffer, RTL_NUMBER_OF (buffer), IDS_COPY, FCONTROL, 'C');
	r_menu_additem (hmenu, SEARCH_MENU_COPY, buffer);

	search_formatmenuitem (buffer, RTL_NUMBER_OF (buffer), IDS_PASTE, FCONTROL, 'V');
	r_menu_additem (hmenu, SEARCH_MENU_PASTE, buffer);

	search_formatmenuitem (buffer, RTL_NUMBER_OF (buffer), IDS_DELETE, 0, VK_DELETE);
	r_menu_additem (hmenu, SEARCH_MENU_DELETE, buffer);

	r_menu_addseparator (hmenu);

	search_formatmenuitem (buffer, RTL_NUMBER_OF (buffer), IDS_SELECT_ALL, FCONTROL, 'A');
	r_menu_additem (hmenu, SEARCH_MENU_SELECTALL, buffer);

	r_menu_addseparator (hmenu);

	r_menu_additem (hmenu, SEARCH_MENU_SHOWALWAYS, r_locale_getstring (IDS_SHOWSEARCHBAR_CHK));

	r_menu_enableitem (hmenu, SEARCH_MENU_UNDO, FALSE, !is_readonly && !!SendMessageW (hwnd, EM_CANUNDO, 0, 0));
	r_menu_enableitem (hmenu, SEARCH_MENU_CUT, FALSE, !is_readonly && !is_password && is_selection);
	r_menu_enableitem (hmenu, SEARCH_MENU_COPY, FALSE, !is_password && is_selection);
	r_menu_enableitem (hmenu, SEARCH_MENU_PASTE, FALSE, !is_readonly && IsClipboardFormatAvailable (CF_UNICODETEXT));
	r_menu_enableitem (hmenu, SEARCH_MENU_DELETE, FALSE, !is_readonly && is_selection);
	r_menu_enableitem (hmenu, SEARCH_MENU_SELECTALL, FALSE, length && !(start == 0 && (INT)end == length));

	r_menu_checkitem (hmenu, SEARCH_MENU_SHOWALWAYS, 0, MF_BYCOMMAND, is_showalways);

	if (lparam == -1)
	{
		if (GetCaretPos (&point))
		{
			ClientToScreen (hwnd, &point);

			if (GetWindowRect (hwnd, &rect))
				point.y = rect.bottom;
		}
		else if (GetWindowRect (hwnd, &rect))
		{
			point.x = rect.left;
			point.y = rect.bottom;
		}
		else
		{
			GetCursorPos (&point);
		}
	}
	else
	{
		point.x = GET_X_LPARAM (lparam);
		point.y = GET_Y_LPARAM (lparam);
	}

	command_id = r_menu_popup (hmenu, hwnd, &point, FALSE);

	DestroyMenu (hmenu);

	switch (command_id)
	{
		case SEARCH_MENU_UNDO:
		{
			SendMessageW (hwnd, WM_UNDO, 0, 0);
			break;
		}

		case SEARCH_MENU_CUT:
		{
			SendMessageW (hwnd, WM_CUT, 0, 0);
			break;
		}

		case SEARCH_MENU_COPY:
		{
			SendMessageW (hwnd, WM_COPY, 0, 0);
			break;
		}

		case SEARCH_MENU_PASTE:
		{
			SendMessageW (hwnd, WM_PASTE, 0, 0);
			break;
		}

		case SEARCH_MENU_DELETE:
		{
			SendMessageW (hwnd, WM_CLEAR, 0, 0);
			break;
		}

		case SEARCH_MENU_SELECTALL:
		{
			SendMessageW (hwnd, EM_SETSEL, 0, (LPARAM)-1);
			break;
		}

		case SEARCH_MENU_SHOWALWAYS:
		{
			// the focus goes to the main window before the box is hidden
			if (is_showalways)
				SetFocus (hmain);

			r_ctrl_sendcommand (hmain, IDM_SHOWSEARCHBAR_CHK, 0);

			break;
		}
	}
}

LRESULT CALLBACK search_subclassproc (
	_In_ HWND hwnd,
	_In_ UINT msg,
	_In_ WPARAM wparam,
	_In_ LPARAM lparam
)
{
	PSEARCH_CONTEXT context;
	WNDPROC wnd_proc;

	context = (PSEARCH_CONTEXT)r_wnd_getcontext (hwnd, SHORT_MAX);

	if (!context)
		return DefWindowProcW (hwnd, msg, wparam, lparam);

	wnd_proc = context->wnd_proc;

	switch (msg)
	{
		case WM_NCDESTROY:
		{
			SAFE_DELETE_ICON (context->hicon_light);
			SAFE_DELETE_ICON (context->hicon_dark);
			SAFE_DELETE_ICON (context->hicon_light_faint);
			SAFE_DELETE_ICON (context->hicon_dark_faint);

			r_wnd_removecontext (context->hwnd, SHORT_MAX);

			SetWindowLongPtrW (hwnd, GWLP_WNDPROC, (LONG_PTR)wnd_proc);

			search_destroybufferedcontext (context);

			r_mem_free (context);

			break;
		}

		case WM_ERASEBKGND:
		{
			return TRUE;
		}

		case WM_NCCALCSIZE:
		{
			LPRECT client_rect;
			LRESULT result;
			RECT window_rect;
			RECT btn_rect;
			LONG text_height;
			LONG height;
			LONG radius;

			client_rect = wparam ? &((LPNCCALCSIZE_PARAMS)lparam)->rgrc[0] : (LPRECT)lparam;

			// the new window rect, before Windows makes it the client rect
			window_rect = *client_rect;

			result = CallWindowProcW (wnd_proc, hwnd, msg, wparam, lparam);

			search_getbuttonrect (context, &window_rect, &btn_rect);

			height = window_rect.bottom - window_rect.top;
			radius = search_getradius (context, height);
			text_height = search_gettextheight (context) + r_dc_getdpi (2, context->dpi_value);

			client_rect->left = btn_rect.right + r_dc_getdpi (2, context->dpi_value);
			client_rect->right = window_rect.right - context->cx_border - max (radius / 2, r_dc_getdpi (4, context->dpi_value));

			if (height - 2 * context->cx_border > text_height)
			{
				client_rect->top = window_rect.top + (height - text_height) / 2;
				client_rect->bottom = client_rect->top + text_height;
			}

			if (client_rect->right < client_rect->left)
				client_rect->right = client_rect->left;

			return result;
		}

		case WM_NCPAINT:
		{
			RECT buf_rect, wnd_rect, screen_rect, client_rect;
			HRGN hrgn;
			HDC hdc;
			ULONG flags = DCX_WINDOW | DCX_CACHE | DCX_USESTYLE;
			LONG height, width;

			if (!GetWindowRect (hwnd, &wnd_rect))
				break;

			screen_rect = wnd_rect;

			width = r_calc_rectwidth (&wnd_rect);
			height = r_calc_rectheight (&wnd_rect);

			if (height <= 0 || width <= 0)
				break;

			hrgn = (HRGN)wparam;

			if (hrgn == HRGN_FULL)
				hrgn = NULL;

			if (hrgn)
				flags |= DCX_INTERSECTRGN | DCX_NODELETERGN;

			hdc = GetDCEx (hwnd, hrgn, flags);

			if (hdc)
			{
				OffsetRect (&wnd_rect, -wnd_rect.left, -wnd_rect.top);

				SetRect (&buf_rect, 0, 0, width, height);

				if (context->hdc && (context->rect.right < buf_rect.right || context->rect.bottom < buf_rect.bottom))
					search_destroybufferedcontext (context);

				if (!context->hdc)
					search_createbufferedcontext (context, hdc, &buf_rect);

				if (!context->hdc)
				{
					ReleaseDC (hwnd, hdc);

					break;
				}

				if (GetClientRect (hwnd, &client_rect))
				{
					MapWindowPoints (hwnd, NULL, (LPPOINT)&client_rect, 2);

					OffsetRect (&client_rect, -screen_rect.left, -screen_rect.top);

					ExcludeClipRect (hdc, client_rect.left, client_rect.top, client_rect.right, client_rect.bottom);
				}

				search_drawwindow (context, &wnd_rect, (context->is_mouseactive && context->is_hot) || GetFocus () == hwnd);
				search_drawbutton (context, hwnd, &wnd_rect);

				BitBlt (hdc, 0, 0, buf_rect.right, buf_rect.bottom, context->hdc, 0, 0, SRCCOPY);

				ReleaseDC (hwnd, hdc);
			}

			return 0;
		}

		case WM_NCHITTEST:
		{
			RECT btn_rect, wnd_rect;
			POINT point = {0};

			point.x = GET_X_LPARAM (lparam);
			point.y = GET_Y_LPARAM (lparam);

			if (!GetWindowRect (hwnd, &wnd_rect))
				break;

			search_getbuttonrect (context, &wnd_rect, &btn_rect);

			if (PtInRect (&btn_rect, point))
				return HTBORDER;

			break;
		}

		case WM_NCLBUTTONDOWN:
		{
			RECT btn_rect, wnd_rect;
			POINT point = {0};

			point.x = GET_X_LPARAM (lparam);
			point.y = GET_Y_LPARAM (lparam);

			if (!GetWindowRect (hwnd, &wnd_rect))
				break;

			search_getbuttonrect (context, &wnd_rect, &btn_rect);

			context->is_pushed = PtInRect (&btn_rect, point);

			SetCapture (hwnd);

			RedrawWindow (hwnd, NULL, NULL, RDW_FRAME | RDW_INVALIDATE);

			break;
		}

		case WM_LBUTTONUP:
		{
			RECT btn_rect, wnd_rect;
			POINT point = {0};
			ULONG position;

			position = GetMessagePos ();

			point.x = GET_X_LPARAM (position);
			point.y = GET_Y_LPARAM (position);

			if (!GetWindowRect (hwnd, &wnd_rect))
				break;

			search_getbuttonrect (context, &wnd_rect, &btn_rect);

			if (PtInRect (&btn_rect, point))
			{
				SetFocus (hwnd);

				r_ctrl_setstring (hwnd, 0, L"");
			}

			if (GetCapture () == hwnd)
			{
				context->is_pushed = FALSE;

				ReleaseCapture ();
			}

			RedrawWindow (hwnd, NULL, NULL, RDW_FRAME | RDW_INVALIDATE);

			break;
		}

		case WM_CUT:
		case WM_CLEAR:
		case WM_PASTE:
		case WM_UNDO:
		case WM_KEYUP:
		case WM_SETTEXT:
		{
			LRESULT result = CallWindowProcW (wnd_proc, hwnd, msg, wparam, lparam);

			RedrawWindow (hwnd, NULL, NULL, RDW_FRAME | RDW_INVALIDATE);

			return result;
		}

		case WM_SETFONT:
		{
			LRESULT result = CallWindowProcW (wnd_proc, hwnd, msg, wparam, lparam);

			SetWindowPos (hwnd, NULL, 0, 0, 0, 0, SWP_NOACTIVATE | SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_FRAMECHANGED);

			return result;
		}

		case WM_SETTINGCHANGE:
		case WM_SYSCOLORCHANGE:
		case WM_THEMECHANGED:
		case WM_DPICHANGED_AFTERPARENT:
		{
			if (msg == WM_DPICHANGED_AFTERPARENT)
				context->dpi_value = r_dc_getwindowdpi (context->hwnd);

			search_themechanged (hwnd, context);

			break;
		}

		case WM_MOUSEMOVE:
		case WM_NCMOUSEMOVE:
		{
			TRACKMOUSEEVENT tme = {0};
			RECT btn_rect, wnd_rect;
			POINT point = {0};
			ULONG position;

			position = GetMessagePos ();

			point.x = GET_X_LPARAM (position);
			point.y = GET_Y_LPARAM (position);

			if (!GetWindowRect (hwnd, &wnd_rect))
				break;

			context->is_hot = PtInRect (&wnd_rect, point);

			search_getbuttonrect (context, &wnd_rect, &btn_rect);

			context->is_buttonhot = PtInRect (&btn_rect, point);

			if (!context->is_mouseactive)
			{
				tme.cbSize = sizeof (TRACKMOUSEEVENT);
				tme.dwFlags = TME_LEAVE | TME_NONCLIENT;
				tme.hwndTrack = hwnd;
				tme.dwHoverTime = 0;

				context->is_mouseactive = TRUE;

				TrackMouseEvent (&tme);
			}

			RedrawWindow (hwnd, NULL, NULL, RDW_FRAME | RDW_INVALIDATE);

			break;
		}

		case WM_MOUSELEAVE:
		case WM_NCMOUSELEAVE:
		{
			RECT btn_rect, wnd_rect;
			POINT point;

			context->is_mouseactive = FALSE;

			if (!GetCursorPos (&point))
				break;

			if (!GetWindowRect (hwnd, &wnd_rect))
				break;

			search_getbuttonrect (context, &wnd_rect, &btn_rect);

			context->is_hot = PtInRect (&wnd_rect, point);
			context->is_buttonhot = PtInRect (&btn_rect, point);

			RedrawWindow (hwnd, NULL, NULL, RDW_FRAME | RDW_INVALIDATE);

			break;
		}

		case WM_CHAR:
		{
			// Suppress the WM_CHAR produced by Ctrl+Backspace (dmex).
			if (wparam == VK_F16 && GetAsyncKeyState (VK_CONTROL) < 0)
				return 1;

			// swallow the WM_CHAR of VK_ESCAPE (handled in WM_KEYDOWN below), otherwise
			// the default edit control proc receives the ESC character and beeps
			if (wparam == VK_ESCAPE)
				return 1;

			break;
		}

		case WM_KEYDOWN:
		{
			if (wparam == VK_ESCAPE)
			{
				if (s_search_is_temporary && !r_ctrl_getstringlength (hwnd, 0))
				{
					HWND hmain = app_frame_gethwnd ();

					if (hmain)
						SetFocus (hmain);

					return 0;
				}

				r_ctrl_setstring (hwnd, 0, L"");

				return 0;
			}

			break;
		}

		case WM_KILLFOCUS:
		{
			if (s_search_is_temporary)
				PostMessageW (hwnd, WM_SEARCH_HIDETEMPORARY, 0, 0);

			break;
		}

		case WM_SEARCH_HIDETEMPORARY:
		{
			search_hidetemporary (hwnd);
			return 0;
		}

		case WM_CONTEXTMENU:
		{
			if (config.hsearchbar && hwnd == config.hsearchbar)
			{
				search_showcontextmenu (hwnd, lparam);
				return 0;
			}

			break;
		}

		case WM_GETDLGCODE:
		{
			// intercept esc key (otherwise it would get sent to parent window)
			if (wparam == VK_ESCAPE && ((MSG*)lparam)->message == WM_KEYDOWN)
				return DLGC_WANTMESSAGE;

			break;
		}
	}

	return CallWindowProcW (wnd_proc, hwnd, msg, wparam, lparam);
}
