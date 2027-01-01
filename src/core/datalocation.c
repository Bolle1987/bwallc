// Copyright (c) 2027 Bolle - https://github.com/Bolle1987

#include "lib/routine.h"
#include "core/datalocation.h"
#include "res/resource.h"
#include "app/app_frame.h"
#include "app/messagebox.h"
#include "app/skipuac.h"
#include "core/config_keys.h"
#include "core/logfile.h"
#include "core/model.h"
#include "core/rules_xml.h"
#include "core/rulesfile.h"
#include "core/state.h"
#include "wfp/wfp.h"
#include "ui/listview.h"

// a fixed list, not the whole folder: in portable mode the data folder is also the program folder.
// Shared folders give up only this program's files.
static LPCWSTR s_datalocation_folders[] = {
	L"backup",
	L"blocklist",
	L"dumps",
	L"logs",
};

#define DATALOCATION_FILES_COUNT 4 // config, rules file and the fallback copies of both
#define DATALOCATION_ITEMS_COUNT (DATALOCATION_FILES_COUNT + RTL_NUMBER_OF (s_datalocation_folders))

typedef struct DATALOCATION_FILES_CONTEXT
{
	PR_LIST names;
	BOOLEAN is_links;
} DATALOCATION_FILES_CONTEXT, *PDATALOCATION_FILES_CONTEXT;

// the config file and its fallback copy first, the folders last (datalocation_isfolderitem relies
// on it)
static VOID datalocation_getitems (
	_Out_writes_ (DATALOCATION_ITEMS_COUNT) PR_STRING items[]
)
{
	ULONG_PTR index = 0;

	items[index++] = r_format_string (L"%s.ini", r_app_getnameshort ());
	items[index++] = r_format_string (L"%s.ini.lkg", r_app_getnameshort ());
	items[index++] = r_format_string (XML_RULES_FILE_FORMAT, r_app_getnameshort ());
	items[index++] = r_format_string (XML_RULES_FILE_LKG_FORMAT, r_app_getnameshort ());

	for (ULONG_PTR i = 0; i < RTL_NUMBER_OF (s_datalocation_folders); i++)
		items[index++] = r_obj_createstring (s_datalocation_folders[i]);
}

static VOID datalocation_freeitems (
	_Inout_updates_ (DATALOCATION_ITEMS_COUNT) PR_STRING items[]
)
{
	for (ULONG_PTR i = 0; i < DATALOCATION_ITEMS_COUNT; i++)
		r_obj_clearreference ((PVOID_PTR)&items[i]);
}

static BOOLEAN datalocation_isfolderitem (
	_In_ ULONG_PTR index
)
{
	return index >= DATALOCATION_FILES_COUNT;
}

static BOOLEAN datalocation_isownfile (
	_In_ LPCWSTR name
)
{
	R_STRINGREF name_sr;
	R_STRINGREF short_sr;
	WCHAR separator;

	r_obj_initializestringref (&name_sr, (LPWSTR)name);
	r_obj_initializestringref (&short_sr, (LPWSTR)r_app_getnameshort ());

	if (name_sr.length <= short_sr.length || !r_str_isstartswith (&name_sr, &short_sr, TRUE))
		return FALSE;

	separator = name_sr.buffer[short_sr.length / sizeof (WCHAR)];

	return separator == L'-' || separator == L'.';
}

static BOOLEAN NTAPI datalocation_getownfiles_callback (
	_In_ PR_STRING path,
	_In_ ULONG attributes,
	_In_ PLARGE_INTEGER creation_time,
	_In_ PLARGE_INTEGER lastwrite_time,
	_In_opt_ PVOID context
)
{
	PDATALOCATION_FILES_CONTEXT files_context = context;
	LPCWSTR name;
	BOOLEAN is_link;

	UNREFERENCED_PARAMETER (creation_time);
	UNREFERENCED_PARAMETER (lastwrite_time);

	if (!files_context)
		return TRUE;

	name = r_path_getbasename (&path->sr);

	if (!datalocation_isownfile (name))
		return TRUE;

	is_link = (attributes & FILE_ATTRIBUTE_REPARSE_POINT) && r_safepath_islinkpath (&path->sr);

	if (is_link ? files_context->is_links : (!files_context->is_links && !(attributes & FILE_ATTRIBUTE_DIRECTORY)))
		r_obj_addlistitem (files_context->names, r_obj_createstring (name), NULL);

	return TRUE;
}

static PR_LIST datalocation_getownfiles (
	_In_ PR_STRING folder,
	_In_ BOOLEAN is_links
)
{
	DATALOCATION_FILES_CONTEXT context;

	context.names = r_obj_createlist (8, &r_obj_dereference);
	context.is_links = is_links;

	if (r_fs_isdirectory (&folder->sr) && !r_safepath_islinkpath (&folder->sr))
		r_fs_enumfiles (&folder->sr, NULL, NULL, &datalocation_getownfiles_callback, &context);

	return context.names;
}

