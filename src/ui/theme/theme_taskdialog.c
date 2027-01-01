// Copyright (c) 2027 Bolle - https://github.com/Bolle1987
// theme_taskdialog.c
// Custom task dialogs for dark mode and additional explanatory text.
//
// The TaskDialog of comctl32 has no dark look: its text colors come from the theme class
// TaskDialogStyle, which has no dark variant, so a dark background alone leaves black text on it.
// In the dark theme taskdialog_show shows this dialog instead. It reads the TASKDIALOGCONFIG and
// behaves like a task dialog towards the callers and the tests: class #32770, the same title, real
// button, check box and radio button controls, the TDN_* notifications and the TDM_* messages the
// program uses. The light theme, high contrast, a configuration with a part that is not rebuilt
// here and the crash report keep the TaskDialog of Windows.
//
// With TASKDIALOG_NOTES taskdialog_show_ex uses the custom dialog in every theme.

#include "lib/routine.h"
#include "app/messages.h"
#include "core/state.h"
#include "ui/theme/theme.h"
#include "ui/theme/theme_internal.h"

// layout in logical pixels
#define TD_MARGIN 20
#define TD_ICON_SIZE 32
#define TD_ICON_GAP 12
#define TD_PARAGRAPH_GAP 10
#define TD_BLOCK_GAP 14
#define TD_RADIO_GAP 4
#define TD_PROGRESS_HEIGHT 14
#define TD_PROGRESS_TEXT_PADDING 6 // above and below the progress bar text together; beside it on each side
#define TD_BOTTOM 20
#define TD_TEXT_MIN 260 // width of the text column
#define TD_TEXT_MAX 420
#define TD_FIT_TEXT_MIN 300 // the text column of taskdialog_fitwidth
#define TD_FIT_TEXT_MAX 900
#define TD_BAR_PADX 20 // the button bar
#define TD_BAR_PADY 12
#define TD_BUTTON_HEIGHT 28
#define TD_BUTTON_MINWIDTH 88
#define TD_BUTTON_PADX 16
#define TD_BUTTON_GAP 8
#define TD_CHECK_GAP 24 // verification check box to the first button
#define TD_GLYPH_GAP 6
#define TD_RING 3 // room around a button for the focus ring
#define TD_RADIUS 4
#define TD_LINK_PADX 10 // a command link: room around its arrow and text
#define TD_LINK_PADY 8
#define TD_LINK_GAP 4
#define TD_LINK_ARROW_GAP 8
#define TD_LINK_NOTE_GAP 2
#define TD_NOTE_GAP (TD_BLOCK_GAP + 3) // the content to its small line, as far as the caption of a first radio button
#define TD_HEIGHT_RATIO 85 // highest client height, percent of the work area

#define TD_MAX_BUTTONS 16
#define TD_MAX_RADIOS 8

// control ids of the parts that are no buttons; the push buttons keep the ids of the configuration.
// The TDM_* messages are WM_USER + 101 and up, the private messages stay in the WM_APP range.
#define TD_ID_ICON 0x7F00
#define TD_ID_INSTRUCTION 0x7F01
#define TD_ID_CONTENT 0x7F02
#define TD_ID_PROGRESS 0x7F03
#define TD_ID_VERIFICATION 0x7F04
#define TD_ID_CONTENTNOTE 0x7F05
#define TD_ID_RADIO 0x7F10
#define TD_ID_OLD 0x7FFF // a control of the page before a navigation, destroyed later

#define TD_TIMER_ID 1
#define TD_TIMER_INTERVAL 200

#define TD_PROP L"r_taskdialog"

typedef LPCWSTR (WINAPI *MBGS) (UINT btn); // MB_GetString
typedef BOOL (WINAPI *SDDCB) (HWND hdlg, DIALOG_DPI_CHANGE_BEHAVIORS mask, DIALOG_DPI_CHANGE_BEHAVIORS values); // SetDialogDpiChangeBehavior (win10rs2+)

typedef struct _TD_ITEM
{
	PR_STRING text;
	HWND hwnd;
	INT id;
	BOOLEAN is_commandlink;
} TD_ITEM, *PTD_ITEM;

typedef enum _TD_LOOK
{
	TD_LOOK_DARK,
	TD_LOOK_LIGHT,
	TD_LOOK_HIGHCONTRAST,
} TD_LOOK;

typedef struct _TD_COLORS
{
	COLORREF bg;
	COLORREF bar;
	COLORREF line;
	COLORREF text;
	COLORREF gray; // disabled
	COLORREF note; // the small lines
	COLORREF headline;
	COLORREF frame; // default button, focus, progress
	COLORREF fill; // checked glyphs
	COLORREF button;
	COLORREF button_hot;
	COLORREF button_pressed;
	COLORREF button_border;
	COLORREF track;
} TD_COLORS, *PTD_COLORS;

typedef struct _TD_CONTEXT
{
	// the page, copied from the TASKDIALOGCONFIG: a navigation hands it over only for the time of
	// the SendMessage
	PFTASKDIALOGCALLBACK callback;
	LONG_PTR callback_data;
	TASKDIALOG_FLAGS flags;
	HINSTANCE hinst;
	LPCWSTR main_icon; // a resource id or TD_*_ICON
	PR_STRING title;
	PR_STRING instruction;
	PR_STRING content;
	PR_STRING content_note;
	PR_STRING progress_text;
	PR_STRING verification;
	TASKDIALOG_TONE tone;
	TD_ITEM buttons[TD_MAX_BUTTONS];
	TD_ITEM radios[TD_MAX_RADIOS];
	ULONG button_count;
	ULONG radio_count;
	INT default_button;
	INT default_radio;
	UINT width; // the client width in dialog units (cxWidth), 0 to follow the content

	HWND hwnd;
	HWND hicon;
	HWND hinstruction;
	HWND hcontent;
	HWND hcontentnote;
	HWND hprogress;
	HWND hverification;
	HFONT hfont;
	HFONT hfont_instruction;
	HFONT hfont_note;
	HBRUSH hbrush_bg;
	HBRUSH hbrush_bar;
	HHOOK hhook;
	RECT bar_rect;
	ULONG64 timer_start;
	LONG dpi_value;
	LONG text_width;
	LONG progress_min; // the bar with text has no progress control
	LONG progress_max;
	LONG progress_pos;
	INT result_button;
	INT result_radio;
	BOOL is_checked;
	TD_LOOK look;
	BOOLEAN is_dark; // the chosen theme, read again on WM_SETTINGCHANGE; high contrast goes over it
	BOOLEAN is_created;
	BOOLEAN is_ended;
	BOOLEAN is_link; // content is a SysLink
	BOOLEAN is_scroll; // content is a read-only edit with a scroll bar
	BOOLEAN is_needscroll; // the layout found the content too tall
} TD_CONTEXT, *PTD_CONTEXT;

static volatile LONG s_td_is_system = 0;

VOID taskdialog_usesystem ()
{
	_InterlockedExchange (&s_td_is_system, 1);
}

static BOOLEAN taskdialog_isstring (
	_In_opt_ LPCWSTR string
)
{
	return (string == NULL) || !IS_INTRESOURCE (string);
}

static BOOLEAN taskdialog_iscustom (
	_In_ const TASKDIALOGCONFIG* config,
	_In_ BOOLEAN is_notes
)
{
	ULONG common_count = 0;

	if (_InterlockedCompareExchange (&s_td_is_system, 0, 0))
		return FALSE;

	if (!is_notes)
	{
		// before the configuration is read, the theme is not known yet (reading it here would
		// load the configuration too early)
		if (!app_global.config.table)
			return FALSE;

		if (!r_theme_isenabled ())
			return FALSE;
	}

	if (!config || config->cbSize != sizeof (TASKDIALOGCONFIG))
		return FALSE;

	if (config->dwFlags & (TDF_USE_HICON_MAIN | TDF_USE_HICON_FOOTER | TDF_EXPAND_FOOTER_AREA | TDF_EXPANDED_BY_DEFAULT | TDF_RTL_LAYOUT | TDF_CAN_BE_MINIMIZED))
		return FALSE;

	if (config->pszFooter || config->pszExpandedInformation || config->pszFooterIcon)
		return FALSE;

	if (config->pszMainIcon == TD_SHIELD_ICON || !IS_INTRESOURCE (config->pszMainIcon))
		return FALSE;

	if (!taskdialog_isstring (config->pszWindowTitle) || !taskdialog_isstring (config->pszMainInstruction) || !taskdialog_isstring (config->pszContent) || !taskdialog_isstring (config->pszVerificationText))
		return FALSE;

	for (ULONG i = 0; i < 6; i++)
	{
		if (config->dwCommonButtons & (1 << i))
			common_count += 1;
	}

	if (config->cButtons + common_count > TD_MAX_BUTTONS || config->cRadioButtons > TD_MAX_RADIOS)
		return FALSE;

	for (UINT i = 0; i < config->cButtons; i++)
	{
		if (!taskdialog_isstring (config->pButtons[i].pszButtonText))
			return FALSE;
	}

	for (UINT i = 0; i < config->cRadioButtons; i++)
	{
		if (!taskdialog_isstring (config->pRadioButtons[i].pszButtonText))
			return FALSE;
	}

	return TRUE;
}

static LPCWSTR taskdialog_getcommontext (
	_In_ INT id
)
{
	static R_INITONCE init_once = PR_INITONCE_INIT;
	static MBGS _MB_GetString = NULL;

	LPCWSTR text = NULL;
	PVOID huser32;

	if (r_initonce_begin (&init_once))
	{
		if (NT_SUCCESS (r_sys_getmodulehandle (L"user32.dll", &huser32)))
			_MB_GetString = (MBGS)r_sys_getprocaddress (huser32, "MB_GetString", 0);

		r_initonce_end (&init_once);
	}

	// counted from 0 for IDOK
	if (_MB_GetString)
		text = _MB_GetString ((UINT)(id - 1));

	if (!r_str_isempty (text))
		return text;

	switch (id)
	{
		case IDOK:
			return L"OK";

		case IDYES:
			return L"&Yes";

		case IDNO:
			return L"&No";

		case IDRETRY:
			return L"&Retry";

		case IDCANCEL:
			return L"Cancel";

		case IDCLOSE:
			return L"&Close";
	}

	return L"";
}

static VOID taskdialog_clearpage (
	_Inout_ PTD_CONTEXT context
)
{
	SAFE_DELETE_REFERENCE (context->title);
	SAFE_DELETE_REFERENCE (context->instruction);
	SAFE_DELETE_REFERENCE (context->content);
	SAFE_DELETE_REFERENCE (context->content_note);
	SAFE_DELETE_REFERENCE (context->progress_text);
	SAFE_DELETE_REFERENCE (context->verification);

	for (ULONG i = 0; i < context->button_count; i++)
		SAFE_DELETE_REFERENCE (context->buttons[i].text);

	for (ULONG i = 0; i < context->radio_count; i++)
		SAFE_DELETE_REFERENCE (context->radios[i].text);

	context->button_count = 0;
	context->radio_count = 0;
}

static PR_STRING taskdialog_copystring (
	_In_opt_ LPCWSTR string
)
{
	if (r_str_isempty (string))
		return NULL;

	return r_obj_createstring (string);
}

// notes only come with the first page; a page of a navigation has none
static VOID taskdialog_setpage (
	_Inout_ PTD_CONTEXT context,
	_In_ const TASKDIALOGCONFIG* config,
	_In_opt_ const TASKDIALOG_NOTES* notes
)
{
	// in the order of the TaskDialog: the own buttons, then the common ones
	static const struct
	{
		TASKDIALOG_COMMON_BUTTON_FLAGS flag;
		INT id;
	} common_buttons[] = {
		{TDCBF_OK_BUTTON, IDOK},
		{TDCBF_YES_BUTTON, IDYES},
		{TDCBF_NO_BUTTON, IDNO},
		{TDCBF_RETRY_BUTTON, IDRETRY},
		{TDCBF_CANCEL_BUTTON, IDCANCEL},
		{TDCBF_CLOSE_BUTTON, IDCLOSE},
	};

	BOOLEAN is_commandlinks;
	BOOLEAN is_found;

	taskdialog_clearpage (context);

	is_commandlinks = !!(config->dwFlags & (TDF_USE_COMMAND_LINKS | TDF_USE_COMMAND_LINKS_NO_ICON));

	context->callback = config->pfCallback;
	context->callback_data = config->lpCallbackData;
	context->flags = config->dwFlags;
	context->hinst = config->hInstance;
	context->main_icon = config->pszMainIcon;
	context->width = config->cxWidth;

	context->title = taskdialog_copystring (config->pszWindowTitle ? config->pszWindowTitle : r_app_getname ());
	context->instruction = taskdialog_copystring (config->pszMainInstruction);
	context->content = taskdialog_copystring (config->pszContent);
	context->content_note = notes ? taskdialog_copystring (notes->content) : NULL;
	context->progress_text = notes ? taskdialog_copystring (notes->progress_text) : NULL;
	context->tone = notes ? notes->tone : TASKDIALOG_TONE_ACCENT;
	context->verification = taskdialog_copystring (config->pszVerificationText);

	for (UINT i = 0; i < config->cButtons && context->button_count < TD_MAX_BUTTONS; i++)
	{
		context->buttons[context->button_count].id = config->pButtons[i].nButtonID;
		context->buttons[context->button_count].text = r_obj_createstring (config->pButtons[i].pszButtonText ? config->pButtons[i].pszButtonText : L"");
		context->buttons[context->button_count].hwnd = NULL;
		context->buttons[context->button_count].is_commandlink = is_commandlinks;

		context->button_count += 1;
	}

	for (ULONG i = 0; i < RTL_NUMBER_OF (common_buttons) && context->button_count < TD_MAX_BUTTONS; i++)
	{
		if (!(config->dwCommonButtons & common_buttons[i].flag))
			continue;

		context->buttons[context->button_count].id = common_buttons[i].id;
		context->buttons[context->button_count].text = r_obj_createstring (taskdialog_getcommontext (common_buttons[i].id));
		context->buttons[context->button_count].hwnd = NULL;
		context->buttons[context->button_count].is_commandlink = FALSE;

		context->button_count += 1;
	}

	if (!context->button_count)
	{
		context->buttons[0].id = IDOK;
		context->buttons[0].text = r_obj_createstring (taskdialog_getcommontext (IDOK));
		context->buttons[0].hwnd = NULL;
		context->buttons[0].is_commandlink = FALSE;

		context->button_count = 1;
	}

	for (UINT i = 0; i < config->cRadioButtons && context->radio_count < TD_MAX_RADIOS; i++)
	{
		context->radios[context->radio_count].id = config->pRadioButtons[i].nButtonID;
		context->radios[context->radio_count].text = r_obj_createstring (config->pRadioButtons[i].pszButtonText ? config->pRadioButtons[i].pszButtonText : L"");
		context->radios[context->radio_count].hwnd = NULL;

		context->radio_count += 1;
	}

	context->default_button = context->buttons[0].id;

	for (ULONG i = 0; i < context->button_count; i++)
	{
		if (context->buttons[i].id == config->nDefaultButton)
			context->default_button = config->nDefaultButton;
	}

	context->default_radio = 0;

	if (context->radio_count && !(config->dwFlags & TDF_NO_DEFAULT_RADIO_BUTTON))
	{
		is_found = FALSE;

		for (ULONG i = 0; i < context->radio_count; i++)
		{
			if (context->radios[i].id == config->nDefaultRadioButton)
				is_found = TRUE;
		}

		context->default_radio = is_found ? config->nDefaultRadioButton : context->radios[0].id;
	}

	context->result_radio = context->default_radio;
	context->is_checked = !!(config->dwFlags & TDF_VERIFICATION_FLAG_CHECKED);
}

