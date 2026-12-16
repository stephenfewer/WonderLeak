#pragma once

// common structures...

static constexpr uint32_t SNAPSHOT_TID_ANY = UINT32_MAX;
static constexpr uint32_t SNAPSHOT_TID_CURRENT = 0;

#define NOINLINE			__declspec(noinline)

// https://docs.microsoft.com/en-us/cpp/preprocessor/optimize?view=msvc-160
// For both x86 and x64 we just disable all optimizations, this lets us pass all tests.
#define BEGIN_NO_FPO		__pragma(optimize("", off)) 
#define END_NO_FPO			__pragma(optimize("", on))

enum class DetourFunctionResolverType : int { Unknown = 0, DllExport, ModuleEntrypoint };

#define DF_FLAGS_NONE					0
#define DF_FLAGS_IGNORE					(1 << 0) // ignore this resolver.
#define DF_FLAGS_OPTIONAL				(1 << 1) // if we fail to resolve this module, then the DF_FLAGS_IGNORE flag will be added as this resolver is optional.
#define DF_FLAGS_PIN					(1 << 2) // never remove the hook if it is pinned.
#define DF_FLAGS_ONLY_NATIVE			(1 << 3) // this resolver is only for native code, DF_FLAGS_IGNORE will be added if we are managed.
#define DF_FLAGS_ONLY_MANAGED			(1 << 4) // this resolver is only for managed code, DF_FLAGS_IGNORE will be added if we are native.
#define DF_FLAGS_FILTER_MODULE			(1 << 5) // the module name has filter characters, use the slower detours_findmodule() to locate it.
#define DF_FLAGS_FILTER_BELOW_WIN10		(1 << 6) // ignore this resolver on Windows 10 and above

typedef struct _DetourFunctionResolver
{
	DetourFunctionResolverType type =
		DetourFunctionResolverType::Unknown;

	uint32_t flags = DF_FLAGS_NONE;

	struct
	{
		const wchar_t* dll_name = nullptr;
		const char* export_name = nullptr;
		std::function<void* (void*)> callback = nullptr;
	} dllexport;

	struct
	{
		HMODULE handle = nullptr;
	} moduleentrypoint;

	_DetourFunctionResolver(void) = default;

	_DetourFunctionResolver(
		uint32_t _flags,
		const wchar_t* _dll_name,
		const char* _export_name,
		std::function<void* (void*)> _callback
	) : _DetourFunctionResolver()
	{
		this->type = DetourFunctionResolverType::DllExport;
		this->flags = _flags;

		this->dllexport.dll_name = _dll_name;
		this->dllexport.export_name = _export_name;
		this->dllexport.callback = _callback;

	}

	_DetourFunctionResolver(
		uint32_t _flags,
		HMODULE _handle
	) : _DetourFunctionResolver()
	{
		this->type = DetourFunctionResolverType::ModuleEntrypoint;
		this->flags = _flags;

		this->moduleentrypoint.handle = _handle;
	}

	_DetourFunctionResolver(const _DetourFunctionResolver& _other) = default; // default copy constructor.

	_DetourFunctionResolver& operator=(const _DetourFunctionResolver& _other) = default; // default copy operator.

	_DetourFunctionResolver(_DetourFunctionResolver&& _other) = default; // default move constructor

	_DetourFunctionResolver& operator=(_DetourFunctionResolver&& _other) = default; // default move operator

} DetourFunctionResolver;

#define DF_DLLEXPORT(MODULE, NAME, FLAGS)				{&(void*&)Thunk_## NAME, &(void*&)Orig_## NAME, Hook_## NAME, _DetourFunctionResolver((FLAGS), (MODULE), # NAME, nullptr)}

#define DF_DLLEXPORT2(MODULE, NAME1, NAME2, FLAGS)		{&(void*&)Thunk_## NAME2, &(void*&)Orig_## NAME2, Hook_## NAME2, _DetourFunctionResolver((FLAGS), (MODULE), NAME1, nullptr)}

#define DF_DLLEXPORT2_CALLBACK(MODULE, NAME1, NAME2, FLAGS, CALLBACK)		{&(void*&)Thunk_## NAME2, &(void*&)Orig_## NAME2, Hook_## NAME2, _DetourFunctionResolver((FLAGS), (MODULE), NAME1, CALLBACK)}

#define DF_MODENTRYPOINT(MODULE, NAME, FLAGS)			{&(void*&)Thunk_## NAME, &(void*&)Orig_## NAME, Hook_## NAME, _DetourFunctionResolver((FLAGS), (MODULE))}

