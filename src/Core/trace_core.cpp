#include "../Common/pch.h"

#include "trace_core.h"
#include "../Common/Hash.h"
#include "../Common/IPCServer.h"

bool trace_ipc_read_backtrace_map(const std::shared_ptr<IPCServer>& _ipc, uint64_t _map_count,
	BacktraceMap& _bt_map, std::unordered_map<uint32_t, uint32_t>& _remapped)
{
	if (_ipc == nullptr) {
		return false;
	}

	if (_map_count == 0 || _map_count > (4ULL * 1024ULL * 1024ULL)) {
		return false;
	}

	_remapped.clear();
	alignas(TRACE_BACKTRACE) uint8_t buffer[TRACE_BACKTRACE_SZ(LEAK_BACKTRACE_MAX)];
	for (decltype(_map_count) i = 0; i < _map_count; i++)
	{
		TRACE_BACKTRACE_INFO bt_info = { 0 };

		if (!_ipc->wait_read(&bt_info, sizeof(bt_info))) {
			return false;
		}

		if (bt_info.count == 0 ||
			bt_info.count > LEAK_BACKTRACE_MAX ||
			bt_info.hash == BACKTRACE_HASH_NONE) {
			return false;
		}

		auto bt_sz = TRACE_BACKTRACE_SZ((size_t)bt_info.count);

		if (!_ipc->wait_read(buffer, bt_sz)) {
			return false;
		}

		const auto trace = reinterpret_cast<const TRACE_BACKTRACE*>(buffer);
		if (trace->refs == 0 ||
			trace->count != bt_info.count ||
			(trace->flags & ~(BACKTRACE_FLAGS_EXTERNAL | BACKTRACE_FLAGS_IGNORE)) != 0)
		{
			return false;
		}

		// Start at the original hash, even if the hook probed past a collision.
		// After GC a different stack can reuse a key, or the same stack can
		// move back into an earlier slot. Session keys must survive both.
		uint32_t hash = 0;
		for (size_t frame = 1; frame < trace->count; ++frame) {
			hash = FNV_HASH_32(hash, trace->backtrace[frame]);
		}
		hash = FNV_HASH_32(hash, trace->backtrace[0]);
		if (hash == BACKTRACE_HASH_NONE) {
			hash = UINT32_MAX;
		}
		if (!trace_find_stack(_bt_map, hash, trace->backtrace, trace->count))
		{
			std::unique_ptr<TRACE_BACKTRACE, decltype(&free)> copy(
				static_cast<TRACE_BACKTRACE*>(malloc(bt_sz)), &free);
			if (!copy) {
				return false;
			}
			memcpy(copy.get(), buffer, bt_sz);
			if (!_bt_map.emplace(hash, copy.get()).second) {
				return false;
			}
			copy.release();
		}

		if (hash != bt_info.hash) {
			_remapped.emplace(bt_info.hash, hash);
		}
	}

	return true;
}

