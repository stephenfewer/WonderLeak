#pragma once

#include "../Common/IPCClient.h"

template<bool is_refcounted, typename T>
class BasicHandleTrace
{
public:

	BasicHandleTrace(void) = default;

	virtual ~BasicHandleTrace(void) = default;

	BasicHandleTrace(const BasicHandleTrace& _other) = delete; // delete copy constructor.

	BasicHandleTrace& operator=(const BasicHandleTrace& _other) = delete; // delete copy operator.

	BasicHandleTrace(BasicHandleTrace&& _other) = delete; // delete move constructor

	BasicHandleTrace& operator=(BasicHandleTrace&& _other) = delete; // delete move operator

	bool contains(T _key)
	{
		if (this->isSpecialKey(_key)) {
			return false;
		}

		std::lock_guard<std::mutex> guard(this->mutex);

		return (this->handle_map.find(_key) != this->handle_map.end());
	}

	NOINLINE void allocate(T _key, size_t _sz, uint32_t _backtrace_skip, void* _backtrace_lastentry)
	{
		if (this->isSpecialKey(_key)) {
			return;
		}

		TRACE_METADATA meta{};

		trace_metadata_init(&meta, _backtrace_skip, _backtrace_lastentry);

		uint32_t discarded_hash = BACKTRACE_HASH_NONE;
		{
			std::lock_guard<std::mutex> guard(this->mutex);

			auto [it, inserted] = this->handle_map.try_emplace(_key, 1, meta);
			if (inserted || is_refcounted) {
				stats_allocation_allocate(_sz);
			}

			if (!inserted)
			{
				if constexpr (is_refcounted)
				{
					// Windows can reuse the value before the previous close is recorded.
					discarded_hash = it->second.second.hash;
					it->second.second = meta;
					it->second.first++;
				}
				else {
					discarded_hash = meta.hash;
				}
			}
		}

		if (discarded_hash != BACKTRACE_HASH_NONE) {
			trace_backtrace_decrement(discarded_hash);
		}
	}

	bool free(T _key, size_t _sz)
	{
		if (this->isSpecialKey(_key)) {
			return false;
		}

		uint32_t hash = BACKTRACE_HASH_NONE;

		// access the handle_map under the mutex.
		{
			std::lock_guard<std::mutex> guard(this->mutex);

			auto it = this->handle_map.find(_key);

			if (it == this->handle_map.end()) {
				return false;
			}

			if (--it->second.first == 0)
			{
				hash = it->second.second.hash;
				this->handle_map.erase(it);
			}
		}

		trace_backtrace_decrement(hash);
		stats_allocation_free(_sz);

		return true;
	}

	bool ipcWrite(IPCClient* _ipc, uint32_t _tid, std::function<bool(T _key, const TRACE_METADATA& _meta, WonderLeakMemoryLeak& _leak)> _callback)
	{
		std::lock_guard<std::mutex> guard(this->mutex);

		for (auto& pair : this->handle_map)
		{
			if (_tid != SNAPSHOT_TID_ANY && _tid != pair.second.second.tid) {
				continue;
			}

			WonderLeakOpcodeData opdata(WonderLeakOpcode::opMemoryLeakData);

			if (!_callback(pair.first, pair.second.second, opdata.data.memory_leak_data.leak)) {
				return false;
			}

			if (!_ipc->wait_write(&opdata, sizeof(opdata))) {
				return false;
			}
		}

		return true;
	}

protected:

	virtual bool isSpecialKey(T _key) {
		return false;
	}

	std::unordered_map<T, std::pair<size_t, TRACE_METADATA>> handle_map;

	std::mutex mutex;
};
