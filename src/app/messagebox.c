// messagebox.c
// bwall classic message boxes, from Henry++'s routine library
//
// Copyright (c) 2012-2025 Henry++

#include "lib/routine.h"
#include "app/messagebox.h"
#include "res/resource.h"
#include "ui/theme/theme.h"

// A dialog owned by a window of another thread shares that thread's input and stops responding
// while it is busy, e.g. waiting for lock_apply that the calling worker holds. A worker thread
// shows its dialog without an owner.
static HWND messagebox_getowner (
	_In_opt_ HWND hwnd
)
{
	if (hwnd && GetWindowThreadProcessId (hwnd, NULL) != GetCurrentThreadId ())
		return NULL;

	return hwnd;
}

// Yes and No as own buttons in the language of the program
static VOID messagebox_setyesno (
	_Inout_ TASKDIALOGCONFIG* tdc,
	_Out_writes_ (2) TASKDIALOG_BUTTON* td_buttons,
	_In_ BOOLEAN is_defaultno
)
{
	td_buttons[0].nButtonID = IDYES;
	td_buttons[0].pszButtonText = r_locale_getstring (IDS_YES);

	td_buttons[1].nButtonID = IDNO;
	td_buttons[1].pszButtonText = r_locale_getstring (IDS_NO);

	tdc->pButtons = td_buttons;
	tdc->cButtons = 2;
	tdc->nDefaultButton = is_defaultno ? IDNO : IDYES;
}

BOOLEAN messagebox_confirm (
	_In_opt_ HWND hwnd,
	_In_opt_ LPCWSTR title,
	_In_opt_ LPCWSTR content,
	_In_opt_ LPCWSTR config_key,
	_In_ BOOLEAN is_defaultno
)
{
	TASKDIALOGCONFIG tdc = {0};
	TASKDIALOG_BUTTON td_buttons[2] = {0};
	INT command_id = 0;
	BOOL is_flagchecked = FALSE;
	HRESULT status;

	if (config_key && !r_config_getboolean (config_key, TRUE, NULL))
		return TRUE;

	tdc.cbSize = sizeof (tdc);
	tdc.dwFlags = TDF_ENABLE_HYPERLINKS | TDF_ALLOW_DIALOG_CANCELLATION | TDF_SIZE_TO_CONTENT;
	tdc.hwndParent = messagebox_getowner (hwnd);
	tdc.hInstance = r_sys_getimagebase ();
	tdc.pszMainIcon = TD_WARNING_ICON;
	tdc.pszWindowTitle = r_app_getname ();
	tdc.pfCallback = &r_msg_callback;

	messagebox_setyesno (&tdc, td_buttons, is_defaultno);

	if (config_key)
	{
		tdc.pszVerificationText = r_locale_getstring (IDS_QUESTION_FLAG_CHK);
	}

	if (title)
		tdc.pszMainInstruction = title;

	if (content)
		tdc.pszContent = content;

	tdc.cxWidth = taskdialog_fitwidth (&tdc);

	status = taskdialog_show (&tdc, &command_id, &is_flagchecked);

	if (status == S_OK)
	{
		if (command_id == IDYES)
		{
			if (config_key && is_flagchecked)
				r_config_setboolean (config_key, FALSE, NULL);

			return TRUE;
		}
	}

	return FALSE;
}

