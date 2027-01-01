// rdc.c
// project sdk library
//
// Copyright (c) 2012-2025 Henry++

#include "routine.h"

// The font cache of r_dc_getcachedfont. lfHeight is already in device pixels, so the LOGFONT
// alone tells the fonts of different dpi apart. A cleared font is deleted only at the next
// clear: another thread may have fetched it just before and still have it selected.
typedef struct _R_DC_FONTCACHE_ENTRY
{
	LOGFONTW lf; // face name zero-filled after its end, compared as a whole
	HFONT hfont;
} R_DC_FONTCACHE_ENTRY, *PR_DC_FONTCACHE_ENTRY;

static R_QUEUED_LOCK dc_fontcache_lock = PR_QUEUED_LOCK_INIT;
static PR_ARRAY dc_fontcache = NULL;
static PR_ARRAY dc_fontcache_cleared = NULL; // dropped at the last clear, deleted at the next one

_Ret_maybenull_
HDC r_dc_beginbuffer (
	_Out_ PR_DC_BUFFER buffer,
	_In_ HDC hdc,
	_In_ LPCRECT rect
)
{
	RtlZeroMemory (buffer, sizeof (R_DC_BUFFER));

	buffer->hdc_buffer = CreateCompatibleDC (hdc);

	if (!buffer->hdc_buffer)
		return NULL;

	buffer->hbitmap = CreateCompatibleBitmap (hdc, max (rect->right - rect->left, 1), max (rect->bottom - rect->top, 1));

	if (!buffer->hbitmap)
	{
		DeleteDC (buffer->hdc_buffer);

		buffer->hdc_buffer = NULL;

		return NULL;
	}

	buffer->hdc_target = hdc;
	buffer->rect = *rect;

	buffer->hold_bitmap = SelectObject (buffer->hdc_buffer, buffer->hbitmap);

	return buffer->hdc_buffer;
}

_Ret_maybenull_
HICON r_dc_bitmaptoicon (
	_In_ HBITMAP hbitmap,
	_In_ LONG width,
	_In_ LONG height
)
{
	ICONINFO icon_info = {0};
	HBITMAP hmask;
	HICON hicon;
	HDC hdc;

	hdc = GetDC (NULL);

	if (!hdc)
		return NULL;

	hmask = CreateCompatibleBitmap (hdc, width, height);

	if (!hmask)
	{
		ReleaseDC (NULL, hdc);

		return NULL;
	}

	icon_info.fIcon = TRUE;
	icon_info.hbmColor = hbitmap;
	icon_info.hbmMask = hmask;

	hicon = CreateIconIndirect (&icon_info);

	DeleteObject (hmask);
	ReleaseDC (NULL, hdc);

	return hicon;
}

VOID r_dc_clearfontcache ()
{
	PR_DC_FONTCACHE_ENTRY entry;

	r_queuedlock_acquireexclusive (&dc_fontcache_lock);

	if (dc_fontcache_cleared)
	{
		for (ULONG_PTR i = 0; i < r_obj_getarraysize (dc_fontcache_cleared); i++)
		{
			entry = r_obj_getarrayitem (dc_fontcache_cleared, i);

			DeleteObject (entry->hfont);
		}

		r_obj_cleararray (dc_fontcache_cleared);
	}

	if (dc_fontcache && r_obj_getarraysize (dc_fontcache))
	{
		if (!dc_fontcache_cleared)
			dc_fontcache_cleared = r_obj_createarray (sizeof (R_DC_FONTCACHE_ENTRY), r_obj_getarraysize (dc_fontcache), NULL);

		for (ULONG_PTR i = 0; i < r_obj_getarraysize (dc_fontcache); i++)
			r_obj_addarrayitem (dc_fontcache_cleared, r_obj_getarrayitem (dc_fontcache, i), NULL);

		r_obj_cleararray (dc_fontcache);
	}

	r_queuedlock_releaseexclusive (&dc_fontcache_lock);
}