static BOOLEAN datalocation_hasitem (
	_In_ PR_STRING directory,
	_In_ PR_STRING item,
	_In_ BOOLEAN is_folder
)
{
	PR_STRING path;
	PR_LIST names;
	BOOLEAN is_exists;

	path = r_obj_concatstrings (3, directory->buffer, L"\\", item->buffer);

	is_exists = r_safepath_islinkpath (&path->sr);

	if (is_folder)
	{
		for (ULONG i = 0; i < 2 && !is_exists; i++)
		{
			names = datalocation_getownfiles (path, i != 0);

			is_exists = (r_obj_getlistsize (names) != 0);

			r_obj_dereference (names);
		}
	}
	else if (!is_exists)
	{
		is_exists = r_fs_exists (&path->sr) && !r_fs_isdirectory (&path->sr);
	}

	r_obj_dereference (path);

	return is_exists;
}

// at the target of a move only a linked folder counts: other programs share it, so it cannot be put
// aside like an own file
_Ret_maybenull_
static PR_STRING datalocation_findlink (
	_In_ PR_STRING directory,
	_In_ BOOLEAN is_target
)
{
	PR_STRING items[DATALOCATION_ITEMS_COUNT] = {0};
	PR_STRING link = NULL;
	PR_STRING path;
	PR_STRING name;
	PR_LIST names;

	datalocation_getitems (items);

	for (ULONG_PTR i = is_target ? DATALOCATION_FILES_COUNT : 0; i < DATALOCATION_ITEMS_COUNT && !link; i++)
	{
		path = r_obj_concatstrings (3, directory->buffer, L"\\", items[i]->buffer);

		if (r_safepath_islinkpath (&path->sr))
		{
			link = path;

			break;
		}

		if (!is_target && datalocation_isfolderitem (i))
		{
			names = datalocation_getownfiles (path, TRUE);

			if (r_obj_getlistsize (names))
			{
				name = r_obj_getlistitem (names, 0);

				link = r_obj_concatstrings (3, path->buffer, L"\\", name->buffer);
			}

			r_obj_dereference (names);
		}

		r_obj_dereference (path);
	}

	datalocation_freeitems (items);

	return link;
}

// copied, a link would bring in what it points to; skipped, the program would start without it
static BOOLEAN datalocation_hasnolink (
	_In_opt_ HWND hwnd,
	_In_ PR_STRING directory,
	_In_ BOOLEAN is_target
)
{
	PR_STRING link;

	link = datalocation_findlink (directory, is_target);

	if (!link)
		return TRUE;

	messagebox_error (hwnd, r_locale_getstring (IDS_DATALOCATION_FAILED), STATUS_UNTRUSTED_MOUNT_POINT, link->buffer, ET_NATIVE);

	r_obj_dereference (link);

	return FALSE;
}

static BOOLEAN datalocation_hasanyitem (
	_In_ PR_STRING directory
)
{
	PR_STRING items[DATALOCATION_ITEMS_COUNT] = {0};
	BOOLEAN is_found = FALSE;

	datalocation_getitems (items);

	for (ULONG_PTR i = 0; i < DATALOCATION_ITEMS_COUNT && !is_found; i++)
		is_found = datalocation_hasitem (directory, items[i], datalocation_isfolderitem (i));

	datalocation_freeitems (items);

	return is_found;
}

BOOLEAN datalocation_isforced ()
{
	// same condition as r_app_isportable
	return !skipuac_isstartedbytask () && r_sys_getopt (r_sys_getcommandline (), L"portable", NULL);
}

_Ret_maybenull_
PR_STRING datalocation_gettarget (
	_In_ BOOLEAN is_toportable
)
{
	WCHAR relative_path[128];
	PR_STRING path;
	HRESULT status;

	if (is_toportable)
		return r_obj_reference (r_app_getdirectory ());

	// the same formula r_app_getdatadirectory uses in installed mode, computed here
	// because that getter is cached for the current (other) mode
	r_str_printf (relative_path, RTL_NUMBER_OF (relative_path), L"\\%s", r_app_getnameshort ());

	status = r_path_getknownfolder (&FOLDERID_ProgramData, 0, relative_path, &path);

	if (FAILED (status))
		return NULL;

	return path;
}

