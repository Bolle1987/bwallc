// Copyright (c) 2027 Bolle - https://github.com/Bolle1987
// simplewall: Copyright (c) 2016-2026 Henry++

#include "lib/routine.h"
#include "core/apptimer.h"
#include "res/resource.h"
#include "app/app_frame.h"
#include "app/messages.h"
#include "core/appinfo.h"
#include "core/config_keys.h"
#include "core/events.h"
#include "core/model.h"
#include "core/rulesfile.h"
#include "core/state.h"
#include "wfp/wfp.h"

BOOLEAN apptimer_isanyactive ()
{
	PITEM_APP ptr_app = NULL;
	ULONG_PTR enum_key = 0;

	r_queuedlock_acquireshared (&lock_apps);

	while (r_obj_enumhashtablepointer (g_apps_table, (PVOID_PTR)&ptr_app, NULL, &enum_key))
	{
		if (apptimer_isset (ptr_app))
		{
			r_queuedlock_releaseshared (&lock_apps);

			return TRUE;
		}
	}

	r_queuedlock_releaseshared (&lock_apps);

	return FALSE;
}

_Ret_maybenull_
PR_STRING apptimer_formatinterval (
	_In_ LONG64 seconds
)
{
	PR_STRING hours_string;
	PR_STRING minutes_string;
	PR_STRING string;
	LONG64 minutes;
	LONG64 hours;

	if (seconds < 0)
		seconds = 0;

	if (seconds < 60)
		return r_format_string (r_locale_getformat (IDS_TIMER_SECONDS, L"%u"), (ULONG)seconds);

	minutes = (seconds + 59) / 60;
	hours = minutes / 60;
	minutes %= 60;

	if (!hours)
		return r_format_string (r_locale_getformat (IDS_TIMER_MINUTES, L"%u"), (ULONG)minutes);

	hours_string = r_format_string (r_locale_getformat (IDS_TIMER_HOURS, L"%u"), (ULONG)hours);

	if (!minutes || !hours_string)
		return hours_string;

	minutes_string = r_format_string (r_locale_getformat (IDS_TIMER_MINUTES, L"%u"), (ULONG)minutes);

	if (!minutes_string)
		return hours_string;

	string = r_obj_concatstrings (3, hours_string->buffer, L" ", minutes_string->buffer);

	r_obj_dereference (hours_string);
	r_obj_dereference (minutes_string);

	return string;
}

static R_QUEUED_LOCK s_timer_lock = PR_QUEUED_LOCK_INIT;

// The caller holds s_timer_lock exclusively.
static PTP_TIMER apptimer_clearentry (
	_Inout_ PITEM_APP ptr_app
)
{
	ptr_app->is_enabled = FALSE;
	ptr_app->is_haveerrors = FALSE;
	ptr_app->timer = 0;

	return (PTP_TIMER)_InterlockedExchangePointer ((volatile PVOID_PTR)&ptr_app->htimer, NULL);
}

BOOLEAN apptimer_isset (
	_In_ PITEM_APP ptr_app
)
{
	BOOLEAN is_set;

	r_queuedlock_acquireshared (&s_timer_lock);
	is_set = ptr_app->htimer && IsThreadpoolTimerSet (ptr_app->htimer);
	r_queuedlock_releaseshared (&s_timer_lock);

	return is_set;
}

VOID apptimer_snapshot (
	_In_ PITEM_APP ptr_app,
	_Out_ PBOOLEAN enabled,
	_Out_ PLONG64 deadline,
	_Out_opt_ PLONG changed
)
{
	r_queuedlock_acquireshared (&s_timer_lock);
	*enabled = !!ptr_app->is_enabled;
	*deadline = *enabled ? ptr_app->timer : 0;
	if (changed)
		*changed = ptr_app->is_filechanged;
	r_queuedlock_releaseshared (&s_timer_lock);
}

VOID apptimer_edit (
	_Inout_ PITEM_APP ptr_app,
	_In_ BOOLEAN enabled,
	_In_ LONG64 deadline,
	_In_ LONG changed,
	_In_opt_ PR_STRING original_hash,
	_In_ BOOLEAN requested
)
{
	PTP_TIMER timer = NULL;

	BOOLEAN modified = FALSE;

	if (requested == enabled)
		return;

	r_queuedlock_acquireshared (&lock_apps);
	r_queuedlock_acquireexclusive (&s_timer_lock);
	if (!!ptr_app->is_enabled == enabled && ptr_app->timer == deadline && ptr_app->is_filechanged == changed &&
		(!deadline || deadline > r_unixtime_now ()) &&
		(!requested || !original_hash || (ptr_app->hash && r_str_isequal (&ptr_app->hash->sr, &original_hash->sr, TRUE))))
	{
		timer = apptimer_clearentry (ptr_app);
		ptr_app->is_enabled = requested;
		modified = TRUE;
		if (requested)
			_InterlockedExchange (&ptr_app->is_filechanged, 0);
	}
	r_queuedlock_releaseexclusive (&s_timer_lock);
	r_queuedlock_releaseshared (&lock_apps);

	r_threadpooltimer_destroy (&timer);

	if (modified)
		events_post (WM_MODEL_APPS, MODEL_CHANGE_CHANGED, ptr_app->app_hash);
}

