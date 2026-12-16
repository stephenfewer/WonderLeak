#include "pch.h"
#include "trace_common.h"

TRACE_BACKTRACE* trace_find_stack(const BacktraceMap& _map, uint32_t& _hash, const bt_ptr_t* _frames, size_t _count)
{
	// A 32-bit hash is a lookup hint. Distinct stacks can share it, notably
	// when addresses on x64 differ only in their upper 32 bits.
	for (;;)
	{
		const auto it = _map.find(_hash);
		if (it == _map.end()) {
			return nullptr;
		}

		auto trace = it->second;
		if (trace->count == _count && memcmp(trace->backtrace, _frames, sizeof(bt_ptr_t) * _count) == 0) {
			return trace;
		}

		if (++_hash == BACKTRACE_HASH_NONE) {
			++_hash;
		}
	}
}

void trace_clear_map(BacktraceMap& _bt_map)
{
	std::for_each(_bt_map.begin(), _bt_map.end(), [](auto& pair)->void {

		DEBUGBREAK_ASSERT(pair.second != nullptr);

		free(pair.second);

		pair.second = nullptr;
		}
	);

	_bt_map.clear();
}
