// robj.c
// project sdk library
//
// Copyright (c) 2012-2025 Henry++

#include "routine.h"

_Post_writable_byte_size_ (bytes_count)
PVOID NTAPI r_obj_allocate (
	_In_ ULONG_PTR bytes_count,
	_In_opt_ PR_OBJECT_CLEANUP_CALLBACK cleanup_callback
)
{
	PR_OBJECT_HEADER object_header;

	object_header = r_mem_allocate (UFIELD_OFFSET (R_OBJECT_HEADER, body) + bytes_count);

	_InterlockedIncrement (&object_header->ref_count);

	object_header->cleanup_callback = cleanup_callback;

	return PR_OBJECT_HEADER_TO_OBJECT (object_header);
}

VOID NTAPI r_obj_dereference_ex (
	_In_ PVOID object_body,
	_In_ LONG ref_count
)
{
	PR_OBJECT_HEADER object_header;
	LONG old_count;
	LONG new_count;

	assert (!(ref_count < 0));

	object_header = PR_OBJECT_TO_OBJECT_HEADER (object_body);

	old_count = _InterlockedExchangeAdd (&object_header->ref_count, -ref_count);

	new_count = old_count - ref_count;

	if (new_count == 0)
	{
		if (object_header->cleanup_callback)
			object_header->cleanup_callback (object_body);

		r_mem_free (object_header);
	}
	else if (new_count < 0)
	{
		RtlRaiseStatus (STATUS_IN_PAGE_ERROR);
	}
}

VOID NTAPI r_obj_movereference (
	_Inout_ PVOID_PTR object_body,
	_In_opt_ PVOID new_object
)
{
	PVOID old_object;

	old_object = *object_body;
	*object_body = new_object;

	if (old_object)
		r_obj_dereference (old_object);
}

PVOID NTAPI r_obj_reference (
	_In_ PVOID object_body
)
{
	PR_OBJECT_HEADER object_header;

	object_header = PR_OBJECT_TO_OBJECT_HEADER (object_body);

	_InterlockedIncrement (&object_header->ref_count);

	return object_body;
}

_Ret_maybenull_
PVOID NTAPI r_obj_referencesafe (
	_In_opt_ PVOID object_body
)
{
	if (!object_body)
		return NULL;

	return r_obj_reference (object_body);
}


VOID NTAPI r_obj_swapreference (
	_Inout_ PVOID_PTR object_body,
	_In_opt_ PVOID new_object
)
{
	PVOID old_object;

	old_object = *object_body;

	// reference the new object first; otherwise swapping an object against
	// itself (or against one the old object owns) frees it too early.
	if (new_object)
		r_obj_reference (new_object);

	*object_body = new_object;

	if (old_object)
		r_obj_dereference (old_object);
}

PR_BYTE r_obj_createbyte4 (
	_In_ PR_STORAGE string
)
{
	return r_obj_createbyte_ex (string->buffer, string->length);
}

PR_BYTE r_obj_createbyte_ex (
	_In_opt_ LPCSTR buffer,
	_In_ ULONG_PTR length
)
{
	PR_BYTE bytes;

	if (!length)
		length = sizeof (ANSI_NULL);

	bytes = r_obj_allocate (UFIELD_OFFSET (R_BYTE, data) + length + sizeof (ANSI_NULL), NULL);

	bytes->length = length;
	bytes->buffer = bytes->data;

	if (buffer)
	{
		RtlCopyMemory (bytes->buffer, buffer, length);

		r_obj_writebytenullterminator (bytes);
	}
	else
	{
		bytes->buffer[0] = ANSI_NULL;
	}

	return bytes;
}

VOID r_obj_setbytelength_ex (
	_Inout_ PR_BYTE string,
	_In_ ULONG_PTR new_length,
	_In_ ULONG_PTR allocated_length
)
{
	if (allocated_length < new_length)
		new_length = allocated_length;

	string->length = new_length;

	r_obj_writebytenullterminator (string);
}

VOID r_obj_skipbytelength (
	_Inout_ PR_BYTEREF string,
	_In_ ULONG_PTR length
)
{
	string->buffer = (LPSTR)PTR_ADD_OFFSET (string->buffer, length);
	string->length -= length;
}

