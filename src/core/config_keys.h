// Copyright (c) 2027 Bolle - https://github.com/Bolle1987
// simplewall: Copyright (c) 2016-2026 Henry++

#pragma once

// These literal names define the INI format.
//
// A key without a section is in [<app>], one with a section in [<app>\<section>] (r_config_*).
// Not listed one by one: the keys of [<app>\shortcuts] are the config_name column of
// s_shortcut_commands (shortcuts.c), one per command, and a blocklist source is enabled under its
// code (the code column of the presets in blocklist.c, CFG_BLOCKLIST_CUSTOM_LIST for the others).

#define CFG_SECTION_WINDOW L"window" // main window
#define CFG_SECTION_EDITOR L"editor" // rule editor, address rules
#define CFG_SECTION_AUTORULE_EDITOR L"autorule_editor" // rule editor, path rules
#define CFG_SECTION_COLORS L"colors"
#define CFG_SECTION_BLOCKLIST L"blocklist"
#define CFG_SECTION_SEARCH L"search"
#define CFG_SECTION_SHORTCUTS L"shortcuts"

#define CFG_SECTION_LISTVIEW_PREFIX L"listview\\"
#define CFG_SECTION_LISTVIEW_FORMAT CFG_SECTION_LISTVIEW_PREFIX L"%04" TEXT (PRIX32)

// in CFG_SECTION_WINDOW, CFG_SECTION_EDITOR and CFG_SECTION_AUTORULE_EDITOR

#define CFG_POSITION L"Position"
#define CFG_SIZE L"Size"
#define CFG_MAXIMIZED L"IsMaximized"

#define CFG_LANGUAGE L"Language"
#define CFG_DARK_THEME_ENABLED L"IsDarkThemeEnabled"
#define CFG_ALWAYS_ON_TOP L"AlwaysOnTop"
#define CFG_EXCLUDE_FROM_CAPTURE L"IsExcludeFromCapture"
#define CFG_FONT L"Font"
#define CFG_ICON_SIZE L"IconSize"
#define CFG_ICONS_HIDDEN L"IsIconsHidden"
#define CFG_SHOW_SEARCH_BAR L"IsShowSearchBar"
#define CFG_TAB_POSITION L"TabPosition"
#define CFG_TAB_STYLE L"TabStyle"
#define CFG_TAB_USE_ACCENT L"TabUseAccent"
#define CFG_TAB_ICONS L"TabIcons"
#define CFG_OPTIONS_ICONS L"OptionsIcons"
#define CFG_TAB_TITLES L"TabTitles"
#define CFG_TAB_INDICATOR L"TabIndicator"
#define CFG_START_TAB L"StartTab"
#define CFG_LOG_TAB_HIDDEN L"IsLogTabHidden"
#define CFG_TRUSTED_TAB_SHOWN L"IsTrustedTabShown"
#define CFG_TRUSTED_TAB_AUTO_HIDE L"IsTrustedTabAutoHide"
#define CFG_OPTIONS_GROUP_STYLE L"OptionsGroupStyle"
#define CFG_OPTIONS_LAST_PAGE L"OptionsLastPage"
// CFG_USERRULES_VIEW holds a USERRULES_VIEW_*, CFG_USERRULES_SPLIT the share of the upper list in
// the view "Separate" in per mille
#define CFG_USERRULES_VIEW L"UserRulesView"
#define CFG_USERRULES_ADDRESS_FIRST L"IsUserRulesAddressFirst"
#define CFG_USERRULES_SPLIT L"UserRulesSplit"

// the colors of these highlights are in CFG_SECTION_COLORS (colors_add)

