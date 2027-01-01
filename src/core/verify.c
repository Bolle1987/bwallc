// Copyright (c) 2027 Bolle - https://github.com/Bolle1987
// simplewall: Copyright (c) 2016-2026 Henry++

#include "lib/routine.h"
#include "core/verify.h"
#include "core/appinfo.h"
#include "core/autorule.h"
#include "core/config_keys.h"
#include "core/model.h"
#include "core/rulesfile.h"
#include "core/state.h"

_Success_ (NT_SUCCESS (return))
NTSTATUS verify_calculatefilehash (
	_In_ HANDLE hfile,
	_In_opt_ LPCWSTR algorithm_id,
	_Out_ PVOID_PTR out_file_hash,
	_Out_ PULONG out_file_hash_length,
	_Out_ HCATADMIN_PTR out_hcat_admin
)
{
	GUID DriverActionVerify = DRIVER_ACTION_VERIFY;
	HCATADMIN hcat_admin;
	PBYTE file_hash;
	ULONG file_hash_length = 0x20;
	NTSTATUS status;

	*out_file_hash_length = 0;
	*out_hcat_admin = NULL;
	*out_file_hash = NULL;

	if (!CryptCATAdminAcquireContext2 (&hcat_admin, &DriverActionVerify, algorithm_id, NULL, 0))
		return r_sys_doserrortontstatus (GetLastError ());

	file_hash = (PBYTE)r_mem_allocate (file_hash_length);

	if (!CryptCATAdminCalcHashFromFileHandle2 (hcat_admin, hfile, &file_hash_length, file_hash, 0))
	{
		file_hash = (PBYTE)r_mem_reallocate (file_hash, file_hash_length);

		if (!CryptCATAdminCalcHashFromFileHandle2 (hcat_admin, hfile, &file_hash_length, file_hash, 0))
		{
			status = r_sys_doserrortontstatus (GetLastError ());

			CryptCATAdminReleaseContext (hcat_admin, 0);

			r_mem_free (file_hash);

			return status;
		}
	}

	*out_file_hash_length = file_hash_length;
	*out_hcat_admin = hcat_admin;
	*out_file_hash = file_hash;

	return STATUS_SUCCESS;
}

_Ret_maybenull_
PR_STRING verify_getstring (
	_In_ HANDLE state_data
)
{
	PCRYPT_PROVIDER_SGNR prov_signer;
	PCRYPT_PROVIDER_DATA prov_data;
	PCRYPT_PROVIDER_CERT prov_cert;
	PR_STRING string;
	ULONG idx = 0, length;

	prov_data = WTHelperProvDataFromStateData (state_data);

	if (prov_data)
	{
		while (TRUE)
		{
			prov_signer = WTHelperGetProvSignerFromChain (prov_data, idx, FALSE, 0);

			if (!prov_signer)
				break;

			// index 0 is the signer's own certificate inside this signer's chain, idx counts
			// signers, not certificates
			prov_cert = WTHelperGetProvCertFromChain (prov_signer, 0);

			if (!prov_cert)
				break;

			// returns the character count including the terminator, or 0 on error, so the
			// length is checked before the terminator is subtracted
			length = CertGetNameStringW (prov_cert->pCert, CERT_NAME_ATTR_TYPE, 0, szOID_COMMON_NAME, NULL, 0);

			if (length > 2)
			{
				length -= 1;

				string = r_obj_createstring_ex (NULL, length * sizeof (WCHAR));

				CertGetNameStringW (prov_cert->pCert, CERT_NAME_ATTR_TYPE, 0, szOID_COMMON_NAME, string->buffer, length + 1);

				r_str_trimtonullterminator (&string->sr);

				return string;
			}

			idx += 1;
		}
	}

	return NULL;
}

typedef VOID (NTAPI *PAPP_VERIFY_CALLBACK) (
	_In_ HANDLE state_data,
	_In_opt_ PVOID context
);

// a successful check hands its state data to callback before the state is closed; without
// is_revocation nothing is fetched from the network
static LONG verify_trust (
	_In_ ULONG union_choice,
	_In_ PVOID union_data,
	_In_ LPGUID action_id,
	_In_opt_ PVOID policy_callback,
	_In_ BOOLEAN is_revocation,
	_In_opt_ PAPP_VERIFY_CALLBACK callback,
	_In_opt_ PVOID context
)
{
	WINTRUST_DATA trust_data = {0};
	LONG status;

	trust_data.cbStruct = sizeof (WINTRUST_DATA);
	trust_data.dwUIChoice = WTD_UI_NONE;
	trust_data.pPolicyCallbackData = policy_callback;
	trust_data.dwUnionChoice = union_choice;

	if (union_choice == WTD_CHOICE_FILE)
	{
		trust_data.pFile = (PWINTRUST_FILE_INFO)union_data;
	}
	else if (union_choice == WTD_CHOICE_CATALOG)
	{
		trust_data.pCatalog = (PWINTRUST_CATALOG_INFO)union_data;
	}
	else
	{
		return STATUS_INVALID_PARAMETER;
	}

	if (is_revocation)
	{
		trust_data.fdwRevocationChecks = WTD_REVOKE_WHOLECHAIN;
		trust_data.dwProvFlags = WTD_SAFER_FLAG;
	}
	else
	{
		trust_data.fdwRevocationChecks = WTD_REVOKE_NONE;
		trust_data.dwProvFlags = WTD_SAFER_FLAG | WTD_CACHE_ONLY_URL_RETRIEVAL;
	}

	trust_data.dwStateAction = WTD_STATEACTION_VERIFY;
	status = WinVerifyTrust (INVALID_HANDLE_VALUE, action_id, &trust_data);

	if (status == ERROR_SUCCESS && trust_data.hWVTStateData && callback)
		callback (trust_data.hWVTStateData, context);

	trust_data.dwStateAction = WTD_STATEACTION_CLOSE;
	WinVerifyTrust (INVALID_HANDLE_VALUE, action_id, &trust_data);

	return status;
}

