// Copyright (c) 2027 Bolle - https://github.com/Bolle1987
// simplewall: Copyright (c) 2022-2026 Henry++

#include "lib/routine.h"

#include <appmodel.h>
#include <roapi.h>
#include <winstring.h>
#include <windows.applicationmodel.h>
#include <windows.management.deployment.h>
#include <windows.storage.h>

#include "uwp.h"
#include "core/packages.h"

#pragma comment(lib, "runtimeobject.lib")

// the SDK headers declare the interface ids of these WinRT interfaces, but no library defines them

typedef __x_ABI_CWindows_CManagement_CDeployment_CIPackageManager UWP_PACKAGE_MANAGER;
typedef __FIIterable_1_Windows__CManagement__CDeployment__CPackageUserInformation UWP_PACKAGE_USERS;
typedef __FIIterator_1_Windows__CManagement__CDeployment__CPackageUserInformation UWP_PACKAGE_USERS_ITERATOR;
typedef __x_ABI_CWindows_CManagement_CDeployment_CIPackageUserInformation UWP_PACKAGE_USER;
typedef __x_ABI_CWindows_CManagement_CDeployment_CPackageInstallState UWP_INSTALL_STATE;
typedef __x_ABI_CWindows_CApplicationModel_CIPackage UWP_PACKAGE;
typedef __x_ABI_CWindows_CApplicationModel_CIPackage2 UWP_PACKAGE2;
typedef __x_ABI_CWindows_CApplicationModel_CIPackage3 UWP_PACKAGE3;
typedef __x_ABI_CWindows_CApplicationModel_CIPackageId UWP_PACKAGE_ID;
typedef __x_ABI_CWindows_CApplicationModel_CIPackageStatus UWP_PACKAGE_STATUS;
typedef __x_ABI_CWindows_CStorage_CIStorageFolder UWP_STORAGE_FOLDER;
typedef __x_ABI_CWindows_CStorage_CIStorageItem UWP_STORAGE_ITEM;

static const IID IID_UwpPackageManager = {0x9a7d4b65, 0x5e8f, 0x4fc7, {0xa2, 0xe5, 0x7f, 0x69, 0x25, 0xcb, 0x8b, 0x53}};

static const IID IID_UwpPackage2 = {0xa6612fb6, 0x7688, 0x4ace, {0x95, 0xfb, 0x35, 0x95, 0x38, 0xe7, 0xaa, 0x01}};

static const IID IID_UwpPackage3 = {0x5f738b61, 0xf86a, 0x4917, {0x93, 0xd1, 0xf1, 0xee, 0x9d, 0x3b, 0x35, 0xd9}};

static const IID IID_UwpStorageItem = {0x4207a996, 0xca2f, 0x42f7, {0xbd, 0xe8, 0x8b, 0x10, 0x45, 0x7a, 0x7f, 0x30}};

static HRESULT uwp_createpackagemanager (
	_Outptr_ UWP_PACKAGE_MANAGER **out_manager
)
{
	HSTRING_HEADER class_header;
	HSTRING class_id;
	IInspectable *inspectable = NULL;
	CO_MTA_USAGE_COOKIE cookie;
	HRESULT status;

	*out_manager = NULL;

	status = WindowsCreateStringReference (
		RuntimeClass_Windows_Management_Deployment_PackageManager,
		(UINT32)(RTL_NUMBER_OF (RuntimeClass_Windows_Management_Deployment_PackageManager) - 1),
		&class_header,
		&class_id
	);

	if (FAILED (status))
		return status;

	status = RoActivateInstance (class_id, &inspectable);

	// The services monitor thread and the WFP net-event callback never initialize COM. Keep the
	// multithreaded apartment alive for the rest of the process, so such threads run in it
	// implicitly; the cookie is never released.
	if (status == CO_E_NOTINITIALIZED)
	{
		if (SUCCEEDED (CoIncrementMTAUsage (&cookie)))
			status = RoActivateInstance (class_id, &inspectable);
	}

	if (FAILED (status))
		return status;

	status = inspectable->lpVtbl->QueryInterface (inspectable, &IID_UwpPackageManager, (PVOID_PTR)out_manager);

	inspectable->lpVtbl->Release (inspectable);

	return status;
}

