#include "../Common/pch.h"
#include "hook.h"
#include "trace.h"
#include "ranges.h"
#include "clr.h"
#include "../Common/Hash.h"
#include "../Common/IPCClient.h"
#include "../Common/RecursiveRWSpinLock.h"

#if _WIN64
bool trace_IsHookInBackTrace(CONTEXT& _ctx, const NT_TIB* _tib)
{
	if (ranges_valid_self(_ctx.Rip)) {
		return true;
	}

	ULONG_PTR stack_low = (ULONG_PTR)_tib->StackLimit;

	ULONG_PTR stack_high = (ULONG_PTR)_tib->StackBase;

	__try
	{
		while (true)
		{
			// if the stack pointer is outside of the stack, bail out.
			if ((_ctx.Rsp < stack_low) || (_ctx.Rsp >= stack_high) || (stack_high - _ctx.Rsp < sizeof(uint64_t))) {
				break;
			}

			auto previous_rsp = _ctx.Rsp;
			uint64_t image_base;

			auto function_entry = RtlLookupFunctionEntry(_ctx.Rip, &image_base, nullptr);

			if (function_entry == nullptr)
			{
				_ctx.Rip = *(uint64_t*)_ctx.Rsp;

				_ctx.Rsp += sizeof(uint64_t);
			}
			else
			{
				void* handler_data;

				uint64_t establisher_frame;

				RtlVirtualUnwind(UNW_FLAG_NHANDLER, image_base, _ctx.Rip, function_entry, &_ctx, &handler_data, &establisher_frame, nullptr);
			}

			if (_ctx.Rip == 0 || _ctx.Rsp <= previous_rsp) {
				break;
			}

			if (ranges_valid_self(_ctx.Rip)) {
				return true;
			}
		}
	}
	__except (EXCEPTION_EXECUTE_HANDLER) {
		// swallow! :/	
	}

	return false;
}
#else
bool trace_IsHookInBackTrace(CONTEXT& _ctx, const NT_TIB* _tib)
{
	if (ranges_valid_self(_ctx.Eip)) {
		return true;
	}

	ULONG_PTR frame_pointer = _ctx.Ebp;

	ULONG_PTR stack_low = (ULONG_PTR)_tib->StackLimit;

	ULONG_PTR stack_high = (ULONG_PTR)_tib->StackBase;

	__try
	{
		while (true)
		{
			// if the frame is outside of the stack, bail out.
			if ((frame_pointer < stack_low) || (frame_pointer >= stack_high)) {
				break;
			}

			// we dereference 2 32-bit values below, we must have at least that much space in the frame.
			if ((stack_high - frame_pointer) < (sizeof(uint32_t) * 2)) {
				break;
			}

			auto next_frame_pointer = *((uint32_t*)(frame_pointer + 0));

			auto return_address = *((uint32_t*)(frame_pointer + sizeof(uint32_t)));

			if (return_address == 0) {
				break;
			}

			// if we return into the stack, bail out.
			if ((return_address >= stack_low) && (return_address < stack_high)) {
				break;
			}

			if (ranges_valid_self(return_address)) {
				return true;
			}

			// A self-referencing frame would keep this walk running indefinitely.
			if (next_frame_pointer <= frame_pointer) {
				break;
			}

			frame_pointer = next_frame_pointer;
		}
	}
	__except (EXCEPTION_EXECUTE_HANDLER) {
		// swallow! :/	
	}

	return false;
}
#endif
typedef VOID(WINAPI* GETCURRENTTHREADSTACKLIMITS)(_Out_ PULONG_PTR LowLimit, _Out_ PULONG_PTR HighLimit);

static GETCURRENTTHREADSTACKLIMITS pGetCurrentThreadStackLimits = nullptr;

// On Windows 7/Server 2008 and below we have to implement our own GetCurrentThreadStackLimits()
VOID WINAPI trace_GetCurrentThreadStackLimits(_Out_ PULONG_PTR LowLimit, _Out_ PULONG_PTR HighLimit)
{
	auto tib = reinterpret_cast<NT_TIB*>(NtCurrentTeb());

	*HighLimit = (ULONG_PTR)tib->StackBase;

	*LowLimit = (ULONG_PTR)tib->StackLimit;
}

// We dont want the optimizer to omit frame pointers in functions that will be present in our call stack traces.
BEGIN_NO_FPO

