// Copyright (c) 2027 Bolle - https://github.com/Bolle1987
// simplewall: Copyright (c) 2016-2026 Henry++

#pragma once

// Private window messages. See also "Messages a window posts to itself" below.
//
// Not numbered here: the registered messages "TaskbarCreated", "TaskbarButtonCreated" and the
// close-for-update message (app_frame.c, app_main.taskbar_msg/taskbarbutton_msg/closeforupdate_msg).
// WM_APP is also used on its own as the lparam of a WM_COMMAND from r_ctrl_sendcommand ("only
// follow, do not store", options.c); that is no message. The library (src/lib/) knows none of these:
// it gets RM_LOCALIZE as R_APP_INFO.localize_msg and RM_TRAY_POPUP as R_APP_INFO.tray_popup_msg
// (app_frame_setinfo).

// sent by app_frame.c to the main window at the start, by options_frame.c to it again after
// "Reset all", by options_frame.c to each options page (wparam = page dialog id) and by editor.c
// to each editor page: (re)read the settings and fill the controls
#define RM_INITIALIZE (WM_APP + 1)

// sent by app_frame_dlgproc to the main window for the registered "TaskbarButtonCreated" message
// (Explorer made the taskbar button anew, e.g. after a monitor change): set the window icon again
#define RM_TASKBARBUTTONCREATED (WM_APP + 4)

// sent to the main window, the options window and its pages (wparam = page dialog id) when the
// language, the dpi or the window metrics changed: set texts, fonts and sizes again
#define RM_LOCALIZE (WM_APP + 5)

// sent by the connections monitor thread (netmon.c) to the main window: remove the rows of the
// closed connections on the ui thread, so no row can move between being read and being deleted;
// wparam = PBOOLEAN set to TRUE when a row went (netmon_onprune)
#define WM_NETMON_PRUNE (WM_APP + 6)

// sent by app_frame_dlgproc to the main window for the registered "TaskbarCreated" message
// (Explorer restarted): create the tray icon again
#define RM_TASKBARCREATED (WM_APP + 7)

// sent to the main window right before the installer replaces the files (app_frame_closeforupdate):
// write what is only in memory
#define RM_CONFIG_SAVE (WM_APP + 8)

// sent by the sandbox test suite (Zones.ps1, ManyRules.ps1, posted as 0x8009) to the main
// window: reload the rules file and queue a full apply of the filters, also while one is running
// (IDM_REFRESH skips then); wparam/lparam 0
#define RM_CONFIG_UPDATE (WM_APP + 9)

// sent by options_frame.c: to an options page, reset its settings (wparam = page dialog id,
// lparam TRUE during "Reset all"); to the main window once "Reset all" is through (wparam/lparam 0)
#define RM_CONFIG_RESET (WM_APP + 10)

// callback message of the tray icon (r_tray_create): lparam LOWORD = the mouse or NIN_* event
#define RM_TRAYICON (WM_APP + 11)

// sent by options_frame.c to the visible page before "Reset this page": wparam = page dialog id,
// lparam = LPWSTR buffer of RM_CONFIG_RESET_HINT_LENGTH characters the page may fill with what
// else its reset does
#define RM_CONFIG_RESET_HINT (WM_APP + 12)
#define RM_CONFIG_RESET_HINT_LENGTH 0x200

// posted by r_tray_popup to the main window as R_APP_INFO.tray_popup_msg: lparam = the balloon
// for r_tray_popupposted
#define RM_TRAY_POPUP (WM_APP + 13)

// posted by the main window to itself once a "Delete" went through (listview_selectafterdelete):
// LOWORD (wparam) = listview id, HIWORD (wparam) TRUE for the last row left, else lparam = the
// context code of the row that takes the selection. Posted, as the messages the delete queued
// may still fill the list anew; see listview_onselectafterdelete
#define WM_LISTVIEW_SELECTAFTERDELETE (WM_APP + 14)

// posted by a log worker (notifications_addobject) to the main window: lparam = hash of the app
// whose alert was queued in ptr_app->notification. The handler (notifications_onqueued) looks
// the entry up again, so the message never carries a pointer that could be freed before it
// is handled. No result.
#define WM_NOTIFICATION (WM_APP + 21)

// Sent to the notification window by notifications_getapp_id/notifications_setapp_icon and by
// the resolver workqueue (workitems.c workitems_notifyinformation). NOTIFY_CONTEXT lives on the
// window's own thread, so every access to it runs there and the block cannot be freed
// underneath a worker.
// WM_NOTIFY_GETAPPID: no parameters, the result is the hash of the app shown.
// WM_NOTIFY_SETAPPICON: lparam = HICON, the handler takes ownership when it returns TRUE.
// WM_NOTIFY_SETINFO: lparam = PNOTIFY_INFO (notifications.h), valid during the call. The handler
// returns TRUE if the app hash and alert generation match. It takes ownership of the icon if
// the reply matches and is_icon is set.
#define WM_NOTIFY_SETINFO (WM_APP + 3)
#define WM_NOTIFY_GETAPPID (WM_APP + 22)
#define WM_NOTIFY_SETAPPICON (WM_APP + 23)

