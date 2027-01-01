// rfiledialog.c
// project sdk library
//
// Copyright (c) 2012-2025 Henry++

#include "routine.h"

_Success_ (SUCCEEDED (return))
HRESULT r_filedialog_initialize (
	_Out_ PR_FILE_DIALOG file_dialog,
	_In_ ULONG flags
)
{
	IFileDialog* ifd = NULL;
	HRESULT status;

	status = CoCreateInstance (
		(flags & (PR_FILEDIALOG_OPENFILE | PR_FILEDIALOG_OPENDIR)) ? &CLSID_FileOpenDialog : &CLSID_FileSaveDialog,
		NULL,
		CLSCTX_INPROC_SERVER,
		&IID_IFileDialog,
		&ifd
	);

	if (SUCCEEDED (status))
	{
		file_dialog->flags = flags;
		file_dialog->ifd = ifd;
	}

	return status;
}

VOID r_filedialog_destroy (
	_In_ PR_FILE_DIALOG file_dialog
)
{
	IFileDialog_Release (file_dialog->ifd);
}

_Success_ (SUCCEEDED (return))
HRESULT r_filedialog_getpath (
	_In_ PR_FILE_DIALOG file_dialog,
	_Out_ PR_STRING_PTR out_buffer
)
{
	PR_STRING file_name = NULL;
	IShellItem* isi;
	LPWSTR name;
	HRESULT status;

	status = IFileDialog_GetResult (file_dialog->ifd, &isi);

	if (SUCCEEDED (status))
	{
		status = IShellItem_GetDisplayName (isi, SIGDN_FILESYSPATH, &name);

		if (SUCCEEDED (status))
		{
			file_name = r_obj_createstring (name);

			CoTaskMemFree (name);
		}

		IShellItem_Release (isi);
	}

	if (!file_name)
	{
		status = IFileDialog_GetFileName (file_dialog->ifd, &name);

		if (SUCCEEDED (status))
		{
			file_name = r_obj_createstring (name);

			CoTaskMemFree (name);
		}
	}

	*out_buffer = file_name;

	return status;
}

_Success_ (SUCCEEDED (return))
HRESULT r_filedialog_show (
	_In_opt_ HWND hwnd,
	_In_ PR_FILE_DIALOG file_dialog
)
{
	FILEOPENDIALOGOPTIONS options = 0;
	HRESULT status;

	// an empty default extension makes the dialog append the extension of the file type the user picks
	IFileDialog_SetDefaultExtension (file_dialog->ifd, L"");

	IFileDialog_GetOptions (file_dialog->ifd, &options);

	if ((file_dialog->flags & PR_FILEDIALOG_OPENDIR))
		options |= FOS_PICKFOLDERS;

	IFileDialog_SetOptions (file_dialog->ifd, options | FOS_DONTADDTORECENT | FOS_FORCESHOWHIDDEN);

	status = IFileDialog_Show (file_dialog->ifd, hwnd);

	return status;
}

_Success_ (SUCCEEDED (return))
HRESULT r_filedialog_setfilter (
	_Inout_ PR_FILE_DIALOG file_dialog,
	_In_ LPCOMDLG_FILTERSPEC filters,
	_In_ ULONG count
)
{
	return IFileDialog_SetFileTypes (file_dialog->ifd, count, filters);
}

VOID r_filedialog_setpath (
	_Inout_ PR_FILE_DIALOG file_dialog,
	_In_ LPCWSTR path
)
{
	IShellItem* isi = NULL;
	R_STRINGREF directory_part;
	R_STRINGREF basename_part;
	LPITEMIDLIST item;
	SFGAOF attributes;
	PR_STRING directory;
	R_STRINGREF sr;
	HRESULT status;

	r_obj_initializestringref (&sr, path);

	if (r_path_getpathinfo (&sr, &directory_part, &basename_part))
	{
		directory = r_obj_createstring2 (&directory_part);

		status = SHParseDisplayName (directory->buffer, NULL, &item, 0, &attributes);

		if (SUCCEEDED (status))
		{
			SHCreateShellItem (NULL, NULL, item, &isi);

			CoTaskMemFree (item);
		}

		r_obj_dereference (directory);
	}

	if (isi)
	{
		IFileDialog_SetFolder (file_dialog->ifd, isi);
		IFileDialog_SetFileName (file_dialog->ifd, basename_part.buffer);

		IShellItem_Release (isi);
	}
	else
	{
		IFileDialog_SetFileName (file_dialog->ifd, path);
	}
}