_Ret_maybenull_
HBITMAP r_dc_createbitmap (
	_In_opt_ HDC hdc,
	_In_ LONG width,
	_In_ LONG height,
	_Out_ _When_ (return != NULL, _Notnull_) PVOID_PTR bits
)
{
	BITMAPINFO bmi = {0};
	HBITMAP hbitmap;
	HDC new_hdc = NULL;

	if (!hdc)
	{
		new_hdc = GetDC (NULL);

		if (!new_hdc)
		{
			*bits = NULL;

			return NULL;
		}

		hdc = new_hdc;
	}

	bmi.bmiHeader.biSize = sizeof (BITMAPINFOHEADER);
	bmi.bmiHeader.biWidth = width;
	bmi.bmiHeader.biHeight = -height;
	bmi.bmiHeader.biPlanes = 1;
	bmi.bmiHeader.biBitCount = 32;
	bmi.bmiHeader.biCompression = BI_RGB;

	hbitmap = CreateDIBSection (hdc, &bmi, DIB_RGB_COLORS, bits, NULL, 0);

	if (new_hdc)
		ReleaseDC (NULL, new_hdc);

	return hbitmap;
}

VOID r_dc_drawtext (
	_In_opt_ HTHEME htheme,
	_In_ HDC hdc,
	_In_ PR_STRINGREF string,
	_Inout_ LPRECT rect,
	_In_ INT part_id,
	_In_ INT state_id,
	_In_ UINT flags,
	_In_opt_ COLORREF clr_text
)
{
	DTTOPTS dtto = {0};
	COLORREF clr_old = 0;

	SetBkMode (hdc, TRANSPARENT);

	if (htheme)
	{
		dtto.dwSize = sizeof (DTTOPTS);

		if (clr_text)
		{
			dtto.dwFlags |= DTT_TEXTCOLOR;

			dtto.crText = clr_text;
		}

		if (state_id)
		{
			dtto.dwFlags |= DTT_STATEID;

			dtto.iStateId = state_id;
		}

		DrawThemeTextEx (htheme, hdc, part_id, state_id, string->buffer, (INT)r_str_getlength2 (string), flags, rect, &dtto);
	}
	else
	{
		if (clr_text)
			clr_old = SetTextColor (hdc, clr_text);

		DrawTextExW (hdc, string->buffer, (ULONG)r_str_getlength2 (string), rect, flags, NULL);

		if (clr_text)
			SetTextColor (hdc, clr_old);
	}
}

BOOLEAN r_dc_drawwindow (
	_In_ HDC hdc,
	_In_ HWND hwnd
)
{
	RECT rect;
	COLORREF clr;

	if (!GetClientRect (hwnd, &rect))
		return FALSE;

	clr = r_theme_isenabled () ? WND_BACKGROUND_CLR : GetSysColor (COLOR_BTNFACE);

	r_dc_fillrect (hdc, &rect, clr);

	return TRUE;
}

VOID r_dc_endbuffer (
	_Inout_ PR_DC_BUFFER buffer
)
{
	if (!buffer->hdc_buffer)
		return;

	BitBlt (buffer->hdc_target, buffer->rect.left, buffer->rect.top, buffer->rect.right - buffer->rect.left, buffer->rect.bottom - buffer->rect.top, buffer->hdc_buffer, 0, 0, SRCCOPY);

	SelectObject (buffer->hdc_buffer, buffer->hold_bitmap);

	DeleteObject (buffer->hbitmap);
	DeleteDC (buffer->hdc_buffer);

	buffer->hdc_buffer = NULL;
	buffer->hbitmap = NULL;
}

BOOLEAN r_dc_fillrect (
	_In_ HDC hdc,
	_In_ LPCRECT rect,
	_In_ COLORREF clr
)
{
	COLORREF clr_prev;
	BOOLEAN is_success;

	clr_prev = SetBkColor (hdc, clr);

	is_success = !!ExtTextOutW (hdc, 0, 0, ETO_OPAQUE, rect, NULL, 0, NULL);

	SetBkColor (hdc, clr_prev);

	return is_success;
}

_Ret_maybenull_
HGDIOBJ r_dc_fixfont (
	_In_ HDC hdc,
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id
)
{
	HFONT hfont;

	hfont = r_ctrl_getfont (hwnd, ctrl_id);

	if (!hfont)
		return NULL;

	return SelectObject (hdc, hfont);
}

BOOLEAN r_dc_framerect (
	_In_ HDC hdc,
	_In_ LPCRECT rect,
	_In_ COLORREF clr
)
{
	SetDCBrushColor (hdc, clr);

	return FrameRect (hdc, rect, GetStockObject (DC_BRUSH)) != 0;
}

