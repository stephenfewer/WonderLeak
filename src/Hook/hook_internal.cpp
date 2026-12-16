#include "../Common/pch.h"
// application
#include "hook.h"
#include "trace.h"
#include "ranges.h"
#include "clr.h"
#include "api.h"
#include "snapshot.h"

// We dont want the optimizer to omit frame pointers in functions that will be present in our call stack traces.
BEGIN_NO_FPO

/*
// Note: the prototype depends on the EXE/DLL being console/windows/dll and native or managed.
// https://docs.microsoft.com/en-us/cpp/build/reference/entry-entry-point-symbol?view=msvc-160

//
// The native EXE module's entrypoint for this process.
//

DF_DETOUR(int, WINAPI, NativeExeEntrypoint, (VOID* p1))
{
	auto result = Thunk_NativeExeEntrypoint(p1);

	return result;
}

//
// The managed EXE module's entrypoint for this process.
//

DF_DETOUR(int, WINAPI, ManagedExeEntrypoint, (VOID* p1, DWORD p2, LPVOID p3))
{
	auto result = Thunk_ManagedExeEntrypoint(p1, p2, p3);

	return result;
}
*/

// A process will always terminate itself via ntdll!NtTerminateProcess, but the process can terminate  
// itself gracefully via a call to kernel32!ExitProcess (ntdll!RtlExitUserProcess) whereby dlls will be
// unloaded, or terminate forcefully via kernel32!TerminateProcess (ntdll!NtTerminateProcess) where the
// process will be destroyed quickly and no dll unload will be performed.
// In both cases all currently running threads that are not the main thread will be terminated as they 
// are, so if a thread holds a lock, the thread is terminated and can never unlock the lock.
//
// We cannot snapshot on termination during dll unload as 1. it may not be called if TerminateProcess is 
// used and 2. if we are terminating via ExitProcess, all threads will have been destroyed and we cannot
// gaurentee a lock we require will not have been held by a thread as it was terminated, leading to deadlock
// when we attempt to generate a snapshot.
//
// For example the trace.cpp backtrace_lock may be held by another thread, or a hook_winhandles.cpp winhandle_traces[]
// mutex may be held.
//
// To overcome the above issue, we hook RtlExitUserProcess and NtTerminateProcess and generate the snapshot on termination
// before we call into RtlExitUserProcess or NtTerminateProcess. which avoids the issue.

//
// ntdll!RtlExitUserProcess (Will call NtTerminateProcess but will be holding the loader lock which effects our ability to sync 
// with other threads during RAIISuspendThreads in snapshot.cpp, it will also lock the default heap).
//

DF_DETOUR(void, NTAPI, RtlExitUserProcess, (UINT uExitCode))
{
	if (profiler_options.snapshot_on_termination)
	{
		profiler_options.snapshot_on_termination = false;

		snapshot_generate(nullptr, SNAPSHOT_TID_ANY);
	}

	Thunk_RtlExitUserProcess(uExitCode);
}

//
// ntdll!NtTerminateProcess (May be called directly or via something like RtlExitUserProcess or TerminateProcess).
//

DF_DETOUR(NTSTATUS, NTAPI, NtTerminateProcess, (HANDLE ProcessHandle, UINT uExitCode))
{
	if (ProcessHandle == GetCurrentProcess())
	{
		if (profiler_options.snapshot_on_termination)
		{
			profiler_options.snapshot_on_termination = false;

			snapshot_generate(nullptr, SNAPSHOT_TID_ANY);
		}
	}

	return Thunk_NtTerminateProcess(ProcessHandle, uExitCode);
}

//
// We intercept ntdll!LdrLoadDll to know if we need to init our CLR subsystem.
// 