static NTSTATUS datalocation_copyfile (
	_In_ PR_STRING source_path,
	_In_ PR_STRING target_path,
	_In_ BOOLEAN is_infolder
)
{
	PR_STRING folder;
	LONG64 source_size = 0;
	LONG64 target_size = 0;
	HANDLE hfile;
	NTSTATUS status;

	// open without FILE_SHARE_DELETE until the copy is done: neither the file nor its folder can be
	// exchanged for a link meanwhile
	status = r_fs_openfile (&source_path->sr, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, FILE_OPEN_REPARSE_POINT, FALSE, &hfile);

	if (!NT_SUCCESS (status))
		return status;

	folder = r_path_getbasedirectory (&source_path->sr);

	if (r_safepath_islink (hfile) || !folder || (is_infolder && r_safepath_islinkpath (&folder->sr)))
		status = STATUS_UNTRUSTED_MOUNT_POINT;

	if (NT_SUCCESS (status))
		status = r_fs_copyfile (&source_path->sr, &target_path->sr, FALSE);

	if (folder)
		r_obj_dereference (folder);

	NtClose (hfile);

	if (!NT_SUCCESS (status))
		return status;

	status = r_fs_getsize2 (&source_path->sr, NULL, &source_size);

	if (NT_SUCCESS (status))
		status = r_fs_getsize2 (&target_path->sr, NULL, &target_size);

	if (NT_SUCCESS (status) && source_size != target_size)
		status = STATUS_FILE_CORRUPT_ERROR;

	return status;
}

static NTSTATUS datalocation_copyitem (
	_In_ PR_STRING source_path,
	_In_ PR_STRING target_path,
	_In_ BOOLEAN is_folder
)
{
	PR_STRING name;
	PR_STRING path_from;
	PR_STRING path_to;
	PR_LIST names;
	NTSTATUS status;

	if (!is_folder)
		return datalocation_copyfile (source_path, target_path, FALSE);

	status = r_fs_createdirectory (&target_path->sr);

	if (!NT_SUCCESS (status))
		return status;

	names = datalocation_getownfiles (source_path, FALSE);

	for (ULONG_PTR i = 0; i < r_obj_getlistsize (names) && NT_SUCCESS (status); i++)
	{
		name = r_obj_getlistitem (names, i);

		path_from = r_obj_concatstrings (3, source_path->buffer, L"\\", name->buffer);
		path_to = r_obj_concatstrings (3, target_path->buffer, L"\\", name->buffer);

		status = datalocation_copyfile (path_from, path_to, TRUE);

		r_obj_dereference (path_to);
		r_obj_dereference (path_from);
	}

	r_obj_dereference (names);

	return status;
}

typedef struct DATALOCATION_MOVE
{
	PR_STRING source;
	PR_STRING target;
	ULONG attributes;
} DATALOCATION_MOVE, *PDATALOCATION_MOVE;

static VOID NTAPI datalocation_freemove (
	_In_ PVOID context
)
{
	PDATALOCATION_MOVE move = context;

	r_obj_dereference (move->source);
	r_obj_dereference (move->target);
}

static NTSTATUS datalocation_movefile (
	_In_ PR_STRING source,
	_In_ PR_STRING target,
	_In_opt_ PR_ARRAY journal
)
{
	DATALOCATION_MOVE move;
	NTSTATUS status;

	if (journal)
	{
		status = r_fs_getattributes (&source->sr, &move.attributes);

		if (!NT_SUCCESS (status))
			return status;
	}

	status = r_fs_movefile (&source->sr, &target->sr, TRUE);

	if (NT_SUCCESS (status) && journal)
	{
		move.source = r_obj_reference (source);
		move.target = r_obj_reference (target);

		r_obj_addarrayitem (journal, &move, NULL);
	}

	return status;
}

static NTSTATUS datalocation_rollback (
	_In_ PR_ARRAY journal
)
{
	PDATALOCATION_MOVE move;
	PR_STRING parent;
	NTSTATUS status;
	NTSTATUS result = STATUS_SUCCESS;

	for (ULONG_PTR i = r_obj_getarraysize (journal); i != 0; i--)
	{
		move = r_obj_getarrayitem (journal, i - 1);
		parent = r_path_getbasedirectory (&move->source->sr);
		status = parent ? r_fs_createdirectory (&parent->sr) : STATUS_OBJECT_PATH_INVALID;

		if (parent)
			r_obj_dereference (parent);

		if (NT_SUCCESS (status))
			status = r_fs_movefile (&move->target->sr, &move->source->sr, TRUE);

		// set through a link, they would end up on its target
		if (NT_SUCCESS (status) && !r_safepath_islinkpath (&move->source->sr))
			status = r_fs_setattributes (NULL, &move->source->sr, move->attributes & ~FILE_ATTRIBUTE_REPARSE_POINT);

		if (!NT_SUCCESS (status) && NT_SUCCESS (result))
			result = status;
	}

	return result;
}

