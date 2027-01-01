// Copyright (c) 2027 Bolle - https://github.com/Bolle1987
// simplewall: Copyright (c) 2021-2026 Henry++

#include "lib/routine.h"
#include "ui/listview_text.h"
#include "res/resource.h"
#include "core/appinfo.h"
#include "core/apptimer.h"
#include "core/blocklist.h"
#include "core/config_keys.h"
#include "core/model.h"
#include "core/netaddr.h"
#include "core/rules_xml.h"
#include "core/rulesfile.h"
#include "core/zone.h"
#include "ui/colors.h"
#include "ui/editor/autoruleui.h"
#include "ui/editor/editor.h"
#include "ui/imagelists.h"
#include "ui/listview.h"
#include "ui/netmon.h"
#include "ui/trusted.h"
#include "ui/userrules.h"

// the Explorer list style draws a fine line at the right edge of every column into the list
// background, so a row filled with a highlight color covers it. The line goes back on top of
// such a row, a shade of the row color, so the columns stay apart in every row. Not on a
// selected or hot row, whose theme fill covers the line in plain rows as well
static VOID listview_text_drawcolumnlines (
	_In_ LPNMLVCUSTOMDRAW lpnmlv,
	_In_ COLORREF row_clr
)
{
	HWND hlistview;
	HWND hheader;
	RECT row_rect;
	RECT line_rect;
	COLORREF line_clr;
	INT item_id;
	INT count;
	LONG r, g, b;

	hlistview = lpnmlv->nmcd.hdr.hwndFrom;
	item_id = (INT)lpnmlv->nmcd.dwItemSpec;

	if (SendMessageW (hlistview, LVM_GETITEMSTATE, (WPARAM)item_id, LVIS_SELECTED) & LVIS_SELECTED)
		return;

	if ((INT)SendMessageW (hlistview, LVM_GETHOTITEM, 0, 0) == item_id)
		return;

	hheader = (HWND)SendMessageW (hlistview, LVM_GETHEADER, 0, 0);

	if (!hheader)
		return;

	row_rect.left = LVIR_BOUNDS;

	if (!SendMessageW (hlistview, LVM_GETITEMRECT, (WPARAM)item_id, (LPARAM)&row_rect))
		return;

	// darker on a light row, lighter on a dark one (the same test as the text color)
	if (r_dc_getcolorbrightness (row_clr) == RGB (0x00, 0x00, 0x00))
	{
		line_clr = r_dc_getcolorshade (row_clr, 92);
	}
	else
	{
		r = GetRValue (row_clr);
		g = GetGValue (row_clr);
		b = GetBValue (row_clr);

		line_clr = RGB (r + (255 - r) / 10, g + (255 - g) / 10, b + (255 - b) / 10);
	}

	count = (INT)SendMessageW (hheader, HDM_GETITEMCOUNT, 0, 0);

	for (INT i = 0; i < count; i++)
	{
		if (!SendMessageW (hheader, HDM_GETITEMRECT, (WPARAM)i, (LPARAM)&line_rect))
			continue;

		// header coordinates; the header moves with the horizontal scroll position
		MapWindowPoints (hheader, hlistview, (PPOINT)&line_rect, 2);

		line_rect.left = line_rect.right - 1;
		line_rect.top = row_rect.top;
		line_rect.bottom = row_rect.bottom;

		r_dc_fillrect (lpnmlv->nmcd.hdc, &line_rect, line_clr);
	}
}

