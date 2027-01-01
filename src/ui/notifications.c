// Copyright (c) 2027 Bolle - https://github.com/Bolle1987
// simplewall: Copyright (c) 2016-2026 Henry++

#include "lib/routine.h"
#include "ui/notifications.h"
#include "res/resource.h"
#include "app/app_frame.h"
#include "app/messagebox.h"
#include "app/messages.h"
#include "core/appinfo.h"
#include "core/apptimer.h"
#include "core/autorule.h"
#include "core/config_keys.h"
#include "core/events.h"
#include "core/model.h"
#include "core/netaddr.h"
#include "core/rules_xml.h"
#include "core/rulesfile.h"
#include "core/state.h"
#include "wfp/wfp.h"
#include "ui/ctrlhelpers.h"
#include "ui/editor/autoruleui.h"
#include "ui/editor/editor.h"
#include "ui/help.h"
#include "ui/icons.h"
#include "ui/listview.h"
#include "ui/menus.h"
#include "ui/options/options_notifications.h"
#include "ui/remoteguard.h"
#include "ui/shortcuts.h"
#include "ui/theme/theme.h"
#include "ui/tooltips.h"
#include "ui/workitems.h"

// strictly increasing arrival ticket for the alert queue; ptr_app->last_notify alone has only
// second granularity, so a burst of alerts within the same second would have no defined order
static volatile LONG64 s_notify_seq_counter = 0;

// both timer submenus of the alert hand out base + index in g_timer_array as command ids, the
// menu of the counter base + index in the menu
C_ASSERT (IDX_TIMER + RTL_NUMBER_OF (g_timer_array) <= IDX_SNOOZE);
C_ASSERT (IDX_SNOOZE + RTL_NUMBER_OF (g_timer_array) <= IDX_NOTIFY_QUEUE);
C_ASSERT (IDX_NOTIFY_QUEUE + NOTIFY_QUEUE_MENU_MAX <= IDX_SEARCHSERVICE);

_Ret_maybenull_
HWND notifications_getwindow (
	_In_opt_ PITEM_LOG ptr_log
)
{
	HWND hwnd = (HWND)_InterlockedCompareExchangePointer ((volatile PVOID_PTR)&config.hnotification, NULL, NULL);

	if (hwnd)
	{
		// Do not switch the window to the new arrival here: the user may be deciding on the
		// app currently shown, and swapping it under the click risks allowing the wrong app.
		// notifications_addobject has already recorded the new arrival in
		// ptr_app->notification, and notifications_getnextapp_id picks it up in arrival order
		// once the user moves past the current one.
		if (ptr_log)
			r_obj_dereference (ptr_log); // the caller's reference (notifications_showqueued); nothing else consumes it on this path

		// posted, the caller may be any thread
		PostMessageW (hwnd, WM_NOTIFY_QUEUECHANGED, 0, 0);

		return hwnd;
	}

	if (!ptr_log)
		return NULL;

	// the event is created signaled; reset it so the two-second wait below really waits for
	// WM_INITDIALOG
	NtResetEvent (config.hnotify_evt, NULL);

	hwnd = r_wnd_createwindow (r_sys_getimagebase (), MAKEINTRESOURCE (IDD_NOTIFICATION), NULL, &notifications_dlgproc, ptr_log);

	if (!hwnd)
	{
		// WM_INITDIALOG consumes the caller's reference and signals the event; if it never
		// ran (e.g. the dialog resource could not be loaded) the reference is still ours
		if (r_sys_waitforsingleobject (config.hnotify_evt, 0) != STATUS_WAIT_0)
			r_obj_dereference (ptr_log);

		return NULL;
	}

	r_sys_waitforsingleobject (config.hnotify_evt, 2000);

	return (HWND)_InterlockedCompareExchangePointer ((volatile PVOID_PTR)&config.hnotification, NULL, NULL);
}

_Ret_maybenull_
PNOTIFY_CONTEXT notifications_getcontext (
	_In_ HWND hwnd
)
{
	return (PNOTIFY_CONTEXT)r_wnd_getcontext (hwnd, SHORT_MAX);
}

VOID notifications_setcontext (
	_In_ HWND hwnd,
	_Inout_opt_ PNOTIFY_CONTEXT context
)
{
	if (context)
	{
		context->hwnd = hwnd;

		r_wnd_replacecontext (hwnd, SHORT_MAX, context);
	}
	else
	{
		r_wnd_removecontext (hwnd, SHORT_MAX);
	}
}

BOOLEAN notifications_command (
	_In_ HWND hwnd,
	_In_ INT button_id,
	_In_opt_ LONG64 seconds
)
{
	PITEM_APP ptr_app;
	PR_LIST rules;
	HWND hmain;
	ULONG app_hash;

	app_hash = notifications_getapp_id (hwnd);

	if (button_id == IDC_ALLOW_BTN && (app_hash == config.svchost_hash || app_hash == config.ntoskrnl_hash))
	{
		if (!messagebox_confirm (hwnd, r_locale_getstring (IDS_LOGLEVEL_WARNING), r_locale_getstring (IDS_WARNING_UNEXPECTED), NULL, FALSE))
			return FALSE;
	}

	ptr_app = rulesfile_getappitem (app_hash);

	if (!ptr_app)
		return FALSE;

	hmain = app_frame_gethwnd ();

	// "Later" with a duration: no new alert for the app until it ends (notifications_addobject). Set
	// before the queue entry goes, so a log worker cannot queue the next alert in between.
	_InterlockedExchange64 (&ptr_app->notify_snooze_until, (button_id == IDC_NEXT_BTN && seconds > 0) ? (r_unixtime_now () + seconds) : 0);

	notifications_freeobject (hwnd, ptr_app);

	rules = r_obj_createlist (0x02, NULL);

	if (button_id != IDC_NEXT_BTN)
		_InterlockedExchange (&ptr_app->is_filechanged, 0);

	if (button_id == IDC_ALLOW_BTN || button_id == IDC_BLOCK_BTN)
	{
		ptr_app->is_enabled = (button_id == IDC_ALLOW_BTN);
		ptr_app->is_silent = (button_id == IDC_BLOCK_BTN);

		if (ptr_app->is_enabled && seconds > 0)
			apptimer_set (ptr_app, seconds);

		if (hmain)
			listview_updateitemby_param (hmain, app_hash, TRUE);

		r_obj_addlistitem (rules, ptr_app, NULL);
	}
	else if (button_id == IDC_NEXT_BTN)
	{
		NOTHING;
	}
	else if (button_id == IDM_DISABLENOTIFICATIONS)
	{
		ptr_app->is_silent = TRUE;
	}

	// written from the ui thread here and from the log workers in notifications_addobject
	_InterlockedExchange64 (&ptr_app->last_notify, r_unixtime_now ());

	if (!r_obj_isempty2 (rules) && wfp_isfiltersinstalled ())
		wfp_createappfilters (wfp_getenginehandle (), rules, DBG_ARG, FALSE);

	if (hmain)
		listview_updateby_id (hmain, ptr_app->type, PR_UPDATE_TYPE);

	r_obj_dereference (ptr_app);
	r_obj_dereference (rules);

	// notifications_freeobject above may already have destroyed "hwnd" (last pending alert),
	// so the main window is used here
	rulesfile_save (hmain);

	return TRUE;
}

// r_wnd_isfullscreenmode's window-geometry heuristic (borderless, covers the primary monitor)
// also matches the desktop/shell itself when no real window is focused, which must not
// count as a fullscreen app.
BOOLEAN notifications_isshellforeground (
	VOID
)
{
	WCHAR class_name[64];
	HWND hforeground;

	hforeground = GetForegroundWindow ();

	if (!hforeground)
		return TRUE;

	if (hforeground == GetShellWindow ())
		return TRUE;

	if (!GetClassNameW (hforeground, class_name, RTL_NUMBER_OF (class_name)))
		return FALSE;

	return (_wcsicmp (class_name, L"Progman") == 0) || (_wcsicmp (class_name, L"WorkerW") == 0);
}

static BOOLEAN notifications_isnewlystarted (
	_In_ PITEM_APP ptr_app,
	_In_ LONG64 since
)
{
	// the running processes with the app's path; more than this many and the alert keeps the
	// minimum interval
	struct
	{
		ULONG pid;
		ULONG parent_pid;
		LONG64 create_time;
	} matched[64];

	PSYSTEM_PROCESS_INFORMATION process, spi;
	PR_STRING file_name, path;
	LONG64 since_filetime;
	ULONG_PTR matched_count = 0;
	BOOLEAN is_overflow = FALSE;
	BOOLEAN is_ownchild;
	BOOLEAN is_new = FALSE;

	if (ptr_app->app_hash == config.svchost_hash || ptr_app->app_hash == config.ntoskrnl_hash)
		return FALSE;

	if (r_obj_isstringempty (ptr_app->real_path))
		return FALSE;

	// expected when the system refuses the snapshot; the alert then keeps the minimum interval
	if (!NT_SUCCESS (r_sys_enumprocesses (&spi)))
		return FALSE;

	// CreateTime counts 100 ns steps since 1601-01-01
	since_filetime = (since + 11644473600LL) * 10000000LL;

	file_name = r_path_getbasenamestring (&ptr_app->real_path->sr);

	process = PR_FIRST_PROCESS (spi);

	do
	{
		if (!process->ImageName.Buffer || process->ImageName.Length == 0)
			continue;

		if (!r_str_isequal2 (&file_name->sr, process->ImageName.Buffer, TRUE))
			continue;

		if (!NT_SUCCESS (r_sys_getprocessimagepathbyid (UlongToHandle (HandleToULong (process->UniqueProcessId)), TRUE, &path)))
			continue;

		if (r_str_isequal (&path->sr, &ptr_app->real_path->sr, TRUE))
		{
			if (matched_count < RTL_NUMBER_OF (matched))
			{
				matched[matched_count].pid = HandleToULong (process->UniqueProcessId);
				matched[matched_count].parent_pid = HandleToULong (process->InheritedFromUniqueProcessId);
				matched[matched_count].create_time = process->CreateTime.QuadPart;
				matched_count += 1;
			}
			else
			{
				is_overflow = TRUE;
			}
		}

		r_obj_dereference (path);
	}
	while (!is_overflow && (process = PR_NEXT_PROCESS (process)));

	r_obj_dereference (file_name);

	r_mem_free (spi);

	for (ULONG_PTR i = 0; i < matched_count && !is_overflow && !is_new; i++)
	{
		if (matched[i].create_time <= since_filetime)
			continue;

		// started by a running process of the same program; the parent has to be older,
		// otherwise its id belonged to another process that has ended since
		is_ownchild = FALSE;

		for (ULONG_PTR j = 0; j < matched_count; j++)
		{
			if (matched[j].pid == matched[i].parent_pid && matched[j].create_time < matched[i].create_time)
			{
				is_ownchild = TRUE;
				break;
			}
		}

		if (!is_ownchild)
			is_new = TRUE;
	}

	return is_new;
}

BOOLEAN notifications_addobject (
	_In_ HWND hwnd,
	_In_ PITEM_LOG ptr_log,
	_Inout_ PITEM_APP ptr_app
)
{
	LONG64 current_time, notification_timeout, previous_notify, last_notify;
	BOOLEAN is_restarted = FALSE;

	// "silent-mode with full screen app in foreground" suppresses the alert itself while a
	// fullscreen app is active, not just its sound
	if (r_config_getboolean (CFG_NOTIFICATIONS_FULLSCREEN_SILENT_MODE, FALSE, NULL) && !notifications_isshellforeground () && r_wnd_isfullscreenmode ())
		return FALSE;

	// An app with an unanswered notification in the queue gets no new one; notifications_command clears
	// ptr_app->notification for every button, "Next" included; closing the window clears every waiting one.
	//
	// ptr_app->notification/last_notify are touched by several log worker threads while the UI thread
	// reads them, so the whole test-and-set runs under lock_apps.
	notification_timeout = r_config_getlong64 (CFG_NOTIFICATIONS_TIMEOUT, NOTIFY_TIMEOUT_DEFAULT, NULL);
	current_time = r_unixtime_now ();

	// A restart may bypass the minimum interval. An existing alert and snooze still apply.
	// Read the process snapshot before taking lock_apps. Check notification again under the lock.
	last_notify = _InterlockedCompareExchange64 (&ptr_app->last_notify, 0, 0);

	if (notification_timeout > 0 && last_notify && ((current_time - last_notify) <= notification_timeout) && !ptr_app->notification)
		is_restarted = notifications_isnewlystarted (ptr_app, last_notify);

	r_queuedlock_acquireexclusive (&lock_apps);

	if (ptr_app->notification)
	{
		r_queuedlock_releaseexclusive (&lock_apps);

		return FALSE;
	}

	// the restart only counts against the display time it was measured from, another alert in between
	// makes it stale
	if (notification_timeout > 0 && ((current_time - ptr_app->last_notify) <= notification_timeout) && !(is_restarted && ptr_app->last_notify == last_notify))
	{
		r_queuedlock_releaseexclusive (&lock_apps);

		return FALSE;
	}

	// "Block for a limited time" (notifications_command) still running; written on the ui thread
	// without lock_apps, hence the interlocked read
	if (current_time < _InterlockedCompareExchange64 (&ptr_app->notify_snooze_until, 0, 0))
	{
		r_queuedlock_releaseexclusive (&lock_apps);

		return FALSE;
	}

	previous_notify = _InterlockedExchange64 (&ptr_app->last_notify, current_time);
	ptr_app->notify_seq = _InterlockedIncrement64 (&s_notify_seq_counter);

	r_obj_swapreference ((PVOID_PTR)&ptr_app->notification, ptr_log);

	r_queuedlock_releaseexclusive (&lock_apps);

	// Posted, not sent: a send would block the log worker for as long as the UI thread is busy. The
	// message carries the app hash and never ptr_log; the UI thread looks the queue entry up again under
	// lock_apps (notifications_onqueued), so a late message cannot reach a freed log entry.
	if (hwnd && PostMessageW (hwnd, WM_NOTIFICATION, 0, (LPARAM)ptr_app->app_hash))
		return TRUE;

	// The main window is gone or its message queue is full. Take the entry back and restore
	// the previous display time, otherwise NotificationsTimeout would mute the next attempt
	// of this app although no alert was shown.
	r_queuedlock_acquireexclusive (&lock_apps);

	if (ptr_app->notification == ptr_log) // only retract our own queue entry
	{
		r_obj_clearreference ((PVOID_PTR)&ptr_app->notification);

		_InterlockedCompareExchange64 (&ptr_app->last_notify, previous_notify, current_time);
	}

	r_queuedlock_releaseexclusive (&lock_apps);

	return FALSE;
}

// The app whose queued entry arrived first (smallest notify_seq, assigned in
// notifications_addobject), not the hashtable's enumeration order, leaving out exclude_app_hash.
_Success_ (return != 0)
static ULONG notifications_getoldestapp_id (
	_In_opt_ ULONG exclude_app_hash
)
{
	PITEM_APP ptr_app = NULL;
	PITEM_APP ptr_oldest = NULL;
	ULONG_PTR enum_key = 0;
	ULONG app_hash = 0;

	r_queuedlock_acquireshared (&lock_apps);

	while (r_obj_enumhashtablepointer (g_apps_table, (PVOID_PTR)&ptr_app, NULL, &enum_key))
	{
		if (!ptr_app->notification)
			continue;

		if (exclude_app_hash && ptr_app->app_hash == exclude_app_hash)
			continue;

		if (!ptr_oldest || ptr_app->notify_seq < ptr_oldest->notify_seq)
			ptr_oldest = ptr_app;
	}

	if (ptr_oldest)
		app_hash = ptr_oldest->app_hash;

	r_queuedlock_releaseshared (&lock_apps);

	return app_hash;
}

// No alert window could be created, so none of the queued entries is on screen. Leaving them
// set would mute their apps for good: clear them together with their
// display time, so the next connection attempt of each app alerts again.
static VOID notifications_retractqueue (
	VOID
)
{
	PITEM_APP ptr_app = NULL;
	ULONG_PTR enum_key = 0;

	r_queuedlock_acquireexclusive (&lock_apps);

	while (r_obj_enumhashtablepointer (g_apps_table, (PVOID_PTR)&ptr_app, NULL, &enum_key))
	{
		if (!ptr_app->notification)
			continue;

		r_obj_clearreference ((PVOID_PTR)&ptr_app->notification);

		_InterlockedExchange64 (&ptr_app->last_notify, 0);
	}

	r_queuedlock_releaseexclusive (&lock_apps);
}

static VOID notifications_deferqueue (
	VOID
)
{
	PITEM_APP ptr_app = NULL;
	ULONG_PTR enum_key = 0;
	LONG64 current_time;

	current_time = r_unixtime_now ();

	r_queuedlock_acquireexclusive (&lock_apps);

	while (r_obj_enumhashtablepointer (g_apps_table, (PVOID_PTR)&ptr_app, NULL, &enum_key))
	{
		if (!ptr_app->notification)
			continue;

		r_obj_clearreference ((PVOID_PTR)&ptr_app->notification);

		_InterlockedExchange64 (&ptr_app->last_notify, current_time);
	}

	r_queuedlock_releaseexclusive (&lock_apps);
}

