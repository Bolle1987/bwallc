// rmath.c
// project sdk library
//
// Copyright (c) 2012-2025 Henry++

#include "routine.h"

NTSTATUS r_math_generateguid (
	_Out_ LPGUID guid
)
{
	RPC_STATUS status;

	status = UuidCreate (guid);

	if (status == RPC_S_OK || status == RPC_S_UUID_LOCAL_ONLY)
		return STATUS_SUCCESS;

	return r_sys_doserrortontstatus (status);
}

ULONG r_math_hashinteger64 (
	_In_ LONG64 value
)
{
	// http://www.concentric.net/~Ttwang/tech/inthash.htm
	// https://gist.github.com/badboy/6267743?permalink_comment_id=1938983#64-bit-to-32-bit-hash-functions
	value = ~value + (value << 18);
	value = value ^ (value >> 31);
	value = value * 21;
	value = value ^ (value >> 11);
	value = value + (value << 6);
	value = value ^ (value >> 22);

	return (ULONG)value;
}

ULONG_PTR r_math_rounduptopoweroftwo (
	_In_ ULONG_PTR number
)
{
	number -= 1;

	number |= number >> 1;
	number |= number >> 2;
	number |= number >> 4;
	number |= number >> 8;
	number |= number >> 16;

	number |= number >> 32;

	return number + 1;
}
