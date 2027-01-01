// Copyright (c) 2027 Bolle - https://github.com/Bolle1987
// simplewall: Copyright (c) 2016-2026 Henry++

#pragma once

#include "lib/routine.h"


#include <winsock2.h>
#include <ws2ipdef.h>
#include <ws2tcpip.h>
#include <windns.h>
#include <mstcpip.h>
#include <iphlpapi.h>
#include <tcpestats.h>
#include <aclapi.h>
#include <dbt.h>
#include <fwpmu.h>
#include <mmsystem.h>
#include <netfw.h>
#include <shlguid.h>
#include <shobjidl.h>
#include <softpub.h>
#include <subauth.h>
#include <mscat.h>


DEFINE_GUID (GUID_TrayIcon, 0xDE5B0113, 0xB055, 0x5AFE, 0xC0, 0xDE, 0xDA, 0x7A, 0xBA, 0x5E, 0x00, 0xC1);

typedef enum ENUM_TYPE_DATA
{
	DATA_UNKNOWN = 0,
	DATA_APP_REGULAR,
	DATA_APP_DEVICE,
	DATA_APP_NETWORK,
	DATA_APP_SERVICE,
	DATA_APP_UWP, // win8+
	DATA_APP_PICO, // win10+
	DATA_RULE_BLOCKLIST,
	DATA_RULE_SYSTEM,
	DATA_RULE_SYSTEM_USER,
	DATA_RULE_USER,
	DATA_TYPE_PORT,
	DATA_TYPE_IP,
	DATA_FILTER_GENERAL,
	DATA_LISTVIEW_CURRENT,
} ENUM_TYPE_DATA;

typedef enum ENUM_INSTALL_TYPE
{
	INSTALL_DISABLED = 0,
	INSTALL_ENABLED,
	INSTALL_ENABLED_TEMPORARY,
} ENUM_INSTALL_TYPE;

// never saved to rules.xml; declared in the order the column sorts by
typedef enum ENUM_SERVICE_STARTTYPE
{
	SERVICE_STARTTYPE_UNKNOWN = 0,
	SERVICE_STARTTYPE_BOOT,
	SERVICE_STARTTYPE_SYSTEM,
	SERVICE_STARTTYPE_AUTO,
	SERVICE_STARTTYPE_AUTO_DELAYED,
	SERVICE_STARTTYPE_MANUAL,
	SERVICE_STARTTYPE_DISABLED,
} ENUM_SERVICE_STARTTYPE;

typedef enum ENUM_TRIAL_ACTION
{
	TRIAL_NONE = 0,
	TRIAL_START, // install the filters on trial, through the dynamic engine handle
	TRIAL_CONFIRM, // the user kept them, install them persistently
	TRIAL_REVERT, // not confirmed in time, drop them again
} ENUM_TRIAL_ACTION;

// session only, starts in LOCKDOWN_NORMAL; the order matches IDM_LOCKDOWN_*
typedef enum ENUM_LOCKDOWN_MODE
{
	LOCKDOWN_NORMAL = 0,
	LOCKDOWN_RESTRICTED, // Only enabled, trusted apps receive restricted-mode app permits.
	LOCKDOWN_BLOCK_INBOUND,
	LOCKDOWN_BLOCK_OUTBOUND,
	LOCKDOWN_BLOCK_ALL,
	LOCKDOWN_MODE_COUNT,
} ENUM_LOCKDOWN_MODE;

// the zero value covers all addresses, LOCKDOWN_NORMAL resets the scope to it. The internet scope is
// the addresses outside the LAN ranges in wfp.c.
typedef enum ENUM_LOCKDOWN_SCOPE
{
	LOCKDOWN_SCOPE_ALL = 0, // internet and LAN (IDM_LOCKDOWN_WANLAN)
	LOCKDOWN_SCOPE_INTERNET, // only remote addresses outside the LAN ranges (IDM_LOCKDOWN_WAN)
	LOCKDOWN_SCOPE_LAN, // only remote addresses inside the LAN ranges (IDM_LOCKDOWN_LAN)
	LOCKDOWN_SCOPE_COUNT,
} ENUM_LOCKDOWN_SCOPE;

