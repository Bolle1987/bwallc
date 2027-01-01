// Copyright (c) 2027 Bolle - https://github.com/Bolle1987

#include "lib/routine.h"
#include "ui/options/options_general.h"
#include "res/resource.h"
#include "app/autorun.h"
#include "app/skipuac.h"
#include "core/config_keys.h"
#include "core/datalocation.h"
#include "ui/editor/editor.h"
#include "ui/options/options.h"
#include "ui/options/options_security.h"

VOID options_general_updatebackupbuttons (
	_In_ HWND hwnd
)
{
	PR_STRING data_dir;
	PR_STRING backups_dir;
	BOOLEAN is_exists;

	is_exists = FALSE;

	data_dir = r_app_getdatadirectory ();

	if (data_dir)
	{
		backups_dir = r_format_string (L"%s\\backup", data_dir->buffer);

		is_exists = r_fs_exists (&backups_dir->sr);

		r_obj_dereference (backups_dir);
	}

	editor_enablebuttonicon (hwnd, IDC_OPENBACKUPFOLDER, IDP_FOLDER_GO, IDP_FOLDER_GO_GREY, is_exists);
}

VOID options_general_init (
	_In_ HWND hwnd
)
{
	PR_STRING path;
	HWND htip;

	r_ctrl_checkbutton (hwnd, IDC_LOADONSTARTUP_CHK, autorun_isenabled ());

	r_ctrl_checkbutton (hwnd, IDC_STARTMINIMIZED_CHK, r_config_getboolean (CFG_START_MINIMIZED, FALSE, NULL));

	r_ctrl_checkbutton (hwnd, IDC_SKIPUACWARNING_CHK, skipuac_isenabled ());

	r_ctrl_checkbutton (hwnd, IDC_ENABLEFILTERSONSTARTUP_CHK, r_config_getboolean (CFG_ENABLE_FILTERS_ON_STARTUP, FALSE, NULL));
	r_ctrl_checkbutton (hwnd, IDC_LOCKDOWNRESETONDISCONNECT_CHK, r_config_getboolean (CFG_LOCKDOWN_RESET_ON_DISCONNECT, TRUE, NULL));

	// once per page: "Reset all" runs this again with the options open
	if (!GetPropW (hwnd, OPTIONS_PROP_TIPS))
	{
		htip = r_ctrl_createtip (hwnd);

		if (htip)
		{
			SetPropW (hwnd, OPTIONS_PROP_TIPS, htip);

			r_ctrl_settiptext (htip, hwnd, IDC_LOCKDOWNRESETONDISCONNECT_CHK, LPSTR_TEXTCALLBACK);
		}
	}
	r_ctrl_checkbutton (hwnd, IDC_PURGEMISSINGAPPSONSTARTUP_CHK, r_config_getboolean (CFG_PURGE_MISSING_APPS_ON_STARTUP, FALSE, NULL));
	r_ctrl_checkbutton (hwnd, IDC_PURGEMISSINGUWPONSTARTUP_CHK, r_config_getboolean (CFG_PURGE_MISSING_UWP_ON_STARTUP, FALSE, NULL));
	r_ctrl_checkbutton (hwnd, IDC_PURGEMISSINGSERVICESONSTARTUP_CHK, r_config_getboolean (CFG_PURGE_MISSING_SERVICES_ON_STARTUP, FALSE, NULL));
	r_ctrl_checkbutton (hwnd, IDC_AUTOREMOVEUNUSED_CHK, r_config_getboolean (CFG_AUTO_REMOVE_UNUSED_APPS, FALSE, NULL));

	options_fillstarttab (hwnd);

	r_ctrl_checkbutton (hwnd, IDC_CHECKUPDATES_CHK, r_config_getboolean (CFG_CHECK_UPDATES, FALSE, NULL));

	r_ctrl_checkbutton (hwnd, IDC_BACKUP_CHK, r_config_getboolean (CFG_BACKUP_ENABLED, FALSE, NULL));

	if (!SendDlgItemMessageW (hwnd, IDC_OPENBACKUPFOLDER, BM_GETIMAGE, IMAGE_ICON, 0))
	{
		editor_setbuttonicon (hwnd, IDC_OPENBACKUPFOLDER, IDP_FOLDER_GO, IDP_FOLDER_GO_GREY);
		editor_setbuttonicon (hwnd, IDC_BACKUPNOW, IDP_BACKUPS, IDP_BACKUPS_GREY);

		htip = r_ctrl_createtip (hwnd);

		if (htip)
		{
			r_ctrl_settiptext (htip, hwnd, IDC_OPENBACKUPFOLDER, LPSTR_TEXTCALLBACK);
			r_ctrl_settiptext (htip, hwnd, IDC_BACKUPNOW, LPSTR_TEXTCALLBACK);
		}
	}

	r_ctrl_sendcommand (hwnd, IDC_BACKUP_CHK, WM_APP);

	// data location; "/portable" on the command line decides the mode by itself
	path = r_app_getdatadirectory ();

	if (path)
		r_ctrl_setstring (hwnd, IDC_DATALOCATION_PATH, path->buffer);

	if (r_app_isportable ())
	{
		editor_enablebuttonicon (hwnd, IDC_DATALOCATION_SWITCH, IDP_FOLDER_USER, IDP_FOLDER_USER_GREY, !datalocation_isforced ());
	}
	else
	{
		editor_enablebuttonicon (hwnd, IDC_DATALOCATION_SWITCH, IDP_FLASHDISK, IDP_FLASHDISK_GREY, !datalocation_isforced ());
	}

	{
		RECT margin = {0};

		// the light theme puts the caption right against the icon otherwise
		margin.left = r_dc_getdpi (4, r_dc_getwindowdpi (hwnd));

		SendDlgItemMessageW (hwnd, IDC_DATALOCATION_SWITCH, BCM_SETTEXTMARGIN, 0, (LPARAM)&margin);
	}

	options_security_refreshpage (hwnd);
}