#define CFG_HIGHLIGHT_STRIPES L"IsHighlightStripes"
#define CFG_HIGHLIGHT_CONNECTION L"IsHighlightConnection"
#define CFG_HIGHLIGHT_UNDELETE L"IsHighlightUndelete"
#define CFG_HIGHLIGHT_INVALID L"IsHighlightInvalid"
#define CFG_HIGHLIGHT_SPECIAL L"IsHighlightSpecial"
#define CFG_HIGHLIGHT_SIGNED L"IsHighlightSigned"
#define CFG_HIGHLIGHT_SYSTEM L"IsHighlightSystem"
#define CFG_HIGHLIGHT_PICO L"IsHighlightPico"
#define CFG_COLOR_CONNECTION L"ColorConnection"
#define CFG_COLOR_UNDELETE L"ColorUndelete"
#define CFG_COLOR_INVALID L"ColorInvalid"
#define CFG_COLOR_SPECIAL L"ColorSpecial"
#define CFG_COLOR_SIGNED L"ColorSigned"
#define CFG_COLOR_SYSTEM L"ColorSystem"
#define CFG_COLOR_PICO L"ColorPico"

// in the section of each list (CFG_SECTION_LISTVIEW_FORMAT)

#define CFG_COLUMN_ORDER L"ColumnOrder"
#define CFG_COLUMN_WIDTHS L"ColumnWidths"
#define CFG_HIDDEN_COLUMNS L"HiddenColumns"
#define CFG_SORT_COLUMN L"SortColumn"
#define CFG_SORT_IS_DESCENDING L"SortIsDescending"

// the "Placeholder" column is hidden until shown, the "Lockdown" column shown until hidden; both
// keep their visibility apart from CFG_HIDDEN_COLUMNS (listview.c)
#define CFG_PLACEHOLDER_VISIBLE L"PlaceholderVisible"
#define CFG_LOCKDOWN_VISIBLE L"LockdownVisible"

#define CFG_TRAY_ICON_ENABLED L"IsTrayIconEnabled"
#define CFG_TRAY_ICON_SINGLE_CLICK L"IsTrayIconSingleClick"
#define CFG_MINIMIZE_TO_TRAY L"IsMinimizeToTray"
#define CFG_CLOSE_TO_TRAY L"IsCloseToTray"
#define CFG_START_MINIMIZED L"IsStartMinimized"
#define CFG_ENABLE_FILTERS_ON_STARTUP L"IsEnableFiltersOnStartup"

// "start" and "stop" are those of the filters, not of the program
#define CFG_WF_DISABLE_ON_START L"WF_DisableOnStart"
#define CFG_WF_ENABLE_ON_STOP L"WF_EnableOnStop"

#define CFG_PROXY L"Proxy" // hidden setting
#define CFG_USER_AGENT L"UserAgent" // hidden setting

#define CFG_ALLOW_IPV6 L"AllowIPv6"
#define CFG_ALLOW_LOOPBACK_CONNECTIONS L"AllowLoopbackConnections"
#define CFG_BLOCK_INBOUND_CONNECTIONS L"BlockInboundConnections"
#define CFG_BLOCK_OUTBOUND_CONNECTIONS L"BlockOutboundConnections"
#define CFG_INSTALL_BOOTTIME_FILTERS L"InstallBoottimeFilters"
#define CFG_INSTALL_BOOTTIME_OUTBOUND_BLOCK L"InstallBoottimeOutboundBlock"
#define CFG_USE_STEALTH_MODE L"UseStealthMode"
#define CFG_SUBLAYER_WEIGHT L"SublayerWeight" // hidden setting
#define CFG_INTERNAL_RULES_DISABLED L"IsInternalRulesDisabled"
#define CFG_CERTIFICATES_ENABLED L"IsCertificatesEnabled"
#define CFG_OCSP_ENABLED L"IsOCSPEnabled"
#define CFG_HASHES_ENABLED L"IsHashesEnabled"
#define CFG_NETWORK_RESOLUTIONS_ENABLED L"IsNetworkResolutionsEnabled"
#define CFG_SAVE_APPS_WITH_ENVIRONMENT L"IsSaveAppsWithEnvironment"
#define CFG_ENABLE_APP_MONITOR L"IsEnableAppMonitor"
#define CFG_APP_MONITOR_REVOKE_ON_CHANGE L"IsAppMonitorRevokeOnChange"

// read when a rule object is created; a change takes effect through autorule_refreshstatus
#define CFG_AUTO_RULES_WRITABLE_NEEDS_CHECK L"IsAutoRulesWritableNeedsCheck"

