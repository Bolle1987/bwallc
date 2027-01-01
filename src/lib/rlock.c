// rlock.c
// project sdk library
//
// Copyright (c) 2012-2025 Henry++

#include "routine.h"

BOOLEAN r_initonce_begin (
	_Inout_ PR_INITONCE init_once
)
{
	NTSTATUS status;

	status = RtlRunOnceBeginInitialize (init_once, RTL_RUN_ONCE_CHECK_ONLY, NULL);

	if (NT_SUCCESS (status))
		return FALSE;

	status = RtlRunOnceBeginInitialize (init_once, 0, NULL);

	return (status == STATUS_PENDING);
}

VOID r_freelist_initialize (
	_Out_ PR_FREE_LIST free_list,
	_In_ ULONG_PTR size,
	_In_ ULONG maximum_count
)
{
	RtlInitializeSListHead (&free_list->list_head);

	free_list->count = 0;
	free_list->size = size;
	free_list->maximum_count = maximum_count;
}

PVOID r_freelist_allocateitem (
	_Inout_ PR_FREE_LIST free_list
)
{
	PSLIST_ENTRY list_entry;
	PR_FREE_LIST_ENTRY entry;

	list_entry = RtlInterlockedPopEntrySList (&free_list->list_head);

	if (list_entry)
	{
		_InterlockedDecrement (&free_list->count);

		entry = CONTAINING_RECORD (list_entry, R_FREE_LIST_ENTRY, list_entry);

		RtlSecureZeroMemory (&entry->body, free_list->size);
	}
	else
	{
		entry = r_mem_allocate (UFIELD_OFFSET (R_FREE_LIST_ENTRY, body) + free_list->size);
	}

	return &entry->body;
}

VOID r_freelist_deleteitem (
	_Inout_ PR_FREE_LIST free_list,
	_In_ PVOID base_address
)
{
	PR_FREE_LIST_ENTRY entry;

	entry = CONTAINING_RECORD (base_address, R_FREE_LIST_ENTRY, body);

	// count may pass maximum_count under concurrency; enforcing the limit would need a lock
	if (free_list->count < free_list->maximum_count)
	{
		RtlInterlockedPushEntrySList (&free_list->list_head, &entry->list_entry);

		_InterlockedIncrement (&free_list->count);
	}
	else
	{
		r_mem_free (entry);
	}
}

// Queued lock (push lock, SRW lock) from Process Hacker (https://github.com/processhacker2/processhacker);
// the algorithm and the rules for the traversing bit are described in routine.h.

FORCEINLINE ULONG r_queuedlock_getspincount ()
{
	if (NtCurrentPeb ()->NumberOfProcessors > 1)
		return 4000;

	return 0;
}

FORCEINLINE NTSTATUS r_queuedlock_blockwaitblock (
	_Inout_ PR_QUEUED_WAIT_BLOCK wait_block,
	_In_ BOOLEAN is_spin,
	_In_opt_ PLARGE_INTEGER timeout
)
{
	NTSTATUS status;

	if (is_spin)
	{
		for (ULONG i = r_queuedlock_getspincount (); i != 0; i--)
		{
			if (!(*(volatile ULONG*)&wait_block->flags & PR_QUEUED_WAITER_SPINNING))
				return STATUS_SUCCESS;

			YieldProcessor ();
		}
	}

	if (_interlockedbittestandreset ((PLONG)&wait_block->flags, PR_QUEUED_WAITER_SPINNING_SHIFT))
	{
		status = NtWaitForKeyedEvent (r_queuedlock_getevent (), wait_block, FALSE, timeout);

		// STATUS_TIMEOUT passes NT_SUCCESS; any real failure cannot be recovered from
		if (!NT_SUCCESS (status))
			RtlRaiseStatus (status);
	}
	else
	{
		status = STATUS_SUCCESS;
	}

	return status;
}

FORCEINLINE PR_QUEUED_WAIT_BLOCK r_queuedlock_findlastwaitblock (
	_In_ ULONG_PTR value
)
{
	PR_QUEUED_WAIT_BLOCK last_wait_block;
	PR_QUEUED_WAIT_BLOCK wait_block;

	wait_block = r_queuedlock_getwaitblock (value);

	// the Last pointer set by list optimization lets the walk skip most of the wait blocks

	while (TRUE)
	{
		last_wait_block = wait_block->last_block;

		if (last_wait_block)
		{
			// Follow the Last pointer. This can mean two things: the pointer was set by list
			// optimization, or this wait block is actually the last wait block (set when it was
			// pushed onto the list).
			wait_block = last_wait_block;

			break;
		}

		wait_block = wait_block->next_block;
	}

	return wait_block;
}

