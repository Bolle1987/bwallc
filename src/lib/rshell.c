// rshell.c
// project sdk library
//
// Copyright (c) 2012-2025 Henry++

#include "routine.h"

#include <exdisp.h>
#include <shldisp.h>
#include <shlguid.h>

BOOLEAN r_clipboard_set (
	_In_opt_ HWND hwnd,
	_In_ PR_STRINGREF string
)
{
	HANDLE hdata;
	PVOID base_address;
	BOOLEAN is_success = FALSE;

	if (!OpenClipboard (hwnd))
		return FALSE;

	hdata = GlobalAlloc (GMEM_MOVEABLE | GMEM_ZEROINIT, string->length + sizeof (UNICODE_NULL));

	if (hdata)
	{
		base_address = GlobalLock (hdata);

		if (base_address)
		{
			RtlCopyMemory (base_address, string->buffer, string->length);

			*(LPWSTR)PTR_ADD_OFFSET (base_address, string->length) = UNICODE_NULL;

			GlobalUnlock (base_address);

			is_success = !!EmptyClipboard ();

			if (!is_success)
				goto CleanupExit;

			is_success = !!SetClipboardData (CF_UNICODETEXT, hdata);
		}
	}

CleanupExit:

	if (!is_success)
		GlobalFree (hdata);

	CloseClipboard ();

	return is_success;
}

_Success_ (SUCCEEDED (return))
HRESULT r_shell_showfile (
	_In_ PR_STRINGREF path
)
{
	SHELLEXECUTEINFO info = {0};
	LPITEMIDLIST item;
	PR_STRINGREF sr;
	PR_STRING string = NULL;
	HRESULT status;

	if (!r_fs_exists (path))
		return STG_E_PATHNOTFOUND;

	if (r_str_isnullterminated (path))
	{
		sr = path;
	}
	else
	{
		string = r_obj_createstring2 (path);

		sr = &string->sr;
	}

	if (r_fs_isdirectory (path))
	{
		info.cbSize = sizeof (SHELLEXECUTEINFO);
		info.fMask = SEE_MASK_FLAG_NO_UI | SEE_MASK_NOASYNC;
		info.nShow = SW_SHOW;
		info.lpFile = L"explorer.exe";
		info.lpParameters = sr->buffer;

		if (ShellExecuteExW (&info))
		{
			status = S_OK;
		}
		else
		{
			status = HRESULT_FROM_WIN32 (NtLastError ());
		}
	}
	else
	{
		status = SHParseDisplayName (sr->buffer, NULL, &item, 0, NULL);

		if (SUCCEEDED (status))
		{
			status = SHOpenFolderAndSelectItems (item, 0, NULL, 0);

			CoTaskMemFree (item);
		}
	}

	if (string)
		r_obj_dereference (string);

	return status;
}

