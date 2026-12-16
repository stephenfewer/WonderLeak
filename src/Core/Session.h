#pragma once

#include <atomic>

#include "../Hook/trace.h"
#include "Snapshot.h"
#include "Symbols.h"
#include "ModuleInfo.h"
#include "../Common/Util.h"
#include "../Common/Range.h"

#ifdef _DEBUG
#define SESSION_DEBUG_OPTIONS
#endif

#ifdef SESSION_DEBUG_OPTIONS
typedef struct _SessionDebugOptions
{
	bool debug_target;

	bool gen_many_allocations;

	size_t gen_many_allocations_count;

	_SessionDebugOptions(void)
	{
		this->debug_target = false;
		this->gen_many_allocations = false;
#ifdef _DEBUG
		this->gen_many_allocations_count = 2000;
#else
		this->gen_many_allocations_count = 20000;
#endif
	}

} SessionDebugOptions;
#endif

// We must always pass this environment variable to WonderLeakHook for our WinHeap hooking to work as expected.
// OANOCACHE=1 prevents the Ole Automation allocator from caching freed strings, instead calling HeapFree
#define DEFAULT_SESSION_ENV		"" WONDERLEAK_ENV "=1;_NO_DEBUG_HEAP=1;OANOCACHE=1;"

enum class SessionFileFormat { json, msgpack };

enum class LogLevel { status, error, verbose };

typedef void (*loger)(LogLevel _level, std::string& _text);

class IPCServer;
class Symbols;

class ModuleInfo;

enum class SessionJobType { sjNone = 0, sjSnapshot, sjSnapshotThenTerminate };

enum class ProfilingState { psNone = 0, psProfiling, psBuilding, psReady };

struct SessionJob
{
	SessionJobType type;
	DWORD tid;

	SessionJob(void)
	{
		this->type = SessionJobType::sjNone;
		this->tid = 0;
	}

	explicit SessionJob(SessionJobType _type)
	{
		this->type = _type;
		this->tid = 0;
	}

	SessionJob(const SessionJob& _other) = default; // default copy constructor.

	SessionJob& operator=(const SessionJob& _other) = default; // default copy operator.

	SessionJob(SessionJob&& _other) = default; // default move constructor

	SessionJob& operator=(SessionJob&& _other) = default; // default move operator
};

class Session
{
public:
	Session(std::string _target_exe, std::string _command_line, std::string _current_dir, std::string _enviroment, WonderLeakConfigOptions& _options, std::function<void(LogLevel, std::string&)> _log_callback);

	Session(void);

	~Session(void);

	Session(const Session& _other) = delete; // delete copy constructor (backtrace_map contains pointers that may not be copied, and we shouldnt copy stats_lock).

	Session& operator=(const Session& _other) = delete; // delete copy operator (see above).

	Session(Session&& _other) = default; // default move constructor

	Session& operator=(Session&& _other) = default; // default move operator

	bool operator==(const Session& _other) const;

	bool operator!=(const Session& _other) const;

#ifdef SESSION_DEBUG_OPTIONS
	void setDebugOptions(SessionDebugOptions& _value);
#endif

	bool start(std::function<void(void)> _onstart, std::function<void(void)> _onfinish);

	void stopAndWait(bool _snapshot);

	void wait(void);

	void snapshot(void);

	bool hasJobs(void);

	bool isDirty(void);

	void setDirty(void);

	bool isState(ProfilingState _state);

	bool isEmpty(void);

	void clear(void);

	DWORD getTargetPID(void);

	DWORD getTargetExitCode(void);

	std::string getTargetName(void);

	const std::string* getThreadName(DWORD _tid);

	void setThreadName(DWORD _tid, const std::string& _name);

	std::string getLeakTypeName(WonderLeakLeakType _leak_type);

	std::vector<ModuleInfo*>& getModuleVector(void);

	ModuleInfo* getModule(uint64_t _va, ModuleInfo* _modinfo_hint);

	std::vector<std::shared_ptr<Snapshot>>& getSnapshots(void);

	std::shared_ptr<Snapshot> getSnapshot(size_t _idx);

	size_t getSnapshot1BasedIndex(const std::string& _name);

	size_t countSnapshots(void);

	WonderLeakStats& getWonderLeakStats(void);