_Ret_maybenull_
FORCEINLINE PR_QUEUED_WAIT_BLOCK r_queuedlock_preparetowake (
	_Inout_ PR_QUEUED_LOCK queued_lock,
	_In_ ULONG_PTR current_value,
	_In_ BOOLEAN is_ignoreowned,
	_In_ BOOLEAN is_wakeall
)
{
	PR_QUEUED_WAIT_BLOCK previous_wait_block;
	PR_QUEUED_WAIT_BLOCK first_wait_block;
	PR_QUEUED_WAIT_BLOCK last_wait_block;
	PR_QUEUED_WAIT_BLOCK wait_block;
	ULONG_PTR new_value;
	ULONG_PTR value;

	value = current_value;

	while (TRUE)
	{
		// If there are multiple shared owners, no one is going to wake waiters since the lock would
		// still be owned. Also if there are multiple shared owners they may be traversing the list.
		// While that is safe when done concurrently with list optimization, we may be removing and
		// waking waiters.
		assert (!(value & PR_QUEUED_LOCK_MULTIPLE_SHARED));
		assert (is_ignoreowned || (value & PR_QUEUED_LOCK_TRAVERSING));

		// There's no point in waking a waiter if the lock is owned. Clear the traversing bit.
		while (!is_ignoreowned && (value & PR_QUEUED_LOCK_OWNED))
		{
			new_value = value - PR_QUEUED_LOCK_TRAVERSING;

			new_value = (ULONG_PTR)_InterlockedCompareExchangePointer ((PVOID_PTR)&queued_lock->value, (PVOID)new_value, (PVOID)value);

			if (new_value == value)
				return NULL;

			value = new_value;
		}

		// Finish up any needed optimization (setting the Previous pointers) while finding the last
		// wait block.

		wait_block = r_queuedlock_getwaitblock (value);
		first_wait_block = wait_block;

		while (TRUE)
		{
			last_wait_block = wait_block->last_block;

			if (last_wait_block)
			{
				wait_block = last_wait_block;

				break;
			}

			previous_wait_block = wait_block;

			wait_block = wait_block->next_block;
			wait_block->previous_block = previous_wait_block;
		}

		// Unlink the relevant wait blocks and clear the traversing bit before we wake waiters.
		if (!is_wakeall && (wait_block->flags & PR_QUEUED_WAITER_EXCLUSIVE) && (previous_wait_block = wait_block->previous_block))
		{
			// We have an exclusive waiter and there are multiple waiters. We'll only be waking this
			// waiter.

			// Unlink the wait block from the list. Although other wait blocks may have their Last
			// pointers set to this wait block, the algorithm to find the last wait block will stop
			// here. Likewise the Next pointers are never followed beyond this point, so we don't
			// need to clear those.
			first_wait_block->last_block = previous_wait_block;

			// Make sure we only wake this waiter.
			wait_block->previous_block = NULL;

			if (!is_ignoreowned)
				InterlockedExchangeAddPointer ((PLONG_PTR)&queued_lock->value, -(LONG_PTR)PR_QUEUED_LOCK_TRAVERSING);

			break;
		}
		else
		{
			// We're waking an exclusive waiter and there is only one waiter, or we are waking a
			// shared waiter and possibly others.
			new_value = (ULONG_PTR)_InterlockedCompareExchangePointer ((PVOID_PTR)&queued_lock->value, NULL, (PVOID)value);

			if (new_value == value)
				break;

			value = new_value;
		}
	}

	return wait_block;
}

