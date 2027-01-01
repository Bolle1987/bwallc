// theme.c
// bwall classic user interface, from Henry++'s routine library
//
// Copyright (c) 2012-2025 Henry++

#include "lib/routine.h"
#include "ui/theme/theme.h"
#include "app/app_frame.h"
#include "ui/theme/theme_internal.h"

HBRUSH theme_bg_brush = NULL;

VOID theme_cleanup (
	_In_ HWND hwnd,
	_In_ PR_THEME_CONTEXT context
)
{
	r_wnd_removecontext (hwnd, 666);
	r_wnd_removesubclass (hwnd, GWLP_WNDPROC);

	if (context->htheme)
		CloseThemeData (context->htheme);

	r_mem_free (context);
}

// OpenThemeData falls back to the plain class for an unknown sub-application name (older Windows
// 10), so the dark class counts only if its colors differ from the plain one; *cache -1 = not asked yet
static BOOLEAN theme_isdarkclassavailable (
	_In_ HWND hwnd,
	_In_ LPCWSTR dark_class,
	_In_ LPCWSTR base_class,
	_In_ INT part_id,
	_In_ INT state_id,
	_Inout_ PLONG cache
)
{
	HTHEME htheme_dark;
	HTHEME htheme_base;
	COLORREF clr_dark;
	COLORREF clr_base;
	BOOLEAN is_different = FALSE;
	INT props[] = {TMT_TEXTCOLOR, TMT_FILLCOLOR, TMT_FILLCOLORHINT, TMT_EDGEFILLCOLOR};

	if (*cache != -1)
		return !!*cache;

	htheme_dark = OpenThemeData (hwnd, dark_class);
	htheme_base = OpenThemeData (hwnd, base_class);

	if (htheme_dark && htheme_base)
	{
		for (ULONG_PTR i = 0; i < RTL_NUMBER_OF (props) && !is_different; i++)
		{
			clr_dark = clr_base = 0;

			if (SUCCEEDED (GetThemeColor (htheme_dark, part_id, state_id, props[i], &clr_dark)) &&
				SUCCEEDED (GetThemeColor (htheme_base, part_id, state_id, props[i], &clr_base)))
			{
				is_different = (clr_dark != clr_base);
			}
		}
	}

	if (htheme_dark)
		CloseThemeData (htheme_dark);

	if (htheme_base)
		CloseThemeData (htheme_base);

	*cache = is_different;

	return is_different;
}

// Newer Windows 11 builds carry a dark tab style ("DarkMode_DarkTheme")
static BOOLEAN theme_isdarktabavailable (
	_In_ HWND hwnd
)
{
	static LONG is_available = -1;

	return theme_isdarkclassavailable (hwnd, L"DarkMode_DarkTheme::Tab", L"Tab", TABP_TABITEM, TIS_NORMAL, &is_available);
}

// The dark header style ("DarkMode_ItemsView", the one of Explorer's dark mode) exists
// from Windows 10 1809 on; its header parts are images, so the color test above cannot tell it
static BOOLEAN theme_isdarkheaderavailable ()
{
	return r_sys_isosversiongreaterorequal (WINDOWS_10_RS5);
}

static BOOLEAN theme_gettextstylecolors (
	_In_ HWND hctrl,
	_Out_ LPCOLORREF text_clr,
	_Out_ LPCOLORREF bg_clr
);

#define R_THEME_HEADERTEXT_SUBCLASS_ID 0x4D48
#define R_THEME_EMPTYLIST_SUBCLASS_ID 0x454C
#define R_THEME_COMBOLIST_SUBCLASS_ID 0x434C
#define R_THEME_UPDOWN_SUBCLASS_ID 0x5544
#define R_THEME_STATIC_SUBCLASS_ID 0x5354

