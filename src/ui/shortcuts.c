// Copyright (c) 2027 Bolle - https://github.com/Bolle1987

#include "lib/routine.h"
#include "ui/shortcuts.h"
#include "res/resource.h"
#include "app/app_frame.h"
#include "app/messages.h"
#include "core/config_keys.h"
#include "core/model.h"
#include "ui/editor/editor.h"
#include "ui/help.h"
#include "ui/listview.h"
#include "ui/menus.h"
#include "ui/theme/theme.h"
#include "ui/userrules.h"

enum
{
	SHORTCUT_GROUP_FILE,
	SHORTCUT_GROUP_EDIT,
	SHORTCUT_GROUP_VIEW,
	SHORTCUT_GROUP_SETTINGS,
	SHORTCUT_GROUP_HELP,
	SHORTCUT_GROUP_TOOLBAR,
	SHORTCUT_GROUP_TRAY,
	SHORTCUT_GROUP_TABS,
	SHORTCUT_GROUP_LISTS,
	SHORTCUT_GROUP_WINDOW,
	SHORTCUT_GROUP_COUNT
};

typedef struct SHORTCUT_COMMAND
{
	UINT command_id;
	LPCWSTR config_name;
	LPWSTR prefix_id;
	LPWSTR locale_id;
	INT group;
	BOOLEAN is_fixed;
} SHORTCUT_COMMAND, *PSHORTCUT_COMMAND;

typedef struct SHORTCUT_KEY
{
	BYTE modifiers; // FCONTROL | FSHIFT | FALT
	WORD key; // virtual key, 0 = no shortcut
} SHORTCUT_KEY, *PSHORTCUT_KEY;

typedef struct SHORTCUT_KEYNAME
{
	WORD key;
	LPCWSTR config_name;
	LPWSTR locale_id; // NULL: the character of the keyboard layout
} SHORTCUT_KEYNAME;

typedef struct SHORTCUT_EDIT_CONTEXT
{
	ULONG_PTR index;
	SHORTCUT_KEY key;
	BOOLEAN is_complete;
} SHORTCUT_EDIT_CONTEXT, *PSHORTCUT_EDIT_CONTEXT;

#define SHORTCUT_NOTFOUND MAXULONG_PTR

static LPWSTR s_shortcut_groups[SHORTCUT_GROUP_COUNT] = {
	IDS_FILE,
	IDS_EDIT,
	IDS_VIEW,
	IDS_SETTINGS,
	IDS_HELP,
	IDS_SHORTCUTS_GROUP_TOOLBAR,
	IDS_SHORTCUTS_GROUP_TRAY,
	IDS_SHORTCUTS_GROUP_TABS,
	IDS_SHORTCUTS_GROUP_LISTS,
	IDS_TITLE_WINDOW,
};

