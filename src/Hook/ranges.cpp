#include "../Common/pch.h"
#include "ranges.h"
#include "detours.h"
#include "notification.h"

// We want to identify when we walk into garbage data, due to compiler optimizations.
// To do this we maintain a bitmask table of what we identify as valid ranges of memory.
// 
// x64: We have a bitmap for 128TB of memory (the max user mode addressable memory) 
// divided into 1MB ranges, with a bit per range, stored in a uint32_t array.
// This gives us 16,777,216 bytes (16 MB) (4,194,304 uint32_t items) for each bitmap.
//
// x86: We have a bitmap for 4GB of memory (the max user mode addressable memory,
// accounting for large address aware on x64) divided into 1MB ranges, 
// with a bit per range, stored in a uint32_t array.
// This gives us 512 bytes (128 uint32_t items) for each bitmap.

#ifdef _WIN64
static constexpr size_t address_space_sz = 1024 * 1024 * 128;
static constexpr size_t address_space_max = 0x7FFFFFFFFFFF;
static constexpr DWORD btimap_allocation_type = MEM_RESERVE;
static constexpr DWORD btimap_allocation_protect = PAGE_NOACCESS;
#else
static constexpr size_t address_space_sz = 1024 * 4;
static constexpr size_t address_space_max = 0xFFFFFFFF; // Note: On x86 its 3GB if large address aware, on x64 wow64 its 4GB if large address aware.
static constexpr DWORD btimap_allocation_type = MEM_RESERVE | MEM_COMMIT;
static constexpr DWORD btimap_allocation_protect = PAGE_READWRITE;
#endif

static constexpr size_t range_bitmap_sz = address_space_sz / 8;

#ifdef _WIN64
static_assert((range_bitmap_sz / sizeof(LONG)) == 4194304, "we expect 4194304 elements in a range bitmap (x64)");
#else
static_assert((range_bitmap_sz / sizeof(LONG)) == 128, "we expect 128 elements in a range bitmap (x86)");
#endif

static volatile LONG* ranges_module_bitmap = nullptr;
static volatile LONG* ranges_xmemory_bitmap = nullptr;

static_assert(sizeof(LONG) == (32 / 8), "we expect a 32 bit long.");

#ifdef _WIN64
int ranges_filter_exception_x64(EXCEPTION_POINTERS* _exception)
{
	do
	{
		if (_exception->ExceptionRecord->ExceptionCode != EXCEPTION_ACCESS_VIOLATION) {
			break;
		}

		if ((_exception->ExceptionRecord->ExceptionFlags & EXCEPTION_NONCONTINUABLE) == EXCEPTION_NONCONTINUABLE) {
			break;
		}

		if (_exception->ExceptionRecord->NumberParameters != 2) {
			break;
		}

		auto address = (uintptr_t)_exception->ExceptionRecord->ExceptionInformation[1];

		if ((address < (uintptr_t)ranges_module_bitmap) || (address >= ((uintptr_t)ranges_module_bitmap + range_bitmap_sz)))
		{
			if ((address < (uintptr_t)ranges_xmemory_bitmap) || (address >= ((uintptr_t)ranges_xmemory_bitmap + range_bitmap_sz))) {
				break;
			}
		}

		if (VirtualAlloc((void*)(address & ~(PAGE_SIZE - 1)), PAGE_SIZE, MEM_COMMIT, PAGE_READWRITE) == nullptr) {
			break;
		}

		return EXCEPTION_CONTINUE_EXECUTION;

	} while (0);

	return EXCEPTION_CONTINUE_SEARCH;
}
#endif

inline bool ranges_valid(volatile LONG* _bitmap, uintptr_t _va)
{
	if (_bitmap == nullptr) {
		return true;
	}

	if (_va > address_space_max) {
		return false;
	}

	// right shift by 20 to get the remaining megabytes (12 bits in the 32 bit address, 27 bits in the 64 bit address).
	auto range_1mb = _va >> 20;

	// the low 5 bits give us the bit in the range array's uint32_t.
	auto range_32bit_index = 1 << (range_1mb & 31);

	// right shift the index by 5 as we used those low 5 bits above.
	// (7 bits remain in the 32 bit address, 22 bits remain in the 64 bit address).
	auto range_1mb_index = range_1mb >> 5;

#ifdef _WIN64
	__try
	{
#endif
		// A load for testing the bit does not modify memory so we dont need synchronization.
		return ((_bitmap[range_1mb_index] & range_32bit_index) != 0);
#ifdef _WIN64
	}
	__except (ranges_filter_exception_x64(GetExceptionInformation())) {
		// nothing to do.
	}

	return false;
#endif
}

// XXX: We have to be carefully of clearing bits, as our ranges use a 1MB granularity
// but windows will use a PAGE_SIZE granularity, we may end up clearing a bit for a
// page, but other pages in teh 1MB range will now be cleared.
/*inline void ranges_clear(volatile LONG* _bitmap, uintptr_t _va, size_t _sz)
{
	if (_bitmap == nullptr) {
		return;
	}

#ifdef _WIN64
	__try
	{
#endif
		for (auto base = (_va & ~((1024 * 1024) - 1)), limit = _va + _sz; base < limit; base += (1024 * 1024))
		{
			auto range_1mb_index = base >> 25;

			auto range_32bit_mask = ~(1 << ((base >> 20) & 31));

			while (true)
			{
				auto range_32bit_value_old = _bitmap[range_1mb_index];

				auto range_32bit_value_new = range_32bit_value_old & range_32bit_mask;

				if (InterlockedCompareExchange(&_bitmap[range_1mb_index], range_32bit_value_new, range_32bit_value_old) == range_32bit_value_old) {
					break;
				}
			}
		}
#ifdef _WIN64
	}
	__except (ranges_filter_exception_x64(GetExceptionInformation())) {
		// nothing to do.
	}
#endif
}*/

