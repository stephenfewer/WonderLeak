#include "pch.h"
#include "ProcessSecurity.h"

namespace ProcessSecurity
{
	void harden(const ProcessSecurity::Settings& _settings)
	{
		auto kernel32 = GetModuleHandleW(L"kernel32.dll");
		if (kernel32 == NULL) {
			return;
		}

		typedef BOOL(WINAPI* SETPROCESSMITIGATIONPOLICY)(PROCESS_MITIGATION_POLICY, PVOID, SIZE_T);

		// Minimum OS: Windows 8 and above.
		auto pSetProcessMitigationPolicy = (SETPROCESSMITIGATIONPOLICY)GetProcAddress(kernel32, "SetProcessMitigationPolicy");
		if (pSetProcessMitigationPolicy != nullptr)
		{
			static constexpr BOOL audit = FALSE;

			// DEP.
			PROCESS_MITIGATION_DEP_POLICY policyDEP = { 0 };
			policyDEP.Enable = TRUE;
			policyDEP.DisableAtlThunkEmulation = TRUE;
			policyDEP.Permanent = TRUE;
			pSetProcessMitigationPolicy(ProcessDEPPolicy, &policyDEP, sizeof(PROCESS_MITIGATION_DEP_POLICY));

			// ASLR.
			PROCESS_MITIGATION_ASLR_POLICY policyASLR = { 0 };
			policyASLR.EnableBottomUpRandomization = TRUE;
			policyASLR.EnableForceRelocateImages = TRUE;
			policyASLR.EnableHighEntropy = TRUE;
			policyASLR.DisallowStrippedImages = TRUE;
			pSetProcessMitigationPolicy(ProcessASLRPolicy, &policyASLR, sizeof(PROCESS_MITIGATION_ASLR_POLICY));

			// Dynamic Code (AGC).
			if (_settings.dynamic_code)
			{
				PROCESS_MITIGATION_DYNAMIC_CODE_POLICY policyDynamicCode = { 0 };
				policyDynamicCode.ProhibitDynamicCode = TRUE;
				policyDynamicCode.AllowThreadOptOut = FALSE;
				policyDynamicCode.AllowRemoteDowngrade = FALSE;
				policyDynamicCode.AuditProhibitDynamicCode = audit;
				pSetProcessMitigationPolicy(ProcessDynamicCodePolicy, &policyDynamicCode, sizeof(PROCESS_MITIGATION_DYNAMIC_CODE_POLICY));
			}

			// Handle.
			PROCESS_MITIGATION_STRICT_HANDLE_CHECK_POLICY policyHandle = { 0 };
			policyHandle.RaiseExceptionOnInvalidHandleReference = TRUE;
			policyHandle.HandleExceptionsPermanentlyEnabled = TRUE;
			pSetProcessMitigationPolicy(ProcessStrictHandleCheckPolicy, &policyHandle, sizeof(PROCESS_MITIGATION_STRICT_HANDLE_CHECK_POLICY));

			// System Call Disable.
			if (_settings.system_call)
			{
				PROCESS_MITIGATION_SYSTEM_CALL_DISABLE_POLICY policySystemCall = { 0 };
				policySystemCall.Flags = 0;
				policySystemCall.DisallowWin32kSystemCalls = TRUE;
				policySystemCall.AuditDisallowWin32kSystemCalls = audit;
				policySystemCall.ReservedFlags = 0;
				pSetProcessMitigationPolicy(ProcessSystemCallDisablePolicy, &policySystemCall, sizeof(PROCESS_MITIGATION_SYSTEM_CALL_DISABLE_POLICY));
			}

			// Extension Points.
			PROCESS_MITIGATION_EXTENSION_POINT_DISABLE_POLICY policyExtPoint = { 0 };
			policyExtPoint.DisableExtensionPoints = TRUE;
			pSetProcessMitigationPolicy(ProcessExtensionPointDisablePolicy, &policyExtPoint, sizeof(PROCESS_MITIGATION_EXTENSION_POINT_DISABLE_POLICY));

			// Control Flow Guard (CFG).
			PROCESS_MITIGATION_CONTROL_FLOW_GUARD_POLICY policyControlFlow = { 0 };
			policyControlFlow.EnableControlFlowGuard = TRUE;
			policyControlFlow.EnableExportSuppression = TRUE;
			policyControlFlow.StrictMode = TRUE;
			pSetProcessMitigationPolicy(ProcessControlFlowGuardPolicy, &policyControlFlow, sizeof(PROCESS_MITIGATION_CONTROL_FLOW_GUARD_POLICY));

			//ProcessSignaturePolicy

			// Fonts.
			if (_settings.fonts)
			{
				PROCESS_MITIGATION_FONT_DISABLE_POLICY policyFonts = { 0 };
				policyFonts.DisableNonSystemFonts = FALSE;
				policyFonts.AuditNonSystemFontLoading = audit;
				pSetProcessMitigationPolicy(ProcessFontDisablePolicy, &policyFonts, sizeof(PROCESS_MITIGATION_FONT_DISABLE_POLICY));
			}

			// Image Load.
			PROCESS_MITIGATION_IMAGE_LOAD_POLICY policyImageLoad = { 0 };
			policyImageLoad.NoRemoteImages = TRUE;
			policyImageLoad.NoLowMandatoryLabelImages = TRUE;
			policyImageLoad.PreferSystem32Images = FALSE; // we want our DbgHelp.dll in our {app} folder.
			policyImageLoad.AuditNoRemoteImages = audit;
			policyImageLoad.AuditNoLowMandatoryLabelImages = audit;
			pSetProcessMitigationPolicy(ProcessImageLoadPolicy, &policyImageLoad, sizeof(PROCESS_MITIGATION_IMAGE_LOAD_POLICY));

			//ProcessSystemCallFilterPolicy

			// Payload Restriction.
			PROCESS_MITIGATION_PAYLOAD_RESTRICTION_POLICY policyPayloadRestrict = { 0 };
			policyPayloadRestrict.EnableExportAddressFilter = TRUE;
			policyPayloadRestrict.AuditExportAddressFilter = audit;
			policyPayloadRestrict.EnableExportAddressFilterPlus = TRUE;
			policyPayloadRestrict.AuditExportAddressFilterPlus = audit;
			policyPayloadRestrict.EnableImportAddressFilter = TRUE;
			policyPayloadRestrict.AuditImportAddressFilter = audit;
			policyPayloadRestrict.EnableRopStackPivot = TRUE;
			policyPayloadRestrict.AuditRopStackPivot = audit;
			policyPayloadRestrict.EnableRopCallerCheck = TRUE;
			policyPayloadRestrict.AuditRopCallerCheck = audit;
			policyPayloadRestrict.EnableRopSimExec = TRUE;
			policyPayloadRestrict.AuditRopSimExec = audit;
			pSetProcessMitigationPolicy(ProcessPayloadRestrictionPolicy, &policyPayloadRestrict, sizeof(PROCESS_MITIGATION_PAYLOAD_RESTRICTION_POLICY));

			// Child Process.
			if (_settings.child_process)
			{
				PROCESS_MITIGATION_CHILD_PROCESS_POLICY policyChildProcess = { 0 };
				policyChildProcess.NoChildProcessCreation = TRUE;
				policyChildProcess.AuditNoChildProcessCreation = audit;
				policyChildProcess.AllowSecureProcessCreation = TRUE;
				pSetProcessMitigationPolicy(ProcessChildProcessPolicy, &policyChildProcess, sizeof(PROCESS_MITIGATION_CHILD_PROCESS_POLICY));
			}

			// Side Channel Isolation.
			PROCESS_MITIGATION_SIDE_CHANNEL_ISOLATION_POLICY policySideChannelIsolation = { 0 };
			policySideChannelIsolation.SmtBranchTargetIsolation = TRUE;
			policySideChannelIsolation.IsolateSecurityDomain = TRUE;
			policySideChannelIsolation.DisablePageCombine = TRUE;
			policySideChannelIsolation.SpeculativeStoreBypassDisable = TRUE;
			pSetProcessMitigationPolicy(ProcessSideChannelIsolationPolicy, &policySideChannelIsolation, sizeof(PROCESS_MITIGATION_SIDE_CHANNEL_ISOLATION_POLICY));

			// User Shadow Stack (CET).
			PROCESS_MITIGATION_USER_SHADOW_STACK_POLICY policyUserShadowStack = { 0 };
			policyUserShadowStack.EnableUserShadowStack = TRUE;
			policyUserShadowStack.AuditUserShadowStack = audit;
			policyUserShadowStack.SetContextIpValidation = TRUE;
			policyUserShadowStack.AuditSetContextIpValidation = audit;
			policyUserShadowStack.EnableUserShadowStackStrictMode = TRUE;
			policyUserShadowStack.BlockNonCetBinaries = TRUE;
			policyUserShadowStack.BlockNonCetBinariesNonEhcont = TRUE;
			policyUserShadowStack.AuditBlockNonCetBinaries = audit;
			policyUserShadowStack.CetDynamicApisOutOfProcOnly = TRUE;
			policyUserShadowStack.SetContextIpValidationRelaxedMode = TRUE;
			pSetProcessMitigationPolicy(ProcessUserShadowStackPolicy, &policyUserShadowStack, sizeof(PROCESS_MITIGATION_USER_SHADOW_STACK_POLICY));
		}

		// Minimum OS: Windows Vista with SP1, Windows XP with SP3 and Server 2008
		SetProcessDEPPolicy(PROCESS_DEP_ENABLE | PROCESS_DEP_DISABLE_ATL_THUNK_EMULATION);

		// Minimum OS: Windows 7 and Server 2008 R2
		SetSearchPathMode(BASE_SEARCH_PATH_ENABLE_SAFE_SEARCHMODE | BASE_SEARCH_PATH_PERMANENT);

		// Exclude the current working directory from subsequent explicit and
		// delay-load DLL resolution. WonderLeak's private redistributables live
		// beside its executable; system dependencies must come from System32.
		// Resolve this at runtime because Windows 7 SP1 only exposes it when the
		// optional KB2533623 loader update is installed.
		typedef BOOL(WINAPI* SETDEFAULTDLLDIRECTORIES)(DWORD);
		auto pSetDefaultDllDirectories =
			reinterpret_cast<SETDEFAULTDLLDIRECTORIES>(
				GetProcAddress(kernel32, "SetDefaultDllDirectories")
			);
		if (pSetDefaultDllDirectories != nullptr)
		{
			pSetDefaultDllDirectories(
				LOAD_LIBRARY_SEARCH_APPLICATION_DIR |
				LOAD_LIBRARY_SEARCH_SYSTEM32
			);
		}

		// Minimum OS: Windows XP and Server 2003
		HeapSetInformation(NULL, HeapEnableTerminationOnCorruption, NULL, 0);

		SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
	}
}
