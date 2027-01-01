// Copyright (c) 2027 Bolle - https://github.com/Bolle1987
// simplewall: Copyright (c) 2016-2026 Henry++

#include "lib/routine.h"
#include "ui/options/options_notifications.h"
#include "res/resource.h"
#include "core/autorule.h"
#include "core/config_keys.h"
#include "core/model.h"
#include "ui/ctrlhelpers.h"
#include "ui/notifications.h"
#include "ui/options/options.h"
#include "ui/options/options_frame.h"
#include "ui/theme/theme.h"
#include "ui/toolbar.h"

VOID options_notifications_fillposition (
	_In_ HWND hwnd
)
{
	static CONST ULONG position_glyphs[] = {R_SEGMENT_GLYPH_SCREENCENTER, R_SEGMENT_GLYPH_SCREENTRAY, R_SEGMENT_GLYPH_SCREENFREE};
	static CONST ULONG view_glyphs[] = {R_SEGMENT_GLYPH_VIEWDETAILED, R_SEGMENT_GLYPH_VIEWCOMPACT};

	ctrl_setsegments (hwnd, IDC_NOTIFICATIONPOSITION_CENTER, IDC_NOTIFICATIONPOSITION_CUSTOM, R_SEGMENT_NEUTRAL, R_SEGMENT_NEUTRAL);
	ctrl_setsegments (hwnd, IDC_NOTIFICATIONVIEW_DETAILED, IDC_NOTIFICATIONVIEW_COMPACT, R_SEGMENT_NEUTRAL, R_SEGMENT_NEUTRAL);

	r_ctrl_setstring (hwnd, IDC_NOTIFICATIONPOSITION_CENTER, r_locale_getstring (IDS_NOTIFICATIONPOSITION_CENTER));
	r_ctrl_setstring (hwnd, IDC_NOTIFICATIONPOSITION_CORNER, r_locale_getstring (IDS_NOTIFICATIONPOSITION_CORNER));
	r_ctrl_setstring (hwnd, IDC_NOTIFICATIONPOSITION_CUSTOM, r_locale_getstring (IDS_NOTIFICATIONPOSITION_CUSTOM));
	r_ctrl_setstring (hwnd, IDC_NOTIFICATIONVIEW_DETAILED, r_locale_getstring (IDS_NOTIFICATIONVIEW_DETAILED));
	r_ctrl_setstring (hwnd, IDC_NOTIFICATIONVIEW_COMPACT, r_locale_getstring (IDS_NOTIFICATIONVIEW_COMPACT));

	ctrl_setsegmentglyphs (hwnd, IDC_NOTIFICATIONPOSITION_CENTER, IDC_NOTIFICATIONPOSITION_CUSTOM, position_glyphs);
	ctrl_setsegmentglyphs (hwnd, IDC_NOTIFICATIONVIEW_DETAILED, IDC_NOTIFICATIONVIEW_COMPACT, view_glyphs);

	ctrl_fitsegments (hwnd, IDC_NOTIFICATIONPOSITION_CENTER, IDC_NOTIFICATIONPOSITION_CUSTOM);
	ctrl_fitsegments (hwnd, IDC_NOTIFICATIONVIEW_DETAILED, IDC_NOTIFICATIONVIEW_COMPACT);
}

