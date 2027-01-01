// Copyright (c) 2027 Bolle - https://github.com/Bolle1987
// simplewall: Copyright (c) 2016-2026 Henry++

#pragma once

#include "lib/routine.h"
#include "core/model.h"

// Global state shared between threads.
//
// Which lock protects which object (add every new lock here, a file static one as well):
//
//   g_apps_table          -> lock_apps
//   g_rules_list          -> lock_rules
//   g_rules_config        -> lock_rules_config
//   g_autorules_list      -> lock_autorules
//   g_log_table           -> lock_loglist
//   s_log_pending_* (logview.c, batch buffer of the filter log list) -> lock_loglist
//   g_cache_information   -> lock_cache_information
//   g_cache_resolution    -> lock_cache_resolution
//   g_colors_table        -> lock_colors
//   g_filter_ids          -> lock_transaction (only during a WFP transaction)
//   config.hlogfile, s_log_path, s_log_rotate_time (logfile.c) -> lock_logfile (handle lifetime and each write)
//   ITEM_APP_INFO.signature_info / .version_info -> lock_appinfo
//   rules.xml on disk   -> lock_rulesfile (save exclusive, load shared)
//   applying the WFP filters (wfp_applythread, config.is_filterstrial) -> lock_apply
//   ITEM_APP timer handle and timer decisions -> s_timer_lock (apptimer.c)
//   queued per-app alerts -> lock_apps. Window creation and advancement -> lock_notify (UI thread).
//   s_filter_queue_apps/_rules (wfp.c, debounced filter updates) -> lock_filterqueue
//   s_lockdown_engine, s_lockdown_guids (wfp.c, network access mode) -> lock_lockdown
//   s_zones_list (zone.c) -> lock_zones
//   the counted list locks in the window contexts (listview.c, listview_lock) -> lock_listviewlocks
//   ITEM_NETWORK_CONTEXT.network_ptr / .checker_ptr (netmon.h) -> its lock_network / lock_checker
//   the job a page of the app rule editor waits for (autoruleui.c) -> lock_autoruleui_verify
//
// In src/lib:
//   app_global.config.table -> app_global.config.lock
//   app_global.locale (table, names) -> app_global.locale.lock
//   read and write of r_config_invertboolean -> invert_lock (rconfig.c, around config.lock)
//   window contexts (r_wnd_*context) -> r_context_lock (rwnd.c)
//   cached paths of r_app_getcrashdirectory -> cached_lock (rapp.c)
//   strings r_locale_getstring keeps alive -> keepalive_lock (rlocale.c)
//   writes to the error log (r_log) -> log_lock (rlog.c)
//   icon cache of r_sys_loadsharedicon -> queued_lock (rsys.c)
//   R_WORKQUEUE list and state -> its queue_lock / state_lock (rlock.c)
//
// Lock order (outer -> inner), as far as the code shows it:
// - lock_rulesfile -> lock_rules_config, lock_rules, lock_apps (saving reads the tables)
// - lock_apply -> lock_transaction; lock_apply -> lock_lockdown -> lock_apps
//   (wfp_applythread closes the lockdown session, wfp_lockdown_apply reads the trusted apps);
//   lock_apply -> lock_apps (wfp_createappfilters asks rulesfile_isapplisted)
// - lock_notify -> lock_apps (notifications_showqueued builds the window under lock_notify on
//   the UI thread and only tries to acquire it, see there)
// - lock_apps -> s_timer_lock; s_timer_lock takes no other program lock and is released
//   before timer cancellation, callback waits, WFP, save or UI work
// - lock_network -> lock_checker (netmon.c snapshots and prunes without sending UI messages)
// - lock_rules is never taken inside lock_rules_config (rules_xml.c)
// - lock_filterqueue, lock_zones, lock_listviewlocks, lock_colors, lock_appinfo,
//   lock_checker, lock_autoruleui_verify and the library locks above take no other lock of the
//   program while held (lock_listviewlocks only r_context_lock; invert_lock and log_lock, which
//   reads the error log path, only app_global.config.lock)
//
// ITEM_APP/ITEM_RULE lifetime and lock order:
// - table/list membership is always changed by the owning function while holding its
//   container lock exclusively; callers never supply that lock
// - lookups return referenced objects, so their lifetime does not depend on membership
// - avoid nesting lock_apps and lock_rules; where a coherent cross-container read cannot
//   be split, the only permitted order is lock_rules -> lock_apps
// - WFP filter-id arrays are additionally serialized by lock_apply; the ids of an app that
//   loses its filters are taken under it (rulesfile_takeappfilters) by a caller holding no
//   other lock
// - lock_autorules is innermost: no other lock is taken while it is held, and it is never
//   taken while lock_apps is held. Rule evaluation works on a referenced snapshot
//   (autorule_getsnapshot), because it runs before rulesfile_addapplication takes lock_apps.
DECLSPEC_SELECTANY STATIC_DATA config = {0};
DECLSPEC_SELECTANY RULESFILE_DATA g_rulesfile_info = {0};