// the shell of the desktop (explorer) runs the program, so it gets the token of the signed-in user
// instead of the elevated one of the caller; fails when no shell desktop answers
_Success_ (SUCCEEDED (return))
static HRESULT r_shell_executefromdesktop (
	_In_ LPCWSTR file,
	_In_opt_ LPCWSTR parameters
)
{
	IShellWindows *shell_windows = NULL;
	IDispatch *desktop_dispatch = NULL;
	IServiceProvider *service_provider = NULL;
	IShellBrowser *shell_browser = NULL;
	IShellView *shell_view = NULL;
	IDispatch *view_dispatch = NULL;
	IShellFolderViewDual *folder_view = NULL;
	IDispatch *application = NULL;
	IShellDispatch2 *shell_dispatch = NULL;
	VARIANT location;
	VARIANT location_root;
	VARIANT arguments;
	VARIANT directory;
	VARIANT operation;
	VARIANT show;
	BSTR file_name = NULL;
	LONG hwnd = 0;
	HRESULT status;

	VariantInit (&location);
	VariantInit (&location_root);
	VariantInit (&arguments);
	VariantInit (&directory);
	VariantInit (&operation);
	VariantInit (&show);

	status = CoCreateInstance (&CLSID_ShellWindows, NULL, CLSCTX_ALL, &IID_IShellWindows, &shell_windows);

	if (FAILED (status))
		goto CleanupExit;

	V_VT (&location) = VT_I4;
	V_I4 (&location) = CSIDL_DESKTOP;

	status = IShellWindows_FindWindowSW (shell_windows, &location, &location_root, SWC_DESKTOP, &hwnd, SWFO_NEEDDISPATCH, &desktop_dispatch);

	// S_FALSE: no desktop window
	if (status != S_OK || !desktop_dispatch)
	{
		status = E_FAIL;
		goto CleanupExit;
	}

	status = IDispatch_QueryInterface (desktop_dispatch, &IID_IServiceProvider, &service_provider);

	if (FAILED (status))
		goto CleanupExit;

	status = IServiceProvider_QueryService (service_provider, &SID_STopLevelBrowser, &IID_IShellBrowser, &shell_browser);

	if (FAILED (status))
		goto CleanupExit;

	status = IShellBrowser_QueryActiveShellView (shell_browser, &shell_view);

	if (FAILED (status))
		goto CleanupExit;

	status = IShellView_GetItemObject (shell_view, SVGIO_BACKGROUND, &IID_IDispatch, &view_dispatch);

	if (FAILED (status))
		goto CleanupExit;

	status = IDispatch_QueryInterface (view_dispatch, &IID_IShellFolderViewDual, &folder_view);

	if (FAILED (status))
		goto CleanupExit;

	status = IShellFolderViewDual_get_Application (folder_view, &application);

	if (FAILED (status))
		goto CleanupExit;

	status = IDispatch_QueryInterface (application, &IID_IShellDispatch2, &shell_dispatch);

	if (FAILED (status))
		goto CleanupExit;

	file_name = SysAllocString (file);

	V_VT (&arguments) = VT_BSTR;
	V_BSTR (&arguments) = SysAllocString (parameters ? parameters : L"");

	V_VT (&directory) = VT_BSTR;
	V_BSTR (&directory) = SysAllocString (L"");

	V_VT (&operation) = VT_BSTR;
	V_BSTR (&operation) = SysAllocString (L"");

	V_VT (&show) = VT_I4;
	V_I4 (&show) = SW_SHOWNORMAL;

	if (!file_name || !V_BSTR (&arguments) || !V_BSTR (&directory) || !V_BSTR (&operation))
	{
		status = E_OUTOFMEMORY;
		goto CleanupExit;
	}

	status = IShellDispatch2_ShellExecute (shell_dispatch, file_name, arguments, directory, operation, show);

CleanupExit:

	if (file_name)
		SysFreeString (file_name);

	VariantClear (&arguments);
	VariantClear (&directory);
	VariantClear (&operation);

	if (shell_dispatch)
		IShellDispatch2_Release (shell_dispatch);

	if (application)
		IDispatch_Release (application);

	if (folder_view)
		IShellFolderViewDual_Release (folder_view);

	if (view_dispatch)
		IDispatch_Release (view_dispatch);

	if (shell_view)
		IShellView_Release (shell_view);

	if (shell_browser)
		IShellBrowser_Release (shell_browser);

	if (service_provider)
		IServiceProvider_Release (service_provider);

	if (desktop_dispatch)
		IDispatch_Release (desktop_dispatch);

	if (shell_windows)
		IShellWindows_Release (shell_windows);

	return status;
}