BOOL CALLBACK theme_enumchildwindows (
	_In_ HWND hwnd,
	_In_ LPARAM context
)
{
	WINDOWPLACEMENT pos = {0};
	COLORSCHEME scheme = {0};
	COMBOBOXINFO info = {0};
	PR_STRING class_name;
	LONG_PTR ex_style;
	LONG_PTR style;
	HWND htip;
	BOOLEAN is_enable;

	is_enable = !!context;

	class_name = r_wnd_getclassname (hwnd);

	if (!class_name)
		return TRUE;

	if (r_str_isequal2 (&class_name->sr, L"#32770", TRUE))
	{
		if (r_sys_isosversiongreaterorequal (WINDOWS_10_RS5) && (r_wnd_getstyle (hwnd, GWL_STYLE) & WS_CHILD))
			r_theme_setdarkmode (hwnd, is_enable);

		theme_initialize (hwnd, is_enable);
	}
	else if (r_str_isequal2 (&class_name->sr, REBARCLASSNAME, TRUE))
	{
		theme_initializecontext (hwnd, NULL, &theme_rebar_subclassproc, is_enable);
	}
	else if (r_str_isequal2 (&class_name->sr, STATUSCLASSNAME, TRUE))
	{
		theme_initializecontext (hwnd, VSCLASS_STATUS, &theme_statusbar_subclassproc, TRUE); // flat in every theme
	}
	else if (r_str_isequal2 (&class_name->sr, TOOLBARCLASSNAME, TRUE))
	{
		scheme.dwSize = sizeof (COLORSCHEME);

		scheme.clrBtnHighlight = is_enable ? WND_TEXT_CLR : CLR_DEFAULT;
		scheme.clrBtnShadow = is_enable ? WND_TEXT_CLR : CLR_DEFAULT;

		r_toolbar_setcolorscheme (hwnd, 0, &scheme);

		if (r_sys_isosversiongreaterorequal (WINDOWS_10_RS5))
		{
			htip = r_toolbar_gettooltips (hwnd, 0);

			if (htip)
				r_theme_setdarkmode (htip, is_enable);
		}
	}
	else if (r_str_isequal2 (&class_name->sr, UPDOWN_CLASS, TRUE))
	{
		if (r_sys_isosversiongreaterorequal (WINDOWS_10_RS5))
			r_theme_setdarkmode (hwnd, is_enable);

		if (is_enable)
		{
			SetWindowSubclass (hwnd, &theme_updown_subclassproc, R_THEME_UPDOWN_SUBCLASS_ID, 0);
		}
		else
		{
			RemoveWindowSubclass (hwnd, &theme_updown_subclassproc, R_THEME_UPDOWN_SUBCLASS_ID);
		}
	}
	else if (r_str_isequal2 (&class_name->sr, WC_BUTTON, TRUE))
	{
		style = r_wnd_getstyle (hwnd, GWL_STYLE);

		switch (style & BS_TYPEMASK)
		{
			case BS_CHECKBOX:
			case BS_AUTOCHECKBOX:
			case BS_3STATE:
			case BS_AUTO3STATE:
			case BS_RADIOBUTTON:
			case BS_AUTORADIOBUTTON:
			case BS_PUSHBUTTON:
			case BS_DEFPUSHBUTTON:
			case BS_SPLITBUTTON:
			case BS_DEFSPLITBUTTON:
			{
				if (r_sys_isosversiongreaterorequal (WINDOWS_10_RS5))
					r_theme_setdarkmode (hwnd, is_enable);

				break;
			}

			case BS_GROUPBOX:
			{
				theme_initializecontext (hwnd, VSCLASS_BUTTON, &theme_groupbox_subclassproc, is_enable || theme_isoptionsgroupbox (hwnd));
				break;
			}
		}
	}
	else if (r_str_isequal2 (&class_name->sr, WC_COMBOBOX, TRUE))
	{
		if (r_sys_isosversiongreaterorequal (WINDOWS_10_RS5))
		{
			style = r_wnd_getstyle (hwnd, GWL_STYLE);

			if ((style & CBS_DROPDOWNLIST) == CBS_DROPDOWNLIST || (style & CBS_DROPDOWN) == CBS_DROPDOWN)
			{
				info.cbSize = sizeof (COMBOBOXINFO);

				if (GetComboBoxInfo (hwnd, &info))
				{
					if (info.hwndList)
					{
						r_theme_setdarkmode (info.hwndList, is_enable);

						if (is_enable)
						{
							SetWindowSubclass (info.hwndList, &theme_combolist_subclassproc, R_THEME_COMBOLIST_SUBCLASS_ID, 0);
						}
						else
						{
							RemoveWindowSubclass (info.hwndList, &theme_combolist_subclassproc, R_THEME_COMBOLIST_SUBCLASS_ID);
						}
					}
				}
			}
		}

		theme_initializecontext (hwnd, VSCLASS_COMBOBOX, &theme_combobox_subclassproc, is_enable);
	}
	else if (r_str_isequal2 (&class_name->sr, WC_EDIT, TRUE))
	{
		ex_style = r_wnd_getstyle (hwnd, GWL_EXSTYLE);
		style = r_wnd_getstyle (hwnd, GWL_STYLE);

		pos.length = sizeof (pos);

		GetWindowPlacement (hwnd, &pos);

		// A hidden edit stays hidden. GetWindowPlacement reports SW_SHOWNORMAL for it,
		// and setting that back would show the main window's search box at every start even
		// with "Always show the search bar" off
		pos.showCmd = (style & WS_VISIBLE) ? SW_SHOWNA : SW_HIDE;

		if (r_sys_isosversiongreaterorequal (WINDOWS_10_RS5))
			r_theme_setdarkmode (hwnd, is_enable);

		if ((style & WS_BORDER) == WS_BORDER || (ex_style & WS_EX_CLIENTEDGE) == WS_EX_CLIENTEDGE)
			theme_initializecontext (hwnd, NULL, &theme_edit_subclassproc, !r_theme_ishighcontrast ());

		SetWindowPlacement (hwnd, &pos);

		r_wnd_sendmessage (hwnd, 0, WM_THEMECHANGED, 0, 0);
	}
	else if (r_str_isequal2 (&class_name->sr, WC_HEADER, TRUE))
	{
		SetWindowTheme (hwnd, is_enable ? L"DarkMode_ItemsView" : L"Explorer", NULL);

		theme_initializecontext (hwnd, VSCLASS_HEADER, &theme_header_subclassproc, is_enable);
	}
	else if (r_str_isequal2 (&class_name->sr, WC_LISTVIEW, TRUE))
	{
		// hooked up first, because the dark style below makes the control build its own
		// check box images again (WM_THEMECHANGED)
		theme_listview_initcheckboxes (hwnd, is_enable);

		// light captions only over Windows' dark header; the own painter sets its text color itself
		SetWindowSubclass (hwnd, &theme_listview_headertext_subclassproc, R_THEME_HEADERTEXT_SUBCLASS_ID, (is_enable && theme_isdarkheaderavailable ()) ? (DWORD_PTR)WND_TEXT_CLR : (DWORD_PTR)CLR_DEFAULT);

		SetWindowSubclass (hwnd, &theme_emptylist_subclassproc, R_THEME_EMPTYLIST_SUBCLASS_ID, (DWORD_PTR)is_enable);

		if (r_sys_isosversiongreaterorequal (WINDOWS_10_RS5))
		{
			r_theme_setdarkmode (hwnd, is_enable);

			htip = r_listview_gettooltips (hwnd, 0);

			if (htip)
				r_theme_setdarkmode (htip, is_enable);
		}

		r_wnd_sendmessage (hwnd, 0, LVM_SETBKCOLOR, 0, is_enable ? WND_BACKGROUND_CLR : GetSysColor (COLOR_WINDOW));
		r_wnd_sendmessage (hwnd, 0, LVM_SETTEXTCOLOR, 0, is_enable ? WND_TEXT_CLR : GetSysColor (COLOR_WINDOWTEXT));
		r_wnd_sendmessage (hwnd, 0, LVM_SETTEXTBKCOLOR, 0, is_enable ? WND_BACKGROUND_CLR : GetSysColor (COLOR_WINDOW));
	}
	else if (r_str_isequal2 (&class_name->sr, WC_SCROLLBAR, TRUE))
	{
		if (r_sys_isosversiongreaterorequal (WINDOWS_10_RS5))
			r_theme_setdarkmode (hwnd, is_enable);
	}
	else if (r_str_isequal2 (&class_name->sr, WC_TABCONTROL, TRUE) && GetPropW (hwnd, L"r_tabnav"))
	{
		InvalidateRect (hwnd, NULL, TRUE);
	}
	else if (r_str_isequal2 (&class_name->sr, WC_TABCONTROL, TRUE) && theme_ismaintab (hwnd))
	{
		// the main window's strip paints itself in every theme (tabs_subclassproc, also as the
		// sidebar); the plain painter above it would always draw the strip on top
		InvalidateRect (hwnd, NULL, TRUE);
	}
	else if (r_str_isequal2 (&class_name->sr, WC_TABCONTROL, TRUE))
	{
		if (theme_isdarktabavailable (hwnd))
		{
			theme_initializecontext (hwnd, VSCLASS_HEADER, &theme_tabcontrol_subclassproc, FALSE);

			SetWindowTheme (hwnd, is_enable ? L"DarkMode_DarkTheme" : NULL, NULL);
		}
		else
		{
			theme_initializecontext (hwnd, VSCLASS_HEADER, &theme_tabcontrol_subclassproc, is_enable);
		}
	}
	else if (r_str_isequal2 (&class_name->sr, WC_TREEVIEW, TRUE))
	{
		if (r_sys_isosversiongreaterorequal (WINDOWS_10_RS5))
		{
			r_theme_setdarkmode (hwnd, is_enable);

			htip = r_treeview_gettooltips (hwnd, 0);

			if (htip)
				r_theme_setdarkmode (htip, is_enable);
		}

		r_wnd_sendmessage (hwnd, 0, TVM_SETTEXTCOLOR, 0, is_enable ? WND_TEXT_CLR : -1);

		if (GetPropW (hwnd, L"r_nav"))
		{
			r_wnd_sendmessage (hwnd, 0, TVM_SETBKCOLOR, 0, (LPARAM)theme_getoptionsnavcolor (is_enable));
		}
		else
		{
			r_wnd_sendmessage (hwnd, 0, TVM_SETBKCOLOR, 0, is_enable ? WND_BACKGROUND_CLR : -1);
		}
	}
	else if (r_str_isequal2 (&class_name->sr, WC_STATIC, TRUE))
	{
		style = r_wnd_getstyle (hwnd, GWL_STYLE);

		// text statics only, the subclass draws nothing but text (theme_static_subclassproc)
		switch (style & SS_TYPEMASK)
		{
			case SS_LEFT:
			case SS_CENTER:
			case SS_RIGHT:
			case SS_LEFTNOWORDWRAP:
			case SS_SIMPLE:
			{
				if (is_enable)
				{
					SetWindowSubclass (hwnd, &theme_static_subclassproc, R_THEME_STATIC_SUBCLASS_ID, 0);
				}
				else
				{
					RemoveWindowSubclass (hwnd, &theme_static_subclassproc, R_THEME_STATIC_SUBCLASS_ID);
				}

				break;
			}
		}
	}

	InvalidateRect (hwnd, NULL, FALSE);

	r_obj_dereference (class_name);

	return TRUE;
}

