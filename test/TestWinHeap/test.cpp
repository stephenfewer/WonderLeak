#include "../../src/Common/pch.h"
#include <winternl.h>
#include "../test_main.h"
#include "../../src/WonderLeakAPI.h"

//
// malloc/free and family (which by default in an MSVC toolchain is serviced by the Windows heap)
//

// Note: we cannot use @sz= for the malloc tests, as in a _DEBUG build malloc uses a debug malloc which
// adds metadata and our ntdll!RtlAllocateHeap hooking will trace the debug malloc allocation size.

void TESTCASE_API WinHeap_MallocFree(void)
{
	// [TEST-BEGIN] @name="WinHeap_MallocFree" @type="Windows Heap" @line=~3 @falsepositive [TEST-END]
	auto ptr1 = malloc(48);

	RELEASE_ASSERT(ptr1 != nullptr);

	RELEASE_ASSERT(_msize(ptr1) == 48);

	free(ptr1);
}

void TESTCASE_API WinHeap_MallocNoFree(void)
{
	// [TEST-BEGIN] @name="WinHeap_MallocNoFree" @type="Windows Heap" @line=~3 [TEST-END]
	auto ptr1 = malloc(48);

	RELEASE_ASSERT(ptr1 != nullptr);

	RELEASE_ASSERT(_msize(ptr1) == 48);
}

// We add a comment to instruct WonderLeak to ignore this leak (making it a false positive).
// We add the comment twice as a Release build emits a different line number in the symbols file.
void TESTCASE_API WinHeap_MallocNoFreeIgnore(void)
{
	// [TEST-BEGIN] @name="WinHeap_MallocNoFreeIgnore" @type="Windows Heap" @line=~3 @falsepositive [TEST-END]
	auto ptr1 = malloc(48); // WonderLeak-Ignore

	RELEASE_ASSERT(ptr1 != nullptr); // WonderLeak-Ignore

	RELEASE_ASSERT(_msize(ptr1) == 48);
}

void TESTCASE_API WinHeap_ReallocFree(void)
{
	// [TEST-BEGIN] @name="WinHeap_ReallocFree" @type="Windows Heap" @line=~3 @falsepositive [TEST-END]
	auto ptr1 = malloc(48);

	RELEASE_ASSERT(ptr1 != nullptr);

	RELEASE_ASSERT(_msize(ptr1) == 48);

	// [TEST-BEGIN] @name="WinHeap_ReallocFree" @type="Windows Heap" @line=~3 @falsepositive [TEST-END]
	auto ptr2 = realloc(ptr1, 64);

	RELEASE_ASSERT(ptr2 != nullptr);

	RELEASE_ASSERT(_msize(ptr2) == 64);

	free(ptr2);
}

void TESTCASE_API WinHeap_ReallocNoFree(void)
{
	// [TEST-BEGIN] @name="WinHeap_ReallocNoFree" @type="Windows Heap" @line=~3 @falsepositive [TEST-END]
	auto ptr1 = malloc(48);

	RELEASE_ASSERT(ptr1 != nullptr);

	RELEASE_ASSERT(_msize(ptr1) == 48);

	// [TEST-BEGIN] @name="WinHeap_ReallocNoFree" @type="Windows Heap" @line=~3 [TEST-END]
	auto ptr2 = realloc(ptr1, 64);

	RELEASE_ASSERT(ptr2 != nullptr);

	RELEASE_ASSERT(_msize(ptr2) == 64);
}

// Note: _aligned_malloc is built upon malloc()

void TESTCASE_API WinHeap_AlignedMallocFree(void)
{
	// [TEST-BEGIN] @name="WinHeap_AlignedMallocFree" @type="Windows Heap" @line=~3 @falsepositive [TEST-END]
	auto ptr1 = _aligned_malloc(17, 128);

	RELEASE_ASSERT(ptr1 != nullptr);

	RELEASE_ASSERT(_aligned_msize(ptr1, 128, 0) == 17);

	_aligned_free(ptr1);
}

void TESTCASE_API WinHeap_AlignedMallocNoFree(void)
{
	// [TEST-BEGIN] @name="WinHeap_AlignedMallocNoFree" @type="Windows Heap" @line=~3 [TEST-END]
	auto ptr1 = _aligned_malloc(17, 128);

	RELEASE_ASSERT(ptr1 != nullptr);

	RELEASE_ASSERT(_aligned_msize(ptr1, 128, 0) == 17);
}

void TESTCASE_API WinHeap_AlignedReallocFree(void)
{
	// [TEST-BEGIN] @name="WinHeap_AlignedReallocFree" @type="Windows Heap" @line=~3 @falsepositive [TEST-END]
	auto ptr1 = _aligned_malloc(17, 128);

	RELEASE_ASSERT(ptr1 != nullptr);

	RELEASE_ASSERT(_aligned_msize(ptr1, 128, 0) == 17);

	// [TEST-BEGIN] @name="WinHeap_AlignedReallocFree" @type="Windows Heap" @line=~3 @falsepositive [TEST-END]
	auto ptr2 = _aligned_realloc(ptr1, 333, 128);

	RELEASE_ASSERT(ptr2 != nullptr);

	RELEASE_ASSERT(_aligned_msize(ptr2, 128, 0) == 333);

	_aligned_free(ptr2);
}

void TESTCASE_API WinHeap_AlignedReallocNoFree(void)
{
	// [TEST-BEGIN] @name="WinHeap_AlignedReallocNoFree" @type="Windows Heap" @line=~3 @falsepositive [TEST-END]
	auto ptr1 = _aligned_malloc(17, 128);

	RELEASE_ASSERT(ptr1 != nullptr);

	RELEASE_ASSERT(_aligned_msize(ptr1, 128, 0) == 17);

	// [TEST-BEGIN] @name="WinHeap_AlignedReallocNoFree" @type="Windows Heap" @line=~3 [TEST-END]
	auto ptr2 = _aligned_realloc(ptr1, 333, 128);

	RELEASE_ASSERT(ptr2 != nullptr);

	RELEASE_ASSERT(_aligned_msize(ptr2, 128, 0) == 333);
}

//
// C++ new/delete (which by default in an MSVC toolchain is serviced by the Windows heap)
//

void TESTCASE_API WinHeap_NewDelete(void)
{
	// [TEST-BEGIN] @name="WinHeap_NewDelete" @type="Windows Heap" @line=~3 @falsepositive [TEST-END]
	auto ptr = new std::string;

	delete ptr;
}

