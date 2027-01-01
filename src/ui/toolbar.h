// Copyright (c) 2027 Bolle - https://github.com/Bolle1987
// simplewall: Copyright (c) 2016-2026 Henry++

#pragma once

#include "lib/routine.h"
#include "core/model.h"

// Keep these indices in the order of toolbar_ids in imagelists_init. Its assertion checks the count.
typedef enum ENUM_TOOLBAR_IMAGE
{
	TOOLBAR_IMAGE_SHIELD_ENABLE = 0,
	TOOLBAR_IMAGE_SHIELD_DISABLE,
	TOOLBAR_IMAGE_OPTIONS,
	TOOLBAR_IMAGE_NOTIFICATIONS,
	TOOLBAR_IMAGE_NOTIFICATIONS_OFF,
	TOOLBAR_IMAGE_NOTIFICATIONS_MUTE,
	TOOLBAR_IMAGE_NOTIFICATIONS_FULLSCREEN,
	TOOLBAR_IMAGE_NOTIFICATIONS_FULLSCREEN_MUTE,
	TOOLBAR_IMAGE_FILELOG_ON,
	TOOLBAR_IMAGE_FILELOG_OFF,
	TOOLBAR_IMAGE_DONATE,
	TOOLBAR_IMAGE_LOCKDOWN_NORMAL, // + ENUM_LOCKDOWN_MODE, one image per mode
	TOOLBAR_IMAGE_LOCKDOWN_RESTRICTED,
	TOOLBAR_IMAGE_LOCKDOWN_INBOUND,
	TOOLBAR_IMAGE_LOCKDOWN_OUTBOUND,
	TOOLBAR_IMAGE_LOCKDOWN_ALL,
	TOOLBAR_IMAGE_COUNT,
} ENUM_TOOLBAR_IMAGE;

// the gaps between the four blocks above the middle tab group, and one more before the first block
#define TOOLBAR_MIDDLEGAPS 3
#define TOOLBAR_GAPS (TOOLBAR_MIDDLEGAPS + 1)

#define SEARCH_MINWIDTH 120 // logical pixels

LPCWSTR toolbar_getstateaction (
	_In_ ENUM_INSTALL_TYPE install_type
);

HBITMAP toolbar_getstatebitmap (
	_In_ ENUM_INSTALL_TYPE install_type
);

LONG toolbar_getstateicon (
	_In_ ENUM_INSTALL_TYPE install_type
);

LPCWSTR toolbar_getstatelocale (
	_In_ ENUM_INSTALL_TYPE install_type
);

VOID toolbar_showbusy (
	_In_opt_ HWND hwnd
);

// WM_MODEL_FILTERS and WM_MODEL_NETEVENTS (messages.h) on the ui thread
VOID toolbar_onmodelevent (
	_In_ HWND hwnd,
	_In_ UINT msg,
	_In_ ULONG_PTR change,
	_In_ ULONG_PTR id
);

VOID toolbar_status_startpolling (
	_In_ HWND hwnd
);

BOOLEAN toolbar_status_ontimer (
	_In_ HWND hwnd,
	_In_ ULONG_PTR timer_id
);

VOID toolbar_status_queuerefresh (
	_In_ HWND hwnd
);

VOID toolbar_setinterfacestate (
	_In_ HWND hwnd,
	_In_ LONG dpi_value
);

VOID toolbar_settrayicon (
	_In_ HWND hwnd,
	_In_ ENUM_INSTALL_TYPE install_type
);

VOID toolbar_createtrayicon (
	_In_ HWND hwnd
);

VOID toolbar_init (
	_In_ HWND hwnd,
	_In_ LONG dpi_value
);

VOID toolbar_resize (
	_In_ HWND hwnd,
	_In_ LONG dpi_value
);

VOID toolbar_setlogstate (
	_In_ BOOLEAN is_enabled
);

VOID toolbar_setnotifystate (
	_In_ BOOLEAN is_enabled
);

VOID toolbar_beginmenu ();

VOID toolbar_endmenu (
	_In_ INT command_id
);

VOID toolbar_setlockdownstate ();

VOID toolbar_setfont ();

VOID toolbar_setcaptions ();

VOID toolbar_setswitchwidth ();

VOID toolbar_refreshstatus (
	_In_ HWND hwnd
);

BOOLEAN toolbar_gettabgroup (
	_In_ HWND hwnd,
	_In_ INT group,
	_In_ HWND hwnd_to,
	_Out_ PINT first_tab,
	_Out_ PINT last_tab
);

BOOLEAN toolbar_gettabrect (
	_In_ HWND hwnd,
	_In_ INT index,
	_In_ HWND hwnd_to,
	_Out_ PRECT rect
);

VOID toolbar_getgaps (
	_In_ LONG dpi_value,
	_Out_ PLONG gap_preferred,
	_Out_ PLONG gap_floor
);

LONG toolbar_sharerest (
	_In_ LONG rest,
	_In_ INT index,
	_In_ INT parts
);

LONG toolbar_getswitchminwidth ();

INT toolbar_getmiddlegaps ();

LONG toolbar_getblockswidth ();
