// Copyright (c) 2027 Bolle - https://github.com/Bolle1987

#include "lib/routine.h"
#include "core/updatecheck.h"
#include "app.h"


static const BYTE update_modulus[] = {
	0xb0, 0x3b, 0x16, 0x28, 0x54, 0xf5, 0xd3, 0x70, 0x28, 0xf6, 0x1c, 0x9d, 0xe3, 0x9f, 0xc9, 0x69,
	0x62, 0xb1, 0x79, 0x14, 0xb5, 0x90, 0x27, 0x0b, 0x7a, 0xbe, 0x4e, 0x71, 0x99, 0xe8, 0x4e, 0x52,
	0x01, 0x53, 0x3b, 0x13, 0x04, 0x6c, 0xf8, 0x7b, 0xc3, 0xdd, 0xc7, 0x76, 0x92, 0xc9, 0xaf, 0xeb,
	0x33, 0x18, 0xbc, 0x62, 0x9c, 0x9b, 0xe5, 0x95, 0x5d, 0x83, 0xd6, 0xd2, 0x19, 0x12, 0x7a, 0x9f,
	0x45, 0x84, 0xd6, 0x56, 0xff, 0xc5, 0xbf, 0x4a, 0xb9, 0xec, 0xcc, 0x8d, 0x3e, 0x94, 0xd7, 0x61,
	0x4a, 0x82, 0xce, 0x4e, 0x0f, 0xb5, 0xc6, 0x44, 0x85, 0xa2, 0xc8, 0x95, 0x0a, 0x7c, 0xa2, 0x0a,
	0x47, 0xd9, 0x96, 0xe0, 0x43, 0xdc, 0x22, 0xdd, 0x93, 0x87, 0xb1, 0x6b, 0xeb, 0x9e, 0xc4, 0xd9,
	0xfc, 0x95, 0x84, 0xb6, 0x21, 0x4f, 0x5a, 0x2d, 0x32, 0x30, 0x95, 0x93, 0x4a, 0x0e, 0x1a, 0x4f,
	0x3b, 0xc8, 0x1e, 0xe1, 0x96, 0x00, 0xf6, 0xcf, 0x70, 0x18, 0xfd, 0x1d, 0x3a, 0x11, 0x9d, 0x24,
	0x8e, 0xbc, 0x93, 0x77, 0xb8, 0xfc, 0xcd, 0xe4, 0x2b, 0xf3, 0xb4, 0x1d, 0x5b, 0x8e, 0x3f, 0x0b,
	0x68, 0x66, 0x24, 0xe9, 0x5e, 0x3f, 0xf0, 0xac, 0x97, 0xa5, 0xc3, 0x23, 0xb6, 0xc2, 0x3f, 0x9d,
	0xb2, 0x19, 0xf7, 0xe7, 0xbc, 0xd9, 0x4c, 0x3d, 0xa2, 0xbb, 0xd0, 0xb0, 0x06, 0x1f, 0xf3, 0x3b,
	0x86, 0xbc, 0xf3, 0x7c, 0x94, 0xbe, 0x93, 0x88, 0x04, 0x51, 0xb4, 0x5e, 0xa0, 0xbe, 0xec, 0xe7,
	0xde, 0xd0, 0xd9, 0x7f, 0xce, 0xd7, 0x8c, 0x5c, 0xa6, 0xb0, 0xde, 0x58, 0x20, 0xe6, 0xa5, 0xaf,
	0x08, 0x67, 0x02, 0xc6, 0xbc, 0x03, 0xf8, 0xcd, 0xdf, 0xa9, 0xea, 0x06, 0xe5, 0x01, 0x9a, 0xb6,
	0x2c, 0x3e, 0xa8, 0x12, 0xdd, 0x29, 0x3f, 0x95, 0xb8, 0xf1, 0xbd, 0xc6, 0xb8, 0xe1, 0x8d, 0x2f,
	0xe6, 0xb8, 0xf3, 0xe9, 0xde, 0x98, 0x84, 0x3d, 0x97, 0x31, 0x98, 0x82, 0x89, 0x23, 0x3e, 0xb1,
	0x56, 0x5c, 0xfb, 0x64, 0x08, 0xb3, 0x4b, 0xb4, 0x9e, 0x97, 0xad, 0x46, 0xc0, 0xc6, 0x7c, 0xf4,
	0xe3, 0xc1, 0xec, 0x5b, 0x8e, 0xb4, 0x55, 0x96, 0xef, 0x30, 0xc9, 0x73, 0x58, 0x0c, 0x36, 0x21,
	0x1c, 0x65, 0x9a, 0xd4, 0x9b, 0x1c, 0x5b, 0xe4, 0xfb, 0x3b, 0xf6, 0x39, 0xf6, 0xc4, 0x72, 0x78,
	0x13, 0x3c, 0xb2, 0xa6, 0x2d, 0x34, 0x85, 0xe3, 0xe2, 0xbb, 0x59, 0x0c, 0xf5, 0x82, 0x90, 0x52,
	0x8c, 0xa3, 0x9b, 0xbd, 0x25, 0xa9, 0x2f, 0x4c, 0x7b, 0x82, 0x07, 0x8c, 0x59, 0x96, 0x50, 0x3a,
	0x70, 0x1a, 0x25, 0x05, 0xff, 0xb0, 0x7f, 0x0f, 0x1d, 0x4b, 0x27, 0xf1, 0xf7, 0x47, 0xf5, 0x93,
	0x15, 0x14, 0x77, 0x44, 0x3d, 0x76, 0x7c, 0x0b, 0xbd, 0x63, 0xc8, 0x7f, 0x2c, 0x1b, 0xb1, 0x46,
	0xb3, 0x84, 0x09, 0x01, 0xbd, 0x1b, 0x94, 0x01, 0x9c, 0x32, 0x00, 0xa8, 0xa2, 0xca, 0x31, 0x6f,
	0x2a, 0xde, 0xc5, 0x43, 0x41, 0x57, 0x0f, 0xfa, 0x34, 0x4e, 0xd7, 0x0a, 0x91, 0x7c, 0xfe, 0x2f,
	0xc7, 0x80, 0x62, 0xe4, 0xad, 0x43, 0xea, 0xfa, 0xc2, 0x27, 0x0c, 0xd1, 0x44, 0xb6, 0xb7, 0x97,
	0x3a, 0xf8, 0xb2, 0xe8, 0xf7, 0xbf, 0xd0, 0xb5, 0x7e, 0x7f, 0x45, 0x27, 0xe8, 0xde, 0x8c, 0x7b,
	0xac, 0xb9, 0xd8, 0x34, 0x91, 0xa5, 0x42, 0xa9, 0x7b, 0x53, 0xc3, 0x1b, 0xd5, 0x2b, 0x4a, 0x56,
	0xe4, 0xd6, 0xed, 0x38, 0x2c, 0xc6, 0xbc, 0x18, 0x33, 0x2f, 0x8e, 0xe3, 0x09, 0x0f, 0x46, 0x0a,
	0x96, 0xb8, 0x0f, 0xdb, 0x83, 0x95, 0x7d, 0xdf, 0xdf, 0x62, 0x64, 0xd8, 0x49, 0x5b, 0x5a, 0xb2,
	0x68, 0x22, 0x4a, 0xaf, 0x95, 0xda, 0x88, 0x70, 0x63, 0x24, 0xb6, 0xb1, 0x52, 0x25, 0x1e, 0x75
};