#define LOG_VIEWER_DEFAULT L"%SystemRoot%\\notepad.exe"
#define LOG_SIZE_LIMIT_DEFAULT r_calc_kilobytes2bytes (1)
#define ERRORLOG_SIZE_LIMIT_DEFAULT r_calc_kilobytes2bytes (1) // must match R_ERRORLOG_SIZE_LIMIT_DEFAULT in lib/rlog.c

#define CRASHDUMPS_RETENTION_DEFAULT 30 // days; 0 means "never auto-delete"

#define BACKUP_MAX_ENTRIES 30
#define BACKUP_INTERVAL_SECONDS (12 * 3600)

#define PROC_WAITING_PID 0
#define PROC_WAITING_NAME L"Waiting connections"

#define PROC_SYSTEM_PID 4
#define PROC_SYSTEM_NAME L"System"

#define PATH_SVCHOST L"\\svchost.exe"

#define SZ_TAB L"    "
#define SZ_CRLF L"\r\n"
#define SZ_TAB_CRLF SZ_CRLF SZ_TAB
#define SZ_RULE_INTERNAL_MENU L"*"

// every character with the Unicode property White_Space, for text pasted with a no-break space
#define SZ_WHITESPACE L"\t\n\v\f\r " L"\x0085" L"\x00A0" L"\x1680" \
	L"\x2000" L"\x2001" L"\x2002" L"\x2003" L"\x2004" L"\x2005" L"\x2006" L"\x2007" L"\x2008" L"\x2009" L"\x200A" \
	L"\x2028" L"\x2029" L"\x202F" L"\x205F" L"\x3000"

#define SZ_STATE_ALLOW L"Allowed"
#define SZ_STATE_BLOCK L"Blocked"
#define SZ_DIRECTION_IN L"Inbound"
#define SZ_DIRECTION_OUT L"Outbound"
#define SZ_DIRECTION_ANY L"Any"
#define SZ_DIRECTION_LOOPBACK L"Loopback"

#define SZ_LOG_TITLE L"Timestamp,Username,Path,Local IP," \
	L"Local port,Remote IP,Remote port," \
	L"Protocol,Layer,Filter name,Filter ID,Direction,State" SZ_CRLF

#define SZ_LOG_BODY L"\"%s\",\"%s\",\"%s\",\"%s\",\"%s\",\"%s\",\"%s\",\"%s\"," \
	L"\"%s\",\"%s\",\"#%" TEXT (PRIu64) L"\",\"%s\",\"%s\"" SZ_CRLF

#define DIVIDER_APP L"|"
#define DIVIDER_RULE L";"
#define DIVIDER_RULE_RANGE L'-'
#define DIVIDER_TRIM SZ_CRLF L" "

#define RULESFILE_SAVE_DEBOUNCE_MSEC 1500
#define WFP_FILTER_QUEUE_DEBOUNCE_MSEC 300
#define WFP_FILTER_RETRY_MSEC 5000
#define WFP_FILTER_RETRY_SLOW_MSEC 60000
#define WFP_FILTER_RETRY_QUICK 5
#define WFP_UNINITIALIZE_ATTEMPTS 3
#define WFP_UNINITIALIZE_RETRY_MSEC 200
#define GROUP_REFRESH_DEBOUNCE_MSEC 1500
#define SEARCH_FILTER_DEBOUNCE_MSEC 150
#define PACKAGE_RESCAN_COALESCE_MSEC 1500
#define LOG_UI_FLUSH_MSEC 500
#define STATUS_REFRESH_DEBOUNCE_MSEC 150 // Ctrl+A emits one selection event per row
#define IDM_EXPLORE_MAX_WINDOWS 10

#define LEN_IP_MAX 0x44
#define MAP_CACHE_MAX 0x0384

#define TRANSACTION_TIMEOUT 9000

// online search services: at most this many, their context menu entries are
// IDX_SEARCHSERVICE + index-in-list
#define SEARCHSERVICE_MAX 32