// An information with the box "Do not show again": ticked, it sets config_key (default TRUE) to
// FALSE, and nothing is shown while the key is FALSE.
VOID messagebox_info (
	_In_opt_ HWND hwnd,
	_In_opt_ LPCWSTR title,
	_In_ LPCWSTR content,
	_In_ LPCWSTR config_key
)
{
	TASKDIALOGCONFIG tdc = {0};
	INT command_id = 0;
	BOOL is_flagchecked = FALSE;

	if (!r_config_getboolean (config_key, TRUE, NULL))
		return;

	tdc.cbSize = sizeof (tdc);
	tdc.dwFlags = TDF_ENABLE_HYPERLINKS | TDF_ALLOW_DIALOG_CANCELLATION | TDF_SIZE_TO_CONTENT;
	tdc.hwndParent = messagebox_getowner (hwnd);
	tdc.hInstance = r_sys_getimagebase ();
	tdc.pszMainIcon = TD_INFORMATION_ICON;
	tdc.dwCommonButtons = TDCBF_OK_BUTTON;
	tdc.pszWindowTitle = r_app_getname ();
	tdc.pszMainInstruction = title;
	tdc.pszContent = content;
	tdc.pszVerificationText = r_locale_getstring (IDS_INFO_FLAG_CHK);
	tdc.pfCallback = &r_msg_callback;
	tdc.cxWidth = taskdialog_fitwidth (&tdc);

	if (taskdialog_show (&tdc, &command_id, &is_flagchecked) == S_OK && is_flagchecked)
		r_config_setboolean (config_key, FALSE, NULL);
}

typedef struct _R_ERRORMESSAGE_CONTEXT
{
	PR_STRING path;
	LPCWSTR content;
	BOOLEAN is_ending; // the process ends after the dialog
} R_ERRORMESSAGE_CONTEXT, *PR_ERRORMESSAGE_CONTEXT;

// "Open crash dumps" and "Copy" do their job and keep the window open, so both can be used one
// after the other; only "Close" ends it
static HRESULT CALLBACK messagebox_error_callback (
	_In_ HWND hwnd,
	_In_ UINT msg,
	_In_ WPARAM wparam,
	_In_ LPARAM lparam,
	_In_opt_ LONG_PTR lpdata
)
{
	PR_ERRORMESSAGE_CONTEXT context;
	R_STRINGREF sr;

	context = (PR_ERRORMESSAGE_CONTEXT)lpdata;

	if (msg == TDN_BUTTON_CLICKED && context)
	{
		if (wparam == IDYES)
		{
			// a thread of its own would be cut off by the end of the process after "Close"
			if (context->path)
			{
				if (context->is_ending)
				{
					r_shell_opendefaultwait (context->path->buffer);
				}
				else
				{
					r_shell_opendefault (context->path->buffer);
				}
			}

			return S_FALSE;
		}
		else if (wparam == IDNO)
		{
			r_obj_initializestringref (&sr, (LPWSTR)context->content);

			r_clipboard_set (NULL, &sr);

			return S_FALSE;
		}
	}

	return r_msg_callback (hwnd, msg, wparam, lparam, lpdata);
}