PR_STRING r_obj_createstring_ex (
	_In_opt_ LPCWSTR string,
	_In_ ULONG_PTR length
)
{
	PR_STRING buffer;

	assert (!(length & 0x01));

	// room for the null terminator is always allocated, but it must never
	// become part of the string length itself.
	buffer = r_obj_allocate (UFIELD_OFFSET (R_STRING, data) + length + sizeof (UNICODE_NULL), NULL);

	buffer->length = length;
	buffer->buffer = buffer->data;

	if (string && length)
	{
		RtlCopyMemory (buffer->buffer, string, length);

		r_str_writenullterminator (&buffer->sr);
	}
	else
	{
		buffer->buffer[0] = UNICODE_NULL;
	}

	return buffer;
}

PR_STRING r_obj_concatstrings (
	_In_ ULONG_PTR count,
	...
)
{
	va_list arg_ptr;
	PR_STRING string;

	va_start (arg_ptr, count);
	string = r_obj_concatstrings_v (count, arg_ptr);
	va_end (arg_ptr);

	return string;
}

PR_STRING r_obj_concatstrings_v (
	_In_ ULONG_PTR count,
	_In_ va_list arg_ptr
)
{
	va_list argptr;
	PR_STRING string;
	LPCWSTR arg;
	LPWSTR ptr;
	ULONG_PTR cached_length[PR_SIZE_CONCAT_LENGTH_CACHE] = {0};
	ULONG_PTR total_length = 0;
	ULONG_PTR string_length;

	argptr = arg_ptr;

	for (ULONG_PTR i = 0; i < count; i++)
	{
		arg = va_arg (argptr, LPCWSTR);

		if (!arg)
			continue;

		string_length = r_str_getlength (arg) * sizeof (WCHAR);
		total_length += string_length;

		if (i < PR_SIZE_CONCAT_LENGTH_CACHE)
			cached_length[i] = string_length;
	}

	string = r_obj_createstring_ex (NULL, total_length);

	argptr = arg_ptr;
	total_length = 0;

	for (ULONG_PTR i = 0; i < count; i++)
	{
		arg = va_arg (argptr, LPCWSTR);

		if (!arg)
			continue;

		if (i < PR_SIZE_CONCAT_LENGTH_CACHE)
		{
			string_length = cached_length[i];
		}
		else
		{
			string_length = r_str_getlength (arg) * sizeof (WCHAR);
		}

		ptr = PTR_ADD_OFFSET (string->buffer, total_length);

		RtlCopyMemory (ptr, arg, string_length);

		total_length += string_length;
	}

	return string;
}

PR_STRING r_obj_concatstringrefs (
	_In_ ULONG_PTR count,
	...
)
{
	va_list arg_ptr;
	PR_STRING string;

	va_start (arg_ptr, count);
	string = r_obj_concatstringrefs_v (count, arg_ptr);
	va_end (arg_ptr);

	return string;
}

PR_STRING r_obj_concatstringrefs_v (
	_In_ ULONG_PTR count,
	_In_ va_list arg_ptr
)
{
	va_list argptr;
	PR_STRINGREF arg;
	PR_STRING string;
	LPWSTR ptr;
	ULONG_PTR total_length = 0;

	argptr = arg_ptr;

	for (ULONG_PTR i = 0; i < count; i++)
	{
		arg = va_arg (argptr, PR_STRINGREF);

		if (!arg || !arg->length)
			continue;

		total_length += arg->length;
	}

	string = r_obj_createstring_ex (NULL, total_length);

	argptr = arg_ptr;
	total_length = 0;

	for (ULONG_PTR i = 0; i < count; i++)
	{
		arg = va_arg (argptr, PR_STRINGREF);

		if (!arg || !arg->length)
			continue;

		ptr = PTR_ADD_OFFSET (string->buffer, total_length);

		RtlCopyMemory (ptr, arg->buffer, arg->length);

		total_length += arg->length;
	}

	return string;
}

PR_STRING r_obj_referenceemptystring ()
{
	static R_INITONCE init_once = PR_INITONCE_INIT;
	static PR_STRING string = NULL;

	if (r_initonce_begin (&init_once))
	{
		string = r_obj_createstring_ex (NULL, 0);

		r_initonce_end (&init_once);
	}

	return r_obj_reference (string);
}

VOID r_obj_initializebyteref_ex (
	_Out_ PR_BYTEREF string,
	_In_opt_ LPSTR buffer,
	_In_opt_ ULONG_PTR length
)
{
	string->buffer = buffer;
	string->length = length;
}

VOID r_obj_initializestringref_ex (
	_Out_ PR_STRINGREF string,
	_In_opt_ LPWSTR buffer,
	_In_opt_ ULONG_PTR length
)
{
	assert (!(length & 0x01));

	string->buffer = buffer;
	string->length = length;
}

