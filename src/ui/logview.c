// Copyright (c) 2027 Bolle - https://github.com/Bolle1987
// simplewall: Copyright (c) 2016-2026 Henry++

#include "lib/routine.h"
#include "ui/logview.h"
#include "res/resource.h"
#include "app/messages.h"
#include "core/appinfo.h"
#include "core/config_keys.h"
#include "core/events.h"
#include "core/logfile.h"
#include "core/model.h"
#include "core/netaddr.h"
#include "core/rulesfile.h"
#include "core/state.h"
#include "ui/listview.h"
#include "ui/workitems.h"

// The log workers only collect events here and post WM_MODEL_LOG (coalesced, events.c); the ui
// thread arms a timer on it and moves them into the list every LOG_UI_FLUSH_MSEC as one bundle. The
// list cannot show more than MAP_CACHE_MAX rows, so only the newest entries fit in the buffer.
// Workers write eligible events to the CSV log directly, not through this buffer.
//
// g_log_table holds every entry that is in the list or waiting here. The buffer is guarded by
// lock_loglist, like g_log_table.
#define LOG_PENDING_MAX MAP_CACHE_MAX

static PITEM_LOG s_log_pending_items[LOG_PENDING_MAX] = {0};
static ULONG s_log_pending_hashes[LOG_PENDING_MAX] = {0};
static ULONG s_log_pending_head = 0;
static ULONG s_log_pending_count = 0;

// not guarded by the lock: whether TIMERID_LOG_FLUSH is armed, and whether the next flush has
// to repaint the list even without new rows (the resolver filled in a host name)
static volatile LONG s_log_flush_armed = 0;
static volatile LONG s_log_redraw_pending = 0;

typedef struct APP_LOG_TRIM_ITEM
{
	LONG log_id;
	INT item_id;
	ULONG log_hash;
} APP_LOG_TRIM_ITEM, *PAPP_LOG_TRIM_ITEM;

static INT __cdecl logview_trimitem_compareage (
	_In_ const void *item1,
	_In_ const void *item2
)
{
	LONG log_id1, log_id2;

	log_id1 = ((PAPP_LOG_TRIM_ITEM)item1)->log_id;
	log_id2 = ((PAPP_LOG_TRIM_ITEM)item2)->log_id;

	return (log_id1 < log_id2) ? -1 : (log_id1 > log_id2) ? 1 : 0; // oldest first
}

static INT __cdecl logview_trimitem_comparerow (
	_In_ const void *item1,
	_In_ const void *item2
)
{
	INT item_id1, item_id2;

	item_id1 = ((PAPP_LOG_TRIM_ITEM)item1)->item_id;
	item_id2 = ((PAPP_LOG_TRIM_ITEM)item2)->item_id;

	return (item_id1 > item_id2) ? -1 : (item_id1 < item_id2) ? 1 : 0; // bottom row first
}

// Called with lock_loglist held exclusively.
static VOID logview_clearpending ()
{
	ULONG index;

	for (ULONG i = 0; i < s_log_pending_count; i++)
	{
		index = (s_log_pending_head + i) % LOG_PENDING_MAX;

		r_obj_dereference (s_log_pending_items[index]);

		s_log_pending_items[index] = NULL;
	}

	s_log_pending_head = 0;
	s_log_pending_count = 0;
}

// removes the trim_count oldest rows by log_id; depending on the sort order the bottom row can be the
// newest
static VOID logview_trimlist (
	_In_ HWND hwnd,
	_In_ INT trim_count
)
{
	PAPP_LOG_TRIM_ITEM items;
	PITEM_LOG ptr_log;
	INT item_count;

	item_count = r_listview_getitemcount (hwnd, IDC_LOG);

	if (trim_count <= 0 || item_count <= 0)
		return;

	if (trim_count > item_count)
		trim_count = item_count;

	items = r_mem_allocate (sizeof (APP_LOG_TRIM_ITEM) * item_count);

	if (!items)
		return;

	for (INT i = 0; i < item_count; i++)
	{
		items[i].item_id = i;
		items[i].log_hash = (ULONG)listview_getitemcontext (hwnd, IDC_LOG, i);
		items[i].log_id = 0; // a row without its entry goes first

		ptr_log = rulesfile_getlogitem (items[i].log_hash);

		if (ptr_log)
		{
			items[i].log_id = _InterlockedCompareExchange (&ptr_log->log_id, 0, 0);

			r_obj_dereference (ptr_log);
		}
	}

	if (trim_count < item_count)
	{
		qsort (items, item_count, sizeof (APP_LOG_TRIM_ITEM), &logview_trimitem_compareage);

		// from the bottom up, so the row ids still to be deleted stay valid
		qsort (items, trim_count, sizeof (APP_LOG_TRIM_ITEM), &logview_trimitem_comparerow);

		for (INT i = 0; i < trim_count; i++)
			r_listview_deleteitem (hwnd, IDC_LOG, items[i].item_id);
	}
	else
	{
		r_listview_deleteallitems (hwnd, IDC_LOG);
	}

	r_queuedlock_acquireexclusive (&lock_loglist);

	for (INT i = 0; i < trim_count; i++)
	{
		if (items[i].log_hash)
			r_obj_removehashtableitem (g_log_table, items[i].log_hash);
	}

	r_queuedlock_releaseexclusive (&lock_loglist);

	r_mem_free (items);
}

