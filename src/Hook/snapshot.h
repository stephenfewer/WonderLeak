#pragma once

// Only mark waits that hold no profiler resources needed for a snapshot.
class SnapshotWait
{
public:
	SnapshotWait();
	~SnapshotWait();
	SnapshotWait(const SnapshotWait&) = delete;
	SnapshotWait& operator=(const SnapshotWait&) = delete;

	static bool isWaiting(DWORD _tid);

private:
	DWORD tid = GetCurrentThreadId();
	SnapshotWait* next = nullptr;
};

bool snapshot_init(void);

bool snapshot_cleanup(void);

bool snapshot_generate(const wchar_t* _nameW, uint32_t _tid);

uint32_t WINAPI snapshot_generate_remote(void* _param);
