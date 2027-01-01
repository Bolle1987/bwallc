// Copyright (c) 2027 Bolle - https://github.com/Bolle1987

#include "lib/routine.h"
#include "ui/about.h"
#include "app.h"
#include "res/resource.h"
#include "app/app_frame.h"
#include "ui/editor/editor.h"
#include "ui/help.h"
#include "ui/theme/theme.h"

// positions in dialog units:
#define ABOUT_ICON_TOP 8
#define ABOUT_NAME_TOP 40
#define ABOUT_NAME_HEIGHT 16
#define ABOUT_VERSION_TOP 56
#define ABOUT_TEXT_HEIGHT 10
#define ABOUT_COPYRIGHT_TOP 118
#define ABOUT_UPSTREAM_TOP 128
#define ABOUT_FOOTER_TOP 146
#define ABOUT_ICON_SIZE 48 // logical pixels

#define ABOUT_LICENSE_URL APP_WEBSITE_URL L"/blob/main/LICENSE"

typedef struct _ABOUT_CONTEXT
{
	HICON hicon_app;
	HFONT hfont_name;
	PR_STRING version;
} ABOUT_CONTEXT, *PABOUT_CONTEXT;

static RECT about_getrect (
	_In_ HWND hwnd,
	_In_ LONG top,
	_In_ LONG height
)
{
	RECT client_rect = {0};
	RECT rect;

	GetClientRect (hwnd, &client_rect);

	SetRect (&rect, 0, top, 0, top + height);

	MapDialogRect (hwnd, &rect);

	rect.left = 0;
	rect.right = client_rect.right;

	return rect;
}

static LONG about_gettextwidth (
	_In_ HWND hwnd,
	_In_opt_ HFONT hfont,
	_In_ LPCWSTR text
)
{
	SIZE size = {0};
	HGDIOBJ hold_font = NULL;
	HDC hdc;

	hdc = GetDC (hwnd);

	if (!hdc)
		return 0;

	if (hfont)
		hold_font = SelectObject (hdc, hfont);

	GetTextExtentPoint32W (hdc, text, (INT)wcslen (text), &size);

	if (hold_font)
		SelectObject (hdc, hold_font);

	ReleaseDC (hwnd, hdc);

	return size.cx;
}

static VOID about_placebuttons (
	_In_ HWND hwnd,
	_In_ INT ctrl_id1,
	_In_opt_ INT ctrl_id2,
	_In_ BOOLEAN is_icons
)
{
	RECT client_rect = {0};
	RECT gap_rect = {0, 0, 4, 0};
	RECT rect[2] = {0};
	HWND hctrl[2];
	PR_STRING string;
	HFONT hfont;
	LONG width[2] = {0};
	LONG extra;
	LONG left;
	LONG dpi_value;
	INT count;

	hctrl[0] = GetDlgItem (hwnd, ctrl_id1);
	hctrl[1] = ctrl_id2 ? GetDlgItem (hwnd, ctrl_id2) : NULL;

	count = ctrl_id2 ? 2 : 1;

	if (!hctrl[0] || (count == 2 && !hctrl[1]))
		return;

	dpi_value = r_dc_getwindowdpi (hwnd);

	hfont = (HFONT)SendMessageW (hwnd, WM_GETFONT, 0, 0);

	extra = 2 * r_dc_getdpi (12, dpi_value);

	if (is_icons)
		extra += r_dc_getsystemmetrics (SM_CXSMICON, dpi_value) + r_dc_getdpi (4, dpi_value);

	for (INT i = 0; i < count; i++)
	{
		GetWindowRect (hctrl[i], &rect[i]);
		MapWindowPoints (NULL, hwnd, (PPOINT)&rect[i], 2);

		width[i] = r_calc_rectwidth (&rect[i]);

		string = r_ctrl_getstring (hctrl[i], 0);

		if (string)
		{
			width[i] = max (width[i], about_gettextwidth (hwnd, hfont, string->buffer) + extra);

			r_obj_dereference (string);
		}
	}

	MapDialogRect (hwnd, &gap_rect);

	GetClientRect (hwnd, &client_rect);

	left = (client_rect.right - (width[0] + (count == 2 ? gap_rect.right + width[1] : 0))) / 2;

	SetWindowPos (hctrl[0], NULL, left, rect[0].top, width[0], r_calc_rectheight (&rect[0]), SWP_NOZORDER | SWP_NOACTIVATE);

	if (count == 2)
		SetWindowPos (hctrl[1], NULL, left + width[0] + gap_rect.right, rect[1].top, width[1], r_calc_rectheight (&rect[1]), SWP_NOZORDER | SWP_NOACTIVATE);
}

