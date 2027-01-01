// skipuac.c
// bwall classic start task, from Henry++'s routine library
//
// Copyright (c) 2012-2025 Henry++

#include "lib/routine.h"
#include "app/skipuac.h"
#include "app.h"
#include "res/resource.h"
#include "app/app_frame.h"
#include "app/messagebox.h"

// The task is started on demand by any program of the user, with arguments of its choosing
// ($(Arg0)). Its fixed "-skipuac" in front of them tells the elevated instance so, and that
// instance then honours nothing but "-minimized" (see skipuac_isstartedbytask). Otherwise
// "schtasks /run" could have it run "-install -silent -temp" with admin rights.
#define SKIPUAC_TASK_ARGUMENTS L"-skipuac $(Arg0)"

#define SKIPUAC_TASK_DESCRIPTION APP_NAME L" - starts " APP_NAME L" with administrator rights without the UAC prompt. Created when you enable \"Start without the administrator prompt (UAC)\" in the options; turn that off to remove this task."

// The access rights that let an account change or replace the program file. SYNCHRONIZE and
// READ_CONTROL belong to every "read & execute" entry and do not count.
#define SKIPUAC_FILE_WRITE_ACCESS (DELETE | WRITE_DAC | WRITE_OWNER | FILE_WRITE_DATA | FILE_APPEND_DATA | FILE_WRITE_EA | FILE_WRITE_ATTRIBUTES | GENERIC_ALL | GENERIC_WRITE)

// The access rights on its folder that let an account replace the program file or put a dll
// next to it
#define SKIPUAC_FOLDER_WRITE_ACCESS (DELETE | WRITE_DAC | WRITE_OWNER | FILE_ADD_FILE | FILE_DELETE_CHILD | GENERIC_ALL | GENERIC_WRITE)

// The access rights on a folder further up that let an account rename the program folder or one
// above it and put its own in its place, or grant itself those rights
#define SKIPUAC_PARENT_WRITE_ACCESS (DELETE | WRITE_DAC | WRITE_OWNER | FILE_DELETE_CHILD | GENERIC_ALL | GENERIC_WRITE)

#define SKIPUAC_TRUSTEDINSTALLER_SID L"S-1-5-80-956008885-3418522649-1831038044-1853292631-2271478464"

static BOOLEAN skipuac_istrustedsid (
	_In_ PSID sid,
	_In_opt_ PSID trustedinstaller_sid
)
{
	if (IsWellKnownSid (sid, WinLocalSystemSid) || IsWellKnownSid (sid, WinBuiltinAdministratorsSid))
		return TRUE;

	return trustedinstaller_sid && EqualSid (sid, trustedinstaller_sid);
}

