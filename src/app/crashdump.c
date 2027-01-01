// Copyright (c) 2027 Bolle - https://github.com/Bolle1987
// simplewall: Copyright (c) 2016-2026 Henry++

#include "lib/routine.h"
#include "app/crashdump.h"
#include "res/resource.h"
#include "app/messagebox.h"
#include "ui/theme/theme.h"

typedef struct R_EXCEPTION_CONTEXT
{
	PEXCEPTION_POINTERS exception_ptr;
	ULONG thread_id;
} R_EXCEPTION_CONTEXT, *PR_EXCEPTION_CONTEXT;

// "1" in an unattended sandbox run, inherited by every process it starts
#define CRASHDUMP_UNATTENDED_VARIABLE L"BWALL_TEST_AUTORUN"

// read once at the start: in an unattended run a crash ends without the report dialog, which
// nobody would answer
static BOOLEAN s_is_unattended = FALSE;

static BOOLEAN crashdump_isunattended ()
{
	static R_STRINGREF name_sr = PR_STRINGREF_INIT (CRASHDUMP_UNATTENDED_VARIABLE);

	PR_STRING value;
	BOOLEAN is_unattended;

	if (!NT_SUCCESS (r_sys_getenvironmentvariable (NULL, &name_sr, &value)))
		return FALSE;

	is_unattended = r_str_isequal2 (&value->sr, L"1", FALSE);

	r_obj_dereference (value);

	return is_unattended;
}

static ULONG NTAPI crashdump_exceptionfilter_worker (
	_In_ PVOID arglist
)
{
	PR_EXCEPTION_CONTEXT context = (PR_EXCEPTION_CONTEXT)arglist;
	PEXCEPTION_POINTERS exception_ptr = context->exception_ptr;
	MINIDUMP_EXCEPTION_INFORMATION exception_info = {0};
	PR_STRING description = NULL;
	PR_STRING crash_directory;
	PR_STRING path;
	SYSTEMTIME st;
	HANDLE hfile;
	NTSTATUS status;

	crash_directory = r_app_getcrashdirectory (TRUE);

	GetLocalTime (&st);

	// without a writable crash directory there is nowhere to put the dump; still report the
	// exception to the user below instead of bailing out here
	path = crash_directory ? r_format_string (
		L"%s\\%s-%04d%02d%02d-%02d%02d%02d.dmp",
		crash_directory->buffer,
		r_app_getnameshort (),
		st.wYear, st.wMonth, st.wDay,
		st.wHour, st.wMinute, st.wSecond
	) : NULL;

	if (path)
	{
		status = r_safepath_openfile (path, FILE_CREATE, GENERIC_WRITE, 0, &hfile);

		if (NT_SUCCESS (status))
		{
			exception_info.ThreadId = context->thread_id;
			exception_info.ExceptionPointers = exception_ptr;
			exception_info.ClientPointers = TRUE;

			MiniDumpWriteDump (NtCurrentProcess (), HandleToULong (NtCurrentProcessId ()), hfile, MiniDumpNormal, &exception_info, NULL, NULL);

			r_fs_setattributes (hfile, NULL, FILE_ATTRIBUTE_READONLY);

			NtClose (hfile);
		}
		else
		{
			// the crash folder stays, also when empty: in a portable folder it is shared with
			// other programs, and a crashing process does no more file work than needed
			if (status != STATUS_ACCESS_DENIED)
				r_log (LOG_LEVEL_ERROR, NULL, L"r_safepath_openfile", status, path->buffer);
		}
	}

	// the status text for an access violation is a template whose values ntdll expects the
	// raiser to supply (see r_sys_formatmessage). Build the same sentence from the exception
	// record, otherwise the dialog shows the placeholders themselves.
	if (exception_ptr->ExceptionRecord->ExceptionCode == STATUS_ACCESS_VIOLATION &&
		exception_ptr->ExceptionRecord->NumberParameters >= 2)
	{
		LPCWSTR operation;

		switch (exception_ptr->ExceptionRecord->ExceptionInformation[0])
		{
			case 0:
			{
				operation = L"read";

				break;
			}

			case 1:
			{
				operation = L"written";

				break;
			}

			case 8:
			{
				operation = L"executed";

				break;
			}

			default:
			{
				operation = L"accessed";

				break;
			}
		}

		description = r_format_string (
			L"The instruction at 0x%p referenced memory at 0x%p. The memory could not be %s.",
			exception_ptr->ExceptionRecord->ExceptionAddress,
			(PVOID)exception_ptr->ExceptionRecord->ExceptionInformation[1],
			operation
		);
	}

	// the error log keeps the record next to the dump, before the dialog waits for an answer
	r_log (LOG_LEVEL_CRITICAL, NULL, TEXT (__FUNCTION__), exception_ptr->ExceptionRecord->ExceptionCode, r_obj_getstring (description));

	// in an unattended run the dialog would block the test run until its watchdog
	if (!s_is_unattended)
	{
		taskdialog_usesystem ();

		messagebox_reporterror (r_locale_getstring (IDS_EXCEPTION_TITLE), r_obj_getstring (description), exception_ptr->ExceptionRecord->ExceptionCode, ET_NATIVE);
	}

	if (description)
		r_obj_dereference (description);

	if (path)
		r_obj_dereference (path);

	RtlExitUserProcess (exception_ptr->ExceptionRecord->ExceptionCode);

	return 0;
}

ULONG NTAPI crashdump_exceptionfilter_callback (
	_In_ PEXCEPTION_POINTERS exception_ptr
)
{
	R_EXCEPTION_CONTEXT context;
	HANDLE hthread;

	if (NtCurrentPeb ()->BeingDebugged)
		return EXCEPTION_CONTINUE_SEARCH;

	context.exception_ptr = exception_ptr;
	context.thread_id = HandleToULong (NtCurrentThreadId ());

	// writing the dump and showing the report need far more stack than a thread that just
	// overflowed its own has left; on this thread MiniDumpWriteDump would overflow again.
	// A fresh thread does the work while this one waits.
	hthread = CreateThread (NULL, 0, &crashdump_exceptionfilter_worker, &context, 0, NULL);

	if (hthread)
	{
		WaitForSingleObject (hthread, INFINITE); // the worker ends the process

		CloseHandle (hthread);
	}
	else
	{
		crashdump_exceptionfilter_worker (&context);
	}

	return EXCEPTION_EXECUTE_HANDLER;
}

VOID crashdump_initialize ()
{
	ULONG error_mode = 0;
	NTSTATUS status;

	s_is_unattended = crashdump_isunattended ();

	status = NtQueryInformationProcess (NtCurrentProcess (), ProcessDefaultHardErrorMode, &error_mode, sizeof (ULONG), NULL);

	if (NT_SUCCESS (status))
	{
		error_mode &= ~(SEM_NOOPENFILEERRORBOX | SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);

		// an unattended run also keeps the crash box of Windows away for crashes this filter
		// never sees
		if (s_is_unattended)
			error_mode |= SEM_NOGPFAULTERRORBOX;

		NtSetInformationProcess (NtCurrentProcess (), ProcessDefaultHardErrorMode, &error_mode, sizeof (ULONG));
	}

	RtlSetUnhandledExceptionFilter (&crashdump_exceptionfilter_callback);

	// keep some stack in reserve on this (the ui) thread, so after a stack overflow the
	// exception filter still has room to start the thread that writes the dump
	{
		ULONG stack_guarantee = 0x10000;

		SetThreadStackGuarantee (&stack_guarantee);
	}
}