BOOLEAN r_obj_initializeunicodestring (
	_Out_ PUNICODE_STRING string,
	_In_opt_z_ LPWSTR buffer
)
{
	ULONG length = 0;

	if (buffer)
		length = (ULONG)r_str_getlength (buffer) * sizeof (WCHAR);

	return r_obj_initializeunicodestring_ex (string, buffer, length, length + sizeof (UNICODE_NULL));
}

BOOLEAN r_obj_initializeunicodestring_ex (
	_Out_ PUNICODE_STRING string,
	_In_opt_z_ LPWSTR buffer,
	_In_opt_ ULONG length,
	_In_opt_ ULONG max_length
)
{
	string->Buffer = buffer;
	string->Length = (USHORT)min (length, UNICODE_STRING_MAX_BYTES);
	string->MaximumLength = (USHORT)min (max_length, UNICODE_STRING_MAX_BYTES);

	return string->Length <= UNICODE_STRING_MAX_BYTES;
}

VOID r_obj_initializestringbuilder (
	_Out_ PR_STRINGBUILDER sb,
	_In_ ULONG_PTR initial_capacity
)
{
	// Make sure the initial capacity is even, as required for all string objects.
	if (initial_capacity & 0x01)
		initial_capacity += 1;

	sb->allocated_length = initial_capacity;

	sb->string = r_obj_createstring_ex (NULL, initial_capacity);

	// length always covers the used part, so the string can be used as it is
	sb->string->length = 0;

	sb->string->buffer[0] = UNICODE_NULL;
}

VOID r_obj_appendstringbuilder_ex (
	_Inout_ PR_STRINGBUILDER sb,
	_In_ LPCWSTR string,
	_In_ ULONG_PTR length
)
{
	if (sb->allocated_length < sb->string->length + length)
		r_obj_resizestringbuilder (sb, sb->string->length + length);

	RtlCopyMemory (PTR_ADD_OFFSET (sb->string->buffer, sb->string->length), string, length);

	sb->string->length += length;

	r_str_writenullterminator (&sb->string->sr);
}

VOID r_obj_appendstringbuilderformat (
	_Inout_ PR_STRINGBUILDER sb,
	_In_ _Printf_format_string_ LPCWSTR format,
	...
)
{
	va_list arg_ptr;

	va_start (arg_ptr, format);
	r_obj_appendstringbuilderformat_v (sb, format, arg_ptr);
	va_end (arg_ptr);
}

VOID r_obj_appendstringbuilderformat_v (
	_Inout_ PR_STRINGBUILDER sb,
	_In_ _Printf_format_string_ LPCWSTR format,
	_In_ va_list arg_ptr
)
{
	ULONG_PTR length_in_bytes;
	LONG length;

	length = _vscwprintf_l (format, NULL, arg_ptr);

	if (length == 0 || length == -1)
		return;

	length_in_bytes = length * sizeof (WCHAR);

	if (sb->allocated_length < sb->string->length + length_in_bytes)
		r_obj_resizestringbuilder (sb, sb->string->length + length_in_bytes);

#pragma warning(push)
#pragma warning(disable: _UCRT_DISABLED_WARNINGS)
	_vsnwprintf_l (PTR_ADD_OFFSET (sb->string->buffer, sb->string->length), length, format, NULL, arg_ptr);
#pragma warning(pop)

	sb->string->length += length_in_bytes;

	r_str_writenullterminator (&sb->string->sr);
}

VOID r_obj_insertstringbuilder_ex (
	_Inout_ PR_STRINGBUILDER sb,
	_In_ ULONG_PTR index,
	_In_ LPCWSTR string,
	_In_ ULONG_PTR length
)
{
	if (sb->allocated_length < sb->string->length + length)
		r_obj_resizestringbuilder (sb, sb->string->length + length);

	if ((index * sizeof (WCHAR)) < sb->string->length)
		RtlMoveMemory (&sb->string->buffer[index + (length / sizeof (WCHAR))], &sb->string->buffer[index], sb->string->length - (index * sizeof (WCHAR)));

	RtlCopyMemory (&sb->string->buffer[index], string, length);

	sb->string->length += length;

	r_str_writenullterminator (&sb->string->sr);
}

VOID r_obj_insertstringbuilderformat (
	_Inout_ PR_STRINGBUILDER sb,
	_In_ ULONG_PTR index,
	_In_ _Printf_format_string_ LPCWSTR format,
	...
)
{
	va_list arg_ptr;

	va_start (arg_ptr, format);
	r_obj_insertstringbuilderformat_v (sb, index, format, arg_ptr);
	va_end (arg_ptr);
}