// Consumes the reference on ptr_log. Returns FALSE when no window could be created.
static BOOLEAN notifications_showqueued (
	_In_ HWND hmain,
	_In_ PITEM_LOG ptr_log
)
{
	HWND hnotify;

	// Only the ui thread takes lock_notify, so it is busy here only for a call nested in
	// notifications_advance (refresh or DestroyWindow of the window). Waiting would hang the
	// thread; the entry stays queued and TIMERID_NOTIFY_RETRY tries again.
	if (!r_queuedlock_tryacquireexclusive (&lock_notify))
	{
		r_obj_dereference (ptr_log);

		SetTimer (hmain, TIMERID_NOTIFY_RETRY, NOTIFY_RETRY_MSEC, NULL);

		return TRUE;
	}

	hnotify = notifications_getwindow (ptr_log);

	r_queuedlock_releaseexclusive (&lock_notify);

	if (hnotify)
		return TRUE;

	notifications_retractqueue ();

	return FALSE;
}

VOID notifications_onqueued (
	_In_ HWND hmain,
	_In_ ULONG app_hash
)
{
	PITEM_LOG ptr_log;

	// the entry is gone when the user has decided on the app or the app was removed before
	// this message came through; there is nothing to show then
	ptr_log = notifications_getobject (app_hash);

	if (!ptr_log)
		return;

	if (!notifications_showqueued (hmain, ptr_log))
		return;

	if (r_config_getboolean (CFG_NOTIFICATIONS_SOUND, TRUE, NULL))
		notifications_playsound ();
}

BOOLEAN notifications_ontimer (
	_In_ HWND hmain,
	_In_ WPARAM timer_id
)
{
	PITEM_LOG ptr_log;
	ULONG app_hash;

	if (timer_id != TIMERID_NOTIFY_RETRY)
		return FALSE;

	KillTimer (hmain, TIMERID_NOTIFY_RETRY);

	app_hash = notifications_getoldestapp_id (0);

	if (app_hash)
	{
		ptr_log = notifications_getobject (app_hash);

		if (ptr_log)
			notifications_showqueued (hmain, ptr_log);
	}

	return TRUE;
}

// Ui thread only, the window and its context belong to it.
static VOID notifications_advance (
	_In_ HWND hwnd,
	_In_ ULONG app_hash
)
{
	ULONG current_app_hash;

	// Most callers (commands.c, mainwnd.c, the data layer) free the queued notification of some
	// other app, e.g. while purging or re-typing an entry. Advancing the visible alert then
	// would swap its content under the user, so only advance when the freed app is the one on
	// screen.
	current_app_hash = notifications_getapp_id (hwnd);

	if (current_app_hash && current_app_hash != app_hash)
		return;

	// serialized against the window creation in notifications_showqueued, which also holds
	// lock_notify
	r_queuedlock_acquireexclusive (&lock_notify);

	if (notifications_getnextapp_id (hwnd) != 0)
	{
		notifications_refresh (hwnd);

		// the next alert is a new one: back to its place, unless the user dragged the window
		notifications_setposition (hwnd, TRUE);
	}
	else
	{
		DestroyWindow (hwnd);
	}

	r_queuedlock_releaseexclusive (&lock_notify);
}

VOID notifications_freeobject (
	_In_opt_ HWND hwnd,
	_Inout_ PITEM_APP ptr_app
)
{
	if (!hwnd)
		hwnd = notifications_getwindow (NULL);

	// same lock as notifications_addobject, the field is shared with the log workers
	r_queuedlock_acquireexclusive (&lock_apps);

	if (ptr_app->notification)
		r_obj_clearreference ((PVOID_PTR)&ptr_app->notification);

	r_queuedlock_releaseexclusive (&lock_apps);

	if (hwnd)
		notifications_advance (hwnd, ptr_app->app_hash);
}

VOID notifications_onmodelevent (
	_In_ ULONG_PTR change,
	_In_ ULONG app_hash
)
{
	PITEM_LOG ptr_log;
	HWND hwnd;

	if (change != MODEL_CHANGE_REMOVED)
		return;

	// also updates the counter of the waiting alerts ("2 of 4")
	hwnd = notifications_getwindow (NULL);

	if (!hwnd)
		return;

	// a log worker queued a new alert for the app before this message came through
	ptr_log = notifications_getobject (app_hash);

	if (ptr_log)
	{
		r_obj_dereference (ptr_log);

		return;
	}

	notifications_advance (hwnd, app_hash);
}

_Ret_maybenull_
PITEM_LOG notifications_getobject (
	_In_ ULONG app_hash
)
{
	PITEM_APP ptr_app;
	PITEM_LOG ptr_log;

	ptr_app = rulesfile_getappitem (app_hash);

	if (!ptr_app)
		return NULL;

	// ptr_app->notification is written by the log workers (notifications_addobject), so take
	// a counted reference under the same lock instead of racing a bare pointer read
	r_queuedlock_acquireshared (&lock_apps);
	ptr_log = (PITEM_LOG)r_obj_referencesafe (ptr_app->notification);
	r_queuedlock_releaseshared (&lock_apps);

	r_obj_dereference (ptr_app);

	return ptr_log;
}

_Success_ (return != 0)
ULONG notifications_getapp_id (
	_In_ HWND hwnd
)
{
	// a same-thread SendMessage is a direct call, a cross-thread one is serialized onto the window's thread
	return (ULONG)r_wnd_sendmessage (hwnd, 0, WM_NOTIFY_GETAPPID, 0, 0);
}

_Success_ (return != 0)
ULONG notifications_getnextapp_id (
	_In_ HWND hwnd
)
{
	PNOTIFY_CONTEXT context;
	ULONG app_hash;
	ULONG current_app_hash = 0;

	context = notifications_getcontext (hwnd);

	if (context)
		current_app_hash = context->app_hash;

	app_hash = notifications_getoldestapp_id (current_app_hash);

	if (context)
		context->app_hash = app_hash;

	return app_hash;
}

VOID notifications_setapp_icon (
	_In_ HWND hwnd,
	_In_opt_ HICON hicon
)
{
	// the handler takes ownership of "hicon" only when it reached a live window context
	if (r_wnd_sendmessage (hwnd, 0, WM_NOTIFY_SETAPPICON, 0, (LPARAM)hicon))
		return;

	if (hicon)
		DestroyIcon (hicon);
}

VOID notifications_setapp_id (
	_In_ HWND hwnd,
	_In_opt_ ULONG app_hash
)
{
	PNOTIFY_CONTEXT context = notifications_getcontext (hwnd);

	if (context)
		context->app_hash = app_hash;
}

// the layout in logical pixels (notifications_layout)
#define NOTIFY_MARGIN 16
#define NOTIFY_WIDTH 482 // client width in the middle of the screen
#define NOTIFY_WIDTH_COMPACT 362 // client width at the notification area
#define NOTIFY_ROW_HEIGHT 20
#define NOTIFY_LABEL_WIDTH 90
#define NOTIFY_ICON_SIZE 32
#define NOTIFY_BUTTON_HEIGHT 28
#define NOTIFY_BUTTON_GAP 8
#define NOTIFY_MORE_WIDTH 80 // the least width of "More" in the middle of the screen
#define NOTIFY_MORE_WIDTH_COMPACT 64 // and at the notification area

// the rows of the details, in the order of the card; a row not in the current layout is hidden
typedef struct NOTIFY_ROW
{
	INT label_id;
	INT text_id;
	BOOLEAN is_card; // in the card of the layout in the middle of the screen
	BOOLEAN is_compactcard; // in the card of the compact layout (when expanded)
	BOOLEAN is_lineafter; // the fine line after this row (middle of the screen)
} NOTIFY_ROW, *PNOTIFY_ROW;

static CONST NOTIFY_ROW s_notify_rows[] = {
	{IDC_PATH_ID, IDC_PATH_TEXT, FALSE, TRUE, FALSE},
	{IDC_ADDRESS_ID, IDC_ADDRESS_TEXT, TRUE, FALSE, FALSE},
	{IDC_PORT_ID, IDC_PORT_TEXT, TRUE, FALSE, FALSE},
	{IDC_HOST_ID, IDC_HOST_TEXT, TRUE, TRUE, FALSE},
	{IDC_DIRECTION_ID, IDC_DIRECTION_TEXT, TRUE, FALSE, TRUE},
	{IDC_SIGNATURE_ID, IDC_SIGNATURE_TEXT, TRUE, TRUE, FALSE},
	{IDC_FILTER_ID, IDC_FILTER_TEXT, TRUE, TRUE, FALSE},
	{IDC_DATE_ID, IDC_DATE_TEXT, TRUE, TRUE, FALSE},
};

// The waiting alerts, the shown one included: returns their number, the place of app_hash in
// arrival order (1 = oldest, 0 when it has no alert waiting) and the hashes of the oldest
// max_apps of them, oldest first.
static ULONG notifications_getqueue (
	_In_opt_ ULONG app_hash,
	_Out_opt_ PULONG position,
	_Out_writes_opt_ (max_apps) PULONG apps,
	_In_ ULONG max_apps,
	_Out_opt_ PULONG listed_count
)
{
	PITEM_APP ptr_app = NULL;
	LONG64 seqs[NOTIFY_QUEUE_MENU_MAX];
	LONG64 current_seq = 0;
	ULONG_PTR enum_key = 0;
	ULONG count = 0;
	ULONG before = 0;
	ULONG listed = 0;
	ULONG pos;
	BOOLEAN is_current = FALSE;

	if (!apps)
		max_apps = 0;

	max_apps = min (max_apps, NOTIFY_QUEUE_MENU_MAX);

	r_queuedlock_acquireshared (&lock_apps);

	while (r_obj_enumhashtablepointer (g_apps_table, (PVOID_PTR)&ptr_app, NULL, &enum_key))
	{
		if (!ptr_app->notification)
			continue;

		count += 1;

		if (app_hash && ptr_app->app_hash == app_hash)
		{
			current_seq = ptr_app->notify_seq;
			is_current = TRUE;
		}
	}

	enum_key = 0;

	while (r_obj_enumhashtablepointer (g_apps_table, (PVOID_PTR)&ptr_app, NULL, &enum_key))
	{
		if (!ptr_app->notification)
			continue;

		if (is_current && ptr_app->notify_seq < current_seq)
			before += 1;

		if (!max_apps)
			continue;

		pos = listed;

		while (pos > 0 && seqs[pos - 1] > ptr_app->notify_seq)
			pos -= 1;

		if (pos >= max_apps)
			continue;

		for (ULONG i = min (listed, max_apps - 1); i > pos; i--)
		{
			seqs[i] = seqs[i - 1];
			apps[i] = apps[i - 1];
		}

		seqs[pos] = ptr_app->notify_seq;
		apps[pos] = ptr_app->app_hash;

		if (listed < max_apps)
			listed += 1;
	}

	r_queuedlock_releaseshared (&lock_apps);

	if (position)
		*position = is_current ? before + 1 : 0;

	if (listed_count)
		*listed_count = listed;

	return count;
}