// Maximum displayed UTF-16 code units for a context-menu value, including the ellipsis.
#define MENU_VALUE_CCH_MAX 40
#define SEARCHSERVICE_NAME_CCH_MAX 64
#define SEARCHSERVICE_URL_CCH_MAX 512

#define SEARCHSERVICE_TYPE_ALL 0
#define SEARCHSERVICE_TYPE_ADDRESS 1 // address and host columns only
#define SEARCHSERVICE_TYPE_FILEHASH 2 // the SHA-256 of the row's program file instead of the value

// positions of the top-level popups in IDM_MAIN (resource.rc) for GetSubMenu(): adding or removing a
// top-level popup shifts every following index without a compile error
#define MENUBAR_FILE_MENU 0
#define MENUBAR_VIEW_MENU 2
#define MENUBAR_SETTINGS_MENU 3

// positions of the popups within the View menu (resource.rc), after "Always on top" and a line
#define THEME_MENU 2
#define TABS_MENU 3
#define STYLE_MENU 4
#define LISTS_MENU 5
#define USERRULES_MENU 6 // "Custom rules"
#define LANG_MENU 7

// positions within the "Style" popup (resource.rc): "Use accent color", a line, the shapes
// (separate, grouped), a line, the selection (fill, bar), a line, the look of the sections on the
// card pages (card, line); radio groups by position
#define STYLE_SHAPE_FIRST 2
#define STYLE_SHAPE_LAST 3
#define STYLE_INDICATOR_FIRST 5
#define STYLE_INDICATOR_LAST 6
#define STYLE_GROUPS_FIRST 8
#define STYLE_GROUPS_LAST 9

// IconSize takes SHIL_* for the other sizes; the shell has no image list between 16 and 32 px, so
// this one is the program's own (imagelists_init)
#define ICON_SIZE_MEDIUM 100
#define ICON_SIZE_MEDIUM_PX 24 // logical pixels, dpi-scaled like the system sizes (16 / 32 / 48)

// Positions (not command ids) inside the tray popup menu (IDM_TRAY in resource.rc), used with
// r_menu_setitemtext(..., TRUE, ...) and DeleteMenu(..., MF_BYPOSITION): a reordered or
// inserted tray entry relabels/deletes the wrong item without any compile error.
#define LOCKDOWN_ID 2 // position of the "Lockdown" popup, also shown by the toolbar dropdown
#define NOTIFICATIONS_ID 4
#define LOGGING_ID 5
#define ERRLOG_ID 6

// the images of the tray menu entries (config.hbmp_tray, imagelists_init)
#define TRAY_IMAGE_SHOW 0
#define TRAY_IMAGE_NOTIFICATIONS 1
#define TRAY_IMAGE_NOTIFICATIONS_OFF 2
#define TRAY_IMAGE_ERRLOG 3
#define TRAY_IMAGE_OPTIONS 4
#define TRAY_IMAGE_EXIT 5
#define TRAY_IMAGE_LOGSHOW 6
#define TRAY_IMAGE_LOGSHOW_OFF 7
#define TRAY_IMAGE_LOGCLEAR 8
#define TRAY_IMAGE_LOGCLEAR_OFF 9
#define TRAY_IMAGE_FILELOG_ON 10 // the file log popup and "Write file log": the images of the file log button
#define TRAY_IMAGE_FILELOG_OFF 11
#define TRAY_IMAGE_COUNT 12

// every SetTimer id of the main window: a duplicate id silently makes one of the two timers vanish.
// Keep them distinct from NOTIFY_TIMER_SAFETY_ID of the notification window as well.
#define TIMERID_LISTVIEW_GROUPREFRESH 0x1337
#define TIMERID_SEARCH_FILTER 0x1338
#define TIMERID_STATUS_POLL 0x1339
#define TIMERID_BLOCKLIST_SCHEDULE 0x133A
#define TIMERID_BLOCKLIST_RELOAD 0x133B
#define TIMERID_TRAYSTART_RETRY 0x133C
#define TIMERID_BLOCKLIST_STARTUP_DELAY 0x133D
#define TIMERID_STATUS_REFRESH 0x133E
#define TIMERID_LOG_FLUSH 0x133F
#define TIMERID_LOCKDOWN_AUTOREVERT 0x1340
#define TIMERID_MENUTIP 0x1341
#define TIMERID_UPDATECHECK 0x1343
#define TIMERID_TRAYICON_RETRY 0x1344
#define TIMERID_NOTIFY_RETRY 0x1342 // a queued alert waits for lock_notify (notifications.c)

