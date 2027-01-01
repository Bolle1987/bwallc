// Copyright (c) 2027 Bolle - https://github.com/Bolle1987

#include "lib/routine.h"
#include "ui/updates.h"
#include "app.h"
#include "res/resource.h"
#include "app/messagebox.h"
#include "app/messages.h"
#include "core/config_keys.h"
#include "core/model.h"
#include "core/updatecheck.h"
#include "ui/theme/theme.h"

#define UPDATES_FINGERPRINT_URL L"https://boll.digital/signatures/"
#define UPDATES_STARTUP_DELAY_MSEC (10 * 1000)
#define UPDATES_POLL_MSEC (15 * 60 * 1000)
#define UPDATES_PERIOD_SEC (24 * 60 * 60)

typedef struct _UPDATES_CONTEXT
{
	HWND hwnd;
	UPDATECHECK_REQUEST request;
	UPDATECHECK_RESULT result;
} UPDATES_CONTEXT, *PUPDATES_CONTEXT;

// all of it only on the thread of the main window
static BOOLEAN s_updates_is_checking = FALSE;
static BOOLEAN s_updates_is_questionpending = FALSE;
static BOOLEAN s_updates_is_automatic = FALSE;
static BOOLEAN s_updates_is_suspended = FALSE;
static BOOLEAN s_updates_is_pending = FALSE;
static UPDATECHECK_RESULT s_updates_pending = {0};
static HWND s_updates_hsearch = NULL;
static BOOLEAN s_updates_is_found = FALSE;
static UPDATECHECK_RESULT s_updates_result = {0};
static BOOLEAN s_updates_has_popup = FALSE;
static UPDATECHECK_RESULT s_updates_popup = {0};

static NTSTATUS NTAPI updates_thread (
	_In_ PVOID arglist
)
{
	PUPDATES_CONTEXT context = arglist;

	updatecheck_query (&context->request, &context->result);

	if (!PostMessageW (context->hwnd, WM_UPDATECHECK_DONE, 0, (LPARAM)context))
		r_mem_free (context);

	return STATUS_SUCCESS;
}

static NTSTATUS updates_start (
	_In_ HWND hwnd,
	_In_ BOOLEAN automatic
)
{
	PUPDATES_CONTEXT context;
	NTSTATUS status;

	if (s_updates_is_checking)
		return STATUS_SUCCESS;

	s_updates_is_automatic = automatic;

	context = r_mem_allocate (sizeof (UPDATES_CONTEXT));

	context->hwnd = hwnd;
	context->request.other_issuer = FALSE;

	status = r_sys_createthread (NULL, NtCurrentProcess (), &updates_thread, context, NULL, L"UpdateCheckThread");

	if (!NT_SUCCESS (status))
		r_mem_free (context);
	else
		s_updates_is_checking = TRUE;

	return status;
}

static HRESULT CALLBACK updates_keycallback (
	_In_ HWND hwnd,
	_In_ UINT msg,
	_In_ WPARAM wparam,
	_In_ LPARAM lparam,
	_In_opt_ LONG_PTR lpdata
)
{
	if (msg == TDN_HYPERLINK_CLICKED)
	{
		if (lparam && wcscmp ((LPCWSTR)lparam, UPDATES_FINGERPRINT_URL) == 0)
			r_shell_opendefault (UPDATES_FINGERPRINT_URL);

		return S_OK;
	}

	return r_msg_callback (hwnd, msg, wparam, lparam, lpdata);
}

