#include "../src/Common/pch.h"
#include "../src/WonderLeakAPI.h"

#include "test_main.h"

#include <errno.h>
#include <stdlib.h>

#pragma warning( disable : 6308 )

#if defined(__BORLANDC__)
#pragma option -w6953
#endif

bool verbose = false;

// Note: We may compile this on a non C++11 compiler (ie. bcb32.exe) so we cant use std::mutex.
class SimpleMutex
{
public:

	SimpleMutex(void) {
		InitializeCriticalSection(&this->cs);
	}

	~SimpleMutex(void) {
		DeleteCriticalSection(&this->cs);
	}

	void acquire(void) {
		EnterCriticalSection(&this->cs);
	}

	void release(void) {
		LeaveCriticalSection(&this->cs);
	}

private:
	CRITICAL_SECTION cs;
};

class MutexGuard
{
public:
	MutexGuard(SimpleMutex* _mutex) : mutex(_mutex) {
		this->mutex->acquire();
	}

	~MutexGuard(void) {
		this->mutex->release();
	}

private:
	SimpleMutex* mutex;
};

SimpleMutex mutex;

void log(FILE* _stream, const char* _format, ...)
{
	if ((!verbose && _stream != stderr) || _format == nullptr) {
		return;
	}

	MutexGuard guard((SimpleMutex*)&mutex);

	va_list args;

	va_start(args, _format);

	if (_stream == stderr) {
		fprintf(_stream, "\x1B[31m");
	}

	fprintf(_stream, "    [%" PRIu32 "] ", (unsigned int)GetCurrentProcessId());

	_vfprintf_l(_stream, _format, NULL, args);

	if (_stream == stderr) {
		fprintf(_stream, "\x1B[0m");
	}

	va_end(args);
};

void log(FILE* _stream, const wchar_t* _format, ...)
{
	if ((!verbose && _stream != stderr) || _format == nullptr) {
		return;
	}

	MutexGuard guard((SimpleMutex*)&mutex);

	va_list args;

	va_start(args, _format);

	if (_stream == stderr) {
		fwprintf(_stream, L"\x1B[31m");
	}

	fwprintf(_stream, L"    [%" PRIu32 "] ", (unsigned int)GetCurrentProcessId());

	_vfwprintf_l(_stream, _format, NULL, args);

	if (_stream == stderr) {
		fwprintf(_stream, L"\033[0m");
	}

	va_end(args);
};

bool noassert = false;

void _release_wassert(const wchar_t* _Message, const wchar_t* _File, unsigned _Line)
{
	if (noassert) {
		return;
	}

	log(stderr, L"Assertion failed: %s, file %s, line %" PRIu32 "\n", _Message, _File, _Line);

	ExitProcess(static_cast<UINT>(EXITCODE_FAILURE));
}

#define FNV_64_PRIME							((uint64_t)0x100000001B3ULL)

#define FNV_HASH_64( seed, value )				(( (uint64_t)(seed) ^ (uint64_t)(value) ) * FNV_64_PRIME )

uint64_t rand64(void)
{
	FILETIME ft = { 0 };

	GetSystemTimeAsFileTime(&ft);

#if defined(__BORLANDC__)
	auto hash = FNV_HASH_64(0, &rand64);
#else
	auto hash = FNV_HASH_64(__security_cookie, &rand64);
#endif

	hash = FNV_HASH_64(hash, ft.dwHighDateTime);

	hash = FNV_HASH_64(hash, GetTickCount64());

	hash = FNV_HASH_64(hash, ft.dwLowDateTime);

	return hash;
}

const char* test_exe_path = nullptr;