VOID r_obj_insertstringbuilderformat_v (
	_Inout_ PR_STRINGBUILDER sb,
	_In_ ULONG_PTR index,
	_In_ _Printf_format_string_ LPCWSTR format,
	_In_ va_list arg_ptr
)
{
	ULONG_PTR length_in_bytes;
	LONG length;

	length = _vscwprintf_l (format, NULL, arg_ptr);

	if (length == 0 || length == -1)
		return;

	length_in_bytes = length * sizeof (WCHAR);

	if (sb->allocated_length < sb->string->length + length_in_bytes)
		r_obj_resizestringbuilder (sb, sb->string->length + length_in_bytes);

	if ((index * sizeof (WCHAR)) < sb->string->length)
		RtlMoveMemory (&sb->string->buffer[index + length], &sb->string->buffer[index], sb->string->length - (index * sizeof (WCHAR)));

#pragma warning(push)
#pragma warning(disable: _UCRT_DISABLED_WARNINGS)
	_vsnwprintf_l (&sb->string->buffer[index], length, format, NULL, arg_ptr);
#pragma warning(pop)

	sb->string->length += length_in_bytes;

	r_str_writenullterminator (&sb->string->sr);
}

VOID r_obj_resizestringbuilder (
	_Inout_ PR_STRINGBUILDER sb,
	_In_ ULONG_PTR new_capacity
)
{
	PR_STRING new_string;
	ULONG_PTR new_size;

	new_size = sb->allocated_length * 2;

	if (new_capacity & 0x01)
		new_capacity += 1;

	if (new_size < new_capacity)
		new_size = new_capacity;

	new_string = r_obj_createstring_ex (NULL, new_size);

	RtlCopyMemory (new_string->buffer, sb->string->buffer, sb->string->length + sizeof (UNICODE_NULL));

	new_string->length = sb->string->length;

	r_obj_movereference (&sb->string, new_string);
}

PR_ARRAY r_obj_createarray (
	_In_ ULONG_PTR item_size,
	_In_ ULONG_PTR initial_capacity,
	_In_opt_ PR_OBJECT_CLEANUP_CALLBACK cleanup_callback
)
{
	PR_ARRAY array_node;

	if (initial_capacity == 0)
		initial_capacity = 1;

	array_node = r_obj_allocate (sizeof (R_ARRAY), &r_util_cleanarray_callback);

	array_node->allocated_count = initial_capacity;
	array_node->cleanup_callback = cleanup_callback;
	array_node->count = 0;

	array_node->item_size = item_size;
	array_node->items = r_mem_allocate (initial_capacity * item_size);

	return array_node;
}

PVOID r_obj_addarrayitem (
	_Inout_ PR_ARRAY array_node,
	_In_opt_ LPCVOID array_item,
	_Out_opt_ PULONG_PTR new_index_ptr
)
{
	PVOID ptr;
	ULONG_PTR new_index;

	if (array_node->count == array_node->allocated_count)
		r_obj_resizearray (array_node, array_node->allocated_count * 2);

	new_index = array_node->count;

	ptr = r_obj_getarrayitem (array_node, new_index);

	if (array_item)
	{
		RtlCopyMemory (ptr, array_item, array_node->item_size);
	}
	else
	{
		RtlSecureZeroMemory (ptr, array_node->item_size);
	}

	array_node->count += 1;

	if (new_index_ptr)
		*new_index_ptr = new_index;

	return ptr;
}

VOID r_obj_addarrayitems (
	_Inout_ PR_ARRAY array_node,
	_In_ LPCVOID array_items,
	_In_ ULONG_PTR count
)
{
	if (array_node->allocated_count < array_node->count + count)
	{
		array_node->allocated_count *= 2;

		if (array_node->allocated_count < array_node->count + count)
			array_node->allocated_count = array_node->count + count;

		r_obj_resizearray (array_node, array_node->allocated_count);
	}

	RtlCopyMemory (
		r_obj_getarrayitem (array_node, array_node->count),
		array_items,
		count * array_node->item_size
	);

	array_node->count += count;
}

VOID r_obj_cleararray (
	_Inout_ PR_ARRAY array_node
)
{
	PVOID array_item;
	ULONG_PTR count;

	if (!array_node->count)
		return;

	count = array_node->count;
	array_node->count = 0;

	if (array_node->cleanup_callback)
	{
		for (ULONG_PTR i = 0; i < count; i++)
		{
			array_item = PTR_ADD_OFFSET (array_node->items, i * array_node->item_size);

			array_node->cleanup_callback (array_item);
		}
	}

	RtlSecureZeroMemory (array_node->items, count * array_node->item_size);
}

