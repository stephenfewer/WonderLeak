#include "../../src/Common/pch.h"

#include "../test_main.h"

#include <Wincrypt.h>
#include <winternl.h>

#pragma comment( lib, "Crypt32.lib" )

#ifdef _WIN64
#define PTR_TEST_VALUE		((void*)0x4142434445464748)
#else
#define PTR_TEST_VALUE		((void*)0x41424344)
#endif

//
// Crypt32!Crypt*
//

// XXX: we dont add tests for this as there is too many heap/handle allocations remaining to differentiate a leak.
void TESTCASE_API WinMisc_Crypt(void)
{
	static const char* pubkey = "-----BEGIN PUBLIC KEY-----MIIBIjANBgkqhkiG9w0BAQEFAAOCAQ8AMIIBCgKCAQEArxifontRHsAhQ3LRdaN178ZBXf7CQG4Y9AnSgYPaHoNc/lutHW/ijzuwz6e7FqlV/3VHF62SHB44tzpt3KBEpajTzZAI6HcaiTn0dvLUiMDdgv7LrQpmuzUjlbBoxQY5Yr2LLl6Ueja4CyJFDTsIFZ/A/5MHqcDDFv7HiJQAuTajcEvUjLB8teOVW+ayKxV+Y4Tc+KSt4gXPHDtMC/vpupDUaFvmr+iQUa5G4Q0kQC/JGkuqz2lniwXk0mn45AWlMMzCSF1pg0Rh+7sMisM6MzBGZE1rSZiZM9c/1xsOzEMCd6cZ2Tw6N9q9wCw3RgCwQbkRoPe5DOf0TkFA0HvKhwIDAQAB-----END PUBLIC KEY-----";

	static const BYTE data[32] = { 0x41 };

	HCRYPTPROV context = NULL;

	HCRYPTPROV hash = NULL;

	HCRYPTKEY key = NULL;

	CERT_PUBLIC_KEY_INFO* key_info = nullptr;

	do
	{
		if (CryptAcquireContextW(&context, nullptr, nullptr, PROV_RSA_FULL, CRYPT_VERIFYCONTEXT) == FALSE) {
			break;
		}

		DWORD decoded_public_key_length = 0;

		if (CryptStringToBinaryA(pubkey, 0, CRYPT_STRING_BASE64HEADER, nullptr, &decoded_public_key_length, nullptr, nullptr) == FALSE) {
			break;
		}

		if (decoded_public_key_length == 0) {
			break;
		}

		auto decoded_public_key = std::make_unique<BYTE[]>(decoded_public_key_length);

		if (CryptStringToBinaryA(pubkey, 0, CRYPT_STRING_BASE64HEADER, decoded_public_key.get(), &decoded_public_key_length, nullptr, nullptr) == FALSE) {
			break;
		}

		DWORD key_info_length = 0;

		if (CryptDecodeObjectEx(X509_ASN_ENCODING, X509_PUBLIC_KEY_INFO, decoded_public_key.get(), decoded_public_key_length, CRYPT_ENCODE_ALLOC_FLAG, nullptr, &key_info, &key_info_length) == FALSE) {
			break;
		}

		if (CryptImportPublicKeyInfo(context, X509_ASN_ENCODING, key_info, &key) == FALSE) {
			break;
		}

		if (CryptCreateHash(context, CALG_SHA1, NULL, 0, &hash) == FALSE) {
			break;
		}

	} while (0);

	if (key_info != nullptr) {
		LocalFree(key_info);
	}

	if (key != NULL) {
		CryptDestroyKey(key);
	}

	if (hash != NULL) {
		CryptDestroyHash(hash);
	}

	if (context != NULL) {
		CryptReleaseContext(context, 0);
	}
}

void TESTCASE_API WinMisc_Crypt_NoFree(void)
{
	static const char* pubkey = "-----BEGIN PUBLIC KEY-----MIIBIjANBgkqhkiG9w0BAQEFAAOCAQ8AMIIBCgKCAQEArxifontRHsAhQ3LRdaN178ZBXf7CQG4Y9AnSgYPaHoNc/lutHW/ijzuwz6e7FqlV/3VHF62SHB44tzpt3KBEpajTzZAI6HcaiTn0dvLUiMDdgv7LrQpmuzUjlbBoxQY5Yr2LLl6Ueja4CyJFDTsIFZ/A/5MHqcDDFv7HiJQAuTajcEvUjLB8teOVW+ayKxV+Y4Tc+KSt4gXPHDtMC/vpupDUaFvmr+iQUa5G4Q0kQC/JGkuqz2lniwXk0mn45AWlMMzCSF1pg0Rh+7sMisM6MzBGZE1rSZiZM9c/1xsOzEMCd6cZ2Tw6N9q9wCw3RgCwQbkRoPe5DOf0TkFA0HvKhwIDAQAB-----END PUBLIC KEY-----";

	static const BYTE data[32] = { 0x41 };

	HCRYPTPROV context = NULL;

	HCRYPTPROV hash = NULL;

	HCRYPTKEY key = NULL;

	CERT_PUBLIC_KEY_INFO* key_info = nullptr;

	do
	{
		if (CryptAcquireContextW(&context, nullptr, nullptr, PROV_RSA_FULL, CRYPT_VERIFYCONTEXT) == FALSE) {
			break;
		}

		DWORD decoded_public_key_length = 0;

		if (CryptStringToBinaryA(pubkey, 0, CRYPT_STRING_BASE64HEADER, nullptr, &decoded_public_key_length, nullptr, nullptr) == FALSE) {
			break;
		}

		if (decoded_public_key_length == 0) {
			break;
		}

		auto decoded_public_key = std::make_unique<BYTE[]>(decoded_public_key_length);

		if (CryptStringToBinaryA(pubkey, 0, CRYPT_STRING_BASE64HEADER, decoded_public_key.get(), &decoded_public_key_length, nullptr, nullptr) == FALSE) {
			break;
		}

		DWORD key_info_length = 0;

		if (CryptDecodeObjectEx(X509_ASN_ENCODING, X509_PUBLIC_KEY_INFO, decoded_public_key.get(), decoded_public_key_length, CRYPT_ENCODE_ALLOC_FLAG, nullptr, &key_info, &key_info_length) == FALSE) {
			break;
		}

		if (CryptImportPublicKeyInfo(context, X509_ASN_ENCODING, key_info, &key) == FALSE) {
			break;
		}

		if (CryptCreateHash(context, CALG_SHA1, NULL, 0, &hash) == FALSE) {
			break;
		}

	} while (0);
}