LONG_PTR listview_text_custdraw (
	_In_ HWND hwnd,
	_In_ LPNMLVCUSTOMDRAW lpnmlv
)
{
	PR_STRING real_path = NULL;
	PITEM_NETWORK ptr_network;
	PITEM_COLOR ptr_clr;
	PITEM_RULE ptr_rule;
	PITEM_LOG ptr_log;
	COLORREF new_clr = 0;
	COLORREF stripe_clr = 0;
	ULONG app_hash = 0, index;
	INT listview_id;
	BOOLEAN is_systemapp = FALSE, is_validconnection = FALSE;
	BOOLEAN is_stripes;

	// the stripe and the fill of the item being drawn, from its prepaint to its postpaint (ui thread only)
	static COLORREF item_stripe_clr = 0;
	static COLORREF item_row_clr = 0;

	switch (lpnmlv->nmcd.dwDrawStage)
	{
		case CDDS_PREPAINT:
		{
			WCHAR class_name[64];

			// the item stages read NMLVCUSTOMDRAW, which only a list sends (a header, the rebar or a
			// button sends a bare NMCUSTOMDRAW)
			if (!GetClassNameW (lpnmlv->nmcd.hdr.hwndFrom, class_name, RTL_NUMBER_OF (class_name)) || _wcsicmp (class_name, WC_LISTVIEWW) != 0)
				return CDRF_DODEFAULT;

			return CDRF_NOTIFYITEMDRAW;
		}

		case CDDS_ITEMPOSTPAINT:
		{
			RECT stripe_rect;

			if (lpnmlv->dwItemType != LVCDI_ITEM)
				return CDRF_DODEFAULT;

			if (item_row_clr)
			{
				listview_text_drawcolumnlines (lpnmlv, item_row_clr);

				item_row_clr = 0;
			}

			if (!item_stripe_clr)
				return CDRF_DODEFAULT;

			// LVM_GETITEMRECT takes the LVIR_* code in left
			stripe_rect.left = LVIR_BOUNDS;

			if (!SendMessageW (lpnmlv->nmcd.hdr.hwndFrom, LVM_GETITEMRECT, lpnmlv->nmcd.dwItemSpec, (LPARAM)&stripe_rect))
				return CDRF_DODEFAULT;

			stripe_rect.left = max (stripe_rect.left, 0);
			stripe_rect.right = stripe_rect.left + r_dc_getdpi (LV_STRIPE_WIDTH, r_dc_getwindowdpi (lpnmlv->nmcd.hdr.hwndFrom));

			r_dc_fillrect (lpnmlv->nmcd.hdc, &stripe_rect, item_stripe_clr);

			item_stripe_clr = 0;

			return CDRF_DODEFAULT;
		}

		case CDDS_ITEMPREPAINT:
		{
			listview_id = (INT)(INT_PTR)lpnmlv->nmcd.hdr.idFrom;

			if (lpnmlv->dwItemType != LVCDI_ITEM)
				return CDRF_DODEFAULT;

			if (!lpnmlv->nmcd.lItemlParam)
				return CDRF_DODEFAULT;

			// high contrast: Windows draws the rows and the selection in its own colors; Options -> Colors
			// still shows each color on its own row
			if (listview_id != IDC_COLORS && r_theme_ishighcontrast ())
				return CDRF_DODEFAULT;

			item_stripe_clr = 0;
			item_row_clr = 0;

			is_stripes =r_config_getboolean (CFG_HIGHLIGHT_STRIPES, FALSE, NULL);

			switch (listview_id)
			{
				case IDC_APPS_PROGRAM:
				case IDC_APPS_SERVICE:
				case IDC_APPS_UWP:
				case IDC_APPS_TRUSTED:
				case IDC_RULE_APPS_ID:
				case IDC_NETWORK:
				case IDC_LOG:
				{
					index = (ULONG)listview_getcontextcode (lpnmlv->nmcd.lItemlParam);

					if (listview_id == IDC_NETWORK)
					{
						ptr_network = netmon_getitem (index);

						if (ptr_network)
						{
							app_hash = ptr_network->app_hash;
							is_systemapp = rulesfile_isappfromsystem (ptr_network->path, app_hash);
							is_validconnection = ptr_network->is_connection;

							r_obj_dereference (ptr_network);
						}
					}
					else if (listview_id == IDC_LOG)
					{
						ptr_log = rulesfile_getlogitem (index);

						if (ptr_log)
						{
							app_hash = ptr_log->app_hash;
							is_systemapp = rulesfile_isappfromsystem (ptr_log->path, app_hash);

							r_obj_dereference (ptr_log);
						}
					}
					else
					{
						app_hash = index;
						is_validconnection = netmon_isapphaveconnection (app_hash);

						real_path = rulesfile_getappinfobyhash_path (app_hash);

						if (real_path)
						{
							is_systemapp = rulesfile_isappfromsystem (real_path, app_hash);

							r_obj_dereference (real_path);
						}
					}

					if (app_hash)
					{
						if (is_stripes)
						{
							rulesfile_getappcolors (listview_id, app_hash, is_systemapp, is_validconnection, &new_clr, &stripe_clr);
						}
						else
						{
							new_clr = rulesfile_getappcolor (listview_id, app_hash, is_systemapp, is_validconnection);
						}
					}

					break;
				}

				case IDC_RULES_BLOCKLIST:
				case IDC_RULES_SYSTEM:
				case IDC_RULES_CUSTOM:
				case IDC_AUTORULES:
				{
					ULONG_PTR code = listview_getcontextcode (lpnmlv->nmcd.lItemlParam);

					if (listview_id == IDC_AUTORULES || (listview_id == IDC_RULES_CUSTOM && userrules_ispathrow (code)))
					{
						PITEM_AUTORULE rule = autorule_getbyid ((ULONG)(listview_id == IDC_AUTORULES ? code : code & ~USERRULES_PATHROW));

						if (rule)
						{
							if (autorule_needshashrepair (rule))
							{
								BOOLEAN dark = r_theme_isenabled ();

								stripe_clr = dark ? RGB (255, 202, 80) : RGB (201, 123, 0);

								if (!r_listview_isitemselected (lpnmlv->nmcd.hdr.hwndFrom, 0, (INT)lpnmlv->nmcd.dwItemSpec))
									new_clr = dark ? RGB (73, 57, 23) : RGB (255, 241, 202);
							}

							r_obj_dereference (rule);
						}
					}
					else
					{
						new_clr = rulesfile_getrulecolor (code);
					}
					break;
				}

				case IDC_APP_RULES_ID:
				{
					ptr_rule = editor_getapprule (hwnd, listview_getcontextcode (lpnmlv->nmcd.lItemlParam));

					if (ptr_rule)
					{
						new_clr = rulesfile_getrulecolor_ex (ptr_rule);

						r_obj_dereference (ptr_rule);
					}

					break;
				}

				case IDC_COLORS:
				{
					ptr_clr = (PITEM_COLOR)lpnmlv->nmcd.lItemlParam;

					if (is_stripes && colors_isstripe (r_str_gethash2 (&ptr_clr->config_name->sr, TRUE)))
					{
						stripe_clr = colors_getstripe (r_str_gethash2 (&ptr_clr->config_name->sr, TRUE));
					}
					else
					{
						new_clr = ptr_clr->new_clr ? ptr_clr->new_clr : ptr_clr->default_clr;
					}

					break;
				}

				default:
				{
					return CDRF_DODEFAULT;
				}
			}

			item_stripe_clr = stripe_clr;

			if (new_clr)
			{
				lpnmlv->clrText = r_dc_getcolorbrightness (new_clr);
				lpnmlv->clrTextBk = new_clr;

				r_dc_fillrect (lpnmlv->nmcd.hdc, &lpnmlv->nmcd.rc, new_clr);

				item_row_clr = new_clr;

				return CDRF_NEWFONT | CDRF_NOTIFYPOSTPAINT;
			}

			if (stripe_clr)
				return CDRF_NOTIFYPOSTPAINT;

			break;
		}
	}

	return CDRF_DODEFAULT;
}

// leaves a row or group header out of the cover in listview_text_hidecolumnend, a pixel above
// and below included, so its frame stays whole
static VOID listview_text_keeprect (
	_In_ HDC hdc,
	_In_ LPCRECT rect
)
{
	ExcludeClipRect (hdc, rect->left, rect->top - 1, rect->right, rect->bottom + 1);
}