// the owner must be system, the administrators or TrustedInstaller too: an owner may always change
// the dacl. A missing dacl is open to anybody; one that cannot be read does not count as protected.
static BOOLEAN skipuac_iswriteprotected (
	_In_ PR_STRINGREF path,
	_In_ BOOLEAN is_directory,
	_In_ ACCESS_MASK write_access,
	_In_opt_ PSID trustedinstaller_sid
)
{
	PSECURITY_DESCRIPTOR security_descriptor;
	PSECURITY_DESCRIPTOR owner_descriptor = NULL;
	PACCESS_ALLOWED_ACE ace = {0};
	PSID owner = NULL;
	PSID sid;
	PACL dacl;
	HANDLE hfile;
	ULONG attributes;
	BOOLEAN is_protected;
	NTSTATUS status;

	// the check below would describe the target of a link, but the task runs through the link itself
	status = r_fs_getattributes (path, &attributes);

	if (!NT_SUCCESS (status) || (attributes & FILE_ATTRIBUTE_REPARSE_POINT))
		return FALSE;

	// opened for its dacl only, a folder as a folder (r_fs_getsecurityinfo opens a path as a file)
	status = r_fs_openfile (path, READ_CONTROL, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, 0, is_directory, &hfile);

	if (!NT_SUCCESS (status))
		return FALSE;

	status = r_fs_getsecurityinfo (hfile, NULL, &security_descriptor, &dacl);

	if (GetSecurityInfo (hfile, SE_FILE_OBJECT, OWNER_SECURITY_INFORMATION, &owner, NULL, NULL, NULL, &owner_descriptor) != ERROR_SUCCESS)
		owner_descriptor = NULL;

	NtClose (hfile);

	if (!NT_SUCCESS (status))
	{
		if (owner_descriptor)
			LocalFree (owner_descriptor);

		return FALSE;
	}

	is_protected = (dacl != NULL && owner_descriptor && owner && skipuac_istrustedsid (owner, trustedinstaller_sid));

	if (owner_descriptor)
		LocalFree (owner_descriptor);

	for (WORD ace_index = 0; is_protected && ace_index < dacl->AceCount; ace_index++)
	{
		status = RtlGetAce (dacl, ace_index, &ace);

		if (!NT_SUCCESS (status))
			continue;

		// an inherit-only entry applies to the objects below only
		if (ace->Header.AceType != ACCESS_ALLOWED_ACE_TYPE || (ace->Header.AceFlags & INHERIT_ONLY_ACE))
			continue;

		if (!(ace->Mask & write_access))
			continue;

		sid = &ace->SidStart;

		if (skipuac_istrustedsid (sid, trustedinstaller_sid))
			continue;

		is_protected = FALSE;
	}

	r_mem_free (security_descriptor);

	return is_protected;
}

static BOOLEAN skipuac_issecurelocation ()
{
	R_STRINGREF separator_sr = PR_STRINGREF_INIT (L"\\");
	R_STRINGREF path;
	PR_STRING directory;
	PR_STRING parent;
	PR_STRING root;
	PSID trustedinstaller_sid = NULL;
	BOOLEAN is_secure;

	r_obj_initializestringref (&path, r_sys_getimagepath ());

	if (!ConvertStringSidToSidW (SKIPUAC_TRUSTEDINSTALLER_SID, &trustedinstaller_sid))
		trustedinstaller_sid = NULL;

	is_secure = skipuac_iswriteprotected (&path, FALSE, SKIPUAC_FILE_WRITE_ACCESS, trustedinstaller_sid);

	if (is_secure)
	{
		directory = r_path_getbasedirectory (&path);

		is_secure = directory && skipuac_iswriteprotected (&directory->sr, TRUE, SKIPUAC_FOLDER_WRITE_ACCESS, trustedinstaller_sid);

		while (is_secure && directory && (parent = r_path_getbasedirectory (&directory->sr)))
		{
			r_obj_movereference ((PVOID_PTR)&directory, parent);

			// "X:" needs its separator back to name the root, not the current folder of the drive.
			// The root of a drive cannot be renamed or deleted, DELETE on it does not matter.
			if (r_str_getlength2 (&directory->sr) == 2 && directory->buffer[1] == L':')
			{
				root = r_obj_concatstringrefs (2, &directory->sr, &separator_sr);

				is_secure = skipuac_iswriteprotected (&root->sr, TRUE, SKIPUAC_PARENT_WRITE_ACCESS & ~DELETE, trustedinstaller_sid);

				r_obj_dereference (root);
			}
			else
			{
				is_secure = skipuac_iswriteprotected (&directory->sr, TRUE, SKIPUAC_PARENT_WRITE_ACCESS, trustedinstaller_sid);
			}
		}

		if (directory)
			r_obj_dereference (directory);
	}

	if (trustedinstaller_sid)
		LocalFree (trustedinstaller_sid);

	return is_secure;
}

