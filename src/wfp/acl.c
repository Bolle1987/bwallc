// Copyright (c) 2027 Bolle - https://github.com/Bolle1987
// simplewall: Copyright (c) 2020-2026 Henry++

#include "lib/routine.h"
#include "wfp/acl.h"
#include "core/state.h"
#include "wfp/wfp.h"

_Ret_maybenull_
PSID acl_querybuiltinsid (
	_In_ WELL_KNOWN_SID_TYPE sid_type
)
{
	PSID sid;
	ULONG sid_length = SECURITY_MAX_SID_SIZE;

	sid = (PSID)r_mem_allocate (sid_length);

	if (!CreateWellKnownSid (sid_type, NULL, sid, &sid_length))
	{
		r_log_v (LOG_LEVEL_ERROR, NULL, L"CreateWellKnownSid", NtLastError (), L"%d", sid_type);

		r_mem_free (sid);

		return NULL;
	}

	return sid;
}

static VOID acl_queryservicesid (
	_Out_ PR_BYTE_PTR out_buffer,
	_In_ LPWSTR service_name // r_sys_getservicesid takes a non-const LPWSTR, not LPCWSTR
)
{
	NTSTATUS status;

	status = r_sys_getservicesid (service_name, out_buffer);

	if (!NT_SUCCESS (status))
		r_log_v (LOG_LEVEL_ERROR, NULL, L"r_sys_getservicesid", status, L"%s", service_name);
}

VOID acl_generatecredentials ()
{
	config.builtin_netops_sid = acl_querybuiltinsid (WinBuiltinNetworkConfigurationOperatorsSid);

	config.builtin_admins_sid = acl_querybuiltinsid (WinBuiltinAdministratorsSid);

	config.builtin_current_sid = r_sys_getcurrenttoken ()->token_sid;

	acl_queryservicesid (&config.service_wdiservicehost_sid, L"WdiServiceHost");
	acl_queryservicesid (&config.service_policyagent_sid, L"PolicyAgent");
	acl_queryservicesid (&config.service_mpssvc_sid, L"mpssvc");
	acl_queryservicesid (&config.service_nlasvc_sid, L"NlaSvc");
	acl_queryservicesid (&config.service_rpcss_sid, L"RpcSs");
}