//
// Fibers (Heap)
//

void TESTCASE_API WinMisc_CreateFiber(void)
{
	// [TEST-BEGIN] @name="WinMisc_CreateFiber" @type="Windows Heap" @line=~3 @falsepositive [TEST-END]
	auto fiber = CreateFiber(0, [](void*) {}, nullptr);

	RELEASE_ASSERT(fiber != nullptr);
	
	DeleteFiber(fiber);
}

void TESTCASE_API WinMisc_CreateFiber_NoFree(void)
{
	// [TEST-BEGIN] @name="WinMisc_CreateFiber_NoFree" @type="Windows Heap" @line=~3 [TEST-END]
	auto fiber = CreateFiber(0, [](void*) {}, nullptr);

	RELEASE_ASSERT(fiber != nullptr);
}

void TESTCASE_API WinMisc_CreateFiberEx(void)
{
	// [TEST-BEGIN] @name="WinMisc_CreateFiberEx" @type="Windows Heap" @line=~3 @falsepositive [TEST-END]
	auto fiber = CreateFiberEx(0, 0, 0, [](void*) {}, nullptr);

	RELEASE_ASSERT(fiber != nullptr);

	DeleteFiber(fiber);
}

void TESTCASE_API WinMisc_CreateFiberEx_NoFree(void)
{
	// [TEST-BEGIN] @name="WinMisc_CreateFiberEx_NoFree" @type="Windows Heap" @line=~3 [TEST-END]
	auto fiber = CreateFiberEx(0, 0, 0, [](void*) {}, nullptr);

	RELEASE_ASSERT(fiber != nullptr);
}


// 
// Atoms (Heap)
// 

void TESTCASE_API WinMisc_AddAtomA(void)
{
	// The first call to AddAtomA will initialize an internal atom table,
	// we automatically flag these allocations as ignore.
	
	// [TEST-BEGIN] @name="WinMisc_AddAtomA" @type="Windows Heap" @line=~3 @sz64=40 @sz32=36 @falsepositive [TEST-END]
	auto atom1 = AddAtomA("TestAtomA1"); 

	// [TEST-BEGIN] @name="WinMisc_AddAtomA" @type="Windows Heap" @line=~3 @sz64=40 @sz32=36 @falsepositive [TEST-END]
	auto atom2 = AddAtomA("TestAtomA2"); 

	RELEASE_ASSERT(atom1 != 0);

	RELEASE_ASSERT(atom2 != 0);

	RELEASE_ASSERT(DeleteAtom(atom1) == 0);

	RELEASE_ASSERT(DeleteAtom(atom2) == 0);
}

void TESTCASE_API WinMisc_AddAtomA_NoFree1(void)
{
	// [TEST-BEGIN] @name="WinMisc_AddAtomA_NoFree1" @type="Windows Heap" @line=~3 @sz64=40 @sz32=36 [TEST-END]
	auto atom1 = AddAtomA("TestAtomA3");

	RELEASE_ASSERT(atom1 != 0);
}

void TESTCASE_API WinMisc_AddAtomA_NoFree2(void)
{
	// [TEST-BEGIN] @name="WinMisc_AddAtomA_NoFree2" @type="Windows Heap" @line=~3 @sz64=40 @sz32=36 [TEST-END]
	auto atom1 = AddAtomA("TestAtomA4");

	auto atom2 = AddAtomA("TestAtomA4");

	RELEASE_ASSERT(atom1 != 0);

	RELEASE_ASSERT(atom2 != 0);

	// we called AddAtomA twice but DeleteAtom only once, so the atoms ref count is still 1 and nore freed.
	RELEASE_ASSERT(DeleteAtom(atom1) == 0);
}

void TESTCASE_API WinMisc_AddAtomW(void)
{
	// [TEST-BEGIN] @name="WinMisc_AddAtomW" @type="Windows Heap" @line=~3 @sz64=40 @sz32=36 @falsepositive [TEST-END]
	auto atom1 = AddAtomW(L"TestAtomW1");

	// [TEST-BEGIN] @name="WinMisc_AddAtomW" @type="Windows Heap" @line=~3 @sz64=40 @sz32=36 @falsepositive [TEST-END]
	auto atom2 = AddAtomW(L"TestAtomW2");

	RELEASE_ASSERT(atom1 != 0);

	RELEASE_ASSERT(atom2 != 0);

	RELEASE_ASSERT(DeleteAtom(atom1) == 0);

	RELEASE_ASSERT(DeleteAtom(atom2) == 0);
}

void TESTCASE_API WinMisc_AddAtomW_NoFree1(void)
{
	// [TEST-BEGIN] @name="WinMisc_AddAtomW_NoFree1" @type="Windows Heap" @sz64=40 @sz32=36 @line=~3 [TEST-END]
	auto atom1 = AddAtomW(L"TestAtomW3");

	RELEASE_ASSERT(atom1 != 0);
}