#define CFG_FILTERS_OFF_PAUSE_AUTO_RULES L"IsFiltersOffPauseAutoRules"
#define CFG_FILTERS_OFF_PAUSE_APP_MONITOR L"IsFiltersOffPauseAppMonitor"
#define CFG_FILTERS_OFF_SKIP_NEW_APPS L"IsFiltersOffSkipNewApps"

// protocol ranges such as "1-9,12,17", "none" for an empty choice; unset means the default list
// (editor.c)
#define CFG_EDITOR_PROTOCOLS L"EditorProtocols"
#define CFG_EDITOR_PROTOCOLS_HIDE_UNCOMMON L"EditorProtocolsHideUncommon"
#define CFG_EDITOR_PROTOCOLS_GROUP_BY_STATUS L"EditorProtocolsGroupByStatus"

#define CFG_AUTO_REMOVE_UNUSED_APPS L"IsAutoRemoveUnusedApps"
#define CFG_PURGE_MISSING_APPS_ON_STARTUP L"IsPurgeMissingAppsOnStartup"
#define CFG_PURGE_MISSING_SERVICES_ON_STARTUP L"IsPurgeMissingServicesOnStartup"
#define CFG_PURGE_MISSING_UWP_ON_STARTUP L"IsPurgeMissingUwpOnStartup"
#define CFG_CHECK_UPDATES L"IsCheckUpdates"
#define CFG_CHECK_UPDATES_LAST L"CheckUpdatesLast"
#define CFG_BACKUP_ENABLED L"IsBackupEnabled"
#define CFG_BACKUP_TIMESTAMP L"BackupTimestamp"

#define CFG_LOCKDOWN_RESET_ON_DISCONNECT L"LockdownResetOnDisconnect"

// minutes, 0 = never; any value up to a day is honored, the menu then checks no entry
#define CFG_LOCKDOWN_AUTO_REVERT L"LockdownAutoRevert"

// the sandbox itself counts as a remote session for this guard
#define CFG_REMOTE_LOCKOUT_GUARD_ENABLED L"IsRemoteLockoutGuardEnabled" // hidden setting
#define CFG_REMOTE_LOCKOUT_GUARD_TRIAL_PENDING L"RemoteLockoutGuardTrialPending"

// rule hashes of a rule trial not decided yet, switched off on the next start
#define CFG_RULE_TRIAL_PENDING L"RuleTrialPending"

// rule hashes of an allow rule trial not decided yet, switched on again on the next start
#define CFG_ALLOW_TRIAL_PENDING L"AllowTrialPending"

#define CFG_NETWORK_MONITOR_ENABLED L"IsNetworkMonitorEnabled"
#define CFG_HIDE_LOOPBACK_CONNECTIONS L"IsHideLoopbackConnections"

#define CFG_NOTIFICATIONS_ENABLED L"IsNotificationsEnabled"
#define CFG_NOTIFICATIONS_SOUND L"IsNotificationsSound"
#define CFG_NOTIFICATIONS_POSITION L"NotificationsPosition" // NOTIFY_POSITION_* (notifications.h)
#define CFG_NOTIFICATIONS_COMPACT L"IsNotificationsCompact"
#define CFG_NOTIFICATIONS_CUSTOM_LEFT L"NotificationsLeft" // the place of "Custom", screen pixels
#define CFG_NOTIFICATIONS_CUSTOM_TOP L"NotificationsTop"
#define CFG_NOTIFICATIONS_TIMEOUT L"NotificationsTimeout"
#define CFG_NOTIFICATIONS_EXPANDED L"IsNotificationsExpanded"
#define CFG_NOTIFICATIONS_FULLSCREEN_SILENT_MODE L"IsNotificationsFullscreenSilentMode"
#define CFG_NOTIFICATIONS_AUTO_RULES L"IsNotificationsAutoRules"
#define CFG_EXCLUDE_BLOCKLIST L"IsExcludeBlocklist"
#define CFG_EXCLUDE_CUSTOM_RULES L"IsExcludeCustomRules"

// an alert for an app with the file name of an allowed one, one folder different, suggests a rule
// for all versions
#define CFG_NOTIFICATIONS_NEW_VERSION L"IsNotificationsNewVersion"

