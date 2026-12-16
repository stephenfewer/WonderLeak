#pragma once

typedef void* userheap_id;

typedef size_t userhandles_id;

extern "C"
{
	// Note: Add new exports to the .DEF file.

	__declspec(dllexport) int WINAPI WonderLeakAPI_SnapshotW(const wchar_t* _nameW, DWORD _tid);

	__declspec(dllexport) int WINAPI WonderLeakAPI_SnapshotA(const char* _name, DWORD _tid);

	__declspec(dllexport) int WINAPI WonderLeakAPI_SetThreadNameW(const wchar_t* _nameW, DWORD _tid);

	__declspec(dllexport) int WINAPI WonderLeakAPI_SetThreadNameA(const char* _name, DWORD _tid);

	__declspec(dllexport) int WINAPI WonderLeakAPI_IgnoreHeapAllocation(void* _ptr);

	__declspec(dllexport) userheap_id WINAPI WonderLeakAPI_UserHeapCreateW(const wchar_t* _nameW);

	__declspec(dllexport) userheap_id WINAPI WonderLeakAPI_UserHeapCreateA(const char* _name);

	__declspec(dllexport) void* WINAPI WonderLeakAPI_UserHeapAllocate(userheap_id _id, size_t _sz);

	__declspec(dllexport) void* WINAPI WonderLeakAPI_UserHeapReAllocate(userheap_id _id, void* _ptr, size_t _sz);

	__declspec(dllexport) void WINAPI WonderLeakAPI_UserHeapFree(userheap_id _id, void* _ptr);

	__declspec(dllexport) size_t WINAPI WonderLeakAPI_UserHeapSize(userheap_id _id, void* _ptr);

	__declspec(dllexport) userhandles_id WINAPI WonderLeakAPI_UserHandlesCreateW(const wchar_t* _nameW);

	__declspec(dllexport) userhandles_id WINAPI WonderLeakAPI_UserHandlesCreateA(const char* _name);

	__declspec(dllexport) void WINAPI WonderLeakAPI_UserHandlesAllocate(userhandles_id _id, void* _handle);

	__declspec(dllexport) void WINAPI WonderLeakAPI_UserHandlesFree(userhandles_id _id, void* _handle);
}