// note, when set, is an own translated text under "Error"; the system text of error_code and the
// description stand under "Details"
static NTSTATUS messagebox_showerror (
	_In_opt_ HWND hwnd,
	_In_opt_ LPCWSTR title,
	_In_ LONG error_code,
	_In_opt_ LPCWSTR note,
	_In_opt_ LPCWSTR description,
	_In_ R_ERROR_TYPE type,
	_In_ BOOLEAN is_ending,
	_Out_opt_ PBOOLEAN retry
)
{
	TASKDIALOGCONFIG tdc = {0};
	TASKDIALOG_BUTTON td_buttons[4] = {0};
	R_ERRORMESSAGE_CONTEXT context = {0};
	WCHAR str_content[1024] = {0};
	PR_STRING string = NULL;
	PR_STRING path;
	PVOID hmodule = NULL;
	UINT btn_cnt = 0;
	INT command_id;
	NTSTATUS status;

	if (retry)
		*retry = FALSE;

	status = r_sys_loadlibrarytype (type, &hmodule);

	if (!NT_SUCCESS (status))
		return status;

	if (hmodule)
	{
		status = r_sys_formatmessage (error_code, hmodule, 0, &string);

		if (NT_SUCCESS (status))
			r_str_trimstring2 (&string->sr, L"\r\n", PR_TRIM_END_ONLY);
	}

	if (!r_str_isempty (note))
		r_str_printf (str_content, RTL_NUMBER_OF (str_content), L"%s:\r\n%s\r\n\r\n", r_locale_getstring (IDS_ERROR_MESSAGE), note);

	r_str_appendformat (
		str_content,
		RTL_NUMBER_OF (str_content),
		L"%s:\r\n%" TEXT (PR_LONG) " (0x%08" TEXT (PRIX32) L")",
		r_locale_getstring (IDS_ERROR_CODE),
		error_code,
		error_code
	);

	if (!r_obj_isstringempty (string) || !r_str_isempty (description))
		r_str_appendformat (str_content, RTL_NUMBER_OF (str_content), L"\r\n\r\n%s:", r_locale_getstring (IDS_ERROR_DETAILS));

	if (!r_obj_isstringempty (string))
		r_str_appendformat (str_content, RTL_NUMBER_OF (str_content), L"\r\n%s", string->buffer);

	if (!r_str_isempty (description))
		r_str_appendformat (str_content, RTL_NUMBER_OF (str_content), L"\r\n%s", description);

	// hold an own reference: the path is used after the modal dialog below, and the cached
	// object behind it can be replaced meanwhile (changed setting, another logging path)
	path = r_obj_referencesafe (r_app_getcrashdirectory (FALSE));

	tdc.cbSize = sizeof (tdc);
	tdc.dwFlags = TDF_ALLOW_DIALOG_CANCELLATION | TDF_ENABLE_HYPERLINKS | TDF_SIZE_TO_CONTENT;
	tdc.hwndParent = messagebox_getowner (hwnd);
	tdc.hInstance = r_sys_getimagebase ();
	tdc.pszMainIcon = TD_ERROR_ICON;
	tdc.pszWindowTitle = r_app_getname ();
	tdc.pszMainInstruction = !r_str_isempty (title) ? title : r_locale_getstring (IDS_ERROR_TITLE);
	tdc.pszContent = str_content;
	tdc.pfCallback = &messagebox_error_callback;

	context.path = path;
	context.content = str_content;
	context.is_ending = is_ending;

	tdc.lpCallbackData = (LONG_PTR)&context;

	if (retry)
	{
		td_buttons[btn_cnt].pszButtonText = r_locale_getstring (IDS_TRYAGAIN);
		td_buttons[btn_cnt].nButtonID = IDRETRY;

		btn_cnt += 1;
	}

	if (path && r_fs_exists (&path->sr))
	{
		td_buttons[btn_cnt].pszButtonText = r_locale_getstring (IDS_CRASHDUMPS_OPEN);
		td_buttons[btn_cnt].nButtonID = IDYES;

		btn_cnt += 1;
	}

	td_buttons[btn_cnt].pszButtonText = r_locale_getstring (IDS_COPY);
	td_buttons[btn_cnt].nButtonID = IDNO;

	btn_cnt += 1;

	td_buttons[btn_cnt].pszButtonText = r_locale_getstring (IDS_CLOSE);
	td_buttons[btn_cnt].nButtonID = IDCLOSE;

	btn_cnt += 1;

	tdc.pButtons = td_buttons;
	tdc.cButtons = btn_cnt;

	tdc.nDefaultButton = IDCLOSE;
	tdc.cxWidth = taskdialog_fitwidth (&tdc);

	if (taskdialog_show (&tdc, &command_id, NULL) == S_OK && retry)
		*retry = (command_id == IDRETRY);

	if (path)
		r_obj_dereference (path);

	if (hmodule)
		r_sys_freelibrary (hmodule);

	if (string)
		r_obj_dereference (string);

	return status;
}

BOOLEAN messagebox_retryerror (
	_In_ HWND hwnd,
	_In_ LPCWSTR title,
	_In_ NTSTATUS status,
	_In_ LPCWSTR description
)
{
	BOOLEAN retry;

	messagebox_showerror (hwnd, title, status, NULL, description, ET_NATIVE, FALSE, &retry);

	return retry;
}