// in the order of the options page; of two commands with the same shortcut the first one wins
static SHORTCUT_COMMAND s_shortcut_commands[] = {
	{IDM_OPTIONS, L"Options", NULL, IDS_OPTIONS, SHORTCUT_GROUP_FILE, FALSE},
	{IDM_IMPORT, L"Import", NULL, IDS_IMPORT, SHORTCUT_GROUP_FILE, FALSE},
	{IDM_EXPORT, L"Export", NULL, IDS_EXPORT, SHORTCUT_GROUP_FILE, FALSE},
	{IDM_EXIT, L"Exit", NULL, IDS_EXIT, SHORTCUT_GROUP_FILE, FALSE},

	{IDM_OPENRULESEDITOR, L"AddRule", NULL, IDS_ADD_CONNECTIONRULE, SHORTCUT_GROUP_EDIT, FALSE},
	{IDM_ADD_AUTORULE, L"AddAppRule", NULL, IDS_ADD_APPRULE, SHORTCUT_GROUP_EDIT, FALSE},
	{IDM_ADD_FILE, L"AddApp", NULL, IDS_ADD_FILE, SHORTCUT_GROUP_EDIT, FALSE},
	{IDM_PURGE_UNUSED, L"PurgeUnused", NULL, IDS_PURGE_UNUSED, SHORTCUT_GROUP_EDIT, FALSE},
	{IDM_PURGE_MISSING, L"PurgeMissing", NULL, IDS_PURGE_MISSING, SHORTCUT_GROUP_EDIT, FALSE},
	{IDM_PURGE_TIMERS, L"PurgeTimers", NULL, IDS_PURGE_TIMERS, SHORTCUT_GROUP_EDIT, FALSE},
	{IDM_LOGCLEAR, L"CleanUpLogs", NULL, IDS_LOGCLEARALL, SHORTCUT_GROUP_EDIT, FALSE},
	{IDM_REFRESH, L"Refresh", NULL, IDS_REFRESH, SHORTCUT_GROUP_EDIT, FALSE},

	{IDM_ALWAYSONTOP_CHK, L"AlwaysOnTop", NULL, IDS_ALWAYSONTOP_CHK, SHORTCUT_GROUP_VIEW, FALSE},
	{IDM_SHOWSEARCHBAR_CHK, L"ShowSearchBar", NULL, IDS_SHOWSEARCHBAR_CHK, SHORTCUT_GROUP_VIEW, FALSE},
	{IDM_THEME_SYSTEM, L"ThemeSystem", IDS_THEME, IDS_THEME_SYSTEM, SHORTCUT_GROUP_VIEW, FALSE},
	{IDM_THEME_LIGHT, L"ThemeLight", IDS_THEME, IDS_THEME_LIGHT, SHORTCUT_GROUP_VIEW, FALSE},
	{IDM_THEME_DARK, L"ThemeDark", IDS_THEME, IDS_THEME_DARK, SHORTCUT_GROUP_VIEW, FALSE},
	{IDM_TABPOSITION_TOP, L"TabsTop", NULL, IDS_TABPOSITION_TOP, SHORTCUT_GROUP_VIEW, FALSE},
	{IDM_TABPOSITION_SIDE, L"TabsSidebar", NULL, IDS_TABPOSITION_SIDE, SHORTCUT_GROUP_VIEW, FALSE},
	{IDM_TABICONS_CHK, L"TabsIcons", NULL, IDS_TABICONS, SHORTCUT_GROUP_VIEW, FALSE},
	{IDM_TABTITLES_CHK, L"TabsTitles", NULL, IDS_TABTITLES, SHORTCUT_GROUP_VIEW, FALSE},
	{IDM_TABUSEACCENT_CHK, L"StyleAccent", IDS_STYLE, IDS_TABUSEACCENT, SHORTCUT_GROUP_VIEW, FALSE},
	{IDM_TABSTYLE_SEPARATE, L"StyleSeparate", IDS_STYLE, IDS_TABSTYLE_SEPARATE, SHORTCUT_GROUP_VIEW, FALSE},
	{IDM_TABSTYLE_GROUPED, L"StyleGrouped", IDS_STYLE, IDS_TABSTYLE_GROUPED, SHORTCUT_GROUP_VIEW, FALSE},
	{IDM_TABINDICATOR_FILL, L"StyleFill", IDS_STYLE, IDS_TABINDICATOR_FILL, SHORTCUT_GROUP_VIEW, FALSE},
	{IDM_TABINDICATOR_BAR, L"StyleBar", IDS_STYLE, IDS_TABINDICATOR_BAR, SHORTCUT_GROUP_VIEW, FALSE},
	{IDM_GROUPSTYLE_CARD, L"StyleSectionsCard", IDS_STYLE, IDS_GROUPSTYLE_CARD, SHORTCUT_GROUP_VIEW, FALSE},
	{IDM_GROUPSTYLE_LINE, L"StyleSectionsLine", IDS_STYLE, IDS_GROUPSTYLE_LINE, SHORTCUT_GROUP_VIEW, FALSE},
	{IDM_SIZE_SMALL, L"IconsSmall", IDS_TITLE_LISTS, IDS_ICONSSMALL, SHORTCUT_GROUP_VIEW, FALSE},
	{IDM_SIZE_MEDIUM, L"IconsMedium", IDS_TITLE_LISTS, IDS_ICONSMEDIUM, SHORTCUT_GROUP_VIEW, FALSE},
	{IDM_SIZE_LARGE, L"IconsLarge", IDS_TITLE_LISTS, IDS_ICONSLARGE, SHORTCUT_GROUP_VIEW, FALSE},
	{IDM_SIZE_EXTRALARGE, L"IconsExtraLarge", IDS_TITLE_LISTS, IDS_ICONSEXTRALARGE, SHORTCUT_GROUP_VIEW, FALSE},
	{IDM_COLORSTYLE_ROW, L"HighlightRow", IDS_TITLE_LISTS, IDS_COLORSTYLE_ROW, SHORTCUT_GROUP_VIEW, FALSE},
	{IDM_COLORSTYLE_STRIPES, L"HighlightStripes", IDS_TITLE_LISTS, IDS_COLORSTYLE_STRIPES, SHORTCUT_GROUP_VIEW, FALSE},
	{IDM_ICONSISHIDDEN, L"ShowFileIcons", IDS_TITLE_LISTS, IDS_SHOWFILEICONS_CHK, SHORTCUT_GROUP_VIEW, FALSE},
	{IDM_FONT, L"Font", IDS_TITLE_LISTS, IDS_FONT, SHORTCUT_GROUP_VIEW, FALSE},

	{IDM_RESETALL, L"ResetAll", NULL, IDS_RESETALL, SHORTCUT_GROUP_SETTINGS, FALSE},

	{IDM_MANUAL, L"Manual", NULL, IDS_MANUAL, SHORTCUT_GROUP_HELP, FALSE},
	{IDM_CHECKUPDATES, L"CheckUpdates", NULL, IDS_CHECKUPDATES, SHORTCUT_GROUP_HELP, FALSE},
	{IDM_ABOUT, L"About", NULL, IDS_ABOUT, SHORTCUT_GROUP_HELP, FALSE},

	{IDM_TRAY_START, L"ToggleFilters", NULL, IDS_SHORTCUT_TOGGLEFILTERS, SHORTCUT_GROUP_TOOLBAR, FALSE},
	{IDM_LOCKDOWN_NORMAL, L"NetworkAccessNormal", IDS_LOCKDOWN, IDS_LOCKDOWN_NORMAL, SHORTCUT_GROUP_TOOLBAR, FALSE},
	{IDM_LOCKDOWN_RESTRICTED, L"NetworkAccessTrusted", IDS_LOCKDOWN, IDS_LOCKDOWN_RESTRICTED, SHORTCUT_GROUP_TOOLBAR, FALSE},
	{IDM_LOCKDOWN_INBOUND, L"NetworkAccessBlockInbound", IDS_LOCKDOWN, IDS_LOCKDOWN_INBOUND, SHORTCUT_GROUP_TOOLBAR, FALSE},
	{IDM_LOCKDOWN_OUTBOUND, L"NetworkAccessBlockOutbound", IDS_LOCKDOWN, IDS_LOCKDOWN_OUTBOUND, SHORTCUT_GROUP_TOOLBAR, FALSE},
	{IDM_LOCKDOWN_ALL, L"NetworkAccessBlockAll", IDS_LOCKDOWN, IDS_LOCKDOWN_ALL, SHORTCUT_GROUP_TOOLBAR, FALSE},
	{IDM_ENABLENOTIFICATIONS_CHK, L"Notifications", NULL, IDS_ENABLENOTIFICATIONS_CHK, SHORTCUT_GROUP_TOOLBAR, FALSE},
	{IDM_TRAY_ENABLELOG_CHK, L"WriteFileLog", NULL, IDS_ENABLELOG_CHK, SHORTCUT_GROUP_TOOLBAR, FALSE},
	{IDM_TRAY_LOGSHOW, L"ShowFileLog", NULL, IDS_FILELOGSHOW, SHORTCUT_GROUP_TOOLBAR, FALSE},
	{IDM_TRAY_LOGCLEAR, L"ClearFileLog", NULL, IDS_FILELOGCLEAR, SHORTCUT_GROUP_TOOLBAR, FALSE},
	{IDM_DONATE, L"Donate", NULL, IDS_DONATE, SHORTCUT_GROUP_TOOLBAR, FALSE},

	{IDM_TRAY_SHOW, L"ShowHide", NULL, IDS_TRAY_SHOW, SHORTCUT_GROUP_TRAY, FALSE},
	{IDM_TRAY_ENABLENOTIFICATIONSSOUND_CHK, L"NotificationSound", NULL, IDS_NOTIFICATIONSOUND_CHK, SHORTCUT_GROUP_TRAY, FALSE},
	{IDM_NOTIFICATIONFULLSCREENSILENTMODE_CHK, L"FullScreenSilentMode", NULL, IDS_NOTIFICATIONFULLSCREENSILENTMODE_CHK, SHORTCUT_GROUP_TRAY, FALSE},
	{IDM_TRAY_LOGSHOW_ERR, L"ShowErrorLog", IDS_TRAY_LOGERR, IDS_LOGSHOW, SHORTCUT_GROUP_TRAY, FALSE},
	{IDM_TRAY_LOGCLEAR_ERR, L"ClearErrorLog", IDS_TRAY_LOGERR, IDS_LOGCLEAR, SHORTCUT_GROUP_TRAY, FALSE},

	{IDM_TAB_NEXT, L"TabNext", NULL, IDS_TAB_NEXT, SHORTCUT_GROUP_TABS, FALSE},
	{IDM_TAB_PREV, L"TabPrevious", NULL, IDS_TAB_PREV, SHORTCUT_GROUP_TABS, FALSE},
	{IDM_TAB_GOTO_1, L"TabApps", NULL, IDS_TAB_APPS_LONG, SHORTCUT_GROUP_TABS, FALSE},
	{IDM_TAB_GOTO_2, L"TabUwpApps", NULL, IDS_TAB_PACKAGES_LONG, SHORTCUT_GROUP_TABS, FALSE},
	{IDM_TAB_GOTO_3, L"TabServices", NULL, IDS_TAB_SERVICES_LONG, SHORTCUT_GROUP_TABS, FALSE},
	{IDM_TAB_GOTO_4, L"TabTrustedApps", NULL, IDS_TAB_TRUSTED_LONG, SHORTCUT_GROUP_TABS, FALSE},
	{IDM_TAB_GOTO_5, L"TabSystemRules", NULL, IDS_TAB_SYSTEMRULES_LONG, SHORTCUT_GROUP_TABS, FALSE},
	{IDM_TAB_GOTO_6, L"TabUserRules", NULL, IDS_TAB_USERRULES_LONG, SHORTCUT_GROUP_TABS, FALSE},
	{IDM_TAB_GOTO_7, L"TabBlocklistRules", NULL, IDS_TAB_BLOCKLIST_LONG, SHORTCUT_GROUP_TABS, FALSE},
	{IDM_TAB_GOTO_8, L"TabFilterLog", NULL, IDS_TAB_LOG_LONG, SHORTCUT_GROUP_TABS, FALSE},
	{IDM_TAB_GOTO_9, L"TabConnections", NULL, IDS_TAB_NETWORK_LONG, SHORTCUT_GROUP_TABS, FALSE},

	{IDM_PROPERTIES, L"Properties", NULL, IDS_EDIT2, SHORTCUT_GROUP_LISTS, FALSE},
	{IDM_DELETE, L"Delete", NULL, IDS_DELETE, SHORTCUT_GROUP_LISTS, FALSE},
	{IDM_EXPLORE, L"OpenFolder", NULL, IDS_EXPLORE, SHORTCUT_GROUP_LISTS, FALSE},
	{IDM_SELECT_ALL, L"SelectAll", NULL, IDS_SELECT_ALL, SHORTCUT_GROUP_LISTS, TRUE},
	{IDM_COPY, L"Copy", NULL, IDS_COPY, SHORTCUT_GROUP_LISTS, TRUE},
	{IDM_CHECK, L"Enable", NULL, IDS_CHECK, SHORTCUT_GROUP_LISTS, FALSE},
	{IDM_UNCHECK, L"Disable", NULL, IDS_UNCHECK, SHORTCUT_GROUP_LISTS, FALSE},
	{IDM_CLONE, L"Clone", NULL, IDS_CLONE, SHORTCUT_GROUP_LISTS, FALSE},
	{IDM_LOCKDOWN_ALLOW, L"MarkTrusted", NULL, IDS_LOCKDOWN_ALLOW, SHORTCUT_GROUP_LISTS, FALSE},
	{IDM_TRUSTED_ADD, L"AddTrusted", NULL, IDS_TRUSTED_ADD, SHORTCUT_GROUP_LISTS, FALSE},
	{IDM_DISABLENOTIFICATIONS, L"DisableNotifications", NULL, IDS_DISABLENOTIFICATIONS, SHORTCUT_GROUP_LISTS, FALSE},
	{IDM_EXCLUDEFROMLOG, L"ExcludeFromLog", NULL, IDS_EXCLUDEFROMLOG, SHORTCUT_GROUP_LISTS, FALSE},
	{IDM_HIDEINCONNECTIONS, L"HideInConnections", NULL, IDS_HIDEINCONNECTIONS, SHORTCUT_GROUP_LISTS, FALSE},
	{IDM_SHOWHIDDENCONNECTIONS, L"ShowHiddenConnections", NULL, IDS_SHOWHIDDENCONNECTIONS, SHORTCUT_GROUP_LISTS, FALSE},
	{IDM_NOTIFYONCONNECT, L"NotifyOnConnect", NULL, IDS_NOTIFYONCONNECT, SHORTCUT_GROUP_LISTS, FALSE},
	{IDM_DISABLEREMOVAL, L"DisableRemoval", NULL, IDS_DISABLEREMOVAL, SHORTCUT_GROUP_LISTS, FALSE},
	{IDM_DISABLETIMER, L"DisableTimer", NULL, IDS_DISABLETIMER, SHORTCUT_GROUP_LISTS, FALSE},

	{IDM_FIND, L"Find", NULL, IDS_FIND, SHORTCUT_GROUP_WINDOW, FALSE},
	{IDM_ZOOM, L"Zoom", NULL, IDS_ZOOM, SHORTCUT_GROUP_WINDOW, FALSE},
	{IDM_COPY_ALL, L"CopyAllDetails", NULL, IDS_COPY_ALL, SHORTCUT_GROUP_WINDOW, FALSE},
};

#define SHORTCUT_COUNT RTL_NUMBER_OF (s_shortcut_commands)

