// SPDX-License-Identifier: MIT
// See LICENSE.md in the WonderLeak source distribution.

#ifndef _WONDERLEAK_API
#define _WONDERLEAK_API

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <Windows.h>
#include <stdint.h>

#define WONDERLEAK_API_SUCCESS			 0
#define WONDERLEAK_API_FAILURE			-1

#define WONDERLEAK_TID_CURRENT			 0
#define WONDERLEAK_TID_ANY				-1

#ifdef _WIN64
#define WONDERLEAK_API_DLL				L"WonderLeakHook64.dll"
#else
#define WONDERLEAK_API_DLL				L"WonderLeakHook32.dll"
#endif

#ifdef _MSC_VER
#define WONDERLEAK_PRAGMA_PRE			__pragma(warning(suppress : 4505)) __declspec(noinline)
#define WONDERLEAK_BEGIN_NO_OPTIMIZE	__pragma(optimize("", off)) 
#define WONDERLEAK_END_NO_OPTIMIZE		__pragma(optimize("", on))
#endif

#if !defined(WONDERLEAK_PRAGMA_PRE)
#define WONDERLEAK_PRAGMA_PRE
#endif
#if !defined(WONDERLEAK_BEGIN_NO_OPTIMIZE)
#define WONDERLEAK_BEGIN_NO_OPTIMIZE
#endif
#if !defined(WONDERLEAK_END_NO_OPTIMIZE)
#define WONDERLEAK_END_NO_OPTIMIZE
#endif

typedef void* userheap_id;

typedef size_t userhandles_id;

typedef int(__stdcall* WONDERLEAKAPI_SNAPSHOTW)(const wchar_t* name, DWORD tid);

typedef int(__stdcall* WONDERLEAKAPI_SNAPSHOTA)(const char* name, DWORD tid);

typedef int(__stdcall* WONDERLEAKAPI_SETTHREADNAMEW)(const wchar_t* name, DWORD tid);

typedef int(__stdcall* WONDERLEAKAPI_SETTHREADNAMEA)(const char* name, DWORD tid);

typedef int(__stdcall* WONDERLEAKAPI_REGISTERHEAPMEMORYLEAK)(void* ptr);

typedef userheap_id(__stdcall* WONDERLEAKAPI_USERHEAPCREATEW)(const wchar_t* name);

typedef userheap_id(__stdcall* WONDERLEAKAPI_USERHEAPCREATEA)(const char* name);

typedef void* (__stdcall* WONDERLEAKAPI_USERHEAPALLOCATE)(userheap_id id, size_t sz);

typedef void* (__stdcall* WONDERLEAKAPI_USERHEAPREALLOCATE)(userheap_id id, void* ptr, size_t sz);

typedef void(__stdcall* WONDERLEAKAPI_USERHEAPFREE)(userheap_id id, void* ptr);

typedef size_t(__stdcall* WONDERLEAKAPI_USERHEAPSIZE)(userheap_id id, void* ptr);

typedef userhandles_id(__stdcall* WONDERLEAKAPI_USERHANDLESCREATEW)(const wchar_t* name);

typedef userhandles_id(__stdcall* WONDERLEAKAPI_USERHANDLESCREATEA)(const char* _name);

typedef void(__stdcall* WONDERLEAKAPI_USERHANDLESALLOCATE)(userhandles_id id, void* handle);

typedef void(__stdcall* WONDERLEAKAPI_USERHANDLESFREE)(userhandles_id id, void* handle);

// The hook DLL is pinned. Concurrent first calls can resolve the same export
// independently, but must publish and read the cached address atomically.
#define WONDERLEAKAPI_RESOLVE(TYPE, FUNC, NAME, RETURN) \
	static PVOID volatile cached_address = NULL; \
	TYPE FUNC = (TYPE)InterlockedCompareExchangePointer(&cached_address, NULL, NULL); \
	if (FUNC == NULL) \
	{ \
		HMODULE mod = GetModuleHandleW(WONDERLEAK_API_DLL); \
		if (mod == NULL) { \
			RETURN \
		} \
		FUNC = (TYPE)GetProcAddress(mod, NAME); \
		if (FUNC == NULL) { \
			RETURN \
		} \
		InterlockedExchangePointer(&cached_address, (PVOID)FUNC); \
	}