FORCEINLINE BOOLEAN r_queuedlock_pushwaitblock (
	_Inout_ PR_QUEUED_LOCK queued_lock,
	_In_ ULONG_PTR value,
	_In_ BOOLEAN is_exclusive,
	_Out_ PR_QUEUED_WAIT_BLOCK wait_block,
	_Out_ PBOOLEAN is_optimize_ptr,
	_Out_ PULONG_PTR new_value_ptr,
	_Out_ PULONG_PTR current_value_ptr
)
{
	ULONG_PTR new_value;
	BOOLEAN is_optimize = FALSE;

	wait_block->previous_block = NULL; // set later by optimization

	wait_block->flags = is_exclusive ? PR_QUEUED_WAITER_EXCLUSIVE | PR_QUEUED_WAITER_SPINNING : PR_QUEUED_WAITER_SPINNING;

	if (value & PR_QUEUED_LOCK_WAITERS)
	{
		wait_block->last_block = NULL; // set later by optimization
		wait_block->next_block = r_queuedlock_getwaitblock (value);
		wait_block->shared_owners = 0;

		// sets the traversing bit; whoever set it first optimizes the list
		new_value = ((ULONG_PTR)wait_block) | (value & PR_QUEUED_LOCK_FLAGS) | PR_QUEUED_LOCK_TRAVERSING;

		if (!(value & PR_QUEUED_LOCK_TRAVERSING))
			is_optimize = TRUE;
	}
	else
	{
		wait_block->last_block = wait_block;

		if (is_exclusive)
		{
			wait_block->shared_owners = (ULONG)r_queuedlock_getsharedowners (value);

			if (wait_block->shared_owners > 1)
			{
				new_value = ((ULONG_PTR)wait_block) | PR_QUEUED_LOCK_OWNED | PR_QUEUED_LOCK_WAITERS | PR_QUEUED_LOCK_MULTIPLE_SHARED;
			}
			else
			{
				new_value = ((ULONG_PTR)wait_block) | PR_QUEUED_LOCK_OWNED | PR_QUEUED_LOCK_WAITERS;
			}
		}
		else
		{
			// We're waiting in shared mode, which means there can't be any shared owners (otherwise
			// we would've acquired the lock already).
			wait_block->shared_owners = 0;

			new_value = ((ULONG_PTR)wait_block) | PR_QUEUED_LOCK_OWNED | PR_QUEUED_LOCK_WAITERS;
		}
	}

	new_value = (ULONG_PTR)_InterlockedCompareExchangePointer ((PVOID_PTR)&queued_lock->value, (PVOID)new_value, (PVOID)value);

	*new_value_ptr = new_value;
	*is_optimize_ptr = is_optimize;
	*current_value_ptr = new_value;

	return (new_value == value);
}

FORCEINLINE VOID r_queuedlock_optimizelist_ex (
	_Inout_ PR_QUEUED_LOCK queued_lock,
	_In_ ULONG_PTR value,
	_In_ BOOLEAN is_ignoreowned
)
{
	PR_QUEUED_WAIT_BLOCK previous_wait_block;
	PR_QUEUED_WAIT_BLOCK first_wait_block;
	PR_QUEUED_WAIT_BLOCK last_wait_block;
	PR_QUEUED_WAIT_BLOCK wait_block;
	ULONG_PTR current_value;
	ULONG_PTR new_value;

	current_value = value;

	while (TRUE)
	{
		assert (value & PR_QUEUED_LOCK_TRAVERSING);

		if (!is_ignoreowned && !(current_value & PR_QUEUED_LOCK_OWNED))
		{
			// Someone has requested that we wake waiters.
			r_queuedlock_wake (queued_lock, current_value, FALSE, FALSE);

			break;
		}

		wait_block = r_queuedlock_getwaitblock (current_value);
		first_wait_block = wait_block;

		while (TRUE)
		{
			last_wait_block = wait_block->last_block;

			if (last_wait_block)
			{
				// Save a pointer to the last wait block in the first wait block and stop
				// optimizing.
				//
				// We don't need to continue setting Previous pointers because the last optimization
				// run would have set them already.

				first_wait_block->last_block = last_wait_block;

				break;
			}

			previous_wait_block = wait_block;

			wait_block = wait_block->next_block;
			wait_block->previous_block = previous_wait_block;
		}

		new_value = current_value - PR_QUEUED_LOCK_TRAVERSING;
		new_value = (ULONG_PTR)_InterlockedCompareExchangePointer ((PVOID_PTR)&queued_lock->value, (PVOID)new_value, (PVOID)current_value);

		if (new_value == current_value)
			break;

		current_value = new_value;
	}
}

FORCEINLINE VOID r_queuedlock_unblockwaitblock (
	_Inout_ PR_QUEUED_WAIT_BLOCK wait_block
)
{
	NTSTATUS status;

	if (!_interlockedbittestandreset ((PLONG)&wait_block->flags, PR_QUEUED_WAITER_SPINNING_SHIFT))
	{
		status = NtReleaseKeyedEvent (r_queuedlock_getevent (), wait_block, FALSE, NULL);

		if (!NT_SUCCESS (status))
			RtlRaiseStatus (status);
	}
}

HANDLE r_queuedlock_getevent ()
{
	static R_INITONCE init_once = PR_INITONCE_INIT;
	static HANDLE hevent = NULL;

	NTSTATUS status;

	if (r_initonce_begin (&init_once))
	{
		status = NtCreateKeyedEvent (&hevent, KEYEDEVENT_ALL_ACCESS, NULL, 0);

		if (!NT_SUCCESS (status))
			RtlRaiseStatus (status);

		r_initonce_end (&init_once);
	}

	return hevent;
}