#define DF_END											{nullptr, nullptr, nullptr, _DetourFunctionResolver()}

#define DF_DETOUR(RETURN_TYPE, CC, NAME, PARAMS) \
typedef RETURN_TYPE(CC* Ptr_##NAME)PARAMS; \
Ptr_##NAME Thunk_##NAME = nullptr; \
Ptr_##NAME Orig_##NAME = nullptr; \
RETURN_TYPE CC Hook_##NAME PARAMS

#define DF_DETOUR_UNTYPED(RETURN_TYPE, CC, NAME, PARAMS) \
void* Thunk_##NAME = nullptr; \
void* Orig_##NAME = nullptr; \
RETURN_TYPE CC Hook_##NAME PARAMS

#define DF_DETOUR_UNTYPED_NAKED(RETURN_TYPE, CC, NAME, PARAMS) \
void* Thunk_##NAME = nullptr; \
void* Orig_##NAME = nullptr; \
NAKED RETURN_TYPE CC Hook_##NAME PARAMS

#define DF_FILTER_DIGIT_CHAR	L'\1'
#define DF_FILTER_3DIGITS		L"\1\1\1"

typedef struct _DetourFunctions
{
	void** ppPointerThunk;
	void** ppPointerOrig;
	void* pDetour;
	DetourFunctionResolver resolver;
} DetourFunctions;

class IPCClient;

typedef bool (*DetourGroupInitFunc)(void);
typedef bool (*DetourGroupCleanupFunc)(void);
typedef bool (*DetourGroupLeaksFunc)(IPCClient* _ipc, uint32_t _tid);

enum class DetourGroupStatus : uint8_t {
	gsDisabled = 0,       // disabled by core, do not install hooks.
	gsDisabledButResolve, // disabled by core, do not install hooks, but do resolve the functions where possable.
	gsInactive,           // hooks have not been installed yet
	gsActive              // hooks have been installed.
};

typedef struct _DetourGroup
{
	WonderLeakLeakType type;
	DetourGroupInitFunc init;
	DetourGroupCleanupFunc cleanup;
	DetourGroupLeaksFunc leaks_ipc_write;
	DetourFunctions* function_group;
	DetourGroupStatus status;
} DetourGroup;

// functions from main.c

void stats_allocation_allocate(unsigned __int64 _bytes);

void stats_allocation_free(unsigned __int64 _bytes);

bool ipc_send_symbolname(void* _va, const wchar_t* _nameW, size_t _name_sz, uint64_t _addend);

WonderLeakLeakType user_leak_type_create(IPCClient* _ipc, const wchar_t* _nameW, size_t _name_sz);

// external things from main.c

extern "C" HANDLE profiler_heap;

extern "C" IPCClient * profiler_ipc;

extern "C" WonderLeakConfigOptions profiler_options;

extern "C" DetourGroup * profiler_detours[];

// function from hook_winheap.cpp

SIZE_T WINAPI WonderLeak_RtlSizeHeap(_In_ HANDLE heap, _In_ DWORD flags, _In_ const VOID* p);

BOOL WINAPI WonderLeak_RtlFreeHeap(_Inout_ HANDLE heap, _In_ DWORD flags, __drv_freesMem(Mem) _Frees_ptr_opt_ VOID* p);

VOID* WINAPI WonderLeak_RtlAllocateHeap(HANDLE heap, DWORD flags, SIZE_T sz, uint32_t _backtrace_skip, void* _backtrace_lastentry);

VOID* WINAPI WonderLeak_RtlReAllocateHeap(HANDLE heap, DWORD flags, _Frees_ptr_opt_ VOID* p, SIZE_T sz, uint32_t _backtrace_skip, void* _backtrace_lastentry);

bool WonderLeak_HeapLeaksIPCWrite(IPCClient* _ipc, uint32_t _tid, HANDLE _heap, WonderLeakLeakType _leak_type);

bool userheaps_is_handle(HANDLE _heap);

bool userheaps_leaks_ipc_write(IPCClient* _ipc, uint32_t _tid);

bool userhandles_leaks_ipc_write(IPCClient* _ipc, uint32_t _tid);

// function from hook_internal.cpp

uint32_t internal_flag(uintptr_t _va);

// external detour groups

extern "C" DetourGroup internal_detour_group;

extern "C" DetourGroup winheap_detour_group;

extern "C" DetourGroup borland_detour_group;

extern "C" DetourGroup winhandle_detour_group;

extern "C" DetourGroup wintls_detour_group;

extern "C" DetourGroup winfls_detour_group;

extern "C" DetourGroup wincs_detour_group;

extern "C" HANDLE borland_heap;