static CONST SHORTCUT_KEYNAME s_shortcut_keynames[] = {
	{VK_DELETE, L"Del", IDS_KEY_DEL},
	{VK_INSERT, L"Ins", IDS_KEY_INS},
	{VK_RETURN, L"Enter", IDS_KEY_ENTER},
	{VK_HOME, L"Home", IDS_KEY_HOME},
	{VK_END, L"End", IDS_KEY_END},
	{VK_PRIOR, L"PgUp", IDS_KEY_PGUP},
	{VK_NEXT, L"PgDn", IDS_KEY_PGDN},
	{VK_SPACE, L"Space", IDS_KEY_SPACE},
	{VK_TAB, L"Tab", IDS_KEY_TAB},
	{VK_ESCAPE, L"Esc", IDS_KEY_ESC},
	{VK_BACK, L"Backspace", IDS_KEY_BACKSPACE},
	{VK_LEFT, L"Left", IDS_KEY_LEFT},
	{VK_RIGHT, L"Right", IDS_KEY_RIGHT},
	{VK_UP, L"Up", IDS_KEY_UP},
	{VK_DOWN, L"Down", IDS_KEY_DOWN},
	{VK_PAUSE, L"Pause", IDS_KEY_PAUSE},
	{VK_OEM_PLUS, L"OemPlus", NULL},
	{VK_OEM_COMMA, L"OemComma", NULL},
	{VK_OEM_MINUS, L"OemMinus", NULL},
	{VK_OEM_PERIOD, L"OemPeriod", NULL},
	{VK_OEM_1, L"Oem1", NULL},
	{VK_OEM_2, L"Oem2", NULL},
	{VK_OEM_3, L"Oem3", NULL},
	{VK_OEM_4, L"Oem4", NULL},
	{VK_OEM_5, L"Oem5", NULL},
	{VK_OEM_6, L"Oem6", NULL},
	{VK_OEM_7, L"Oem7", NULL},
	{VK_OEM_8, L"Oem8", NULL},
	{VK_OEM_102, L"Oem102", NULL},
	{VK_MULTIPLY, L"NumMultiply", NULL},
	{VK_ADD, L"NumAdd", NULL},
	{VK_SUBTRACT, L"NumSubtract", NULL},
	{VK_DECIMAL, L"NumDecimal", NULL},
	{VK_DIVIDE, L"NumDivide", NULL},
};

static SHORTCUT_KEY s_shortcut_defaults[SHORTCUT_COUNT] = {0};
static SHORTCUT_KEY s_shortcut_current[SHORTCUT_COUNT] = {0};
static BOOLEAN s_shortcut_is_initialized = FALSE;

static HFONT s_shortcut_boldfont = NULL;
static LONG s_shortcut_boldheight = 0;

static BOOLEAN shortcuts_isequal (
	_In_ PSHORTCUT_KEY key1,
	_In_ PSHORTCUT_KEY key2
)
{
	if (!key1->key && !key2->key)
		return TRUE;

	return (key1->key == key2->key && key1->modifiers == key2->modifiers);
}

static BOOLEAN shortcuts_ismodifierkey (
	_In_ WORD key
)
{
	switch (key)
	{
		case VK_CONTROL:
		case VK_LCONTROL:
		case VK_RCONTROL:
		case VK_SHIFT:
		case VK_LSHIFT:
		case VK_RSHIFT:
		case VK_MENU:
		case VK_LMENU:
		case VK_RMENU:
		case VK_LWIN:
		case VK_RWIN:
		{
			return TRUE;
		}
	}

	return FALSE;
}

static BOOLEAN shortcuts_ischarkey (
	_In_ WORD key
)
{
	if ((key >= 'A' && key <= 'Z') || (key >= '0' && key <= '9'))
		return TRUE;

	if (key >= VK_NUMPAD0 && key <= VK_DIVIDE)
		return TRUE;

	if ((key >= VK_OEM_1 && key <= VK_OEM_3) || (key >= VK_OEM_4 && key <= VK_OEM_8) || key == VK_OEM_102)
		return TRUE;

	return (key == VK_SPACE);
}

static BOOLEAN shortcuts_isreserved (
	_In_ BYTE modifiers,
	_In_ WORD key
)
{
	BOOLEAN is_ctrl = !!(modifiers & FCONTROL);
	BOOLEAN is_shift = !!(modifiers & FSHIFT);
	BOOLEAN is_alt = !!(modifiers & FALT);

	if (!key || shortcuts_ismodifierkey (key))
		return TRUE;

	switch (key)
	{
		case VK_ESCAPE:
		case VK_APPS:
		case VK_SNAPSHOT:
		case VK_NUMLOCK:
		case VK_CAPITAL:
		case VK_SCROLL:
		case VK_PROCESSKEY:
		case VK_PACKET:
		{
			return TRUE;
		}

		case VK_F4:
		{
			// Alt+F4 closes the window as the X does, Ctrl+F4 closes a document window
			return (is_ctrl || is_alt);
		}

		case VK_TAB:
		{
			// Tab and Shift+Tab move the focus, Alt+Tab switches windows
			return !is_ctrl || is_alt;
		}

		case VK_SPACE:
		{
			// Alt+Space opens the window menu
			if (is_alt)
				return TRUE;

			break;
		}

		case VK_F10:
		{
			// F10 opens the menu bar, Shift+F10 the context menu
			return (!is_ctrl && !is_alt);
		}

		case VK_BACK:
		{
			return (!is_ctrl && !is_alt);
		}

		case VK_LEFT:
		case VK_RIGHT:
		case VK_UP:
		case VK_DOWN:
		case VK_HOME:
		case VK_END:
		case VK_PRIOR:
		case VK_NEXT:
		{
			return !is_alt;
		}

		case VK_OEM_MINUS:
		case VK_SUBTRACT:
		{
			// Alt+- opens the window menu of a document window
			if (is_alt && !is_ctrl)
				return TRUE;

			break;
		}

		case 'A':
		case 'C':
		case 'V':
		case 'X':
		case 'Z':
		{
			if (is_ctrl && !is_shift && !is_alt)
				return TRUE;

			break;
		}
	}

	if (!is_ctrl && !is_alt && shortcuts_ischarkey (key))
		return TRUE;

	return FALSE;
}

static LPCWSTR shortcuts_getkeyconfigname (
	_In_ WORD key
)
{
	for (ULONG_PTR i = 0; i < RTL_NUMBER_OF (s_shortcut_keynames); i++)
	{
		if (s_shortcut_keynames[i].key == key)
			return s_shortcut_keynames[i].config_name;
	}

	return NULL;
}

static VOID shortcuts_formatconfigkey (
	_In_ WORD key,
	_Out_writes_ (buffer_size) LPWSTR buffer,
	_In_ ULONG_PTR buffer_size
)
{
	LPCWSTR name;

	if ((key >= 'A' && key <= 'Z') || (key >= '0' && key <= '9'))
	{
		r_str_printf (buffer, buffer_size, L"%c", (WCHAR)key);
	}
	else if (key >= VK_F1 && key <= VK_F24)
	{
		r_str_printf (buffer, buffer_size, L"F%d", key - VK_F1 + 1);
	}
	else if (key >= VK_NUMPAD0 && key <= VK_NUMPAD9)
	{
		r_str_printf (buffer, buffer_size, L"Num%d", key - VK_NUMPAD0);
	}
	else if ((name = shortcuts_getkeyconfigname (key)) != NULL)
	{
		r_str_copy (buffer, buffer_size, name);
	}
	else
	{
		r_str_printf (buffer, buffer_size, L"VK%02X", key);
	}
}

static VOID shortcuts_formatdisplaykey (
	_In_ WORD key,
	_Out_writes_ (buffer_size) LPWSTR buffer,
	_In_ ULONG_PTR buffer_size
)
{
	UINT chr;

	for (ULONG_PTR i = 0; i < RTL_NUMBER_OF (s_shortcut_keynames); i++)
	{
		if (s_shortcut_keynames[i].key == key && s_shortcut_keynames[i].locale_id)
		{
			r_str_copy (buffer, buffer_size, r_locale_getstring (s_shortcut_keynames[i].locale_id));
			return;
		}
	}

	if (key >= VK_NUMPAD0 && key <= VK_NUMPAD9)
	{
		r_str_printf (buffer, buffer_size, L"%s %d", r_locale_getstring (IDS_KEY_NUM), key - VK_NUMPAD0);
		return;
	}

	chr = MapVirtualKeyW (key, MAPVK_VK_TO_CHAR) & 0x7FFFFFFF; // the high bit marks a dead key

	if (key >= VK_MULTIPLY && key <= VK_DIVIDE && chr)
	{
		r_str_printf (buffer, buffer_size, L"%s %c", r_locale_getstring (IDS_KEY_NUM), (WCHAR)chr);
		return;
	}

	if (!(key >= VK_F1 && key <= VK_F24) && chr > L' ')
	{
		r_str_printf (buffer, buffer_size, L"%c", (WCHAR)(ULONG_PTR)CharUpperW ((LPWSTR)(ULONG_PTR)(WCHAR)chr));
		return;
	}

	shortcuts_formatconfigkey (key, buffer, buffer_size);
}

static VOID shortcuts_formatex (
	_In_ BYTE modifiers,
	_In_ WORD key,
	_In_ BOOLEAN is_config,
	_Out_writes_ (buffer_size) LPWSTR buffer,
	_In_ ULONG_PTR buffer_size
)
{
	WCHAR key_name[64] = {0};

	*buffer = UNICODE_NULL;

	if (modifiers & FCONTROL)
	{
		r_str_append (buffer, buffer_size, is_config ? L"Ctrl" : r_locale_getstring (IDS_KEY_CTRL));
		r_str_append (buffer, buffer_size, L"+");
	}

	if (modifiers & FSHIFT)
	{
		r_str_append (buffer, buffer_size, is_config ? L"Shift" : r_locale_getstring (IDS_KEY_SHIFT));
		r_str_append (buffer, buffer_size, L"+");
	}

	if (modifiers & FALT)
	{
		r_str_append (buffer, buffer_size, is_config ? L"Alt" : r_locale_getstring (IDS_KEY_ALT));
		r_str_append (buffer, buffer_size, L"+");
	}

	if (!key)
		return;

	if (is_config)
	{
		shortcuts_formatconfigkey (key, key_name, RTL_NUMBER_OF (key_name));
	}
	else
	{
		shortcuts_formatdisplaykey (key, key_name, RTL_NUMBER_OF (key_name));
	}

	r_str_append (buffer, buffer_size, key_name);
}