_Ret_maybenull_
PACL acl_createaccesscontrollist (
	_In_ PACL acl,
	_In_ BOOLEAN is_secure
)
{
	PACCESS_ALLOWED_ACE ace = NULL;
	EXPLICIT_ACCESS ea[3] = {0};
	PACL new_dacl = NULL;
	ULONG count = 0;
	BOOLEAN is_currentuserhaverights = FALSE, is_openforeveryone = FALSE, is_secured = FALSE;
	NTSTATUS status;

	for (WORD ace_index = 0; ace_index < acl->AceCount; ace_index++)
	{
		status = RtlGetAce (acl, ace_index, (PVOID_PTR)&ace);

		if (!NT_SUCCESS (status))
		{
			r_log_v (LOG_LEVEL_ERROR, NULL, L"RtlGetAce", status, L"%d", ace_index);

			continue;
		}

		if (ace->Header.AceType == ACCESS_ALLOWED_ACE_TYPE)
		{
			if (config.builtin_current_sid && RtlEqualSid (&ace->SidStart, config.builtin_current_sid))
			{
				if ((ace->Mask & (FWPM_GENERIC_EXECUTE | FWPM_GENERIC_WRITE | DELETE | WRITE_DAC | WRITE_OWNER)) != 0)
					is_currentuserhaverights = TRUE;
			}

			else if (RtlEqualSid (&ace->SidStart, &SeEveryoneSid))
			{
				if (((ace->Mask & ~(FWPM_ACTRL_CLASSIFY | FWPM_ACTRL_OPEN)) & (FWPM_GENERIC_EXECUTE | FWPM_GENERIC_READ)) != 0)
					is_openforeveryone = TRUE;
			}
		}
		else if (ace->Header.AceType == ACCESS_DENIED_ACE_TYPE)
		{
			if (RtlEqualSid (&ace->SidStart, &SeEveryoneSid))
			{
				// a deny ace that carries at least these rights already protects the object;
				// an exact mask compare would miss a functionally equivalent, wider ace
				if ((ace->Mask & (FWPM_ACTRL_WRITE | DELETE | WRITE_DAC | WRITE_OWNER)) == (FWPM_ACTRL_WRITE | DELETE | WRITE_DAC | WRITE_OWNER))
					is_secured = TRUE;
			}
		}
	}

	if (is_openforeveryone || is_currentuserhaverights || is_secured != is_secure)
	{
		if (is_currentuserhaverights)
			acl_setexplicitaccess (&ea[count++], NO_INHERITANCE, REVOKE_ACCESS, 0, config.builtin_current_sid);

		if (is_secure)
		{
			if (is_openforeveryone)
				acl_setexplicitaccess (&ea[count++], NO_INHERITANCE, REVOKE_ACCESS, 0, &SeEveryoneSid);

			acl_setexplicitaccess (&ea[count++], CONTAINER_INHERIT_ACE | OBJECT_INHERIT_ACE, DENY_ACCESS, FWPM_ACTRL_WRITE | DELETE | WRITE_DAC | WRITE_OWNER, &SeEveryoneSid);
		}
		else
		{
			// the deny goes with every other entry of Everyone, which keeps open and classify;
			// the write and delete rights go to the administrators, whose process the apply
			// runs in, never to Everyone
			acl_setexplicitaccess (&ea[count++], NO_INHERITANCE, SET_ACCESS, FWPM_ACTRL_CLASSIFY | FWPM_ACTRL_OPEN, &SeEveryoneSid);

			if (config.builtin_admins_sid)
				acl_setexplicitaccess (&ea[count++], NO_INHERITANCE, GRANT_ACCESS, FWPM_ACTRL_WRITE | DELETE | WRITE_DAC | WRITE_OWNER, config.builtin_admins_sid);
		}

		status = SetEntriesInAclW (count, ea, acl, &new_dacl);

		if (status != ERROR_SUCCESS)
		{
			// on failure new_dacl is undefined, so return NULL explicitly
			r_log (LOG_LEVEL_ERROR, NULL, L"SetEntriesInAclW", status, L"hardening failed");

			new_dacl = NULL;
		}

		return new_dacl;
	}

	return NULL;
}

VOID acl_setexplicitaccess (
	_Out_ PEXPLICIT_ACCESS ea,
	_In_ ULONG inheritance,
	_In_ ACCESS_MODE mode,
	_In_ ULONG rights,
	_In_opt_ PSID sid
)
{
	RtlSecureZeroMemory (ea, sizeof (EXPLICIT_ACCESS));

	ea->grfAccessPermissions = rights;
	ea->grfInheritance = inheritance;
	ea->grfAccessMode = mode;

	BuildTrusteeWithSidW (&(ea->Trustee), sid);
}

DWORD acl_setengineaccess (_In_ HANDLE engine, _In_ PACL dacl, _In_ PACL_SET_ENGINE_SECURITY setter)
{
	DWORD status = setter (engine, DACL_SECURITY_INFORMATION, NULL, NULL, dacl, NULL);
	if (status == ERROR_SUCCESS)
		status = setter (engine, OWNER_SECURITY_INFORMATION, &SeLocalServiceSid, NULL, NULL, NULL);

	return status;
}