VOID FASTCALL r_queuedlock_acquireexclusive_ex (
	_Inout_ PR_QUEUED_LOCK queued_lock
)
{
	R_QUEUED_WAIT_BLOCK wait_block;
	ULONG_PTR current_value;
	ULONG_PTR new_value;
	ULONG_PTR value;
	BOOLEAN is_optimize;

	value = queued_lock->value;

	while (TRUE)
	{
		if (!(value & PR_QUEUED_LOCK_OWNED))
		{
			new_value = (ULONG_PTR)_InterlockedCompareExchangePointer ((PVOID_PTR)&queued_lock->value, (PVOID)(value + PR_QUEUED_LOCK_OWNED), (PVOID)value);

			if (new_value == value)
				break;
		}
		else
		{
			if (r_queuedlock_pushwaitblock (queued_lock, value, TRUE, &wait_block, &is_optimize, &new_value, &current_value))
			{
				if (is_optimize)
					r_queuedlock_optimizelist (queued_lock, current_value);

				r_queuedlock_blockwaitblock (&wait_block, TRUE, NULL);
			}
		}

		value = new_value;
	}
}

VOID FASTCALL r_queuedlock_acquireshared_ex (
	_Inout_ PR_QUEUED_LOCK queued_lock
)
{
	R_QUEUED_WAIT_BLOCK wait_block;
	ULONG_PTR current_value;
	ULONG_PTR new_value;
	ULONG_PTR value;
	BOOLEAN is_optimize;

	value = queued_lock->value;

	while (TRUE)
	{
		// not while there are waiters: exclusive acquires go first, and the shared owners count then lies in
		// the last wait block, which cannot be found here quickly and safely
		if (!(value & PR_QUEUED_LOCK_WAITERS) && (!(value & PR_QUEUED_LOCK_OWNED) || (r_queuedlock_getsharedowners (value) > 0)))
		{
			new_value = (value + PR_QUEUED_LOCK_SHARED_INC) | PR_QUEUED_LOCK_OWNED;

			new_value = (ULONG_PTR)_InterlockedCompareExchangePointer ((PVOID_PTR)&queued_lock->value, (PVOID)new_value, (PVOID)value);

			if (new_value == value)
				break;
		}
		else
		{
			if (r_queuedlock_pushwaitblock (queued_lock, value, FALSE, &wait_block, &is_optimize, &new_value, &current_value))
			{
				if (is_optimize)
					r_queuedlock_optimizelist (queued_lock, current_value);

				r_queuedlock_blockwaitblock (&wait_block, TRUE, NULL);
			}
		}

		value = new_value;
	}
}

VOID FASTCALL r_queuedlock_releaseshared_ex (
	_Inout_ PR_QUEUED_LOCK queued_lock
)
{
	PR_QUEUED_WAIT_BLOCK wait_lock;
	ULONG_PTR current_value;
	ULONG_PTR new_value;
	ULONG_PTR value;

	value = queued_lock->value;

	while (!(value & PR_QUEUED_LOCK_WAITERS))
	{
		assert (value & PR_QUEUED_LOCK_OWNED);
		assert ((value & PR_QUEUED_LOCK_WAITERS) || (r_queuedlock_getsharedowners (value) > 0));

		if (r_queuedlock_getsharedowners (value) > 1)
		{
			new_value = value - PR_QUEUED_LOCK_SHARED_INC;
		}
		else
		{
			new_value = 0;
		}

		new_value = (ULONG_PTR)_InterlockedCompareExchangePointer ((PVOID_PTR)&queued_lock->value, (PVOID)new_value, (PVOID)value);

		if (new_value == value)
			return;

		value = new_value;
	}

	if (value & PR_QUEUED_LOCK_MULTIPLE_SHARED)
	{
		wait_lock = r_queuedlock_findlastwaitblock (value);

		if ((ULONG)_InterlockedDecrement ((PLONG)&wait_lock->shared_owners) > 0)
			return;
	}

	while (TRUE)
	{
		if (value & PR_QUEUED_LOCK_TRAVERSING)
		{
			new_value = value & ~(PR_QUEUED_LOCK_OWNED | PR_QUEUED_LOCK_MULTIPLE_SHARED);

			new_value = (ULONG_PTR)_InterlockedCompareExchangePointer ((PVOID_PTR)&queued_lock->value, (PVOID)new_value, (PVOID)value);

			if (new_value == value)
				break;
		}
		else
		{
			new_value = (value & ~(PR_QUEUED_LOCK_OWNED | PR_QUEUED_LOCK_MULTIPLE_SHARED)) | PR_QUEUED_LOCK_TRAVERSING;

			current_value = new_value;

			new_value = (ULONG_PTR)_InterlockedCompareExchangePointer ((PVOID_PTR)&queued_lock->value, (PVOID)new_value, (PVOID)value);

			if (new_value == value)
			{
				r_queuedlock_wake (queued_lock, current_value, FALSE, FALSE);

				break;
			}
		}

		value = new_value;
	}
}