void TESTCASE_API WinHeap_NewNoDelete(void)
{
	// [TEST-BEGIN] @name="WinHeap_NewNoDelete" @type="Windows Heap" @line=+2 [TEST-END]
#pragma warning(suppress : 4189) // warning C4189: 'ptr': local variable is initialized but not referenced
	auto ptr = new std::string;
}

void TESTCASE_API WinHeap_NewNoThrowDelete(void)
{
	// [TEST-BEGIN] @name="WinHeap_NewNoThrowDelete" @type="Windows Heap" @line=~3 @falsepositive [TEST-END]
	auto ptr = new (std::nothrow) std::string;

	RELEASE_ASSERT(ptr != nullptr);

	delete ptr;
}

void TESTCASE_API WinHeap_NewNoThrowNoDelete(void)
{
	// [TEST-BEGIN] @name="WinHeap_NewNoThrowNoDelete" @type="Windows Heap" @line=~3 [TEST-END]
	auto ptr = new (std::nothrow) std::string;

	RELEASE_ASSERT(ptr != nullptr);
}

void TESTCASE_API WinHeap_ArrayNewDelete(void)
{
	// [TEST-BEGIN] @name="WinHeap_ArrayNewDelete" @type="Windows Heap" @line=~3 @falsepositive [TEST-END]
	auto ptr = new std::string[8];

	delete[] ptr;
}

void TESTCASE_API WinHeap_ArrayNewNoDelete(void)
{
	// [TEST-BEGIN] @name="WinHeap_ArrayNewNoDelete" @type="Windows Heap" @line=+2 [TEST-END]
#pragma warning(suppress : 4189) // warning C4189: 'ptr': local variable is initialized but not referenced
	auto ptr = new std::string[8];
}

void TESTCASE_API WinHeap_ArrayNewNoThrowDelete(void)
{
	// [TEST-BEGIN] @name="WinHeap_ArrayNewNoThrowDelete" @type="Windows Heap" @line=~3 @falsepositive [TEST-END]
	auto ptr = new (std::nothrow) std::string[8];

	RELEASE_ASSERT(ptr != nullptr);

	delete[] ptr;
}

void TESTCASE_API WinHeap_ArrayNewNoThrowNoDelete(void)
{
	// [TEST-BEGIN] @name="WinHeap_ArrayNewNoThrowNoDelete" @type="Windows Heap" @line=~3 [TEST-END]
	auto ptr = new (std::nothrow) std::string[8];

	RELEASE_ASSERT(ptr != nullptr);
}

//
// Windows kernel HeapAlloc and family.
//

// alloc 128 time, free all allocations
void TESTCASE_API WinHeap_AllocAndFree(void)
{
	LPVOID ptrz[128] = { 0 };

	for (size_t i = 0; i < ARRAYSIZE(ptrz); i++)
	{
		ptrz[i] = HeapAlloc(GetProcessHeap(), 0, 32);
		RELEASE_ASSERT(ptrz[i] != nullptr);
	}

	for (size_t i = 0; i < ARRAYSIZE(ptrz); i++)
	{
		RELEASE_ASSERT(HeapFree(GetProcessHeap(), 0, ptrz[i]) != FALSE);
	}
}

// allocate 1, free it
void TESTCASE_API WinHeap_AllocFree(void)
{
	// [TEST-BEGIN] @name="WinHeap_AllocFree" @type="Windows Heap" @line=~3 @sz=8 @falsepositive [TEST-END]
	auto ptr1 = HeapAlloc(GetProcessHeap(), 0, 8);

	RELEASE_ASSERT(ptr1 != nullptr);

	// free ptr1, so no leak, so we tag the test as @falsepositive
	RELEASE_ASSERT(HeapFree(GetProcessHeap(), 0, ptr1) != FALSE);
}

void TESTCASE_API WinHeap_AllocFreeIgnore(void)
{
	// [TEST-BEGIN] @name="WinHeap_AllocFreeIgnore" @type="Windows Heap" @line=~3 @sz=8 @falsepositive [TEST-END]
	auto ptr1 = HeapAlloc(GetProcessHeap(), 0, 8);

	RELEASE_ASSERT(ptr1 != nullptr);

	WonderLeakAPI_IgnoreHeapAllocation(ptr1);
}

// allocate 2 chunks, free 1.
void TESTCASE_API WinHeap_AllocNoFree(void)
{
	// [TEST-BEGIN] @name="WinHeap_AllocNoFree" @type="Windows Heap" @line=~3 @sz=32 [TEST-END]
	auto ptr1 = HeapAlloc(GetProcessHeap(), 0, 32);

	RELEASE_ASSERT(ptr1 != nullptr);

	// [TEST-BEGIN] @name="WinHeap_AllocNoFree" @type="Windows Heap" @line=~3 @sz=32 @falsepositive [TEST-END]
	auto ptr2 = HeapAlloc(GetProcessHeap(), 0, 32);

	RELEASE_ASSERT(ptr2 != nullptr);

	// free ptr2 but doint free ptr1.
	RELEASE_ASSERT(HeapFree(GetProcessHeap(), 0, ptr2) != FALSE);
}

// allocate 1, free it
void TESTCASE_API WinHeap_NewHeapAllocFree(void)
{
	auto heap = HeapCreate(0, 0, 0);

	RELEASE_ASSERT(heap != nullptr);

	// [TEST-BEGIN] @name="WinHeap_NewHeapAllocFree" @type="Windows Heap" @line=~3 @sz=32 @falsepositive [TEST-END]
	auto ptr1 = HeapAlloc(heap, 0, 32);

	RELEASE_ASSERT(ptr1 != nullptr);

	// free ptr1.
	RELEASE_ASSERT(HeapFree(heap, 0, ptr1) != FALSE);
}

// allocate 1, destroy heap
void TESTCASE_API WinHeap_NewHeapAllocDestroy(void)
{
	auto heap = HeapCreate(0, 0, 0);

	RELEASE_ASSERT(heap != nullptr);

	// [TEST-BEGIN] @name="WinHeap_NewHeapAllocDestroy" @type="Windows Heap" @line=~3 @sz=32 @falsepositive [TEST-END]
	auto ptr1 = HeapAlloc(heap, 0, 32);

	RELEASE_ASSERT(ptr1 != nullptr);

	// Note: The above leak test is @falsepositive as when we destroy a heap we cannot leak its contents.
	RELEASE_ASSERT(HeapDestroy(heap) != FALSE);
}

