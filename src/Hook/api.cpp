#include "../Common/pch.h"
#include "api.h"
#include "trace.h"
#include "hook.h"
#include "snapshot.h"
#include "../Common/IPCClient.h"

int WINAPI WonderLeakAPI_SnapshotW(const wchar_t* _nameW, DWORD _tid)
{
	if (!snapshot_generate(_nameW, _tid)) {
		return EXITCODE_FAILURE;
	}

	return EXITCODE_SUCCESS;
}

int WINAPI WonderLeakAPI_SnapshotA(const char* _name, DWORD _tid)
{
	auto result = EXITCODE_FAILURE;

	do
	{
		if (_name == nullptr)
		{
			result = WonderLeakAPI_SnapshotW(nullptr, _tid);
			break;
		}

		auto sz = MultiByteToWideChar(CP_ACP, MB_ERR_INVALID_CHARS, _name, -1, nullptr, 0);
		if (sz == 0) {
			break;
		}

		auto bufW = std::make_unique<wchar_t[]>(sz);

		if (MultiByteToWideChar(CP_ACP, MB_ERR_INVALID_CHARS, _name, -1, bufW.get(), sz) == 0) {
			break;
		}

		result = WonderLeakAPI_SnapshotW(bufW.get(), _tid);

	} while (0);

	return result;
}

int WINAPI WonderLeakAPI_SetThreadNameW(const wchar_t* _nameW, DWORD _tid)
{
	auto result = EXITCODE_FAILURE;

	do
	{
		if (_nameW == nullptr || _tid == 0 || profiler_ipc == nullptr) {
			break;
		}

		if (_nameW[0] == 0) {
			break;
		}

		auto name_sz = wcslen(_nameW);
		if (name_sz == 0) {
			break;
		}

		WonderLeakOpcodeData opdata(WonderLeakOpcode::opThreadName);

		if (name_sz >= ARRAYSIZE(opdata.data.thread_name.nameW)) {
			name_sz = ARRAYSIZE(opdata.data.thread_name.nameW) - 1;
		}

		memcpy(&opdata.data.thread_name.nameW, _nameW, name_sz * sizeof(wchar_t));

		opdata.data.thread_name.nameW[name_sz] = 0;

		opdata.data.thread_name.tid = _tid;

		if (!profiler_ipc->wait_write(&opdata, sizeof(opdata)))
		{
			DEBUGBREAK_PRINT("Error: wait_write");
			break;
		}

		result = EXITCODE_SUCCESS;

	} while (0);

	return result;
}

int WINAPI WonderLeakAPI_SetThreadNameA(const char* _name, DWORD _tid)
{
	auto result = EXITCODE_FAILURE;

	do
	{
		if (_name == nullptr || _tid == 0) {
			break;
		}

		auto sz = MultiByteToWideChar(CP_ACP, MB_ERR_INVALID_CHARS, _name, -1, nullptr, 0);
		if (sz == 0) {
			break;
		}

		auto bufW = std::make_unique<wchar_t[]>(sz);

		if (MultiByteToWideChar(CP_ACP, MB_ERR_INVALID_CHARS, _name, -1, bufW.get(), sz) == 0) {
			break;
		}

		result = WonderLeakAPI_SetThreadNameW(bufW.get(), _tid);

	} while (0);

	return result;
}

int WINAPI WonderLeakAPI_IgnoreHeapAllocation(void* _ptr)
{
	auto result = EXITCODE_FAILURE;

	__try
	{
		do
		{
			if (_ptr == nullptr) {
				break;
			}

			auto p_meta = PTR2TRACE(_ptr);

			if (!IS_TRACE_BACKTRACE(p_meta))
			{
				DEBUGBREAK_ASSERT(!IS_TRACE_CORRUPTED(p_meta));
				break;
			}

			p_meta->flags |= LEAK_FLAGS_IGNORE_VIA_API;

			result = EXITCODE_SUCCESS;

		} while (0);
	}
	__except (EXCEPTION_EXECUTE_HANDLER)
	{
		result = EXITCODE_FAILURE;
	}

	return result;
}

std::mutex userheaps_mutex;

