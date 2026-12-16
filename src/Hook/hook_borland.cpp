#include "../Common/pch.h"
#include "hook.h"
#include "api.h"
#include "trace.h"

// borland calling convention, 
// x64: rcx, rdx, r8, r9, stack -> return rax (Same as MSVC)
// x86: eax, edx, ecx, stack -> return eax

#ifdef _WIN64
#define NAKED	
#define PROLOG_P32(P1)
#define PROLOG_P32P32(P1, P2)
#define EPILOG_R32(R)			return (R)
#define EPILOG_R8(R)			return (R)
#else
#define NAKED					__declspec(naked)

#define PROLOG_P32(P1) __asm { \
	__asm push ebp \
	__asm mov ebp, esp \
	__asm sub esp, __LOCAL_SIZE \
	/* save ECX, EDX */ \
	__asm push ecx \
	__asm push edx \
	/* move the first param of borland fastcall EAX into expected param1, probably ECX or a stack location*/ \
	__asm mov P1, eax \
}

#define PROLOG_P32P32(P1, P2) __asm { \
	__asm push ebp \
	__asm mov ebp, esp \
	__asm sub esp, __LOCAL_SIZE \
	/* save ECX, EDX */ \
	__asm push ecx \
	__asm push edx \
	/* push EAX, EDX (the first 2 params of borland __fastcall) */ \
	__asm push eax \
	__asm push edx \
	/* pop them into their expected location (P1 may be ecx so we can "mov P1, eax" because then "mov P2, ecx" will have the P1 value and not second borland parma) */ \
	__asm pop P2 \
	__asm pop P1 \
}

#define EPILOG_R32(R) __asm { \
	__asm mov eax, R \
	__asm pop edx \
	__asm pop ecx \
	__asm mov esp, ebp \
	__asm pop ebp \
	__asm ret \
}

#define EPILOG_R8(R) __asm { \
	__asm mov al, R \
	__asm pop edx \
	__asm pop ecx \
	__asm mov esp, ebp \
	__asm pop ebp \
	__asm ret \
}
#endif

HANDLE borland_heap = NULL;

bool borland_init(void)
{
	bool success = false;

	do
	{
		DEBUGBREAK_ASSERT(borland_heap == NULL);

		borland_heap = HeapCreate(0, 0, 0);
		if (borland_heap == NULL) {
			BREAK_ASSERT;
		}

		success = true;

	} while (0);

	return success;
}

bool borland_cleanup(void)
{
	bool success = false;

	do
	{
		if (borland_heap == NULL) {
			BREAK_ASSERT;
		}

		HeapDestroy(borland_heap);

		borland_heap = NULL;

		success = true;

	} while (0);

	return success;
}

// We dont want the optimizer to omit frame pointers in functions that will be present in our call stack traces.
BEGIN_NO_FPO

// Note: All the Thunk_* and Orig_* are void* as we never call into them so dont keep a function decl.

// Note: For x86 we have to deal with the borland __fastcall not matching microsoft __fastcall, we do this
// through a __declspec(naked) function and some fixup prologue/epilogue stubs, but only for function that
// take one or more params, no need for no param functions as return values are the same in both calling 
// conventions (EAX).

//
// borlndmm!GetAllocMemSize
//

DF_DETOUR_UNTYPED(int32_t, __fastcall, GetAllocMemSize,(void))
{
	return 0;
}

//
// borlndmm!GetAllocMemCount
//

DF_DETOUR_UNTYPED(int32_t, __fastcall, GetAllocMemCount, (void))
{
	return 0;
}

//
// borlndmm!DumpBlocks
//

// Note: borlndmm!DumpBlocks is just a 1 byte RET instruction so detours cannot hook it as 
// detours requires a target to be >= 5 bytes (x86) so it can write a JMP instruction.
// We we wil never be able to attach our hook in the default borlandmm.dll, but if a custom
// borlndmm is being used this may change, so we will atleast try to attach.

DF_DETOUR_UNTYPED(void, __fastcall, DumpBlocks, (void))
{
	return;
}

//
// borlndmm!ReallocMemory
//