void TESTCASE_API WinMisc_AddAtomW_NoFree2(void)
{
	// [TEST-BEGIN] @name="WinMisc_AddAtomW_NoFree2" @type="Windows Heap" @sz64=40 @sz32=36 @line=~3 [TEST-END]
	auto atom1 = AddAtomW(L"TestAtomW4");
	
	RELEASE_ASSERT(atom1 != 0);

	auto atom2 = AddAtomW(L"TestAtomW4");

	RELEASE_ASSERT(atom2 != 0);

	// we called AddAtomA twice but DeleteAtom only once, so the atoms ref count is still 1 and nore freed.
	RELEASE_ASSERT(DeleteAtom(atom1) == 0);
}

//
// FindFirstVolume (Windows Heap)
//

void TESTCASE_API WinMisc_FindFirstVolumeA(void)
{
	char buffer[MAX_PATH] = { 0 };

	// [TEST-BEGIN] @name="WinMisc_FindFirstVolumeA" @type="Windows Heap" @line=~3 @falsepositive [TEST-END]
	auto handle = FindFirstVolumeA(buffer, ARRAYSIZE(buffer));

	RELEASE_ASSERT(handle != INVALID_HANDLE_VALUE);

	RELEASE_ASSERT(FindVolumeClose(handle) != FALSE);
}

void TESTCASE_API WinMisc_FindFirstVolumeA_NoFree(void)
{
	char buffer[MAX_PATH] = { 0 };

	// [TEST-BEGIN] @name="WinMisc_FindFirstVolumeA_NoFree" @type="Windows Heap" @line=~3 [TEST-END]
	auto handle = FindFirstVolumeA(buffer, ARRAYSIZE(buffer));

	RELEASE_ASSERT(handle != INVALID_HANDLE_VALUE);
}

//
// FileMapping (Windows Handle Section)
// 

void TESTCASE_API WinMisc_CreateFileMappingW(void)
{
	// [TEST-BEGIN] @name="WinMisc_CreateFileMappingW" @type="Windows Handle Section" @line=~3 @falsepositive [TEST-END]
	auto smem_handle = CreateFileMappingW(INVALID_HANDLE_VALUE, NULL, PAGE_READWRITE, 0, PAGE_SIZE, L"WINMISC_SHARED_MEMORY");

	RELEASE_ASSERT(smem_handle != NULL);

	auto smem_ptr = MapViewOfFile(smem_handle, FILE_MAP_ALL_ACCESS, 0, 0, PAGE_SIZE);

	RELEASE_ASSERT(smem_ptr != nullptr);

	RELEASE_ASSERT(UnmapViewOfFile(smem_ptr) != FALSE); // XXX: calls ntdll!NtUnmapViewOfSectionEx, we dont have any visibility into section mappings.

	RELEASE_ASSERT(CloseHandle(smem_handle) != FALSE);
}

void TESTCASE_API WinMisc_CreateFileMappingW_NoFree(void)
{
	// [TEST-BEGIN] @name="WinMisc_CreateFileMappingW_NoFree" @type="Windows Handle Section" @line=~3 [TEST-END]
	auto smem_handle = CreateFileMappingW(INVALID_HANDLE_VALUE, NULL, PAGE_READWRITE, 0, PAGE_SIZE, L"WINMISC_SHARED_MEMORY");

	RELEASE_ASSERT(smem_handle != NULL);

	auto smem_ptr = MapViewOfFile(smem_handle, FILE_MAP_ALL_ACCESS, 0, 0, PAGE_SIZE);

	RELEASE_ASSERT(smem_ptr != nullptr);
}

//
// EnvironmentStrings
//

void TESTCASE_API WinMisc_GetEnvironmentStringsW(void)
{
	// [TEST-BEGIN] @name="WinMisc_GetEnvironmentStringsW" @type="Windows Heap" @line=~3 @falsepositive [TEST-END]
	auto strings = GetEnvironmentStringsW();

	RELEASE_ASSERT(strings != NULL);

	RELEASE_ASSERT(FreeEnvironmentStringsW(strings) != FALSE);
}

// On x86 we see kernel32!GetEnvironmentStringsW is using FPO so we can see the memory leak but cannot 
// get the expected stack trace, so we must skip this test case :/
void TESTCASE_API WinMisc_GetEnvironmentStringsW_NoFree(void)
{
	// [TEST-BEGIN] @name="WinMisc_GetEnvironmentStringsW_NoFree" @type="Windows Heap" @line=~3 @skip=x86 [TEST-END]
	auto strings = GetEnvironmentStringsW();

	RELEASE_ASSERT(strings != NULL);
}

//
//  UpdateResource
// 

void TESTCASE_API WinMisc_BeginUpdateResourceA(void)
{
	// [TEST-BEGIN] @name="WinMisc_BeginUpdateResourceA" @type="Windows Heap" @line=~3 @falsepositive [TEST-END]
	auto handle = BeginUpdateResourceA(test_exe_path, TRUE);

	RELEASE_ASSERT(handle != NULL);

	RELEASE_ASSERT(EndUpdateResourceA(handle, TRUE) != FALSE);
}

void TESTCASE_API WinMisc_BeginUpdateResourceA_NoFree(void)
{
	// [TEST-BEGIN] @name="WinMisc_BeginUpdateResourceA_NoFree" @type="Windows Heap" @line=~3 [TEST-END]
	auto handle = BeginUpdateResourceA(test_exe_path, TRUE);

	RELEASE_ASSERT(handle != NULL);
}

//
// TimerQueue (Heap)
// 

void TESTCASE_API WinMisc_CreateTimerQueue(void)
{
	// [TEST-BEGIN] @name="WinMisc_CreateTimerQueue" @type="Windows Heap" @line=~3 @falsepositive [TEST-END]
	auto handle = CreateTimerQueue();

	RELEASE_ASSERT(handle != NULL);

	RELEASE_ASSERT(DeleteTimerQueueEx(handle, INVALID_HANDLE_VALUE) != FALSE);
}