static VOID apptimer_schedule (
	_Inout_ PITEM_APP ptr_app,
	_In_ LONG64 deadline,
	_In_ BOOLEAN restore
)
{
	LARGE_INTEGER timestamp;
	FILETIME file_time;
	PTP_TIMER timer = NULL;
	PTP_TIMER previous;
	NTSTATUS status;

	r_queuedlock_acquireexclusive (&s_timer_lock);

	if (restore)
	{
		deadline = ptr_app->timer;

		if (!deadline || !ptr_app->is_enabled || ptr_app->htimer)
		{
			r_queuedlock_releaseexclusive (&s_timer_lock);
			return;
		}
	}

	status = deadline <= r_unixtime_now () ? STATUS_TIMEOUT :
		TpAllocTimer (&timer, &apptimer_callback, ULongToPtr (ptr_app->app_hash), NULL);

	if (status != STATUS_SUCCESS)
	{
		previous = apptimer_clearentry (ptr_app);
		r_queuedlock_releaseexclusive (&s_timer_lock);
		r_threadpooltimer_destroy (&previous);

		if (!NT_SUCCESS (status))
			r_log (LOG_LEVEL_ERROR, NULL, L"TpAllocTimer", status, NULL);

		return;
	}

	r_unixtime_to_filetime (deadline, &file_time);
	r_calc_filetime2largeinteger (&file_time, &timestamp);

	previous = (PTP_TIMER)_InterlockedExchangePointer ((volatile PVOID_PTR)&ptr_app->htimer, timer);
	ptr_app->is_enabled = TRUE;
	ptr_app->timer = deadline;
	TpSetTimer (timer, &timestamp, 0, 0);
	r_queuedlock_releaseexclusive (&s_timer_lock);

	// No wait: an entered old callback observes a different current handle and returns.
	if (previous)
	{
		TpSetTimer (previous, NULL, 0, 0);
		TpReleaseTimer (previous);
	}
}

VOID apptimer_restore (
	_Inout_ PITEM_APP ptr_app
)
{
	apptimer_schedule (ptr_app, 0, TRUE);
}

VOID apptimer_set (
	_Inout_ PITEM_APP ptr_app,
	_In_ LONG64 seconds
)
{
	apptimer_schedule (ptr_app, seconds > 0 ? r_unixtime_now () + seconds : 0, FALSE);
}

VOID apptimer_reset (
	_Inout_ PITEM_APP ptr_app
)
{
	PTP_TIMER timer;

	r_queuedlock_acquireexclusive (&s_timer_lock);
	timer = apptimer_clearentry (ptr_app);
	r_queuedlock_releaseexclusive (&s_timer_lock);

	r_threadpooltimer_destroy (&timer);
}

// for the destructor of the entry, which can run under lock_apps exclusive (rulesfile_refresh):
// a running callback waits for lock_apps in rulesfile_getappitem, so waiting for it here would
// never end. The pool frees the timer once that callback has returned.
VOID apptimer_release (
	_Inout_ PITEM_APP ptr_app
)
{
	PTP_TIMER timer;

	r_queuedlock_acquireexclusive (&s_timer_lock);
	timer = (PTP_TIMER)_InterlockedExchangePointer ((volatile PVOID_PTR)&ptr_app->htimer, NULL);
	r_queuedlock_releaseexclusive (&s_timer_lock);

	if (timer)
	{
		TpSetTimer (timer, NULL, 0, 0);
		TpReleaseTimer (timer);
	}
}

VOID NTAPI apptimer_callback (
	_Inout_ PTP_CALLBACK_INSTANCE instance,
	_Inout_opt_ PVOID context,
	_Inout_ PTP_TIMER timer
)
{
	WCHAR buffer[0x100];
	PR_STRING display_name;
	PITEM_APP ptr_app;
	PR_LIST rules;
	HWND hwnd;
	ULONG icon_id = NIIF_INFO;
	HRESULT status;

	TpCallbackMayRunLong (instance);

	ptr_app = rulesfile_getappitem (PtrToUlong (context));

	if (!ptr_app)
		return;

	status = CoInitializeEx (NULL, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);

	if (FAILED (status))
		r_log (LOG_LEVEL_ERROR, NULL, L"CoInitializeEx", status, NULL);

	hwnd = app_frame_gethwnd ();

	r_queuedlock_acquireexclusive (&s_timer_lock);

	if (ptr_app->htimer != timer || !ptr_app->timer)
	{
		r_queuedlock_releaseexclusive (&s_timer_lock);

		if (status == S_OK || status == S_FALSE)
			CoUninitialize ();

		r_obj_dereference (ptr_app);
		return;
	}

	timer = apptimer_clearentry (ptr_app);
	r_queuedlock_releaseexclusive (&s_timer_lock);

	// The firing was claimed before disassociating, so its handle cannot be reused meanwhile.
	DisassociateCurrentThreadFromCallback (instance);
	r_threadpooltimer_destroy (&timer);

	rules = r_obj_createlist (0x01, NULL);

	r_obj_addlistitem (rules, ptr_app, NULL);

	wfp_createappfilters (wfp_getenginehandle (), rules, DBG_ARG, FALSE);

	events_post (WM_MODEL_APPS, MODEL_CHANGE_CHANGED, ptr_app->app_hash);

	rulesfile_save (hwnd);

	if (!r_config_getboolean (CFG_NOTIFICATIONS_SOUND, TRUE, NULL))
		icon_id |= NIIF_NOSOUND;

	display_name = appinfo_getdisplayname (ptr_app);

	r_str_printf (buffer, RTL_NUMBER_OF (buffer), L"%s - %s", r_app_getname (), r_obj_getstringordefault (display_name, L"<noname>"));

	r_tray_popup (hwnd, &GUID_TrayIcon, icon_id, buffer, r_locale_getstring (IDS_STATUS_TIMER_DONE));

	if (display_name)
		r_obj_dereference (display_name);

	if (status == S_OK || status == S_FALSE)
		CoUninitialize ();

	// the app may have been deleted (or the rules file reloaded) meanwhile, so this can be the
	// last reference; the destructor releases the timer without waiting (apptimer_release)
	r_obj_dereference (ptr_app);
	r_obj_dereference (rules);
}