DF_DETOUR_UNTYPED_NAKED(void*, __fastcall, ReallocMemory, (void* _ptr, size_t _sz))
{
	PROLOG_P32P32(_ptr, _sz);

	void* result;

	result = WonderLeak_RtlReAllocateHeap(borland_heap, 0, _ptr, _sz, 0, Orig_ReallocMemory);

	EPILOG_R32(result);
}

//
// borlndmm!FreeMemory
//

DF_DETOUR_UNTYPED_NAKED(int32_t, __fastcall, FreeMemory, (void* _ptr))
{
	PROLOG_P32(_ptr);

	int32_t result;

	if ((_ptr != nullptr) && (WonderLeak_RtlFreeHeap(borland_heap, 0, _ptr) != FALSE)) {
		result = 0;
	}
	else {
		result = -1;
	}

	EPILOG_R32(result);
}

//
// borlndmm!GetMemory
//

DF_DETOUR_UNTYPED_NAKED(void*, __fastcall, GetMemory, (size_t _sz))
{
	PROLOG_P32(_sz);

	void* result;

	if (_sz == 0) {
		result = nullptr;
	}
	else {
		result = WonderLeak_RtlAllocateHeap(borland_heap, 0, _sz, 0, Orig_GetMemory);
	}

	EPILOG_R32(result);
}

//
// borlndmm!@Borlndmm@SysUnregisterExpectedMemoryLeak$qqrpi
//

DF_DETOUR_UNTYPED_NAKED(bool, __fastcall, BorlndmmSysUnregisterExpectedMemoryLeak, (void* _ptr))
{
	PROLOG_P32(_ptr);

	bool result;

	do
	{
		result = false;

		if (_ptr == nullptr) {
			break;
		}

		auto p_meta = PTR2TRACE(_ptr);

		if (!IS_TRACE_BACKTRACE(p_meta))
		{
			DEBUGBREAK_ASSERT(!IS_TRACE_CORRUPTED(p_meta));
			break;
		}

		p_meta->flags &= ~LEAK_FLAGS_IGNORE_VIA_API;

		result = true;

	} while (0);

	static_assert(sizeof(bool) == 1, "sizeof bool expected to be 1 byte for EPILOG_R8");

	EPILOG_R8(result);
}

//
// borlndmm!@Borlndmm@SysRegisterExpectedMemoryLeak$qqrpi
//

DF_DETOUR_UNTYPED_NAKED(bool, __fastcall, BorlndmmSysRegisterExpectedMemoryLeak, (void* _ptr))
{
	PROLOG_P32(_ptr);

	bool result;

	result = (WonderLeakAPI_IgnoreHeapAllocation(_ptr) == EXITCODE_SUCCESS);

	static_assert(sizeof(bool) == 1, "sizeof bool expected to be 1 byte for EPILOG_R8");

	EPILOG_R8(result);
}

//
// borlndmm!@Borlndmm@SysAllocMem$qqri
//

DF_DETOUR_UNTYPED_NAKED(void*, __fastcall, BorlndmmSysAllocMem, (size_t _sz))
{
	PROLOG_P32(_sz);

	void* result;

	result = WonderLeak_RtlAllocateHeap(borland_heap, HEAP_ZERO_MEMORY, _sz, 0, Orig_BorlndmmSysAllocMem);

	EPILOG_R32(result);
}

//
// borlndmm!@Borlndmm@SysReallocMem$qqrpvi
//

DF_DETOUR_UNTYPED_NAKED(void*, __fastcall, BorlndmmSysReallocMem, (void* _ptr, size_t _sz))
{
	PROLOG_P32P32(_ptr, _sz);

	void* result;

	result = WonderLeak_RtlReAllocateHeap(borland_heap, 0, _ptr, _sz, 0, Orig_BorlndmmSysReallocMem);

	EPILOG_R32(result);
}

//
// borlndmm!@Borlndmm@SysFreeMem$qqrpv
//

DF_DETOUR_UNTYPED_NAKED(int32_t, __fastcall, BorlndmmSysFreeMem, (void* _ptr))
{
	PROLOG_P32(_ptr);

	int32_t result;

	if ((_ptr != nullptr) && (WonderLeak_RtlFreeHeap(borland_heap, 0, _ptr) != FALSE)) {
		result = 0;
	}
	else {
		result = -1;
	}

	EPILOG_R32(result);
}