// tooltips are popups owned by the top-level window, so EnumChildWindows never reaches
// them; it only finds the ones a list, tree or toolbar hands out (TVM_/LVM_/TB_GETTOOLTIPS).
// The own ones (r_ctrl_createtip: options, editor, notification) and the tab strip's are
// enumerated separately, otherwise they keep the theme of their creation after a switch to or
// from high contrast or dark
typedef struct _R_THEME_TIPENUM
{
	HWND howner;
	BOOLEAN is_enable;
} R_THEME_TIPENUM, *PR_THEME_TIPENUM;

static BOOL CALLBACK theme_enumtooltips (
	_In_ HWND hwnd,
	_In_ LPARAM lparam
)
{
	PR_THEME_TIPENUM tip_enum;
	WCHAR class_name[64];

	tip_enum = (PR_THEME_TIPENUM)lparam;

	if (GetWindow (hwnd, GW_OWNER) != tip_enum->howner)
		return TRUE;

	if (GetClassNameW (hwnd, class_name, RTL_NUMBER_OF (class_name)) && r_str_compare (class_name, TOOLTIPS_CLASS, TRUE) == 0)
		r_theme_setdarkmode (hwnd, tip_enum->is_enable);

	return TRUE;
}

VOID theme_initialize (
	_In_ HWND hwnd,
	_In_ BOOLEAN is_enable
)
{
	static R_INITONCE init_once = PR_INITONCE_INIT;
	R_THEME_TIPENUM tip_enum;
	static SPAM _SetPreferredAppMode = NULL;
	static FMT _FlushMenuThemes = NULL;

	PVOID huxtheme;
	NTSTATUS status;

	if (r_initonce_begin (&init_once))
	{
		if (r_sys_isosversiongreaterorequal (WINDOWS_10_RS5))
		{
			status = r_sys_loadlibrary2 (L"uxtheme.dll", 0, &huxtheme);

			if (NT_SUCCESS (status))
			{
				_SetPreferredAppMode = (SPAM)r_sys_getprocaddress (huxtheme, NULL, 135);
				_FlushMenuThemes = (FMT)r_sys_getprocaddress (huxtheme, NULL, 136);

				r_sys_freelibrary (huxtheme);
			}
		}

		theme_bg_brush = CreateSolidBrush (WND_BACKGROUND_CLR);

		r_initonce_end (&init_once);
	}

	// ForceDark, not AllowDark: AllowDark only darkens the popup menus while Windows itself is set
	// to dark apps, so bwall classic's own dark theme on a light Windows would keep light menus
	if (_SetPreferredAppMode)
		_SetPreferredAppMode (is_enable ? ForceDark : Default);

	if (_FlushMenuThemes)
		_FlushMenuThemes ();

	theme_setwindowframe (hwnd, is_enable);

	r_wnd_setsubclass (hwnd, GWLP_WNDPROC, &theme_subclassproc);

	EnumChildWindows (hwnd, &theme_enumchildwindows, is_enable);

	if (r_sys_isosversiongreaterorequal (WINDOWS_10_RS5))
	{
		tip_enum.howner = hwnd;
		tip_enum.is_enable = is_enable;

		EnumThreadWindows (GetWindowThreadProcessId (hwnd, NULL), &theme_enumtooltips, (LPARAM)&tip_enum);
	}

	InvalidateRect (hwnd, NULL, FALSE);

	DrawMenuBar (hwnd);
}