static VOID about_placedonate (
	_In_ HWND hwnd
)
{
	LOGFONTW lf = {0};
	RECT row_rect;
	HFONT hfont;
	HFONT hfont_cup;
	LONG dpi_value;
	LONG cup_width;
	LONG link_width;
	LONG gap;
	LONG left;

	dpi_value = r_dc_getwindowdpi (hwnd);
	hfont = (HFONT)SendMessageW (hwnd, WM_GETFONT, 0, 0);

	lf.lfHeight = -r_dc_getdpi (15, dpi_value);
	lstrcpynW (lf.lfFaceName, L"Segoe UI Emoji", LF_FACESIZE);
	hfont_cup = r_dc_getcachedfont (&lf);
	SendDlgItemMessageW (hwnd, IDC_ABOUT_CUP, WM_SETFONT, (WPARAM)hfont_cup, FALSE);

	row_rect = about_getrect (hwnd, 98, 14);
	cup_width = about_gettextwidth (hwnd, hfont_cup, L"\u2615");
	link_width = about_gettextwidth (hwnd, hfont, r_locale_getstring (IDS_DONATE)) + r_dc_getdpi (6, dpi_value);
	gap = r_dc_getdpi (2, dpi_value);
	left = (row_rect.right - cup_width - gap - link_width) / 2;

	SetWindowPos (GetDlgItem (hwnd, IDC_ABOUT_CUP), NULL, left, row_rect.top, cup_width, r_calc_rectheight (&row_rect), SWP_NOZORDER | SWP_NOACTIVATE);
	SetWindowPos (GetDlgItem (hwnd, IDC_ABOUT_DONATE), NULL, left + cup_width + gap, row_rect.top, link_width, r_calc_rectheight (&row_rect), SWP_NOZORDER | SWP_NOACTIVATE);
}

static HFONT about_createnamefont (
	_In_ HWND hwnd
)
{
	LOGFONTW lf = {0};
	HFONT hfont;

	hfont = (HFONT)SendMessageW (hwnd, WM_GETFONT, 0, 0);

	if (!hfont || !GetObjectW (hfont, sizeof (lf), &lf))
		return NULL;

	lf.lfHeight = lf.lfHeight * 17 / 10;
	lf.lfWeight = FW_SEMIBOLD;

	return CreateFontIndirectW (&lf);
}

static VOID about_drawtext (
	_In_ HDC hdc,
	_In_opt_ HFONT hfont,
	_In_ LPCWSTR text,
	_In_ LPRECT rect,
	_In_ ULONG flags,
	_In_ COLORREF clr
)
{
	R_STRINGREF sr;
	HGDIOBJ hold_font = NULL;

	if (hfont)
		hold_font = SelectObject (hdc, hfont);

	r_obj_initializestringref (&sr, (LPWSTR)text);

	r_dc_drawtext (NULL, hdc, &sr, rect, 0, 0, flags | DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX, clr);

	if (hold_font)
		SelectObject (hdc, hold_font);
}