VOID FASTCALL r_queuedlock_optimizelist (
	_Inout_ PR_QUEUED_LOCK queued_lock,
	_In_ ULONG_PTR value
)
{
	r_queuedlock_optimizelist_ex (queued_lock, value, FALSE);
}

VOID FASTCALL r_queuedlock_wake (
	_Inout_ PR_QUEUED_LOCK queued_lock,
	_In_ ULONG_PTR value,
	_In_ BOOLEAN is_ignoreowned,
	_In_ BOOLEAN is_wakeall
)
{
	PR_QUEUED_WAIT_BLOCK previous_wait_block;
	PR_QUEUED_WAIT_BLOCK wait_block;

	wait_block = r_queuedlock_preparetowake (queued_lock, value, is_ignoreowned, is_wakeall);

	while (wait_block)
	{
		previous_wait_block = wait_block->previous_block;

		r_queuedlock_unblockwaitblock (wait_block);

		wait_block = previous_wait_block;
	}
}

VOID FASTCALL r_queuedlock_wakeforrelease (
	_Inout_ PR_QUEUED_LOCK queued_lock,
	_In_ ULONG_PTR value
)
{
	ULONG_PTR current_value;
	ULONG_PTR new_value;

	new_value = value + PR_QUEUED_LOCK_TRAVERSING;

	current_value = (ULONG_PTR)_InterlockedCompareExchangePointer ((PVOID_PTR)&queued_lock->value, (PVOID)new_value, (PVOID)value);

	if (current_value == value)
		r_queuedlock_wake (queued_lock, new_value, FALSE, FALSE);
}

VOID FASTCALL r_condition_pulse (
	_Inout_ PR_CONDITION condition
)
{
	if (condition->value & PR_QUEUED_LOCK_WAITERS)
		r_queuedlock_wake (condition, condition->value, TRUE, FALSE);
}

VOID FASTCALL r_condition_waitfor (
	_Inout_ PR_CONDITION condition,
	_Inout_ PR_QUEUED_LOCK queued_lock
)
{
	R_QUEUED_WAIT_BLOCK wait_block;
	ULONG_PTR current_value;
	ULONG_PTR value;
	BOOLEAN is_optimize = FALSE;

	value = condition->value;

	while (TRUE)
	{
		if (r_queuedlock_pushwaitblock (condition, value, TRUE, &wait_block, &is_optimize, &value, &current_value))
		{
			if (is_optimize)
				r_queuedlock_optimizelist_ex (condition, current_value, TRUE);

			r_queuedlock_releaseexclusive (queued_lock);

			r_queuedlock_blockwaitblock (&wait_block, FALSE, NULL);

			r_queuedlock_acquireexclusive_ex (queued_lock);

			break;
		}
	}
}

BOOLEAN FASTCALL r_protection_acquire_ex (
	_Inout_ PR_RUNDOWN_PROTECT protection
)
{
	ULONG_PTR new_value;
	ULONG_PTR value;

	while (TRUE)
	{
		value = protection->value;

		if (value & PR_RUNDOWN_ACTIVE)
			return FALSE;

		new_value = (ULONG_PTR)_InterlockedCompareExchangePointer ((PVOID_PTR)&protection->value, (PVOID)(value + PR_RUNDOWN_REF_INC), (PVOID)value);

		if (new_value == value)
			return TRUE;
	}
}

VOID FASTCALL r_protection_release_ex (
	_Inout_ PR_RUNDOWN_PROTECT protection
)
{
	PR_RUNDOWN_WAIT_BLOCK wait_block;
	ULONG_PTR new_value;
	ULONG_PTR value;

	while (TRUE)
	{
		value = protection->value;

		if (value & PR_RUNDOWN_ACTIVE)
		{
			// Since rundown is active, the reference count has been moved to the waiter's wait
			// block. If we are the last user, we must wake up the waiter.

			wait_block = (PR_RUNDOWN_WAIT_BLOCK)(value & ~PR_RUNDOWN_ACTIVE);

			// after the last decrement the waiter may have left its stack frame with the wait block; waking
			// only uses the address
			if (InterlockedDecrementPointer (&wait_block->count) == 0)
				RtlWakeAddressAll ((PVOID)&wait_block->count);

			break;
		}
		else
		{
			new_value = (ULONG_PTR)_InterlockedCompareExchangePointer ((PVOID_PTR)&protection->value, (PVOID)(value - PR_RUNDOWN_REF_INC), (PVOID)value);

			if (new_value == value)
				break;
		}
	}
}