static LONG notifications_gettextwidth (
	_In_ HWND hwnd,
	_In_opt_ HFONT hfont,
	_In_opt_ LPCWSTR text
)
{
	SIZE size = {0};
	HGDIOBJ hold_font = NULL;
	HDC hdc;

	if (!text)
		return 0;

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

static LONG notifications_getbuttonwidth (
	_In_ HWND hwnd,
	_In_ PNOTIFY_CONTEXT context,
	_In_ INT ctrl_id,
	_In_ LONG min_width,
	_In_ LONG dpi_value
)
{
	WCHAR caption[128] = {0};
	PR_STRING string;
	LONG width;
	ULONG_PTR length = 0;

	string = r_ctrl_getstring (hwnd, ctrl_id);

	// the mnemonic "&" takes no room
	if (string)
	{
		for (ULONG_PTR i = 0; string->buffer[i] && length + 1 < RTL_NUMBER_OF (caption); i++)
		{
			if (string->buffer[i] != L'&' || string->buffer[i + 1] == L'&')
				caption[length++] = string->buffer[i];
		}
	}

	width = notifications_gettextwidth (hwnd, context->hfont_text, caption);

	if (ctrl_id == IDC_NOTIFY_MORE || ctrl_id == IDC_NOTIFY_QUEUE)
	{
		width += r_dc_getdpi (24, dpi_value) + r_dc_getdpi (R_MENUBUTTON_ARROW, dpi_value);
	}
	else
	{
		width += r_dc_getsystemmetrics (SM_CXSMICON, dpi_value) + r_dc_getdpi (30, dpi_value);
	}

	if ((r_wnd_getstyle (GetDlgItem (hwnd, ctrl_id), GWL_STYLE) & BS_TYPEMASK) == BS_SPLITBUTTON)
		width += r_dc_getdpi (22, dpi_value);

	if (string)
		r_obj_dereference (string);

	return max (width, min_width);
}

static VOID notifications_placecontrol (
	_In_ HWND hwnd,
	_In_ INT ctrl_id,
	_In_ LONG x,
	_In_ LONG y,
	_In_ LONG width,
	_In_ LONG height,
	_In_ BOOLEAN is_visible
)
{
	HWND hctrl;

	hctrl = GetDlgItem (hwnd, ctrl_id);

	if (!hctrl)
		return;

	SetWindowPos (hctrl, NULL, x, y, max (width, 0), max (height, 0), SWP_NOZORDER | SWP_NOACTIVATE | (is_visible ? SWP_SHOWWINDOW : SWP_HIDEWINDOW));
}

static LONG notifications_getlinkwidth (
	_In_ HWND hwnd,
	_In_ PNOTIFY_CONTEXT context,
	_In_ INT ctrl_id,
	_In_ LONG dpi_value
)
{
	PR_STRING string;
	LONG width;

	string = r_ctrl_getstring (hwnd, ctrl_id);

	width = (string ? notifications_gettextwidth (hwnd, context->hfont_text, string->buffer) : 0) + r_dc_getdpi (8, dpi_value);

	if (string)
		r_obj_dereference (string);

	return width;
}

// what is no control (the state line, the icon, the card) is kept in the context for WM_PAINT
static VOID notifications_layout (
	_In_ HWND hwnd,
	_In_ PNOTIFY_CONTEXT context
)
{
	RECT window_rect = {0};
	RECT client_rect = {0};
	PR_STRING name;
	LONG dpi_value;
	LONG margin;
	LONG width;
	LONG height;
	LONG row_height;
	LONG label_width;
	LONG icon_size;
	LONG button_height;
	LONG button_gap;
	LONG text_left;
	LONG name_width;
	LONG blocked_width;
	LONG y;
	LONG x;
	LONG w;
	BOOLEAN is_card;

	dpi_value = r_dc_getwindowdpi (hwnd);

	margin = r_dc_getdpi (NOTIFY_MARGIN, dpi_value);
	row_height = r_dc_getdpi (NOTIFY_ROW_HEIGHT, dpi_value);
	label_width = r_dc_getdpi (NOTIFY_LABEL_WIDTH, dpi_value);
	icon_size = r_dc_getdpi (NOTIFY_ICON_SIZE, dpi_value);
	button_height = r_dc_getdpi (NOTIFY_BUTTON_HEIGHT, dpi_value);
	button_gap = r_dc_getdpi (NOTIFY_BUTTON_GAP, dpi_value);

	width = r_dc_getdpi (context->is_compact ? NOTIFY_WIDTH_COMPACT : NOTIFY_WIDTH, dpi_value);

	if (context->is_compact)
	{
		w = margin + notifications_getbuttonwidth (hwnd, context, IDC_NOTIFY_MORE, r_dc_getdpi (NOTIFY_MORE_WIDTH_COMPACT, dpi_value), dpi_value) + r_dc_getdpi (16, dpi_value) + notifications_getbuttonwidth (hwnd, context, IDC_ALLOW_BTN, r_dc_getdpi (104, dpi_value), dpi_value) + button_gap + notifications_getbuttonwidth (hwnd, context, IDC_BLOCK_BTN, r_dc_getdpi (104, dpi_value), dpi_value) + button_gap + r_dc_getdpi (32, dpi_value) + margin;
	}
	else
	{
		w = margin + notifications_getbuttonwidth (hwnd, context, IDC_NOTIFY_MORE, r_dc_getdpi (NOTIFY_MORE_WIDTH, dpi_value), dpi_value) + r_dc_getdpi (16, dpi_value) + notifications_getbuttonwidth (hwnd, context, IDC_ALLOW_BTN, r_dc_getdpi (112, dpi_value), dpi_value) + button_gap + notifications_getbuttonwidth (hwnd, context, IDC_BLOCK_BTN, r_dc_getdpi (112, dpi_value), dpi_value) + button_gap + notifications_getbuttonwidth (hwnd, context, IDC_NEXT_BTN, r_dc_getdpi (80, dpi_value), dpi_value) + margin;
	}

	width = max (width, w);

	SetPropW (GetDlgItem (hwnd, IDC_PATH_TEXT), L"r_textstyle", (HANDLE)(ULONG_PTR)(context->is_compact ? R_TEXTSTYLE_CARD : R_TEXTSTYLE_GRAY));

	SetRectEmpty (&context->status_rect);
	SetRectEmpty (&context->blocked_rect);
	SetRectEmpty (&context->summary_rect[0]);
	SetRectEmpty (&context->summary_rect[1]);
	SetRectEmpty (&context->hint_rect);
	SetRectEmpty (&context->card_rect);

	context->card_line_y = 0;

	text_left = margin + icon_size + r_dc_getdpi (10, dpi_value);

	name = r_ctrl_getstring (hwnd, IDC_FILE_TEXT);
	name_width = (name ? notifications_gettextwidth (hwnd, context->hfont_link, name->buffer) : 0) + r_dc_getdpi (4, dpi_value);

	if (name)
		r_obj_dereference (name);

	if (context->is_compact)
	{
		y = r_dc_getdpi (12, dpi_value);

		SetRect (&context->icon_rect, margin, y, margin + icon_size, y + icon_size);
		SetRect (&context->queue_rect, width - margin - r_dc_getdpi (80, dpi_value), y - r_dc_getdpi (3, dpi_value), width - margin, y + r_dc_getdpi (21, dpi_value));

		blocked_width = notifications_gettextwidth (hwnd, context->hfont_text, r_locale_getstring (IDS_NOTIFY_BLOCKED_SHORT)) + r_dc_getdpi (20, dpi_value);
		name_width = min (name_width, context->queue_rect.left - text_left - blocked_width);

		notifications_placecontrol (hwnd, IDC_FILE_TEXT, text_left, y - r_dc_getdpi (2, dpi_value), name_width, r_dc_getdpi (22, dpi_value), TRUE);

		SetRect (&context->blocked_rect, text_left + name_width, y - r_dc_getdpi (2, dpi_value), text_left + name_width + blocked_width, y + r_dc_getdpi (20, dpi_value));
		SetRect (&context->summary_rect[0], text_left, y + r_dc_getdpi (20, dpi_value), width - margin, y + r_dc_getdpi (36, dpi_value));
		SetRect (&context->summary_rect[1], text_left, y + r_dc_getdpi (36, dpi_value), width - margin, y + r_dc_getdpi (52, dpi_value));

		r_ctrl_setstringformat (hwnd, IDC_NOTIFY_DETAILS, L"%s %s", context->is_expanded ? L"\x25BE" : L"\x25B8", r_locale_getstring (context->is_expanded ? IDS_NOTIFY_LESSDETAILS : IDS_NOTIFY_DETAILS));

		w = notifications_gettextwidth (hwnd, context->hfont_text, r_locale_getstring (IDS_NOTIFY_LESSDETAILS)) + r_dc_getdpi (28, dpi_value);

		notifications_placecontrol (hwnd, IDC_NOTIFY_DETAILS, text_left - r_dc_getdpi (4, dpi_value), y + r_dc_getdpi (54, dpi_value), w, r_dc_getdpi (20, dpi_value), TRUE);

		y += r_dc_getdpi (80, dpi_value);

		is_card = context->is_expanded;
	}
	else
	{
		y = r_dc_getdpi (12, dpi_value);

		SetRect (&context->status_rect, margin, y, width - margin - r_dc_getdpi (114, dpi_value), y + r_dc_getdpi (20, dpi_value));
		SetRect (&context->queue_rect, width - margin - r_dc_getdpi (110, dpi_value), y - r_dc_getdpi (2, dpi_value), width - margin, y + r_dc_getdpi (22, dpi_value));

		y += r_dc_getdpi (28, dpi_value);

		SetRect (&context->icon_rect, margin, y, margin + icon_size, y + icon_size);

		notifications_placecontrol (hwnd, IDC_FILE_TEXT, text_left, y - r_dc_getdpi (3, dpi_value), min (name_width, width - margin - text_left), r_dc_getdpi (22, dpi_value), TRUE);
		notifications_placecontrol (hwnd, IDC_PATH_TEXT, text_left, y + r_dc_getdpi (19, dpi_value), width - margin - text_left, r_dc_getdpi (16, dpi_value), TRUE);
		notifications_placecontrol (hwnd, IDC_NOTIFY_DETAILS, 0, 0, 0, 0, FALSE);

		y += icon_size + r_dc_getdpi (12, dpi_value);

		is_card = TRUE;
	}

	if (context->is_filechanged)
	{
		SetRect (&context->hint_rect, margin, y, width - margin, y + r_dc_getdpi (28, dpi_value));

		x = context->hint_rect.left + r_dc_getdpi (32, dpi_value);

		notifications_placecontrol (hwnd, IDC_NOTIFY_FILECHANGED, x, y + r_dc_getdpi (5, dpi_value), context->hint_rect.right - r_dc_getdpi (8, dpi_value) - x, r_dc_getdpi (18, dpi_value), TRUE);

		y = context->hint_rect.bottom + r_dc_getdpi (8, dpi_value);
	}
	else
	{
		notifications_placecontrol (hwnd, IDC_NOTIFY_FILECHANGED, 0, 0, 0, 0, FALSE);
	}

	if (context->is_newversion && !context->is_filechanged)
	{
		SetRect (&context->hint_rect, margin, y, width - margin, y + r_dc_getdpi (48, dpi_value));

		x = context->hint_rect.left + r_dc_getdpi (32, dpi_value);

		notifications_placecontrol (hwnd, IDC_NOTIFY_NEWVERSION, x, y + r_dc_getdpi (5, dpi_value), context->hint_rect.right - r_dc_getdpi (8, dpi_value) - x, r_dc_getdpi (18, dpi_value), TRUE);

		w = notifications_getlinkwidth (hwnd, context, IDC_NOTIFY_NEWVERSION_RULE, dpi_value);
		notifications_placecontrol (hwnd, IDC_NOTIFY_NEWVERSION_RULE, x - r_dc_getdpi (4, dpi_value), y + r_dc_getdpi (24, dpi_value), w, r_dc_getdpi (20, dpi_value), TRUE);

		x += w + r_dc_getdpi (8, dpi_value);

		w = min (notifications_getlinkwidth (hwnd, context, IDC_NOTIFY_NEWVERSION_OFF, dpi_value), context->hint_rect.right - r_dc_getdpi (4, dpi_value) - x);
		notifications_placecontrol (hwnd, IDC_NOTIFY_NEWVERSION_OFF, x - r_dc_getdpi (4, dpi_value), y + r_dc_getdpi (24, dpi_value), w, r_dc_getdpi (20, dpi_value), TRUE);

		y = context->hint_rect.bottom + r_dc_getdpi (8, dpi_value);
	}
	else
	{
		notifications_placecontrol (hwnd, IDC_NOTIFY_NEWVERSION, 0, 0, 0, 0, FALSE);
		notifications_placecontrol (hwnd, IDC_NOTIFY_NEWVERSION_RULE, 0, 0, 0, 0, FALSE);
		notifications_placecontrol (hwnd, IDC_NOTIFY_NEWVERSION_OFF, 0, 0, 0, 0, FALSE);
	}

	if (is_card)
	{
		context->card_rect.left = margin;
		context->card_rect.top = y;
		context->card_rect.right = width - margin;

		y += r_dc_getdpi (8, dpi_value);
	}

	for (ULONG_PTR i = 0; i < RTL_NUMBER_OF (s_notify_rows); i++)
	{
		BOOLEAN is_row;

		is_row = is_card && (context->is_compact ? s_notify_rows[i].is_compactcard : s_notify_rows[i].is_card);

		if (s_notify_rows[i].text_id == IDC_PATH_TEXT && !context->is_compact)
		{
			notifications_placecontrol (hwnd, s_notify_rows[i].label_id, 0, 0, 0, 0, FALSE);
			continue;
		}

		if (!is_row)
		{
			notifications_placecontrol (hwnd, s_notify_rows[i].label_id, 0, 0, 0, 0, FALSE);
			notifications_placecontrol (hwnd, s_notify_rows[i].text_id, 0, 0, 0, 0, FALSE);

			continue;
		}

		x = context->card_rect.left + r_dc_getdpi (12, dpi_value);

		notifications_placecontrol (hwnd, s_notify_rows[i].label_id, x, y + r_dc_getdpi (2, dpi_value), label_width - r_dc_getdpi (6, dpi_value), row_height - r_dc_getdpi (4, dpi_value), TRUE);
		notifications_placecontrol (hwnd, s_notify_rows[i].text_id, x + label_width, y + r_dc_getdpi (2, dpi_value), context->card_rect.right - r_dc_getdpi (12, dpi_value) - (x + label_width), row_height - r_dc_getdpi (4, dpi_value), TRUE);

		y += row_height;

		if (s_notify_rows[i].is_lineafter && !context->is_compact)
		{
			context->card_line_y = y + r_dc_getdpi (4, dpi_value);

			y += r_dc_getdpi (9, dpi_value);
		}
	}

	if (is_card)
	{
		context->card_rect.bottom = y + r_dc_getdpi (8, dpi_value);

		y = context->card_rect.bottom + r_dc_getdpi (12, dpi_value);
	}

	context->band_y = y;

	y += r_dc_getdpi (10, dpi_value);

	if (context->is_compact)
	{
		w = notifications_getbuttonwidth (hwnd, context, IDC_NOTIFY_MORE, r_dc_getdpi (NOTIFY_MORE_WIDTH_COMPACT, dpi_value), dpi_value);
		notifications_placecontrol (hwnd, IDC_NOTIFY_MORE, margin, y, w, button_height, TRUE);

		x = width - margin - r_dc_getdpi (32, dpi_value);
		notifications_placecontrol (hwnd, IDC_NEXT_BTN, x, y, r_dc_getdpi (32, dpi_value), button_height, TRUE);

		w = notifications_getbuttonwidth (hwnd, context, IDC_BLOCK_BTN, r_dc_getdpi (104, dpi_value), dpi_value);
		x -= button_gap + w;
		notifications_placecontrol (hwnd, IDC_BLOCK_BTN, x, y, w, button_height, TRUE);

		w = notifications_getbuttonwidth (hwnd, context, IDC_ALLOW_BTN, r_dc_getdpi (104, dpi_value), dpi_value);
		x -= button_gap + w;
		notifications_placecontrol (hwnd, IDC_ALLOW_BTN, x, y, w, button_height, TRUE);
	}
	else
	{
		w = notifications_getbuttonwidth (hwnd, context, IDC_NOTIFY_MORE, r_dc_getdpi (NOTIFY_MORE_WIDTH, dpi_value), dpi_value);
		notifications_placecontrol (hwnd, IDC_NOTIFY_MORE, margin, y, w, button_height, TRUE);

		x = width - margin;

		w = notifications_getbuttonwidth (hwnd, context, IDC_NEXT_BTN, r_dc_getdpi (80, dpi_value), dpi_value);
		x -= w;
		notifications_placecontrol (hwnd, IDC_NEXT_BTN, x, y, w, button_height, TRUE);

		w = notifications_getbuttonwidth (hwnd, context, IDC_BLOCK_BTN, r_dc_getdpi (112, dpi_value), dpi_value);
		x -= button_gap + w;
		notifications_placecontrol (hwnd, IDC_BLOCK_BTN, x, y, w, button_height, TRUE);

		w = notifications_getbuttonwidth (hwnd, context, IDC_ALLOW_BTN, r_dc_getdpi (112, dpi_value), dpi_value);
		x -= button_gap + w;
		notifications_placecontrol (hwnd, IDC_ALLOW_BTN, x, y, w, button_height, TRUE);
	}

	// the z-order of the controls is their tab order
	SetWindowPos (GetDlgItem (hwnd, IDC_NOTIFY_QUEUE), HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
	SetWindowPos (GetDlgItem (hwnd, IDC_NOTIFY_MORE), GetDlgItem (hwnd, IDC_NOTIFY_DETAILS), 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);

	height = y + button_height + r_dc_getdpi (12, dpi_value);

	GetWindowRect (hwnd, &window_rect);
	GetClientRect (hwnd, &client_rect);

	SetWindowPos (hwnd, NULL, 0, 0, width + (r_calc_rectwidth (&window_rect) - client_rect.right), height + (r_calc_rectheight (&window_rect) - client_rect.bottom), SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
}

static VOID notifications_updatequeue (
	_In_ HWND hwnd,
	_In_ PNOTIFY_CONTEXT context
)
{
	WCHAR queue_text[64];
	LONG dpi_value;
	LONG width;
	ULONG position;
	ULONG count;

	count = notifications_getqueue (context->app_hash, &position, NULL, 0, NULL);

	if (count < 2 || !position)
	{
		notifications_placecontrol (hwnd, IDC_NOTIFY_QUEUE, 0, 0, 0, 0, FALSE);
		return;
	}

	if (context->is_compact)
	{
		r_str_printf (queue_text, RTL_NUMBER_OF (queue_text), L"%" TEXT (PRIu32) L"/%" TEXT (PRIu32), position, count);
	}
	else
	{
		r_str_printf (queue_text, RTL_NUMBER_OF (queue_text), L"%" TEXT (PRIu32) L" %s %" TEXT (PRIu32), position, r_locale_getstring (IDS_NOTIFY_QUEUE_OF), count);
	}

	r_ctrl_setstring (hwnd, IDC_NOTIFY_QUEUE, queue_text);

	dpi_value = r_dc_getwindowdpi (hwnd);

	width = min (notifications_getbuttonwidth (hwnd, context, IDC_NOTIFY_QUEUE, 0, dpi_value), r_calc_rectwidth (&context->queue_rect));

	notifications_placecontrol (hwnd, IDC_NOTIFY_QUEUE, context->queue_rect.right - width, context->queue_rect.top, width, r_calc_rectheight (&context->queue_rect), TRUE);
}

static VOID notifications_paint (
	_In_ HWND hwnd,
	_In_ HDC hdc,
	_In_ PNOTIFY_CONTEXT context
)
{
	R_THEME_DIALOGCOLORS colors;
	R_STRINGREF sr;
	RECT client_rect = {0};
	RECT rect;
	HGDIOBJ hold_font;
	COLORREF hint_fill;
	COLORREF hint_border;
	COLORREF hint_text;
	LONG dpi_value;
	LONG icon_small;

	theme_getdialogcolors (&colors);

	dpi_value = r_dc_getwindowdpi (hwnd);
	icon_small = r_dc_getsystemmetrics (SM_CXSMICON, dpi_value);

	GetClientRect (hwnd, &client_rect);

	r_dc_fillrect (hdc, &client_rect, colors.bg);

	SetBkMode (hdc, TRANSPARENT);

	hold_font = SelectObject (hdc, context->hfont_text ? context->hfont_text : GetStockObject (DEFAULT_GUI_FONT));

	if (!IsRectEmpty (&context->status_rect))
	{
		rect = context->status_rect;

		if (context->hico_block)
			DrawIconEx (hdc, rect.left, rect.top + (r_calc_rectheight (&rect) - icon_small) / 2, context->hico_block, icon_small, icon_small, 0, NULL, DI_NORMAL);

		rect.left += icon_small + r_dc_getdpi (6, dpi_value);

		if (context->hfont_title)
			SelectObject (hdc, context->hfont_title);

		r_obj_initializestringref (&sr, r_locale_getstring (IDS_NOTIFY_HEADER));
		r_dc_drawtext (NULL, hdc, &sr, &rect, 0, 0, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS, theme_getstatetextcolor ());

		SelectObject (hdc, context->hfont_text ? context->hfont_text : GetStockObject (DEFAULT_GUI_FONT));
	}

	if (context->hicon)
		DrawIconEx (hdc, context->icon_rect.left, context->icon_rect.top, context->hicon, r_calc_rectwidth (&context->icon_rect), r_calc_rectheight (&context->icon_rect), 0, NULL, DI_NORMAL);

	if (!IsRectEmpty (&context->blocked_rect))
	{
		rect = context->blocked_rect;

		r_obj_initializestringref (&sr, L" \x00B7 ");
		r_dc_drawtext (NULL, hdc, &sr, &rect, 0, 0, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX, colors.gray);

		rect.left += notifications_gettextwidth (hwnd, context->hfont_text, L" \x00B7 ");

		r_obj_initializestringref (&sr, r_locale_getstring (IDS_NOTIFY_BLOCKED_SHORT));
		r_dc_drawtext (NULL, hdc, &sr, &rect, 0, 0, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX, theme_getstatetextcolor ());
	}

	if (!IsRectEmpty (&context->summary_rect[0]) && context->summary_address)
	{
		rect = context->summary_rect[0];

		r_dc_drawtext (NULL, hdc, &context->summary_address->sr, &rect, 0, 0, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS, colors.text);
	}

	if (!IsRectEmpty (&context->summary_rect[1]) && context->summary_meta)
	{
		rect = context->summary_rect[1];

		r_dc_drawtext (NULL, hdc, &context->summary_meta->sr, &rect, 0, 0, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS, colors.gray);
	}

	if (!IsRectEmpty (&context->hint_rect))
	{
		theme_gethintcolors (&hint_fill, &hint_border, &hint_text);

		r_dc_fillroundrect (hdc, &context->hint_rect, r_dc_getdpi (R_TABSTYLE_RADIUS, dpi_value), hint_fill, hint_border);

		if (context->is_newversion && !context->is_filechanged)
		{
			if (context->hico_newversion)
				DrawIconEx (hdc, context->hint_rect.left + r_dc_getdpi (9, dpi_value), context->hint_rect.top + r_dc_getdpi (6, dpi_value), context->hico_newversion, icon_small, icon_small, 0, NULL, DI_NORMAL);
		}
		else if (context->hico_warning)
		{
			DrawIconEx (hdc, context->hint_rect.left + r_dc_getdpi (9, dpi_value), context->hint_rect.top + (r_calc_rectheight (&context->hint_rect) - icon_small) / 2, context->hico_warning, icon_small, icon_small, 0, NULL, DI_NORMAL);
		}
	}

	if (!IsRectEmpty (&context->card_rect))
	{
		theme_drawcard (hdc, &context->card_rect, dpi_value);

		if (context->card_line_y)
		{
			SetRect (&rect, context->card_rect.left + r_dc_getdpi (12, dpi_value), context->card_line_y, context->card_rect.right - r_dc_getdpi (12, dpi_value), context->card_line_y + max (r_dc_getdpi (1, dpi_value), 1));

			r_dc_fillrect (hdc, &rect, colors.border);
		}
	}

	SetRect (&rect, 0, context->band_y, client_rect.right, context->band_y + max (r_dc_getdpi (1, dpi_value), 1));

	r_dc_fillrect (hdc, &rect, colors.border);

	SelectObject (hdc, hold_font);
}

static VOID notifications_setrow (
	_In_ HWND hwnd,
	_In_ INT label_id,
	_In_ LPCWSTR label,
	_In_ INT text_id,
	_In_ LPCWSTR text
)
{
	r_ctrl_setstring (hwnd, label_id, label);
	r_ctrl_setstring (hwnd, text_id, text);
}

// FALSE: no suggestion
static BOOLEAN notifications_setnewversion (
	_In_ HWND hwnd,
	_In_ PITEM_APP ptr_app
)
{
	PITEM_AUTORULE ptr_rule;
	PITEM_APP ptr_old = NULL;
	PR_STRING pattern;
	PR_STRING name = NULL;
	LPWSTR link_text = IDS_NOTIFY_NEWVERSION_RULE;
	ULONG app_hash;
	BOOLEAN is_shown;

	if (!autorule_isnewversionenabled ())
		return FALSE;

	app_hash = (ULONG)_InterlockedCompareExchange (&ptr_app->newversion_hash, 0, 0);
	ptr_rule = autorule_getbyid ((ULONG)_InterlockedCompareExchange (&ptr_app->newversion_rule, 0, 0));

	if (app_hash)
		ptr_old = rulesfile_getappitem (app_hash);

	if (ptr_old)
	{
		name = appinfo_getdisplayname (ptr_old);
	}
	else if (ptr_rule)
	{
		name = r_obj_reference (ptr_rule->name);
	}

	if (ptr_rule && !r_obj_isstringempty (ptr_app->original_path))
	{
		pattern = autorule_getextendedpattern (ptr_rule, ptr_app->original_path);

		link_text = pattern ? IDS_NOTIFY_NEWVERSION_EXTEND : IDS_NOTIFY_NEWVERSION_UPDATE;

		if (pattern)
			r_obj_dereference (pattern);
	}

	is_shown = (ptr_old || ptr_rule);

	if (is_shown)
	{
		r_ctrl_setstringformat (hwnd, IDC_NOTIFY_NEWVERSION, menus_getsafenameformat (r_locale_getstring (IDS_NOTIFY_NEWVERSION)), r_obj_getstringordefault (name, L"<noname>"));
		r_ctrl_setstring (hwnd, IDC_NOTIFY_NEWVERSION_RULE, r_locale_getstring (link_text));
	}

	if (name)
		r_obj_dereference (name);

	if (ptr_old)
		r_obj_dereference (ptr_old);

	if (ptr_rule)
		r_obj_dereference (ptr_rule);

	return is_shown;
}

VOID notifications_show (
	_In_ HWND hwnd,
	_In_ PITEM_LOG ptr_log
)
{
	PNOTIFY_CONTEXT context;
	PR_STRING empty, loading, string = NULL, address = NULL, port = NULL;
	WCHAR window_title[0x80];
	WCHAR proto_name[0x20] = {0};
	LPCWSTR proto;
	PITEM_APP ptr_app;
	UINT16 shown_port;
	BOOLEAN is_fullscreenmode;
	BOOLEAN is_compact;
	BOOLEAN is_frame_refresh;

	ptr_app = rulesfile_getappitem (ptr_log->app_hash);

	if (!ptr_app)
	{
		DestroyWindow (hwnd);
		return;
	}

	context = notifications_getcontext (hwnd);

	notifications_setapp_id (hwnd, ptr_log->app_hash);
	notifications_setapp_icon (hwnd, NULL);

	r_str_printf (window_title, RTL_NUMBER_OF (window_title), L"%s - %s", r_locale_getstring (IDS_NOTIFY_TITLE), r_app_getname ());

	r_ctrl_setstring (hwnd, 0, window_title);

	empty = r_obj_createstring (L"-");

	loading = r_locale_getstring_ex (IDS_LOADING);

	if (r_obj_isstringempty (loading))
		r_obj_movereference ((PVOID_PTR)&loading, r_obj_createstring (L"Loading\u2026"));

	r_obj_movereference ((PVOID_PTR)&string, appinfo_getdisplayname (ptr_app));

	if (string && ptr_app->type == DATA_APP_SERVICE && !r_obj_isstringempty (ptr_app->display_name) && !r_str_isequal (&string->sr, &ptr_app->display_name->sr, TRUE))
		r_obj_movereference ((PVOID_PTR)&string, r_format_string (L"%s (%s)", string->buffer, ptr_app->display_name->buffer));

	r_ctrl_setstring (hwnd, IDC_FILE_TEXT, string ? string->buffer : empty->buffer);

	notifications_setrow (hwnd, IDC_PATH_ID, r_locale_getstring (IDS_FILEPATH), IDC_PATH_TEXT, r_obj_isstringempty (ptr_app->real_path) ? L"" : ptr_app->real_path->buffer);

	// signature and host are resolved in the background (workitems_notifyinformation)
	notifications_setrow (hwnd, IDC_SIGNATURE_ID, r_locale_getstring (IDS_SIGNATURE), IDC_SIGNATURE_TEXT, loading->buffer);
	notifications_setrow (hwnd, IDC_HOST_ID, r_locale_getstring (IDS_HOST), IDC_HOST_TEXT, loading->buffer);

	address = netaddr_formataddress (ptr_log->af, 0, &ptr_log->remote_addr, 0, 0);

	notifications_setrow (hwnd, IDC_ADDRESS_ID, r_locale_getstring (IDS_ADDRESS), IDC_ADDRESS_TEXT, address ? address->buffer : empty->buffer);

	shown_port = (ptr_log->direction == FWP_DIRECTION_INBOUND && ptr_log->local_port) ? ptr_log->local_port : ptr_log->remote_port;

	port = netaddr_formatport (shown_port, ptr_log->protocol);

	proto = rules_xml_getprotoname (ptr_log->protocol, AF_INET, NULL);

	if (proto)
	{
		r_str_copy (proto_name, RTL_NUMBER_OF (proto_name), proto);

		CharUpperW (proto_name);
	}

	r_obj_movereference ((PVOID_PTR)&string, r_format_string (L"%s%s%s \x00B7 %s", port ? port->buffer : empty->buffer, proto ? L" \x00B7 " : L"", proto_name, (ptr_log->af == AF_INET6) ? L"IPv6" : L"IPv4"));

	notifications_setrow (hwnd, IDC_PORT_ID, r_locale_getstring (IDS_PORT), IDC_PORT_TEXT, string ? string->buffer : empty->buffer);

	r_obj_movereference ((PVOID_PTR)&string, rules_xml_getdirectionname (ptr_log->direction, ptr_log->is_loopback, TRUE));

	notifications_setrow (hwnd, IDC_DIRECTION_ID, r_locale_getstring (IDS_DIRECTION), IDC_DIRECTION_TEXT, string ? string->buffer : empty->buffer);

	if (context)
	{
		if (ptr_log->af == AF_INET6)
		{
			r_obj_movereference ((PVOID_PTR)&context->summary_address, r_format_string (L"[%s]:%s", address ? address->buffer : L"", port ? port->buffer : L""));
		}
		else
		{
			r_obj_movereference ((PVOID_PTR)&context->summary_address, r_format_string (L"%s:%s", address ? address->buffer : L"", port ? port->buffer : L""));
		}

		r_obj_movereference ((PVOID_PTR)&context->summary_meta, r_format_unixtime (ptr_log->timestamp, FDTF_LONGTIME | FDTF_NOAUTOREADINGORDER));

		r_obj_movereference ((PVOID_PTR)&context->summary_meta, r_format_string (L"%s%s%s \x00B7 %s", string ? string->buffer : L"", proto ? L" \x00B7 " : L"", proto_name, context->summary_meta ? context->summary_meta->buffer : L""));
	}

	notifications_setrow (hwnd, IDC_FILTER_ID, r_locale_getstring (IDS_FILTER), IDC_FILTER_TEXT, ptr_log->filter_name ? ptr_log->filter_name->buffer : empty->buffer);

	r_obj_movereference ((PVOID_PTR)&string, r_format_unixtime (ptr_log->timestamp, FDTF_SHORTDATE | FDTF_LONGTIME));

	notifications_setrow (hwnd, IDC_DATE_ID, r_locale_getstring (IDS_DATE), IDC_DATE_TEXT, string ? string->buffer : empty->buffer);

	r_ctrl_setstring (hwnd, IDC_NOTIFY_FILECHANGED, r_locale_getstring (IDS_NOTIFY_FILECHANGED_REVOKED));

	r_ctrl_setstring (hwnd, IDC_NOTIFY_NEWVERSION_RULE, r_locale_getstring (IDS_NOTIFY_NEWVERSION_RULE));
	r_ctrl_setstring (hwnd, IDC_NOTIFY_NEWVERSION_OFF, r_locale_getstring (IDS_NOTIFY_NEWVERSION_OFF));

	is_compact = r_config_getboolean (CFG_NOTIFICATIONS_COMPACT, FALSE, NULL);

	r_ctrl_setstring (hwnd, IDC_ALLOW_BTN, r_locale_getstring (IDS_ACTION_ALLOW));
	r_ctrl_setstring (hwnd, IDC_BLOCK_BTN, r_locale_getstring (IDS_ACTION_BLOCK));
	r_ctrl_setstring (hwnd, IDC_NEXT_BTN, r_locale_getstring (IDS_NOTIFY_LATER));
	r_ctrl_setstring (hwnd, IDC_NOTIFY_MORE, r_locale_getstring (IDS_NOTIFY_MORE));

	r_wnd_setstyle (GetDlgItem (hwnd, IDC_NEXT_BTN), BS_ICON, is_compact ? BS_ICON : 0, GWL_STYLE);

	if (context)
	{
		context->is_compact = is_compact;
		context->is_expanded = r_config_getboolean (CFG_NOTIFICATIONS_EXPANDED, FALSE, NULL);
		context->is_filechanged = !!_InterlockedCompareExchange (&ptr_app->is_filechanged, 0, 0);
		context->is_newversion = notifications_setnewversion (hwnd, ptr_app);

		notifications_layout (hwnd, context);
		notifications_updatequeue (hwnd, context);
	}

	is_fullscreenmode = r_wnd_isfullscreenmode ();

	if (!is_fullscreenmode)
	{
		SetWindowPos (hwnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
	}

	notifications_settimeout (hwnd);

	// the size of the layout is known now
	notifications_setposition (hwnd, FALSE);

	is_frame_refresh = r_theme_isenabled () && !r_sys_isosversiongreaterorequal (WINDOWS_11);

	if (is_frame_refresh && !IsWindowVisible (hwnd))
		DwmSetWindowAttribute (hwnd, DWMWA_CLOAK, &(BOOL){ TRUE }, sizeof (BOOL));

	ShowWindow (hwnd, SW_SHOWNA);

	if (is_frame_refresh)
		SetTimer (hwnd, NOTIFY_TIMER_FRAME_ID, NOTIFY_TIMER_FRAME_TIMEOUT, NULL);

	InvalidateRect (hwnd, NULL, TRUE);

	// the generation tells its results from those of an alert shown earlier in this window
	if (context)
		context->info_generation += 1;

	notifications_queueinfo (hwnd, ptr_log, context ? context->info_generation : 0);

	if (string)
		r_obj_dereference (string);

	if (address)
		r_obj_dereference (address);

	if (port)
		r_obj_dereference (port);

	r_obj_dereference (ptr_app);
	r_obj_dereference (loading);
	r_obj_dereference (empty);
}

// SHFormatDateTimeW (used for the "Date" field) embeds invisible bidi marks (LRM/RLM/ALM) for
// correct on-screen rendering; an Edit control hides them, but pasting the raw text elsewhere
// can show them as stray glyphs, so strip them when building plain text for the clipboard.
VOID notifications_appendfiltered (
	_Inout_ R_STRINGBUILDER *sb,
	_In_ PR_STRINGREF value
)
{
	ULONG_PTR count = value->length / sizeof (WCHAR);

	for (ULONG_PTR i = 0; i < count; i++)
	{
		WCHAR ch = value->buffer[i];

		if (ch == 0x200E || ch == 0x200F || ch == 0x061C)
			continue;

		r_obj_appendstringbuilder_ex (sb, &ch, sizeof (WCHAR));
	}
}

VOID notifications_copyalldetails (
	_In_ HWND hwnd
)
{
	static const struct
	{
		LPWSTR label_id;
		INT ctrl_id;
	}
	rows[] = {
		{IDS_SIGNATURE, IDC_SIGNATURE_TEXT},
		{IDS_ADDRESS, IDC_ADDRESS_TEXT},
		{IDS_HOST, IDC_HOST_TEXT},
		{IDS_PORT, IDC_PORT_TEXT},
		{IDS_DIRECTION, IDC_DIRECTION_TEXT},
		{IDS_FILTER, IDC_FILTER_TEXT},
		{IDS_DATE, IDC_DATE_TEXT},
	};

	R_STRINGBUILDER sb;
	PITEM_LOG ptr_log;
	PITEM_APP ptr_app;
	PR_STRING string, value;

	ptr_log = notifications_getobject (notifications_getapp_id (hwnd));

	if (!ptr_log)
		return;

	r_obj_initializestringbuilder (&sb, 0x200);

	ptr_app = rulesfile_getappitem (ptr_log->app_hash);

	if (ptr_app)
	{
		value = r_ctrl_getstring (hwnd, IDC_FILE_TEXT);

		r_obj_appendstringbuilderformat (&sb, L"%s: ", r_locale_getstring (IDS_NAME));

		if (value)
		{
			notifications_appendfiltered (&sb, &value->sr);

			r_obj_dereference (value);
		}

		r_obj_appendstringbuilder (&sb, SZ_CRLF);

		if (!r_obj_isstringempty (ptr_app->real_path))
		{
			r_obj_appendstringbuilderformat (&sb, L"%s: ", r_locale_getstring (IDS_FILEPATH));
			notifications_appendfiltered (&sb, &ptr_app->real_path->sr);
			r_obj_appendstringbuilder (&sb, SZ_CRLF);
		}

		r_obj_dereference (ptr_app);
	}

	for (ULONG_PTR i = 0; i < RTL_NUMBER_OF (rows); i++)
	{
		value = r_ctrl_getstring (hwnd, rows[i].ctrl_id);

		if (value)
		{
			r_obj_appendstringbuilderformat (&sb, L"%s: ", r_locale_getstring (rows[i].label_id));
			notifications_appendfiltered (&sb, &value->sr);
			r_obj_appendstringbuilder (&sb, SZ_CRLF);

			r_obj_dereference (value);
		}
	}

	string = r_obj_finalstringbuilder (&sb);

	r_str_trimstring2 (&string->sr, SZ_CRLF, PR_TRIM_END_ONLY);

	if (!r_obj_isstringempty2 (string))
		r_clipboard_set (hwnd, &string->sr);

	r_obj_deletestringbuilder (&sb);

	r_obj_dereference (ptr_log);
}

static PR_STRING notifications_lookupsound (VOID)
{
	PR_STRING path = NULL;
	HANDLE hkey;
	NTSTATUS status;

	status = r_reg_openkey (HKEY_CURRENT_USER, L"AppEvents\\Schemes\\Apps\\.Default\\" NOTIFY_SOUND_NAME L"\\.Default", 0, KEY_READ, &hkey);
	if (NT_SUCCESS (status))
	{
		r_reg_querystring (hkey, NULL, &path, NULL);
		NtClose (hkey);
	}

	return path;
}

VOID notifications_playsound ()
{
	PR_STRING current_path = notifications_getsoundpath (&notifications_lookupsound);
	ULONG flags = SND_ASYNC | SND_NODEFAULT | SND_NOWAIT | SND_SENTRY;

	if (r_obj_isstringempty (current_path) || !r_fs_exists (&current_path->sr) || !PlaySoundW (current_path->buffer, NULL, flags | SND_FILENAME))
		PlaySoundW (NOTIFY_SOUND_NAME, NULL, flags);

	if (current_path)
		r_obj_dereference (current_path);
}

VOID notifications_queueinfo (
	_In_ HWND hwnd,
	_In_ PITEM_LOG ptr_log,
	_In_ ULONG generation
)
{
	PITEM_CONTEXT context;

	context = (PITEM_CONTEXT)r_freelist_allocateitem (&g_context_free_list);

	context->hwnd = hwnd;
	context->base_address = r_obj_reference (ptr_log);
	context->lparam = (LPARAM)generation;

	r_workqueue_queueitem (&g_resolve_notify_queue, &workitems_notifyinformation, context);
}

typedef struct KILLPROCESS_FAILURES
{
	LPCWSTR steps[4];
	ULONG count;
	NTSTATUS status;
} KILLPROCESS_FAILURES, *PKILLPROCESS_FAILURES;

static VOID notifications_killprocess_addfailure (
	_Inout_ PKILLPROCESS_FAILURES failures,
	_In_ LPCWSTR step,
	_In_ NTSTATUS status
)
{
	if (!failures->count)
		failures->status = status;

	for (ULONG i = 0; i < failures->count; i++)
	{
		if (_wcsicmp (failures->steps[i], step) == 0)
			return;
	}

	if (failures->count < RTL_NUMBER_OF (failures->steps))
		failures->steps[failures->count++] = step;
}

static VOID notifications_killprocess_error (
	_In_ HWND hwnd,
	_In_ PKILLPROCESS_FAILURES failures,
	_In_opt_ PR_STRING file_name
)
{
	R_STRINGBUILDER sb;
	PR_STRING description;

	if (!failures->count)
		return;

	r_obj_initializestringbuilder (&sb, 0x100);

	r_obj_appendstringbuilder (&sb, L"Step: ");

	for (ULONG i = 0; i < failures->count; i++)
	{
		if (i)
			r_obj_appendstringbuilder (&sb, L", ");

		r_obj_appendstringbuilder (&sb, failures->steps[i]);
	}

	if (file_name)
	{
		r_obj_appendstringbuilder (&sb, SZ_CRLF);
		r_obj_appendstringbuilder2 (&sb, &file_name->sr);
	}

	description = r_obj_finalstringbuilder (&sb);

	messagebox_error (hwnd, r_locale_getstring (IDS_KILLPROCESS_FAILED), failures->status, description->buffer, ET_NATIVE);

	r_obj_deletestringbuilder (&sb);
}

static BOOLEAN notifications_iskillable (
	_In_ PITEM_APP ptr_app
)
{
	if (r_obj_isstringempty (ptr_app->real_path))
		return FALSE;

	return !rulesfile_isappfromsystem (ptr_app->real_path, ptr_app->app_hash);
}

BOOLEAN notifications_killprocess (
	_In_ HWND hwnd
)
{
	KILLPROCESS_FAILURES failures = {0};
	PSYSTEM_PROCESS_INFORMATION process, spi;
	PITEM_APP ptr_app;
	PR_STRING file_name, path;
	HANDLE hprocess;
	NTSTATUS status;
	BOOLEAN is_candidate;
	BOOLEAN is_terminated = FALSE;

	ptr_app = rulesfile_getappitem (notifications_getapp_id (hwnd));

	if (!ptr_app)
		return FALSE;

	if (!notifications_iskillable (ptr_app))
	{
		r_obj_dereference (ptr_app);

		return FALSE;
	}

	status = r_sys_enumprocesses (&spi);

	if (!NT_SUCCESS (status))
	{
		notifications_killprocess_addfailure (&failures, L"enumerate processes", status);
		notifications_killprocess_error (hwnd, &failures, NULL);

		r_log (LOG_LEVEL_ERROR, NULL, L"r_sys_enumprocesses", status, NULL);

		r_obj_dereference (ptr_app);

		return FALSE;
	}

	file_name = r_path_getbasenamestring (&ptr_app->real_path->sr);

	process = PR_FIRST_PROCESS (spi);

	do
	{
		if (!process->ImageName.Buffer || process->ImageName.Length == 0)
			continue;

		if (!r_str_isequal2 (&file_name->sr, process->ImageName.Buffer, TRUE))
			continue;

		// the path by id only picks the candidates, a process of another file is not opened
		if (!NT_SUCCESS (r_sys_getprocessimagepathbyid (UlongToHandle (HandleToULong (process->UniqueProcessId)), TRUE, &path)))
			continue;

		is_candidate = r_str_isequal (&path->sr, &ptr_app->real_path->sr, TRUE);

		r_obj_dereference (path);

		if (!is_candidate)
			continue;

		// opened first, the path read again through the handle decides: a process id freed and
		// reused between the check and the open would otherwise end another program
		status = r_sys_openprocess (UlongToHandle (HandleToULong (process->UniqueProcessId)), PROCESS_TERMINATE | PROCESS_QUERY_LIMITED_INFORMATION, &hprocess);

		if (!NT_SUCCESS (status))
		{
			notifications_killprocess_addfailure (&failures, L"open process", status);

			continue;
		}

		status = r_sys_queryprocessstring (hprocess, ProcessImageFileNameWin32, &path);

		if (NT_SUCCESS (status))
		{
			if (r_str_isequal (&path->sr, &ptr_app->real_path->sr, TRUE))
			{
				status = NtTerminateProcess (hprocess, STATUS_SUCCESS);

				if (NT_SUCCESS (status))
				{
					is_terminated = TRUE;
				}
				else
				{
					notifications_killprocess_addfailure (&failures, L"terminate", status);
				}
			}

			r_obj_dereference (path);
		}
		else
		{
			notifications_killprocess_addfailure (&failures, L"get process path", status);
		}

		NtClose (hprocess);
	}
	while ((process = PR_NEXT_PROCESS (process)));

	notifications_killprocess_error (hwnd, &failures, file_name);

	r_obj_dereference (file_name);
	r_obj_dereference (ptr_app);

	r_mem_free (spi);

	return is_terminated;
}

VOID notifications_refresh (
	_In_ HWND hwnd
)
{
	PITEM_LOG ptr_log;

	if (!r_wnd_isvisible (hwnd, TRUE) || !r_config_getboolean (CFG_NOTIFICATIONS_ENABLED, TRUE, NULL))
	{
		DestroyWindow (hwnd);
		return;
	}

	ptr_log = notifications_getobject (notifications_getapp_id (hwnd));

	if (!ptr_log)
	{
		DestroyWindow (hwnd);
		return;
	}

	notifications_show (hwnd, ptr_log);

	r_obj_dereference (ptr_log);
}

VOID notifications_setposition (
	_In_ HWND hwnd,
	_In_ BOOLEAN is_forced
)
{
	MONITORINFO monitor_info = {0};
	APPBARDATA taskbar_rect = {0};
	PNOTIFY_CONTEXT context;
	R_RECTANGLE window_rect;
	HMONITOR hmonitor;
	PRECT rect;
	RECT custom_rect;
	POINT cursor;
	LONG border_x;
	LONG position;
	BOOLEAN is_moved;

	if (!r_wnd_getposition (hwnd, &window_rect))
		return;

	context = notifications_getcontext (hwnd);
	is_moved = context && context->is_moved;

	position = r_calc_clamp (r_config_getlong (CFG_NOTIFICATIONS_POSITION, NOTIFY_POSITION_CENTER, NULL), NOTIFY_POSITION_CENTER, NOTIFY_POSITION_CUSTOM);

	if (r_wnd_isvisible (hwnd, FALSE) && (is_moved || (!is_forced && position != NOTIFY_POSITION_CORNER)))
	{
		r_wnd_adjustrectangletoworkingarea (&window_rect, hwnd);
		r_wnd_setposition (hwnd, &window_rect.position, NULL);

		return;
	}

	if (position == NOTIFY_POSITION_CUSTOM)
	{
		window_rect.left = r_config_getlong (CFG_NOTIFICATIONS_CUSTOM_LEFT, LONG_MIN, NULL);
		window_rect.top = r_config_getlong (CFG_NOTIFICATIONS_CUSTOM_TOP, LONG_MIN, NULL);

		r_wnd_rectangletorect (&custom_rect, &window_rect);

		if (window_rect.left != LONG_MIN && window_rect.top != LONG_MIN && MonitorFromRect (&custom_rect, MONITOR_DEFAULTTONULL))
		{
			r_wnd_adjustrectangletoworkingarea (&window_rect, NULL);
			r_wnd_setposition (hwnd, &window_rect.position, NULL);

			return;
		}

		monitor_info.cbSize = sizeof (MONITORINFO);

		if (GetCursorPos (&cursor) && GetMonitorInfoW (MonitorFromPoint (cursor, MONITOR_DEFAULTTOPRIMARY), &monitor_info))
		{
			R_RECTANGLE bounds;

			r_wnd_recttorectangle (&bounds, &monitor_info.rcWork);
			r_wnd_centerwindowrect (&window_rect, &bounds);
			r_wnd_setposition (hwnd, &window_rect.position, NULL);

			return;
		}
	}

	if (position == NOTIFY_POSITION_CORNER)
	{
		monitor_info.cbSize = sizeof (MONITORINFO);

		hmonitor = MonitorFromWindow (hwnd, MONITOR_DEFAULTTONEAREST);

		if (GetMonitorInfoW (hmonitor, &monitor_info))
		{
			taskbar_rect.cbSize = sizeof (APPBARDATA);

			if (SHAppBarMessage (ABM_GETTASKBARPOS, &taskbar_rect))
			{
				border_x = r_dc_getsystemmetrics (SM_CXBORDER, r_dc_getwindowdpi (hwnd));
				rect = &monitor_info.rcWork;

				if (taskbar_rect.uEdge == ABE_LEFT)
				{
					window_rect.left = taskbar_rect.rc.right + border_x;
					window_rect.top = (rect->bottom - window_rect.height) - border_x;
				}
				else if (taskbar_rect.uEdge == ABE_TOP)
				{
					window_rect.left = (rect->right - window_rect.width) - border_x;
					window_rect.top = taskbar_rect.rc.bottom + border_x;
				}
				else if (taskbar_rect.uEdge == ABE_RIGHT)
				{
					window_rect.left = (rect->right - window_rect.width) - border_x;
					window_rect.top = (rect->bottom - window_rect.height) - border_x;
				}
				else
				{
					window_rect.left = (rect->right - window_rect.width) - border_x;
					window_rect.top = (rect->bottom - window_rect.height) - border_x;
				}

				r_wnd_adjustrectangletoworkingarea (&window_rect, NULL);
				r_wnd_setposition (hwnd, &window_rect.position, NULL);

				return;
			}
		}
	}

	r_wnd_center (hwnd, NULL);
}

VOID notifications_settimeout (
	_In_ HWND hwnd
)
{
	r_ctrl_enable (hwnd, IDC_KILLPROCESS_BTN, FALSE);
	r_ctrl_enable (hwnd, IDC_ALLOW_BTN, FALSE);
	r_ctrl_enable (hwnd, IDC_BLOCK_BTN, FALSE);
	r_ctrl_enable (hwnd, IDC_NEXT_BTN, FALSE);
	r_ctrl_enable (hwnd, IDC_NOTIFY_MORE, FALSE);
	r_ctrl_enable (hwnd, IDC_NOTIFY_NEWVERSION_RULE, FALSE);
	r_ctrl_enable (hwnd, IDC_NOTIFY_NEWVERSION_OFF, FALSE);

	// the buttons above are re-enabled from the WM_TIMER handler; if the timer cannot be
	// created the alert would stay permanently unusable, so re-enable them right away
	if (!SetTimer (hwnd, NOTIFY_TIMER_SAFETY_ID, NOTIFY_TIMER_SAFETY_TIMEOUT, NULL))
	{
		r_ctrl_enable (hwnd, IDC_KILLPROCESS_BTN, TRUE);
		r_ctrl_enable (hwnd, IDC_ALLOW_BTN, TRUE);
		r_ctrl_enable (hwnd, IDC_BLOCK_BTN, TRUE);
		r_ctrl_enable (hwnd, IDC_NEXT_BTN, TRUE);
		r_ctrl_enable (hwnd, IDC_NOTIFY_MORE, TRUE);
		r_ctrl_enable (hwnd, IDC_NOTIFY_NEWVERSION_RULE, TRUE);
		r_ctrl_enable (hwnd, IDC_NOTIFY_NEWVERSION_OFF, TRUE);
	}
}

VOID notifications_initialize (
	_Inout_ PNOTIFY_CONTEXT context,
	_In_ LONG dpi_value
)
{
	NONCLIENTMETRICS ncm = {0};
	HBITMAP hbmp_allow, hbmp_block, hbmp_cross, hbmp_next, hbmp_warning = NULL, hbmp_newversion = NULL;
	LONG icon_large, icon_small;

	SAFE_DELETE_OBJECT (context->hfont_title);
	SAFE_DELETE_OBJECT (context->hfont_link);
	SAFE_DELETE_OBJECT (context->hfont_text);
	SAFE_DELETE_ICON (context->hico_allow);
	SAFE_DELETE_ICON (context->hico_block);
	SAFE_DELETE_ICON (context->hico_cross);
	SAFE_DELETE_ICON (context->hico_next);
	SAFE_DELETE_ICON (context->hico_warning);
	SAFE_DELETE_ICON (context->hico_newversion);

	icon_small = r_dc_getsystemmetrics (SM_CXSMICON, dpi_value);
	icon_large = r_dc_getsystemmetrics (SM_CXICON, dpi_value);

	r_wnd_seticon (context->hwnd, r_sys_loadsharedicon (NULL, MAKEINTRESOURCE (SIH_EXCLAMATION), icon_small), r_sys_loadsharedicon (NULL, MAKEINTRESOURCE (SIH_EXCLAMATION), icon_large));

	ncm.cbSize = sizeof (NONCLIENTMETRICS);

	if (r_dc_getsystemparametersinfo (SPI_GETNONCLIENTMETRICS, ncm.cbSize, &ncm, dpi_value))
	{
		context->hfont_text = ctrl_createfont (&ncm.lfMessageFont, 9, FALSE, dpi_value);

		ncm.lfMessageFont.lfWeight = FW_SEMIBOLD;

		context->hfont_title = ctrl_createfont (&ncm.lfMessageFont, 9, FALSE, dpi_value);
		context->hfont_link = ctrl_createfont (&ncm.lfMessageFont, 11, TRUE, dpi_value);

		r_ctrl_setfont (context->hwnd, 0, context->hfont_text);

		for (INT i = IDC_SIGNATURE_TEXT; i <= IDC_NEXT_BTN; i++)
			r_ctrl_setfont (context->hwnd, i, context->hfont_text);

		// outside the id range above
		r_ctrl_setfont (context->hwnd, IDC_NOTIFY_FILECHANGED, context->hfont_text);
		r_ctrl_setfont (context->hwnd, IDC_NOTIFY_NEWVERSION, context->hfont_text);
		r_ctrl_setfont (context->hwnd, IDC_NOTIFY_NEWVERSION_RULE, context->hfont_text);
		r_ctrl_setfont (context->hwnd, IDC_NOTIFY_NEWVERSION_OFF, context->hfont_text);
		r_ctrl_setfont (context->hwnd, IDC_PATH_ID, context->hfont_text);
		r_ctrl_setfont (context->hwnd, IDC_PATH_TEXT, context->hfont_text);
		r_ctrl_setfont (context->hwnd, IDC_NOTIFY_MORE, context->hfont_text);
		r_ctrl_setfont (context->hwnd, IDC_NOTIFY_QUEUE, context->hfont_text);
		r_ctrl_setfont (context->hwnd, IDC_NOTIFY_DETAILS, context->hfont_text);

		r_ctrl_setfont (context->hwnd, IDC_FILE_TEXT, context->hfont_link);

		// after the fonts: WM_SETFONT gives an edit control the margins of its font again
		for (ULONG_PTR i = 0; i < RTL_NUMBER_OF (s_notify_rows); i++)
			r_ctrl_settextmargin (context->hwnd, s_notify_rows[i].text_id, 0, 0);
	}

	r_res_loadimage (r_sys_getimagebase (), L"PNG", MAKEINTRESOURCE (IDP_ALLOW), &GUID_ContainerFormatPng, icon_small, icon_small, &hbmp_allow);
	r_res_loadimage (r_sys_getimagebase (), L"PNG", MAKEINTRESOURCE (IDP_BLOCK), &GUID_ContainerFormatPng, icon_small, icon_small, &hbmp_block);
	r_res_loadimage (r_sys_getimagebase (), L"PNG", MAKEINTRESOURCE (IDP_CROSS), &GUID_ContainerFormatPng, icon_small, icon_small, &hbmp_cross);
	r_res_loadimage (r_sys_getimagebase (), L"PNG", MAKEINTRESOURCE (IDP_NEXT), &GUID_ContainerFormatPng, icon_small, icon_small, &hbmp_next);
	r_res_loadimage (r_sys_getimagebase (), L"PNG", MAKEINTRESOURCE (IDP_WARNING), &GUID_ContainerFormatPng, icon_small, icon_small, &hbmp_warning);

	if (hbmp_warning)
	{
		context->hico_warning = r_dc_bitmaptoicon (hbmp_warning, icon_small, icon_small);

		DeleteObject (hbmp_warning);
	}

	r_res_loadimage (r_sys_getimagebase (), L"PNG", MAKEINTRESOURCE (IDP_UPDATE), &GUID_ContainerFormatPng, icon_small, icon_small, &hbmp_newversion);

	if (hbmp_newversion)
	{
		context->hico_newversion = r_dc_bitmaptoicon (hbmp_newversion, icon_small, icon_small);

		DeleteObject (hbmp_newversion);
	}

	if (hbmp_cross)
	{
		context->hico_cross = r_dc_bitmaptoicon (hbmp_cross, icon_small, icon_small);

		DeleteObject (hbmp_cross);
	}

	if (hbmp_allow)
	{
		context->hico_allow = r_dc_bitmaptoicon (hbmp_allow, icon_small, icon_small);

		DeleteObject (hbmp_allow);
	}

	if (hbmp_block)
	{
		context->hico_block = r_dc_bitmaptoicon (hbmp_block, icon_small, icon_small);

		DeleteObject (hbmp_block);
	}

	if (hbmp_next)
	{
		context->hico_next = r_dc_bitmaptoicon (hbmp_next, icon_small, icon_small);

		DeleteObject (hbmp_next);
	}

	r_ctrl_seticon (context->hwnd, IDC_KILLPROCESS_BTN, context->hico_cross);
	r_ctrl_seticon (context->hwnd, IDC_ALLOW_BTN, context->hico_allow);
	r_ctrl_seticon (context->hwnd, IDC_BLOCK_BTN, context->hico_block);
	r_ctrl_seticon (context->hwnd, IDC_NEXT_BTN, context->hico_next);

	theme_setmenubutton (GetDlgItem (context->hwnd, IDC_NOTIFY_MORE), dpi_value);
	theme_setmenubutton (GetDlgItem (context->hwnd, IDC_NOTIFY_QUEUE), dpi_value);
	r_ctrl_setbuttonmargins (context->hwnd, IDC_KILLPROCESS_BTN, dpi_value);
	r_ctrl_setbuttonmargins (context->hwnd, IDC_ALLOW_BTN, dpi_value);
	r_ctrl_setbuttonmargins (context->hwnd, IDC_BLOCK_BTN, dpi_value);
	r_ctrl_setbuttonmargins (context->hwnd, IDC_NEXT_BTN, dpi_value);
}

VOID notifications_destroy (
	_In_ HWND hwnd
)
{
	PNOTIFY_CONTEXT context;

	// clear the global only if it still points at this window; it may already point at a
	// newer one
	_InterlockedCompareExchangePointer ((volatile PVOID_PTR)&config.hnotification, NULL, hwnd);

	context = notifications_getcontext (hwnd);

	if (!context)
		return;

	notifications_setcontext (hwnd, NULL);

	SAFE_DELETE_OBJECT (context->hfont_title);
	SAFE_DELETE_OBJECT (context->hfont_link);
	SAFE_DELETE_OBJECT (context->hfont_text);
	SAFE_DELETE_ICON (context->hico_allow);
	SAFE_DELETE_ICON (context->hico_block);
	SAFE_DELETE_ICON (context->hico_cross);
	SAFE_DELETE_ICON (context->hico_next);
	SAFE_DELETE_ICON (context->hico_warning);
	SAFE_DELETE_ICON (context->hico_newversion);
	SAFE_DELETE_ICON (context->hicon);
	SAFE_DELETE_REFERENCE (context->summary_address);
	SAFE_DELETE_REFERENCE (context->summary_meta);

	r_mem_free (context);
}

static LRESULT CALLBACK notifications_more_subclassproc (
	_In_ HWND hwnd,
	_In_ UINT msg,
	_In_ WPARAM wparam,
	_In_ LPARAM lparam,
	_In_ UINT_PTR subclass_id,
	_In_ DWORD_PTR ref_data
)
{
	UNREFERENCED_PARAMETER (ref_data);

	switch (msg)
	{
		case WM_GETDLGCODE:
		{
			LPMSG pmsg = (LPMSG)lparam;

			// the dialog manager would move the focus with the arrow instead
			if (pmsg && pmsg->message == WM_KEYDOWN && pmsg->wParam == VK_DOWN)
				return DLGC_WANTMESSAGE | DefSubclassProc (hwnd, msg, wparam, lparam);

			break;
		}

		case WM_KEYDOWN:
		{
			if (wparam == VK_DOWN)
			{
				PostMessageW (GetParent (hwnd), WM_COMMAND, MAKEWPARAM (GetDlgCtrlID (hwnd), BN_CLICKED), (LPARAM)hwnd);

				return 0;
			}

			break;
		}

		case WM_NCDESTROY:
		{
			RemoveWindowSubclass (hwnd, &notifications_more_subclassproc, subclass_id);
			break;
		}
	}

	return DefSubclassProc (hwnd, msg, wparam, lparam);
}

static VOID notifications_oninitdialog (
	_In_ HWND hwnd,
	_In_ PITEM_LOG ptr_log
)
{
	PNOTIFY_CONTEXT context;
	HWND current_hwnd, htip;

	current_hwnd = (HWND)_InterlockedExchangePointer ((volatile PVOID_PTR)&config.hnotification, hwnd);

	if (current_hwnd && current_hwnd != hwnd)
		DestroyWindow (current_hwnd);

	context = (PNOTIFY_CONTEXT)r_mem_allocate (sizeof (NOTIFY_CONTEXT));

	notifications_setcontext (hwnd, context);

	notifications_setposition (hwnd, FALSE);

	notifications_initialize (context, r_dc_getwindowdpi (hwnd));

	htip = r_ctrl_createtip (hwnd);

	if (htip)
	{
		r_ctrl_settiptext (htip, hwnd, IDC_FILE_TEXT, LPSTR_TEXTCALLBACK);
		r_ctrl_settiptext (htip, hwnd, IDC_ALLOW_BTN, LPSTR_TEXTCALLBACK);
		r_ctrl_settiptext (htip, hwnd, IDC_BLOCK_BTN, LPSTR_TEXTCALLBACK);
		r_ctrl_settiptext (htip, hwnd, IDC_NEXT_BTN, LPSTR_TEXTCALLBACK);
	}

	for (ULONG_PTR i = 0; i < RTL_NUMBER_OF (s_notify_rows); i++)
	{
		SetPropW (GetDlgItem (hwnd, s_notify_rows[i].label_id), L"r_textstyle", (HANDLE)R_TEXTSTYLE_CARDGRAY);
		SetPropW (GetDlgItem (hwnd, s_notify_rows[i].text_id), L"r_textstyle", (HANDLE)R_TEXTSTYLE_CARD);
	}

	SetPropW (GetDlgItem (hwnd, IDC_FILE_TEXT), L"r_textstyle", (HANDLE)R_TEXTSTYLE_TEXT);
	SetPropW (GetDlgItem (hwnd, IDC_NOTIFY_FILECHANGED), L"r_textstyle", (HANDLE)R_TEXTSTYLE_HINT);
	SetPropW (GetDlgItem (hwnd, IDC_NOTIFY_NEWVERSION), L"r_textstyle", (HANDLE)R_TEXTSTYLE_HINT);
	SetPropW (GetDlgItem (hwnd, IDC_NOTIFY_NEWVERSION_RULE), L"r_link", (HANDLE)R_LINK_ONHINT);
	SetPropW (GetDlgItem (hwnd, IDC_NOTIFY_NEWVERSION_OFF), L"r_link", (HANDLE)R_LINK_ONHINT);

	SetPropW (GetDlgItem (hwnd, IDC_ALLOW_BTN), L"r_tint", (HANDLE)R_TINT_ALLOW);
	SetPropW (GetDlgItem (hwnd, IDC_BLOCK_BTN), L"r_tint", (HANDLE)R_TINT_BLOCK);
	SetPropW (GetDlgItem (hwnd, IDC_NEXT_BTN), L"r_tint", (HANDLE)R_TINT_CAUTION);
	SetPropW (GetDlgItem (hwnd, IDC_NOTIFY_DETAILS), L"r_link", (HANDLE)R_LINK_ONBACKGROUND);

	SetWindowSubclass (GetDlgItem (hwnd, IDC_NOTIFY_MORE), &notifications_more_subclassproc, 0, 0);
	SetWindowSubclass (GetDlgItem (hwnd, IDC_NOTIFY_QUEUE), &notifications_more_subclassproc, 0, 0);

	theme_initialize (hwnd, r_theme_isenabled ());

	notifications_show (hwnd, ptr_log);

	NtSetEvent (config.hnotify_evt, NULL);

	r_obj_dereference (ptr_log);
}

static BOOLEAN notifications_onsetappicon (
	_In_ HWND hwnd,
	_In_opt_ HICON hicon
)
{
	PNOTIFY_CONTEXT context;
	HICON hicon_prev, hicon_new;

	context = notifications_getcontext (hwnd);

	if (!context)
		return FALSE; // not consumed, the sender releases the icon

	hicon_new = hicon;

	if (!hicon_new)
		hicon_new = icons_getdefaultapp_hicon ();

	hicon_prev = context->hicon;
	context->hicon = hicon_new;

	RedrawWindow (hwnd, NULL, NULL, RDW_ALLCHILDREN | RDW_ERASE | RDW_INVALIDATE);

	if (hicon_prev)
		DestroyIcon (hicon_prev);

	return TRUE;
}

// the window may show another alert by now ("Later", a new one of another app), whose rows must not
// get these values
static BOOLEAN notifications_onsetinfo (
	_In_ HWND hwnd,
	_In_ PNOTIFY_INFO info
)
{
	PNOTIFY_CONTEXT context;

	context = notifications_getcontext (hwnd);

	if (!context || context->app_hash != info->app_hash || context->info_generation != info->generation)
		return FALSE; // not applied, the sender releases the icon

	if (info->signature)
		r_ctrl_setstring (hwnd, IDC_SIGNATURE_TEXT, info->signature);

	if (info->address)
		r_ctrl_setstring (hwnd, IDC_ADDRESS_TEXT, info->address);

	if (info->host)
		r_ctrl_setstring (hwnd, IDC_HOST_TEXT, info->host);

	if (info->is_icon)
		notifications_onsetappicon (hwnd, info->hicon);

	return TRUE;
}

static VOID notifications_oncontextmenu (
	_In_ HWND hwnd,
	_In_ HWND hctrl
)
{
	R_STRINGREF sr = PR_STRINGREF_INIT (WC_EDIT);
	PR_STRING class_name;
	HMENU hmenu;
	BOOLEAN is_edit;

	// leave the native per-field context menu (copy/select-all) alone
	class_name = r_wnd_getclassname (hctrl);
	is_edit = class_name && r_str_isequal (&class_name->sr, &sr, TRUE);

	if (class_name)
		r_obj_dereference (class_name);

	if (is_edit)
		return;

	hmenu = CreatePopupMenu ();

	if (!hmenu)
		return;

	r_menu_additem (hmenu, IDM_COPY_ALL, r_locale_getstring (IDS_COPY_ALL));

	shortcuts_applymenu (hmenu);

	r_menu_popup (hmenu, hwnd, NULL, TRUE);

	DestroyMenu (hmenu);
}

static VOID notifications_adddecisionmenu (
	_In_ HMENU hmenu,
	_In_ ULONG app_hash,
	_In_ BOOLEAN is_allow
)
{
	PR_STRING string;

	if (is_allow)
	{
		menus_generate_timerscontrol (hmenu, app_hash);

		return;
	}

	// the durations of the app timer; the ids are IDX_SNOOZE + index (notifications_oncommand)
	for (ULONG_PTR i = 0; i < RTL_NUMBER_OF (g_timer_array); i++)
	{
		string = apptimer_formatinterval (g_timer_array[i]);

		if (!string)
			continue;

		r_menu_additem (hmenu, (ULONG)(IDX_SNOOZE + i), string->buffer);

		r_obj_dereference (string);
	}
}

static VOID notifications_addmoremenu (
	_In_ HWND hwnd,
	_In_ HMENU hmenu,
	_In_ PNOTIFY_CONTEXT context,
	_In_opt_ PITEM_LOG ptr_log
)
{
	WCHAR buffer[0x100];
	WCHAR keys[64];
	PR_STRING address;
	HMENU hrules;
	HMENU hview;
	PITEM_APP ptr_app;
	LONG position;
	BOOLEAN is_killable = FALSE;

	ptr_app = rulesfile_getappitem (context->app_hash);

	if (ptr_app)
	{
		is_killable = notifications_iskillable (ptr_app);

		r_obj_dereference (ptr_app);
	}

	if (is_killable)
		r_menu_additem_ex (hmenu, IDC_KILLPROCESS_BTN, r_locale_getstring (IDS_ACTION_TERMINATE_HINT), r_ctrl_isenabled (hwnd, IDC_KILLPROCESS_BTN) ? 0 : MF_DISABLED);

	if (shortcuts_gettext (IDM_COPY_ALL, keys, RTL_NUMBER_OF (keys)))
	{
		r_str_printf (buffer, RTL_NUMBER_OF (buffer), L"%s\t%s", r_locale_getstring (IDS_COPY_ALL), keys);
	}
	else
	{
		r_str_copy (buffer, RTL_NUMBER_OF (buffer), r_locale_getstring (IDS_COPY_ALL));
	}

	r_menu_additem (hmenu, IDM_COPY_ALL, buffer);
	r_menu_additem (hmenu, IDC_FILE_TEXT, r_locale_getstring (IDS_NOTIFY_SHOWINLIST));

	r_menu_addseparator (hmenu);

	address = (ptr_log && !netaddr_isempty (ptr_log->af, &ptr_log->remote_addr)) ? netaddr_formataddress (ptr_log->af, 0, &ptr_log->remote_addr, 0, 0) : NULL;

	if (address)
	{
		// the same command ids as the address entries of the rules menu (notifications_togglerule)
		r_str_printf (buffer, RTL_NUMBER_OF (buffer), menus_getsafenameformat (r_locale_getstring (IDS_NOTIFY_ONLYADDRESS_ALLOW)), address->buffer);
		r_menu_additem (hmenu, IDX_RULES_ADDRESS_ALLOW, buffer);

		r_str_printf (buffer, RTL_NUMBER_OF (buffer), menus_getsafenameformat (r_locale_getstring (IDS_NOTIFY_ONLYADDRESS_BLOCK)), address->buffer);
		r_menu_additem (hmenu, IDX_RULES_ADDRESS_BLOCK, buffer);

		r_menu_addseparator (hmenu);

		r_obj_dereference (address);
	}

	hrules = CreatePopupMenu ();

	if (hrules)
	{
		// IDM_OPENRULESEDITOR here opens the editor with this connection and "Allow"
		// (notifications_openruleseditor), not the empty rule of the Edit menu
		r_str_printf (buffer, RTL_NUMBER_OF (buffer), L"%s\u2026", r_locale_getstring (IDS_OPENRULESEDITOR));
		r_menu_additem (hrules, IDM_OPENRULESEDITOR, buffer);

		r_str_printf (buffer, RTL_NUMBER_OF (buffer), L"%s\u2026", r_locale_getstring (IDS_NOTIFY_EDITALLRULES));
		r_menu_additem (hrules, IDC_NOTIFY_OPENEDITOR, buffer);

		r_menu_addseparator (hrules);

		menus_generate_rulescontrol (hrules, context->app_hash);

		r_menu_addsubmenu (hmenu, MAXUINT, hrules, r_locale_getstring (IDS_USERRULES_ADDRESS));
	}

	if (autoruleui_iscreatable (context->app_hash))
	{
		r_str_printf (buffer, RTL_NUMBER_OF (buffer), L"%s\u2026", r_locale_getstring (IDS_AUTORULE_CREATEFROM));

		r_menu_additem (hmenu, IDM_AUTORULE_FROMAPP, buffer);
	}

	// the same ids as the switches of the options page, handled by notifications_setview
	hview = CreatePopupMenu ();

	if (hview)
	{
		position = r_calc_clamp (r_config_getlong (CFG_NOTIFICATIONS_POSITION, NOTIFY_POSITION_CENTER, NULL), NOTIFY_POSITION_CENTER, NOTIFY_POSITION_CUSTOM);

		r_menu_additem (hview, IDC_NOTIFICATIONPOSITION_CENTER, r_locale_getstring (IDS_NOTIFICATIONPOSITION_CENTER));
		r_menu_additem (hview, IDC_NOTIFICATIONPOSITION_CORNER, r_locale_getstring (IDS_NOTIFICATIONPOSITION_CORNER));
		r_menu_additem (hview, IDC_NOTIFICATIONPOSITION_CUSTOM, r_locale_getstring (IDS_NOTIFICATIONPOSITION_CUSTOM));
		r_menu_addseparator (hview);
		r_menu_additem (hview, IDC_NOTIFICATIONVIEW_DETAILED, r_locale_getstring (IDS_NOTIFICATIONVIEW_DETAILED));
		r_menu_additem (hview, IDC_NOTIFICATIONVIEW_COMPACT, r_locale_getstring (IDS_NOTIFICATIONVIEW_COMPACT));

		r_menu_checkitem (hview, IDC_NOTIFICATIONPOSITION_CENTER, IDC_NOTIFICATIONPOSITION_CUSTOM, MF_BYCOMMAND, IDC_NOTIFICATIONPOSITION_CENTER + position);
		r_menu_checkitem (hview, IDC_NOTIFICATIONVIEW_DETAILED, IDC_NOTIFICATIONVIEW_COMPACT, MF_BYCOMMAND, context->is_compact ? IDC_NOTIFICATIONVIEW_COMPACT : IDC_NOTIFICATIONVIEW_DETAILED);

		r_menu_addseparator (hmenu);
		r_menu_addsubmenu (hmenu, MAXUINT, hview, r_locale_getstring (IDS_TITLE_NOTIFYVIEW));
	}

	if (context->is_compact)
	{
		r_menu_addseparator (hmenu);
		r_menu_additem (hmenu, IDC_NEXT_BTN, r_locale_getstring (IDS_NOTIFY_ASKLATER));
	}
}

// "&" in a name would become a mnemonic
static VOID notifications_appendmenutext (
	_Inout_ R_STRINGBUILDER *sb,
	_In_ LPCWSTR text
)
{
	for (LPCWSTR ptr = text; *ptr; ptr++)
	{
		if (*ptr == L'&')
			r_obj_appendstringbuilder (sb, L"&");

		r_obj_appendstringbuilder_ex (sb, ptr, sizeof (WCHAR));
	}
}

static VOID notifications_addqueuemenu (
	_In_ HMENU hmenu,
	_In_ PNOTIFY_CONTEXT context
)
{
	R_STRINGBUILDER sb;
	PR_STRING name, address, time, string;
	PITEM_APP ptr_app;
	PITEM_LOG ptr_log;
	UINT16 shown_port;
	ULONG listed = 0;
	ULONG current_idx = 0;
	BOOLEAN is_current = FALSE;

	notifications_getqueue (context->app_hash, NULL, context->queue_apps, RTL_NUMBER_OF (context->queue_apps), &listed);

	context->queue_count = listed;

	for (ULONG i = 0; i < listed; i++)
	{
		ptr_app = rulesfile_getappitem (context->queue_apps[i]);
		ptr_log = ptr_app ? notifications_getobject (context->queue_apps[i]) : NULL;

		if (!ptr_log)
		{
			if (ptr_app)
				r_obj_dereference (ptr_app);

			continue;
		}

		if (context->queue_apps[i] == context->app_hash)
		{
			current_idx = i;
			is_current = TRUE;
		}

		name = appinfo_getdisplayname (ptr_app);
		address = netaddr_formataddress (ptr_log->af, 0, &ptr_log->remote_addr, 0, 0);
		time = r_format_unixtime (ptr_log->timestamp, FDTF_LONGTIME | FDTF_NOAUTOREADINGORDER);

		shown_port = (ptr_log->direction == FWP_DIRECTION_INBOUND && ptr_log->local_port) ? ptr_log->local_port : ptr_log->remote_port;

		r_obj_initializestringbuilder (&sb, 0x100);

		notifications_appendmenutext (&sb, r_obj_getstringordefault (name, L"<noname>"));

		r_obj_appendstringbuilderformat (&sb, (ptr_log->af == AF_INET6) ? L" \x00B7 [%s]:%lu\t%s" : L" \x00B7 %s:%lu\t%s", address ? address->buffer : L"", (ULONG)shown_port, time ? time->buffer : L"");

		string = r_obj_finalstringbuilder (&sb);

		r_menu_additem (hmenu, IDX_NOTIFY_QUEUE + i, string->buffer);

		r_obj_deletestringbuilder (&sb);

		if (name)
			r_obj_dereference (name);

		if (address)
			r_obj_dereference (address);

		if (time)
			r_obj_dereference (time);

		r_obj_dereference (ptr_log);
		r_obj_dereference (ptr_app);
	}

	if (is_current)
		r_menu_checkitem (hmenu, IDX_NOTIFY_QUEUE, IDX_NOTIFY_QUEUE + listed - 1, MF_BYCOMMAND, IDX_NOTIFY_QUEUE + current_idx);
}

static VOID notifications_setview (
	_In_ HWND hwnd,
	_In_ INT ctrl_id
)
{
	PNOTIFY_CONTEXT context;

	context = notifications_getcontext (hwnd);

	if (ctrl_id >= IDC_NOTIFICATIONPOSITION_CENTER && ctrl_id <= IDC_NOTIFICATIONPOSITION_CUSTOM)
	{
		r_config_setlong (CFG_NOTIFICATIONS_POSITION, ctrl_id - IDC_NOTIFICATIONPOSITION_CENTER, NULL);

		if (context)
			context->is_moved = FALSE;

		notifications_setposition (hwnd, TRUE);
	}
	else
	{
		r_config_setboolean (CFG_NOTIFICATIONS_COMPACT, ctrl_id == IDC_NOTIFICATIONVIEW_COMPACT, NULL);

		// may destroy the window (and the context) when the alert cannot be shown
		notifications_refresh (hwnd);

		if (IsWindow (hwnd))
			notifications_setposition (hwnd, TRUE);
	}

	options_notifications_syncview ();
}

static VOID notifications_showqueuedapp (
	_In_ HWND hwnd,
	_In_ ULONG index
)
{
	PNOTIFY_CONTEXT context;
	PITEM_LOG ptr_log;
	ULONG app_hash;

	context = notifications_getcontext (hwnd);

	if (!context || index >= context->queue_count)
		return;

	app_hash = context->queue_apps[index];

	if (!app_hash || app_hash == context->app_hash)
		return;

	ptr_log = notifications_getobject (app_hash);

	if (!ptr_log)
		return;

	r_obj_dereference (ptr_log);

	// serialized against notifications_advance and the window creation, which take it as well
	r_queuedlock_acquireexclusive (&lock_notify);

	context->app_hash = app_hash;

	// may destroy the window (and the context) when the alert cannot be shown
	notifications_refresh (hwnd);

	r_queuedlock_releaseexclusive (&lock_notify);
}

static BOOLEAN notifications_ismenucommandkept (
	_In_ INT command_id,
	_In_ ULONG menu_app,
	_In_ ULONG current_app
)
{
	switch (command_id)
	{
		case IDC_NOTIFICATIONPOSITION_CENTER:
		case IDC_NOTIFICATIONPOSITION_CORNER:
		case IDC_NOTIFICATIONPOSITION_CUSTOM:
		case IDC_NOTIFICATIONVIEW_DETAILED:
		case IDC_NOTIFICATIONVIEW_COMPACT:
		case IDC_NOTIFY_DETAILS:
		case IDM_MANUAL:
		{
			return TRUE;
		}
	}

	return (menu_app == current_app);
}

static VOID notifications_showbuttonmenu (
	_In_ HWND hwnd,
	_In_ INT ctrl_id
)
{
	static HWND menu_closed_ctrl = NULL; // ui thread only
	static ULONG menu_closed_tick = 0;

	ULONG menu_app;
	INT command_id = 0;

	PNOTIFY_CONTEXT context;
	TPMPARAMS tpm = {0};
	PITEM_LOG ptr_log;
	POINT cursor;
	RECT rect;
	HMENU hmenu;
	HWND hctrl;
	UINT flags;

	context = notifications_getcontext (hwnd);

	if (!context || !r_ctrl_isenabled (hwnd, ctrl_id))
		return;

	if (ctrl_id != IDC_ALLOW_BTN && ctrl_id != IDC_BLOCK_BTN && ctrl_id != IDC_NOTIFY_MORE && ctrl_id != IDC_NOTIFY_QUEUE)
		return;

	hctrl = GetDlgItem (hwnd, ctrl_id);

	if (!hctrl)
		return;

	// a click on the button of an open menu closes the menu and then reaches the button as well;
	// that second half must not open the menu again
	if (menu_closed_ctrl == hctrl && (GetTickCount () - menu_closed_tick) <= GetDoubleClickTime ())
	{
		menu_closed_ctrl = NULL;
		return;
	}

	menu_closed_ctrl = NULL;

	hmenu = CreatePopupMenu ();

	if (!hmenu)
		return;

	menu_app = context->app_hash;

	ptr_log = notifications_getobject (context->app_hash);

	if (ctrl_id == IDC_ALLOW_BTN || ctrl_id == IDC_BLOCK_BTN)
	{
		notifications_adddecisionmenu (hmenu, context->app_hash, ctrl_id == IDC_ALLOW_BTN);
	}
	else if (ctrl_id == IDC_NOTIFY_QUEUE)
	{
		notifications_addqueuemenu (hmenu, context);
	}
	else
	{
		notifications_addmoremenu (hwnd, hmenu, context, ptr_log);
	}

	if (GetWindowRect (hctrl, &rect))
	{
		flags = TPM_RIGHTBUTTON | TPM_LEFTBUTTON | TPM_TOPALIGN | TPM_VERTICAL | TPM_RETURNCMD;

		if (ctrl_id == IDC_NOTIFY_QUEUE)
			flags |= TPM_RIGHTALIGN;

		tpm.cbSize = sizeof (tpm);
		tpm.rcExclude = rect;

		command_id = (INT)TrackPopupMenuEx (hmenu, flags, (ctrl_id == IDC_NOTIFY_QUEUE) ? rect.right : rect.left, rect.bottom, hwnd, &tpm);
	}

	if (GetAsyncKeyState (VK_LBUTTON) < 0 && GetCursorPos (&cursor) && WindowFromPoint (cursor) == hctrl)
	{
		menu_closed_ctrl = hctrl;
		menu_closed_tick = GetTickCount ();
	}

	DestroyMenu (hmenu);

	if (ptr_log)
		r_obj_dereference (ptr_log);

	// the entries were built for the alert shown when the menu opened; one shown since then
	// (decided in the background, cleaned up) only takes the commands of the window itself
	if (command_id && notifications_ismenucommandkept (command_id, menu_app, notifications_getapp_id (hwnd)))
		SendMessageW (hwnd, WM_COMMAND, MAKEWPARAM (command_id, 0), 0);
}

static VOID notifications_gettooltip (
	_In_ HWND hwnd,
	_Inout_ LPNMTTDISPINFOW lpnmdi
)
{
	// the tooltip control reads the text after this procedure returned, so the
	// buffer must outlive the handler (static is safe, ui thread only).
	static WCHAR buffer[0x200] = {0};
	PR_STRING string;
	HWND hmain;
	ULONG app_hash;
	INT ctrl_id, listview_id = 0;

	if ((lpnmdi->uFlags & TTF_IDISHWND) == 0)
		return;

	buffer[0] = UNICODE_NULL;

	ctrl_id = GetDlgCtrlID ((HWND)lpnmdi->hdr.idFrom);

	if (ctrl_id == IDC_FILE_TEXT)
	{
		app_hash = notifications_getapp_id (hwnd);

		hmain = app_frame_gethwnd ();

		if (hmain)
		{
			listview_id = rulesfile_getappinfobyhash_listviewid (app_hash);

			if (listview_id)
			{
				string = tooltips_getbylparam (hmain, listview_id, app_hash, RTL_NUMBER_OF (buffer));

				if (string)
				{
					r_str_copy (buffer, RTL_NUMBER_OF (buffer), string->buffer);

					r_obj_dereference (string);
				}
			}
		}
	}
	else if (ctrl_id == IDC_ALLOW_BTN)
	{
		r_str_copy (buffer, RTL_NUMBER_OF (buffer), r_locale_getstring (IDS_ACTION_ALLOW_HINT));
	}
	else if (ctrl_id == IDC_BLOCK_BTN)
	{
		r_str_copy (buffer, RTL_NUMBER_OF (buffer), r_locale_getstring (IDS_ACTION_BLOCK_HINT));
	}
	else if (ctrl_id == IDC_KILLPROCESS_BTN)
	{
		r_str_copy (buffer, RTL_NUMBER_OF (buffer), r_locale_getstring (IDS_ACTION_TERMINATE_HINT));
	}
	else if (ctrl_id == IDC_NEXT_BTN)
	{
		r_str_copy (buffer, RTL_NUMBER_OF (buffer), r_locale_getstring (IDS_NOTIFY_ASKLATER));
	}
	else
	{
		string = r_ctrl_getstring (hwnd, ctrl_id);

		if (string)
		{
			r_str_copy (buffer, RTL_NUMBER_OF (buffer), string->buffer);

			r_obj_dereference (string);
		}
	}

	if (!r_str_isempty2 (buffer))
		lpnmdi->lpszText = buffer;
}

static VOID notifications_togglerule (
	_In_ HWND hwnd,
	_In_ INT ctrl_id
)
{
	PITEM_RULE ptr_rule;
	PITEM_APP ptr_app;
	PITEM_LOG ptr_log;
	PR_STRING rule;
	PR_LIST rules;
	HWND hmain;
	ULONG_PTR rule_idx;
	ULONG app_hash;
	BOOLEAN is_remove;
	BOOLEAN is_block;
	BOOLEAN is_inbound;

	app_hash = notifications_getapp_id (hwnd);
	ptr_app = rulesfile_getappitem (app_hash);

	if (!ptr_app)
		return;

	// the two address entries create a rule for the displayed connection, every other entry
	// is a rule of the rules menu (menus_getruleindex)
	is_block = (ctrl_id == IDX_RULES_ADDRESS_BLOCK);

	if (is_block || ctrl_id == IDX_RULES_ADDRESS_ALLOW)
	{
		ptr_rule = NULL;
	}
	else
	{
		ptr_rule = menus_getruleindex (ctrl_id, &rule_idx) ? rulesfile_getrulebyid (rule_idx) : NULL;

		if (!ptr_rule)
		{
			r_obj_dereference (ptr_app);

			return;
		}
	}

	hmain = app_frame_gethwnd ();

	if (!ptr_rule)
	{
		ptr_log = notifications_getobject (app_hash);

		rule = NULL;
		is_inbound = FALSE;

		// without a peer address the rule would cover every address of the port
		if (ptr_log && !netaddr_isempty (ptr_log->af, &ptr_log->remote_addr))
		{
			// For inbound rules, omit the peer source port and constrain the local destination port below.
			is_inbound = (ptr_log->direction == FWP_DIRECTION_INBOUND);

			rule = netaddr_formataddress (ptr_log->af, 0, &ptr_log->remote_addr, is_inbound ? 0 : ptr_log->remote_port, FMTADDR_AS_RULE);
		}

		if (rule)
		{
			ptr_rule = rulesfile_addrule (NULL, NULL, NULL, is_inbound ? FWP_DIRECTION_INBOUND : FWP_DIRECTION_OUTBOUND, is_block ? FWP_ACTION_BLOCK : FWP_ACTION_PERMIT, ptr_log->protocol, ptr_log->af);

			// rulesfile_addrule leaves weight at 0, and the editor's save path (editor_pages_dlgproc)
			// normally sets it; with weight 0 the allow filter would lose to the deny-all
			// fallback filter and the connection would stay blocked
			ptr_rule->weight = is_block ? FWW_RULE_USER_BLOCK : FWW_RULE_USER;

			r_obj_movereference ((PVOID_PTR)&ptr_rule->name, r_obj_createstring2 (&rule->sr));
			r_obj_movereference ((PVOID_PTR)&ptr_rule->rule_remote, r_obj_createstring2 (&rule->sr));

			if (is_inbound && ptr_log->local_port)
				r_obj_movereference ((PVOID_PTR)&ptr_rule->rule_local, r_format_string (L"%" TEXT (PRIu16), ptr_log->local_port));

			rulesfile_ruleenable (ptr_rule, TRUE, FALSE);

			r_obj_addhashtableitem (ptr_rule->apps, app_hash, NULL);

			r_queuedlock_acquireexclusive (&lock_rules);
			r_obj_addlistitem (g_rules_list, ptr_rule, &rule_idx);
			r_queuedlock_releaseexclusive (&lock_rules);

			if (hmain)
			{
				listview_addruleitem (hmain, ptr_rule, rule_idx, TRUE);
				listview_updateby_id (hmain, DATA_LISTVIEW_CURRENT, PR_UPDATE_TYPE);
			}

			if (wfp_isfiltersinstalled ())
			{
				rules = r_obj_createlist (0x02, NULL);

				r_obj_addlistitem (rules, ptr_rule, NULL);

				wfp_createrulefilters (wfp_getenginehandle (), rules, DBG_ARG, FALSE);

				if (hmain)
					remoteguard_checkrules (hmain, rules);

				r_obj_dereference (rules);
			}

			rulesfile_save (hmain);

			r_obj_dereference (rule);
		}

		if (ptr_log)
			r_obj_dereference (ptr_log);

		notifications_freeobject (hwnd, ptr_app);

		r_obj_dereference (ptr_app);

		return;
	}

	notifications_freeobject (hwnd, ptr_app);

	if (!((ptr_rule->is_fordriver || ptr_rule->is_forservice) && rulesfile_issystemhash (app_hash)))
	{
		is_remove = ptr_rule->is_enabled && r_obj_findhashtable (ptr_rule->apps, app_hash);

		if (is_remove)
		{
			r_obj_removehashtableitem (ptr_rule->apps, app_hash);

			if (r_obj_isempty (ptr_rule->apps))
				rulesfile_ruleenable (ptr_rule, FALSE, TRUE);
		}
		else
		{
			r_obj_addhashtableitem (ptr_rule->apps, app_hash, NULL);

			rulesfile_ruleenable (ptr_rule, TRUE, TRUE);
		}

		if (hmain)
		{
			listview_updateitemby_param (hmain, app_hash, TRUE);
			listview_updateitemby_param (hmain, rule_idx, FALSE);
		}

		if (wfp_isfiltersinstalled ())
		{
			rules = r_obj_createlist (0x02, NULL);

			r_obj_addlistitem (rules, ptr_rule, NULL);

			wfp_createrulefilters (wfp_getenginehandle (), rules, DBG_ARG, FALSE);

			if (hmain)
				remoteguard_checkrules (hmain, rules);

			r_obj_dereference (rules);
		}

		if (hmain)
			listview_updateby_id (hmain, DATA_LISTVIEW_CURRENT, PR_UPDATE_TYPE);

		rulesfile_save (hmain);
	}

	r_obj_dereference (ptr_rule);
	r_obj_dereference (ptr_app);
}

static VOID notifications_openruleseditor (
	_In_ HWND hwnd
)
{
	PR_STRING app_name, rule_name, rule_string;
	PR_STRING rule_local = NULL;
	PITEM_RULE ptr_rule;
	PITEM_APP ptr_app;
	PITEM_LOG ptr_log;
	HWND hmain;
	BOOLEAN is_inbound;

	ptr_log = notifications_getobject (notifications_getapp_id (hwnd));

	if (!ptr_log)
		return;

	ptr_app = rulesfile_getappitem (ptr_log->app_hash);

	if (!ptr_app)
	{
		r_obj_dereference (ptr_log);
		return;
	}

	is_inbound = (ptr_log->direction == FWP_DIRECTION_INBOUND);

	app_name = appinfo_getdisplayname (ptr_app);
	rule_string = netaddr_formataddress (ptr_log->af, 0, &ptr_log->remote_addr, is_inbound ? 0 : ptr_log->remote_port, FMTADDR_AS_RULE);
	rule_name = r_format_string (L"%s - %s", r_obj_getstring (app_name), r_obj_getstring (rule_string));

	if (is_inbound && ptr_log->local_port)
		rule_local = r_format_string (L"%" TEXT (PRIu16), ptr_log->local_port);

	ptr_rule = rulesfile_addrule (rule_name, rule_string, rule_local, is_inbound ? FWP_DIRECTION_INBOUND : FWP_DIRECTION_OUTBOUND, FWP_ACTION_PERMIT, ptr_log->protocol, ptr_log->af);

	r_obj_addhashtableitem (ptr_rule->apps, ptr_log->app_hash, NULL);

	rulesfile_ruleenable (ptr_rule, TRUE, TRUE);

	hmain = app_frame_gethwnd ();

	// only a saved connection rule answers the notification; "Close" leaves it waiting, an app
	// rule takes it away once it decides this app (autoruleui_ondecided)
	if (hmain && editor_newrule (hmain, ptr_rule, ptr_log->app_hash, FALSE) == EDITOR_KIND_CONNECTION)
		notifications_freeobject (hwnd, ptr_app);

	if (rule_string)
		r_obj_dereference (rule_string);

	if (rule_local)
		r_obj_dereference (rule_local);

	if (app_name)
		r_obj_dereference (app_name);

	r_obj_dereference (rule_name);
	r_obj_dereference (ptr_rule);
	r_obj_dereference (ptr_log);
	r_obj_dereference (ptr_app);
}

static VOID notifications_oncommand (
	_In_ HWND hwnd,
	_In_ INT ctrl_id
)
{
	if (ctrl_id >= IDX_RULES_SPECIAL && ctrl_id <= IDX_RULES_ADDRESS_BLOCK)
	{
		notifications_togglerule (hwnd, ctrl_id);

		return;
	}
	else if (ctrl_id >= IDX_TIMER && ctrl_id <= (IDX_TIMER + (RTL_NUMBER_OF (g_timer_array) - 1)))
	{
		ULONG_PTR timer_idx;

		if (!r_ctrl_isenabled (hwnd, IDC_ALLOW_BTN))
			return;

		timer_idx = (ULONG_PTR)(ctrl_id - IDX_TIMER);

		notifications_command (hwnd, IDC_ALLOW_BTN, g_timer_array[timer_idx]);

		return;
	}
	else if (ctrl_id >= IDX_SNOOZE && ctrl_id <= (IDX_SNOOZE + (RTL_NUMBER_OF (g_timer_array) - 1)))
	{
		ULONG_PTR timer_idx;

		if (!r_ctrl_isenabled (hwnd, IDC_BLOCK_BTN))
			return;

		timer_idx = (ULONG_PTR)(ctrl_id - IDX_SNOOZE);

		notifications_command (hwnd, IDC_NEXT_BTN, g_timer_array[timer_idx]);

		return;
	}
	else if (ctrl_id >= IDX_NOTIFY_QUEUE && ctrl_id < IDX_NOTIFY_QUEUE + NOTIFY_QUEUE_MENU_MAX)
	{
		notifications_showqueuedapp (hwnd, (ULONG)(ctrl_id - IDX_NOTIFY_QUEUE));

		return;
	}

	switch (ctrl_id)
	{
		case IDCANCEL:
		{
			// Esc does not close the notification: a key press meant for another window would drop
			// the pending question unseen; the X and Alt+F4 still close it through WM_CLOSE
			break;
		}

		case IDC_FILE_TEXT:
		{
			ULONG app_hash;

			if (!app_frame_gethwnd ())
				break;

			app_hash = notifications_getapp_id (hwnd);

			if (app_hash)
				listview_showitemby_param (app_frame_gethwnd (), app_hash, TRUE);

			break;
		}

		case IDC_NOTIFY_OPENEDITOR:
		{
			PEDITOR_CONTEXT context;
			PITEM_APP ptr_app;

			ptr_app = rulesfile_getappitem (notifications_getapp_id (hwnd));

			if (!ptr_app)
				break;

			context = editor_createwindow (app_frame_gethwnd (), ptr_app, 1, FALSE);

			// only "Save" decides the notification; "Close" leaves it waiting for an answer
			if (context)
			{
				editor_deletewindow (context);

				notifications_freeobject (hwnd, ptr_app);

				rulesfile_save (app_frame_gethwnd ());
			}

			r_obj_dereference (ptr_app);

			break;
		}

		case IDC_ALLOW_BTN:
		case IDC_BLOCK_BTN:
		case IDC_NEXT_BTN:
		{
			if (r_ctrl_isenabled (hwnd, ctrl_id))
				notifications_command (hwnd, ctrl_id, 0);

			break;
		}

		case IDC_KILLPROCESS_BTN:
		{
			if (notifications_killprocess (hwnd))
				r_ctrl_enable (hwnd, ctrl_id, FALSE);

			break;
		}

		case IDM_OPENRULESEDITOR:
		{
			notifications_openruleseditor (hwnd);
			break;
		}

		case IDC_NOTIFY_NEWVERSION_RULE:
		{
			HWND hmain;
			ULONG app_hash;

			if (!r_ctrl_isenabled (hwnd, ctrl_id))
				break;

			hmain = app_frame_gethwnd ();
			app_hash = notifications_getapp_id (hwnd);

			if (hmain && app_hash)
				autoruleui_addnewversion (hmain, app_hash);

			break;
		}

		case IDC_NOTIFY_NEWVERSION_OFF:
		{
			PNOTIFY_CONTEXT context;

			if (!r_ctrl_isenabled (hwnd, ctrl_id))
				break;

			r_config_setboolean (CFG_NOTIFICATIONS_NEW_VERSION, FALSE, NULL);

			r_log (LOG_LEVEL_INFO, NULL, L"app_autorule_newversion", 0, L"suggestions switched off in the alert");

			context = notifications_getcontext (hwnd);

			if (context && context->is_newversion)
			{
				context->is_newversion = FALSE;

				notifications_layout (hwnd, context);
				notifications_setposition (hwnd, FALSE);

				InvalidateRect (hwnd, NULL, TRUE);
			}

			break;
		}

		case IDM_AUTORULE_FROMAPP:
		{
			HWND hmain;
			ULONG app_hash;

			hmain = app_frame_gethwnd ();
			app_hash = notifications_getapp_id (hwnd);

			if (hmain && app_hash)
				autoruleui_add (hmain, app_hash);

			break;
		}

		case IDC_NOTIFY_MORE:
		case IDC_NOTIFY_QUEUE:
		{
			notifications_showbuttonmenu (hwnd, ctrl_id);
			break;
		}

		case IDC_NOTIFICATIONPOSITION_CENTER:
		case IDC_NOTIFICATIONPOSITION_CORNER:
		case IDC_NOTIFICATIONPOSITION_CUSTOM:
		case IDC_NOTIFICATIONVIEW_DETAILED:
		case IDC_NOTIFICATIONVIEW_COMPACT:
		{
			notifications_setview (hwnd, ctrl_id);
			break;
		}

		case IDC_NOTIFY_DETAILS:
		{
			PNOTIFY_CONTEXT context;
			RECT before = {0};
			RECT after = {0};

			context = notifications_getcontext (hwnd);

			if (!context || !context->is_compact)
				break;

			context->is_expanded = !context->is_expanded;

			r_config_setboolean (CFG_NOTIFICATIONS_EXPANDED, context->is_expanded, NULL);

			GetWindowRect (hwnd, &before);

			notifications_layout (hwnd, context);

			GetWindowRect (hwnd, &after);

			SetWindowPos (hwnd, NULL, after.left, before.bottom - r_calc_rectheight (&after), 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);

			// the buttons moved with the window's bottom: they are painted again as well, or the
			// rows of the card that were there stay visible over them
			RedrawWindow (hwnd, NULL, NULL, RDW_ERASE | RDW_INVALIDATE | RDW_FRAME | RDW_ALLCHILDREN);

			break;
		}

		case IDM_COPY:
		case IDM_SELECT_ALL:
		{
			R_STRINGREF sr = PR_STRINGREF_INIT (WC_EDIT);
			PR_STRING class_name;
			HWND hedit;

			hedit = GetFocus ();

			if (!hedit)
				break;

			class_name = r_wnd_getclassname (hedit);

			if (!class_name)
				break;

			if (r_str_isequal (&class_name->sr, &sr, TRUE))
			{
				if (ctrl_id == IDM_COPY)
				{
					r_wnd_sendmessage (hedit, 0, WM_COPY, 0, 0);
				}
				else if (ctrl_id == IDM_SELECT_ALL)
				{
					r_ctrl_setselection (hedit, 0, MAKELPARAM (0, -1));
				}
			}

			r_obj_dereference (class_name);

			break;
		}

		case IDM_COPY_ALL:
		{
			notifications_copyalldetails (hwnd);

			break;
		}

		case IDM_MANUAL: // F1, the shortcuts reach the active window
		{
			help_opencontext (HELP_CONTEXT_DIALOG, IDD_NOTIFICATION);
			break;
		}
	}
}

INT_PTR CALLBACK notifications_dlgproc (
	_In_ HWND hwnd,
	_In_ UINT msg,
	_In_ WPARAM wparam,
	_In_ LPARAM lparam
)
{
	switch (msg)
	{
		case WM_INITDIALOG:
		{
			notifications_oninitdialog (hwnd, (PITEM_LOG)lparam);
			break;
		}

		case WM_NOTIFY_GETAPPID:
		{
			PNOTIFY_CONTEXT context = notifications_getcontext (hwnd);

			SetWindowLongPtrW (hwnd, DWLP_MSGRESULT, context ? (LONG_PTR)context->app_hash : 0);

			return TRUE;
		}

		case WM_NOTIFY_SETINFO:
		{
			if (!lparam || !notifications_onsetinfo (hwnd, (PNOTIFY_INFO)lparam))
				break;

			SetWindowLongPtrW (hwnd, DWLP_MSGRESULT, TRUE);

			return TRUE;
		}

		case WM_NOTIFY_SETAPPICON:
		{
			if (!notifications_onsetappicon (hwnd, (HICON)lparam))
				break;

			SetWindowLongPtrW (hwnd, DWLP_MSGRESULT, TRUE);

			return TRUE;
		}

		case WM_NOTIFY_QUEUECHANGED:
		{
			PNOTIFY_CONTEXT context = notifications_getcontext (hwnd);

			if (context)
				notifications_updatequeue (hwnd, context);

			break;
		}

		case WM_HELP:
		{
			help_opencontext (HELP_CONTEXT_DIALOG, IDD_NOTIFICATION);

			SetWindowLongPtrW (hwnd, DWLP_MSGRESULT, TRUE);

			return TRUE;
		}

		case WM_CLOSE:
		{
			notifications_deferqueue ();
			DestroyWindow (hwnd);
			break;
		}

		case WM_NCDESTROY:
		{
			notifications_destroy (hwnd);
			break;
		}

		case WM_TIMER:
		{
			KillTimer (hwnd, wparam);

			if (wparam == NOTIFY_TIMER_FRAME_ID)
			{
				BOOL is_active = (GetActiveWindow () == hwnd);

				// Windows 10 keeps the title bar of a dark window shown without activation white
				// until its active state changes, and ignores a change before the first paint; the window
				// stays cloaked until then
				SendMessageW (hwnd, WM_NCACTIVATE, !is_active, 0);
				SendMessageW (hwnd, WM_NCACTIVATE, is_active, 0);

				DwmSetWindowAttribute (hwnd, DWMWA_CLOAK, &(BOOL){ FALSE }, sizeof (BOOL));

				break;
			}

			if (wparam != NOTIFY_TIMER_SAFETY_ID)
				break;

			r_ctrl_enable (hwnd, IDC_KILLPROCESS_BTN, TRUE);
			r_ctrl_enable (hwnd, IDC_ALLOW_BTN, TRUE);
			r_ctrl_enable (hwnd, IDC_BLOCK_BTN, TRUE);
			r_ctrl_enable (hwnd, IDC_NEXT_BTN, TRUE);
			r_ctrl_enable (hwnd, IDC_NOTIFY_MORE, TRUE);
			r_ctrl_enable (hwnd, IDC_NOTIFY_NEWVERSION_RULE, TRUE);
			r_ctrl_enable (hwnd, IDC_NOTIFY_NEWVERSION_OFF, TRUE);

			break;
		}

		case WM_DPICHANGED:
		{
			PNOTIFY_CONTEXT context = notifications_getcontext (hwnd);

			r_wnd_message_dpichanged (hwnd, wparam, lparam);

			if (context)
				notifications_initialize (context, LOWORD (wparam));

			notifications_refresh (hwnd);

			break;
		}

		case WM_SETTINGCHANGE:
		{
			r_wnd_message_settingchange (hwnd, wparam, lparam);
			break;
		}

		case WM_PAINT:
		{
			PNOTIFY_CONTEXT context;
			PAINTSTRUCT ps;
			HDC hdc;

			hdc = BeginPaint (hwnd, &ps);

			if (!hdc)
				break;

			context = notifications_getcontext (hwnd);

			if (context)
			{
				notifications_paint (hwnd, hdc, context);
			}
			else
			{
				r_dc_drawwindow (hdc, hwnd);
			}

			EndPaint (hwnd, &ps);

			break;
		}

		case WM_ERASEBKGND:
		{
			// WM_PAINT draws the whole window
			SetWindowLongPtrW (hwnd, DWLP_MSGRESULT, TRUE);
			return TRUE;
		}

		case WM_SETCURSOR:
		{
			if (GetDlgCtrlID ((HWND)wparam) == IDC_FILE_TEXT)
			{
				SetCursor (LoadCursorW (NULL, IDC_HAND));

				SetWindowLongPtrW (hwnd, DWLP_MSGRESULT, TRUE);

				return TRUE;
			}

			break;
		}

		case WM_LBUTTONDOWN:
		{
			r_wnd_sendmessage (hwnd, 0, WM_SYSCOMMAND, SC_MOVE | HTCAPTION, 0);
			break;
		}

		case WM_CONTEXTMENU:
		{
			notifications_oncontextmenu (hwnd, (HWND)wparam);
			break;
		}

		case WM_ENTERSIZEMOVE:
		case WM_EXITSIZEMOVE:
		case WM_CAPTURECHANGED:
		{
			LONG_PTR ex_style = r_wnd_getstyle (hwnd, GWL_EXSTYLE);

			if (!(ex_style & WS_EX_LAYERED))
				r_wnd_setstyle (hwnd, WS_EX_LAYERED, WS_EX_LAYERED, GWL_EXSTYLE);

			SetLayeredWindowAttributes (hwnd, 0, (msg == WM_ENTERSIZEMOVE) ? 150 : 255, LWA_ALPHA);
			SetCursor (LoadCursorW (NULL, (msg == WM_ENTERSIZEMOVE) ? IDC_SIZEALL : IDC_ARROW));

			// a click on the title bar enters the move loop as well, only a real move counts
			if (msg == WM_ENTERSIZEMOVE || msg == WM_EXITSIZEMOVE)
			{
				PNOTIFY_CONTEXT context = notifications_getcontext (hwnd);
				RECT rect;

				if (context && GetWindowRect (hwnd, &rect))
				{
					if (msg == WM_ENTERSIZEMOVE)
					{
						context->move_rect = rect;
					}
					else if (!EqualRect (&rect, &context->move_rect))
					{
						context->is_moved = TRUE;

						r_config_setlong (CFG_NOTIFICATIONS_CUSTOM_LEFT, rect.left, NULL);
						r_config_setlong (CFG_NOTIFICATIONS_CUSTOM_TOP, rect.top, NULL);
					}
				}
			}

			break;
		}

		case WM_NOTIFY:
		{
			LPNMHDR nmlp = (LPNMHDR)lparam;

			if (nmlp->code == BCN_DROPDOWN)
			{
				notifications_showbuttonmenu (hwnd, (INT)(INT_PTR)nmlp->idFrom);
			}
			else if (nmlp->code == TTN_GETDISPINFO)
			{
				notifications_gettooltip (hwnd, (LPNMTTDISPINFOW)lparam);
			}

			break;
		}

		case WM_COMMAND:
		{
			notifications_oncommand (hwnd, LOWORD (wparam));
			break;
		}
	}

	return FALSE;
}
