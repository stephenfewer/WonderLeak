#include "../Common/pch.h"
#include "snapshot.h"
#include "hook.h"
#include "trace.h"
#include "../Common/IPCClient.h"
#include "../Common/Util_Base.h"
#include "winternal.h"

#include <tlhelp32.h> // CreateToolhelp32Snapshot

CRITICAL_SECTION snapshot_cs;

bool snapshot_enabled = false;

NTQUERYINFORMATIONTHREAD pNtQueryInformationThread = nullptr;

// Both a queued snapshot and the idle CLR worker have a hook frame for the
// duration of their wait. Retrying until that frame disappears can deadlock.
static SRWLOCK snapshot_wait_lock = SRWLOCK_INIT;
static SnapshotWait* snapshot_waiters = nullptr;

SnapshotWait::SnapshotWait()
{
	AcquireSRWLockExclusive(&snapshot_wait_lock);
	next = snapshot_waiters;
	snapshot_waiters = this;
	ReleaseSRWLockExclusive(&snapshot_wait_lock);
}

SnapshotWait::~SnapshotWait()
{
	AcquireSRWLockExclusive(&snapshot_wait_lock);
	auto link = &snapshot_waiters;
	while (*link != this) {
		link = &(*link)->next;
	}
	*link = next;
	ReleaseSRWLockExclusive(&snapshot_wait_lock);
}

bool SnapshotWait::isWaiting(DWORD _tid)
{
	// A suspended thread may own this lock. Fall back to the stack check.
	if (!TryAcquireSRWLockShared(&snapshot_wait_lock)) {
		return false;
	}
	auto waiter = snapshot_waiters;
	while (waiter != nullptr && waiter->tid != _tid) {
		waiter = waiter->next;
	}
	ReleaseSRWLockShared(&snapshot_wait_lock);
	return waiter != nullptr;
}

class SnapshotLock
{
public:
	SnapshotLock()
	{
		SnapshotWait wait;
		EnterCriticalSection(&snapshot_cs);
	}

	~SnapshotLock() {
		LeaveCriticalSection(&snapshot_cs);
	}
};

bool snapshot_init(void)
{
	do
	{
		InitializeCriticalSection(&snapshot_cs);

		auto ntdll = GetModuleHandleW(L"ntdll.dll");
		if (ntdll == NULL) {
			break;
		}

		// Note: Available in (at least) Windows 7 SP1 and above.
		pNtQueryInformationThread = (NTQUERYINFORMATIONTHREAD)GetProcAddress(ntdll, "NtQueryInformationThread");
		if (pNtQueryInformationThread == nullptr) {
			break;
		}

		snapshot_enabled = true;

	} while (0);

	return snapshot_enabled;
}

bool snapshot_cleanup(void)
{
	if (snapshot_enabled)
	{
		EnterCriticalSection(&snapshot_cs);

		snapshot_enabled = false;

		LeaveCriticalSection(&snapshot_cs);

		DeleteCriticalSection(&snapshot_cs);
	}

	return true;
}

class RAIISuspendThreads
{
public:

	RAIISuspendThreads(void)
	{
		// XXX: how to prevent the race condition where a new thread is created after 
		// we call CreateToolhelp32Snapshot? this new thread(s) would not be suspended.

		this->suspended_tids.reserve(32);

		while (true)
		{
			auto no_thread_in_hook = this->forThreads(
				THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_QUERY_INFORMATION,
				[this](HANDLE _thread_handle)->bool
				{
					// suspend thread, synchronize via a call to GetThreadContext
					// https://devblogs.microsoft.com/oldnewthing/20150205-00/?p=44743

					do
					{
						if (SuspendThread(_thread_handle) == static_cast<DWORD>(-1)) {
							break;
						}

						// Note: We store a TID and not a HANDLE as we dont want the snapshot we create to 
						// list these handles as allocations.
						if (this->suspended_tids.size() == this->suspended_tids.capacity()) {
							this->suspended_tids.reserve(this->suspended_tids.capacity() * 2);
						}

						this->suspended_tids.emplace_back(GetThreadId(_thread_handle));

						CONTEXT ctx = { 0 };

						ctx.ContextFlags = CONTEXT_CONTROL | CONTEXT_INTEGER;

						if (GetThreadContext(_thread_handle, &ctx) == FALSE) {
							break;
						}

						if (SnapshotWait::isWaiting(this->suspended_tids.back())) {
							break;
						}

						THREAD_BASIC_INFORMATION tbi = { 0 };

						if (!NT_SUCCESS(pNtQueryInformationThread(_thread_handle, (THREADINFOCLASS)ThreadBasicInformation, &tbi, sizeof(THREAD_BASIC_INFORMATION), nullptr))) {
							break;
						}

						auto tib = reinterpret_cast<NT_TIB*>(tbi.TebBaseAddress);
						if (tib == nullptr) {
							break;
						}

						if (!trace_IsHookInBackTrace(ctx, tib)) {
							break;
						}

						return false;

					} while (0);

					return true;
				}
			);

			if (no_thread_in_hook) {
				break;
			}

			this->resumeAllThreads();

			this->suspended_tids.clear();

			Sleep(10);
		}

		// Only explicitly idle threads may remain inside the hook.
	}