VOID options_notifications_init (
	_In_ HWND hwnd
)
{
	r_ctrl_checkbutton (hwnd, IDC_ENABLENOTIFICATIONS_CHK, r_config_getboolean (CFG_NOTIFICATIONS_ENABLED, TRUE, NULL));
	r_ctrl_checkbutton (hwnd, IDC_NOTIFICATIONSOUND_CHK, r_config_getboolean (CFG_NOTIFICATIONS_SOUND, TRUE, NULL));
	r_ctrl_checkbutton (hwnd, IDC_NOTIFICATIONFULLSCREENSILENTMODE_CHK, r_config_getboolean (CFG_NOTIFICATIONS_FULLSCREEN_SILENT_MODE, FALSE, NULL));
	r_ctrl_checkradio (
		hwnd,
		IDC_NOTIFICATIONPOSITION_CENTER, IDC_NOTIFICATIONPOSITION_CUSTOM,
		IDC_NOTIFICATIONPOSITION_CENTER + r_calc_clamp (r_config_getlong (CFG_NOTIFICATIONS_POSITION, NOTIFY_POSITION_CENTER, NULL), NOTIFY_POSITION_CENTER, NOTIFY_POSITION_CUSTOM)
	);

	r_ctrl_checkradio (
		hwnd,
		IDC_NOTIFICATIONVIEW_DETAILED, IDC_NOTIFICATIONVIEW_COMPACT,
		r_config_getboolean (CFG_NOTIFICATIONS_COMPACT, FALSE, NULL) ? IDC_NOTIFICATIONVIEW_COMPACT : IDC_NOTIFICATIONVIEW_DETAILED
	);

	// once per page, "Reset all" runs this again
	if (!GetPropW (hwnd, OPTIONS_PROP_TIPS))
	{
		HWND htip = r_ctrl_createtip (hwnd);

		if (htip)
		{
			SetPropW (hwnd, OPTIONS_PROP_TIPS, htip);

			r_ctrl_settiptext (htip, hwnd, IDC_NOTIFICATIONPOSITION_CORNER, LPSTR_TEXTCALLBACK);
			r_ctrl_settiptext (htip, hwnd, IDC_NOTIFICATIONPOSITION_CUSTOM, LPSTR_TEXTCALLBACK);
		}
	}

	r_updown_setrange (hwnd, IDC_NOTIFICATIONTIMEOUT, 0, r_calc_days2seconds (7));
	r_updown_setvalue (hwnd, IDC_NOTIFICATIONTIMEOUT, r_config_getulong (CFG_NOTIFICATIONS_TIMEOUT, NOTIFY_TIMEOUT_DEFAULT, NULL));

	r_ctrl_checkbutton (hwnd, IDC_EXCLUDEBLOCKLIST_CHK, r_config_getboolean (CFG_EXCLUDE_BLOCKLIST, TRUE, NULL));
	r_ctrl_checkbutton (hwnd, IDC_EXCLUDECUSTOM_CHK, r_config_getboolean (CFG_EXCLUDE_CUSTOM_RULES, TRUE, NULL));

	r_ctrl_checkbutton (hwnd, IDC_NOTIFYAUTORULES_CHK, autorule_isnoticeenabled ());
	r_ctrl_checkbutton (hwnd, IDC_NOTIFYNEWVERSION_CHK, autorule_isnewversionenabled ());

	r_ctrl_sendcommand (hwnd, IDC_ENABLENOTIFICATIONS_CHK, WM_APP);
}

VOID options_notifications_onenablenotifications (
	_In_ HWND hwnd,
	_In_ INT ctrl_id,
	_In_ BOOLEAN is_postmessage
)
{
	HWND hctrl;
	BOOLEAN is_enabled;

	is_enabled = r_ctrl_isbuttonchecked (hwnd, ctrl_id);

	if (!is_postmessage)
		r_config_setboolean (CFG_NOTIFICATIONS_ENABLED, is_enabled, NULL);

	toolbar_setnotifystate (is_enabled);

	// the sound and the fullscreen box both depend on the notifications alone (the fullscreen box
	// suppresses the whole notification, not only its sound)
	r_ctrl_enable (hwnd, IDC_NOTIFICATIONSOUND_CHK, is_enabled);
	r_ctrl_enable (hwnd, IDC_NOTIFICATIONFULLSCREENSILENTMODE_CHK, is_enabled);
	for (INT id = IDC_NOTIFICATIONPOSITION_CENTER; id <= IDC_NOTIFICATIONVIEW_COMPACT; id++)
		r_ctrl_enable (hwnd, id, is_enabled);

	ctrl_redrawsegments (hwnd, IDC_NOTIFICATIONPOSITION_CENTER, IDC_NOTIFICATIONPOSITION_CUSTOM);
	ctrl_redrawsegments (hwnd, IDC_NOTIFICATIONVIEW_DETAILED, IDC_NOTIFICATIONVIEW_COMPACT);
	r_ctrl_enable (hwnd, IDC_EXCLUDEBLOCKLIST_CHK, is_enabled);
	r_ctrl_enable (hwnd, IDC_EXCLUDECUSTOM_CHK, is_enabled);
	r_ctrl_enable (hwnd, IDC_NOTIFICATIONTIMEOUT_HINT, is_enabled);

	options_enablenumber (hwnd, IDC_NOTIFICATIONTIMEOUT, is_enabled);

	r_ctrl_sendcommand (hwnd, IDC_NOTIFICATIONSOUND_CHK, WM_APP);

	if (is_postmessage)
		return;

	hctrl = notifications_getwindow (NULL);

	if (hctrl)
		notifications_refresh (hctrl);
}

