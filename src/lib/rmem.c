// rmem.c
// project sdk library
//
// Copyright (c) 2012-2025 Henry++

#include "routine.h"

HANDLE NTAPI r_mem_getheap ()
{
	static R_INITONCE init_once = PR_INITONCE_INIT;
	static HANDLE heap_handle = NULL;

	if (r_initonce_begin (&init_once))
	{
		heap_handle = RtlCreateHeap (HEAP_GROWABLE | HEAP_CLASS_1 | HEAP_CREATE_SEGMENT_HEAP, NULL, 0, 0, NULL, NULL);

		if (!heap_handle)
			heap_handle = RtlCreateHeap (HEAP_GROWABLE | HEAP_CLASS_1, NULL, r_calc_megabytes2bytes (2), r_calc_megabytes2bytes (1), NULL, NULL);

		if (heap_handle)
			RtlSetHeapInformation (heap_handle, HeapCompatibilityInformation, &(ULONG){HEAP_COMPATIBILITY_LFH}, sizeof (ULONG));

		r_initonce_end (&init_once);
	}

	return heap_handle;
}

DECLSPEC_RESTRICT
_Post_writable_byte_size_ (bytes_count)
PVOID NTAPI r_mem_allocate (
	_In_ ULONG_PTR bytes_count
)
{
	HANDLE heap_handle;
	PVOID base_address;

	assert (bytes_count);

	heap_handle = r_mem_getheap ();

	base_address = RtlAllocateHeap (heap_handle, HEAP_GENERATE_EXCEPTIONS | HEAP_ZERO_MEMORY, bytes_count);

	return base_address;
}

DECLSPEC_RESTRICT
_Post_writable_byte_size_ (bytes_count)
PVOID NTAPI r_mem_allocateandcopy (
	_In_ LPCVOID source,
	_In_ ULONG_PTR bytes_count
)
{
	PVOID base_address;

	assert (bytes_count);

	base_address = r_mem_allocate (bytes_count);

	RtlCopyMemory (base_address, source, bytes_count);

	return base_address;
}

DECLSPEC_RESTRICT
_Post_writable_byte_size_ (bytes_count)
PVOID NTAPI r_mem_reallocate (
	_Frees_ptr_opt_ PVOID base_address,
	_In_ ULONG_PTR bytes_count
)
{
	HANDLE heap_handle;
	PVOID new_address;

	assert (bytes_count);

	heap_handle = r_mem_getheap ();

	// unlike realloc, RtlReAllocateHeap does not allocate for a NULL block, so that case allocates here

	if (base_address)
	{
		new_address = RtlReAllocateHeap (heap_handle, HEAP_GENERATE_EXCEPTIONS | HEAP_ZERO_MEMORY, base_address, bytes_count);
	}
	else
	{
		new_address = RtlAllocateHeap (heap_handle, HEAP_GENERATE_EXCEPTIONS | HEAP_ZERO_MEMORY, bytes_count);
	}

	return new_address;
}

VOID NTAPI r_mem_free (
	_Frees_ptr_opt_ PVOID base_address
)
{
	HANDLE heap_handle;

	heap_handle = r_mem_getheap ();

	RtlFreeHeap (heap_handle, 0, base_address);
}