	~RAIISuspendThreads(void) {
		this->resumeAllThreads();
	}

protected:

	void resumeAllThreads(void)
	{
		for (auto& suspended_tid : this->suspended_tids)
		{
			auto thread_handle = OpenThread(THREAD_SUSPEND_RESUME, FALSE, suspended_tid);
			if (thread_handle != NULL)
			{
				ResumeThread(thread_handle);

				CloseHandle(thread_handle);
			}
		}
	}

	bool forThreads(DWORD _access, std::function<bool(HANDLE)> _callback)
	{
		bool success = true;

		// kernel32!CreateToolhelp32Snapshot is from XP/2003+
		auto snapshot_handle = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, GetCurrentProcessId());
		if (snapshot_handle != INVALID_HANDLE_VALUE)
		{
			THREADENTRY32 te = { 0 };

			te.dwSize = sizeof(THREADENTRY32);

			if (Thread32First(snapshot_handle, &te) != FALSE)
			{
				do
				{
					if (te.th32OwnerProcessID != GetCurrentProcessId()) {
						continue;
					}

					if (te.th32ThreadID == GetCurrentThreadId()) {
						continue;
					}

					auto thread_handle = OpenThread(_access, FALSE, te.th32ThreadID);
					if (thread_handle == NULL) {
						if (GetLastError() == ERROR_INVALID_PARAMETER) {
							continue; // The thread exited since enumeration.
						}
						CONTINUE_ASSERT;
					}

					if (!_callback(thread_handle))
					{
						CloseHandle(thread_handle);
				
						success = false;

						break;
					}
					
					CloseHandle(thread_handle);
		
				} while (Thread32Next(snapshot_handle, &te) != FALSE);
			}

			CloseHandle(snapshot_handle);
		}

		return success;
	}

	std::vector<DWORD> suspended_tids;
};

bool snapshot_generate(const wchar_t* _nameW, uint32_t _tid)
{
	bool success = false;

	if (!snapshot_enabled) {
		return false;
	}

	// Resume the target threads before allowing another snapshot to begin.
	SnapshotLock lock;

	// We must suspend all other threads while we gen the snapshot so that no 
	// allocations/frees occur while we are processing this snapshot.
	RAIISuspendThreads st;

	do
	{
		if (!snapshot_enabled) {
			break;
		}

		// Hold the IPCClient mutex so we serialize the upcoming series or writes from 
		// any other thread that may want to write to the ipc channel at this time.
		auto& mutex = profiler_ipc->get_mutex();

		std::lock_guard<std::recursive_mutex> guard(mutex);

		// Note: This is serialized via backtrace_cs.
		if (!trace_ipc_write(profiler_ipc))
		{
			DEBUGBREAK_PRINT("Error: trace_ipc_write");
			break;
		}

		WonderLeakOpcodeData opdata(WonderLeakOpcode::opSnapshotCreate);

		FILETIME ft = { 0 };

		GetSystemTimeAsFileTime(&ft);

		opdata.data.snapshot_create.timestamp = ((uint64_t)ft.dwHighDateTime << 32) | ft.dwLowDateTime;

		opdata.data.snapshot_create.nameW[0] = 0;

		do
		{
			if (_nameW == nullptr) {
				break;
			}

			if (_nameW[0] == 0) {
				break;
			}

			auto name_sz = wcslen(_nameW);
			if (name_sz == 0) {
				break;
			}

			if (name_sz >= ARRAYSIZE(opdata.data.snapshot_create.nameW)) {
				name_sz = ARRAYSIZE(opdata.data.snapshot_create.nameW) - 1;
			}

			memcpy(&opdata.data.snapshot_create.nameW, _nameW, name_sz * sizeof(wchar_t));

			opdata.data.snapshot_create.nameW[name_sz] = 0;

		} while (0);

		if (!profiler_ipc->wait_write(&opdata, sizeof(WonderLeakOpcodeData)))
		{
			DEBUGBREAK_PRINT("Error: wait_write opSnapshotCreate");
			break;
		}

		if (_tid == SNAPSHOT_TID_CURRENT) {
			_tid = GetCurrentThreadId();
		}

		success = true;

		for (size_t i = 0; profiler_detours[i] != nullptr; i++)
		{
			if (profiler_detours[i]->status != DetourGroupStatus::gsActive) {
				continue;
			}

			if (profiler_detours[i]->leaks_ipc_write == nullptr) {
				continue;
			}

			if (!profiler_detours[i]->leaks_ipc_write(profiler_ipc, _tid))
			{
				success = false;
				break;
			}
		}

		success = success &&
			userheaps_leaks_ipc_write(profiler_ipc, _tid) &&
			userhandles_leaks_ipc_write(profiler_ipc, _tid);

	} while (0);

	return success;
}

// Note: We have an unused void* param so we can call this exported API via CreateRemoteThread().
uint32_t WINAPI snapshot_generate_remote(void* _param)
{
	return snapshot_generate(nullptr, SNAPSHOT_TID_ANY) ? EXITCODE_SUCCESS : EXITCODE_FAILURE;
}
