// routine.c
// project sdk library
//
// Copyright (c) 2012-2025 Henry++

#pragma once

// fix windot11.h errors
#if !defined(__WINDOT11_H__)
#define __WINDOT11_H__
#endif

// fix winbase.h errors
#if !defined(MICROSOFT_WINDOWS_WINBASE_H_DEFINE_INTERLOCKED_CPLUSPLUS_OVERLOADS)
#define MICROSOFT_WINDOWS_WINBASE_H_DEFINE_INTERLOCKED_CPLUSPLUS_OVERLOADS 0
#endif

#if !defined(WIN32_LEAN_AND_MEAN)
#define WIN32_LEAN_AND_MEAN
#endif

#if !defined(CINTERFACE)
#define CINTERFACE
#endif

#if !defined(__cplusplus) && !defined(COBJMACROS)
#define COBJMACROS
#endif

#if !defined(INITGUID)
#define INITGUID
#endif

#if !defined(UMDF_USING_NTSTATUS)
#define UMDF_USING_NTSTATUS
#endif

#include <assert.h>
#include <inttypes.h>
#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include <initguid.h>
#include <windows.h>
#include <windowsx.h>
#include <ntstatus.h>
#include <aclapi.h>
#include <commctrl.h>
#include <commdlg.h>
#include <commoncontrols.h>
#include <dbghelp.h>
#include <dwmapi.h>
#include <intrin.h>
#include <knownfolders.h>
#include <ntsecapi.h>
#include <sddl.h>
#include <shellapi.h>
#include <shellscalingapi.h>
#include <shlobj.h>
#include <shlwapi.h>
#include <subauth.h>
#include <taskschd.h>
#include <uxtheme.h>
#include <vsstyle.h>
#include <vssym32.h>
#include <wincodec.h>
#include <wincrypt.h>
#include <winhttp.h>
#include <winioctl.h>
#include <wtsapi32.h>
#include <xmllite.h>

#if !defined(_ARM64_)
#include <smmintrin.h>
#endif

#include "nt/ntapi.h"
#include "nt/ntrtl.h"

#include "rtypes.h"
#include "rapp.h"

#pragma comment(lib, "bcrypt.lib")
#pragma comment(lib, "comctl32.lib")
#pragma comment(lib, "dwmapi.lib")
#pragma comment(lib, "dbghelp.lib")
#pragma comment(lib, "shlwapi.lib")
#pragma comment(lib, "rpcrt4.lib")
#pragma comment(lib, "shcore.lib")
#pragma comment(lib, "taskschd.lib")
#pragma comment(lib, "uxtheme.lib")
#pragma comment(lib, "windowscodecs.lib")
#pragma comment(lib, "winhttp.lib")
#pragma comment(lib, "wtsapi32.lib")
#pragma comment(lib, "xmllite.lib")

static SID SeNobodySid = {SID_REVISION, 1, SECURITY_NULL_SID_AUTHORITY, {SECURITY_NULL_RID}};
static SID SeEveryoneSid = {SID_REVISION, 1, SECURITY_WORLD_SID_AUTHORITY, {SECURITY_WORLD_RID}};
static SID SeLocalServiceSid = {SID_REVISION, 1, SECURITY_NT_AUTHORITY, {SECURITY_LOCAL_SERVICE_RID}};

#if !defined(NOTHING)
#define NOTHING
#endif

#if !defined(SAFE_DELETE_MEMORY)
#define SAFE_DELETE_MEMORY(p) do {if ((p)) {r_mem_free ((p)); (p) = NULL;}} while (0)
#endif

#if !defined(SAFE_DELETE_REFERENCE)
#define SAFE_DELETE_REFERENCE(p) do {if ((p)) {r_obj_clearreference (&(p));}} while (0)
#endif

#if !defined(SAFE_DELETE_STREAM)
#define SAFE_DELETE_STREAM(p) do {if ((p)) {IStream_Release ((p)); (p) = NULL;}} while (0)
#endif

#if !defined(SAFE_DELETE_DC)
#define SAFE_DELETE_DC(p) do {if ((p)) {DeleteDC ((p)); (p) = NULL;}} while (0)
#endif

#if !defined(SAFE_DELETE_OBJECT)
#define SAFE_DELETE_OBJECT(p) do {if ((p)) {DeleteObject ((p)); (p) = NULL;}} while (0)
#endif

#if !defined(SAFE_DELETE_HANDLE)
#define SAFE_DELETE_HANDLE(p) do {if ((p)) {NtClose ((p)); (p) = NULL;}} while (0)
#endif

#if !defined(SAFE_DELETE_LIBRARY)
#define SAFE_DELETE_LIBRARY(p) do {if ((p)) {r_sys_freelibrary ((p)); (p) = NULL;}} while (0)
#endif

#if !defined(SAFE_DELETE_ICON)
#define SAFE_DELETE_ICON(p) do {if ((p)) {DestroyIcon ((p)); (p) = NULL;}} while (0)
#endif

#if !defined(SAFE_DELETE_LOCAL)
#define SAFE_DELETE_LOCAL(p) do {if ((p)) {LocalFree ((p)); (p) = NULL;}} while (0)
#endif

#if !defined(SAFE_DELETE_GLOBAL)
#define SAFE_DELETE_GLOBAL(p) do {if ((p)) {GlobalFree ((p)); (p) = NULL;}} while (0)
#endif

FORCEINLINE R_INT128 r_intrinsics_compareint128by16 (
	_In_ R_INT128 var1,
	_In_ R_INT128 var2
)
{
#if defined(_ARM64_)
	return vceqq_s16 (var1, var2);
#else
	return _mm_cmpeq_epi16 (var1, var2);
#endif
}

FORCEINLINE R_INT128 r_intrinsics_compareint128by32 (
	_In_ R_INT128 var1,
	_In_ R_INT128 var2
)
{
#if defined(_ARM64_)
	return vceqq_s32 (var1, var2);
#else
	return _mm_cmpeq_epi32 (var1, var2);
#endif
}

FORCEINLINE R_INT128 r_intrinsics_loadint128 (
	_In_reads_bytes_ (2 * sizeof (LONG)) PLONG memory
)
{
#if defined(_ARM64_)
	return vld1q_s32 (memory);
#else
	return _mm_load_si128 ((__m128i const*)memory);
#endif
}

FORCEINLINE R_INT128 r_intrinsics_loadint128u (
	_In_reads_bytes_ (2 * sizeof (LONG)) PLONG memory
)
{
#if defined(_ARM64_)
	return vld1q_s32 (memory);
#else
	return _mm_loadu_si128 ((__m128i const*)memory);
#endif
}

FORCEINLINE ULONG r_intrinsics_movemaskint128by8 (
	_In_ R_INT128 value
)
{
#if defined(_ARM64_)
	// https://github.com/DLTcollab/sse2neon/blob/master/sse2neon.h
	uint8x16_t input = value;
	uint16x8_t high_bits = vshrq_n_u8 (input, 7);
	uint32x4_t paired16 = vsraq_n_u16 (high_bits, high_bits, 7);
	uint64x2_t paired32 = vsraq_n_u32 (paired16, paired16, 14);
	uint8x16_t paired64 = vsraq_n_u64 (paired32, paired32, 28);

	return vgetq_lane_u8 (paired64, 0) | ((int)vgetq_lane_u8 (paired64, 8) << 8);
#else
	return _mm_movemask_epi8 (value);
#endif
}

FORCEINLINE R_INT128 r_intrinsics_setzeroint128 ()
{
#if defined(_ARM64_)
	return vdupq_n_s32 (0);
#else
	return _mm_setzero_si128 ();
#endif
}

ULONG_PTR r_str_getlength_ex (
	_In_reads_or_z_ (max_length) LPCWSTR string,
	_In_ _In_range_ (<= , PR_SIZE_MAX_STRING_LENGTH) ULONG_PTR max_length
);

FORCEINLINE ULONG_PTR r_str_getlength (
	_In_ LPCWSTR string
)
{
	return r_str_getlength_ex (string, PR_SIZE_MAX_STRING_LENGTH);
}

FORCEINLINE ULONG_PTR r_str_getlength2 (
	_In_ PR_STRINGREF string
)
{
	assert (!(string->length & 0x01));

	return string->length / sizeof (WCHAR);
}

FORCEINLINE ULONG_PTR r_str_getlength3 (
	_In_ PUNICODE_STRING string
)
{
	assert (!(string->Length & 0x01));

	return string->Length / sizeof (WCHAR);
}

FORCEINLINE BOOLEAN _InterlockedBitTestAndSetPointer (
	_Inout_ _Interlocked_operand_ LONG_PTR volatile *base,
	_In_ LONG_PTR bit
)
{
	return _interlockedbittestandset64 ((LONG64 volatile *)base, (LONG64)bit);
}

FORCEINLINE LONG_PTR InterlockedExchangeAddPointer (
	_Inout_ _Interlocked_operand_ LONG_PTR volatile *addend,
	_In_ LONG_PTR value
)
{
	return (LONG_PTR)_InterlockedExchangeAdd64 ((LONG64 volatile *)addend, (LONG64)value);
}

FORCEINLINE LONG_PTR InterlockedDecrementPointer (
	_Inout_ _Interlocked_operand_ LONG_PTR volatile *addend
)
{
	return (LONG_PTR)_InterlockedDecrement64 ((LONG_PTR volatile *)addend);
}

EXTERN_C_START

VOID r_debug (
	_In_ _Printf_format_string_ LPCWSTR format,
	...
);

BOOLEAN r_initonce_begin (
	_Inout_ PR_INITONCE init_once
);

FORCEINLINE NTSTATUS r_initonce_end (
	_Inout_ PR_INITONCE init_once
)
{
	return RtlRunOnceComplete (init_once, 0, NULL);
}

VOID r_freelist_initialize (
	_Out_ PR_FREE_LIST free_list,
	_In_ ULONG_PTR size,
	_In_ ULONG maximum_count
);

PVOID r_freelist_allocateitem (
	_Inout_ PR_FREE_LIST free_list
);

VOID r_freelist_deleteitem (
	_Inout_ PR_FREE_LIST free_list,
	_In_ PVOID base_address
);

// The usual flags are used for contention-free acquire/release. When there is contention,
// stack-based wait blocks are chained. The first wait block contains the shared owners count which
// is decremented by shared releasers.

// Naturally these wait blocks would be chained in FILO order, but list optimization is done for two purposes:
// - Finding the last wait block (where the shared owners count is stored). This is implemented by the Last pointer.
// - Unblocking the wait blocks in FIFO order. This is implemented by the Previous pointer.

// The optimization is incremental: each optimization run will stop at the first optimized wait
// block. Any needed optimization is completed just before waking waiters.
//
// The waiters list/chain has the following restrictions:
// - At any time wait blocks may be pushed onto the list.
// - While waking waiters, the list may not be traversed nor optimized.
// - When there are multiple shared owners, shared releasers may traverse the list (to find the last
//   wait block). This is not an issue because waiters wouldn't be woken until there are no more
//   shared owners.
// - List optimization may be done at any time except for when someone else is waking waiters. This
//   is controlled by the traversing bit.

// The traversing bit has the following rules:
// - The list may be optimized only after the traversing bit is set, checking that it wasn't set
//   already. If it was set, it would indicate that someone else is optimizing the list or waking
//   waiters.
// - Before waking waiters the traversing bit must be set. If it was set already, just clear the
//   owned bit.
// - If during list optimization the owned bit is detected to be cleared, the function begins waking
//   waiters. This is because the owned bit is cleared when a releaser fails to set the traversing
//   bit.

// Source: https://github.com/processhacker2/processhacker

FORCEINLINE VOID r_queuedlock_initialize (
	_Out_ PR_QUEUED_LOCK queued_lock
)
{
	queued_lock->value = 0;
}

HANDLE r_queuedlock_getevent ();

VOID FASTCALL r_queuedlock_acquireexclusive_ex (
	_Inout_ PR_QUEUED_LOCK queued_lock
);

VOID FASTCALL r_queuedlock_acquireshared_ex (
	_Inout_ PR_QUEUED_LOCK queued_lock
);

VOID FASTCALL r_queuedlock_releaseshared_ex (
	_Inout_ PR_QUEUED_LOCK queued_lock
);

VOID FASTCALL r_queuedlock_optimizelist (
	_Inout_ PR_QUEUED_LOCK queued_lock,
	_In_ ULONG_PTR value
);

VOID FASTCALL r_queuedlock_wake (
	_Inout_ PR_QUEUED_LOCK queued_lock,
	_In_ ULONG_PTR value,
	_In_ BOOLEAN is_ignoreowned,
	_In_ BOOLEAN is_wakeall
);

VOID FASTCALL r_queuedlock_wakeforrelease (
	_Inout_ PR_QUEUED_LOCK queued_lock,
	_In_ ULONG_PTR value
);

_Acquires_exclusive_lock_ (*queued_lock)
FORCEINLINE VOID r_queuedlock_acquireexclusive (
	_Inout_ PR_QUEUED_LOCK queued_lock
)
{
	if (_InterlockedBitTestAndSetPointer ((PLONG_PTR)&queued_lock->value, PR_QUEUED_LOCK_OWNED_SHIFT))
		r_queuedlock_acquireexclusive_ex (queued_lock);
}

_Acquires_shared_lock_ (*queued_lock)
FORCEINLINE VOID r_queuedlock_acquireshared (
	_Inout_ PR_QUEUED_LOCK queued_lock
)
{
	ULONG_PTR value;

	value = (ULONG_PTR)(PULONG_PTR)_InterlockedCompareExchangePointer ((PVOID_PTR)&queued_lock->value, IntToPtr (PR_QUEUED_LOCK_OWNED | PR_QUEUED_LOCK_SHARED_INC), NULL);

	if (value != 0)
		r_queuedlock_acquireshared_ex (queued_lock);
}

_Releases_exclusive_lock_ (*queued_lock)
FORCEINLINE VOID r_queuedlock_releaseexclusive (
	_Inout_ PR_QUEUED_LOCK queued_lock
)
{
	ULONG_PTR value;

	value = (ULONG_PTR)InterlockedExchangeAddPointer ((PLONG_PTR)&queued_lock->value, -(LONG_PTR)PR_QUEUED_LOCK_OWNED);

	if ((value & (PR_QUEUED_LOCK_WAITERS | PR_QUEUED_LOCK_TRAVERSING)) == PR_QUEUED_LOCK_WAITERS)
		r_queuedlock_wakeforrelease (queued_lock, value - PR_QUEUED_LOCK_OWNED);
}

_Releases_shared_lock_ (*queued_lock)
FORCEINLINE VOID r_queuedlock_releaseshared (
	_Inout_ PR_QUEUED_LOCK queued_lock
)
{
	ULONG_PTR new_value;
	ULONG_PTR value;

	value = PR_QUEUED_LOCK_OWNED | PR_QUEUED_LOCK_SHARED_INC;

	new_value = (ULONG_PTR)(PULONG_PTR)_InterlockedCompareExchangePointer ((PVOID_PTR)&queued_lock->value, NULL, (PVOID)value);

	if (new_value != value)
		r_queuedlock_releaseshared_ex (queued_lock);
}

_When_ (return != FALSE, _Acquires_exclusive_lock_ (*queued_lock))
FORCEINLINE BOOLEAN r_queuedlock_tryacquireexclusive (
	_Inout_ PR_QUEUED_LOCK queued_lock
)
{
	if (!_InterlockedBitTestAndSetPointer ((PLONG_PTR)&queued_lock->value, PR_QUEUED_LOCK_OWNED_SHIFT))
	{
		return TRUE;
	}
	else
	{
		return FALSE;
	}
}

FORCEINLINE BOOLEAN r_queuedlock_islocked (
	_In_ const PR_QUEUED_LOCK spin_lock
)
{
	BOOLEAN is_owned;

	// Need two memory barriers because we don't want the compiler re-ordering the following check
	// in either direction.
	MemoryBarrier ();

	is_owned = !!(spin_lock->value & PR_QUEUED_LOCK_OWNED);

	MemoryBarrier ();

	return is_owned;
}

FORCEINLINE VOID r_condition_initialize (
	_Out_ PR_CONDITION condition
)
{
	condition->value = 0;
}

VOID FASTCALL r_condition_pulse (
	_Inout_ PR_CONDITION condition
);

VOID FASTCALL r_condition_waitfor (
	_Inout_ PR_CONDITION condition,
	_Inout_ PR_QUEUED_LOCK queued_lock
);

FORCEINLINE VOID r_protection_initialize (
	_Out_ PR_RUNDOWN_PROTECT protection
)
{
	protection->value = 0;
}

BOOLEAN FASTCALL r_protection_acquire_ex (
	_Inout_ PR_RUNDOWN_PROTECT protection
);

VOID FASTCALL r_protection_release_ex (
	_Inout_ PR_RUNDOWN_PROTECT protection
);

VOID FASTCALL r_protection_waitfor_ex (
	_Inout_ PR_RUNDOWN_PROTECT protection
);

FORCEINLINE BOOLEAN r_protection_acquire (
	_Inout_ PR_RUNDOWN_PROTECT protection
)
{
	ULONG_PTR new_value;
	ULONG_PTR value;

	value = protection->value & ~PR_RUNDOWN_ACTIVE; // fail fast path when rundown is active
	new_value = (ULONG_PTR)_InterlockedCompareExchangePointer ((PVOID_PTR)&protection->value, (PVOID)(value + PR_RUNDOWN_REF_INC), (PVOID)value);

	if (new_value == value)
	{
		return TRUE;
	}
	else
	{
		return r_protection_acquire_ex (protection);
	}
}

FORCEINLINE VOID r_protection_release (
	_Inout_ PR_RUNDOWN_PROTECT protection
)
{
	ULONG_PTR new_value;
	ULONG_PTR value;

	value = protection->value & ~PR_RUNDOWN_ACTIVE; // fail fast path when rundown is active
	new_value = (ULONG_PTR)_InterlockedCompareExchangePointer ((PVOID_PTR)&protection->value, (PVOID)(value - PR_RUNDOWN_REF_INC), (PVOID)value);

	if (new_value != value)
		r_protection_release_ex (protection);
}

FORCEINLINE VOID r_protection_waitfor (
	_Inout_ PR_RUNDOWN_PROTECT protection
)
{
	ULONG_PTR value;

	value = (ULONG_PTR)_InterlockedCompareExchangePointer ((PVOID_PTR)&protection->value, IntToPtr (PR_RUNDOWN_ACTIVE), NULL);

	if (value != 0 && value != PR_RUNDOWN_ACTIVE)
		r_protection_waitfor_ex (protection);
}

