#include "../Common/pch.h"
// application
#include "hook.h"
#include "trace.h"
#include "disassemble.h"
#include "api.h"
#include "../Common/IPCClient.h"

// We dont want the optimizer to omit frame pointers in functions that will be present in our call stack traces.
BEGIN_NO_FPO

/*
// http://www.illmatics.com/Understanding_the_LFH.pdf
WonderLeakHook64.dll!Hook_RtlAllocateHeap
ntdll.dll!RtlpAllocateUserBlockFromHeap
ntdll.dll!RtlpAllocateUserBlock
ntdll.dll!RtlpLowFragHeapAllocFromContext
ntdll.dll!RtlpAllocateHeapInternal
WonderLeakHook64.dll!Hook_RtlAllocateHeap
*/
#define HEAP_LFH_USERBLOCK_FLAG			0x00800000

/*
//
// ntdll!RtlCreateHeap
//

DF_DETOUR(VOID*, WINAPI, RtlCreateHeap, (ULONG flags, VOID* heap_base, SIZE_T reserve_size, SIZE_T commit_size, VOID* lock, VOID* parameters))
{
	return Thunk_RtlCreateHeap(flags, heap_base, reserve_size, commit_size, lock, parameters);
}

//
// ntdll!RtlDestroyHeap
//

DF_DETOUR(NTSTATUS, WINAPI, RtlDestroyHeap, (_In_ HANDLE heap))
{
	return Thunk_RtlDestroyHeap(heap);
}*/

//
// ntdll!RtlProtectHeap
//

// We just forward the caller, but we need Thunk_RtlProtectHeap to help us gen a snapshot later.
DF_DETOUR(NTSTATUS, WINAPI, RtlProtectHeap, (_In_ HANDLE heap, _In_ BOOL protect))
{
	return Thunk_RtlProtectHeap(heap, protect);
}

//
// ntdll!RtlSetUserFlagsHeap
// 

DF_DETOUR(BOOL, WINAPI, RtlSetUserFlagsHeap, (_In_ HANDLE heap, _In_ DWORD flags, _In_ VOID* p, _In_ DWORD flags_reset, _In_ DWORD flags_set))
{
	if ((heap == profiler_heap) ||
		(p == nullptr)
		) {
		return Thunk_RtlSetUserFlagsHeap(heap, flags, p, flags_reset, flags_set);
	}

	// we dont expect these flags
	DEBUGBREAK_ASSERT((flags & HEAP_LFH_USERBLOCK_FLAG) != HEAP_LFH_USERBLOCK_FLAG);

	auto p_meta = PTR2TRACE(p);

	if (!IS_TRACE_BACKTRACE(p_meta))
	{
		DEBUGBREAK_ASSERT(!IS_TRACE_CORRUPTED(p_meta));

		return Thunk_RtlSetUserFlagsHeap(heap, flags, p, flags_reset, flags_set);
	}

	// if this fires RtlSetUserFlagsHeap is being called on a freed chunk
	DEBUGBREAK_ASSERT((p_meta->flags & LEAK_FLAGS_FREED) != LEAK_FLAGS_FREED);

	return Thunk_RtlSetUserFlagsHeap(heap, flags, p_meta, flags_reset, flags_set);
}

//
// ntdll!RtlSetUserValueHeap
// 

DF_DETOUR(BOOL, WINAPI, RtlSetUserValueHeap, (_In_ HANDLE heap, _In_ DWORD flags, _In_ VOID* p, _In_ VOID* user_value))
{
	if ((heap == profiler_heap) ||
		(p == nullptr)
		) {
		return Thunk_RtlSetUserValueHeap(heap, flags, p, user_value);
	}

	// we dont expect these flags
	DEBUGBREAK_ASSERT((flags & HEAP_LFH_USERBLOCK_FLAG) != HEAP_LFH_USERBLOCK_FLAG);

	auto p_meta = PTR2TRACE(p);

	if (!IS_TRACE_BACKTRACE(p_meta))
	{
		DEBUGBREAK_ASSERT(!IS_TRACE_CORRUPTED(p_meta));

		return Thunk_RtlSetUserValueHeap(heap, flags, p, user_value);
	}

	// if this fires RtlSetUserValueHeap is being called on a freed chunk
	DEBUGBREAK_ASSERT((p_meta->flags & LEAK_FLAGS_FREED) != LEAK_FLAGS_FREED);

	return Thunk_RtlSetUserValueHeap(heap, flags, p_meta, user_value);
}

//
// ntdll!RtlGetUserInfoHeap
// 

