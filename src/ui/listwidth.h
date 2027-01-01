// Copyright (c) 2027 Bolle - https://github.com/Bolle1987

#pragma once

#include "lib/routine.h"

// wanted: every value whole; whole: what it keeps while another column can still give way;
// header: caption with the full margin; least: caption with the tight margin. header and least
// never drop below a value that must stay whole.
typedef struct _LISTWIDTH_COLUMN
{
	LONG wanted;
	LONG whole;
	LONG header;
	LONG least;
} LISTWIDTH_COLUMN, *PLISTWIDTH_COLUMN;

LONG listwidth_getrestcolumn (
	_In_ LONG column_count,
	_In_ LONG path_column,
	_In_reads_ (column_count) const BOOLEAN* is_fixed,
	_In_reads_ (column_count) const BOOLEAN* is_hidden,
	_In_ LONG placeholder_column
);

// Shares round up, so the returned reduction can exceed excess_width slightly.
LONG listwidth_shrink (
	_In_ LONG column_count,
	_Inout_updates_ (column_count) PLONG widths,
	_In_reads_ (column_count) const LONG* floors,
	_In_ LONG excess_width
);

// What does not fit once every column is at its floor stays too wide.
VOID listwidth_distribute (
	_In_ LONG column_count,
	_In_reads_ (column_count) const LISTWIDTH_COLUMN* columns,
	_In_ LONG rest_column,
	_In_ LONG total_width,
	_Out_writes_ (column_count) PLONG widths
);