void enable_mitigations(void)
{
	BOOL audit = FALSE;

	HINSTANCE kernel32 = GetModuleHandleW(L"kernel32.dll");

	RELEASE_ASSERT(kernel32 != NULL);

	typedef BOOL(WINAPI* SETPROCESSMITIGATIONPOLICY)(PROCESS_MITIGATION_POLICY, PVOID, SIZE_T);

	// Minimum OS: Windows 8 and above.
	SETPROCESSMITIGATIONPOLICY pSetProcessMitigationPolicy = (SETPROCESSMITIGATIONPOLICY)GetProcAddress(kernel32, "SetProcessMitigationPolicy");
	if (pSetProcessMitigationPolicy != nullptr)
	{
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
		PROCESS_MITIGATION_DYNAMIC_CODE_POLICY policyDynamicCode = { 0 };
		policyDynamicCode.ProhibitDynamicCode = TRUE;
		policyDynamicCode.AllowThreadOptOut = FALSE;
		policyDynamicCode.AllowRemoteDowngrade = FALSE;
		policyDynamicCode.AuditProhibitDynamicCode = audit;
		pSetProcessMitigationPolicy(ProcessDynamicCodePolicy, &policyDynamicCode, sizeof(PROCESS_MITIGATION_DYNAMIC_CODE_POLICY));

		// Handle.
		PROCESS_MITIGATION_STRICT_HANDLE_CHECK_POLICY policyHandle = { 0 };
		policyHandle.RaiseExceptionOnInvalidHandleReference = TRUE;
		policyHandle.HandleExceptionsPermanentlyEnabled = TRUE;
		pSetProcessMitigationPolicy(ProcessStrictHandleCheckPolicy, &policyHandle, sizeof(PROCESS_MITIGATION_STRICT_HANDLE_CHECK_POLICY));

		//ProcessSystemCallDisablePolicy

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
		PROCESS_MITIGATION_FONT_DISABLE_POLICY policyFonts = { 0 };
		policyFonts.DisableNonSystemFonts = FALSE;
		policyFonts.AuditNonSystemFontLoading = audit;
		pSetProcessMitigationPolicy(ProcessFontDisablePolicy, &policyFonts, sizeof(PROCESS_MITIGATION_FONT_DISABLE_POLICY));

		// Image Load.
		PROCESS_MITIGATION_IMAGE_LOAD_POLICY policyImageLoad = { 0 };
		policyImageLoad.NoRemoteImages = TRUE;
		policyImageLoad.NoLowMandatoryLabelImages = TRUE;
		policyImageLoad.PreferSystem32Images = FALSE;//XXX: TRUE??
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
		PROCESS_MITIGATION_CHILD_PROCESS_POLICY policyChildProcess = { 0 };
		policyChildProcess.NoChildProcessCreation = TRUE;
		policyChildProcess.AuditNoChildProcessCreation = audit;
		policyChildProcess.AllowSecureProcessCreation = TRUE;
		pSetProcessMitigationPolicy(ProcessChildProcessPolicy, &policyChildProcess, sizeof(PROCESS_MITIGATION_CHILD_PROCESS_POLICY));

		// Side Channel Isolation.
#if !defined(__BORLANDC__)
		PROCESS_MITIGATION_SIDE_CHANNEL_ISOLATION_POLICY policySideChannelIsolation = { 0 };
		policySideChannelIsolation.SmtBranchTargetIsolation = TRUE;
		policySideChannelIsolation.IsolateSecurityDomain = TRUE;
		policySideChannelIsolation.DisablePageCombine = TRUE;
		policySideChannelIsolation.SpeculativeStoreBypassDisable = TRUE;
		pSetProcessMitigationPolicy(ProcessSideChannelIsolationPolicy, &policySideChannelIsolation, sizeof(PROCESS_MITIGATION_SIDE_CHANNEL_ISOLATION_POLICY));
#endif

		// User Shadow Stack (CET).
#if !defined(__BORLANDC__)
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
#endif
	}

	// Minimum OS: Windows Vista with SP1, Windows XP with SP3 and Server 2008
	SetProcessDEPPolicy(PROCESS_DEP_ENABLE | PROCESS_DEP_DISABLE_ATL_THUNK_EMULATION);

	// Minimum OS: Windows 7 and Server 2008 R2
	SetSearchPathMode(BASE_SEARCH_PATH_ENABLE_SAFE_SEARCHMODE | BASE_SEARCH_PATH_PERMANENT);

	// Minimum OS: Windows XP and Server 2003
	HeapSetInformation(NULL, HeapEnableTerminationOnCorruption, NULL, 0);

	SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
}