static VOID listview_text_keeprow (
	_In_ HWND hlistview,
	_In_ HDC hdc,
	_In_ INT item_id
)
{
	RECT rect = {0};

	if (item_id < 0)
		return;

	rect.left = LVIR_BOUNDS;

	if (SendMessageW (hlistview, LVM_GETITEMRECT, (WPARAM)item_id, (LPARAM)&rect))
		listview_text_keeprect (hdc, &rect);
}

// The visual style draws a line at the right end of a column in every row, here right before the
// frame or the scroll bar, and a pixel of it lands between the rows and below the last row of a
// group. Once the whole list is painted, the column of pixels left of that strip is stretched over
// it for the full height, so a row with a color of its own keeps it up to the end; a selected or
// hot row and a hot group header stay out, the cover would cut their frame
LONG_PTR listview_text_hidecolumnend (
	_In_ LPNMLVCUSTOMDRAW lpnmlv,
	_In_ LONG_PTR result
)
{
	RECT rect;
	RECT group_rect;
	POINT point;
	HWND hlistview;
	HDC hdc;
	LONG column_width;
	INT group_id;
	INT saved;
	INT item_id;

	if (lpnmlv->nmcd.dwDrawStage == CDDS_PREPAINT)
		return result | CDRF_NOTIFYPOSTPAINT;

	if (lpnmlv->nmcd.dwDrawStage != CDDS_POSTPAINT)
		return result;

	hlistview = lpnmlv->nmcd.hdr.hwndFrom;
	hdc = lpnmlv->nmcd.hdc;

	if (!GetClientRect (hlistview, &rect))
		return result;

	column_width = (LONG)SendMessageW (hlistview, LVM_GETCOLUMNWIDTH, 0, 0);

	rect.right = min (rect.right, column_width);
	rect.left = rect.right - r_dc_getdpi (4, r_dc_getwindowdpi (hlistview));

	saved = SaveDC (hdc);

	listview_text_keeprow (hlistview, hdc, (INT)SendMessageW (hlistview, LVM_GETHOTITEM, 0, 0));

	item_id = INT_ERROR;

	while ((item_id = (INT)SendMessageW (hlistview, LVM_GETNEXTITEM, (WPARAM)item_id, LVNI_SELECTED)) >= 0)
		listview_text_keeprow (hlistview, hdc, item_id);

	if (GetCursorPos (&point) && ScreenToClient (hlistview, &point))
	{
		group_id = r_listview_getgroupatheader (hlistview, &point);

		group_rect.top = LVGGR_HEADER;

		if (group_id != INT_ERROR && SendMessageW (hlistview, LVM_GETGROUPRECT, (WPARAM)group_id, (LPARAM)&group_rect))
			listview_text_keeprect (hdc, &group_rect);
	}

	if (rect.left > 0)
		StretchBlt (hdc, rect.left, rect.top, rect.right - rect.left, rect.bottom - rect.top, hdc, rect.left - 1, rect.top, 1, rect.bottom - rect.top, SRCCOPY);

	RestoreDC (hdc, saved);

	return result;
}