_Success_ (return != 0)
_Ret_maybenull_
HFONT r_dc_getcachedfont (
	_In_ const LOGFONTW *lf
)
{
	R_DC_FONTCACHE_ENTRY new_entry = {0};
	PR_DC_FONTCACHE_ENTRY entry;
	HFONT hfont = NULL;

	RtlCopyMemory (&new_entry.lf, lf, FIELD_OFFSET (LOGFONTW, lfFaceName));

	r_str_copy (new_entry.lf.lfFaceName, RTL_NUMBER_OF (new_entry.lf.lfFaceName), lf->lfFaceName);

	r_queuedlock_acquireexclusive (&dc_fontcache_lock);

	if (!dc_fontcache)
		dc_fontcache = r_obj_createarray (sizeof (R_DC_FONTCACHE_ENTRY), 8, NULL);

	for (ULONG_PTR i = 0; i < r_obj_getarraysize (dc_fontcache); i++)
	{
		entry = r_obj_getarrayitem (dc_fontcache, i);

		if (RtlEqualMemory (&entry->lf, &new_entry.lf, sizeof (LOGFONTW)))
		{
			hfont = entry->hfont;

			break;
		}
	}

	if (!hfont)
	{
		hfont = CreateFontIndirectW (lf);

		if (hfont)
		{
			new_entry.hfont = hfont;

			r_obj_addarrayitem (dc_fontcache, &new_entry, NULL);
		}
	}

	r_queuedlock_releaseexclusive (&dc_fontcache_lock);

	return hfont;
}

COLORREF r_dc_getcoloraccent ()
{
	COLORREF clr;
	BOOL is_opaque;
	HRESULT status;

	status = DwmGetColorizationColor (&clr, &is_opaque);

	if (FAILED (status))
		return WND_HIGHLIGHT_CLR; // never an invisible black frame

	return RGB (GetBValue (clr), GetGValue (clr), GetRValue (clr));
}

COLORREF r_dc_getcolorbrightness (
	_In_ COLORREF clr
)
{
	DOUBLE brightness;
	LONG r;
	LONG g;
	LONG b;

	r = GetRValue (clr);
	g = GetGValue (clr);
	b = GetBValue (clr);

	brightness = (r * 0.299) + (g * 0.587) + (b * 0.114);

	return (255.0 - brightness < 105.0) ? RGB (0x00, 0x00, 0x00) : RGB (0xFF, 0xFF, 0xFF);
}

COLORREF r_dc_getcolorshade (
	_In_ COLORREF clr,
	_In_ ULONG percent
)
{
	COLORREF r;
	COLORREF g;
	COLORREF b;

	r = ((GetRValue (clr) * percent) / 100);
	g = ((GetGValue (clr) * percent) / 100);
	b = ((GetBValue (clr) * percent) / 100);

	return RGB (r, g, b);
}

BOOLEAN r_dc_getdefaultfont (
	_Inout_ PLOGFONT logfont,
	_In_ LONG dpi_value,
	_In_ BOOLEAN is_forced
)
{
	NONCLIENTMETRICS ncm = {0};
	PLOGFONT system_font;

	ncm.cbSize = sizeof (ncm);

	if (!r_dc_getsystemparametersinfo (SPI_GETNONCLIENTMETRICS, ncm.cbSize, &ncm, dpi_value))
		return FALSE;

	system_font = &ncm.lfMessageFont;

	if (is_forced || r_str_isempty2 (logfont->lfFaceName))
		r_str_copy (logfont->lfFaceName, LF_FACESIZE, system_font->lfFaceName);

	if (is_forced || !logfont->lfHeight)
		logfont->lfHeight = system_font->lfHeight;

	if (is_forced || !logfont->lfWeight)
		logfont->lfWeight = system_font->lfWeight;

	return TRUE;
}