static VOID NTAPI verify_getstringcallback (
	_In_ HANDLE state_data,
	_In_opt_ PVOID context
)
{
	*(PR_STRING_PTR)context = verify_getstring (state_data);
}

LONG verify_fromfile (
	_In_ ULONG union_choice,
	_In_ PVOID union_data,
	_In_ LPGUID action_id,
	_In_opt_ PVOID policy_callback,
	_Out_ PR_STRING_PTR signature_string
)
{
	*signature_string = NULL;

	return verify_trust (union_choice, union_data, action_id, policy_callback, r_config_getboolean (CFG_OCSP_ENABLED, FALSE, NULL), &verify_getstringcallback, signature_string);
}

static LONG verify_catalog (
	_In_ HANDLE hfile,
	_In_ LPCWSTR path,
	_In_opt_ LPCWSTR algorithm_id,
	_In_ BOOLEAN is_revocation,
	_In_opt_ PAPP_VERIFY_CALLBACK callback,
	_In_opt_ PVOID context
)
{
	GUID DriverActionVerify = DRIVER_ACTION_VERIFY;
	WINTRUST_CATALOG_INFO catalog_info = {0};
	DRIVER_VER_INFO ver_info = {0};
	CATALOG_INFO ci = {0};
	PR_STRING file_hash_tag;
	HCATADMIN hcat_admin;
	HCATINFO hcat_info;
	PVOID file_hash;
	LONG64 file_size;
	ULONG file_hash_length;
	LONG status = TRUST_E_NOSIGNATURE;

	if (!NT_SUCCESS (r_fs_getsize2 (NULL, hfile, &file_size)))
		return TRUST_E_SUBJECT_FORM_UNKNOWN;

	if (!file_size || file_size > r_calc_megabytes2bytes64 (32))
		return STATUS_FILE_TOO_LARGE;

	// the caller only gets a trust result, so a failed hash counts as an unknown subject
	if (!NT_SUCCESS (verify_calculatefilehash (hfile, algorithm_id, &file_hash, &file_hash_length, &hcat_admin)))
		return TRUST_E_SUBJECT_FORM_UNKNOWN;

	SetLastError (ERROR_SUCCESS);
	hcat_info = CryptCATAdminEnumCatalogFromHash (hcat_admin, (PBYTE)file_hash, file_hash_length, 0, NULL);

	if (hcat_info)
	{
		file_hash_tag = r_str_fromhex ((PUCHAR)file_hash, file_hash_length, TRUE);

		ci.cbStruct = sizeof (CATALOG_INFO);

		if (CryptCATCatalogInfoFromContext (hcat_info, &ci, 0))
		{
			// disable OS version checking by passing in a DRIVER_VER_INFO structure
			ver_info.cbStruct = sizeof (DRIVER_VER_INFO);

			catalog_info.cbStruct = sizeof (WINTRUST_CATALOG_INFO);
			catalog_info.pcwszCatalogFilePath = ci.wszCatalogFile;
			catalog_info.pcwszMemberFilePath = path;
			catalog_info.hMemberFile = hfile;
			catalog_info.pcwszMemberTag = file_hash_tag->buffer;
			catalog_info.pbCalculatedFileHash = (PBYTE)file_hash;
			catalog_info.cbCalculatedFileHash = file_hash_length;
			catalog_info.hCatAdmin = hcat_admin;

			status = verify_trust (WTD_CHOICE_CATALOG, &catalog_info, &DriverActionVerify, &ver_info, is_revocation, callback, context);

			if (ver_info.pcSignerCertContext)
				CertFreeCertificateContext (ver_info.pcSignerCertContext);
		}

		else
		{
			status = TRUST_E_SUBJECT_FORM_UNKNOWN;
		}

		CryptCATAdminReleaseCatalogContext (hcat_admin, hcat_info, 0);

		r_obj_dereference (file_hash_tag);
	}
	else
	{
		ULONG error = GetLastError ();

		if (error != ERROR_SUCCESS && error != ERROR_NOT_FOUND && error != ERROR_NO_MORE_ITEMS && error != (ULONG)CRYPT_E_NOT_FOUND)
			status = HRESULT_FROM_WIN32 (error);
	}

	CryptCATAdminReleaseContext (hcat_admin, 0);

	r_mem_free (file_hash);

	return status;
}

