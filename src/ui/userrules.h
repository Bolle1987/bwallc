// Copyright (c) 2027 Bolle - https://github.com/Bolle1987

#pragma once

#include "lib/routine.h"

#define USERRULES_VIEW_COMBINED 0
#define USERRULES_VIEW_SEPARATE 1
#define USERRULES_VIEW_STATUS 2
#define USERRULES_VIEW_COUNT 3

// The context of a path rule's row in IDC_RULES_CUSTOM: the rule id with this bit. The rows of
// address rules carry their index in g_rules_list, which never gets there, and the lookups by index
// check the bounds (rulesfile_getrulebyid), so code for address rules passes these rows by.
#define USERRULES_PATHROW 0x80000000UL

// the images of address rules have the indices of the rule tabs
#define USERRULES_IMAGE_ADDRESS_ALLOW 0
#define USERRULES_IMAGE_ADDRESS_BLOCK 1
#define USERRULES_IMAGE_PATH_ALLOW 2
#define USERRULES_IMAGE_PATH_BLOCK 3
#define USERRULES_IMAGE_COUNT 4

// the rule tabs have the groups 0 to 4 (tabs.c); 0 to 2 are the ones of the other views
#define USERRULES_GROUP_TOP 3
#define USERRULES_GROUP_BOTTOM 4

INT userrules_getview ();

BOOLEAN userrules_ispathfirst ();

BOOLEAN userrules_islistview (
	_In_ INT listview_id
);

INT userrules_getotherlist (
	_In_ INT listview_id
);

BOOLEAN userrules_ispathrow (
	_In_ ULONG_PTR id_code
);

INT userrules_getpathlist ();

BOOLEAN userrules_isshownwith (
	_In_ INT listview_id,
	_In_ INT current_id
);

INT userrules_getgroup (
	_In_ BOOLEAN is_path,
	_In_ BOOLEAN is_enabled
);

VOID userrules_getviewname (
	_In_ INT view,
	_Out_writes_ (buffer_size) LPWSTR buffer,
	_In_ ULONG_PTR buffer_size
);

VOID userrules_init (
	_In_ HWND hwnd
);

VOID userrules_destroy (
	_In_ HWND hwnd
);

VOID userrules_layout (
	_In_ HWND hwnd
);

// the least height of the page that holds lists of list_height: in the view "Separate" both title
// rows, the bar and two lists, otherwise one list
LONG userrules_getminpageheight (
	_In_ HWND hwnd,
	_In_ LONG list_height
);

VOID userrules_update (
	_In_ HWND hwnd
);

VOID userrules_refreshgroups (
	_In_ HWND hwnd
);

VOID userrules_showtab (
	_In_ HWND hwnd
);

VOID userrules_setview (
	_In_ HWND hwnd,
	_In_ INT view
);

VOID userrules_setpathfirst (
	_In_ HWND hwnd,
	_In_ BOOLEAN is_pathfirst
);

INT userrules_settarget (
	_In_ HWND hwnd,
	_In_ INT listview_id
);

VOID userrules_onsetfocus (
	_In_ HWND hwnd,
	_In_ INT listview_id
);

BOOLEAN userrules_onkeydown (
	_In_ HWND hwnd,
	_In_ INT listview_id,
	_In_ WORD key
);

VOID userrules_addmenu (
	_In_ HMENU hmenu
);

VOID userrules_checkmenu (
	_In_ HMENU hmenu
);