NTSTATUS messagebox_error (
	_In_opt_ HWND hwnd,
	_In_opt_ LPCWSTR title,
	_In_ LONG error_code,
	_In_opt_ LPCWSTR description,
	_In_ R_ERROR_TYPE type
)
{
	return messagebox_showerror (hwnd, title, error_code, NULL, description, type, FALSE, NULL);
}

NTSTATUS messagebox_errortext (
	_In_opt_ HWND hwnd,
	_In_opt_ LPCWSTR title,
	_In_ LONG error_code,
	_In_opt_ LPCWSTR note,
	_In_opt_ LPCWSTR description,
	_In_ R_ERROR_TYPE type
)
{
	return messagebox_showerror (hwnd, title, error_code, note, description, type, FALSE, NULL);
}

VOID messagebox_reporterror (
	_In_opt_ LPCWSTR title,
	_In_opt_ LPCWSTR description,
	_In_ LONG status,
	_In_ R_ERROR_TYPE type
)
{
	messagebox_showerror (NULL, title, status, NULL, description, type, TRUE, NULL);
}

INT messagebox_show (
	_In_opt_ HWND hwnd,
	_In_ ULONG flags,
	_In_opt_ LPCWSTR title,
	_In_ LPCWSTR content
)
{
	TASKDIALOGCONFIG tdc = {0};
	TASKDIALOG_BUTTON td_buttons[2] = {0};
	INT command_id = 0;

	tdc.cbSize = sizeof (tdc);
	tdc.dwFlags = TDF_ENABLE_HYPERLINKS | TDF_ALLOW_DIALOG_CANCELLATION | TDF_SIZE_TO_CONTENT;
	tdc.hwndParent = messagebox_getowner (hwnd);
	tdc.hInstance = r_sys_getimagebase ();
	tdc.pfCallback = &r_msg_callback;
	tdc.pszWindowTitle = r_app_getname ();
	tdc.pszMainInstruction = title;
	tdc.pszContent = content;

	// TaskDialog has no question mark icon, a question shows the program icon
	if ((flags & MB_ICONMASK) == MB_USERICON || (flags & MB_ICONMASK) == MB_ICONQUESTION)
	{
		tdc.pszMainIcon = MAKEINTRESOURCE (IDI_MAIN);
	}
	else if ((flags & MB_ICONMASK) == MB_ICONWARNING)
	{
		tdc.pszMainIcon = TD_WARNING_ICON;
	}
	else if ((flags & MB_ICONMASK) == MB_ICONERROR)
	{
		tdc.pszMainIcon = TD_ERROR_ICON;
	}
	else if ((flags & MB_ICONMASK) == MB_ICONINFORMATION)
	{
		tdc.pszMainIcon = TD_INFORMATION_ICON;
	}

	if ((flags & MB_TYPEMASK) == MB_YESNO)
	{
		messagebox_setyesno (&tdc, td_buttons, (flags & MB_DEFMASK) == MB_DEFBUTTON2);
	}
	else
	{
		tdc.dwCommonButtons = TDCBF_OK_BUTTON;
	}

	tdc.cxWidth = taskdialog_fitwidth (&tdc);

	if (FAILED (taskdialog_show (&tdc, &command_id, NULL)))
		return 0;

	return command_id;
}