PR_FREE_LIST r_workqueue_getfreelist ();

HANDLE r_workqueue_getsemaphore (
	_Inout_ PR_WORKQUEUE work_queue
);

VOID r_workqueue_initialize (
	_Out_ PR_WORKQUEUE work_queue,
	_In_ ULONG maximum_threads,
	_In_opt_ PR_ENVIRONMENT environment,
	_In_opt_ LPCWSTR thread_name
);

VOID r_workqueue_destroy (
	_Inout_ PR_WORKQUEUE work_queue
);

PR_WORKQUEUE_ITEM r_workqueue_createitem (
	_In_ PR_WORKQUEUE_FUNCTION base_address,
	_In_opt_ PVOID context
);

VOID r_workqueue_destroyitem (
	_In_ PR_WORKQUEUE_ITEM work_queue_item
);

VOID r_workqueue_queueitem (
	_Inout_ PR_WORKQUEUE work_queue,
	_In_ PR_WORKQUEUE_FUNCTION function_address,
	_In_opt_ PVOID context
);

VOID r_workqueue_waitforfinish (
	_Inout_ PR_WORKQUEUE work_queue
);

_Ret_maybenull_
PTP_TIMER r_threadpooltimer_ensure (
	_Inout_ PTP_TIMER *timer_ptr,
	_In_ PTP_TIMER_CALLBACK callback,
	_In_opt_ PVOID context
);

VOID r_threadpooltimer_arm (
	_In_ PTP_TIMER timer,
	_In_ LONGLONG relative_negative_100ns
);

VOID r_threadpooltimer_cancel (
	_In_opt_ PTP_TIMER timer
);

VOID r_threadpooltimer_destroy (
	_Inout_ PTP_TIMER *timer_ptr
);

_When_ (NT_SUCCESS (return), _Acquires_lock_ (*hmutex))
NTSTATUS r_mutant_create (
	_In_ LPWSTR name,
	_In_ ULONG desired_access,
	_In_ BOOLEAN is_initowner,
	_Out_ PHANDLE hmutex
);

_Success_ (NT_SUCCESS (return))
NTSTATUS r_mutant_open (
	_In_ LPWSTR name,
	_In_ ULONG desired_access,
	_Out_ PHANDLE out_buffer
);

_When_ (NT_SUCCESS (return), _Releases_lock_ (*hmutex))
NTSTATUS r_mutant_destroy (
	_Inout_ PHANDLE hmutex
);

HANDLE NTAPI r_mem_getheap ();

DECLSPEC_RESTRICT
_Post_writable_byte_size_ (bytes_count)
PVOID NTAPI r_mem_allocate (
	_In_ ULONG_PTR bytes_count
);

DECLSPEC_RESTRICT
_Post_writable_byte_size_ (bytes_count)
PVOID NTAPI r_mem_allocateandcopy (
	_In_ LPCVOID source,
	_In_ ULONG_PTR bytes_count
);

// r_mem_reallocate raises an exception when it fails
DECLSPEC_RESTRICT
_Post_writable_byte_size_ (bytes_count)
PVOID NTAPI r_mem_reallocate (
	_Frees_ptr_opt_ PVOID base_address,
	_In_ ULONG_PTR bytes_count
);

VOID NTAPI r_mem_free (
	_Frees_ptr_opt_ PVOID base_address
);

_Post_writable_byte_size_ (bytes_count)
PVOID NTAPI r_obj_allocate (
	_In_ ULONG_PTR bytes_count,
	_In_opt_ PR_OBJECT_CLEANUP_CALLBACK cleanup_callback
);

VOID NTAPI r_obj_dereference_ex (
	_In_ PVOID object_body,
	_In_ LONG ref_count
);

VOID NTAPI r_obj_movereference (
	_Inout_ PVOID_PTR object_body,
	_In_opt_ PVOID new_object
);

PVOID NTAPI r_obj_reference (
	_In_ PVOID object_body
);

_Ret_maybenull_
PVOID NTAPI r_obj_referencesafe (
	_In_opt_ PVOID object_body
);

VOID NTAPI r_obj_swapreference (
	_Inout_ PVOID_PTR object_body,
	_In_opt_ PVOID new_object
);

FORCEINLINE VOID r_obj_clearreference (
	_Inout_ PVOID_PTR object_body
)
{
	r_obj_movereference (object_body, NULL);
}

FORCEINLINE VOID NTAPI r_obj_dereference (
	_In_ PVOID object_body
)
{
	r_obj_dereference_ex (object_body, 1);
}

// these evaluate their argument more than once: never pass an expression with side effects, above
// all no getter that returns a newly referenced object (it would be created twice and leaked)
#define r_obj_isempty(obj) \
	((obj) == NULL || (obj)->count == 0)

#define r_obj_isempty2(obj) \
	((obj)->count == 0)

PR_BYTE r_obj_createbyte4 (
	_In_ PR_STORAGE string
);

PR_BYTE r_obj_createbyte_ex (
	_In_opt_ LPCSTR buffer,
	_In_ ULONG_PTR length
);

VOID r_obj_setbytelength_ex (
	_Inout_ PR_BYTE string,
	_In_ ULONG_PTR new_length,
	_In_ ULONG_PTR allocated_length
);

VOID r_obj_skipbytelength (
	_Inout_ PR_BYTEREF string,
	_In_ ULONG_PTR length
);

FORCEINLINE VOID r_obj_setbytelength (
	_Inout_ PR_BYTE string,
	_In_ ULONG_PTR new_length
)
{
	r_obj_setbytelength_ex (string, new_length, string->length);
}

FORCEINLINE VOID r_obj_writebytenullterminator (
	_In_ PR_BYTE string
)
{
	*(LPSTR)PTR_ADD_OFFSET (string->buffer, string->length) = ANSI_NULL;
}

// the wrapper macros take PR_STRING as well as PR_STRINGREF: R_STRING starts with its R_STRINGREF
FORCEINLINE BOOLEAN r_obj_isstringempty_fn (
	_In_opt_ PR_STRINGREF string
)
{
	return (string == NULL || string->length == 0 || string->buffer == NULL || string->buffer[0] == UNICODE_NULL);
}

FORCEINLINE BOOLEAN r_obj_isstringempty2_fn (
	_In_ PR_STRINGREF string
)
{
	return (string->length == 0 || string->buffer == NULL || string->buffer[0] == UNICODE_NULL);
}

#define r_obj_isstringempty(string) \
	r_obj_isstringempty_fn ((PR_STRINGREF)(string))

#define r_obj_isstringempty2(string) \
	r_obj_isstringempty2_fn ((PR_STRINGREF)(string))

PR_STRING r_obj_createstring_ex (
	_In_opt_ LPCWSTR string,
	_In_ ULONG_PTR length
);

PR_STRING r_obj_concatstrings (
	_In_ ULONG_PTR count,
	...
);

PR_STRING r_obj_concatstrings_v (
	_In_ ULONG_PTR count,
	_In_ va_list arg_ptr
);

PR_STRING r_obj_concatstringrefs (
	_In_ ULONG_PTR count,
	...
);

PR_STRING r_obj_concatstringrefs_v (
	_In_ ULONG_PTR count,
	_In_ va_list arg_ptr
);

PR_STRING r_obj_referenceemptystring ();

FORCEINLINE PR_STRING r_obj_createstring (
	_In_ LPCWSTR string
)
{
	return r_obj_createstring_ex (string, r_str_getlength (string) * sizeof (WCHAR));
}

FORCEINLINE PR_STRING r_obj_createstring2 (
	_In_ PR_STRINGREF string
)
{
	return r_obj_createstring_ex (string->buffer, string->length);
}

FORCEINLINE PR_STRING r_obj_createstring3 (
	_In_ PUNICODE_STRING string
)
{
	return r_obj_createstring_ex (string->Buffer, string->Length);
}

_Ret_maybenull_
FORCEINLINE LPWSTR r_obj_getstring (
	_In_opt_ PR_STRING string
)
{
	if (!r_obj_isstringempty (string))
		return string->buffer;

	return NULL;
}

FORCEINLINE LPWSTR r_obj_getstringorempty (
	_In_opt_ PR_STRING string
)
{
	if (!r_obj_isstringempty (string))
		return string->buffer;

	return (LPWSTR)L"";
}

FORCEINLINE LPWSTR r_obj_getstringordefault (
	_In_opt_ PR_STRING string,
	_In_opt_ LPWSTR def
)
{
	if (!r_obj_isstringempty (string))
		return string->buffer;

	return def;
}

ULONG_PTR r_str_getbytelength (
	_In_ LPCSTR string
);

VOID r_obj_initializebyteref_ex (
	_Out_ PR_BYTEREF string,
	_In_opt_ LPSTR buffer,
	_In_opt_ ULONG_PTR length
);

FORCEINLINE VOID r_obj_initializebyteref (
	_Out_ PR_BYTEREF string,
	_In_ LPSTR buffer
)
{
	r_obj_initializebyteref_ex (string, buffer, r_str_getbytelength (buffer));
}

VOID r_obj_initializestringref_ex (
	_Out_ PR_STRINGREF string,
	_In_opt_ LPWSTR buffer,
	_In_opt_ ULONG_PTR length
);

FORCEINLINE VOID r_obj_initializestringref (
	_Out_ PR_STRINGREF string,
	_In_ LPCWSTR buffer
)
{
	r_obj_initializestringref_ex (string, (LPWSTR)buffer, r_str_getlength (buffer) * sizeof (WCHAR));
}

FORCEINLINE VOID r_obj_initializestringref2 (
	_Out_ PR_STRINGREF string,
	_In_opt_ PR_STRINGREF buffer
)
{
	if (buffer)
	{
		r_obj_initializestringref_ex (string, buffer->buffer, buffer->length);
	}
	else
	{
		r_obj_initializestringref_ex (string, NULL, 0);
	}
}

FORCEINLINE VOID r_obj_initializestringref3 (
	_Out_ PR_STRINGREF string,
	_In_ PUNICODE_STRING buffer
)
{
	r_obj_initializestringref_ex (string, buffer->Buffer, buffer->Length);
}

FORCEINLINE VOID r_obj_initializestringrefempty (
	_Out_ PR_STRINGREF string
)
{
	r_obj_initializestringref_ex (string, NULL, 0);
}

BOOLEAN r_obj_initializeunicodestring (
	_Out_ PUNICODE_STRING string,
	_In_opt_z_ LPWSTR buffer
);

BOOLEAN r_obj_initializeunicodestring_ex (
	_Out_ PUNICODE_STRING string,
	_In_opt_z_ LPWSTR buffer,
	_In_opt_ ULONG length,
	_In_opt_ ULONG max_length
);

FORCEINLINE BOOLEAN r_obj_initializeunicodestring2 (
	_Out_ PUNICODE_STRING string,
	_In_ PR_STRINGREF buffer
)
{
	return r_obj_initializeunicodestring_ex (string, buffer->buffer, (ULONG)buffer->length, (ULONG)buffer->length + sizeof (UNICODE_NULL));
}

FORCEINLINE VOID r_obj_initializestorage (
	_Out_ PR_STORAGE storage,
	_In_opt_ PVOID buffer,
	_In_opt_ ULONG length
)
{
	storage->buffer = buffer;
	storage->length = length;
}

VOID r_obj_initializestringbuilder (
	_Out_ PR_STRINGBUILDER sb,
	_In_ ULONG_PTR initial_capacity
);

VOID r_obj_appendstringbuilder_ex (
	_Inout_ PR_STRINGBUILDER sb,
	_In_ LPCWSTR string,
	_In_ ULONG_PTR length
);

VOID r_obj_appendstringbuilderformat (
	_Inout_ PR_STRINGBUILDER sb,
	_In_ _Printf_format_string_ LPCWSTR format,
	...
);

VOID r_obj_appendstringbuilderformat_v (
	_Inout_ PR_STRINGBUILDER sb,
	_In_ _Printf_format_string_ LPCWSTR format,
	_In_ va_list arg_ptr
);

VOID r_obj_insertstringbuilder_ex (
	_Inout_ PR_STRINGBUILDER sb,
	_In_ ULONG_PTR index, _In_ LPCWSTR string,
	_In_ ULONG_PTR length
);

VOID r_obj_insertstringbuilderformat (
	_Inout_ PR_STRINGBUILDER sb,
	_In_ ULONG_PTR index,
	_In_ _Printf_format_string_ LPCWSTR format,
	...
);

VOID r_obj_insertstringbuilderformat_v (
	_Inout_ PR_STRINGBUILDER sb,
	_In_ ULONG_PTR index,
	_In_ _Printf_format_string_ LPCWSTR format,
	_In_ va_list arg_ptr
);

VOID r_obj_resizestringbuilder (
	_Inout_ PR_STRINGBUILDER sb,
	_In_ ULONG_PTR new_capacity
);

FORCEINLINE VOID r_obj_deletestringbuilder (
	_Inout_ PR_STRINGBUILDER sb
)
{
	sb->allocated_length = 0;

	if (sb->string)
		r_obj_clearreference ((PVOID_PTR)&sb->string);
}

FORCEINLINE PR_STRING r_obj_finalstringbuilder (
	_In_ PR_STRINGBUILDER sb
)
{
	return sb->string;
}

FORCEINLINE VOID r_obj_appendstringbuilder (
	_Inout_ PR_STRINGBUILDER sb,
	_In_ LPCWSTR string
)
{
	r_obj_appendstringbuilder_ex (sb, string, r_str_getlength (string) * sizeof (WCHAR));
}

FORCEINLINE VOID r_obj_appendstringbuilder2 (
	_Inout_ PR_STRINGBUILDER sb,
	_In_ PR_STRINGREF string
)
{
	r_obj_appendstringbuilder_ex (sb, string->buffer, string->length);
}

FORCEINLINE VOID r_obj_appendstringbuilder3 (
	_Inout_ PR_STRINGBUILDER sb,
	_In_ PUNICODE_STRING string
)
{
	r_obj_appendstringbuilder_ex (sb, string->Buffer, string->Length);
}

FORCEINLINE VOID r_obj_insertstringbuilder2 (
	_Inout_ PR_STRINGBUILDER sb,
	_In_ ULONG_PTR index,
	_In_ PR_STRINGREF string
)
{
	r_obj_insertstringbuilder_ex (sb, index, string->buffer, string->length);
}

PR_ARRAY r_obj_createarray (
	_In_ ULONG_PTR item_size,
	_In_ ULONG_PTR initial_capacity,
	_In_opt_ PR_OBJECT_CLEANUP_CALLBACK cleanup_callback
);

PVOID r_obj_addarrayitem (
	_Inout_ PR_ARRAY array_node,
	_In_opt_ LPCVOID array_item,
	_Out_opt_ PULONG_PTR new_index_ptr
);

VOID r_obj_addarrayitems (
	_Inout_ PR_ARRAY array_node,
	_In_ LPCVOID array_items,
	_In_ ULONG_PTR count
);

VOID r_obj_cleararray (
	_Inout_ PR_ARRAY array_node
);

PVOID r_obj_getarrayitem (
	_In_ PR_ARRAY array_node,
	_In_ ULONG_PTR index
);

ULONG_PTR r_obj_getarraysize (
	_In_ PR_ARRAY array_node
);

VOID r_obj_removearrayitems (
	_Inout_ PR_ARRAY array_node,
	_In_ ULONG_PTR start_pos,
	_In_ ULONG_PTR count
);

VOID r_obj_resizearray (
	_Inout_ PR_ARRAY array_node,
	_In_ ULONG_PTR new_capacity
);

PR_LIST r_obj_createlist (
	_In_ ULONG_PTR initial_capacity,
	_In_opt_ PR_OBJECT_CLEANUP_CALLBACK cleanup_callback
);

VOID r_obj_addlistitem (
	_Inout_ PR_LIST list_node,
	_In_opt_ PVOID list_item,
	_Out_opt_ PULONG_PTR new_index_ptr
);

VOID r_obj_clearlist (
	_Inout_ PR_LIST list_node
);

_Ret_maybenull_
PVOID r_obj_getlistitem (
	_In_ PR_LIST list_node,
	_In_ ULONG_PTR index
);

ULONG_PTR r_obj_getlistsize (
	_In_ PR_LIST list_node
);

VOID r_obj_removelistitem (
	_Inout_ PR_LIST list_node,
	_In_ ULONG_PTR index
);

VOID r_obj_removelistitems (
	_Inout_ PR_LIST list_node,
	_In_ ULONG_PTR start_pos,
	_In_ ULONG_PTR count
);

VOID r_obj_resizelist (
	_Inout_ PR_LIST list_node,
	_In_ ULONG_PTR new_capacity
);

VOID r_obj_setlistitem (
	_Inout_ PR_LIST list_node,
	_In_ ULONG_PTR index,
	_In_opt_ PVOID list_item
);

PR_HASHTABLE r_obj_createhashtable (
	_In_ ULONG_PTR entry_size,
	_In_ ULONG_PTR initial_capacity,
	_In_opt_ PR_OBJECT_CLEANUP_CALLBACK cleanup_callback
);

_Ret_maybenull_
PVOID r_obj_addhashtableitem (
	_Inout_ PR_HASHTABLE hashtable,
	_In_ ULONG_PTR hash_code,
	_In_opt_ LPCVOID entry
);

VOID r_obj_clearhashtable (
	_Inout_ PR_HASHTABLE hashtable
);

_Success_ (return)
BOOLEAN r_obj_enumhashtable (
	_In_ PR_HASHTABLE hashtable,
	_Out_opt_ PVOID_PTR entry_ptr,
	_Out_opt_ PULONG hash_code_ptr,
	_Inout_ PULONG_PTR enum_key
);

_Ret_maybenull_
PVOID r_obj_findhashtable (
	_In_ PR_HASHTABLE hashtable,
	_In_ ULONG_PTR hash_code
);

ULONG_PTR r_obj_gethashtablesize (
	_In_ PR_HASHTABLE hashtable
);

BOOLEAN r_obj_removehashtableitem (
	_Inout_ PR_HASHTABLE hashtable,
	_In_ ULONG_PTR hash_code
);

VOID r_obj_resizehashtable (
	_Inout_ PR_HASHTABLE hashtable,
	_In_ ULONG_PTR new_capacity
);

FORCEINLINE ULONG r_obj_validatehash (
	_In_ ULONG_PTR hash_code
)
{
	return hash_code & MAXLONG;
}