inline void ranges_set(volatile LONG* _bitmap, uintptr_t _va, size_t _sz)
{
	if (_bitmap == nullptr || _sz == 0 || _va > address_space_max) {
		return;
	}

	// Walk by range number so advancing past the last megabyte on x86 cannot
	// wrap a byte address back to zero.
	auto last = (_va + min(_sz - 1, address_space_max - _va)) >> 20;

#ifdef _WIN64
	__try
	{
#endif
		for (auto range = _va >> 20; range <= last; range++) {
			InterlockedOr(&_bitmap[range >> 5], 1 << (range & 31));
		}
#ifdef _WIN64
	}
	__except (ranges_filter_exception_x64(GetExceptionInformation())) {
		// nothing to do.
	}
#endif
}

void ranges_dll_load_callback(const wchar_t* _name, void* _base, size_t _length)
{
	ranges_set_module(
		(uintptr_t)_base,
		_length
	);
}

uintptr_t ranges_self_base = 0;
uintptr_t ranges_self_limit = 0;

bool ranges_init(void)
{
	bool success = false;

	do
	{
		ranges_module_bitmap = (decltype(ranges_module_bitmap))VirtualAlloc(nullptr, range_bitmap_sz, btimap_allocation_type, btimap_allocation_protect);
		if (ranges_module_bitmap == nullptr) {
			break;
		}

		ranges_xmemory_bitmap = (decltype(ranges_xmemory_bitmap))VirtualAlloc(nullptr, range_bitmap_sz, btimap_allocation_type, btimap_allocation_protect);
		if (ranges_xmemory_bitmap == nullptr) {
			break;
		}

		if (!notification_add_dll_load_callback(ranges_dll_load_callback)) {
			break;
		}

		for (HMODULE module_base = NULL; (module_base = DetourEnumerateModules(module_base)) != NULL;) {
			ranges_set_module(module_base);
		}

		HMODULE handle_self = NULL;

		if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCWSTR)&ranges_init, &handle_self) == FALSE) {
			break;
		}

		auto size_self = DetourGetModuleSize(handle_self);
		if (size_self == 0) {
			break;
		}

		ranges_self_base = (uintptr_t)handle_self;
		ranges_self_limit = (uintptr_t)handle_self + size_self;

		success = true;

	} while (0);

	return success;
}

bool ranges_cleanup(void)
{
	bool success = false;

	do
	{
		if (!notification_remove_dll_load_callback(ranges_dll_load_callback)) {
			break;
		}
		if (ranges_xmemory_bitmap != nullptr)
		{
			if (VirtualFree((void*)ranges_xmemory_bitmap, 0, MEM_RELEASE) == FALSE) {
				DEBUGBREAK_ASSERT(0);
			}

			ranges_xmemory_bitmap = nullptr;
		}

		if (ranges_module_bitmap != nullptr)
		{
			if (VirtualFree((void*)ranges_module_bitmap, 0, MEM_RELEASE) == FALSE) {
				DEBUGBREAK_ASSERT(0);
			}

			ranges_module_bitmap = nullptr;
		}

		success = true;

	} while (0);

	return success;
}

bool ranges_valid_self(uintptr_t _va)
{
	return (_va >= ranges_self_base) && (_va < ranges_self_limit);
}

bool ranges_valid_module(uintptr_t _va)
{
	return ranges_valid(ranges_module_bitmap, _va);
}

bool ranges_valid_xmemory(uintptr_t _va)
{
	return ranges_valid(ranges_xmemory_bitmap, _va);
}

/*void ranges_clear_module(uintptr_t _base, size_t _sz)
{
	ranges_clear(ranges_module_bitmap, _base, _sz);
}

void ranges_clear_xmemory(uintptr_t _base, size_t _sz)
{
	ranges_clear(ranges_xmemory_bitmap, _base, _sz);
}*/

void ranges_set_xmemory(uintptr_t _base, size_t _sz)
{
	ranges_set(ranges_xmemory_bitmap, _base, _sz);
}

void ranges_set_module(uintptr_t _base, size_t _sz)
{
	ranges_set(ranges_module_bitmap, _base, _sz);
}

void ranges_set_module(HMODULE _module_base)
{
	do
	{
		if (_module_base == nullptr) {
			break;
		}

		auto dos_header = (IMAGE_DOS_HEADER*)_module_base;

		if (dos_header->e_magic != IMAGE_DOS_SIGNATURE) {
			break;
		}

		auto nt_headers = (IMAGE_NT_HEADERS*)(((uintptr_t)_module_base) + dos_header->e_lfanew);
		if (nt_headers->Signature != IMAGE_NT_SIGNATURE) {
			break;
		}

		if (nt_headers->OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR_MAGIC) {
			break;
		}

		ranges_set_module((uintptr_t)_module_base, nt_headers->OptionalHeader.SizeOfImage);

	} while (0);
}
