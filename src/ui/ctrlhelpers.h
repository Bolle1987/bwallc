// Copyright (c) 2027 Bolle - https://github.com/Bolle1987
// simplewall: Copyright (c) 2016-2026 Henry++

#pragma once

#include "lib/routine.h"

HFONT ctrl_createfont (
	_Inout_ PLOGFONT logfont,
	_In_opt_ LONG size,
	_In_ BOOLEAN is_underline,
	_In_ LONG dpi_value
);

VOID ctrl_windowloadfont (
	_In_ LONG dpi_value
);

// the radio buttons first_id to last_id must be created in this order
VOID ctrl_setsegments (
	_In_ HWND hwnd,
	_In_ INT first_id,
	_In_ INT last_id,
	_In_ ULONG_PTR style,
	_In_ ULONG_PTR last_style
);

VOID ctrl_fitsegments (
	_In_ HWND hwnd,
	_In_ INT first_id,
	_In_ INT last_id
);

VOID ctrl_fitallsegments (
	_In_ HWND hwnd
);

// the parts own the icons until ctrl_destroysegmenticons; call again after a dpi change
VOID ctrl_setsegmenticons (
	_In_ HWND hwnd,
	_In_ INT first_id,
	_In_ INT last_id,
	_In_reads_ (last_id - first_id + 1) CONST ULONG *png_ids,
	_In_reads_opt_ (last_id - first_id + 1) CONST ULONG *png_grey_ids
);

VOID ctrl_setsegmentglyphs (
	_In_ HWND hwnd,
	_In_ INT first_id,
	_In_ INT last_id,
	_In_reads_ (last_id - first_id + 1) CONST ULONG *glyphs
);

VOID ctrl_destroysegmenticons (
	_In_ HWND hwnd,
	_In_ INT first_id,
	_In_ INT last_id
);

VOID ctrl_redrawsegments (
	_In_ HWND hwnd,
	_In_ INT first_id,
	_In_ INT last_id
);

VOID ctrl_settabstopsegments (
	_In_ HWND hwnd,
	_In_ INT first_id,
	_In_ INT last_id
);