static VOID about_paint (
	_In_ HWND hwnd,
	_In_ HDC hdc,
	_In_ PABOUT_CONTEXT context
)
{
	R_THEME_DIALOGCOLORS colors;
	RECT client_rect = {0};
	RECT rect;
	HFONT hfont;
	LONG dpi_value;
	LONG icon_size;

	theme_getdialogcolors (&colors);

	dpi_value = r_dc_getwindowdpi (hwnd);

	hfont = (HFONT)SendMessageW (hwnd, WM_GETFONT, 0, 0);

	GetClientRect (hwnd, &client_rect);

	r_dc_fillrect (hdc, &client_rect, colors.bg);

	if (context->hicon_app)
	{
		icon_size = r_dc_getdpi (ABOUT_ICON_SIZE, dpi_value);

		rect = about_getrect (hwnd, ABOUT_ICON_TOP, 0);

		DrawIconEx (hdc, (client_rect.right - icon_size) / 2, rect.top, context->hicon_app, icon_size, icon_size, 0, NULL, DI_NORMAL);
	}

	rect = about_getrect (hwnd, ABOUT_NAME_TOP, ABOUT_NAME_HEIGHT);

	about_drawtext (hdc, context->hfont_name ? context->hfont_name : hfont, APP_NAME, &rect, DT_CENTER, colors.text);

	if (context->version)
	{
		rect = about_getrect (hwnd, ABOUT_VERSION_TOP, ABOUT_TEXT_HEIGHT);

		about_drawtext (hdc, hfont, context->version->buffer, &rect, DT_CENTER, colors.gray);
	}

	rect = about_getrect (hwnd, ABOUT_COPYRIGHT_TOP, ABOUT_TEXT_HEIGHT);

	about_drawtext (hdc, hfont, APP_COPYRIGHT, &rect, DT_CENTER, colors.gray);

	rect = about_getrect (hwnd, ABOUT_UPSTREAM_TOP, ABOUT_TEXT_HEIGHT);

	about_drawtext (hdc, hfont, r_locale_getstring (IDS_ABOUT_UPSTREAM), &rect, DT_CENTER, colors.gray);

	rect = about_getrect (hwnd, ABOUT_FOOTER_TOP, 0);

	rect.bottom = rect.top + max (r_dc_getdpi (1, dpi_value), 1);

	r_dc_fillrect (hdc, &rect, colors.border);
}

static VOID about_openlicense ()
{
	PR_STRING directory;
	PR_STRING path;

	directory = r_app_getdirectory ();

	if (directory)
	{
		path = r_obj_concatstrings (3, directory->buffer, L"\\", r_app_getnameshort (), L"-License.txt");

		if (r_fs_exists (&path->sr))
		{
			r_shell_opendefault (path->buffer);

			r_obj_dereference (path);

			return;
		}

		r_obj_dereference (path);
	}

	r_shell_opendefault (ABOUT_LICENSE_URL);
}

