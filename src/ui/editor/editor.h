// Copyright (c) 2027 Bolle - https://github.com/Bolle1987
// simplewall: Copyright (c) 2016-2026 Henry++

#pragma once

#include "lib/routine.h"
#include "core/autorule.h"
#include "core/model.h"
#include "ui/editor/autoruleui.h"

// also the result of the frame (EndDialog), 0 for "Close"
#define EDITOR_KIND_CONNECTION 1
#define EDITOR_KIND_APP 2

#define EDITOR_RULEPAGES_COUNT 3

typedef struct EDITOR_CONTEXT
{
	R_LAYOUT_MANAGER layout_manager;

	HWND hwnd;
	HICON hicon;

	union
	{
		PITEM_RULE ptr_rule;
		PITEM_APP ptr_app;
	};

	// row INT_ERROR: a new entry
	struct
	{
		INT listview_id;
		INT item_id;
	};

	HWND hrulepages[EDITOR_RULEPAGES_COUNT];
	PAUTORULE_EDIT_CONTEXT autorule;
	ULONG kinds;
	ULONG kind;

	// index kind - 1, pixels at 96 dpi
	R_SIZE kind_size[2];
	LONG kind_minheight[2];
	LONG minwidth;

	INT page_id;
	INT tab_previous;

	// the rows EDITOR_MISSINGROW + index; NULL without unresolved paths
	PR_LIST missing_paths;

	PR_HASHTABLE missing_apps;
	PR_ARRAY pending_apps;
	ULONG_PTR next_app;
	INT pending_checked;

	// the rule of each row (referenced), keyed by the g_rules_list index the row was filled with; a
	// reload of the rules file builds g_rules_list anew
	PR_HASHTABLE app_rules;

	PR_STRING original_hash;
	BOOLEAN original_enabled;
	LONG64 original_timer;
	LONG original_filechanged;
	BOOLEAN is_settorules;
	BOOLEAN app_checks_pending;
	BOOLEAN is_newrule; // ptr_rule is not in g_rules_list yet (editor_newrule)
} EDITOR_CONTEXT, *PEDITOR_CONTEXT;

// the rows of EDITOR_CONTEXT.missing_paths lie above every app hash (bwall classic needs 64-bit Windows);
// they and the rows of EDITOR_CONTEXT.missing_apps form the group "Not found" above the others
#define EDITOR_MISSINGROW ((ULONG_PTR)1 << 32)
#define EDITOR_MISSING_GROUP_ID 3

FORCEINLINE BOOLEAN editor_ismissingrow (
	_In_ ULONG_PTR id_code
)
{
	return id_code >= EDITOR_MISSINGROW;
}

_Ret_maybenull_
PR_STRING editor_getmissingpath (
	_In_ HWND hwnd,
	_In_ ULONG_PTR id_code
);

// referenced; the rule the row was filled with, not the one now at its index
_Ret_maybenull_
PITEM_RULE editor_getapprule (
	_In_ HWND hwnd,
	_In_ ULONG_PTR rule_idx
);

FORCEINLINE VOID editor_deletewindow (
	_In_ _Frees_ptr_ _Post_invalid_ PEDITOR_CONTEXT context
)
{
	if (context->original_hash)
		r_obj_dereference (context->original_hash);

	if (context->missing_paths)
		r_obj_dereference (context->missing_paths);

	if (context->missing_apps)
		r_obj_dereference (context->missing_apps);

	if (context->pending_apps)
		r_obj_dereference (context->pending_apps);

	if (context->app_rules)
		r_obj_dereference (context->app_rules);

	r_mem_free (context);
}

VOID editor_setbuttonicon (
	_In_ HWND hwnd,
	_In_ INT ctrl_id,
	_In_ ULONG png_id,
	_In_ ULONG png_grey_id
);

VOID editor_enablebuttonicon (
	_In_ HWND hwnd,
	_In_ INT ctrl_id,
	_In_ ULONG png_id,
	_In_ ULONG png_grey_id,
	_In_ BOOLEAN is_enable
);

VOID editor_destroybuttonicon (
	_In_ HWND hwnd,
	_In_ INT ctrl_id
);

// the context when saved, freed with editor_deletewindow; else NULL
_Ret_maybenull_
PEDITOR_CONTEXT editor_createwindow (
	_In_opt_ HWND hwnd,
	_In_ PVOID lparam,
	_In_ INT page_id,
	_In_ BOOLEAN is_settorules
);

PITEM_RULE editor_createemptyrule ();

ULONG editor_newrule (
	_In_ HWND hwnd,
	_In_opt_ PITEM_RULE ptr_rule,
	_In_ ULONG app_hash,
	_In_ BOOLEAN is_autorule
);

BOOLEAN editor_isopen ();

VOID editor_editautorule (
	_In_ HWND hwnd,
	_In_ PITEM_AUTORULE ptr_rule,
	_In_ BOOLEAN repair_hash
);

_Ret_maybenull_
PEDITOR_CONTEXT editor_getcontext (
	_In_ HWND hwnd
);

VOID editor_setcontext (
	_In_ HWND hwnd,
	_In_opt_ PEDITOR_CONTEXT context
);

_Ret_maybenull_
HWND editor_findtabpage (
	_In_ HWND hwnd,
	_In_ INT ctrl_id,
	_Out_opt_ PINT tab_id
);

_Ret_maybenull_
HWND editor_addtabitem (
	_In_ HWND hwnd,
	_In_ LPWSTR locale_id,
	_In_ INT dlg_id,
	_In_ PEDITOR_CONTEXT context
);

VOID editor_settabtitle (
	_In_ HWND hwnd,
	_In_ INT listview_id
);

_Ret_maybenull_
PR_STRING editor_getrulesfromlistview (
	_In_ HWND hwnd,
	_In_ INT ctrl_id,
	_In_ INT exclude_id
);

VOID editor_setrulestolistview (
	_In_ HWND hwnd,
	_In_ INT ctrl_id,
	_In_opt_ PR_STRING rule
);

// one flag per protocol number; 0 ("any") is always offered and not part of the choice
#define PROTOCOLS_COUNT 256

BOOLEAN editor_protocol_isextheader (
	_In_ UINT8 proto
);

VOID editor_protocol_format (
	_In_ UINT8 proto,
	_Out_writes_ (buffer_length) LPWSTR buffer,
	_In_ ULONG_PTR buffer_length
);

VOID editor_protocol_getdefault (
	_Out_writes_ (PROTOCOLS_COUNT) PBOOLEAN offered
);

VOID editor_protocol_load (
	_Out_writes_ (PROTOCOLS_COUNT) PBOOLEAN offered
);

VOID editor_protocol_save (
	_In_reads_ (PROTOCOLS_COUNT) PBOOLEAN offered
);

// the scroll bars of the card pages; is_layoutdone: right after a layout pass without room for them
VOID editor_fitpages (
	_In_ HWND hwnd,
	_In_ BOOLEAN is_layoutdone
);

INT_PTR CALLBACK editor_rule_dlgproc (
	_In_ HWND hwnd,
	_In_ UINT msg,
	_In_ WPARAM wparam,
	_In_ LPARAM lparam
);

INT_PTR CALLBACK editor_pages_dlgproc (
	_In_ HWND hwnd,
	_In_ UINT msg,
	_In_ WPARAM wparam,
	_In_ LPARAM lparam
);

INT_PTR CALLBACK editor_dlgproc (
	_In_ HWND hwnd,
	_In_ UINT msg,
	_In_ WPARAM wparam,
	_In_ LPARAM lparam
);
