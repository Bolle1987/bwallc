// rapp.h
// project sdk library
//
// Copyright (c) 2012-2025 Henry++

#pragma once

#include "routine.h"

#include "core/config_keys.h"

DECLSPEC_SELECTANY APP_GLOBAL_CONFIG app_global = {0};

EXTERN_C_START

VOID r_config_initialize ();

BOOLEAN r_config_getboolean (
	_In_ LPCWSTR key_name,
	_In_opt_ BOOLEAN def_value,
	_In_opt_ LPCWSTR section_name
);

// inverts a boolean configuration value; the read-modify-write is serialized against
// other inversions, so two concurrent toggles cannot lose one of them.
BOOLEAN r_config_invertboolean (
	_In_ LPCWSTR key_name,
	_In_ BOOLEAN def_value,
	_In_opt_ LPCWSTR section_name
);

LONG r_config_getlong (
	_In_ LPCWSTR key_name,
	_In_opt_ LONG def_value,
	_In_opt_ LPCWSTR section_name
);

LONG64 r_config_getlong64 (
	_In_ LPCWSTR key_name,
	_In_opt_ LONG64 def_value,
	_In_opt_ LPCWSTR section_name
);

ULONG r_config_getulong (
	_In_ LPCWSTR key_name,
	_In_opt_ ULONG def_value,
	_In_opt_ LPCWSTR section_name
);

VOID r_config_getfont (
	_In_ LPCWSTR key_name,
	_Inout_ PLOGFONT logfont,
	_In_ LONG dpi_value,
	_In_opt_ LPCWSTR section_name
);

VOID r_config_getsize (
	_In_ LPCWSTR key_name,
	_Out_ PR_SIZE size,
	_In_opt_ PR_SIZE def_value,
	_In_opt_ LPCWSTR section_name
);

_Ret_maybenull_
PR_STRING r_config_getstringexpand (
	_In_ LPCWSTR key_name,
	_In_opt_ LPCWSTR def_value,
	_In_opt_ LPCWSTR section_name
);

_Ret_maybenull_
PR_STRING r_config_getstring (
	_In_ LPCWSTR key_name,
	_In_opt_ LPCWSTR def_value,
	_In_opt_ LPCWSTR section_name
);

VOID r_config_setboolean (
	_In_ LPCWSTR key_name,
	_In_ BOOLEAN value,
	_In_opt_ LPCWSTR section_name
);

VOID r_config_setlong (
	_In_ LPCWSTR key_name,
	_In_ LONG value,
	_In_opt_ LPCWSTR section_name
);

VOID r_config_setlong64 (
	_In_ LPCWSTR key_name,
	_In_ LONG64 value,
	_In_opt_ LPCWSTR section_name
);

VOID r_config_setulong (
	_In_ LPCWSTR key_name,
	_In_ ULONG value,
	_In_opt_ LPCWSTR section_name
);

VOID r_config_setfont (
	_In_ LPCWSTR key_name,
	_In_ PLOGFONT logfont,
	_In_ LONG dpi_value,
	_In_opt_ LPCWSTR section_name
);

VOID r_config_setsize (
	_In_ LPCWSTR key_name,
	_In_ PR_SIZE size,
	_In_opt_ LPCWSTR section_name
);

VOID r_config_setstringexpand (
	_In_ LPCWSTR key_name,
	_In_opt_ LPWSTR value,
	_In_opt_ LPCWSTR section_name
);

typedef struct R_CONFIG_VALUE
{
	LPCWSTR key;
	LPCWSTR value;
} R_CONFIG_VALUE, *PR_CONFIG_VALUE;

NTSTATUS r_config_setsection (
	_In_ LPCWSTR section_name,
	_In_ PR_CONFIG_VALUE values,
	_In_ ULONG count
);

NTSTATUS r_config_setstring (
	_In_ LPCWSTR key_name,
	_In_opt_ LPCWSTR value,
	_In_opt_ LPCWSTR section_name
);

NTSTATUS r_config_setlong64quiet (
	_In_ LPCWSTR key_name,
	_In_ LONG64 value,
	_In_opt_ LPCWSTR section_name
);