VOID shortcuts_formatkey (
	_In_ BYTE modifiers,
	_In_ WORD key,
	_Out_writes_ (buffer_size) LPWSTR buffer,
	_In_ ULONG_PTR buffer_size
)
{
	shortcuts_formatex (modifiers, key, FALSE, buffer, buffer_size);
}

static BOOLEAN shortcuts_parse (
	_In_ LPCWSTR string,
	_Out_ PSHORTCUT_KEY result
)
{
	WCHAR buffer[64];
	LPWSTR token;
	LPWSTR next;
	LPWSTR plus;
	BYTE modifiers = 0;
	WORD key = 0;
	ULONG value;

	result->modifiers = 0;
	result->key = 0;

	r_str_copy (buffer, RTL_NUMBER_OF (buffer), string);

	token = buffer;

	while (TRUE)
	{
		plus = wcschr (token, L'+');

		if (!plus)
			break;

		*plus = UNICODE_NULL;
		next = plus + 1;

		if (_wcsicmp (token, L"Ctrl") == 0)
		{
			modifiers |= FCONTROL;
		}
		else if (_wcsicmp (token, L"Shift") == 0)
		{
			modifiers |= FSHIFT;
		}
		else if (_wcsicmp (token, L"Alt") == 0)
		{
			modifiers |= FALT;
		}
		else
		{
			return FALSE;
		}

		token = next;
	}

	if (!*token)
		return FALSE;

	if (!token[1] && ((token[0] >= L'A' && token[0] <= L'Z') || (token[0] >= L'a' && token[0] <= L'z') || (token[0] >= L'0' && token[0] <= L'9')))
	{
		key = (WORD)towupper (token[0]);
	}
	else if ((token[0] == L'F' || token[0] == L'f') && iswdigit (token[1]))
	{
		value = wcstoul (token + 1, &next, 10);

		if (*next || value < 1 || value > 24)
			return FALSE;

		key = (WORD)(VK_F1 + value - 1);
	}
	else if (_wcsnicmp (token, L"Num", 3) == 0 && iswdigit (token[3]) && !token[4])
	{
		key = (WORD)(VK_NUMPAD0 + (token[3] - L'0'));
	}
	else if (_wcsnicmp (token, L"VK", 2) == 0 && token[2])
	{
		value = wcstoul (token + 2, &next, 16);

		if (*next || !value || value > 0xFE)
			return FALSE;

		key = (WORD)value;
	}
	else
	{
		for (ULONG_PTR i = 0; i < RTL_NUMBER_OF (s_shortcut_keynames); i++)
		{
			if (_wcsicmp (token, s_shortcut_keynames[i].config_name) == 0)
			{
				key = s_shortcut_keynames[i].key;
				break;
			}
		}

		if (!key)
			return FALSE;
	}

	result->modifiers = modifiers;
	result->key = key;

	return TRUE;
}

static ULONG_PTR shortcuts_findcommand (
	_In_ UINT command_id
)
{
	for (ULONG_PTR i = 0; i < SHORTCUT_COUNT; i++)
	{
		if (s_shortcut_commands[i].command_id == command_id)
			return i;
	}

	return SHORTCUT_NOTFOUND;
}

static ULONG_PTR shortcuts_findowner (
	_In_ PSHORTCUT_KEY key,
	_In_ ULONG_PTR exclude_index
)
{
	if (!key->key)
		return SHORTCUT_NOTFOUND;

	for (ULONG_PTR i = 0; i < SHORTCUT_COUNT; i++)
	{
		if (i != exclude_index && shortcuts_isequal (&s_shortcut_current[i], key))
			return i;
	}

	return SHORTCUT_NOTFOUND;
}

static VOID shortcuts_getlabel (
	_In_ ULONG_PTR index,
	_Out_writes_ (buffer_size) LPWSTR buffer,
	_In_ ULONG_PTR buffer_size
)
{
	PSHORTCUT_COMMAND command = &s_shortcut_commands[index];
	LPWSTR text;

	text = r_locale_getstring (command->locale_id);

	if (command->prefix_id)
	{
		r_str_printf (buffer, buffer_size, L"%s: %s", r_locale_getstring (command->prefix_id), text);
	}
	else
	{
		r_str_copy (buffer, buffer_size, text);
	}
}

static LPCWSTR shortcuts_getformat (
	_In_ LPWSTR uid,
	_In_ ULONG count
)
{
	LPCWSTR format;

	format = r_locale_getstring (uid);

	if (r_str_isstringformat (format, count))
		return format;

	format = r_locale_resolvefallback (uid);

	if (r_str_isstringformat (format, count))
		return format;

	return (count == 1) ? L"%s" : L"%s %s";
}

static VOID shortcuts_save (
	_In_ ULONG_PTR index
)
{
	WCHAR buffer[64];

	if (shortcuts_isequal (&s_shortcut_current[index], &s_shortcut_defaults[index]))
	{
		// only what differs from the default is stored
		r_config_setstring (s_shortcut_commands[index].config_name, NULL, CFG_SECTION_SHORTCUTS);
	}
	else if (!s_shortcut_current[index].key)
	{
		r_config_setstring (s_shortcut_commands[index].config_name, SHORTCUTS_CONFIG_NONE, CFG_SECTION_SHORTCUTS);
	}
	else
	{
		shortcuts_formatex (s_shortcut_current[index].modifiers, s_shortcut_current[index].key, TRUE, buffer, RTL_NUMBER_OF (buffer));

		r_config_setstring (s_shortcut_commands[index].config_name, buffer, CFG_SECTION_SHORTCUTS);
	}
}

static VOID shortcuts_load ()
{
	SHORTCUT_KEY key;
	LPACCEL accel;
	HACCEL haccel;
	PR_STRING string;
	ULONG_PTR index;
	INT count;

	RtlZeroMemory (s_shortcut_defaults, sizeof (s_shortcut_defaults));

	haccel = LoadAcceleratorsW (r_sys_getimagebase (), MAKEINTRESOURCE (IDA_MAIN));

	if (haccel)
	{
		count = CopyAcceleratorTableW (haccel, NULL, 0);

		if (count > 0)
		{
			accel = r_mem_allocate (count * sizeof (ACCEL));

			count = CopyAcceleratorTableW (haccel, accel, count);

			for (INT i = 0; i < count; i++)
			{
				index = shortcuts_findcommand (accel[i].cmd);

				if (index == SHORTCUT_NOTFOUND || s_shortcut_defaults[index].key)
					continue;

				s_shortcut_defaults[index].modifiers = (BYTE)(accel[i].fVirt & SHORTCUT_MODIFIERS);
				s_shortcut_defaults[index].key = accel[i].key;
			}

			r_mem_free (accel);
		}

		DestroyAcceleratorTable (haccel);
	}

	for (ULONG_PTR i = 0; i < SHORTCUT_COUNT; i++)
	{
		s_shortcut_current[i] = s_shortcut_defaults[i];

		if (s_shortcut_commands[i].is_fixed)
			continue;

		string = r_config_getstring (s_shortcut_commands[i].config_name, NULL, CFG_SECTION_SHORTCUTS);

		if (!string)
			continue;

		if (_wcsicmp (string->buffer, SHORTCUTS_CONFIG_NONE) == 0)
		{
			s_shortcut_current[i].modifiers = 0;
			s_shortcut_current[i].key = 0;
		}
		else if (shortcuts_parse (string->buffer, &key) && !shortcuts_isreserved (key.modifiers, key.key))
		{
			s_shortcut_current[i] = key;
		}

		r_obj_dereference (string);
	}
}

static VOID shortcuts_ensureinitialized ()
{
	if (s_shortcut_is_initialized)
		return;

	shortcuts_load ();

	s_shortcut_is_initialized = TRUE;
}

static VOID shortcuts_buildtable ()
{
	ACCEL accel[SHORTCUT_COUNT];
	HACCEL haccel;
	INT count = 0;

	shortcuts_ensureinitialized ();

	for (ULONG_PTR i = 0; i < SHORTCUT_COUNT; i++)
	{
		if (!s_shortcut_current[i].key || shortcuts_findowner (&s_shortcut_current[i], i) < i)
			continue;

		accel[count].fVirt = FVIRTKEY | FNOINVERT | s_shortcut_current[i].modifiers;
		accel[count].key = s_shortcut_current[i].key;
		accel[count].cmd = (WORD)s_shortcut_commands[i].command_id;

		count += 1;
	}

	haccel = count ? CreateAcceleratorTableW (accel, count) : NULL;

	r_wnd_setaccelerator (haccel);
}

VOID shortcuts_apply ()
{
	HWND hmain;

	shortcuts_buildtable ();

	hmain = app_frame_gethwnd ();

	if (hmain)
		menus_localizeshortcuts (hmain);
}

// at the start, before the window is localized
VOID shortcuts_initialize ()
{
	s_shortcut_is_initialized = FALSE;

	shortcuts_buildtable ();
}