static const BYTE update_fingerprint[] = {
	0x32, 0xff, 0xc3, 0x2c, 0x8c, 0x06, 0xfd, 0x08, 0x4d, 0xf2, 0x79, 0xee, 0x52, 0x98, 0x91, 0x7e,
	0xfa, 0xf8, 0x3a, 0x05
};

typedef struct _SIGNATURE_KEY
{
	const BYTE *modulus;
	ULONG size;
	const BYTE *fingerprint;
} SIGNATURE_KEY;

static SIGNATURE_KEY signature_pinnedkey ()
{

	return (SIGNATURE_KEY){update_modulus, sizeof (update_modulus), update_fingerprint};
}

typedef struct _SIGNATURE_READER
{
	const BYTE *data;
	ULONG left;
} SIGNATURE_READER;

static const BYTE *signature_take (
	_Inout_ SIGNATURE_READER *reader,
	_In_ ULONG length
)
{
	const BYTE *data = reader->data;

	if (length > reader->left)
		return NULL;

	reader->left -= length;
	reader->data += length;

	return data;
}

static ULONG signature_number (
	_Inout_ SIGNATURE_READER *reader,
	_In_ ULONG length
)
{
	const BYTE *data = signature_take (reader, length);
	ULONG value = 0;

	if (!data)
		return ULONG_MAX;

	for (ULONG i = 0; i < length; i++)
		value = (value << 8) | data[i];

	return value;
}