// allocate 2 chunks in new heap, free 1.
void TESTCASE_API WinHeap_NewHeapAllocNoFree(void)
{
	auto heap = HeapCreate(0, 0, 0);

	RELEASE_ASSERT(heap != nullptr);

	// [TEST-BEGIN] @name="WinHeap_NewHeapAllocNoFree" @type="Windows Heap" @line=~3 @sz=16 [TEST-END]
	auto ptr1 = HeapAlloc(heap, 0, 16);

	RELEASE_ASSERT(ptr1 != nullptr);

	// [TEST-BEGIN] @name="WinHeap_NewHeapAllocNoFree" @type="Windows Heap" @line=~3 @sz=16 @falsepositive [TEST-END]
	auto ptr2 = HeapAlloc(heap, 0, 16);

	RELEASE_ASSERT(ptr2 != nullptr);

	// free ptr2 but doint free ptr1.
	RELEASE_ASSERT(HeapFree(heap, 0, ptr2) != FALSE);
}

// allocate size 0 chunk and free it.
void TESTCASE_API WinHeap_Alloc0AndFree(void)
{
	// [TEST-BEGIN] @name="WinHeap_Alloc0AndFree" @type="Windows Heap" @line=~3 @sz=0 @falsepositive [TEST-END]
	auto ptr1 = HeapAlloc(GetProcessHeap(), 0, 0);

	RELEASE_ASSERT(ptr1 != nullptr);

	RELEASE_ASSERT(HeapFree(GetProcessHeap(), 0, ptr1) != FALSE);
}

// allocate size 0 chunk and *dont* free it.
void TESTCASE_API WinHeap_Alloc0AndNoFree(void)
{
	// [TEST-BEGIN] @name="WinHeap_Alloc0AndNoFree" @type="Windows Heap" @line=~3 @sz=0 [TEST-END]
	auto ptr1 = HeapAlloc(GetProcessHeap(), 0, 0);

	RELEASE_ASSERT(ptr1 != nullptr);
}

// allocate 1 chunk, realloc it, *dont* free it.
void TESTCASE_API WinHeap_AllocReallocNoFree(void)
{
	// [TEST-BEGIN] @name="WinHeap_AllocReallocNoFree" @type="Windows Heap" @line=~3 @sz=32 @falsepositive [TEST-END]
	auto ptr1 = HeapAlloc(GetProcessHeap(), 0, 32);

	RELEASE_ASSERT(ptr1 != nullptr);

	// [TEST-BEGIN] @name="WinHeap_AllocReallocNoFree" @type="Windows Heap" @line=~3 @sz=64 [TEST-END]
	auto ptr2 = HeapReAlloc(GetProcessHeap(), 0, ptr1, 64);

	RELEASE_ASSERT(ptr2 != nullptr);
}

// allocate 1 chunk, realloc it, free it.
void TESTCASE_API WinHeap_AllocReallocFree(void)
{
	// [TEST-BEGIN] @name="WinHeap_AllocReallocFree" @type="Windows Heap" @line=~3 @sz=32 @falsepositive [TEST-END]
	auto ptr1 = HeapAlloc(GetProcessHeap(), 0, 32);

	RELEASE_ASSERT(ptr1 != nullptr);

	// [TEST-BEGIN] @name="WinHeap_AllocReallocFree" @type="Windows Heap" @line=~3 @sz=64 @falsepositive [TEST-END]
	auto ptr2 = HeapReAlloc(GetProcessHeap(), 0, ptr1, 64);

	RELEASE_ASSERT(ptr2 != nullptr);

	RELEASE_ASSERT(HeapFree(GetProcessHeap(), 0, ptr2) != FALSE);
}

void TESTCASE_API WinHeap_AllocationFailure(void)
{
	auto heap = HeapCreate(0, 0, 64 * 1024);
	RELEASE_ASSERT(heap != nullptr);

	RELEASE_ASSERT(HeapAlloc(heap, 0, SIZE_MAX) == nullptr);

	// [TEST-BEGIN] @name="WinHeap_AllocationFailure" @type="Windows Heap" @line=~3 @sz=32 @falsepositive [TEST-END]
	auto ptr = static_cast<BYTE*>(HeapAlloc(heap, 0, 32));
	RELEASE_ASSERT(ptr != nullptr);
	ptr[0] = 123;

	RELEASE_ASSERT(HeapReAlloc(heap, 0, ptr, SIZE_MAX) == nullptr);
	RELEASE_ASSERT(HeapReAlloc(heap, HEAP_REALLOC_IN_PLACE_ONLY, ptr, 1024 * 1024) == nullptr);
	RELEASE_ASSERT(HeapSize(heap, 0, ptr) == 32);
	RELEASE_ASSERT(ptr[0] == 123);

	// [TEST-BEGIN] @name="WinHeap_AllocationFailure" @type="Windows Heap" @line=~3 @sz=64 @falsepositive [TEST-END]
	auto grown = static_cast<BYTE*>(HeapReAlloc(heap, HEAP_ZERO_MEMORY, ptr, 64));
	RELEASE_ASSERT(grown != nullptr);
	RELEASE_ASSERT(grown[0] == 123);
	for (size_t i = 32; i < 64; i++) {
		RELEASE_ASSERT(grown[i] == 0);
	}
	RELEASE_ASSERT(HeapFree(heap, 0, grown) != FALSE);
	RELEASE_ASSERT(HeapDestroy(heap) != FALSE);
}

typedef LPVOID(WINAPI* HEAPALLOC)(_In_ HANDLE hHeap, _In_ DWORD dwFlags, _In_ SIZE_T dwBytes);
typedef BOOL(WINAPI* HEAPFREE)(_Inout_ HANDLE hHeap, _In_ DWORD dwFlags, __drv_freesMem(Mem) _Frees_ptr_opt_ LPVOID lpMem);

void TESTCASE_API WinHeap_DynamicResolveAllocThenFree(void)
{
	auto h = GetModuleHandleW(L"kernel32.dll");

	RELEASE_ASSERT(h != NULL);

	auto pHeapAlloc = (HEAPALLOC)GetProcAddress(h, "HeapAlloc");

	RELEASE_ASSERT(pHeapAlloc != nullptr);

	// [TEST-BEGIN] @name="WinHeap_DynamicResolveAllocThenFree" @type="Windows Heap" @line=~3 @sz=32 @falsepositive [TEST-END]
	auto ptr1 = pHeapAlloc(GetProcessHeap(), 0, 32);

	RELEASE_ASSERT(ptr1 != nullptr);

	RELEASE_ASSERT(HeapFree(GetProcessHeap(), 0, ptr1) != FALSE);
}