#define CFG_LOG_ENABLED L"IsLogEnabled"
#define CFG_LOG_PATH L"LogPath"
#define CFG_LOG_SIZE_LIMIT_KB L"LogSizeLimitKb"
#define CFG_LOG_VIEWER L"LogViewer"
#define CFG_LOG_UI_ENABLED L"IsLogUiEnabled"
#define CFG_EXCLUDE_INBOUND L"IsExcludeInbound"
#define CFG_EXCLUDE_STEALTH L"IsExcludeStealth"
#define CFG_EXCLUDE_CLASSIFY_ALLOW L"IsExcludeClassifyAllow"
#define CFG_EXCLUDE_IPSEC_CONNECTIONS L"IsExcludeIPSecConnections" // hidden setting
#define CFG_EXCLUDE_PORT_SCANNING_DROP L"IsExcludePortScanningDrop" // hidden setting
#define CFG_ERROR_LEVEL L"ErrorLevel"
#define CFG_ERROR_LOG_PATH L"ErrorLogPath"
#define CFG_ERROR_LOG_SIZE_LIMIT_KB L"ErrorLogSizeLimitKb"
#define CFG_CRASH_DUMPS_PATH L"CrashDumpsPath"
#define CFG_CRASH_DUMPS_RETENTION_DAYS L"CrashDumpsRetentionDays"

// "Reset all" removes every key starting with CFG_CONFIRM_PREFIX

#define CFG_CONFIRM_PREFIX L"Confirm"
#define CFG_CONFIRM_ALLOW L"ConfirmAllow"
#define CFG_CONFIRM_EXIT2 L"ConfirmExit2"
#define CFG_CONFIRM_EXIT_TIMER L"ConfirmExitTimer"
#define CFG_CONFIRM_LOG_CLEAR L"ConfirmLogClear"
#define CFG_CONFIRM_LOG_CLEAR_ALL L"ConfirmLogClearAll"
#define CFG_CONFIRM_LOG_ERR_CLEAR L"ConfirmLogErrClear"
#define CFG_CONFIRM_MISSING L"ConfirmMissing"
#define CFG_CONFIRM_MISSING_NONE L"ConfirmMissingNone"
#define CFG_CONFIRM_TIMERS L"ConfirmTimers"
#define CFG_CONFIRM_UNUSED L"ConfirmUnused"
#define CFG_CONFIRM_UNUSED_NONE L"ConfirmUnusedNone"

// in CFG_SECTION_BLOCKLIST, except CFG_BLOCKLIST_UPDATE_INTERVAL

#define CFG_BLOCKLIST_UPDATE_INTERVAL L"BlocklistUpdateInterval"
#define CFG_BLOCKLIST_LAST_SUCCESS L"lastsuccess"
#define CFG_BLOCKLIST_LAST_ATTEMPT L"lastattempt"

// the codes of the custom sources (";"-separated, insertion order)
#define CFG_BLOCKLIST_CUSTOM_LIST L"custom_list"

// "<code><suffix>" per source; _NAME and _URL only for custom ones
#define CFG_BLOCKLIST_RULECOUNT_SUFFIX L"_rulecount"
#define CFG_BLOCKLIST_SKIPPED_SUFFIX L"_skipped"
#define CFG_BLOCKLIST_TRUNCATED_SUFFIX L"_truncated"
#define CFG_BLOCKLIST_LASTSUCCESS_SUFFIX L"_lastsuccess"
#define CFG_BLOCKLIST_NAME_SUFFIX L"_name"
#define CFG_BLOCKLIST_URL_SUFFIX L"_url"
#define CFG_BLOCKLIST_FILE_SUFFIX L"_file" // the list file of an own source in the blocklist folder

// in CFG_SECTION_SEARCH: the count, then a key set per service (LONG, from 1). Missing _TYPE means
// all values, missing _DISABLED means enabled.

#define CFG_SEARCH_SERVICE_COUNT L"service_count"
#define CFG_SEARCH_SERVICE_NAME_FORMAT L"service%ld_name"
#define CFG_SEARCH_SERVICE_URL_FORMAT L"service%ld_url"
#define CFG_SEARCH_SERVICE_TYPE_FORMAT L"service%ld_type"
#define CFG_SEARCH_SERVICE_DISABLED_FORMAT L"service%ld_disabled"