DF_DETOUR(NTSTATUS, NTAPI, LdrLoadDll, (_In_ WCHAR* PathToFile, _In_ ULONG* Characteristics, _In_ UNICODE_STRING* ModuleFileName, _Out_ HANDLE* ModuleHandle))
{
	auto result = Thunk_LdrLoadDll(PathToFile, Characteristics, ModuleFileName, ModuleHandle);

	if (NT_SUCCESS(result) && ModuleFileName != nullptr && ModuleFileName->Buffer != nullptr)
	{
		// The loader supplies a counted string which may have no terminator.
		const auto length = ModuleFileName->Length / sizeof(wchar_t);
		auto name = ModuleFileName->Buffer;
		auto first = length;
		while (first != 0 && name[first - 1] != L'\\' && name[first - 1] != L'/') {
			first--;
		}

		const auto count = static_cast<int>(length - first);
		if ((count == 7 && CompareStringOrdinal(name + first, count, L"clr.dll", 7, TRUE) == CSTR_EQUAL) ||
			(count == 11 && CompareStringOrdinal(name + first, count, L"coreclr.dll", 11, TRUE) == CSTR_EQUAL)) {
			clr_init();
		}
	}

	return result;
}

//
// ntdll!NtAllocateVirtualMemory
// 

DF_DETOUR(NTSTATUS, NTAPI, NtAllocateVirtualMemory, (_In_ HANDLE ProcessHandle, _Inout_ PVOID* BaseAddress, _In_ ULONG_PTR ZeroBits, _Inout_ PSIZE_T RegionSize, _In_ ULONG AllocationType, _In_ ULONG Protect))
{
	NTSTATUS result = Thunk_NtAllocateVirtualMemory(ProcessHandle, BaseAddress, ZeroBits, RegionSize, AllocationType, Protect);

	do
	{
		if (!NT_SUCCESS(result)) {
			break;
		}

		if ((Protect & (PAGE_EXECUTE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY)) == 0) {
			break;
		}

		if (ProcessHandle != GetCurrentProcess())
		{
			if (GetProcessId(ProcessHandle) != GetCurrentProcessId()) {
				break;
			}
		}

		if ((BaseAddress == nullptr) || (RegionSize == nullptr)) {
			break;
		}

		auto va = *BaseAddress;
		if (va == nullptr) {
			break;
		}

		auto sz = *RegionSize;
		if (sz == 0) {
			break;
		}

		// Note: As our ranges have a granularity of 1MB and NtProtectVirtualMemory operates at a PAGE_SIZE granularity, 
		// we cannot clear bits as we risk a false negative for unmodified pages in the same 1mb range of a modified page.

		ranges_set_xmemory((uintptr_t)va, sz);

	} while (0);
	return result;
}

//
// ntdll!NtProtectVirtualMemory
// 

DF_DETOUR(NTSTATUS, NTAPI, NtProtectVirtualMemory, (_In_ HANDLE ProcessHandle, _Inout_ PVOID* BaseAddress, _Inout_ PSIZE_T NumberOfBytesToProtect, _In_ ULONG NewAccessProtection, _Out_ PULONG OldAccessProtection))
{
	NTSTATUS result = Thunk_NtProtectVirtualMemory(ProcessHandle, BaseAddress, NumberOfBytesToProtect, NewAccessProtection, OldAccessProtection);

	do
	{
		if (!NT_SUCCESS(result)) {
			break;
		}

		if ((NewAccessProtection & (PAGE_EXECUTE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY)) == 0) {
			break;
		}

		if (ProcessHandle != GetCurrentProcess())
		{
			if (GetProcessId(ProcessHandle) != GetCurrentProcessId()) {
				break;
			}
		}

		if ((BaseAddress == nullptr) || (NumberOfBytesToProtect == nullptr)) {
			break;
		}

		auto va = *BaseAddress;
		if (va == nullptr) {
			break;
		}

		auto sz = *NumberOfBytesToProtect;
		if (sz == 0) {
			break;
		}

		// Note: As our ranges have a granularity of 1MB and NtProtectVirtualMemory operates at a PAGE_SIZE granularity, 
		// we cannot clear bits as we risk a false negative for unmodified pages in the same 1mb range of a modified page.

		ranges_set_xmemory((uintptr_t)va, sz);

	} while (0);

	return result;
}
//
// We intercept kernelbase!SetThreadDescription and forward the thread name to our API.
//