void TESTCASE_API WinHeap_DynamicResolveAllocNoFree(void)
{
	auto h = GetModuleHandleW(L"kernel32.dll");

	RELEASE_ASSERT(h != NULL);

	auto pHeapAlloc = (HEAPALLOC)GetProcAddress(h, "HeapAlloc");

	RELEASE_ASSERT(pHeapAlloc != nullptr);

	// [TEST-BEGIN] @name="WinHeap_DynamicResolveAllocNoFree" @type="Windows Heap" @line=~3 @sz=48 [TEST-END]
	auto ptr1 = pHeapAlloc(GetProcessHeap(), 0, 48);

	RELEASE_ASSERT(ptr1 != nullptr);

	// dont free ptr1
}

void TESTCASE_API WinHeap_DynamicResolveAllocThenStaticFree(void)
{
	auto h = GetModuleHandleW(L"kernel32.dll");

	RELEASE_ASSERT(h != NULL);

	auto pHeapFree = (HEAPFREE)GetProcAddress(h, "HeapFree");

	RELEASE_ASSERT(pHeapFree != nullptr);

	// [TEST-BEGIN] @name="WinHeap_DynamicResolveAllocThenStaticFree" @type="Windows Heap" @line=~3 @sz=32 @falsepositive [TEST-END]
	auto ptr1 = HeapAlloc(GetProcessHeap(), 0, 32);

	RELEASE_ASSERT(ptr1 != nullptr);

	// free ptr1 with the dynamically resolved HeapFree
	RELEASE_ASSERT(pHeapFree(GetProcessHeap(), 0, ptr1) != FALSE);
}

void TESTCASE_API WinHeap_DynamicResolveAllocThenDynamicResolveFree(void)
{
	auto h = GetModuleHandleW(L"kernel32.dll");

	RELEASE_ASSERT(h != NULL);

	auto pHeapAlloc = (HEAPALLOC)GetProcAddress(h, "HeapAlloc");

	RELEASE_ASSERT(pHeapAlloc != nullptr);

	auto pHeapFree = (HEAPFREE)GetProcAddress(h, "HeapFree");

	RELEASE_ASSERT(pHeapFree != nullptr);

	// alloc ptr1 with the dynamically resolved HeapAlloc
	// [TEST-BEGIN] @name="WinHeap_DynamicResolveAllocThenDynamicResolveFree" @type="Windows Heap" @line=~3 @sz=32 @falsepositive [TEST-END]
	auto ptr1 = pHeapAlloc(GetProcessHeap(), 0, 32);

	RELEASE_ASSERT(ptr1 != nullptr);

	// free ptr1 with the dynamically resolved HeapFree
	RELEASE_ASSERT(pHeapFree(GetProcessHeap(), 0, ptr1) != FALSE);
}

void TESTCASE_API WinHeap_TestHeapSize0(void)
{
	auto ptr1 = HeapAlloc(GetProcessHeap(), 0, 0);

	RELEASE_ASSERT(ptr1 != nullptr);

	RELEASE_ASSERT(HeapSize(GetProcessHeap(), 0, ptr1) == 0);
}

void TESTCASE_API WinHeap_TestHeapSize32(void)
{
	auto ptr1 = HeapAlloc(GetProcessHeap(), 0, 32);

	RELEASE_ASSERT(ptr1 != nullptr);

	RELEASE_ASSERT(HeapSize(GetProcessHeap(), 0, ptr1) == 32);
}

void TESTCASE_API WinHeap_TestHeapWalk(void)
{
	auto heap = HeapCreate(0, 0, 0);

	RELEASE_ASSERT(heap != nullptr);

	auto ptr1 = HeapAlloc(heap, 0, 32);

	RELEASE_ASSERT(ptr1 != nullptr);

	RELEASE_ASSERT(HeapLock(heap) != FALSE);

	PROCESS_HEAP_ENTRY entry = { 0 };

	bool found_ptr1 = false;

	while (HeapWalk(heap, &entry) != FALSE)
	{
		if ((entry.wFlags & PROCESS_HEAP_ENTRY_BUSY) != 0)
		{
			if (entry.lpData == ptr1)
			{
				RELEASE_ASSERT(HeapSize(heap, 0, ptr1) == 32);

				RELEASE_ASSERT(entry.cbData == 32);

				found_ptr1 = true;
			}
		}
	}
	RELEASE_ASSERT(found_ptr1 == true);

	RELEASE_ASSERT(HeapUnlock(heap) != FALSE);

	RELEASE_ASSERT(HeapDestroy(heap) != FALSE);
}

//
// Windows kernel LocalAlloc and family.
//

void TESTCASE_API WinHeap_LocalAllocAndFree(void)
{
	// [TEST-BEGIN] @name="WinHeap_LocalAllocAndFree" @type="Windows Heap" @line=~3 @sz=32 @falsepositive [TEST-END]
	auto hmem1 = LocalAlloc(LMEM_FIXED, 32);

	RELEASE_ASSERT(hmem1 != nullptr);

	RELEASE_ASSERT(LocalFlags(hmem1) != LMEM_INVALID_HANDLE);

	// Note: The size of a memory block may be larger than the size requested when the memory was allocated.
	RELEASE_ASSERT(LocalSize(hmem1) >= 32);

	RELEASE_ASSERT(LocalFree(hmem1) == nullptr);
}

void TESTCASE_API WinHeap_LocalAllocAndNoFree(void)
{
	// [TEST-BEGIN] @name="WinHeap_LocalAllocAndNoFree" @type="Windows Heap" @line=~3 @sz=32 [TEST-END]
	auto hmem1 = LocalAlloc(LMEM_FIXED, 32);

	RELEASE_ASSERT(hmem1 != nullptr);

	RELEASE_ASSERT(LocalFlags(hmem1) != LMEM_INVALID_HANDLE);

	RELEASE_ASSERT(LocalSize(hmem1) >= 32);

	RELEASE_ASSERT(hmem1 != nullptr);
}

