// Copyright (c) 2027 Bolle - https://github.com/Bolle1987
// simplewall: Copyright (c) 2016-2026 Henry++

#include "lib/routine.h"
#include "ui/options/options_logging.h"
#include "res/resource.h"
#include "app/crash.h"
#include "core/config_keys.h"
#include "core/logfile.h"
#include "core/model.h"
#include "ui/editor/editor.h"
#include "ui/options/options.h"
#include "ui/toolbar.h"

VOID options_logging_updatecrashdumpsbuttons (
	_In_ HWND hwnd
)
{
	LONG retention_days = 0;
	INT item_id;

	item_id = r_combobox_getcurrentitem (hwnd, IDC_CRASHDUMPSRETENTION);

	if (item_id != CB_ERR)
		retention_days = (LONG)r_combobox_getitemlparam (hwnd, IDC_CRASHDUMPSRETENTION, item_id);

	editor_enablebuttonicon (hwnd, IDC_OPENCRASHFOLDER, IDP_FOLDER_GO, IDP_FOLDER_GO_GREY, crash_dumpsexist ());
	editor_enablebuttonicon (hwnd, IDC_PURGECRASHDUMPSNOW, IDP_HOURGLASS_DELETE, IDP_HOURGLASS_DELETE_GREY, crash_haspurgeabledumps (retention_days));
}