static bool parsePositiveInt(const char* _text, int& _value)
{
	if (_text == nullptr || *_text < '0' || *_text > '9') {
		return false;
	}

	char* end = nullptr;
	errno = 0;
	long value = strtol(_text, &end, 10);
	if (errno == ERANGE || *end != '\0' || value <= 0) {
		return false;
	}

	_value = static_cast<int>(value);
	return true;
}

int main(int argc, char* argv[])
{
	WonderLeakAPI_SetThreadNameA("TestcaseMainThread");

	bool mitigations = false;

	for (decltype(argc) i = 1; i < argc; i++)
	{
		if (strcmp(argv[i], "/mitigations") == 0)
		{
			mitigations = true;
			break;
		}
	}

	if (mitigations) {
		enable_mitigations();
	}

	test_exe_path = argv[0];

	int testcase_index = -1;
	int testcase_count = 0;
	int testcase_repeat = 1;
	bool testcase_chaos = false;
	bool block_exit = false;
	bool gui_wait = false;
	bool snapshot = false;

	for (size_t i = 0; testcases[i].testcase != nullptr; i++) {
		testcase_count++;
	}

	if (testcase_count <= 0)
	{
		log(stderr, "Error: testcase_count (%" PRIi32 ") <= 0 (%s:%" PRIu32 ")\n", testcase_count, __FILE__, __LINE__);
		return EXITCODE_FAILURE;
	}

	for (int i = 1; i < argc; i++)
	{
		if (strcmp(argv[i], "/verbose") == 0)
		{
			verbose = true;
		}
		else if (strcmp(argv[i], "/snapshot") == 0)
		{
			snapshot = true;
		}
		else if (strcmp(argv[i], "/chaos") == 0)
		{
			testcase_chaos = true;
			testcase_repeat = 250000;
		}
		else if (strcmp(argv[i], "/gui_wait") == 0)
		{
			gui_wait = true;
		}
		else if (strcmp(argv[i], "/block_exit") == 0)
		{
			block_exit = true;
		}
		else if (strcmp(argv[i], "/block") == 0)
		{
#ifdef _WIN64
			MessageBoxW(NULL, L"Blocking, click to continue...", L"Test (64 bit)", MB_OK);
#else
			MessageBoxW(NULL, L"Blocking, click to continue...", L"Test (32 bit)", MB_OK);
#endif
		}
		else if (strcmp(argv[i], "/noassert") == 0)
		{
			noassert = true;
		}
		else if (strcmp(argv[i], "/createchild") == 0)
		{
			STARTUPINFOA si = { 0 };

			PROCESS_INFORMATION pi = { 0 };
			std::string child_command =
				"\"" + std::string(argv[0]) + "\" /child";

			si.cb = sizeof(si);

			if (CreateProcessA(
				argv[0],
				&child_command[0],
				nullptr,
				nullptr,
				FALSE,
				0,
				nullptr,
				nullptr,
				&si,
				&pi
			))
			{
				log(stdout, "Hello from parent pid=%" PRIu32 ", created child pid=%" PRIu32 "\n", GetCurrentProcessId(), pi.dwProcessId);

				WaitForSingleObject(pi.hProcess, INFINITE);

				CloseHandle(pi.hThread);

				CloseHandle(pi.hProcess);
			}
			else
			{
				log(stderr, "Error: CreateProcessA('%s') failed, GetLastError=0x%08X (%s:%" PRIu32 ")\n", argv[0], GetLastError(), __FILE__, __LINE__);

				return EXITCODE_FAILURE;
			}
		}
		else if (strcmp(argv[i], "/child") == 0)
		{
			log(stdout, "Hello from child pid=%" PRIu32 "\n", GetCurrentProcessId());
		}
		else if (strcmp(argv[i], "/count") == 0)
		{
			return testcase_count;
		}
		else if (strcmp(argv[i], "/check_cli") == 0)
		{
			// Passed through WonderLeakCLI's "--" separator by Test-Cli.ps1.
			if (argc - i <= 5) {
				return EXITCODE_FAILURE;
			}
			RELEASE_ASSERT(strcmp(argv[i + 1], "directory with spaces\\") == 0);
			RELEASE_ASSERT(strcmp(argv[i + 2], "quoted \\\"text\"") == 0);
			RELEASE_ASSERT(strcmp(argv[i + 3], "") == 0);
			RELEASE_ASSERT(strcmp(argv[i + 4], "--help") == 0);
			RELEASE_ASSERT(strcmp(argv[i + 5], "--query") == 0);
			char value[32] = { 0 };
			RELEASE_ASSERT(GetEnvironmentVariableA("WONDERLEAK_TEST_FIRST", value, sizeof(value)) == 3);
			RELEASE_ASSERT(strcmp(value, "one") == 0);
			RELEASE_ASSERT(GetEnvironmentVariableA("WONDERLEAK_TEST_SECOND", value, sizeof(value)) == 3);
			RELEASE_ASSERT(strcmp(value, "two") == 0);
			// A suffix of WONDERLEAK_TEST_SECOND isn't an override of TEST_SECOND.
			RELEASE_ASSERT(GetEnvironmentVariableA("TEST_SECOND", value, sizeof(value)) == 9);
			RELEASE_ASSERT(strcmp(value, "preserved") == 0);
			i += 5;
		}
		else if (strcmp(argv[i], "/testcase") == 0)
		{
			if (!parsePositiveInt(argv[++i], testcase_index) || testcase_index > testcase_count)
			{
				log(stderr, "Error: /testcase requires an index from 1 to %d.\n", testcase_count);
				return EXITCODE_FAILURE;
			}

			--testcase_index;
		}
		else if (strcmp(argv[i], "/name") == 0)
		{
			if (++i == argc) {
				return EXITCODE_FAILURE;
			}
			for (testcase_index = 0; testcase_index < testcase_count; ++testcase_index)
			{
				if (strcmp(argv[i], testcases[testcase_index].name) == 0) {
					break;
				}
			}
			if (testcase_index == testcase_count)
			{
				log(stderr, "Error: unknown testcase '%s'.\n", argv[i]);
				return EXITCODE_FAILURE;
			}
		}
		else if (strcmp(argv[i], "/export") == 0)
		{
			if (++i == argc) {
				return EXITCODE_FAILURE;
			}
			TESTCASE p = (TESTCASE)GetProcAddress(GetModuleHandle(NULL), argv[i]);
			if (p == nullptr) {
				log(stderr, "Error: unknown export '%s'.\n", argv[i]);
				return EXITCODE_FAILURE;
			}

			p();

			return EXITCODE_SUCCESS;
		}
		else if (strcmp(argv[i], "/repeat") == 0)
		{
			if (!parsePositiveInt(argv[++i], testcase_repeat))
			{
				log(stderr, "Error: /repeat requires a positive integer.\n");
				return EXITCODE_FAILURE;
			}
		}
	}

	for (int n = 0; n < testcase_repeat; n++)
	{
		if (testcase_chaos)
		{
			int i = rand64() % testcase_count;

			testcases[i].testcase();
		}
		else if (testcase_index == -1)
		{
			for (size_t i = 0; testcases[i].testcase != nullptr; i++) {
				testcases[i].testcase();
			}
		}
		else {
			testcases[testcase_index].testcase();
		}
	}

	if (snapshot) {
		WonderLeakAPI_Snapshot();
	}
	
	// Leave a bounded window for live GUI snapshots without a blocking dialog.
	if (gui_wait) {
		Sleep(15000);
	}

	if(block_exit)
	{
#ifdef _WIN64
		MessageBoxW(NULL, L"Blocking on exit, click to continue...", L"Test (64 bit)", MB_OK);
#else
		MessageBoxW(NULL, L"Blocking on exit, click to continue...", L"Test (32 bit)", MB_OK);
#endif
	}

	return EXITCODE_SUCCESS;
}