std::vector<std::pair<HANDLE, WonderLeakLeakType>> userheaps_heaps;

bool userheaps_is_handle(HANDLE _heap)
{
	if (_heap == nullptr) {
		return false;
	}

	std::lock_guard<std::mutex> guard(userheaps_mutex);

	for (auto& pair : userheaps_heaps)
	{
		if (pair.first == _heap) {
			return true;
		}
	}

	return false;
}

bool userheaps_leaks_ipc_write(IPCClient* _ipc, uint32_t _tid)
{
	bool success = false;

	do
	{
		if (_ipc == nullptr) {
			BREAK_ASSERT;
		}

		std::lock_guard<std::mutex> guard(userheaps_mutex);

		success = true;

		for (auto& pair : userheaps_heaps)
		{
			if (pair.first == nullptr) {
				continue;
			}

			if (!WonderLeak_HeapLeaksIPCWrite(_ipc, _tid, pair.first, pair.second))
			{
				success = false;
				break;
			}
		}

	} while (0);

	return success;
}

userheap_id WINAPI WonderLeakAPI_UserHeapCreateW(const wchar_t* _nameW)
{
	userheap_id result = nullptr;

	do
	{
		if (!profiler_options.enabled_leaks[WonderLeakLeakType::ltUserTypes]) {
			break;
		}

		if (_nameW == nullptr) {
			break;
		}

		if (_nameW[0] == 0) {
			break;
		}

		auto name_sz = wcslen(_nameW);
		if (name_sz == 0) {
			break;
		}

		auto leak_type = user_leak_type_create(profiler_ipc, _nameW, name_sz);
		if (leak_type == WonderLeakLeakType::ltNone) {
			break;
		}

		auto handle = HeapCreate(0, 0, 0);
		if (handle == NULL) {
			BREAK_ASSERT;
		}

		{
			std::lock_guard<std::mutex> guard(userheaps_mutex);

			userheaps_heaps.emplace_back(
				handle,
				leak_type
			);
		}

		result = handle;

	} while (0);

	return result;
}

userheap_id WINAPI WonderLeakAPI_UserHeapCreateA(const char* _name)
{
	userheap_id result = nullptr;

	do
	{
		if (_name == nullptr) {
			break;
		}

		auto sz = MultiByteToWideChar(CP_ACP, MB_ERR_INVALID_CHARS, _name, -1, nullptr, 0);
		if (sz == 0) {
			break;
		}

		auto bufW = std::make_unique<wchar_t[]>(sz);

		if (MultiByteToWideChar(CP_ACP, MB_ERR_INVALID_CHARS, _name, -1, bufW.get(), sz) == 0) {
			break;
		}

		result = WonderLeakAPI_UserHeapCreateW(bufW.get());

	} while (0);

	return result;
}

void* WINAPI WonderLeakAPI_UserHeapAllocate(userheap_id _id, size_t _sz)
{
	// Note: We skip 1 backtrace entries to skip the WonderLeakAPI.h thunk that called us. This lets the
	// 'User Symbol Hint' be the expected caller and the 'External Symbol Hint' is WonderLeakAPI_UserHandlesAllocate
	return WonderLeak_RtlAllocateHeap(_id, 0, _sz, 1, &WonderLeakAPI_UserHeapAllocate);
}

void* WINAPI WonderLeakAPI_UserHeapReAllocate(userheap_id _id, void* _ptr, size_t _sz)
{
	// Note: We skip 1 backtrace entries to skip the WonderLeakAPI.h thunk that called us. This lets the
	// 'User Symbol Hint' be the expected caller and the 'External Symbol Hint' is WonderLeakAPI_UserHandlesAllocate
	return WonderLeak_RtlReAllocateHeap(_id, 0, _ptr, _sz, 1, &WonderLeakAPI_UserHeapReAllocate);
}

void WINAPI WonderLeakAPI_UserHeapFree(userheap_id _id, void* _ptr)
{
	WonderLeak_RtlFreeHeap(_id, 0, _ptr);
}

size_t WINAPI WonderLeakAPI_UserHeapSize(userheap_id _id, void* _ptr)
{
	return WonderLeak_RtlSizeHeap(_id, 0, _ptr);
}