VOID options_logging_init (
	_In_ HWND hwnd
)
{
	PR_STRING path;
	HWND htip;

	// set once, a reset of the page runs this again
	if (!SendDlgItemMessageW (hwnd, IDC_LOGVIEWER_BTN, BM_GETIMAGE, IMAGE_ICON, 0))
	{
		editor_setbuttonicon (hwnd, IDC_LOGVIEWER_BTN, IDP_FILE_EXE, IDP_FILE_EXE_GREY);
		editor_setbuttonicon (hwnd, IDC_LOGPATH_BTN, IDP_FILE_XLS, IDP_FILE_XLS_GREY);
		editor_setbuttonicon (hwnd, IDC_ERRORLOGPATH_BTN, IDP_FILE_LOG, IDP_FILE_LOG_GREY);
		editor_setbuttonicon (hwnd, IDC_CRASHPATH_BTN, IDP_DEBUGGING, IDP_DEBUGGING_GREY);
		editor_setbuttonicon (hwnd, IDC_OPENCRASHFOLDER, IDP_FOLDER_GO, IDP_FOLDER_GO_GREY);
		editor_setbuttonicon (hwnd, IDC_PURGECRASHDUMPSNOW, IDP_HOURGLASS_DELETE, IDP_HOURGLASS_DELETE_GREY);

		htip = r_ctrl_createtip (hwnd);

		if (htip)
		{
			r_ctrl_settiptext (htip, hwnd, IDC_LOGVIEWER_BTN, LPSTR_TEXTCALLBACK);
			r_ctrl_settiptext (htip, hwnd, IDC_LOGPATH_BTN, LPSTR_TEXTCALLBACK);
			r_ctrl_settiptext (htip, hwnd, IDC_ERRORLOGPATH_BTN, LPSTR_TEXTCALLBACK);
			r_ctrl_settiptext (htip, hwnd, IDC_CRASHPATH_BTN, LPSTR_TEXTCALLBACK);
			r_ctrl_settiptext (htip, hwnd, IDC_OPENCRASHFOLDER, LPSTR_TEXTCALLBACK);
			r_ctrl_settiptext (htip, hwnd, IDC_PURGECRASHDUMPSNOW, LPSTR_TEXTCALLBACK);
		}
	}

	r_ctrl_checkbutton (hwnd, IDC_ENABLELOG_CHK, r_config_getboolean (CFG_LOG_ENABLED, FALSE, NULL));

	path = logfile_getpath ();

	if (path)
	{
		r_ctrl_setstring (hwnd, IDC_LOGPATH, path->buffer);

		r_obj_dereference (path);
	}

	path = r_config_getstringexpand (CFG_LOG_VIEWER, LOG_VIEWER_DEFAULT, NULL);

	if (path)
	{
		r_ctrl_setstring (hwnd, IDC_LOGVIEWER, path->buffer);

		r_obj_dereference (path);
	}

	r_ctrl_setacceleration (hwnd, IDC_LOGSIZELIMIT, 1);

	r_updown_setrange (hwnd, IDC_LOGSIZELIMIT, 1, 512); // MB
	r_updown_setvalue (hwnd, IDC_LOGSIZELIMIT, r_config_getulong (CFG_LOG_SIZE_LIMIT_KB, LOG_SIZE_LIMIT_DEFAULT, NULL) / 1024);

	r_ctrl_checkbutton (hwnd, IDC_ENABLEUILOG_CHK, r_config_getboolean (CFG_LOG_UI_ENABLED, FALSE, NULL));

	r_ctrl_sendcommand (hwnd, IDC_ENABLELOG_CHK, WM_APP);

	r_ctrl_checkbutton (hwnd, IDC_EXCLUDESTEALTH_CHK, r_config_getboolean (CFG_EXCLUDE_STEALTH, TRUE, NULL));
	r_ctrl_checkbutton (hwnd, IDC_EXCLUDECLASSIFYALLOW_CHK, r_config_getboolean (CFG_EXCLUDE_CLASSIFY_ALLOW, TRUE, NULL));
	r_ctrl_checkbutton (hwnd, IDC_EXCLUDEINBOUND_CHK, r_config_getboolean (CFG_EXCLUDE_INBOUND, FALSE, NULL));

	{
		R_LOG_LEVEL log_level;
		INT item_id;
		PR_STRING errorlog_path;

		errorlog_path = r_app_getlogpath ();

		if (errorlog_path)
		{
			r_ctrl_setstring (hwnd, IDC_ERRORLOGPATH, errorlog_path->buffer);

			r_obj_dereference (errorlog_path);
		}

		r_wnd_sendmessage (hwnd, IDC_LOGLEVEL, CB_RESETCONTENT, 0, 0); // "Reset all" runs this again

		r_combobox_insertitem (hwnd, IDC_LOGLEVEL, 0, r_locale_getstring (IDS_LOGLEVEL_DISABLED), (LPARAM)LOG_LEVEL_DISABLED);
		r_combobox_insertitem (hwnd, IDC_LOGLEVEL, 1, r_locale_getstring (IDS_LOGLEVEL_DEBUG), (LPARAM)LOG_LEVEL_DEBUG);
		r_combobox_insertitem (hwnd, IDC_LOGLEVEL, 2, r_locale_getstring (IDS_LOGLEVEL_INFO), (LPARAM)LOG_LEVEL_INFO);
		r_combobox_insertitem (hwnd, IDC_LOGLEVEL, 3, r_locale_getstring (IDS_LOGLEVEL_WARNING), (LPARAM)LOG_LEVEL_WARNING);
		r_combobox_insertitem (hwnd, IDC_LOGLEVEL, 4, r_locale_getstring (IDS_LOGLEVEL_ERROR), (LPARAM)LOG_LEVEL_ERROR);
		r_combobox_insertitem (hwnd, IDC_LOGLEVEL, 5, r_locale_getstring (IDS_LOGLEVEL_CRITICAL), (LPARAM)LOG_LEVEL_CRITICAL);

		log_level = r_config_getlong (CFG_ERROR_LEVEL, LOG_LEVEL_DISABLED, NULL);

		r_combobox_setcurrentitembylparam (hwnd, IDC_LOGLEVEL, (LPARAM)log_level);

		item_id = r_combobox_getcurrentitem (hwnd, IDC_LOGLEVEL);

		if (item_id == CB_ERR)
			r_combobox_setcurrentitem (hwnd, IDC_LOGLEVEL, 0); // default: disabled

		r_ctrl_sendcommand (hwnd, IDC_LOGLEVEL, WM_APP);

		r_ctrl_setacceleration (hwnd, IDC_ERRORLOGSIZELIMIT, 1);

		r_updown_setrange (hwnd, IDC_ERRORLOGSIZELIMIT, 1, 512); // MB
		r_updown_setvalue (hwnd, IDC_ERRORLOGSIZELIMIT, r_config_getulong (CFG_ERROR_LOG_SIZE_LIMIT_KB, ERRORLOG_SIZE_LIMIT_DEFAULT, NULL) / 1024);
	}

	{
		PR_STRING crash_dir;
		LONG retention_days;
		INT item_id;

		r_wnd_sendmessage (hwnd, IDC_CRASHDUMPSRETENTION, CB_RESETCONTENT, 0, 0);

		r_combobox_insertitem (hwnd, IDC_CRASHDUMPSRETENTION, 0, r_locale_getstring (IDS_CRASHRETENTION_7DAYS), (LPARAM)7);
		r_combobox_insertitem (hwnd, IDC_CRASHDUMPSRETENTION, 1, r_locale_getstring (IDS_CRASHRETENTION_14DAYS), (LPARAM)14);
		r_combobox_insertitem (hwnd, IDC_CRASHDUMPSRETENTION, 2, r_locale_getstring (IDS_CRASHRETENTION_30DAYS), (LPARAM)30);
		r_combobox_insertitem (hwnd, IDC_CRASHDUMPSRETENTION, 3, r_locale_getstring (IDS_CRASHRETENTION_NEVER), (LPARAM)0);

		retention_days = r_config_getlong (CFG_CRASH_DUMPS_RETENTION_DAYS, CRASHDUMPS_RETENTION_DEFAULT, NULL);

		r_combobox_setcurrentitembylparam (hwnd, IDC_CRASHDUMPSRETENTION, (LPARAM)retention_days);

		item_id = r_combobox_getcurrentitem (hwnd, IDC_CRASHDUMPSRETENTION);

		if (item_id == CB_ERR)
			r_combobox_setcurrentitem (hwnd, IDC_CRASHDUMPSRETENTION, 2); // default: 30 days

		crash_dir = r_app_getcrashdirectory (FALSE);

		if (crash_dir)
			r_ctrl_setstring (hwnd, IDC_CRASHPATH, crash_dir->buffer);

		options_logging_updatecrashdumpsbuttons (hwnd);
	}
}

