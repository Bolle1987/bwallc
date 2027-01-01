// Copyright (c) 2027 Bolle - https://github.com/Bolle1987
// simplewall: Copyright (c) 2019-2026 Henry++

#pragma once

#include "lib/routine.h"
#include "core/model.h"

// the loader parses the user rules first so the internal rules can use their settings
typedef enum ENUM_TYPE_XML
{
	XML_TYPE_RULES_INTERNAL = 1,
	XML_TYPE_RULES = 2,
} ENUM_TYPE_XML;

typedef struct DB_INFORMATION
{
	R_XML_LIBRARY xml_library;

	PR_BYTE bytes;
	PR_BYTE hash;

	LONG version;
	ENUM_TYPE_XML type;

	BOOLEAN is_noroot;
	BOOLEAN is_altered; // the file holds more or something else than what was read
} DB_INFORMATION, *PDB_INFORMATION;

// snapshot of one g_rules_config entry, taken under lock_rules_config so the save
// path does not have to hold that lock while it looks up rules (see
// rules_xml_save_ruleconfig)
typedef struct DB_RULECONFIG_ENTRY
{
	PR_STRING name;
	PR_STRING apps; // the stored assignment, written back as it is while the rule is not loaded

	BOOLEAN is_enabled;
} DB_RULECONFIG_ENTRY, *PDB_RULECONFIG_ENTRY;

// bin/rules_internal.bin as scripts/pack_internal_rules.py writes it: 'BWR', the SHA-256 of the xml
// (32 bytes), then the xml compressed with LZNT1
static const BYTE db_container_fourcc[] = {
	0x42, 0x57, 0x52, // 'B', 'W', 'R'
};

#define XML_VERSION 1

#define XML_RULES_FILE_FORMAT L"%s-rules.xml"
#define XML_RULES_FILE_LKG_FORMAT L"%s-rules.xml.lkg" // last known good: the rules of the last valid start, loaded when the rules file cannot be


#if !defined(IPPROTO_GRE)
#define IPPROTO_GRE 47
#endif

#if !defined(IPPROTO_OSPF)
#define IPPROTO_OSPF 89
#endif

#if !defined(IPPROTO_VRRP)
#define IPPROTO_VRRP 112
#endif

#if !defined(IPPROTO_DCCP)
#define IPPROTO_DCCP 33
#endif

#if !defined(IPPROTO_RSVP)
#define IPPROTO_RSVP 46
#endif

#if !defined(IPPROTO_IPCOMP)
#define IPPROTO_IPCOMP 108
#endif

#if !defined(IPPROTO_MOBILITY)
#define IPPROTO_MOBILITY 135
#endif

#if !defined(IPPROTO_UDPLITE)
#define IPPROTO_UDPLITE 136
#endif

#if !defined(IPPROTO_MPLS_IN_IP)
#define IPPROTO_MPLS_IN_IP 137
#endif

#if !defined(IPPROTO_HIP)
#define IPPROTO_HIP 139
#endif

#if !defined(IPPROTO_SHIM6)
#define IPPROTO_SHIM6 140
#endif

#define DB_CONTAINER_SHA256_LENGTH 32UL
#define DB_CONTAINER_HEADER_LENGTH (sizeof (db_container_fourcc) + DB_CONTAINER_SHA256_LENGTH)

_Success_ (SUCCEEDED (return))
HRESULT rules_xml_initialize (
	_Out_ PDB_INFORMATION db_info,
	_In_ BOOLEAN is_reader
);

VOID rules_xml_destroy (
	_Inout_ PDB_INFORMATION db_info
);

_Success_ (NT_SUCCESS (return))
NTSTATUS rules_xml_gethash (
	_In_ PR_BYTEREF bytes,
	_Out_ PR_BYTE_PTR out_buffer
);

_Success_ (NT_SUCCESS (return))
NTSTATUS rules_xml_ishashvalid (
	_In_ PR_BYTEREF buffer,
	_In_ PR_BYTEREF hash_bytes
);

_Success_ (NT_SUCCESS (return))
NTSTATUS rules_xml_openfrombuffer (
	_Inout_ PDB_INFORMATION db_info,
	_In_ PR_STORAGE storage,
	_In_ ENUM_TYPE_XML type
);

_Success_ (NT_SUCCESS (return))
NTSTATUS rules_xml_openfromfile (
	_Inout_ PDB_INFORMATION db_info,
	_In_ PR_STRING path,
	_In_ ENUM_TYPE_XML type
);

_Success_ (NT_SUCCESS (return))
NTSTATUS rules_xml_countitems (
	_In_ PR_STRING path,
	_Out_ PULONG out_apps_count,
	_Out_ PULONG out_rules_count
);

_Success_ (NT_SUCCESS (return))
NTSTATUS rules_xml_decodebody (
	_Inout_ PDB_INFORMATION db_info
);

_Success_ (NT_SUCCESS (return))
NTSTATUS rules_xml_decodebuffer (
	_Inout_ PDB_INFORMATION db_info,
	_In_ ENUM_TYPE_XML type
);

_Success_ (NT_SUCCESS (return))
NTSTATUS rules_xml_parse (
	_Inout_ PDB_INFORMATION db_info,
	_In_ ENUM_TYPE_XML type
);

VOID rules_xml_parse_app (
	_Inout_ PDB_INFORMATION db_info
);

VOID rules_xml_setruleapps (
	_Inout_ PITEM_RULE ptr_rule,
	_In_ PR_STRINGREF apps
);

VOID rules_xml_parse_rule (
	_Inout_ PDB_INFORMATION db_info,
	_In_ ENUM_TYPE_DATA type
);

VOID rules_xml_parse_ruleconfig (
	_Inout_ PDB_INFORMATION db_info
);

VOID rules_xml_parse_autorule (
	_Inout_ PDB_INFORMATION db_info
);

_Success_ (NT_SUCCESS (return))
NTSTATUS rules_xml_savetofile (
	_Inout_ PDB_INFORMATION db_info,
	_In_ PR_STRING path,
	_In_ ENUM_TYPE_XML type,
	_In_ LONG64 timestamp,
	_In_opt_ const BY_HANDLE_FILE_INFORMATION* approved
);

_Success_ (NT_SUCCESS (return))
NTSTATUS rules_xml_save_streamtofile (
	_Inout_ PDB_INFORMATION db_info,
	_In_ PR_STRING path,
	_In_opt_ const BY_HANDLE_FILE_INFORMATION* approved
);

VOID rules_xml_save_app (
	_Inout_ PDB_INFORMATION db_info
);

VOID rules_xml_save_rule (
	_Inout_ PDB_INFORMATION db_info
);

VOID rules_xml_save_ruleconfig (
	_Inout_ PDB_INFORMATION db_info
);

VOID rules_xml_save_autorules (
	_Inout_ PDB_INFORMATION db_info
);

_Ret_maybenull_
LPCWSTR rules_xml_getconnectionstatename (
	_In_ ULONG state
);

_Ret_maybenull_
PR_STRING rules_xml_getdirectionname (
	_In_ FWP_DIRECTION direction,
	_In_ BOOLEAN is_loopback,
	_In_ BOOLEAN is_localized
);
LPCWSTR rules_xml_getprotoname (
	_In_ ULONG proto,
	_In_ ADDRESS_FAMILY af,
	_In_opt_ LPCWSTR default_value
);