//
// borlndmm!@Borlndmm@SysGetMem$qqri
//

DF_DETOUR_UNTYPED_NAKED(void*, __fastcall, BorlndmmSysGetMem, (size_t _sz))
{
	PROLOG_P32(_sz);

	void* result;

	if (_sz == 0) {
		result = nullptr;
	}
	else {
		result = WonderLeak_RtlAllocateHeap(borland_heap, 0, _sz, 0, Orig_BorlndmmSysGetMem);
	}

	EPILOG_R32(result);
}

//
// borlndmm!@Borlndmm@HeapRelease$qqrv
//

DF_DETOUR_UNTYPED(int32_t, __fastcall, BorlndmmHeapRelease, (void))
{
	// we dont honour any reference counting for our hooked heap, so always return 1.
	return 1;
}

//
// borlndmm!@Borlndmm@HeapAddRef$qqrv
//

DF_DETOUR_UNTYPED(int32_t, __fastcall, BorlndmmHeapAddRef, (void))
{
	return 1;
}

//
// rtl%{nnn}!@System@SysAllocMem$qqri
//

DF_DETOUR_UNTYPED_NAKED(void*, __fastcall, SystemSysAllocMem, (size_t _sz))
{
	PROLOG_P32(_sz);

	void* result;

	result = WonderLeak_RtlAllocateHeap(borland_heap, HEAP_ZERO_MEMORY, _sz, 0, Orig_SystemSysAllocMem);

	EPILOG_R32(result);
}

//
// rtl%{nnn}!@System@SysReallocMem$qqrpvi
//

DF_DETOUR_UNTYPED_NAKED(void*, __fastcall, SystemSysReallocMem, (void* _ptr, size_t _sz))
{
	PROLOG_P32P32(_ptr, _sz);

	void* result;

	result = WonderLeak_RtlReAllocateHeap(borland_heap, 0, _ptr, _sz, 0, Orig_SystemSysReallocMem);

	EPILOG_R32(result);
}

//
// rtl%{nnn}!@System@SysFreeMem$qqrpv
//

DF_DETOUR_UNTYPED_NAKED(int32_t, __fastcall, SystemSysFreeMem, (void* _ptr))
{
	PROLOG_P32(_ptr);

	int32_t result;

	if ((_ptr != nullptr) && (WonderLeak_RtlFreeHeap(borland_heap, 0, _ptr) != FALSE)) {
		result = 0;
	}
	else {
		result = -1;
	}

	EPILOG_R32(result);
}

//
// rtl%{nnn}!@System@SysGetMem$qqri
//

DF_DETOUR_UNTYPED_NAKED(void*, __fastcall, SystemSysGetMem, (size_t _sz))
{
	PROLOG_P32(_sz);

	void* result;

	if (_sz == 0) {
		result = nullptr;
	}
	else {
		result = WonderLeak_RtlAllocateHeap(borland_heap, 0, _sz, 0, Orig_SystemSysGetMem);
	}

	EPILOG_R32(result);
}

// For Win32 (x86) the RTL will use FPO for GetMem/ReallocMem/FreeMem, so we hook these
// with our own non-FPO thunks so the call stack will be captured as expected.
// We dont have this problem on Win64 (x64).
//
// Note: we use PROLOG_P32 to honor the borland fastcall convention, we cannot call our
// other Hook_* functions as they also take this convention and we would have to marshal
// params at the call site. Instead we just call the WonderLeak_* function so we dont need
// to worry about the calling convention.
#ifndef _WIN64

//
// rtl%{nnn}!@System@@GetMem$qqri
//

DF_DETOUR_UNTYPED_NAKED(void*, __fastcall, SystemGetMem, (size_t _sz))
{
	PROLOG_P32(_sz);

	void* result;
	
	if (_sz == 0) {
		result = nullptr;
	}
	else {
		result = WonderLeak_RtlAllocateHeap(borland_heap, 0, _sz, 0, Orig_SystemGetMem);
	}

	EPILOG_R32(result);
}

