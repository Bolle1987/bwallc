// Copyright (c) 2027 Bolle - https://github.com/Bolle1987

#pragma once

#include "lib/routine.h"

LONG listsort_comparetext (
	_In_opt_ LPCWSTR text1,
	_In_opt_ LPCWSTR text2
);

INT listsort_compare (
	_In_ LONG column_result,
	_In_ LONG name_result,
	_In_ ULONG id1,
	_In_ ULONG id2,
	_In_ BOOLEAN is_descend,
	_In_ BOOLEAN is_namedirected
);