// a name already in target_dir stops the move instead of being overwritten; a shared folder is
// created in target_dir if needed and stays in source_dir
static NTSTATUS datalocation_moveitem (
	_In_ PR_STRING source_dir,
	_In_ PR_STRING target_dir,
	_In_ PR_STRING item,
	_In_ BOOLEAN is_folder,
	_In_opt_ PR_ARRAY journal
)
{
	PR_STRING source_path;
	PR_STRING target_path;
	PR_STRING name;
	PR_STRING path_from;
	PR_STRING path_to;
	PR_LIST names;
	NTSTATUS status = STATUS_SUCCESS;

	source_path = r_obj_concatstrings (3, source_dir->buffer, L"\\", item->buffer);
	target_path = r_obj_concatstrings (3, target_dir->buffer, L"\\", item->buffer);

	if (!is_folder)
	{
		status = datalocation_movefile (source_path, target_path, journal);
	}
	else if (r_safepath_islinkpath (&source_path->sr))
	{
		status = STATUS_UNTRUSTED_MOUNT_POINT;
	}
	else
	{
		for (ULONG kind = 0; kind < 2 && NT_SUCCESS (status); kind++)
		{
			names = datalocation_getownfiles (source_path, kind != 0);

			if (r_obj_getlistsize (names))
				status = r_fs_createdirectory (&target_path->sr);

			for (ULONG_PTR i = 0; i < r_obj_getlistsize (names) && NT_SUCCESS (status); i++)
			{
				name = r_obj_getlistitem (names, i);

				path_from = r_obj_concatstrings (3, source_path->buffer, L"\\", name->buffer);
				path_to = r_obj_concatstrings (3, target_path->buffer, L"\\", name->buffer);

				status = datalocation_movefile (path_from, path_to, journal);

				r_obj_dereference (path_to);
				r_obj_dereference (path_from);
			}

			r_obj_dereference (names);
		}
	}

	r_obj_dereference (target_path);
	r_obj_dereference (source_path);

	return status;
}

// an existing destination file makes the move fail
static NTSTATUS datalocation_retireitem (
	_In_ PR_STRING directory,
	_In_ PR_STRING item,
	_In_ BOOLEAN is_folder,
	_In_ LPCWSTR stamp,
	_In_opt_ PR_ARRAY journal
)
{
	PR_STRING folder;
	PR_STRING path;
	NTSTATUS status;

	if (!datalocation_hasitem (directory, item, is_folder))
		return STATUS_SUCCESS;

	folder = r_format_string (L"%s\\" DATALOCATION_MIGRATION_FOLDER, directory->buffer, r_app_getnameshort ());

	status = r_safepath_islinkpath (&folder->sr) ? STATUS_UNTRUSTED_MOUNT_POINT : STATUS_SUCCESS;

	r_obj_movereference ((PVOID_PTR)&folder, r_format_string (L"%s\\%s", folder->buffer, stamp));

	if (NT_SUCCESS (status))
		status = r_fs_createdirectory (&folder->sr);

	if (NT_SUCCESS (status))
		status = datalocation_moveitem (directory, folder, item, is_folder, journal);

	// Keep shared directories in place so rollback also preserves their ACLs.
	if (NT_SUCCESS (status) && (!is_folder || !journal))
	{
		if (is_folder)
		{
			// fails while the folder still holds anything, of this program or another one
			path = r_obj_concatstrings (3, directory->buffer, L"\\", item->buffer);

			r_fs_deletedirectory (&path->sr, FALSE);
		}
		else
		{
			// the last known good copies are hidden next to their originals (rulesfile_copylkg),
			// here they are old data like the rest
			path = r_obj_concatstrings (3, folder->buffer, L"\\", item->buffer);

			if (!r_safepath_islinkpath (&path->sr))
				r_fs_setattributes (NULL, &path->sr, FILE_ATTRIBUTE_NORMAL);
		}

		r_obj_dereference (path);
	}

	r_obj_dereference (folder);

	return status;
}

static NTSTATUS datalocation_setmarker (
	_In_ BOOLEAN is_portable
)
{
	return r_app_setportablemarker (is_portable ? PortableMarkerPortable : PortableMarkerFixed);
}

