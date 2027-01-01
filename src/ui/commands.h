// Copyright (c) 2027 Bolle - https://github.com/Bolle1987
// simplewall: Copyright (c) 2016-2026 Henry++

#pragma once

#include "lib/routine.h"

// is_fullscreensilent INT_ERROR leaves quiet in full screen as it is
VOID commands_setnotifications (
	_In_ HWND hwnd,
	_In_ BOOLEAN is_enabled,
	_In_ INT is_fullscreensilent
);

VOID commands_oncommand (
	_In_ HWND hwnd,
	_In_ INT ctrl_id,
	_In_ INT notify_code,
	_In_ LPARAM lparam
);

VOID commands_idtorules (
	_In_ HWND hwnd,
	_In_ INT ctrl_id
);

VOID commands_idtotimers (
	_In_ HWND hwnd,
	_In_ INT ctrl_id
);

VOID commands_logshow (
	_In_ HWND hwnd
);

VOID commands_logclear (
	_In_ HWND hwnd
);

VOID commands_logerrshow (
	_In_opt_ HWND hwnd
);

VOID commands_logclearall (
	_In_ HWND hwnd
);

VOID commands_logerrclear (
	_In_opt_ HWND hwnd
);

VOID commands_copy (
	_In_ HWND hwnd,
	_In_ INT ctrl_id,
	_In_ INT column_id
);

VOID commands_checkbox (
	_In_ HWND hwnd,
	_In_ INT ctrl_id
);

VOID commands_delete (
	_In_ HWND hwnd
);

VOID commands_disable (
	_In_ HWND hwnd,
	_In_ INT ctrl_id,
	_In_ LONG new_val,
	_In_opt_ PR_ARRAY selection,
	_In_ INT source_id
);

VOID commands_showhiddenconnections (
	_In_ HWND hwnd
);

VOID commands_openeditor (
	_In_ HWND hwnd,
	_In_ BOOLEAN is_fromselection
);

VOID commands_openurl (
	_In_ HWND hwnd
);

VOID commands_clonerule (
	_In_ HWND hwnd
);

VOID commands_properties (
	_In_ HWND hwnd
);

VOID commands_purgeunused (
	_In_ HWND hwnd
);

VOID commands_purgemissing (
	_In_ HWND hwnd
);

VOID commands_purgetimers (
	_In_ HWND hwnd
);

VOID commands_selectfont (
	_In_ HWND hwnd,
	_In_ HWND howner
);

_Ret_maybenull_
PR_STRING commands_getblocklistruleurl (
	_In_ HWND hwnd,
	_In_ INT item_id
);