static BOOLEAN uwp_isempty (
	_In_opt_ HSTRING string
)
{
	return WindowsGetStringLen (string) == 0;
}

// S_OK: package found, S_FALSE: no such package, or it is disabled or not available.
// The out strings are only set on S_OK.
static HRESULT uwp_loadpackageinfo (
	_In_ PR_STRING package_name,
	_Inout_ PR_STRING_PTR out_name,
	_Inout_ PR_STRING_PTR out_path
)
{
	UWP_PACKAGE_MANAGER *manager = NULL;
	UWP_PACKAGE *package = NULL;
	UWP_PACKAGE2 *package2 = NULL;
	UWP_PACKAGE3 *package3 = NULL;
	UWP_PACKAGE_ID *package_id = NULL;
	UWP_PACKAGE_STATUS *package_status = NULL;
	UWP_STORAGE_FOLDER *folder = NULL;
	UWP_STORAGE_ITEM *item = NULL;
	HSTRING_HEADER name_header;
	HSTRING full_name;
	HSTRING display_name = NULL;
	HSTRING path = NULL;
	boolean is_disabled = FALSE;
	boolean is_notavailable = FALSE;
	LPCWSTR buffer;
	UINT32 length;
	HRESULT status;

	status = WindowsCreateStringReference (package_name->buffer, (UINT32)(package_name->sr.length / sizeof (WCHAR)), &name_header, &full_name);

	if (FAILED (status))
		goto CleanupExit;

	status = uwp_createpackagemanager (&manager);

	if (FAILED (status))
		goto CleanupExit;

	status = manager->lpVtbl->FindPackageByPackageFullName (manager, full_name, &package);

	if (FAILED (status))
		goto CleanupExit;

	if (!package)
	{
		status = S_FALSE;

		goto CleanupExit;
	}

	status = package->lpVtbl->QueryInterface (package, &IID_UwpPackage3, (PVOID_PTR)&package3);

	if (FAILED (status))
		goto CleanupExit;

	status = package3->lpVtbl->get_Status (package3, &package_status);

	if (FAILED (status))
		goto CleanupExit;

	status = package_status->lpVtbl->get_Disabled (package_status, &is_disabled);

	if (FAILED (status))
		goto CleanupExit;

	status = package_status->lpVtbl->get_NotAvailable (package_status, &is_notavailable);

	if (FAILED (status))
		goto CleanupExit;

	if (is_disabled || is_notavailable)
	{
		status = S_FALSE;

		goto CleanupExit;
	}

	status = package->lpVtbl->QueryInterface (package, &IID_UwpPackage2, (PVOID_PTR)&package2);

	if (FAILED (status))
		goto CleanupExit;

	status = package2->lpVtbl->get_DisplayName (package2, &display_name);

	if (FAILED (status))
		goto CleanupExit;

	// a package whose folder is gone fails here (file not found); it is still installed and keeps
	// its display name, only without a path
	status = package->lpVtbl->get_InstalledLocation (package, &folder);

	if (FAILED (status))
		folder = NULL;

	if (folder)
	{
		status = folder->lpVtbl->QueryInterface (folder, &IID_UwpStorageItem, (PVOID_PTR)&item);

		if (FAILED (status))
			goto CleanupExit;

		status = item->lpVtbl->get_Path (item, &path);

		if (FAILED (status))
			goto CleanupExit;
	}

	if (uwp_isempty (display_name))
	{
		status = package->lpVtbl->get_Id (package, &package_id);

		if (FAILED (status))
			goto CleanupExit;

		WindowsDeleteString (display_name);
		display_name = NULL;

		status = package_id->lpVtbl->get_Name (package_id, &display_name);

		if (FAILED (status))
			goto CleanupExit;
	}

	if (uwp_isempty (display_name))
	{
		*out_name = r_obj_createstring2 (&package_name->sr);
	}
	else
	{
		buffer = WindowsGetStringRawBuffer (display_name, &length);

		// this package has only its GUID as display name
		if (r_str_compare (buffer, L"1527C705-839A-4832-9118-54D4BD6A0C89", TRUE) == 0)
		{
			*out_name = r_obj_createstring (L"File Picker");
		}
		else
		{
			*out_name = r_obj_createstring_ex (buffer, length * sizeof (WCHAR));
		}
	}

	if (!uwp_isempty (path))
	{
		buffer = WindowsGetStringRawBuffer (path, &length);

		*out_path = r_obj_createstring_ex (buffer, length * sizeof (WCHAR));
	}

	status = S_OK;

CleanupExit:

	WindowsDeleteString (display_name);
	WindowsDeleteString (path);

	if (item)
		item->lpVtbl->Release (item);

	if (folder)
		folder->lpVtbl->Release (folder);

	if (package_id)
		package_id->lpVtbl->Release (package_id);

	if (package_status)
		package_status->lpVtbl->Release (package_status);

	if (package3)
		package3->lpVtbl->Release (package3);

	if (package2)
		package2->lpVtbl->Release (package2);

	if (package)
		package->lpVtbl->Release (package);

	if (manager)
		manager->lpVtbl->Release (manager);

	return status;
}