DF_DETOUR(BOOL, WINAPI, RtlGetUserInfoHeap, (_In_ HANDLE heap, _In_ DWORD flags, _In_ VOID* p, _Out_ VOID** user_value, _Out_ DWORD* user_flags))
{
	if ((heap == profiler_heap) ||
		(p == nullptr)
		) {
		return Thunk_RtlGetUserInfoHeap(heap, flags, p, user_value, user_flags);
	}

	// we dont expect these flags
	DEBUGBREAK_ASSERT((flags & HEAP_LFH_USERBLOCK_FLAG) != HEAP_LFH_USERBLOCK_FLAG);

	auto p_meta = PTR2TRACE(p);

	if (!IS_TRACE_BACKTRACE(p_meta))
	{
		DEBUGBREAK_ASSERT(!IS_TRACE_CORRUPTED(p_meta));

		return Thunk_RtlGetUserInfoHeap(heap, flags, p, user_value, user_flags);
	}

	// if this fires RtlGetUserInfoHeap is being called on a freed chunk
	DEBUGBREAK_ASSERT((p_meta->flags & LEAK_FLAGS_FREED) != LEAK_FLAGS_FREED);

	return Thunk_RtlGetUserInfoHeap(heap, flags, p_meta, user_value, user_flags);
}

//
// ntdll!RtlWalkHeap
//

#define RTL_PROCESS_HEAP_ENTRY_BUSY		0x0001

typedef struct _RTL_PROCESS_HEAP_ENTRY
{
	PVOID lpData;
	ULONG_PTR cbData; // <---- kernelbase!HeapWalk uses PROCESS_HEAP_ENTRY and cdData is a DWORD.
	BYTE cbOverhead;
	BYTE iRegionIndex;
	WORD wFlags;
	union {
		struct {
			HANDLE hMem;
			DWORD dwReserved[3];
		} Block;
		struct {
			DWORD dwCommittedSize;
			DWORD dwUnCommittedSize;
			LPVOID lpFirstBlock;
			LPVOID lpLastBlock;
		} Region;
	} DUMMYUNIONNAME;
} RTL_PROCESS_HEAP_ENTRY;

DF_DETOUR(NTSTATUS, WINAPI, RtlWalkHeap, (_In_ HANDLE heap, _Inout_ RTL_PROCESS_HEAP_ENTRY* entry))
{
	if (heap == profiler_heap) {
		return Thunk_RtlWalkHeap(heap, entry);
	}

	// for subsequent calls to RtlWalkHeap, readjust the lpData and cbData back to the origional value.
	if (entry->lpData != nullptr && (entry->wFlags & RTL_PROCESS_HEAP_ENTRY_BUSY) == RTL_PROCESS_HEAP_ENTRY_BUSY)
	{
		auto p_meta = PTR2TRACE(entry->lpData);

		if (IS_TRACE_BACKTRACE(p_meta))
		{
			DEBUGBREAK_ASSERT((p_meta->flags & LEAK_FLAGS_FREED) != LEAK_FLAGS_FREED);

			entry->lpData = PTR2TRACE(entry->lpData);

			entry->cbData += sizeof(TRACE_METADATA);
		}
		else
		{
			DEBUGBREAK_ASSERT(!IS_TRACE_CORRUPTED(p_meta));
		}
	}

	auto result = Thunk_RtlWalkHeap(heap, entry);

	if (NT_SUCCESS(result) && (entry->wFlags & RTL_PROCESS_HEAP_ENTRY_BUSY) == RTL_PROCESS_HEAP_ENTRY_BUSY)
	{
		auto p_meta = (TRACE_METADATA*)entry->lpData;
		if (p_meta != nullptr)
		{
			if (!IS_TRACE_BACKTRACE(p_meta))
			{
				DEBUGBREAK_ASSERT(!IS_TRACE_CORRUPTED(p_meta));

				return result;
			}

			// a PROCESS_HEAP_ENTRY_BUSY chunk should not be flaged as freed.
			DEBUGBREAK_ASSERT((p_meta->flags & LEAK_FLAGS_FREED) != LEAK_FLAGS_FREED);

			DEBUGBREAK_ASSERT(entry->cbData >= sizeof(TRACE_METADATA));

			entry->lpData = TRACE2PTR(entry->lpData);

			entry->cbData -= sizeof(TRACE_METADATA);
		}
	}

	return result;
}

//
// ntdll!RtlValidateHeap
//