VOID theme_initializecontext (
	_In_ HWND hwnd,
	_In_opt_ LPCWSTR class_list,
	_In_ WNDPROC subclass_proc,
	_In_ BOOLEAN is_enable
)
{
	PR_THEME_CONTEXT context;

	context = r_wnd_getcontext (hwnd, 666);

	if (context)
	{
		r_wnd_removecontext (hwnd, 666);

		r_mem_free (context);
	}

	r_wnd_removesubclass (hwnd, GWLP_WNDPROC);

	if (is_enable)
	{
		context = r_mem_allocate (sizeof (R_THEME_CONTEXT));

		if (class_list)
			context->htheme = r_dc_openthemedata (hwnd, class_list, r_dc_getwindowdpi (hwnd));

		context->pt.x = LONG_MIN;
		context->pt.y = LONG_MIN;

		r_wnd_setcontext (hwnd, 666, context);

		context->wnd_proc = r_wnd_setsubclass (hwnd, GWLP_WNDPROC, subclass_proc);
	}
}

VOID theme_setwindowframe (
	_In_ HWND hwnd,
	_In_ BOOLEAN is_enable
)
{
	if (r_sys_isosversiongreaterorequal (WINDOWS_10_RS5))
	{
		if (FAILED (DwmSetWindowAttribute (hwnd, DWMWA_USE_IMMERSIVE_DARK_MODE, &(BOOL){ is_enable }, sizeof (BOOL))))
			DwmSetWindowAttribute (hwnd, DWMWA_USE_IMMERSIVE_DARK_MODE - 1, &(BOOL){ is_enable }, sizeof (BOOL));
	}

	if (r_sys_isosversiongreaterorequal (WINDOWS_11))
	{
		DwmSetWindowAttribute (hwnd, DWMWA_BORDER_COLOR, &(COLORREF){ DWMWA_COLOR_DEFAULT }, sizeof (COLORREF));

		DwmSetWindowAttribute (hwnd, DWMWA_CAPTION_COLOR, &(COLORREF){ is_enable ? WND_BACKGROUND_CLR : DWMWA_COLOR_DEFAULT}, sizeof (COLORREF));

		DwmSetWindowAttribute (hwnd, DWMWA_WINDOW_CORNER_PREFERENCE, &(DWM_WINDOW_CORNER_PREFERENCE){ DWMWCP_DONOTROUND }, sizeof (DWM_WINDOW_CORNER_PREFERENCE));
	}

	if (r_sys_isosversiongreaterorequal (WINDOWS_11_22H2))
		DwmSetWindowAttribute (hwnd, DWMWA_SYSTEMBACKDROP_TYPE, &(ULONG){ DWMSBT_NONE }, sizeof (ULONG));
}