// for a file of another origin: removes the entries r_config_getstring would find under these names in
// the main section
_Success_ (NT_SUCCESS (return))
NTSTATUS r_config_removekeys (
	_In_ PR_STRING path,
	_In_reads_ (count) const LPCWSTR* key_names,
	_In_ ULONG count
);

VOID r_config_setreadonly ();

_Success_ (NT_SUCCESS (return))
NTSTATUS r_config_preparefile (
	_In_ PR_STRING path
);

VOID r_locale_initialize ();

VOID r_locale_apply (
	_In_ PVOID hwnd,
	_In_ INT ctrl_id,
	_In_opt_ UINT menu_id
);

VOID r_locale_enum (
	_In_ PVOID hwnd,
	_In_ INT ctrl_id,
	_In_opt_ UINT menu_id
);

ULONG_PTR r_locale_getcount ();

// call once at startup, before any locale string is requested; the library keeps the pointer and
// never copies the map
VOID r_locale_setfallbackmap (
	_In_ CONST R_LOCALE_FALLBACK_ENTRY *map,
	_In_ ULONG count
);

_Ret_maybenull_
LPCWSTR r_locale_resolvefallback (
	_In_ LPWSTR name
);

_Ret_maybenull_
PR_STRING r_locale_getstring_ex (
	_In_ LPWSTR uid
);

LPWSTR r_locale_getstring (
	_In_ LPWSTR uid
);

// The text of uid as a printf format that takes the arguments of reference
// (r_str_isformatlike): the translation, else the built-in English text, else reference itself;
// a language file is not checked, a wrong conversion would read the arguments as other types
LPCWSTR r_locale_getformat (
	_In_ LPWSTR uid,
	_In_ LPCWSTR reference
);

BOOLEAN r_locale_iscurrent (
	_In_ LPCWSTR name
);

#define PR_DEBUG_HEADER L"Level,Date,Pid,Function,Code,Description,App version,OS version\r\n"
#define PR_DEBUG_BODY L"\"%s\",\"%s\",\"%" TEXT (PR_ULONG) L"\",\"%s\",\"0x%08" TEXT (PRIX32) L"\",\"%s\"" \
	L",\"%s\",\"%" TEXT (PR_ULONG) L".%" TEXT (PR_ULONG) L" build %" TEXT (PRIu32) L"\"\r\n"

BOOLEAN r_log_isenabled (
	_In_ R_LOG_LEVEL log_level_check
);

BOOLEAN r_log_islimitreached (
	_In_ LONG64 file_size
);

_Ret_maybenull_
HANDLE r_log_getfilehandle ();

VOID r_log (
	_In_ R_LOG_LEVEL log_level,
	_In_opt_ LPCGUID tray_guid,
	_In_ LPCWSTR title,
	_In_ LONG error_code,
	_In_opt_ LPCWSTR description
);

VOID r_log_v (
	_In_ R_LOG_LEVEL log_level,
	_In_opt_ LPCGUID tray_guid,
	_In_ LPCWSTR title,
	_In_ LONG error_code,
	_In_ _Printf_format_string_ LPCWSTR format,
	...
);

LPCWSTR r_log_leveltostring (
	_In_ R_LOG_LEVEL log_level
);

ULONG r_log_leveltrayicon (
	_In_ R_LOG_LEVEL log_level
);

VOID r_window_restoreposition (
	_In_ HWND hwnd,
	_In_ LPCWSTR window_name
);

// the place and whether the window is maximized; the size is up to r_window_savesize
VOID r_window_saveposition (
	_In_ HWND hwnd,
	_In_ LPCWSTR window_name
);

VOID r_window_mergesize (
	_Inout_ PR_SIZE saved,
	_In_ PR_SIZE before,
	_In_ PR_SIZE after
);

// for WM_ENTERSIZEMOVE, WM_SIZING and WM_EXITSIZEMOVE; returns TRUE if a new size was saved. While
// nothing is saved, a side that was not dragged gets at least the default size (at 96 dpi)
BOOLEAN r_window_savesize (
	_In_ HWND hwnd,
	_In_ UINT msg,
	_In_ LPCWSTR window_name,
	_In_ PR_SIZE default_size
);