DF_DETOUR(BOOL, WINAPI, RtlValidateHeap, (_In_ HANDLE heap, _In_ DWORD flags, _In_opt_ const VOID* p))
{
	if ((heap == profiler_heap) ||
		(p == nullptr) ||
		((flags & HEAP_LFH_USERBLOCK_FLAG) == HEAP_LFH_USERBLOCK_FLAG)
		) {
		return Thunk_RtlValidateHeap(heap, flags, p);
	}

	auto p_meta = PTR2TRACE(p);

	if (!IS_TRACE_BACKTRACE(p_meta))
	{
		DEBUGBREAK_ASSERT(!IS_TRACE_CORRUPTED(p_meta));

		return Thunk_RtlValidateHeap(heap, flags, p);
	}

	// if this fires HeapValidate is being called on a freed chunk
	DEBUGBREAK_ASSERT((p_meta->flags & LEAK_FLAGS_FREED) != LEAK_FLAGS_FREED);

	return Thunk_RtlValidateHeap(heap, flags, p_meta);
}

//
// ntdll!RtlSizeHeap
//

DF_DETOUR(SIZE_T, WINAPI, RtlSizeHeap, (_In_ HANDLE heap, _In_ DWORD flags, _In_ const VOID* p))
{
	return WonderLeak_RtlSizeHeap(heap, flags, p);
}

NOINLINE SIZE_T WINAPI WonderLeak_RtlSizeHeap(_In_ HANDLE heap, _In_ DWORD flags, _In_ const VOID* p)
{
	if ((heap == profiler_heap) ||
		(p == nullptr) ||
		// we dont expect this flag (from internal user block allocations), but handle it just in case.
		((flags & HEAP_LFH_USERBLOCK_FLAG) == HEAP_LFH_USERBLOCK_FLAG)
		) {
		return Thunk_RtlSizeHeap(heap, flags, p);
	}

	auto p_meta = PTR2TRACE(p);

	if (!IS_TRACE_BACKTRACE(p_meta))
	{
		DEBUGBREAK_ASSERT(!IS_TRACE_CORRUPTED(p_meta));

		return Thunk_RtlSizeHeap(heap, flags, p);
	}

	// if this fires HeapSize is being called on a freed chunk
	DEBUGBREAK_ASSERT((p_meta->flags & LEAK_FLAGS_FREED) != LEAK_FLAGS_FREED);

	DEBUGBREAK_ASSERT(Thunk_RtlValidateHeap(heap, flags, p_meta) != FALSE);

	auto sz = Thunk_RtlSizeHeap(heap, flags, p_meta);
	if (sz == (SIZE_T)-1) {
		return (SIZE_T)-1;
	}

	DEBUGBREAK_ASSERT(sz >= sizeof(TRACE_METADATA));

	return sz - sizeof(TRACE_METADATA);
}

//
// ntdll!RtlFreeHeap
//

DF_DETOUR(BOOL, WINAPI, RtlFreeHeap, (_Inout_ HANDLE heap, _In_ DWORD flags, __drv_freesMem(Mem) _Frees_ptr_opt_ VOID* p))
{
	return WonderLeak_RtlFreeHeap(heap, flags, p);
}

NOINLINE BOOL WINAPI WonderLeak_RtlFreeHeap(_Inout_ HANDLE heap, _In_ DWORD flags, __drv_freesMem(Mem) _Frees_ptr_opt_ VOID* p)
{
	if ((heap == profiler_heap) ||
		(p == nullptr) ||
		((flags & HEAP_LFH_USERBLOCK_FLAG) == HEAP_LFH_USERBLOCK_FLAG)
		)
	{
		DEBUGBREAK_ASSERT((p == nullptr) || (IS_TRACE_BACKTRACE((TRACE_METADATA*)p) == false));

		DEBUGBREAK_ASSERT(Thunk_RtlValidateHeap(heap, flags, p) != FALSE);

		return Thunk_RtlFreeHeap(heap, flags, p);
	}

	auto p_meta = PTR2TRACE(p);

	if (!IS_TRACE_BACKTRACE(p_meta))
	{
		DEBUGBREAK_ASSERT(!IS_TRACE_CORRUPTED(p_meta));

		DEBUGBREAK_ASSERT(Thunk_RtlValidateHeap(heap, flags, p) != FALSE);

		return Thunk_RtlFreeHeap(heap, flags, p);
	}

	// if this fires we probably have a double free issue
	DEBUGBREAK_ASSERT((p_meta->flags & LEAK_FLAGS_FREED) != LEAK_FLAGS_FREED);

	trace_backtrace_decrement(p_meta->hash);

	p = p_meta;

	DEBUGBREAK_ASSERT(Thunk_RtlValidateHeap(heap, flags, p) != FALSE);

	auto sz = Thunk_RtlSizeHeap(heap, flags, p);

	DEBUGBREAK_ASSERT(sz >= sizeof(TRACE_METADATA));

	p_meta->flags |= LEAK_FLAGS_FREED;

	auto success = Thunk_RtlFreeHeap(heap, flags, p);

	if (success != FALSE)
	{
		if (sz != (SIZE_T)-1) {
			stats_allocation_free(sz - sizeof(TRACE_METADATA));
		}
	}

	// XXX: If RtlFreeHeap fails, do we clear LEAK_FLAGS_FREED: p_meta->flags &= ~LEAK_FLAGS_FREED
	DEBUGBREAK_ASSERT(success != FALSE);

	return success;
}