// one task per account (the name ends in its sid), so nobody replaces the task of another user;
// NULL when the sid cannot be read
static BSTR skipuac_gettaskname ()
{
	PR_TOKEN_ATTRIBUTES token;
	PR_STRING sid_string;
	WCHAR buffer[256];

	token = r_sys_getcurrenttoken ();

	if (!token->token_sid || !NT_SUCCESS (r_str_fromsid (token->token_sid, &sid_string)))
		return NULL;

	r_str_printf (buffer, RTL_NUMBER_OF (buffer), L"%s (%s)", APP_SKIPUAC_NAME, sid_string->buffer);

	r_obj_dereference (sid_string);

	return SysAllocString (buffer);
}

HRESULT skipuac_checkmodulepath (
	_In_ IRegisteredTaskPtr registered_task
)
{
	IActionCollection *action_collection = NULL;
	ITaskDefinition *task_definition = NULL;
	IExecAction *exec_action = NULL;
	IAction *action = NULL;
	BSTR task_path = NULL;
	BSTR task_args = NULL;
	R_STRINGREF task_path_sr;
	R_STRINGREF task_args_sr;
	R_STRINGREF expected_args_sr = PR_STRINGREF_INIT (SKIPUAC_TASK_ARGUMENTS);
	LONG count;
	HRESULT status;

	status = IRegisteredTask_get_Definition (registered_task, &task_definition);

	if (FAILED (status))
		goto CleanupExit;

	status = ITaskDefinition_get_Actions (task_definition, &action_collection);

	if (FAILED (status))
		goto CleanupExit;

	status = IActionCollection_get_Count (action_collection, &count);

	if (FAILED (status))
		goto CleanupExit;

	if (count != 1)
	{
		status = SCHED_E_INVALID_TASK;

		goto CleanupExit;
	}

	status = IActionCollection_get_Item (action_collection, 1, &action);

	if (FAILED (status))
		goto CleanupExit;

	status = IAction_QueryInterface (action, &IID_IExecAction, &exec_action);

	if (FAILED (status))
		goto CleanupExit;

	status = IExecAction_get_Path (exec_action, &task_path);

	if (FAILED (status))
		goto CleanupExit;

	PathUnquoteSpacesW (task_path);

	// r_str_compare is a natural-sort comparison (it skips whitespace and
	// compares digit runs numerically), so it must not be used as an equality
	// test for a security check.
	r_obj_initializestringref (&task_path_sr, task_path);

	if (!r_str_isequal2 (&task_path_sr, r_sys_getimagepath (), TRUE))
	{
		status = SCHED_E_INVALID_TASK;

		goto CleanupExit;
	}

	status = IExecAction_get_Arguments (exec_action, &task_args);

	if (FAILED (status))
		goto CleanupExit;

	r_obj_initializestringref (&task_args_sr, task_args ? task_args : L"");

	if (!r_str_isequal (&task_args_sr, &expected_args_sr, FALSE))
		status = SCHED_E_INVALID_TASK;

CleanupExit:

	if (task_args)
		SysFreeString (task_args);

	if (task_path)
		SysFreeString (task_path);

	if (exec_action)
		IExecAction_Release (exec_action);

	if (action)
		IAction_Release (action);

	if (action_collection)
		IActionCollection_Release (action_collection);

	if (task_definition)
		ITaskDefinition_Release (task_definition);

	return status;
}

BOOLEAN skipuac_isstartedbytask ()
{
	return r_sys_getopt (r_sys_getcommandline (), L"skipuac", NULL);
}

