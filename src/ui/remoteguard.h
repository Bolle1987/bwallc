// Copyright (c) 2027 Bolle - https://github.com/Bolle1987

#pragma once

#include "lib/routine.h"
#include "core/model.h"

// the trial filters live in a dynamic WFP session (wfp.c, s_trial_engine): the engine drops it when
// it is closed or its process ends, so only a confirmation installs the filters persistently

#define REMOTEGUARD_TIMEOUT_MS (5 * 1000)
#define REMOTEGUARD_TIMEOUT_UNWARNED_MS (10 * 1000)

#define RULETRIAL_TIMEOUT_MS (10 * 1000)

#define REMOTEGUARD_RDP_PORT_DEFAULT 3389
#define REMOTEGUARD_RDP_SERVICE L"TermService"
#define REMOTEGUARD_RDP_RULE_NAME L"RDP [inbound]" // must match the system rule in bin/rules_internal.xml
#define REMOTEGUARD_RDP_RULE_CUSTOM L"RDP [inbound] (port %" TEXT (PRIu32) L")"

VOID main_queuefilters (
	_In_ HWND hwnd,
	_In_ BOOLEAN is_install,
	_In_ ENUM_TRIAL_ACTION trial_action
);

VOID remoteguard_gettitle (
	_Out_writes_ (length) LPWSTR buffer,
	_In_ ULONG_PTR length
);

BOOLEAN remoteguard_isremotesession ();

BOOLEAN remoteguard_isneeded ();

BOOLEAN remoteguard_isactive ();

BOOLEAN remoteguard_isruletrialactive ();

BOOLEAN remoteguard_isrdpcutoff ();

BOOLEAN remoteguard_start (
	_In_ HWND hwnd
);

VOID remoteguard_onapplied (
	_In_ HWND hwnd,
	_In_ ENUM_TRIAL_ACTION trial_action,
	_In_ BOOLEAN is_done
);

VOID remoteguard_showconfirm (
	_In_ HWND hwnd
);

// WM_WTSSESSION_CHANGE with WTS_REMOTE_DISCONNECT
VOID remoteguard_ondisconnect (
	_In_ HWND hwnd
);

BOOLEAN remoteguard_cleanup ();

// ui thread, after the filters of the rules were created
VOID remoteguard_checkrules (
	_In_ HWND hwnd,
	_In_ PR_LIST rules
);

// WM_REMOTEGUARD_RULECONFIRM
VOID remoteguard_showruleconfirm (
	_In_ HWND hwnd
);

// WM_REMOTEGUARD_RULETRIALDONE
VOID remoteguard_onruletrialdone (
	_In_ HWND hwnd,
	_In_ BOOLEAN is_reverted,
	_In_ BOOLEAN is_notify
);

// WM_WTSSESSION_CHANGE with WTS_REMOTE_DISCONNECT
VOID remoteguard_ruleondisconnect (
	_In_ HWND hwnd
);

// on startup, after the rules file was loaded and before the filters are applied
VOID remoteguard_ruletrialcleanup (
	_In_ HWND hwnd
);

VOID remoteguard_endruletrial (
	_In_ HWND hwnd
);

// ui thread, after rules were switched off
VOID remoteguard_checkallowrules (
	_In_ HWND hwnd,
	_In_ PR_LIST rules
);

// WM_REMOTEGUARD_ALLOWCONFIRM
VOID remoteguard_showallowconfirm (
	_In_ HWND hwnd
);

// WM_REMOTEGUARD_ALLOWTRIALDONE
VOID remoteguard_onallowtrialdone (
	_In_ HWND hwnd,
	_In_ BOOLEAN is_reverted,
	_In_ BOOLEAN is_notify
);

// WM_WTSSESSION_CHANGE with WTS_REMOTE_DISCONNECT
VOID remoteguard_allowondisconnect (
	_In_ HWND hwnd
);

// on startup, after the rules file was loaded and before the filters are applied
VOID remoteguard_allowtrialcleanup (
	_In_ HWND hwnd
);

VOID remoteguard_endallowtrial (
	_In_ HWND hwnd
);