//
// ntdll!RtlAllocateHeap
//

DF_DETOUR(VOID*, WINAPI, RtlAllocateHeap, (HANDLE hHeap, DWORD dwFlags, SIZE_T dwBytes))
{
	return WonderLeak_RtlAllocateHeap(hHeap, dwFlags, dwBytes, 0, Orig_RtlAllocateHeap);
}

NOINLINE VOID* WINAPI WonderLeak_RtlAllocateHeap(HANDLE heap, DWORD flags, SIZE_T sz, uint32_t _backtrace_skip, void* _backtrace_lastentry)
{
	// Let the native heap reject an unrepresentable request with its usual
	// failure semantics, including heaps configured to raise exceptions.
	if (sz > SIZE_MAX - sizeof(TRACE_METADATA)) {
		return Thunk_RtlAllocateHeap(heap, flags, sz);
	}

	if ((heap == profiler_heap) ||
		// The LFH will pass this flag to allocate a user block to service small allocations,
		// we must not alter its alignment, so return the allocation with no tracing (we
		// do trace the small allocations that come from this user block later though).
		((flags & HEAP_LFH_USERBLOCK_FLAG) == HEAP_LFH_USERBLOCK_FLAG)
		)
	{
		auto res = Thunk_RtlAllocateHeap(heap, flags, sz);

		DEBUGBREAK_ASSERT(Thunk_RtlValidateHeap(heap, flags, res) != FALSE);

		return res;
	}

	auto p = Thunk_RtlAllocateHeap(heap, flags, sz + sizeof(TRACE_METADATA));

	DEBUGBREAK_ASSERT(Thunk_RtlValidateHeap(heap, flags, p) != FALSE);

	p = trace_metadata_init(p, _backtrace_skip, _backtrace_lastentry);

	if (p != nullptr) {
		stats_allocation_allocate(sz);
	}

	return p;
}

//
// ntdll!RtlReAllocateHeap
//

DF_DETOUR(VOID*, WINAPI, RtlReAllocateHeap, (_Inout_ HANDLE hHeap, _In_ DWORD dwFlags, _Frees_ptr_opt_ VOID* lpMem, _In_ SIZE_T dwBytes))
{
	return WonderLeak_RtlReAllocateHeap(hHeap, dwFlags, lpMem, dwBytes, 0, Orig_RtlReAllocateHeap);
}