//
// rtl%{nnn}!@System@@ReallocMem$qqrrpvi
//
// Note: This takes a void** and not a void* like System::SysReallocMem
DF_DETOUR_UNTYPED_NAKED(void*, __fastcall, SystemReallocMem, (void** _ptr, size_t _sz))
{
	PROLOG_P32P32(_ptr, _sz);

	void* result;

	result = nullptr;

	if (_ptr != nullptr) 
	{
		if (*_ptr == nullptr)
		{
			if (_sz != 0) {
				result = WonderLeak_RtlAllocateHeap(borland_heap, 0, _sz, 0, Orig_SystemReallocMem);
			}
			else {
				result = *_ptr;
			}
		}
		else {
			result = WonderLeak_RtlReAllocateHeap(borland_heap, 0, *_ptr, _sz, 0, Orig_SystemReallocMem);
		}

		*_ptr = result;
	}

	EPILOG_R32(result);
}

//
// rtl%{nnn}!@System@@FreeMem$qqrpv
//

DF_DETOUR_UNTYPED_NAKED(int32_t, __fastcall, SystemFreeMem, (void* _ptr))
{
	PROLOG_P32(_ptr);

	int32_t result;

	if ((_ptr != nullptr) && (WonderLeak_RtlFreeHeap(borland_heap, 0, _ptr) != FALSE)) {
		result = 0;
	}
	else {
		result = -1;
	}

	EPILOG_R32(result);
}

#endif // #ifndef _WIN64

END_NO_FPO

bool borland_leaks_ipc_write(IPCClient* _ipc, uint32_t _tid)
{
	return WonderLeak_HeapLeaksIPCWrite(_ipc, _tid, borland_heap, WonderLeakLeakType::ltBorlandHeap);
}

//
//
//

// We flag all as DF_FLAGS_OPTIONAL_MODULE as only some target will ever import borlndmm.dpp/rtlNNN.bpl
// If the module does exist, SysAllocMem/SysReallocMem/SysFreeMem/SysGetMem are not DF_FLAGS_OPTIONAL_FUNCTIONS but everything else is.