void TESTCASE_API WinMisc_CreateTimerQueue_NoFree(void)
{
	// [TEST-BEGIN] @name="WinMisc_CreateTimerQueue_NoFree" @type="Windows Heap" @line=~3 [TEST-END]
	auto handle = CreateTimerQueue();

	RELEASE_ASSERT(handle != NULL);
}

//
// BoundaryDescriptor
//

void TESTCASE_API WinMisc_CreateBoundaryDescriptorA(void)
{
	// [TEST-BEGIN] @name="WinMisc_CreateBoundaryDescriptorA" @type="Windows Heap" @line=~3 @falsepositive [TEST-END]
	auto handle = CreateBoundaryDescriptorA("foo", 0);

	RELEASE_ASSERT(handle != NULL);

	DeleteBoundaryDescriptor(handle);
}

void TESTCASE_API WinMisc_CreateBoundaryDescriptorA_NoFree(void)
{
	// [TEST-BEGIN] @name="WinMisc_CreateBoundaryDescriptorA_NoFree" @type="Windows Heap" @line=~3 [TEST-END]
	auto handle = CreateBoundaryDescriptorA("foo", 0);

	RELEASE_ASSERT(handle != NULL);
}

void TESTCASE_API WinMisc_CreateBoundaryDescriptorW(void)
{
	// [TEST-BEGIN] @name="WinMisc_CreateBoundaryDescriptorW" @type="Windows Heap" @line=~3 @falsepositive [TEST-END]
	auto handle = CreateBoundaryDescriptorW(L"foo", 0);

	RELEASE_ASSERT(handle != NULL);

	DeleteBoundaryDescriptor(handle);
}

void TESTCASE_API WinMisc_CreateBoundaryDescriptorW_NoFree(void)
{
	// [TEST-BEGIN] @name="WinMisc_CreateBoundaryDescriptorW_NoFree" @type="Windows Heap" @line=~3 [TEST-END]
	auto handle = CreateBoundaryDescriptorW(L"foo", 0);

	RELEASE_ASSERT(handle != NULL);
}

//
// Find
// 

void TESTCASE_API WinMisc_FindFirstFileA(void)
{
	WIN32_FIND_DATAA find_data = { 0 };

	// [TEST-BEGIN] @name="WinMisc_FindFirstFileA" @type="Windows Critical Section" @line=~5 @falsepositive [TEST-END]
	// [TEST-BEGIN] @name="WinMisc_FindFirstFileA" @type="Windows Handle File" @line=~4 @falsepositive [TEST-END]
	// [TEST-BEGIN] @name="WinMisc_FindFirstFileA" @type="Windows Heap" @line=~3 @falsepositive [TEST-END]
	auto find_handle = FindFirstFileA("*.*", &find_data);

	RELEASE_ASSERT(find_handle != INVALID_HANDLE_VALUE);

	RELEASE_ASSERT(FindClose(find_handle) != FALSE);
}

void TESTCASE_API WinMisc_FindFirstFileA_NoClose(void)
{
	WIN32_FIND_DATAA find_data = { 0 };

	// [TEST-BEGIN] @name="WinMisc_FindFirstFileA_NoClose" @type="Windows Critical Section" @line=~5 [TEST-END]
	// [TEST-BEGIN] @name="WinMisc_FindFirstFileA_NoClose" @type="Windows Handle File" @line=~4 [TEST-END]
	// [TEST-BEGIN] @name="WinMisc_FindFirstFileA_NoClose" @type="Windows Heap" @line=~3 [TEST-END]
	auto find_handle = FindFirstFileA("*.*", &find_data);

	RELEASE_ASSERT(find_handle != INVALID_HANDLE_VALUE);
}

void TESTCASE_API WinMisc_FindFirstFileW(void)
{
	WIN32_FIND_DATAW find_data = { 0 };

	// [TEST-BEGIN] @name="WinMisc_FindFirstFileW" @type="Windows Critical Section" @line=~5 @falsepositive [TEST-END]
	// [TEST-BEGIN] @name="WinMisc_FindFirstFileW" @type="Windows Handle File" @line=~4 @falsepositive [TEST-END]
	// [TEST-BEGIN] @name="WinMisc_FindFirstFileW" @type="Windows Heap" @line=~3 @falsepositive [TEST-END]
	auto find_handle = FindFirstFileW(L"*.*", &find_data);

	RELEASE_ASSERT(find_handle != INVALID_HANDLE_VALUE);

	RELEASE_ASSERT(FindClose(find_handle) != FALSE);
}

void TESTCASE_API WinMisc_FindFirstFileW_NoClose(void)
{
	WIN32_FIND_DATAW find_data = { 0 };

	// [TEST-BEGIN] @name="WinMisc_FindFirstFileW_NoClose" @type="Windows Critical Section" @line=~5 [TEST-END]
	// [TEST-BEGIN] @name="WinMisc_FindFirstFileW_NoClose" @type="Windows Handle File" @line=~4 [TEST-END]
	// [TEST-BEGIN] @name="WinMisc_FindFirstFileW_NoClose" @type="Windows Heap" @line=~3 [TEST-END]
	auto find_handle = FindFirstFileW(L"*.*", &find_data);

	RELEASE_ASSERT(find_handle != INVALID_HANDLE_VALUE);
}

//
// TLS
// 

