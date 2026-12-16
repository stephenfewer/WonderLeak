#include "../Common/pch.h"
#include "hook.h"
#include "trace.h"
#include "trace_helpers.h"

BasicHandleTrace<false, DWORD> fls_handles;

#define FLS_ALLOCATION_SZ		sizeof(void*)

// We dont want the optimizer to omit frame pointers in functions that will be present in our call stack traces.
BEGIN_NO_FPO

//
// kernel32!FlsAlloc
//

DF_DETOUR(DWORD, WINAPI, FlsAlloc, (PFLS_CALLBACK_FUNCTION lpCallback))
{
	auto fls_index = Thunk_FlsAlloc(lpCallback);

	if (fls_index != FLS_OUT_OF_INDEXES) {
		fls_handles.allocate(fls_index, FLS_ALLOCATION_SZ, 0, Orig_FlsAlloc);
	}
	else {
		// XXX: issue alert, out of indexes.
	}

	return fls_index;
}

//
// kernel32!FlsFree
//

DF_DETOUR(BOOL, WINAPI, FlsFree, (_In_ DWORD dwFlsIndex))
{
	fls_handles.free(dwFlsIndex, FLS_ALLOCATION_SZ);

	return Thunk_FlsFree(dwFlsIndex);
}

END_NO_FPO

//
//
//

bool winfls_leaks_ipc_write(IPCClient* _ipc, uint32_t _tid)
{
	return fls_handles.ipcWrite(
		_ipc, _tid,
		[](DWORD _key, const TRACE_METADATA& _meta, WonderLeakMemoryLeak& _leak)->bool
		{
			_leak.type = WonderLeakLeakType::lpWindowsFLS;
			_leak.flags = _meta.flags;
			_leak.heap = INVALID_HEAP_PTR;
			_leak.value = (decltype(WonderLeakMemoryLeak::value))_key;
			_leak.sz = FLS_ALLOCATION_SZ;
			_leak.tid = _meta.tid;
			_leak.aid = _meta.aid;
			_leak.hash = _meta.hash;

			auto value = FlsGetValue(_key);

			static_assert(sizeof(value) == FLS_ALLOCATION_SZ, "we expect the value size to be FLS_ALLOCATION_SZ");

			trace_capture_data(_leak, &value, FLS_ALLOCATION_SZ);

			return true;
		}
	);
}

//
// The TLS functions are from Windows Vista/2003+ so we dont mark them as optional
// as we support Vista/2008+
//

static DetourFunctions winfls_detour_functions[] = {
	DF_DLLEXPORT(L"kernel32.dll", FlsAlloc, DF_FLAGS_NONE),
	DF_DLLEXPORT(L"kernel32.dll", FlsFree, DF_FLAGS_NONE),
	DF_END
};

DetourGroup winfls_detour_group = {
	WonderLeakLeakType::lpWindowsFLS,
	nullptr,
	nullptr,
	winfls_leaks_ipc_write,
	winfls_detour_functions,
	DetourGroupStatus::gsInactive
};