#define REBAR_TOOLBAR_ID 0

// Listview checkbox state, as encoded by INDEXTOSTATEIMAGEMASK(): state image 1 is the unchecked
// box, 2 the checked one (0 means "no state image").
#define LV_CHECKSTATE_UNCHECKED 1
#define LV_CHECKSTATE_CHECKED 2

// listview group that takes the filtered-out items, never shown; outside the real group ids (0..4 in
// tabs.c/editor.c)
#define LV_HIDDEN_GROUP_ID 13

// The group of the connections tab (IDC_NETWORK) that holds the connections of apps flagged
// 'Hide in "Current" tab', below the groups 0..2 of apps, packages and services. It has to be 3:
// listview_refreshgroups counts and titles the groups by their ids.
#define LV_NETWORK_HIDDENAPPS_GROUP_ID 3

// Minimum main window size, in 96-dpi units (scaled via r_dc_getsizedpivalue)
#define WINDOW_MIN_WIDTH 500
#define WINDOW_MIN_HEIGHT 220

// Statusbar part indices, filled by toolbar_refreshstatus() in toolbar.c. The NM_DBLCLK handler
// in mainwnd.c maps these positions to (destructive) commands, so reordering the parts in
// toolbar.c silently changes what a double-click on a part does.
#define STATUSBAR_PART_STATE 0
#define STATUSBAR_PART_UNUSED 1
#define STATUSBAR_PART_TIMERS 2
#define STATUSBAR_PART_NETWORKHIDDEN 4 // connections tab only, and only while an app is hidden

#define STATUSBAR_PARTS_COUNT 5

#define NOTIFY_TIMER_SAFETY_ID 666 // SetTimer id on the notification window
#define NOTIFY_TIMER_SAFETY_TIMEOUT 666 // Milliseconds before the safety timer re-enables decision and action controls.
#define NOTIFY_TIMER_FRAME_ID 667
#define NOTIFY_TIMER_FRAME_TIMEOUT 10
#define NOTIFY_TIMEOUT_DEFAULT 60 // sec.
#define NOTIFY_CONNECT_INTERVAL 600 // sec., at most one "Report allowed connections" balloon per app in this time
#define NOTIFY_SOUND_NAME L"MailBeep"

#define LV_COLOR_INVALID RGB(0xFF, 0xE1, 0xE6)
#define LV_COLOR_SPECIAL RGB(0xFF, 0xF8, 0xD2)
#define LV_COLOR_SIGNED RGB(0xEA, 0xF5, 0xE6)
#define LV_COLOR_PICO RGB(0xDD, 0xEB, 0xFF)
#define LV_COLOR_SYSTEM RGB(0xE7, 0xF0, 0xFC)
#define LV_COLOR_CONNECTION RGB(0xF9, 0xE3, 0xF6)
#define LV_COLOR_UNDELETE RGB(0xED, 0xED, 0xED)

// dark-mode variants; the default picks these while dark mode is active, a color customized in the
// options wins regardless of theme (colors_getvalue)
#define LV_COLOR_INVALID_DARK RGB(0x45, 0x2A, 0x2F)
#define LV_COLOR_SPECIAL_DARK RGB(0x40, 0x3C, 0x28)
#define LV_COLOR_SIGNED_DARK RGB(0x2F, 0x3A, 0x2D)
#define LV_COLOR_PICO_DARK RGB(0x26, 0x37, 0x4C)
#define LV_COLOR_SYSTEM_DARK RGB(0x2D, 0x35, 0x44)
#define LV_COLOR_CONNECTION_DARK RGB(0x41, 0x30, 0x3E)
#define LV_COLOR_UNDELETE_DARK RGB(0x36, 0x36, 0x36)