static BOOLEAN taskdialog_hastextbar (
	_In_ PTD_CONTEXT context
)
{
	return context->progress_text && (context->flags & TDF_SHOW_PROGRESS_BAR) && !(context->flags & TDF_SHOW_MARQUEE_PROGRESS_BAR);
}

static HRESULT taskdialog_notify (
	_In_ PTD_CONTEXT context,
	_In_ UINT msg,
	_In_ WPARAM wparam,
	_In_ LPARAM lparam
)
{
	if (!context->callback)
		return S_OK;

	return context->callback (context->hwnd, msg, wparam, lparam, context->callback_data);
}

static COLORREF taskdialog_mixcolor (
	_In_ COLORREF clr1,
	_In_ COLORREF clr2,
	_In_ LONG percent
)
{
	return RGB (
		(GetRValue (clr1) * percent + GetRValue (clr2) * (100 - percent)) / 100,
		(GetGValue (clr1) * percent + GetGValue (clr2) * (100 - percent)) / 100,
		(GetBValue (clr1) * percent + GetBValue (clr2) * (100 - percent)) / 100
	);
}

static DOUBLE taskdialog_getluminance (
	_In_ COLORREF clr
)
{
	DOUBLE channel[3];

	channel[0] = GetRValue (clr) / 255.0;
	channel[1] = GetGValue (clr) / 255.0;
	channel[2] = GetBValue (clr) / 255.0;

	for (ULONG i = 0; i < RTL_NUMBER_OF (channel); i++)
		channel[i] = (channel[i] <= 0.03928) ? (channel[i] / 12.92) : pow ((channel[i] + 0.055) / 1.055, 2.4);

	return 0.2126 * channel[0] + 0.7152 * channel[1] + 0.0722 * channel[2];
}

static COLORREF taskdialog_getreadable (
	_In_ COLORREF clr,
	_In_ COLORREF bg_clr,
	_In_ DOUBLE ratio
)
{
	COLORREF target_clr;
	COLORREF result;
	DOUBLE bg_luminance;
	DOUBLE luminance;

	bg_luminance = taskdialog_getluminance (bg_clr);

	target_clr = (bg_luminance < 0.18) ? RGB (0xFF, 0xFF, 0xFF) : RGB (0x00, 0x00, 0x00);

	for (LONG percent = 0; percent <= 100; percent += 5)
	{
		result = taskdialog_mixcolor (target_clr, clr, percent);

		luminance = taskdialog_getluminance (result);

		if ((max (luminance, bg_luminance) + 0.05) / (min (luminance, bg_luminance) + 0.05) >= ratio)
			return result;
	}

	return target_clr;
}

static TD_LOOK taskdialog_getlook (
	_In_ BOOLEAN is_dark
)
{
	if (r_theme_ishighcontrast ())
		return TD_LOOK_HIGHCONTRAST;

	return is_dark ? TD_LOOK_DARK : TD_LOOK_LIGHT;
}

static VOID taskdialog_getcolors (
	_In_ PTD_CONTEXT context,
	_Out_ PTD_COLORS colors
)
{
	COLORREF accent_clr;

	if (context->look == TD_LOOK_HIGHCONTRAST)
	{
		colors->bg = GetSysColor (COLOR_WINDOW);
		colors->bar = colors->bg;
		colors->line = GetSysColor (COLOR_WINDOWTEXT);
		colors->text = GetSysColor (COLOR_WINDOWTEXT);
		colors->gray = GetSysColor (COLOR_GRAYTEXT);
		colors->note = colors->text;
		colors->headline = colors->text;
		colors->frame = GetSysColor (COLOR_HIGHLIGHT);
		colors->fill = GetSysColor (COLOR_HIGHLIGHT);
		colors->button = colors->bg;
		colors->button_hot = colors->bg;
		colors->button_pressed = colors->bg;
		colors->button_border = colors->text;
		colors->track = colors->bg;

		return;
	}

	if (context->look == TD_LOOK_LIGHT)
	{
		colors->bg = GetSysColor (COLOR_WINDOW);
		colors->bar = GetSysColor (COLOR_BTNFACE);
		colors->line = RGB (0xDF, 0xDF, 0xDF);
		colors->text = GetSysColor (COLOR_WINDOWTEXT);
		colors->gray = GetSysColor (COLOR_GRAYTEXT);
		colors->note = GetSysColor (COLOR_GRAYTEXT);
		colors->button = RGB (0xFD, 0xFD, 0xFD);
		colors->button_hot = RGB (0xE5, 0xF1, 0xFB);
		colors->button_pressed = RGB (0xCC, 0xE4, 0xF7);
		colors->button_border = RGB (0xAD, 0xAD, 0xAD);
		colors->track = RGB (0xE6, 0xE6, 0xE6);
	}
	else
	{
		colors->bg = WND_BACKGROUND_CLR;
		colors->bar = RGB (0x20, 0x20, 0x20);
		colors->line = RGB (0x3A, 0x3A, 0x3A);
		colors->text = WND_TEXT_CLR;
		colors->gray = WND_BUTTONGRAYTEXT_CLR;
		colors->note = RGB (0xA0, 0xA0, 0xA0);
		colors->button = RGB (0x2D, 0x2D, 0x2D);
		colors->button_hot = RGB (0x3A, 0x3A, 0x3A);
		colors->button_pressed = RGB (0x26, 0x26, 0x26);
		colors->button_border = RGB (0x4A, 0x4A, 0x4A);
		colors->track = RGB (0x40, 0x40, 0x40);
	}

	// a dialog with notes can come before the configuration is read, and reading it here would load it
	// too early
	if (app_global.config.table && theme_isaccentenabled ())
	{
		accent_clr = WND_ACCENT_CLR;

		colors->headline = taskdialog_getreadable (accent_clr, colors->bg, 4.5);
		colors->frame = taskdialog_getreadable (accent_clr, colors->bar, 3.0);
		colors->fill = taskdialog_getreadable (accent_clr, colors->bg, 3.0);
	}
	else if (context->look == TD_LOOK_LIGHT)
	{
		colors->headline = RGB (0x00, 0x33, 0x99);
		colors->frame = RGB (0x00, 0x5F, 0xB8);
		colors->fill = RGB (0x00, 0x5F, 0xB8);
	}
	else
	{
		colors->headline = RGB (0x8F, 0xC3, 0xFF);
		colors->frame = RGB (0x6C, 0xB8, 0xFF);
		colors->fill = RGB (0x4E, 0xA3, 0xF5);
	}

	// the colors of the toolbar switch (R_TOOLBAR_SWITCH_*), whatever the accent
	if (context->tone == TASKDIALOG_TONE_ON)
		colors->headline = (context->look == TD_LOOK_LIGHT) ? RGB (0x0F, 0x7B, 0x0F) : RGB (0x6C, 0xCB, 0x5F);
	else if (context->tone == TASKDIALOG_TONE_OFF)
		colors->headline = (context->look == TD_LOOK_LIGHT) ? RGB (0xC4, 0x2B, 0x1C) : RGB (0xFF, 0x99, 0xA4);
}

COLORREF taskdialog_getdarkframecolor ()
{
	TD_CONTEXT context = {0};
	TD_COLORS colors = {0};

	context.look = TD_LOOK_DARK;

	taskdialog_getcolors (&context, &colors);

	return colors.frame;
}

static PR_STRING taskdialog_striplinks (
	_In_ PR_STRING string
)
{
	R_STRINGBUILDER sb;
	LPCWSTR ptr;
	LPCWSTR end;

	r_obj_initializestringbuilder (&sb, string->length + sizeof (WCHAR));

	ptr = string->buffer;

	while (*ptr)
	{
		if (ptr[0] == L'<' && (_wcsnicmp (ptr, L"<a ", 3) == 0 || _wcsnicmp (ptr, L"<a>", 3) == 0 || _wcsnicmp (ptr, L"</a>", 4) == 0))
		{
			end = wcschr (ptr, L'>');

			if (end)
			{
				ptr = end + 1;
				continue;
			}
		}

		r_obj_appendstringbuilder_ex (&sb, ptr, sizeof (WCHAR));

		ptr += 1;
	}

	return r_obj_finalstringbuilder (&sb);
}

// the edit control needs CR LF for its line breaks
static PR_STRING taskdialog_getedittext (
	_In_ PR_STRING string
)
{
	R_STRINGBUILDER sb;
	LPCWSTR ptr;

	r_obj_initializestringbuilder (&sb, string->length + 64);

	for (ptr = string->buffer; *ptr; ptr++)
	{
		if (ptr[0] == L'\n' && (ptr == string->buffer || ptr[-1] != L'\r'))
			r_obj_appendstringbuilder (&sb, L"\r");

		r_obj_appendstringbuilder_ex (&sb, ptr, sizeof (WCHAR));
	}

	return r_obj_finalstringbuilder (&sb);
}

static BOOLEAN taskdialog_haslinks (
	_In_ PTD_CONTEXT context
)
{
	if (!context->content || !(context->flags & TDF_ENABLE_HYPERLINKS))
		return FALSE;

	for (LPCWSTR ptr = context->content->buffer; *ptr; ptr++)
	{
		if (_wcsnicmp (ptr, L"<a ", 3) == 0 || _wcsnicmp (ptr, L"<a>", 3) == 0)
			return TRUE;
	}

	return FALSE;
}

static VOID taskdialog_appendcaption (
	_Inout_ PR_STRINGBUILDER sb,
	_In_ PR_STRING text
)
{
	for (LPCWSTR ptr = text->buffer; *ptr; ptr++)
	{
		if (ptr[0] == L'&')
		{
			if (ptr[1] != L'&')
				continue;

			ptr += 1;
		}

		r_obj_appendstringbuilder_ex (sb, ptr, sizeof (WCHAR));
	}
}

static VOID taskdialog_copy (
	_In_ PTD_CONTEXT context
)
{
	R_STRINGBUILDER sb;
	PR_STRING string;

	r_obj_initializestringbuilder (&sb, 512);

	r_obj_appendstringbuilderformat (&sb, L"[Window Title]\r\n%s\r\n", r_obj_getstringordefault (context->title, L""));

	if (context->instruction)
		r_obj_appendstringbuilderformat (&sb, L"\r\n[Main Instruction]\r\n%s\r\n", context->instruction->buffer);

	if (context->content)
	{
		string = taskdialog_striplinks (context->content);

		r_obj_appendstringbuilderformat (&sb, L"\r\n[Content]\r\n%s\r\n", string->buffer);

		r_obj_dereference (string);
	}

	if (context->content_note)
		r_obj_appendstringbuilderformat (&sb, L"%s%s\r\n", context->content ? L"" : L"\r\n[Content]\r\n", context->content_note->buffer);

	for (ULONG i = 0; i < context->radio_count; i++)
	{
		r_obj_appendstringbuilderformat (&sb, L"%s(%c) ", i ? L"" : L"\r\n", (context->radios[i].id == context->result_radio) ? L'o' : L' ');
		taskdialog_appendcaption (&sb, context->radios[i].text);
		r_obj_appendstringbuilder (&sb, L"\r\n");
	}

	r_obj_appendstringbuilder (&sb, L"\r\n");

	if (context->verification)
	{
		r_obj_appendstringbuilderformat (&sb, L"[%c] ", context->is_checked ? L'x' : L' ');
		taskdialog_appendcaption (&sb, context->verification);
		r_obj_appendstringbuilder (&sb, L"  ");
	}

	for (ULONG i = 0; i < context->button_count; i++)
	{
		r_obj_appendstringbuilder (&sb, L"[");
		taskdialog_appendcaption (&sb, context->buttons[i].text);
		r_obj_appendstringbuilder (&sb, L"] ");
	}

	string = r_obj_finalstringbuilder (&sb);

	r_str_trimstring2 (&string->sr, L" ", PR_TRIM_END_ONLY);

	r_clipboard_set (context->hwnd, &string->sr);

	r_obj_dereference (string);
}

// the dialog manager has no Ctrl+C, and the focused control gets the key: a message filter of the
// modal loop of this thread takes it for a dialog of this module
static LRESULT CALLBACK taskdialog_msgfilter (
	_In_ INT code,
	_In_ WPARAM wparam,
	_In_ LPARAM lparam
)
{
	PTD_CONTEXT context;
	LPMSG msg;
	HWND hroot;
	DWORD start = 0;
	DWORD end = 0;

	msg = (LPMSG)lparam;

	if (code == MSGF_DIALOGBOX && msg && msg->message == WM_KEYDOWN && (msg->wParam == 'C' || msg->wParam == VK_INSERT) && GetKeyState (VK_CONTROL) < 0 && GetKeyState (VK_SHIFT) >= 0 && GetKeyState (VK_MENU) >= 0)
	{
		hroot = GetAncestor (msg->hwnd, GA_ROOT);

		context = hroot ? GetPropW (hroot, TD_PROP) : NULL;

		if (context)
		{
			if (msg->hwnd == context->hcontent && context->is_scroll)
			{
				SendMessageW (context->hcontent, EM_GETSEL, (WPARAM)&start, (LPARAM)&end);

				if (start != end)
					return CallNextHookEx (NULL, code, wparam, lparam);
			}

			taskdialog_copy (context);

			return TRUE;
		}
	}

	return CallNextHookEx (NULL, code, wparam, lparam);
}

