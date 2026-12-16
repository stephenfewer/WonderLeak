#include "../Common/pch.h"
#include "hook.h"
#include "trace.h"
#include "trace_helpers.h"

BasicHandleTrace<false, DWORD> tls_handles;

#define TLS_ALLOCATION_SZ		sizeof(void*)

// We dont want the optimizer to omit frame pointers in functions that will be present in our call stack traces.
BEGIN_NO_FPO

//
// kernel32!TlsAlloc
//

DF_DETOUR(DWORD, WINAPI, TlsAlloc, (VOID))
{
	auto tls_index = Thunk_TlsAlloc();

	if (tls_index != TLS_OUT_OF_INDEXES) {
		tls_handles.allocate(tls_index, TLS_ALLOCATION_SZ, 0, Orig_TlsAlloc);
	}
	else {
		// XXX: issue alert, out of indexes.
	}

	return tls_index;
}

//
// kernel32!TlsFree
//

DF_DETOUR(BOOL, WINAPI, TlsFree, (_In_ DWORD dwTlsIndex))
{
	tls_handles.free(dwTlsIndex, TLS_ALLOCATION_SZ);

	return Thunk_TlsFree(dwTlsIndex);
}

END_NO_FPO

//
//
//

bool wintls_leaks_ipc_write(IPCClient* _ipc, uint32_t _tid)
{
	return tls_handles.ipcWrite(
		_ipc, _tid,
		[](DWORD _key, const TRACE_METADATA& _meta, WonderLeakMemoryLeak& _leak)->bool
		{
			_leak.type = WonderLeakLeakType::lpWindowsTLS;
			_leak.flags = _meta.flags;
			_leak.heap = INVALID_HEAP_PTR;
			_leak.value = (decltype(WonderLeakMemoryLeak::value))_key;
			_leak.sz = TLS_ALLOCATION_SZ;
			_leak.tid = _meta.tid;
			_leak.aid = _meta.aid;
			_leak.hash = _meta.hash;

			auto value = TlsGetValue(_key);

			static_assert(sizeof(value) == TLS_ALLOCATION_SZ, "we expect the value size to be TLS_ALLOCATION_SZ");

			trace_capture_data(_leak, &value, TLS_ALLOCATION_SZ);

			return true;
		}
	);
}

//
// The TLS functions are from Windows XP/2003+ so we dont mark them as optional
// as we support Vista/2008+
//

static DetourFunctions wintls_detour_functions[] = {
	DF_DLLEXPORT(L"kernel32.dll", TlsAlloc, DF_FLAGS_NONE),
	DF_DLLEXPORT(L"kernel32.dll", TlsFree, DF_FLAGS_NONE),
	DF_END
};

DetourGroup wintls_detour_group = {
	WonderLeakLeakType::lpWindowsTLS,
	nullptr,
	nullptr,
	wintls_leaks_ipc_write,
	wintls_detour_functions,
	DetourGroupStatus::gsInactive
};