NOINLINE VOID* WINAPI WonderLeak_RtlReAllocateHeap(HANDLE heap, DWORD flags, _Frees_ptr_opt_ VOID* p, SIZE_T sz, uint32_t _backtrace_skip, void* _backtrace_lastentry)
{
	if ((heap == profiler_heap) ||
		(p == nullptr) ||
		((flags & HEAP_LFH_USERBLOCK_FLAG) == HEAP_LFH_USERBLOCK_FLAG)
		)
	{
		DEBUGBREAK_ASSERT((p == nullptr) || (IS_TRACE_BACKTRACE((TRACE_METADATA*)p) == false));

		auto res = Thunk_RtlReAllocateHeap(heap, flags, p, sz);

		DEBUGBREAK_ASSERT(Thunk_RtlValidateHeap(heap, flags, res) != FALSE);

		return res;
	}

	auto p_meta = PTR2TRACE(p);

	if (!IS_TRACE_BACKTRACE(p_meta))
	{
		DEBUGBREAK_ASSERT(!IS_TRACE_CORRUPTED(p_meta));

		// XXX: alternatively, allocate with our hook allocator, copy orig content, free with orig free.
		auto res = Thunk_RtlReAllocateHeap(heap, flags, p, sz);

		DEBUGBREAK_ASSERT(Thunk_RtlValidateHeap(heap, flags, res) != FALSE);

		return res;
	}

	// if this fires HeapReAlloc is being called on a freed chunk
	DEBUGBREAK_ASSERT((p_meta->flags & LEAK_FLAGS_FREED) != LEAK_FLAGS_FREED);

	if (sz > SIZE_MAX - sizeof(TRACE_METADATA)) {
		return Thunk_RtlReAllocateHeap(heap, flags, p_meta, sz);
	}

	DEBUGBREAK_ASSERT(Thunk_RtlValidateHeap(heap, flags, p_meta) != FALSE);

	auto orig_sz_less_meta = Thunk_RtlSizeHeap(heap, flags, p_meta);
	if (orig_sz_less_meta == (SIZE_T)-1) {
		return nullptr;
	}

	orig_sz_less_meta -= sizeof(TRACE_METADATA);

	// If we call into Thunk_RtlReAllocateHeap it may free the origional block if it cannot
	// be resized in place, we would then get a call to Hook_RtlFreeHeap to free the origional
	// block, we would need to detect p==p_meta in this case. However we would then see a call to
	// Hool_RtlAllocateHeap fo rthe new reallocated block, and sz would already include the expected
	// sizeof(TRACE_METADATA), we would need a mechanism to avoid adding a TRACE_METADATA to the newly 
	// allocated block, as out Hook_RtlReAllocateHeap will do this. Previously we were poassing in a 
	// flag to Thunk_RtlReAllocateHeap, which we then test for in Hook_RtlFreeHeap/Hool_RtlAllocateHeap,
	// however we cannot reuse flags like this as other code (notable LocalReAlloc/GlobalReAlloc) make
	// use of the flags we were trying to reuse.
	// The best solution is to implement reallocation ourself like we do below.
	if ((flags & HEAP_REALLOC_IN_PLACE_ONLY) == HEAP_REALLOC_IN_PLACE_ONLY)
	{
		auto orig_backtrace_hash = p_meta->hash;

		// "If this value is specified and the block cannot be resized without moving,
		// the function fails, leaving the original memory block unchanged."
		// We therefor dont need to handle p_meta being passed to our Hook_RtlFreeHeap
		p = Thunk_RtlReAllocateHeap(
			heap,
			flags,
			p_meta,
			sz + sizeof(TRACE_METADATA)
		);

		DEBUGBREAK_ASSERT(p == nullptr || p == p_meta);

		if (p != nullptr)
		{
			DEBUGBREAK_ASSERT(Thunk_RtlValidateHeap(heap, flags, p) != FALSE);

			p = trace_metadata_init(p, _backtrace_skip, _backtrace_lastentry);

			trace_backtrace_decrement(orig_backtrace_hash);

			stats_allocation_free(orig_sz_less_meta);
		}
	}
	else
	{
		auto p_realloced = Thunk_RtlAllocateHeap(heap, flags, sz + sizeof(TRACE_METADATA));
		if (p_realloced != nullptr)
		{
			DEBUGBREAK_ASSERT(p_realloced != p);

			DEBUGBREAK_ASSERT(Thunk_RtlValidateHeap(heap, flags, p_realloced) != FALSE);

			p_realloced = trace_metadata_init(p_realloced, _backtrace_skip, _backtrace_lastentry);

			// Thunk_RtlAllocateHeap already honored HEAP_ZERO_MEMORY for any new bytes.
			memcpy(p_realloced, p, min(orig_sz_less_meta, sz));

			VOID* orig_user_value = nullptr;
			DWORD orig_user_flags = 0;

			// we must copy over any user value/flags form the old block the the reallocated block.
			if (Thunk_RtlGetUserInfoHeap(heap, flags, p_meta, &orig_user_value, &orig_user_flags) != FALSE)
			{
				if (orig_user_value != nullptr) {
					Thunk_RtlSetUserValueHeap(heap, flags, PTR2TRACE(p_realloced), orig_user_value);
				}

				if (orig_user_flags != 0) {
					Thunk_RtlSetUserFlagsHeap(heap, flags, PTR2TRACE(p_realloced), 0, orig_user_flags);
				}
			}

			// call our hooked RtlFreeHeap so we update the stats, poision memory and decrement the backtrace ref count as expected.
			auto free_res = Hook_RtlFreeHeap(heap, 0, p);

			DEBUGBREAK_ASSERT(free_res != FALSE);

			(void)free_res;
		}

		p = p_realloced;
	}

	if (p != nullptr)
	{
		stats_allocation_allocate(sz);

		p_meta = PTR2TRACE(p);

		DEBUGBREAK_ASSERT(IS_TRACE_BACKTRACE(p_meta));

		p_meta->flags |= LEAK_FLAGS_REALLOCATED;
	}

	return p;
}

//
// ntdll!NtdllpFreeStringRoutine
//
// On Windows 10, RtlFreeAnsiString will call RtlFreeHeap to free this Buffer, and we hook this
// so can handle p_meta if its present. On Windows 7/8, RtlFreeAnsiString ends up calling RtlpFreeHeap
// (the private internal function) and can cause a critical heap failure as the AnsiString->Buffer may 
// not point to the start of the allocation but our hook is never called so we cannot adjust.
// Note: ntdll!RtlFreeUnicodeString and ntdll!RtlFreeAnsiString are the same function.