VOID FASTCALL r_protection_waitfor_ex (
	_Inout_ PR_RUNDOWN_PROTECT protection
)
{
	R_RUNDOWN_WAIT_BLOCK wait_block = {0};
	ULONG_PTR new_value;
	ULONG_PTR value;
	ULONG_PTR count;

	value = (ULONG_PTR)_InterlockedCompareExchangePointer ((PVOID_PTR)&protection->value, IntToPtr (PR_RUNDOWN_ACTIVE), NULL);

	if (value == 0 || value == PR_RUNDOWN_ACTIVE)
		return;

	while (TRUE)
	{
		value = protection->value;
		count = value >> PR_RUNDOWN_REF_SHIFT;

		wait_block.count = count;

		new_value = (ULONG_PTR)_InterlockedCompareExchangePointer ((PVOID_PTR)&protection->value, (PVOID)((ULONG_PTR)&wait_block | PR_RUNDOWN_ACTIVE), (PVOID)value);

		if (new_value == value)
		{
			while ((count = wait_block.count) != 0)
				RtlWaitOnAddress (&wait_block.count, &count, sizeof (count), NULL);

			break;
		}
	}
}

PR_FREE_LIST r_workqueue_getfreelist ()
{
	static R_INITONCE init_once = PR_INITONCE_INIT;
	static R_FREE_LIST free_list = {0};

	if (r_initonce_begin (&init_once))
	{
		r_freelist_initialize (&free_list, sizeof (R_WORKQUEUE_ITEM), 128);

		r_initonce_end (&init_once);
	}

	return &free_list;
}

HANDLE r_workqueue_getsemaphore (
	_Inout_ PR_WORKQUEUE work_queue
)
{
	HANDLE hsemaphore;

	hsemaphore = work_queue->hsemaphore;

	if (!hsemaphore)
	{
		NtCreateSemaphore (&hsemaphore, SEMAPHORE_ALL_ACCESS, NULL, 0, MAXLONG);

		assert (hsemaphore);

		if (_InterlockedCompareExchangePointer (&work_queue->hsemaphore, hsemaphore, NULL) != NULL)
		{
			NtClose (hsemaphore);

			hsemaphore = work_queue->hsemaphore;
		}
	}

	return hsemaphore;
}

VOID r_workqueue_initialize (
	_Out_ PR_WORKQUEUE work_queue,
	_In_ ULONG maximum_threads,
	_In_opt_ PR_ENVIRONMENT environment,
	_In_opt_ LPCWSTR thread_name
)
{
	RtlSecureZeroMemory (work_queue, sizeof (R_WORKQUEUE));

	InitializeListHead (&work_queue->queue_list_head);

	r_queuedlock_initialize (&work_queue->queue_lock);
	r_queuedlock_initialize (&work_queue->state_lock);

	r_protection_initialize (&work_queue->rundown_protect);

	r_condition_initialize (&work_queue->queue_empty_condition);

	if (environment)
	{
		RtlCopyMemory (&work_queue->environment, environment, sizeof (R_ENVIRONMENT));
	}
	else
	{
		r_sys_setenvironment (&work_queue->environment, THREAD_PRIORITY_NORMAL, IoPriorityNormal, MEMORY_PRIORITY_NORMAL);
	}

	work_queue->thread_name = thread_name ? r_obj_createstring (thread_name) : NULL;

	work_queue->maximum_threads = maximum_threads;
	work_queue->minimum_threads = 0;

	work_queue->hsemaphore = NULL;

	work_queue->current_threads = 0;
	work_queue->busy_count = 0;

	work_queue->is_terminating = FALSE;
}

VOID r_workqueue_destroy (
	_Inout_ PR_WORKQUEUE work_queue
)
{
	PR_WORKQUEUE_ITEM work_queue_item;
	PLIST_ENTRY list_entry;

	work_queue->is_terminating = TRUE;

	MemoryBarrier ();

	if (work_queue->hsemaphore)
		NtReleaseSemaphore (work_queue->hsemaphore, work_queue->current_threads, NULL);

	r_protection_waitfor (&work_queue->rundown_protect);

	list_entry = work_queue->queue_list_head.Flink;

	while (list_entry != &work_queue->queue_list_head)
	{
		work_queue_item = CONTAINING_RECORD (list_entry, R_WORKQUEUE_ITEM, list_entry);

		list_entry = list_entry->Flink;

		r_workqueue_destroyitem (work_queue_item);
	}

	SAFE_DELETE_HANDLE (work_queue->hsemaphore);

	if (work_queue->thread_name)
		r_obj_clearreference (&work_queue->thread_name);
}

PR_WORKQUEUE_ITEM r_workqueue_createitem (
	_In_ PR_WORKQUEUE_FUNCTION base_address,
	_In_opt_ PVOID context
)
{
	PR_WORKQUEUE_ITEM work_queue_item;
	PR_FREE_LIST free_list;

	free_list = r_workqueue_getfreelist ();

	work_queue_item = r_freelist_allocateitem (free_list);

	work_queue_item->base_address = base_address;
	work_queue_item->context = context;

	return work_queue_item;
}