BOOLEAN skipuac_isenabled ()
{
	IRegisteredTask *registered_task = NULL;
	ITaskService *task_service = NULL;
	ITaskFolder *task_folder = NULL;
	VARIANT empty = {0};
	BSTR task_name = NULL;
	HRESULT status;

	status = CoCreateInstance (&CLSID_TaskScheduler, NULL, CLSCTX_INPROC_SERVER, &IID_ITaskService, &task_service);

	if (FAILED (status))
		goto CleanupExit;

	V_VT (&empty) = VT_NULL;

	status = ITaskService_Connect (task_service, empty, empty, empty, empty);

	if (FAILED (status))
		goto CleanupExit;

	status = ITaskService_GetFolder (task_service, NULL, &task_folder);

	if (FAILED (status))
		goto CleanupExit;

	task_name = skipuac_gettaskname ();

	if (!task_name)
	{
		status = E_OUTOFMEMORY;

		goto CleanupExit;
	}

	status = ITaskFolder_GetTask (task_folder, task_name, &registered_task);

	if (FAILED (status))
		goto CleanupExit;

	status = skipuac_checkmodulepath (registered_task);

CleanupExit:

	if (task_name)
		SysFreeString (task_name);

	if (registered_task)
		IRegisteredTask_Release (registered_task);

	if (task_folder)
		ITaskFolder_Release (task_folder);

	if (task_service)
		ITaskService_Release (task_service);

	return SUCCEEDED (status);
}