#define LV_STRIPE_SIGNED RGB(0x47, 0xA2, 0x3B)
#define LV_STRIPE_SIGNED_DARK RGB(0x6C, 0xCB, 0x5F)
#define LV_STRIPE_SYSTEM RGB(0x5B, 0x9B, 0xD5)
#define LV_STRIPE_SYSTEM_DARK RGB(0x7F, 0xB2, 0xEE)
#define LV_STRIPE_PICO RGB(0x00, 0x78, 0xD4)
#define LV_STRIPE_PICO_DARK RGB(0x4A, 0xA3, 0xFF)
#define LV_STRIPE_UNDELETE RGB(0x9A, 0x9A, 0x9A)
#define LV_STRIPE_WIDTH 4 // logical px

// Rule name and address-text limits in UTF-16 code units.
#define RULE_NAME_CCH_MAX 0x0040
#define RULE_RULE_CCH_MAX 0x0400

typedef struct STATIC_DATA
{
	R_STRINGREF windows_dir;

	GUID session_key;

	PR_STRING search_string;

	PR_STRING ntoskrnl_path;
	PR_STRING svchost_path;
	PR_STRING system_path;
	PR_STRING my_path;

	PR_BYTE service_wdiservicehost_sid;
	PR_BYTE service_policyagent_sid;
	PR_BYTE service_mpssvc_sid;
	PR_BYTE service_nlasvc_sid;
	PR_BYTE service_rpcss_sid;

	HIMAGELIST himg_rules_small;
	HIMAGELIST himg_rules_large;
	HIMAGELIST himg_rules_medium;
	HIMAGELIST himg_apps_medium; // system image list indices (imagelists_syncmedium)
	HIMAGELIST himg_toolbar;

	HBITMAP hbmp_disable;
	HBITMAP hbmp_enable;
	HBITMAP hbmp_allow;
	HBITMAP hbmp_block;
	HBITMAP hbmp_resetall;
	HBITMAP hbmp_tray[TRAY_IMAGE_COUNT]; // the entries of the tray menu (TRAY_IMAGE_*)

	HANDLE hmonitor_thread;
	HANDLE hnotify_evt;

	HFONT wnd_font;
	HFONT hfont;

	HWND hsearchbar;
	HWND htoolbar;
	HWND hrebar;

	PSID builtin_current_sid;
	PSID builtin_netops_sid;
	PSID builtin_admins_sid;

	// Shared between the ui thread and the worker queues. `volatile` is no memory barrier under
	// /volatile:iso (the MSVC default on ARM64), so every cross-thread read-modify-write on these
	// must go through the Interlocked* helpers.
	volatile HWND hnotification;
	volatile HICON htray_icon;
	volatile HANDLE hnetevent;
	volatile HANDLE hlogfile;
	volatile LONG log_id;

	ULONG color_nonremovable;
	ULONG color_network;
	ULONG color_invalid;
	ULONG color_special;
	ULONG color_signed;
	ULONG color_system;
	ULONG color_pico;

	ULONG ntoskrnl_hash;
	ULONG svchost_hash;
	ULONG my_hash;

	BOOLEAN is_initialized;
	BOOLEAN is_tray_registered;
	volatile BOOLEAN is_filterstemporary; // written by the ui thread, read by the wfp worker (wfp.c)
	volatile BOOLEAN is_filterstrial; // remote lockout guard trial running, written only by wfp_applythread (wfp.c)
	volatile LONG lockdown_mode; // ENUM_LOCKDOWN_MODE whose filters are installed, written only by wfp_lockdown_apply/wfp_lockdown_close (wfp.c)
	volatile LONG lockdown_scope; // ENUM_LOCKDOWN_SCOPE of those filters, written together with lockdown_mode
	BOOLEAN is_neteventenabled;
	BOOLEAN is_neteventset;
	volatile BOOLEAN is_connectnotify; // At least one app requests allowed-connection notifications.
} STATIC_DATA, *PSTATIC_DATA;