_Success_ (return)
BOOLEAN shortcuts_gettext (
	_In_ UINT command_id,
	_Out_writes_ (buffer_size) LPWSTR buffer,
	_In_ ULONG_PTR buffer_size
)
{
	ULONG_PTR index;

	shortcuts_ensureinitialized ();

	*buffer = UNICODE_NULL;

	index = shortcuts_findcommand (command_id);

	if (index == SHORTCUT_NOTFOUND || !s_shortcut_current[index].key)
		return FALSE;

	if (shortcuts_findowner (&s_shortcut_current[index], index) < index)
		return FALSE;

	shortcuts_formatkey (s_shortcut_current[index].modifiers, s_shortcut_current[index].key, buffer, buffer_size);

	return TRUE;
}

VOID shortcuts_applymenu (
	_In_opt_ HMENU hmenu
)
{
	MENUITEMINFOW mii;
	WCHAR text[256];
	WCHAR keys[64];
	LPWSTR tab;
	INT count;

	if (!hmenu)
		return;

	count = GetMenuItemCount (hmenu);

	for (INT i = 0; i < count; i++)
	{
		RtlZeroMemory (&mii, sizeof (mii));

		mii.cbSize = sizeof (mii);
		mii.fMask = MIIM_ID | MIIM_SUBMENU | MIIM_FTYPE;

		if (!GetMenuItemInfoW (hmenu, (UINT)i, TRUE, &mii))
			continue;

		if (mii.hSubMenu)
		{
			shortcuts_applymenu (mii.hSubMenu);
			continue;
		}

		if ((mii.fType & MFT_SEPARATOR) || shortcuts_findcommand (mii.wID) == SHORTCUT_NOTFOUND)
			continue;

		RtlZeroMemory (&mii, sizeof (mii));

		mii.cbSize = sizeof (mii);
		mii.fMask = MIIM_STRING;
		mii.dwTypeData = text;
		mii.cch = RTL_NUMBER_OF (text);

		if (!GetMenuItemInfoW (hmenu, (UINT)i, TRUE, &mii))
			continue;

		tab = wcschr (text, L'\t');

		if (tab)
			*tab = UNICODE_NULL;

		if (shortcuts_gettext (GetMenuItemID (hmenu, i), keys, RTL_NUMBER_OF (keys)))
		{
			r_str_append (text, RTL_NUMBER_OF (text), L"\t");
			r_str_append (text, RTL_NUMBER_OF (text), keys);
		}

		RtlZeroMemory (&mii, sizeof (mii));

		mii.cbSize = sizeof (mii);
		mii.fMask = MIIM_STRING;
		mii.dwTypeData = text;

		SetMenuItemInfoW (hmenu, (UINT)i, TRUE, &mii);
	}
}

VOID shortcuts_gotab (
	_In_ HWND hwnd,
	_In_ INT ctrl_id
)
{
	static CONST INT listview_ids[] = {
		IDC_APPS_PROGRAM,
		IDC_APPS_UWP,
		IDC_APPS_SERVICE,
		IDC_APPS_TRUSTED,
		IDC_RULES_SYSTEM,
		IDC_RULES_CUSTOM,
		IDC_RULES_BLOCKLIST,
		IDC_LOG,
		IDC_NETWORK,
	};

	PITEM_TAB_CONTEXT tab_context;
	INT index;

	index = ctrl_id - IDM_TAB_GOTO_1;

	if (index < 0 || index >= (INT)RTL_NUMBER_OF (listview_ids))
		return;

	for (INT i = 0; i < r_tab_getitemcount (hwnd, IDC_TAB); i++)
	{
		tab_context = listview_getcontext (hwnd, i);

		// "Custom" names either of its two lists
		if (tab_context && (tab_context->listview_id == listview_ids[index] || (listview_ids[index] == IDC_RULES_CUSTOM && userrules_islistview (tab_context->listview_id))))
		{
			if (r_tab_getcurrentitem (hwnd, IDC_TAB) != i)
				r_tab_selectitem (hwnd, IDC_TAB, i);

			return;
		}
	}
}

_Success_ (return)
static BOOLEAN shortcuts_getmnemonicmenu (
	_In_ BYTE modifiers,
	_In_ WORD key,
	_Out_writes_ (buffer_size) LPWSTR buffer,
	_In_ ULONG_PTR buffer_size
)
{
	WCHAR text[128];
	HMENU hmenu;
	HWND hmain;
	LPWSTR amp;
	WCHAR mnemonic;
	ULONG_PTR length = 0;
	INT count;

	if (modifiers != FALT || !((key >= 'A' && key <= 'Z') || (key >= '0' && key <= '9')))
		return FALSE;

	hmain = app_frame_gethwnd ();
	hmenu = hmain ? GetMenu (hmain) : NULL;

	if (!hmenu)
		return FALSE;

	count = GetMenuItemCount (hmenu);

	for (INT i = 0; i < count; i++)
	{
		if (!GetMenuStringW (hmenu, (UINT)i, text, RTL_NUMBER_OF (text), MF_BYPOSITION) || !text[0])
			continue;

		amp = wcschr (text, L'&');
		mnemonic = (amp && amp[1]) ? amp[1] : text[0];

		if ((WCHAR)(ULONG_PTR)CharUpperW ((LPWSTR)(ULONG_PTR)mnemonic) != (WCHAR)key)
			continue;

		for (LPWSTR ptr = text; *ptr && length + 1 < buffer_size; ptr++)
		{
			if (*ptr != L'&')
				buffer[length++] = *ptr;
		}

		buffer[length] = UNICODE_NULL;

		return TRUE;
	}

	return FALSE;
}

static BYTE shortcuts_getmodifierstate ()
{
	BYTE modifiers = 0;

	if (GetKeyState (VK_CONTROL) < 0)
		modifiers |= FCONTROL;

	if (GetKeyState (VK_SHIFT) < 0)
		modifiers |= FSHIFT;

	if (GetKeyState (VK_MENU) < 0)
		modifiers |= FALT;

	return modifiers;
}

static VOID shortcuts_capture_settext (
	_In_ HWND hwnd,
	_In_ PSHORTCUT_EDIT_CONTEXT context,
	_In_ BYTE modifiers
)
{
	WCHAR buffer[128];

	if (context->is_complete)
	{
		shortcuts_formatkey (context->key.modifiers, context->key.key, buffer, RTL_NUMBER_OF (buffer));
	}
	else
	{
		shortcuts_formatkey (modifiers, 0, buffer, RTL_NUMBER_OF (buffer));
	}

	SetWindowTextW (hwnd, buffer);

	SendMessageW (hwnd, EM_SETSEL, (WPARAM)-1, (LPARAM)-1);
}

static LRESULT CALLBACK shortcuts_capture_subclassproc (
	_In_ HWND hwnd,
	_In_ UINT msg,
	_In_ WPARAM wparam,
	_In_ LPARAM lparam,
	_In_ UINT_PTR subclass_id,
	_In_ DWORD_PTR ref_data
)
{
	PSHORTCUT_EDIT_CONTEXT context = (PSHORTCUT_EDIT_CONTEXT)ref_data;
	BYTE modifiers;
	WORD key;

	switch (msg)
	{
		case WM_GETDLGCODE:
		{
			return DLGC_WANTALLKEYS | DLGC_WANTCHARS | DLGC_WANTMESSAGE;
		}

		case WM_KEYDOWN:
		case WM_SYSKEYDOWN:
		{
			key = (WORD)wparam;
			modifiers = shortcuts_getmodifierstate ();

			if ((key == VK_ESCAPE || key == VK_RETURN) && !modifiers)
			{
				PostMessageW (GetParent (hwnd), WM_COMMAND, MAKEWPARAM ((key == VK_ESCAPE) ? IDCANCEL : IDOK, BN_CLICKED), 0);
				return 0;
			}

			if (key == VK_PROCESSKEY || key == VK_PACKET || key == VK_LWIN || key == VK_RWIN)
				return 0;

			if (shortcuts_ismodifierkey (key))
			{
				context->is_complete = FALSE;
			}
			else
			{
				context->key.modifiers = modifiers;
				context->key.key = key;
				context->is_complete = TRUE;
			}

			shortcuts_capture_settext (hwnd, context, modifiers);

			SendMessageW (GetParent (hwnd), WM_SHORTCUT_CHANGED, 0, 0);

			return 0;
		}

		case WM_KEYUP:
		case WM_SYSKEYUP:
		{
			if (!context->is_complete)
			{
				shortcuts_capture_settext (hwnd, context, shortcuts_getmodifierstate ());

				SendMessageW (GetParent (hwnd), WM_SHORTCUT_CHANGED, 0, 0);
			}

			return 0;
		}

		case WM_CHAR:
		case WM_SYSCHAR:
		case WM_DEADCHAR:
		case WM_SYSDEADCHAR:
		case WM_PASTE:
		case WM_CUT:
		case WM_CLEAR:
		case WM_UNDO:
		case WM_CONTEXTMENU:
		{
			return 0;
		}

		case WM_NCDESTROY:
		{
			RemoveWindowSubclass (hwnd, &shortcuts_capture_subclassproc, subclass_id);
			break;
		}
	}

	return DefSubclassProc (hwnd, msg, wparam, lparam);
}