FORCEINLINE ULONG_PTR r_obj_indexfromhash (
	_In_ PR_HASHTABLE hashtable,
	_In_ ULONG hash_code
)
{
	return hash_code & (hashtable->allocated_buckets - 1);
}

PR_HASHTABLE r_obj_createhashtablepointer (
	_In_ ULONG_PTR initial_capacity
);

_Ret_maybenull_
PR_OBJECT_POINTER r_obj_addhashtablepointer (
	_Inout_ PR_HASHTABLE hashtable,
	_In_ ULONG_PTR hash_code,
	_In_opt_ PVOID value
);

_Success_ (return)
BOOLEAN r_obj_enumhashtablepointer (
	_In_ PR_HASHTABLE hashtable,
	_Out_opt_ PVOID_PTR entry_ptr,
	_Out_opt_ PULONG hash_code_ptr,
	_Inout_ PULONG_PTR enum_key
);

_Ret_maybenull_
PVOID r_obj_findhashtablepointer (
	_In_ PR_HASHTABLE hashtable,
	_In_ ULONG_PTR hash_code
);

PR_STRING r_format_string (
	_In_ _Printf_format_string_ LPCWSTR format,
	...
);

PR_STRING r_format_string_v (
	_In_ _Printf_format_string_ LPCWSTR format,
	_In_ va_list arg_ptr
);

_Success_ (SUCCEEDED (return))
HRESULT r_format_bytesize64 (
	_Out_writes_ (buffer_length) LPWSTR buffer,
	_In_ UINT buffer_length,
	_In_ ULONG64 bytes
);

_Ret_maybenull_
PR_STRING r_format_filetime (
	_In_ PFILETIME file_time,
	_In_ ULONG flags
);

_Ret_maybenull_
PR_STRING r_format_unixtime (
	_In_ LONG64 unixtime,
	_In_opt_ ULONG flags
);

#define PR_CALC_PERCENTVAL(percent, total_length) (((total_length) * (percent)) / 100)

FORCEINLINE LONG r_calc_clamp (
	_In_ LONG value,
	_In_ LONG min_value,
	_In_ LONG max_value
)
{
	if (value < min_value)
		value = min_value;

	if (value > max_value)
		value = max_value;

	return value;
}

FORCEINLINE VOID r_calc_filetime2largeinteger (
	_In_ PFILETIME file_time,
	_Out_ PLARGE_INTEGER out_buffer
)
{
	out_buffer->LowPart = file_time->dwLowDateTime;
	out_buffer->HighPart = file_time->dwHighDateTime;
}

FORCEINLINE LONG r_calc_kilobytes2bytes (
	_In_ LONG kilobytes
)
{
	return kilobytes * 1024L;
}

FORCEINLINE LONG64 r_calc_kilobytes2bytes64 (
	_In_ LONG64 kilobytes
)
{
	return kilobytes * 1024LL;
}

FORCEINLINE LONG r_calc_megabytes2bytes (
	_In_ LONG megabytes
)
{
	return megabytes * 1024L * 1024L;
}

FORCEINLINE LONG64 r_calc_megabytes2bytes64 (
	_In_ LONG64 megabytes
)
{
	return megabytes * 1024LL * 1024LL;
}

_Ret_maybenull_
FORCEINLINE PLARGE_INTEGER r_calc_millisecondstolargeinteger (
	_Out_ PLARGE_INTEGER timeout,
	_In_ ULONG milliseconds
)
{
	if (milliseconds == INFINITE)
	{
		timeout->QuadPart = LLONG_MIN;

		return NULL; // NULL means infinite
	}

	timeout->QuadPart = -Int32x32To64 (milliseconds, 10000);

	return timeout;
};

FORCEINLINE LONG r_calc_minutes2milliseconds (
	_In_ LONG minutes
)
{
	return minutes * 60L * 1000L;
}

FORCEINLINE LONG r_calc_multipledivide (
	_In_ LONG number,
	_In_ ULONG numerator,
	_In_ ULONG denominator
)
{
	LONG value;

	if (number >= 0)
	{
		value = (LONG)(((LONG64)number * (LONG64)numerator + denominator / 2) / (LONG64)denominator);
	}
	else
	{
		value = (LONG)(((LONG64)number * (LONG64)numerator - denominator / 2) / (LONG64)denominator);
	}

	return value;
}

FORCEINLINE LONG r_calc_rectheight (
	_In_ LPCRECT rect
)
{
	return rect->bottom - rect->top;
}

FORCEINLINE LONG r_calc_rectwidth (
	_In_ LPCRECT rect
)
{
	return rect->right - rect->left;
}

FORCEINLINE LONG r_calc_days2seconds (
	_In_ LONG days
)
{
	return days * 86400L;
}

FORCEINLINE USHORT r_byteswap_ushort (
	_In_ USHORT number
)
{
	return (number << 8) + (number >> 8);
}

FORCEINLINE ULONG r_byteswap_ulong (
	_In_ ULONG number
)
{
	return (number << 24) + ((number << 8) & 0xFF0000) + ((number >> 8) & 0xFF00) + (number >> 24);
}

HRESULT CALLBACK r_msg_callback (
	_In_ HWND hwnd,
	_In_ UINT msg,
	_In_ WPARAM wparam,
	_In_ LPARAM lparam,
	_In_opt_ LONG_PTR lpdata
);

BOOLEAN r_clipboard_set (
	_In_opt_ HWND hwnd,
	_In_ PR_STRINGREF string
);

typedef BOOLEAN (NTAPI *PR_FILE_ENUM_CALLBACK) (
	_In_ PR_STRING path,
	_In_ ULONG attributes,
	_In_ PLARGE_INTEGER creation_time,
	_In_ PLARGE_INTEGER lastwrite_time,
	_In_opt_ PVOID context
	);

_Success_ (NT_SUCCESS (return))
NTSTATUS r_fs_clearfile (
	_In_ HANDLE hfile
);

_Success_ (NT_SUCCESS (return))
NTSTATUS r_fs_createdirectory (
	_In_ PR_STRINGREF path
);

_Success_ (NT_SUCCESS (return))
NTSTATUS r_fs_createfile (
	_In_ PR_STRINGREF path,
	_In_ ULONG create_disposition,
	_In_ ACCESS_MASK desired_access,
	_In_opt_ ULONG share_access,
	_In_opt_ ULONG file_attributes,
	_In_opt_ ULONG create_option,
	_In_ BOOLEAN is_directory,
	_In_opt_ PLARGE_INTEGER allocation_size,
	_Out_ PHANDLE out_buffer
);

_Success_ (NT_SUCCESS (return))
NTSTATUS r_fs_copyfileatomic (
	_In_ PR_STRINGREF path_from,
	_In_ PR_STRINGREF path_to,
	_In_ ULONGLONG limit
);

_Success_ (NT_SUCCESS (return))
NTSTATUS r_fs_stagefile (
	_In_ PR_STRINGREF temp_base,
	_In_reads_bytes_ (length) PVOID buffer,
	_In_ ULONG_PTR length,
	_Out_ PHANDLE out_file
);

NTSTATUS r_fs_finishreplacement (
	_In_ HANDLE hfile,
	_In_ PR_STRINGREF path,
	_In_ NTSTATUS status
);

_Success_ (NT_SUCCESS (return))
NTSTATUS r_fs_writefileatomic (
	_In_ PR_STRINGREF path,
	_In_ PR_STRINGREF temp_base,
	_In_reads_bytes_ (length) PVOID buffer,
	_In_ ULONG_PTR length
);

_Success_ (NT_SUCCESS (return))
NTSTATUS r_fs_copyfile (
	_In_ PR_STRINGREF path_from,
	_In_ PR_STRINGREF path_to,
	_In_ BOOLEAN is_failifexists
);

_Success_ (NT_SUCCESS (return))
NTSTATUS r_fs_deletedirectory (
	_In_ PR_STRINGREF path,
	_In_ BOOLEAN is_recurse
);

NTSTATUS r_fs_deletefile (
	_In_opt_ PR_STRINGREF path,
	_In_opt_ HANDLE hfile
);

_Success_ (NT_SUCCESS (return))
NTSTATUS r_fs_dospathnametontpathname (
	_In_ PR_STRINGREF path,
	_Out_ PUNICODE_STRING out_buffer
);

_Success_ (NT_SUCCESS (return))
NTSTATUS r_fs_enumfiles (
	_In_ PR_STRINGREF path,
	_In_opt_ HANDLE hdirectory,
	_In_opt_ LPWSTR search_pattern,
	_In_ PR_FILE_ENUM_CALLBACK enum_callback,
	_In_opt_ PVOID context
);

_Success_ (return)
BOOLEAN r_fs_exists (
	_In_ PR_STRINGREF path
);

_Success_ (NT_SUCCESS (return))
NTSTATUS r_fs_flushfile (
	_In_ HANDLE hfile
);

_Success_ (NT_SUCCESS (return))
NTSTATUS r_fs_getattributes (
	_In_ PR_STRINGREF path,
	_Out_ PULONG out_buffer
);

_Success_ (NT_SUCCESS (return))
NTSTATUS r_fs_getsecurityinfo (
	_In_opt_ HANDLE hfile,
	_In_opt_ PR_STRINGREF path,
	_Out_ PSECURITY_DESCRIPTOR_PTR out_sd,
	_Out_opt_ PACL_PTR out_dacl
);

_Success_ (NT_SUCCESS (return))
NTSTATUS r_fs_getsize (
	_In_opt_ PR_STRINGREF path,
	_In_opt_ HANDLE hfile,
	_Out_ PLARGE_INTEGER out_buffer
);

_Success_ (NT_SUCCESS (return))
NTSTATUS r_fs_getsize2 (
	_In_opt_ PR_STRINGREF path,
	_In_opt_ HANDLE hfile,
	_Out_ PLONG64 out_buffer
);

_Success_ (NT_SUCCESS (return))
NTSTATUS r_fs_gettimestamp (
	_In_ HANDLE hfile,
	_Out_opt_ PFILETIME creation_time,
	_Out_opt_ PFILETIME access_time,
	_Out_opt_ PFILETIME write_time
);

_Success_ (return)
BOOLEAN r_fs_isdirectory (
	_In_ PR_STRINGREF path
);

_Success_ (NT_SUCCESS (return))
NTSTATUS r_fs_movefile (
	_In_ PR_STRINGREF path_from,
	_In_ PR_STRINGREF path_to,
	_In_ BOOLEAN is_failifexists
);

_Success_ (NT_SUCCESS (return))
NTSTATUS r_fs_openfile (
	_In_ PR_STRINGREF path,
	_In_ ACCESS_MASK desired_access,
	_In_opt_ ULONG share_access,
	_In_opt_ ULONG open_options,
	_In_ BOOLEAN is_directory,
	_Out_ PHANDLE out_buffer
);

_Success_ (NT_SUCCESS (return))
NTSTATUS r_fs_readfile (
	_In_ HANDLE hfile,
	_Out_writes_bytes_ (length) PVOID buffer,
	_In_ ULONG length,
	_Out_opt_ PULONG_PTR out_readed
);

_Success_ (NT_SUCCESS (return))
NTSTATUS r_fs_readbytes (
	_In_ HANDLE hfile,
	_Out_ PR_BYTE_PTR out_buffer
);

_Success_ (NT_SUCCESS (return))
NTSTATUS r_fs_setattributes (
	_In_opt_ HANDLE hfile,
	_In_opt_ PR_STRINGREF path,
	_In_ ULONG attributes
);

_Success_ (NT_SUCCESS (return))
NTSTATUS r_fs_setpos (
	_In_ HANDLE hfile,
	_In_ LONG64 new_pos
);

_Success_ (NT_SUCCESS (return))
NTSTATUS r_fs_setsize (
	_In_ HANDLE hfile,
	_In_ PLARGE_INTEGER new_size
);

_Success_ (NT_SUCCESS (return))
NTSTATUS r_fs_settimestamp (
	_In_ HANDLE hfile,
	_In_opt_ PFILETIME creation_time,
	_In_opt_ PFILETIME access_time,
	_In_opt_ PFILETIME write_time
);

_Success_ (NT_SUCCESS (return))
NTSTATUS r_fs_writefile (
	_In_ HANDLE hfile,
	_In_reads_bytes_ (length) PVOID buffer,
	_In_ ULONG length
);

PR_STRING r_path_compact (
	_In_ PR_STRINGREF path,
	_In_ ULONG length
);

BOOLEAN r_path_geticon (
	_In_ PR_STRINGREF path,
	_Out_opt_ PLONG out_icon_id,
	_Out_opt_ HICON_PTR out_hicon
);

_Ret_maybenull_
PR_STRING r_path_getbasedirectory (
	_In_ PR_STRINGREF path
);

LPWSTR r_path_getbasename (
	_In_ PR_STRINGREF path
);

PR_STRING r_path_getbasenamestring (
	_In_ PR_STRINGREF path
);

_Success_ (SUCCEEDED (return))
HRESULT r_path_getknownfolder (
	_In_ LPCGUID rfid,
	_In_ ULONG flags,
	_In_opt_ LPCWSTR append,
	_Out_ PR_STRING_PTR out_buffer
);

_Success_ (return)
BOOLEAN r_path_getpathinfo (
	_In_ PR_STRINGREF path,
	_Out_opt_ PR_STRINGREF directory,
	_Out_opt_ PR_STRINGREF basename
);

RTL_PATH_TYPE r_path_getnametype (
	_In_ PR_STRINGREF path
);

PR_STRING r_path_getrotatedpath (
	_In_ PR_STRING path,
	_In_ BOOLEAN is_fallback
);

_Success_ (NT_SUCCESS (return))
NTSTATUS r_path_rotatefile (
	_In_ PR_STRING path,
	_Outptr_opt_result_maybenull_ PR_STRING_PTR out_path
);

BOOLEAN r_path_hasrotatedfile (
	_In_ PR_STRING path
);

NTSTATUS r_path_deleterotatedfiles (
	_In_ PR_STRING path,
	_Outptr_result_maybenull_ PR_STRING_PTR out_failed
);

//
// Files in folders a user can change
//

BOOLEAN r_safepath_islink (
	_In_ HANDLE hfile
);

// the names of a file, 0 when they cannot be read
ULONG r_safepath_getlinkcount (
	_In_ HANDLE hfile
);

BOOLEAN r_safepath_islinkpath (
	_In_ PR_STRINGREF path
);

_Success_ (NT_SUCCESS (return))
NTSTATUS r_safepath_checkfolder (
	_In_ PR_STRING path,
	_In_ BOOLEAN is_create
);

_Success_ (NT_SUCCESS (return))
NTSTATUS r_safepath_openfile (
	_In_ PR_STRING path,
	_In_ ULONG create_disposition,
	_In_ ACCESS_MASK desired_access,
	_In_ ULONG create_option,
	_Out_ PHANDLE out_handle
);

_Success_ (NT_SUCCESS (return))
NTSTATUS r_safepath_deletefile (
	_In_ PR_STRING path
);

_Success_ (NT_SUCCESS (return))
NTSTATUS r_safepath_renamefile (
	_In_ PR_STRING path,
	_In_ LPCWSTR name
);

_Ret_maybenull_
PR_STRING r_safepath_getfolderid (
	_In_ PR_STRING path
);

_Success_ (NT_SUCCESS (return))
NTSTATUS r_path_makebackup (
	_In_ PR_STRING path,
	_In_ BOOLEAN is_removesourcefile
);

_Success_ (return)
BOOLEAN r_path_parsecommandlinefuzzy (
	_In_ PR_STRINGREF args,
	_Out_ PR_STRINGREF out_path,
	_Out_opt_ PR_STRINGREF out_command_line,
	_Out_opt_ PR_STRING_PTR out_full_file_name
);

_Ret_maybenull_
PR_STRING r_path_resolvedeviceprefix (
	_In_ PR_STRINGREF path
);

_Ret_maybenull_
PR_STRING r_path_resolvedeviceprefix_workaround (
	_In_ PR_STRINGREF path
);

_Ret_maybenull_
PR_STRING r_path_resolvenetworkprefix (
	_In_ PR_STRINGREF path
);

PR_STRING r_path_dospathfromnt (
	_In_ PR_STRINGREF path
);

_Ret_maybenull_
PR_STRING r_path_getlinktarget (
	_In_ PR_STRINGREF path
);

_Success_ (NT_SUCCESS (return))
NTSTATUS r_path_ntpathfromdos (
	_In_ PR_STRINGREF path,
	_In_ BOOLEAN is_lowercase,
	_In_ BOOLEAN is_followlink,
	_Out_ PR_STRING_PTR out_buffer
);

_Success_ (NT_SUCCESS (return))
NTSTATUS r_path_search (
	_In_opt_ PR_STRINGREF path,
	_In_ PR_STRINGREF filename,
	_In_opt_ LPWSTR extension,
	_Out_ PR_STRING_PTR out_buffer
);

_Ret_maybenull_
PR_STRING r_locale_getinfo (
	_In_ LCID locale,
	_In_ LCTYPE locale_type
);

NTSTATUS r_locale_getlcid (
	_In_ BOOLEAN is_userprofile,
	_Out_ PLCID out_buffer
);

_Success_ (SUCCEEDED (return))
HRESULT r_shell_showfile (
	_In_ PR_STRINGREF path
);

// needs COM on the calling thread
_Success_ (SUCCEEDED (return))
HRESULT r_shell_executeunelevated (
	_In_ LPCWSTR file,
	_In_opt_ LPCWSTR parameters
);

// as the signed-in user, on a thread of its own: elevated, the start goes over COM to the shell of
// the desktop without a time limit
VOID r_shell_opendefault (
	_In_ LPCWSTR path
);

// like r_shell_opendefault, but on the calling thread; sets up COM itself when it is missing
VOID r_shell_opendefaultwait (
	_In_ LPCWSTR path
);

FORCEINLINE BOOLEAN r_obj_isbyteempty2_fn (
	_In_ PR_BYTEREF string
)
{
	return (string->length == 0 || string->buffer == NULL || string->buffer[0] == ANSI_NULL);
}

FORCEINLINE BOOLEAN r_str_isempty_fn (
	_In_opt_ LPCWSTR string
)
{
	return (string == NULL || string[0] == UNICODE_NULL);
}

#define r_obj_isbyteempty2(string) \
	r_obj_isbyteempty2_fn ((PR_BYTEREF)(string))

#define r_str_isempty(string) \
	r_str_isempty_fn ((LPCWSTR)(string))