// The desktop shell returns S_OK even when the target does not start and shows no error, so a
// missing file or a program that is not a PE image is caught here. A reparse point may be an
// app execution alias and is left to the shell.
static HRESULT r_shell_checkdesktoptarget (
	_In_ LPCWSTR file
)
{
	IMAGE_DOS_HEADER dos_header = {0};
	HANDLE hfile;
	ULONG attributes;
	ULONG signature = 0;
	ULONG bytes_read;
	HRESULT status;

	if (PathIsURLW (file))
		return S_OK;

	attributes = GetFileAttributesW (file);

	if (attributes == INVALID_FILE_ATTRIBUTES)
		return HRESULT_FROM_WIN32 (NtLastError ());

	if (attributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT))
		return S_OK;

	if (StrCmpIW (PathFindExtensionW (file), L".exe") != 0)
		return S_OK;

	hfile = CreateFileW (file, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);

	if (hfile == INVALID_HANDLE_VALUE)
		return HRESULT_FROM_WIN32 (NtLastError ());

	status = HRESULT_FROM_WIN32 (ERROR_BAD_EXE_FORMAT);

	if (ReadFile (hfile, &dos_header, sizeof (dos_header), &bytes_read, NULL) && bytes_read == sizeof (dos_header) && dos_header.e_magic == IMAGE_DOS_SIGNATURE && dos_header.e_lfanew > 0)
	{
		if (SetFilePointer (hfile, dos_header.e_lfanew, NULL, FILE_BEGIN) != INVALID_SET_FILE_POINTER)
		{
			if (ReadFile (hfile, &signature, sizeof (signature), &bytes_read, NULL) && bytes_read == sizeof (signature) && signature == IMAGE_NT_SIGNATURE)
				status = S_OK;
		}
	}

	CloseHandle (hfile);

	return status;
}

HRESULT r_shell_executeunelevated (
	_In_ LPCWSTR file,
	_In_opt_ LPCWSTR parameters
)
{
	SHELLEXECUTEINFO info = {0};
	HRESULT status;

	// elevated, only the shell of the desktop may start the program, so that it runs as the
	// user; without one the start fails instead of running the program elevated
	if (r_sys_iselevated ())
	{
		status = r_shell_checkdesktoptarget (file);

		if (FAILED (status))
			return status;

		return r_shell_executefromdesktop (file, parameters);
	}

	info.cbSize = sizeof (SHELLEXECUTEINFO);
	info.fMask = SEE_MASK_FLAG_NO_UI | SEE_MASK_NOASYNC;
	info.nShow = SW_SHOWNORMAL;
	info.lpFile = file;
	info.lpParameters = parameters;

	if (ShellExecuteExW (&info))
	{
		status = S_OK;
	}
	else
	{
		status = HRESULT_FROM_WIN32 (NtLastError ());
	}

	return status;
}

VOID r_shell_opendefaultwait (
	_In_ LPCWSTR path
)
{
	HRESULT com_status;
	HRESULT status;

	// a caller may come without COM (crash report thread, failed start)
	com_status = CoInitializeEx (NULL, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);

	status = r_shell_executeunelevated (path, NULL);

	if (FAILED (status))
		r_log (LOG_LEVEL_WARNING, NULL, L"r_shell_opendefault", status, path);

	if (com_status == S_OK || com_status == S_FALSE)
		CoUninitialize ();
}

static NTSTATUS NTAPI r_shell_opendefaultthread (
	_In_ PVOID arglist
)
{
	PR_STRING path = (PR_STRING)arglist;

	r_shell_opendefaultwait (path->buffer);

	r_obj_dereference (path);

	return STATUS_SUCCESS;
}

VOID r_shell_opendefault (
	_In_ LPCWSTR path
)
{
	PR_STRING string;
	NTSTATUS status;

	string = r_obj_createstring (path);

	status = r_sys_createthread (NULL, NtCurrentProcess (), &r_shell_opendefaultthread, string, NULL, L"ShellThread");

	if (!NT_SUCCESS (status))
	{
		r_log (LOG_LEVEL_ERROR, NULL, L"r_sys_createthread", status, path);

		r_obj_dereference (string);
	}
}