VOID r_workqueue_destroyitem (
	_In_ PR_WORKQUEUE_ITEM work_queue_item
)
{
	PR_FREE_LIST free_list;

	free_list = r_workqueue_getfreelist ();

	r_freelist_deleteitem (free_list, work_queue_item);
}

NTSTATUS NTAPI r_workqueue_threadproc (
	_In_ PVOID arglist
)
{
	PR_WORKQUEUE_ITEM work_queue_item;
	PR_WORKQUEUE work_queue;
	PLIST_ENTRY list_entry;
	BOOLEAN is_terminate;
	NTSTATUS status;

	work_queue = (PR_WORKQUEUE)arglist;

	while (TRUE)
	{
		if (work_queue->current_threads > work_queue->maximum_threads)
		{
			is_terminate = FALSE;

			r_queuedlock_acquireexclusive (&work_queue->state_lock);

			if (work_queue->current_threads > work_queue->maximum_threads && work_queue->current_threads > work_queue->minimum_threads)
			{
				work_queue->current_threads -= 1;

				is_terminate = TRUE;
			}

			r_queuedlock_releaseexclusive (&work_queue->state_lock);

			if (is_terminate)
				break;
		}

		if (!work_queue->is_terminating)
		{
			status = r_sys_waitforsingleobject (r_workqueue_getsemaphore (work_queue), 7500);
		}
		else
		{
			status = STATUS_UNSUCCESSFUL;
		}

		if (status == STATUS_WAIT_0 && !work_queue->is_terminating)
		{
			r_queuedlock_acquireexclusive (&work_queue->queue_lock);

			list_entry = RemoveHeadList (&work_queue->queue_list_head);

			if (IsListEmpty (&work_queue->queue_list_head))
				r_condition_pulse (&work_queue->queue_empty_condition);

			r_queuedlock_releaseexclusive (&work_queue->queue_lock);

			if (list_entry != &work_queue->queue_list_head)
			{
				work_queue_item = CONTAINING_RECORD (list_entry, R_WORKQUEUE_ITEM, list_entry);

				work_queue_item->base_address (work_queue_item->context);

				// the item only counts as finished here, not when it was removed from the list
				// above, so waiters are signalled only now
				if (!_InterlockedDecrement (&work_queue->busy_count))
				{
					r_queuedlock_acquireexclusive (&work_queue->queue_lock);

					r_condition_pulse (&work_queue->queue_empty_condition);

					r_queuedlock_releaseexclusive (&work_queue->queue_lock);
				}

				r_workqueue_destroyitem (work_queue_item);
			}
		}
		else
		{
			is_terminate = FALSE;

			r_queuedlock_acquireexclusive (&work_queue->state_lock);

			if (work_queue->is_terminating || work_queue->current_threads > work_queue->minimum_threads)
			{
				work_queue->current_threads -= 1;

				is_terminate = TRUE;
			}

			r_queuedlock_releaseexclusive (&work_queue->state_lock);

			if (is_terminate)
				break;
		}
	}

	r_protection_release (&work_queue->rundown_protect);

	return STATUS_SUCCESS;
}

VOID NTAPI r_workqueue_queueitem (
	_Inout_ PR_WORKQUEUE work_queue,
	_In_ PR_WORKQUEUE_FUNCTION function_address,
	_In_opt_ PVOID context
)
{
	PR_WORKQUEUE_ITEM work_queue_item;
	NTSTATUS status;

	work_queue_item = r_workqueue_createitem (function_address, context);

	r_queuedlock_acquireexclusive (&work_queue->queue_lock);

	InsertTailList (&work_queue->queue_list_head, &work_queue_item->list_entry);

	_InterlockedIncrement (&work_queue->busy_count);

	r_queuedlock_releaseexclusive (&work_queue->queue_lock);

	NtReleaseSemaphore (r_workqueue_getsemaphore (work_queue), 1, NULL);

	if (work_queue->busy_count >= work_queue->current_threads && work_queue->current_threads < work_queue->maximum_threads)
	{
		r_queuedlock_acquireexclusive (&work_queue->state_lock);

		if (work_queue->current_threads < work_queue->maximum_threads)
		{
			// Make sure the structure doesn't get deleted while the thread is running.
			if (r_protection_acquire (&work_queue->rundown_protect))
			{
				status = r_sys_createthread (NULL, NtCurrentProcess (), &r_workqueue_threadproc, work_queue, &work_queue->environment, r_obj_getstring (work_queue->thread_name));

				if (NT_SUCCESS (status))
				{
					work_queue->current_threads += 1;
				}
				else
				{
					r_protection_release (&work_queue->rundown_protect);
				}
			}
		}

		r_queuedlock_releaseexclusive (&work_queue->state_lock);
	}
}