void TESTCASE_API WinHeap_LocalAllocMoveableAndFree(void)
{
	// [TEST-BEGIN] @name="WinHeap_LocalAllocMoveableAndFree" @type="Windows Heap" @line=~3 @sz=32 @falsepositive [TEST-END]
	auto hmem1 = LocalAlloc(LMEM_MOVEABLE, 32);

	RELEASE_ASSERT(hmem1 != nullptr);

	RELEASE_ASSERT(LocalFlags(hmem1) != LMEM_INVALID_HANDLE);

	RELEASE_ASSERT(LocalSize(hmem1) >= 32);

	auto ptr1 = LocalLock(hmem1);

	RELEASE_ASSERT(ptr1 != nullptr);

	RELEASE_ASSERT(LocalHandle(ptr1) == hmem1);

	RELEASE_ASSERT((LocalUnlock(hmem1) == FALSE) && (GetLastError() == NO_ERROR));

	RELEASE_ASSERT(LocalFree(hmem1) == nullptr);
}

void TESTCASE_API WinHeap_LocalAllocMoveableAndNoFree(void)
{
	// [TEST-BEGIN] @name="WinHeap_LocalAllocMoveableAndNoFree" @type="Windows Heap" @line=~3 @sz=32 [TEST-END]
	auto hmem1 = LocalAlloc(LMEM_MOVEABLE, 32);

	RELEASE_ASSERT(hmem1 != nullptr);

	RELEASE_ASSERT(LocalFlags(hmem1) != LMEM_INVALID_HANDLE);

	RELEASE_ASSERT(LocalSize(hmem1) >= 32);

	auto ptr1 = LocalLock(hmem1);

	RELEASE_ASSERT(ptr1 != nullptr);

	RELEASE_ASSERT(LocalHandle(ptr1) == hmem1);

	RELEASE_ASSERT((LocalUnlock(hmem1) == FALSE) && (GetLastError() == NO_ERROR));
}

void TESTCASE_API WinHeap_LocalReAllocMoveableAndFree(void)
{
	// [TEST-BEGIN] @name="WinHeap_LocalReAllocMoveableAndFree" @type="Windows Heap" @line=~3 @sz=32 @falsepositive [TEST-END]
	auto hmem1 = LocalAlloc(LMEM_MOVEABLE, 32);

	RELEASE_ASSERT(hmem1 != nullptr);

	// [TEST-BEGIN] @name="WinHeap_LocalReAllocMoveableAndFree" @type="Windows Heap" @line=~3 @sz=64 @falsepositive [TEST-END]
	auto hmem2 = LocalReAlloc(hmem1, 64, 0);

	RELEASE_ASSERT(hmem2 != nullptr);

	RELEASE_ASSERT(LocalFlags(hmem2) != LMEM_INVALID_HANDLE);

	RELEASE_ASSERT(LocalSize(hmem2) >= 64);

	auto ptr2 = LocalLock(hmem2);

	RELEASE_ASSERT(ptr2 != nullptr);

	RELEASE_ASSERT(LocalHandle(ptr2) == hmem2);

	RELEASE_ASSERT((LocalUnlock(hmem2) == FALSE) && (GetLastError() == NO_ERROR));

	RELEASE_ASSERT(LocalFree(hmem2) == nullptr);
}

void TESTCASE_API WinHeap_LocalReAllocMoveableAndNoFree(void)
{
	// [TEST-BEGIN] @name="WinHeap_LocalReAllocMoveableAndNoFree" @type="Windows Heap" @line=~3 @sz=32 @falsepositive [TEST-END]
	auto hmem1 = LocalAlloc(LMEM_MOVEABLE, 32);

	RELEASE_ASSERT(hmem1 != nullptr);

	// [TEST-BEGIN] @name="WinHeap_LocalReAllocMoveableAndNoFree" @type="Windows Heap" @line=~3 @sz=64 [TEST-END]
	auto hmem2 = LocalReAlloc(hmem1, 64, 0);

	RELEASE_ASSERT(hmem2 != nullptr);

	RELEASE_ASSERT(LocalFlags(hmem2) != LMEM_INVALID_HANDLE);

	RELEASE_ASSERT(LocalSize(hmem2) >= 64);

	auto ptr2 = LocalLock(hmem2);

	RELEASE_ASSERT(ptr2 != nullptr);

	RELEASE_ASSERT(LocalHandle(ptr2) == hmem2);

	RELEASE_ASSERT((LocalUnlock(hmem2) == FALSE) && (GetLastError() == NO_ERROR));
}

// FormatMessageA with FORMAT_MESSAGE_ALLOCATE_BUFFER requires user to call LocalFree on the buffer
void TESTCASE_API WinHeap_FormatMessageAFree(void)
{
	auto GetWinHeapFormatMessageAFree = [](const char* format, ...)->char*
	{
		char* buffer = nullptr;

		va_list args = nullptr;

		va_start(args, format);

		// [TEST-BEGIN] @name="WinHeap_FormatMessageAFree" @type="Windows Heap" @line=~3 @falsepositive [TEST-END]
		RELEASE_ASSERT(FormatMessageA(FORMAT_MESSAGE_FROM_STRING | FORMAT_MESSAGE_ALLOCATE_BUFFER, format, 0, 0, (char*)&buffer, 0, &args) != 0);

		va_end(args);

		return buffer;
	};

	auto ptr1 = GetWinHeapFormatMessageAFree("%1!*.*s! %3 %4!*s!", 4, 2, "Foo", "Bar", 6, "Qaz");

	RELEASE_ASSERT(ptr1 != nullptr);

	LocalFree(ptr1);
}

void TESTCASE_API WinHeap_FormatMessageANoFree(void)
{
	auto GetWinHeapFormatMessageAFree = [](const char* format, ...)->char*
	{
		char* buffer = nullptr;

		va_list args = nullptr;

		va_start(args, format);

		// [TEST-BEGIN] @name="WinHeap_FormatMessageANoFree" @type="Windows Heap" @line=~3 [TEST-END]
		RELEASE_ASSERT(FormatMessageA(FORMAT_MESSAGE_FROM_STRING | FORMAT_MESSAGE_ALLOCATE_BUFFER, format, 0, 0, (char*)&buffer, 0, &args) != 0);

		va_end(args);

		return buffer;
	};

	auto ptr1 = GetWinHeapFormatMessageAFree("%1!*.*s! %3 %4!*s!", 4, 2, "Foo", "Bar", 6, "Qaz");

	RELEASE_ASSERT(ptr1 != nullptr);
}

