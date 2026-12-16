#pragma once

#include "../Common/trace_common.h"

extern "C" volatile uint64_t allocation_id;

class IPCClient;

bool trace_IsHookInBackTrace(CONTEXT& _ctx, const NT_TIB* _tib);

bool trace_init(void);

bool trace_cleanup(void);

void* trace_metadata_init(void* _p, uint32_t _backtrace_skip, void* _backtrace_lastentry);

void trace_backtrace_decrement(uint32_t _backtrace_hash);

bool trace_ipc_write_backtrace_map(IPCClient* _ipc, BacktraceMap* _bt_map);

bool trace_ipc_write(IPCClient* _ipc);

void trace_capture_data(WonderLeakMemoryLeak& _leak, void* _ptr, size_t _sz);