static ULONG signature_lengthfield (
	_Inout_ SIGNATURE_READER *reader,
	_In_ BOOLEAN is_subpacket
)
{
	ULONG first = signature_number (reader, 1);
	ULONG second;

	if (first < 192)
		return first;

	if (first == 255)
		return signature_number (reader, 4);

	if (first > 254 || (!is_subpacket && first >= 224))
		return ULONG_MAX;

	second = signature_number (reader, 1);

	if (second == ULONG_MAX)
		return ULONG_MAX;

	return ((first - 192) << 8) + second + 192;
}

static BOOLEAN signature_issubpacketvalid (
	_Inout_ SIGNATURE_READER *reader,
	_In_ BOOLEAN is_hashed,
	_In_ const SIGNATURE_KEY *key,
	_Inout_ PBOOLEAN other_issuer
)
{
	ULONG size = signature_number (reader, 2);
	SIGNATURE_READER area = {signature_take (reader, size), size};
	BOOLEAN has_time = FALSE;

	if (!area.data)
		return FALSE;

	while (area.left)
	{
		ULONG length = signature_lengthfield (&area, TRUE);
		const BYTE *packet = signature_take (&area, length);

		if (!packet || !length)
			return FALSE;

		switch (packet[0] & 0x7f)
		{
			case 2:
				if (!is_hashed || length != 5 || has_time)
					return FALSE;

				has_time = TRUE;
				break;

			case 16:
				if (length != 9)
					return FALSE;

				if (memcmp (packet + 1, key->fingerprint + 12, 8))
					*other_issuer = TRUE;

				break;

			case 33:
				if (length != 22 || packet[1] != 4)
					return FALSE;

				if (memcmp (packet + 2, key->fingerprint, sizeof (update_fingerprint)))
					*other_issuer = TRUE;

				break;

			default:
				if (packet[0] & 0x80)
					return FALSE;
		}
	}

	return !is_hashed || has_time;
}

static NTSTATUS signature_verifyrsa (
	_In_ const SIGNATURE_KEY *issuer,
	_In_ LPCWSTR algorithm,
	_In_ PR_BYTE digest,
	_In_reads_bytes_ (size) const BYTE *value,
	_In_ ULONG size
)
{
	struct
	{
		BCRYPT_RSAKEY_BLOB header;
		BYTE exponent[3];
		BYTE modulus[sizeof (update_modulus)];
	} blob = {{BCRYPT_RSAPUBLIC_MAGIC, issuer->size * 8, 3, issuer->size, 0, 0}, {1, 0, 1}};
	BYTE padded[sizeof (update_modulus)] = {0};
	BCRYPT_PKCS1_PADDING_INFO padding = {algorithm};
	BCRYPT_KEY_HANDLE key;
	NTSTATUS status;

	if (size > issuer->size || issuer->size > sizeof (padded))
		return STATUS_INVALID_SIGNATURE;

	RtlCopyMemory (blob.modulus, issuer->modulus, issuer->size);
	RtlCopyMemory (padded + issuer->size - size, value, size);

	status = BCryptImportKeyPair (BCRYPT_RSA_ALG_HANDLE, NULL, BCRYPT_RSAPUBLIC_BLOB, &key, (PUCHAR)&blob,
		sizeof (blob.header) + sizeof (blob.exponent) + issuer->size, 0);

	if (!NT_SUCCESS (status))
		return status;

	status = BCryptVerifySignature (key, &padding, digest->buffer, (ULONG)digest->length, padded, issuer->size, BCRYPT_PAD_PKCS1);

	BCryptDestroyKey (key);

	return status;
}