	TRACE_BACKTRACE* getBacktrace(uint32_t _backtrace_hash);

	bool profilingThread(std::function<void(void)> _onstart, std::function<void(void)> _onfinish);

	bool ipcThread(void);

	std::string getSessionFile(void);

	bool updateDynamicBuildingStats(WonderLeakStat& _building_stats);

	bool updateDynamicWonderLeakStats(const double& _mac_timestamp, Util::ScrollingBuffer& _mac_count, Util::ScrollingBuffer& _mac_sz);

	bool save(std::string& _session_file, SessionFileFormat _format);

	static std::shared_ptr<Session> load(const std::string& _session_file, const std::atomic<bool>& _abort);

	static constexpr uint64_t maximumSessionFileSize(void) {
		return 512ULL * 1024ULL * 1024ULL;
	}

	void build(void);

	size_t compare(std::shared_ptr<Snapshot> _snapshotA, std::shared_ptr<Snapshot> _snapshotB);

	bool destroy(std::shared_ptr<Snapshot> _snapshot);

	inline std::mutex& mutex(void) {
		return this->dynamic.mutex;
	}

	void addBuildingCancelEvent(HANDLE _event);

	void removeBuildingCancelEvent(HANDLE _event);

	void signalBuildingCancelEvents(void);

	const char* getSymbolTypeName(Symbols* _symbols);

	bool getSymbol(Symbols* _symbols, uint64_t _va, const std::string*& _orig_symname, const std::string*& _demangled_symname, uint64_t& _addend);

	bool getSymbolSrcLine(Symbols* _symbols, uint64_t _va, const std::string*& _logical_src_file, const std::string*& _physical_src_file, uint32_t& _lineno);

	bool getCallStackSymbolValue(uint64_t _backtrace_va, ModuleInfo* _modinfo, const std::string*& _symname, uint64_t& _adden, bool _demangled=true);

	std::string getCallStackValue(int _id, uint64_t _backtrace_va, ModuleInfo* _modinfo);

protected:

	void log(LogLevel _level, const char* fmt, ...);

	bool addJobLocked(SessionJobType _type);

	void terminateLocked(void);

	bool validateLoadedData(void) const;
	
	void setState(ProfilingState _state);

	struct
	{
		std::mutex mutex;

		std::mutex join_mutex;

		bool stop_requested = false;

		std::vector<ModuleInfo*> module_vec; // Note: raw ModuleInfo* owned by this->module_map.

		std::function<void(LogLevel, std::string&)> log_callback;

		std::shared_ptr<IPCServer> ipc;

		std::string session_file;

		std::vector<SessionJob> session_jobs;

		std::list<HANDLE> building_cancel_events;

		std::thread profiling_thread;

		std::thread ipc_thread;

		HANDLE target_process = NULL;

		WonderLeakStat building_stats;

		ProfilingState state = ProfilingState::psNone;

		WonderLeakConfigOptions options;

		std::atomic<bool> running = false;

		std::atomic<bool> building = false;

		bool loaded = false;

		std::atomic<bool> dirty = false;

#ifdef SESSION_DEBUG_OPTIONS
		SessionDebugOptions debug_options;
#endif
	} dynamic;

	// Note: anything we add below must be included in Session::operator==()

	std::string target_exe;

	std::string command_line;

	std::string current_dir;

	std::string enviroment;

	DWORD target_pid;

	DWORD target_exitcode;

	WonderLeakStats stats;

	std::map<Range, ModuleInfo> module_map;

	BacktraceMap backtrace_map;

	std::vector<std::shared_ptr<Snapshot>> snapshots;

	std::map<DWORD, std::string> thread_name_map;

	std::map<WonderLeakLeakType, std::string> userleaktypes_map;

	std::shared_ptr<Symbols> internal_symbols; 

#if defined(WONDERLEAK_CORE)
	// Note: we dont serialize anything from dynamic which is either used during profiling or can be regenned at any time.
	NLOHMANN_DEFINE_TYPE_INTRUSIVE(Session, target_exe, command_line, current_dir, enviroment, target_pid, target_exitcode, stats, module_map, backtrace_map, snapshots, thread_name_map, userleaktypes_map, internal_symbols);
#endif
};
