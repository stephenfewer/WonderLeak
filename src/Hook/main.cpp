#include "../Common/pch.h"
// libs
#include "detours.h"
// application
#include "hook.h"
#include "detour.h"
#include "snapshot.h"
#include "trace.h"
#include "ranges.h"
#include "clr.h"
#include "api.h"
#include "notification.h"

#include "../Common/IPCClient.h"

// Globals accessable from other units...

WonderLeakConfigOptions profiler_options = WonderLeakConfigOptions();

IPCClient* profiler_ipc = nullptr;

DetourGroup* profiler_detours[] = {
	// internal...
	&internal_detour_group,
	// heap...
	&winheap_detour_group,
	&borland_detour_group,
	// handles...
	&winhandle_detour_group,
	// misc...
	&wintls_detour_group,
	&winfls_detour_group,
	&wincs_detour_group,
	// end.
	nullptr
};

volatile LONG profiler_user_leak_type = WonderLeakLeakType::ltUserTypes;

WonderLeakLeakType user_leak_type_create(IPCClient* _ipc, const wchar_t* _nameW, size_t _name_sz)
{
	if (_ipc == nullptr || _nameW == nullptr || _name_sz == 0) {
		return WonderLeakLeakType::ltNone;
	}

	WonderLeakOpcodeData opdata(WonderLeakOpcode::opUserLeakTypeCreate);

	if (_name_sz >= ARRAYSIZE(opdata.data.userleaktype_create.nameW)) {
		_name_sz = ARRAYSIZE(opdata.data.userleaktype_create.nameW) - 1;
	}

	memcpy(&opdata.data.userleaktype_create.nameW, _nameW, _name_sz * sizeof(wchar_t));

	opdata.data.userleaktype_create.nameW[_name_sz] = 0;

	opdata.data.userleaktype_create.leak_type = (WonderLeakLeakType)(InterlockedIncrement(&profiler_user_leak_type) - 1);

	if (!_ipc->wait_write(&opdata, sizeof(opdata))) {
		return WonderLeakLeakType::ltNone;
	}

	return opdata.data.userleaktype_create.leak_type;
}

void stats_allocation_allocate(unsigned __int64 _bytes)
{
	if (profiler_ipc == nullptr) {
		return;
	}

	auto header = ((WonderLeakSharedMemory*)profiler_ipc->smem());
	if (header == nullptr) {
		return;
	}

	if (_bytes != 0)
	{
		InterlockedAdd64(&header->stats.memory_allocation_current.sz, _bytes);

		InterlockedAdd64(&header->stats.memory_allocation_total.sz, _bytes);
	}

	InterlockedIncrement64(&header->stats.memory_allocation_current.count);

	InterlockedIncrement64(&header->stats.memory_allocation_total.count);
}

void stats_allocation_free(unsigned __int64 _bytes)
{
	if (profiler_ipc == nullptr) {
		return;
	}

	auto header = ((WonderLeakSharedMemory*)profiler_ipc->smem());
	if (header == nullptr) {
		return;
	}

	if (_bytes != 0) {
		InterlockedAdd64(&header->stats.memory_allocation_current.sz, -(__int64)_bytes);
	}

	InterlockedDecrement64(&header->stats.memory_allocation_current.count);
}

//typedef BOOL CALLBACK* WONDERLEAKSYMBOLNAMERESOLVERW(void* _va, const wchar_t** _name, size_t* _name_sz);
//extern "C" int __declspec(dllexport) WINAPI WonderLeakAPI_AddSymbolNameResolverW(WONDERLEAKSYMBOLNAMERESOLVERW _resolver);
//extern "C" int __declspec(dllexport) WINAPI WonderLeakAPI_RemoveSymbolNameResolverW(WONDERLEAKSYMBOLNAMERESOLVERW _resolver);
// for every VA we want to resolve later (backtrace VA, clr,...) isue the callback to give usercode change to provide a symbol.
// if the do provide a symbol, send it back to the server.