VOID acl_setenginesecurity (
	_In_ HANDLE hengine
)
{
	PSECURITY_DESCRIPTOR security_descriptor = NULL;
	PACCESS_ALLOWED_ACE ace = NULL;
	EXPLICIT_ACCESS ea[0x12] = {0};
	PACL dacl = NULL, sacl = NULL, new_dacl = NULL;
	PSID sid_group = NULL, sid_owner = NULL;
	ULONG count = 0;
	BOOLEAN is_currentuserhaverights = FALSE, is_openforeveryone = FALSE;
	LONG status;

	status = FwpmEngineGetSecurityInfo0 (hengine, DACL_SECURITY_INFORMATION, &sid_owner, &sid_group, &dacl, &sacl, &security_descriptor);

	if (status != ERROR_SUCCESS)
	{
		r_log (LOG_LEVEL_ERROR, NULL, L"FwpmEngineGetSecurityInfo0", status, NULL);
		return;
	}

	if (dacl)
	{
		for (WORD ace_index = 0; ace_index < dacl->AceCount; ace_index++)
		{
			status = RtlGetAce (dacl, ace_index, (PVOID_PTR)&ace);

			if (!NT_SUCCESS (status))
			{
				r_log_v (LOG_LEVEL_ERROR, NULL, L"RtlGetAce", status, L"%d", ace_index);
				continue;
			}

			if (ace->Header.AceType != ACCESS_ALLOWED_ACE_TYPE)
				continue;

			if (config.builtin_current_sid && RtlEqualSid (&ace->SidStart, config.builtin_current_sid))
			{
				// an ace with even more than these rights still counts, so test for
				// "contains" instead of "equals"
				if ((ace->Mask & (FWPM_GENERIC_ALL | DELETE | WRITE_DAC | WRITE_OWNER)) == (FWPM_GENERIC_ALL | DELETE | WRITE_DAC | WRITE_OWNER))
					is_currentuserhaverights = TRUE;
			}

			else if (RtlEqualSid (&ace->SidStart, &SeEveryoneSid))
			{
				if (((ace->Mask & ~(FWPM_ACTRL_CLASSIFY | FWPM_ACTRL_OPEN)) & (FWPM_GENERIC_ALL)) != 0)
					is_openforeveryone = TRUE;
			}
		}

		if (is_currentuserhaverights || is_openforeveryone)
		{

			if (is_currentuserhaverights && config.builtin_current_sid)
				acl_setexplicitaccess (&ea[count++], NO_INHERITANCE, REVOKE_ACCESS, 0, config.builtin_current_sid);

			if (is_openforeveryone)
			{
				if (config.builtin_admins_sid)
				{
					acl_setexplicitaccess (&ea[count++], NO_INHERITANCE, GRANT_ACCESS, FWPM_GENERIC_ALL | DELETE | WRITE_DAC | WRITE_OWNER, config.builtin_admins_sid);
					acl_setexplicitaccess (&ea[count++], OBJECT_INHERIT_ACE | CONTAINER_INHERIT_ACE | INHERIT_ONLY_ACE, GRANT_ACCESS, 0x10000000, config.builtin_admins_sid);
				}

				if (config.builtin_netops_sid)
				{
					acl_setexplicitaccess (&ea[count++], NO_INHERITANCE, GRANT_ACCESS, FWPM_GENERIC_ALL | DELETE, config.builtin_netops_sid);
					acl_setexplicitaccess (&ea[count++], OBJECT_INHERIT_ACE | CONTAINER_INHERIT_ACE | INHERIT_ONLY_ACE, GRANT_ACCESS, 0xE0000000, config.builtin_netops_sid);
				}

				if (config.service_mpssvc_sid)
				{
					acl_setexplicitaccess (&ea[count++], NO_INHERITANCE, GRANT_ACCESS, FWPM_GENERIC_ALL | DELETE, (PSID)config.service_mpssvc_sid->buffer);
					acl_setexplicitaccess (&ea[count++], OBJECT_INHERIT_ACE | CONTAINER_INHERIT_ACE | INHERIT_ONLY_ACE, GRANT_ACCESS, 0xE0000000, (PSID)config.service_mpssvc_sid->buffer);
				}

				if (config.service_nlasvc_sid)
				{
					acl_setexplicitaccess (&ea[count++], NO_INHERITANCE, GRANT_ACCESS, FWPM_GENERIC_READ | FWPM_GENERIC_EXECUTE, (PSID)config.service_nlasvc_sid->buffer);
					acl_setexplicitaccess (&ea[count++], OBJECT_INHERIT_ACE | CONTAINER_INHERIT_ACE | INHERIT_ONLY_ACE, GRANT_ACCESS, 0xA0000000, (PSID)config.service_nlasvc_sid->buffer);
				}

				if (config.service_policyagent_sid)
				{
					acl_setexplicitaccess (&ea[count++], NO_INHERITANCE, GRANT_ACCESS, FWPM_GENERIC_ALL | DELETE, (PSID)config.service_policyagent_sid->buffer);
					acl_setexplicitaccess (&ea[count++], OBJECT_INHERIT_ACE | CONTAINER_INHERIT_ACE | INHERIT_ONLY_ACE, GRANT_ACCESS, 0xE0000000, (PSID)config.service_policyagent_sid->buffer);
				}

				if (config.service_rpcss_sid)
				{
					acl_setexplicitaccess (&ea[count++], NO_INHERITANCE, GRANT_ACCESS, FWPM_GENERIC_ALL | DELETE, (PSID)config.service_rpcss_sid->buffer);
					acl_setexplicitaccess (&ea[count++], OBJECT_INHERIT_ACE | CONTAINER_INHERIT_ACE | INHERIT_ONLY_ACE, GRANT_ACCESS, 0xE0000000, (PSID)config.service_rpcss_sid->buffer);
				}

				if (config.service_wdiservicehost_sid)
				{
					acl_setexplicitaccess (&ea[count++], NO_INHERITANCE, GRANT_ACCESS, FWPM_GENERIC_READ | FWPM_GENERIC_EXECUTE, (PSID)config.service_wdiservicehost_sid->buffer);
					acl_setexplicitaccess (&ea[count++], OBJECT_INHERIT_ACE | CONTAINER_INHERIT_ACE | INHERIT_ONLY_ACE, GRANT_ACCESS, 0xA0000000, (PSID)config.service_wdiservicehost_sid->buffer);
				}

				acl_setexplicitaccess (&ea[count++], OBJECT_INHERIT_ACE | CONTAINER_INHERIT_ACE, SET_ACCESS, FWPM_ACTRL_BEGIN_READ_TXN | FWPM_ACTRL_CLASSIFY | FWPM_ACTRL_OPEN | FWPM_ACTRL_SUBSCRIBE, &SeEveryoneSid);
			}

			status = SetEntriesInAclW (count, ea, dacl, &new_dacl);

			if (status != ERROR_SUCCESS)
			{
				r_log (LOG_LEVEL_ERROR, NULL, L"SetEntriesInAclW", status, NULL);
			}
			else
			{
				status = acl_setengineaccess (hengine, new_dacl, &FwpmEngineSetSecurityInfo0);

				if (status != ERROR_SUCCESS)
					r_log (LOG_LEVEL_ERROR, NULL, L"FwpmEngineSetSecurityInfo0", status, NULL);

				status = acl_setengineaccess (hengine, new_dacl, &FwpmNetEventsSetSecurityInfo0);

				if (status != ERROR_SUCCESS)
					r_log (LOG_LEVEL_ERROR, NULL, L"FwpmNetEventsSetSecurityInfo0", status, NULL);

				LocalFree (new_dacl);
			}
		}
	}

	if (security_descriptor)
		FwpmFreeMemory0 ((PVOID_PTR)&security_descriptor);
}