PVOID r_obj_getarrayitem (
	_In_ PR_ARRAY array_node,
	_In_ ULONG_PTR index
)
{
	return PTR_ADD_OFFSET (array_node->items, index * array_node->item_size);
}

ULONG_PTR r_obj_getarraysize (
	_In_ PR_ARRAY array_node
)
{
	return array_node->count;
}

VOID r_obj_removearrayitems (
	_Inout_ PR_ARRAY array_node,
	_In_ ULONG_PTR start_pos,
	_In_ ULONG_PTR count
)
{
	PVOID dst;
	PVOID src;
	PVOID ptr;

	dst = r_obj_getarrayitem (array_node, start_pos);
	src = r_obj_getarrayitem (array_node, start_pos + count);

	if (array_node->cleanup_callback)
	{
		for (ULONG_PTR i = start_pos; i < (start_pos + count); i++)
		{
			ptr = PTR_ADD_OFFSET (array_node->items, i * array_node->item_size);

			array_node->cleanup_callback (ptr);
		}
	}

	RtlMoveMemory (dst, src, (array_node->count - start_pos - count) * array_node->item_size);

	array_node->count -= count;
}

VOID r_obj_resizearray (
	_Inout_ PR_ARRAY array_node,
	_In_ ULONG_PTR new_capacity
)
{
	if (array_node->count > new_capacity)
		RtlRaiseStatus (STATUS_INVALID_PARAMETER_2);

	array_node->allocated_count = new_capacity;

	array_node->items = r_mem_reallocate (array_node->items, array_node->allocated_count * array_node->item_size);
}

PR_LIST r_obj_createlist (
	_In_ ULONG_PTR initial_capacity,
	_In_opt_ PR_OBJECT_CLEANUP_CALLBACK cleanup_callback
)
{
	PR_LIST list_node;

	if (initial_capacity == 0)
		initial_capacity = 1;

	list_node = r_obj_allocate (sizeof (R_LIST), &r_util_cleanlist_callback);

	list_node->allocated_count = initial_capacity;
	list_node->cleanup_callback = cleanup_callback;
	list_node->count = 0;

	list_node->items = r_mem_allocate (list_node->allocated_count * sizeof (PVOID));

	return list_node;
}

VOID r_obj_addlistitem (
	_Inout_ PR_LIST list_node,
	_In_opt_ PVOID list_item,
	_Out_opt_ PULONG_PTR new_index_ptr
)
{
	ULONG_PTR new_index;

	if (list_node->count == list_node->allocated_count)
		r_obj_resizelist (list_node, list_node->allocated_count * 2);

	new_index = list_node->count;

	list_node->items[new_index] = list_item;

	if (new_index_ptr)
		*new_index_ptr = new_index;

	list_node->count += 1;
}

VOID r_obj_clearlist (
	_Inout_ PR_LIST list_node
)
{
	PVOID list_item;
	ULONG_PTR count;

	if (!list_node->count)
		return;

	count = list_node->count;
	list_node->count = 0;

	if (list_node->cleanup_callback)
	{
		for (ULONG_PTR i = 0; i < count; i++)
		{
			list_item = list_node->items[i];

			if (list_item)
				list_node->cleanup_callback (list_item);
		}
	}

	RtlSecureZeroMemory (list_node->items, count * sizeof (PVOID));
}

_Ret_maybenull_
PVOID r_obj_getlistitem (
	_In_ PR_LIST list_node,
	_In_ ULONG_PTR index
)
{
	return list_node->items[index];
}

ULONG_PTR r_obj_getlistsize (
	_In_ PR_LIST list_node
)
{
	return list_node->count;
}

VOID r_obj_removelistitem (
	_Inout_ PR_LIST list_node,
	_In_ ULONG_PTR index
)
{
	r_obj_removelistitems (list_node, index, 1);
}

VOID r_obj_removelistitems (
	_Inout_ PR_LIST list_node,
	_In_ ULONG_PTR start_pos,
	_In_ ULONG_PTR count
)
{
	PVOID list_item;

	for (ULONG_PTR i = start_pos; i < (start_pos + count); i++)
	{
		list_item = list_node->items[i];

		list_node->items[i] = NULL;

		if (list_node->cleanup_callback)
		{
			if (list_item)
				list_node->cleanup_callback (list_item);
		}
	}

	RtlMoveMemory (&list_node->items[start_pos], &list_node->items[start_pos + count], (list_node->count - start_pos - count) * sizeof (PVOID));

	list_node->count -= count;
}