VOID listview_text_displayinfoapp_callback (
	_In_ PITEM_APP ptr_app,
	_Inout_ LPNMLVDISPINFOW lpnmlv
)
{
	PR_STRING string;
	LONG icon_id = 0;

	// the "Lockdown" column sits at a different index per tab, so it is looked up before the switch
	if ((lpnmlv->item.mask & LVIF_TEXT) == LVIF_TEXT && lpnmlv->item.iSubItem && lpnmlv->item.iSubItem == listview_getlockdowncolumn ((INT)lpnmlv->hdr.idFrom))
	{
		if (ptr_app->is_lockdownallowed)
			r_str_copy (lpnmlv->item.pszText, lpnmlv->item.cchTextMax, LV_LOCKDOWN_CHECKMARK);
	}
	else if ((lpnmlv->item.mask & LVIF_TEXT) == LVIF_TEXT)
	{
		switch (lpnmlv->item.iSubItem)
		{
			case LV_COLUMN_APPS_NAME:
			{
				string = appinfo_getdisplayname (ptr_app);

				if (string)
				{
					r_str_copy (lpnmlv->item.pszText, lpnmlv->item.cchTextMax, string->buffer);

					r_obj_dereference (string);
				}

				break;
			}

			case LV_COLUMN_APPS_TIMESTAMP:
			{
				string = r_format_unixtime (ptr_app->timestamp, FDTF_SHORTDATE | FDTF_LONGTIME);

				if (string)
				{
					r_str_copy (lpnmlv->item.pszText, lpnmlv->item.cchTextMax, string->buffer);

					r_obj_dereference (string);
				}

				break;
			}

			case LV_COLUMN_APPS_LASTCONNECT:
			{
				if (ptr_app->last_connect)
				{
					string = r_format_unixtime (ptr_app->last_connect, FDTF_SHORTDATE | FDTF_LONGTIME);

					if (string)
					{
						r_str_copy (lpnmlv->item.pszText, lpnmlv->item.cchTextMax, string->buffer);

						r_obj_dereference (string);
					}
				}

				break;
			}

			case LV_COLUMN_APPS_COMMENT:
			{
				if (!r_obj_isstringempty (ptr_app->comment))
					r_str_copy (lpnmlv->item.pszText, lpnmlv->item.cchTextMax, ptr_app->comment->buffer);

				break;
			}

			case LV_COLUMN_APPS_FOLDER: // == LV_COLUMN_APPS_STARTTYPE, told apart by listview
			{
				if (lpnmlv->hdr.idFrom == IDC_APPS_PROGRAM)
				{
					R_STRINGREF directory;

					if (!r_obj_isstringempty (ptr_app->real_path) && r_path_getpathinfo (&ptr_app->real_path->sr, &directory, NULL) && directory.length)
						r_str_copystring (lpnmlv->item.pszText, lpnmlv->item.cchTextMax, &directory);
				}
				else if (lpnmlv->hdr.idFrom == IDC_APPS_SERVICE)
				{
					LPWSTR locale_id = NULL;

					switch (ptr_app->service_starttype)
					{
						case SERVICE_STARTTYPE_BOOT:
						{
							locale_id = IDS_STARTUPTYPE_BOOT;
							break;
						}

						case SERVICE_STARTTYPE_SYSTEM:
						{
							locale_id = IDS_STARTUPTYPE_SYSTEM;
							break;
						}

						case SERVICE_STARTTYPE_AUTO:
						{
							locale_id = IDS_STARTUPTYPE_AUTO;
							break;
						}

						case SERVICE_STARTTYPE_AUTO_DELAYED:
						{
							locale_id = IDS_STARTUPTYPE_AUTODELAYED;
							break;
						}

						case SERVICE_STARTTYPE_MANUAL:
						{
							locale_id = IDS_STARTUPTYPE_MANUAL;
							break;
						}

						case SERVICE_STARTTYPE_DISABLED:
						{
							locale_id = IDS_STARTUPTYPE_DISABLED;
							break;
						}
					}

					if (locale_id)
						r_str_copy (lpnmlv->item.pszText, lpnmlv->item.cchTextMax, r_locale_getstring (locale_id));
				}

				break;
			}
		}
	}

	if ((lpnmlv->item.mask & LVIF_IMAGE) == LVIF_IMAGE)
	{
		icon_id = appinfo_geticonid (ptr_app->app_hash, (INT)(INT_PTR)lpnmlv->hdr.idFrom);

		if (icon_id)
		{
			// "Medium icons": the own list takes this index over from the system list first
			if (imagelists_geticonsize () == ICON_SIZE_MEDIUM)
				imagelists_syncmedium (icon_id);

			lpnmlv->item.iImage = icon_id;
		}
	}

	if ((lpnmlv->item.mask & LVIF_GROUPID) == LVIF_GROUPID)
	{
		if (listview_isitemhidden (lpnmlv->item.lParam))
		{
			lpnmlv->item.iGroupId = LV_HIDDEN_GROUP_ID;
		}
		else
		{
			if (lpnmlv->hdr.idFrom == IDC_RULE_APPS_ID)
			{
				if (ptr_app->type == DATA_APP_UWP)
				{
					lpnmlv->item.iGroupId = 1;
				}
				else if (ptr_app->type == DATA_APP_SERVICE)
				{
					lpnmlv->item.iGroupId = 2;
				}
				else
				{
					lpnmlv->item.iGroupId = 0;
				}
			}
			else
			{
				if (rulesfile_isapphaverule (ptr_app->app_hash, FALSE))
				{
					lpnmlv->item.iGroupId = 2;
				}
				else if (apptimer_isset (ptr_app))
				{
					lpnmlv->item.iGroupId = 1;
				}
				else if (ptr_app->is_enabled)
				{
					lpnmlv->item.iGroupId = 0;
				}
				else
				{
					lpnmlv->item.iGroupId = ptr_app->is_silent ? 4 : 3;
				}
			}
		}
	}
}

static VOID listview_text_displayinforule_apps (
	_In_ PITEM_RULE ptr_rule,
	_Out_writes_ (buffer_length) LPWSTR buffer,
	_In_ SIZE_T buffer_length
)
{
	R_STRINGBUILDER sb;
	PR_STRING string;
	PITEM_APP ptr_app;
	ULONG_PTR enum_key = 0;
	ULONG_PTR apps_count;
	ULONG hash_code;
	ULONG shown = 0;

	if (rulesfile_isforallapps (ptr_rule))
	{
		r_str_copy (buffer, buffer_length, r_locale_getstring (IDS_RULE_APPS_ALL));
		return;
	}

	apps_count = ptr_rule->apps ? r_obj_gethashtablesize (ptr_rule->apps) : 0;

	if (!apps_count)
	{
		r_str_copy (buffer, buffer_length, r_locale_getstring (IDS_RULE_APPS_MISSING));
		return;
	}

	r_obj_initializestringbuilder (&sb, 0x40);

	if (ptr_rule->is_fordriver)
	{
		r_obj_appendstringbuilder (&sb, PROC_SYSTEM_NAME);

		apps_count += 1;
		shown += 1;
	}

	if (ptr_rule->is_forservice)
	{
		if (shown)
			r_obj_appendstringbuilder (&sb, L", ");

		r_obj_appendstringbuilder (&sb, r_path_getbasename (&config.svchost_path->sr));

		apps_count += 1;
		shown += 1;
	}

	while (shown < 2 && r_obj_enumhashtable (ptr_rule->apps, NULL, &hash_code, &enum_key))
	{
		ptr_app = rulesfile_getappitem (hash_code);

		if (!ptr_app)
			continue;

		if (shown)
			r_obj_appendstringbuilder (&sb, L", ");

		if (ptr_app->type == DATA_APP_UWP && ptr_app->display_name)
		{
			r_obj_appendstringbuilder2 (&sb, &ptr_app->display_name->sr);
		}
		else if (ptr_app->original_path)
		{
			r_obj_appendstringbuilder (&sb, r_path_getbasename (&ptr_app->original_path->sr));
		}

		shown += 1;

		r_obj_dereference (ptr_app);
	}

	if (apps_count > shown)
		r_obj_appendstringbuilderformat (&sb, shown ? L" (+%" TEXT (PR_ULONG_PTR) L")" : L"(%" TEXT (PR_ULONG_PTR) L")", apps_count - shown);

	string = r_obj_finalstringbuilder (&sb);

	r_str_copy (buffer, buffer_length, string->buffer);

	r_obj_deletestringbuilder (&sb);
}