static SIZE taskdialog_measuretext (
	_In_ HDC hdc,
	_In_ HFONT hfont,
	_In_ LPCWSTR text,
	_In_ LONG width,
	_In_ UINT flags
)
{
	RECT rect = {0};
	HGDIOBJ hold_font;
	SIZE size = {0};

	if (r_str_isempty (text))
		return size;

	// width 0: the longest line without wrapping
	rect.right = width ? width : 0x7FFF;

	hold_font = SelectObject (hdc, hfont);

	DrawTextW (hdc, text, -1, &rect, DT_CALCRECT | DT_EXPANDTABS | (width ? (DT_WORDBREAK | DT_EDITCONTROL) : 0) | flags);

	SelectObject (hdc, hold_font);

	size.cx = rect.right - rect.left;
	size.cy = rect.bottom - rect.top;

	return size;
}

static LONG taskdialog_getlineheight (
	_In_ HDC hdc,
	_In_ HFONT hfont
)
{
	TEXTMETRICW tm = {0};
	HGDIOBJ hold_font;

	hold_font = SelectObject (hdc, hfont);

	GetTextMetricsW (hdc, &tm);

	SelectObject (hdc, hold_font);

	return tm.tmHeight;
}

static VOID taskdialog_createfonts (
	_Inout_ PTD_CONTEXT context
)
{
	LOGFONTW lf = {0};
	LONG height;

	SAFE_DELETE_OBJECT (context->hfont);
	SAFE_DELETE_OBJECT (context->hfont_instruction);
	SAFE_DELETE_OBJECT (context->hfont_note);

	if (!r_dc_getdefaultfont (&lf, context->dpi_value, TRUE))
		return;

	height = lf.lfHeight;

	context->hfont = CreateFontIndirectW (&lf);

	lf.lfHeight = height * 4 / 3;

	context->hfont_instruction = CreateFontIndirectW (&lf);

	lf.lfHeight = height * 11 / 12;

	context->hfont_note = CreateFontIndirectW (&lf);
}

static BOOLEAN taskdialog_isnote (
	_In_ PTD_CONTEXT context,
	_In_ HWND hwnd
)
{
	return hwnd && hwnd == context->hcontentnote;
}

static LONG taskdialog_getglyphsize (
	_In_ PTD_CONTEXT context,
	_In_ INT part_id
)
{
	SIZE size = {0};
	HTHEME htheme;

	htheme = r_dc_openthemedata (context->hwnd, VSCLASS_BUTTON, context->dpi_value);

	if (htheme)
	{
		GetThemePartSize (htheme, NULL, part_id, 1, NULL, TS_DRAW, &size);

		CloseThemeData (htheme);
	}

	if (size.cy <= 0)
		size.cy = r_dc_getdpi (13, context->dpi_value);

	return size.cy;
}

static VOID taskdialog_seticon (
	_Inout_ PTD_CONTEXT context
)
{
	HICON hicon = NULL;
	LPWSTR icon_name;
	LONG size;

	if (!context->hicon)
		return;

	size = r_dc_getdpi (TD_ICON_SIZE, context->dpi_value);

	if (context->main_icon == TD_WARNING_ICON)
	{
		hicon = r_sys_loadsharedicon (NULL, IDI_WARNING, size);
	}
	else if (context->main_icon == TD_ERROR_ICON)
	{
		hicon = r_sys_loadsharedicon (NULL, IDI_ERROR, size);
	}
	else if (context->main_icon == TD_INFORMATION_ICON)
	{
		hicon = r_sys_loadsharedicon (NULL, IDI_INFORMATION, size);
	}
	else if (context->main_icon)
	{
		icon_name = (LPWSTR)context->main_icon;

		hicon = r_sys_loadsharedicon (context->hinst ? context->hinst : r_sys_getimagebase (), icon_name, size);
	}

	// shared icons, not destroyed here
	SendMessageW (context->hicon, STM_SETICON, (WPARAM)hicon, 0);
}

static VOID taskdialog_setfonts (
	_In_ PTD_CONTEXT context
)
{
	HWND hchild;
	HFONT hfont;

	for (hchild = GetWindow (context->hwnd, GW_CHILD); hchild; hchild = GetWindow (hchild, GW_HWNDNEXT))
	{
		if (hchild == context->hinstruction)
		{
			hfont = context->hfont_instruction;
		}
		else if (taskdialog_isnote (context, hchild))
		{
			hfont = context->hfont_note;
		}
		else
		{
			hfont = context->hfont;
		}

		SendMessageW (hchild, WM_SETFONT, (WPARAM)hfont, FALSE);
	}
}

static SIZE taskdialog_getbuttonsize (
	_In_ PTD_CONTEXT context,
	_In_ HDC hdc,
	_In_ PTD_ITEM item
)
{
	SIZE size;
	LONG ring;

	ring = r_dc_getdpi (TD_RING, context->dpi_value);

	size = taskdialog_measuretext (hdc, context->hfont, item->text->buffer, 0, DT_SINGLELINE);

	size.cx = max (size.cx + 2 * r_dc_getdpi (TD_BUTTON_PADX, context->dpi_value), r_dc_getdpi (TD_BUTTON_MINWIDTH, context->dpi_value)) + 2 * ring;
	size.cy = r_dc_getdpi (TD_BUTTON_HEIGHT, context->dpi_value) + 2 * ring;

	return size;
}

static SIZE taskdialog_getchecksize (
	_In_ PTD_CONTEXT context,
	_In_ HDC hdc,
	_In_ LPCWSTR text,
	_In_ INT part_id
)
{
	SIZE size;
	LONG glyph;

	glyph = taskdialog_getglyphsize (context, part_id);

	size = taskdialog_measuretext (hdc, context->hfont, text, 0, DT_SINGLELINE);

	size.cx += glyph + r_dc_getdpi (TD_GLYPH_GAP, context->dpi_value) + r_dc_getdpi (4, context->dpi_value);
	size.cy = max (size.cy, glyph) + r_dc_getdpi (6, context->dpi_value);

	return size;
}

// a command link as with the TaskDialog: the caption up to the first line break, the rest is the
// note below it
static VOID taskdialog_splitlink (
	_In_ PTD_ITEM item,
	_Out_ PR_STRINGREF title,
	_Out_ PR_STRINGREF note
)
{
	LPWSTR ptr;

	ptr = wcschr (item->text->buffer, L'\n');

	if (!ptr)
	{
		r_obj_initializestringref2 (title, &item->text->sr);
		r_obj_initializestringrefempty (note);

		return;
	}

	r_obj_initializestringref_ex (title, item->text->buffer, (ULONG_PTR)(ptr - item->text->buffer) * sizeof (WCHAR));
	r_obj_initializestringref (note, ptr + 1);
}

static SIZE taskdialog_measurelinkpart (
	_In_ HDC hdc,
	_In_ HFONT hfont,
	_In_ PR_STRINGREF text,
	_In_ LONG width
)
{
	RECT rect = {0};
	HGDIOBJ hold_font;
	SIZE size = {0};

	if (!text->length)
		return size;

	rect.right = width ? width : 0x7FFF;

	hold_font = SelectObject (hdc, hfont);

	DrawTextW (hdc, text->buffer, (INT)(text->length / sizeof (WCHAR)), &rect, DT_CALCRECT | (width ? (DT_WORDBREAK | DT_EDITCONTROL) : 0));

	SelectObject (hdc, hold_font);

	size.cx = rect.right - rect.left;
	size.cy = rect.bottom - rect.top;

	return size;
}

static LONG taskdialog_getarrowwidth (
	_In_ PTD_CONTEXT context,
	_In_ HDC hdc
)
{
	R_STRINGREF sr;

	if (context->flags & TDF_USE_COMMAND_LINKS_NO_ICON)
		return 0;

	r_obj_initializestringref (&sr, L"\x2192");

	return taskdialog_measurelinkpart (hdc, context->hfont_instruction, &sr, 0).cx + r_dc_getdpi (TD_LINK_ARROW_GAP, context->dpi_value);
}

// width 0: the width without wrapping, otherwise the height at that width
static SIZE taskdialog_getlinksize (
	_In_ PTD_CONTEXT context,
	_In_ HDC hdc,
	_In_ PTD_ITEM item,
	_In_ LONG width
)
{
	R_STRINGREF title;
	R_STRINGREF note;
	SIZE size;
	SIZE note_size;
	LONG padx;
	LONG arrow;
	LONG text_width = 0;

	padx = r_dc_getdpi (TD_LINK_PADX, context->dpi_value);
	arrow = taskdialog_getarrowwidth (context, hdc);

	if (width)
		text_width = max (width - 2 * padx - arrow, 1);

	taskdialog_splitlink (item, &title, &note);

	size = taskdialog_measurelinkpart (hdc, context->hfont_instruction, &title, text_width);

	if (note.length)
	{
		note_size = taskdialog_measurelinkpart (hdc, context->hfont, &note, text_width);

		size.cx = max (size.cx, note_size.cx);
		size.cy += r_dc_getdpi (TD_LINK_NOTE_GAP, context->dpi_value) + note_size.cy;
	}

	size.cx += 2 * padx + arrow;
	size.cy += 2 * r_dc_getdpi (TD_LINK_PADY, context->dpi_value);

	return size;
}

static VOID taskdialog_movewindow (
	_In_ HWND hwnd,
	_In_ LONG x,
	_In_ LONG y,
	_In_ LONG width,
	_In_ LONG height
)
{
	SetWindowPos (hwnd, NULL, x, y, width, height, SWP_NOZORDER | SWP_NOACTIVATE);
}

static HMONITOR taskdialog_getmonitor (
	_In_ HWND hwnd
)
{
	HWND howner;

	howner = GetWindow (hwnd, GW_OWNER);

	return MonitorFromWindow (howner ? howner : hwnd, howner ? MONITOR_DEFAULTTONEAREST : MONITOR_DEFAULTTOPRIMARY);
}

// the horizontal dialog base unit of Windows in logical pixels, which the TaskDialog takes for
// cxWidth
static LONG taskdialog_getbaseunitx ()
{
	return max ((LONG)LOWORD (GetDialogBaseUnits ()), 1);
}

static LONG taskdialog_measurepart (
	_In_ HDC hdc,
	_In_ LPCWSTR text,
	_In_ INT length
)
{
	RECT rect = {0};

	rect.right = 0x7FFF;

	DrawTextW (hdc, text, length, &rect, DT_CALCRECT | DT_EXPANDTABS | DT_NOPREFIX | DT_SINGLELINE);

	return rect.right - rect.left;
}

static BOOLEAN taskdialog_islistnumber (
	_In_ LPCWSTR start,
	_In_ LPCWSTR end
)
{
	if (end - start < 2 || end[-1] != L'.')
		return FALSE;

	for (LPCWSTR ptr = start; ptr < end - 1; ptr++)
	{
		if (*ptr < L'0' || *ptr > L'9')
			return FALSE;
	}

	return TRUE;
}

// a line with a path counts whole, any other line per word; a list number stays with the next word
static LONG taskdialog_getwidestpart (
	_In_ HDC hdc,
	_In_ HFONT hfont,
	_In_opt_ PR_STRING text
)
{
	HGDIOBJ hold_font;
	LPCWSTR line;
	LPCWSTR line_end;
	LPCWSTR start;
	LPCWSTR end;
	LPCWSTR next;
	LONG width = 0;
	BOOLEAN is_path;
	BOOLEAN is_first;

	if (!text)
		return 0;

	hold_font = SelectObject (hdc, hfont);

	for (line = text->buffer; *line; line = *line_end ? line_end + 1 : line_end)
	{
		is_path = FALSE;
		is_first = TRUE;

		for (line_end = line; *line_end && *line_end != L'\n'; line_end++)
		{
			if (*line_end == L'\\')
				is_path = TRUE;
		}

		start = line;

		while (start < line_end)
		{
			while (start < line_end && iswspace (*start))
				start += 1;

			if (is_path)
			{
				end = line_end;

				while (end > start && iswspace (end[-1]))
					end -= 1;
			}
			else
			{
				end = start;

				while (end < line_end && !iswspace (*end))
					end += 1;

				if (is_first && taskdialog_islistnumber (start, end))
				{
					next = end;

					while (next < line_end && iswspace (*next))
						next += 1;

					if (next < line_end)
					{
						end = next;

						while (end < line_end && !iswspace (*end))
							end += 1;
					}
				}
			}

			is_first = FALSE;

			if (end > start)
				width = max (width, taskdialog_measurepart (hdc, start, (INT)(end - start)));

			start = is_path ? line_end : end;
		}
	}

	SelectObject (hdc, hold_font);

	return width;
}

// device pixels at dpi_value in 96 dpi pixels, rounded up
static LONG taskdialog_tological (
	_In_ LONG value,
	_In_ LONG dpi_value
)
{
	return (value * USER_DEFAULT_SCREEN_DPI + dpi_value - 1) / dpi_value;
}

UINT taskdialog_fitwidth (
	_In_ const TASKDIALOGCONFIG* config
)
{
	return taskdialog_fitwidth_ex (config, NULL);
}