DECLSPEC_SELECTANY PR_HASHTABLE g_apps_table = NULL;
DECLSPEC_SELECTANY PR_LIST g_rules_list = NULL;
DECLSPEC_SELECTANY PR_HASHTABLE g_rules_config = NULL;
DECLSPEC_SELECTANY PR_LIST g_autorules_list = NULL;
DECLSPEC_SELECTANY PR_HASHTABLE g_log_table = NULL;

DECLSPEC_SELECTANY PR_HASHTABLE g_cache_information = NULL;
DECLSPEC_SELECTANY PR_HASHTABLE g_cache_resolution = NULL;

DECLSPEC_SELECTANY PR_HASHTABLE g_colors_table = NULL;

DECLSPEC_SELECTANY PR_ARRAY g_filter_ids = NULL;

DECLSPEC_SELECTANY R_QUEUED_LOCK lock_apps = PR_QUEUED_LOCK_INIT;
DECLSPEC_SELECTANY R_QUEUED_LOCK lock_apply = PR_QUEUED_LOCK_INIT;
DECLSPEC_SELECTANY R_QUEUED_LOCK lock_rules = PR_QUEUED_LOCK_INIT;
DECLSPEC_SELECTANY R_QUEUED_LOCK lock_rules_config = PR_QUEUED_LOCK_INIT;
DECLSPEC_SELECTANY R_QUEUED_LOCK lock_autorules = PR_QUEUED_LOCK_INIT;
DECLSPEC_SELECTANY R_QUEUED_LOCK lock_loglist = PR_QUEUED_LOCK_INIT;
DECLSPEC_SELECTANY R_QUEUED_LOCK lock_notify = PR_QUEUED_LOCK_INIT;
DECLSPEC_SELECTANY R_QUEUED_LOCK lock_rulesfile = PR_QUEUED_LOCK_INIT;
DECLSPEC_SELECTANY R_QUEUED_LOCK lock_transaction = PR_QUEUED_LOCK_INIT;

DECLSPEC_SELECTANY R_QUEUED_LOCK lock_cache_information = PR_QUEUED_LOCK_INIT;
DECLSPEC_SELECTANY R_QUEUED_LOCK lock_cache_resolution = PR_QUEUED_LOCK_INIT;

// protects g_colors_table (written at startup, read from listview callbacks)
DECLSPEC_SELECTANY R_QUEUED_LOCK lock_colors = PR_QUEUED_LOCK_INIT;

// held for the whole duration of a write to config.hlogfile, otherwise
// logfile_init(FALSE) could close the handle while a log worker still writes to it
DECLSPEC_SELECTANY R_QUEUED_LOCK lock_logfile = PR_QUEUED_LOCK_INIT;

// protects the lazily filled fields of ITEM_APP_INFO (signature_info/version_info),
// written from g_file_queue and g_resolve_notify_queue, read from the UI thread
DECLSPEC_SELECTANY R_QUEUED_LOCK lock_appinfo = PR_QUEUED_LOCK_INIT;

// Stop signal for the file monitor thread (filemonitor_thread). The thread sleeps on
// this event and exits on its own once g_monitor_is_stopping is set. Terminating it
// with NtTerminateThread could kill it while it holds lock_apps and leave the app
// table locked for good.
DECLSPEC_SELECTANY HANDLE g_monitor_stop_event = NULL;
DECLSPEC_SELECTANY volatile LONG g_monitor_is_stopping = 0;

DECLSPEC_SELECTANY R_WORKQUEUE g_file_queue = {0};
DECLSPEC_SELECTANY R_WORKQUEUE g_log_queue = {0};
DECLSPEC_SELECTANY R_WORKQUEUE g_resolver_queue = {0};
DECLSPEC_SELECTANY R_WORKQUEUE g_resolve_notify_queue = {0};
DECLSPEC_SELECTANY R_WORKQUEUE g_wfp_queue = {0};
DECLSPEC_SELECTANY volatile LONG g_wfp_queue_count = 0; // items queued or running on g_wfp_queue

DECLSPEC_SELECTANY R_FREE_LIST g_context_free_list = {0};
DECLSPEC_SELECTANY R_FREE_LIST g_listview_free_list = {0};

// durations of the app timer menu, in seconds
DECLSPEC_SELECTANY const LONG64 g_timer_array[] =
{
	2LL * 60LL,
	5LL * 60LL,
	10LL * 60LL,
	30LL * 60LL,
	1LL * 3600LL,
	2LL * 3600LL,
	4LL * 3600LL,
	6LL * 3600LL,
	12LL * 3600LL,
	24LL * 3600LL
};