bool ipc_send_symbolname(void* _va, const wchar_t* _nameW, size_t _name_sz, uint64_t _addend)
{
	bool success = false;

	do
	{
		if (_nameW == nullptr ||
			_name_sz == 0 ||
			_name_sz > 32768 ||
			_name_sz > SIZE_MAX / sizeof(wchar_t) ||
			_va == 0 ||
			profiler_ipc == nullptr) {
			BREAK_ASSERT;
		}

		if (_nameW[0] == 0) {
			BREAK_ASSERT;
		}

		// Hold the IPCClient mutex so we serialize the upcoming series or writes from 
		// any other thread that may want to write to the ipc channel at this time.
		auto& mutex = profiler_ipc->get_mutex();

		std::lock_guard<std::recursive_mutex> guard(mutex);

		WonderLeakOpcodeData opdata(WonderLeakOpcode::opSymbolName);

		opdata.data.symbol_name.sz = _name_sz;
		opdata.data.symbol_name.va = (uint64_t)_va;
		opdata.data.symbol_name.addend = _addend;

		// copy or send the characters, *not* including the null terminator.

		if (_name_sz <= ARRAYSIZE(opdata.data.symbol_name.nameW)) {
			memcpy(&opdata.data.symbol_name.nameW, _nameW, _name_sz * sizeof(wchar_t));
		}

		if (!profiler_ipc->wait_write(&opdata, sizeof(opdata))) {
			break;
		}

		if (_name_sz > ARRAYSIZE(opdata.data.symbol_name.nameW))
		{
			if (!profiler_ipc->wait_write(
					(void*)_nameW,
					_name_sz * sizeof(wchar_t)
				)) {
				break;
			}
		}

		success = true;

	} while (0);

	return success;
}

void process_attach(void)
{
	do
	{
		if (profiler_heap == NULL)
		{
			DEBUGBREAK_PRINT("Error: HeapCreate");
			break;
		}
		
		// Disables handle caching for all predefined registry handles for the current process.
		// We need this to avoid seeing cached keys as leaks.
		auto kernel32 = GetModuleHandleW(L"kernel32.dll");
		if (kernel32 != NULL)
		{
			typedef LSTATUS(APIENTRY* REGDISABLEPREDEFINEDCACHEEX)(VOID);

			// Note: Windows Vista/2008+ (through advapi32.dll, but we import it from kernel32.dll as we cant load library during DLL_PROCESS_ATTACH).
			auto pRegDisablePredefinedCacheEx = (REGDISABLEPREDEFINEDCACHEEX)GetProcAddress(kernel32, "RegDisablePredefinedCacheEx");
			if (pRegDisablePredefinedCacheEx != nullptr) {
				pRegDisablePredefinedCacheEx();
			}
		}

		if (!snapshot_init())
		{
			DEBUGBREAK_PRINT("Error: DetourRestoreAfterWith");
			break;
		}

		HMODULE handle_self = NULL;
		// We pin our own WonderLeakHook dll to prevent something unexpectedly unloading us (unlikely).
		if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_PIN, _T(APPLICATION_COMPONENT_HOOK), &handle_self) == FALSE)
		{
			DEBUGBREAK_PRINT("Error: DetourRestoreAfterWith");
			break;
		}

		if (!DetourRestoreAfterWith())
		{
			DEBUGBREAK_PRINT("Error: DetourRestoreAfterWith");
			break;
		}

		debug_printf("[" APPLICATION_COMPONENT_HOOK "] profiler_heap=0x%p\n", profiler_heap);

		profiler_ipc = new (std::nothrow) IPCClient();
		if (profiler_ipc == nullptr)
		{
			DEBUGBREAK_PRINT("Error: new IPCClient");
			break;
		}

		if (!profiler_ipc->init(_T(WONDERLEAK_IPC_BASE_ENV), _T(WONDERLEAK_IPC_SIZE_ENV)))
		{
			DEBUGBREAK_PRINT("Error: IPCClient init");
			break;
		}

		auto header = ((WonderLeakSharedMemory*)profiler_ipc->smem());
		if (header == nullptr)
		{
			DEBUGBREAK_PRINT("Error: header_ptr == nullptr");
			break;
		}

		// we copy options so during detach, we can destroy shared memory but still have
		// a copy of the options to allow hooks left in place to operate correctly.
		profiler_options = header->config.options;

		debug_printf("[" APPLICATION_COMPONENT_HOOK "] target_shared_memory_ptr=0x%p\n", header);

		debug_wprintf(L"[" _T(APPLICATION_COMPONENT_HOOK) L"] psm->orig_current_dir=%s\n", header->config.orig_current_dirW);

		// Core will need to know this API so we can create snapshots via UI/Core if needed.
		header->config.callbacks.snapshot_generate_remote = (uint64_t)&snapshot_generate_remote;

		if (header->config.orig_current_dirW[0] != 0)
		{
			if (!SetCurrentDirectoryW(header->config.orig_current_dirW))
			{
				DEBUGBREAK_PRINT("Error: SetCurrentDirectoryW");
				break;
			}

			// clear the original current dir, if we later support debugging child processes, we dont 
			// want child injected WonderLeakHook dll to change child processes intended current working directory.
			SecureZeroMemory(&header->config.orig_current_dirW, sizeof(header->config.orig_current_dirW));
		}

		for (size_t i = 0; profiler_detours[i] != nullptr; i++)
		{
			// prevent disabling the internal hooks.
			if (profiler_detours[i]->type == WonderLeakLeakType::ltInternalHooks) {
				continue;
			}

			if (!profiler_options.enabled_leaks[profiler_detours[i]->type])
			{
				auto status = DetourGroupStatus::gsDisabled;

				// other groups may rely on the winheap WonderLeak_* functions, so we have to resolve
				// the group but we dont install the hooks.
				if (profiler_detours[i]->type == WonderLeakLeakType::ltWindowsHeap) {
					status = DetourGroupStatus::gsDisabledButResolve;
				}

				profiler_detours[i]->status = status;
			}
		}

		// configuration ready, bring up the subsystems...

		if (!notification_init())
		{
			DEBUGBREAK_PRINT("Error: notification_init");
			break;
		}

		if (!trace_init())
		{
			DEBUGBREAK_PRINT("Error: trace_init");
			break;
		}

		if (!ranges_init())
		{
			DEBUGBREAK_PRINT("Error: ranges_init");
			break;
		}

		if (!detour_init())
		{
			DEBUGBREAK_PRINT("Error: detour(true)");
			break;
		}

		// say hello to the WonderLeak Core...
		WonderLeakOpcodeData opdata(WonderLeakOpcode::opHello);

		if (!profiler_ipc->wait_write(&opdata, sizeof(opdata)))
		{
			DEBUGBREAK_PRINT("Error: wait_write");
			break;
		}

	} while (0);
}

