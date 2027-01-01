// Copyright (c) 2027 Bolle - https://github.com/Bolle1987

#include "lib/routine.h"
#include "ui/listwidth.h"

LONG listwidth_getrestcolumn (
	_In_ LONG column_count,
	_In_ LONG path_column,
	_In_reads_ (column_count) const BOOLEAN* is_fixed,
	_In_reads_ (column_count) const BOOLEAN* is_hidden,
	_In_ LONG placeholder_column
)
{
	LONG rightmost = INT_ERROR;

	if (path_column >= 0 && path_column < column_count && !is_hidden[path_column] && !is_fixed[path_column])
		return path_column;

	if (column_count <= 0 || !is_fixed[0] || is_hidden[0])
		return 0;

	for (LONG i = column_count - 1; i >= 0; i--)
	{
		if (is_hidden[i] || i == placeholder_column)
			continue;

		if (!is_fixed[i])
			return i;

		if (rightmost == INT_ERROR)
			rightmost = i;
	}

	return rightmost;
}

LONG listwidth_shrink (
	_In_ LONG column_count,
	_Inout_updates_ (column_count) PLONG widths,
	_In_reads_ (column_count) const LONG* floors,
	_In_ LONG excess_width
)
{
	LONG64 spare_width = 0;
	LONG64 cut_width;
	LONG share, shrunk;
	LONG taken = 0;

	for (LONG i = 0; i < column_count; i++)
	{
		if (widths[i] > floors[i])
			spare_width += widths[i] - floors[i];
	}

	if (spare_width <= 0 || excess_width <= 0)
		return 0;

	cut_width = min ((LONG64)excess_width, spare_width);

	for (LONG i = 0; i < column_count; i++)
	{
		if (widths[i] <= floors[i])
			continue;

		share = (LONG)(((LONG64)(widths[i] - floors[i]) * cut_width + spare_width - 1) / spare_width);
		shrunk = max (widths[i] - share, floors[i]);

		taken += widths[i] - shrunk;
		widths[i] = shrunk;
	}

	return taken;
}

VOID listwidth_distribute (
	_In_ LONG column_count,
	_In_reads_ (column_count) const LISTWIDTH_COLUMN* columns,
	_In_ LONG rest_column,
	_In_ LONG total_width,
	_Out_writes_ (column_count) PLONG widths
)
{
	PLONG floors;
	LONG excess_width, cut_width;
	BOOLEAN has_rest;

	if (column_count <= 0)
		return;

	has_rest = (rest_column >= 0 && rest_column < column_count);
	excess_width = -total_width;

	for (LONG i = 0; i < column_count; i++)
	{
		widths[i] = columns[i].wanted;
		excess_width += widths[i];
	}

	if (has_rest && excess_width > 0)
	{
		cut_width = max (min (excess_width, widths[rest_column] - columns[rest_column].least), 0);

		widths[rest_column] -= cut_width;
		excess_width -= cut_width;
	}

	floors = (PLONG)r_mem_allocate (sizeof (LONG) * (SIZE_T)column_count);

	for (INT pass = 0; pass < 3 && excess_width > 0; pass++)
	{
		for (LONG i = 0; i < column_count; i++)
		{
			if (has_rest && i == rest_column)
			{
				floors[i] = widths[i];
			}
			else
			{
				floors[i] = (pass == 0) ? columns[i].whole : ((pass == 1) ? columns[i].header : columns[i].least);
			}
		}

		excess_width -= listwidth_shrink (column_count, widths, floors, excess_width);
	}

	r_mem_free (floors);

	if (has_rest && excess_width < 0)
		widths[rest_column] -= excess_width;
}