NTSTATUS verify_filefromcatalog (
	_In_ HANDLE hfile,
	_In_ LPCWSTR path,
	_In_opt_ LPCWSTR algorithm_id,
	_Out_ PR_STRING_PTR signature_string
)
{
	*signature_string = NULL;

	return verify_catalog (hfile, path, algorithm_id, r_config_getboolean (CFG_OCSP_ENABLED, FALSE, NULL), &verify_getstringcallback, signature_string);
}

_Ret_maybenull_
static PR_STRING verify_getnameattribute (
	_In_ PCCERT_CONTEXT cert_context,
	_In_ LPCSTR oid
)
{
	PR_STRING string;
	ULONG length;

	// the character count including the terminator, 1 for an attribute that is not there
	length = CertGetNameStringW (cert_context, CERT_NAME_ATTR_TYPE, 0, (PVOID)oid, NULL, 0);

	if (length <= 1)
		return NULL;

	string = r_obj_createstring_ex (NULL, (length - 1) * sizeof (WCHAR));

	CertGetNameStringW (cert_context, CERT_NAME_ATTR_TYPE, 0, (PVOID)oid, string->buffer, length);

	r_str_trimtonullterminator (&string->sr);

	if (r_obj_isstringempty2 (string))
	{
		r_obj_dereference (string);

		return NULL;
	}

	return string;
}

_Ret_maybenull_
static PR_STRING verify_getsubject (
	_In_ PCCERT_CONTEXT cert_context
)
{
	static const LPCSTR oids[] = {szOID_COMMON_NAME, szOID_ORGANIZATION_NAME, szOID_COUNTRY_NAME};
	static const LPCWSTR keys[] = {L"CN", L"O", L"C"};

	R_STRINGBUILDER sb;
	R_STRINGREF chr_sr;
	PR_STRING value;
	PR_STRING result = NULL;
	ULONG_PTR length;
	BOOLEAN is_quoted;
	WCHAR chr;

	r_obj_initializestringbuilder (&sb, 0x80);

	for (ULONG_PTR i = 0; i < RTL_NUMBER_OF (oids); i++)
	{
		value = verify_getnameattribute (cert_context, oids[i]);

		if (!value)
			continue;

		length = r_str_getlength2 (&value->sr);

		is_quoted = (value->buffer[0] == L' ' || value->buffer[length - 1] == L' ');

		for (ULONG_PTR j = 0; j < length && !is_quoted; j++)
		{
			chr = value->buffer[j];

			if (chr < 0x20 || wcschr (L",+=\"\\<>#;", chr))
				is_quoted = TRUE;
		}

		if (sb.string->length)
			r_obj_appendstringbuilder (&sb, L", ");

		r_obj_appendstringbuilderformat (&sb, L"%s=", keys[i]);

		if (is_quoted)
		{
			r_obj_appendstringbuilder (&sb, L"\"");

			for (ULONG_PTR j = 0; j < length; j++)
			{
				if (value->buffer[j] == L'"')
				{
					r_obj_appendstringbuilder (&sb, L"\"\"");
				}
				else
				{
					chr_sr.buffer = &value->buffer[j];
					chr_sr.length = sizeof (WCHAR);

					r_obj_appendstringbuilder2 (&sb, &chr_sr);
				}
			}

			r_obj_appendstringbuilder (&sb, L"\"");
		}
		else
		{
			r_obj_appendstringbuilder2 (&sb, &value->sr);
		}

		r_obj_dereference (value);
	}

	if (sb.string->length)
		result = r_obj_createstring2 (&sb.string->sr);

	r_obj_deletestringbuilder (&sb);

	return result;
}

_Ret_maybenull_
static PR_STRING verify_getthumbprint (
	_In_ PCCERT_CONTEXT cert_context
)
{
	BYTE hash[32];
	ULONG length = sizeof (hash);

	if (!CertGetCertificateContextProperty (cert_context, CERT_SHA256_HASH_PROP_ID, hash, &length) || length != sizeof (hash))
		return NULL;

	return r_str_fromhex (hash, length, TRUE);
}

_Ret_maybenull_
static PR_STRING verify_getkeyhash (
	_In_ PCCERT_CONTEXT cert_context
)
{
	BYTE hash[32];
	PBYTE encoded = NULL;
	ULONG encoded_length = 0;
	ULONG length = sizeof (hash);
	PR_STRING result = NULL;

	if (!CryptEncodeObjectEx (X509_ASN_ENCODING, X509_PUBLIC_KEY_INFO, &cert_context->pCertInfo->SubjectPublicKeyInfo, CRYPT_ENCODE_ALLOC_FLAG, NULL, &encoded, &encoded_length))
		return NULL;

	if (CryptHashCertificate2 (BCRYPT_SHA256_ALGORITHM, 0, NULL, encoded, encoded_length, hash, &length) && length == sizeof (hash))
		result = r_str_fromhex (hash, length, TRUE);

	LocalFree (encoded);

	return result;
}

