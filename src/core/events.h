// Copyright (c) 2027 Bolle - https://github.com/Bolle1987

#pragma once

#include "lib/routine.h"

// the data layer reports changes only by WM_MODEL_* messages to the main window: the lists belong to
// the ui thread. The receiver looks the entry up again by its hash or index and ignores one that is
// gone; a message carries no allocated memory, so an undelivered one leaves nothing behind.

// wparam of the WM_MODEL_* messages
#define MODEL_CHANGE_ADDED 1
#define MODEL_CHANGE_CHANGED 2
#define MODEL_CHANGE_REMOVED 3
#define MODEL_CHANGE_RESET 4 // every entry (of the type in lparam) is to be read again
#define MODEL_CHANGE_REDRAW 5 // only display data of an entry changed, repaint

// to the main window, from any thread; FALSE without a window or while the posts of this thread
// are suspended
BOOLEAN events_post (
	_In_ UINT msg,
	_In_ ULONG_PTR change,
	_In_ ULONG_PTR id
);

BOOLEAN events_isuithread (
	VOID
);

// as events_post, for the pairs of message and change listed in events.c: a second post before the
// receiver took the first (events_acknowledge) is dropped
BOOLEAN events_post_once (
	_In_ UINT msg,
	_In_ ULONG_PTR change
);

VOID events_acknowledge (
	_In_ UINT msg,
	_In_ ULONG_PTR change
);

// A rebuild of the tables on the ui thread (rulesfile_load) would otherwise post one event
// per entry. While suspended, posts of the suspending thread are dropped; the caller fills the
// lists from the tables afterwards. Posts of other threads go out as usual: their entries are
// either in the rebuilt tables or looked up in vain by the receiver.
VOID events_suspend (
	VOID
);

VOID events_resume (
	VOID
);