typedef ULONG (APIENTRY *FN_FWPM_GETSECURITYINFOBYKEY0)(
	_In_ HANDLE engine_handle,
	_In_ const GUID *key,
	_In_ SECURITY_INFORMATION security_info,
	_Out_opt_ PSID *sid_owner,
	_Out_opt_ PSID *sid_group,
	_Out_opt_ PACL *dacl,
	_Out_opt_ PACL *sacl,
	_Out_opt_ PSECURITY_DESCRIPTOR *security_descriptor
);

typedef ULONG (APIENTRY *FN_FWPM_SETSECURITYINFOBYKEY0)(
	_In_ HANDLE engine_handle,
	_In_ const GUID *key,
	_In_ SECURITY_INFORMATION security_info,
	_In_opt_ const SID *sid_owner,
	_In_opt_ const SID *sid_group,
	_In_opt_ PACL dacl,
	_In_opt_ PACL sacl
);

static VOID acl_setobjectsecurity (
	_In_ HANDLE hengine,
	_In_ LPCGUID guid,
	_In_ BOOLEAN is_secure,
	_In_ FN_FWPM_GETSECURITYINFOBYKEY0 get_fn,
	_In_ FN_FWPM_SETSECURITYINFOBYKEY0 set_fn,
	_In_ LPCWSTR get_fn_name,
	_In_ LPCWSTR set_fn_name
)
{
	PSECURITY_DESCRIPTOR security_descriptor = NULL;
	PSID sid_group = NULL, sid_owner = NULL;
	PACL dacl = NULL, sacl = NULL, new_dacl;
	ULONG status;

	status = get_fn (hengine, guid, DACL_SECURITY_INFORMATION, &sid_owner, &sid_group, &dacl, &sacl, &security_descriptor);

	if (status == ERROR_SUCCESS)
	{
		if (dacl)
		{
			new_dacl = acl_createaccesscontrollist (dacl, is_secure);

			if (new_dacl)
			{
				status = set_fn (hengine, guid, OWNER_SECURITY_INFORMATION | DACL_SECURITY_INFORMATION, (const SID *)config.builtin_admins_sid, NULL, new_dacl, NULL);

				if (status != ERROR_SUCCESS)
					r_log (LOG_LEVEL_ERROR, NULL, set_fn_name, status, NULL);

				LocalFree (new_dacl);
			}
		}
	}
	else
	{
		r_log (LOG_LEVEL_ERROR, NULL, get_fn_name, status, NULL);
	}

	if (security_descriptor)
		FwpmFreeMemory0 ((PVOID_PTR)&security_descriptor);
}