// FormatMessageW with FORMAT_MESSAGE_ALLOCATE_BUFFER requires user to call LocalFree on the buffer
void TESTCASE_API WinHeap_FormatMessageWFree(void)
{
	auto GetWinHeapFormatMessageWFree = [](const wchar_t* format, ...)->wchar_t*
	{
		wchar_t* buffer = nullptr;

		va_list args = nullptr;

		va_start(args, format);

		// [TEST-BEGIN] @name="WinHeap_FormatMessageWFree" @type="Windows Heap" @line=~3 @falsepositive [TEST-END]
		RELEASE_ASSERT(FormatMessageW(FORMAT_MESSAGE_FROM_STRING | FORMAT_MESSAGE_ALLOCATE_BUFFER, format, 0, 0, (wchar_t*)&buffer, 0, &args) != 0);

		va_end(args);

		return buffer;
	};

	auto ptr1 = GetWinHeapFormatMessageWFree(L"%1!*.*s! %3 %4!*s!", 4, 2, L"Foo", L"Bar", 6, L"Qaz");

	RELEASE_ASSERT(ptr1 != nullptr);

	LocalFree(ptr1);
}

void TESTCASE_API WinHeap_FormatMessageWNoFree(void)
{
	auto GetWinHeapFormatMessageWFree = [](const wchar_t* format, ...)->wchar_t*
	{
		wchar_t* buffer = nullptr;

		va_list args = nullptr;

		va_start(args, format);

		// [TEST-BEGIN] @name="WinHeap_FormatMessageWNoFree" @type="Windows Heap" @line=~3 [TEST-END]
		RELEASE_ASSERT(FormatMessageW(FORMAT_MESSAGE_FROM_STRING | FORMAT_MESSAGE_ALLOCATE_BUFFER, format, 0, 0, (wchar_t*)&buffer, 0, &args) != 0);

		va_end(args);

		return buffer;
	};

	auto ptr1 = GetWinHeapFormatMessageWFree(L"%1!*.*s! %3 %4!*s!", 4, 2, L"Foo", L"Bar", 6, L"Qaz");

	RELEASE_ASSERT(ptr1 != nullptr);
}


//
// Windows kernel GlobalAlloc and family.
//

void TESTCASE_API WinHeap_GlobalAllocAndFree(void)
{
	// [TEST-BEGIN] @name="WinHeap_GlobalAllocAndFree" @type="Windows Heap" @line=~3 @sz=32 @falsepositive [TEST-END]
	auto hmem1 = GlobalAlloc(GMEM_FIXED, 32);

	RELEASE_ASSERT(hmem1 != nullptr);

	RELEASE_ASSERT(GlobalFlags(hmem1) != GMEM_INVALID_HANDLE);

	// Note: The size of a memory block may be larger than the size requested when the memory was allocated.
	RELEASE_ASSERT(GlobalSize(hmem1) >= 32);

	RELEASE_ASSERT(GlobalFree(hmem1) == nullptr);
}

void TESTCASE_API WinHeap_GlobalAllocAndNoFree(void)
{
	// [TEST-BEGIN] @name="WinHeap_GlobalAllocAndNoFree" @type="Windows Heap" @line=~3 @sz=32 [TEST-END]
	auto hmem1 = GlobalAlloc(GMEM_FIXED, 32);

	RELEASE_ASSERT(hmem1 != nullptr);

	RELEASE_ASSERT(GlobalFlags(hmem1) != GMEM_INVALID_HANDLE);

	RELEASE_ASSERT(GlobalSize(hmem1) >= 32);

	RELEASE_ASSERT(hmem1 != nullptr);
}

void TESTCASE_API WinHeap_GlobalAllocMoveableAndFree(void)
{
	// [TEST-BEGIN] @name="WinHeap_GlobalAllocMoveableAndFree" @type="Windows Heap" @line=~3 @sz=32 @falsepositive [TEST-END]
	auto hmem1 = GlobalAlloc(GMEM_MOVEABLE, 32);

	RELEASE_ASSERT(hmem1 != nullptr);

	RELEASE_ASSERT(GlobalFlags(hmem1) != GMEM_INVALID_HANDLE);

	RELEASE_ASSERT(GlobalSize(hmem1) >= 32);

	auto ptr1 = GlobalLock(hmem1);

	RELEASE_ASSERT(ptr1 != nullptr);

	RELEASE_ASSERT(GlobalHandle(ptr1) == hmem1);

	RELEASE_ASSERT((GlobalUnlock(hmem1) == FALSE) && (GetLastError() == NO_ERROR));

	RELEASE_ASSERT(GlobalFree(hmem1) == nullptr);
}

void TESTCASE_API WinHeap_GlobalAllocMoveableAndNoFree(void)
{
	// [TEST-BEGIN] @name="WinHeap_GlobalAllocMoveableAndNoFree" @type="Windows Heap" @line=~3 @sz=32 [TEST-END]
	auto hmem1 = GlobalAlloc(GMEM_MOVEABLE, 32);

	RELEASE_ASSERT(hmem1 != nullptr);

	RELEASE_ASSERT(GlobalFlags(hmem1) != GMEM_INVALID_HANDLE);

	RELEASE_ASSERT(GlobalSize(hmem1) >= 32);

	auto ptr1 = GlobalLock(hmem1);

	RELEASE_ASSERT(ptr1 != nullptr);

	RELEASE_ASSERT(GlobalHandle(ptr1) == hmem1);

	RELEASE_ASSERT((GlobalUnlock(hmem1) == FALSE) && (GetLastError() == NO_ERROR));
}

void TESTCASE_API WinHeap_GlobalReAllocMoveableAndFree(void)
{
	// [TEST-BEGIN] @name="WinHeap_GlobalReAllocMoveableAndFree" @type="Windows Heap" @line=~3 @sz=32 @falsepositive [TEST-END]
	auto hmem1 = GlobalAlloc(GMEM_MOVEABLE, 32);

	RELEASE_ASSERT(hmem1 != nullptr);

	// [TEST-BEGIN] @name="WinHeap_GlobalReAllocMoveableAndFree" @type="Windows Heap" @line=~3 @sz=64 @falsepositive [TEST-END]
	auto hmem2 = GlobalReAlloc(hmem1, 64, 0);

	RELEASE_ASSERT(hmem2 != nullptr);

	RELEASE_ASSERT(GlobalFlags(hmem2) != GMEM_INVALID_HANDLE);

	RELEASE_ASSERT(GlobalSize(hmem2) >= 64);

	auto ptr2 = GlobalLock(hmem2);

	RELEASE_ASSERT(ptr2 != nullptr);

	RELEASE_ASSERT(GlobalHandle(ptr2) == hmem2);

	RELEASE_ASSERT((GlobalUnlock(hmem2) == FALSE) && (GetLastError() == NO_ERROR));

	RELEASE_ASSERT(GlobalFree(hmem2) == nullptr);
}