static NTSTATUS datalocation_stage (
	_In_ PR_STRING source,
	_In_ PR_STRING staging,
	_In_ PR_STRING items[],
	_Out_writes_ (DATALOCATION_ITEMS_COUNT) PBOOLEAN is_staged
)
{
	PR_STRING source_path;
	PR_STRING target_path;
	NTSTATUS status;

	r_fs_deletedirectory (&staging->sr, TRUE);

	status = r_fs_createdirectory (&staging->sr);

	if (!NT_SUCCESS (status))
		return status;

	for (ULONG_PTR i = 0; i < DATALOCATION_ITEMS_COUNT; i++)
	{
		is_staged[i] = FALSE;

		if (!datalocation_hasitem (source, items[i], datalocation_isfolderitem (i)))
			continue;

		source_path = r_obj_concatstrings (3, source->buffer, L"\\", items[i]->buffer);
		target_path = r_obj_concatstrings (3, staging->buffer, L"\\", items[i]->buffer);

		status = datalocation_copyitem (source_path, target_path, datalocation_isfolderitem (i));

		r_obj_dereference (target_path);

		if (!NT_SUCCESS (status))
		{
			r_log_v (LOG_LEVEL_ERROR, NULL, TEXT (__FUNCTION__), status, L"%s", source_path->buffer);

			r_obj_dereference (source_path);

			r_fs_deletedirectory (&staging->sr, TRUE);

			return status;
		}

		r_obj_dereference (source_path);

		is_staged[i] = TRUE;
	}

	return STATUS_SUCCESS;
}

// every data item the target already has is retired first, also one the source lacks, so no older
// *.lkg copy or cache is loaded later next to the new data. On failure the staging folder stays.
static NTSTATUS datalocation_commit (
	_In_ PR_STRING target,
	_In_ PR_STRING staging,
	_In_ PR_STRING items[],
	_In_reads_ (DATALOCATION_ITEMS_COUNT) PBOOLEAN is_staged,
	_In_ LPCWSTR stamp,
	_Out_ PR_STRING *recovery_path
)
{
	PR_ARRAY journal;
	NTSTATUS status = STATUS_SUCCESS;
	NTSTATUS rollback_status;

	*recovery_path = NULL;
	journal = r_obj_createarray (sizeof (DATALOCATION_MOVE), 16, &datalocation_freemove);

	// what cannot be moved away is not replaced either
	for (ULONG_PTR i = 0; i < DATALOCATION_ITEMS_COUNT; i++)
	{
		status = datalocation_retireitem (target, items[i], datalocation_isfolderitem (i), stamp, journal);

		if (!NT_SUCCESS (status))
			goto Rollback;
	}

	for (ULONG_PTR i = 0; i < DATALOCATION_ITEMS_COUNT; i++)
	{
		if (!is_staged[i])
			continue;

		status = datalocation_moveitem (staging, target, items[i], datalocation_isfolderitem (i), journal);

		if (!NT_SUCCESS (status))
			goto Rollback;
	}

	r_fs_deletedirectory (&staging->sr, TRUE);
	r_obj_dereference (journal);

	return STATUS_SUCCESS;

Rollback:

	rollback_status = datalocation_rollback (journal);

	if (!NT_SUCCESS (rollback_status))
	{
		*recovery_path = r_format_string (L"%s\\" DATALOCATION_MIGRATION_FOLDER L"\\%s", target->buffer, r_app_getnameshort (), stamp);
		status = rollback_status;
	}

	r_obj_dereference (journal);

	return status;
}

static PR_STRING datalocation_getstaging (
	_In_ PR_STRING target
)
{
	return r_format_string (L"%s\\" DATALOCATION_STAGING_FOLDER, target->buffer, r_app_getnameshort ());
}

VOID datalocation_reportrejected ()
{
	PR_STRING rejected_path;
	NTSTATUS status;

	rejected_path = r_app_getrejecteddatadirectory (&status);

	if (!rejected_path)
		return;

	messagebox_error (NULL, r_locale_getstring (IDS_DATALOCATION_FAILED), status, rejected_path->buffer, ET_NATIVE);

	r_obj_dereference (rejected_path);
}