static NTSTATUS signature_verify (
	_In_ const SIGNATURE_KEY *key,
	_In_reads_bytes_ (length) const BYTE *data,
	_In_ ULONG length,
	_Out_ PULONG manifest_length,
	_Out_opt_ PBOOLEAN other_issuer
)
{
	SIGNATURE_READER reader;
	const BYTE *line;
	const BYTE *body, *prefix, *value;
	ULONG header, size, hash, signed_length, bits, payload_length;
	BYTE trailer[6] = {4, 0xff};
	LPCWSTR algorithm;
	R_CRYPT_CONTEXT context;
	PR_BYTE digest = NULL;
	NTSTATUS status;

	BOOLEAN foreign = FALSE;

	*manifest_length = 0;

	if (other_issuer)
		*other_issuer = FALSE;

	if (!length || length > UPDATECHECK_DATA_LIMIT + UPDATECHECK_SIGNATURE_LIMIT)
		return STATUS_INVALID_SIGNATURE;

	line = memchr (data, '\n', length);

	if (!line)
		return STATUS_INVALID_SIGNATURE;

	line = memchr (line + 1, '\n', length - (line + 1 - data));

	if (!line)
		return STATUS_INVALID_SIGNATURE;

	reader.data = line + 1;
	payload_length = (ULONG)(reader.data - data);
	reader.left = length - payload_length;

	if (payload_length > UPDATECHECK_DATA_LIMIT || !reader.left || reader.left > UPDATECHECK_SIGNATURE_LIMIT)
		return STATUS_INVALID_SIGNATURE;

	header = signature_number (&reader, 1);

	if (header == 0xc2)
		size = signature_lengthfield (&reader, FALSE);
	else if (header >= 0x88 && header <= 0x8a)
		size = signature_number (&reader, 1u << (header & 3));
	else
		return STATUS_INVALID_SIGNATURE;

	body = reader.data;

	if (size != reader.left || signature_number (&reader, 3) != 0x040001)
		return STATUS_INVALID_SIGNATURE;

	hash = signature_number (&reader, 1);

	if (hash != 8 && hash != 10)
		return STATUS_INVALID_SIGNATURE;

	algorithm = hash == 8 ? BCRYPT_SHA256_ALGORITHM : BCRYPT_SHA512_ALGORITHM;

	if (!signature_issubpacketvalid (&reader, TRUE, key, &foreign))
		return STATUS_INVALID_SIGNATURE;

	signed_length = (ULONG)(reader.data - body);

	if (!signature_issubpacketvalid (&reader, FALSE, key, &foreign))
		return STATUS_INVALID_SIGNATURE;

	prefix = signature_take (&reader, 2);
	bits = signature_number (&reader, 2);

	if (!prefix || !bits || bits > sizeof (update_modulus) * 8)
		return STATUS_INVALID_SIGNATURE;

	size = (bits + 7) / 8;
	value = signature_take (&reader, size);

	if (!value || reader.left || (value[0] >> ((bits - 1) % 8)) != 1)
		return STATUS_INVALID_SIGNATURE;

	if (foreign)
	{
		if (other_issuer)
			*other_issuer = TRUE;

		return STATUS_INVALID_SIGNATURE;
	}

	trailer[4] = (BYTE)(signed_length >> 8);
	trailer[5] = (BYTE)signed_length;

	status = r_crypt_createhashcontext (&context, algorithm);

	if (!NT_SUCCESS (status))
		return status;

	status = r_crypt_hashbuffer (&context, (PVOID)data, payload_length);

	if (NT_SUCCESS (status))
		status = r_crypt_hashbuffer (&context, (PVOID)body, signed_length);

	if (NT_SUCCESS (status))
		status = r_crypt_hashbuffer (&context, trailer, sizeof (trailer));

	if (NT_SUCCESS (status))
		status = r_crypt_finalhashcontext (&context, NULL, &digest);

	r_crypt_destroycryptcontext (&context);

	if (!NT_SUCCESS (status))
		return status;

	if (memcmp (digest->buffer, prefix, 2))
		status = STATUS_INVALID_SIGNATURE;
	else
		status = signature_verifyrsa (key, algorithm, digest, value, size);

	r_obj_dereference (digest);

	if (NT_SUCCESS (status))
		*manifest_length = payload_length;

	return status;
}

NTSTATUS updatesignature_verify (
	_In_reads_bytes_ (length) const BYTE *data,
	_In_ ULONG length,
	_Out_ PULONG manifest_length,
	_Out_opt_ PBOOLEAN other_issuer
)
{
	SIGNATURE_KEY key = signature_pinnedkey ();

	return signature_verify (&key, data, length, manifest_length, other_issuer);
}

static BOOLEAN signature_readarmor (
	_In_reads_bytes_ (length) const BYTE *key,
	_In_ ULONG length,
	_Out_writes_bytes_to_ (UPDATECHECK_KEY_LIMIT, *size) PBYTE decoded,
	_Out_ PULONG size
)
{
	static const CHAR begin[] = "-----BEGIN PGP PUBLIC KEY BLOCK-----";
	static const CHAR end[] = "-----END PGP PUBLIC KEY BLOCK-----";
	const BYTE *data, *finish;

	if (length > UPDATECHECK_KEY_LIMIT || length < sizeof (begin) + sizeof (end) || memchr (key, 0, length))
		return FALSE;

	while (length && (key[length - 1] == '\r' || key[length - 1] == '\n'))
		length--;

	if (length < sizeof (begin) + sizeof (end))
		return FALSE;

	data = key + sizeof (begin) - 1;
	finish = key + length - (sizeof (end) - 1);

	if (memcmp (key, begin, sizeof (begin) - 1) || memcmp (finish, end, sizeof (end) - 1) || finish[-1] != '\n')
		return FALSE;

	for (ULONG i = 0; i < 2; i++)
	{
		if (data < finish && *data == '\r')
			data++;

		if (data >= finish || *data++ != '\n')
			return FALSE;
	}

	while (finish > data && (finish[-1] == '\r' || finish[-1] == '\n'))
		finish--;

	if (finish - data >= 6 && finish[-6] == '\n' && finish[-5] == '=')
		finish -= 5;

	if (data >= finish)
		return FALSE;

	*size = UPDATECHECK_KEY_LIMIT;

	return !!CryptStringToBinaryA ((LPCSTR)data, (ULONG)(finish - data), CRYPT_STRING_BASE64, decoded, size, NULL, NULL);
}