typedef struct RULESFILE_DATA
{
	PR_STRING rules_path_lkg;
	PR_STRING rules_path;
	PR_STRING config_path_lkg;
	NTSTATUS load_error;

	// set once the data moved to the other location (datalocation.c): the exiting process
	// must not save the rules file back into the folder it just left
	BOOLEAN is_readonly;
} RULESFILE_DATA, *PRULESFILE_DATA;

typedef struct ITEM_LOG
{
	union
	{
		IN6_ADDR remote_addr6;
		IN_ADDR remote_addr;
	} DUMMYUNIONNAME;

	union
	{
		IN6_ADDR local_addr6;
		IN_ADDR local_addr;
	} DUMMYUNIONNAME2;

	PR_STRING protocol_str;
	PR_STRING filter_name;
	PR_STRING layer_name;
	PR_STRING username;
	PR_STRING path;

	volatile PR_STRING remote_addr_str;
	volatile PR_STRING local_addr_str;
	volatile PR_STRING remote_host_str;
	volatile PR_STRING local_host_str;

	LONG64 timestamp;

	UINT64 filter_id;

	ULONG app_hash;

	volatile LONG log_id;

	FWP_DIRECTION direction;
	ADDRESS_FAMILY af;

	UINT16 remote_port;
	UINT16 local_port;
	UINT8 protocol;

	BOOLEAN is_myprovider;
	BOOLEAN is_blocklist;
	BOOLEAN is_loopback;
	BOOLEAN is_custom;
	BOOLEAN is_system;
	BOOLEAN is_allow;
	BOOLEAN is_lockdown; // dropped by a lockdown filter: logged, but never a notification
} ITEM_LOG, *PITEM_LOG;

typedef struct ITEM_APP
{
	PR_ARRAY guids;

	PR_STRING original_path;
	PR_STRING display_name;
	PR_STRING short_name;
	PR_STRING real_path;
	PR_STRING comment;
	PR_STRING hash;

	PITEM_LOG notification;
	PR_BYTE bytes; // service: PSECURITY_DESCRIPTOR, uwp: PSID (win8+)

	PTP_TIMER htimer;

	LONG64 last_notify;
	LONG64 notify_seq; // monotonic arrival counter that orders the alert queue (notifications.c); last_notify has only second granularity and ties during bursts
	LONG64 notify_snooze_until; // "Block for a limited time" in the alert: no new alert before this unix time, session only, accessed interlocked
	LONG64 last_connect; // last time this app attempted a connection, survives a restart via rules.xml
	LONG64 last_connectnotify; // last "Report allowed connections" balloon, session only (throttle, logview.c)
	LONG64 timestamp;
	LONG64 timer;
	LONG64 autorule_time; // when an automatic rule decided this entry, saved in rules.xml

	ULONG app_hash;
	ULONG autorule_id; // the automatic rule that decided this entry, 0 = decided by hand or not at all

	// set by the app monitor thread when it revoked access because the file changed,
	// shown by the next notification for this app and cleared once the user answers it.
	// Not a bit below: those are updated without a lock, a neighboring write would lose it.
	volatile LONG is_filechanged;

	// set once on a log worker before the new entry is published (autorule_findnewversion):
	// the allowed entry this one looks like a new version of, 0 = none, and whether both are
	// signed by the same publisher; the rule to widen or update instead of a new one, 0 = none,
	// and whether this file goes into that rule (new reference file or one more hash). Session only.
	volatile LONG newversion_hash;
	volatile LONG is_newversionpublisher;
	volatile LONG newversion_rule;
	volatile LONG is_newversionfile;

	ENUM_TYPE_DATA type;

	UINT8 service_starttype; // ENUM_SERVICE_STARTTYPE, services only
	UINT8 autorule_state; // AUTORULE_STATE_* as the automatic rule left the entry (autorule.h)

	struct
	{
		ULONG is_undeletable : 1;
		ULONG is_haveerrors : 1;
		ULONG is_enabled : 1;
		ULONG is_silent : 1;
		ULONG is_logexcluded : 1; // left out of the filter log (list and file), nothing else
		ULONG is_lockdownallowed : 1; // keeps its permit in the "Trusted apps only" mode, saved in rules.xml
		ULONG is_networkhidden : 1; // its connections in the group "Hidden" of the connections tab, nothing else
		ULONG is_notifyonconnect : 1; // a tray balloon for its allowed connections (logview.c), saved in rules.xml
		ULONG is_autoruleoverride : 1; // decided by hand after an automatic rule, rules leave it alone; saved in rules.xml
		ULONG spare_bits : 23;
	} DUMMYSTRUCTNAME;
} ITEM_APP, *PITEM_APP;