HRESULT skipuac_enable (
	_In_opt_ HWND hwnd,
	_In_ BOOLEAN is_enable
)
{
	IActionCollection *action_collection = NULL;
	IRegistrationInfo *registration_info = NULL;
	IRegisteredTask *registered_task = NULL;
	ITaskDefinition *task_definition = NULL;
	ITaskSettings2 *task_settings2 = NULL;
	ITaskSettings *task_settings = NULL;
	ITaskService *task_service = NULL;
	ITaskFolder *task_folder = NULL;
	IExecAction *exec_action = NULL;
	IPrincipal *principal = NULL;
	IAction *action = NULL;
	VARIANT empty = {0};
	BSTR task_time_limit = NULL;
	BSTR task_directory = NULL;
	BSTR task_description = NULL;
	BSTR task_author = NULL;
	BSTR task_name = NULL;
	BSTR task_path = NULL;
	BSTR task_args = NULL;
	BSTR task_url = NULL;
	HRESULT status;

	if (hwnd && is_enable)
	{
		if (!skipuac_issecurelocation ())
		{
			PR_STRING warning_text;
			BOOLEAN is_confirmed;

			warning_text = r_format_string (
				L"%s\r\n\r\n<a href=\"%s\">%s</a>",
				r_locale_getstring (IDS_SKIPUAC_WARNING),
				APP_SKIPUAC_LEARNMORE_URL,
				r_locale_getstring (IDS_SKIPUAC_LEARNMORE)
			);

			is_confirmed = messagebox_confirm (hwnd, r_locale_getstring (IDS_SKIPUAC_QUESTION), warning_text->buffer, NULL, TRUE);

			r_obj_dereference (warning_text);

			if (!is_confirmed)
				return E_ABORT;
		}
	}

	status = CoCreateInstance (&CLSID_TaskScheduler, NULL, CLSCTX_INPROC_SERVER, &IID_ITaskService, &task_service);

	if (FAILED (status))
		goto CleanupExit;

	V_VT (&empty) = VT_NULL;

	status = ITaskService_Connect (task_service, empty, empty, empty, empty);

	if (FAILED (status))
		goto CleanupExit;

	status = ITaskService_GetFolder (task_service, NULL, &task_folder);

	if (FAILED (status))
		goto CleanupExit;

	task_name = skipuac_gettaskname ();

	if (!task_name)
	{
		status = E_OUTOFMEMORY;

		goto CleanupExit;
	}

	if (is_enable)
	{
		status = ITaskService_NewTask (task_service, 0, &task_definition);

		if (FAILED (status))
			goto CleanupExit;

		status = ITaskDefinition_get_RegistrationInfo (task_definition, &registration_info);

		if (FAILED (status))
			goto CleanupExit;

		task_author = SysAllocString (app_frame_getauthor ());
		task_url = SysAllocString (r_app_getwebsite_url ());
		task_description = SysAllocString (SKIPUAC_TASK_DESCRIPTION);

		IRegistrationInfo_put_Author (registration_info, task_author);
		IRegistrationInfo_put_URI (registration_info, task_url);
		IRegistrationInfo_put_Description (registration_info, task_description);

		status = ITaskDefinition_get_Settings (task_definition, &task_settings);

		if (FAILED (status))
			goto CleanupExit;

		// win10+
		ITaskSettings_put_Compatibility (task_settings, TASK_COMPATIBILITY_V2_4);

		task_time_limit = SysAllocString (L"PT0S");

		ITaskSettings_put_MultipleInstances (task_settings, TASK_INSTANCES_PARALLEL);
		ITaskSettings_put_DisallowStartIfOnBatteries (task_settings, VARIANT_FALSE);
		ITaskSettings_put_StopIfGoingOnBatteries (task_settings, VARIANT_FALSE);
		ITaskSettings_put_ExecutionTimeLimit (task_settings, task_time_limit);
		ITaskSettings_put_AllowHardTerminate (task_settings, VARIANT_FALSE);
		ITaskSettings_put_StartWhenAvailable (task_settings, VARIANT_TRUE);
		ITaskSettings_put_AllowDemandStart (task_settings, VARIANT_TRUE);
		ITaskSettings_put_Priority (task_settings, 1); // HIGH_PRIORITY_CLASS

		status = ITaskSettings_QueryInterface (task_settings, &IID_ITaskSettings2, &task_settings2);

		if (SUCCEEDED (status))
		{
			ITaskSettings2_put_UseUnifiedSchedulingEngine (task_settings2, VARIANT_TRUE);
			ITaskSettings2_put_DisallowStartOnRemoteAppSession (task_settings2, VARIANT_TRUE);

			ITaskSettings2_Release (task_settings2);
		}

		status = ITaskDefinition_get_Principal (task_definition, &principal);

		if (FAILED (status))
			goto CleanupExit;

		IPrincipal_put_RunLevel (principal, TASK_RUNLEVEL_HIGHEST);
		IPrincipal_put_LogonType (principal, TASK_LOGON_INTERACTIVE_TOKEN);

		status = ITaskDefinition_get_Actions (task_definition, &action_collection);

		if (FAILED (status))
			goto CleanupExit;

		status = IActionCollection_Create (action_collection, TASK_ACTION_EXEC, &action);

		if (FAILED (status))
			goto CleanupExit;

		status = IAction_QueryInterface (action, &IID_IExecAction, &exec_action);

		if (FAILED (status))
			goto CleanupExit;

		task_path = SysAllocString (r_sys_getimagepath ());
		task_directory = SysAllocString (r_app_getdirectory ()->buffer);
		task_args = SysAllocString (SKIPUAC_TASK_ARGUMENTS);

		IExecAction_put_Path (exec_action, task_path);
		IExecAction_put_WorkingDirectory (exec_action, task_directory);
		IExecAction_put_Arguments (exec_action, task_args);

		ITaskFolder_DeleteTask (task_folder, task_name, 0);

		status = ITaskFolder_RegisterTaskDefinition (
			task_folder,
			task_name,
			task_definition,
			TASK_CREATE_OR_UPDATE,
			empty,
			empty,
			TASK_LOGON_INTERACTIVE_TOKEN,
			empty,
			&registered_task
		);
	}
	else
	{
		status = ITaskFolder_DeleteTask (task_folder, task_name, 0);

		if (status == E_NOT_SET)
			status = S_OK;
	}

CleanupExit:

	if (task_name)
		SysFreeString (task_name);

	if (task_author)
		SysFreeString (task_author);

	if (task_description)
		SysFreeString (task_description);

	if (task_url)
		SysFreeString (task_url);

	if (task_time_limit)
		SysFreeString (task_time_limit);

	if (task_path)
		SysFreeString (task_path);

	if (task_directory)
		SysFreeString (task_directory);

	if (task_args)
		SysFreeString (task_args);

	if (registered_task)
		IRegisteredTask_Release (registered_task);

	if (exec_action)
		IExecAction_Release (exec_action);

	if (action)
		IAction_Release (action);

	if (action_collection)
		IActionCollection_Release (action_collection);

	if (principal)
		IPrincipal_Release (principal);

	if (task_settings)
		ITaskSettings_Release (task_settings);

	if (registration_info)
		IRegistrationInfo_Release (registration_info);

	if (task_definition)
		ITaskDefinition_Release (task_definition);

	if (task_folder)
		ITaskFolder_Release (task_folder);

	if (task_service)
		ITaskService_Release (task_service);

	if (hwnd && FAILED (status))
		messagebox_error (hwnd, r_locale_getstring (IDS_SKIPUAC_FAILED), status, NULL, ET_WINDOWS);

	return status;
}