// r_str_trimstring writes a terminator behind the trimmed part, which here would land on the ';' of
// the rule and cut off its remaining entries, so only the bounds move
static VOID listview_text_displayinforule_trim (
	_Inout_ PR_STRINGREF part
)
{
	while (part->length && (part->buffer[0] == L' ' || part->buffer[0] == L'\r' || part->buffer[0] == L'\n'))
	{
		part->buffer += 1;
		part->length -= sizeof (WCHAR);
	}

	while (part->length)
	{
		WCHAR chr = part->buffer[part->length / sizeof (WCHAR) - 1];

		if (chr != L' ' && chr != L'\r' && chr != L'\n')
			break;

		part->length -= sizeof (WCHAR);
	}
}

static VOID listview_text_displayinforule_addresses (
	_In_ INT listview_id,
	_In_ PITEM_RULE ptr_rule,
	_In_ BOOLEAN is_remote,
	_Out_writes_z_ (buffer_length) LPWSTR buffer,
	_In_ ULONG_PTR buffer_length
)
{
	R_STRINGREF remaining, part;
	R_STRINGBUILDER sb;
	PITEM_ZONE ptr_zone;
	PR_STRING rule_string, string;
	LONG count = 0;

	rule_string = is_remote ? ptr_rule->rule_remote : ptr_rule->rule_local;

	if (listview_id == IDC_RULES_BLOCKLIST && !is_remote)
	{
		string = r_obj_isstringempty (ptr_rule->zone) ? NULL : blocklist_getsourceurl (&ptr_rule->zone->sr);

		r_str_copy (buffer, buffer_length, r_obj_isstringempty (string) ? L"-" : string->buffer);

		if (string)
			r_obj_dereference (string);

		return;
	}

	if (listview_id == IDC_RULES_BLOCKLIST)
	{
		if (is_remote && !r_obj_isstringempty (ptr_rule->zone))
		{
			// the same number the options show for the source (entries read, before merging)
			ptr_zone = zone_getitem (&ptr_rule->zone->sr);

			if (ptr_zone)
			{
				count = ptr_zone->parsed;

				r_obj_dereference (ptr_zone);
			}
		}
		else if (!r_obj_isstringempty (rule_string))
		{
			remaining = rule_string->sr;

			while (remaining.length)
			{
				r_str_splitatchar (&remaining, DIVIDER_RULE[0], &part, &remaining);
				listview_text_displayinforule_trim (&part);

				if (part.length)
					count += 1;
			}
		}

		if (count <= 0)
		{
			r_str_copy (buffer, buffer_length, L"-");
		}
		else if (count == 1)
		{
			r_str_copy (buffer, buffer_length, r_locale_getstring (IDS_COLUMN_RULE_ADDRESSCOUNT_ONE));
		}
		else
		{
			r_str_printf (buffer, buffer_length, r_locale_getformat (IDS_COLUMN_RULE_ADDRESSCOUNT, L"%d"), count);
		}

		return;
	}

	if (r_obj_isstringempty (rule_string))
	{
		r_str_copy (buffer, buffer_length, L"-");
		return;
	}

	r_obj_initializestringbuilder (&sb, 0x40);

	remaining = rule_string->sr;

	while (remaining.length)
	{
		r_str_splitatchar (&remaining, DIVIDER_RULE[0], &part, &remaining);
		listview_text_displayinforule_trim (&part);

		if (!part.length)
			continue;

		if (count)
			r_obj_appendstringbuilder (&sb, L",");

		r_obj_appendstringbuilder2 (&sb, &part);

		count += 1;
	}

	string = r_obj_finalstringbuilder (&sb);

	r_str_copy (buffer, buffer_length, count ? string->buffer : L"-");

	r_obj_deletestringbuilder (&sb);
}

VOID listview_text_displayinforule_callback (
	_In_ INT listview_id,
	_In_ PITEM_RULE ptr_rule,
	_Inout_ LPNMLVDISPINFOW lpnmlv
)
{
	PR_STRING string;

	if ((lpnmlv->item.mask & LVIF_TEXT) == LVIF_TEXT)
	{
		switch (lpnmlv->item.iSubItem)
		{
			case LV_COLUMN_RULES_NAME:
			{
				if (ptr_rule->is_readonly && ptr_rule->type == DATA_RULE_USER)
				{
					r_str_printf (lpnmlv->item.pszText, lpnmlv->item.cchTextMax, L"%s" SZ_RULE_INTERNAL_MENU, ptr_rule->name->buffer);
				}
				else
				{
					r_str_copy (lpnmlv->item.pszText, lpnmlv->item.cchTextMax, ptr_rule->name->buffer);
				}

				break;
			}

			case LV_COLUMN_RULES_PROTOCOL:
			{
				r_str_copy (lpnmlv->item.pszText, lpnmlv->item.cchTextMax, ptr_rule->protocol_str ? ptr_rule->protocol_str->buffer : r_locale_getstring (IDS_ANY));
				break;
			}

			case LV_COLUMN_RULES_DIRECTION:
			{
				string = rules_xml_getdirectionname (ptr_rule->direction, FALSE, TRUE);

				if (string)
				{
					r_str_copy (lpnmlv->item.pszText, lpnmlv->item.cchTextMax, string->buffer);

					r_obj_dereference (string);
				}

				break;
			}

			case LV_COLUMN_RULES_APPS:
			{
				listview_text_displayinforule_apps (ptr_rule, lpnmlv->item.pszText, lpnmlv->item.cchTextMax);
				break;
			}

			case LV_COLUMN_RULES_IPVERSION:
			{
				if (ptr_rule->af == AF_INET)
				{
					r_str_copy (lpnmlv->item.pszText, lpnmlv->item.cchTextMax, L"IPv4");
				}
				else if (ptr_rule->af == AF_INET6)
				{
					r_str_copy (lpnmlv->item.pszText, lpnmlv->item.cchTextMax, L"IPv6");
				}
				else
				{
					r_str_copy (lpnmlv->item.pszText, lpnmlv->item.cchTextMax, r_locale_getstring (IDS_ANY));
				}

				break;
			}

			case LV_COLUMN_RULES_REMOTE:
			case LV_COLUMN_RULES_LOCAL:
			{
				listview_text_displayinforule_addresses (listview_id, ptr_rule, lpnmlv->item.iSubItem == LV_COLUMN_RULES_REMOTE, lpnmlv->item.pszText, lpnmlv->item.cchTextMax);
				break;
			}

			// the column of the path rules that share the list
			case LV_COLUMN_RULES_PUBLISHER:
			{
				r_str_copy (lpnmlv->item.pszText, lpnmlv->item.cchTextMax, L"-");
				break;
			}
		}
	}

	if ((lpnmlv->item.mask & LVIF_IMAGE) == LVIF_IMAGE)
		lpnmlv->item.iImage = (ptr_rule->action == FWP_ACTION_BLOCK) ? USERRULES_IMAGE_ADDRESS_BLOCK : USERRULES_IMAGE_ADDRESS_ALLOW;

	if ((lpnmlv->item.mask & LVIF_GROUPID) == LVIF_GROUPID)
	{
		if (listview_isitemhidden (lpnmlv->item.lParam))
		{
			lpnmlv->item.iGroupId = LV_HIDDEN_GROUP_ID;
		}
		else
		{
			if (listview_id == IDC_APP_RULES_ID)
			{
				lpnmlv->item.iGroupId = ptr_rule->is_readonly ? 0 : 1;
			}
			else if (listview_id == IDC_RULES_CUSTOM)
			{
				lpnmlv->item.iGroupId = userrules_getgroup (FALSE, !!ptr_rule->is_enabled);
			}
			else
			{
				if (ptr_rule->is_enabled)
				{
					lpnmlv->item.iGroupId = rulesfile_isforallapps (ptr_rule) ? 0 : 1;
				}
				else
				{
					lpnmlv->item.iGroupId = 2;
				}
			}
		}
	}
}