typedef struct ITEM_APP_INFO
{
	PR_STRING signature_info;
	PR_STRING version_info;
	PR_STRING path;

	ULONG app_hash;
	LONG icon_id;
	ENUM_TYPE_DATA type;

	BOOLEAN is_loaded;
} ITEM_APP_INFO, *PITEM_APP_INFO;

typedef struct ITEM_FILTER_CONFIG
{
	FWP_DIRECTION direction;
	UINT8 protocol;
	ADDRESS_FAMILY af;
} ITEM_FILTER_CONFIG, *PITEM_FILTER_CONFIG;

typedef struct ITEM_RULE
{
	PR_HASHTABLE apps;

	// stored app paths (DIVIDER_APP list) that did not resolve to an app on load (a folder
	// where the file used to be). Not in apps, so they get no filter; the save writes them back
	// after the resolved apps, so the rule does not lose its restriction. The editor drops them
	// when the user saves the rule's app list.
	PR_STRING apps_unresolved;

	PR_ARRAY guids;

	PR_STRING protocol_str;
	PR_STRING rule_remote;
	PR_STRING rule_local;

	// for a blocklist rule the source code; its addresses are loaded from the source cache into zone.c
	PR_STRING zone;

	PR_STRING comment;
	PR_STRING name;

	union
	{
		ITEM_FILTER_CONFIG config;

		struct
		{
			FWP_DIRECTION direction;
			UINT8 protocol;
			ADDRESS_FAMILY af;
		} DUMMYSTRUCTNAME2;
	} DUMMYUNIONNAME;

	struct
	{
		ULONG is_enabled_default : 1;
		ULONG is_forservice : 1;
		ULONG is_fordriver : 1;
		ULONG is_haveerrors : 1;
		ULONG is_readonly : 1;
		ULONG is_enabled : 1;
		ULONG spare_bits : 26;
	} DUMMYSTRUCTNAME2;

	ULONG rule_hash;
	ENUM_TYPE_DATA type;
	FWP_ACTION_TYPE action;

	UINT8 weight;
} ITEM_RULE, *PITEM_RULE;

typedef struct ITEM_RULE_CONFIG
{
	PR_STRING name;
	PR_STRING apps;

	BOOLEAN is_enabled;
} ITEM_RULE_CONFIG, *PITEM_RULE_CONFIG;

typedef struct ITEM_NETWORK
{
	union
	{
		IN_ADDR remote_addr;
		IN6_ADDR remote_addr6;
	} DUMMYUNIONNAME;

	union
	{
		IN_ADDR local_addr;
		IN6_ADDR local_addr6;
	} DUMMYUNIONNAME2;

	volatile PR_STRING local_addr_str;
	volatile PR_STRING remote_addr_str;
	volatile PR_STRING local_host_str;
	volatile PR_STRING remote_host_str;

	PR_STRING protocol_str;
	PR_STRING path;

	ULONG app_hash;
	ULONG state;

	ENUM_TYPE_DATA type;
	ADDRESS_FAMILY af;

	UINT16 remote_port;
	UINT16 local_port;

	UINT8 protocol;

	BOOLEAN is_connection;
	BOOLEAN is_stats_enabled;
	BOOLEAN is_stats_initialized;

	volatile LONG64 download_speed;
	volatile LONG64 upload_speed;

	ULONG64 last_bytes_in;
	ULONG64 last_bytes_out;
	ULONG64 last_stats_tick;
} ITEM_NETWORK, *PITEM_NETWORK;

