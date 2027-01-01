// Copyright (c) 2027 Bolle - https://github.com/Bolle1987

#include "wfp/wfp.h"
#include "wfp/acl.h"

BOOLEAN wfp_deletefilterbatch (
	_In_ HANDLE engine_handle,
	_Inout_ PR_ARRAY *pending,
	_Inout_ PR_ARRAY guids,
	_In_ LPCWSTR file_name,
	_In_ ULONG line
)
{
	PR_ARRAY batches[] = {*pending, guids};
	LPCGUID guid;
	BOOLEAN committed;

	for (ULONG batch = 0; batch < RTL_NUMBER_OF (batches); batch++)
	{
		for (ULONG_PTR i = 0; batches[batch] && i < r_obj_getarraysize (batches[batch]); i++)
			acl_setfiltersecurity (engine_handle, r_obj_getarrayitem (batches[batch], i), FALSE, DBG_ARG_VAR);
	}

	committed = wfp_transact_start (engine_handle, DBG_ARG_VAR);
	if (committed)
	{
		for (ULONG batch = 0; batch < RTL_NUMBER_OF (batches); batch++)
		{
			for (ULONG_PTR i = 0; batches[batch] && i < r_obj_getarraysize (batches[batch]); i++)
				wfp_deletefilter (engine_handle, r_obj_getarrayitem (batches[batch], i), DBG_ARG_VAR);
		}

		committed = wfp_transact_commit (engine_handle, DBG_ARG_VAR);
	}

	if (committed)
	{
		r_obj_clearreference ((PVOID_PTR)pending);
		r_obj_cleararray (guids);
	}
	else
	{
		if (!*pending)
			*pending = r_obj_createarray (sizeof (GUID), r_obj_getarraysize (guids), NULL);

		for (ULONG_PTR i = 0; i < r_obj_getarraysize (guids); i++)
		{
			guid = r_obj_getarrayitem (guids, i);
			ULONG_PTR j = 0;
			while (j < r_obj_getarraysize (*pending) && !IsEqualGUID (guid, (LPCGUID)r_obj_getarrayitem (*pending, j)))
				j++;

			if (j == r_obj_getarraysize (*pending))
				r_obj_addarrayitem (*pending, guid, NULL);
		}

		for (ULONG_PTR i = 0; i < r_obj_getarraysize (*pending); i++)
			acl_setfiltersecurity (engine_handle, r_obj_getarrayitem (*pending, i), TRUE, DBG_ARG_VAR);
	}

	return committed;
}