// index 0 of the signer's chain is its own certificate, index 1 the issuing CA; a certificate trusted
// directly (a chain of one) is its own issuer. Index 2 is the PCA of AUTORULE_PUBLISHER only when it
// is not the last one, the root, and the issuing CA names its organization.
static VOID NTAPI verify_getsignercallback (
	_In_ HANDLE state_data,
	_In_opt_ PVOID context
)
{
	PAUTORULE_SIGNATURE signature;
	PCRYPT_PROVIDER_DATA prov_data;
	PCRYPT_PROVIDER_SGNR prov_signer;
	PCRYPT_PROVIDER_CERT prov_cert;
	PCRYPT_PROVIDER_CERT prov_issuer;
	PCRYPT_PROVIDER_CERT prov_pca;

	signature = (PAUTORULE_SIGNATURE)context;

	prov_data = WTHelperProvDataFromStateData (state_data);

	if (!prov_data)
		return;

	prov_signer = WTHelperGetProvSignerFromChain (prov_data, 0, FALSE, 0);

	if (!prov_signer || prov_signer->dwError != ERROR_SUCCESS || !prov_signer->csCertChain)
		return;

	prov_cert = WTHelperGetProvCertFromChain (prov_signer, 0);
	prov_issuer = (prov_signer->csCertChain > 1) ? WTHelperGetProvCertFromChain (prov_signer, 1) : prov_cert;

	if (!prov_cert || !prov_cert->pCert || !prov_issuer || !prov_issuer->pCert)
		return;

	signature->subject = verify_getsubject (prov_cert->pCert);
	signature->signer_thumbprint = verify_getthumbprint (prov_cert->pCert);
	signature->issuer_thumbprint = verify_getthumbprint (prov_issuer->pCert);
	signature->issuer_name = verify_getnameattribute (prov_issuer->pCert, szOID_COMMON_NAME);
	signature->issuer_org = verify_getnameattribute (prov_issuer->pCert, szOID_ORGANIZATION_NAME);

	// without the organization of the issuing CA the PCA cannot be used (AUTORULE_PUBLISHER)
	if (prov_signer->csCertChain > 3 && signature->issuer_org)
	{
		prov_pca = WTHelperGetProvCertFromChain (prov_signer, 2);

		if (prov_pca && prov_pca->pCert)
		{
			signature->pca_key = verify_getkeyhash (prov_pca->pCert);
			signature->pca_name = verify_getnameattribute (prov_pca->pCert, szOID_COMMON_NAME);
		}
	}
}

_Ret_maybenull_
static PR_STRING verify_getversionstring (
	_In_ LPCVOID ver_block,
	_In_ LPCWSTR entry_name,
	_In_ LCID lcid
)
{
	PR_STRING string;

	string = r_res_querystring (ver_block, entry_name, lcid);

	if (!string)
		return NULL;

	r_str_trimtonullterminator (&string->sr);
	r_str_trimstring2 (&string->sr, L" \t", 0);

	if (r_obj_isstringempty2 (string))
	{
		r_obj_dereference (string);

		return NULL;
	}

	return string;
}

// the largest version resource read: its root length is a 16-bit count of bytes
#define VERIFY_VERSION_RESOURCE_MAX 0x10000

// every entry is a read of its own; no real directory on the way to the version comes near
#define VERIFY_DIRECTORY_ENTRIES_MAX 0x400

typedef struct VERIFY_IMAGE
{
	HANDLE hfile;
	IMAGE_SECTION_HEADER sections[96];
	ULONG sections_count;
	ULONG resource_rva;
	BOOLEAN is_flat;
} VERIFY_IMAGE, *PVERIFY_IMAGE;

static NTSTATUS verify_readat (
	_In_ HANDLE hfile,
	_In_ ULONG64 offset,
	_Out_writes_bytes_ (length) PVOID buffer,
	_In_ ULONG length
)
{
	ULONG_PTR readed;
	NTSTATUS status;

	status = r_fs_setpos (hfile, (LONG64)offset);

	if (NT_SUCCESS (status))
		status = r_fs_readfile (hfile, buffer, length, &readed);

	if (status == STATUS_END_OF_FILE || (NT_SUCCESS (status) && readed != length))
		return STATUS_RESOURCE_DATA_NOT_FOUND;

	return status;
}

static NTSTATUS verify_readatrva (
	_In_ PVERIFY_IMAGE image,
	_In_ ULONG64 rva,
	_Out_writes_bytes_ (length) PVOID buffer,
	_In_ ULONG length
)
{
	PIMAGE_SECTION_HEADER section;

	if (image->is_flat)
		return verify_readat (image->hfile, rva, buffer, length);

	for (ULONG i = 0; i < image->sections_count; i++)
	{
		section = &image->sections[i];

		if (rva < section->VirtualAddress || rva + length > (ULONG64)section->VirtualAddress + section->SizeOfRawData)
			continue;

		// the loader rounds the start of the raw data down to a sector
		return verify_readat (image->hfile, (section->PointerToRawData & ~0x1FFUL) + (rva - section->VirtualAddress), buffer, length);
	}

	return STATUS_RESOURCE_DATA_NOT_FOUND;
}