typedef struct ITEM_STATUS
{
	ULONG_PTR rules_predefined_count;
	ULONG_PTR apps_unused_count;
	ULONG_PTR apps_timer_count;
	ULONG_PTR apps_networkhidden_count;
	ULONG_PTR rules_global_count;
	ULONG_PTR rules_user_count;
	ULONG_PTR rules_count;
	ULONG_PTR apps_count;
} ITEM_STATUS, *PITEM_STATUS;

typedef struct ITEM_CONTEXT
{
	HWND hwnd;
	INT listview_id;

	union
	{
		struct
		{
			PVOID base_address;
			LPARAM lparam;
		} DUMMYSTRUCTNAME;

		ULONG_PTR is_install;
	} DUMMYUNIONNAME;

	ENUM_TRIAL_ACTION trial_action; // wfp_applythread only
} ITEM_CONTEXT, *PITEM_CONTEXT;

typedef struct ITEM_COLOR
{
	PR_STRING config_value;
	PR_STRING config_name;
	COLORREF default_clr;
	COLORREF new_clr;
	LPWSTR locale_id;
	BOOLEAN is_enabled;
} ITEM_COLOR, *PITEM_COLOR;

typedef struct SEARCH_SERVICE
{
	PR_STRING name;
	PR_STRING url; // contains "%s" exactly once
	ULONG type; // SEARCHSERVICE_TYPE_*
	BOOLEAN is_enabled; // unchecked in Options -> Online search: kept, but not in the menu
} SEARCH_SERVICE, *PSEARCH_SERVICE;

typedef struct ITEM_ADDRESS
{
	WCHAR range_start[LEN_IP_MAX];
	WCHAR range_end[LEN_IP_MAX];

	union
	{
		FWP_V4_ADDR_AND_MASK addr4;
		FWP_V6_ADDR_AND_MASK addr6;

		struct
		{
			FWP_RANGE0 range;

			UINT8 addr6_high[FWP_V6_ADDR_SIZE];
			UINT8 addr6_low[FWP_V6_ADDR_SIZE];
		} DUMMYSTRUCTNAME;
	} DUMMYUNIONNAME;

	NET_ADDRESS_FORMAT format;
	ENUM_TYPE_DATA type;

	UINT16 port;
	UINT16 port_end; // upper bound of an "address:low-high" port range, 0 for a single port

	BOOLEAN is_range;
} ITEM_ADDRESS, *PITEM_ADDRESS;

typedef struct ITEM_LOG_CALLBACK
{
	union
	{
		const FWP_BYTE_ARRAY16 *remote_addr6;
		ULONG remote_addr4;
	} DUMMYUNIONNAME;

	union
	{
		const FWP_BYTE_ARRAY16 *local_addr6;
		ULONG local_addr4;
	} DUMMYUNIONNAME2;

	FILETIME timestamp;
	PUINT8 app_id;
	PSID package_id;
	PSID user_id;

	UINT64 filter_id;

	FWP_IP_VERSION version;

	UINT32 direction;
	UINT32 flags;
	UINT16 remote_port;
	UINT16 local_port;
	UINT16 layer_id;
	UINT8 protocol;

	BOOLEAN is_loopback;
	BOOLEAN is_allow;
} ITEM_LOG_CALLBACK, *PITEM_LOG_CALLBACK;

typedef struct ITEM_TAB_CONTEXT
{
	INT listview_id;
	LPWSTR short_id; // the caption under the group heading
	LPWSTR long_id; // the name where the heading is missing (screen readers, shortcuts)
	LPWSTR group_id; // the heading of its group
} ITEM_TAB_CONTEXT, *PITEM_TAB_CONTEXT;

// net event directions, for SDK headers that do not define them
#if !defined(FWP_DIRECTION_IN)
#define FWP_DIRECTION_IN 0x00003900L
#endif

#if !defined(FWP_DIRECTION_OUT)
#define FWP_DIRECTION_OUT 0x00003901L
#endif

#if !defined(FWP_DIRECTION_FORWARD)
#define FWP_DIRECTION_FORWARD 0x00003902L
#endif

#if !defined(FWP_DIRECTION_FORWARD2)
#define FWP_DIRECTION_FORWARD2 0x00003903L
#endif
