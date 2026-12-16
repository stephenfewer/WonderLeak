#include <vcl.h>
#include <windows.h>

#pragma hdrstop
#pragma argsused

#include "../../src/Common/pch.h"

#include "../test_main.h"

#pragma option -w8004

#if defined(__clang__)
#define NOOPT   			__attribute__ ((optnone))
#else
#define NOOPT
#endif

// C++ Builder, VCL, Dynamic linking RTL.

//
// malloc/free and family, serviced by Borland memory manager, but will fall back
// to a doug lee allocator if borlndmm does not initialize (seems unlikely).
// If linked dynamically this is found in CC64270MT.dll/CC32c270MT.dll/CC32270MT.dll.
//

// Note: bcc32 (classic x86) and bcc64 (clang x64) pass all tests,
//       but bcc32c (clang x86) will link cc32c270mt.dll which uses FPO and we miss frames in stack traces.

void TESTCASE_API BCB_MallocFree(void)
{
	// [TEST-BEGIN] @name="BCB_MallocFree" @type="Borland Heap" @line=+1 @sz=48 @falsepositive [TEST-END]
	void* ptr1 = malloc(48);

	RELEASE_ASSERT(ptr1 != nullptr);

	free(ptr1);
}

void TESTCASE_API BCB_MallocNoFree(void) NOOPT
{
	// [TEST-BEGIN] @name="BCB_MallocNoFree" @type="Borland Heap" @line=~3 @sz=48 [TEST-END]
	void* ptr1 = malloc(48);

	RELEASE_ASSERT(ptr1 != nullptr);
}

// We add a comment to instruct WonderLeak to ignore this leak (making it a false positive).
// We add the comment twice as a Release build emits a different line number in the symbols file.
void TESTCASE_API BCB_MallocNoFreeIgnore(void) NOOPT
{
	// [TEST-BEGIN] @name="BCB_MallocNoFreeIgnore" @type="Borland Heap" @line=~3 @sz=48 @falsepositive [TEST-END]
	void* ptr1 = malloc(48);  // WonderLeak-Ignore

	RELEASE_ASSERT(ptr1 != nullptr);  // WonderLeak-Ignore
}

void TESTCASE_API BCB_ReallocFree(void)
{
	// [TEST-BEGIN] @name="BCB_ReallocFree" @type="Borland Heap" @line=+1 @sz=48 @falsepositive [TEST-END]
	void* ptr1 = malloc(48);

	RELEASE_ASSERT(ptr1 != nullptr);

	// [TEST-BEGIN] @name="BCB_ReallocFree" @type="Borland Heap" @line=+1 @sz=64 @falsepositive [TEST-END]
	void* ptr2 = realloc(ptr1, 64);

	RELEASE_ASSERT(ptr2 != nullptr);

	free(ptr2);
}

void TESTCASE_API BCB_ReallocNoFree(void)
{
	// [TEST-BEGIN] @name="BCB_ReallocNoFree" @type="Borland Heap" @line=+1 @sz=48 @falsepositive [TEST-END]
	void* ptr1 = malloc(48);

	RELEASE_ASSERT(ptr1 != nullptr);

	// [TEST-BEGIN] @name="BCB_ReallocNoFree" @type="Borland Heap" @line=~3 @sz=64 [TEST-END]
	void* ptr2 = realloc(ptr1, 64);

	RELEASE_ASSERT(ptr2 != nullptr);
}