static NTSTATUS verify_openimage (
	_In_ HANDLE hfile,
	_Out_ PVERIFY_IMAGE image
)
{
	IMAGE_DOS_HEADER dos_header;
	IMAGE_NT_HEADERS64 nt_headers;
	IMAGE_NT_HEADERS32 nt_headers32;
	PIMAGE_DATA_DIRECTORY directory;
	ULONG directories_count;
	ULONG64 offset;
	NTSTATUS status;

	RtlZeroMemory (image, sizeof (VERIFY_IMAGE));

	image->hfile = hfile;

	status = verify_readat (hfile, 0, &dos_header, sizeof (dos_header));

	if (!NT_SUCCESS (status))
		return status;

	if (dos_header.e_magic != IMAGE_DOS_SIGNATURE || dos_header.e_lfanew <= 0)
		return STATUS_RESOURCE_DATA_NOT_FOUND;

	offset = (ULONG64)dos_header.e_lfanew;

	status = verify_readat (hfile, offset, &nt_headers32, sizeof (nt_headers32));

	if (!NT_SUCCESS (status))
		return status;

	if (nt_headers32.Signature != IMAGE_NT_SIGNATURE)
		return STATUS_RESOURCE_DATA_NOT_FOUND;

	if (nt_headers32.OptionalHeader.Magic == IMAGE_NT_OPTIONAL_HDR32_MAGIC)
	{
		directory = &nt_headers32.OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_RESOURCE];
		directories_count = nt_headers32.OptionalHeader.NumberOfRvaAndSizes;
	}
	else if (nt_headers32.OptionalHeader.Magic == IMAGE_NT_OPTIONAL_HDR64_MAGIC)
	{
		status = verify_readat (hfile, offset, &nt_headers, sizeof (nt_headers));

		if (!NT_SUCCESS (status))
			return status;

		directory = &nt_headers.OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_RESOURCE];
		directories_count = nt_headers.OptionalHeader.NumberOfRvaAndSizes;
	}
	else
	{
		return STATUS_RESOURCE_DATA_NOT_FOUND;
	}

	if (directories_count <= IMAGE_DIRECTORY_ENTRY_RESOURCE || !directory->VirtualAddress || !directory->Size)
		return STATUS_RESOURCE_DATA_NOT_FOUND;

	// SectionAlignment lies at the same place in both headers. Below a page the loader maps the file as it is.
	image->is_flat = (nt_headers32.OptionalHeader.SectionAlignment < 0x1000);

	image->resource_rva = directory->VirtualAddress;
	image->sections_count = nt_headers32.FileHeader.NumberOfSections;

	if (!image->sections_count || image->sections_count > RTL_NUMBER_OF (image->sections))
		return STATUS_RESOURCE_DATA_NOT_FOUND;

	offset += FIELD_OFFSET (IMAGE_NT_HEADERS32, OptionalHeader) + nt_headers32.FileHeader.SizeOfOptionalHeader;

	return verify_readat (hfile, offset, image->sections, image->sections_count * sizeof (IMAGE_SECTION_HEADER));
}

// ids: accepted ids in the order of preference; without a match the first entry is taken if is_anyid
static NTSTATUS verify_findresource (
	_In_ PVERIFY_IMAGE image,
	_In_ ULONG directory_offset,
	_In_reads_ (ids_count) const USHORT *ids,
	_In_ ULONG ids_count,
	_In_ BOOLEAN is_anyid,
	_Out_ PULONG out_offset
)
{
	IMAGE_RESOURCE_DIRECTORY directory;
	IMAGE_RESOURCE_DIRECTORY_ENTRY entry;
	ULONG best = ids_count;
	ULONG64 rva;
	NTSTATUS status;

	*out_offset = 0;

	rva = (ULONG64)image->resource_rva + directory_offset;

	status = verify_readatrva (image, rva, &directory, sizeof (directory));

	if (!NT_SUCCESS (status))
		return status;

	if (directory.NumberOfIdEntries > VERIFY_DIRECTORY_ENTRIES_MAX)
		return STATUS_RESOURCE_DATA_NOT_FOUND;

	rva += sizeof (directory) + (ULONG64)directory.NumberOfNamedEntries * sizeof (entry);

	for (USHORT i = 0; i < directory.NumberOfIdEntries && best; i++)
	{
		status = verify_readatrva (image, rva + (ULONG64)i * sizeof (entry), &entry, sizeof (entry));

		if (!NT_SUCCESS (status))
			return status;

		if (i == 0 && is_anyid)
			*out_offset = entry.OffsetToData;

		for (ULONG j = 0; j < best; j++)
		{
			if (entry.Id == ids[j])
			{
				*out_offset = entry.OffsetToData;
				best = j;
			}
		}
	}

	return *out_offset ? STATUS_SUCCESS : STATUS_RESOURCE_DATA_NOT_FOUND;
}

