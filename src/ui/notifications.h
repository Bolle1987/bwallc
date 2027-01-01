// Copyright (c) 2027 Bolle - https://github.com/Bolle1987
// simplewall: Copyright (c) 2016-2026 Henry++

#pragma once

#include "lib/routine.h"
#include "core/model.h"

// NOTIFY_CONTEXT is allocated in WM_INITDIALOG and freed in WM_NCDESTROY on the window's own
// thread, but the resolver workqueue (workitems.c, workitems_notifyinformation) needs it from a
// worker thread. notifications_getapp_id and notifications_setapp_icon therefore go through the window
// (WM_NOTIFY_GETAPPID, WM_NOTIFY_SETAPPICON in messages.h), so the block cannot be freed
// underneath them.

// A log worker queues an alert in ptr_app->notification and posts WM_NOTIFICATION with the app
// hash (notifications_addobject). The UI thread looks the entry up again and opens or updates
// the window (notifications_onqueued); while lock_notify is busy it retries on a timer.
#define NOTIFY_RETRY_MSEC 250

// The alert window, its context and lock_notify belong to the ui thread. The data layer drops
// a queued alert with rulesfile_freeappnotification, which posts WM_MODEL_NOTIFICATIONS; the
// window follows in notifications_onmodelevent. notifications_freeobject is for the ui thread.

#define NOTIFY_POSITION_CENTER 0
#define NOTIFY_POSITION_CORNER 1
#define NOTIFY_POSITION_CUSTOM 2

#define NOTIFY_QUEUE_MENU_MAX 25

typedef struct NOTIFY_CONTEXT
{
	HWND hwnd;

	HICON hico_allow;
	HICON hico_block;
	HICON hico_cross;
	HICON hico_next;
	HICON hico_warning;
	HICON hico_newversion;

	HFONT hfont_title;
	HFONT hfont_link;
	HFONT hfont_text;

	HICON hicon;

	// client pixels (notifications_layout)
	RECT status_rect;
	RECT queue_rect;
	RECT icon_rect;
	RECT blocked_rect;
	RECT summary_rect[2];
	RECT hint_rect;
	RECT card_rect;
	LONG card_line_y; // 0: none
	LONG band_y;
	PR_STRING summary_address;
	PR_STRING summary_meta;

	ULONG app_hash;
	ULONG info_generation; // counts the alerts shown, workitems_notifyinformation hands it back

	// the apps of the counter's menu, by the index of their entry (IDX_NOTIFY_QUEUE + index)
	ULONG queue_apps[NOTIFY_QUEUE_MENU_MAX];
	ULONG queue_count;

	BOOLEAN is_compact;
	BOOLEAN is_expanded;
	BOOLEAN is_filechanged;
	BOOLEAN is_newversion;
	BOOLEAN is_moved;
	RECT move_rect; // the window before a drag (WM_ENTERSIZEMOVE), to tell a drag from a click
} NOTIFY_CONTEXT, *PNOTIFY_CONTEXT;

// a field left NULL is not changed, the icon only with is_icon
typedef struct NOTIFY_INFO
{
	ULONG app_hash;
	ULONG generation;
	HICON hicon;
	LPCWSTR signature;
	LPCWSTR address;
	LPCWSTR host;
	BOOLEAN is_icon;
} NOTIFY_INFO, *PNOTIFY_INFO;

_Ret_maybenull_
HWND notifications_getwindow (
	_In_opt_ PITEM_LOG ptr_log
);

_Ret_maybenull_
PNOTIFY_CONTEXT notifications_getcontext (
	_In_ HWND hwnd
);

VOID notifications_setcontext (
	_In_ HWND hwnd,
	_Inout_opt_ PNOTIFY_CONTEXT context
);

BOOLEAN notifications_command (
	_In_ HWND hwnd,
	_In_ INT button_id,
	_In_opt_ LONG64 seconds
);

BOOLEAN notifications_addobject (
	_In_ HWND hwnd,
	_In_ PITEM_LOG ptr_log,
	_Inout_ PITEM_APP ptr_app
);

VOID notifications_onqueued (
	_In_ HWND hmain,
	_In_ ULONG app_hash
);

BOOLEAN notifications_ontimer (
	_In_ HWND hmain,
	_In_ WPARAM timer_id
);

VOID notifications_freeobject (
	_In_opt_ HWND hwnd,
	_Inout_ PITEM_APP ptr_app
);

VOID notifications_onmodelevent (
	_In_ ULONG_PTR change,
	_In_ ULONG app_hash
);

_Ret_maybenull_
PITEM_LOG notifications_getobject (
	_In_ ULONG app_hash
);

_Success_ (return != 0)
ULONG notifications_getapp_id (
	_In_ HWND hwnd
);

_Success_ (return != 0)
ULONG notifications_getnextapp_id (
	_In_ HWND hwnd
);

VOID notifications_setapp_icon (
	_In_ HWND hwnd,
	_In_opt_ HICON hicon
);

VOID notifications_setapp_id (
	_In_ HWND hwnd,
	_In_opt_ ULONG app_hash
);

VOID notifications_show (
	_In_ HWND hwnd,
	_In_ PITEM_LOG ptr_log
);

VOID notifications_copyalldetails (
	_In_ HWND hwnd
);

_Ret_maybenull_
PR_STRING notifications_getsoundpath (_In_ PR_STRING (*lookup) (VOID));

VOID notifications_playsound ();

VOID notifications_queueinfo (
	_In_ HWND hwnd,
	_In_ PITEM_LOG ptr_log,
	_In_ ULONG generation
);

VOID notifications_refresh (
	_In_ HWND hwnd
);

VOID notifications_setposition (
	_In_ HWND hwnd,
	_In_ BOOLEAN is_forced
);

VOID notifications_settimeout (
	_In_ HWND hwnd
);

VOID notifications_initialize (
	_Inout_ PNOTIFY_CONTEXT context,
	_In_ LONG dpi_value
);

VOID notifications_destroy (
	_In_ HWND hwnd
);

INT_PTR CALLBACK notifications_dlgproc (
	_In_ HWND hwnd,
	_In_ UINT msg,
	_In_ WPARAM wparam,
	_In_ LPARAM lparam
);