// The folder of an installed package without the package manager. ERROR_NOT_FOUND when Windows
// has no package of this full name at all (not just none for the manager).
static LONG uwp_getpackagepath (
	_In_ PR_STRING package_name,
	_Outptr_result_maybenull_ PR_STRING_PTR out_path
)
{
	PR_STRING path;
	UINT32 length = 0;
	LONG code;

	*out_path = NULL;

	code = GetPackagePathByFullName (package_name->buffer, &length, NULL);

	// a name it knows asks for a buffer first
	if (code != ERROR_INSUFFICIENT_BUFFER)
		return (code == ERROR_SUCCESS) ? ERROR_NOT_FOUND : code;

	path = r_obj_createstring_ex (NULL, length * sizeof (WCHAR));

	code = GetPackagePathByFullName (package_name->buffer, &length, path->buffer);

	if (code != ERROR_SUCCESS)
	{
		r_obj_dereference (path);

		return code;
	}

	r_str_trimtonullterminator (&path->sr);

	*out_path = path;

	return ERROR_SUCCESS;
}

static PR_STRING uwp_getidentityname (
	_In_ PR_STRING package_name
)
{
	ULONG_PTR length;

	length = r_str_findchar (&package_name->sr, L'_', FALSE);

	if (length == SIZE_MAX)
		return r_obj_reference (package_name);

	return r_obj_createstring_ex (package_name->buffer, length * sizeof (WCHAR));
}

_Success_ (return)
BOOLEAN uwp_getpackageinfo (
	_In_ PR_STRING package_name,
	_Out_ PR_STRING_PTR out_name,
	_Out_ PR_STRING_PTR out_path
)
{
	PR_STRING identity_name;
	HRESULT status;

	*out_name = NULL;
	*out_path = NULL;

	status = uwp_loadpackageinfo (package_name, out_name, out_path);

	if (status == S_OK)
		return TRUE;

	if (status == S_FALSE)
		return FALSE;

	// Stale or inaccessible registrations fail here (access denied, E_CHANGED_STATE while the
	// services monitor thread changes the package collection, or a package manager that cannot
	// be activated). A name Windows has no package path for is only a leftover in the registry
	// and is left out, as one the manager does not know. Otherwise the package path and the
	// manifest fill in what the manager would have given; without a path the entry keeps its
	// registry name.
	if (uwp_getpackagepath (package_name, out_path) == ERROR_NOT_FOUND)
		return FALSE;

	if (!*out_path)
	{
		*out_name = r_obj_createstring2 (&package_name->sr);

		return TRUE;
	}

	identity_name = uwp_getidentityname (package_name);

	*out_name = packages_getmanifestdisplayname (*out_path, package_name, identity_name);

	if (!*out_name)
		*out_name = r_obj_reference (identity_name);

	r_obj_dereference (identity_name);

	if (r_obj_isstringempty (*out_name))
	{
		r_obj_movereference ((PVOID_PTR)out_name, r_obj_createstring2 (&package_name->sr));
	}
	else if (r_str_compare ((*out_name)->buffer, L"1527C705-839A-4832-9118-54D4BD6A0C89", TRUE) == 0)
	{
		// this package has only its GUID as display name
		r_obj_movereference ((PVOID_PTR)out_name, r_obj_createstring (L"File Picker"));
	}

	return TRUE;
}