_Success_ (NT_SUCCESS (return))
NTSTATUS verify_readversionblock (
	_In_ HANDLE hfile,
	_Outptr_result_maybenull_ PR_BYTE *out_block
)
{
	const USHORT type_id = (USHORT)(ULONG_PTR)RT_VERSION;
	const USHORT name_id = VS_VERSION_INFO;
	const USHORT languages[] = {
		MAKELANGID (LANG_NEUTRAL, SUBLANG_NEUTRAL),
		GetUserDefaultUILanguage (),
		GetSystemDefaultUILanguage (),
		MAKELANGID (LANG_ENGLISH, SUBLANG_ENGLISH_US),
	};

	IMAGE_RESOURCE_DATA_ENTRY data_entry;
	PVERIFY_IMAGE image;
	R_STORAGE ver_block;
	PVOID buffer = NULL;
	ULONG offset;
	NTSTATUS status;

	*out_block = NULL;

	image = r_mem_allocate (sizeof (VERIFY_IMAGE));

	status = verify_openimage (hfile, image);

	if (!NT_SUCCESS (status))
		goto CleanupExit;

	status = verify_findresource (image, 0, &type_id, 1, FALSE, &offset);

	if (NT_SUCCESS (status) && !(offset & IMAGE_RESOURCE_DATA_IS_DIRECTORY))
		status = STATUS_RESOURCE_DATA_NOT_FOUND;

	if (!NT_SUCCESS (status))
		goto CleanupExit;

	status = verify_findresource (image, offset & ~IMAGE_RESOURCE_DATA_IS_DIRECTORY, &name_id, 1, FALSE, &offset);

	if (NT_SUCCESS (status) && !(offset & IMAGE_RESOURCE_DATA_IS_DIRECTORY))
		status = STATUS_RESOURCE_DATA_NOT_FOUND;

	if (!NT_SUCCESS (status))
		goto CleanupExit;

	status = verify_findresource (image, offset & ~IMAGE_RESOURCE_DATA_IS_DIRECTORY, languages, RTL_NUMBER_OF (languages), TRUE, &offset);

	if (NT_SUCCESS (status) && (offset & IMAGE_RESOURCE_DATA_IS_DIRECTORY))
		status = STATUS_RESOURCE_DATA_NOT_FOUND;

	if (!NT_SUCCESS (status))
		goto CleanupExit;

	status = verify_readatrva (image, (ULONG64)image->resource_rva + offset, &data_entry, sizeof (data_entry));

	if (NT_SUCCESS (status) && (!data_entry.Size || data_entry.Size > VERIFY_VERSION_RESOURCE_MAX))
		status = STATUS_RESOURCE_DATA_NOT_FOUND;

	if (!NT_SUCCESS (status))
		goto CleanupExit;

	buffer = r_mem_allocate (data_entry.Size);

	status = verify_readatrva (image, data_entry.OffsetToData, buffer, data_entry.Size);

	if (!NT_SUCCESS (status))
		goto CleanupExit;

	r_obj_initializestorage (&ver_block, buffer, data_entry.Size);

	// the lengths in the block come from the file: VerQueryValueW only gets a checked copy
	*out_block = r_res_copyversionblock (&ver_block);

	if (!*out_block)
		status = STATUS_RESOURCE_DATA_NOT_FOUND;

CleanupExit:

	if (buffer)
		r_mem_free (buffer);

	r_mem_free (image);

	return status;
}

// read through hfile, the handle the signature was checked on: the resource section is covered by
// the embedded signature and by the file hash a catalog lists. No section is mapped: a drive that
// goes away while a mapped view is read ends the process.
static VOID verify_getversion (
	_In_ HANDLE hfile,
	_Inout_ PAUTORULE_SIGNATURE signature
)
{
	VS_FIXEDFILEINFO *ver_info = NULL;
	PR_BYTE block;
	LCID lcid;

	if (!NT_SUCCESS (verify_readversionblock (hfile, &block)))
		return;

	lcid = r_res_querytranslation (block->buffer);

	signature->original_filename = verify_getversionstring (block->buffer, L"OriginalFilename", lcid);
	signature->internal_name = verify_getversionstring (block->buffer, L"InternalName", lcid);
	signature->product_name = verify_getversionstring (block->buffer, L"ProductName", lcid);

	if (r_res_queryversion (block->buffer, (PVOID_PTR)&ver_info) && ver_info->dwSignature == VS_FFI_SIGNATURE)
	{
		signature->file_version = ((ULONG64)ver_info->dwFileVersionMS << 32) | ver_info->dwFileVersionLS;
		signature->is_versioninfo = TRUE;
	}

	r_obj_dereference (block);
}