DF_DETOUR(HRESULT, WINAPI, SetThreadDescription, (_In_ HANDLE _thread, _In_ PCWSTR _description))
{
	auto result = Thunk_SetThreadDescription(_thread, _description);
	auto last_error = GetLastError();

	do
	{
		if (FAILED(result) || _thread == NULL || _description == nullptr) {
			break;
		}

		auto tid = GetThreadId(_thread);
		if (tid == 0) {
			break;
		}

		WonderLeakAPI_SetThreadNameW(_description, tid);

	} while (0);

	SetLastError(last_error);
	return result;
}

//
//
//

uintptr_t Hook_LdrLoadDll_return = 0;

NTSTATUS NTAPI ReturnAddress_LdrLoadDll(_In_ WCHAR* PathToFile, _In_ ULONG* Characteristics, _In_ UNICODE_STRING* ModuleFileName, _Out_ HANDLE* ModuleHandle)
{
	Hook_LdrLoadDll_return = (uintptr_t)_ReturnAddress();

	return STATUS_DLL_NOT_FOUND;
};

END_NO_FPO

uint32_t internal_flag(uintptr_t _va)
{
	if (_va == Hook_LdrLoadDll_return && profiler_options.ignore_dllload_allocations) {
		return LEAK_FLAGS_IGNORE_VIA_API;
	}

	return LEAK_FLAGS_NONE;
}

bool internal_init(void)
{
	// init is called after resolving but before the hooks are installed, so
	// it is safe to swap a thunk location here.
	auto Thunk_LdrLoadDll_orig = Thunk_LdrLoadDll;

	Thunk_LdrLoadDll = ReturnAddress_LdrLoadDll;

	WCHAR dummy_path = L'\0';
	ULONG dummy_characteristics = 0;
	UNICODE_STRING dummy_module = { 0 };
	HANDLE dummy_handle = nullptr;
	Hook_LdrLoadDll(
		&dummy_path,
		&dummy_characteristics,
		&dummy_module,
		&dummy_handle
	);

	Thunk_LdrLoadDll = Thunk_LdrLoadDll_orig;

	return true;
}

static DetourFunctions internal_detour_functions[] = {
	//DF_MODENTRYPOINT(NULL, NativeExeEntrypoint, DF_FLAGS_ONLY_NATIVE | DF_FLAGS_OPTIONAL | DF_FLAGS_PIN),
	//DF_MODENTRYPOINT(NULL, ManagedExeEntrypoint, DF_FLAGS_ONLY_MANAGED | DF_FLAGS_OPTIONAL | DF_FLAGS_PIN),
	DF_DLLEXPORT(L"ntdll.dll", RtlExitUserProcess, DF_FLAGS_OPTIONAL), // performs snapshot on termination.
	DF_DLLEXPORT(L"ntdll.dll", NtTerminateProcess, DF_FLAGS_OPTIONAL), // performs snapshot on termination.
	DF_DLLEXPORT(L"ntdll.dll", LdrLoadDll, DF_FLAGS_OPTIONAL), // Optional, helps us init the CLR subsystem.
	DF_DLLEXPORT(L"ntdll.dll", NtAllocateVirtualMemory, DF_FLAGS_OPTIONAL), // Optional, helps us maintain the ranges xmemory table.
	DF_DLLEXPORT(L"ntdll.dll", NtProtectVirtualMemory, DF_FLAGS_OPTIONAL), // Optional, helps us maintain the ranges xmemory table.
	DF_DLLEXPORT(L"kernelbase.dll", SetThreadDescription, DF_FLAGS_OPTIONAL), // Optional, as only available on Windows 10 version 1607+ or Windows Server 2016+
	DF_END
};


DetourGroup internal_detour_group = {
	WonderLeakLeakType::ltInternalHooks,
	internal_init,
	nullptr,
	nullptr,
	internal_detour_functions,
	DetourGroupStatus::gsInactive
};