UINT taskdialog_fitwidth_ex (
	_In_ const TASKDIALOGCONFIG* config,
	_In_opt_ const TASKDIALOG_NOTES* notes
)
{
	TD_CONTEXT context = {0};
	LOGFONTW lf = {0};
	PR_STRING string;
	HFONT hfont = NULL;
	HFONT hfont_instruction = NULL;
	HDC hdc;
	LONG text_width = 0;
	LONG text_x;
	LONG buttons_width = 0;
	LONG check_width = 0;
	LONG client_width;
	LONG base;
	LONG dpi_value;
	ULONG bar_count = 0;
	UINT result = 0;

	if (_InterlockedCompareExchange (&s_td_is_system, 0, 0))
		return 0;

	if (!config || config->cbSize != sizeof (TASKDIALOGCONFIG) || (config->dwFlags & (TDF_USE_COMMAND_LINKS | TDF_USE_COMMAND_LINKS_NO_ICON)))
		return 0;

	if (!taskdialog_isstring (config->pszWindowTitle) || !taskdialog_isstring (config->pszMainInstruction) || !taskdialog_isstring (config->pszContent) || !taskdialog_isstring (config->pszVerificationText))
		return 0;

	for (UINT i = 0; i < config->cButtons; i++)
	{
		if (!taskdialog_isstring (config->pButtons[i].pszButtonText))
			return 0;
	}

	for (UINT i = 0; i < config->cRadioButtons; i++)
	{
		if (!taskdialog_isstring (config->pRadioButtons[i].pszButtonText))
			return 0;
	}

	// measured at the dialog's dpi: a font scaled up from 96 dpi can be a few pixels wider
	// than the measure scaled up
	dpi_value = config->hwndParent ? r_dc_getwindowdpi (config->hwndParent) : r_dc_getdpivalue (NULL, NULL);

	if (!r_dc_getdefaultfont (&lf, dpi_value, TRUE))
		return 0;

	hdc = GetDC (NULL);

	if (!hdc)
		return 0;

	hfont = CreateFontIndirectW (&lf);

	lf.lfHeight = lf.lfHeight * 4 / 3;

	hfont_instruction = CreateFontIndirectW (&lf);

	if (!hfont || !hfont_instruction)
		goto CleanupExit;

	taskdialog_setpage (&context, config, notes);

	text_x = context.main_icon ? (TD_MARGIN + TD_ICON_SIZE + TD_ICON_GAP) : TD_MARGIN;

	text_width = taskdialog_getwidestpart (hdc, hfont_instruction, context.instruction);

	if (context.content)
	{
		string = taskdialog_haslinks (&context) ? taskdialog_striplinks (context.content) : r_obj_reference (context.content);

		text_width = max (text_width, taskdialog_getwidestpart (hdc, hfont, string));

		r_obj_dereference (string);
	}

	for (ULONG i = 0; i < context.radio_count; i++)
		text_width = max (text_width, taskdialog_getwidestpart (hdc, hfont, context.radios[i].text));

	if (taskdialog_hastextbar (&context))
		text_width = max (text_width, taskdialog_measuretext (hdc, hfont, context.progress_text->buffer, 0, DT_NOPREFIX | DT_SINGLELINE).cx + r_dc_getdpi (2 * TD_PROGRESS_TEXT_PADDING, dpi_value));

	text_width = taskdialog_tological (text_width, dpi_value);

	for (ULONG i = 0; i < context.button_count; i++)
	{
		buttons_width += max (taskdialog_tological (taskdialog_measuretext (hdc, hfont, context.buttons[i].text->buffer, 0, DT_SINGLELINE).cx, dpi_value) + 2 * TD_BUTTON_PADX, TD_BUTTON_MINWIDTH) + 2 * TD_RING;

		if (bar_count)
			buttons_width += TD_BUTTON_GAP - 2 * TD_RING;

		bar_count += 1;
	}

	// the TaskDialog of Windows puts the check box in the row of the buttons
	if (context.verification)
		check_width = taskdialog_tological (taskdialog_measuretext (hdc, hfont, context.verification->buffer, 0, DT_SINGLELINE).cx, dpi_value) + 13 + TD_GLYPH_GAP + TD_CHECK_GAP;

	client_width = max (text_x + min (max (text_width, TD_FIT_TEXT_MIN), TD_FIT_TEXT_MAX) + TD_MARGIN, buttons_width + check_width + 2 * (TD_BAR_PADX - TD_RING));

	base = taskdialog_getbaseunitx ();

	result = (UINT)((client_width * 4 + base - 1) / base);

	taskdialog_clearpage (&context);

CleanupExit:

	SAFE_DELETE_OBJECT (hfont);
	SAFE_DELETE_OBJECT (hfont_instruction);

	ReleaseDC (NULL, hdc);

	return result;
}

static VOID taskdialog_layout (
	_Inout_ PTD_CONTEXT context,
	_In_ BOOLEAN is_keepwidth,
	_In_ BOOLEAN is_keeptop
)
{
	MONITORINFO monitor_info = {0};
	RECT window_rect = {0};
	RECT client_rect = {0};
	SIZE button_size[TD_MAX_BUTTONS] = {0};
	SIZE link_size[TD_MAX_BUTTONS] = {0};
	SIZE check_size = {0};
	SIZE radio_size[TD_MAX_RADIOS] = {0};
	SIZE size;
	PR_STRING string;
	HDC hdc;
	LONG dpi_value;
	LONG content_note_height = 0;
	LONG progress_height;
	LONG margin;
	LONG text_x;
	LONG text_width;
	LONG text_min;
	LONG text_max;
	LONG buttons_width = 0;
	LONG bar_width;
	LONG bar_height;
	LONG bar_padx;
	LONG bar_pady;
	LONG ring;
	LONG client_width;
	LONG client_height;
	LONG max_height;
	LONG upper_height;
	LONG icon_size;
	LONG line_height;
	LONG instruction_height = 0;
	LONG content_height = 0;
	LONG y;
	LONG x;
	LONG nc_width;
	LONG nc_height;
	ULONG bar_count = 0;
	ULONG link_count = 0;
	BOOLEAN is_checkrow;

	dpi_value = context->dpi_value;

	hdc = GetDC (context->hwnd);

	if (!hdc)
		return;

	margin = r_dc_getdpi (TD_MARGIN, dpi_value);
	ring = r_dc_getdpi (TD_RING, dpi_value);
	bar_padx = r_dc_getdpi (TD_BAR_PADX, dpi_value);
	bar_pady = r_dc_getdpi (TD_BAR_PADY, dpi_value);
	icon_size = r_dc_getdpi (TD_ICON_SIZE, dpi_value);
	text_min = r_dc_getdpi (TD_TEXT_MIN, dpi_value);
	text_max = r_dc_getdpi (TD_TEXT_MAX, dpi_value);

	text_x = context->main_icon ? (margin + icon_size + r_dc_getdpi (TD_ICON_GAP, dpi_value)) : margin;

	monitor_info.cbSize = sizeof (monitor_info);

	GetMonitorInfoW (MonitorFromWindow (context->hwnd, MONITOR_DEFAULTTONEAREST), &monitor_info);

	for (ULONG i = 0; i < context->button_count; i++)
	{
		if (context->buttons[i].is_commandlink)
		{
			link_size[i] = taskdialog_getlinksize (context, hdc, &context->buttons[i], 0);

			link_count += 1;

			continue;
		}

		button_size[i] = taskdialog_getbuttonsize (context, hdc, &context->buttons[i]);

		buttons_width += button_size[i].cx;

		if (bar_count)
			buttons_width += r_dc_getdpi (TD_BUTTON_GAP, dpi_value) - 2 * ring;

		bar_count += 1;
	}

	if (context->hverification && context->verification)
		check_size = taskdialog_getchecksize (context, hdc, context->verification->buffer, BP_CHECKBOX);

	for (ULONG i = 0; i < context->radio_count; i++)
		radio_size[i] = taskdialog_getchecksize (context, hdc, context->radios[i].text->buffer, BP_RADIOBUTTON);

	if (is_keepwidth && context->text_width)
	{
		text_width = context->text_width;
	}
	else if (context->width)
	{
		LONG unbreakable;

		client_width = r_dc_getdpi ((LONG)context->width * taskdialog_getbaseunitx () / 4, dpi_value);

		text_width = max (client_width - text_x - margin, r_dc_getdpi (TD_FIT_TEXT_MIN, dpi_value));

		unbreakable = taskdialog_getwidestpart (hdc, context->hfont_instruction, context->instruction);

		if (context->content)
		{
			string = taskdialog_haslinks (context) ? taskdialog_striplinks (context->content) : r_obj_reference (context->content);

			unbreakable = max (unbreakable, taskdialog_getwidestpart (hdc, context->hfont, string));

			r_obj_dereference (string);
		}

		unbreakable = min (unbreakable, r_calc_rectwidth (&monitor_info.rcWork) - text_x - margin - r_dc_getdpi (2 * TD_MARGIN, dpi_value));

		text_width = max (text_width, unbreakable);
	}
	else
	{
		text_width = 0;

		if (context->instruction)
		{
			size = taskdialog_measuretext (hdc, context->hfont_instruction, context->instruction->buffer, 0, DT_NOPREFIX);
			text_width = max (text_width, size.cx);
		}

		if (context->content)
		{
			string = taskdialog_haslinks (context) ? taskdialog_striplinks (context->content) : r_obj_reference (context->content);

			size = taskdialog_measuretext (hdc, context->hfont, string->buffer, 0, DT_NOPREFIX);
			text_width = max (text_width, size.cx);

			r_obj_dereference (string);
		}

		if (context->hcontentnote && context->content_note)
		{
			size = taskdialog_measuretext (hdc, context->hfont_note, context->content_note->buffer, 0, DT_NOPREFIX);
			text_width = max (text_width, size.cx);
		}

		for (ULONG i = 0; i < context->radio_count; i++)
			text_width = max (text_width, radio_size[i].cx);

		for (ULONG i = 0; i < context->button_count; i++)
		{
			if (context->buttons[i].is_commandlink)
				text_width = max (text_width, link_size[i].cx);
		}

		text_width = min (max (text_width, text_min), text_max);

		bar_width = buttons_width + 2 * (bar_padx - ring);

		if (check_size.cx && (bar_width + check_size.cx + r_dc_getdpi (TD_CHECK_GAP, dpi_value)) <= (text_x + text_max + margin))
			bar_width += check_size.cx + r_dc_getdpi (TD_CHECK_GAP, dpi_value);

		text_width = max (text_width, bar_width - text_x - margin);
	}

	client_width = text_x + text_width + margin;

	for (ULONG i = 0; i < context->button_count; i++)
	{
		if (!context->buttons[i].is_commandlink)
			continue;

		link_size[i].cx = text_width;
		link_size[i].cy = taskdialog_getlinksize (context, hdc, &context->buttons[i], text_width).cy;
	}

	is_checkrow = check_size.cx && (buttons_width + check_size.cx + r_dc_getdpi (TD_CHECK_GAP, dpi_value) + 2 * (bar_padx - ring)) > client_width;

	line_height = taskdialog_getlineheight (hdc, context->instruction ? context->hfont_instruction : context->hfont);

	if (context->instruction)
		instruction_height = taskdialog_measuretext (hdc, context->hfont_instruction, context->instruction->buffer, text_width, DT_NOPREFIX).cy;

	if (context->hcontent && context->content)
	{
		if (context->is_link)
		{
			size.cx = 0;
			size.cy = 0;

			SendMessageW (context->hcontent, LM_GETIDEALSIZE, (WPARAM)text_width, (LPARAM)&size);

			content_height = size.cy;
		}
		else
		{
			content_height = taskdialog_measuretext (hdc, context->hfont, context->content->buffer, text_width, DT_NOPREFIX).cy;
		}
	}

	if (context->hcontentnote && context->content_note)
		content_note_height = taskdialog_measuretext (hdc, context->hfont_note, context->content_note->buffer, text_width, DT_NOPREFIX).cy;

	progress_height = r_dc_getdpi (TD_PROGRESS_HEIGHT, dpi_value);

	if (taskdialog_hastextbar (context))
		progress_height = max (progress_height, taskdialog_getlineheight (hdc, context->hfont_note) + r_dc_getdpi (TD_PROGRESS_TEXT_PADDING, dpi_value));

	bar_height = r_dc_getdpi (TD_BUTTON_HEIGHT, dpi_value) + 2 * bar_pady;

	if (is_checkrow)
		bar_height += check_size.cy + r_dc_getdpi (6, dpi_value);

	y = margin + max (0, (icon_size - line_height) / 2);

	upper_height = y + instruction_height;

	if (context->instruction && context->content)
		upper_height += r_dc_getdpi (TD_PARAGRAPH_GAP, dpi_value);

	upper_height += content_height;

	if (content_note_height)
		upper_height += ((context->instruction || content_height) ? r_dc_getdpi (TD_NOTE_GAP, dpi_value) : 0) + content_note_height;

	if (context->radio_count || context->hprogress)
		upper_height += r_dc_getdpi (TD_BLOCK_GAP, dpi_value);

	for (ULONG i = 0; i < context->radio_count; i++)
	{
		if (radio_size[i].cx > text_width)
		{
			LONG caption_width;

			caption_width = text_width - (radio_size[i].cx - taskdialog_measuretext (hdc, context->hfont, context->radios[i].text->buffer, 0, DT_SINGLELINE).cx);

			radio_size[i].cx = text_width;
			radio_size[i].cy = max (taskdialog_measuretext (hdc, context->hfont, context->radios[i].text->buffer, max (caption_width, 1), 0).cy, taskdialog_getglyphsize (context, BP_RADIOBUTTON)) + r_dc_getdpi (6, dpi_value);
		}

		if (i)
			upper_height += r_dc_getdpi (TD_RADIO_GAP, dpi_value);

		upper_height += radio_size[i].cy;
	}

	if (context->hprogress)
		upper_height += (context->radio_count ? r_dc_getdpi (TD_BLOCK_GAP, dpi_value) : 0) + progress_height;

	if (link_count)
	{
		upper_height += r_dc_getdpi (TD_BLOCK_GAP, dpi_value) + (link_count - 1) * r_dc_getdpi (TD_LINK_GAP, dpi_value);

		for (ULONG i = 0; i < context->button_count; i++)
		{
			if (context->buttons[i].is_commandlink)
				upper_height += link_size[i].cy;
		}
	}

	upper_height = max (upper_height, margin + icon_size) + r_dc_getdpi (TD_BOTTOM, dpi_value);

	client_height = upper_height + bar_height;

	GetWindowRect (context->hwnd, &window_rect);
	GetClientRect (context->hwnd, &client_rect);

	nc_width = r_calc_rectwidth (&window_rect) - r_calc_rectwidth (&client_rect);
	nc_height = r_calc_rectheight (&window_rect) - r_calc_rectheight (&client_rect);

	max_height = (r_calc_rectheight (&monitor_info.rcWork) * TD_HEIGHT_RATIO / 100) - nc_height;

	if (client_height > max_height && content_height)
	{
		LONG shrink;

		shrink = min (client_height - max_height, content_height - 3 * taskdialog_getlineheight (hdc, context->hfont));

		if (shrink > 0)
		{
			content_height -= shrink;
			upper_height -= shrink;
			client_height -= shrink;

			if (!context->is_scroll)
				context->is_needscroll = TRUE; // taskdialog_buildpage makes it an edit
		}
	}

	ReleaseDC (context->hwnd, hdc);

	context->text_width = text_width;

	if (context->hicon)
		taskdialog_movewindow (context->hicon, margin, margin, icon_size, icon_size);

	if (context->hinstruction)
	{
		taskdialog_movewindow (context->hinstruction, text_x, y, text_width, instruction_height);

		y += instruction_height;

		if (context->hcontent && context->content)
			y += r_dc_getdpi (TD_PARAGRAPH_GAP, dpi_value);
	}

	if (context->hcontent)
	{
		taskdialog_movewindow (context->hcontent, text_x, y, text_width, content_height);

		y += content_height;
	}

	if (context->hcontentnote)
	{
		if (content_note_height && (context->instruction || content_height))
			y += r_dc_getdpi (TD_NOTE_GAP, dpi_value);

		taskdialog_movewindow (context->hcontentnote, text_x, y, text_width, content_note_height);

		y += content_note_height;
	}

	if (context->radio_count || context->hprogress)
		y += r_dc_getdpi (TD_BLOCK_GAP, dpi_value);

	for (ULONG i = 0; i < context->radio_count; i++)
	{
		if (i)
			y += r_dc_getdpi (TD_RADIO_GAP, dpi_value);

		if (context->radios[i].hwnd)
			taskdialog_movewindow (context->radios[i].hwnd, text_x, y, min (radio_size[i].cx, text_width), radio_size[i].cy);

		y += radio_size[i].cy;
	}

	if (context->hprogress)
	{
		if (context->radio_count)
			y += r_dc_getdpi (TD_BLOCK_GAP, dpi_value);

		taskdialog_movewindow (context->hprogress, text_x, y, text_width, progress_height);

		y += progress_height;
	}

	if (link_count)
	{
		y += r_dc_getdpi (TD_BLOCK_GAP, dpi_value);

		for (ULONG i = 0; i < context->button_count; i++)
		{
			if (!context->buttons[i].is_commandlink)
				continue;

			if (context->buttons[i].hwnd)
				taskdialog_movewindow (context->buttons[i].hwnd, text_x, y, link_size[i].cx, link_size[i].cy);

			y += link_size[i].cy + r_dc_getdpi (TD_LINK_GAP, dpi_value);
		}
	}

	SetRect (&context->bar_rect, 0, upper_height, client_width, client_height);

	y = upper_height + bar_pady - ring;

	if (context->hverification)
	{
		if (is_checkrow)
		{
			taskdialog_movewindow (context->hverification, bar_padx, y, min (check_size.cx, client_width - 2 * bar_padx), check_size.cy);

			y += check_size.cy + r_dc_getdpi (6, dpi_value);
		}
		else
		{
			taskdialog_movewindow (context->hverification, bar_padx, upper_height + (bar_height - check_size.cy) / 2, check_size.cx, check_size.cy);
		}
	}

	x = client_width - (bar_padx - ring) - buttons_width;

	for (ULONG i = 0; i < context->button_count; i++)
	{
		if (context->buttons[i].is_commandlink)
			continue;

		if (context->buttons[i].hwnd)
			taskdialog_movewindow (context->buttons[i].hwnd, x, y, button_size[i].cx, button_size[i].cy);

		x += button_size[i].cx + r_dc_getdpi (TD_BUTTON_GAP, dpi_value) - 2 * ring;
	}

	{
		LONG width;
		LONG height;
		LONG left;
		LONG top;

		width = client_width + nc_width;
		height = client_height + nc_height;

		if (is_keeptop)
		{
			left = window_rect.left;
			top = window_rect.top;
		}
		else
		{
			left = window_rect.left + (r_calc_rectwidth (&window_rect) - width) / 2;
			top = window_rect.top + (r_calc_rectheight (&window_rect) - height) / 2;
		}

		left = max (monitor_info.rcWork.left, min (left, monitor_info.rcWork.right - width));
		top = max (monitor_info.rcWork.top, min (top, monitor_info.rcWork.bottom - height));

		SetWindowPos (context->hwnd, NULL, left, top, width, height, SWP_NOZORDER | SWP_NOACTIVATE);
	}

	InvalidateRect (context->hwnd, NULL, TRUE);
}