static INT updates_showmessage (
	_In_ HWND hwnd,
	_In_ LPCWSTR icon,
	_In_ LPWSTR title_id,
	_In_ LPCWSTR content,
	_In_opt_ LPCWSTR action,
	_In_ LPCWSTR close
)
{
	TASKDIALOGCONFIG tdc = {0};
	TASKDIALOG_BUTTON td_buttons[2] = {0};
	INT command_id = 0;

	if (action)
	{
		td_buttons[tdc.cButtons].nButtonID = IDYES;
		td_buttons[tdc.cButtons].pszButtonText = action;
		tdc.cButtons += 1;
	}

	td_buttons[tdc.cButtons].nButtonID = IDCANCEL;
	td_buttons[tdc.cButtons].pszButtonText = close;
	tdc.cButtons += 1;

	tdc.cbSize = sizeof (tdc);
	tdc.dwFlags = TDF_ALLOW_DIALOG_CANCELLATION | TDF_SIZE_TO_CONTENT;
	tdc.hwndParent = hwnd;
	tdc.hInstance = r_sys_getimagebase ();
	tdc.pszMainIcon = icon;
	tdc.pszWindowTitle = r_app_getname ();
	tdc.pszMainInstruction = r_locale_getstring (title_id);
	tdc.pszContent = content;
	tdc.pButtons = td_buttons;
	tdc.nDefaultButton = td_buttons[0].nButtonID;
	tdc.pfCallback = &r_msg_callback;

	if (wcscmp (title_id, IDS_UPDATE_KEY_TITLE) == 0)
	{
		tdc.dwFlags |= TDF_ENABLE_HYPERLINKS;
		tdc.pfCallback = &updates_keycallback;
	}

	tdc.cxWidth = taskdialog_fitwidth (&tdc);

	taskdialog_show (&tdc, &command_id, NULL);

	return command_id;
}

static VOID updates_showkey (
	_In_ HWND hwnd,
	_In_ const UPDATECHECK_RESULT *result
)
{
	PR_STRING content;

	content = r_format_string (L"%s\n\n%s\n\x200e%s\n\n<a href=\"" UPDATES_FINGERPRINT_URL L"\">%s</a>",
		r_locale_getstring (IDS_UPDATE_KEY_TEXT), r_locale_getstring (IDS_UPDATE_KEY_FOUND), result->found, r_locale_getstring (IDS_UPDATE_KEY_LINK));

	updates_showmessage (hwnd, TD_WARNING_ICON, IDS_UPDATE_KEY_TITLE, content->buffer, NULL, r_locale_getstring (IDS_CLOSE));

	r_obj_dereference (content);
}

static VOID updates_showoffer (
	_In_ HWND hwnd,
	_In_ PUPDATECHECK_RESULT result
)
{
	WCHAR current[UPDATECHECK_VERSION_LENGTH];
	PR_STRING content;

	updatecheck_shortversion (APP_VERSION, current);

	content = r_format_string (r_locale_getformat (IDS_UPDATE_TEXT, L"%s %s"), result->version, current);

	if (updates_showmessage (hwnd, MAKEINTRESOURCE (IDI_MAIN), IDS_UPDATE_AVAILABLE, content->buffer, r_locale_getstring (IDS_UPDATE_OPEN), r_locale_getstring (IDS_UPDATE_LATER)) == IDYES)
		r_shell_opendefault (APP_WEBSITE_URL L"/releases");

	r_obj_dereference (content);
}

VOID updates_closepopup (
	_In_ HWND hwnd
)
{
	NOTIFYICONDATAW nid = {0};

	if (!s_updates_has_popup)
		return;

	s_updates_has_popup = FALSE;

	nid.cbSize = sizeof (nid);
	nid.hWnd = hwnd;
	nid.uID = WM_UPDATECHECK_POPUP;
	nid.uFlags = NIF_INFO;

	Shell_NotifyIconW (NIM_MODIFY, &nid);
	Shell_NotifyIconW (NIM_DELETE, &nid);
}