BOOLEAN skipuac_run ()
{
	IRegisteredTask *registered_task = NULL;
	IRunningTask *running_task = NULL;
	ITaskService *task_service = NULL;
	ITaskFolder *task_folder = NULL;
	VARIANT empty = {0};
	BSTR task_name = NULL;
	BSTR task_args = NULL;
	WCHAR arguments[512] = {0};
	VARIANT params = {0};
	LPWSTR *arga;
	ULONG attempts = 6;
	TASK_STATE state;
	INT numargs;
	HRESULT status;

	status = CoCreateInstance (&CLSID_TaskScheduler, NULL, CLSCTX_INPROC_SERVER, &IID_ITaskService, &task_service);

	if (FAILED (status))
		goto CleanupExit;

	V_VT (&empty) = VT_NULL;

	status = ITaskService_Connect (task_service, empty, empty, empty, empty);

	if (FAILED (status))
		goto CleanupExit;

	status = ITaskService_GetFolder (task_service, NULL, &task_folder);

	if (FAILED (status))
		goto CleanupExit;

	task_name = skipuac_gettaskname ();

	if (!task_name)
	{
		status = E_OUTOFMEMORY;

		goto CleanupExit;
	}

	status = ITaskFolder_GetTask (task_folder, task_name, &registered_task);

	if (FAILED (status))
		goto CleanupExit;

	status = skipuac_checkmodulepath (registered_task);

	if (FAILED (status))
		goto CleanupExit;

	arga = CommandLineToArgvW (r_sys_getcommandline (), &numargs);

	if (arga)
	{
		if (numargs > 1)
		{
			for (INT i = 1; i < numargs; i++)
			{
				r_str_appendformat (arguments, RTL_NUMBER_OF (arguments), L"%s ", arga[i]);
			}

			StrTrimW (arguments, L" ");
		}

		LocalFree (arga);
	}

	if (!r_str_isempty2 (arguments))
	{
		task_args = SysAllocString (arguments);

		params.vt = VT_BSTR;
		params.bstrVal = task_args;
	}
	else
	{
		params = empty;
	}

	// see app_frame_runasadmin: the task's process gets no foreground right of its own
	AllowSetForegroundWindow (ASFW_ANY);

	status = IRegisteredTask_RunEx (registered_task, params, TASK_RUN_AS_SELF, 0, NULL, &running_task);

	if (FAILED (status))
		goto CleanupExit;

	status = E_ABORT;

	do
	{
		IRunningTask_Refresh (running_task);

		if (SUCCEEDED (IRunningTask_get_State (running_task, &state)))
		{
			// a disabled task starts nothing: E_ABORT stays, the caller falls back to the uac prompt
			if (state == TASK_STATE_DISABLED)
			{
				break;
			}
			else if (state == TASK_STATE_RUNNING)
			{
				status = S_OK;

				break;
			}
		}

		r_sys_sleep (250);
	}
	while (--attempts);

CleanupExit:

	if (task_name)
		SysFreeString (task_name);

	if (task_args)
		SysFreeString (task_args);

	if (running_task)
		IRunningTask_Release (running_task);

	if (registered_task)
		IRegisteredTask_Release (registered_task);

	if (task_folder)
		ITaskFolder_Release (task_folder);

	if (task_service)
		ITaskService_Release (task_service);

	return SUCCEEDED (status);
}