// registers what the library knows about the program (R_APP_INFO), before anything else of the
// library runs
VOID r_app_setinfo (
	_In_ PR_APP_INFO info
);

typedef enum _R_PORTABLE_MARKER
{
	PortableMarkerNone,
	PortableMarkerPortable,
	PortableMarkerFixed,
	PortableMarkerMoving,
} R_PORTABLE_MARKER;

R_PORTABLE_MARKER r_app_parseportablemarker (
	_In_reads_bytes_ (length) LPCSTR buffer,
	_In_ ULONG_PTR length,
	_In_ LPCWSTR name
);

PR_BYTE r_app_makeportablemarker (
	_In_reads_bytes_ (length) LPCSTR buffer,
	_In_ ULONG_PTR length,
	_In_ LPCWSTR name,
	_In_ R_PORTABLE_MARKER marker
);

R_PORTABLE_MARKER r_app_readportablemarker (
	_In_ PR_STRINGREF path,
	_In_ LPCWSTR name
);

_Success_ (NT_SUCCESS (return))
NTSTATUS r_app_writeportablemarker (
	_In_ PR_STRINGREF path,
	_In_ LPCWSTR name,
	_In_ R_PORTABLE_MARKER marker
);

R_PORTABLE_MARKER r_app_getportablemarker ();

_Success_ (NT_SUCCESS (return))
NTSTATUS r_app_setportablemarker (
	_In_ R_PORTABLE_MARKER marker
);

BOOLEAN r_app_isportable ();

VOID r_app_initialize_controls ();

VOID r_app_initialize_dll ();

VOID r_app_initialize_locale ();

VOID r_app_initialize_mitigations ();

PR_STRING r_app_getdirectory ();

_Ret_maybenull_
PR_STRING r_app_getconfigpath ();

_Ret_maybenull_
PR_STRING r_app_getcrashdirectory (
	_In_ BOOLEAN is_create
);

PR_STRING r_app_getlocalepath ();

_Ret_maybenull_
PR_STRING r_app_getlogpath ();

_Ret_maybenull_
PR_STRING r_app_getdatadirectory ();

_Ret_maybenull_
PR_STRING r_app_getrejecteddatadirectory (
	_Out_ PNTSTATUS out_status
);

// A data folder that neither the program nor setup created, with rules or settings in it: there is no
// data folder and no configuration until r_app_settledatadirectory. Not a new reference.
_Ret_maybenull_
PR_STRING r_app_getfounddatadirectory ();

// is_take: the folder stays, only the paths of the log files and crash dumps are reset. Otherwise it is
// moved aside and created anew.
_Success_ (NT_SUCCESS (return))
NTSTATUS r_app_settledatadirectory (
	_In_ BOOLEAN is_take
);

BOOLEAN r_app_hasdata (
	_In_ PR_STRING path
);

// a file with a second name counts as a link
BOOLEAN r_app_haslinks (
	_In_ PR_STRING path
);

// fails at a link
_Success_ (NT_SUCCESS (return))
NTSTATUS r_app_secureentries (
	_In_ PR_STRING path
);

VOID r_app_getdatestamp (
	_Out_writes_ (16) LPWSTR stamp
);

// on failure the folder must not be used
_Success_ (NT_SUCCESS (return))
NTSTATUS r_app_preparesecuredirectory (
	_In_ PR_STRING path,
	_Outptr_result_maybenull_ PR_STRING_PTR out_retired
);

_Ret_maybenull_
PR_STRING r_app_getproxyconfiguration ();

PR_STRING r_app_getuseragent ();

EXTERN_C_END

FORCEINLINE LPWSTR r_app_getname ()
{
	return (LPWSTR)app_global.info.name;
}

FORCEINLINE LPCWSTR r_app_getnameshort ()
{
	return app_global.info.name_short;
}

FORCEINLINE LPCWSTR r_app_getwebsite_url ()
{
	return app_global.info.website_url;
}

FORCEINLINE LPCWSTR r_app_getversion ()
{
	return app_global.info.version;
}