#include "trace_helpers.h"

std::mutex userhandles_mutex;

std::vector<std::pair<std::unique_ptr<BasicHandleTrace<false, void*>>, WonderLeakLeakType>> userhandles_handles;

bool userhandles_leaks_ipc_write(IPCClient* _ipc, uint32_t _tid)
{
	bool success = false;

	do
	{
		if (_ipc == nullptr) {
			BREAK_ASSERT;
		}

		std::lock_guard<std::mutex> guard(userhandles_mutex);

		success = true;

		for (auto& pair : userhandles_handles)
		{
			if (pair.first == nullptr) {
				continue;
			}

			if (!pair.first->ipcWrite(
				_ipc, _tid,
				[_type = pair.second](void* _key, const TRACE_METADATA& _meta, WonderLeakMemoryLeak& _leak)->bool
				{
					_leak.type = _type;
					_leak.flags = _meta.flags;
					_leak.heap = INVALID_HEAP_PTR;
					_leak.value = (decltype(WonderLeakMemoryLeak::value))_key;
					_leak.sz = 0;
					_leak.tid = _meta.tid;
					_leak.aid = _meta.aid;
					_leak.hash = _meta.hash;

					// we have no allocation trace data to record, so we set this to 0.
					_leak.data_sz = 0;

					return true;
				}
			) )
			{
				success = false;
				break;
			}
		}

	} while (0);

	return success;
}

userhandles_id WINAPI WonderLeakAPI_UserHandlesCreateW(const wchar_t* _nameW)
{
	userhandles_id result = SIZE_MAX;

	do
	{
		if (!profiler_options.enabled_leaks[WonderLeakLeakType::ltUserTypes]) {
			break;
		}

		if (_nameW == nullptr) {
			break;
		}

		if (_nameW[0] == 0) {
			break;
		}

		auto name_sz = wcslen(_nameW);
		if (name_sz == 0) {
			break;
		}

		auto leak_type = user_leak_type_create(profiler_ipc, _nameW, name_sz);
		if (leak_type == WonderLeakLeakType::ltNone) {
			break;
		}

		size_t id = 0;

		{
			std::lock_guard<std::mutex> guard(userhandles_mutex);
	
			userhandles_handles.emplace_back(
				std::make_unique<BasicHandleTrace<false, void*>>(),
				leak_type
			);

			id = userhandles_handles.size() - 1;
		}

		result = id;

	} while (0);

	return result;
}

userhandles_id WINAPI WonderLeakAPI_UserHandlesCreateA(const char* _name)
{
	userhandles_id result = SIZE_MAX;

	do
	{
		if (_name == nullptr) {
			break;
		}

		auto sz = MultiByteToWideChar(CP_ACP, MB_ERR_INVALID_CHARS, _name, -1, nullptr, 0);
		if (sz == 0) {
			break;
		}

		auto bufW = std::make_unique<wchar_t[]>(sz);

		if (MultiByteToWideChar(CP_ACP, MB_ERR_INVALID_CHARS, _name, -1, bufW.get(), sz) == 0) {
			break;
		}

		result = WonderLeakAPI_UserHandlesCreateW(bufW.get());

	} while (0);

	return result;
}

void WINAPI WonderLeakAPI_UserHandlesAllocate(userhandles_id _id, void* _handle)
{
	std::lock_guard<std::mutex> guard(userhandles_mutex);
	
	if (_id >= userhandles_handles.size()) {
		return;
	}

	// Note: We skip 3 backtrace entries to skip the WonderLeakAPI.h thunk that called us. This lets the
	// 'User Symbol Hint' be the expected caller and the 'External Symbol Hint' is WonderLeakAPI_UserHandlesAllocate
	userhandles_handles[_id].first->allocate(_handle, 0, 1, &WonderLeakAPI_UserHandlesAllocate);
}

void WINAPI WonderLeakAPI_UserHandlesFree(userhandles_id _id, void* _handle)
{
	std::lock_guard<std::mutex> guard(userhandles_mutex);

	if (_id >= userhandles_handles.size()) {
		return;
	}

	userhandles_handles[_id].first->free(_handle, 0);
}