void TESTCASE_API WinMisc_TLSAlloc_Free(void)
{
	// [TEST-BEGIN] @name="WinMisc_TLSAlloc_Free" @type="Windows Thread Local Storage" @line=~3 @sz=sizeof(void*) @falsepositive [TEST-END]
	auto ptr1 = TlsAlloc();

	RELEASE_ASSERT(ptr1 != TLS_OUT_OF_INDEXES);

	RELEASE_ASSERT(TlsSetValue(ptr1, PTR_TEST_VALUE) != FALSE);

	RELEASE_ASSERT(TlsGetValue(ptr1) == PTR_TEST_VALUE);

	RELEASE_ASSERT(TlsFree(ptr1) != FALSE);
}

void TESTCASE_API WinMisc_TLSAlloc_NoFree(void)
{
	// [TEST-BEGIN] @name="WinMisc_TLSAlloc_NoFree" @type="Windows Thread Local Storage" @line=~3 @sz=sizeof(void*) [TEST-END]
	auto ptr1 = TlsAlloc();

	RELEASE_ASSERT(ptr1 != TLS_OUT_OF_INDEXES);

	RELEASE_ASSERT(TlsSetValue(ptr1, PTR_TEST_VALUE) != FALSE);

	RELEASE_ASSERT(TlsGetValue(ptr1) == PTR_TEST_VALUE);
}

//
// FLS
// 

void TESTCASE_API WinMisc_FLSAlloc_Free(void)
{
	// [TEST-BEGIN] @name="WinMisc_FLSAlloc_Free" @type="Windows Fiber Local Storage" @line=~3 @sz=sizeof(void*) @falsepositive [TEST-END]
	auto ptr1 = FlsAlloc(NULL);

	RELEASE_ASSERT(ptr1 != FLS_OUT_OF_INDEXES);

	RELEASE_ASSERT(FlsSetValue(ptr1, PTR_TEST_VALUE) != FALSE);

	RELEASE_ASSERT(FlsGetValue(ptr1) == PTR_TEST_VALUE);

	RELEASE_ASSERT(FlsFree(ptr1) != FALSE);
}

void TESTCASE_API WinMisc_FLSAlloc_NoFree(void)
{
	// [TEST-BEGIN] @name="WinMisc_FLSAlloc_NoFree" @type="Windows Fiber Local Storage" @line=~3 @sz=sizeof(void*) [TEST-END]
	auto ptr1 = FlsAlloc(NULL);

	RELEASE_ASSERT(ptr1 != FLS_OUT_OF_INDEXES);

	RELEASE_ASSERT(FlsSetValue(ptr1, PTR_TEST_VALUE) != FALSE);

	RELEASE_ASSERT(FlsGetValue(ptr1) == PTR_TEST_VALUE);
}

//
// Sync - Critical Section
//

void TESTCASE_API WinMisc_CriticalSectionAlloc_Free(void)
{
	CRITICAL_SECTION cs = { 0 };

	// [TEST-BEGIN] @name="WinMisc_CriticalSectionAlloc_Free" @type="Windows Critical Section" @line64=+3 @line32=+1 @sz=sizeof(CRITICAL_SECTION) @falsepositive [TEST-END]
	InitializeCriticalSection(&cs);

	EnterCriticalSection(&cs);

	LeaveCriticalSection(&cs);

	DeleteCriticalSection(&cs);
}

void TESTCASE_API WinMisc_NativeCriticalSection(void)
{
	using CriticalSectionOperation = NTSTATUS(NTAPI*)(CRITICAL_SECTION*);
	auto ntdll = GetModuleHandleW(L"ntdll.dll");
	RELEASE_ASSERT(ntdll != nullptr);
	auto initialize = (CriticalSectionOperation)GetProcAddress(ntdll, "RtlInitializeCriticalSection");
	auto destroy = (CriticalSectionOperation)GetProcAddress(ntdll, "RtlDeleteCriticalSection");
	RELEASE_ASSERT(initialize != nullptr && destroy != nullptr);

	CRITICAL_SECTION cs = {};
	// [TEST-BEGIN] @name="WinMisc_NativeCriticalSection" @type="Windows Critical Section" @line=~3 @sz=sizeof(CRITICAL_SECTION) @falsepositive [TEST-END]
	RELEASE_ASSERT(initialize(&cs) == 0);
	RELEASE_ASSERT(destroy(&cs) == 0);
}

void TESTCASE_API WinMisc_CriticalSectionAlloc_NoFree(void)
{
	CRITICAL_SECTION cs = { 0 };

	// [TEST-BEGIN] @name="WinMisc_CriticalSectionAlloc_NoFree" @type="Windows Critical Section" @line=~3 @sz=sizeof(CRITICAL_SECTION) [TEST-END]
	InitializeCriticalSection(&cs);

	EnterCriticalSection(&cs);

	LeaveCriticalSection(&cs);
}
// 
// Registry (Note: we delay load advapi32.dll in this test to test the profiler hooking on demand).
//
// Note: Opening a predefined key will cause the Handle to be cached, unless the process has called
// RegDisablePredefinedCacheEx(). The Hook dll will call RegDisablePredefinedCacheEx to disable 
// caching so we dont see cached keys as leaks.
//

void TESTCASE_API WinMisc_RegOpenKeyA_Free(void)
{
	HKEY key = NULL;

	// [TEST-BEGIN] @name="WinMisc_RegOpenKeyA_Free" @type="Windows Handle Key" @line=+1 @falsepositive [TEST-END]
	RELEASE_ASSERT(RegOpenKeyA(HKEY_CURRENT_USER, "SOFTWARE", &key) == ERROR_SUCCESS);

	RELEASE_ASSERT(key != NULL);

	RELEASE_ASSERT(RegCloseKey(key) == ERROR_SUCCESS);
}

void TESTCASE_API WinMisc_RegOpenKeyA_NoFree(void)
{
	HKEY key = NULL;

	// [TEST-BEGIN] @name="WinMisc_RegOpenKeyA_NoFree" @type="Windows Handle Key" @line=+1 [TEST-END]
	RELEASE_ASSERT(RegOpenKeyA(HKEY_CURRENT_USER, "SOFTWARE", &key) == ERROR_SUCCESS);

	RELEASE_ASSERT(key != NULL);
}