// posted by notifications_getwindow (on every new alert while the window is open, from any
// thread) to the notification window: the counter "2 of 4" and its menu follow the queue. No
// parameters, no result.
#define WM_NOTIFY_QUEUECHANGED (WM_APP + 24)

// posted by netevents_subscribe on a worker thread (the apply worker holds lock_apply) to the
// main window: show the error dialog of the failed subscribe (netevents_showsubscribeerror).
// wparam = NETEVENTS_ERROR_*, lparam = the status. No result.
#define WM_NETEVENTS_SUBSCRIBEFAILED (WM_APP + 25)

// posted by the apply worker (remoteguard_onapplied) to the main window once the trial
// filters are in place: show the confirmation; no parameters
#define WM_REMOTEGUARD_CONFIRM (WM_APP + 26)

// posted by lockdown.c to the main window. CONFIRM: a trial started, show the countdown; no
// parameters. TRIALDONE: the trial ended, wparam TRUE = reverted.
#define WM_LOCKDOWN_CONFIRM (WM_APP + 27)
#define WM_LOCKDOWN_TRIALDONE (WM_APP + 28)

// posted by remoteguard.c to the main window for a rule trial. RULECONFIRM: it started, show the
// countdown; no parameters. RULETRIALDONE: it ended, wparam TRUE = switched off, lparam TRUE =
// tell the tray.
#define WM_REMOTEGUARD_RULECONFIRM (WM_APP + 29)
#define WM_REMOTEGUARD_RULETRIALDONE (WM_APP + 30)

// posted by remoteguard.c to the main window for an allow rule trial. ALLOWCONFIRM: it started,
// show the countdown; no parameters. ALLOWTRIALDONE: it ended, wparam TRUE = switched on again,
// lparam TRUE = tell the tray.
#define WM_REMOTEGUARD_ALLOWCONFIRM (WM_APP + 55)
#define WM_REMOTEGUARD_ALLOWTRIALDONE (WM_APP + 56)

// posted by the main window to itself once a header drag has ended (HDN_ENDDRAG) and the header
// applied the new order: wparam = listview id, see listview_normalizeorder
#define WM_LISTVIEW_ORDERCHANGED (WM_APP + 31)

// posted to the main window by tabs_updatetrusted and tabs_updateconnections when they run
// on another thread, by listview_deleteappitem (the app may still be in g_apps_table) and by
// autorule.c for an entry a rule trusted: bring the tabs "Trusted apps", "History" and "Current"
// up to date; no parameters
#define WM_TRUSTED_UPDATETAB (WM_APP + 32)

// posted by logfile_postfilestate (log workers) to the main window: check "Show log" and
// "Clear log" again; no parameters
#define WM_LOGFILE_STATE (WM_APP + 34)

// posted to the main window by tabs_recompute from another thread and by the tab control
// after a font change: measure the tabs again; no parameters
#define WM_TABS_RECOMPUTE (WM_APP + 35)

// posted by the background runs of the automatic rules (autorule.c, through events_post) to the
// main window: lparam = the job with the decisions, autoruleui_ondecided applies them and
// posts the rest again
#define WM_AUTORULE_DECIDED (WM_APP + 36)

// posted by g_file_queue workers of autoruleui.c to an editor page, lparam = the job, which the
// handler frees. VERIFIED: the signature checks of the preview are done (page "General").
// HASHED: a file for the list is hashed (page "File hash"). REFERENCE: the signature of a new
// reference file is checked (page "General").
#define WM_AUTORULE_VERIFIED (WM_APP + 37)
#define WM_AUTORULE_HASHED (WM_APP + 38)
#define WM_AUTORULE_REFERENCE (WM_APP + 33)

// posted by the main window to itself for the first WM_MODEL_APPS ADDED of a burst
// (listview_onappsevent): sort the app lists that got rows, refresh their groups and columns,
// once for the whole burst; no parameters
#define WM_LISTVIEW_ROWSADDED (WM_APP + 39)

// posted to the address page of the editor (editor.c).
// CELLEND: by the cell editor, LOWORD (wparam) one of EDITOR_CELLEND_*, HIWORD (wparam) the
// session it belongs to.
// CELLBEGIN: by the page to itself, so the cell editor opens once a click is through: LOWORD
// (wparam) the item, HIWORD (wparam) the subitem, lparam the listview id.
#define WM_EDITOR_CELLEND (WM_APP + 40)
#define WM_EDITOR_CELLBEGIN (WM_APP + 41)
#define WM_EDITOR_APP_CHECKS (WM_APP + 2)

//
// Model changes (events.c): posted by the data layer to the main window from any thread, wparam =
// one of MODEL_CHANGE_* (events.h), lparam = the entry as noted. The receiver (listview.c
// listview_onmodelevent, logview.c, notifications.c, toolbar.c, mainwnd.c) looks the entry up
// again and ignores missing entries. UI handlers can also update their lists directly.
// events_suspend suppresses model messages from the suspending thread.
//