static VOID shortcuts_capture_update (
	_In_ HWND hwnd,
	_In_ PSHORTCUT_EDIT_CONTEXT context
)
{
	WCHAR label[128];
	WCHAR keys[64];
	WCHAR buffer[256] = {0};
	ULONG_PTR owner;
	BOOLEAN is_valid = FALSE;

	if (context->is_complete)
	{
		if (shortcuts_isreserved (context->key.modifiers, context->key.key))
		{
			r_str_copy (buffer, RTL_NUMBER_OF (buffer), r_locale_getstring (IDS_SHORTCUT_RESERVED));
		}
		else
		{
			is_valid = TRUE;

			owner = shortcuts_findowner (&context->key, context->index);

			if (owner != SHORTCUT_NOTFOUND)
			{
				shortcuts_getlabel (owner, label, RTL_NUMBER_OF (label));

				r_str_printf (buffer, RTL_NUMBER_OF (buffer), shortcuts_getformat (IDS_SHORTCUT_USEDBY, 1), label);
			}
			else if (shortcuts_getmnemonicmenu (context->key.modifiers, context->key.key, label, RTL_NUMBER_OF (label)))
			{
				shortcuts_formatkey (context->key.modifiers, context->key.key, keys, RTL_NUMBER_OF (keys));

				r_str_printf (buffer, RTL_NUMBER_OF (buffer), shortcuts_getformat (IDS_SHORTCUT_MNEMONIC, 2), label, keys);
			}
		}
	}

	r_ctrl_setstring (hwnd, IDC_SHORTCUT_STATE, buffer);
	r_ctrl_enable (hwnd, IDC_SAVE, is_valid);
}

static INT_PTR CALLBACK shortcuts_capture_dlgproc (
	_In_ HWND hwnd,
	_In_ UINT msg,
	_In_ WPARAM wparam,
	_In_ LPARAM lparam
)
{
	PSHORTCUT_EDIT_CONTEXT context;

	switch (msg)
	{
		case WM_INITDIALOG:
		{
			WCHAR label[128];
			WCHAR keys[64];

			context = (PSHORTCUT_EDIT_CONTEXT)lparam;

			r_wnd_replacecontext (hwnd, SHORT_MAX, context);

			r_wnd_center (hwnd, GetParent (hwnd));

			r_ctrl_setstring (hwnd, 0, r_locale_getstring (IDS_SHORTCUT_TITLE));

			shortcuts_getlabel (context->index, label, RTL_NUMBER_OF (label));
			r_ctrl_setstringformat (hwnd, IDC_SHORTCUT_COMMAND, L"%s: %s", r_locale_getstring (IDS_SHORTCUT_COMMAND), label);

			if (s_shortcut_current[context->index].key)
			{
				shortcuts_formatkey (s_shortcut_current[context->index].modifiers, s_shortcut_current[context->index].key, keys, RTL_NUMBER_OF (keys));
			}
			else
			{
				r_str_copy (keys, RTL_NUMBER_OF (keys), r_locale_getstring (IDS_SHORTCUTS_NONE));
			}

			r_ctrl_setstringformat (hwnd, IDC_SHORTCUT_CURRENT, L"%s: %s", r_locale_getstring (IDS_SHORTCUT_CURRENT), keys);
			r_ctrl_setstring (hwnd, IDC_SHORTCUT_HINT, r_locale_getstring (IDS_SHORTCUT_HINT));

			r_ctrl_setstring (hwnd, IDC_SAVE, r_locale_getstring (IDS_SHORTCUT_ASSIGN));
			r_ctrl_setstring (hwnd, IDC_CLOSE, r_locale_getstring (IDS_CANCEL));

			SetWindowSubclass (GetDlgItem (hwnd, IDC_SHORTCUT_KEYS), &shortcuts_capture_subclassproc, 0, (DWORD_PTR)context);

			shortcuts_capture_update (hwnd, context);

			theme_initialize (hwnd, r_theme_isenabled ());

			SetFocus (GetDlgItem (hwnd, IDC_SHORTCUT_KEYS));

			return FALSE; // the focus is set
		}

		case WM_SHORTCUT_CHANGED:
		{
			context = r_wnd_getcontext (hwnd, SHORT_MAX);

			if (context)
				shortcuts_capture_update (hwnd, context);

			break;
		}

		case WM_HELP:
		{
			LPHELPINFO lphi = (LPHELPINFO)lparam;

			// F1 in the capture field is a key to record, not a request for help
			if (!lphi || lphi->hItemHandle != GetDlgItem (hwnd, IDC_SHORTCUT_KEYS))
				help_opencontext (HELP_CONTEXT_DIALOG, IDD_SHORTCUT_EDIT);

			SetWindowLongPtrW (hwnd, DWLP_MSGRESULT, TRUE);

			return TRUE;
		}

		case WM_CLOSE:
		{
			EndDialog (hwnd, 0);
			break;
		}

		case WM_DESTROY:
		{
			r_wnd_removecontext (hwnd, SHORT_MAX);
			break;
		}

		case WM_PAINT:
		{
			PAINTSTRUCT ps;
			HDC hdc;

			hdc = BeginPaint (hwnd, &ps);

			if (!hdc)
				break;

			r_dc_drawwindow (hdc, hwnd);

			EndPaint (hwnd, &ps);

			break;
		}

		case WM_DPICHANGED:
		{
			r_wnd_message_dpichanged (hwnd, wparam, lparam);
			break;
		}

		case WM_SETTINGCHANGE:
		{
			r_wnd_message_settingchange (hwnd, wparam, lparam);
			break;
		}

		case WM_COMMAND:
		{
			switch (LOWORD (wparam))
			{
				case IDOK:
				case IDC_SAVE:
				{
					context = r_wnd_getcontext (hwnd, SHORT_MAX);

					if (!context || !context->is_complete || shortcuts_isreserved (context->key.modifiers, context->key.key))
						break;

					EndDialog (hwnd, 1);

					break;
				}

				case IDCANCEL:
				case IDC_CLOSE:
				{
					EndDialog (hwnd, 0);
					break;
				}
			}

			break;
		}
	}

	return FALSE;
}

static LRESULT CALLBACK shortcuts_list_subclassproc (
	_In_ HWND hwnd,
	_In_ UINT msg,
	_In_ WPARAM wparam,
	_In_ LPARAM lparam,
	_In_ UINT_PTR subclass_id,
	_In_ DWORD_PTR ref_data
)
{
	UNREFERENCED_PARAMETER (ref_data);

	switch (msg)
	{
		case WM_GETDLGCODE:
		{
			LPMSG pmsg = (LPMSG)lparam;

			if (pmsg && pmsg->message == WM_KEYDOWN && pmsg->wParam == VK_RETURN)
				return DLGC_WANTMESSAGE | DefSubclassProc (hwnd, msg, wparam, lparam);

			break;
		}

		case WM_NCDESTROY:
		{
			RemoveWindowSubclass (hwnd, &shortcuts_list_subclassproc, subclass_id);
			break;
		}
	}

	return DefSubclassProc (hwnd, msg, wparam, lparam);
}

static ULONG_PTR shortcuts_page_getselected (
	_In_ HWND hwnd
)
{
	ULONG_PTR index;
	INT item_id;

	item_id = r_listview_getselecteditem (hwnd, IDC_SHORTCUTS);

	if (item_id == INT_ERROR)
		return SHORTCUT_NOTFOUND;

	index = (ULONG_PTR)r_listview_getitemlparam (hwnd, IDC_SHORTCUTS, item_id);

	if (index >= SHORTCUT_COUNT)
		return SHORTCUT_NOTFOUND;

	return index;
}

static VOID shortcuts_page_updatestate (
	_In_ HWND hwnd
)
{
	WCHAR buffer[512] = {0};
	WCHAR label[128];
	WCHAR keys[64];
	WCHAR default_keys[64];
	ULONG_PTR index;
	ULONG_PTR owner;
	BOOLEAN is_changed = FALSE;
	BOOLEAN is_fixed = TRUE;

	index = shortcuts_page_getselected (hwnd);

	if (index != SHORTCUT_NOTFOUND)
	{
		is_fixed = s_shortcut_commands[index].is_fixed;
		is_changed = !shortcuts_isequal (&s_shortcut_current[index], &s_shortcut_defaults[index]);

		if (s_shortcut_current[index].key)
		{
			shortcuts_formatkey (s_shortcut_current[index].modifiers, s_shortcut_current[index].key, keys, RTL_NUMBER_OF (keys));

			owner = shortcuts_findowner (&s_shortcut_current[index], index);

			if (owner != SHORTCUT_NOTFOUND)
			{
				shortcuts_getlabel (owner, label, RTL_NUMBER_OF (label));

				r_str_printf (buffer, RTL_NUMBER_OF (buffer), shortcuts_getformat (IDS_SHORTCUTS_STATE_ALSO, 2), keys, label);
			}
			else
			{
				r_str_printf (buffer, RTL_NUMBER_OF (buffer), shortcuts_getformat (IDS_SHORTCUTS_STATE_ONLY, 1), keys);
			}
		}
		else
		{
			r_str_copy (buffer, RTL_NUMBER_OF (buffer), r_locale_getstring (IDS_SHORTCUTS_STATE_NONE));
		}

		if (is_fixed)
		{
			r_str_append (buffer, RTL_NUMBER_OF (buffer), L" ");
			r_str_append (buffer, RTL_NUMBER_OF (buffer), r_locale_getstring (IDS_SHORTCUTS_STATE_FIXED));
		}
		else if (is_changed)
		{
			if (s_shortcut_defaults[index].key)
			{
				shortcuts_formatkey (s_shortcut_defaults[index].modifiers, s_shortcut_defaults[index].key, default_keys, RTL_NUMBER_OF (default_keys));
			}
			else
			{
				r_str_copy (default_keys, RTL_NUMBER_OF (default_keys), r_locale_getstring (IDS_SHORTCUTS_NONE));
			}

			r_str_append (buffer, RTL_NUMBER_OF (buffer), L" ");

			r_str_printf (label, RTL_NUMBER_OF (label), shortcuts_getformat (IDS_SHORTCUTS_STATE_DEFAULT, 1), default_keys);
			r_str_append (buffer, RTL_NUMBER_OF (buffer), label);
		}
	}

	r_ctrl_setstring (hwnd, IDC_SHORTCUTS_STATE, buffer);

	editor_enablebuttonicon (hwnd, IDC_SHORTCUTS_CHANGE, IDP_PENCIL, IDP_PENCIL_GREY, !is_fixed);
	editor_enablebuttonicon (hwnd, IDC_SHORTCUTS_REMOVE, IDP_BLOCK, IDP_BLOCK_GREY, !is_fixed && s_shortcut_current[index].key);
}