void TESTCASE_API WinMisc_RegOpenKeyW_Free(void)
{
	HKEY key = NULL;

	// [TEST-BEGIN] @name="WinMisc_RegOpenKeyW_Free" @type="Windows Handle Key" @line=+1 @falsepositive [TEST-END]
	RELEASE_ASSERT(RegOpenKeyW(HKEY_CURRENT_USER, L"SOFTWARE", &key) == ERROR_SUCCESS);

	RELEASE_ASSERT(key != NULL);

	RELEASE_ASSERT(RegCloseKey(key) == ERROR_SUCCESS);
}

void TESTCASE_API WinMisc_RegOpenKeyW_NoFree(void)
{
	HKEY key = NULL;

	// [TEST-BEGIN] @name="WinMisc_RegOpenKeyW_NoFree" @type="Windows Handle Key" @line=+1 [TEST-END]
	RELEASE_ASSERT(RegOpenKeyW(HKEY_CURRENT_USER, L"SOFTWARE", &key) == ERROR_SUCCESS);

	RELEASE_ASSERT(key != NULL);
}

void TESTCASE_API WinMisc_RegOpenKeyExA_Free(void)
{
	HKEY key = NULL;

	// [TEST-BEGIN] @name="WinMisc_RegOpenKeyExA_Free" @type="Windows Handle Key" @line=+1 @falsepositive [TEST-END]
	RELEASE_ASSERT(RegOpenKeyExA(HKEY_CURRENT_USER, "SOFTWARE", 0, KEY_READ, &key) == ERROR_SUCCESS);

	RELEASE_ASSERT(key != NULL);

	RELEASE_ASSERT(RegCloseKey(key) == ERROR_SUCCESS);
}

void TESTCASE_API WinMisc_RegOpenKeyExA_NoFree(void)
{
	HKEY key = NULL;

	// [TEST-BEGIN] @name="WinMisc_RegOpenKeyExA_NoFree" @type="Windows Handle Key" @line=+1 [TEST-END]
	RELEASE_ASSERT(RegOpenKeyExA(HKEY_CURRENT_USER, "SOFTWARE", 0, KEY_READ, &key) == ERROR_SUCCESS);

	RELEASE_ASSERT(key != NULL);
}

void TESTCASE_API WinMisc_RegOpenKeyExW_Free(void)
{
	HKEY key = NULL;

	// [TEST-BEGIN] @name="WinMisc_RegOpenKeyExW_Free" @type="Windows Handle Key" @line=+1 @falsepositive [TEST-END]
	RELEASE_ASSERT(RegOpenKeyExW(HKEY_CURRENT_USER, L"SOFTWARE", 0, KEY_READ, &key) == ERROR_SUCCESS);

	RELEASE_ASSERT(key != NULL);

	RELEASE_ASSERT(RegCloseKey(key) == ERROR_SUCCESS);
}

void TESTCASE_API WinMisc_RegOpenKeyExW_NoFree(void)
{
	HKEY key = NULL;

	// [TEST-BEGIN] @name="WinMisc_RegOpenKeyExW_NoFree" @type="Windows Handle Key" @line=+1 [TEST-END]
	RELEASE_ASSERT(RegOpenKeyExW(HKEY_CURRENT_USER, L"SOFTWARE", 0, KEY_READ, &key) == ERROR_SUCCESS);

	RELEASE_ASSERT(key != NULL);
}

void TESTCASE_API WinMisc_RegOpenCurrentUser_Free(void)
{
	HKEY key = NULL;

	// [TEST-BEGIN] @name="WinMisc_RegOpenCurrentUser_Free" @type="Windows Handle Key" @line=+1 @falsepositive [TEST-END]
	RELEASE_ASSERT(RegOpenCurrentUser(KEY_READ, &key) == ERROR_SUCCESS);

	RELEASE_ASSERT(key != NULL);

	RELEASE_ASSERT(RegCloseKey(key) == ERROR_SUCCESS);
}

void TESTCASE_API WinMisc_RegOpenCurrentUser_NoFree(void)
{
	HKEY key = NULL;

	// [TEST-BEGIN] @name="WinMisc_RegOpenCurrentUser_NoFree" @type="Windows Handle Key" @line=+1 [TEST-END]
	RELEASE_ASSERT(RegOpenCurrentUser(KEY_READ, &key) == ERROR_SUCCESS);

	RELEASE_ASSERT(key != NULL);
}

void TESTCASE_API WinMisc_RegOpenUserClassesRoot_Free(void)
{
	HKEY key = NULL;
	HANDLE token = NULL;

	RELEASE_ASSERT(OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token) != FALSE);

	RELEASE_ASSERT(token != NULL);

	// [TEST-BEGIN] @name="WinMisc_RegOpenUserClassesRoot_Free" @type="Windows Handle Key" @line=+1 @falsepositive [TEST-END]
	RELEASE_ASSERT(RegOpenUserClassesRoot(token, 0, KEY_READ, &key) == ERROR_SUCCESS);

	RELEASE_ASSERT(key != NULL);

	RELEASE_ASSERT(RegCloseKey(key) == ERROR_SUCCESS);

	RELEASE_ASSERT(CloseHandle(token) != FALSE);
}