static PR_STRING datalocation_describefound (
	_In_ PR_STRING directory
)
{
	WIN32_FILE_ATTRIBUTE_DATA info;
	WCHAR count_string[16];
	PR_STRING rules_path;
	PR_STRING config_path;
	PR_STRING folder;
	PR_STRING date = NULL;
	PR_STRING apps;
	PR_STRING modified;
	PR_STRING string;
	ULONG apps_count;
	ULONG rules_count;
	NTSTATUS status;

	rules_path = r_format_string (L"%s\\" XML_RULES_FILE_FORMAT, directory->buffer, r_app_getnameshort ());
	config_path = r_format_string (L"%s\\%s.ini", directory->buffer, r_app_getnameshort ());

	folder = r_format_string (r_locale_getformat (IDS_DATAFOUND_FOLDER, L"%s"), directory->buffer);

	if (GetFileAttributesExW (rules_path->buffer, GetFileExInfoStandard, &info) || GetFileAttributesExW (config_path->buffer, GetFileExInfoStandard, &info))
		date = r_format_unixtime (r_unixtime_from_filetime (&info.ftLastWriteTime), FDTF_SHORTDATE | FDTF_SHORTTIME);

	if (r_obj_isstringempty (date))
	{
		string = r_format_string (L"%s\n\n%s", r_locale_getstring (IDS_QUESTION_DATAFOUND_TEXT), folder->buffer);
	}
	else
	{
		status = rules_xml_countitems (rules_path, &apps_count, &rules_count);

		if (!NT_SUCCESS (status))
		{
			modified = r_format_string (r_locale_getformat (IDS_DATAFOUND_MODIFIED, L"%s"), date->buffer);
		}
		else
		{
			if (apps_count == 1)
			{
				apps = r_format_string (r_locale_getformat (IDS_DATAFOUND_APP, L"%s"), date->buffer);
			}
			else
			{
				r_str_fromulong (count_string, RTL_NUMBER_OF (count_string), apps_count);

				apps = r_format_string (r_locale_getformat (IDS_DATAFOUND_APPS, L"%s, %s"), date->buffer, count_string);
			}

			if (rules_count == 1)
			{
				modified = r_format_string (r_locale_getformat (IDS_DATAFOUND_RULE, L"%s"), apps->buffer);
			}
			else
			{
				r_str_fromulong (count_string, RTL_NUMBER_OF (count_string), rules_count);

				modified = r_format_string (r_locale_getformat (IDS_DATAFOUND_RULES, L"%s, %s"), apps->buffer, count_string);
			}

			r_obj_dereference (apps);
		}

		string = r_format_string (L"%s\n\n%s\n%s", r_locale_getstring (IDS_QUESTION_DATAFOUND_TEXT), folder->buffer, modified->buffer);

		r_obj_dereference (modified);
	}

	if (date)
		r_obj_dereference (date);

	r_obj_dereference (folder);
	r_obj_dereference (config_path);
	r_obj_dereference (rules_path);

	return string;
}

_Success_ (NT_SUCCESS (return))
NTSTATUS datalocation_settlefound ()
{
	PR_STRING directory;
	PR_STRING content;
	INT answer;
	NTSTATUS status;

	directory = r_app_getfounddatadirectory ();

	if (!directory)
		return STATUS_SUCCESS;

	// without the configuration of the folder: the language of Windows
	r_locale_initialize ();

	content = datalocation_describefound (directory);

	answer = messagebox_askdecision (
		r_locale_getstring (IDS_QUESTION_DATAFOUND),
		content->buffer,
		r_locale_getstring (IDS_DATAFOUND_TAKE),
		r_locale_getstring (IDS_RESET)
	);

	r_obj_dereference (content);

	if (answer != IDYES && answer != IDNO)
		return STATUS_CANCELLED;

	status = r_app_settledatadirectory (answer == IDYES);

	if (!NT_SUCCESS (status))
	{
		messagebox_error (NULL, r_locale_getstring (IDS_DATALOCATION_FAILED), status, directory->buffer, ET_NATIVE);

		return status;
	}

	r_locale_initialize ();

	return STATUS_SUCCESS;
}