static BOOLEAN signature_readkey (
	_In_reads_bytes_ (size) const BYTE *data,
	_In_ ULONG size,
	_Out_ SIGNATURE_KEY *key,
	_Out_writes_bytes_ (20) PBYTE fingerprint
)
{
	SIGNATURE_READER reader = {data, size};
	ULONG header = signature_number (&reader, 1);
	ULONG length, bits;
	const BYTE *body;
	BYTE packet[3 + 13 + sizeof (update_modulus)];

	if (header == 0xc6)
		length = signature_lengthfield (&reader, FALSE);
	else if (header >= 0x98 && header <= 0x9a)
		length = signature_number (&reader, 1u << (header & 3));
	else
		return FALSE;

	body = signature_take (&reader, length);

	if (!body || (length != 397 && length != 525) || body[0] != 4 || body[5] != 1)
		return FALSE;

	bits = ((ULONG)body[6] << 8) | body[7];

	if (bits != (length - 13) * 8 || !(body[8] & 0x80) || !(body[length - 6] & 1) || memcmp (body + length - 5, "\x00\x11\x01\x00\x01", 5))
		return FALSE;

	packet[0] = 0x99;
	packet[1] = (BYTE)(length >> 8);
	packet[2] = (BYTE)length;
	RtlCopyMemory (packet + 3, body, length);

	if (!NT_SUCCESS (BCryptHash (BCRYPT_SHA1_ALG_HANDLE, NULL, 0, packet, length + 3, fingerprint, 20)))
		return FALSE;

	key->modulus = body + 8;
	key->size = bits / 8;
	key->fingerprint = fingerprint;

	return TRUE;
}

static VOID signature_formatfingerprint (
	_In_reads_bytes_ (20) const BYTE *fingerprint,
	_Out_writes_z_ (UPDATECHECK_FINGERPRINT_LENGTH) PWSTR text
)
{
	static const WCHAR hex[] = L"0123456789ABCDEF";

	for (ULONG i = 0; i < 20; i++)
	{
		if (i && !(i % 2))
			*text++ = L' ';

		*text++ = hex[fingerprint[i] >> 4];
		*text++ = hex[fingerprint[i] & 15];
	}

	*text = UNICODE_NULL;
}

VOID updatesignature_checkother (
	_In_ const UPDATECHECK_REQUEST *request,
	_In_reads_bytes_ (length) const BYTE *key,
	_In_ ULONG length,
	_Inout_ PUPDATECHECK_RESULT result
)
{
	SIGNATURE_KEY pinned = signature_pinnedkey ();
	SIGNATURE_KEY found;
	BYTE fingerprint[sizeof (update_fingerprint)];
	BYTE decoded[UPDATECHECK_KEY_LIMIT];
	UPDATECHECK_RESULT checked;
	ULONG size, manifest_length;

	if (!signature_readarmor (key, length, decoded, &size) || !signature_readkey (decoded, size, &found, fingerprint))
		return;

	result->state = UPDATECHECK_BADSIGNATURE;

	if (!memcmp (pinned.fingerprint, found.fingerprint, sizeof (fingerprint)) ||
		(pinned.size == found.size && !memcmp (pinned.modulus, found.modulus, pinned.size)))
		return;

	if (!NT_SUCCESS (signature_verify (&found, request->data, request->length, &manifest_length, NULL)))
		return;

	result->state = UPDATECHECK_BADRESPONSE;
	updatecheck_evaluate (request->data, manifest_length, APP_VERSION, &checked);

	if (checked.state != UPDATECHECK_LATEST && checked.state != UPDATECHECK_AVAILABLE)
		return;

	*result = checked;
	signature_formatfingerprint (found.fingerprint, result->found);
	result->state = UPDATECHECK_OTHERKEY;
}