DF_DETOUR(VOID, __cdecl, NtdllpFreeStringRoutine, (_In_ VOID* _ptr))
{
	if (_ptr == nullptr) {
		return;
	}

	auto p_meta = PTR2TRACE(_ptr);

	if (IS_TRACE_BACKTRACE(p_meta)) {
		_ptr = (PCHAR)p_meta;
	}

	Thunk_NtdllpFreeStringRoutine(_ptr);
}

void* Resolve_NtdllpFreeStringRoutine(void* _RtlFreeUnicodeString)
{
	void* pNtdllpFreeStringRoutine = nullptr;

	// disassemble forward from ntdll!RtlFreeUnicodeString and look for the first "call ptr [label]"
	// if found take the value at label

	disassemble_flow_forward(
		_RtlFreeUnicodeString,
		[&pNtdllpFreeStringRoutine](const ud_t& _ud)->int
		{
			if (_ud.mnemonic != UD_Icall) {
				return DISASSEMBLE_CALLBACK_CONTINUE;
			}

			if (_ud.operand[0].type != UD_OP_MEM) {
				return DISASSEMBLE_CALLBACK_CONTINUE;
			}
#ifdef _WIN64
			if (_ud.operand[0].base != UD_R_RIP) {
				return DISASSEMBLE_CALLBACK_CONTINUE;
			}

			auto pRtlFreeStringRoutine = (uintptr_t*)(_ud.pc + SIGN_EXTEND64(_ud.operand[0].lval.uqword, _ud.operand[0].offset));
#else
			auto pRtlFreeStringRoutine = (uintptr_t*)(_ud.operand[0].lval.udword);
#endif
			pNtdllpFreeStringRoutine = (void*)*pRtlFreeStringRoutine;

			return DISASSEMBLE_CALLBACK_STOP_AND_FINISH;
		}
	);

	return pNtdllpFreeStringRoutine;
}

END_NO_FPO

bool WonderLeak_HeapLeaksIPCWrite(IPCClient* _ipc, uint32_t _tid, HANDLE _heap, WonderLeakLeakType _leak_type)
{
	// assume true unless ipc fails.
	bool success = true;

	do
	{
		if (_ipc == nullptr) {
			BREAK_ASSERT;
		}

		if (_heap == NULL) {
			BREAK_ASSERT;
		}

		MEMORY_BASIC_INFORMATION mbi = { 0 };

		if (VirtualQuery(_heap, &mbi, sizeof(mbi)) == 0) {
			BREAK_ASSERT;
		}

		// If the heap is no longer read/writable (maybe via RtlProtectHeap) we either
		// use RtlProtectHeap to make it read/writable or if we cant we skip it to avoid
		// genning an access violation (seen profiling chrome.exe).
		if (!(mbi.Protect & PAGE_READWRITE) && !(mbi.Protect & PAGE_EXECUTE_READWRITE))
		{
			if (Thunk_RtlProtectHeap == nullptr) {
				BREAK_ASSERT;
			}

			if (!NT_SUCCESS(Thunk_RtlProtectHeap(_heap, FALSE))) {
				BREAK_ASSERT;
			}
		}

		if (!HeapLock(_heap)) {
			BREAK_ASSERT;
		}

		// Note: We use RtlWalkHeap so the entry.lpData will point to p_meta unlike
		// kernelbase!WalkHeap which (due to our hook) will adjust the entry.lpData pointer.

		RTL_PROCESS_HEAP_ENTRY entry = { 0 };

		while (NT_SUCCESS(Thunk_RtlWalkHeap(_heap, &entry)) && success)
		{
			do
			{
				if ((entry.wFlags & RTL_PROCESS_HEAP_ENTRY_BUSY) != RTL_PROCESS_HEAP_ENTRY_BUSY) {
					break;
				}

				if (entry.cbData < sizeof(TRACE_METADATA))
				{
					// XXX: presumably an untracked tiny allocation. handle same as below.
					break;
				}

				auto p_meta = (TRACE_METADATA*)entry.lpData;

				if (!IS_TRACE_BACKTRACE(p_meta))
				{
					DEBUGBREAK_ASSERT(!IS_TRACE_CORRUPTED(p_meta));

					// XXX: could be an untracked allocation from a heap which was created before we attached our hooks
					break;
				}

				//if ((p_meta->flags & LEAK_FLAGS_FREED) == LEAK_FLAGS_FREED)
				//{
				//	debug_printf("LEAK_FLAGS_FREED p_meta->hash=0x%08X\n", p_meta->hash);
				//}

				// we expect all other threads to be suspended, so if this fires, maybe a thread is still
				// running and has freed this block while we are processing it.
				DEBUGBREAK_ASSERT((p_meta->flags & LEAK_FLAGS_FREED) != LEAK_FLAGS_FREED);

				if ((_tid != SNAPSHOT_TID_ANY) && (_tid != p_meta->tid)) {
					break;
				}

				WonderLeakOpcodeData opdata(WonderLeakOpcode::opMemoryLeakData);

				opdata.data.memory_leak_data.leak.type = _leak_type;
				opdata.data.memory_leak_data.leak.flags = p_meta->flags;
				opdata.data.memory_leak_data.leak.heap = (decltype(WonderLeakMemoryLeak::heap))_heap;
				opdata.data.memory_leak_data.leak.value = (decltype(WonderLeakMemoryLeak::value))TRACE2PTR(entry.lpData);
				opdata.data.memory_leak_data.leak.sz = entry.cbData - sizeof(TRACE_METADATA);
				opdata.data.memory_leak_data.leak.tid = p_meta->tid;
				opdata.data.memory_leak_data.leak.aid = p_meta->aid;
				opdata.data.memory_leak_data.leak.hash = p_meta->hash;

				trace_capture_data(
					opdata.data.memory_leak_data.leak,
					(void*)opdata.data.memory_leak_data.leak.value,
					(size_t)opdata.data.memory_leak_data.leak.sz
				);

				if (!_ipc->wait_write(&opdata, sizeof(opdata)))
				{
					success = false;
					break;
				}

			} while (0);
		}

		if (HeapUnlock(_heap) == FALSE) {
			BREAK_ASSERT;
		}

		// if we unprotected the heap, restore the protection.
		if (!(mbi.Protect & PAGE_READWRITE) && !(mbi.Protect & PAGE_EXECUTE_READWRITE))
		{
			if (Thunk_RtlProtectHeap != nullptr) {
				Thunk_RtlProtectHeap(_heap, TRUE);
			}
		}

	} while (0);

	return success;
}