VOID options_notifications_onnotificationsound (
	_In_ HWND hwnd,
	_In_ INT ctrl_id,
	_In_ BOOLEAN is_postmessage
)
{
	BOOLEAN is_checked;

	is_checked = r_ctrl_isbuttonchecked (hwnd, ctrl_id);

	r_ctrl_checkbutton (hwnd, IDC_NOTIFICATIONFULLSCREENSILENTMODE_CHK, r_config_getboolean (CFG_NOTIFICATIONS_FULLSCREEN_SILENT_MODE, FALSE, NULL));

	if (is_postmessage)
		return;

	r_config_setboolean (CFG_NOTIFICATIONS_SOUND, is_checked, NULL);

	toolbar_setnotifystate (r_config_getboolean (CFG_NOTIFICATIONS_ENABLED, TRUE, NULL));
}

VOID options_notifications_onnotificationposition (
	_In_ HWND hwnd
)
{
	HWND hnotify;
	INT ctrl_id;

	ctrl_id = r_ctrl_isradiochecked (hwnd, IDC_NOTIFICATIONPOSITION_CENTER, IDC_NOTIFICATIONPOSITION_CUSTOM);

	if (!ctrl_id)
		return;

	r_config_setlong (CFG_NOTIFICATIONS_POSITION, ctrl_id - IDC_NOTIFICATIONPOSITION_CENTER, NULL);

	hnotify = notifications_getwindow (NULL);

	if (hnotify)
		notifications_setposition (hnotify, TRUE);
}

VOID options_notifications_syncview (
	VOID
)
{
	HWND hoptions;
	HWND hpage;

	hoptions = options_frame_getwindow ();

	if (!hoptions)
		return;

	for (hpage = GetWindow (hoptions, GW_CHILD); hpage; hpage = GetWindow (hpage, GW_HWNDNEXT))
	{
		if (GetDlgItem (hpage, IDC_NOTIFICATIONPOSITION_CENTER))
			break;
	}

	if (!hpage)
		return;

	r_ctrl_checkradio (
		hpage,
		IDC_NOTIFICATIONPOSITION_CENTER, IDC_NOTIFICATIONPOSITION_CUSTOM,
		IDC_NOTIFICATIONPOSITION_CENTER + r_calc_clamp (r_config_getlong (CFG_NOTIFICATIONS_POSITION, NOTIFY_POSITION_CENTER, NULL), NOTIFY_POSITION_CENTER, NOTIFY_POSITION_CUSTOM)
	);

	r_ctrl_checkradio (
		hpage,
		IDC_NOTIFICATIONVIEW_DETAILED, IDC_NOTIFICATIONVIEW_COMPACT,
		r_config_getboolean (CFG_NOTIFICATIONS_COMPACT, FALSE, NULL) ? IDC_NOTIFICATIONVIEW_COMPACT : IDC_NOTIFICATIONVIEW_DETAILED
	);

	ctrl_redrawsegments (hpage, IDC_NOTIFICATIONPOSITION_CENTER, IDC_NOTIFICATIONPOSITION_CUSTOM);
	ctrl_redrawsegments (hpage, IDC_NOTIFICATIONVIEW_DETAILED, IDC_NOTIFICATIONVIEW_COMPACT);
}

VOID options_notifications_onnotificationview (
	_In_ HWND hwnd
)
{
	HWND hnotify;

	r_config_setboolean (CFG_NOTIFICATIONS_COMPACT, r_ctrl_isradiochecked (hwnd, IDC_NOTIFICATIONVIEW_DETAILED, IDC_NOTIFICATIONVIEW_COMPACT) == IDC_NOTIFICATIONVIEW_COMPACT, NULL);

	hnotify = notifications_getwindow (NULL);

	if (hnotify)
	{
		notifications_refresh (hnotify);
		notifications_setposition (hnotify, TRUE);
	}
}
