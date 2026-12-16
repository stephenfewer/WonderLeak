#include "../Common/pch.h"
// application
#include "hook.h"

// We use the init_seg pragma to ensure our profiler_heap is created as early as possible
// so other staticly initialized variables can correctly allocate during their initilization.
// https://docs.microsoft.com/en-us/cpp/preprocessor/init-seg?view=msvc-160

__pragma(warning(suppress : 4074))
#pragma init_seg(compiler)

HANDLE profiler_heap = HeapCreate(0, 0, 0);

// The goal is to overide the UCRT allocators for this module (WonderLeakHook dll) so 
// we can route all UCRT allocations through profiler_heap and thus these will not 
// be subject to tracing.
//
// * debug builds link with custom _malloc_dbg/_realloc_dbg...
// * we have not overridden the aligned allocators, these seem to leverage malloc so were ok?

// C:\Program Files (x86)\Windows Kits\10\Include\10.0.18362.0\ucrt\corecrt_malloc.h

extern "C" {

	_Check_return_ _Ret_maybenull_ _Post_writable_byte_size_(_Size)
		_ACRTIMP _CRTALLOCATOR _CRT_JIT_INTRINSIC _CRTRESTRICT _CRT_HYBRIDPATCHABLE
		void* __cdecl malloc(
			_In_ _CRT_GUARDOVERFLOW size_t _Size
		)
	{
		DEBUGBREAK_ASSERT(profiler_heap != nullptr);

		if (profiler_heap == NULL) {
			return nullptr;
		}

		return HeapAlloc(profiler_heap, 0, _Size);
	}

	/*#ifdef _DEBUG
		_Check_return_ _Ret_maybenull_ _Post_writable_byte_size_(_Size)
			_ACRTIMP _CRTALLOCATOR void* __cdecl _malloc_dbg(
				_In_       size_t      _Size,
				_In_       int         _BlockUse,
				_In_opt_z_ char const* _FileName,
				_In_       int         _LineNumber
			)
		{
			return malloc(_Size);
		}
	#endif*/

	_Success_(return != 0) _Check_return_ _Ret_maybenull_ _Post_writable_byte_size_(_Size)
		_ACRTIMP _CRTALLOCATOR _CRTRESTRICT _CRT_HYBRIDPATCHABLE
		void* __cdecl realloc(
			_Pre_maybenull_ _Post_invalid_ void* _Block,
			_In_ _CRT_GUARDOVERFLOW        size_t _Size
		)
	{
		DEBUGBREAK_ASSERT(profiler_heap != nullptr);

		if (profiler_heap == NULL) {
			return nullptr;
		}

		if (_Block == nullptr) {
			return malloc(_Size);
		}

		if (_Size == 0)
		{
			HeapFree(profiler_heap, 0, _Block);
			return nullptr;
		}

		return HeapReAlloc(profiler_heap, 0, _Block, _Size);
	}

	/*#ifdef _DEBUG
		_Success_(return != 0) _Check_return_ _Ret_maybenull_ _Post_writable_byte_size_(_Size)
			_ACRTIMP _CRTALLOCATOR void* __cdecl _realloc_dbg(
				_Pre_maybenull_ _Post_invalid_ void* _Block,
				_In_                           size_t      _Size,
				_In_                           int         _BlockUse,
				_In_opt_z_                     char const* _FileName,
				_In_                           int         _LineNumber
			)
		{
			return realloc(_Block, _Size);
		}
	#endif*/

	_Check_return_ _Ret_maybenull_ _Post_writable_byte_size_(_Count* _Size)
		_ACRTIMP _CRT_JIT_INTRINSIC _CRTALLOCATOR _CRTRESTRICT _CRT_HYBRIDPATCHABLE
		void* __cdecl calloc(
			_In_ _CRT_GUARDOVERFLOW size_t _Count,
			_In_ _CRT_GUARDOVERFLOW size_t _Size
		)
	{
		DEBUGBREAK_ASSERT(profiler_heap != nullptr);

		if (profiler_heap == NULL) {
			return nullptr;
		}

		if (_Count != 0 && _Size > _HEAP_MAXREQ / _Count) {
			return nullptr;
		}

		return HeapAlloc(profiler_heap, HEAP_ZERO_MEMORY, _Count * _Size);
	}

	/*#ifdef _DEBUG
		_Check_return_ _Ret_maybenull_ _Post_writable_byte_size_(_Count* _Size)
			_ACRTIMP _CRTALLOCATOR void* __cdecl _calloc_dbg(
				_In_       size_t      _Count,
				_In_       size_t      _Size,
				_In_       int         _BlockUse,
				_In_opt_z_ char const* _FileName,
				_In_       int         _LineNumber
			)
		{
			return calloc(_Count, _Size);
		}
	#endif*/

	// Leave _recalloc_base to the static CRT. Its on-exit table is released
	// through _free_base on the CRT heap, bypassing our public free override.
#ifndef _DEBUG
	// UCRT ships _msize_base and _msize in the same object. Supply the
	// internal query for CRT-owned blocks separately from our public _msize.
	__declspec(noinline) size_t __cdecl _msize_base(void* block) noexcept
	{
		if (!block)
		{
			errno = EINVAL;
			return static_cast<size_t>(-1);
		}

		return HeapSize(reinterpret_cast<HANDLE>(_get_heap_handle()), 0, block);
	}
#endif

	_ACRTIMP _CRT_HYBRIDPATCHABLE
		void __cdecl free(
			_Pre_maybenull_ _Post_invalid_ void* _Block
		)
	{
		DEBUGBREAK_ASSERT(profiler_heap != nullptr);

		if (profiler_heap == NULL || _Block == nullptr) {
			return;
		}

		HeapFree(profiler_heap, 0, _Block);
	}

	/*#ifdef _DEBUG
		_ACRTIMP void __cdecl _free_dbg(
			_Pre_maybenull_ _Post_invalid_ void* _Block,
			_In_                           int   _BlockUse
		)
		{
			free(_Block);
		}
	#endif*/

	_Check_return_
		_ACRTIMP _CRT_HYBRIDPATCHABLE
		size_t __cdecl _msize(
			_Pre_notnull_ void* _Block
		)
	{
		DEBUGBREAK_ASSERT(profiler_heap != nullptr);

		if (profiler_heap == NULL) {
			return 0;
		}

		return HeapSize(profiler_heap, 0, _Block);
	}

	/*#ifdef _DEBUG
		_ACRTIMP size_t __cdecl _msize_dbg(
			_Pre_notnull_ void* _Block,
			_In_          int   _BlockUse
		)
		{
			return _msize(_Block);
		}
	#endif*/

	// C:\Program Files (x86)\Windows Kits\10\Source\10.0.19041.0\ucrt\heap\expand.cpp

	int __cdecl __acrt_errno_from_os_error(unsigned long const oserrno);

	_Check_return_ _Ret_maybenull_ _Post_writable_byte_size_(size)
		void* __cdecl _expand_base(
			_Pre_notnull_ void* block,
			_In_          size_t size
		)
	{
		// Validation section
		if (block == nullptr)
		{
			errno = EINVAL;
			return nullptr;
		}

		if (size > _HEAP_MAXREQ)
		{
			errno = ENOMEM;
			return nullptr;
		}

		DEBUGBREAK_ASSERT(profiler_heap != nullptr);

		auto const old_size = static_cast<size_t>(HeapSize(profiler_heap, 0, block));
		auto const new_size = size == 0 ? 1 : size;

		auto new_block = HeapReAlloc(profiler_heap, HEAP_REALLOC_IN_PLACE_ONLY, block, new_size);
		if (new_block != nullptr)
			return new_block;

		// If a failure to contract was caused by platform limitations, just
		// return the original block.
		if (new_size <= old_size)
		{
			// Check if object allocated on low fragmentation heap.
			//The LFH can only allocate blocks up to 16KB in size.
			if (old_size <= 0x4000)
			{
				LONG heap_type = -1;

				if (!HeapQueryInformation(
					profiler_heap,
					HeapCompatibilityInformation,
					&heap_type,
					sizeof(heap_type),
					nullptr
				)) {
					return block;
				}

				if (heap_type == 2)
					return block;
			}

			// Contraction possible for objects not on the LFH
		}

		errno = __acrt_errno_from_os_error(GetLastError());
		return nullptr;
	}
};