INT messagebox_askverbs (
	_In_ LPCWSTR title,
	_In_ LPCWSTR content,
	_In_ LPCWSTR yes_text,
	_In_ LPCWSTR no_text
)
{
	TASKDIALOGCONFIG tdc = {0};
	TASKDIALOG_BUTTON td_buttons[2] = {0};
	INT command_id = 0;

	td_buttons[0].nButtonID = IDYES;
	td_buttons[0].pszButtonText = yes_text;

	td_buttons[1].nButtonID = IDNO;
	td_buttons[1].pszButtonText = no_text;

	tdc.cbSize = sizeof (tdc);
	tdc.dwFlags = TDF_ENABLE_HYPERLINKS | TDF_ALLOW_DIALOG_CANCELLATION | TDF_SIZE_TO_CONTENT;
	tdc.hInstance = r_sys_getimagebase ();
	tdc.pfCallback = &r_msg_callback;
	tdc.pszWindowTitle = r_app_getname ();
	tdc.pszMainIcon = MAKEINTRESOURCE (IDI_MAIN);
	tdc.pszMainInstruction = title;
	tdc.pszContent = content;
	tdc.pButtons = td_buttons;
	tdc.cButtons = RTL_NUMBER_OF (td_buttons);
	tdc.nDefaultButton = IDYES;

	tdc.cxWidth = taskdialog_fitwidth (&tdc);

	if (FAILED (taskdialog_show (&tdc, &command_id, NULL)))
		return 0;

	return command_id;
}

static HRESULT CALLBACK messagebox_decisioncallback (
	_In_ HWND hwnd,
	_In_ UINT msg,
	_In_ WPARAM wparam,
	_In_ LPARAM lparam,
	_In_opt_ LONG_PTR lpdata
)
{
	if (msg == TDN_CREATED)
	{
		SetWindowLongPtrW (hwnd, GWL_STYLE, GetWindowLongPtrW (hwnd, GWL_STYLE) & ~(LONG_PTR)WS_SYSMENU);
		SetWindowPos (hwnd, NULL, 0, 0, 0, 0, SWP_FRAMECHANGED | SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
	}

	return r_msg_callback (hwnd, msg, wparam, lparam, lpdata);
}

INT messagebox_askdecision (
	_In_ LPCWSTR title,
	_In_ LPCWSTR content,
	_In_ LPCWSTR first_text,
	_In_ LPCWSTR second_text
)
{
	TASKDIALOGCONFIG tdc = {0};
	TASKDIALOG_BUTTON td_buttons[2] = {0};
	TASKDIALOG_NOTES notes = {0};
	INT command_id = 0;

	td_buttons[0].nButtonID = IDYES;
	td_buttons[0].pszButtonText = first_text;

	td_buttons[1].nButtonID = IDNO;
	td_buttons[1].pszButtonText = second_text;

	tdc.cbSize = sizeof (tdc);
	tdc.dwFlags = TDF_SIZE_TO_CONTENT;
	tdc.hInstance = r_sys_getimagebase ();
	tdc.pszWindowTitle = r_app_getname ();
	tdc.pszMainIcon = MAKEINTRESOURCE (IDI_MAIN);
	tdc.pszMainInstruction = title;
	tdc.pszContent = content;
	tdc.pButtons = td_buttons;
	tdc.cButtons = RTL_NUMBER_OF (td_buttons);
	tdc.nDefaultButton = IDYES;
	tdc.pfCallback = &messagebox_decisioncallback;

	notes.is_own_window = TRUE;

	tdc.cxWidth = taskdialog_fitwidth_ex (&tdc, &notes);

	if (FAILED (taskdialog_show_ex (&tdc, &notes, &command_id, NULL, NULL)))
		return 0;

	return command_id;
}

PR_STRING messagebox_getdeletequestion (
	_In_ ULONG_PTR count
)
{
	WCHAR count_string[64];
	LPCWSTR format;

	if (count == 1)
		return r_obj_createstring (r_locale_getstring (IDS_QUESTION_DELETE));

	format = r_locale_getstring (IDS_QUESTION_DELETE_MANY);

	// a damaged translation must not make the format read arguments that were never passed
	if (!r_str_isstringformat (format, 1))
		format = L"Delete these %s entries?";

	r_str_fromulong (count_string, RTL_NUMBER_OF (count_string), (ULONG)count);

	return r_format_string (format, count_string);
}