// Note: ntdll!RtlCaptureStackBackTrace is not able to capture stack traces where JIT code frames are present.
//
// Note: We dont want dbghelp!StackWalk64 as it allocates (so we have to handle this
// in our heap hooks) and we must serialize access (so its going to be a perf issue),
// we also dont want to load in dbghelp/imagehlp.

#if _WIN64
size_t WonderLeakCaptureStackBackTraceFastX64(size_t _skip_frames, size_t _capture_frames, bt_ptr_t* _bt_data_ptr, uint32_t& _bt_hash_ptr, uint32_t& _bt_meta_flags)
{
	CONTEXT ctx;

	RtlCaptureContext(&ctx);

	ULONG_PTR stack_low = 0;

	ULONG_PTR stack_high = 0;

	pGetCurrentThreadStackLimits(&stack_low, &stack_high);

	uint32_t hash = 0;

	size_t frame = 0;

	__try
	{
		while (frame < _capture_frames)
		{
			// if the stack pointer is outside of the stack, bail out.
			if ((ctx.Rsp < stack_low) || (ctx.Rsp >= stack_high) || (stack_high - ctx.Rsp < sizeof(uint64_t))) {
				break;
			}

			auto previous_rsp = ctx.Rsp;
			uint64_t image_base;

			auto function_entry = RtlLookupFunctionEntry(ctx.Rip, &image_base, nullptr);

			if (function_entry == nullptr)
			{
				ctx.Rip = *(uint64_t*)ctx.Rsp;

				ctx.Rsp += sizeof(uint64_t);
			}
			else
			{
				void* handler_data;

				uint64_t establisher_frame;

				RtlVirtualUnwind(UNW_FLAG_NHANDLER, image_base, ctx.Rip, function_entry, &ctx, &handler_data, &establisher_frame, nullptr);
			}

			if (ctx.Rip == 0 || ctx.Rsp <= previous_rsp) {
				break;
			}

			// We skip all return addresses in the Hook dll to make our dll opaque.
			if (!ranges_valid_self(ctx.Rip))
			{
				if (_skip_frames == 0)
				{
					if (!ranges_valid_module(ctx.Rip))
					{
						if (!ranges_valid_xmemory(ctx.Rip)) {
							break;
						}

						clr_resolve((void*)ctx.Rip);
					}

					_bt_data_ptr[frame++] = (bt_ptr_t)ctx.Rip;

					hash = FNV_HASH_32(hash, ctx.Rip);
				}
				else
				{
					_skip_frames--;
				}
			}
			else
			{
				_bt_meta_flags |= internal_flag(ctx.Rip);
			}

		} // while (frame < _capture_frames)
	}
	__except (EXCEPTION_EXECUTE_HANDLER) {
		// swallow! :/	
	}

	_bt_hash_ptr = hash;

	return frame;
}
#define StackTraceFast		WonderLeakCaptureStackBackTraceFastX64
#else
	size_t WonderLeakCaptureStackBackTraceFastX86(size_t _skip_frames, size_t _capture_frames, bt_ptr_t* _bt_data_ptr, uint32_t& _bt_hash_ptr, uint32_t& _bt_meta_flags)
{
	ULONG_PTR frame_pointer = 0;

	_asm mov frame_pointer, ebp;

	ULONG_PTR stack_low = 0;

	ULONG_PTR stack_high = 0;

	pGetCurrentThreadStackLimits(&stack_low, &stack_high);

	uint32_t hash = 0;

	size_t frame = 0;

	// as we use SEH on x86, create the __try outside the loop (x64 uses tables based SEH so we dont have the same perf cost).
	__try
	{
		while (frame < _capture_frames)
		{
			// if the frame is outside of the stack, bail out.
			if ((frame_pointer < stack_low) || (frame_pointer >= stack_high)) {
				break;
			}

			// we dereference 2 32-bit values below, we must have at least that much space in the frame.
			if ((stack_high - frame_pointer) < (sizeof(uint32_t) * 2)) {
				break;
			}

			auto next_frame_pointer = *((uint32_t*)(frame_pointer + 0));

			auto return_address = *((uint32_t*)(frame_pointer + sizeof(uint32_t)));

			if (return_address == 0) {
				break;
			}

			// if we return into the stack, bail out.
			if ((return_address >= stack_low) && (return_address < stack_high)) {
				break;
			}

			// We skip all return addresses in the Hook dll to make our dll opaque.
			if (!ranges_valid_self(return_address))
			{
				if (_skip_frames == 0)
				{
					if (!ranges_valid_module(return_address))
					{
						if (!ranges_valid_xmemory(return_address)) {
							break;
						}

						clr_resolve((void*)return_address);
					}

					_bt_data_ptr[frame++] = (bt_ptr_t)return_address;

					hash = FNV_HASH_32(hash, return_address);
				}
				else
				{
					_skip_frames--;
				}
			}
			else
			{
				_bt_meta_flags |= internal_flag(return_address);
			}

			if (next_frame_pointer <= frame_pointer) {
				break;
			}

			frame_pointer = next_frame_pointer;

		} // while (frame < _capture_frames)
	}
	__except (EXCEPTION_EXECUTE_HANDLER) {
		// swallow! :/	
	}

	_bt_hash_ptr = hash;

	return frame;
}
#define StackTraceFast		WonderLeakCaptureStackBackTraceFastX86
#endif