void process_detach(void)
{
	// We snapshot on termination vis hook_internal.cpp, so we always expect this to be false here.
	DEBUGBREAK_ASSERT(profiler_options.snapshot_on_termination == false);

	if (!snapshot_cleanup()) {
		DEBUGBREAK_PRINT("Error: snapshot_cleanup");
	}

	if (!detour_cleanup()) {
		DEBUGBREAK_PRINT("Error: detour(false)");
	}

	if (!clr_cleanup()) {
		DEBUGBREAK_PRINT("Error: clr_cleanup");
	}

	if (!trace_cleanup()) {
		DEBUGBREAK_PRINT("Error: trace_cleanup");
	}

	if (!ranges_cleanup()) {
		DEBUGBREAK_PRINT("Error: trace_cleanup");
	}

	if (!notification_cleanup()) {
		DEBUGBREAK_PRINT("Error: notification_cleanup");
	}

	if (profiler_ipc != nullptr)
	{
		WonderLeakOpcodeData opdata(WonderLeakOpcode::opGoodBye);

		if (!profiler_ipc->wait_write(&opdata, sizeof(WonderLeakOpcodeData))) {
			DEBUGBREAK_PRINT("Error: wait_write");
		}

		delete profiler_ipc;

		profiler_ipc = nullptr;
	}

	// Note: We dont HeapDestroy profiler_heap as we created it early and the CRT
	// will want to use things allocated from it during CRT cleanup.
}

/*
// Note: If we want to run our code *before* the linked in CRT has initialized, we can do so here,
// however we will not have access to standard runtime (set/map/...)
typedef BOOL(WINAPI* RAWDLLMAIN)(HINSTANCE const instance, DWORD const reason, LPVOID const reserved);

static BOOL WINAPI WonderLeakRawDllMain(HINSTANCE const instance, DWORD const reason, LPVOID const reserved)
{
	if (DetourIsHelperProcess())
		return TRUE;

	if (reason == DLL_PROCESS_ATTACH) {
		process_attach();
	}

	return TRUE;
}

extern "C" RAWDLLMAIN _pRawDllMain = &WonderLeakRawDllMain;
*/

static bool is_helper = false;

BOOL WINAPI DllMain(HINSTANCE const instance, DWORD const reason, LPVOID const reserved)
{
	// We can only rely on DetourIsHelperProcess for DLL_PROCESS_ATTACH, as DetourFinishHelperProcess will 
	// clear s_pHelper and then call ExitProcess, which will end us back in DLL_PROCESS_DETACH, but DetourIsHelperProcess
	// will now return FALSE as s_pHelper == NULL.
	if ((DetourIsHelperProcess() != FALSE) || is_helper)
	{
		is_helper = true;

		return TRUE;
	}

	switch (reason)
	{
	case DLL_PROCESS_ATTACH:
		process_attach();
		break;
	case DLL_THREAD_ATTACH:
		break;
	case DLL_THREAD_DETACH:
		break;
	case DLL_PROCESS_DETACH:
		process_detach();
		break;
	}

	return TRUE;
}