NTSTATUS datalocation_takeover (
	_In_ BOOLEAN is_interactive
)
{
	PR_STRING items[DATALOCATION_ITEMS_COUNT] = {0};
	BOOLEAN is_staged[DATALOCATION_ITEMS_COUNT] = {0};
	WCHAR stamp[16];
	PR_STRING source;
	PR_STRING target;
	PR_STRING staging;
	PR_STRING message;
	PR_STRING recovery_path = NULL;
	INT answer;
	NTSTATUS status;

	if (datalocation_isforced () || r_app_getportablemarker () != PortableMarkerMoving)
		return STATUS_SUCCESS;

	source = r_app_getdirectory ();
	target = datalocation_gettarget (FALSE);

	// the marker stays, so the next start asks again
	if (!target || r_str_isequal (&source->sr, &target->sr, TRUE))
	{
		messagebox_error (NULL, r_locale_getstring (IDS_DATALOCATION_FAILED), STATUS_OBJECT_PATH_INVALID, target ? target->buffer : NULL, ET_NATIVE);

		if (target)
			r_obj_dereference (target);

		return STATUS_OBJECT_PATH_INVALID;
	}

	if (datalocation_hasanyitem (source))
	{
		if (!is_interactive)
		{
			r_obj_dereference (target);

			return STATUS_CANCELLED;
		}

		message = r_format_string (r_locale_getformat (IDS_QUESTION_DATALOCATION_TAKEOVER_TEXT, L"%s"), target->buffer);

		// closing the window counts as no
		answer = messagebox_askverbs (
			r_locale_getstring (IDS_QUESTION_DATALOCATION_TAKEOVER),
			message->buffer,
			r_locale_getstring (IDS_DATALOCATION_TAKEOVER),
			r_locale_getstring (IDS_DATALOCATION_TAKEOVER_SKIP)
		);

		r_obj_dereference (message);

		if (!answer)
		{
			r_obj_dereference (target);

			return STATUS_CANCELLED;
		}
	}
	else
	{
		answer = IDNO;
	}

	if (answer == IDYES)
	{
		if (!datalocation_hasnolink (NULL, source, FALSE) || !datalocation_hasnolink (NULL, target, TRUE))
		{
			r_obj_dereference (target);

			return STATUS_UNTRUSTED_MOUNT_POINT;
		}

		datalocation_getitems (items);

		if (!r_fs_exists (&target->sr))
			r_fs_createdirectory (&target->sr);

		staging = datalocation_getstaging (target);

		// the program folder keeps its files, only the target gets a migration folder
		status = datalocation_stage (source, staging, items, is_staged);

		if (NT_SUCCESS (status))
		{
			r_app_getdatestamp (stamp);

			status = datalocation_commit (target, staging, items, is_staged, stamp, &recovery_path);
		}

		r_obj_dereference (staging);
		datalocation_freeitems (items);

		if (!NT_SUCCESS (status))
		{
			// the marker stays "<name>-moving", so the next start asks again
			messagebox_error (NULL, r_locale_getstring (IDS_DATALOCATION_FAILED), status, recovery_path ? recovery_path->buffer : target->buffer, ET_NATIVE);

			if (recovery_path)
				r_obj_dereference (recovery_path);

			r_obj_dereference (target);

			return status;
		}

		// the configuration may have been read from the target before the copy
		r_config_initialize ();
		r_locale_initialize ();
	}

	// "yes" or "no", the copy is installed now: "<name>-moving" becomes "<name>-fixed"
	status = datalocation_setmarker (FALSE);

	if (!NT_SUCCESS (status))
		messagebox_error (NULL, r_locale_getstring (IDS_DATALOCATION_FAILED), status, L"portable.dat", ET_NATIVE);

	r_obj_dereference (target);

	return status;
}