static BOOLEAN updates_showpopup (
	_In_ HWND hwnd,
	_In_ const UPDATECHECK_RESULT *result,
	_In_ BOOLEAN restore
)
{
	WCHAR current[UPDATECHECK_VERSION_LENGTH];
	NOTIFYICONDATAW nid = {0};
	PR_STRING content;
	LPCWSTR title = r_locale_getstring (result->state == UPDATECHECK_OTHERKEY ? IDS_UPDATE_KEY_TITLE : IDS_UPDATE_AVAILABLE);

	updates_closepopup (hwnd);

	nid.cbSize = sizeof (nid);
	nid.hWnd = hwnd;
	nid.uID = WM_UPDATECHECK_POPUP;
	nid.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP | NIF_SHOWTIP;
	nid.uCallbackMessage = WM_UPDATECHECK_POPUP;
	nid.hIcon = LoadIconW (r_sys_getimagebase (), MAKEINTRESOURCE (IDI_UPDATE));

	r_str_printf (nid.szTip, RTL_NUMBER_OF (nid.szTip), L"%s: %s", r_app_getname (), title);

	if (!Shell_NotifyIconW (NIM_ADD, &nid))
		return FALSE;

	nid.uVersion = NOTIFYICON_VERSION_4;

	if (!Shell_NotifyIconW (NIM_SETVERSION, &nid))
	{
		Shell_NotifyIconW (NIM_DELETE, &nid);
		return FALSE;
	}

	if (restore)
	{
		s_updates_has_popup = TRUE;
		return TRUE;
	}

	nid.uFlags = NIF_INFO | NIF_SHOWTIP;
	nid.dwInfoFlags = NIIF_USER | NIIF_LARGE_ICON;
	nid.hBalloonIcon = nid.hIcon;

	if (!r_config_getboolean (CFG_NOTIFICATIONS_SOUND, TRUE, NULL))
		nid.dwInfoFlags |= NIIF_NOSOUND;

	if (result->state == UPDATECHECK_OTHERKEY)
	{
		content = r_obj_createstring (r_locale_getstring (IDS_UPDATE_KEY_NOTICE));
	}
	else
	{
		updatecheck_shortversion (APP_VERSION, current);

		content = r_format_string (r_locale_getformat (IDS_UPDATE_TEXT, L"%s %s"), result->version, current);
		r_obj_movereference ((PVOID_PTR)&content, r_format_string (L"%s %s", content->buffer, r_locale_getstring (IDS_UPDATE_CLICK)));
	}

	r_str_copy (nid.szInfoTitle, RTL_NUMBER_OF (nid.szInfoTitle), title);
	r_str_copy (nid.szInfo, RTL_NUMBER_OF (nid.szInfo), content->buffer);

	r_obj_dereference (content);

	if (!Shell_NotifyIconW (NIM_MODIFY, &nid))
	{
		Shell_NotifyIconW (NIM_DELETE, &nid);
		return FALSE;
	}

	s_updates_popup = *result;
	s_updates_has_popup = TRUE;

	return TRUE;
}

static HRESULT CALLBACK updates_search_callback (
	_In_ HWND hwnd,
	_In_ UINT msg,
	_In_ WPARAM wparam,
	_In_ LPARAM lparam,
	_In_opt_ LONG_PTR lpdata
)
{
	NTSTATUS status;

	if (msg == TDN_CREATED)
	{
		s_updates_hsearch = hwnd;

		PostMessageW (hwnd, TDM_SET_PROGRESS_BAR_MARQUEE, TRUE, 0);

		status = updates_start ((HWND)lpdata, FALSE);

		if (!NT_SUCCESS (status))
		{
			s_updates_result.state = UPDATECHECK_NOCONNECTION;
			s_updates_result.code = (ULONG)status;
			s_updates_is_found = TRUE;

			PostMessageW (hwnd, TDM_CLICK_BUTTON, IDCANCEL, 0);
		}
	}
	else if (msg == TDN_DESTROYED)
	{
		s_updates_hsearch = NULL;
	}

	return r_msg_callback (hwnd, msg, wparam, lparam, lpdata);
}

static BOOLEAN updates_search (
	_In_ HWND hwnd,
	_Out_ PUPDATECHECK_RESULT result
)
{
	TASKDIALOGCONFIG tdc = {0};
	TASKDIALOG_BUTTON td_button = {0};

	td_button.nButtonID = IDCANCEL;
	td_button.pszButtonText = r_locale_getstring (IDS_CANCEL);

	tdc.cbSize = sizeof (tdc);
	tdc.dwFlags = TDF_ALLOW_DIALOG_CANCELLATION | TDF_SIZE_TO_CONTENT | TDF_SHOW_MARQUEE_PROGRESS_BAR;
	tdc.hwndParent = hwnd;
	tdc.hInstance = r_sys_getimagebase ();
	tdc.pszMainIcon = MAKEINTRESOURCE (IDI_MAIN);
	tdc.pszWindowTitle = r_app_getname ();
	tdc.pszMainInstruction = r_locale_getstring (IDS_UPDATE_INIT);
	tdc.pButtons = &td_button;
	tdc.cButtons = 1;
	tdc.pfCallback = &updates_search_callback;
	tdc.lpCallbackData = (LONG_PTR)hwnd;
	tdc.cxWidth = taskdialog_fitwidth (&tdc);

	s_updates_is_pending = FALSE;
	s_updates_is_found = FALSE;

	taskdialog_show (&tdc, NULL, NULL);

	*result = s_updates_result;

	return s_updates_is_found;
}