void TESTCASE_API WinHeap_GlobalReAllocMoveableAndNoFree(void)
{
	// [TEST-BEGIN] @name="WinHeap_GlobalReAllocMoveableAndNoFree" @type="Windows Heap" @line=~3 @sz=32 @falsepositive [TEST-END]
	auto hmem1 = GlobalAlloc(GMEM_MOVEABLE, 32);

	RELEASE_ASSERT(hmem1 != nullptr);

	// [TEST-BEGIN] @name="WinHeap_GlobalReAllocMoveableAndNoFree" @type="Windows Heap" @line=~3 @sz=64 [TEST-END]
	auto hmem2 = GlobalReAlloc(hmem1, 64, 0);

	RELEASE_ASSERT(hmem2 != nullptr);

	RELEASE_ASSERT(GlobalFlags(hmem2) != GMEM_INVALID_HANDLE);

	RELEASE_ASSERT(GlobalSize(hmem2) >= 64);

	auto ptr2 = GlobalLock(hmem2);

	RELEASE_ASSERT(ptr2 != nullptr);

	RELEASE_ASSERT(GlobalHandle(ptr2) == hmem2);

	RELEASE_ASSERT((GlobalUnlock(hmem2) == FALSE) && (GetLastError() == NO_ERROR));
}

//
// CoTaskMemAlloc and family (implemented in combase.dll and uses the default allocator to allocate a memory block).
//

#include <Objbase.h>

void TESTCASE_API WinHeap_CoTaskMemAllocFree(void)
{
	// [TEST-BEGIN] @name="WinHeap_CoTaskMemAllocFree" @type="Windows Heap" @line=~3 @sz=32 @falsepositive [TEST-END]
	auto ptr1 = CoTaskMemAlloc(32);

	RELEASE_ASSERT(ptr1 != nullptr);

	CoTaskMemFree(ptr1);
}

void TESTCASE_API WinHeap_CoTaskMemAllocNoFree(void)
{
	// [TEST-BEGIN] @name="WinHeap_CoTaskMemAllocNoFree" @type="Windows Heap" @line=~3 @sz=32 [TEST-END]
	auto ptr1 = CoTaskMemAlloc(32);

	RELEASE_ASSERT(ptr1 != nullptr);
}

void TESTCASE_API WinHeap_CoTaskMemReAllocFree(void)
{
	// [TEST-BEGIN] @name="WinHeap_CoTaskMemReAllocFree" @type="Windows Heap" @line=~3 @sz=32 @falsepositive [TEST-END]
	auto ptr1 = CoTaskMemAlloc(32);

	RELEASE_ASSERT(ptr1 != nullptr);

	// [TEST-BEGIN] @name="WinHeap_CoTaskMemReAllocFree" @type="Windows Heap" @line=~3 @sz=64 @falsepositive [TEST-END]
	auto ptr2 = CoTaskMemRealloc(ptr1, 64);

	RELEASE_ASSERT(ptr2 != nullptr);

	CoTaskMemFree(ptr2);
}

void TESTCASE_API WinHeap_CoTaskMemReAllocNoFree(void)
{
	// [TEST-BEGIN] @name="WinHeap_CoTaskMemReAllocNoFree" @type="Windows Heap" @line=~3 @sz=32 @falsepositive [TEST-END]
	auto ptr1 = CoTaskMemAlloc(32);

	RELEASE_ASSERT(ptr1 != nullptr);

	// [TEST-BEGIN] @name="WinHeap_CoTaskMemReAllocNoFree" @type="Windows Heap" @line=~3 @sz=64 [TEST-END]
	auto ptr2 = CoTaskMemRealloc(ptr1, 64);

	RELEASE_ASSERT(ptr2 != nullptr);
}

void TESTCASE_API WinHeap_StringFromCLSIDFree(void)
{
	LPOLESTR ptr1 = nullptr;
	GUID guid = { 0x11111111, 0x2222, 0x3333, { 0x44, 0x55, 0x66, 0x77, 0x88, 0x99, 0xaa, 0xbb } };

	// [TEST-BEGIN] @name="WinHeap_StringFromCLSIDFree" @type="Windows Heap" @line=~3@falsepositive [TEST-END]
	RELEASE_ASSERT(NT_SUCCESS(StringFromCLSID(guid, &ptr1)));

	RELEASE_ASSERT(ptr1 != nullptr);

	CoTaskMemFree(ptr1);
}

void TESTCASE_API WinHeap_StringFromCLSIDNoFree(void)
{
	LPOLESTR ptr1 = nullptr;
	GUID guid = { 0x11111111, 0x2222, 0x3333, { 0x44, 0x55, 0x66, 0x77, 0x88, 0x99, 0xaa, 0xbb } };

	// [TEST-BEGIN] @name="WinHeap_StringFromCLSIDNoFree" @type="Windows Heap" @line=~3 [TEST-END]
	RELEASE_ASSERT(NT_SUCCESS(StringFromCLSID(guid, &ptr1)));

	RELEASE_ASSERT(ptr1 != nullptr);
}

void TESTCASE_API WinHeap_StringFromIIDFree(void)
{
	LPOLESTR ptr1 = nullptr;
	IID iid = { 0x11111111, 0x2222, 0x3333, { 0x44, 0x55, 0x66, 0x77, 0x88, 0x99, 0xaa, 0xbb } };

	// [TEST-BEGIN] @name="WinHeap_StringFromIIDFree" @type="Windows Heap" @line=~3 @falsepositive [TEST-END]
	RELEASE_ASSERT(NT_SUCCESS(StringFromIID(iid, &ptr1)));

	RELEASE_ASSERT(ptr1 != nullptr);

	CoTaskMemFree(ptr1);
}

void TESTCASE_API WinHeap_StringFromIIDNoFree(void)
{
	LPOLESTR ptr1 = nullptr;
	IID iid = { 0x11111111, 0x2222, 0x3333, { 0x44, 0x55, 0x66, 0x77, 0x88, 0x99, 0xaa, 0xbb } };

	// [TEST-BEGIN] @name="WinHeap_StringFromIIDNoFree" @type="Windows Heap" @line=~3 [TEST-END]
	RELEASE_ASSERT(NT_SUCCESS(StringFromIID(iid, &ptr1)));

	RELEASE_ASSERT(ptr1 != nullptr);
}