VOID options_general_fitdatalocation (
	_In_ HWND hwnd
)
{
	static CONST INT move_ids[] = {IDC_DATALOCATION_PATH, IDC_DATALOCATION_SWITCH};
	WCHAR text[512];
	TEXTMETRICW tm;
	RECT rect_state;
	RECT rect_text;
	RECT rect;
	HGDIOBJ hold_font;
	HWND hstate;
	HWND hctrl;
	HDC hdc;
	LONG line_height;
	LONG single_height;
	LONG lines;
	LONG delta;

	hstate = GetDlgItem (hwnd, IDC_DATALOCATION_STATE);

	if (!hstate || !GetWindowRect (hstate, &rect_state))
		return;

	MapWindowPoints (HWND_DESKTOP, hwnd, (PPOINT)&rect_state, 2);

	if (!GetWindowTextW (hstate, text, RTL_NUMBER_OF (text)))
		return;

	hdc = GetDC (hstate);

	if (!hdc)
		return;

	hold_font = SelectObject (hdc, (HFONT)SendMessageW (hstate, WM_GETFONT, 0, 0));

	SetRect (&rect_text, 0, 0, r_calc_rectwidth (&rect_state), 0);

	DrawTextW (hdc, text, -1, &rect_text, DT_CALCRECT | DT_WORDBREAK | DT_NOPREFIX);

	line_height = GetTextMetricsW (hdc, &tm) ? tm.tmHeight : 0;

	SelectObject (hdc, hold_font);
	ReleaseDC (hstate, hdc);

	if (line_height <= 0)
		return;

	// the height of the resource is one line; a grown control is one line more each
	single_height = r_calc_rectheight (&rect_state);

	if (GetPropW (hstate, L"r_lines"))
		single_height -= ((LONG)(LONG_PTR)GetPropW (hstate, L"r_lines") - 1) * line_height;

	lines = max ((r_calc_rectheight (&rect_text) + line_height / 2) / line_height, 1);
	lines = min (lines, 2);

	delta = single_height + (lines - 1) * line_height - r_calc_rectheight (&rect_state);

	SetPropW (hstate, L"r_lines", (HANDLE)(LONG_PTR)lines);

	if (!delta)
		return;

	SetWindowPos (hstate, NULL, 0, 0, r_calc_rectwidth (&rect_state), r_calc_rectheight (&rect_state) + delta, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);

	for (ULONG_PTR i = 0; i < RTL_NUMBER_OF (move_ids); i++)
	{
		hctrl = GetDlgItem (hwnd, move_ids[i]);

		if (!hctrl || !GetWindowRect (hctrl, &rect))
			continue;

		MapWindowPoints (HWND_DESKTOP, hwnd, (PPOINT)&rect, 2);

		SetWindowPos (hctrl, NULL, rect.left, rect.top + delta, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
	}

	hctrl = GetDlgItem (hwnd, IDC_TITLE_DATALOCATION);

	if (hctrl && GetWindowRect (hctrl, &rect))
	{
		MapWindowPoints (HWND_DESKTOP, hwnd, (PPOINT)&rect, 2);

		SetWindowPos (hctrl, NULL, 0, 0, r_calc_rectwidth (&rect), r_calc_rectheight (&rect) + delta, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
	}

	InvalidateRect (hwnd, NULL, TRUE);
}

VOID options_general_onbackup (
	_In_ HWND hwnd,
	_In_ INT ctrl_id,
	_In_ BOOLEAN is_postmessage
)
{
	BOOLEAN is_enabled;

	is_enabled = r_ctrl_isbuttonchecked (hwnd, ctrl_id);

	if (!is_postmessage)
		r_config_setboolean (CFG_BACKUP_ENABLED, is_enabled, NULL);

	options_general_updatebackupbuttons (hwnd);
}

VOID options_general_openbackupfolder ()
{
	PR_STRING data_dir = r_app_getdatadirectory ();

	if (data_dir)
	{
		PR_STRING backups_dir = r_format_string (L"%s\\backup", data_dir->buffer);

		if (!r_fs_exists (&backups_dir->sr))
			r_fs_createdirectory (&backups_dir->sr);

		r_shell_opendefault (backups_dir->buffer);

		r_obj_dereference (backups_dir);
	}
}
