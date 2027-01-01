// Copyright (c) 2027 Bolle - https://github.com/Bolle1987

#include "lib/routine.h"
#include "ui/listsort.h"

LONG listsort_comparetext (
	_In_opt_ LPCWSTR text1,
	_In_opt_ LPCWSTR text2
)
{
	return r_str_compare_logical (text1 ? text1 : L"", text2 ? text2 : L"");
}

INT listsort_compare (
	_In_ LONG column_result,
	_In_ LONG name_result,
	_In_ ULONG id1,
	_In_ ULONG id2,
	_In_ BOOLEAN is_descend,
	_In_ BOOLEAN is_namedirected
)
{
	if (column_result)
		return is_descend ? -column_result : column_result;

	if (name_result)
		return (is_descend && is_namedirected) ? -name_result : name_result;

	if (id1 != id2)
		return (id1 < id2) ? -1 : 1;

	return 0;
}