LONG r_dc_getdpivalue (
	_In_opt_ HWND hwnd,
	_In_opt_ LPCRECT rect
)
{
	static R_INITONCE init_once = PR_INITONCE_INIT;
	static GDFW _GetDpiForWindow = NULL; // win10rs1+
	static GDFS _GetDpiForSystem = NULL; // win10rs1+

	HMONITOR hmonitor;
	PVOID huser32;
	HDC hdc;
	LONG dpi_value;
	UINT dpi_x;
	UINT dpi_y;
	NTSTATUS status;

	if (r_initonce_begin (&init_once))
	{
		status = r_sys_loadlibrary2 (L"user32.dll", 0, &huser32);

		if (NT_SUCCESS (status))
		{
			// win10rs1+
			_GetDpiForWindow = (GDFW)r_sys_getprocaddress (huser32, "GetDpiForWindow", 0);

			// win10rs1+
			_GetDpiForSystem = (GDFS)r_sys_getprocaddress (huser32, "GetDpiForSystem", 0);

			r_sys_freelibrary (huser32);
		}

		r_initonce_end (&init_once);
	}

	if (rect || hwnd)
	{
		// win10rs1+
		if (_GetDpiForWindow)
		{
			if (hwnd)
			{
				dpi_x = _GetDpiForWindow (hwnd);

				if (dpi_x)
					return dpi_x;
			}
		}

		if (rect)
		{
			hmonitor = MonitorFromRect (rect, MONITOR_DEFAULTTONEAREST);
		}
		else
		{
			hmonitor = MonitorFromWindow (hwnd, MONITOR_DEFAULTTONEAREST);
		}

		status = GetDpiForMonitor (hmonitor, MDT_EFFECTIVE_DPI, &dpi_x, &dpi_y);

		if (SUCCEEDED (status))
			return dpi_x;
	}

	// win10rs1+
	if (_GetDpiForSystem)
		return _GetDpiForSystem ();

	// fallback before win10rs1
	hdc = GetDC (NULL);

	if (hdc)
	{
		dpi_value = GetDeviceCaps (hdc, LOGPIXELSX);

		ReleaseDC (NULL, hdc);

		return dpi_value;
	}

	return USER_DEFAULT_SCREEN_DPI;
}

_Success_ (return != 0)
LONG r_dc_getfontwidth (
	_In_ HDC hdc,
	_In_ PR_STRINGREF string,
	_Out_opt_ PSIZE out_buffer
)
{
	SIZE size = {0};

	if (GetTextExtentExPointW (hdc, string->buffer, (ULONG)r_str_getlength2 (string), 0, NULL, NULL, &size))
	{
		if (out_buffer)
			RtlCopyMemory (out_buffer, &size, sizeof (SIZE));

		return size.cx;
	}

	if (out_buffer)
		RtlSecureZeroMemory (out_buffer, sizeof (SIZE));

	return 0;
}

VOID r_dc_getsizedpivalue (
	_Inout_ PR_SIZE size,
	_In_ LONG dpi_value,
	_In_ BOOLEAN is_unpack
)
{
	LONG denominator;
	LONG numerator;

	if (dpi_value == USER_DEFAULT_SCREEN_DPI)
		return;

	if (is_unpack)
	{
		numerator = dpi_value;
		denominator = USER_DEFAULT_SCREEN_DPI;
	}
	else
	{
		numerator = USER_DEFAULT_SCREEN_DPI;
		denominator = dpi_value;
	}

	size->cx = r_calc_multipledivide (size->cx, numerator, denominator);
	size->cy = r_calc_multipledivide (size->cy, numerator, denominator);
}

LONG r_dc_getsystemmetrics (
	_In_ LONG index,
	_In_opt_ LONG dpi_value
)
{
	static R_INITONCE init_once = PR_INITONCE_INIT;
	static GSMFD _GetSystemMetricsForDpi = NULL;

	PVOID huser32;
	NTSTATUS status;

	if (r_initonce_begin (&init_once))
	{
		status = r_sys_loadlibrary2 (L"user32.dll", 0, &huser32);

		if (NT_SUCCESS (status))
		{
			// win10rs1+
			_GetSystemMetricsForDpi = (GSMFD)r_sys_getprocaddress (huser32, "GetSystemMetricsForDpi", 0);

			r_sys_freelibrary (huser32);
		}

		r_initonce_end (&init_once);
	}

	// win10rs1+
	if (dpi_value && _GetSystemMetricsForDpi)
		return _GetSystemMetricsForDpi (index, dpi_value);

	return GetSystemMetrics (index);
}