// Note: Not available in Embarcadero C++ Builder (10.4.2)
/*
void TESTCASE_API BCB_AlignedMallocFree(void)
{
	// [XXX-TEST-BEGIN] @name="BCB_AlignedMallocFree" @type="Borland Heap" @line=+1 @falsepositive [TEST-END]
	void* ptr1 = _aligned_malloc(17, 128);

	RELEASE_ASSERT(ptr1 != nullptr);

	RELEASE_ASSERT(_aligned_msize(ptr1, 128, 0) == 17);

	_aligned_free(ptr1);
}

void TESTCASE_API BCB_AlignedMallocNoFree(void)
{
	// [XXX-TEST-BEGIN] @name="BCB_AlignedMallocNoFree" @type="Borland Heap" @line=+1 [TEST-END]
	void* ptr1 = _aligned_malloc(17, 128);

	RELEASE_ASSERT(ptr1 != nullptr);

	RELEASE_ASSERT(_aligned_msize(ptr1, 128, 0) == 17);
}

void TESTCASE_API BCB_AlignedReallocFree(void)
{
	// [XXX-TEST-BEGIN] @name="BCB_AlignedReallocFree" @type="Borland Heap" @line=+1 @falsepositive [TEST-END]
	void* ptr1 = _aligned_malloc(17, 128);

	RELEASE_ASSERT(ptr1 != nullptr);

	RELEASE_ASSERT(_aligned_msize(ptr1, 128, 0) == 17);

	// [XXX-TEST-BEGIN] @name="BCB_AlignedReallocFree" @type="Borland Heap" @line=+1 @falsepositive [TEST-END]
	void* ptr2 = _aligned_realloc(ptr1, 333, 128);

	RELEASE_ASSERT(ptr2 != nullptr);

	RELEASE_ASSERT(_aligned_msize(ptr2, 128, 0) == 333);

	_aligned_free(ptr2);
}

void TESTCASE_API BCB_AlignedReallocNoFree(void)
{
	// [XXX-TEST-BEGIN] @name="BCB_AlignedReallocNoFree" @type="Borland Heap" @line=+1 @falsepositive [TEST-END]
	void* ptr1 = _aligned_malloc(17, 128);

	RELEASE_ASSERT(ptr1 != nullptr);

	RELEASE_ASSERT(_aligned_msize(ptr1, 128, 0) == 17);

	// [XXX-TEST-BEGIN] @name="BCB_AlignedReallocNoFree" @type="Borland Heap" @line=+1 [TEST-END]
	void* ptr2 = _aligned_realloc(ptr1, 333, 128);

	RELEASE_ASSERT(ptr2 != nullptr);

	RELEASE_ASSERT(_aligned_msize(ptr2, 128, 0) == 333);
}
*/

//
// C++ new/delete (which by default in an MSVC toolchain is serviced by the Windows heap)
//

class Foo
{
public:
	virtual int qaz()=0;
};

class Bar : public Foo
{
public:
int qaz( ){return 1;}
};
void TESTCASE_API BCB_NewDelete(void)
{
	// [TEST-BEGIN] @name="BCB_NewDelete" @type="Borland Heap" @line=+1 @falsepositive [TEST-END]
	std::string* ptr = new std::string;

	delete ptr;
}

void TESTCASE_API BCB_NewNoDelete(void) NOOPT
{
	// [TEST-BEGIN] @name="BCB_NewNoDelete" @type="Borland Heap" @line=+1 [TEST-END]
	Bar* ptr = new Bar();
}

void TESTCASE_API BCB_NewNoThrowDelete(void)
{
	// [TEST-BEGIN] @name="BCB_NewNoThrowDelete" @type="Borland Heap" @line=+1 @falsepositive [TEST-END]
	std::string* ptr = new (std::nothrow) std::string;

	RELEASE_ASSERT(ptr != nullptr);

	delete ptr;
}

void TESTCASE_API BCB_NewNoThrowNoDelete(void)
{
	// [TEST-BEGIN] @name="BCB_NewNoThrowNoDelete" @type="Borland Heap" @line=+1 [TEST-END]
	std::string* ptr = new (std::nothrow) std::string;

	RELEASE_ASSERT(ptr != nullptr);
}

void TESTCASE_API BCB_ArrayNewDelete(void)
{
	// [TEST-BEGIN] @name="BCB_ArrayNewDelete" @type="Borland Heap" @line=+1 @falsepositive [TEST-END]
	std::string* ptr = new std::string[8];

	delete[] ptr;
}

void TESTCASE_API BCB_ArrayNewNoDelete(void)
{
	// [TEST-BEGIN] @name="BCB_ArrayNewNoDelete" @type="Borland Heap" @line=+2 [TEST-END]
#pragma warning(suppress : 4189) // warning C4189: 'ptr': local variable is initialized but not referenced
	std::string* ptr = new std::string[8];
}