static DetourFunctions borland_detour_functions[] = {
	DF_DLLEXPORT(L"borlndmm.dll", GetAllocMemSize, DF_FLAGS_OPTIONAL),
	DF_DLLEXPORT(L"borlndmm.dll", GetAllocMemCount, DF_FLAGS_OPTIONAL),
	//DF_DLLEXPORT(L"borlndmm.dll", GetHeapStatus, DF_FLAGS_OPTIONAL), // we dont hook this as it returns a THeapStatus structure which we cant honour.
	DF_DLLEXPORT(L"borlndmm.dll", DumpBlocks, DF_FLAGS_OPTIONAL),
	DF_DLLEXPORT(L"borlndmm.dll", ReallocMemory, DF_FLAGS_OPTIONAL),
	DF_DLLEXPORT(L"borlndmm.dll", FreeMemory, DF_FLAGS_OPTIONAL),
	DF_DLLEXPORT(L"borlndmm.dll", GetMemory, DF_FLAGS_OPTIONAL),
	DF_DLLEXPORT2(L"borlndmm.dll", "@Borlndmm@SysUnregisterExpectedMemoryLeak$qqrpi", BorlndmmSysUnregisterExpectedMemoryLeak, DF_FLAGS_OPTIONAL),
	DF_DLLEXPORT2(L"borlndmm.dll", "@Borlndmm@SysRegisterExpectedMemoryLeak$qqrpi", BorlndmmSysRegisterExpectedMemoryLeak, DF_FLAGS_OPTIONAL),
	DF_DLLEXPORT2(L"borlndmm.dll", "@Borlndmm@SysAllocMem$qqri", BorlndmmSysAllocMem, DF_FLAGS_OPTIONAL),
	DF_DLLEXPORT2(L"borlndmm.dll", "@Borlndmm@SysReallocMem$qqrpvi", BorlndmmSysReallocMem, DF_FLAGS_OPTIONAL),
	DF_DLLEXPORT2(L"borlndmm.dll", "@Borlndmm@SysFreeMem$qqrpv", BorlndmmSysFreeMem, DF_FLAGS_OPTIONAL),
	DF_DLLEXPORT2(L"borlndmm.dll", "@Borlndmm@SysGetMem$qqri", BorlndmmSysGetMem, DF_FLAGS_OPTIONAL),
	DF_DLLEXPORT2(L"borlndmm.dll", "@Borlndmm@HeapRelease$qqrv", BorlndmmHeapRelease, DF_FLAGS_OPTIONAL),
	DF_DLLEXPORT2(L"borlndmm.dll", "@Borlndmm@HeapAddRef$qqrv", BorlndmmHeapAddRef, DF_FLAGS_OPTIONAL),
	// If target is built with "Link runtime packages" = true then System::SysAllocMem and family are serviced by dynamically linked library RTL%{nnn}.BPL
#ifdef _WIN64
	DF_DLLEXPORT2(L"rtl" DF_FILTER_3DIGITS ".bpl", "_ZN6System11SysAllocMemEx", SystemSysAllocMem, DF_FLAGS_FILTER_MODULE | DF_FLAGS_OPTIONAL),
	DF_DLLEXPORT2(L"rtl" DF_FILTER_3DIGITS ".bpl", "_ZN6System13SysReallocMemEPvx", SystemSysReallocMem, DF_FLAGS_FILTER_MODULE | DF_FLAGS_OPTIONAL),
	DF_DLLEXPORT2(L"rtl" DF_FILTER_3DIGITS ".bpl", "_ZN6System10SysFreeMemEPv", SystemSysFreeMem, DF_FLAGS_FILTER_MODULE | DF_FLAGS_OPTIONAL),
	DF_DLLEXPORT2(L"rtl" DF_FILTER_3DIGITS ".bpl", "_ZN6System9SysGetMemEx", SystemSysGetMem, DF_FLAGS_FILTER_MODULE | DF_FLAGS_OPTIONAL),
#else
	DF_DLLEXPORT2(L"rtl" DF_FILTER_3DIGITS ".bpl", "@System@SysAllocMem$qqri", SystemSysAllocMem, DF_FLAGS_FILTER_MODULE | DF_FLAGS_OPTIONAL),
	DF_DLLEXPORT2(L"rtl" DF_FILTER_3DIGITS ".bpl", "@System@SysReallocMem$qqrpvi", SystemSysReallocMem, DF_FLAGS_FILTER_MODULE | DF_FLAGS_OPTIONAL),
	DF_DLLEXPORT2(L"rtl" DF_FILTER_3DIGITS ".bpl", "@System@SysFreeMem$qqrpv", SystemSysFreeMem, DF_FLAGS_FILTER_MODULE | DF_FLAGS_OPTIONAL),
	DF_DLLEXPORT2(L"rtl" DF_FILTER_3DIGITS ".bpl", "@System@SysGetMem$qqri", SystemSysGetMem, DF_FLAGS_FILTER_MODULE | DF_FLAGS_OPTIONAL),
	// Helpers for Win32 stack traces...
	DF_DLLEXPORT2(L"rtl" DF_FILTER_3DIGITS ".bpl", "@System@@GetMem$qqri", SystemGetMem, DF_FLAGS_FILTER_MODULE | DF_FLAGS_OPTIONAL),
	DF_DLLEXPORT2(L"rtl" DF_FILTER_3DIGITS ".bpl", "@System@@ReallocMem$qqrrpvi", SystemReallocMem, DF_FLAGS_FILTER_MODULE | DF_FLAGS_OPTIONAL),
	DF_DLLEXPORT2(L"rtl" DF_FILTER_3DIGITS ".bpl", "@System@@FreeMem$qqrpv", SystemFreeMem, DF_FLAGS_FILTER_MODULE | DF_FLAGS_OPTIONAL),
#endif
	// If target is built with "Link runtime packages" = false then System::SysAllocMem and family are serviced by statically linked object code getmem.inc
	DF_END
};

DetourGroup borland_detour_group = {
	WonderLeakLeakType::ltBorlandHeap,
	borland_init,
	borland_cleanup,
	borland_leaks_ipc_write,
	borland_detour_functions,
	DetourGroupStatus::gsInactive
};