bool winheap_leaks_ipc_write(IPCClient* _ipc, uint32_t _tid)
{
	bool success = false;

	do
	{
		if (_ipc == nullptr) {
			BREAK_ASSERT;
		}

		size_t handle_count = GetProcessHeaps(0, nullptr);
		if (handle_count == 0) {
			BREAK_ASSERT;
		}

		auto heaps = new (std::nothrow) HANDLE[handle_count];
		if (heaps == nullptr) {
			BREAK_ASSERT;
		}

		if (GetProcessHeaps((DWORD)handle_count, heaps) != handle_count)
		{
			delete[] heaps;

			BREAK_ASSERT;
		}

		success = true;

		for (size_t i = 0; i < handle_count; i++)
		{
			if (heaps[i] == profiler_heap) {
				continue;
			}

			if (heaps[i] == borland_heap) {
				continue;
			}

			if (userheaps_is_handle(heaps[i])) {
				continue;
			}

			if (!WonderLeak_HeapLeaksIPCWrite(_ipc, _tid, heaps[i], WonderLeakLeakType::ltWindowsHeap))
			{
				success = false;
				break;
			}
		}

		delete[] heaps;

	} while (0);

	return success;
}

// Note: We DF_FLAGS_PIN all entries as if we modify the windows heap, when the process terminated
// if may pass a traced pointer to something like HeapValidate or HeapFree so our hooks must remain
// for this to work correctly.
static DetourFunctions winheap_detour_functions[] = {
	//DF_DLLEXPORT(L"ntdll.dll", RtlCreateHeap, DF_FLAGS_PIN),
	//DF_DLLEXPORT(L"ntdll.dll", RtlDestroyHeap, DF_FLAGS_PIN),
	// These are optional if the host supports them, we must hook them to ensure
	// expected behavior, but the are optional as we dont rely on them ourself.
	DF_DLLEXPORT(L"ntdll.dll", RtlProtectHeap, DF_FLAGS_OPTIONAL | DF_FLAGS_PIN),
	DF_DLLEXPORT(L"ntdll.dll", RtlSetUserFlagsHeap, DF_FLAGS_OPTIONAL | DF_FLAGS_PIN),
	DF_DLLEXPORT(L"ntdll.dll", RtlSetUserValueHeap, DF_FLAGS_OPTIONAL | DF_FLAGS_PIN),
	DF_DLLEXPORT(L"ntdll.dll", RtlGetUserInfoHeap, DF_FLAGS_OPTIONAL | DF_FLAGS_PIN),
	DF_DLLEXPORT(L"ntdll.dll", RtlWalkHeap, DF_FLAGS_OPTIONAL | DF_FLAGS_PIN),
	DF_DLLEXPORT(L"ntdll.dll", RtlValidateHeap, DF_FLAGS_OPTIONAL | DF_FLAGS_PIN),
	DF_DLLEXPORT(L"ntdll.dll", RtlSizeHeap, DF_FLAGS_OPTIONAL | DF_FLAGS_PIN),
	// These are required for the profiler to track heap allocations, both for the winheap and 3rd party heaps (ie. borland).
	DF_DLLEXPORT(L"ntdll.dll", RtlFreeHeap, DF_FLAGS_PIN),
	DF_DLLEXPORT(L"ntdll.dll", RtlAllocateHeap, DF_FLAGS_PIN),
	DF_DLLEXPORT(L"ntdll.dll", RtlReAllocateHeap, DF_FLAGS_PIN),
	// On Win7/8 we need to modify ntdll!NtdllpFreeStringRoutine
	DF_DLLEXPORT2_CALLBACK(L"ntdll.dll", "RtlFreeUnicodeString", NtdllpFreeStringRoutine, DF_FLAGS_OPTIONAL | DF_FLAGS_PIN | DF_FLAGS_FILTER_BELOW_WIN10, [](void* _ptr)->void* {return Resolve_NtdllpFreeStringRoutine(_ptr); }),
	DF_END
};