// the apps list asks for icon and signature only for its own entries. Only a program whose entry
// would carry the path hash: a package (SID) or a service (service hash) is left to its entry, so a
// later entry does not take over information of another type
static VOID logview_queuefileinformation (
	_In_ PITEM_LOG ptr_log
)
{
	PITEM_APP_INFO ptr_app_info;

	if (!ptr_log->app_hash || r_obj_isstringempty (ptr_log->path))
		return;

	if (ptr_log->app_hash != r_str_gethash2 (&ptr_log->path->sr, TRUE) || !appinfo_isvalidbinary (ptr_log->path))
		return;

	ptr_app_info = appinfo_getbyhash (ptr_log->app_hash);

	if (ptr_app_info)
	{
		r_obj_dereference (ptr_app_info);
		return;
	}

	// the type an entry of that path gets (rulesfile_addapplication_ex)
	workitems_getfileinformation (ptr_log->path, ptr_log->app_hash, appinfo_isnetworkpath (ptr_log->path) ? DATA_APP_NETWORK : DATA_APP_REGULAR);
}

// Ui thread only (TIMERID_LOG_FLUSH).
static VOID logview_flush (
	_In_ HWND hwnd
)
{
	PITEM_LOG items[LOG_PENDING_MAX];
	ULONG hashes[LOG_PENDING_MAX];
	HWND hlog;
	ULONG count, index;
	INT item_count;
	BOOLEAN is_redraw, is_visible;

	KillTimer (hwnd, TIMERID_LOG_FLUSH);

	// before the buffer is taken: an event collected from here on arms the timer again, so none
	// is left waiting without a flush to come
	_InterlockedExchange (&s_log_flush_armed, 0);

	is_redraw = (_InterlockedExchange (&s_log_redraw_pending, 0) != 0);

	r_queuedlock_acquireexclusive (&lock_loglist);

	count = s_log_pending_count;

	for (ULONG i = 0; i < count; i++)
	{
		index = (s_log_pending_head + i) % LOG_PENDING_MAX;

		items[i] = s_log_pending_items[index]; // the buffer's reference moves to items[]
		hashes[i] = s_log_pending_hashes[index];

		s_log_pending_items[index] = NULL;
	}

	s_log_pending_head = 0;
	s_log_pending_count = 0;

	r_queuedlock_releaseexclusive (&lock_loglist);

	if (is_redraw)
		listview_refreshhosts (hwnd, IDC_LOG);

	if (!count)
		return;

	hlog = GetDlgItem (hwnd, IDC_LOG);

	// WM_SETREDRAW TRUE also sets WS_VISIBLE, so only a list that is shown right now (the
	// filter log tab is in front) may be switched off and on again; a hidden one does not
	// paint anyway
	is_visible = hlog && ((r_wnd_getstyle (hlog, GWL_STYLE) & WS_VISIBLE) != 0);

	if (is_visible)
		SendMessageW (hlog, WM_SETREDRAW, FALSE, 0);

	item_count = r_listview_getitemcount (hwnd, IDC_LOG);

	if (item_count + (INT)count > MAP_CACHE_MAX)
		logview_trimlist (hwnd, item_count + (INT)count - MAP_CACHE_MAX);

	for (ULONG i = 0; i < count; i++)
	{
		listview_addlogitem (hwnd, items[i], hashes[i]);

		logview_queuefileinformation (items[i]);

		workitems_queueresolver (IDC_LOG, hashes[i], items[i]);

		r_obj_dereference (items[i]);
	}

	if (is_visible)
	{
		SendMessageW (hlog, WM_SETREDRAW, TRUE, 0);

		InvalidateRect (hlog, NULL, FALSE);
	}

	listview_updateby_id (hwnd, IDC_LOG, 0);
}

// ui thread (WM_MODEL_LOG)
static VOID logview_queueflush (
	_In_ HWND hwnd,
	_In_ BOOLEAN is_redraw
)
{
	if (is_redraw)
		_InterlockedExchange (&s_log_redraw_pending, 1);

	// only the first request after a flush arms the timer: re-arming it with every event would
	// push the flush out for as long as the burst lasts
	if (_InterlockedCompareExchange (&s_log_flush_armed, 1, 0) != 0)
		return;

	if (!SetTimer (hwnd, TIMERID_LOG_FLUSH, LOG_UI_FLUSH_MSEC, NULL))
		_InterlockedExchange (&s_log_flush_armed, 0); // the next event tries again
}

VOID logview_onmodelevent (
	_In_ HWND hwnd,
	_In_ ULONG_PTR change
)
{
	// taken: an event or a resolved name from here on posts again
	events_acknowledge (WM_MODEL_LOG, change);

	if (change == MODEL_CHANGE_ADDED || change == MODEL_CHANGE_REDRAW)
		logview_queueflush (hwnd, change == MODEL_CHANGE_REDRAW);
}