_Success_ (return)
BOOLEAN r_dc_getsystemparametersinfo (
	_In_ UINT action,
	_In_ UINT param1,
	_Pre_maybenull_ _Post_valid_ PVOID param2,
	_In_opt_ LONG dpi_value
)
{
	static R_INITONCE init_once = PR_INITONCE_INIT;
	static SPIFP _SystemParametersInfoForDpi = NULL;

	PVOID huser32;
	NTSTATUS status;

	if (r_initonce_begin (&init_once))
	{
		status = r_sys_loadlibrary2 (L"user32.dll", 0, &huser32);

		if (NT_SUCCESS (status))
		{
			// win10rs1+
			_SystemParametersInfoForDpi = (SPIFP)r_sys_getprocaddress (huser32, "SystemParametersInfoForDpi", 0);

			r_sys_freelibrary (huser32);
		}

		r_initonce_end (&init_once);
	}

	// win10rs1+
	if (dpi_value && _SystemParametersInfoForDpi)
		return !!_SystemParametersInfoForDpi (action, param1, param2, 0, dpi_value);

	return !!SystemParametersInfoW (action, param1, param2, 0);
}

LONG r_dc_gettaskbardpi ()
{
	APPBARDATA taskbar_rect = {0};

	taskbar_rect.cbSize = sizeof (taskbar_rect);

	if (SHAppBarMessage (ABM_GETTASKBARPOS, &taskbar_rect))
		return r_dc_getmonitordpi (&taskbar_rect.rc);

	return r_dc_getdpivalue (NULL, NULL);
}

LONG r_dc_getwindowdpi (
	_In_ HWND hwnd
)
{
	// the dpi the window is scaled for (WM_DPICHANGED), not the one of the monitor under its
	// rectangle: that one can differ for a moment, e.g. while a monitor wakes up, and a font
	// loaded then would keep the wrong size with no WM_DPICHANGED to follow
	return r_dc_getdpivalue (hwnd, NULL);
}

_Ret_maybenull_
HTHEME r_dc_openthemedata (
	_In_opt_ HWND hwnd,
	_In_ PCWSTR class_list,
	_In_opt_ LONG dpi_value
)
{
	static R_INITONCE init_once = PR_INITONCE_INIT;
	static OTDFD _OpenThemeDataForDpi = NULL;

	PVOID huxtheme;
	NTSTATUS status;

	if (r_initonce_begin (&init_once))
	{
		status = r_sys_loadlibrary2 (L"uxtheme.dll", 0, &huxtheme);

		if (NT_SUCCESS (status))
		{
			// win10rs2+
			_OpenThemeDataForDpi = (OTDFD)r_sys_getprocaddress (huxtheme, "OpenThemeDataForDpi", 0);

			r_sys_freelibrary (huxtheme);
		}

		r_initonce_end (&init_once);
	}

	// win10rs2+
	if (dpi_value && _OpenThemeDataForDpi)
		return _OpenThemeDataForDpi (hwnd, class_list, dpi_value);

	return OpenThemeData (hwnd, class_list);
}

// Windows high contrast, see routine.h. Asked on nearly every message
// (r_theme_isenabled in theme_subclassproc), so the answer is kept until Windows reports a
// setting or colour change (r_theme_invalidatehighcontrast): -1 unknown, 0 off, 1 on
static volatile LONG theme_highcontrast = -1;

VOID r_theme_invalidatehighcontrast ()
{
	InterlockedExchange (&theme_highcontrast, -1);
}

BOOLEAN r_theme_ishighcontrast ()
{
	HIGHCONTRASTW hc = {0};
	LONG state;

	state = theme_highcontrast;

	if (state != -1)
		return (BOOLEAN)state;

	hc.cbSize = sizeof (HIGHCONTRASTW);

	state = (SystemParametersInfoW (SPI_GETHIGHCONTRAST, sizeof (HIGHCONTRASTW), &hc, 0) && (hc.dwFlags & HCF_HIGHCONTRASTON)) ? 1 : 0;

	InterlockedExchange (&theme_highcontrast, state);

	return (BOOLEAN)state;
}

BOOLEAN r_theme_isdarkselected ()
{
	PR_STRING string;
	BOOLEAN is_enabled;

	// not r_config_getboolean: its default would be kept in the config table as the value,
	// and an unset key ("System" in View -> Theme: follow Windows) could no longer be told apart
	string = r_config_getstring (CFG_DARK_THEME_ENABLED, NULL, NULL);

	is_enabled = r_obj_isstringempty (string) ? r_wnd_isdarkmodeenabled () : r_str_toboolean (&string->sr);

	if (string)
		r_obj_dereference (string);

	return is_enabled;
}

BOOLEAN r_theme_isenabled ()
{
	if (r_theme_ishighcontrast ())
		return FALSE;

	return r_theme_isdarkselected ();
}