void TESTCASE_API WinMisc_RegOpenUserClassesRoot_NoFree(void)
{
	HKEY key = NULL;
	HANDLE token = NULL;

	RELEASE_ASSERT(OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token) != FALSE);

	RELEASE_ASSERT(token != NULL);

	// [TEST-BEGIN] @name="WinMisc_RegOpenUserClassesRoot_NoFree" @type="Windows Handle Key" @line=+1 [TEST-END]
	RELEASE_ASSERT(RegOpenUserClassesRoot(token, 0, KEY_READ, &key) == ERROR_SUCCESS);

	RELEASE_ASSERT(key != NULL);

	RELEASE_ASSERT(CloseHandle(token) != FALSE);
}

void TESTCASE_API WinMisc_RegConnectRegistryA_Free(void)
{
	HKEY key = NULL;

	// [TEST-BEGIN] @name="WinMisc_RegConnectRegistryA_Free" @type="Windows Handle Key" @line=+1 @falsepositive [TEST-END]
	RELEASE_ASSERT(RegConnectRegistryA(NULL, HKEY_LOCAL_MACHINE, &key) == ERROR_SUCCESS);

	RELEASE_ASSERT(key != NULL);

	RELEASE_ASSERT(RegCloseKey(key) == ERROR_SUCCESS);
}

void TESTCASE_API WinMisc_RegConnectRegistryA_NoFree(void)
{
	HKEY key = NULL;

	// [TEST-BEGIN] @name="WinMisc_RegConnectRegistryA_NoFree" @type="Windows Handle Key" @line=+1 [TEST-END]
	RELEASE_ASSERT(RegConnectRegistryA(NULL, HKEY_LOCAL_MACHINE, &key) == ERROR_SUCCESS);

	RELEASE_ASSERT(key != NULL);
}

void TESTCASE_API WinMisc_RegConnectRegistryW_Free(void)
{
	HKEY key = NULL;

	// [TEST-BEGIN] @name="WinMisc_RegConnectRegistryW_Free" @type="Windows Handle Key" @line=+1 @falsepositive [TEST-END]
	RELEASE_ASSERT(RegConnectRegistryW(NULL, HKEY_LOCAL_MACHINE, &key) == ERROR_SUCCESS);

	RELEASE_ASSERT(key != NULL);

	RELEASE_ASSERT(RegCloseKey(key) == ERROR_SUCCESS);
}

void TESTCASE_API WinMisc_RegConnectRegistryW_NoFree(void)
{
	HKEY key = NULL;

	// [TEST-BEGIN] @name="WinMisc_RegConnectRegistryW_NoFree" @type="Windows Handle Key" @line=+1 [TEST-END]
	RELEASE_ASSERT(RegConnectRegistryW(NULL, HKEY_LOCAL_MACHINE, &key) == ERROR_SUCCESS);

	RELEASE_ASSERT(key != NULL);
}

///
void TESTCASE_API WinMisc_RegConnectRegistryExA_Free(void)
{
	HKEY key = NULL;

	// [TEST-BEGIN] @name="WinMisc_RegConnectRegistryExA_Free" @type="Windows Handle Key" @line=+1 @falsepositive [TEST-END]
	RELEASE_ASSERT(RegConnectRegistryExA(NULL, HKEY_LOCAL_MACHINE, 0, &key) == ERROR_SUCCESS);

	RELEASE_ASSERT(key != NULL);

	RELEASE_ASSERT(RegCloseKey(key) == ERROR_SUCCESS);
}

void TESTCASE_API WinMisc_RegConnectRegistryExA_NoFree(void)
{
	HKEY key = NULL;

	// [TEST-BEGIN] @name="WinMisc_RegConnectRegistryExA_NoFree" @type="Windows Handle Key" @line=+1 [TEST-END]
	RELEASE_ASSERT(RegConnectRegistryExA(NULL, HKEY_LOCAL_MACHINE, 0, &key) == ERROR_SUCCESS);

	RELEASE_ASSERT(key != NULL);
}

void TESTCASE_API WinMisc_RegConnectRegistryExW_Free(void)
{
	HKEY key = NULL;

	// [TEST-BEGIN] @name="WinMisc_RegConnectRegistryExW_Free" @type="Windows Handle Key" @line=+1 @falsepositive [TEST-END]
	RELEASE_ASSERT(RegConnectRegistryExW(NULL, HKEY_LOCAL_MACHINE, 0, &key) == ERROR_SUCCESS);

	RELEASE_ASSERT(key != NULL);

	RELEASE_ASSERT(RegCloseKey(key) == ERROR_SUCCESS);
}

void TESTCASE_API WinMisc_RegConnectRegistryExW_NoFree(void)
{
	HKEY key = NULL;

	// [TEST-BEGIN] @name="WinMisc_RegConnectRegistryExW_NoFree" @type="Windows Handle Key" @line=+1 [TEST-END]
	RELEASE_ASSERT(RegConnectRegistryExW(NULL, HKEY_LOCAL_MACHINE, 0, &key) == ERROR_SUCCESS);

	RELEASE_ASSERT(key != NULL);
}

void TESTCASE_API WinMisc_RegLoadAppKeyA_Free(void)
{
	HKEY key = NULL;

	// [TEST-BEGIN] @name="WinMisc_RegLoadAppKeyA_Free" @type="Windows Handle Key" @line=+1 @falsepositive [TEST-END]
	RELEASE_ASSERT(RegLoadAppKeyA("test.hive", &key, KEY_READ, 0, 0) == ERROR_SUCCESS);

	RELEASE_ASSERT(key != NULL);

	RELEASE_ASSERT(RegCloseKey(key) == ERROR_SUCCESS);
}

void TESTCASE_API WinMisc_RegLoadAppKeyA_NoFree(void)
{
	HKEY key = NULL;

	// [TEST-BEGIN] @name="WinMisc_RegLoadAppKeyA_NoFree" @type="Windows Handle Key" @line=+1 [TEST-END]
	RELEASE_ASSERT(RegLoadAppKeyA("test.hive", &key, KEY_READ, 0, 0) == ERROR_SUCCESS);

	RELEASE_ASSERT(key != NULL);
}