BOOLEAN logview_ontimer (
	_In_ HWND hwnd,
	_In_ ULONG_PTR timer_id
)
{
	if (timer_id != TIMERID_LOG_FLUSH)
		return FALSE;

	logview_flush (hwnd);

	return TRUE;
}

VOID logview_clear (
	_In_ HWND hwnd
)
{
	_InterlockedExchange (&config.log_id, 0);

	r_listview_deleteallitems (hwnd, IDC_LOG);

	listview_resize (hwnd, IDC_LOG);

	r_queuedlock_acquireexclusive (&lock_loglist);
	logview_clearpending ();
	r_obj_clearhashtable (g_log_table);
	r_queuedlock_releaseexclusive (&lock_loglist);
}

VOID logview_resetemptytext (
	_In_ HWND hwnd
)
{
	listview_resetemptytext (hwnd, IDC_LOG);
}

VOID logview_write (
	_In_ PITEM_LOG ptr_log
)
{
	PITEM_LOG ptr_dropped = NULL;
	ULONG index, log_hash;

	log_hash = logfile_gethash (ptr_log);

	if (!log_hash)
		return;

	// Duplicate check and insert in one exclusive section: this runs on up to six log workers
	// at once, so a separate "is it already there?" query would be stale by the time the
	// insert happens and the same event could be added (and drawn) twice.
	r_queuedlock_acquireexclusive (&lock_loglist);

	if (r_obj_findhashtable (g_log_table, log_hash))
	{
		r_queuedlock_releaseexclusive (&lock_loglist);

		return;
	}

	// a full buffer keeps the newest events: the oldest waiting one would be trimmed from the
	// list right away anyway
	if (s_log_pending_count == LOG_PENDING_MAX)
	{
		index = s_log_pending_head;

		r_obj_removehashtableitem (g_log_table, s_log_pending_hashes[index]);

		ptr_dropped = s_log_pending_items[index];

		s_log_pending_items[index] = NULL;
		s_log_pending_head = (s_log_pending_head + 1) % LOG_PENDING_MAX;
		s_log_pending_count -= 1;
	}

	r_obj_addhashtablepointer (g_log_table, log_hash, r_obj_reference (ptr_log));

	index = (s_log_pending_head + s_log_pending_count) % LOG_PENDING_MAX;

	s_log_pending_items[index] = r_obj_reference (ptr_log);
	s_log_pending_hashes[index] = log_hash;
	s_log_pending_count += 1;

	r_queuedlock_releaseexclusive (&lock_loglist);

	if (ptr_dropped)
		r_obj_dereference (ptr_dropped);

	// after the insert, so the flush this brings about takes the event along
	events_post_once (WM_MODEL_LOG, MODEL_CHANGE_ADDED);
}

// at most one per app in NOTIFY_CONNECT_INTERVAL; six log workers may get here at once for the same
// app, and the compare-exchange lets only one of them through
VOID logview_notifyconnect (
	_In_opt_ HWND hwnd,
	_In_ PITEM_APP ptr_app,
	_In_ PITEM_LOG ptr_log
)
{
	WCHAR title[0x100];
	PR_STRING display_name, address, text;
	LONG64 current_time, last_time;
	ULONG icon_id = NIIF_INFO;

	if (!hwnd || !ptr_app->is_notifyonconnect || ptr_app->type == DATA_APP_SERVICE)
		return;

	if (!r_config_getboolean (CFG_NOTIFICATIONS_ENABLED, TRUE, NULL))
		return;

	current_time = r_unixtime_now ();
	last_time = _InterlockedCompareExchange64 (&ptr_app->last_connectnotify, 0, 0);

	if (last_time && (current_time - last_time) < NOTIFY_CONNECT_INTERVAL)
		return;

	if (_InterlockedCompareExchange64 (&ptr_app->last_connectnotify, current_time, last_time) != last_time)
		return;

	if (!r_config_getboolean (CFG_NOTIFICATIONS_SOUND, TRUE, NULL))
		icon_id |= NIIF_NOSOUND;

	display_name = appinfo_getdisplayname (ptr_app);

	r_str_printf (title, RTL_NUMBER_OF (title), L"%s - %s", r_app_getname (), r_obj_getstringordefault (display_name, L"<noname>"));

	address = netaddr_formataddress (ptr_log->af, ptr_log->protocol, &ptr_log->remote_addr, ptr_log->remote_port, 0);

	text = r_format_string (
		L"%s: %s%s%s%s",
		r_locale_getstring (IDS_NOTIFYONCONNECT_TEXT),
		r_obj_getstringordefault (address, L"?"),
		ptr_log->protocol_str ? L" (" : L"",
		ptr_log->protocol_str ? ptr_log->protocol_str->buffer : L"",
		ptr_log->protocol_str ? L")" : L""
	);

	r_tray_popup (hwnd, &GUID_TrayIcon, icon_id, title, text->buffer);

	r_log_v (LOG_LEVEL_INFO, NULL, TEXT (__FUNCTION__), 0, L"%s | %s", title, text->buffer);

	r_obj_dereference (text);

	if (address)
		r_obj_dereference (address);

	if (display_name)
		r_obj_dereference (display_name);
}
