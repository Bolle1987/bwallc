// Copyright (c) 2027 Bolle - https://github.com/Bolle1987

#pragma once

#include "lib/routine.h"

// call on a page just made, before a scroll bar or a smaller height changes its size
VOID options_scroll_remember (
	_In_ HWND hpage
);

BOOLEAN options_scroll_isscrolling (
	_In_ HWND hpage
);

LONG options_scroll_getposition (
	_In_ HWND hpage
);

// pixels; a content that fits the room gets no scroll bar
VOID options_scroll_setrange (
	_In_ HWND hpage,
	_In_ LONG content,
	_In_ LONG room
);

VOID options_scroll_forget (
	_In_ HWND hpage
);

// back to the top before the dialog manager lays the page out for another dpi
// (WM_DPICHANGED_BEFOREPARENT); the window fits it again afterwards
VOID options_scroll_reset (
	_In_ HWND hpage
);

VOID options_scroll_onscroll (
	_In_ HWND hpage,
	_In_ WPARAM wparam
);

// FALSE for a page without a scroll bar
BOOLEAN options_scroll_onwheel (
	_In_ HWND hpage,
	_In_ WPARAM wparam
);

// the messages a page needs for its scroll bar; TRUE: handled
BOOLEAN options_scroll_onmessage (
	_In_ HWND hpage,
	_In_ UINT msg,
	_In_ WPARAM wparam,
	_In_ LPARAM lparam
);

// page_height and frame_height in dialog units
VOID options_scroll_fit (
	_In_ HWND hwnd,
	_In_ LONG page_height,
	_In_ LONG frame_height
);

BOOLEAN options_scroll_isothermonitor (
	_In_ HWND hwnd
);

// every window that turns it on turns it off again
VOID options_scroll_watchfocus (
	_In_ BOOLEAN is_on
);