static LONG options_logging_gettextwidth (
	_In_ HWND hctrl,
	_In_ LPCWSTR text
)
{
	HGDIOBJ hold_font;
	SIZE size = {0};
	HDC hdc;

	hdc = GetDC (hctrl);

	if (!hdc)
		return 0;

	hold_font = SelectObject (hdc, (HFONT)SendMessageW (hctrl, WM_GETFONT, 0, 0));

	GetTextExtentPoint32W (hdc, text, lstrlenW (text), &size);

	SelectObject (hdc, hold_font);
	ReleaseDC (hctrl, hdc);

	return size.cx;
}

VOID options_logging_placechoices (
	_In_ HWND hwnd
)
{
	static CONST INT ids[][2] = {{IDC_LOGLEVEL_HINT, IDC_LOGLEVEL}, {IDC_CRASHRETENTION_HINT, IDC_CRASHDUMPSRETENTION}};
	WCHAR text[256];
	RECT template_rect = {76, 0, 76 + 52, 0};
	RECT rect;
	HWND hlabel;
	HWND hcombo;
	LONG dpi_value;
	LONG gap;
	LONG labels_end = 0;
	LONG entries = 0;
	LONG right_limit = LONG_MAX;
	LONG left;
	LONG width;
	INT count;

	if (!GetDlgItem (hwnd, IDC_LOGLEVEL) || !GetDlgItem (hwnd, IDC_CRASHDUMPSRETENTION) || !MapDialogRect (hwnd, &template_rect))
		return;

	dpi_value = r_dc_getwindowdpi (hwnd);
	gap = r_dc_getdpi (4, dpi_value);

	for (ULONG_PTR i = 0; i < RTL_NUMBER_OF (ids); i++)
	{
		hlabel = GetDlgItem (hwnd, ids[i][0]);
		hcombo = GetDlgItem (hwnd, ids[i][1]);

		if (hlabel && GetWindowRect (hlabel, &rect) && GetWindowTextW (hlabel, text, RTL_NUMBER_OF (text)))
		{
			MapWindowPoints (HWND_DESKTOP, hwnd, (PPOINT)&rect, 2);

			labels_end = max (labels_end, rect.left + options_logging_gettextwidth (hlabel, text) + gap);
		}

		count = (INT)SendMessageW (hcombo, CB_GETCOUNT, 0, 0);

		for (INT j = 0; j < count; j++)
		{
			if ((INT)SendMessageW (hcombo, CB_GETLBTEXTLEN, (WPARAM)j, 0) >= RTL_NUMBER_OF (text))
				continue;

			if (SendMessageW (hcombo, CB_GETLBTEXT, (WPARAM)j, (LPARAM)text) != CB_ERR)
				entries = max (entries, options_logging_gettextwidth (hcombo, text));
		}
	}

	// the padding of the entries on both sides, the frame and the arrow
	entries += r_dc_getdpi (12, dpi_value) + 2 * r_dc_getsystemmetrics (SM_CXEDGE, dpi_value) + r_dc_getsystemmetrics (SM_CXVSCROLL, dpi_value);

	if (GetWindowRect (GetDlgItem (hwnd, IDC_OPENCRASHFOLDER), &rect))
	{
		MapWindowPoints (HWND_DESKTOP, hwnd, (PPOINT)&rect, 2);

		right_limit = rect.left - gap;
	}

	left = max (template_rect.left, labels_end);
	width = min (max (r_calc_rectwidth (&template_rect), entries), right_limit - left);

	for (ULONG_PTR i = 0; i < RTL_NUMBER_OF (ids); i++)
	{
		hlabel = GetDlgItem (hwnd, ids[i][0]);
		hcombo = GetDlgItem (hwnd, ids[i][1]);

		if (!GetWindowRect (hcombo, &rect))
			continue;

		MapWindowPoints (HWND_DESKTOP, hwnd, (PPOINT)&rect, 2);

		SetWindowPos (hcombo, NULL, left, rect.top, width, r_calc_rectheight (&rect), SWP_NOZORDER | SWP_NOACTIVATE);

		SendMessageW (hcombo, CB_SETDROPPEDWIDTH, (WPARAM)max (entries, width), 0);

		if (hlabel && GetWindowRect (hlabel, &rect))
		{
			MapWindowPoints (HWND_DESKTOP, hwnd, (PPOINT)&rect, 2);

			SetWindowPos (hlabel, NULL, 0, 0, max (left - rect.left - gap, 0), r_calc_rectheight (&rect), SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
		}
	}
}

// NULL when cancelled; the caller dereferences the path
static PR_STRING options_logging_browsepath (
	_In_ HWND hwnd,
	_In_ INT edit_id,
	_In_ ULONG dialog_flags,
	_In_reads_opt_ (filters_count) COMDLG_FILTERSPEC* filters,
	_In_ ULONG filters_count
)
{
	R_FILE_DIALOG file_dialog;
	PR_STRING path;
	PR_STRING result = NULL;
	HRESULT status;

	status = r_filedialog_initialize (&file_dialog, dialog_flags);

	if (FAILED (status))
		return NULL;

	if (filters)
		r_filedialog_setfilter (&file_dialog, filters, filters_count);

	path = r_ctrl_getstring (hwnd, edit_id);

	if (path)
	{
		r_filedialog_setpath (&file_dialog, path->buffer);

		r_obj_dereference (path);
	}

	status = r_filedialog_show (hwnd, &file_dialog);

	if (SUCCEEDED (status))
	{
		status = r_filedialog_getpath (&file_dialog, &path);

		if (SUCCEEDED (status))
			result = path;
	}

	r_filedialog_destroy (&file_dialog);

	return result;
}

VOID options_logging_browselogpath (
	_In_ HWND hwnd,
	_In_ INT ctrl_id
)
{
	COMDLG_FILTERSPEC log_filters[] = {{L"Log files (*.log, *.csv)", L"*.log;*.csv"}, {L"All files (*.*)", L"*.*"}};
	COMDLG_FILTERSPEC exe_filters[] = {{L"Executable files (*.exe)", L"*.exe"}, {L"All files (*.*)", L"*.*"}};
	PR_STRING path;

	switch (ctrl_id)
	{
		case IDC_LOGPATH_BTN:
		{
			path = options_logging_browsepath (hwnd, IDC_LOGPATH, PR_FILEDIALOG_SAVEFILE, log_filters, RTL_NUMBER_OF (log_filters));

			if (!path)
				break;

			r_config_setstringexpand (CFG_LOG_PATH, path->buffer, NULL);
			r_ctrl_setstring (hwnd, IDC_LOGPATH, path->buffer);

			logfile_init (r_config_getboolean (CFG_LOG_ENABLED, FALSE, NULL));

			r_obj_dereference (path);

			break;
		}

		case IDC_ERRORLOGPATH_BTN:
		{
			path = options_logging_browsepath (hwnd, IDC_ERRORLOGPATH, PR_FILEDIALOG_SAVEFILE, log_filters, RTL_NUMBER_OF (log_filters));

			if (!path)
				break;

			r_config_setstringexpand (CFG_ERROR_LOG_PATH, path->buffer, NULL);
			r_ctrl_setstring (hwnd, IDC_ERRORLOGPATH, path->buffer);

			r_obj_dereference (path);

			break;
		}

		case IDC_LOGVIEWER_BTN:
		{
			path = options_logging_browsepath (hwnd, IDC_LOGVIEWER, PR_FILEDIALOG_OPENFILE, exe_filters, RTL_NUMBER_OF (exe_filters));

			if (!path)
				break;

			r_config_setstringexpand (CFG_LOG_VIEWER, path->buffer, NULL);
			r_ctrl_setstring (hwnd, IDC_LOGVIEWER, path->buffer);

			r_obj_dereference (path);

			break;
		}

		case IDC_CRASHPATH_BTN:
		{
			path = options_logging_browsepath (hwnd, IDC_CRASHPATH, PR_FILEDIALOG_OPENDIR, NULL, 0);

			if (!path)
				break;

			r_config_setstringexpand (CFG_CRASH_DUMPS_PATH, path->buffer, NULL);
			r_ctrl_setstring (hwnd, IDC_CRASHPATH, path->buffer);

			options_logging_updatecrashdumpsbuttons (hwnd);

			r_obj_dereference (path);

			break;
		}
	}
}

// an emptied field removes the key, so the default place counts again
VOID options_logging_savepath (
	_In_ HWND hwnd,
	_In_ INT ctrl_id
)
{
	PR_STRING text;
	PR_STRING path = NULL;
	LPWSTR value;

	text = r_ctrl_getstring (hwnd, ctrl_id);

	if (text)
	{
		r_str_trimstring2 (&text->sr, L" ", 0);

		// the trimmed part no longer ends in a null terminator
		if (text->sr.length)
			path = r_obj_createstring2 (&text->sr);

		r_obj_dereference (text);
	}

	value = path ? path->buffer : NULL;

	switch (ctrl_id)
	{
		case IDC_LOGPATH:
		{
			r_config_setstringexpand (CFG_LOG_PATH, value, NULL);

			if (r_config_getboolean (CFG_LOG_ENABLED, FALSE, NULL))
			{
				logfile_init (TRUE);
			}
			else
			{
				logfile_postfilestate (); // another file may exist under the new path
			}

			break;
		}

		case IDC_ERRORLOGPATH:
		{
			r_config_setstringexpand (CFG_ERROR_LOG_PATH, value, NULL);
			break;
		}

		case IDC_LOGVIEWER:
		{
			r_config_setstringexpand (CFG_LOG_VIEWER, value, NULL);
			break;
		}

		case IDC_CRASHPATH:
		{
			r_config_setstringexpand (CFG_CRASH_DUMPS_PATH, value, NULL);
			break;
		}
	}

	if (path)
		r_obj_dereference (path);

	if (ctrl_id == IDC_CRASHPATH)
		options_logging_updatecrashdumpsbuttons (hwnd);
}

VOID options_logging_onenablelog (
	_In_ HWND hwnd,
	_In_ INT ctrl_id,
	_In_ BOOLEAN is_postmessage
)
{
	BOOLEAN is_enabled;

	is_enabled = r_ctrl_isbuttonchecked (hwnd, ctrl_id);

	if (!is_postmessage)
	{
		r_config_setboolean (CFG_LOG_ENABLED, is_enabled, NULL);

		logfile_init (is_enabled);
	}

	toolbar_setlogstate (is_enabled);

	r_ctrl_enable (hwnd, IDC_LOGPATH, is_enabled);
	editor_enablebuttonicon (hwnd, IDC_LOGPATH_BTN, IDP_FILE_XLS, IDP_FILE_XLS_GREY, is_enabled);
	r_ctrl_enable (hwnd, IDC_LOGSIZELIMIT_HINT, is_enabled);

	options_enablenumber (hwnd, IDC_LOGSIZELIMIT, is_enabled);
}

VOID options_logging_onloglevel (
	_In_ HWND hwnd,
	_In_ INT ctrl_id,
	_In_ BOOLEAN is_postmessage
)
{
	INT item_id;
	LONG log_level;
	BOOLEAN is_enabled;

	item_id = r_combobox_getcurrentitem (hwnd, ctrl_id);

	if (item_id == CB_ERR)
		return;

	log_level = (LONG)r_combobox_getitemlparam (hwnd, ctrl_id, item_id);

	if (!is_postmessage)
		r_config_setlong (CFG_ERROR_LEVEL, log_level, NULL);

	is_enabled = (log_level != LOG_LEVEL_DISABLED);

	r_ctrl_enable (hwnd, IDC_ERRORLOGPATH, is_enabled);
	editor_enablebuttonicon (hwnd, IDC_ERRORLOGPATH_BTN, IDP_FILE_LOG, IDP_FILE_LOG_GREY, is_enabled);
	r_ctrl_enable (hwnd, IDC_ERRORLOGSIZELIMIT_HINT, is_enabled);

	options_enablenumber (hwnd, IDC_ERRORLOGSIZELIMIT, is_enabled);
}