LRESULT CALLBACK theme_subclassproc (
	_In_ HWND hwnd,
	_In_ UINT msg,
	_In_ WPARAM wparam,
	_In_ LPARAM lparam
)
{
	WNDPROC wnd_proc;

	wnd_proc = r_wnd_getsubclass (hwnd, GWLP_WNDPROC);

	if (!wnd_proc)
		return FALSE;

	// the subclass context table is process-wide: drop the entry in every theme
	if (msg == WM_NCDESTROY)
	{
		r_wnd_removesubclass (hwnd, GWLP_WNDPROC);

		return CallWindowProcW (wnd_proc, hwnd, msg, wparam, lparam);
	}

	if (msg == WM_DWMCOLORIZATIONCOLORCHANGED || (msg == WM_SETTINGCHANGE && r_wnd_getmessagestring (lparam) && r_str_compare ((LPCWSTR)lparam, L"ImmersiveColorSet", TRUE) == 0))
	{
		EnumChildWindows (hwnd, &theme_listview_refreshcheckboxes, 0);

		RedrawWindow (hwnd, NULL, NULL, RDW_INVALIDATE | RDW_ALLCHILDREN);
	}

	// only top-level windows get these, and Windows leaves passing WM_SYSCOLORCHANGE on to the
	// common controls to the window; the main window handles its own parts
	// (mainwnd_theme_onsettingchange)
	if (((msg == WM_SETTINGCHANGE && wparam == SPI_SETHIGHCONTRAST) || msg == WM_SYSCOLORCHANGE) && !(r_wnd_getstyle (hwnd, GWL_STYLE) & WS_CHILD))
	{
		r_theme_invalidatehighcontrast ();

		if (msg == WM_SYSCOLORCHANGE)
			EnumChildWindows (hwnd, &theme_forwardsyscolorchange, 0);

		if (hwnd != app_frame_gethwnd ())
		{
			theme_initialize (hwnd, r_theme_isenabled ());

			RedrawWindow (hwnd, NULL, NULL, RDW_ALLCHILDREN | RDW_INVALIDATE | RDW_ERASE | RDW_FRAME);
		}
	}

	if (msg == WM_ERASEBKGND && theme_isoptionspage (hwnd))
	{
		LRESULT result;

		result = CallWindowProcW (wnd_proc, hwnd, msg, wparam, lparam);

		theme_drawgroupcards (hwnd, (HDC)wparam);

		return result;
	}

	if ((msg == WM_CTLCOLORSTATIC || msg == WM_CTLCOLORBTN) && lparam && theme_isoptionspage (hwnd))
	{
		COLORREF card_clr;
		HDC hdc;

		if (theme_getcontrolcard (hwnd, (HWND)lparam, &card_clr))
		{
			hdc = (HDC)wparam;

			// opaque as the dialog does it: a read-only edit draws its text on this colour
			SetTextColor (hdc, r_theme_isenabled () ? WND_TEXT_CLR : GetSysColor (COLOR_BTNTEXT));
			SetBkColor (hdc, card_clr);

			return (LRESULT)theme_getcardbrush (card_clr);
		}
	}

	if ((msg == WM_CTLCOLORSTATIC || msg == WM_CTLCOLOREDIT) && lparam)
	{
		COLORREF text_clr;
		COLORREF bg_clr;
		HDC hdc;

		if (theme_gettextstylecolors ((HWND)lparam, &text_clr, &bg_clr))
		{
			hdc = (HDC)wparam;

			SetTextColor (hdc, text_clr);
			SetBkColor (hdc, bg_clr);
			SetDCBrushColor (hdc, bg_clr);

			return (LRESULT)GetStockObject (DC_BRUSH);
		}
	}

	if (!r_theme_isenabled ())
	{
		if (msg == WM_NOTIFY && lparam && ((LPNMHDR)lparam)->code == NM_CUSTOMDRAW)
		{
			WCHAR class_name[64];
			HWND hctrl;

			hctrl = ((LPNMHDR)lparam)->hwndFrom;

			if (hctrl && hctrl == toolbarstyle_hwnd)
				return theme_drawtoolbargroups ((LPNMTBCUSTOMDRAW)lparam);

			if (GetClassNameW (hctrl, class_name, RTL_NUMBER_OF (class_name)))
			{
				if (r_str_compare (class_name, TOOLBARCLASSNAME, TRUE) == 0)
					return theme_drawtoolbarlight ((LPNMTBCUSTOMDRAW)lparam);

				if (r_str_compare (class_name, WC_LISTVIEW, TRUE) == 0 && ((LPNMLVCUSTOMDRAW)lparam)->dwItemType == LVCDI_GROUP && !r_theme_ishighcontrast ())
					return theme_drawlistviewgroup ((LPNMLVCUSTOMDRAW)lparam);

				if (r_str_compare (class_name, WC_BUTTON, TRUE) == 0 && theme_isflatbutton (hctrl))
					return theme_drawflatbutton ((LPNMCUSTOMDRAW)lparam);

				if (r_str_compare (class_name, WC_BUTTON, TRUE) == 0 && theme_islinkbutton (hctrl))
					return theme_drawlinkbutton ((LPNMCUSTOMDRAW)lparam);

				if (r_str_compare (class_name, WC_BUTTON, TRUE) == 0 && theme_ismenubutton (hctrl))
					return theme_drawmenubuttonlight ((LPNMCUSTOMDRAW)lparam);

				if (r_str_compare (class_name, WC_BUTTON, TRUE) == 0 && theme_istintbutton (hctrl))
					return theme_drawtintbutton ((LPNMCUSTOMDRAW)lparam);

				if (r_str_compare (class_name, WC_BUTTON, TRUE) == 0 && theme_issegmentbutton (hctrl))
					return theme_drawsegmentbutton ((LPNMCUSTOMDRAW)lparam);

				if (r_str_compare (class_name, WC_BUTTON, TRUE) == 0 && !r_wnd_getcontext (hctrl, SHORT_MAX) && !r_theme_ishighcontrast () && r_dc_initgdiplus ())
					return theme_drawcheckbox ((LPNMCUSTOMDRAW)lparam, r_wnd_getstyle (hctrl, GWL_STYLE), FALSE);
			}
		}

		return CallWindowProcW (wnd_proc, hwnd, msg, wparam, lparam);
	}

	switch (msg)
	{
		case WM_UAHDRAWMENU:
		{
			MENUBARINFO mbi = {0};
			LPUAHMENU menu_item;
			RECT rect;

			menu_item = (LPUAHMENU)lparam;

			mbi.cbSize = sizeof (mbi);

			if (!GetWindowRect (hwnd, &rect))
				break;

			if (!GetMenuBarInfo (hwnd, OBJID_MENU, 0, &mbi))
				break;

			// the rcBar is offset by the window rect
			OffsetRect (&mbi.rcBar, -rect.left, -rect.top);

			mbi.rcBar.top -= 1;

			r_dc_fillrect (menu_item->hdc, &mbi.rcBar, WND_BACKGROUND_CLR);

			return TRUE;
		}

		case WM_UAHDRAWMENUITEM:
		{
			LPUAHDRAWMENUITEM menu_item;
			PR_STRING string;
			HTHEME htheme;
			ULONG flags = DT_CENTER | DT_SINGLELINE | DT_VCENTER;
			COLORREF bg_clr = WND_BACKGROUND_CLR;
			COLORREF text_clr = WND_TEXT_CLR;
			INT state_id = MBI_NORMAL;

			menu_item = (LPUAHDRAWMENUITEM)lparam;

			string = r_menu_getitemtext (menu_item->um.hmenu, menu_item->umi.iPosition, TRUE);

			if (!string)
				break;

			if (menu_item->dis.itemState & ODS_HOTLIGHT)
			{
				state_id = MBI_HOT;

				bg_clr = WND_MENUHOT_CLR;
			}

			if (menu_item->dis.itemState & ODS_SELECTED)
			{
				state_id = MBI_PUSHED;

				bg_clr = WND_MENUHOT_CLR;
			}

			if ((menu_item->dis.itemState & ODS_GRAYED) || (menu_item->dis.itemState & ODS_DISABLED))
				state_id = MBI_DISABLED;

			if (menu_item->dis.itemState & ODS_NOACCEL)
				flags |= DT_HIDEPREFIX;

			htheme = r_dc_openthemedata (hwnd, VSCLASS_MENU, r_dc_getwindowdpi (hwnd));

			if (htheme)
			{
				if (state_id == MBI_NORMAL || state_id == MBI_HOT || state_id == MBI_PUSHED || state_id == MBI_DISABLED)
				{
					r_dc_fillrect (menu_item->um.hdc, &menu_item->dis.rcItem, WND_BACKGROUND_CLR);

					if (bg_clr != WND_BACKGROUND_CLR)
					{
						RECT hot_rect = menu_item->dis.rcItem;

						InflateRect (&hot_rect, 0, -r_dc_getdpi (2, r_dc_getwindowdpi (hwnd)));

						r_dc_fillroundrect (menu_item->um.hdc, &hot_rect, r_dc_getdpi (R_TABSTYLE_RADIUS, r_dc_getwindowdpi (hwnd)), bg_clr, bg_clr);
					}
				}
				else
				{
					DrawThemeBackground (htheme, menu_item->um.hdc, MENU_BARITEM, state_id, &menu_item->dis.rcItem, NULL);
				}

				if (state_id == MBI_DISABLED || state_id == MBI_DISABLEDHOT || state_id == MBI_DISABLEDPUSHED)
					text_clr = WND_GRAYTEXT_CLR;

				r_dc_drawtext (htheme, menu_item->um.hdc, &string->sr, &menu_item->dis.rcItem, MENU_BARITEM, state_id, flags, text_clr);

				CloseThemeData (htheme);
			}

			r_obj_dereference (string);

			return TRUE;
		}

		case WM_NOTIFY:
		{
			LPNMHDR data = (LPNMHDR)lparam;

			switch (data->code)
			{
				case NM_CUSTOMDRAW:
				{
					LPNMCUSTOMDRAW custom_draw;
					LPNMLVCUSTOMDRAW lvcd;
					WCHAR class_name[128];
					LONG_PTR style;

					custom_draw = (LPNMCUSTOMDRAW)lparam;

					if (custom_draw->hdr.hwndFrom && custom_draw->hdr.hwndFrom == toolbarstyle_hwnd)
						return theme_drawtoolbargroups ((LPNMTBCUSTOMDRAW)custom_draw);

					if (!GetClassNameW (custom_draw->hdr.hwndFrom, class_name, RTL_NUMBER_OF (class_name)))
						break;

					if (r_str_compare (class_name, WC_BUTTON, TRUE) == 0)
					{
						if (r_wnd_getcontext (custom_draw->hdr.hwndFrom, SHORT_MAX))
							break;

						if (theme_isflatbutton (custom_draw->hdr.hwndFrom))
							return theme_drawflatbutton (custom_draw);

						if (theme_islinkbutton (custom_draw->hdr.hwndFrom))
							return theme_drawlinkbutton (custom_draw);

						if (theme_istintbutton (custom_draw->hdr.hwndFrom))
							return theme_drawtintbutton (custom_draw);

						if (theme_issegmentbutton (custom_draw->hdr.hwndFrom))
							return theme_drawsegmentbutton (custom_draw);

						style = r_wnd_getstyle (custom_draw->hdr.hwndFrom, GWL_STYLE);

						switch (style & BS_TYPEMASK)
						{
							case BS_PUSHBUTTON:
							case BS_DEFPUSHBUTTON:
							case BS_SPLITBUTTON:
							case BS_DEFSPLITBUTTON:
							{
								return theme_drawbutton (custom_draw, style);
							}

							case BS_CHECKBOX:
							case BS_AUTOCHECKBOX:
							case BS_3STATE:
							case BS_AUTO3STATE:
							case BS_RADIOBUTTON:
							case BS_AUTORADIOBUTTON:
							{
								return theme_drawcheckbox (custom_draw, style, TRUE);
							}
						}
					}
					else if (r_str_compare (class_name, REBARCLASSNAME, TRUE) == 0)
					{
						return theme_drawrebar (custom_draw);
					}
					else if (r_str_compare (class_name, TOOLBARCLASSNAME, TRUE) == 0)
					{
						return theme_drawtoolbar ((LPNMTBCUSTOMDRAW)custom_draw);
					}
					else if (r_str_compare (class_name, WC_LISTVIEW, TRUE) == 0)
					{
						lvcd = (LPNMLVCUSTOMDRAW)custom_draw;

						if (lvcd->dwItemType == LVCDI_GROUP)
							return theme_drawlistviewgroup (lvcd);
					}

					break;
				}
			}

			break;
		}

		case WM_SYNCPAINT:
		{
			RedrawWindow (hwnd, NULL, NULL, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN);
			break;
		}

		case WM_PRINTCLIENT:
		{
			return TRUE;
		}

		case WM_CTLCOLOREDIT:
		{
			HDC hdc = (HDC)wparam;

			SetBkMode (hdc, TRANSPARENT);
			SetTextColor (hdc, WND_TEXT_CLR);
			SetDCBrushColor (hdc, WND_BACKGROUND2_CLR);

			return (LRESULT)GetStockObject (DC_BRUSH);
		}

		case WM_CTLCOLORBTN:
		case WM_CTLCOLORDLG:
		case WM_CTLCOLORSTATIC:
		case WM_CTLCOLORLISTBOX:
		{
			HDC hdc = (HDC)wparam;

			SetBkMode (hdc, TRANSPARENT);
			SetTextColor (hdc, WND_TEXT_CLR);
			SetBkColor (hdc, WND_BACKGROUND_CLR);

			return (LRESULT)theme_bg_brush;
		}

		case WM_NCACTIVATE:
		case WM_NCPAINT:
		{
			RECT client_rect;
			RECT rect;
			RECT line;
			HDC hdc;
			LRESULT result;

			result = CallWindowProcW (wnd_proc, hwnd, msg, wparam, lparam);

			if (GetMenu (hwnd))
			{
				GetClientRect (hwnd, &client_rect);
				GetWindowRect (hwnd, &rect);

				MapWindowPoints (hwnd, NULL, (PPOINT)&client_rect, 2);

				OffsetRect (&client_rect, -rect.left, -rect.top);

				// Draw the line above the client area in window coordinates (adzm, dmex).
				line = client_rect;

				line.bottom = line.top;
				line.top -= 1;

				hdc = GetWindowDC (hwnd);

				if (hdc)
				{
					r_dc_fillrect (hdc, &line, WND_BACKGROUND_CLR);

					ReleaseDC (hwnd, hdc);
				}
			}

			return result;
		}
	}

	return CallWindowProcW (wnd_proc, hwnd, msg, wparam, lparam);
}