void TESTCASE_API BCB_ArrayNewNoThrowDelete(void)
{
	// [TEST-BEGIN] @name="BCB_ArrayNewNoThrowDelete" @type="Borland Heap" @line=+1 @falsepositive [TEST-END]
	std::string* ptr = new (std::nothrow) std::string[8];

	RELEASE_ASSERT(ptr != nullptr);

	delete[] ptr;
}

void TESTCASE_API BCB_ArrayNewNoThrowNoDelete(void)
{
	// [TEST-BEGIN] @name="BCB_ArrayNewNoThrowNoDelete" @type="Borland Heap" @line=+1 [TEST-END]
	std::string* ptr = new (std::nothrow) std::string[8];

	RELEASE_ASSERT(ptr != nullptr);
}

//
// Borland Memory Manager (borlndmm.dll)
//

void TESTCASE_API BCB_TMemoryManagerAllocFree(void)
{
	TMemoryManagerEx memmgr;

	GetMemoryManager(memmgr);

	// [TEST-BEGIN] @name="BCB_TMemoryManagerAllocFree" @type="Borland Heap" @line=+1 @sz=32 @falsepositive [TEST-END]
	void* ptr1 = memmgr.AllocMem(32);

	RELEASE_ASSERT(ptr1 != nullptr);

	memmgr.FreeMem(ptr1);
}

void TESTCASE_API BCB_TMemoryManagerAllocNoFree(void)
{
	TMemoryManagerEx memmgr;

	GetMemoryManager(memmgr);

	// [TEST-BEGIN] @name="BCB_TMemoryManagerAllocNoFree" @type="Borland Heap" @line=~3 @sz=32 [TEST-END]
	void* ptr1 = memmgr.AllocMem(32);

	RELEASE_ASSERT(ptr1 != nullptr);
}

void TESTCASE_API BCB_TMemoryManagerReallocFree(void)
{
	TMemoryManagerEx memmgr;

	GetMemoryManager(memmgr);

	// [TEST-BEGIN] @name="BCB_TMemoryManagerReallocFree" @type="Borland Heap" @line=~3 @sz=32 @falsepositive [TEST-END]
	void* ptr1 = memmgr.AllocMem(32);

	RELEASE_ASSERT(ptr1 != nullptr);

	// [TEST-BEGIN] @name="BCB_TMemoryManagerReallocFree" @type="Borland Heap" @line=~3 @sz=64 @falsepositive [TEST-END]
	void* ptr2 = memmgr.ReallocMem(ptr1, 64);

	RELEASE_ASSERT(ptr2 != nullptr);

	memmgr.FreeMem(ptr2);
}

void TESTCASE_API BCB_TMemoryManagerReallocNoFree(void)
{
	TMemoryManagerEx memmgr;

	GetMemoryManager(memmgr);

	// [TEST-BEGIN] @name="BCB_TMemoryManagerReallocNoFree" @type="Borland Heap" @line=~3 @sz=32 @falsepositive [TEST-END]
	void* ptr1 = memmgr.AllocMem(32);

	RELEASE_ASSERT(ptr1 != nullptr);

	// [TEST-BEGIN] @name="BCB_TMemoryManagerReallocNoFree" @type="Borland Heap" @line=~3 @sz=64 [TEST-END]
	void* ptr2 = memmgr.ReallocMem(ptr1, 64);

	RELEASE_ASSERT(ptr2 != nullptr);
}

//
// Borland Memory Manager (C:\Program Files (x86)\Embarcadero\Studio\21.0\source\rtl\sys\getmem.inc)
//
// If we link with runtime packages = true, we call System::SysAllocMem() from rtl270.bpl (C:\Program Files (x86)\Embarcadero\Studio\21.0\source\rtl\sys\System.pas!4723)
// If we link with runtime packages = false, we call SysAllocMem() from getmem.inc, statically linked into our binary.
//

void TESTCASE_API BCB_SysAllocMemFree(void)
{
	// [TEST-BEGIN] @name="BCB_SysAllocMemFree" @type="Borland Heap" @line=~3 @sz=32 @falsepositive [TEST-END]
	void* ptr1 = System::SysAllocMem(32);

	RELEASE_ASSERT(ptr1 != nullptr);

	System::SysFreeMem(ptr1);
}