_NODISCARD _Ret_notnull_ _Post_writable_byte_size_(_Size) _VCRT_ALLOCATOR
void* __CRTDECL operator new(
	size_t _Size
	)
{
	DEBUGBREAK_ASSERT(profiler_heap != nullptr);

	if (profiler_heap == NULL) {
		throw std::bad_alloc();
	}

	auto p = HeapAlloc(profiler_heap, 0, _Size);

	if (p == nullptr) {
		throw std::bad_alloc();
	}

	return p;
}

_NODISCARD _Ret_maybenull_ _Success_(return != NULL) _Post_writable_byte_size_(_Size) _VCRT_ALLOCATOR
void* __CRTDECL operator new(
	size_t _Size,
	::std::nothrow_t const&
	) noexcept
{
	DEBUGBREAK_ASSERT(profiler_heap != nullptr);

	if (profiler_heap == NULL) {
		return nullptr;
	}

	return HeapAlloc(profiler_heap, 0, _Size);
}

_NODISCARD _Ret_notnull_ _Post_writable_byte_size_(_Size) _VCRT_ALLOCATOR
void* __CRTDECL operator new[](
	size_t _Size
	)
{
	DEBUGBREAK_ASSERT(profiler_heap != nullptr);

	if (profiler_heap == NULL) {
		throw std::bad_alloc();
	}

	auto p = HeapAlloc(profiler_heap, 0, _Size);

	if (p == nullptr) {
		throw std::bad_alloc();
	}

	return p;
}

