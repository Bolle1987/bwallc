// Copyright (c) 2027 Bolle - https://github.com/Bolle1987

#include "ui/notifications.h"

PR_STRING notifications_getsoundpath (_In_ PR_STRING (*lookup) (VOID))
{
	static R_QUEUED_LOCK cached_lock = PR_QUEUED_LOCK_INIT;
	static PR_STRING cached_path = NULL;
	PR_STRING current_path;

	r_queuedlock_acquireexclusive (&cached_lock);

	if (r_obj_isstringempty (cached_path) || !r_fs_exists (&cached_path->sr))
		r_obj_movereference ((PVOID_PTR)&cached_path, lookup ());

	current_path = r_obj_referencesafe (cached_path);
	r_queuedlock_releaseexclusive (&cached_lock);
	return current_path;
}