VOID r_obj_resizelist (
	_Inout_ PR_LIST list_node,
	_In_ ULONG_PTR new_capacity
)
{
	if (list_node->count > new_capacity)
		RtlRaiseStatus (STATUS_INVALID_PARAMETER_2);

	list_node->allocated_count = new_capacity;

	list_node->items = r_mem_reallocate (list_node->items, list_node->allocated_count * sizeof (PVOID));
}

VOID r_obj_setlistitem (
	_Inout_ PR_LIST list_node,
	_In_ ULONG_PTR index,
	_In_opt_ PVOID list_item
)
{
	PVOID prev_list_item;

	prev_list_item = list_node->items[index];
	list_node->items[index] = list_item;

	if (!list_node->cleanup_callback)
		return;

	if (prev_list_item)
		list_node->cleanup_callback (prev_list_item);
}

PR_HASHTABLE r_obj_createhashtable (
	_In_ ULONG_PTR entry_size,
	_In_ ULONG_PTR initial_capacity,
	_In_opt_ PR_OBJECT_CLEANUP_CALLBACK cleanup_callback
)
{
	PR_HASHTABLE hashtable;

	hashtable = r_obj_allocate (sizeof (R_HASHTABLE), &r_util_cleanhashtable_callback);

	if (initial_capacity == 0)
		initial_capacity = 1;

	hashtable->entry_size = entry_size;
	hashtable->cleanup_callback = cleanup_callback;

	hashtable->allocated_buckets = r_math_rounduptopoweroftwo (initial_capacity);
	hashtable->buckets = r_mem_allocate (hashtable->allocated_buckets * sizeof (ULONG_PTR));

	RtlFillMemory (hashtable->buckets, hashtable->allocated_buckets * sizeof (ULONG_PTR), PR_HASHTABLE_INIT_VALUE);

	hashtable->allocated_entries = hashtable->allocated_buckets;
	hashtable->entries = r_mem_allocate (hashtable->allocated_entries * PR_HASHTABLE_ENTRY_SIZE (entry_size));

	hashtable->count = 0;
	hashtable->free_entry = SIZE_MAX;
	hashtable->next_entry = 0;

	return hashtable;
}

FORCEINLINE PVOID r_obj_addhashtableitem_ex (
	_Inout_ PR_HASHTABLE hashtable,
	_In_ ULONG_PTR hash_code,
	_In_opt_ LPCVOID entry,
	_In_ BOOLEAN is_checkduplicates,
	_Out_opt_ PBOOLEAN is_added_ptr
)
{
	PR_HASHTABLE_ENTRY hashtable_entry = NULL;
	ULONG_PTR free_entry;
	ULONG_PTR index;
	ULONG valid_hash;

	valid_hash = r_obj_validatehash (hash_code);
	index = r_obj_indexfromhash (hashtable, valid_hash);

	if (is_checkduplicates)
	{
		for (ULONG_PTR i = hashtable->buckets[index]; i != SIZE_MAX; i = hashtable_entry->next)
		{
			hashtable_entry = PR_HASHTABLE_GET_ENTRY (hashtable, i);

			if (r_obj_validatehash (hashtable_entry->hash_code) == valid_hash)
			{
				if (is_added_ptr)
					*is_added_ptr = FALSE;

				return &hashtable_entry->body;
			}
		}
	}

	if (hashtable->free_entry != SIZE_MAX)
	{
		free_entry = hashtable->free_entry;
		hashtable_entry = PR_HASHTABLE_GET_ENTRY (hashtable, free_entry);

		hashtable->free_entry = hashtable_entry->next;
	}
	else
	{
		if (hashtable->next_entry == hashtable->allocated_entries)
		{
			r_obj_resizehashtable (hashtable, hashtable->allocated_buckets * 2);

			index = r_obj_indexfromhash (hashtable, valid_hash);
		}

		free_entry = hashtable->next_entry++;
		hashtable_entry = PR_HASHTABLE_GET_ENTRY (hashtable, free_entry);
	}

	if (hashtable_entry->hash_code && hashtable_entry->hash_code != SIZE_MAX)
	{
		if (hashtable->cleanup_callback)
			hashtable->cleanup_callback (&hashtable_entry->body);
	}

	hashtable_entry->hash_code = hash_code;
	hashtable_entry->next = hashtable->buckets[index];

	hashtable->buckets[index] = free_entry;

	if (entry)
	{
		RtlCopyMemory (&hashtable_entry->body, entry, hashtable->entry_size);
	}
	else
	{
		RtlSecureZeroMemory (&hashtable_entry->body, hashtable->entry_size);
	}

	hashtable->count += 1;

	if (is_added_ptr)
		*is_added_ptr = TRUE;

	return &hashtable_entry->body;
}