_NODISCARD _Ret_maybenull_ _Success_(return != NULL) _Post_writable_byte_size_(_Size) _VCRT_ALLOCATOR
void* __CRTDECL operator new[](
	size_t _Size,
	::std::nothrow_t const&
	) noexcept
{
	DEBUGBREAK_ASSERT(profiler_heap != nullptr);

	if (profiler_heap == NULL) {
		return nullptr;
	}

	return HeapAlloc(profiler_heap, 0, _Size);
}

void __CRTDECL operator delete(
	void* _Block
	) noexcept
{
	DEBUGBREAK_ASSERT(profiler_heap != nullptr);

	if (profiler_heap == NULL || _Block == nullptr) {
		return;
	}

	HeapFree(profiler_heap, 0, _Block);
}

void __CRTDECL operator delete(
	void* _Block,
	::std::nothrow_t const&
	) noexcept
{
	DEBUGBREAK_ASSERT(profiler_heap != nullptr);

	if (profiler_heap == NULL || _Block == nullptr) {
		return;
	}

	HeapFree(profiler_heap, 0, _Block);
}

void __CRTDECL operator delete[](
	void* _Block
	) noexcept
{
	DEBUGBREAK_ASSERT(profiler_heap != nullptr);

	if (profiler_heap == NULL || _Block == nullptr) {
		return;
	}

	HeapFree(profiler_heap, 0, _Block);
}

void __CRTDECL operator delete[](
	void* _Block,
	::std::nothrow_t const&
	) noexcept
{
	DEBUGBREAK_ASSERT(profiler_heap != nullptr);

	if (profiler_heap == NULL || _Block == nullptr) {
		return;
	}

	HeapFree(profiler_heap, 0, _Block);
}

void __CRTDECL operator delete(
	void* _Block,
	size_t _Size
	) noexcept
{
	DEBUGBREAK_ASSERT(profiler_heap != nullptr);

	if (profiler_heap == NULL || _Block == nullptr) {
		return;
	}

	HeapFree(profiler_heap, 0, _Block);
}

void __CRTDECL operator delete[](
	void* _Block,
	size_t _Size
	) noexcept
{
	DEBUGBREAK_ASSERT(profiler_heap != nullptr);

	if (profiler_heap == NULL || _Block == nullptr) {
		return;
	}

	HeapFree(profiler_heap, 0, _Block);
}