#define r_str_isempty2(string) \
	((string)[0] == UNICODE_NULL)

VOID r_str_append (
	_Inout_updates_z_ (buffer_length) LPWSTR buffer,
	_In_ _In_range_ (1, PR_SIZE_MAX_STRING_LENGTH) ULONG_PTR buffer_length,
	_In_ LPCWSTR string
);

VOID r_str_appendformat (
	_Inout_updates_z_ (buffer_length) LPWSTR buffer,
	_In_ _In_range_ (1, PR_SIZE_MAX_STRING_LENGTH) ULONG_PTR buffer_length,
	_In_ _Printf_format_string_ LPCWSTR format,
	...
);

LONG r_str_compare (
	_In_ LPCWSTR string1,
	_In_ LPCWSTR string2,
	_In_ BOOLEAN is_ignorecase
);

VOID r_str_copy (
	_Out_writes_z_ (buffer_length) LPWSTR buffer,
	_In_ _In_range_ (1, PR_SIZE_MAX_STRING_LENGTH) ULONG_PTR buffer_length,
	_In_ LPCWSTR string
);

VOID r_str_copystring (
	_Out_writes_z_ (buffer_length) LPWSTR buffer,
	_In_ _In_range_ (1, PR_SIZE_MAX_STRING_LENGTH) ULONG_PTR buffer_length,
	_In_ PR_STRINGREF string
);

_Success_ (NT_SUCCESS (return))
NTSTATUS r_str_environmentexpandstring (
	_In_opt_ PVOID environment,
	_In_ PR_STRINGREF name,
	_Out_ PR_STRING_PTR out_buffer
);

PR_STRING r_str_environmentunexpandstring (
	_In_ PR_STRINGREF path
);

_Success_ (return != SIZE_MAX)
ULONG_PTR r_str_findchar (
	_In_ PR_STRINGREF string,
	_In_ WCHAR character,
	_In_ BOOLEAN is_ignorecase
);

_Success_ (return != SIZE_MAX)
ULONG_PTR r_str_findlastchar (
	_In_ PR_STRINGREF string,
	_In_ WCHAR character,
	_In_ BOOLEAN is_ignorecase
);

_Success_ (return != SIZE_MAX)
ULONG_PTR r_str_findstring (
	_In_ PR_STRINGREF string,
	_In_ PR_STRINGREF sub_string,
	_In_ BOOLEAN is_ignorecase
);

_Success_ (NT_SUCCESS (return))
NTSTATUS r_str_fromguid (
	_In_ LPCGUID guid,
	_In_ BOOLEAN is_uppercase,
	_Out_ PR_STRING_PTR out_buffer
);

PR_STRING r_str_fromhex (
	_In_reads_bytes_ (length) PUCHAR buffer,
	_In_ ULONG_PTR length,
	_In_ BOOLEAN is_uppercase
);

_Success_ (NT_SUCCESS (return))
NTSTATUS r_str_fromsid (
	_In_ PSID sid,
	_Out_ PR_STRING_PTR out_buffer
);

ULONG r_str_gethash (
	_In_ LPCWSTR string,
	_In_ BOOLEAN is_ignorecase
);

ULONG r_str_gethash2 (
	_In_ PR_STRINGREF string,
	_In_ BOOLEAN is_ignorecase
);

ULONG_PTR r_str_getbytelength (
	_In_ LPCSTR string
);

ULONG_PTR r_str_getbytelength_ex (
	_In_reads_or_z_ (max_length) LPCSTR string,
	_In_ _In_range_ (<= , PR_SIZE_MAX_STRING_LENGTH) ULONG_PTR max_length
);

BOOLEAN r_str_isequal (
	_In_ PR_STRINGREF string1,
	_In_ PR_STRINGREF string2,
	_In_ BOOLEAN is_ignorecase
);

BOOLEAN r_str_isequal2 (
	_In_ PR_STRINGREF string1,
	_In_ LPWSTR string2,
	_In_ BOOLEAN is_ignorecase
);

BOOLEAN r_str_isnumeric (
	_In_ PR_STRINGREF string
);

BOOLEAN r_str_isstringformat (
	_In_opt_ LPCWSTR format,
	_In_ ULONG count
);

BOOLEAN r_str_isformatlike (
	_In_opt_ LPCWSTR format,
	_In_ LPCWSTR reference
);

BOOLEAN r_str_isstartswith (
	_In_ PR_STRINGREF string,
	_In_ PR_STRINGREF prefix,
	_In_ BOOLEAN is_ignorecase
);

BOOLEAN r_str_isendsswith (
	_In_ PR_STRINGREF string,
	_In_ PR_STRINGREF suffix,
	_In_ BOOLEAN is_ignorecase
);

VOID r_str_printf (
	_Out_writes_z_ (buffer_length) LPWSTR buffer,
	_In_ _In_range_ (1, PR_SIZE_MAX_STRING_LENGTH) ULONG_PTR buffer_length,
	_In_ _Printf_format_string_ LPCWSTR format,
	...
);

VOID r_str_printf_v (
	_Out_writes_z_ (buffer_length) LPWSTR buffer,
	_In_ _In_range_ (1, PR_SIZE_MAX_STRING_LENGTH) ULONG_PTR buffer_length,
	_In_ _Printf_format_string_ LPCWSTR format,
	_In_ va_list arg_ptr
);

VOID r_str_replacechar (
	_Inout_ PR_STRINGREF string,
	_In_ WCHAR char_from,
	_In_ WCHAR char_to
);

BOOLEAN r_str_splitatchar (
	_In_ PR_STRINGREF string,
	_In_ WCHAR separator,
	_Out_ PR_STRINGREF first_part,
	_Out_ PR_STRINGREF second_part
);

BOOLEAN r_str_splitatlastchar (
	_In_ PR_STRINGREF string,
	_In_ WCHAR separator,
	_Out_ PR_STRINGREF first_part,
	_Out_ PR_STRINGREF second_part
);

_Ret_maybenull_
PR_BYTE r_str_tosid (
	_In_ PR_STRING sid_string
);

BOOLEAN r_str_toboolean (
	_In_ PR_STRINGREF string
);

_Success_ (return != 0)
LONG r_str_tolong (
	_In_ PR_STRINGREF string
);

_Success_ (return != 0)
LONG64 r_str_tolong64 (
	_In_ PR_STRINGREF string
);

_Success_ (return != 0)
ULONG r_str_toulong (
	_In_ PR_STRINGREF string
);

_Success_ (return != 0)
ULONG64 r_str_toulong64 (
	_In_ PR_STRINGREF string
);

_Success_ (return)
BOOLEAN r_str_tointeger64 (
	_In_ PR_STRINGREF string,
	_In_opt_ ULONG base,
	_Out_opt_ PULONG new_base_ptr,
	_Out_ PLONG64 integer_ptr
);

BOOLEAN r_str_touinteger64 (
	_In_ PR_STRINGREF string,
	_In_ ULONG base,
	_Out_ PULONG64 integer_ptr
);

VOID r_str_tolower (
	_Inout_ PR_STRINGREF string
);

VOID r_str_toupper (
	_Inout_ PR_STRINGREF string
);

VOID r_str_trimstring (
	_Inout_ PR_STRINGREF string,
	_In_ PR_STRINGREF charset,
	_In_opt_ ULONG flags
);

_Success_ (NT_SUCCESS (return))
NTSTATUS r_str_multibyte2unicode (
	_In_ PR_BYTEREF string,
	_Out_ PR_STRING_PTR out_buffer
);

_Success_ (NT_SUCCESS (return))
NTSTATUS r_str_utf8toutf16 (
	_In_ PR_BYTEREF string,
	_Out_ PR_STRING_PTR out_buffer
);

_Success_ (NT_SUCCESS (return))
NTSTATUS r_str_utf16toutf8 (
	_In_ PR_STRINGREF string,
	_Out_ PR_BYTE_PTR out_buffer
);

VOID r_str_setlength_ex (
	_Inout_ PR_STRINGREF string,
	_In_ ULONG_PTR new_length,
	_In_ ULONG_PTR allocated_length
);

ULONG64 r_str_versiontoulong64 (
	_In_ PR_STRINGREF version
);

LONG r_str_versioncompare (
	_In_ PR_STRINGREF v1,
	_In_ PR_STRINGREF v2
);

ULONG r_str_x65599 (
	_In_ PR_STRINGREF string,
	_In_ BOOLEAN is_ignorecase
);

FORCEINLINE LONG r_str_compare_logical (
	_In_ LPCWSTR string1,
	_In_ LPCWSTR string2
)
{
	return StrCmpLogicalW (string1, string2);
}

FORCEINLINE VOID r_str_fromlong (
	_Out_writes_ (buffer_size) LPWSTR buffer,
	_In_ ULONG_PTR buffer_size,
	_In_ LONG value
)
{
	r_str_printf (buffer, buffer_size, L"%" TEXT (PR_LONG), value);
}

FORCEINLINE VOID r_str_fromlong64 (
	_Out_writes_ (buffer_size) LPWSTR buffer,
	_In_ ULONG_PTR buffer_size,
	_In_ LONG64 value
)
{
	r_str_printf (buffer, buffer_size, L"%" TEXT (PR_LONG64), value);
}

FORCEINLINE VOID r_str_fromulong (
	_Out_writes_ (buffer_size) LPWSTR buffer,
	_In_ ULONG_PTR buffer_size,
	_In_ ULONG value
)
{
	r_str_printf (buffer, buffer_size, L"%" TEXT (PR_ULONG), value);
}

FORCEINLINE BOOLEAN r_str_isdigit (
	_In_ WCHAR chr
)
{
	return (USHORT)(chr - '0') < 10;
}

FORCEINLINE BOOLEAN r_str_isnullterminated (
	_In_ PR_STRINGREF string
)
{
	return (string->buffer[r_str_getlength2 (string)] == UNICODE_NULL);
}

FORCEINLINE BOOLEAN r_str_isendsswith2 (
	_In_ PR_STRINGREF string,
	_In_ LPWSTR suffix,
	_In_ BOOLEAN is_ignorecase
)
{
	R_STRINGREF sr;

	r_obj_initializestringref (&sr, suffix);

	return r_str_isendsswith (string, &sr, is_ignorecase);
}

FORCEINLINE BOOLEAN r_str_isstartswith2 (
	_In_ PR_STRINGREF string,
	_In_ LPWSTR prefix,
	_In_ BOOLEAN is_ignorecase
)
{
	R_STRINGREF sr;

	r_obj_initializestringref (&sr, prefix);

	return r_str_isstartswith (string, &sr, is_ignorecase);
}

FORCEINLINE WCHAR r_str_lower (
	_In_ WCHAR str
)
{
	return RtlDowncaseUnicodeChar (str);
}

FORCEINLINE VOID r_str_setlength (
	_Inout_ PR_STRINGREF string,
	_In_ ULONG_PTR new_length
)
{
	r_str_setlength_ex (string, new_length, string->length);
}

FORCEINLINE VOID r_str_skiplength (
	_Inout_ PR_STRINGREF string,
	_In_ ULONG_PTR length
)
{
	assert (!(length & 0x01));

	string->buffer = (LPWSTR)PTR_ADD_OFFSET (string->buffer, length);
	string->length -= length;
}

FORCEINLINE VOID r_str_trimstring2 (
	_Inout_ PR_STRINGREF string,
	_In_ LPWSTR charset,
	_In_opt_ ULONG flags
)
{
	R_STRINGREF sr;

	r_obj_initializestringref (&sr, charset);

	r_str_trimstring (string, &sr, flags);
}

FORCEINLINE WCHAR r_str_upper (
	_In_ WCHAR str
)
{
	return RtlUpcaseUnicodeChar (str);
}

FORCEINLINE VOID r_str_writenullterminator (
	_In_ PR_STRINGREF string
)
{
	assert (!(string->length & 0x01));

	*(LPWSTR)PTR_ADD_OFFSET (string->buffer, string->length) = UNICODE_NULL;
}

FORCEINLINE VOID r_str_trimtonullterminator (
	_In_ PR_STRINGREF string
)
{
	string->length = r_str_getlength_ex (string->buffer, r_str_getlength2 (string) + 1) * sizeof (WCHAR);

	r_str_writenullterminator (string);
}

_Success_ (NT_SUCCESS (return))
NTSTATUS r_sys_formatmessage (
	_In_ ULONG error_code,
	_In_ PVOID hinst,
	_In_opt_ ULONG lang_id,
	_Out_ PR_STRING_PTR out_buffer
);

PR_TOKEN_ATTRIBUTES r_sys_getcurrenttoken ();

_Success_ (NT_SUCCESS (return))
NTSTATUS r_sys_getenvironmentvariable (
	_In_opt_ PVOID environment,
	_In_ PR_STRINGREF name_sr,
	_Out_ PR_STRING_PTR out_buffer
);

_Ret_maybenull_
PR_STRING r_sys_getkernelfilename (
	_In_ BOOLEAN is_ntpathtodos
);

_Success_ (NT_SUCCESS (return))
NTSTATUS r_sys_getmodulehandle (
	_In_ LPWSTR lib_name,
	_Out_ PVOID_PTR out_buffer
);

VOID r_sys_getsystemroot (
	_Out_ PR_STRINGREF path
);

PR_STRING r_sys_getsystemdirectory ();

BOOLEAN r_sys_getopt (
	_In_ LPCWSTR args,
	_In_ LPWSTR name,
	_Outptr_opt_result_maybenull_ PR_STRING_PTR out_value
);

_Success_ (NT_SUCCESS (return))
NTSTATUS r_sys_getservicesid (
	_In_ LPWSTR name,
	_Out_ PR_BYTE_PTR out_buffer
);

ULONG64 r_sys_gettickcount64 ();

_Success_ (NT_SUCCESS (return))
NTSTATUS r_sys_getusername (
	_In_ PSID sid,
	_In_ BOOLEAN is_withdomain,
	_Out_ PR_STRING_PTR out_buffer
);

ULONG r_sys_getwindowsversion ();

BOOLEAN r_sys_isprocessimmersive (
	_In_ HANDLE hprocess
);

_Success_ (NT_SUCCESS (return))
NTSTATUS r_sys_decompressbuffer (
	_In_ USHORT format,
	_In_ PR_BYTEREF buffer,
	_Out_ PR_BYTE_PTR out_buffer
);

NTSTATUS r_sys_doserrortontstatus (
	_In_ ULONG error_code
);

_Ret_maybenull_
FORCEINLINE PSYSTEM_PROCESS_INFORMATION r_sys_getnextprocess (
	_In_ PSYSTEM_PROCESS_INFORMATION process
)
{
	if (!process->NextEntryOffset)
		return NULL;

	return (PSYSTEM_PROCESS_INFORMATION)PTR_ADD_OFFSET (process, process->NextEntryOffset);
}

#define PR_FIRST_PROCESS(buffer) ((PSYSTEM_PROCESS_INFORMATION)(buffer))
#define PR_NEXT_PROCESS(buffer) \
	r_sys_getnextprocess ((PSYSTEM_PROCESS_INFORMATION)(buffer))

_Success_ (NT_SUCCESS (return))
NTSTATUS r_sys_enumprocesses (
	_Out_ PSYSTEM_PROCESS_INFORMATION_PTR out_buffer
);

_Ret_maybenull_
PVOID r_sys_getprocaddress (
	_In_ PVOID hinst,
	_In_opt_ LPSTR name,
	_In_opt_ ULONG ordinal
);

_Success_ (NT_SUCCESS (return))
NTSTATUS r_sys_getprocessimagepathbyid (
	_In_ HANDLE hprocess_id,
	_In_ BOOLEAN is_ntpathtodos,
	_Out_ PR_STRING_PTR out_buffer
);

_Success_ (SUCCEEDED (return))
HRESULT r_sys_loadicon (
	_In_opt_ PVOID hinst,
	_In_ LPCWSTR icon_name,
	_In_ LONG icon_size,
	_Out_ HICON_PTR out_buffer
);

_Ret_maybenull_
HICON r_sys_loadsharedicon (
	_In_opt_ PVOID hinst,
	_In_ LPWSTR icon_name,
	_In_ LONG icon_size
);

_Success_ (NT_SUCCESS (return))
NTSTATUS r_sys_loadlibraryasresource (
	_In_ PR_STRINGREF lib_name,
	_Out_ PVOID_PTR out_buffer
);

_Success_ (NT_SUCCESS (return))
NTSTATUS r_sys_loadlibrary (
	_In_ PR_STRINGREF lib_name,
	_In_opt_ ULONG lib_flags,
	_Out_ PVOID_PTR out_buffer
);

_Success_ (NT_SUCCESS (return))
NTSTATUS r_sys_loadlibrarytype (
	_In_ R_ERROR_TYPE type,
	_Out_ PVOID_PTR out_buffer
);

_Success_ (NT_SUCCESS (return))
NTSTATUS r_sys_openprocess (
	_In_opt_ HANDLE process_id,
	_In_ ACCESS_MASK desired_access,
	_Out_ PHANDLE out_buffer
);

_Success_ (NT_SUCCESS (return))
NTSTATUS r_sys_queryprocessstring (
	_In_ HANDLE process_handle,
	_In_ PROCESSINFOCLASS info_class,
	_Out_ PR_STRING_PTR out_buffer
);

_Success_ (SUCCEEDED (return))
HRESULT r_sys_registerrestart (
	_In_ BOOLEAN is_register
);

_Success_ (return == STATUS_SUCCESS)
NTSTATUS r_sys_runasadmin (
	_In_ LPCWSTR file_name,
	_In_opt_ LPCWSTR command_line,
	_In_opt_ LPCWSTR directory
);

_Success_ (return == STATUS_SUCCESS)
NTSTATUS r_sys_runasadminandwait (
	_In_ LPCWSTR file_name,
	_In_opt_ LPCWSTR command_line,
	_In_opt_ LPCWSTR directory,
	_Out_ PULONG exit_code
);

NTSTATUS NTAPI r_sys_basethreadstart (
	_In_ PVOID arglist
);

_Success_ (NT_SUCCESS (return))
NTSTATUS r_sys_freelibrary (
	_In_ PVOID dll_handle
);

PR_FREE_LIST r_sys_getthreadfreelist ();

_Success_ (NT_SUCCESS (return))
NTSTATUS r_sys_createthread (
	_Out_opt_ PHANDLE thread_handle,
	_In_ HANDLE hprocess,
	_In_ PUSER_THREAD_START_ROUTINE base_address,
	_In_opt_ PVOID arglist,
	_In_opt_ PR_ENVIRONMENT environment,
	_In_opt_ LPCWSTR thread_name
);