VOID acl_setprovidersecurity (
	_In_ HANDLE hengine,
	_In_ LPCGUID provider_guid,
	_In_ BOOLEAN is_secure
)
{
	acl_setobjectsecurity (hengine, provider_guid, is_secure, FwpmProviderGetSecurityInfoByKey0, FwpmProviderSetSecurityInfoByKey0, L"FwpmProviderGetSecurityInfoByKey0", L"FwpmProviderSetSecurityInfoByKey0");
}

VOID acl_setsublayersecurity (
	_In_ HANDLE hengine,
	_In_ LPCGUID sublayer_guid,
	_In_ BOOLEAN is_secure
)
{
	acl_setobjectsecurity (hengine, sublayer_guid, is_secure, FwpmSubLayerGetSecurityInfoByKey0, FwpmSubLayerSetSecurityInfoByKey0, L"FwpmSubLayerGetSecurityInfoByKey0", L"FwpmSubLayerSetSecurityInfoByKey0");
}

VOID acl_setcalloutsecurity (
	_In_ HANDLE hengine,
	_In_ LPCGUID callout_guid,
	_In_ BOOLEAN is_secure
)
{
	acl_setobjectsecurity (hengine, callout_guid, is_secure, FwpmCalloutGetSecurityInfoByKey0, FwpmCalloutSetSecurityInfoByKey0, L"FwpmCalloutGetSecurityInfoByKey0", L"FwpmCalloutSetSecurityInfoByKey0");
}

VOID acl_setfiltersecurity (
	_In_ HANDLE hengine,
	_In_ LPCGUID filter_guid,
	_In_ BOOLEAN is_secure,
	_In_ LPCWSTR file_name,
	_In_ ULONG line
)
{
	PSECURITY_DESCRIPTOR security_descriptor = NULL;
	PSID sid_group = NULL, sid_owner = NULL;
	PACL dacl = NULL, sacl = NULL, new_dacl;
	ULONG status;

	status = FwpmFilterGetSecurityInfoByKey0 (hengine, filter_guid, DACL_SECURITY_INFORMATION, &sid_owner, &sid_group, &dacl, &sacl, &security_descriptor);

	if (status == ERROR_SUCCESS)
	{
		if (dacl)
		{
			new_dacl = acl_createaccesscontrollist (dacl, is_secure);

			if (new_dacl)
			{
				status = FwpmFilterSetSecurityInfoByKey0 (hengine, filter_guid, OWNER_SECURITY_INFORMATION | DACL_SECURITY_INFORMATION, (const SID *)config.builtin_admins_sid, NULL, new_dacl, NULL);

				if (status != ERROR_SUCCESS)
					r_log_v (LOG_LEVEL_ERROR, NULL, L"FwpmFilterSetSecurityInfoByKey0", status, L"%s:%d", DBG_ARG_VAR);

				LocalFree (new_dacl);
			}
		}
	}
	else if (status != FWP_E_FILTER_NOT_FOUND)
	{
		r_log_v (LOG_LEVEL_ERROR, NULL, L"FwpmFilterGetSecurityInfoByKey0", status, L"%s:%d", DBG_ARG_VAR);
	}

	if (security_descriptor)
		FwpmFreeMemory0 ((PVOID_PTR)&security_descriptor);
}