VOID listview_text_displayinfonetwork_callback (
	_In_ PITEM_NETWORK ptr_network,
	_Inout_ LPNMLVDISPINFOW lpnmlv
)
{
	PITEM_APP ptr_app;
	PR_STRING string;
	LPCWSTR name;
	WCHAR bytes_string[0x40];
	LONG64 bytes_value;
	LONG icon_id = 0;

	if ((lpnmlv->item.mask & LVIF_TEXT) == LVIF_TEXT)
	{
		switch (lpnmlv->item.iSubItem)
		{
			case LV_COLUMN_NETWORK_NAME:
			{
				ptr_app = rulesfile_getappitem (ptr_network->app_hash);

				if (ptr_app)
				{
					string = appinfo_getdisplayname (ptr_app);

					if (string)
					{
						r_str_copy (lpnmlv->item.pszText, lpnmlv->item.cchTextMax, string->buffer);

						r_obj_dereference (string);
					}

					r_obj_dereference (ptr_app);
				}
				else if (!r_obj_isstringempty (ptr_network->path))
				{
					r_str_copy (lpnmlv->item.pszText, lpnmlv->item.cchTextMax, r_path_getbasename (&ptr_network->path->sr));
				}

				break;
			}

			case LV_COLUMN_NETWORK_LOCALADDRESS:
			{
				string = (PR_STRING)_InterlockedCompareExchangePointer ((volatile PVOID_PTR)&ptr_network->local_addr_str, NULL, NULL);

				if (string)
					r_str_copy (lpnmlv->item.pszText, lpnmlv->item.cchTextMax, string->buffer);

				break;
			}

			case LV_COLUMN_NETWORK_LOCALHOST:
			{
				string = (PR_STRING)_InterlockedCompareExchangePointer ((volatile PVOID_PTR)&ptr_network->local_host_str, NULL, NULL);

				r_str_copy (lpnmlv->item.pszText, lpnmlv->item.cchTextMax, string ? string->buffer : r_locale_getstring (IDS_LOADING));

				break;
			}

			case LV_COLUMN_NETWORK_LOCALPORT:
			{
				if (ptr_network->local_port)
				{
					string = netaddr_formatport (ptr_network->local_port, ptr_network->protocol);

					if (string)
					{
						r_str_copy (lpnmlv->item.pszText, lpnmlv->item.cchTextMax, string->buffer);

						r_obj_dereference (string);
					}
				}

				break;
			}

			case LV_COLUMN_NETWORK_REMOTEADDRESS:
			{
				string = (PR_STRING)_InterlockedCompareExchangePointer ((volatile PVOID_PTR)&ptr_network->remote_addr_str, NULL, NULL);

				if (string)
					r_str_copy (lpnmlv->item.pszText, lpnmlv->item.cchTextMax, string->buffer);

				break;
			}

			case LV_COLUMN_NETWORK_REMOTEHOST:
			{
				string = (PR_STRING)_InterlockedCompareExchangePointer ((volatile PVOID_PTR)&ptr_network->remote_host_str, NULL, NULL);

				r_str_copy (lpnmlv->item.pszText, lpnmlv->item.cchTextMax, string ? string->buffer : r_locale_getstring (IDS_LOADING));

				break;
			}

			case LV_COLUMN_NETWORK_REMOTEPORT:
			{
				if (ptr_network->remote_port)
				{
					string = netaddr_formatport (ptr_network->remote_port, ptr_network->protocol);

					if (string)
					{
						r_str_copy (lpnmlv->item.pszText, lpnmlv->item.cchTextMax, string->buffer);

						r_obj_dereference (string);
					}
				}

				break;
			}

			case LV_COLUMN_NETWORK_PROTOCOL:
			{
				r_str_copy (lpnmlv->item.pszText, lpnmlv->item.cchTextMax, ptr_network->protocol_str ? ptr_network->protocol_str->buffer : r_locale_getstring (IDS_ANY));
				break;
			}

			case LV_COLUMN_NETWORK_STATE:
			{
				name = rules_xml_getconnectionstatename (ptr_network->state);

				if (name)
					r_str_copy (lpnmlv->item.pszText, lpnmlv->item.cchTextMax, name);

				break;
			}

			case LV_COLUMN_NETWORK_DOWNLOADSPEED:
			case LV_COLUMN_NETWORK_UPLOADSPEED:
			{
				if (!ptr_network->is_stats_initialized)
					break;

				if (lpnmlv->item.iSubItem == LV_COLUMN_NETWORK_DOWNLOADSPEED)
				{
					bytes_value = _InterlockedCompareExchange64 (&ptr_network->download_speed, 0, 0);
				}
				else
				{
					bytes_value = _InterlockedCompareExchange64 (&ptr_network->upload_speed, 0, 0);
				}

				if (SUCCEEDED (r_format_bytesize64 (bytes_string, RTL_NUMBER_OF (bytes_string), (ULONG64)bytes_value)))
					r_str_printf (lpnmlv->item.pszText, lpnmlv->item.cchTextMax, L"%s/s", bytes_string);

				break;
			}
		}
	}

	if ((lpnmlv->item.mask & LVIF_IMAGE) == LVIF_IMAGE)
	{
		icon_id = appinfo_geticonid (ptr_network->app_hash, (INT)lpnmlv->hdr.idFrom);

		if (icon_id)
			lpnmlv->item.iImage = icon_id;
	}

	if ((lpnmlv->item.mask & LVIF_GROUPID) == LVIF_GROUPID)
	{
		if (listview_isitemhidden (lpnmlv->item.lParam))
		{
			lpnmlv->item.iGroupId = LV_HIDDEN_GROUP_ID;
		}
		else
		{
			if (netmon_isapphidden (ptr_network->app_hash))
			{
				lpnmlv->item.iGroupId = LV_NETWORK_HIDDENAPPS_GROUP_ID;
			}
			else if (ptr_network->type == DATA_APP_SERVICE)
			{
				lpnmlv->item.iGroupId = 2;
			}
			else if (ptr_network->type == DATA_APP_UWP)
			{
				lpnmlv->item.iGroupId = 1;
			}
			else
			{
				lpnmlv->item.iGroupId = 0;
			}
		}
	}
}