_Ret_maybenull_
PR_STRING r_sys_querytaginformation (
	_In_ HANDLE hprocess,
	_In_ LPCVOID tag
);

_Success_ (NT_SUCCESS (return))
NTSTATUS r_sys_querytokeninformation (
	_In_ HANDLE token_handle,
	_In_ TOKEN_INFORMATION_CLASS token_class,
	_Out_ PVOID_PTR token_info
);

_Success_ (NT_SUCCESS (return))
NTSTATUS r_sys_queryprocessenvironment (
	_In_ HANDLE process_handle,
	_Out_ PR_ENVIRONMENT environment
);

_Success_ (NT_SUCCESS (return))
NTSTATUS r_sys_querythreadenvironment (
	_In_ HANDLE thread_handle,
	_Out_ PR_ENVIRONMENT environment
);

_Success_ (NT_SUCCESS (return))
NTSTATUS r_sys_setprocessprivilege (
	_In_ HANDLE process_handle,
	_In_reads_ (count) PULONG privileges,
	_In_ ULONG count,
	_In_ BOOLEAN is_enable
);

_Success_ (NT_SUCCESS (return))
NTSTATUS r_sys_setprocessenvironment (
	_In_ HANDLE process_handle,
	_In_ PR_ENVIRONMENT new_environment
);

_Success_ (NT_SUCCESS (return))
NTSTATUS r_sys_setthreadenvironment (
	_In_ HANDLE thread_handle,
	_In_ PR_ENVIRONMENT new_environment
);

_Success_ (NT_SUCCESS (return))
NTSTATUS r_sys_setthreadname (
	_In_ HANDLE thread_handle,
	_In_ LPCWSTR thread_name
);

_Success_ (NT_SUCCESS (return))
NTSTATUS r_sys_sleep (
	_In_ ULONG milliseconds
);

NTSTATUS r_sys_waitformultipleobjects (
	_In_ ULONG count,
	_In_reads_ (count) PVOID_PTR hevents,
	_In_ ULONG milliseconds,
	_In_ BOOLEAN is_waitall
);

NTSTATUS r_sys_waitforsingleobject (
	_In_ HANDLE hevent,
	_In_ ULONG milliseconds
);

FORCEINLINE PVOID r_sys_getimagebase ()
{
	return NtCurrentPeb ()->ImageBaseAddress;
}

FORCEINLINE LPWSTR r_sys_getimagepath ()
{
	return NtCurrentPeb ()->ProcessParameters->ImagePathName.Buffer;
}

FORCEINLINE LPWSTR r_sys_getcommandline ()
{
	return NtCurrentPeb ()->ProcessParameters->CommandLine.Buffer;
}

FORCEINLINE LPWSTR r_sys_getcurrentdirectory ()
{
	return NtCurrentPeb ()->ProcessParameters->CurrentDirectory.DosPath.Buffer;
}

FORCEINLINE BOOLEAN r_sys_iselevated ()
{
	return !!r_sys_getcurrenttoken ()->is_elevated;
}

FORCEINLINE BOOLEAN r_sys_isosversiongreaterorequal (
	_In_ ULONG version
)
{
	return r_sys_getwindowsversion () >= version;
}

FORCEINLINE BOOLEAN r_sys_isosversionlower (
	_In_ ULONG version
)
{
	return r_sys_getwindowsversion () < version;
}

_Success_ (NT_SUCCESS (return))
FORCEINLINE NTSTATUS r_sys_loadlibrary2 (
	_In_ LPWSTR lib_name,
	_In_opt_ ULONG lib_flags,
	_Out_ PVOID_PTR out_buffer
)
{
	R_STRINGREF sr;

	r_obj_initializestringref (&sr, lib_name);

	return r_sys_loadlibrary (&sr, lib_flags, out_buffer);
}

FORCEINLINE VOID r_sys_setenvironment (
	_Out_ PR_ENVIRONMENT environment,
	_In_ KPRIORITY base_priority,
	_In_ ULONG io_priority,
	_In_ ULONG page_priority
)
{
	RtlZeroMemory (environment, sizeof (R_ENVIRONMENT));

	environment->base_priority = base_priority;
	environment->io_priority = io_priority;
	environment->page_priority = page_priority;
}

_Success_ (NT_SUCCESS (return))
FORCEINLINE NTSTATUS r_sys_setthreadexecutionstate (
	_In_ EXECUTION_STATE new_flag
)
{
	EXECUTION_STATE old_flag;

	return NtSetThreadExecutionState (new_flag, &old_flag);
}

LONG64 r_unixtime_now ();

// also due when last lies in the future (clock set back); never due for a period of 0 or less
BOOLEAN r_unixtime_isperiodelapsed (
	_In_ LONG64 last,
	_In_ LONG64 now,
	_In_ LONG64 period_seconds
);

LONG64 r_unixtime_from_filetime (
	_In_ const PFILETIME file_time
);

LONG64 r_unixtime_from_systemtime (
	_In_ const LPSYSTEMTIME system_time
);

VOID r_unixtime_to_filetime (
	_In_ LONG64 unixtime,
	_Out_ PFILETIME file_time
);

VOID r_unixtime_to_systemtime (
	_In_ LONG64 unixtime,
	_Out_ PSYSTEMTIME system_time
);

VOID r_unixtime_to_localsystemtime (
	_In_ LONG64 unixtime,
	_Out_ PSYSTEMTIME system_time
);

LONG64 r_unixtime_from_localsystemtime (
	_In_ const LPSYSTEMTIME system_time
);

FORCEINLINE LONG64 r_unixtime_from_largeinteger (
	_In_ const PLARGE_INTEGER large_integer
)
{
	return (large_integer->QuadPart - 116444736000000000LL) / 10000000LL;
}

typedef struct _R_DC_BUFFER
{
	HDC hdc_target;
	HDC hdc_buffer;
	HBITMAP hbitmap;
	HGDIOBJ hold_bitmap;
	RECT rect;
} R_DC_BUFFER, *PR_DC_BUFFER;

// the buffer is not cleared; its point 0,0 lands on rect.left, rect.top
_Ret_maybenull_
HDC r_dc_beginbuffer (
	_Out_ PR_DC_BUFFER buffer,
	_In_ HDC hdc,
	_In_ LPCRECT rect
);

_Ret_maybenull_
HICON r_dc_bitmaptoicon (
	_In_ HBITMAP hbitmap,
	_In_ LONG width,
	_In_ LONG height
);

VOID r_dc_clearfontcache ();

_Ret_maybenull_
HBITMAP r_dc_createbitmap (
	_In_opt_ HDC hdc,
	_In_ LONG width,
	_In_ LONG height,
	_Out_ _When_ (return != NULL, _Notnull_) PVOID_PTR bits
);

VOID r_dc_drawtext (
	_In_opt_ HTHEME htheme,
	_In_ HDC hdc,
	_In_ PR_STRINGREF string,
	_Inout_ LPRECT rect,
	_In_ INT part_id,
	_In_ INT state_id,
	_In_ UINT flags,
	_In_opt_ COLORREF clr_text
);

BOOLEAN r_dc_drawwindow (
	_In_ HDC hdc,
	_In_ HWND hwnd
);

// does nothing when r_dc_beginbuffer returned NULL
VOID r_dc_endbuffer (
	_Inout_ PR_DC_BUFFER buffer
);

BOOLEAN r_dc_fillrect (
	_In_ HDC hdc,
	_In_ LPCRECT rect,
	_In_ COLORREF clr
);

_Ret_maybenull_
HGDIOBJ r_dc_fixfont (
	_In_ HDC hdc,
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id
);

BOOLEAN r_dc_framerect (
	_In_ HDC hdc,
	_In_ LPCRECT rect,
	_In_ COLORREF clr
);

// the caller neither deletes the font nor keeps it past the current message
_Ret_maybenull_
HFONT r_dc_getcachedfont (
	_In_ const LOGFONTW *lf
);

_Success_ (return != 0)
COLORREF r_dc_getcoloraccent ();

COLORREF r_dc_getcolorbrightness (
	_In_ COLORREF clr
);

COLORREF r_dc_getcolorshade (
	_In_ COLORREF clr,
	_In_ ULONG percent
);

BOOLEAN r_dc_getdefaultfont (
	_Inout_ PLOGFONT logfont,
	_In_ LONG dpi_value,
	_In_ BOOLEAN is_forced
);

LONG r_dc_getdpivalue (
	_In_opt_ HWND hwnd,
	_In_opt_ LPCRECT rect
);

_Success_ (return != 0)
LONG r_dc_getfontwidth (
	_In_ HDC hdc,
	_In_ PR_STRINGREF string,
	_Out_opt_ PSIZE out_buffer
);

VOID r_dc_getsizedpivalue (
	_Inout_ PR_SIZE size,
	_In_ LONG dpi_value,
	_In_ BOOLEAN is_unpack
);

LONG r_dc_getsystemmetrics (
	_In_ LONG index,
	_In_opt_ LONG dpi_value
);

_Success_ (return)
BOOLEAN r_dc_getsystemparametersinfo (
	_In_ UINT action,
	_In_ UINT param1,
	_Pre_maybenull_ _Post_valid_ PVOID param2,
	_In_opt_ LONG dpi_value
);

LONG r_dc_gettaskbardpi ();

LONG r_dc_getwindowdpi (
	_In_ HWND hwnd
);

_Ret_maybenull_
HTHEME r_dc_openthemedata (
	_In_opt_ HWND hwnd,
	_In_ PCWSTR class_list,
	_In_opt_ LONG dpi_value
);

// percent is the share of clr2
COLORREF r_dc_mixcolor (
	_In_ COLORREF clr1,
	_In_ COLORREF clr2,
	_In_ ULONG percent
);

BOOLEAN r_dc_initgdiplus ();

extern R_GDIP r_gdip;

#define R_ARGB(clr) (0xFF000000UL | ((ULONG)GetRValue (clr) << 16) | ((ULONG)GetGValue (clr) << 8) | (ULONG)GetBValue (clr))

// radius in device pixels, 0 = square corners
VOID r_dc_fillroundrect (
	_In_ HDC hdc,
	_In_ LPCRECT rect,
	_In_ LONG radius,
	_In_ COLORREF fill_clr,
	_In_ COLORREF border_clr
);

#define WND_BACKGROUND_CLR RGB(0x2A, 0x2A, 0x2A)
#define WND_BACKGROUND2_CLR RGB(0x40, 0x40, 0x40)
#define WND_BUTTON_CLR RGB(0x24, 0x24, 0x24)
#define WND_HIGHLIGHT_CLR RGB(0x80, 0x80, 0x80)
#define WND_HOT_CLR RGB(0x50, 0x50, 0x50)
#define WND_MENUHOT_CLR RGB(0x3D, 0x3D, 0x3D)
#define WND_ACCENT_CLR r_theme_getcoloraccent () // COLOR_HIGHLIGHT in high contrast
#define WND_TEXT_CLR RGB(0xFF, 0xFF, 0xFF)
#define WND_GRAYTEXT_CLR RGB(0x50, 0x50, 0x50)
#define WND_BUTTONGRAYTEXT_CLR RGB(0x7A, 0x7A, 0x7A)

// FALSE in high contrast, whatever is chosen (r_theme_isdarkselected)
BOOLEAN r_theme_isenabled ();

BOOLEAN r_theme_ishighcontrast ();

VOID r_theme_invalidatehighcontrast ();

BOOLEAN r_theme_isdarkselected ();

COLORREF r_theme_getcoloraccent ();

FORCEINLINE HRESULT r_theme_setdarkmode (
	_In_ HWND hwnd,
	_In_ BOOLEAN is_enable
)
{
	return SetWindowTheme (hwnd, is_enable ? L"DarkMode_Explorer" : L"Explorer", NULL);
}

FORCEINLINE LONG r_dc_fontsizetoheight (
	_In_ LONG size,
	_In_ LONG dpi_value
)
{
	return -r_calc_multipledivide (size, dpi_value, 72);
}

FORCEINLINE LONG r_dc_fontheighttosize (
	_In_ LONG height,
	_In_ LONG dpi_value
)
{
	return r_calc_multipledivide (-height, 72, dpi_value);
}

FORCEINLINE LONG r_dc_getdpi (
	_In_ LONG number,
	_In_ LONG dpi_value
)
{
	return r_calc_multipledivide (number, dpi_value, USER_DEFAULT_SCREEN_DPI);
}

FORCEINLINE LONG r_dc_getmonitordpi (
	_In_ LPCRECT rect
)
{
	return r_dc_getdpivalue (NULL, rect);
}

_Success_ (SUCCEEDED (return))
HRESULT r_filedialog_initialize (
	_Out_ PR_FILE_DIALOG file_dialog,
	_In_ ULONG flags
);

VOID r_filedialog_destroy (
	_In_ PR_FILE_DIALOG file_dialog
);

_Success_ (SUCCEEDED (return))
HRESULT r_filedialog_getpath (
	_In_ PR_FILE_DIALOG file_dialog,
	_Out_ PR_STRING_PTR out_buffer
);

_Success_ (SUCCEEDED (return))
HRESULT r_filedialog_show (
	_In_opt_ HWND hwnd,
	_In_ PR_FILE_DIALOG file_dialog
);

_Success_ (SUCCEEDED (return))
HRESULT r_filedialog_setfilter (
	_Inout_ PR_FILE_DIALOG file_dialog,
	_In_ LPCOMDLG_FILTERSPEC filters,
	_In_ ULONG count
);

VOID r_filedialog_setpath (
	_Inout_ PR_FILE_DIALOG file_dialog,
	_In_ LPCWSTR path
);

VOID r_layout_initializemanager (
	_Out_ PR_LAYOUT_MANAGER layout_manager,
	_In_ HWND hwnd
);

VOID r_layout_destroymanager (
	_Inout_ PR_LAYOUT_MANAGER layout_manager
);

_Ret_maybenull_
PR_LAYOUT_ITEM r_layout_additem (
	_Inout_ PR_LAYOUT_MANAGER layout_manager,
	_In_ PR_LAYOUT_ITEM parent_item,
	_In_ HWND hwnd,
	_In_ ULONG flags
);

VOID r_layout_enumcontrols (
	_Inout_ PR_LAYOUT_MANAGER layout_manager,
	_In_ PR_LAYOUT_ITEM layout_item,
	_In_ HWND hwnd
);

ULONG r_layout_getcontrolflags (
	_In_ HWND hwnd
);

BOOLEAN r_layout_resize (
	_Inout_ PR_LAYOUT_MANAGER layout_manager,
	_In_ WPARAM wparam
);

VOID r_layout_resizeitem (
	_Inout_ PR_LAYOUT_MANAGER layout_manager,
	_Inout_ PR_LAYOUT_ITEM layout_item
);

VOID r_layout_resizeminimumsize (
	_In_ PR_LAYOUT_MANAGER layout_manager,
	_Inout_ LPARAM lparam
);

VOID r_layout_setitemanchor (
	_Inout_ PR_LAYOUT_ITEM layout_item
);

VOID r_layout_setoriginalsize (
	_Inout_ PR_LAYOUT_MANAGER layout_manager,
	_In_ LONG width,
	_In_ LONG height
);

VOID r_layout_setminheight (
	_Inout_ PR_LAYOUT_MANAGER layout_manager,
	_In_ HWND hwnd
);

VOID r_layout_setrightinset (
	_Inout_ PR_LAYOUT_MANAGER layout_manager,
	_In_ HWND hwnd,
	_In_ LONG right_inset
);

BOOLEAN r_layout_setwindowanchor (
	_Inout_ PR_LAYOUT_MANAGER layout_manager,
	_In_ HWND hwnd,
	_In_ ULONG anchor
);

BOOLEAN r_wnd_addstyle (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id,
	_In_ LONG_PTR mask,
	_In_ LONG_PTR state_mask,
	_In_ INT index
);

VOID r_wnd_adjustrectangletobounds (
	_Inout_ PR_RECTANGLE rectangle,
	_In_ PR_RECTANGLE bounds
);

VOID r_wnd_adjustrectangletoworkingarea (
	_Inout_ PR_RECTANGLE rectangle,
	_In_opt_ HWND hwnd
);

_Success_ (return)
BOOLEAN r_wnd_center (
	_In_ HWND hwnd,
	_In_opt_ HWND hparent
);

VOID r_wnd_centerwindowrect (
	_In_ PR_RECTANGLE rectangle,
	_In_ PR_RECTANGLE bounds
);

VOID r_wnd_centeroverrect (
	_Inout_ PR_RECTANGLE rectangle,
	_In_ PR_RECTANGLE parent,
	_In_ PR_RECTANGLE bounds
);

VOID r_wnd_changemessagefilter (
	_In_ HWND hwnd,
	_In_reads_ (count) PUINT messages,
	_In_ ULONG_PTR count,
	_In_ ULONG action
);

INT_PTR r_wnd_createmodalwindow (
	_In_ PVOID hinst,
	_In_ LPCWSTR name,
	_In_opt_ HWND hparent,
	_In_ DLGPROC dlg_proc,
	_In_opt_ PVOID lparam
);

_Ret_maybenull_
HWND r_wnd_createwindow (
	_In_ PVOID hinst,
	_In_ LPCWSTR name,
	_In_opt_ HWND hparent,
	_In_ DLGPROC dlg_proc,
	_In_opt_ PVOID lparam
);

_Ret_maybenull_
PR_STRING r_wnd_getclassname (
	_In_ HWND hwnd
);

_Success_ (return)
BOOLEAN r_wnd_getclientsize (
	_In_ HWND hwnd,
	_Out_ PR_RECTANGLE rectangle
);

LPCWSTR r_wnd_getmessagestring (
	_In_opt_ LPARAM lparam
);

_Success_ (return)
BOOLEAN r_wnd_getposition (
	_In_ HWND hwnd,
	_Out_ PR_RECTANGLE rectangle
);

BOOLEAN r_wnd_isdarkmodeenabled ();

BOOLEAN r_wnd_isfocusassist ();

BOOLEAN r_wnd_isfullscreenusermode ();

BOOLEAN r_wnd_isfullscreenwindowmode (
	_In_ HWND hwnd
);

BOOLEAN r_wnd_isfullscreenmode ();

BOOLEAN r_wnd_ismenu (
	_In_ HWND hwnd
);

BOOLEAN r_wnd_isminimized (
	_In_ HWND hwnd
);