VOID updates_check (
	_In_ HWND hwnd
)
{
	WCHAR current[UPDATECHECK_VERSION_LENGTH];
	UPDATECHECK_RESULT result;
	PR_STRING content;
	INT command_id;

	if (s_updates_hsearch)
		return;

	while (updates_search (hwnd, &result))
	{
		if (result.state == UPDATECHECK_AVAILABLE)
		{
			updates_showoffer (hwnd, &result);
			break;
		}

		if (result.state == UPDATECHECK_LATEST)
		{
			updatecheck_shortversion (APP_VERSION, current);

			content = r_format_string (r_locale_getformat (IDS_UPDATE_LATEST, L"%s"), current);

			updates_showmessage (hwnd, TD_INFORMATION_ICON, IDS_UPDATE_NO, content->buffer, NULL, r_locale_getstring (IDS_CLOSE));

			r_obj_dereference (content);
			break;
		}

		if (result.state == UPDATECHECK_OTHERKEY)
		{
			updates_showkey (hwnd, &result);
			break;
		}

		if (result.state == UPDATECHECK_BADSIGNATURE)
			content = r_obj_createstring (r_locale_getstring (IDS_AUTORULE_SIGNATURE_INVALID));
		else
			content = r_format_string (r_locale_getformat (result.state == UPDATECHECK_NOCONNECTION ? IDS_UPDATE_NOCONNECTION : IDS_UPDATE_BADRESPONSE, L"%u"), result.code);

		command_id = updates_showmessage (hwnd, TD_WARNING_ICON, IDS_UPDATE_ERROR,
			content->buffer, r_locale_getstring (IDS_TRYAGAIN), r_locale_getstring (IDS_CLOSE));

		r_obj_dereference (content);

		if (command_id != IDYES)
			break;
	}
}

VOID updates_startschedule (
	_In_ HWND hwnd
)
{
	PR_STRING value;

	// read before anything asks for this key with a default, which would then count as its value
	value = r_config_getstring (CFG_CHECK_UPDATES, NULL, NULL);

	if (value)
	{
		r_obj_dereference (value);
	}
	else
	{
		s_updates_is_questionpending = TRUE;
	}

	SetTimer (hwnd, TIMERID_UPDATECHECK, UPDATES_STARTUP_DELAY_MSEC, NULL);
}

VOID updates_setautomatic (
	_In_ HWND hwnd,
	_In_ BOOLEAN is_enabled
)
{
	s_updates_is_questionpending = FALSE;

	if (!is_enabled)
	{
		s_updates_is_pending = FALSE;
		s_updates_is_automatic = FALSE;
		updates_closepopup (hwnd);
	}

	r_config_setboolean (CFG_CHECK_UPDATES, is_enabled, NULL);
}

BOOLEAN updates_ontimer (
	_In_ HWND hwnd,
	_In_ ULONG_PTR timer_id
)
{
	LONG64 now;

	if (timer_id != TIMERID_UPDATECHECK)
		return FALSE;

	SetTimer (hwnd, TIMERID_UPDATECHECK, UPDATES_POLL_MSEC, NULL);

	if (s_updates_is_checking || s_updates_is_pending || s_updates_is_suspended || !r_config_getboolean (CFG_CHECK_UPDATES, FALSE, NULL))
		return TRUE;

	now = r_unixtime_now ();

	if (!r_unixtime_isperiodelapsed (r_config_getlong64 (CFG_CHECK_UPDATES_LAST, 0, NULL), now, UPDATES_PERIOD_SEC))
		return TRUE;

	if (!NT_SUCCESS (r_config_setlong64quiet (CFG_CHECK_UPDATES_LAST, now, NULL)))
	{
		s_updates_is_suspended = TRUE;
		return TRUE;
	}

	updates_start (hwnd, TRUE);

	return TRUE;
}