COLORREF r_theme_getcoloraccent ()
{
	if (r_theme_ishighcontrast ())
		return GetSysColor (COLOR_HIGHLIGHT);

	return r_dc_getcoloraccent ();
}

// A colour between two others, percent = share of the second one
COLORREF r_dc_mixcolor (
	_In_ COLORREF clr1,
	_In_ COLORREF clr2,
	_In_ ULONG percent
)
{
	return RGB (
		(GetRValue (clr1) * (100 - percent) + GetRValue (clr2) * percent) / 100,
		(GetGValue (clr1) * (100 - percent) + GetGValue (clr2) * percent) / 100,
		(GetBValue (clr1) * (100 - percent) + GetBValue (clr2) * percent) / 100
	);
}

R_GDIP r_gdip = {0};

BOOLEAN r_dc_initgdiplus ()
{
	static R_INITONCE init_once = PR_INITONCE_INIT;

	R_GDIPSTARTUPINPUT input = {0};
	GDIPSTARTUP startup;
	ULONG_PTR token = 0;
	HMODULE hgdip;

	if (r_initonce_begin (&init_once))
	{
		hgdip = LoadLibraryExW (L"gdiplus.dll", NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);

		if (hgdip)
		{
			startup = (GDIPSTARTUP)GetProcAddress (hgdip, "GdiplusStartup");

			r_gdip.CreateFromHDC = (GDIPCREATEFROMHDC)GetProcAddress (hgdip, "GdipCreateFromHDC");
			r_gdip.DeleteGraphics = (GDIPDELETEGRAPHICS)GetProcAddress (hgdip, "GdipDeleteGraphics");
			r_gdip.SetSmoothingMode = (GDIPSETSMOOTHINGMODE)GetProcAddress (hgdip, "GdipSetSmoothingMode");
			r_gdip.SetPixelOffsetMode = (GDIPSETPIXELOFFSETMODE)GetProcAddress (hgdip, "GdipSetPixelOffsetMode");
			r_gdip.CreatePath = (GDIPCREATEPATH)GetProcAddress (hgdip, "GdipCreatePath");
			r_gdip.DeletePath = (GDIPDELETEPATH)GetProcAddress (hgdip, "GdipDeletePath");
			r_gdip.AddPathArc = (GDIPADDPATHARC)GetProcAddress (hgdip, "GdipAddPathArc");
			r_gdip.AddPathRectangle = (GDIPADDPATHRECTANGLE)GetProcAddress (hgdip, "GdipAddPathRectangle");
			r_gdip.ClosePathFigure = (GDIPCLOSEPATHFIGURE)GetProcAddress (hgdip, "GdipClosePathFigure");
			r_gdip.CreateSolidFill = (GDIPCREATESOLIDFILL)GetProcAddress (hgdip, "GdipCreateSolidFill");
			r_gdip.DelBrush = (GDIPDELETEBRUSH)GetProcAddress (hgdip, "GdipDeleteBrush");
			r_gdip.FillPath = (GDIPFILLPATH)GetProcAddress (hgdip, "GdipFillPath");
			r_gdip.CreatePen1 = (GDIPCREATEPEN1)GetProcAddress (hgdip, "GdipCreatePen1");
			r_gdip.DelPen = (GDIPDELETEPEN)GetProcAddress (hgdip, "GdipDeletePen");
			r_gdip.DrawPath = (GDIPDRAWPATH)GetProcAddress (hgdip, "GdipDrawPath");
			r_gdip.AddPathEllipse = (GDIPADDPATHELLIPSE)GetProcAddress (hgdip, "GdipAddPathEllipse");
			r_gdip.DrawLines = (GDIPDRAWLINES)GetProcAddress (hgdip, "GdipDrawLines");
			r_gdip.SetPenLineCap = (GDIPSETPENLINECAP197819)GetProcAddress (hgdip, "GdipSetPenLineCap197819");
			r_gdip.SetPenLineJoin = (GDIPSETPENLINEJOIN)GetProcAddress (hgdip, "GdipSetPenLineJoin");
			r_gdip.CreateBitmapFromScan0 = (GDIPCREATEBITMAPFROMSCAN0)GetProcAddress (hgdip, "GdipCreateBitmapFromScan0");
			r_gdip.GetImageGraphicsContext = (GDIPGETIMAGEGRAPHICSCONTEXT)GetProcAddress (hgdip, "GdipGetImageGraphicsContext");
			r_gdip.DisposeImage = (GDIPDISPOSEIMAGE)GetProcAddress (hgdip, "GdipDisposeImage");

			input.GdiplusVersion = 1;

			if (startup && r_gdip.CreateFromHDC && r_gdip.DeleteGraphics && r_gdip.SetSmoothingMode && r_gdip.SetPixelOffsetMode && r_gdip.CreatePath &&
				r_gdip.DeletePath && r_gdip.AddPathArc && r_gdip.AddPathRectangle && r_gdip.ClosePathFigure && r_gdip.CreateSolidFill && r_gdip.DelBrush &&
				r_gdip.FillPath && r_gdip.CreatePen1 && r_gdip.DelPen && r_gdip.DrawPath && r_gdip.AddPathEllipse && r_gdip.DrawLines && r_gdip.SetPenLineCap &&
				r_gdip.SetPenLineJoin && r_gdip.CreateBitmapFromScan0 && r_gdip.GetImageGraphicsContext && r_gdip.DisposeImage)
			{
				// kept running for the life of the process, like the library itself
				r_gdip.is_ready = (startup (&token, &input, NULL) == 0);
			}
		}

		r_initonce_end (&init_once);
	}

	return r_gdip.is_ready;
}