END_NO_FPO

BacktraceMap backtrace_map;

// We choose a spin lock over std::shared_mutex or a WinApi slim reader/writer (SRW) lock.
// As we only require exclusive locking for trace_backtrace_gc and trace_ipc_write we almost
// never end up spinning under general operation.
//
// We have modified folly::RWSpinLock with our own RecursiveRWSpinLock to allow a thread that
// holds the write lock to recursively get the write/read lock. We deadlock if a thread has
// the read lock and recursively tries to get the write lock, but we dont expect this case to 
// ever occur, see below.
folly::RecursiveRWSpinLock backtrace_lock{};

// WRITE: trace_cleanup() and trace_ipc_write() will require the write lock.
//        trace_metadata_init() will try for the write lock if available so if can call trace_backtrace_gc() but this is not required.
// READ: trace_metadata_init() and trace_backtrace_decrement() will require the read lock.
//
// As trace_metadata_init() does not require the WRITE lock to succeed, and we do not expect trace_cleanup() or
// trace_ipc_write() to ever be called when something down the call stack already has the READ lock (Note: lock is
// not recursive), as trace_metadata_init()/trace_backtrace_decrement() cannot call trace_cleanup()/trace_ipc_write().
// we dont need to worry about this causing deadlock.
//
// We may have a situation where we hold the WRITE lock during trace_cleanup()/trace_ipc_write()/trace_backtrace_gc()
// and something allocates (that is not the profiler_heap) so we end up in trace_metadata_init() or something
// frees and we end up in trace_backtrace_decrement() (or reallocated and we end up in both).

volatile uint64_t allocation_id = 0;

// Pinned heap hooks still adjust metadata during static CRT teardown, even
// after the backtrace map and its lock have been destroyed.
static std::atomic<bool> trace_active{ false };

bool trace_init(void)
{
	bool success = false;

	do
	{
		if (profiler_options.backtrace_max > LEAK_BACKTRACE_MAX) {
			profiler_options.backtrace_max = LEAK_BACKTRACE_MAX;
		}

		if (profiler_options.memory_leak_data_maxsz > sizeof(WonderLeakMemoryLeak::data)) {
			profiler_options.memory_leak_data_maxsz = sizeof(WonderLeakMemoryLeak::data);
		}

		auto kernel32 = GetModuleHandleW(L"kernel32.dll");
		if (kernel32 == NULL) {
			BREAK_ASSERT;
		}

		// Minimum OS: Windows 8/Server 2012
		pGetCurrentThreadStackLimits = (GETCURRENTTHREADSTACKLIMITS)GetProcAddress(kernel32, "GetCurrentThreadStackLimits");
		if (pGetCurrentThreadStackLimits == nullptr)
		{
			// On Windows 7/Server 2008 and below we implement our own GetCurrentThreadStackLimits
			pGetCurrentThreadStackLimits = trace_GetCurrentThreadStackLimits;
		}

		trace_active = true;
		success = true;

	} while (0);

	return success;
}

bool trace_cleanup(void)
{
	trace_active = false;

	folly::RecursiveRWSpinLock::WriteHolder lock(backtrace_lock);

	trace_clear_map(backtrace_map);

	return true;
}

// trigger a trace gc when 1MB (2016 entries) of traces with 0 refs are present.
static constexpr LONG gc_threshold = ((1024 * 1024) / TRACE_BACKTRACE_SZ(LEAK_BACKTRACE_MAX));

volatile LONG gc_counter = 0;