VOID verify_file_forrule (
	_In_ PR_STRINGREF path,
	_In_ BOOLEAN is_revocation,
	_Out_ PAUTORULE_SIGNATURE signature
)
{
	GUID WinTrustActionGenericVerifyV2 = WINTRUST_ACTION_GENERIC_VERIFY_V2;
	WINTRUST_FILE_INFO file_info = {0};
	LARGE_INTEGER counter_start;
	LARGE_INTEGER counter_end;
	LARGE_INTEGER frequency;
	PR_STRING path_string;
	HANDLE hfile;
	NTSTATUS status;

	RtlZeroMemory (signature, sizeof (AUTORULE_SIGNATURE));

	signature->is_checked = TRUE;

	QueryPerformanceFrequency (&frequency);
	QueryPerformanceCounter (&counter_start);

	path_string = r_obj_createstring2 (path);

	// Without FILE_SHARE_WRITE nobody can change the content while signature and version are
	// read through this one handle, and a file someone has open for writing is not checked at
	// all. Deleting or renaming stays possible: it changes nothing in what this handle reads.
	status = r_fs_openfile (&path_string->sr, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, 0, FALSE, &hfile);

	if (!NT_SUCCESS (status))
	{
		signature->status = HRESULT_FROM_NT (status);
		goto CleanupExit;
	}

	file_info.cbStruct = sizeof (WINTRUST_FILE_INFO);
	file_info.pcwszFilePath = path_string->buffer;
	file_info.hFile = hfile;

	signature->status = verify_trust (WTD_CHOICE_FILE, &file_info, &WinTrustActionGenericVerifyV2, NULL, is_revocation, &verify_getsignercallback, signature);

	if (signature->status == TRUST_E_NOSIGNATURE)
	{
		signature->status = verify_catalog (hfile, path_string->buffer, BCRYPT_SHA256_ALGORITHM, is_revocation, &verify_getsignercallback, signature);

		if (signature->status == TRUST_E_NOSIGNATURE)
			signature->status = verify_catalog (hfile, path_string->buffer, BCRYPT_SHA1_ALGORITHM, is_revocation, &verify_getsignercallback, signature);

		signature->is_catalog = (signature->status == ERROR_SUCCESS);
	}

	// a signer without subject or thumbprints cannot be compared: not a valid signature here
	if (signature->status == ERROR_SUCCESS && (!signature->subject || !signature->signer_thumbprint || !signature->issuer_thumbprint))
		signature->status = TRUST_E_NO_SIGNER_CERT;

	if (signature->status == ERROR_SUCCESS)
	{
		// the version is optional, a file without one is checked all the same
		verify_getversion (hfile, signature);

		// WinVerifyTrust has moved the file position, the hash starts at the beginning
		if (NT_SUCCESS (r_fs_setpos (hfile, 0)))
		{
			if (!NT_SUCCESS (r_crypt_getfilehash (BCRYPT_SHA256_ALGORITHM, NULL, hfile, &signature->file_hash)))
				signature->file_hash = NULL;
		}
	}
	else
	{
		autorule_deletesignature (signature);
	}

	NtClose (hfile);

CleanupExit:

	QueryPerformanceCounter (&counter_end);

	if (frequency.QuadPart)
		signature->elapsed_ms = (ULONG)(((counter_end.QuadPart - counter_start.QuadPart) * 1000) / frequency.QuadPart);

	r_obj_dereference (path_string);
}

NTSTATUS verify_hashfile_forrule (
	_In_ PR_STRINGREF path,
	_Outptr_result_maybenull_ PR_STRING_PTR out_hash,
	_Out_opt_ PULONG64 out_version
)
{
	AUTORULE_SIGNATURE version_info = {0};
	PR_STRING path_string;
	LONG64 file_size;
	HANDLE hfile;
	NTSTATUS status;

	*out_hash = NULL;

	if (out_version)
		*out_version = 0;

	path_string = r_obj_createstring2 (path);

	// as verify_file_forrule: nobody can change the content while it is read
	status = r_fs_openfile (&path_string->sr, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, 0, FALSE, &hfile);

	r_obj_dereference (path_string);

	if (!NT_SUCCESS (status))
		return status;

	status = r_fs_getsize2 (NULL, hfile, &file_size);

	if (NT_SUCCESS (status) && file_size > AUTORULE_HASH_FILESIZE_MAX)
		status = STATUS_FILE_TOO_LARGE;

	if (NT_SUCCESS (status))
		status = r_crypt_getfilehash (BCRYPT_SHA256_ALGORITHM, NULL, hfile, out_hash);

	if (NT_SUCCESS (status) && out_version)
	{
		verify_getversion (hfile, &version_info);

		if (version_info.is_versioninfo)
			*out_version = version_info.file_version;

		autorule_deletesignature (&version_info);
	}

	NtClose (hfile);

	if (!NT_SUCCESS (status) && *out_hash)
		r_obj_clearreference ((PVOID_PTR)out_hash);

	return status;
}

LONG verify_getfilesignatureinfo (
	_Inout_ PITEM_APP_INFO ptr_app_info,
	_In_ HANDLE hfile
)
{
	GUID WinTrustActionGenericVerifyV2 = WINTRUST_ACTION_GENERIC_VERIFY_V2;
	WINTRUST_FILE_INFO file_info = {0};
	PR_STRING string = NULL;
	LONG status;

	// the old value stays in place until the new one is ready. This function runs on both the
	// g_file_queue and the notification queue, and the ui thread reads the value as well, so the
	// result is published in one locked swap at the end.

	file_info.cbStruct = sizeof (WINTRUST_FILE_INFO);
	file_info.pcwszFilePath = ptr_app_info->path->buffer;
	file_info.hFile = hfile;

	status = verify_fromfile (WTD_CHOICE_FILE, &file_info, &WinTrustActionGenericVerifyV2, NULL, &string);

	if (status == TRUST_E_NOSIGNATURE)
	{
		status = verify_filefromcatalog (hfile, ptr_app_info->path->buffer, BCRYPT_SHA256_ALGORITHM, &string);

		if (status == TRUST_E_NOSIGNATURE)
			status = verify_filefromcatalog (hfile, ptr_app_info->path->buffer, BCRYPT_SHA1_ALGORITHM, &string);
	}

	r_queuedlock_acquireexclusive (&lock_appinfo);

	r_obj_movereference ((PVOID_PTR)&ptr_app_info->signature_info, string);

	r_queuedlock_releaseexclusive (&lock_appinfo);

	return status;
}