VOID theme_getdialogcolors (
	_Out_ PR_THEME_DIALOGCOLORS colors
)
{
	BOOLEAN is_dark;

	is_dark = r_theme_isenabled ();

	theme_getgroupcolors (is_dark, &colors->card, &colors->border);

	if (is_dark)
	{
		colors->bg = WND_BACKGROUND_CLR;
		colors->text = WND_TEXT_CLR;
		colors->gray = RGB (0xA0, 0xA0, 0xA0);
	}
	else
	{
		colors->bg = GetSysColor (COLOR_BTNFACE);
		colors->text = GetSysColor (COLOR_BTNTEXT);
		colors->gray = r_theme_ishighcontrast () ? colors->text : GetSysColor (COLOR_GRAYTEXT);
	}
}

VOID theme_drawcard (
	_In_ HDC hdc,
	_In_ LPCRECT rect,
	_In_ LONG dpi_value
)
{
	R_THEME_DIALOGCOLORS colors;

	theme_getdialogcolors (&colors);

	r_dc_fillroundrect (hdc, rect, r_dc_getdpi (R_TABSTYLE_BLOCKRADIUS, dpi_value), colors.card, colors.border);
}

VOID theme_gethintcolors (
	_Out_ LPCOLORREF fill_clr,
	_Out_ LPCOLORREF border_clr,
	_Out_ LPCOLORREF text_clr
)
{
	if (r_theme_ishighcontrast ())
	{
		*fill_clr = GetSysColor (COLOR_INFOBK);
		*border_clr = GetSysColor (COLOR_INFOTEXT);
		*text_clr = GetSysColor (COLOR_INFOTEXT);
	}
	else if (r_theme_isenabled ())
	{
		*fill_clr = RGB (0x43, 0x35, 0x19);
		*border_clr = RGB (0x6B, 0x55, 0x22);
		*text_clr = RGB (0xFF, 0xE0, 0x8A);
	}
	else
	{
		*fill_clr = RGB (0xFF, 0xF4, 0xCE);
		*border_clr = RGB (0xF0, 0xD7, 0x8C);
		*text_clr = RGB (0x3B, 0x2E, 0x00);
	}
}