static VOID taskdialog_center (
	_In_ PTD_CONTEXT context
)
{
	MONITORINFO monitor_info = {0};
	RECT window_rect = {0};
	RECT parent_rect;
	HWND howner;
	LONG width;
	LONG height;
	LONG left;
	LONG top;

	monitor_info.cbSize = sizeof (monitor_info);

	if (!GetMonitorInfoW (taskdialog_getmonitor (context->hwnd), &monitor_info))
		return;

	GetWindowRect (context->hwnd, &window_rect);

	width = r_calc_rectwidth (&window_rect);
	height = r_calc_rectheight (&window_rect);

	howner = GetWindow (context->hwnd, GW_OWNER);

	if (howner && IsWindowVisible (howner) && !IsIconic (howner) && GetWindowRect (howner, &parent_rect))
	{
		left = parent_rect.left + (r_calc_rectwidth (&parent_rect) - width) / 2;
		top = parent_rect.top + (r_calc_rectheight (&parent_rect) - height) / 2;
	}
	else
	{
		left = monitor_info.rcWork.left + (r_calc_rectwidth (&monitor_info.rcWork) - width) / 2;
		top = monitor_info.rcWork.top + (r_calc_rectheight (&monitor_info.rcWork) - height) / 2;
	}

	left = max (monitor_info.rcWork.left, min (left, monitor_info.rcWork.right - width));
	top = max (monitor_info.rcWork.top, min (top, monitor_info.rcWork.bottom - height));

	SetWindowPos (context->hwnd, NULL, left, top, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
}

static HWND taskdialog_createcontrol (
	_In_ PTD_CONTEXT context,
	_In_ LPCWSTR class_name,
	_In_opt_ LPCWSTR text,
	_In_ ULONG style,
	_In_ INT ctrl_id
)
{
	HWND hctrl;

	hctrl = CreateWindowExW (0, class_name, text ? text : L"", WS_CHILD | WS_VISIBLE | style, 0, 0, 0, 0, context->hwnd, (HMENU)(INT_PTR)ctrl_id, r_sys_getimagebase (), NULL);

	if (hctrl)
		SendMessageW (hctrl, WM_SETFONT, (WPARAM)context->hfont, FALSE);

	return hctrl;
}

static VOID taskdialog_createcontent (
	_Inout_ PTD_CONTEXT context
)
{
	PR_STRING string;

	if (context->hcontent)
	{
		DestroyWindow (context->hcontent);

		context->hcontent = NULL;
	}

	context->is_link = FALSE;

	if (!context->content)
		return;

	if (context->is_scroll)
	{
		string = taskdialog_haslinks (context) ? taskdialog_striplinks (context->content) : r_obj_reference (context->content);

		r_obj_movereference ((PVOID_PTR)&string, taskdialog_getedittext (string));

		context->hcontent = taskdialog_createcontrol (context, WC_EDIT, string->buffer, WS_GROUP | WS_TABSTOP | WS_VSCROLL | ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL, TD_ID_CONTENT);

		r_obj_dereference (string);

		if (context->hcontent)
		{
			SendMessageW (context->hcontent, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN, 0);

			if (context->look == TD_LOOK_DARK)
				r_theme_setdarkmode (context->hcontent, TRUE);
		}
	}
	else if (taskdialog_haslinks (context))
	{
		context->hcontent = taskdialog_createcontrol (context, WC_LINK, context->content->buffer, WS_GROUP | WS_TABSTOP | LWS_NOPREFIX, TD_ID_CONTENT);

		context->is_link = TRUE;
	}
	else
	{
		context->hcontent = taskdialog_createcontrol (context, WC_STATIC, context->content->buffer, SS_LEFT | SS_NOPREFIX | SS_EDITCONTROL, TD_ID_CONTENT);
	}

	// directly after the main instruction in the tab order
	if (context->hcontent)
		SetWindowPos (context->hcontent, context->hinstruction ? context->hinstruction : HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
}

// the controls of the page before a navigation are hidden and destroyed afterwards: the
// navigation can come from the click of one of those buttons, which is still in its handler
static VOID taskdialog_retirecontrols (
	_In_ PTD_CONTEXT context
)
{
	HWND hchild;

	for (hchild = GetWindow (context->hwnd, GW_CHILD); hchild; hchild = GetWindow (hchild, GW_HWNDNEXT))
	{
		ShowWindow (hchild, SW_HIDE);
		EnableWindow (hchild, FALSE);

		SetWindowLongPtrW (hchild, GWLP_ID, TD_ID_OLD);

		// no second default button for the dialog manager or the tests
		if ((GetWindowLongPtrW (hchild, GWL_STYLE) & BS_TYPEMASK) == BS_DEFPUSHBUTTON)
			SendMessageW (hchild, BM_SETSTYLE, BS_PUSHBUTTON, FALSE);
	}

	context->hicon = NULL;
	context->hinstruction = NULL;
	context->hcontent = NULL;
	context->hcontentnote = NULL;
	context->hprogress = NULL;
	context->hverification = NULL;

	PostMessageW (context->hwnd, TD_MSG_DESTROYOLD, 0, 0);
}

static VOID taskdialog_createcontrols (
	_Inout_ PTD_CONTEXT context
)
{
	TD_COLORS colors;
	HWND hdefault = NULL;
	HMENU hmenu;
	ULONG style;
	BOOLEAN is_first;

	taskdialog_getcolors (context, &colors);

	SetWindowTextW (context->hwnd, r_obj_getstringordefault (context->title, L""));

	if (context->main_icon)
		context->hicon = taskdialog_createcontrol (context, WC_STATIC, NULL, SS_ICON | SS_REALSIZECONTROL, TD_ID_ICON);

	taskdialog_seticon (context);

	if (context->instruction)
	{
		context->hinstruction = taskdialog_createcontrol (context, WC_STATIC, context->instruction->buffer, SS_LEFT | SS_NOPREFIX | SS_EDITCONTROL, TD_ID_INSTRUCTION);

		if (context->hinstruction)
			SendMessageW (context->hinstruction, WM_SETFONT, (WPARAM)context->hfont_instruction, FALSE);
	}

	context->is_scroll = FALSE;
	context->is_needscroll = FALSE;

	taskdialog_createcontent (context);

	if (context->content_note)
	{
		context->hcontentnote = taskdialog_createcontrol (context, WC_STATIC, context->content_note->buffer, SS_LEFT | SS_NOPREFIX | SS_EDITCONTROL, TD_ID_CONTENTNOTE);

		if (context->hcontentnote)
			SendMessageW (context->hcontentnote, WM_SETFONT, (WPARAM)context->hfont_note, FALSE);
	}

	for (ULONG i = 0; i < context->radio_count; i++)
	{
		// Windows draws them in high contrast: a long caption wraps there too, from the top
		context->radios[i].hwnd = taskdialog_createcontrol (context, WC_BUTTON, context->radios[i].text->buffer, BS_AUTORADIOBUTTON | BS_MULTILINE | BS_TOP | (i ? 0 : (WS_GROUP | WS_TABSTOP)), TD_ID_RADIO + i);

		if (context->radios[i].hwnd && context->radios[i].id == context->default_radio)
			SendMessageW (context->radios[i].hwnd, BM_SETCHECK, BST_CHECKED, 0);
	}

	if (taskdialog_hastextbar (context))
	{
		context->progress_min = 0;
		context->progress_max = 100;
		context->progress_pos = 0;

		context->hprogress = taskdialog_createcontrol (context, WC_STATIC, NULL, SS_OWNERDRAW, TD_ID_PROGRESS);
	}
	else if (context->flags & (TDF_SHOW_PROGRESS_BAR | TDF_SHOW_MARQUEE_PROGRESS_BAR))
	{
		context->hprogress = taskdialog_createcontrol (context, PROGRESS_CLASS, NULL, WS_GROUP | PBS_SMOOTH | ((context->flags & TDF_SHOW_MARQUEE_PROGRESS_BAR) ? PBS_MARQUEE : 0), TD_ID_PROGRESS);

		if (context->hprogress)
		{
			// flat and in the colors of the dialog: without the visual style it takes them
			SetWindowTheme (context->hprogress, L"", L"");

			SendMessageW (context->hprogress, PBM_SETBKCOLOR, 0, (LPARAM)colors.track);
			SendMessageW (context->hprogress, PBM_SETBARCOLOR, 0, (LPARAM)colors.frame);
			SendMessageW (context->hprogress, PBM_SETRANGE32, 0, 100);
		}
	}

	// the command links before the check box and the bar, in the tab order of the TaskDialog
	is_first = TRUE;

	for (ULONG i = 0; i < context->button_count; i++)
	{
		if (!context->buttons[i].is_commandlink)
			continue;

		style = WS_TABSTOP | ((context->buttons[i].id == context->default_button) ? BS_DEFPUSHBUTTON : BS_PUSHBUTTON) | (is_first ? WS_GROUP : 0);

		context->buttons[i].hwnd = taskdialog_createcontrol (context, WC_BUTTON, context->buttons[i].text->buffer, style, context->buttons[i].id);

		if (context->buttons[i].id == context->default_button)
			hdefault = context->buttons[i].hwnd;

		is_first = FALSE;
	}

	if (context->verification)
	{
		context->hverification = taskdialog_createcontrol (context, WC_BUTTON, context->verification->buffer, BS_AUTOCHECKBOX | WS_GROUP | WS_TABSTOP, TD_ID_VERIFICATION);

		if (context->hverification && context->is_checked)
			SendMessageW (context->hverification, BM_SETCHECK, BST_CHECKED, 0);
	}

	is_first = TRUE;

	for (ULONG i = 0; i < context->button_count; i++)
	{
		if (context->buttons[i].is_commandlink)
			continue;

		style = WS_TABSTOP | ((context->buttons[i].id == context->default_button) ? BS_DEFPUSHBUTTON : BS_PUSHBUTTON) | (is_first ? WS_GROUP : 0);

		context->buttons[i].hwnd = taskdialog_createcontrol (context, WC_BUTTON, context->buttons[i].text->buffer, style, context->buttons[i].id);

		if (context->buttons[i].id == context->default_button)
			hdefault = context->buttons[i].hwnd;

		is_first = FALSE;
	}

	hmenu = GetSystemMenu (context->hwnd, FALSE);

	if (hmenu)
		EnableMenuItem (hmenu, SC_CLOSE, MF_BYCOMMAND | (((context->flags & TDF_ALLOW_DIALOG_CANCELLATION) || GetDlgItem (context->hwnd, IDCANCEL)) ? MF_ENABLED : MF_GRAYED));

	SendMessageW (context->hwnd, DM_SETDEFID, (WPARAM)context->default_button, 0);

	// through the dialog manager: a plain SetFocus leaves the default style where it was
	if (hdefault)
		SendMessageW (context->hwnd, WM_NEXTDLGCTL, (WPARAM)hdefault, TRUE);

	KillTimer (context->hwnd, TD_TIMER_ID);

	if (context->flags & TDF_CALLBACK_TIMER)
	{
		context->timer_start = GetTickCount64 ();

		SetTimer (context->hwnd, TD_TIMER_ID, TD_TIMER_INTERVAL, NULL);
	}
}

static VOID taskdialog_buildpage (
	_Inout_ PTD_CONTEXT context
)
{
	taskdialog_createcontrols (context);

	taskdialog_layout (context, FALSE, FALSE);

	if (context->is_needscroll)
	{
		context->is_scroll = TRUE;

		taskdialog_createcontent (context);

		taskdialog_layout (context, TRUE, TRUE);
	}
}

static VOID taskdialog_click (
	_In_ PTD_CONTEXT context,
	_In_ INT button_id
)
{
	if (context->is_ended)
		return;

	// S_FALSE keeps the dialog open; the callback may have navigated meanwhile
	if (taskdialog_notify (context, TDN_BUTTON_CLICKED, (WPARAM)button_id, 0) == S_FALSE)
		return;

	if (context->is_ended)
		return;

	context->is_ended = TRUE;
	context->result_button = button_id;

	EndDialog (context->hwnd, button_id);
}

static BOOLEAN taskdialog_iscancelallowed (
	_In_ PTD_CONTEXT context
)
{
	return (context->flags & TDF_ALLOW_DIALOG_CANCELLATION) || GetDlgItem (context->hwnd, IDCANCEL);
}

static HWND taskdialog_findbutton (
	_In_ PTD_CONTEXT context,
	_In_ INT button_id
)
{
	for (ULONG i = 0; i < context->button_count; i++)
	{
		if (context->buttons[i].id == button_id)
			return context->buttons[i].hwnd;
	}

	return NULL;
}

static PTD_ITEM taskdialog_findcommandlink (
	_In_ PTD_CONTEXT context,
	_In_ HWND hwnd
)
{
	for (ULONG i = 0; i < context->button_count; i++)
	{
		if (context->buttons[i].is_commandlink && context->buttons[i].hwnd == hwnd)
			return &context->buttons[i];
	}

	return NULL;
}

static VOID taskdialog_setradio (
	_In_ PTD_CONTEXT context,
	_In_ INT radio_id
)
{
	for (ULONG i = 0; i < context->radio_count; i++)
	{
		if (context->radios[i].hwnd)
			SendMessageW (context->radios[i].hwnd, BM_SETCHECK, (context->radios[i].id == radio_id) ? BST_CHECKED : BST_UNCHECKED, 0);
	}

	context->result_radio = radio_id;

	taskdialog_notify (context, TDN_RADIO_BUTTON_CLICKED, (WPARAM)radio_id, 0);
}

static COLORREF taskdialog_getcontrasttext (
	_In_ COLORREF clr
)
{
	DOUBLE brightness;

	brightness = GetRValue (clr) * 0.299 + GetGValue (clr) * 0.587 + GetBValue (clr) * 0.114;

	return (255.0 - brightness < 105.0) ? RGB (0x00, 0x00, 0x00) : RGB (0xFF, 0xFF, 0xFF);
}

static VOID taskdialog_drawtextbar (
	_In_ PTD_CONTEXT context,
	_In_ LPDRAWITEMSTRUCT draw_info
)
{
	TD_COLORS colors;
	RECT area;
	RECT parts[2];
	RECT text_rect;
	COLORREF text_clr[2];
	LPCWSTR text;
	HGDIOBJ hold_font;
	LONG span;
	LONG done;
	INT saved_dc;

	taskdialog_getcolors (context, &colors);

	area = draw_info->rcItem;

	span = max (context->progress_max - context->progress_min, 1);
	done = (LONG)((LONG64)r_calc_rectwidth (&area) * min (max (context->progress_pos - context->progress_min, 0), span) / span);

	SetRect (&parts[0], area.left + done, area.top, area.right, area.bottom);
	SetRect (&parts[1], area.left, area.top, area.left + done, area.bottom);

	text_clr[0] = colors.text;
	text_clr[1] = taskdialog_getcontrasttext (colors.frame);

	r_dc_fillrect (draw_info->hDC, &parts[0], colors.track);
	r_dc_fillrect (draw_info->hDC, &parts[1], colors.frame);

	text = r_obj_getstringordefault (context->progress_text, L"");

	hold_font = SelectObject (draw_info->hDC, context->hfont_note);

	for (ULONG i = 0; i < RTL_NUMBER_OF (parts); i++)
	{
		if (r_calc_rectwidth (&parts[i]) <= 0)
			continue;

		saved_dc = SaveDC (draw_info->hDC);

		IntersectClipRect (draw_info->hDC, parts[i].left, parts[i].top, parts[i].right, parts[i].bottom);

		text_rect = area;

		SetBkMode (draw_info->hDC, TRANSPARENT);
		SetTextColor (draw_info->hDC, text_clr[i]);

		DrawTextW (draw_info->hDC, text, -1, &text_rect, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);

		RestoreDC (draw_info->hDC, saved_dc);
	}

	SelectObject (draw_info->hDC, hold_font);

	// in high contrast the track has the color of the background
	if (context->look == TD_LOOK_HIGHCONTRAST)
		r_dc_framerect (draw_info->hDC, &area, colors.text);
}

static VOID taskdialog_paint (
	_In_ PTD_CONTEXT context,
	_In_ HDC hdc
)
{
	TD_COLORS colors;
	RECT client_rect = {0};
	RECT rect;
	LONG line;

	taskdialog_getcolors (context, &colors);

	GetClientRect (context->hwnd, &client_rect);

	rect = client_rect;
	rect.bottom = context->bar_rect.top;

	r_dc_fillrect (hdc, &rect, colors.bg);

	r_dc_fillrect (hdc, &context->bar_rect, colors.bar);

	line = max (r_dc_getdpi (1, context->dpi_value), 1);

	SetRect (&rect, context->bar_rect.left, context->bar_rect.top, context->bar_rect.right, context->bar_rect.top + line);

	r_dc_fillrect (hdc, &rect, colors.line);
}

static LRESULT taskdialog_drawbutton (
	_In_ PTD_CONTEXT context,
	_In_ LPNMCUSTOMDRAW draw_info
)
{
	TD_COLORS colors;
	R_STRINGREF sr;
	WCHAR text[256];
	RECT rect;
	HGDIOBJ hold_font;
	COLORREF fill_clr;
	LONG ring;
	LONG radius;
	LONG border;
	BOOLEAN is_default;
	BOOLEAN is_focus;

	if (draw_info->dwDrawStage != CDDS_PREPAINT || context->look == TD_LOOK_HIGHCONTRAST)
		return CDRF_DODEFAULT;

	taskdialog_getcolors (context, &colors);

	ring = r_dc_getdpi (TD_RING, context->dpi_value);
	radius = r_dc_getdpi (TD_RADIUS, context->dpi_value);
	border = max (r_dc_getdpi (2, context->dpi_value), 2);

	is_default = (GetWindowLongPtrW (draw_info->hdr.hwndFrom, GWL_STYLE) & BS_TYPEMASK) == BS_DEFPUSHBUTTON || (draw_info->uItemState & CDIS_DEFAULT);
	is_focus = (draw_info->uItemState & CDIS_FOCUS) && !(r_ctrl_getuistate (draw_info->hdr.hwndFrom, 0) & UISF_HIDEFOCUS);

	r_dc_fillrect (draw_info->hdc, &draw_info->rc, colors.bar);

	if (draw_info->uItemState & CDIS_SELECTED)
	{
		fill_clr = colors.button_pressed;
	}
	else if ((draw_info->uItemState & CDIS_HOT) && !(draw_info->uItemState & CDIS_DISABLED))
	{
		fill_clr = colors.button_hot;
	}
	else
	{
		fill_clr = colors.button;
	}

	if (is_focus)
		r_dc_fillroundrect (draw_info->hdc, &draw_info->rc, radius + ring, colors.frame, colors.frame);

	rect = draw_info->rc;

	InflateRect (&rect, -ring, -ring);

	if (is_focus)
	{
		RECT gap_rect = rect;

		InflateRect (&gap_rect, ring - 1, ring - 1);

		r_dc_fillroundrect (draw_info->hdc, &gap_rect, radius + ring - 1, colors.bar, colors.bar);
	}

	if (is_default && !(draw_info->uItemState & CDIS_DISABLED))
	{
		RECT inner_rect = rect;

		r_dc_fillroundrect (draw_info->hdc, &rect, radius, colors.frame, colors.frame);

		InflateRect (&inner_rect, -border, -border);

		r_dc_fillroundrect (draw_info->hdc, &inner_rect, max (radius - border, 1), fill_clr, fill_clr);
	}
	else
	{
		r_dc_fillroundrect (draw_info->hdc, &rect, radius, fill_clr, colors.button_border);
	}

	GetWindowTextW (draw_info->hdr.hwndFrom, text, RTL_NUMBER_OF (text));

	r_obj_initializestringref (&sr, text);

	hold_font = SelectObject (draw_info->hdc, context->hfont);

	r_dc_drawtext (NULL, draw_info->hdc, &sr, &rect, 0, 0, DT_CENTER | DT_VCENTER | DT_SINGLELINE | ((r_ctrl_getuistate (draw_info->hdr.hwndFrom, 0) & UISF_HIDEACCEL) ? DT_HIDEPREFIX : 0), (draw_info->uItemState & CDIS_DISABLED) ? colors.gray : colors.text);

	SelectObject (draw_info->hdc, hold_font);

	return CDRF_SKIPDEFAULT;
}

static LRESULT taskdialog_drawcommandlink (
	_In_ PTD_CONTEXT context,
	_In_ PTD_ITEM item,
	_In_ LPNMCUSTOMDRAW draw_info
)
{
	TD_COLORS colors;
	R_STRINGREF title;
	R_STRINGREF note;
	RECT rect;
	RECT calc_rect;
	HGDIOBJ hold_font;
	COLORREF fill_clr;
	LONG arrow;
	UINT flags;
	BOOLEAN is_focus;
	BOOLEAN is_disabled;

	if (draw_info->dwDrawStage != CDDS_PREPAINT)
		return CDRF_DODEFAULT;

	taskdialog_getcolors (context, &colors);

	is_disabled = !!(draw_info->uItemState & CDIS_DISABLED);
	is_focus = (draw_info->uItemState & CDIS_FOCUS) && !(r_ctrl_getuistate (draw_info->hdr.hwndFrom, 0) & UISF_HIDEFOCUS);

	r_dc_fillrect (draw_info->hdc, &draw_info->rc, colors.bg);

	if (draw_info->uItemState & CDIS_SELECTED)
	{
		fill_clr = colors.button_pressed;
	}
	else if ((draw_info->uItemState & CDIS_HOT) && !is_disabled)
	{
		fill_clr = colors.button_hot;
	}
	else
	{
		fill_clr = colors.bg;
	}

	if (is_focus || fill_clr != colors.bg)
		r_dc_fillroundrect (draw_info->hdc, &draw_info->rc, r_dc_getdpi (TD_RADIUS, context->dpi_value), fill_clr, is_focus ? colors.frame : fill_clr);

	flags = DT_WORDBREAK | DT_EDITCONTROL | ((r_ctrl_getuistate (draw_info->hdr.hwndFrom, 0) & UISF_HIDEACCEL) ? DT_HIDEPREFIX : 0);

	rect = draw_info->rc;

	InflateRect (&rect, -r_dc_getdpi (TD_LINK_PADX, context->dpi_value), -r_dc_getdpi (TD_LINK_PADY, context->dpi_value));

	SetBkMode (draw_info->hdc, TRANSPARENT);
	SetTextColor (draw_info->hdc, is_disabled ? colors.gray : colors.headline);

	hold_font = SelectObject (draw_info->hdc, context->hfont_instruction);

	arrow = taskdialog_getarrowwidth (context, draw_info->hdc);

	if (arrow)
	{
		DrawTextW (draw_info->hdc, L"\x2192", 1, &rect, DT_SINGLELINE | DT_NOPREFIX);

		rect.left += arrow;
	}

	taskdialog_splitlink (item, &title, &note);

	calc_rect = rect;

	DrawTextW (draw_info->hdc, title.buffer, (INT)(title.length / sizeof (WCHAR)), &calc_rect, flags | DT_CALCRECT);
	DrawTextW (draw_info->hdc, title.buffer, (INT)(title.length / sizeof (WCHAR)), &rect, flags);

	if (note.length)
	{
		rect.top = calc_rect.bottom + r_dc_getdpi (TD_LINK_NOTE_GAP, context->dpi_value);

		SelectObject (draw_info->hdc, context->hfont);
		SetTextColor (draw_info->hdc, is_disabled ? colors.gray : colors.text);

		DrawTextW (draw_info->hdc, note.buffer, (INT)(note.length / sizeof (WCHAR)), &rect, flags);
	}

	SelectObject (draw_info->hdc, hold_font);

	return CDRF_SKIPDEFAULT;
}

static LRESULT taskdialog_drawcheck (
	_In_ PTD_CONTEXT context,
	_In_ LPNMCUSTOMDRAW draw_info
)
{
	TD_COLORS colors;
	R_STRINGREF sr;
	WCHAR text[512];
	RECT glyph_rect;
	RECT text_rect;
	HGDIOBJ hold_font;
	HTHEME htheme;
	LONG_PTR style;
	LONG glyph;
	INT part_id;
	INT state_id;
	INT check_offset;
	UINT flags;
	LONG text_top = 0;
	BOOLEAN is_wrap = FALSE;

	if (draw_info->dwDrawStage != CDDS_PREPAINT || context->look == TD_LOOK_HIGHCONTRAST)
		return CDRF_DODEFAULT;

	taskdialog_getcolors (context, &colors);

	style = GetWindowLongPtrW (draw_info->hdr.hwndFrom, GWL_STYLE);

	part_id = ((style & BS_TYPEMASK) == BS_AUTORADIOBUTTON || (style & BS_TYPEMASK) == BS_RADIOBUTTON) ? BP_RADIOBUTTON : BP_CHECKBOX;

	check_offset = (SendMessageW (draw_info->hdr.hwndFrom, BM_GETCHECK, 0, 0) == BST_CHECKED) ? (CBS_CHECKEDNORMAL - CBS_UNCHECKEDNORMAL) : 0;

	if (draw_info->uItemState & CDIS_DISABLED)
	{
		state_id = CBS_UNCHECKEDDISABLED + check_offset;
	}
	else if (draw_info->uItemState & CDIS_SELECTED)
	{
		state_id = CBS_UNCHECKEDPRESSED + check_offset;
	}
	else if (draw_info->uItemState & CDIS_HOT)
	{
		state_id = CBS_UNCHECKEDHOT + check_offset;
	}
	else
	{
		state_id = CBS_UNCHECKEDNORMAL + check_offset;
	}

	r_dc_fillrect (draw_info->hdc, &draw_info->rc, (draw_info->hdr.hwndFrom == context->hverification) ? colors.bar : colors.bg);

	glyph = taskdialog_getglyphsize (context, part_id);

	hold_font = SelectObject (draw_info->hdc, context->hfont);

	if (part_id == BP_RADIOBUTTON)
	{
		is_wrap = TRUE;

		text_top = draw_info->rc.top + r_dc_getdpi (3, context->dpi_value);

		SetRect (&glyph_rect, draw_info->rc.left, text_top + (taskdialog_getlineheight (draw_info->hdc, context->hfont) - glyph) / 2, draw_info->rc.left + glyph, 0);
	}
	else
	{
		SetRect (&glyph_rect, draw_info->rc.left, draw_info->rc.top + (r_calc_rectheight (&draw_info->rc) - glyph) / 2, draw_info->rc.left + glyph, 0);
	}

	glyph_rect.bottom = glyph_rect.top + glyph;

	if (!theme_drawcheckglyph_ex (draw_info->hdc, &glyph_rect, part_id, state_id, context->look == TD_LOOK_DARK, context->dpi_value, colors.fill))
	{
		htheme = r_dc_openthemedata (draw_info->hdr.hwndFrom, VSCLASS_BUTTON, context->dpi_value);

		if (htheme)
		{
			DrawThemeBackground (htheme, draw_info->hdc, part_id, state_id, &glyph_rect, NULL);

			CloseThemeData (htheme);
		}
		else
		{
			UINT frame_state;

			frame_state = (part_id == BP_RADIOBUTTON) ? DFCS_BUTTONRADIO : DFCS_BUTTONCHECK;

			if (check_offset)
				frame_state |= DFCS_CHECKED;

			if (draw_info->uItemState & CDIS_DISABLED)
				frame_state |= DFCS_INACTIVE;

			if (draw_info->uItemState & CDIS_SELECTED)
				frame_state |= DFCS_PUSHED;

			DrawFrameControl (draw_info->hdc, &glyph_rect, DFC_BUTTON, frame_state);
		}
	}

	GetWindowTextW (draw_info->hdr.hwndFrom, text, RTL_NUMBER_OF (text));

	r_obj_initializestringref (&sr, text);

	text_rect = draw_info->rc;
	text_rect.left = glyph_rect.right + r_dc_getdpi (TD_GLYPH_GAP, context->dpi_value);

	if (is_wrap)
	{
		text_rect.top = text_top;

		flags = DT_LEFT | DT_WORDBREAK | DT_EDITCONTROL;
	}
	else
	{
		flags = DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS;
	}

	flags |= (r_ctrl_getuistate (draw_info->hdr.hwndFrom, 0) & UISF_HIDEACCEL) ? DT_HIDEPREFIX : 0;

	r_dc_drawtext (NULL, draw_info->hdc, &sr, &text_rect, 0, 0, flags, (draw_info->uItemState & CDIS_DISABLED) ? colors.gray : colors.text);

	if ((draw_info->uItemState & CDIS_FOCUS) && !(r_ctrl_getuistate (draw_info->hdr.hwndFrom, 0) & UISF_HIDEFOCUS))
	{
		RECT calc_rect = text_rect;

		DrawTextW (draw_info->hdc, text, -1, &calc_rect, flags | DT_CALCRECT);

		calc_rect.top = is_wrap ? (text_top - 1) : (draw_info->rc.top + 1);
		calc_rect.bottom = is_wrap ? min (calc_rect.bottom + 1, draw_info->rc.bottom) : (draw_info->rc.bottom - 1);
		calc_rect.left -= r_dc_getdpi (2, context->dpi_value);
		calc_rect.right = min (calc_rect.right + r_dc_getdpi (2, context->dpi_value), draw_info->rc.right);

		r_dc_framerect (draw_info->hdc, &calc_rect, colors.frame);
	}

	SelectObject (draw_info->hdc, hold_font);

	return CDRF_SKIPDEFAULT;
}

// the links of the content (dwItemSpec is the link index, -1 for plain text)
static LRESULT taskdialog_drawlink (
	_In_ PTD_CONTEXT context,
	_In_ LPNMCUSTOMDRAW draw_info
)
{
	TD_COLORS colors;

	if (draw_info->dwDrawStage == CDDS_PREPAINT)
		return CDRF_NOTIFYITEMDRAW;

	if (draw_info->dwDrawStage == CDDS_ITEMPREPAINT)
	{
		taskdialog_getcolors (context, &colors);

		if ((LONG_PTR)draw_info->dwItemSpec < 0)
			SetTextColor (draw_info->hdc, colors.text);
		else if (context->look == TD_LOOK_HIGHCONTRAST)
			SetTextColor (draw_info->hdc, colors.headline);
		else
			SetTextColor (draw_info->hdc, theme_getlinkcolor (context->look == TD_LOOK_DARK));

		return CDRF_NEWFONT;
	}

	return CDRF_DODEFAULT;
}

static VOID taskdialog_setdpibehavior (
	_In_ HWND hwnd
)
{
	static R_INITONCE init_once = PR_INITONCE_INIT;
	static SDDCB _SetDialogDpiChangeBehavior = NULL;

	PVOID huser32;

	if (r_initonce_begin (&init_once))
	{
		if (NT_SUCCESS (r_sys_getmodulehandle (L"user32.dll", &huser32)))
			_SetDialogDpiChangeBehavior = (SDDCB)r_sys_getprocaddress (huser32, "SetDialogDpiChangeBehavior", 0);

		r_initonce_end (&init_once);
	}

	// the layout follows a new dpi by itself (WM_DPICHANGED), the dialog manager does not scale it
	if (_SetDialogDpiChangeBehavior)
		_SetDialogDpiChangeBehavior (hwnd, DDC_DISABLE_ALL, DDC_DISABLE_ALL);
}

static INT_PTR taskdialog_setresult (
	_In_ HWND hwnd,
	_In_ LONG_PTR result
)
{
	SetWindowLongPtrW (hwnd, DWLP_MSGRESULT, result);

	return TRUE;
}

static VOID taskdialog_playsound (
	_In_ PTD_CONTEXT context
)
{
	if (context->main_icon == TD_WARNING_ICON)
	{
		MessageBeep (MB_ICONWARNING);
	}
	else if (context->main_icon == TD_ERROR_ICON)
	{
		MessageBeep (MB_ICONERROR);
	}
	else if (context->main_icon == TD_INFORMATION_ICON)
	{
		MessageBeep (MB_ICONINFORMATION);
	}
}

static INT_PTR CALLBACK taskdialog_dlgproc (
	_In_ HWND hwnd,
	_In_ UINT msg,
	_In_ WPARAM wparam,
	_In_ LPARAM lparam
)
{
	PTD_CONTEXT context;

	if (msg == WM_INITDIALOG)
	{
		MONITORINFO monitor_info = {0};

		context = (PTD_CONTEXT)lparam;

		context->hwnd = hwnd;
		context->is_created = TRUE;

		SetPropW (hwnd, TD_PROP, context);

		taskdialog_setdpibehavior (hwnd);

		// on the monitor of the owner before anything is measured, so the dpi is the right one
		monitor_info.cbSize = sizeof (monitor_info);

		if (GetMonitorInfoW (taskdialog_getmonitor (hwnd), &monitor_info))
			SetWindowPos (hwnd, NULL, monitor_info.rcWork.left + r_calc_rectwidth (&monitor_info.rcWork) / 2, monitor_info.rcWork.top + r_calc_rectheight (&monitor_info.rcWork) / 2, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);

		context->dpi_value = r_dc_getwindowdpi (hwnd);

		context->look = taskdialog_getlook (context->is_dark);

		theme_setwindowframe (hwnd, context->look == TD_LOOK_DARK);

		{
			TD_COLORS colors;

			taskdialog_getcolors (context, &colors);

			context->hbrush_bg = CreateSolidBrush (colors.bg);
			context->hbrush_bar = CreateSolidBrush (colors.bar);
		}

		taskdialog_createfonts (context);

		taskdialog_buildpage (context);

		taskdialog_center (context);

		context->hhook = SetWindowsHookExW (WH_MSGFILTER, &taskdialog_msgfilter, NULL, GetCurrentThreadId ());

		// the order of the TaskDialog; both come before the dialog is shown
		taskdialog_notify (context, TDN_DIALOG_CONSTRUCTED, 0, 0);
		taskdialog_notify (context, TDN_CREATED, 0, 0);

		taskdialog_playsound (context);

		// the focus is set on the default button (taskdialog_createcontrols)
		return FALSE;
	}

	context = GetPropW (hwnd, TD_PROP);

	if (!context)
		return FALSE;

	switch (msg)
	{
		case WM_DESTROY:
		{
			KillTimer (hwnd, TD_TIMER_ID);

			if (context->hhook)
			{
				UnhookWindowsHookEx (context->hhook);

				context->hhook = NULL;
			}

			taskdialog_notify (context, TDN_DESTROYED, 0, 0);

			RemovePropW (hwnd, TD_PROP);

			SAFE_DELETE_OBJECT (context->hfont);
			SAFE_DELETE_OBJECT (context->hfont_instruction);
			SAFE_DELETE_OBJECT (context->hfont_note);
			SAFE_DELETE_OBJECT (context->hbrush_bg);
			SAFE_DELETE_OBJECT (context->hbrush_bar);

			break;
		}

		case WM_ERASEBKGND:
		{
			return taskdialog_setresult (hwnd, TRUE);
		}

		case WM_PAINT:
		{
			PAINTSTRUCT ps;
			HDC hdc;

			hdc = BeginPaint (hwnd, &ps);

			if (hdc)
			{
				taskdialog_paint (context, hdc);

				EndPaint (hwnd, &ps);
			}

			return TRUE;
		}

		case WM_CTLCOLORSTATIC:
		case WM_CTLCOLOREDIT:
		case WM_CTLCOLORBTN:
		{
			TD_COLORS colors;
			HDC hdc;
			BOOLEAN is_bar;

			taskdialog_getcolors (context, &colors);

			hdc = (HDC)wparam;

			is_bar = ((HWND)lparam == context->hverification);

			if ((HWND)lparam == context->hinstruction)
			{
				SetTextColor (hdc, colors.headline);
			}
			else if (taskdialog_isnote (context, (HWND)lparam))
			{
				SetTextColor (hdc, colors.note);
			}
			else
			{
				SetTextColor (hdc, colors.text);
			}

			SetBkColor (hdc, is_bar ? colors.bar : colors.bg);

			// a brush of its own, not DC_BRUSH: the icon control paints through another dc
			return (INT_PTR)(is_bar ? context->hbrush_bar : context->hbrush_bg);
		}

		case WM_DRAWITEM:
		{
			if (wparam != TD_ID_PROGRESS || !taskdialog_hastextbar (context) || !lparam)
				break;

			taskdialog_drawtextbar (context, (LPDRAWITEMSTRUCT)lparam);

			return TRUE;
		}

		case WM_NOTIFY:
		{
			LPNMHDR hdr;
			PTD_ITEM item;
			LONG_PTR style;

			hdr = (LPNMHDR)lparam;

			if (!hdr)
				break;

			if (hdr->code == NM_CUSTOMDRAW)
			{
				if (hdr->hwndFrom == context->hcontent && context->is_link)
					return taskdialog_setresult (hwnd, taskdialog_drawlink (context, (LPNMCUSTOMDRAW)lparam));

				style = GetWindowLongPtrW (hdr->hwndFrom, GWL_STYLE) & BS_TYPEMASK;

				if (GetDlgCtrlID (hdr->hwndFrom) == TD_ID_OLD)
					break;

				if (hdr->hwndFrom == context->hverification || (GetDlgCtrlID (hdr->hwndFrom) >= TD_ID_RADIO && GetDlgCtrlID (hdr->hwndFrom) < TD_ID_RADIO + TD_MAX_RADIOS))
					return taskdialog_setresult (hwnd, taskdialog_drawcheck (context, (LPNMCUSTOMDRAW)lparam));

				item = taskdialog_findcommandlink (context, hdr->hwndFrom);

				if (item)
					return taskdialog_setresult (hwnd, taskdialog_drawcommandlink (context, item, (LPNMCUSTOMDRAW)lparam));

				if (style == BS_PUSHBUTTON || style == BS_DEFPUSHBUTTON)
					return taskdialog_setresult (hwnd, taskdialog_drawbutton (context, (LPNMCUSTOMDRAW)lparam));

				break;
			}

			if ((hdr->code == NM_CLICK || hdr->code == NM_RETURN) && hdr->hwndFrom == context->hcontent && context->is_link)
			{
				PNMLINK link;

				link = (PNMLINK)lparam;

				taskdialog_notify (context, TDN_HYPERLINK_CLICKED, 0, (LPARAM)link->item.szUrl);

				return TRUE;
			}

			break;
		}

		case WM_COMMAND:
		{
			INT ctrl_id;

			ctrl_id = LOWORD (wparam);

			if (ctrl_id == TD_ID_OLD)
				break;

			if (ctrl_id == TD_ID_VERIFICATION)
			{
				if (HIWORD (wparam) == BN_CLICKED)
				{
					context->is_checked = (SendMessageW (context->hverification, BM_GETCHECK, 0, 0) == BST_CHECKED);

					taskdialog_notify (context, TDN_VERIFICATION_CLICKED, (WPARAM)context->is_checked, 0);
				}

				return TRUE;
			}

			if (ctrl_id >= TD_ID_RADIO && ctrl_id < TD_ID_RADIO + (INT)context->radio_count)
			{
				if (HIWORD (wparam) == BN_CLICKED && context->result_radio != context->radios[ctrl_id - TD_ID_RADIO].id)
					taskdialog_setradio (context, context->radios[ctrl_id - TD_ID_RADIO].id);

				return TRUE;
			}

			if ((ctrl_id >= TD_ID_ICON && ctrl_id <= TD_ID_PROGRESS) || ctrl_id == TD_ID_CONTENTNOTE)
				break;

			if (taskdialog_findbutton (context, ctrl_id))
			{
				if (IsWindowEnabled (taskdialog_findbutton (context, ctrl_id)))
					taskdialog_click (context, ctrl_id);
			}
			else if (ctrl_id == IDCANCEL && taskdialog_iscancelallowed (context))
			{
				taskdialog_click (context, IDCANCEL);
			}

			return TRUE;
		}

		case WM_CLOSE:
		{
			if (taskdialog_iscancelallowed (context))
				taskdialog_click (context, IDCANCEL);

			return TRUE;
		}

		case WM_TIMER:
		{
			if (wparam != TD_TIMER_ID)
				break;

			if (taskdialog_notify (context, TDN_TIMER, (WPARAM)(GetTickCount64 () - context->timer_start), 0) == S_FALSE)
				context->timer_start = GetTickCount64 ();

			return TRUE;
		}

		case WM_DPICHANGED:
		{
			LPRECT rect;

			rect = (LPRECT)lparam;

			context->dpi_value = HIWORD (wparam);

			taskdialog_createfonts (context);
			taskdialog_setfonts (context);
			taskdialog_seticon (context);

			if (rect)
				SetWindowPos (hwnd, NULL, rect->left, rect->top, r_calc_rectwidth (rect), r_calc_rectheight (rect), SWP_NOZORDER | SWP_NOACTIVATE);

			taskdialog_layout (context, FALSE, FALSE);

			return TRUE;
		}

		case WM_SETTINGCHANGE:
		case WM_DWMCOLORIZATIONCOLORCHANGED:
		case WM_SYSCOLORCHANGE:
		{
			TD_COLORS colors;
			TD_LOOK look;

			if (app_global.config.table)
				context->is_dark = r_theme_isdarkselected ();

			look = taskdialog_getlook (context->is_dark);

			if (look != context->look)
			{
				context->look = look;

				theme_setwindowframe (hwnd, look == TD_LOOK_DARK);

				if (context->hcontent && context->is_scroll)
					r_theme_setdarkmode (context->hcontent, look == TD_LOOK_DARK);
			}

			taskdialog_getcolors (context, &colors);

			SAFE_DELETE_OBJECT (context->hbrush_bg);
			SAFE_DELETE_OBJECT (context->hbrush_bar);

			context->hbrush_bg = CreateSolidBrush (colors.bg);
			context->hbrush_bar = CreateSolidBrush (colors.bar);

			if (context->hprogress && !taskdialog_hastextbar (context))
			{
				SendMessageW (context->hprogress, PBM_SETBKCOLOR, 0, (LPARAM)colors.track);
				SendMessageW (context->hprogress, PBM_SETBARCOLOR, 0, (LPARAM)colors.frame);
			}

			RedrawWindow (hwnd, NULL, NULL, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN);

			break;
		}

		case TD_MSG_DESTROYOLD:
		{
			HWND hchild;
			HWND hnext;

			for (hchild = GetWindow (hwnd, GW_CHILD); hchild; hchild = hnext)
			{
				hnext = GetWindow (hchild, GW_HWNDNEXT);

				if (GetDlgCtrlID (hchild) == TD_ID_OLD)
					DestroyWindow (hchild);
			}

			return TRUE;
		}

		case TDM_NAVIGATE_PAGE:
		{
			const TASKDIALOGCONFIG* config;

			config = (const TASKDIALOGCONFIG*)lparam;

			if (!config || config->cbSize != sizeof (TASKDIALOGCONFIG) || context->is_ended)
				return taskdialog_setresult (hwnd, 0);

			taskdialog_retirecontrols (context);

			// the pointers of the configuration only live for this call
			taskdialog_setpage (context, config, NULL);

			taskdialog_buildpage (context);

			RedrawWindow (hwnd, NULL, NULL, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN);

			taskdialog_notify (context, TDN_DIALOG_CONSTRUCTED, 0, 0);
			taskdialog_notify (context, TDN_NAVIGATED, 0, 0);

			return taskdialog_setresult (hwnd, 0);
		}

		case TDM_CLICK_BUTTON:
		{
			HWND hbutton;

			hbutton = taskdialog_findbutton (context, (INT)wparam);

			if ((hbutton && IsWindowEnabled (hbutton)) || ((INT)wparam == IDCANCEL && taskdialog_iscancelallowed (context)))
				taskdialog_click (context, (INT)wparam);

			return taskdialog_setresult (hwnd, 0);
		}

		case TDM_CLICK_RADIO_BUTTON:
		{
			for (ULONG i = 0; i < context->radio_count; i++)
			{
				if (context->radios[i].id == (INT)wparam)
				{
					taskdialog_setradio (context, (INT)wparam);
					break;
				}
			}

			return taskdialog_setresult (hwnd, 0);
		}

		case TDM_CLICK_VERIFICATION:
		{
			if (context->hverification)
			{
				context->is_checked = !!wparam;

				SendMessageW (context->hverification, BM_SETCHECK, context->is_checked ? BST_CHECKED : BST_UNCHECKED, 0);

				if (lparam)
					SetFocus (context->hverification);

				taskdialog_notify (context, TDN_VERIFICATION_CLICKED, (WPARAM)context->is_checked, 0);
			}

			return taskdialog_setresult (hwnd, 0);
		}

		case TDM_ENABLE_BUTTON:
		{
			HWND hbutton;

			hbutton = taskdialog_findbutton (context, (INT)wparam);

			if (hbutton)
				EnableWindow (hbutton, !!lparam);

			return taskdialog_setresult (hwnd, 0);
		}

		case TDM_ENABLE_RADIO_BUTTON:
		{
			for (ULONG i = 0; i < context->radio_count; i++)
			{
				if (context->radios[i].id == (INT)wparam && context->radios[i].hwnd)
					EnableWindow (context->radios[i].hwnd, !!lparam);
			}

			return taskdialog_setresult (hwnd, 0);
		}

		case TDM_SET_ELEMENT_TEXT:
		case TDM_UPDATE_ELEMENT_TEXT:
		{
			LPCWSTR text;
			PR_STRING string;

			text = (LPCWSTR)lparam;

			if (!taskdialog_isstring (text))
				return taskdialog_setresult (hwnd, 0);

			if (wparam == TDE_CONTENT && context->hcontent)
			{
				r_obj_movereference ((PVOID_PTR)&context->content, r_obj_createstring (text ? text : L""));

				if (context->is_scroll)
				{
					string = taskdialog_getedittext (context->content);

					SetWindowTextW (context->hcontent, string->buffer);

					r_obj_dereference (string);
				}
				else
				{
					SetWindowTextW (context->hcontent, context->content->buffer);
				}
			}
			else if (wparam == TDE_MAIN_INSTRUCTION && context->hinstruction)
			{
				r_obj_movereference ((PVOID_PTR)&context->instruction, r_obj_createstring (text ? text : L""));

				SetWindowTextW (context->hinstruction, context->instruction->buffer);
			}
			else
			{
				return taskdialog_setresult (hwnd, 0);
			}

			if (!context->is_scroll)
				taskdialog_layout (context, TRUE, TRUE);

			return taskdialog_setresult (hwnd, TRUE);
		}

		case TDM_SET_PROGRESS_BAR_RANGE:
		{
			if (context->hprogress && taskdialog_hastextbar (context))
			{
				LRESULT previous;

				previous = MAKELRESULT (context->progress_min, context->progress_max);

				context->progress_min = LOWORD (lparam);
				context->progress_max = HIWORD (lparam);

				InvalidateRect (context->hprogress, NULL, FALSE);

				return taskdialog_setresult (hwnd, previous);
			}

			return taskdialog_setresult (hwnd, context->hprogress ? SendMessageW (context->hprogress, PBM_SETRANGE, 0, lparam) : 0);
		}

		case TDM_SET_PROGRESS_BAR_POS:
		{
			if (context->hprogress && taskdialog_hastextbar (context))
			{
				LONG previous;

				previous = context->progress_pos;

				context->progress_pos = (LONG)wparam;

				InvalidateRect (context->hprogress, NULL, FALSE);

				return taskdialog_setresult (hwnd, previous);
			}

			return taskdialog_setresult (hwnd, context->hprogress ? SendMessageW (context->hprogress, PBM_SETPOS, wparam, 0) : 0);
		}

		case TDM_SET_PROGRESS_BAR_STATE:
		{
			return taskdialog_setresult (hwnd, context->hprogress ? SendMessageW (context->hprogress, PBM_SETSTATE, wparam, 0) : 0);
		}

		case TDM_SET_MARQUEE_PROGRESS_BAR:
		{
			if (context->hprogress)
			{
				LONG_PTR style;

				style = GetWindowLongPtrW (context->hprogress, GWL_STYLE);

				SetWindowLongPtrW (context->hprogress, GWL_STYLE, wparam ? (style | PBS_MARQUEE) : (style & ~PBS_MARQUEE));

				InvalidateRect (context->hprogress, NULL, TRUE);
			}

			return taskdialog_setresult (hwnd, TRUE);
		}

		case TDM_SET_PROGRESS_BAR_MARQUEE:
		{
			if (context->hprogress)
				SendMessageW (context->hprogress, PBM_SETMARQUEE, wparam, lparam);

			return taskdialog_setresult (hwnd, 0);
		}

		case TDM_UPDATE_ICON:
		{
			if (wparam == TDIE_ICON_MAIN && context->hicon && IS_INTRESOURCE (lparam) && (LPCWSTR)lparam != TD_SHIELD_ICON)
			{
				context->main_icon = (LPCWSTR)lparam;

				taskdialog_seticon (context);
			}

			return taskdialog_setresult (hwnd, 0);
		}

		case TDM_SET_BUTTON_ELEVATION_REQUIRED_STATE:
		{
			return taskdialog_setresult (hwnd, 0);
		}
	}

	return FALSE;
}

static HRESULT taskdialog_run (
	_In_ const TASKDIALOGCONFIG* config,
	_In_opt_ const TASKDIALOG_NOTES* notes,
	_Out_opt_ PINT button_ptr,
	_Out_opt_ PINT radio_button_ptr,
	_Out_opt_ PBOOL is_flagchecked_ptr,
	_Out_ PBOOLEAN is_fallback_ptr
)
{
	TD_CONTEXT context = {0};
	DWORD buffer[16] = {0}; // DLGTEMPLATE, then empty menu, class and title
	LPDLGTEMPLATE dlg_template;
	INT_PTR result;

	*is_fallback_ptr = FALSE;

	taskdialog_setpage (&context, config, notes);

	// without notes only the dark theme comes here (taskdialog_iscustom); before the configuration is
	// read the light one, since reading it here would load it too early
	context.is_dark = notes ? (app_global.config.table && r_theme_isdarkselected ()) : TRUE;

	dlg_template = (LPDLGTEMPLATE)buffer;

	dlg_template->style = WS_POPUP | WS_CAPTION | WS_SYSMENU | DS_MODALFRAME | ((config->dwFlags & TDF_NO_SET_FOREGROUND) ? 0 : DS_SETFOREGROUND);
	dlg_template->dwExtendedStyle = WS_EX_DLGMODALFRAME;

	result = DialogBoxIndirectParamW (r_sys_getimagebase (), dlg_template, config->hwndParent, &taskdialog_dlgproc, (LPARAM)&context);

	taskdialog_clearpage (&context);

	if (result == -1 || !context.is_created)
	{
		*is_fallback_ptr = !context.is_created;

		return HRESULT_FROM_WIN32 (GetLastError ());
	}

	if (button_ptr)
		*button_ptr = context.result_button;

	if (radio_button_ptr)
		*radio_button_ptr = context.result_radio;

	if (is_flagchecked_ptr)
		*is_flagchecked_ptr = context.is_checked;

	return S_OK;
}

static BOOLEAN taskdialog_hasnotes (
	_In_opt_ const TASKDIALOG_NOTES* notes
)
{
	if (!notes)
		return FALSE;

	return notes->is_own_window || !r_str_isempty (notes->content) || notes->tone != TASKDIALOG_TONE_ACCENT || !r_str_isempty (notes->progress_text);
}

BOOLEAN taskdialog_setprogresstext (
	_In_ HWND hwnd,
	_In_ LPCWSTR text
)
{
	PTD_CONTEXT context;

	context = GetPropW (hwnd, TD_PROP);

	if (!context || !context->hprogress || !taskdialog_hastextbar (context))
		return FALSE;

	r_obj_movereference ((PVOID_PTR)&context->progress_text, r_obj_createstring (text));

	InvalidateRect (context->hprogress, NULL, FALSE);

	return TRUE;
}

HRESULT taskdialog_show_ex (
	_In_ const LPTASKDIALOGCONFIG task_dialog,
	_In_opt_ const TASKDIALOG_NOTES* notes,
	_Out_opt_ PINT button_ptr,
	_Out_opt_ PINT radio_button_ptr,
	_Out_opt_ PBOOL is_flagchecked_ptr
)
{
	TASKDIALOGCONFIG config;
	PR_STRING content;
	BOOLEAN is_notes;
	BOOLEAN is_fallback;
	HRESULT status;

	is_notes = taskdialog_hasnotes (notes);

	if (taskdialog_iscustom (task_dialog, is_notes))
	{
		status = taskdialog_run (task_dialog, is_notes ? notes : NULL, button_ptr, radio_button_ptr, is_flagchecked_ptr, &is_fallback);

		if (!is_fallback)
			return status;
	}

	if (!is_notes || r_str_isempty (notes->content) || !taskdialog_isstring (task_dialog->pszContent))
		return TaskDialogIndirect (task_dialog, button_ptr, radio_button_ptr, is_flagchecked_ptr);

	// The native dialog shows the content note as another paragraph.
	if (r_str_isempty (task_dialog->pszContent))
	{
		content = r_obj_createstring (notes->content);
	}
	else
	{
		content = r_format_string (L"%s\n\n%s", task_dialog->pszContent, notes->content);
	}

	config = *task_dialog;
	config.pszContent = content->buffer;

	status = TaskDialogIndirect (&config, button_ptr, radio_button_ptr, is_flagchecked_ptr);

	r_obj_dereference (content);

	return status;
}

HRESULT taskdialog_show (
	_In_ const LPTASKDIALOGCONFIG task_dialog,
	_Out_opt_ PINT button_ptr,
	_Out_opt_ PBOOL is_flagchecked_ptr
)
{
	return taskdialog_show_ex (task_dialog, NULL, button_ptr, NULL, is_flagchecked_ptr);
}
