#include "../Common/pch.h"
#include "hook.h"
#include "trace.h"

#include "trace_helpers.h"

BasicHandleTrace<false, CRITICAL_SECTION*> cs_handles;

#define CS_ALLOCATION_SZ		sizeof(CRITICAL_SECTION)

// We dont want the optimizer to omit frame pointers in functions that will be present in our call stack traces.
BEGIN_NO_FPO

//
// ntdll!RtlInitializeCriticalSection
//

DF_DETOUR(NTSTATUS, NTAPI, RtlInitializeCriticalSection, (_Out_ CRITICAL_SECTION* lpCriticalSection))
{
	auto status = Thunk_RtlInitializeCriticalSection(lpCriticalSection);

	if (NT_SUCCESS(status)) {
		cs_handles.allocate(lpCriticalSection, CS_ALLOCATION_SZ, 0, Orig_RtlInitializeCriticalSection);
	}

	return status;
}

//
// ntdll!RtlDeleteCriticalSection
//

DF_DETOUR(NTSTATUS, NTAPI, RtlDeleteCriticalSection, (_Inout_ CRITICAL_SECTION* lpCriticalSection))
{
	auto status = Thunk_RtlDeleteCriticalSection(lpCriticalSection);

	if (NT_SUCCESS(status)) {
		cs_handles.free(lpCriticalSection, CS_ALLOCATION_SZ);
	}

	return status;
}

END_NO_FPO

//
//
//

bool wincs_leaks_ipc_write(IPCClient* _ipc, uint32_t _tid)
{
	return cs_handles.ipcWrite(
		_ipc, _tid,
		[](CRITICAL_SECTION* _key, const TRACE_METADATA& _meta, WonderLeakMemoryLeak& _leak)->bool
		{
			_leak.type = WonderLeakLeakType::lpWindowsCriticalSection;
			_leak.flags = _meta.flags;
			_leak.heap = INVALID_HEAP_PTR;
			_leak.value = (decltype(WonderLeakMemoryLeak::value))_key;
			_leak.sz = CS_ALLOCATION_SZ;
			_leak.tid = _meta.tid;
			_leak.aid = _meta.aid;
			_leak.hash = _meta.hash;

			trace_capture_data(_leak, _key, CS_ALLOCATION_SZ);

			return true;
		}
	);
}

//
// The CriticalSection functions are from Windows XP/2003+ so we dont mark them as optional
// as we support Vista/2008+
//

// kernel32.dll has forwarded exports to these in ntdll.dll
static DetourFunctions wincs_detour_functions[] = {
	DF_DLLEXPORT(L"ntdll.dll", RtlInitializeCriticalSection, DF_FLAGS_NONE),
	DF_DLLEXPORT(L"ntdll.dll", RtlDeleteCriticalSection, DF_FLAGS_NONE),
	DF_END
};

DetourGroup wincs_detour_group = {
	WonderLeakLeakType::lpWindowsCriticalSection,
	nullptr,
	nullptr,
	wincs_leaks_ipc_write,
	wincs_detour_functions,
	DetourGroupStatus::gsInactive
};