static LONG trace_backtrace_gc_count(void)
{
	return InterlockedCompareExchange(&gc_counter, 0, 0);
}

// Note: caller must have the exclusive lock.
void trace_backtrace_gc(void)
{
	if (trace_backtrace_gc_count() == 0) {
		return;
	}

	for (auto it = backtrace_map.begin(); it != backtrace_map.end();)
	{
		if (it->second->refs == 0)
		{
			if (it->second != nullptr) {
				free(it->second);
			}

			backtrace_map.unsafe_erase(it++);

			DEBUGBREAK_ASSERT(trace_backtrace_gc_count() != 0);

			InterlockedDecrement(&gc_counter);
		}
		else {
			++it;
		}
	}

	DEBUGBREAK_ASSERT(trace_backtrace_gc_count() == 0);
}

// We dont want the optimizer to omit frame pointers in functions that will be present in our call stack traces.
BEGIN_NO_FPO

void* trace_metadata_init(void* _p, uint32_t _backtrace_skip, void* _backtrace_lastentry)
{
	if (_p == nullptr) {
		return nullptr;
	}

	DEBUGBREAK_ASSERT(_backtrace_lastentry != nullptr);

	uint32_t bt_hash = BACKTRACE_HASH_NONE;

	uint32_t bt_meta_flags = LEAK_FLAGS_NONE;

	// backtrace_max may be 0 in config to disable backtrace. 
	if (profiler_options.backtrace_max != 0 && trace_active)
	{
		bt_ptr_t bt_data[LEAK_BACKTRACE_MAX];

		size_t bt_count = 1;
		bt_data[0] = (bt_ptr_t)_backtrace_lastentry;

		if (profiler_options.backtrace_max > 1)
		{
			bt_count += StackTraceFast(
				_backtrace_skip,
				profiler_options.backtrace_max - 1,
				&bt_data[1],
				bt_hash,
				bt_meta_flags
			);
		}

		// The allocator is part of the stack, and the only frame at depth one.
		bt_hash = FNV_HASH_32(bt_hash, bt_data[0]);
		if (bt_hash == BACKTRACE_HASH_NONE) {
			bt_hash = UINT32_MAX;
		}

		DEBUGBREAK_ASSERT(bt_count <= LEAK_BACKTRACE_MAX);
		DEBUGBREAK_ASSERT(bt_count <= UINT16_MAX);
		DEBUGBREAK_ASSERT(bt_hash != BACKTRACE_HASH_NONE);

		{
			{
				// we only need shared lock as we are using a map container with concurrent safe find/insert.
				folly::RecursiveRWSpinLock::ReadHolder lock(backtrace_lock);

				for (;;)
				{
					auto existing = trace_find_stack(backtrace_map, bt_hash, bt_data, bt_count);
					if (existing)
					{
						if (InterlockedIncrement(&existing->refs) == 1) {
							InterlockedDecrement(&gc_counter);
						}
						break;
					}

					auto trace = static_cast<TRACE_BACKTRACE*>(malloc(TRACE_BACKTRACE_SZ(bt_count)));
					if (!trace)
					{
						bt_hash = BACKTRACE_HASH_NONE;
						break;
					}

					trace->refs = 1;
					trace->count = static_cast<uint16_t>(bt_count);
					trace->flags = BACKTRACE_FLAGS_NONE;
					memcpy(trace->backtrace, bt_data, sizeof(bt_ptr_t) * bt_count);

					if (backtrace_map.insert(std::make_pair(bt_hash, trace)).second) {
						break;
					}

					// A concurrent insertion claimed the key. Compare its frames
					// before deciding whether to reuse it or continue probing.
					free(trace);
				}

			} // scope the destruction of the ReadHolder to here.

			if (trace_backtrace_gc_count() >= gc_threshold)
			{
				// We use try_lock() rather than use folly::RecursiveRWSpinLock::WriteHolder, as
				// we may have a situation where we are in trace_backtrace_decrement which
				// will hold read lock and it allocates and we end up here in trace_metadata_init()
				// and we cant get write lock. We can fail gracefully as we dont have to perform 
				// trace_backtrace_gc() now, it can be done another time when we are able to hold 
				// the write lock.

				if (backtrace_lock.try_lock()) 
				{
					trace_backtrace_gc();

					backtrace_lock.unlock();
				}
			}
		}

	} // if (profiler_options.backtrace_max != 0)

	auto p_meta = static_cast<TRACE_METADATA*>(_p);

	p_meta->cookie_begin = LEAK_METADATA_COOKIE_BEGIN;

	p_meta->flags = bt_meta_flags;

	p_meta->aid = InterlockedIncrement(&allocation_id);

	p_meta->tid = GetCurrentThreadId();

	p_meta->hash = bt_hash;

	p_meta->unused = 0;

	p_meta->cookie_end = LEAK_METADATA_COOKIE_END;

	return ((uint8_t*)p_meta) + sizeof(TRACE_METADATA);
}