//
// OleAut32.dll (by default will end up in allocating via HeapAlloc, but SysFreeString may place the
// freed string into a cache, which is flushed when oleaut32.dll!ReleaseAppData is called. To avoid
// this happening, we can pass the OANOCACHE=1 environment variable which disabled caching).

void TESTCASE_API WinHeap_OleSysAllocStringFree(void)
{
	// [TEST-BEGIN] @name="WinHeap_OleSysAllocStringFree" @type="Windows Heap" @line=~3 @sz=80 @falsepositive [TEST-END]
	BSTR ptr1 = SysAllocString(L"WinHeapOleSysAllocStringFree");

	RELEASE_ASSERT(ptr1 != nullptr);

	SysFreeString(ptr1);
}

void TESTCASE_API WinHeap_OleSysAllocStringNoFree(void)
{
	// [TEST-BEGIN] @name="WinHeap_OleSysAllocStringNoFree" @type="Windows Heap" @sz=80 @line=~3 [TEST-END]
	auto ptr1 = SysAllocString(L"WinHeapOleSysAllocStringNoFree");

	RELEASE_ASSERT(ptr1 != nullptr);
}

void TESTCASE_API WinHeap_OleSafeArrayCreateFree(void)
{
	SAFEARRAYBOUND bound = { 0, 10 };

	// [TEST-BEGIN] @name="WinHeap_OleSafeArrayCreateFree" @type="Windows Heap" @line=~3 @falsepositive [TEST-END]
	auto ptr1 = SafeArrayCreate(VT_R8, 1, &bound);

	RELEASE_ASSERT(ptr1 != nullptr);

	RELEASE_ASSERT(SafeArrayDestroy(ptr1) == S_OK);
}

void TESTCASE_API WinHeap_OleSafeArrayCreateNoFree(void)
{
	SAFEARRAYBOUND bound = { 0, 10 };

	// [TEST-BEGIN] @name="WinHeap_OleSafeArrayCreateNoFree" @type="Windows Heap" @line=~3 [TEST-END]
	auto ptr1 = SafeArrayCreate(VT_R8, 1, &bound);

	RELEASE_ASSERT(ptr1 != nullptr);
}

//
//
//

const TESTCASE_ARRAY testcases[] = {
	// malloc/free
	TC(WinHeap_MallocFree),
	TC(WinHeap_MallocNoFree),
	TC(WinHeap_MallocNoFreeIgnore),
	TC(WinHeap_ReallocFree),
	TC(WinHeap_ReallocNoFree),
	TC(WinHeap_AlignedMallocFree),
	TC(WinHeap_AlignedMallocNoFree),
	TC(WinHeap_AlignedReallocFree),
	TC(WinHeap_AlignedReallocNoFree),
	// C++ new/delete
	TC(WinHeap_NewDelete),
	TC(WinHeap_NewNoDelete),
	TC(WinHeap_NewNoThrowDelete),
	TC(WinHeap_NewNoThrowNoDelete),
	TC(WinHeap_ArrayNewDelete),
	TC(WinHeap_ArrayNewNoDelete),
	TC(WinHeap_ArrayNewNoThrowDelete),
	TC(WinHeap_ArrayNewNoThrowNoDelete),
	// Window Heap
	TC(WinHeap_AllocAndFree),
	TC(WinHeap_AllocFree),
	TC(WinHeap_AllocFreeIgnore),
	TC(WinHeap_AllocNoFree),
	TC(WinHeap_NewHeapAllocFree),
	TC(WinHeap_NewHeapAllocDestroy),
	TC(WinHeap_NewHeapAllocNoFree),
	TC(WinHeap_Alloc0AndFree),
	TC(WinHeap_Alloc0AndNoFree),
	TC(WinHeap_AllocReallocNoFree),
	TC(WinHeap_AllocReallocFree),
	TC(WinHeap_AllocationFailure),
	TC(WinHeap_DynamicResolveAllocThenFree),
	TC(WinHeap_DynamicResolveAllocNoFree),
	TC(WinHeap_DynamicResolveAllocThenStaticFree),
	TC(WinHeap_DynamicResolveAllocThenDynamicResolveFree),
	TC(WinHeap_TestHeapSize0),
	TC(WinHeap_TestHeapSize32),
	TC(WinHeap_TestHeapWalk),
	// LocalAlloc
	TC(WinHeap_LocalAllocAndFree),
	TC(WinHeap_LocalAllocAndNoFree),
	TC(WinHeap_LocalAllocMoveableAndFree),
	TC(WinHeap_LocalAllocMoveableAndNoFree),
	TC(WinHeap_LocalReAllocMoveableAndFree),
	TC(WinHeap_LocalReAllocMoveableAndNoFree),
	TC(WinHeap_FormatMessageAFree),
	TC(WinHeap_FormatMessageANoFree),
	TC(WinHeap_FormatMessageWFree),
	TC(WinHeap_FormatMessageWNoFree),
	// GlobalAlloc
	TC(WinHeap_GlobalAllocAndFree),
	TC(WinHeap_GlobalAllocAndNoFree),
	TC(WinHeap_GlobalAllocMoveableAndFree),
	TC(WinHeap_GlobalAllocMoveableAndNoFree),
	TC(WinHeap_GlobalReAllocMoveableAndFree),
	TC(WinHeap_GlobalReAllocMoveableAndNoFree),
	// CoTaskMemAlloc
	TC(WinHeap_CoTaskMemAllocFree),
	TC(WinHeap_CoTaskMemAllocNoFree),
	TC(WinHeap_CoTaskMemReAllocFree),
	TC(WinHeap_CoTaskMemReAllocNoFree),
	TC(WinHeap_StringFromCLSIDFree),
	TC(WinHeap_StringFromCLSIDNoFree),
	TC(WinHeap_StringFromIIDFree),
	TC(WinHeap_StringFromIIDNoFree),
	// OleAut32.dll
	TC(WinHeap_OleSysAllocStringFree),
	TC(WinHeap_OleSysAllocStringNoFree),
	TC(WinHeap_OleSafeArrayCreateFree),
	TC(WinHeap_OleSafeArrayCreateNoFree),
	TC_END
};