DetourGroup winheap_detour_group = {
	WonderLeakLeakType::ltWindowsHeap,
	nullptr,
	nullptr,
	winheap_leaks_ipc_write,
	winheap_detour_functions,
	DetourGroupStatus::gsInactive
};

/*

These are all the Rtl*Heap functions exported by ntdll.dll

RtlAllocateHeap                - Hooked - allocate a chunk.
RtlCompactHeap                 - n/a    - coalesces free blocks.
RtlCreateHeap                  - n/a    - create a new heap.
RtlCreateTagHeap               - n/a    - create a 'tag' whichs is a flag bit that can be passed to allocate/... and is associated with a string tag name/sub name.
RtlDestroyHeap                 - n/a    - destroy a heap.
RtlDetectHeapLeaks             - n/a    - windows suport for leak detection.
RtlDisownModuleHeapAllocation  - n/a    - doesnt do anything on my win10 2104 build.
RtlEnumProcessHeaps            - n/a    - performs a callback fo revery heap.
RtlFlushHeaps                  - n/a    - for every heap, optionally compacts it and flushes it.
RtlFreeHeap                    - Hooked - free a chunk.
RtlGetProcessHeaps             - n/a    - retrieves all the heap handles in the process.
RtlGetUserInfoHeap             - Hooked - get the user value/flags from a heap entry.
RtlHeapTrkInitialize           - n/a    - support for heap debugging/leak detection
RtlLockHeap                    - n/a    - lock heap for serialized access.
RtlMultipleAllocateHeap        - n/a    - allocate N times in a loop, calls RtlAllocateHeap which we hook.
RtlMultipleFreeHeap            - n/a    - frees N times in a loop, calls RtlFreeHeap which we hook.
RtlProtectHeap                 - Hooked - set all heap memory as either read/write or read only.
RtlQueryHeapInformation        - n/a    - query some heap info (eg. HeapInformationClass=0 is LFH enabled, but 2 (query extended info), 4 (query tags) and 5 (serialise stack traces) class exist also).
RtlQueryProcessHeapInformation - n/a    - debug suport for getting a processes heap info.
RtlQueryTagHeap                - n/a    - query info about allocs from a given tag. (Note: is a tagged allocation is traces, the queried metadata will include teh additional meta header size).
RtlReAllocateHeap              - Hooked - reallocate a chunk.
RtlSetHeapInformation          - n/a    - set some heap info (eg. enabled LFH).
RtlSetUserFlagsHeap            - Hooked - changes the flags for a heap entry
RtlSetUserValueHeap            - Hooked - associates  a value for a heap entry, used by kernelbase!GlobalAlloc.
RtlSizeHeap                    - Hooked - get an allocated chunk size.
RtlUnlockHeap                  - n/a    - unlock a locked heap.
RtlValidateHeap                - Hooked - validate teh internals of a heap and optionally an given chunk.
RtlValidateProcessHeaps        - n/a    - validate all heaps in process, it calls RtlValidateHeap which we hook.
RtlWalkHeap                    - Hooked - iterate over every allocation in the heap.
RtlZeroHeap                    - n/a    - zeros all free allocations in a heap.
*/
