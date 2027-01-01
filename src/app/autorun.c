// autorun.c
// bwall classic autostart, from Henry++'s routine library
//
// Copyright (c) 2012-2025 Henry++

#include "lib/routine.h"
#include "app/autorun.h"
#include "res/resource.h"
#include "app/messagebox.h"

// the uninstaller removes this Run value as well (scripts/installer.iss); the registry calls take
// LPWSTR but only read it
static LPWSTR autorun_getvaluename ()
{
	return (LPWSTR)r_app_getnameshort ();
}

_Success_ (NT_SUCCESS (return))
NTSTATUS autorun_enable (
	_In_opt_ HWND hwnd,
	_In_ BOOLEAN is_enable
)
{
	PR_STRING string;
	HANDLE hkey;
	NTSTATUS status;

	status = r_reg_openkey (HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Run", 0, KEY_WRITE, &hkey);

	if (!NT_SUCCESS (status))
		return status;

	if (is_enable)
	{
		string = r_obj_concatstrings (
			3,
			L"\"",
			r_sys_getimagepath (),
			L"\" -minimized"
		);

		status = r_reg_setvalue (hkey, autorun_getvaluename (), REG_SZ, string->buffer, (ULONG)string->length + sizeof (UNICODE_NULL));

		r_sys_registerrestart (FALSE);

		r_obj_dereference (string);
	}
	else
	{
		status = r_reg_deletevalue (hkey, autorun_getvaluename ());

		if (status == STATUS_OBJECT_NAME_NOT_FOUND)
			status = STATUS_SUCCESS;

		r_sys_registerrestart (TRUE);
	}

	NtClose (hkey);

	if (hwnd)
	{
		if (!NT_SUCCESS (status))
			messagebox_error (hwnd, r_locale_getstring (IDS_AUTORUN_FAILED), status, NULL, ET_NATIVE);
	}

	return status;
}

BOOLEAN autorun_isenabled ()
{
	R_STRINGREF sr1;
	R_STRINGREF sr2;
	PR_STRING path;
	HANDLE hkey;
	BOOLEAN is_enabled = FALSE;
	NTSTATUS status;

	status = r_reg_openkey (HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Run", 0, KEY_READ, &hkey);

	if (NT_SUCCESS (status))
	{
		status = r_reg_querystring (hkey, autorun_getvaluename (), &path, NULL);

		if (NT_SUCCESS (status))
		{
			r_path_parsecommandlinefuzzy (&path->sr, &sr1, &sr2, NULL);

			r_obj_initializestringref3 (&sr2, &NtCurrentPeb ()->ProcessParameters->ImagePathName);

			is_enabled = r_str_isequal (&sr1, &sr2, TRUE);

			r_obj_dereference (path);
		}

		NtClose (hkey);
	}

	return is_enabled;
}
