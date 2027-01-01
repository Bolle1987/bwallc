// Copyright (c) 2027 Bolle - https://github.com/Bolle1987

#pragma once

#include "lib/routine.h"

typedef enum _EDITOR_ROW_ACTION
{
	EDITOR_ROW_INSERT,
	EDITOR_ROW_REMOVE,
	EDITOR_ROW_REPLACE
} EDITOR_ROW_ACTION;

typedef BOOLEAN (*PEDITOR_ROW_WRITE) (_Inout_ PVOID context, _In_ ULONG index, _In_ EDITOR_ROW_ACTION action);

FORCEINLINE BOOLEAN editor_applyrowbatch (_In_ ULONG count, _In_ BOOLEAN replace, _In_ PEDITOR_ROW_WRITE write, _Inout_ PVOID context)
{
	ULONG first = replace ? 1 : 0;

	for (ULONG i = first; i < count; i++)
	{
		if (!write (context, i, EDITOR_ROW_INSERT))
		{
			while (i > first)
				write (context, --i, EDITOR_ROW_REMOVE);

			return FALSE;
		}
	}

	if (replace)
		write (context, 0, EDITOR_ROW_REPLACE);

	return TRUE;
}