VOID listview_text_displayinfolog_callback (
	_Inout_ LPNMLVDISPINFOW lpnmlv,
	_In_opt_ PITEM_APP ptr_app,
	_In_ PITEM_LOG ptr_log
)
{
	PR_STRING string;
	LONG icon_id = 0;

	if ((lpnmlv->item.mask & LVIF_TEXT) == LVIF_TEXT)
	{
		switch (lpnmlv->item.iSubItem)
		{
			case LV_COLUMN_LOG_NAME:
			{
				if (ptr_app)
				{
					string = appinfo_getdisplayname (ptr_app);

					if (string)
					{
						r_str_printf (lpnmlv->item.pszText, lpnmlv->item.cchTextMax, L"%d. %s", _InterlockedCompareExchange (&ptr_log->log_id, 0, 0), string->buffer);

						r_obj_dereference (string);
					}
					else
					{
						r_str_printf (lpnmlv->item.pszText, lpnmlv->item.cchTextMax, L"%d. %s", _InterlockedCompareExchange (&ptr_log->log_id, 0, 0), r_locale_getstring (IDS_STATUS_EMPTY));
					}
				}
				else if (!r_obj_isstringempty (ptr_log->path))
				{
					r_str_printf (lpnmlv->item.pszText, lpnmlv->item.cchTextMax, L"%d. %s", _InterlockedCompareExchange (&ptr_log->log_id, 0, 0), r_path_getbasename (&ptr_log->path->sr));
				}
				else
				{
					r_str_printf (lpnmlv->item.pszText, lpnmlv->item.cchTextMax, L"%d. %s", _InterlockedCompareExchange (&ptr_log->log_id, 0, 0), r_locale_getstring (IDS_STATUS_EMPTY));
				}

				break;
			}

			case LV_COLUMN_LOG_TIMESTAMP:
			{
				string = r_format_unixtime (ptr_log->timestamp, FDTF_SHORTDATE | FDTF_LONGTIME);

				if (string)
				{
					r_str_copy (lpnmlv->item.pszText, lpnmlv->item.cchTextMax, string->buffer);

					r_obj_dereference (string);
				}

				break;
			}

			case LV_COLUMN_LOG_LOCALADDRESS:
			{
				string = (PR_STRING)_InterlockedCompareExchangePointer ((volatile PVOID_PTR)&ptr_log->local_addr_str, NULL, NULL);

				if (string)
					r_str_copy (lpnmlv->item.pszText, lpnmlv->item.cchTextMax, string->buffer);

				break;
			}

			case LV_COLUMN_LOG_LOCALHOST:
			{
				string = (PR_STRING)_InterlockedCompareExchangePointer ((volatile PVOID_PTR)&ptr_log->local_host_str, NULL, NULL);

				r_str_copy (lpnmlv->item.pszText, lpnmlv->item.cchTextMax, string ? string->buffer : r_locale_getstring (IDS_LOADING));

				break;
			}

			case LV_COLUMN_LOG_LOCALPORT:
			{
				if (ptr_log->local_port)
				{
					string = netaddr_formatport (ptr_log->local_port, ptr_log->protocol);

					if (string)
					{
						r_str_copy (lpnmlv->item.pszText, lpnmlv->item.cchTextMax, string->buffer);

						r_obj_dereference (string);
					}
				}

				break;
			}

			case LV_COLUMN_LOG_REMOTEADDRESS:
			{
				string = (PR_STRING)_InterlockedCompareExchangePointer ((volatile PVOID_PTR)&ptr_log->remote_addr_str, NULL, NULL);

				if (string)
					r_str_copy (lpnmlv->item.pszText, lpnmlv->item.cchTextMax, string->buffer);

				break;
			}

			case LV_COLUMN_LOG_REMOTEHOST:
			{
				string = (PR_STRING)_InterlockedCompareExchangePointer ((volatile PVOID_PTR)&ptr_log->remote_host_str, NULL, NULL);

				r_str_copy (lpnmlv->item.pszText, lpnmlv->item.cchTextMax, string ? string->buffer : r_locale_getstring (IDS_LOADING));

				break;
			}

			case LV_COLUMN_LOG_REMOTEPORT:
			{
				if (ptr_log->remote_port)
				{
					string = netaddr_formatport (ptr_log->remote_port, ptr_log->protocol);

					if (string)
					{
						r_str_copy (lpnmlv->item.pszText, lpnmlv->item.cchTextMax, string->buffer);

						r_obj_dereference (string);
					}
				}

				break;
			}

			case LV_COLUMN_LOG_PROTOCOL:
			{
				r_str_copy (lpnmlv->item.pszText, lpnmlv->item.cchTextMax, ptr_log->protocol_str ? ptr_log->protocol_str->buffer : r_locale_getstring (IDS_ANY));
				break;
			}

			case LV_COLUMN_LOG_DIRECTION:
			{
				string = rules_xml_getdirectionname (ptr_log->direction, ptr_log->is_loopback, FALSE);

				if (string)
				{
					r_str_copy (lpnmlv->item.pszText, lpnmlv->item.cchTextMax, string->buffer);

					r_obj_dereference (string);
				}

				break;
			}

			case LV_COLUMN_LOG_FILTER:
			{
				r_str_printf (lpnmlv->item.pszText, lpnmlv->item.cchTextMax, L"%s %s", ptr_log->is_allow ? L"[A]" : L"[B]", r_obj_getstringordefault (ptr_log->filter_name, r_locale_getstring (IDS_STATUS_EMPTY)));
				break;
			}
		}
	}

	if ((lpnmlv->item.mask & LVIF_IMAGE) == LVIF_IMAGE)
	{
		icon_id = appinfo_geticonid (ptr_log->app_hash, (INT)lpnmlv->hdr.idFrom);

		if (icon_id)
			lpnmlv->item.iImage = icon_id;
	}

	if ((lpnmlv->item.mask & LVIF_GROUPID) == LVIF_GROUPID)
		lpnmlv->item.iGroupId = listview_isitemhidden (lpnmlv->item.lParam) ? LV_HIDDEN_GROUP_ID : 0;
}