static BOOLEAN shortcuts_page_ismatch (
	_In_ LPCWSTR text,
	_In_ LPCWSTR filter
)
{
	WCHAR buffer[256];

	r_str_copy (buffer, RTL_NUMBER_OF (buffer), text);

	CharLowerW (buffer);

	return (wcsstr (buffer, filter) != NULL);
}

static VOID shortcuts_page_fill (
	_In_ HWND hwnd
)
{
	WCHAR filter[128] = {0};
	WCHAR label[128];
	WCHAR keys[64];
	ULONG_PTR selected;
	INT item_id = 0;

	shortcuts_ensureinitialized ();

	selected = shortcuts_page_getselected (hwnd);

	GetDlgItemTextW (hwnd, IDC_SHORTCUTS_SEARCH, filter, RTL_NUMBER_OF (filter));

	{
		LPWSTR start = filter;
		ULONG_PTR length;

		while (*start == L' ')
			start++;

		length = wcslen (start);

		while (length && start[length - 1] == L' ')
			start[--length] = UNICODE_NULL;

		if (start != filter)
			memmove (filter, start, (length + 1) * sizeof (WCHAR));
	}

	CharLowerW (filter);

	r_wnd_sendmessage (hwnd, IDC_SHORTCUTS, WM_SETREDRAW, FALSE, 0);

	r_listview_deleteallitems (hwnd, IDC_SHORTCUTS);
	r_listview_deleteallgroups (hwnd, IDC_SHORTCUTS);

	r_wnd_sendmessage (hwnd, IDC_SHORTCUTS, LVM_ENABLEGROUPVIEW, TRUE, 0);

	for (INT i = 0; i < SHORTCUT_GROUP_COUNT; i++)
		r_listview_addgroup (hwnd, IDC_SHORTCUTS, i, r_locale_getstring (s_shortcut_groups[i]), 0, 0, 0);

	for (ULONG_PTR i = 0; i < SHORTCUT_COUNT; i++)
	{
		shortcuts_getlabel (i, label, RTL_NUMBER_OF (label));

		if (s_shortcut_current[i].key)
		{
			shortcuts_formatkey (s_shortcut_current[i].modifiers, s_shortcut_current[i].key, keys, RTL_NUMBER_OF (keys));
		}
		else
		{
			r_str_copy (keys, RTL_NUMBER_OF (keys), L"-");
		}

		if (filter[0] && !shortcuts_page_ismatch (label, filter) && !shortcuts_page_ismatch (keys, filter))
			continue;

		r_listview_additem (hwnd, IDC_SHORTCUTS, item_id, label, I_DEFAULT, s_shortcut_commands[i].group, (LPARAM)i);
		r_listview_setitem (hwnd, IDC_SHORTCUTS, item_id, 1, keys, I_DEFAULT, I_DEFAULT, I_DEFAULT);

		item_id += 1;
	}

	if (selected != SHORTCUT_NOTFOUND)
	{
		item_id = r_listview_finditem (hwnd, IDC_SHORTCUTS, INT_ERROR, (LPARAM)selected);

		if (item_id != INT_ERROR)
		{
			r_listview_setitemstate (hwnd, IDC_SHORTCUTS, item_id, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
			r_listview_ensurevisible (hwnd, IDC_SHORTCUTS, item_id);
		}
	}

	r_wnd_sendmessage (hwnd, IDC_SHORTCUTS, WM_SETREDRAW, TRUE, 0);

	InvalidateRect (GetDlgItem (hwnd, IDC_SHORTCUTS), NULL, TRUE);

	shortcuts_page_updatestate (hwnd);
}

static VOID shortcuts_page_updaterow (
	_In_ HWND hwnd,
	_In_ ULONG_PTR index
)
{
	WCHAR keys[64];
	INT item_id;

	item_id = r_listview_finditem (hwnd, IDC_SHORTCUTS, INT_ERROR, (LPARAM)index);

	if (item_id == INT_ERROR)
		return;

	if (s_shortcut_current[index].key)
	{
		shortcuts_formatkey (s_shortcut_current[index].modifiers, s_shortcut_current[index].key, keys, RTL_NUMBER_OF (keys));
	}
	else
	{
		r_str_copy (keys, RTL_NUMBER_OF (keys), L"-");
	}

	r_listview_setitem (hwnd, IDC_SHORTCUTS, item_id, 1, keys, I_DEFAULT, I_DEFAULT, I_DEFAULT);

	// the whole list: whether a row is red depends on every other row (shortcuts_findowner)
	r_listview_redraw (hwnd, IDC_SHORTCUTS);
}

static VOID shortcuts_page_assign (
	_In_ HWND hwnd,
	_In_ ULONG_PTR index,
	_In_ PSHORTCUT_KEY key
)
{
	TASKDIALOGCONFIG tdc = {0};
	TASKDIALOG_BUTTON td_buttons[2] = {0};
	WCHAR str_main[256], str_content[256], str_replace[64], str_cancel[64];
	WCHAR label[128];
	WCHAR keys[64];
	ULONG_PTR owner;
	INT command_id = 0;

	if (shortcuts_isequal (&s_shortcut_current[index], key))
		return;

	owner = shortcuts_findowner (key, index);

	if (owner != SHORTCUT_NOTFOUND)
	{
		if (s_shortcut_commands[owner].is_fixed)
			return;

		shortcuts_getlabel (owner, label, RTL_NUMBER_OF (label));
		shortcuts_formatkey (key->modifiers, key->key, keys, RTL_NUMBER_OF (keys));

		r_str_printf (str_main, RTL_NUMBER_OF (str_main), shortcuts_getformat (IDS_SHORTCUT_REPLACE_QUESTION, 2), keys, label);
		r_str_printf (str_content, RTL_NUMBER_OF (str_content), shortcuts_getformat (IDS_SHORTCUT_REPLACE_TEXT, 1), label);
		r_str_copy (str_replace, RTL_NUMBER_OF (str_replace), r_locale_getstring (IDS_SHORTCUT_REPLACE));
		r_str_copy (str_cancel, RTL_NUMBER_OF (str_cancel), r_locale_getstring (IDS_CANCEL));

		td_buttons[0].nButtonID = IDYES;
		td_buttons[0].pszButtonText = str_replace;

		td_buttons[1].nButtonID = IDCANCEL;
		td_buttons[1].pszButtonText = str_cancel;

		tdc.cbSize = sizeof (tdc);
		tdc.dwFlags = TDF_ALLOW_DIALOG_CANCELLATION | TDF_SIZE_TO_CONTENT;
		tdc.hwndParent = GetAncestor (hwnd, GA_ROOT);
		tdc.pszWindowTitle = r_app_getname ();
		tdc.pszMainIcon = TD_WARNING_ICON;
		tdc.pszMainInstruction = str_main;
		tdc.pszContent = str_content;
		tdc.pButtons = td_buttons;
		tdc.cButtons = RTL_NUMBER_OF (td_buttons);
		tdc.nDefaultButton = IDYES;
		tdc.pfCallback = &r_msg_callback;
		tdc.cxWidth = taskdialog_fitwidth (&tdc);

		if (FAILED (taskdialog_show (&tdc, &command_id, NULL)) || command_id != IDYES)
			return;

		s_shortcut_current[owner].modifiers = 0;
		s_shortcut_current[owner].key = 0;

		shortcuts_save (owner);
	}

	s_shortcut_current[index] = *key;

	shortcuts_save (index);

	shortcuts_apply ();

	if (owner != SHORTCUT_NOTFOUND)
		shortcuts_page_updaterow (hwnd, owner);

	shortcuts_page_updaterow (hwnd, index);

	shortcuts_page_updatestate (hwnd);
}

static VOID shortcuts_page_change (
	_In_ HWND hwnd
)
{
	SHORTCUT_EDIT_CONTEXT context = {0};
	ULONG_PTR index;

	index = shortcuts_page_getselected (hwnd);

	if (index == SHORTCUT_NOTFOUND || s_shortcut_commands[index].is_fixed)
		return;

	context.index = index;

	if (!r_wnd_createmodalwindow (r_sys_getimagebase (), MAKEINTRESOURCE (IDD_SHORTCUT_EDIT), GetAncestor (hwnd, GA_ROOT), &shortcuts_capture_dlgproc, &context))
		return;

	if (!context.is_complete || shortcuts_isreserved (context.key.modifiers, context.key.key))
		return;

	shortcuts_page_assign (hwnd, index, &context.key);
}

VOID shortcuts_page_init (
	_In_ HWND hwnd
)
{
	HWND hlistview;

	shortcuts_ensureinitialized ();

	r_listview_setstyle (hwnd, IDC_SHORTCUTS, LVS_EX_DOUBLEBUFFER | LVS_EX_FULLROWSELECT | LVS_EX_LABELTIP, TRUE);

	r_listview_deleteallcolumns (hwnd, IDC_SHORTCUTS);

	r_listview_addcolumn (hwnd, IDC_SHORTCUTS, 0, r_locale_getstring (IDS_SHORTCUTS_COLUMN_COMMAND), 160, LVCFMT_LEFT);
	r_listview_addcolumn (hwnd, IDC_SHORTCUTS, 1, r_locale_getstring (IDS_SHORTCUTS_COLUMN_KEYS), 100, LVCFMT_LEFT);

	listview_setfitlastcolumn (hwnd, IDC_SHORTCUTS);

	hlistview = GetDlgItem (hwnd, IDC_SHORTCUTS);

	// once per page, a reset runs this again
	if (hlistview && !GetPropW (hwnd, L"bwall_shortcutlist"))
	{
		HWND htip;

		SetWindowSubclass (hlistview, &shortcuts_list_subclassproc, 0, 0);

		SetPropW (hwnd, L"bwall_shortcutlist", (HANDLE)hlistview);

		// Read icon-button captions through the option pages' TTN_GETDISPINFO handler in options.c.
		htip = r_ctrl_createtip (hwnd);

		if (htip)
		{
			r_ctrl_settiptext (htip, hwnd, IDC_SHORTCUTS_CHANGE, LPSTR_TEXTCALLBACK);
			r_ctrl_settiptext (htip, hwnd, IDC_SHORTCUTS_REMOVE, LPSTR_TEXTCALLBACK);
		}
	}

	shortcuts_page_fill (hwnd);

	// switching to the page does not resize it
	r_wnd_sendmessage (hwnd, 0, WM_SIZE, 0, 0);
}

VOID shortcuts_page_localize (
	_In_ HWND hwnd
)
{
	r_ctrl_setstring (hwnd, IDC_TITLE_SHORTCUTS, r_locale_getstring (IDS_TITLE_SHORTCUTS));

	r_edit_setcuebanner (hwnd, IDC_SHORTCUTS_SEARCH, r_locale_getstring (IDS_SHORTCUTS_SEARCH));

	r_listview_setcolumn (hwnd, IDC_SHORTCUTS, 0, r_locale_getstring (IDS_SHORTCUTS_COLUMN_COMMAND), 0);
	r_listview_setcolumn (hwnd, IDC_SHORTCUTS, 1, r_locale_getstring (IDS_SHORTCUTS_COLUMN_KEYS), 0);

	r_ctrl_setstringformat (hwnd, IDC_SHORTCUTS_CHANGE, L"%s\u2026", r_locale_getstring (IDS_SHORTCUTS_CHANGE));
	r_ctrl_setstring (hwnd, IDC_SHORTCUTS_REMOVE, r_locale_getstring (IDS_BLOCKLISTSOURCES_REMOVE));

	shortcuts_page_fill (hwnd);
}

VOID shortcuts_page_reset (
	_In_ HWND hwnd
)
{
	shortcuts_ensureinitialized ();

	for (ULONG_PTR i = 0; i < SHORTCUT_COUNT; i++)
	{
		s_shortcut_current[i] = s_shortcut_defaults[i];

		r_config_setstring (s_shortcut_commands[i].config_name, NULL, CFG_SECTION_SHORTCUTS);
	}

	shortcuts_apply ();

	shortcuts_page_fill (hwnd);
}

VOID shortcuts_page_resize (
	_In_ HWND hwnd
)
{
	RECT rect;
	HWND hlistview;
	LONG width;

	hlistview = GetDlgItem (hwnd, IDC_SHORTCUTS);

	if (!hlistview || !GetClientRect (hlistview, &rect))
		return;

	width = rect.right;

	if (width <= 0)
		return;

	r_listview_setcolumn (hwnd, IDC_SHORTCUTS, 0, NULL, width * 60 / 100);

	listview_fitlastcolumn (GetDlgItem (hwnd, IDC_SHORTCUTS));
}

VOID shortcuts_page_destroy (
	_In_ HWND hwnd
)
{
	if (!GetDlgItem (hwnd, IDC_SHORTCUTS))
		return;

	RemovePropW (hwnd, L"bwall_shortcutlist");

	if (s_shortcut_boldfont)
	{
		DeleteObject (s_shortcut_boldfont);
		s_shortcut_boldfont = NULL;
	}

	s_shortcut_boldheight = 0;
}

static LONG_PTR shortcuts_page_customdraw (
	_In_ LPNMLVCUSTOMDRAW lpnmlvcd
)
{
	ULONG_PTR index;
	LOGFONTW lf = {0};
	HFONT hfont;
	LONG_PTR result = CDRF_DODEFAULT;

	switch (lpnmlvcd->nmcd.dwDrawStage)
	{
		case CDDS_PREPAINT:
		{
			return CDRF_NOTIFYITEMDRAW;
		}

		case CDDS_ITEMPREPAINT:
		{
			if (lpnmlvcd->dwItemType != LVCDI_ITEM)
				return CDRF_DODEFAULT;

			index = (ULONG_PTR)lpnmlvcd->nmcd.lItemlParam;

			if (index >= SHORTCUT_COUNT)
				return CDRF_DODEFAULT;

			if (!shortcuts_isequal (&s_shortcut_current[index], &s_shortcut_defaults[index]))
			{
				hfont = (HFONT)GetCurrentObject (lpnmlvcd->nmcd.hdc, OBJ_FONT);

				// made again when the list font changes height (dpi change); the old bold font is
				// selected into no dc, the list puts its own font back after each row
				if (hfont && GetObjectW (hfont, sizeof (lf), &lf) && (!s_shortcut_boldfont || s_shortcut_boldheight != lf.lfHeight))
				{
					HFONT hold = s_shortcut_boldfont;

					s_shortcut_boldheight = lf.lfHeight;
					lf.lfWeight = FW_BOLD;

					s_shortcut_boldfont = CreateFontIndirectW (&lf);

					if (hold)
						DeleteObject (hold);
				}

				if (s_shortcut_boldfont)
				{
					SelectObject (lpnmlvcd->nmcd.hdc, s_shortcut_boldfont);
					result = CDRF_NEWFONT;
				}
			}

			if (s_shortcut_current[index].key && shortcuts_findowner (&s_shortcut_current[index], index) != SHORTCUT_NOTFOUND)
			{
				lpnmlvcd->clrText = RGB (0xD0, 0x20, 0x20);
				result = CDRF_NEWFONT;
			}

			return result;
		}
	}

	return CDRF_DODEFAULT;
}

_Success_ (return)
BOOLEAN shortcuts_page_onnotify (
	_In_ HWND hwnd,
	_In_ LPNMHDR nmlp,
	_Out_ PLONG_PTR result
)
{
	*result = 0;

	if (nmlp->idFrom != IDC_SHORTCUTS)
		return FALSE;

	switch (nmlp->code)
	{
		case NM_CUSTOMDRAW:
		{
			*result = shortcuts_page_customdraw ((LPNMLVCUSTOMDRAW)nmlp);
			return TRUE;
		}

		case LVN_ITEMCHANGED:
		{
			LPNMLISTVIEW lpnmlv = (LPNMLISTVIEW)nmlp;

			if (lpnmlv->uChanged & LVIF_STATE)
				shortcuts_page_updatestate (hwnd);

			return TRUE;
		}

		case NM_DBLCLK:
		{
			LPNMITEMACTIVATE lpnmia = (LPNMITEMACTIVATE)nmlp;

			if (lpnmia->iItem != INT_ERROR)
				shortcuts_page_change (hwnd);

			return TRUE;
		}

		case NM_RETURN:
		{
			shortcuts_page_change (hwnd);
			return TRUE;
		}

		case LVN_KEYDOWN:
		{
			LPNMLVKEYDOWN lpnmkd = (LPNMLVKEYDOWN)nmlp;

			if (lpnmkd->wVKey == VK_DELETE)
				r_ctrl_sendcommand (hwnd, IDC_SHORTCUTS_REMOVE, 0);

			return TRUE;
		}
	}

	return FALSE;
}

BOOLEAN shortcuts_page_oncommand (
	_In_ HWND hwnd,
	_In_ INT ctrl_id,
	_In_ INT notify_code
)
{
	SHORTCUT_KEY key = {0};
	ULONG_PTR index;

	switch (ctrl_id)
	{
		case IDC_SHORTCUTS_SEARCH:
		{
			if (notify_code == EN_CHANGE)
				shortcuts_page_fill (hwnd);

			return TRUE;
		}

		case IDC_SHORTCUTS_CHANGE:
		{
			shortcuts_page_change (hwnd);
			return TRUE;
		}

		case IDC_SHORTCUTS_REMOVE:
		{
			index = shortcuts_page_getselected (hwnd);

			if (index == SHORTCUT_NOTFOUND || s_shortcut_commands[index].is_fixed)
				return TRUE;

			shortcuts_page_assign (hwnd, index, &key);

			// the button is disabled now, so the focus goes back to the row instead of the first control
			SetFocus (GetDlgItem (hwnd, IDC_SHORTCUTS));

			return TRUE;
		}
	}

	return FALSE;
}