END_NO_FPO

void trace_backtrace_decrement(uint32_t _bt_hash)
{
	if (_bt_hash == BACKTRACE_HASH_NONE || !trace_active) {
		return;
	}

	folly::RecursiveRWSpinLock::ReadHolder lock(backtrace_lock);

	if (!backtrace_map.empty())
	{
		// Scope the iterator 'it' so it destructs before we loose the lock to gaurentee we do this under the lock.
		const auto it = backtrace_map.find(_bt_hash);

		// Note: we may not find the bt_data (see winheap realloc).
		if (it != backtrace_map.end())
		{
			if (it->second->refs != 0)
			{
				if (InterlockedDecrement(&it->second->refs) == 0)
				{
					// We delay free ~2000 traces, this avoids requiring the exclusive lock here and
					// excessive calls to free, all of which impact performance. Furthermore, we get an 
					// opportunity to ref a trace which has 0 refs but had not been gc'd yet, this avoids
					// malloc/memcpy in trace_metadata_init which is a perf win.
					InterlockedIncrement(&gc_counter);
				}
			}
		}
	}
}

bool trace_ipc_write_backtrace_map(IPCClient* _ipc, BacktraceMap* _bt_map)
{
	if (_ipc == nullptr || _bt_map == nullptr) {
		return false;
	}

	for (auto& pair : *_bt_map)
	{
		DEBUGBREAK_ASSERT(pair.second->count != 0);
		DEBUGBREAK_ASSERT(pair.second->refs != 0);

		TRACE_BACKTRACE_INFO bt_info = { 0 };

		bt_info.hash = pair.first;
		bt_info.count = pair.second->count;

		if (!_ipc->wait_write(&bt_info, sizeof(bt_info))) {
			return false;
		}

		auto bt_sz = TRACE_BACKTRACE_SZ((size_t)bt_info.count);

		if (!_ipc->wait_write(pair.second, bt_sz)) {
			return false;
		}
	}

	return true;
}

bool trace_ipc_write(IPCClient* _ipc)
{
	if (_ipc == nullptr) {
		return false;
	}

	bool success = false;

	folly::RecursiveRWSpinLock::WriteHolder lock(backtrace_lock);

	do
	{
		// gc the map so we have no entries with 0 refs.
		trace_backtrace_gc();

		// we may have no backtrace if user disables genning backtraces.
		if (backtrace_map.empty())
		{
			success = true;
			break;
		}

		WonderLeakOpcodeData opdata(WonderLeakOpcode::opBackTraceData);

		opdata.data.backtrace_data.map_count = static_cast<uint64_t>(backtrace_map.size());

		if (!_ipc->wait_write(&opdata, sizeof(opdata))) {
			break;
		}

		if (!trace_ipc_write_backtrace_map(_ipc, &backtrace_map)) {
			break;
		}

		success = true;

	} while (0);

	return success;
}

void trace_capture_data(WonderLeakMemoryLeak& _leak, void* _ptr, size_t _sz)
{
	if (profiler_options.memory_leak_data_maxsz != 0 && _ptr != nullptr)
	{
		_leak.data_sz = min(_sz, profiler_options.memory_leak_data_maxsz);

		if (_leak.data_sz != 0)
		{
			DEBUGBREAK_ASSERT(_leak.data_sz <= sizeof(WonderLeakOpcodeData::data.memory_leak_data.leak.data));

			// We may attempt to read from unmapped memory (old stack, decommited heap) or
			// protected memory (PAGE_NOACCESS or similar) so we might AV.
			__try
			{
				memcpy(
					&_leak.data,
					_ptr,
					static_cast<size_t>(_leak.data_sz)
				);
			}
			__except (EXCEPTION_EXECUTE_HANDLER)
			{
				_leak.data_sz = 0;
			}
		}
	}
	else
	{
		_leak.data_sz = 0;
	}
}