VOID r_workqueue_waitforfinish (
	_Inout_ PR_WORKQUEUE work_queue
)
{
	r_queuedlock_acquireexclusive (&work_queue->queue_lock);

	// an item that was already dequeued is still running, so busy_count has to
	// be taken into account as well.
	while (!IsListEmpty (&work_queue->queue_list_head) || work_queue->busy_count > 0)
	{
		r_condition_waitfor (&work_queue->queue_empty_condition, &work_queue->queue_lock);
	}

	r_queuedlock_releaseexclusive (&work_queue->queue_lock);
}

// TRUE for "Global\name", which goes to the machine-wide namespace as with win32; every other name
// stays in the namespace of the caller's session
static BOOLEAN r_mutant_getobjectname (
	_In_ LPWSTR name,
	_Out_writes_ (buffer_length) LPWSTR buffer,
	_In_ ULONG_PTR buffer_length
)
{
	R_STRINGREF sr;

	r_obj_initializestringref (&sr, name);

	if (r_str_isstartswith2 (&sr, L"Global\\", TRUE))
	{
		r_str_printf (buffer, buffer_length, L"\\BaseNamedObjects\\%s", name + 7);

		return TRUE;
	}

	r_str_printf (buffer, buffer_length, L"\\Sessions\\%u\\BaseNamedObjects\\%s", NtCurrentPeb ()->SessionId, name);

	return FALSE;
}

_When_ (NT_SUCCESS (return), _Acquires_lock_ (*out_buffer))
NTSTATUS r_mutant_create (
	_In_ LPWSTR name,
	_In_ ULONG desired_access,
	_In_ BOOLEAN is_initowner,
	_Out_ PHANDLE out_buffer
)
{
	PSECURITY_DESCRIPTOR security_descriptor = NULL;
	OBJECT_ATTRIBUTES oa = {0};
	UNICODE_STRING us;
	WCHAR buffer[128];
	HANDLE hmutex;
	BOOLEAN is_global;
	NTSTATUS status;

	is_global = r_mutant_getobjectname (name, buffer, RTL_NUMBER_OF (buffer));

	r_obj_initializeunicodestring (&us, buffer);

	// with the default dacl of an elevated creator only administrators could open a machine-wide mutant.
	// Signed-in users get READ_CONTROL | MUTANT_QUERY_STATE (0x20001) to tell that it exists and whether it
	// is held, but no SYNCHRONIZE: waiting on a free mutant would take it and keep every later start out.
	if (is_global)
	{
		if (!ConvertStringSecurityDescriptorToSecurityDescriptorW (L"D:(A;;GA;;;SY)(A;;GA;;;BA)(A;;0x20001;;;AU)", SDDL_REVISION_1, &security_descriptor, NULL))
			security_descriptor = NULL;
	}

	InitializeObjectAttributes (&oa, &us, OBJ_CASE_INSENSITIVE | OBJ_OPENIF, NULL, security_descriptor);

	status = NtCreateMutant (&hmutex, desired_access, &oa, is_initowner);

	if (security_descriptor)
		LocalFree (security_descriptor);

	if (NT_SUCCESS (status))
	{
		*out_buffer = hmutex;
	}
	else
	{
		*out_buffer = NULL;
	}

	return status;
}

_Success_ (NT_SUCCESS (return))
NTSTATUS r_mutant_open (
	_In_ LPWSTR name,
	_In_ ULONG desired_access,
	_Out_ PHANDLE out_buffer
)
{
	OBJECT_ATTRIBUTES oa = {0};
	UNICODE_STRING us;
	WCHAR buffer[128];
	HANDLE hmutex;
	NTSTATUS status;

	r_mutant_getobjectname (name, buffer, RTL_NUMBER_OF (buffer));

	r_obj_initializeunicodestring (&us, buffer);

	InitializeObjectAttributes (&oa, &us, OBJ_CASE_INSENSITIVE | OBJ_OPENIF, NULL, NULL);

	status = NtOpenMutant (&hmutex, desired_access, &oa);

	if (NT_SUCCESS (status))
	{
		*out_buffer = hmutex;
	}
	else
	{
		*out_buffer = NULL;
	}

	return status;
}

_When_ (NT_SUCCESS (return), _Releases_lock_ (*hmutex))
NTSTATUS r_mutant_destroy (
	_Inout_ PHANDLE hmutex
)
{
	HANDLE original_mutex;
	NTSTATUS status;

	original_mutex = *hmutex;

	status = NtReleaseMutant (original_mutex, NULL);

	if (NT_SUCCESS (status))
	{
		*hmutex = NULL;

		NtClose (original_mutex);
	}

	return status;
}
