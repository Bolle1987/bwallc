// Copyright (c) 2027 Bolle - https://github.com/Bolle1987
// simplewall: Copyright (c) 2021-2026 Henry++

#pragma once

#include "lib/routine.h"

LONG_PTR listview_text_custdraw (
	_In_ HWND hwnd,
	_In_ LPNMLVCUSTOMDRAW lpnmlv
);

// NM_CUSTOMDRAW of a list whose one column takes the visible width, around the result its own
// custom draw gives
LONG_PTR listview_text_hidecolumnend (
	_In_ LPNMLVCUSTOMDRAW lpnmlv,
	_In_ LONG_PTR result
);

BOOLEAN listview_text_displayinfo (
	_In_ HWND hwnd,
	_In_ INT listview_id,
	_Inout_ LPNMLVDISPINFOW lpnmlv
);