BOOLEAN r_wnd_isoverlapped (
	_In_ HWND hwnd
);

BOOLEAN r_wnd_isvisible (
	_In_ HWND hwnd,
	_In_ BOOLEAN is_checkminimize
);

VOID r_wnd_setaccelerator (
	_In_opt_ HACCEL haccelerator
);

ULONG CALLBACK r_wnd_message_callback (
	_In_ HWND hmain_wnd,
	_In_opt_ LPCWSTR accelerator_table
);

VOID CALLBACK r_wnd_message_dpichanged (
	_In_ HWND hwnd,
	_In_opt_ WPARAM wparam,
	_In_opt_ LPARAM lparam
);

VOID CALLBACK r_wnd_message_settingchange (
	_In_ HWND hwnd,
	_In_opt_ WPARAM wparam,
	_In_opt_ LPARAM lparam
);

LRESULT r_wnd_sendmessage (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id,
	_In_ UINT msg,
	_Pre_maybenull_ _Post_valid_ WPARAM wparam,
	_Pre_maybenull_ _Post_valid_ LPARAM lparam
);

VOID r_wnd_setposition (
	_In_ HWND hwnd,
	_In_opt_ PR_SIZE position,
	_In_opt_ PR_SIZE size
);

VOID r_wnd_setrectangle (
	_Out_ PR_RECTANGLE rectangle,
	_In_ LONG left,
	_In_ LONG top,
	_In_ LONG width,
	_In_ LONG height
);

VOID r_wnd_setstyle (
	_In_ HWND hwnd,
	_In_ LONG_PTR mask,
	_In_ LONG_PTR value,
	_In_ INT index
);

_Ret_maybenull_
WNDPROC r_wnd_getsubclass (
	_In_ HWND hwnd,
	_In_ LONG index
);

BOOLEAN r_wnd_removesubclass (
	_In_ HWND hwnd,
	_In_ LONG index
);

WNDPROC r_wnd_setsubclass (
	_In_ HWND hwnd,
	_In_ LONG index,
	_In_ WNDPROC subclass_proc
);

VOID r_wnd_toggle (
	_In_ HWND hwnd,
	_In_ BOOLEAN is_show
);

_Ret_maybenull_
PVOID r_wnd_getcontext (
	_In_ HWND hwnd,
	_In_ ULONG property_id
);

BOOLEAN r_wnd_removecontext (
	_In_ HWND hwnd,
	_In_ ULONG property_id
);

VOID r_wnd_setcontext (
	_In_ HWND hwnd,
	_In_ ULONG property_id,
	_In_ PVOID context
);

// stores the context even when an entry is already present, as a single atomic operation;
// a r_wnd_removecontext + r_wnd_setcontext pair leaves a moment in which r_wnd_getcontext
// returns NULL.
BOOLEAN r_wnd_replacecontext (
	_In_ HWND hwnd,
	_In_ ULONG property_id,
	_In_ PVOID context
);

FORCEINLINE VOID r_wnd_copyrectangle (
	_Out_ PR_RECTANGLE rectangle_dst,
	_In_ PR_RECTANGLE rectangle_src
)
{
	RtlCopyMemory (rectangle_dst, rectangle_src, sizeof (R_RECTANGLE));
}

FORCEINLINE LONG_PTR r_wnd_getstyle (
	_In_ HWND hwnd,
	_In_ INT index
)
{
	return GetWindowLongPtrW (hwnd, index);
}

FORCEINLINE BOOLEAN r_wnd_isdialog (
	_In_ HWND hwnd
)
{
	// #32770
	return !!(GetClassLongPtrW (hwnd, GCW_ATOM) == 0x8002);
}

FORCEINLINE BOOLEAN r_wnd_ismenu (
	_In_ HWND hwnd
)
{
	// #32768
	return !!(GetClassLongPtrW (hwnd, GCW_ATOM) == 0x8000);
}

FORCEINLINE BOOLEAN r_wnd_isminimized (
	_In_ HWND hwnd
)
{
	return !!(r_wnd_getstyle (hwnd, GWL_STYLE) & WS_MINIMIZE);
}

FORCEINLINE VOID r_wnd_rectangletorect (
	_Out_ PRECT rect,
	_In_ PR_RECTANGLE rectangle
)
{
	SetRect (
		rect,
		rectangle->left,
		rectangle->top,
		rectangle->left + rectangle->width,
		rectangle->top + rectangle->height
	);
}

FORCEINLINE VOID r_wnd_recttorectangle (
	_Out_ PR_RECTANGLE rectangle,
	_In_ LPCRECT rect
)
{
	rectangle->left = rect->left;
	rectangle->top = rect->top;
	rectangle->width = rect->right - rect->left;
	rectangle->height = rect->bottom - rect->top;
}

FORCEINLINE VOID r_wnd_seticon (
	_In_ HWND hwnd,
	_In_opt_ HICON hicon_small,
	_In_opt_ HICON hicon_big
)
{
	r_wnd_sendmessage (hwnd, 0, WM_SETICON, ICON_SMALL, (LPARAM)hicon_small);
	r_wnd_sendmessage (hwnd, 0, WM_SETICON, ICON_BIG, (LPARAM)hicon_big);
}

FORCEINLINE BOOLEAN r_wnd_top (
	_In_ HWND hwnd,
	_In_ BOOLEAN is_enable
)
{
	return !!SetWindowPos (
		hwnd,
		is_enable ? HWND_TOPMOST : HWND_NOTOPMOST,
		0,
		0,
		0,
		0,
		SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOOWNERZORDER
	);
}

_Ret_maybenull_
HINTERNET r_inet_createsession (
	_In_opt_ PR_STRING useragent,
	_In_opt_ PR_STRING proxy
);

_Success_ (return == ERROR_SUCCESS)
ULONG r_inet_openurl (
	_In_ HINTERNET hsession,
	_In_ PR_STRINGREF url,
	_Out_ LPHINTERNET hconnect_ptr,
	_Out_ LPHINTERNET hrequest_ptr,
	_Out_opt_ PULONG total_length_ptr
);

// STATUS_SUCCESS with data, STATUS_END_OF_FILE after the last byte, otherwise the error of
// WinHttpReadData
_Success_ (NT_SUCCESS (return))
NTSTATUS r_inet_readrequest (
	_In_ HINTERNET hrequest,
	_Out_writes_bytes_ (buffer_length) PVOID buffer,
	_In_ ULONG buffer_length,
	_Out_opt_ PULONG readed_ptr,
	_Inout_opt_ PULONG total_readed_ptr
);

// STATUS_PARTIAL_COPY when total_readed differs from total_length; 0 means no Content-Length
NTSTATUS r_inet_getdownloadstatus (
	_In_ NTSTATUS read_status,
	_In_ ULONG total_readed,
	_In_ ULONG total_length
);

NTSTATUS r_inet_getdownloadsizestatus (
	_In_ ULONG length
);

_Success_ (return != 0)
ULONG r_inet_querycontentlength (
	_In_ HINTERNET hrequest
);

_Success_ (return != 0)
ULONG r_inet_querystatuscode (
	_In_ HINTERNET hrequest
);

VOID r_inet_initializedownload (
	_Out_ PR_DOWNLOAD_INFO download_info,
	_In_opt_ HANDLE hfile,
	_In_opt_ PR_INET_DOWNLOAD_CALLBACK download_callback,
	_In_opt_ PVOID lparam
);

NTSTATUS r_inet_begindownload (
	_In_ HINTERNET hsession,
	_In_ PR_STRINGREF url,
	_Inout_ PR_DOWNLOAD_INFO download_info
);

VOID r_inet_destroydownload (
	_Inout_ PR_DOWNLOAD_INFO download_info
);

_Success_ (return)
BOOLEAN r_inet_queryurlparts (
	_In_ PR_STRINGREF url,
	_In_ ULONG flags,
	_Out_ PR_URLPARTS url_parts
);

_Ret_maybenull_
PR_STRING r_inet_getproxyname (
	_In_ PR_STRINGREF proxy
);

VOID r_inet_destroyurlparts (
	_Inout_ PR_URLPARTS url_parts
);

FORCEINLINE BOOLEAN r_inet_close (
	_In_ HINTERNET hinet
)
{
	return !!WinHttpCloseHandle (hinet);
}

_Success_ (NT_SUCCESS (return))
NTSTATUS r_reg_openkey (
	_In_opt_ HANDLE hroot,
	_In_opt_ LPCWSTR path,
	_In_ ULONG flags,
	_In_ ACCESS_MASK desired_access,
	_Out_ PHANDLE out_buffer
);

_Success_ (NT_SUCCESS (return))
NTSTATUS r_reg_deletevalue (
	_In_ HANDLE hkey,
	_In_opt_ LPWSTR value_name
);

_Success_ (NT_SUCCESS (return))
NTSTATUS r_reg_enumkey (
	_In_ HANDLE hkey,
	_In_ ULONG index,
	_Out_ PR_STRING_PTR out_name,
	_Out_opt_ PLONG64 out_timestamp
);

_Success_ (NT_SUCCESS (return))
NTSTATUS r_reg_queryinfo (
	_In_ HANDLE hkey,
	_Out_opt_ PULONG out_length,
	_Out_opt_ PLONG64 out_timestamp
);

_Success_ (NT_SUCCESS (return))
NTSTATUS r_reg_querybinary (
	_In_ HANDLE hkey,
	_In_opt_ LPWSTR value_name,
	_Out_ PR_BYTE_PTR out_buffer
);

_Success_ (NT_SUCCESS (return))
NTSTATUS r_reg_querystring (
	_In_ HANDLE hkey,
	_In_opt_ LPWSTR value_name,
	_Out_ PR_STRING_PTR out_string,
	_Out_opt_ PULONG out_type
);

_Success_ (NT_SUCCESS (return))
NTSTATUS r_reg_queryulong (
	_In_ HANDLE hkey,
	_In_opt_ LPWSTR value_name,
	_Out_ PULONG out_buffer
);

_Success_ (NT_SUCCESS (return))
NTSTATUS r_reg_queryvalue (
	_In_ HANDLE hkey,
	_In_opt_ LPWSTR value_name,
	_Out_writes_bytes_opt_ (buffer_length) PVOID out_buffer,
	_In_ ULONG buffer_length,
	_Out_opt_ PULONG out_length,
	_Out_opt_ PULONG out_type
);

_Success_ (NT_SUCCESS (return))
NTSTATUS r_reg_setvalue (
	_In_ HANDLE hkey,
	_In_opt_ LPWSTR value_name,
	_In_ ULONG type,
	_In_reads_bytes_opt_ (buffer_length) PVOID buffer,
	_In_ ULONG buffer_length
);

VOID r_crypt_initialize (
	_Out_ PR_CRYPT_CONTEXT crypt_context,
	_In_ BOOLEAN is_hashing
);

VOID r_crypt_destroycryptcontext (
	_In_ PR_CRYPT_CONTEXT context
);

_Success_ (NT_SUCCESS (return))
NTSTATUS r_crypt_createhashcontext (
	_Out_ PR_CRYPT_CONTEXT hash_context,
	_In_ LPCWSTR algorithm_id
);

_Success_ (NT_SUCCESS (return))
NTSTATUS r_crypt_finalhashcontext (
	_In_ PR_CRYPT_CONTEXT hash_context,
	_Out_opt_ PR_STRING_PTR out_string,
	_Out_opt_ PR_BYTE_PTR out_buffer
);

_Success_ (NT_SUCCESS (return))
NTSTATUS r_crypt_getfilehash (
	_In_ LPCWSTR algorithm_id,
	_In_opt_ PR_STRINGREF path,
	_In_opt_ HANDLE hfile,
	_Out_ PR_STRING_PTR out_buffer
);

_Success_ (NT_SUCCESS (return))
FORCEINLINE NTSTATUS r_crypt_hashbuffer (
	_In_ PR_CRYPT_CONTEXT hash_context,
	_In_reads_bytes_ (buffer_length) PVOID buffer,
	_In_ ULONG buffer_length
)
{
	return BCryptHashData (hash_context->u.hash_handle, (PUCHAR)buffer, buffer_length, 0);
}

_Success_ (NT_SUCCESS (return))
NTSTATUS r_math_generateguid (
	_Out_ LPGUID guid
);

ULONG r_math_hashinteger64 (
	_In_ LONG64 value
);

ULONG_PTR r_math_rounduptopoweroftwo (
	_In_ ULONG_PTR number
);

FORCEINLINE ULONG r_math_hashinteger_ptr (
	_In_ LONG_PTR value
)
{
	return r_math_hashinteger64 (value);
}

_Success_ (NT_SUCCESS (return))
NTSTATUS r_res_loadresource (
	_In_ PVOID hinst,
	_In_ LPCWSTR type,
	_In_ LPCWSTR name,
	_In_opt_ ULONG lang_id,
	_Out_ PR_STORAGE out_buffer
);

_Success_ (NT_SUCCESS (return))
NTSTATUS r_res_loadimage (
	_In_ PVOID hinst,
	_In_ LPCWSTR type,
	_In_ LPCWSTR name,
	_In_ LPCGUID format,
	_In_ LONG width,
	_In_ LONG height,
	_Out_ HBITMAP_PTR out_buffer
);

_Ret_maybenull_
PR_STRING r_res_querystring (
	_In_ LPCVOID ver_block,
	_In_ LPCWSTR entry_name,
	_In_ LCID lcid
);

_Ret_maybenull_
PR_STRING r_res_querystring_ex (
	_In_ LPCVOID ver_block,
	_In_ LPCWSTR entry_name,
	_In_ LCID lcid
);

LCID r_res_querytranslation (
	_In_ LPCVOID ver_block
);

// VerQueryValueW walks the block by the lengths in its headers, which come from the file: the root
// length is checked against the resource, and the copy gets the room GetFileVersionInfoSizeW reserves
_Ret_maybenull_
PR_BYTE r_res_copyversionblock (
	_In_ PR_STORAGE resource
);

_Success_ (return)
BOOL r_res_verqueryvalue (
	_In_ LPCVOID block,
	_In_ LPCWSTR sub_block,
	_Out_ PVOID_PTR out_buffer,
	_Out_ PULONG out_length
);

_Success_ (return)
BOOLEAN r_res_queryversion (
	_In_ LPCVOID ver_block,
	_Out_ PVOID_PTR out_buffer
);

_Success_ (SUCCEEDED (return))
HRESULT r_imagelist_create (
	_In_ LONG width,
	_In_ LONG height,
	_In_ ULONG flags,
	_In_ LONG initial_count,
	_In_ LONG grow_count,
	_Out_ HIMAGELIST_PTR out_buffer
);

VOID r_imagelist_destroy (
	_In_ HIMAGELIST himg
);

_Success_ (SUCCEEDED (return))
HRESULT r_imagelist_add (
	_In_ HIMAGELIST himg,
	_In_ HBITMAP hbitmap,
	_In_opt_ HBITMAP hmask,
	_Out_opt_ PLONG out_index
);

_Success_ (SUCCEEDED (return))
HRESULT r_imagelist_draw (
	_In_ HIMAGELIST himg,
	_In_ LONG index,
	_In_ HDC hdc,
	_In_ LONG x,
	_In_ LONG y,
	_In_ LONG width,
	_In_ LONG height,
	_In_opt_ COLORREF bg_clr,
	_In_opt_ COLORREF fore_clr,
	_In_ ULONG style,
	_In_ BOOLEAN is_enabled
);

_Success_ (SUCCEEDED (return))
HRESULT r_imagelist_getsize (
	_In_ HIMAGELIST himg,
	_Out_ PLONG out_width,
	_Out_ PLONG out_height
);

_Success_ (SUCCEEDED (return))
HRESULT r_imagelist_getsystem (
	_In_ LONG icons_size,
	_Out_ HIMAGELIST_PTR out_buffer
);

_Success_ (SUCCEEDED (return))
HRESULT r_imagelist_setsize (
	_In_ HIMAGELIST himg,
	_In_ LONG size
);

_Ret_maybenull_
PR_STRING r_parseini_readfile (
	_In_ PR_STRING path
);

_Success_ (return)
BOOLEAN r_parseini (
	_In_ PR_STRING path,
	_Out_ PR_HASHTABLE_PTR out_buffer,
	_Inout_opt_ PR_LIST section_list
);

_Success_ (SUCCEEDED (return))
HRESULT r_xml_initializelibrary (
	_Out_ PR_XML_LIBRARY xml_library,
	_In_ BOOLEAN is_reader
);

VOID r_xml_destroylibrary (
	_Inout_ PR_XML_LIBRARY xml_library
);

_Success_ (SUCCEEDED (return))
HRESULT r_xml_createfilestream (
	_Inout_ PR_XML_LIBRARY xml_library,
	_In_ LPCWSTR file_path,
	_In_ ULONG mode,
	_In_ BOOL is_create
);

_Success_ (SUCCEEDED (return))
HRESULT r_xml_createstream (
	_Inout_ PR_XML_LIBRARY xml_library,
	_In_reads_bytes_opt_ (buffer_length) LPCVOID buffer,
	_In_ ULONG buffer_length
);

_Success_ (return)
BOOLEAN r_xml_enumchilditemsbytagname (
	_Inout_ PR_XML_LIBRARY xml_library,
	_In_ LPWSTR tag_name
);

_Success_ (return)
BOOLEAN r_xml_findchildbytagname (
	_Inout_ PR_XML_LIBRARY xml_library,
	_In_ LPWSTR tag_name
);

_Success_ (return)
BOOLEAN r_xml_findchildbytagname_fromroot (
	_Inout_ PR_XML_LIBRARY xml_library,
	_In_ LPWSTR tag_name
);

_Ret_maybenull_
PR_STRING r_xml_findotherchild (
	_Inout_ PR_XML_LIBRARY xml_library,
	_In_reads_ (count) const LPCWSTR names[],
	_In_ ULONG count
);

_Ret_maybenull_
PR_STRING r_xml_findotherattribute (
	_Inout_ PR_XML_LIBRARY xml_library,
	_In_reads_ (count) const LPCWSTR names[],
	_In_ ULONG count
);

_Success_ (SUCCEEDED (return))
HRESULT r_xml_readtoend (
	_Inout_ PR_XML_LIBRARY xml_library
);

_Success_ (SUCCEEDED (return))
HRESULT r_xml_getattribute (
	_Inout_ PR_XML_LIBRARY xml_library,
	_In_ LPCWSTR attrib_name,
	_Out_ PR_STRINGREF value
);