void TESTCASE_API WinMisc_RegLoadAppKeyW_Free(void)
{
	HKEY key = NULL;

	// [TEST-BEGIN] @name="WinMisc_RegLoadAppKeyW_Free" @type="Windows Handle Key" @line=+1 @falsepositive [TEST-END]
	RELEASE_ASSERT(RegLoadAppKeyW(L"test.hive", &key, KEY_READ, 0, 0) == ERROR_SUCCESS);

	RELEASE_ASSERT(key != NULL);

	RELEASE_ASSERT(RegCloseKey(key) == ERROR_SUCCESS);
}

void TESTCASE_API WinMisc_RegLoadAppKeyW_NoFree(void)
{
	HKEY key = NULL;

	// [TEST-BEGIN] @name="WinMisc_RegLoadAppKeyW_NoFree" @type="Windows Handle Key" @line=~3 [TEST-END]
	RELEASE_ASSERT(RegLoadAppKeyW(L"test.hive", &key, KEY_READ, 0, 0) == ERROR_SUCCESS);

	RELEASE_ASSERT(key != NULL);
}

// 
//
//

const TESTCASE_ARRAY testcases[] = {
	// // Crypt32!Crypt*
	TC(WinMisc_Crypt),
	TC(WinMisc_Crypt_NoFree),
	// Fibers
	TC(WinMisc_CreateFiber),
	TC(WinMisc_CreateFiber_NoFree),
	TC(WinMisc_CreateFiberEx),
	TC(WinMisc_CreateFiberEx_NoFree),
	// Atoms
	TC(WinMisc_AddAtomA),
	TC(WinMisc_AddAtomA_NoFree1),
	TC(WinMisc_AddAtomA_NoFree2),
	TC(WinMisc_AddAtomW),
	TC(WinMisc_AddAtomW_NoFree1),
	TC(WinMisc_AddAtomW_NoFree2),
	// FindFirstVolumeA (Windows Heap)
	TC(WinMisc_FindFirstVolumeA),
	TC(WinMisc_FindFirstVolumeA_NoFree),
	// FileMapping (Windows Handle Section)
	TC(WinMisc_CreateFileMappingW),
	TC(WinMisc_CreateFileMappingW_NoFree),
	// EnvironmentStrings (Heap)
	TC(WinMisc_GetEnvironmentStringsW),
	TC(WinMisc_GetEnvironmentStringsW_NoFree),
	// UpdateResource (Heap)
	TC(WinMisc_BeginUpdateResourceA),
	TC(WinMisc_BeginUpdateResourceA_NoFree),
	// TimerQueue (Heap)
	TC(WinMisc_CreateTimerQueue),
	TC(WinMisc_CreateTimerQueue_NoFree),
	// BoundaryDescriptor (Heap)
	TC(WinMisc_CreateBoundaryDescriptorA),
	TC(WinMisc_CreateBoundaryDescriptorA_NoFree),
	TC(WinMisc_CreateBoundaryDescriptorW),
	TC(WinMisc_CreateBoundaryDescriptorW_NoFree),
	// Find (Heap + HANDLE)
	TC(WinMisc_FindFirstFileA),
	TC(WinMisc_FindFirstFileA_NoClose),
	TC(WinMisc_FindFirstFileW),
	TC(WinMisc_FindFirstFileW_NoClose),
	// TLS
	TC(WinMisc_TLSAlloc_Free),
	TC(WinMisc_TLSAlloc_NoFree),
	// FLS
	TC(WinMisc_FLSAlloc_Free),
	TC(WinMisc_FLSAlloc_NoFree),
	// Critical Section
	TC(WinMisc_CriticalSectionAlloc_Free),
	TC(WinMisc_NativeCriticalSection),
	TC(WinMisc_CriticalSectionAlloc_NoFree),
	// Registry (HANDLE)
	TC(WinMisc_RegOpenKeyA_Free),
	TC(WinMisc_RegOpenKeyA_NoFree),
	TC(WinMisc_RegOpenKeyW_Free),
	TC(WinMisc_RegOpenKeyW_NoFree),
	TC(WinMisc_RegOpenKeyExA_Free),
	TC(WinMisc_RegOpenKeyExA_NoFree),
	TC(WinMisc_RegOpenKeyExW_Free),
	TC(WinMisc_RegOpenKeyExW_NoFree),
	TC(WinMisc_RegOpenCurrentUser_Free),
	TC(WinMisc_RegOpenCurrentUser_NoFree),
	TC(WinMisc_RegOpenUserClassesRoot_Free),
	TC(WinMisc_RegOpenUserClassesRoot_NoFree),
	TC(WinMisc_RegConnectRegistryA_Free),
	TC(WinMisc_RegConnectRegistryA_NoFree),
	TC(WinMisc_RegConnectRegistryW_Free),
	TC(WinMisc_RegConnectRegistryW_NoFree),
	TC(WinMisc_RegConnectRegistryExA_Free),
	TC(WinMisc_RegConnectRegistryExA_NoFree),
	TC(WinMisc_RegConnectRegistryExW_Free),
	TC(WinMisc_RegConnectRegistryExW_NoFree),
	TC(WinMisc_RegLoadAppKeyA_Free),
	TC(WinMisc_RegLoadAppKeyA_NoFree),
	TC(WinMisc_RegLoadAppKeyW_Free),
	TC(WinMisc_RegLoadAppKeyW_NoFree),
	//RegOpenKeyTransactedA
	//RegOpenKeyTransactedW
	//RegCreateKeyA
	//RegCreateKeyW
	//RegCreateKeyExA
	//RegCreateKeyExW
	//RegCreateKeyTransactedA
	//RegCreateKeyTransactedW
	// End.
	TC_END
};