COLORREF theme_getstatetextcolor ()
{
	R_TOOLBAR_PROTECTCOLORS colors;

	theme_getprotectcolors (r_theme_isenabled (), FALSE, &colors);

	return colors.text;
}

static BOOLEAN theme_gettextstylecolors (
	_In_ HWND hctrl,
	_Out_ LPCOLORREF text_clr,
	_Out_ LPCOLORREF bg_clr
)
{
	R_THEME_DIALOGCOLORS colors;
	COLORREF border_clr;
	ULONG_PTR style;

	style = (ULONG_PTR)GetPropW (hctrl, L"r_textstyle");

	if (!style)
		return FALSE;

	theme_getdialogcolors (&colors);

	switch (style)
	{
		case R_TEXTSTYLE_CARD:
		{
			*text_clr = colors.text;
			*bg_clr = colors.card;
			break;
		}

		case R_TEXTSTYLE_CARDGRAY:
		{
			*text_clr = colors.gray;
			*bg_clr = colors.card;
			break;
		}

		case R_TEXTSTYLE_GRAY:
		{
			*text_clr = colors.gray;
			*bg_clr = colors.bg;
			break;
		}

		case R_TEXTSTYLE_HINT:
		{
			theme_gethintcolors (bg_clr, &border_clr, text_clr);
			break;
		}

		default:
		{
			*text_clr = colors.text;
			*bg_clr = colors.bg;
			break;
		}
	}

	return TRUE;
}
