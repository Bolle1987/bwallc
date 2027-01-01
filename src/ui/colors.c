// Copyright (c) 2027 Bolle - https://github.com/Bolle1987
// simplewall: Copyright (c) 2016-2026 Henry++

#include "lib/routine.h"
#include "ui/colors.h"
#include "core/config_keys.h"
#include "core/model.h"
#include "core/state.h"

ULONG colors_add (
	_In_ LPWSTR locale_id,
	_In_ LPCWSTR config_name,
	_In_ LPCWSTR config_value,
	_In_ COLORREF default_clr
)
{
	ITEM_COLOR ptr_clr = {0};
	ULONG hash_code;

	ptr_clr.config_name = r_obj_createstring (config_name);
	ptr_clr.config_value = r_obj_createstring (config_value);
	ptr_clr.new_clr = r_config_getulong (config_value, default_clr, CFG_SECTION_COLORS);

	ptr_clr.default_clr = default_clr;
	ptr_clr.locale_id = locale_id;
	ptr_clr.is_enabled = TRUE;

	hash_code = r_str_gethash2 (&ptr_clr.config_name->sr, TRUE);

	r_queuedlock_acquireexclusive (&lock_colors);
	r_obj_addhashtableitem (g_colors_table, hash_code, &ptr_clr);
	r_queuedlock_releaseexclusive (&lock_colors);

	return hash_code;
}

// whether the key is missing from bwallc.ini cannot be asked: the first read already put the
// default into the config table (r_config_getstring), so the key is cleared and the value stays unset
VOID colors_setdefault (
	_In_ ULONG color_hash,
	_In_ COLORREF default_clr
)
{
	PITEM_COLOR ptr_clr;

	r_queuedlock_acquireexclusive (&lock_colors);

	ptr_clr = (PITEM_COLOR)r_obj_findhashtable (g_colors_table, color_hash);

	if (ptr_clr)
	{
		if (!ptr_clr->new_clr || ptr_clr->new_clr == ptr_clr->default_clr)
		{
			ptr_clr->new_clr = default_clr;

			r_config_setstring (ptr_clr->config_value->buffer, NULL, CFG_SECTION_COLORS);
		}

		ptr_clr->default_clr = default_clr;
	}

	r_queuedlock_releaseexclusive (&lock_colors);
}

_Success_ (return != 0)
COLORREF colors_getvalue (
	_In_ ULONG color_hash
)
{
	PITEM_COLOR ptr_clr;
	COLORREF clr = 0;

	// read under lock_colors: the table is filled at startup, but the listview callbacks that
	// ask for a color run on other threads than the one doing the filling.
	// A stored color of 0 selects the default for a known hash. Unknown hashes return 0.
	r_queuedlock_acquireshared (&lock_colors);

	ptr_clr = (PITEM_COLOR)r_obj_findhashtable (g_colors_table, color_hash);

	if (ptr_clr)
		clr = ptr_clr->new_clr ? ptr_clr->new_clr : ptr_clr->default_clr;

	r_queuedlock_releaseshared (&lock_colors);

	return clr;
}

BOOLEAN colors_isstripe (
	_In_ ULONG color_hash
)
{
	return (color_hash == config.color_signed || color_hash == config.color_system || color_hash == config.color_pico || color_hash == config.color_nonremovable);
}

COLORREF colors_getstripe (
	_In_ ULONG color_hash
)
{
	PITEM_COLOR ptr_clr;
	COLORREF clr = 0;
	BOOLEAN is_custom = FALSE;
	BOOLEAN is_dark;

	r_queuedlock_acquireshared (&lock_colors);

	ptr_clr = (PITEM_COLOR)r_obj_findhashtable (g_colors_table, color_hash);

	if (ptr_clr)
	{
		is_custom = (ptr_clr->new_clr && ptr_clr->new_clr != ptr_clr->default_clr);
		clr = is_custom ? ptr_clr->new_clr : ptr_clr->default_clr;
	}

	r_queuedlock_releaseshared (&lock_colors);

	if (!ptr_clr || is_custom)
		return clr;

	is_dark = r_theme_isenabled ();

	if (color_hash == config.color_signed)
		return is_dark ? LV_STRIPE_SIGNED_DARK : LV_STRIPE_SIGNED;

	if (color_hash == config.color_system)
		return is_dark ? LV_STRIPE_SYSTEM_DARK : LV_STRIPE_SYSTEM;

	if (color_hash == config.color_pico)
		return is_dark ? LV_STRIPE_PICO_DARK : LV_STRIPE_PICO;

	if (color_hash == config.color_nonremovable)
		return LV_STRIPE_UNDELETE;

	return clr;
}
