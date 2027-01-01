// Copyright (c) 2027 Bolle - https://github.com/Bolle1987
// simplewall: Copyright (c) 2021-2026 Henry++

#pragma once

#include "lib/routine.h"
#include "res/resource.h"
#include "core/model.h"

typedef char BWALLC_ASSERT_MENU_ID_RANGES_ORDERED[(
	IDX_TIMER > IDX_LANGUAGE &&
	IDX_SNOOZE > IDX_TIMER &&
	IDX_SEARCHSERVICE > IDX_SNOOZE &&
	IDX_SEARCHSERVICE + SEARCHSERVICE_MAX <= IDX_RULES_SPECIAL &&
	IDX_RULES_SPECIAL > IDX_TIMER &&
	IDX_COLUMN - IDX_RULES_SPECIAL >= 1000) ? 1 : -1];

// A rule entry of the rules menu is IDX_RULES_SPECIAL + its slot in that menu, not its position
// in g_rules_list: with the blocklist rules that list grows past IDX_COLUMN, and a column entry of
// the header menu would switch a rule. The last two slots are the address entries of the alert.
#define RULES_MENU_MAX (IDX_COLUMN - IDX_RULES_SPECIAL - 2)
#define IDX_RULES_ADDRESS_ALLOW (IDX_RULES_SPECIAL + RULES_MENU_MAX)
#define IDX_RULES_ADDRESS_BLOCK (IDX_RULES_ADDRESS_ALLOW + 1)

// Menu positions that core/model.h does not define. Popups have no command id and go by position:
// inserting or reordering an entry in res/resource.rc silently relabels the wrong item.
#ifndef MENUBAR_EDIT_MENU
#define MENUBAR_EDIT_MENU 1 // position of the "Edit" popup in the main menu bar (res/resource.rc)
#endif

#ifndef MENUBAR_HELP_MENU
#define MENUBAR_HELP_MENU 4 // position of the "Help" popup in the main menu bar (res/resource.rc)
#endif

VOID menus_refreshsettings (
	_In_ HWND hwnd
);

VOID menus_initialize (
	_In_ HWND hwnd
);

VOID menus_localizeshortcuts (
	_In_ HWND hwnd
);

VOID menus_localize (
	_In_ HWND hwnd
);

// is_apprule adds "Create path rule from this..." to "Rules"
VOID menus_generate_appmenu (
	_In_ HMENU hmenu,
	_In_opt_ HMENU hsubmenu_rules,
	_In_opt_ HMENU hsubmenu_timers,
	_In_ ULONG app_hash,
	_In_ BOOLEAN is_apprule
);

VOID menus_generate_createrulemenuitem (
	_In_ HMENU hsubmenu
);

VOID menus_generate_rulescontrol (
	_In_ HMENU hsubmenu,
	_In_ ULONG app_hash
);

_Success_ (return)
BOOLEAN menus_getruleindex (
	_In_ INT ctrl_id,
	_Out_ PULONG_PTR index_ptr
);

VOID menus_generate_timerscontrol (
	_In_ HMENU hsubmenu,
	_In_ ULONG app_hash
);

BOOLEAN menus_tabcontextmenu (
	_In_ HWND hwnd,
	_In_ HWND htab,
	_In_ INT listview_id,
	_In_ PPOINT point
);

VOID menus_checktabsmenu (
	_In_ HMENU hmenu
);

VOID menus_checkstartupmenu (
	_In_ HMENU hmenu
);

VOID menus_tabsmenu (
	_In_ HWND hwnd,
	_In_ HWND htab,
	_In_ PPOINT point
);

VOID menus_filelogmenu (
	_In_ HWND hwnd
);

VOID menus_toolbarrowmenu (
	_In_ HWND hwnd,
	_In_ HWND htoolbar,
	_In_ PPOINT point
);

VOID menus_notifymenu (
	_In_ HWND hwnd
);

VOID menus_menutip_select (
	_In_ HWND hwnd,
	_In_ WPARAM wparam,
	_In_ LPARAM lparam
);

VOID menus_menutip_hide (
	_In_ HWND hwnd
);

BOOLEAN menus_menutip_ontimer (
	_In_ HWND hwnd,
	_In_ WPARAM timer_id
);

// point: NULL for the cursor
VOID menus_contextmenu (
	_In_ HWND hwnd,
	_In_ LPNMITEMACTIVATE lpnmlv,
	_In_opt_ LPPOINT point
);

// The list sends no NM_RCLICK for a group header or for the keyboard, only WM_CONTEXTMENU; the
// context menu key or Shift+F10 opens the menu of the selected row (r_listview_getkeyboardmenuitem).
// FALSE when the point is on no header.
BOOLEAN menus_groupcontextmenu (
	_In_ HWND hwnd,
	_In_ HWND hlistview,
	_In_ LPARAM lparam
);

INT menus_getcolumnslistview ();

VOID menus_contextmenu_columns (
	_In_ HWND hwnd,
	_In_ LPNMHDR nmlp
);

LPCWSTR menus_getsafenameformat (
	_In_opt_ LPCWSTR format
);

VOID menus_traycontextmenu (
	_In_ HWND hwnd
);

_Ret_maybenull_
PR_STRING menus_getvaluecaption (
	_In_ LPCWSTR caption,
	_In_opt_ PR_STRING value
);

extern BOOLEAN is_contextmenu_tracking;
