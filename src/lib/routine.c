// routine.c
// project sdk library
//
// Copyright (c) 2012-2025 Henry++

#include "routine.h"

VOID r_debug (
	_In_ _Printf_format_string_ LPCWSTR format,
	...
)
{
	WCHAR string[512];
	va_list arg_ptr;

	va_start (arg_ptr, format);
	r_str_printf_v (string, RTL_NUMBER_OF (string), format, arg_ptr);
	va_end (arg_ptr);

	OutputDebugStringW (string);
}

VOID r_util_templatewritecontrol (
	_Inout_ PBYTE_PTR ptr,
	_In_ ULONG ctrl_id,
	_In_ ULONG style,
	_In_ SHORT x,
	_In_ SHORT y,
	_In_ SHORT cx,
	_In_ SHORT cy,
	_In_ LPCWSTR class_name
)
{
	*ptr = (PBYTE)ALIGN_UP (*ptr, ULONG);

	// DLGITEMTEMPLATEEX, field by field

	r_util_templatewriteulong (ptr, 0); // helpID
	r_util_templatewriteulong (ptr, 0); // exStyle
	r_util_templatewriteulong (ptr, style);
	r_util_templatewriteshort (ptr, x);
	r_util_templatewriteshort (ptr, y);
	r_util_templatewriteshort (ptr, cx);
	r_util_templatewriteshort (ptr, cy);

	r_util_templatewriteulong (ptr, ctrl_id);

	r_util_templatewritestring (ptr, class_name);
	r_util_templatewritestring (ptr, L""); // title

	r_util_templatewriteshort (ptr, 0); // extraCount
}

VOID r_util_templatewritestring (
	_Inout_ PBYTE_PTR ptr,
	_In_ LPCWSTR string
)
{
	ULONG_PTR length;

	length = r_str_getlength (string) * sizeof (WCHAR);

	*(LPWSTR)PTR_ADD_OFFSET (*ptr, length) = UNICODE_NULL;

	r_util_templatewrite (ptr, string, length + sizeof (UNICODE_NULL));
}

VOID r_util_templatewrite (
	_Inout_ PBYTE_PTR ptr,
	_In_bytecount_ (length) LPCVOID data,
	_In_ ULONG_PTR length
)
{
	RtlCopyMemory (*ptr, data, length);

	*ptr = PTR_ADD_OFFSET (*ptr, length);
}

VOID NTAPI r_util_cleanarray_callback (
	_In_ PVOID object_body
)
{
	PR_ARRAY array_node;

	array_node = object_body;

	r_obj_cleararray (array_node);

	array_node->allocated_count = 0;

	SAFE_DELETE_MEMORY (array_node->items);
}

VOID NTAPI r_util_cleanlist_callback (
	_In_ PVOID object_body
)
{
	PR_LIST list_node;

	list_node = object_body;

	r_obj_clearlist (list_node);

	list_node->allocated_count = 0;

	SAFE_DELETE_MEMORY (list_node->items);
}

VOID NTAPI r_util_cleanhashtable_callback (
	_In_ PVOID object_body
)
{
	PR_HASHTABLE hashtable;

	hashtable = object_body;

	r_obj_clearhashtable (hashtable);

	hashtable->allocated_buckets = 0;
	hashtable->allocated_entries = 0;

	SAFE_DELETE_MEMORY (hashtable->buckets);
	SAFE_DELETE_MEMORY (hashtable->entries);
}

VOID NTAPI r_util_cleanhashtablepointer_callback (
	_In_ PVOID object_body
)
{
	PR_OBJECT_POINTER object_ptr;

	object_ptr = object_body;

	SAFE_DELETE_REFERENCE (object_ptr->object_body);
}