static INT_PTR CALLBACK about_dlgproc (
	_In_ HWND hwnd,
	_In_ UINT msg,
	_In_ WPARAM wparam,
	_In_ LPARAM lparam
)
{
	PABOUT_CONTEXT context;

	switch (msg)
	{
		case WM_INITDIALOG:
		{
			LONG dpi_value;

			context = (PABOUT_CONTEXT)lparam;

			r_wnd_replacecontext (hwnd, SHORT_MAX, context);

			dpi_value = r_dc_getwindowdpi (hwnd);

			r_ctrl_setstring (hwnd, 0, r_locale_getstring (IDS_ABOUT));

			context->version = r_format_string (r_locale_getformat (IDS_ABOUT_VERSION, L"%s %s, %d"), APP_VERSION, r_locale_getstring (IDS_VERSIONTYPE_RELEASE), app_frame_getarch ());

			context->hicon_app = r_sys_loadsharedicon (r_sys_getimagebase (), MAKEINTRESOURCE (IDI_MAIN), r_dc_getdpi (ABOUT_ICON_SIZE, dpi_value));
			context->hfont_name = about_createnamefont (hwnd);

			r_ctrl_setstring (hwnd, IDC_ABOUT_WEBSITE, r_locale_getstring (IDS_ABOUT_WEBSITE));
			r_ctrl_setstring (hwnd, IDC_ABOUT_LICENSE, r_locale_getstring (IDS_ABOUT_LICENSE));
			r_ctrl_setstring (hwnd, IDC_ABOUT_CUP, L"\u2615");
			r_ctrl_setstring (hwnd, IDC_ABOUT_DONATE, r_locale_getstring (IDS_DONATE));
			r_ctrl_setstring (hwnd, IDC_CLOSE, r_locale_getstring (IDS_CLOSE));

			editor_setbuttonicon (hwnd, IDC_ABOUT_WEBSITE, IDP_ABOUT_WEBSITE, IDP_ABOUT_WEBSITE_GREY);
			editor_setbuttonicon (hwnd, IDC_ABOUT_LICENSE, IDP_ABOUT_LICENSE, IDP_ABOUT_LICENSE_GREY);

			SetPropW (GetDlgItem (hwnd, IDC_ABOUT_DONATE), L"r_link", (HANDLE)R_LINK_ONBACKGROUND);

			about_placebuttons (hwnd, IDC_ABOUT_WEBSITE, IDC_ABOUT_LICENSE, TRUE);
			about_placebuttons (hwnd, IDC_CLOSE, 0, FALSE);
			about_placedonate (hwnd);

			r_wnd_center (hwnd, GetParent (hwnd));

			theme_initialize (hwnd, r_theme_isenabled ());

			SetFocus (GetDlgItem (hwnd, IDC_CLOSE));

			return FALSE;
		}

		case WM_DESTROY:
		{
			context = r_wnd_getcontext (hwnd, SHORT_MAX);

			editor_destroybuttonicon (hwnd, IDC_ABOUT_WEBSITE);
			editor_destroybuttonicon (hwnd, IDC_ABOUT_LICENSE);

			RemovePropW (GetDlgItem (hwnd, IDC_ABOUT_DONATE), L"r_link");

			if (context)
			{
				SAFE_DELETE_OBJECT (context->hfont_name);
				SAFE_DELETE_REFERENCE (context->version);
			}

			r_wnd_removecontext (hwnd, SHORT_MAX);

			break;
		}

		case WM_ERASEBKGND:
		{
			SetWindowLongPtrW (hwnd, DWLP_MSGRESULT, TRUE);
			return TRUE;
		}

		case WM_PAINT:
		{
			PAINTSTRUCT ps;
			HDC hdc;

			context = r_wnd_getcontext (hwnd, SHORT_MAX);

			hdc = BeginPaint (hwnd, &ps);

			if (!hdc)
				break;

			if (context)
				about_paint (hwnd, hdc, context);

			EndPaint (hwnd, &ps);

			break;
		}

		case WM_SETCURSOR:
		{
			if (GetDlgCtrlID ((HWND)wparam) == IDC_ABOUT_DONATE)
			{
				SetCursor (LoadCursorW (NULL, IDC_HAND));

				SetWindowLongPtrW (hwnd, DWLP_MSGRESULT, TRUE);

				return TRUE;
			}

			break;
		}

		case WM_SETTINGCHANGE:
		{
			r_wnd_message_settingchange (hwnd, wparam, lparam);
			break;
		}

		case WM_HELP:
		{
			help_opencontext (HELP_CONTEXT_DIALOG, IDD_ABOUT);

			SetWindowLongPtrW (hwnd, DWLP_MSGRESULT, TRUE);

			return TRUE;
		}

		case WM_CLOSE:
		{
			EndDialog (hwnd, 0);
			break;
		}

		case WM_COMMAND:
		{
			INT ctrl_id = LOWORD (wparam);

			switch (ctrl_id)
			{
				case IDC_ABOUT_WEBSITE:
				{
					r_shell_opendefault (r_app_getwebsite_url ());
					break;
				}

				case IDC_ABOUT_LICENSE:
				{
					about_openlicense ();
					break;
				}

				case IDC_ABOUT_DONATE:
				{
					r_shell_opendefault (app_frame_getdonate_url ());
					break;
				}

				case IDOK: // Enter
				case IDCANCEL: // Esc
				case IDC_CLOSE:
				{
					EndDialog (hwnd, 0);
					break;
				}
			}

			break;
		}
	}

	return FALSE;
}

VOID about_show (
	_In_opt_ HWND hwnd
)
{
	static BOOLEAN is_opened = FALSE;

	ABOUT_CONTEXT context = {0};

	if (is_opened)
		return;

	is_opened = TRUE;

	r_wnd_createmodalwindow (r_sys_getimagebase (), MAKEINTRESOURCE (IDD_ABOUT), hwnd, &about_dlgproc, &context);

	is_opened = FALSE;
}