// If optimizations  like frame pointer omission or tail call optimization are performed we 
// will not be able to generate expected call stack traces. To avoid this happening we 
// explicitly disable all optimizations for the API thunks.
WONDERLEAK_BEGIN_NO_OPTIMIZE

#ifdef __cplusplus
extern "C" {
#endif

	WONDERLEAK_PRAGMA_PRE static int WonderLeakAPI_SnapshotW(
#ifdef __cplusplus
		const wchar_t* name = NULL,
		DWORD tid = WONDERLEAK_TID_ANY
#else
		const wchar_t* name,
		DWORD tid
#endif
	)
	{
		WONDERLEAKAPI_RESOLVE(WONDERLEAKAPI_SNAPSHOTW, func, "WonderLeakAPI_SnapshotW", { return WONDERLEAK_API_FAILURE; });

		return func(name, tid);
	}

	WONDERLEAK_PRAGMA_PRE static int WonderLeakAPI_SnapshotA(
#ifdef __cplusplus
		const char* name = NULL,
		DWORD tid = WONDERLEAK_TID_ANY
#else
		const char* name,
		DWORD tid
#endif
	)
	{
		WONDERLEAKAPI_RESOLVE(WONDERLEAKAPI_SNAPSHOTA, func, "WonderLeakAPI_SnapshotA", { return WONDERLEAK_API_FAILURE; });

		return func(name, tid);
	}

#if defined(UNICODE) || defined(_UNICODE)
#define WonderLeakAPI_Snapshot  WonderLeakAPI_SnapshotW
#else
#define WonderLeakAPI_Snapshot  WonderLeakAPI_SnapshotA
#endif

	WONDERLEAK_PRAGMA_PRE static int WonderLeakAPI_SetThreadNameW(
		const wchar_t* name,
#ifdef __cplusplus
		DWORD tid = WONDERLEAK_TID_CURRENT
#else
		DWORD tid
#endif
	)
	{
		WONDERLEAKAPI_RESOLVE(WONDERLEAKAPI_SETTHREADNAMEW, func, "WonderLeakAPI_SetThreadNameW", { return WONDERLEAK_API_FAILURE; });

		return func(name, ((tid == WONDERLEAK_TID_CURRENT) ? GetCurrentThreadId() : tid));
	}

	WONDERLEAK_PRAGMA_PRE static int WonderLeakAPI_SetThreadNameA(
		const char* name,
#ifdef __cplusplus
		DWORD tid = WONDERLEAK_TID_CURRENT
#else
		DWORD tid
#endif
	)
	{
		WONDERLEAKAPI_RESOLVE(WONDERLEAKAPI_SETTHREADNAMEA, func, "WonderLeakAPI_SetThreadNameA", { return WONDERLEAK_API_FAILURE; });

		return func(name, ((tid == WONDERLEAK_TID_CURRENT) ? GetCurrentThreadId() : tid));
	}

#if defined(UNICODE) || defined(_UNICODE)
#define WonderLeakAPI_SetThreadName  WonderLeakAPI_SetThreadNameW
#else
#define WonderLeakAPI_SetThreadName  WonderLeakAPI_SetThreadNameA
#endif

	WONDERLEAK_PRAGMA_PRE static int WonderLeakAPI_IgnoreHeapAllocation(void* ptr)
	{
		WONDERLEAKAPI_RESOLVE(WONDERLEAKAPI_REGISTERHEAPMEMORYLEAK, func, "WonderLeakAPI_IgnoreHeapAllocation", { return WONDERLEAK_API_FAILURE; });

		return func(ptr);
	}

	WONDERLEAK_PRAGMA_PRE static userheap_id WonderLeakAPI_UserHeapCreateW(const wchar_t* name)
	{
		WONDERLEAKAPI_RESOLVE(WONDERLEAKAPI_USERHEAPCREATEW, func, "WonderLeakAPI_UserHeapCreateW", { return NULL; });

		return func(name);
	}

	WONDERLEAK_PRAGMA_PRE static userheap_id WonderLeakAPI_UserHeapCreateA(const char* name)
	{
		WONDERLEAKAPI_RESOLVE(WONDERLEAKAPI_USERHEAPCREATEA, func, "WonderLeakAPI_UserHeapCreateA", { return NULL; });

		return func(name);
	}

#if defined(UNICODE) || defined(_UNICODE)
#define WonderLeakAPI_UserHeapCreate  WonderLeakAPI_UserHeapCreateW
#else
#define WonderLeakAPI_UserHeapCreate  WonderLeakAPI_UserHeapCreateA
#endif

	WONDERLEAK_PRAGMA_PRE static void* WonderLeakAPI_UserHeapAllocate(userheap_id id, size_t sz)
	{
		WONDERLEAKAPI_RESOLVE(WONDERLEAKAPI_USERHEAPALLOCATE, func, "WonderLeakAPI_UserHeapAllocate", { return NULL; });

		return func(id, sz);
	}

	WONDERLEAK_PRAGMA_PRE static void* WonderLeakAPI_UserHeapReAllocate(userheap_id id, void* ptr, size_t sz)
	{
		WONDERLEAKAPI_RESOLVE(WONDERLEAKAPI_USERHEAPREALLOCATE, func, "WonderLeakAPI_UserHeapReAllocate", { return NULL; });

		return func(id, ptr, sz);
	}

	WONDERLEAK_PRAGMA_PRE static void WonderLeakAPI_UserHeapFree(userheap_id id, void* ptr)
	{
		WONDERLEAKAPI_RESOLVE(WONDERLEAKAPI_USERHEAPFREE, func, "WonderLeakAPI_UserHeapFree", { return; });

		func(id, ptr);
	}

	WONDERLEAK_PRAGMA_PRE static size_t WonderLeakAPI_UserHeapSize(userheap_id id, void* ptr)
	{
		WONDERLEAKAPI_RESOLVE(WONDERLEAKAPI_USERHEAPSIZE, func, "WonderLeakAPI_UserHeapSize", { return SIZE_MAX; });

		return func(id, ptr);
	}

	WONDERLEAK_PRAGMA_PRE static userhandles_id WonderLeakAPI_UserHandlesCreateW(const wchar_t* name)
	{
		WONDERLEAKAPI_RESOLVE(WONDERLEAKAPI_USERHANDLESCREATEW, func, "WonderLeakAPI_UserHandlesCreateW", { return SIZE_MAX; });

		return func(name);
	}

	WONDERLEAK_PRAGMA_PRE static userhandles_id WonderLeakAPI_UserHandlesCreateA(const char* name)
	{
		WONDERLEAKAPI_RESOLVE(WONDERLEAKAPI_USERHANDLESCREATEA, func, "WonderLeakAPI_UserHandlesCreateA", { return SIZE_MAX; });

		return func(name);
	}

#if defined(UNICODE) || defined(_UNICODE)
#define WonderLeakAPI_UserHandlesCreate  WonderLeakAPI_UserHandlesCreateW
#else
#define WonderLeakAPI_UserHandlesCreate  WonderLeakAPI_UserHandlesCreateA
#endif

	WONDERLEAK_PRAGMA_PRE static void WonderLeakAPI_UserHandlesAllocate(userhandles_id id, void* handle)
	{
		WONDERLEAKAPI_RESOLVE(WONDERLEAKAPI_USERHANDLESALLOCATE, func, "WonderLeakAPI_UserHandlesAllocate", { return; });

		func(id, handle);
	}

	WONDERLEAK_PRAGMA_PRE static void WonderLeakAPI_UserHandlesFree(userhandles_id id, void* handle)
	{
		WONDERLEAKAPI_RESOLVE(WONDERLEAKAPI_USERHANDLESFREE, func, "WonderLeakAPI_UserHandlesFree", { return; });

		func(id, handle);
	}

#ifdef __cplusplus
} // extern "C"
#endif

WONDERLEAK_END_NO_OPTIMIZE

#endif