typedef struct _UWP_USER_QUESTION
{
	PR_STRING full_name;
	HRESULT status;
	BOOLEAN has_user;
} UWP_USER_QUESTION, *PUWP_USER_QUESTION;

static HRESULT uwp_askforuser (
	_In_ PR_STRING full_name,
	_Out_ PBOOLEAN out_has_user
)
{
	UWP_PACKAGE_MANAGER *manager = NULL;
	UWP_PACKAGE_USERS *users = NULL;
	UWP_PACKAGE_USERS_ITERATOR *iterator = NULL;
	UWP_PACKAGE_USER *user;
	UWP_INSTALL_STATE state;
	HSTRING_HEADER name_header;
	HSTRING name;
	boolean has_current = FALSE;
	HRESULT status;

	*out_has_user = FALSE;

	status = WindowsCreateStringReference (full_name->buffer, (UINT32)(full_name->sr.length / sizeof (WCHAR)), &name_header, &name);

	if (FAILED (status))
		return status;

	status = uwp_createpackagemanager (&manager);

	if (FAILED (status))
		return status;

	status = manager->lpVtbl->FindUsers (manager, name, &users);

	if (SUCCEEDED (status))
		status = users ? users->lpVtbl->First (users, &iterator) : E_POINTER;

	if (SUCCEEDED (status))
		status = iterator ? iterator->lpVtbl->get_HasCurrent (iterator, &has_current) : E_POINTER;

	while (SUCCEEDED (status) && has_current && !*out_has_user)
	{
		user = NULL;
		status = iterator->lpVtbl->get_Current (iterator, &user);

		if (SUCCEEDED (status))
			status = user ? user->lpVtbl->get_InstallState (user, &state) : E_POINTER;

		if (user)
			user->lpVtbl->Release (user);

		if (FAILED (status))
			break;

		if (state != PackageInstallState_NotInstalled && state != PackageInstallState_Staged)
			*out_has_user = TRUE;
		else
			status = iterator->lpVtbl->MoveNext (iterator, &has_current);
	}

	if (iterator)
		iterator->lpVtbl->Release (iterator);

	if (users)
		users->lpVtbl->Release (users);

	manager->lpVtbl->Release (manager);

	return status;
}

static VOID CALLBACK uwp_userworker (
	_Inout_ PTP_CALLBACK_INSTANCE instance,
	_Inout_opt_ PVOID context,
	_Inout_ PTP_WORK work
)
{
	PUWP_USER_QUESTION question = (PUWP_USER_QUESTION)context;

	UNREFERENCED_PARAMETER (instance);
	UNREFERENCED_PARAMETER (work);

	question->status = uwp_askforuser (question->full_name, &question->has_user);
}

HRESULT uwp_hasuser (
	_In_ PR_STRING full_name,
	_Out_ PBOOLEAN out_has_user
)
{
	UWP_USER_QUESTION question = {0};
	PTP_WORK work;

	*out_has_user = FALSE;

	question.full_name = full_name;
	question.status = E_FAIL;

	work = CreateThreadpoolWork (&uwp_userworker, &question, NULL);

	if (!work)
		return HRESULT_FROM_WIN32 (GetLastError ());

	SubmitThreadpoolWork (work);
	WaitForThreadpoolWorkCallbacks (work, FALSE);
	CloseThreadpoolWork (work);

	*out_has_user = question.has_user;

	return question.status;
}