_Ret_maybenull_
PVOID r_obj_addhashtableitem (
	_Inout_ PR_HASHTABLE hashtable,
	_In_ ULONG_PTR hash_code,
	_In_opt_ LPCVOID entry
)
{
	PVOID hashtable_entry;
	BOOLEAN is_added;

	hashtable_entry = r_obj_addhashtableitem_ex (hashtable, hash_code, entry, TRUE, &is_added);

	if (is_added)
		return hashtable_entry;

	return NULL;
}

VOID r_obj_clearhashtable (
	_Inout_ PR_HASHTABLE hashtable
)
{
	PR_HASHTABLE_ENTRY hashtable_entry;
	ULONG_PTR next_entry;
	ULONG_PTR index = 0;

	if (!hashtable->count)
		return;

	next_entry = hashtable->next_entry;

	RtlFillMemory (hashtable->buckets, hashtable->allocated_buckets * sizeof (ULONG_PTR), PR_HASHTABLE_INIT_VALUE);

	hashtable->count = 0;
	hashtable->free_entry = SIZE_MAX;
	hashtable->next_entry = 0;

	while (index < next_entry)
	{
		hashtable_entry = PR_HASHTABLE_GET_ENTRY (hashtable, index);

		if (hashtable_entry->hash_code != SIZE_MAX)
		{
			hashtable_entry->hash_code = SIZE_MAX;

			if (hashtable->cleanup_callback)
				hashtable->cleanup_callback (&hashtable_entry->body);

			RtlSecureZeroMemory (&hashtable_entry->body, hashtable->entry_size);
		}

		index += 1;
	}
}

_Success_ (return)
BOOLEAN r_obj_enumhashtable (
	_In_ PR_HASHTABLE hashtable,
	_Out_opt_ PVOID_PTR entry_ptr,
	_Out_opt_ PULONG hash_code_ptr,
	_Inout_ PULONG_PTR enum_key
)
{
	PR_HASHTABLE_ENTRY hashtable_entry;

	while (*enum_key < hashtable->next_entry)
	{
		hashtable_entry = PR_HASHTABLE_GET_ENTRY (hashtable, *enum_key);

		(*enum_key) += 1;

		if (hashtable_entry->hash_code != SIZE_MAX)
		{
			if (entry_ptr)
				*entry_ptr = &hashtable_entry->body;

			if (hash_code_ptr)
				*hash_code_ptr = (ULONG)hashtable_entry->hash_code;

			return TRUE;
		}
	}

	return FALSE;
}

_Ret_maybenull_
PVOID r_obj_findhashtable (
	_In_ PR_HASHTABLE hashtable,
	_In_ ULONG_PTR hash_code
)
{
	PR_HASHTABLE_ENTRY hashtable_entry = NULL;
	ULONG_PTR index;
	ULONG valid_hash;

	valid_hash = r_obj_validatehash (hash_code);
	index = r_obj_indexfromhash (hashtable, valid_hash);

	for (ULONG_PTR i = hashtable->buckets[index]; i != SIZE_MAX; i = hashtable_entry->next)
	{
		hashtable_entry = PR_HASHTABLE_GET_ENTRY (hashtable, i);

		if (r_obj_validatehash (hashtable_entry->hash_code) == valid_hash)
			return &hashtable_entry->body;
	}

	return NULL;
}

ULONG_PTR r_obj_gethashtablesize (
	_In_ PR_HASHTABLE hashtable
)
{
	return hashtable->count;
}