// posted by rulesfile.c (rulesfile_addapplication_ex, the rulesfile_setappinfo_* setters, the startup
// cleanup), apptimer.c and workitems.c. ADDED: lparam = app hash of a new entry.
// CHANGED: lparam = app hash, a flag or the timer of the entry changed. REMOVED: lparam = app
// hash of an entry that left g_apps_table. REDRAW: no lparam, the file information (icon,
// signature, version, hash) of an entry arrived; coalesced
#define WM_MODEL_APPS (WM_APP + 42)

// posted by rulesfile.c: CHANGED, lparam = g_rules_list index of a rule switched off because its
// last app was removed (rulesfile_freeapplicationrules)
#define WM_MODEL_RULES (WM_APP + 43)

// posted by logview.c (logview_write) and workitems.c, both coalesced, no lparam. ADDED: events
// wait in the bundle buffer, arm the flush timer. REDRAW: a host name of a listed event was
// resolved, the next bundle repaints
#define WM_MODEL_LOG (WM_APP + 44)

// CHANGED: a download started (the empty text of the tab says so). RESET: the \blocklist\*.txt
// cache files or the sources changed, swap the blocklist rules and rebuild the WFP filters
// (mainwnd_onblocklistupdated)
#define WM_MODEL_BLOCKLIST (WM_APP + 45)

// posted by the services/packages monitor thread (packages.c): RESET, lparam = DATA_APP_SERVICE
// or DATA_APP_UWP, the entries of that type were enumerated again, fill its list anew
#define WM_MODEL_PACKAGES (WM_APP + 46)

// posted by workitems.c (resolver queue): REDRAW, an address of a connection was resolved;
// coalesced, no lparam
#define WM_MODEL_NETWORK (WM_APP + 47)

// posted by rulesfile.c (rulesfile_freeappnotification): REMOVED, lparam = app hash whose
// queued alert was dropped (a rule decided the app, it was muted or removed). The handler
// (notifications_onmodelevent) moves the alert window on to the next alert, or closes it,
// when it shows that app
#define WM_MODEL_NOTIFICATIONS (WM_APP + 48)

// posted by wfp.c. CHANGED: a filter change started or ended on a worker thread, wfp_isbusy tells
// whether one is left (toolbar_showbusy). RESET: wfp_applythread is through, lparam TRUE when it was
// the last queued item; show the filter state (toolbar_setinterfacestate). The handler is
// toolbar_onmodelevent
#define WM_MODEL_FILTERS (WM_APP + 49)

// posted by netevents.c (netevents_subscribe) on a worker thread; on the ui thread it changes
// the button itself. CHANGED: lparam TRUE when the net events were subscribed, FALSE when that
// failed; enable or gray the toolbar button "Notifications" (toolbar_onmodelevent)
#define WM_MODEL_NETEVENTS (WM_APP + 50)
#define WM_CONFIG_ERROR (WM_APP + 51)
#define WM_HASH_WARNING (WM_APP + 52)

// posted by the update check thread (updates.c) to the main window: lparam = its context, which
// the handler (updates_onfinished) frees
#define WM_UPDATECHECK_DONE (WM_APP + 53)

// posted by the main window to itself on WM_ACTIVATE: ask once whether to check for updates
// automatically (updates_ask); no parameters
#define WM_UPDATECHECK_ASK (WM_APP + 54)
#define WM_UPDATECHECK_POPUP (WM_APP + 57)
#define WM_UPDATECHECK_PENDING (WM_APP + 58)

//
// Messages a window posts to itself. These windows get no message of the main range, so the
// numbers may repeat it.
//

// "Reset all" dialog (resetall.c), posted from WM_INITDIALOG: fit the height of the list once its
// rows are final, then center the dialog; no parameters
#define RESETALL_MSG_FIT (WM_APP + 1)

// search box (search.c), posted on WM_KILLFOCUS: hide a temporary search bar only after the focus
// change has finished (search_hidetemporary); no parameters
#define WM_SEARCH_HIDETEMPORARY (WM_APP + 1)

// sent by the key field of the shortcut dialog (shortcuts.c) to the dialog, its parent: the keys
// changed, update the state line and "OK"; no parameters
#define WM_SHORTCUT_CHANGED (WM_APP + 1)

// dark task dialog (theme_taskdialog.c), posted after a navigation: destroy the controls of the page
// before (TD_ID_OLD); no parameters. Far up, away from the TDM_* (WM_USER + 101 and up).
#define TD_MSG_DESTROYOLD (WM_APP + 0x7F0)

//
// Messages of window classes of their own (WM_USER range, valid only for that class)
//

// step control of "How narrow?" (autoruleui.c, AUTORULE_LEVEL_CLASS)
// LSM_SETSTATE: wparam = the step, lparam = the steps there are (bit per step).
// LSM_GETLEVEL: no parameters, the result is the step (-1 before the first LSM_SETSTATE).
#define LSM_SETSTATE (WM_USER + 1)
#define LSM_GETLEVEL (WM_USER + 2)