BOOLEAN listview_text_displayinfo (
	_In_ HWND hwnd,
	_In_ INT listview_id,
	_Inout_ LPNMLVDISPINFOW lpnmlv
)
{
	PITEM_NETWORK ptr_network;
	PITEM_RULE ptr_rule;
	PITEM_APP ptr_app;
	PITEM_LOG ptr_log;
	ULONG_PTR index;

	if (lpnmlv->item.iSubItem && lpnmlv->item.iSubItem == listview_getplaceholdercolumn (listview_id))
	{
		if ((lpnmlv->item.mask & LVIF_TEXT) == LVIF_TEXT && lpnmlv->item.cchTextMax > 0)
			lpnmlv->item.pszText[0] = UNICODE_NULL;

		return TRUE;
	}

	index = listview_getitemcontext (hwnd, listview_id, lpnmlv->item.iItem);

	if (listview_id == IDC_RULES_CUSTOM && userrules_ispathrow (index))
		listview_id = IDC_AUTORULES;

	switch (listview_id)
	{
		case IDC_AUTORULES:
		{
			autoruleui_displayinfo (hwnd, (INT)(INT_PTR)lpnmlv->hdr.idFrom, lpnmlv);
			return TRUE;
		}

		case IDC_APPS_PROGRAM:
		case IDC_APPS_SERVICE:
		case IDC_APPS_UWP:
		case IDC_RULE_APPS_ID:
		{
			ptr_app = rulesfile_getappitem ((ULONG)index);

			if (ptr_app)
			{
				listview_text_displayinfoapp_callback (ptr_app, lpnmlv);

				r_obj_dereference (ptr_app);

				return TRUE;
			}

			break;
		}

		case IDC_APPS_TRUSTED:
		{
			ptr_app = rulesfile_getappitem ((ULONG)index);

			if (ptr_app)
			{
				trusted_displayinfo (ptr_app, lpnmlv);

				r_obj_dereference (ptr_app);

				return TRUE;
			}

			break;
		}

		case IDC_RULES_BLOCKLIST:
		case IDC_RULES_SYSTEM:
		case IDC_RULES_CUSTOM:
		case IDC_APP_RULES_ID:
		{
			ptr_rule = (listview_id == IDC_APP_RULES_ID) ? editor_getapprule (hwnd, index) : rulesfile_getrulebyid (index);

			if (ptr_rule)
			{
				listview_text_displayinforule_callback (listview_id, ptr_rule, lpnmlv);

				r_obj_dereference (ptr_rule);

				return TRUE;
			}

			break;
		}

		case IDC_NETWORK:
		{
			ptr_network = netmon_getitem ((ULONG)index);

			if (ptr_network)
			{
				listview_text_displayinfonetwork_callback (ptr_network, lpnmlv);

				r_obj_dereference (ptr_network);

				return TRUE;
			}

			break;
		}

		case IDC_LOG:
		{
			ptr_log = rulesfile_getlogitem ((ULONG)index);

			if (ptr_log)
			{
				ptr_app = rulesfile_getappitem (ptr_log->app_hash);

				listview_text_displayinfolog_callback (lpnmlv, ptr_app, ptr_log);

				if (ptr_app)
					r_obj_dereference (ptr_app);

				r_obj_dereference (ptr_log);

				return TRUE;
			}

			break;
		}
	}

	return FALSE;
}