_Ret_maybenull_
PR_STRING r_xml_getattribute_string (
	_Inout_ PR_XML_LIBRARY xml_library,
	_In_ LPCWSTR attrib_name
);

LONG r_xml_getattribute_long (
	_Inout_ PR_XML_LIBRARY xml_library,
	_In_ LPCWSTR attrib_name
);

LONG64 r_xml_getattribute_long64 (
	_Inout_ PR_XML_LIBRARY xml_library,
	_In_ LPCWSTR attrib_name
);

_Success_ (SUCCEEDED (return))
HRESULT r_xml_setlibrarystream (
	_Inout_ PR_XML_LIBRARY xml_library,
	_In_ PR_XML_STREAM stream
);

_Success_ (SUCCEEDED (return))
HRESULT r_xml_resetlibrarystream (
	_Inout_ PR_XML_LIBRARY xml_library
);

VOID r_xml_setattribute (
	_Inout_ PR_XML_LIBRARY xml_library,
	_In_ LPCWSTR attrib_name,
	_In_opt_ LPCWSTR value
);

VOID r_xml_setattribute_boolean (
	_Inout_ PR_XML_LIBRARY xml_library,
	_In_ LPCWSTR name,
	_In_ BOOLEAN value
);

VOID r_xml_setattribute_long (
	_Inout_ PR_XML_LIBRARY xml_library,
	_In_ LPCWSTR attrib_name,
	_In_ LONG value
);

VOID r_xml_setattribute_long64 (
	_Inout_ PR_XML_LIBRARY xml_library,
	_In_ LPCWSTR attrib_name,
	_In_ LONG64 value
);

_Success_ (SUCCEEDED (return))
HRESULT r_xml_parsefile (
	_Inout_ PR_XML_LIBRARY xml_library,
	_In_ LPCWSTR file_path
);

_Success_ (SUCCEEDED (return))
HRESULT r_xml_parsestring (
	_Inout_ PR_XML_LIBRARY xml_library,
	_In_ LPCVOID buffer,
	_In_ ULONG buffer_length
);

_Success_ (SUCCEEDED (return))
HRESULT r_xml_readstream (
	_Inout_ PR_XML_LIBRARY xml_library,
	_Out_ PR_BYTE_PTR out_buffer
);

VOID r_xml_writestartdocument (
	_Inout_ PR_XML_LIBRARY xml_library
);

_Success_ (SUCCEEDED (return))
HRESULT r_xml_writeenddocument (
	_Inout_ PR_XML_LIBRARY xml_library
);

VOID r_xml_writestartelement (
	_Inout_ PR_XML_LIBRARY xml_library,
	_In_ LPCWSTR name
);

VOID r_xml_writeendelement (
	_Inout_ PR_XML_LIBRARY xml_library
);

VOID r_xml_writewhitespace (
	_Inout_ PR_XML_LIBRARY xml_library,
	_In_ LPCWSTR whitespace
);

VOID r_tray_initialize (
	_Out_ PNOTIFYICONDATA nid,
	_In_ HWND hwnd,
	_In_ LPCGUID guid,
	_In_opt_ UINT msg
);

NTSTATUS r_tray_create (
	_In_ HWND hwnd,
	_In_ LPCGUID guid,
	_In_ UINT msg,
	_In_opt_ HICON hicon,
	_In_opt_ LPCWSTR tooltip,
	_In_ BOOLEAN is_hidden
);

VOID r_tray_destroy (
	_In_ HWND hwnd,
	_In_ LPCGUID guid
);

VOID r_tray_popup (
	_In_ HWND hwnd,
	_In_ LPCGUID guid,
	_In_opt_ ULONG flags,
	_In_opt_ LPCWSTR title,
	_In_opt_ LPCWSTR string
);

VOID r_tray_popupposted (
	_In_ LPARAM lparam
);

VOID r_tray_setinfo (
	_In_ HWND hwnd,
	_In_ LPCGUID guid,
	_In_opt_ HICON hicon,
	_In_opt_ LPCWSTR tooltip
);

VOID r_tray_toggle (
	_In_ HWND hwnd,
	_In_ LPCGUID guid,
	_In_ BOOLEAN is_show
);

BOOLEAN r_ctrl_isenabled (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id
);

INT r_ctrl_isradiochecked (
	_In_ HWND hwnd,
	_In_ INT start_id,
	_In_ INT end_id
);

_Ret_maybenull_
HWND r_ctrl_createtip (
	_In_opt_ HWND hparent
);

BOOLEAN r_ctrl_enable (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id,
	_In_ BOOLEAN is_enable
);

_Ret_maybenull_
PR_STRING r_ctrl_getstring (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id
);

_Success_ (return != 0)
LONG r_ctrl_getwidth (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id
);

VOID r_ctrl_setbuttonmargins (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id,
	_In_ LONG dpi_value
);

VOID r_ctrl_setstringformat (
	_In_ HWND hwnd,
	_In_ INT ctrl_id,
	_In_ _Printf_format_string_ LPCWSTR format,
	...
);

VOID r_ctrl_setstringlength (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id,
	_In_ PR_STRINGREF string
);

VOID r_ctrl_settiptext (
	_In_ HWND htip,
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id,
	_In_ LPWSTR string
);

VOID r_ctrl_settipstyle (
	_In_ HWND htip,
	_In_ BOOLEAN is_instant
);

VOID r_ctrl_showballoontip (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id,
	_In_ INT icon_id,
	_In_opt_ LPCWSTR title,
	_In_opt_ LPCWSTR string
);

_Ret_maybenull_
FORCEINLINE HWND r_ctrl_getdlgitem (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id
)
{
	if (ctrl_id)
	{
		return GetDlgItem (hwnd, ctrl_id);
	}
	else
	{
		return hwnd;
	}
}

_Ret_maybenull_
FORCEINLINE HFONT r_ctrl_getfont (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id
)
{
	return (HFONT)r_wnd_sendmessage (hwnd, ctrl_id, WM_GETFONT, 0, 0);
}

FORCEINLINE VOID r_ctrl_checkbutton (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id,
	_In_ BOOLEAN is_check
)
{
	r_wnd_sendmessage (hwnd, ctrl_id, BM_SETCHECK, is_check ? BST_CHECKED : BST_UNCHECKED, 0);
}

FORCEINLINE VOID r_ctrl_checkradio (
	_In_ HWND hwnd,
	_In_ LONG first_id,
	_In_ LONG last_id,
	_In_ LONG check_id
)
{
	CheckRadioButton (hwnd, first_id, last_id, check_id);
}

_Ret_maybenull_
FORCEINLINE HICON r_ctrl_geticon (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id
)
{
	HICON hicon;

	hicon = (HICON)r_wnd_sendmessage (hwnd, ctrl_id, STM_GETICON, 0, 0);

	if (!hicon)
		hicon = (HICON)r_wnd_sendmessage (hwnd, ctrl_id, BM_GETIMAGE, IMAGE_ICON, 0);

	return hicon;
}

FORCEINLINE BOOLEAN r_ctrl_getbuttonimagelist (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id,
	_Out_ PBUTTON_IMAGELIST out_buffer
)
{
	RtlZeroMemory (out_buffer, sizeof (BUTTON_IMAGELIST));

	return !!r_wnd_sendmessage (hwnd, ctrl_id, BCM_GETIMAGELIST, 0, (LPARAM)out_buffer);
}

FORCEINLINE BOOLEAN r_ctrl_getbuttonsplitinfo (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id,
	_Out_ PBUTTON_SPLITINFO out_buffer
)
{
	return !!r_wnd_sendmessage (hwnd, ctrl_id, BCM_GETSPLITINFO, 0, (LPARAM)out_buffer);
}

FORCEINLINE ULONG r_ctrl_getuistate (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id
)
{
	return (ULONG)r_wnd_sendmessage (hwnd, ctrl_id, WM_QUERYUISTATE, 0, 0);
}

FORCEINLINE ULONG r_ctrl_getstringlength (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id
)
{
	return (ULONG)r_wnd_sendmessage (hwnd, ctrl_id, WM_GETTEXTLENGTH, 0, 0);
}

FORCEINLINE BOOLEAN r_ctrl_isbuttonchecked (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id
)
{
	return (r_wnd_sendmessage (hwnd, ctrl_id, BM_GETCHECK, 0, 0) == BST_CHECKED);
}

FORCEINLINE VOID r_ctrl_sendcommand (
	_In_ HWND hwnd,
	_In_ ULONG command_id,
	_In_opt_ LPARAM lparam
)
{
	r_wnd_sendmessage (hwnd, 0, WM_COMMAND, MAKELPARAM (command_id, 0), lparam);
}

FORCEINLINE BOOLEAN r_ctrl_setacceleration (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id,
	_In_ ULONG val
)
{
	UDACCEL ud = {0};

	ud.nInc = val;

	return (r_wnd_sendmessage (hwnd, ctrl_id, UDM_SETACCEL, 1, (LPARAM)&ud) == TRUE);
}

FORCEINLINE VOID r_ctrl_setfont (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id,
	_In_opt_ HFONT hfont
)
{
	r_wnd_sendmessage (hwnd, ctrl_id, WM_SETFONT, (WPARAM)hfont, TRUE);
}

FORCEINLINE VOID r_ctrl_seticon (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id,
	_In_opt_ HICON hicon
)
{
	r_wnd_sendmessage (hwnd, ctrl_id, BM_SETIMAGE, IMAGE_ICON, (LPARAM)hicon);
}

FORCEINLINE VOID r_ctrl_setselection (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id,
	_In_ LONG_PTR pos
)
{
	r_wnd_sendmessage (hwnd, ctrl_id, EM_SETSEL, LOWORD (pos), HIWORD (pos));
}

FORCEINLINE BOOLEAN r_ctrl_setreadonly (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id,
	_In_ BOOLEAN is_readonly
)
{
	return !!r_wnd_sendmessage (hwnd, ctrl_id, EM_SETREADONLY, is_readonly, 0);
}

FORCEINLINE LONG r_ctrl_setstring (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id,
	_In_opt_ LPCWSTR string
)
{
	return (LONG)r_wnd_sendmessage (hwnd, ctrl_id, WM_SETTEXT, 0, (LPARAM)string);
}

FORCEINLINE VOID r_ctrl_settextlimit (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id,
	_In_ LONG_PTR limit
)
{
	r_wnd_sendmessage (hwnd, ctrl_id, EM_LIMITTEXT, limit, 0);
}

FORCEINLINE VOID r_ctrl_settextmargin (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id,
	_In_ LONG left_margin,
	_In_ LONG right_margin
)
{
	r_wnd_sendmessage (hwnd, ctrl_id, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN, MAKELPARAM (left_margin, right_margin));
}

_Ret_maybenull_
PR_STRING r_combobox_getitemtext (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id,
	_In_ INT item_id
);

BOOLEAN r_combobox_setcurrentitembylparam (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id,
	_In_ LPARAM lparam
);

FORCEINLINE VOID r_combobox_clear (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id
)
{
	r_wnd_sendmessage (hwnd, ctrl_id, CB_RESETCONTENT, 0, 0);
}

FORCEINLINE INT r_combobox_getcount (
	_In_ HWND hwnd,
	_In_ INT ctrl_id
)
{
	return (INT)r_wnd_sendmessage (hwnd, ctrl_id, CB_GETCOUNT, 0, 0);
}

_Success_ (return != CB_ERR)
FORCEINLINE INT r_combobox_getcurrentitem (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id
)
{
	return (INT)r_wnd_sendmessage (hwnd, ctrl_id, CB_GETCURSEL, 0, 0);
}

FORCEINLINE LPARAM r_combobox_getitemlparam (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id,
	_In_ INT item_id
)
{
	return r_wnd_sendmessage (hwnd, ctrl_id, CB_GETITEMDATA, (WPARAM)item_id, 0);
}

FORCEINLINE VOID r_combobox_insertitem (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id,
	_In_ INT item_id,
	_In_ LPCWSTR string,
	_In_opt_ LPARAM lparam
)
{
	r_wnd_sendmessage (hwnd, ctrl_id, CB_INSERTSTRING, (WPARAM)item_id, (LPARAM)string);
	r_wnd_sendmessage (hwnd, ctrl_id, CB_SETITEMDATA, (WPARAM)item_id, lparam);
}

FORCEINLINE VOID r_combobox_setcurrentitem (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id,
	_In_ INT item_id
)
{
	r_wnd_sendmessage (hwnd, ctrl_id, CB_SETCURSEL, (WPARAM)item_id, 0);
}

_Ret_maybenull_
FORCEINLINE PR_STRING r_edit_getcuebanner (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id
)
{
	PR_STRING string;
	ULONG length = 128;

	string = r_obj_createstring_ex (NULL, length * sizeof (WCHAR));

	if (r_wnd_sendmessage (hwnd, ctrl_id, EM_GETCUEBANNER, (WPARAM)string->buffer, (LPARAM)length))
	{
		r_str_trimtonullterminator (&string->sr);

		return string;
	}

	r_obj_dereference (string);

	return NULL;
}

FORCEINLINE BOOLEAN r_edit_setcuebanner (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id,
	_In_ LPCWSTR string
)
{
	return (r_wnd_sendmessage (hwnd, ctrl_id, EM_SETCUEBANNER, FALSE, (LPARAM)string) == TRUE);
}

FORCEINLINE VOID r_edit_settextlimit (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id,
	_In_ ULONG length
)
{
	r_wnd_sendmessage (hwnd, ctrl_id, EM_LIMITTEXT, (WPARAM)length, 0);
}

VOID r_menu_additem_ex (
	_In_ HMENU hmenu,
	_In_opt_ UINT item_id,
	_In_opt_ LPWSTR string,
	_In_opt_ UINT state
);

VOID r_menu_addsubmenu (
	_In_ HMENU hmenu,
	_In_ UINT pos,
	_In_ HMENU hsubmenu,
	_In_opt_ LPWSTR string
);

VOID r_menu_checkitem (
	_In_ HMENU hmenu,
	_In_ UINT item_id_start,
	_In_opt_ UINT item_id_end,
	_In_ UINT position_flag,
	_In_ UINT check_id
);

VOID r_menu_clearitems (
	_In_ HMENU hmenu
);

_Ret_maybenull_
PR_STRING r_menu_getitemtext (
	_In_ HMENU hmenu,
	_In_ UINT item_id,
	_In_ BOOLEAN is_byposition
);

VOID r_menu_setitemtext (
	_In_ HMENU hmenu,
	_In_ UINT item_id,
	_In_ BOOLEAN is_byposition,
	_In_ LPCWSTR string
);

VOID r_menu_setitemtextformat (
	_In_ HMENU hmenu,
	_In_ UINT item_id,
	_In_ BOOLEAN is_byposition,
	_In_ _Printf_format_string_ LPCWSTR format,
	...
);

VOID r_menu_remeasure (
	_In_ HMENU hmenu
);

INT r_menu_popup (
	_In_ HMENU hmenu,
	_In_ HWND hwnd,
	_In_opt_ PPOINT point,
	_In_opt_ LPARAM context
);

FORCEINLINE VOID r_menu_additem (
	_In_ HMENU hmenu,
	_In_opt_ UINT item_id,
	_In_opt_ LPWSTR string
)
{
	r_menu_additem_ex (hmenu, item_id, string, MF_UNCHECKED);
}

FORCEINLINE BOOLEAN r_menu_enableitem (
	_In_ HMENU hmenu,
	_In_ UINT item_id,
	_In_ BOOLEAN is_byposition,
	_In_ BOOLEAN is_enable
)
{
	return EnableMenuItem (hmenu, item_id, (is_byposition ? MF_BYPOSITION : MF_BYCOMMAND) | (is_enable ? MF_ENABLED : MF_DISABLED | MF_GRAYED)) != INT_ERROR;
}

_Ret_maybenull_
FORCEINLINE HWND r_updown_getbuddy (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id
)
{
	return (HWND)r_wnd_sendmessage (hwnd, ctrl_id, UDM_GETBUDDY, 0, 0);
}

FORCEINLINE LONG r_updown_getvalue (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id
)
{
	return (LONG)r_wnd_sendmessage (hwnd, ctrl_id, UDM_GETPOS32, 0, 0);
}

FORCEINLINE VOID r_updown_setrange (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id,
	_In_ UINT_PTR min_value,
	_In_ LONG_PTR max_value
)
{
	r_wnd_sendmessage (hwnd, ctrl_id, UDM_SETRANGE32, min_value, max_value);
}

FORCEINLINE LONG_PTR r_updown_setvalue (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id,
	_In_ LONG_PTR value
)
{
	return r_wnd_sendmessage (hwnd, ctrl_id, UDM_SETPOS32, 0, value);
}

VOID r_tab_adjustchild (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id,
	_In_ HWND hchild
);

INT r_tab_additem (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id,
	_In_ INT item_id,
	_In_opt_ LPWSTR string,
	_In_ INT image_id,
	_In_ LPARAM lparam
);

LPARAM r_tab_getitemlparam (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id,
	_In_ INT item_id
);

_Ret_maybenull_
PR_STRING r_tab_getitemtext (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id,
	_In_ INT item_id
);

INT r_tab_setitem (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id,
	_In_ INT item_id,
	_In_opt_ LPWSTR string,
	_In_ INT image_id,
	_In_ LPARAM lparam
);

BOOLEAN r_tab_selectitem (
	_In_ HWND hwnd,
	_In_ INT ctrl_id,
	_In_ INT item_id
);

_Success_ (return != INT_ERROR)
FORCEINLINE INT r_tab_getcurrentitem (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id
)
{
	return (INT)r_wnd_sendmessage (hwnd, ctrl_id, TCM_GETCURSEL, 0, 0);
}

_Success_ (return != 0)
FORCEINLINE INT r_tab_getitemcount (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id
)
{
	return (INT)r_wnd_sendmessage (hwnd, ctrl_id, TCM_GETITEMCOUNT, 0, 0);
}

FORCEINLINE BOOLEAN r_tab_getrect (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id,
	_In_ INT index,
	_Out_ LPRECT out_rect
)
{
	return (r_wnd_sendmessage (hwnd, ctrl_id, TCM_GETITEMRECT, (WPARAM)index, (LPARAM)out_rect) == TRUE);
}

INT r_listview_addcolumn (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id,
	_In_ INT column_id,
	_In_opt_ LPWSTR title,
	_In_opt_ INT width,
	_In_opt_ INT fmt
);

