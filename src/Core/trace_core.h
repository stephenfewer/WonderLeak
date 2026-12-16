#pragma once

#include "../Common/trace_common.h"

class IPCServer;

bool trace_ipc_read_backtrace_map(const std::shared_ptr<IPCServer>& _ipc, uint64_t _map_count,
	BacktraceMap& _bt_map, std::unordered_map<uint32_t, uint32_t>& _remapped);