NTSTATUS verify_getfileversioninfo (
	_Inout_ PITEM_APP_INFO ptr_app_info
)
{
	VS_FIXEDFILEINFO *ver_info = NULL;
	PR_STRING version_string = NULL;
	PR_BYTE block = NULL;
	R_STRINGBUILDER sb;
	HANDLE hfile;
	PR_STRING string;
	LCID lcid;
	NTSTATUS status;

	// see verify_getfilesignatureinfo: the old value stays in place until the new one is ready,
	// and is then replaced in one locked swap
	status = r_fs_openfile (&ptr_app_info->path->sr, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, 0, FALSE, &hfile);

	if (!NT_SUCCESS (status))
		goto CleanupExit;

	status = verify_readversionblock (hfile, &block);

	NtClose (hfile);

	if (!NT_SUCCESS (status))
		goto CleanupExit;

	r_obj_initializestringbuilder (&sb, 0);

	lcid = r_res_querytranslation (block->buffer);

	string = r_res_querystring (block->buffer, L"FileDescription", lcid);

	if (string)
	{
		r_obj_appendstringbuilder (&sb, SZ_TAB);
		r_obj_appendstringbuilder2 (&sb, &string->sr);

		r_obj_dereference (string);
	}

	if (r_res_queryversion (block->buffer, (PVOID_PTR)&ver_info))
	{
		r_obj_appendstringbuilder (&sb, r_obj_isstringempty2 (sb.string) ? SZ_TAB : L" ");
		r_obj_appendstringbuilderformat (&sb, L"%d.%d", HIWORD (ver_info->dwFileVersionMS), LOWORD (ver_info->dwFileVersionMS));

		if (HIWORD (ver_info->dwFileVersionLS) || LOWORD (ver_info->dwFileVersionLS))
		{
			r_obj_appendstringbuilderformat (&sb, L".%d", HIWORD (ver_info->dwFileVersionLS));

			if (LOWORD (ver_info->dwFileVersionLS))
				r_obj_appendstringbuilderformat (&sb, L".%d", LOWORD (ver_info->dwFileVersionLS));
		}
	}

	if (!r_obj_isstringempty2 (sb.string))
		r_obj_appendstringbuilder (&sb, SZ_CRLF);

	string = r_res_querystring (block->buffer, L"CompanyName", lcid);

	if (string)
	{
		r_obj_appendstringbuilder (&sb, SZ_TAB);
		r_obj_appendstringbuilder2 (&sb, &string->sr);
		r_obj_appendstringbuilder (&sb, SZ_CRLF);

		r_obj_dereference (string);
	}

	version_string = r_obj_finalstringbuilder (&sb);

	r_str_trimstring2 (&version_string->sr, DIVIDER_TRIM, 0);

CleanupExit:

	// the ui thread reads the same field, so swap it under lock_appinfo
	r_queuedlock_acquireexclusive (&lock_appinfo);

	r_obj_movereference ((PVOID_PTR)&ptr_app_info->version_info, version_string);

	r_queuedlock_releaseexclusive (&lock_appinfo);

	if (block)
		r_obj_dereference (block);

	return status;
}

NTSTATUS verify_getfilehashinfo (
	_In_ HANDLE hfile,
	_In_ ULONG app_hash,
	_Outptr_result_maybenull_ PR_STRING_PTR out_hash
)
{
	PITEM_APP ptr_app;
	PR_STRING string = NULL;
	BOOLEAN is_monitored;
	NTSTATUS status;

	*out_hash = NULL;

	ptr_app = rulesfile_getappitem (app_hash);

	if (!ptr_app)
		return STATUS_NOT_FOUND;

	// r_crypt_getfilehash starts at the current file position, which signature checking may change.
	r_fs_setpos (hfile, 0);

	status = r_crypt_getfilehash (BCRYPT_SHA256_ALGORITHM, NULL, hfile, &string);

	// An entry the app monitor watches (filemonitor_sync) keeps its hash: the monitor compares
	// the file with it and reports a change before it takes the new one. Replaced here first,
	// a file changed while bwall classic was not running or while the monitor was paused with the filters
	// off would pass without a report. Asked before lock_apps, rulesfile_isappused takes lock_rules.
	is_monitored = r_config_getboolean (CFG_ENABLE_APP_MONITOR, FALSE, NULL) && appinfo_isvalidbinary (ptr_app->real_path) && rulesfile_isappused (ptr_app);

	// The monitor can replace ptr_app->hash. Return a reference under lock_apps and preserve an existing
	// monitored hash. Otherwise the new result replaces the old hash, including NULL on failure.
	r_queuedlock_acquireexclusive (&lock_apps);

	if (is_monitored && ptr_app->hash)
	{
		if (string)
			r_obj_dereference (string);
	}
	else
	{
		r_obj_movereference ((PVOID_PTR)&ptr_app->hash, string);
	}

	*out_hash = ptr_app->hash ? r_obj_reference (ptr_app->hash) : NULL;

	r_queuedlock_releaseexclusive (&lock_apps);

	r_obj_dereference (ptr_app);

	return status;
}