BOOLEAN r_obj_removehashtableitem (
	_Inout_ PR_HASHTABLE hashtable,
	_In_ ULONG_PTR hash_code
)
{
	PR_HASHTABLE_ENTRY hashtable_entry = NULL;
	ULONG_PTR prev_index = SIZE_MAX;
	ULONG_PTR index;
	ULONG valid_hash;

	valid_hash = r_obj_validatehash (hash_code);
	index = r_obj_indexfromhash (hashtable, valid_hash);

	for (ULONG_PTR i = hashtable->buckets[index]; i != SIZE_MAX; i = hashtable_entry->next)
	{
		hashtable_entry = PR_HASHTABLE_GET_ENTRY (hashtable, i);

		if (r_obj_validatehash (hashtable_entry->hash_code) == valid_hash)
		{
			if (prev_index == SIZE_MAX)
			{
				hashtable->buckets[index] = hashtable_entry->next;
			}
			else
			{
				PR_HASHTABLE_GET_ENTRY (hashtable, prev_index)->next = hashtable_entry->next;
			}

			hashtable_entry->hash_code = SIZE_MAX;
			hashtable_entry->next = hashtable->free_entry;

			hashtable->free_entry = i;
			hashtable->count -= 1;

			if (hashtable->cleanup_callback)
				hashtable->cleanup_callback (&hashtable_entry->body);

			RtlSecureZeroMemory (&hashtable_entry->body, hashtable->entry_size);

			return TRUE;
		}

		prev_index = i;
	}

	return FALSE;
}

VOID r_obj_resizehashtable (
	_Inout_ PR_HASHTABLE hashtable,
	_In_ ULONG_PTR new_capacity
)
{
	PR_HASHTABLE_ENTRY hashtable_entry;
	ULONG_PTR index;

	// the bucket contents are rebuilt below, so they need not be kept
	hashtable->allocated_buckets = r_math_rounduptopoweroftwo (new_capacity);

	hashtable->buckets = r_mem_reallocate (hashtable->buckets, hashtable->allocated_buckets * sizeof (ULONG_PTR));

	RtlFillMemory (hashtable->buckets, hashtable->allocated_buckets * sizeof (ULONG_PTR), PR_HASHTABLE_INIT_VALUE);

	hashtable->allocated_entries = hashtable->allocated_buckets;

	hashtable->entries = r_mem_reallocate (hashtable->entries, PR_HASHTABLE_ENTRY_SIZE (hashtable->entry_size) * hashtable->allocated_entries);

	hashtable_entry = hashtable->entries;

	for (ULONG_PTR i = 0; i < hashtable->next_entry; i++)
	{
		if (hashtable_entry->hash_code != SIZE_MAX)
		{
			index = r_obj_indexfromhash (hashtable, r_obj_validatehash (hashtable_entry->hash_code));

			hashtable_entry->next = hashtable->buckets[index];

			hashtable->buckets[index] = i;
		}

		hashtable_entry = PTR_ADD_OFFSET (hashtable_entry, PR_HASHTABLE_ENTRY_SIZE (hashtable->entry_size));
	}
}

PR_HASHTABLE r_obj_createhashtablepointer (
	_In_ ULONG_PTR initial_capacity
)
{
	PR_HASHTABLE hashtable;

	hashtable = r_obj_createhashtable (sizeof (R_OBJECT_POINTER), initial_capacity, &r_util_cleanhashtablepointer_callback);

	return hashtable;
}

_Ret_maybenull_
PR_OBJECT_POINTER r_obj_addhashtablepointer (
	_Inout_ PR_HASHTABLE hashtable,
	_In_ ULONG_PTR hash_code,
	_In_opt_ PVOID value
)
{
	PR_OBJECT_POINTER hashtable_entry;
	R_OBJECT_POINTER object_ptr = {0};

	object_ptr.object_body = value;

	hashtable_entry = r_obj_addhashtableitem (hashtable, hash_code, &object_ptr);

	return hashtable_entry;
}

_Success_ (return)
BOOLEAN r_obj_enumhashtablepointer (
	_In_ PR_HASHTABLE hashtable,
	_Out_opt_ PVOID_PTR entry_ptr,
	_Out_opt_ PULONG hash_code_ptr,
	_Inout_ PULONG_PTR enum_key
)
{
	PR_OBJECT_POINTER object_ptr = NULL;
	BOOLEAN is_success;

	is_success = r_obj_enumhashtable (hashtable, &object_ptr, hash_code_ptr, enum_key);

	if (is_success)
	{
		if (entry_ptr)
			*entry_ptr = object_ptr->object_body;
	}

	return is_success;
}

_Ret_maybenull_
PVOID r_obj_findhashtablepointer (
	_In_ PR_HASHTABLE hashtable,
	_In_ ULONG_PTR hash_code
)
{
	PR_OBJECT_POINTER object_ptr;

	object_ptr = r_obj_findhashtable (hashtable, hash_code);

	if (object_ptr)
		return r_obj_referencesafe (object_ptr->object_body);

	return NULL;
}
