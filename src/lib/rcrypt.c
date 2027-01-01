// rcrypt.c
// project sdk library
//
// Copyright (c) 2012-2025 Henry++

#include "routine.h"

VOID r_crypt_initialize (
	_Out_ PR_CRYPT_CONTEXT crypt_context,
	_In_ BOOLEAN is_hashing
)
{
	RtlZeroMemory (crypt_context, sizeof (R_CRYPT_CONTEXT));

	crypt_context->is_hashing = is_hashing;
}

VOID r_crypt_destroycryptcontext (
	_In_ PR_CRYPT_CONTEXT crypt_context
)
{
	if (crypt_context->is_hashing)
	{
		if (crypt_context->u.hash_handle)
		{
			BCryptDestroyHash (crypt_context->u.hash_handle);

			crypt_context->u.hash_handle = NULL;
		}
	}
	else
	{
		if (crypt_context->u.key_handle)
		{
			BCryptDestroyKey (crypt_context->u.key_handle);

			crypt_context->u.key_handle = NULL;
		}
	}

	if (crypt_context->alg_handle)
	{
		BCryptCloseAlgorithmProvider (crypt_context->alg_handle, 0);

		crypt_context->alg_handle = NULL;
	}

	SAFE_DELETE_REFERENCE (crypt_context->object_data);
	SAFE_DELETE_REFERENCE (crypt_context->block_data);
}

_Success_ (NT_SUCCESS (return))
NTSTATUS r_crypt_createhashcontext (
	_Out_ PR_CRYPT_CONTEXT hash_context,
	_In_ LPCWSTR algorithm_id
)
{
	ULONG data_length = 0;
	ULONG query_length;
	NTSTATUS status;

	r_crypt_initialize (hash_context, TRUE);

	status = BCryptOpenAlgorithmProvider (&hash_context->alg_handle, algorithm_id, NULL, 0);

	if (!NT_SUCCESS (status))
		goto CleanupExit;

	status = BCryptGetProperty (hash_context->alg_handle, BCRYPT_OBJECT_LENGTH, (PBYTE)&data_length, sizeof (ULONG), &query_length, 0);

	if (!NT_SUCCESS (status))
		goto CleanupExit;

	hash_context->object_data = r_obj_createbyte_ex (NULL, data_length);

	status = BCryptGetProperty (hash_context->alg_handle, BCRYPT_HASH_LENGTH, (PBYTE)&data_length, sizeof (ULONG), &query_length, 0);

	if (!NT_SUCCESS (status))
		goto CleanupExit;

	hash_context->block_data = r_obj_createbyte_ex (NULL, data_length);

	status = BCryptCreateHash (
		hash_context->alg_handle,
		&hash_context->u.hash_handle,
		hash_context->object_data->buffer,
		(ULONG)hash_context->object_data->length,
		NULL,
		0,
		0
	);

CleanupExit:

	if (!NT_SUCCESS (status))
		r_crypt_destroycryptcontext (hash_context);

	return status;
}

_Success_ (NT_SUCCESS (return))
NTSTATUS r_crypt_finalhashcontext (
	_In_ PR_CRYPT_CONTEXT hash_context,
	_Out_opt_ PR_STRING_PTR out_string,
	_Out_opt_ PR_BYTE_PTR out_buffer
)
{
	PR_STRING string;
	NTSTATUS status;

	status = BCryptFinishHash (hash_context->u.hash_handle, hash_context->block_data->buffer, (ULONG)hash_context->block_data->length, 0);

	if (NT_SUCCESS (status))
	{
		if (out_string)
		{
			string = r_str_fromhex (hash_context->block_data->buffer, hash_context->block_data->length, TRUE);

			*out_string = string;
		}

		if (out_buffer)
			*out_buffer = r_obj_reference (hash_context->block_data);
	}
	else
	{
		if (out_string)
			*out_string = NULL;

		if (out_buffer)
			*out_buffer = NULL;
	}

	return status;
}

_Success_ (NT_SUCCESS (return))
NTSTATUS r_crypt_getfilehash (
	_In_ LPCWSTR algorithm_id,
	_In_opt_ PR_STRINGREF path,
	_In_opt_ HANDLE hfile,
	_Out_ PR_STRING_PTR out_buffer
)
{
	R_CRYPT_CONTEXT hash_context;
	HANDLE hfile_new = NULL;
	PVOID buffer;
	PR_STRING string;
	ULONG_PTR readed;
	ULONG buffer_length;
	NTSTATUS status;

	if (!path && !hfile)
		return STATUS_INVALID_PARAMETER;

	if (path && !hfile)
	{
		status = r_fs_openfile (path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, 0, FALSE, &hfile_new);

		if (!NT_SUCCESS (status))
		{
			*out_buffer = NULL;

			return status;
		}

		hfile = hfile_new;
	}

	status = r_crypt_createhashcontext (&hash_context, algorithm_id);

	if (!NT_SUCCESS (status))
	{
		*out_buffer = NULL;

		if (hfile_new)
			NtClose (hfile_new);

		return status;
	}

	buffer_length = PR_SIZE_BUFFER;
	buffer = r_mem_allocate (buffer_length);

	while (TRUE)
	{
		status = r_fs_readfile (hfile, buffer, buffer_length, &readed);

		if (status == STATUS_END_OF_FILE)
		{
			status = STATUS_SUCCESS;

			break;
		}

		if (!NT_SUCCESS (status) || readed == 0)
			break;

		status = r_crypt_hashbuffer (&hash_context, buffer, (ULONG)readed);

		if (!NT_SUCCESS (status))
			break;
	}

	// a read or hash error must not be replaced by a successful hash over
	// partially read data.
	if (NT_SUCCESS (status))
	{
		status = r_crypt_finalhashcontext (&hash_context, &string, NULL);

		*out_buffer = NT_SUCCESS (status) ? string : NULL;
	}
	else
	{
		*out_buffer = NULL;
	}

	r_crypt_destroycryptcontext (&hash_context);

	if (hfile_new)
		NtClose (hfile_new);

	r_mem_free (buffer);

	return status;
}