INT r_listview_addgroup (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id,
	_In_ INT group_id,
	_In_opt_ LPWSTR title,
	_In_opt_ UINT align,
	_In_opt_ UINT state,
	_In_opt_ UINT state_mask
);

_Success_ (return != INT_ERROR)
INT r_listview_additem (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id,
	_In_ INT item_id,
	_In_opt_ LPWSTR string,
	_In_ INT image_id,
	_In_ INT group_id,
	_In_ LPARAM lparam
);

VOID r_listview_deleteallcolumns (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id
);

_Success_ (return != INT_ERROR)
INT r_listview_finditem (
	_In_ HWND hwnd,
	_In_opt_ INT listview_id,
	_In_ INT start_pos,
	_In_ LPARAM lparam
);

INT r_listview_getcolumncount (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id
);

_Ret_maybenull_
PR_STRING r_listview_getcolumntext (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id,
	_In_ INT column_id
);

INT r_listview_getitemcheckedcount (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id
);

INT r_listview_getitemgroup (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id,
	_In_ INT item_id
);

INT r_listview_getgroupatheader (
	_In_ HWND hlistview,
	_In_ LPPOINT point
);

INT r_listview_getkeyboardmenuitem (
	_In_ HWND hlistview,
	_Out_ LPPOINT point
);

// an array of INT without the rows of hidden or collapsed groups; the caller dereferences it
PR_ARRAY r_listview_getrowsinview (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id
);

// Where the selection goes once rows are deleted, as a position in is_deleted, the rows
// in view order before the delete: the row after the last deleted one, INT_ERROR when none comes
// after it, so the last row left takes it. FALSE without a deleted row
BOOLEAN r_listview_getrowafterdelete (
	_In_reads_ (count) const BOOLEAN *is_deleted,
	_In_ INT count,
	_Out_ PINT position
);

LPARAM r_listview_getitemlparam (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id,
	_In_ INT item_id
);

_Ret_maybenull_
PR_STRING r_listview_getitemtext (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id,
	_In_ INT item_id,
	_In_ INT subitem_id
);

BOOLEAN r_listview_setcolumn (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id,
	_In_ INT column_id,
	_In_opt_ LPWSTR string,
	_In_opt_ INT width
);

BOOLEAN r_listview_setcolumnsortindex (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id,
	_In_ INT column_id,
	_In_ INT arrow
);

_Success_ (return)
BOOLEAN r_listview_setitem (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id,
	_In_ INT item_id,
	_In_ INT subitem_id,
	_In_opt_ LPWSTR string,
	_In_ INT image_id,
	_In_ INT group_id,
	_In_ LPARAM lparam
);

BOOLEAN r_listview_setitemstate (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id,
	_In_ INT item_id,
	_In_ ULONG state,
	_In_opt_ ULONG state_mask
);

VOID r_listview_setitemvisible (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id,
	_In_ INT item_id
);

_Success_ (return != INT_ERROR)
INT r_listview_setgroup (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id,
	_In_ INT group_id,
	_In_opt_ LPWSTR title,
	_In_opt_ UINT state,
	_In_opt_ UINT state_mask
);

VOID r_listview_setstyle (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id,
	_In_opt_ LONG_PTR ex_style,
	_In_ BOOL is_groupview
);

FORCEINLINE VOID r_listview_deleteallgroups (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id
)
{
	r_wnd_sendmessage (hwnd, ctrl_id, LVM_REMOVEALLGROUPS, 0, 0);
}

FORCEINLINE BOOLEAN r_listview_deleteallitems (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id
)
{
	return (r_wnd_sendmessage (hwnd, ctrl_id, LVM_DELETEALLITEMS, 0, 0) == TRUE);
}

FORCEINLINE BOOLEAN r_listview_deleteitem (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id,
	_In_ INT item_id
)
{
	return (r_wnd_sendmessage (hwnd, ctrl_id, LVM_DELETEITEM, (WPARAM)item_id, 0) == TRUE);
}

FORCEINLINE BOOLEAN r_listview_ensurevisible (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id,
	_In_ INT item_id
)
{
	return (r_wnd_sendmessage (hwnd, ctrl_id, LVM_ENSUREVISIBLE, (WPARAM)item_id, FALSE) == TRUE);
}

_Ret_maybenull_
FORCEINLINE HWND r_listview_getheader (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id
)
{
	return (HWND)r_wnd_sendmessage (hwnd, ctrl_id, LVM_GETHEADER, 0, 0);
}

FORCEINLINE ULONG r_listview_getstyle_ex (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id
)
{
	return (ULONG)r_wnd_sendmessage (hwnd, ctrl_id, LVM_GETEXTENDEDLISTVIEWSTYLE, 0, 0);
}

FORCEINLINE INT r_listview_getitemcount (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id
)
{
	return (INT)r_wnd_sendmessage (hwnd, ctrl_id, LVM_GETITEMCOUNT, 0, 0);
}

_Success_ (return != INT_ERROR)
FORCEINLINE INT r_listview_getnextselected (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id,
	_In_ INT item_id
)
{
	return (INT)r_wnd_sendmessage (hwnd, ctrl_id, LVM_GETNEXTITEM, (WPARAM)item_id, (LPARAM)LVNI_SELECTED);
}

FORCEINLINE INT r_listview_getselectedcount (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id
)
{
	return (INT)r_wnd_sendmessage (hwnd, ctrl_id, LVM_GETSELECTEDCOUNT, 0, 0);
}

_Success_ (return != INT_ERROR)
FORCEINLINE INT r_listview_getselecteditem (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id
)
{
	return (INT)r_wnd_sendmessage (hwnd, ctrl_id, LVM_GETNEXTITEM, (WPARAM)INT_ERROR, (LPARAM)LVNI_SELECTED);
}

_Ret_maybenull_
FORCEINLINE HWND r_listview_gettooltips (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id
)
{
	return (HWND)r_wnd_sendmessage (hwnd, ctrl_id, LVM_GETTOOLTIPS, 0, 0);
}

FORCEINLINE BOOLEAN r_listview_isgroupviewenabled (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id
)
{
	return !!r_wnd_sendmessage (hwnd, ctrl_id, LVM_ISGROUPVIEWENABLED, 0, 0);
}

FORCEINLINE BOOLEAN r_listview_isitemchecked (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id,
	_In_ INT item_id
)
{
	return (r_wnd_sendmessage (hwnd, ctrl_id, LVM_GETITEMSTATE, (WPARAM)item_id, (LPARAM)LVIS_STATEIMAGEMASK) == INDEXTOSTATEIMAGEMASK (2));
}

FORCEINLINE BOOLEAN r_listview_isitemselected (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id,
	_In_ INT item_id
)
{
	return (r_wnd_sendmessage (hwnd, ctrl_id, LVM_GETITEMSTATE, (WPARAM)item_id, (LPARAM)LVNI_SELECTED) == LVNI_SELECTED);
}

FORCEINLINE VOID r_listview_redraw (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id
)
{
	HWND hctrl;

	r_wnd_sendmessage (hwnd, ctrl_id, LVM_REDRAWITEMS, 0, (LPARAM)INT_MAX);

	// Note: UpdateWindow () is a workaround for ListView_RedrawItems failing to send LVN_GETDISPINFO
	// and fixes redraw items graphical artifacts when the listview doesn't have foreground focus. (dmex)
	hctrl = r_ctrl_getdlgitem (hwnd, ctrl_id);

	if (hctrl)
		UpdateWindow (hctrl);
}

FORCEINLINE VOID r_listview_setimagelist (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id,
	_In_ HIMAGELIST himg
)
{
	r_wnd_sendmessage (hwnd, ctrl_id, LVM_SETIMAGELIST, LVSIL_SMALL, (LPARAM)himg);
	r_wnd_sendmessage (hwnd, ctrl_id, LVM_SETIMAGELIST, LVSIL_NORMAL, (LPARAM)himg);
}

FORCEINLINE BOOLEAN r_listview_setitemcheck (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id,
	_In_ INT item_id,
	_In_ BOOLEAN is_check
)
{
	return r_listview_setitemstate (hwnd, ctrl_id, item_id, INDEXTOSTATEIMAGEMASK (is_check ? 2 : 1), LVIS_STATEIMAGEMASK);
}

FORCEINLINE BOOLEAN r_listview_setview (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id,
	_In_ LONG view_type
)
{
	return (r_wnd_sendmessage (hwnd, ctrl_id, LVM_SETVIEW, (WPARAM)view_type, 0) == TRUE);
}

FORCEINLINE BOOLEAN r_listview_sort (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id,
	_In_ PFNLVCOMPARE compare_func,
	_In_opt_ WPARAM lparam
)
{
	return (r_wnd_sendmessage (hwnd, ctrl_id, LVM_SORTITEMSEX, lparam, (LPARAM)compare_func) == TRUE);
}

HTREEITEM r_treeview_additem (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id,
	_In_opt_ LPWSTR string,
	_In_ INT image_id,
	_In_ INT state,
	_In_opt_ HTREEITEM hparent,
	_In_ LPARAM lparam
);

LPARAM r_treeview_getitemlparam (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id,
	_In_ HTREEITEM hitem
);

_Ret_maybenull_
HTREEITEM r_treeview_getnextitem (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id,
	_In_opt_ HTREEITEM item_id,
	_In_opt_ ULONG retrieve_id
);

_Success_ (return)
BOOLEAN r_treeview_setitem (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id,
	_In_ HTREEITEM hitem,
	_In_opt_ LPWSTR string,
	_In_ INT image_id,
	_In_ LPARAM lparam
);

VOID r_treeview_setstyle (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id,
	_In_opt_ ULONG ex_style,
	_In_opt_ ULONG height,
	_In_opt_ ULONG indent
);

_Ret_maybenull_
FORCEINLINE HWND r_treeview_gettooltips (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id
)
{
	return (HWND)r_wnd_sendmessage (hwnd, ctrl_id, TVM_GETTOOLTIPS, 0, 0);
}

FORCEINLINE BOOLEAN r_treeview_selectitem (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id,
	_In_ HTREEITEM hitem
)
{
	return (r_wnd_sendmessage (hwnd, ctrl_id, TVM_SELECTITEM, TVGN_CARET, (LPARAM)hitem) == TRUE);
}

LONG r_status_getheight (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id
);

_Ret_maybenull_
PR_STRING r_status_gettext (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id,
	_In_ LONG part_id,
	_Out_opt_ PLONG out_style
);

FORCEINLINE LONG r_status_getparts (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id
)
{
	return (LONG)r_wnd_sendmessage (hwnd, ctrl_id, SB_GETPARTS, 0, 0);
}

FORCEINLINE BOOLEAN r_status_getrect (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id,
	_In_ LONG part_id,
	_Out_ PRECT out_buffer
)
{
	return (r_wnd_sendmessage (hwnd, ctrl_id, SB_GETRECT, (WPARAM)part_id, (LPARAM)out_buffer) == TRUE);
}

FORCEINLINE BOOLEAN r_status_setparts (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id,
	_In_reads_ (count) PLONG parts,
	_In_ ULONG_PTR count
)
{
	return (r_wnd_sendmessage (hwnd, ctrl_id, SB_SETPARTS, (WPARAM)count, (LPARAM)parts) == TRUE);
}

FORCEINLINE BOOLEAN r_status_settext (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id,
	_In_ LONG part_id,
	_In_opt_ LPCWSTR string
)
{
	return (r_wnd_sendmessage (hwnd, ctrl_id, SB_SETTEXT, MAKEWPARAM (part_id, 0), (LPARAM)string) == TRUE);
}

VOID r_rebar_insertband (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id,
	_In_ ULONG band_id,
	_In_ HWND hchild,
	_In_opt_ ULONG style,
	_In_ ULONG width,
	_In_ ULONG height
);

FORCEINLINE ULONG r_rebar_getcount (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id
)
{
	return (ULONG)r_wnd_sendmessage (hwnd, ctrl_id, RB_GETBANDCOUNT, 0, 0);
}

FORCEINLINE LONG r_rebar_getheight (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id
)
{
	return (LONG)r_wnd_sendmessage (hwnd, ctrl_id, RB_GETBARHEIGHT, 0, 0);
}

BOOLEAN r_toolbar_addbutton (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id,
	_In_ UINT command_id,
	_In_ INT style,
	_In_opt_ LPCWSTR string,
	_In_ INT state,
	_In_ INT image_id
);

_Ret_maybenull_
PR_STRING r_toolbar_gettext (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id,
	_In_ UINT command_id
);

BOOLEAN r_toolbar_setbutton (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id,
	_In_ UINT_PTR command_id,
	_In_opt_ LPCWSTR string,
	_In_opt_ INT style,
	_In_opt_ INT state,
	_In_ INT image
);

VOID r_toolbar_setstyle (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id,
	_In_opt_ ULONG ex_style
);

FORCEINLINE BOOLEAN r_toolbar_enablebutton (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id,
	_In_ UINT_PTR command_id,
	_In_ BOOLEAN is_enable
)
{
	return (r_wnd_sendmessage (hwnd, ctrl_id, TB_ENABLEBUTTON, command_id, MAKELPARAM (is_enable, 0)) == TRUE);
}

FORCEINLINE INT r_toolbar_getbuttoncount (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id
)
{
	return (INT)r_wnd_sendmessage (hwnd, ctrl_id, TB_BUTTONCOUNT, 0, 0);
}

FORCEINLINE ULONG r_toolbar_getbuttonsize (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id
)
{
	return (ULONG)r_wnd_sendmessage (hwnd, ctrl_id, TB_GETBUTTONSIZE, 0, 0);
}

_Ret_maybenull_
FORCEINLINE HWND r_toolbar_gettooltips (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id
)
{
	return (HWND)r_wnd_sendmessage (hwnd, ctrl_id, TB_GETTOOLTIPS, 0, 0);
}

FORCEINLINE VOID r_toolbar_resize (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id
)
{
	r_wnd_sendmessage (hwnd, ctrl_id, TB_AUTOSIZE, 0, 0);
}

FORCEINLINE VOID r_toolbar_setcolorscheme (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id,
	_In_ LPCOLORSCHEME scheme
)
{
	r_wnd_sendmessage (hwnd, ctrl_id, TB_SETCOLORSCHEME, 0, (LPARAM)scheme);
}

FORCEINLINE VOID r_toolbar_setimagelist (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id,
	_In_opt_ HIMAGELIST himg
)
{
	r_wnd_sendmessage (hwnd, ctrl_id, TB_SETIMAGELIST, 0, (LPARAM)himg);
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
);

VOID r_util_templatewritestring (
	_Inout_ PBYTE_PTR ptr,
	_In_ LPCWSTR string
);

VOID r_util_templatewriteulong (
	_Inout_ PBYTE_PTR ptr,
	_In_ ULONG data
);

VOID r_util_templatewrite (
	_Inout_ PBYTE_PTR ptr,
	_In_bytecount_ (size) LPCVOID data,
	_In_ ULONG_PTR size
);

FORCEINLINE VOID r_util_templatewriteshort (
	_Inout_ PBYTE_PTR ptr,
	_In_ WORD data
)
{
	r_util_templatewrite (ptr, &data, sizeof (data));
}

FORCEINLINE VOID r_util_templatewriteulong (
	_Inout_ PBYTE_PTR ptr,
	_In_ ULONG data
)
{
	r_util_templatewrite (ptr, &data, sizeof (data));
}

VOID NTAPI r_util_cleanarray_callback (
	_In_ PVOID entry
);

VOID NTAPI r_util_cleanlist_callback (
	_In_ PVOID entry
);

VOID NTAPI r_util_cleanhashtable_callback (
	_In_ PVOID entry
);

VOID NTAPI r_util_cleanhashtablepointer_callback (
	_In_ PVOID entry
);

FORCEINLINE VOID r_ctrl_seticon2 (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id,
	_In_opt_ HICON hicon
)
{
	r_wnd_sendmessage (hwnd, ctrl_id, STM_SETICON, (WPARAM)hicon, 0);
}

FORCEINLINE VOID r_menu_addseparator (
	_In_ HMENU hmenu
)
{
	r_menu_additem (hmenu, 0, NULL);
}

FORCEINLINE BOOLEAN r_rebar_getinfo (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id,
	_In_ UINT band_id,
	_Inout_ LPREBARBANDINFOW info
)
{
	return !!r_wnd_sendmessage (hwnd, ctrl_id, RB_GETBANDINFO, (WPARAM)band_id, (LPARAM)info);
}

FORCEINLINE BOOLEAN r_rebar_setinfo (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id,
	_In_ UINT band_id,
	_In_ LPREBARBANDINFOW info
)
{
	return !!r_wnd_sendmessage (hwnd, ctrl_id, RB_SETBANDINFO, (WPARAM)band_id, (LPARAM)info);
}

FORCEINLINE BOOLEAN r_toolbar_getidealsize (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id,
	_In_ BOOL is_vertical,
	_Out_ PSIZE size
)
{
	return !!r_wnd_sendmessage (hwnd, ctrl_id, TB_GETIDEALSIZE, (WPARAM)is_vertical, (LPARAM)size);
}

FORCEINLINE VOID r_listview_scroll (
	_In_ HWND hwnd,
	_In_opt_ INT ctrl_id,
	_In_ INT position
)
{
	r_wnd_sendmessage (hwnd, ctrl_id, LVM_SCROLL, 0, (LPARAM)position);
}

FORCEINLINE VOID r_wnd_topzorder (
	_In_ HWND hwnd,
	_In_ BOOLEAN is_top
)
{
	SetWindowPos (hwnd, is_top ? HWND_TOP : HWND_BOTTOM, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
}

// the drive of a path as 0 for "a:", INT_ERROR without a drive letter
FORCEINLINE INT r_path_getdrivenumber (
	_In_ PR_STRINGREF path
)
{
	if (path->length < (2 * sizeof (WCHAR)) || path->buffer[1] != L':')
		return INT_ERROR;

	return r_str_lower (path->buffer[0]) - L'a';
}

// the stringref need not end in a null terminator, so it is copied first
FORCEINLINE BOOLEAN r_path_isnetwork (
	_In_ PR_STRINGREF path
)
{
	PR_STRING string;
	BOOLEAN result;

	string = r_obj_createstring2 (path);

	result = !!PathIsNetworkPathW (string->buffer);

	r_obj_dereference (string);

	return result;
}

FORCEINLINE LPCWSTR r_path_getbasename2 (
	_In_ LPCWSTR path
)
{
	R_STRINGREF sr;

	r_obj_initializestringref (&sr, path);

	return r_path_getbasename (&sr);
}

EXTERN_C_END