VOID updates_showpending (
	_In_ HWND hwnd
)
{
	if (!s_updates_is_pending || !IsWindowEnabled (hwnd))
		return;

	s_updates_is_pending = FALSE;

	if (!r_config_getboolean (CFG_CHECK_UPDATES, FALSE, NULL))
		return;

	if (s_updates_pending.state == UPDATECHECK_OTHERKEY)
		updates_showkey (hwnd, &s_updates_pending);
	else
		updates_showoffer (hwnd, &s_updates_pending);
}

static VOID updates_queueoffer (
	_In_ HWND hwnd,
	_In_ const UPDATECHECK_RESULT *result
)
{
	s_updates_pending = *result;
	s_updates_is_pending = TRUE;

	updates_showpending (hwnd);
}

VOID updates_restorepopup (
	_In_ HWND hwnd
)
{
	if (s_updates_has_popup && !updates_showpopup (hwnd, &s_updates_popup, TRUE))
		updates_queueoffer (hwnd, &s_updates_popup);
}

VOID updates_onfinished (
	_In_ HWND hwnd,
	_In_ LPARAM lparam
)
{
	PUPDATES_CONTEXT context = (PUPDATES_CONTEXT)lparam;
	UPDATECHECK_RESULT result = context->result;

	if (result.state == UPDATECHECK_BADSIGNATURE && context->request.other_issuer &&
		(s_updates_hsearch || (s_updates_is_automatic && r_config_getboolean (CFG_CHECK_UPDATES, FALSE, NULL))) &&
		NT_SUCCESS (r_sys_createthread (NULL, NtCurrentProcess (), &updates_thread, context, NULL, L"UpdateCheckThread")))
		return;

	r_mem_free (context);

	s_updates_is_checking = FALSE;

	if (s_updates_hsearch)
	{
		s_updates_result = result;
		s_updates_is_found = TRUE;

		PostMessageW (s_updates_hsearch, TDM_CLICK_BUTTON, IDCANCEL, 0);
		return;
	}

	if (!s_updates_is_automatic || !r_config_getboolean (CFG_CHECK_UPDATES, FALSE, NULL))
		return;

	if (result.state != UPDATECHECK_AVAILABLE && !(result.state == UPDATECHECK_OTHERKEY && result.version[0]))
		return;

	if (!r_config_getboolean (CFG_TRAY_ICON_ENABLED, TRUE, NULL) || !updates_showpopup (hwnd, &result, FALSE))
	{
		updates_closepopup (hwnd);
		updates_queueoffer (hwnd, &result);
	}
}

VOID updates_onpopupclick (
	_In_ HWND hwnd
)
{
	if (!s_updates_has_popup)
		return;

	updates_closepopup (hwnd);

	if (s_updates_popup.state == UPDATECHECK_OTHERKEY)
		updates_queueoffer (hwnd, &s_updates_popup);
	else
		r_shell_opendefault (APP_WEBSITE_URL L"/releases");
}

VOID updates_queuequestion (
	_In_ HWND hwnd
)
{
	if (s_updates_is_questionpending)
		PostMessageW (hwnd, WM_UPDATECHECK_ASK, 0, 0);
}

VOID updates_ask (
	_In_ HWND hwnd
)
{
	INT command_id;

	if (!s_updates_is_questionpending || !IsWindowVisible (hwnd) || !IsWindowEnabled (hwnd))
		return;

	s_updates_is_questionpending = FALSE;

	command_id = messagebox_show (hwnd, MB_YESNO | MB_USERICON, r_locale_getstring (IDS_QUESTION_AUTOUPDATE), r_locale_getstring (IDS_QUESTION_AUTOUPDATE_TEXT));

	if (command_id == IDYES || command_id == IDNO)
		updates_setautomatic (hwnd, command_id == IDYES);
}