VOID datalocation_switch (
	_In_ HWND hwnd
)
{
	PR_STRING items[DATALOCATION_ITEMS_COUNT] = {0};
	BOOLEAN is_staged[DATALOCATION_ITEMS_COUNT] = {0};
	WCHAR stamp[16];
	R_STRINGBUILDER existing;
	PR_STRING existing_string;
	PR_STRING source;
	PR_STRING target;
	PR_STRING staging;
	PR_STRING message;
	PR_STRING retired_path;
	PR_STRING recovery_path = NULL;
	HWND hmain;
	BOOLEAN is_toportable;
	NTSTATUS status;

	if (datalocation_isforced ())
		return;

	is_toportable = !r_app_isportable ();

	source = r_app_getdatadirectory ();
	target = datalocation_gettarget (is_toportable);

	if (!source || !target || r_str_isequal (&source->sr, &target->sr, TRUE))
	{
		messagebox_error (hwnd, r_locale_getstring (IDS_DATALOCATION_FAILED), STATUS_OBJECT_PATH_INVALID, target ? target->buffer : NULL, ET_NATIVE);

		if (target)
			r_obj_dereference (target);

		return;
	}

	message = r_format_string (L"%s\r\n\r\n%s\r\n\r\n%s", target->buffer, r_locale_getstring (IDS_DATALOCATION_KEEPMIGRATION), r_locale_getstring (IDS_DATALOCATION_RESTART));

	if (messagebox_show (hwnd, MB_YESNO | MB_ICONQUESTION, r_locale_getstring (is_toportable ? IDS_QUESTION_DATALOCATION_TOPORTABLE : IDS_QUESTION_DATALOCATION_TOFIXED), message->buffer) != IDYES)
	{
		r_obj_dereference (message);
		r_obj_dereference (target);

		return;
	}

	r_obj_dereference (message);

	if (!datalocation_hasnolink (hwnd, source, FALSE))
	{
		r_obj_dereference (target);

		return;
	}

	// commit whatever is still pending, so the copy below holds the current state
	hmain = app_frame_gethwnd ();

	if (hmain)
	{
		listview_flushgrouprefresh (hmain);
		wfp_flushqueuedfilters ();
		status = rulesfile_save_flush (hmain);

		if (!NT_SUCCESS (status))
		{
			r_obj_dereference (target);

			return;
		}
	}

	datalocation_getitems (items);

	// %ProgramData% lets every user create the target before bwall classic does, or a junction under its
	// name: it is prepared as at the elevated start before anything is listed or copied there
	if (!is_toportable)
	{
		status = r_app_preparesecuredirectory (target, &retired_path);

		if (retired_path)
		{
			r_log (LOG_LEVEL_WARNING, NULL, L"r_app_preparesecuredirectory", 0, retired_path->buffer);

			if (!NT_SUCCESS (status))
				r_obj_movereference ((PVOID_PTR)&target, r_format_string (L"%s\r\n%s", target->buffer, retired_path->buffer));

			r_obj_dereference (retired_path);
		}

		if (!NT_SUCCESS (status))
		{
			messagebox_error (hwnd, r_locale_getstring (IDS_DATALOCATION_FAILED), status, target->buffer, ET_NATIVE);

			goto CleanupExit;
		}
	}

	if (!datalocation_hasnolink (hwnd, target, TRUE))
		goto CleanupExit;

	r_obj_initializestringbuilder (&existing, 256);

	for (ULONG_PTR i = 0; i < DATALOCATION_ITEMS_COUNT; i++)
	{
		if (datalocation_hasitem (target, items[i], datalocation_isfolderitem (i)))
		{
			r_obj_appendstringbuilder (&existing, items[i]->buffer);
			r_obj_appendstringbuilder (&existing, SZ_CRLF);
		}
	}

	existing_string = r_obj_finalstringbuilder (&existing);

	if (!r_obj_isstringempty2 (existing_string))
	{
		message = r_format_string (L"%s\r\n%s\r\n%s", target->buffer, existing_string->buffer, r_locale_getstring (IDS_DATALOCATION_KEEPMIGRATION));

		messagebox_show (hwnd, MB_OK | MB_ICONINFORMATION, r_locale_getstring (IDS_QUESTION_DATALOCATION_OVERWRITE), message->buffer);

		r_obj_dereference (message);
	}

	r_obj_deletestringbuilder (&existing);

	staging = datalocation_getstaging (target);

	if (!r_fs_exists (&target->sr))
		r_fs_createdirectory (&target->sr);

	// the packet log keeps its file open and the log workers write on; close it before the copy,
	// so a line written meanwhile cannot make the size check of the copy fail, and so the log
	// folder can be renamed
	logfile_init (FALSE);

	status = datalocation_stage (source, staging, items, is_staged);

	if (!NT_SUCCESS (status))
	{
		messagebox_error (hwnd, r_locale_getstring (IDS_DATALOCATION_FAILED), status, target->buffer, ET_NATIVE);

		r_obj_dereference (staging);

		logfile_init (r_config_getboolean (CFG_LOG_ENABLED, FALSE, NULL));

		goto CleanupExit;
	}

	// the source uses the same stamp below
	r_app_getdatestamp (stamp);

	status = datalocation_commit (target, staging, items, is_staged, stamp, &recovery_path);

	if (!NT_SUCCESS (status))
	{
		// the source is still complete and the marker unchanged, so bwall classic keeps working
		// from there
		messagebox_error (hwnd, r_locale_getstring (IDS_DATALOCATION_FAILED), status, recovery_path ? recovery_path->buffer : staging->buffer, ET_NATIVE);

		if (recovery_path)
			r_obj_dereference (recovery_path);

		r_obj_dereference (staging);

		logfile_init (r_config_getboolean (CFG_LOG_ENABLED, FALSE, NULL));

		goto CleanupExit;
	}

	r_obj_dereference (staging);

	status = datalocation_setmarker (is_toportable);

	if (!NT_SUCCESS (status))
	{
		messagebox_error (hwnd, r_locale_getstring (IDS_DATALOCATION_FAILED), status, L"portable.dat", ET_NATIVE);

		logfile_init (r_config_getboolean (CFG_LOG_ENABLED, FALSE, NULL));

		goto CleanupExit;
	}

	// the config and rules file are frozen first: shutting down still saves window position, columns
	// and the rules file, which would recreate them where they were just moved away, and a later switch
	// back would then find "existing data" there.
	r_config_setreadonly ();

	g_rulesfile_info.is_readonly = TRUE;

	for (ULONG_PTR i = 0; i < DATALOCATION_ITEMS_COUNT; i++)
	{
		if (!is_staged[i])
			continue;

		status = datalocation_retireitem (source, items[i], datalocation_isfolderitem (i), stamp, NULL);

		if (!NT_SUCCESS (status))
			r_log_v (LOG_LEVEL_WARNING, NULL, TEXT (__FUNCTION__), status, L"%s\\%s", source->buffer, items[i]->buffer);
	}

	datalocation_freeitems (items);
	r_obj_dereference (target);

	messagebox_show (hwnd, MB_OK | MB_ICONINFORMATION, NULL, r_locale_getstring (IDS_DATALOCATION_DONE));

	// the mode is cached for the lifetime of this process (r_app_isportable)
	app_frame_restartnow ();

	return;

CleanupExit:

	datalocation_freeitems (items);
	r_obj_dereference (target);
}