VOID r_dc_fillroundrect (
	_In_ HDC hdc,
	_In_ LPCRECT rect,
	_In_ LONG radius,
	_In_ COLORREF fill_clr,
	_In_ COLORREF border_clr
)
{
	PVOID graphics = NULL, path = NULL, brush = NULL, pen = NULL;
	HGDIOBJ hold_pen, hold_brush;
	HBRUSH hbrush;
	HPEN hpen;
	FLOAT x, y, w, h, d;

	radius = min (radius, min (rect->right - rect->left, rect->bottom - rect->top) / 2);

	if (r_dc_initgdiplus () && r_gdip.CreateFromHDC (hdc, &graphics) == 0)
	{
		r_gdip.SetSmoothingMode (graphics, 4); // SmoothingModeAntiAlias
		r_gdip.SetPixelOffsetMode (graphics, 4); // PixelOffsetModeHalf

		// the border runs through the middle of the outer pixel row
		x = (FLOAT)rect->left + 0.5f;
		y = (FLOAT)rect->top + 0.5f;
		w = (FLOAT)(rect->right - rect->left) - 1.0f;
		h = (FLOAT)(rect->bottom - rect->top) - 1.0f;
		d = (FLOAT)(2 * radius);

		if (r_gdip.CreatePath (0, &path) == 0)
		{
			if (radius > 0)
			{
				r_gdip.AddPathArc (path, x, y, d, d, 180.0f, 90.0f);
				r_gdip.AddPathArc (path, x + w - d, y, d, d, 270.0f, 90.0f);
				r_gdip.AddPathArc (path, x + w - d, y + h - d, d, d, 0.0f, 90.0f);
				r_gdip.AddPathArc (path, x, y + h - d, d, d, 90.0f, 90.0f);
				r_gdip.ClosePathFigure (path);
			}
			else
			{
				r_gdip.AddPathRectangle (path, x, y, w, h);
			}

			if (r_gdip.CreateSolidFill (R_ARGB (fill_clr), &brush) == 0)
			{
				r_gdip.FillPath (graphics, brush, path);
				r_gdip.DelBrush (brush);
			}

			if (r_gdip.CreatePen1 (R_ARGB (border_clr), 1.0f, 2, &pen) == 0) // UnitPixel
			{
				r_gdip.DrawPath (graphics, pen, path);
				r_gdip.DelPen (pen);
			}

			r_gdip.DeletePath (path);
		}

		r_gdip.DeleteGraphics (graphics);

		return;
	}

	hbrush = CreateSolidBrush (fill_clr);
	hpen = CreatePen (PS_SOLID, 1, border_clr);

	hold_brush = SelectObject (hdc, hbrush);
	hold_pen = SelectObject (hdc, hpen);

	RoundRect (hdc, rect->left, rect->top, rect->right, rect->bottom, 2 * radius, 2 * radius);

	SelectObject (hdc, hold_brush);
	SelectObject (hdc, hold_pen);

	DeleteObject (hbrush);
	DeleteObject (hpen);
}