void TESTCASE_API BCB_SysAllocMemNoFree(void)
{
	// [TEST-BEGIN] @name="BCB_SysAllocMemNoFree" @type="Borland Heap" @line=~3 @sz=32 [TEST-END]
	void* ptr1 = System::SysAllocMem(32);

	RELEASE_ASSERT(ptr1 != nullptr);
}

void TESTCASE_API BCB_SysGetMemFree(void)
{
	// [TEST-BEGIN] @name="BCB_SysGetMemFree" @type="Borland Heap" @line=~3 @sz=32 @falsepositive [TEST-END]
	void* ptr1 = System::SysGetMem(32);

	RELEASE_ASSERT(ptr1 != nullptr);

	System::SysFreeMem(ptr1);
}

void TESTCASE_API BCB_SysGetMemNoFree(void)
{
	// [TEST-BEGIN] @name="BCB_SysGetMemNoFree" @type="Borland Heap" @line=~3 @sz=32 [TEST-END]
	void* ptr1 = System::SysGetMem(32);

	RELEASE_ASSERT(ptr1 != nullptr);
}

void TESTCASE_API BCB_SysReallocMemFree(void)
{
	// [TEST-BEGIN] @name="BCB_SysReallocMemFree" @type="Borland Heap" @line=~3 @sz=32 @falsepositive [TEST-END]
	void* ptr1 = System::SysGetMem(32);

	RELEASE_ASSERT(ptr1 != nullptr);

	// [TEST-BEGIN] @name="BCB_SysReallocMemFree" @type="Borland Heap" @line=~3 @sz=64 @falsepositive [TEST-END]
	void* ptr2 = System::SysReallocMem(ptr1, 64);

	RELEASE_ASSERT(ptr2 != nullptr);

	System::SysFreeMem(ptr2);
}

void TESTCASE_API BCB_SysReallocMemNoFree(void)
{
	// [TEST-BEGIN] @name="BCB_SysReallocMemNoFree" @type="Borland Heap" @line=~3 @sz=32 @falsepositive [TEST-END]
	void* ptr1 = System::SysGetMem(32);

	RELEASE_ASSERT(ptr1 != nullptr);

	// [TEST-BEGIN] @name="BCB_SysReallocMemNoFree" @type="Borland Heap" @line=~3 @sz=64 [TEST-END]
	void* ptr2 = System::SysReallocMem(ptr1, 64);

	RELEASE_ASSERT(ptr2 != nullptr);
}

//
//
//

const TESTCASE_ARRAY testcases[] = {
	// malloc/free
	TC(BCB_MallocFree),
	TC(BCB_MallocNoFree),
	TC(BCB_MallocNoFreeIgnore),
	TC(BCB_ReallocFree),
	TC(BCB_ReallocNoFree),
	//TC(BCB_AlignedMallocFree),
	//TC(BCB_AlignedMallocNoFree),
	//TC(BCB_AlignedReallocFree),
	//TC(BCB_AlignedReallocNoFree),
	// C++ new/delete
	TC(BCB_NewDelete),
	TC(BCB_NewNoDelete),
	TC(BCB_NewNoThrowDelete),
	TC(BCB_NewNoThrowNoDelete),
	TC(BCB_ArrayNewDelete),
	TC(BCB_ArrayNewNoDelete),
	TC(BCB_ArrayNewNoThrowDelete),
	TC(BCB_ArrayNewNoThrowNoDelete),
	// BorlandMM
	TC(BCB_TMemoryManagerAllocFree),
	TC(BCB_TMemoryManagerAllocNoFree),
	TC(BCB_TMemoryManagerReallocFree),
	TC(BCB_TMemoryManagerReallocNoFree),
	TC(BCB_SysAllocMemFree),
	TC(BCB_SysAllocMemNoFree),
	TC(BCB_SysGetMemFree),
	TC(BCB_SysGetMemNoFree),
	TC(BCB_SysReallocMemFree),
	TC(BCB_SysReallocMemNoFree),
	TC_END
};
