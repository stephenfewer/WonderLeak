#include "../Common/pch.h"
// lib
#include "detours.h"
// application
#include "Session.h"
#include "../Common/IPCServer.h"
#include "trace_core.h"
#include "Symbols.h"
#include "Settings.h"

namespace
{
	class BoundedJsonSax : public nlohmann::json_sax<nlohmann::json>
	{
	public:
		using json = nlohmann::json;
		using number_integer_t = json::number_integer_t;
		using number_unsigned_t = json::number_unsigned_t;
		using number_float_t = json::number_float_t;
		using string_t = json::string_t;
		using binary_t = json::binary_t;
		using input_adapter_t =
			nlohmann::detail::string_input_adapter_type;

		BoundedJsonSax(json& _result, const std::atomic<bool>& _abort)
			: dom(_result, true), abort(_abort), depth(0), values(0)
		{
		}

		bool null() override {
			return this->allowValue() && this->dom.null();
		}

		bool boolean(bool _value) override {
			return this->allowValue() && this->dom.boolean(_value);
		}

		bool number_integer(number_integer_t _value) override {
			return this->allowValue() && this->dom.number_integer(_value);
		}

		bool number_unsigned(number_unsigned_t _value) override {
			return this->allowValue() && this->dom.number_unsigned(_value);
		}

		bool number_float(
			number_float_t _value,
			const string_t& _text
		) override {
			return this->allowValue() &&
				this->dom.number_float(_value, _text);
		}

		bool string(string_t& _value) override {
			return this->allowValue() &&
				_value.size() <= maximum_string_size &&
				this->dom.string(_value);
		}

		bool binary(binary_t& _value) override {
			return this->allowValue() &&
				_value.size() <= maximum_string_size &&
				this->dom.binary(_value);
		}

		bool start_object(size_t _elements) override
		{
			if (!this->allowValue() ||
				!this->allowContainer(_elements)) {
				return false;
			}
			this->depth++;
			return this->dom.start_object(_elements);
		}

		bool key(string_t& _value) override {
			return !this->abort &&
				_value.size() <= maximum_key_size &&
				this->dom.key(_value);
		}

		bool end_object() override
		{
			if (this->depth == 0 || this->abort) {
				return false;
			}
			this->depth--;
			return this->dom.end_object();
		}

		bool start_array(size_t _elements) override
		{
			if (!this->allowValue() ||
				!this->allowContainer(_elements)) {
				return false;
			}
			this->depth++;
			return this->dom.start_array(_elements);
		}

		bool end_array() override
		{
			if (this->depth == 0 || this->abort) {
				return false;
			}
			this->depth--;
			return this->dom.end_array();
		}

		bool parse_error(
			size_t _position,
			const std::string& _last_token,
			const nlohmann::detail::exception& _exception
		) override {
			return this->dom.parse_error(
				_position,
				_last_token,
				_exception
			);
		}

	private:
		static constexpr size_t maximum_depth = 128;
		static constexpr size_t maximum_container_elements =
			16ULL * 1024ULL * 1024ULL;
		static constexpr size_t maximum_values =
			32ULL * 1024ULL * 1024ULL;
		static constexpr size_t maximum_key_size = 1024 * 1024;
		static constexpr size_t maximum_string_size =
			64ULL * 1024ULL * 1024ULL;

		bool allowValue(void)
		{
			if (this->abort || this->values >= maximum_values) {
				return false;
			}
			this->values++;
			return true;
		}

		bool allowContainer(size_t _elements) const
		{
			return this->depth < maximum_depth &&
				(_elements == size_t(-1) ||
					_elements <= maximum_container_elements);
		}

		nlohmann::detail::json_sax_dom_parser<
			json,
			input_adapter_t
		> dom;
		const std::atomic<bool>& abort;
		size_t depth;
		size_t values;
	};
}

Session::Session(std::string _target_exe, std::string _command_line, std::string _current_dir, std::string _enviroment, WonderLeakConfigOptions& _options, std::function<void(LogLevel, std::string&)> _log_callback)
	: target_exe(_target_exe), command_line(_command_line), current_dir(_current_dir), enviroment(_enviroment),
	target_pid(0), target_exitcode(static_cast<DWORD>(EXITCODE_FAILURE))
{
	this->dynamic.log_callback = _log_callback;
	this->dynamic.ipc = nullptr;
	this->dynamic.target_process = NULL;
	this->dynamic.options = _options;
	this->dynamic.running = false;
	this->dynamic.building = false;
	this->dynamic.loaded = false;
	this->dynamic.dirty = false;
	this->dynamic.state = ProfilingState::psNone;

	SecureZeroMemory(&this->stats, sizeof(this->stats));
}

Session::Session(void) :
	target_pid(0), target_exitcode(0)
{
	this->dynamic.log_callback = nullptr;
	this->dynamic.ipc = nullptr;
	this->dynamic.target_process = NULL;
	this->dynamic.running = false;
	this->dynamic.building = false;
	this->dynamic.loaded = false;
	this->dynamic.dirty = false;
	this->dynamic.state = ProfilingState::psNone;

	SecureZeroMemory(&this->stats, sizeof(this->stats));
}

Session::~Session(void)
{
	// The profiling thread owns the IPC thread and joins it during cleanup.
	this->wait();
	DEBUGBREAK_ASSERT(this->dynamic.ipc == nullptr);
	DEBUGBREAK_ASSERT(!this->dynamic.ipc_thread.joinable());

	trace_clear_map(this->backtrace_map);
}

// We dont need to test anything from this->dynamic.
bool Session::operator==(const Session& _other) const
{
	if (this->target_exe != _other.target_exe) { return false; }

	if (this->command_line != _other.command_line) { return false; }

	if (this->current_dir != _other.current_dir) { return false; }

	if (this->enviroment != _other.enviroment) { return false; }

	if (this->target_pid != _other.target_pid) { return false; }

	if (this->target_exitcode != _other.target_exitcode) { return false; }

	if (this->stats != _other.stats) { return false; }

	if (this->module_map != _other.module_map) { return false; }

	// backtrace_map has values of TRACE_BACKTRACE* so we need to compare the * objects directly.

	if (this->backtrace_map.size() != _other.backtrace_map.size()) { return false; }

	for (auto& pair : this->backtrace_map)
	{
		auto it = _other.backtrace_map.find(pair.first);

		if (it == _other.backtrace_map.end()) { return false; }

		if (pair.second != it->second) {
			if (pair.second->operator!=(*it->second)) { return false; }
		}
	}

	if (this->snapshots.size() != _other.snapshots.size()) { return false; }

	if (!std::equal(
		this->snapshots.begin(),
		this->snapshots.end(),
		_other.snapshots.begin(),
		_other.snapshots.end(),
		[](const auto& lhs, const auto& rhs)->bool
		{
			// std::shared_ptr<Snapshot>
			if (!Util::isEqualSharedPtr(lhs, rhs)) { return false; }

			return true;
		}
	)) {
		return false;
	}

	if (this->thread_name_map != _other.thread_name_map) { return false; }

	if (this->userleaktypes_map != _other.userleaktypes_map) { return false; }

	// std::shared_ptr<Symbols>
	if (!Util::isEqualSharedPtr(this->internal_symbols, _other.internal_symbols)) { return false; }

	return true;
}

bool Session::operator!=(const Session& _other) const
{
	return !this->operator==(_other);
}

#ifdef SESSION_DEBUG_OPTIONS
void Session::setDebugOptions(SessionDebugOptions& _value)
{
	this->dynamic.debug_options = _value;
}
#endif

void Session::log(LogLevel _level, const char* fmt, ...)
{
	if (this->dynamic.log_callback == nullptr)
		return;

	// https://stackoverflow.com/a/15295975/14260

	size_t buffer_count = 128;

	auto buffer = (char*)malloc(sizeof(char) * buffer_count);
	if (buffer == nullptr)
		return;

	va_list params;

	while (true)
	{
		va_start(params, fmt);

		auto result = _vsnprintf_s(
			buffer,
			buffer_count,
			buffer_count - 1,
			fmt,
			params
		);

		va_end(params);

		if ((result >= 0) && (result < (int)buffer_count))
		{
			buffer[result] = '\0';

			std::string sResult(buffer);

			free(buffer);

			this->dynamic.log_callback(_level, sResult);

			return;
		}
		else
		{
			buffer_count = (result < 0) ? buffer_count += 128 : (result + 1);
			
			constexpr size_t MAX_LOG_BUFFER = 64 * 1024;  // 64KB limit

			if (buffer_count > MAX_LOG_BUFFER) 
			{
				free(buffer);

				return;
			}

			auto new_buffer = (char*)realloc(buffer, sizeof(char) * buffer_count);

			if (new_buffer == nullptr)
			{
				free(buffer);

				return;
			}

			buffer = new_buffer;
		}
	}
}

bool Session::isDirty(void)
{
	return this->dynamic.dirty;
}

void Session::setDirty(void)
{
	this->dynamic.dirty = true;
}

// return true if this snapshotC has no content (ie. process was never started)
bool Session::isEmpty(void)
{
	return this->getModuleVector().empty();
}

void Session::clear(void)
{
	this->dynamic.module_vec.clear();

	this->module_map.clear();

	trace_clear_map(this->backtrace_map);

	this->snapshots.clear();

	this->thread_name_map.clear();

	this->userleaktypes_map.clear();

	DEBUGBREAK_ASSERT(this->isEmpty() == true);
}

DWORD Session::getTargetPID(void)
{
	std::lock_guard<std::mutex> guard(this->dynamic.mutex);
	return this->target_pid;
}

DWORD Session::getTargetExitCode(void)
{
	return this->target_exitcode;
}

std::string Session::getTargetName(void)
{
	auto pos = this->target_exe.find_last_of('\\');
	if (pos == std::string::npos) {
		return this->target_exe;
	}

	return this->target_exe.substr(pos + 1);
}

const std::string* Session::getThreadName(DWORD _tid)
{
	DEBUGBREAK_ASSERT(_tid != INVALID_THREAD_ID);

	auto it = this->thread_name_map.find(_tid);

	if (it == this->thread_name_map.end()) {
		return nullptr;
	}

	return &it->second;
}

void Session::setThreadName(DWORD _tid, const std::string& _name)
{
	DEBUGBREAK_ASSERT(_tid != INVALID_THREAD_ID);

	auto it = this->thread_name_map.find(_tid);

	if (it == this->thread_name_map.end())
	{
		this->thread_name_map[_tid] = _name;
	}
	else
	{
		if (it->second == _name) {
			return;
		}

		it->second = _name;
	}

	this->dynamic.dirty = true;
}

std::string Session::getLeakTypeName(WonderLeakLeakType _leak_type)
{
	if (_leak_type >= WonderLeakLeakType::ltUserTypes)
	{
		auto it = this->userleaktypes_map.find(_leak_type);

		if (it == this->userleaktypes_map.end()) {
			return WonderLeakLeakTypeNames[(size_t)WonderLeakLeakType::ltNone];
		}

		return it->second;
	}

	return WonderLeakLeakTypeNames[(size_t)_leak_type];
}

std::vector<ModuleInfo*>& Session::getModuleVector(void)
{
	return this->dynamic.module_vec;
}

ModuleInfo* Session::getModule(uint64_t _va, ModuleInfo* _modinfo_hint)
{
	// As looking up a Range in a map can be slow (when we have many thousands of lookups)
	// we allow caller to hint the last ModuleInfo they found, as lookups are mostly for 
	// call stacks, and these typically have several entries in sequence from the same module, 
	// we benefit greatly by caching the last found module and testing it against _va before
	// querying the map.

	if (_modinfo_hint != nullptr)
	{
		if ((_va >= _modinfo_hint->base) && (_va < (_modinfo_hint->base + _modinfo_hint->size))) {
			return _modinfo_hint;
		}
	}

	auto mod_it = this->module_map.find(Range(_va));

	if (mod_it == this->module_map.end()) {
		return nullptr;
	}

	return &mod_it->second;
}

std::vector<std::shared_ptr<Snapshot>>& Session::getSnapshots(void)
{
	return this->snapshots;
}

std::shared_ptr<Snapshot> Session::getSnapshot(size_t _idx)
{
	if (_idx >= this->snapshots.size()) {
		return nullptr;
	}

	return this->snapshots[_idx];
}

size_t Session::getSnapshot1BasedIndex(const std::string& _name)
{
	for (auto& snapshot : this->snapshots)
	{
		if (snapshot->getSnapshotName() == _name) {
			return snapshot->getSessionIndex() + 1;
		}
	}

	return INVALID_SNAPSHOT_INDEX;
}

size_t Session::countSnapshots(void)
{
	return this->snapshots.size();
}

WonderLeakStats& Session::getWonderLeakStats(void)
{
	return this->stats;
}

TRACE_BACKTRACE* Session::getBacktrace(uint32_t _backtrace_hash)
{
	if (_backtrace_hash == BACKTRACE_HASH_NONE) {
		return nullptr;
	}

	auto it = this->backtrace_map.find(_backtrace_hash);
	if (it == this->backtrace_map.end()) {
		return nullptr;
	}

	return it->second;
}

bool Session::profilingThread(std::function<void(void)> _onstart, std::function<void(void)> _onfinish)
{
#ifdef _DEBUG
	SetThreadDescription(GetCurrentThread(), L"Session::profilingThread Thread");
#endif

	if (_onstart != nullptr) {
		_onstart();
	}

	do
	{
		auto current_dirW = Util::string2wstring(this->current_dir);
		if (current_dirW.size() >= sizeof(WonderLeakConfig::orig_current_dirW) / sizeof(wchar_t)) {
			this->log(LogLevel::error, "Target working directory is too long.\n");
			break;
		}

		auto enviromentW = Util::string2wstring(DEFAULT_SESSION_ENV + this->enviroment);

		auto ipc = std::make_shared<IPCServer>();

		if (!ipc->init(_T(WONDERLEAK_IPC_BASE_ENV), _T(WONDERLEAK_IPC_SIZE_ENV), sizeof(WonderLeakSharedMemory), enviromentW)) {
			this->log(LogLevel::error, "IPCServer init @ %s:%d, error=0x%08X\n", __FILE__, __LINE__, GetLastError());
			break;
		}

		std::unique_ptr<wchar_t[]> envW;

		Util::mergeCurrentEnviromentStrings(envW, enviromentW);

		// Note: We may have a 64bit host process and a 32bit target process, so we need ot be carefull not
		// to pass pointers around that may not work between dirrering archs.
		{
			std::lock_guard<std::mutex> guard(this->dynamic.mutex);

			if (this->dynamic.stop_requested) {
				break;
			}
			this->dynamic.ipc = std::move(ipc);
			auto header = (WonderLeakSharedMemory*)this->dynamic.ipc->smem();

			header->config.reset();

			header->config.options = this->dynamic.options;

			memcpy(header->config.orig_current_dirW, current_dirW.c_str(), (current_dirW.size() + 1) * sizeof(wchar_t));
		}

		this->dynamic.ipc_thread = std::move(
			std::thread(
				&Session::ipcThread,
				this
			)
		);

		// we must pass a absolute path to Detours as if rundll32 is used for wow64 target, rundll32
		// will be created with the curent directory of this process and it will require an absolute
		// path to the hook dll.
		// The target we spawn is the same, although we can specify a current directory below to be
		// the location of the hook dll if we dont provide an absolute path here and only a file name.
		auto cmd = Util::string_format("\"%s\" %s", this->target_exe.c_str(), this->command_line.c_str());

		STARTUPINFO si = { 0 };

		PROCESS_INFORMATION pi = { 0 };

		si.cb = sizeof(si);

		// On x64 we always pass WonderLeakHook64.dll and on x86 we always pass WonderLeakHook32.dll
		// We can rely on Detours to convert WonderLeakHook64.dll to WonderLeakHook32.dll if it needs to
		// when injecting into a 32 bit wow64 process under x64.
		// We may see a .net IL any arch process which is a IMAGE_FILE_MACHINE_I386 PE but will actualy
		// be an x64 process, so we dont want to pass the wrong WonderLeakHook dll here (Detours will
		// inject correctly in this case).
		static const char* dlls[1] = { APPLICATION_COMPONENT_HOOK };

		// XXX: if we want to support profiling child processes, we can make ProfileHook dll
		// intercept CreateProcess and it can use DetourCreateProcessWithDlls to inject itself 
		// into the child process. we then need to handle logging multiple processes here.

		this->log(LogLevel::status, "Creating target process: %s\n", cmd.c_str());
		auto target_exeW = Util::string2wstring(this->target_exe);
		auto cmdW = Util::string2wstring(cmd);

		// We pass out app dir as the current fir via a wrapper to CreateProcessW, this lets 
		// Detours use our wrapper for both spawing the target as well as the rundll32.exe
		// helper process for wow64 targets and in both instances the hook dll will be 
		// available as the current dir of the process if the app path.
		auto detour_create_process = [](
			LPCWSTR lpApplicationName,
			LPWSTR lpCommandLine,
			LPSECURITY_ATTRIBUTES lpProcessAttributes,
			LPSECURITY_ATTRIBUTES lpThreadAttributes,
			BOOL bInheritHandles,
			DWORD dwCreationFlags,
			LPVOID lpEnvironment,
			LPCWSTR lpCurrentDirectory,
			LPSTARTUPINFOW lpStartupInfo,
			LPPROCESS_INFORMATION lpProcessInformation
			)->BOOL
		{
			std::string app_dir;

			if (!Util::getSpecialDirectory(Util::SpecialDirectories::sdApplication, app_dir))
			{
				SetLastError(ERROR_PATH_NOT_FOUND);
				return FALSE;
			}

			return CreateProcessW(
				lpApplicationName,
				lpCommandLine,
				lpProcessAttributes,
				lpThreadAttributes,
				bInheritHandles,
				dwCreationFlags,
				lpEnvironment,
				Util::string2wstring(app_dir).c_str(),
				lpStartupInfo,
				lpProcessInformation
			);
		};

		if (DetourCreateProcessWithDllsW(
			target_exeW.c_str(),
			cmdW.data(),
			nullptr,
			nullptr,
			FALSE,
#ifdef SESSION_DEBUG_OPTIONS
			CREATE_UNICODE_ENVIRONMENT | (this->dynamic.debug_options.debug_target ? 0 : DEBUG_ONLY_THIS_PROCESS),
#else
			CREATE_UNICODE_ENVIRONMENT | DEBUG_ONLY_THIS_PROCESS,
#endif
			envW.get(),
			nullptr,
			&si,
			&pi,
			ARRAYSIZE(dlls),
			dlls,
			detour_create_process
		) == FALSE)
		{
			this->log(LogLevel::error, "CreateProcessW @ %s:%d, error=0x%08X\n", __FILE__, __LINE__, GetLastError());
			break;
		}

		{
			std::lock_guard<std::mutex> guard(this->dynamic.mutex);
			this->dynamic.running = true;
			this->target_pid = pi.dwProcessId;
			this->dynamic.target_process = pi.hProcess;
			if (this->dynamic.stop_requested) {
				this->terminateLocked();
			}
		}

		this->log(LogLevel::status, "Created target process %d\n", pi.dwProcessId);

#ifdef SESSION_DEBUG_OPTIONS
		if (this->dynamic.debug_options.debug_target)
		{
			WaitForSingleObject(pi.hProcess, INFINITE);

			this->dynamic.running = false;
		}
#endif
		DEBUG_EVENT de = { 0 };

		bool initial_debugbreak = false;

		while (this->dynamic.running)
		{
			if (WaitForDebugEvent(&de, INFINITE) == FALSE)
			{
				this->log(LogLevel::error, "WaitForDebugEvent @ %s:%d, error=0x%08X\n", __FILE__, __LINE__, GetLastError());
				break;
			}

			// when stop() calls DebugBreakProcess, a thread in the target will be created and
			// a breakpoint triggered in the new thread. WaitForDebugEvent here will give us the
			// new create thread before the breakpoint exception, so we can test running here
			// to see if we need to break out early.
			if (!this->dynamic.running)
				break;

			DWORD status = DBG_CONTINUE;

			switch (de.dwDebugEventCode)
			{
			case CREATE_PROCESS_DEBUG_EVENT:
			{
				do
				{
					std::string path;

					if (!Util::getFilePath(de.u.CreateProcessInfo.hFile, path)) {
						BREAK_ASSERT;
					}

					this->log(
						LogLevel::verbose,
						"CREATE_PROCESS_DEBUG_EVENT pid=%" PRIu32 ", address=0x%" PRIxPTR ", path=%s\n",
						pi.dwProcessId,
						de.u.CreateProcessInfo.lpBaseOfImage,
						path.c_str()
					);

					ModuleInfo modinfo((uint64_t)de.u.CreateProcessInfo.lpBaseOfImage, path);

					if (!modinfo.build()) {
						BREAK_ASSERT;
					}

					this->module_map.emplace(
						Range(
							modinfo.base,
							modinfo.base + modinfo.size - 1
						),
						std::move(modinfo)
					);

					// we overwrite this->target_exe with the path of de.u.CreateProcessInfo.hFile as this will resolve a 
					// relative target_exe path into its canonical form (ie. the relative parts of a path specified by the user will be gone).
					this->target_exe = std::move(path);

					this->dynamic.dirty = true;

				} while (0);

				if (CloseHandle(de.u.CreateProcessInfo.hFile) == FALSE) {
					this->log(LogLevel::error, "CloseHandle @ %s:%d\n", __FILE__, __LINE__);
				}

				break;
			}
			case EXIT_PROCESS_DEBUG_EVENT:
			{
				this->log(
					LogLevel::verbose,
					"EXIT_PROCESS_DEBUG_EVENT pid=%" PRIu32 ", exitcode=0x%" PRIx32 "\n",
					pi.dwProcessId,
					de.u.ExitProcess.dwExitCode
				);

				this->dynamic.running = false;
				break;
			}
			case LOAD_DLL_DEBUG_EVENT:
			{
				do
				{
					std::string path;

					if (!Util::getFilePath(de.u.LoadDll.hFile, path)) {
						BREAK_ASSERT;
					}

					this->log(
						LogLevel::verbose,
						"LOAD_DLL_DEBUG_EVENT pid=%" PRIu32 ", address=0x%" PRIxPTR ", path=%s\n",
						pi.dwProcessId,
						de.u.LoadDll.lpBaseOfDll,
						path.c_str()
					);

					// XXX: does this module exist, ie. it was loaded, then unloaded and now laoded again?
					// XXX: is there a collission? ie. mod A loaded then unloaded, then mod B loaded in the same Range that A was?

					ModuleInfo modinfo((uint64_t)de.u.LoadDll.lpBaseOfDll, path);

					if (!modinfo.build()) {
						BREAK_ASSERT;
					}

					auto mod_it1 = this->module_map.find(
						Range(
							modinfo.base
						)
					);

					auto mod_it2 = this->module_map.find(
						Range(
							modinfo.base + modinfo.size - 1
						)
					);

					if ((mod_it1 == this->module_map.end()) && (mod_it2 == this->module_map.end()))
					{
						this->module_map.emplace(
							Range(
								modinfo.base,
								modinfo.base + modinfo.size - 1
							),
							std::move(modinfo)
						);

						this->dynamic.dirty = true;
					}
					else
					{
						// XXX: we probably have an unloaded module (which we left in the map) and now a newly
						// loaded module is in this range.
						//break;
					}

				} while (0);

				if (CloseHandle(de.u.LoadDll.hFile) == FALSE) {
					this->log(LogLevel::error, "CloseHandle @ %s:%d\n", __FILE__, __LINE__);
				}

				break;
			}
			case UNLOAD_DLL_DEBUG_EVENT:
			{
				auto mod_it = this->module_map.find(
					Range(
						(unsigned __int64)de.u.UnloadDll.lpBaseOfDll
					)
				);

				if (mod_it == this->module_map.end())
				{
					this->log(LogLevel::error, "mod_it == this->module_map.end() @ %s:%d\n", __FILE__, __LINE__);
				}
				else
				{
					this->log(
						LogLevel::verbose,
						"UNLOAD_DLL_DEBUG_EVENT pid=%" PRIu32 ", address=0x%" PRIxPTR ", path=%s\n",
						pi.dwProcessId,
						de.u.UnloadDll.lpBaseOfDll,
						mod_it->second.path.c_str()
					);
				}

				// Note: we dont erase the module from this->module_map as we want to keep a record of this module being loaded.
				break;
			}
			case CREATE_THREAD_DEBUG_EVENT:
			{
				this->log(
					LogLevel::verbose,
					"CREATE_THREAD_DEBUG_EVENT pid=%" PRIu32 ", tid=%" PRIu32 ", address=0x%" PRIxPTR "\n",
					pi.dwProcessId,
					de.dwThreadId,
					de.u.CreateThread.lpStartAddress
				);

				break;
			}
			case EXIT_THREAD_DEBUG_EVENT:
			{
				this->log(
					LogLevel::verbose,
					"EXIT_THREAD_DEBUG_EVENT pid=%" PRIu32 ", tid=%" PRIu32 ", exitcode=0x%" PRIx32 "\n",
					pi.dwProcessId,
					de.dwThreadId,
					de.u.ExitThread.dwExitCode
				);

				{
					std::lock_guard<std::mutex> guard(this->dynamic.mutex);

					for (auto job_it = this->dynamic.session_jobs.begin(); job_it != this->dynamic.session_jobs.end(); ++job_it)
					{
						if (job_it->tid == de.dwThreadId)
						{
							if (job_it->type == SessionJobType::sjSnapshotThenTerminate) {
								this->terminateLocked();
							}

							this->dynamic.session_jobs.erase(job_it);
							break;
						}
					}
				}

				break;
			}
			case OUTPUT_DEBUG_STRING_EVENT:
			{
				const auto length = de.u.DebugString.nDebugStringLength;
				if (length == 0) {
					break;
				}
				// Leave room for a full zero terminator, including for wide strings.
				auto data = std::make_unique<uint8_t[]>(length + sizeof(wchar_t));

				if (ReadProcessMemory(pi.hProcess, de.u.DebugString.lpDebugStringData, data.get(), de.u.DebugString.nDebugStringLength, nullptr) == FALSE)
				{
					this->log(LogLevel::error, "ReadProcessMemory @ %s:%d\n", __FILE__, __LINE__);
				}
				else
				{
					std::string msg;

					if (de.u.DebugString.fUnicode == 0) {
						msg = (char*)data.get();
					}
					else {
						msg = Util::wstring2string((wchar_t*)data.get());
					}

					this->log(
						LogLevel::verbose,
						"OUTPUT_DEBUG_STRING_EVENT pid=%" PRIu32 ", tid=%" PRIu32 ", msg=%s\n",
						pi.dwProcessId,
						de.dwThreadId,
						msg.c_str()
					);
				}

				break;
			}
			case EXCEPTION_DEBUG_EVENT:
			{
				status = DBG_EXCEPTION_NOT_HANDLED;

				this->log(
					LogLevel::verbose,
					"EXCEPTION_DEBUG_EVENT pid=%" PRIu32 ", tid=%" PRIu32
					", code=0x%08" PRIx32 ", address=0x%" PRIxPTR
					", first_chance=%" PRIu32 ", parameters=%" PRIu32 "\n",
					pi.dwProcessId,
					de.dwThreadId,
					de.u.Exception.ExceptionRecord.ExceptionCode,
					de.u.Exception.ExceptionRecord.ExceptionAddress,
					de.u.Exception.dwFirstChance,
					de.u.Exception.ExceptionRecord.NumberParameters
				);

				// MSVC's delay-load helper reports a missing module as
				// VcppException(ERROR_MOD_NOT_FOUND) and passes DelayLoadInfo
				// as its only exception parameter. Decode just the DLL pointer
				// for diagnostics, accounting for a WOW64 target.
				if (de.u.Exception.ExceptionRecord.ExceptionCode == 0xC06D007E &&
					de.u.Exception.ExceptionRecord.NumberParameters == 1)
				{
					uintptr_t dll_name_address = 0;
					auto delay_info_address =
						de.u.Exception.ExceptionRecord.ExceptionInformation[0];
					SIZE_T bytes_read = 0;
					bool target_is_32bit = (sizeof(void*) == 4);
#ifdef _WIN64
					BOOL wow64 = FALSE;
					if (IsWow64Process(pi.hProcess, &wow64) != FALSE) {
						target_is_32bit = (wow64 != FALSE);
					}
#endif
					if (target_is_32bit)
					{
						uint32_t address32 = 0;
						if (ReadProcessMemory(
							pi.hProcess,
							(void*)(delay_info_address + 12),
							&address32,
							sizeof(address32),
							&bytes_read
						) != FALSE)
						{
							dll_name_address = address32;
						}
					}
					else
					{
						ReadProcessMemory(
							pi.hProcess,
							(void*)(delay_info_address + 24),
							&dll_name_address,
							sizeof(dll_name_address),
							&bytes_read
						);
					}

					char dll_name[MAX_PATH] = { 0 };
					if (dll_name_address != 0 &&
						ReadProcessMemory(
							pi.hProcess,
							(void*)dll_name_address,
							dll_name,
							sizeof(dll_name) - 1,
							&bytes_read
						) != FALSE)
					{
						dll_name[sizeof(dll_name) - 1] = 0;
						this->log(
							LogLevel::verbose,
							"Delay-load module not found: %s\n",
							dll_name
						);
					}
				}

				switch (de.u.Exception.ExceptionRecord.ExceptionCode)
				{
				case STATUS_BREAKPOINT:
				{
					if (!initial_debugbreak && de.dwThreadId == pi.dwThreadId)
					{
						initial_debugbreak = true;

						status = DBG_CONTINUE;

						DEBUGBREAK_ASSERT(this->dynamic.session_jobs.empty());

						break;
					}

					break;
				}
				default:
					break;
				}
				break;
			}
			default:
			{
				break;
			}
			}

			if (ContinueDebugEvent(de.dwProcessId, de.dwThreadId, status) == FALSE) {
				this->log(LogLevel::error, "ContinueDebugEvent @ %s:%d\n", __FILE__, __LINE__);
			}
		}

		if (GetExitCodeProcess(pi.hProcess, &target_exitcode) == FALSE) {
			this->log(LogLevel::error, "GetExitCodeProcess @ %s:%d\n", __FILE__, __LINE__);
		}
		else {
			this->log(LogLevel::status, "Target process %" PRIu32 " exited with code 0x%08" PRIx32 " (%" PRIu32 ")\n", pi.dwProcessId, target_exitcode, target_exitcode);
		}

		if (CloseHandle(pi.hThread) == FALSE) {
			this->log(LogLevel::error, "CloseHandle @ %s:%d\n", __FILE__, __LINE__);
		}

		{
			std::lock_guard<std::mutex> guard(this->dynamic.mutex);
			this->dynamic.target_process = NULL;
			this->dynamic.session_jobs.clear();
		}

		if (CloseHandle(pi.hProcess) == FALSE) {
			this->log(LogLevel::error, "CloseHandle @ %s:%d\n", __FILE__, __LINE__);
		}

	} while (0);

	// all ipc reads/writes will return false after we issue this.
	if (this->dynamic.ipc != nullptr) {
		this->dynamic.ipc->terminate();
	}

	if (this->dynamic.ipc_thread.joinable()) {
		this->dynamic.ipc_thread.join();
	}

	if (this->dynamic.ipc != nullptr)
	{
		std::lock_guard<std::mutex> guard(this->dynamic.mutex);

		auto header = (WonderLeakSharedMemory*)this->dynamic.ipc->smem();
		if (header != nullptr) {
			memcpy(&this->stats, (void*)&header->stats, sizeof(this->stats));
		}

		this->dynamic.ipc.reset();
	}

	// build the proflie before we clear the profileing_thread, so isProfiling will
	// not return true, and teh GUI will try to access the profile while we are building it.
	this->build();

	{
		std::lock_guard<std::mutex> guard(this->dynamic.mutex);

		// we are finished the dynamic portion of this snapshot, so flag as loaded (in case we rebuild this snapshotC later).
		this->dynamic.loaded = true;

		// Note: dont call setState as we hold the mutex here and it is not a recursive lock.
		this->dynamic.state = ProfilingState::psReady;
	}

	if (_onfinish != nullptr) {
		_onfinish();
	}

	return true;
}

void Session::build(void)
{
#ifdef _DEBUG
	auto start_timestamp = Util::timestamp();
#endif

	DEBUGBREAK_ASSERT(this->dynamic.building == false);

	this->dynamic.building = true;

	if (!this->dynamic.loaded) {
		this->setState(ProfilingState::psBuilding);
	}

	// build the vector of modules from our map.
	this->dynamic.module_vec.clear();
	this->dynamic.module_vec.reserve(this->module_map.size());

	// XXX: auto& if we can return a ref.
	auto external_module_paths = Settings::get().getSymbolsExternalModulePathsVector();

	for (auto& pair : this->module_map)
	{
		if (!this->dynamic.building) {
			break;
		}

		DEBUGBREAK_ASSERT((pair.second.bits == 64) || (pair.second.bits == 32));

		// we rebuild ModuleInfo::loaded for every build() (as user may have edited the external module paths).
		auto prev_modinfo_external = pair.second.external;

		pair.second.external = false;

		for (auto& external_module_path : external_module_paths)
		{
			// If we dont have a path, compare the end of the module path (we probably just have a dll)
			if (external_module_path.find('\\') == std::string::npos)
			{
				if (Util::endsWithLower(pair.second.path, external_module_path))
				{
					pair.second.external = true;
					break;
				}
			}
			else
			{
				if (Util::startsWithLower(pair.second.path, external_module_path))
				{
					pair.second.external = true;
					break;
				}
			}
		}

		if (prev_modinfo_external != pair.second.external) {
			this->dynamic.dirty = true;
		}

		this->dynamic.module_vec.emplace_back(&pair.second);
	}

	std::unordered_map<uint64_t, std::vector<uint64_t>> modsymv_va_map;
	std::unordered_set<uint64_t> modsymv_va_set;

	auto add_modsym_address = [&modsymv_va_map, &modsymv_va_set](uint64_t _mod_base, uint64_t _address)->void
	{
		if (modsymv_va_set.find(_address) != modsymv_va_set.end()) {
			return;
		}

		modsymv_va_set.insert(_address);

		auto it = modsymv_va_map.find(_mod_base);
		if (it == modsymv_va_map.end())
		{
			it = modsymv_va_map.emplace(
				std::piecewise_construct,
				std::forward_as_tuple(_mod_base),
				std::forward_as_tuple(std::vector<uint64_t>{})
			).first;

			it->second.reserve(PAGE_SIZE / sizeof(uint64_t));
		}

		if (it->second.size() == it->second.capacity()) {
			it->second.reserve(it->second.capacity() + (PAGE_SIZE / sizeof(uint64_t)));
		}

		it->second.emplace_back(_address);
	};

	// build backtraces (and their symbols)...
	for (auto& pair : this->backtrace_map)
	{
		if (!this->dynamic.building) {
			break;
		}

		auto bt = pair.second;

		// clear the backtrace ignore flag, we may set it below if needed.
		bt->flags &= ~BACKTRACE_FLAGS_IGNORE;

		// assume this is an all external backtrace (all entries are located in external modules)
		bool external = true;

		ModuleInfo* prev_modinfo = nullptr;

		for (size_t i = 0; i < bt->count; i++)
		{
			auto address = bt->backtrace[i];

			auto modinfo = this->getModule(address, prev_modinfo);

			// We may not have a module for JITted code.
			if (modinfo == nullptr)
			{
				// flags as not external as we dont see JIT code as external.
				external = false;
				continue;
			}

			prev_modinfo = modinfo;

			// if at least 1 module is not external, then this backtrace is not external.
			if (!modinfo->external) {
				external = false;
			}

			// we only build symbols the first time we build, not after loaded.
			if (!this->dynamic.loaded) {
				add_modsym_address(modinfo->base, address);
			}
		}

		auto prev_bt_flags = bt->flags;

		if (external) {
			bt->flags |= BACKTRACE_FLAGS_EXTERNAL;
		}
		else {
			bt->flags &= ~BACKTRACE_FLAGS_EXTERNAL;
		}

		if (prev_bt_flags != bt->flags) {
			this->dynamic.dirty = true;
		}
	}

	if (!modsymv_va_map.empty())
	{
		DEBUGBREAK_ASSERT(this->dynamic.loaded == false);

		{
			std::lock_guard<std::mutex> guard(this->dynamic.mutex);
			this->dynamic.building_stats.sz = modsymv_va_map.size();
		}

		auto pdb_search_path = Settings::get().getSymbolsPDBSearchPath();
		auto pdb_source_server_cache_path = Settings::get().getSymbolsPDBSourceServerCachePath();
		auto pdb_use_source_server = Settings::get().getSymbolsPDBUseSourceServer();

#define _PARALLEL_SYMBOL_LOAD 1

#ifdef _PARALLEL_SYMBOL_LOAD
		// build the symbols for every module
		std::for_each(
			std::execution::par,
			modsymv_va_map.begin(),
			modsymv_va_map.end(),
			[&](auto& pair)
#else
#ifndef _DEBUG
#error "We must enable parallel symbol loading in release builds."
#endif
		for (auto& pair : modsymv_va_map)
#endif
		{
			if (!this->dynamic.building)
			{
#ifdef _PARALLEL_SYMBOL_LOAD
				return;
#else
				break;
#endif
			}

			auto modinfo = this->getModule(pair.first, nullptr);

			// We may not have a module for JITted code.
			if (modinfo == nullptr)
			{
#ifdef _PARALLEL_SYMBOL_LOAD
				return;
#else
				continue;
#endif
			}

			modinfo->symbols = Symbols::load(this, pdb_search_path, pdb_source_server_cache_path, pdb_use_source_server, *modinfo, pair.second);

			{
				std::lock_guard<std::mutex> guard(this->dynamic.mutex);

				this->dynamic.building_stats.count++;

				this->dynamic.dirty = true;
			}
		}
#ifdef _PARALLEL_SYMBOL_LOAD
		);
#endif
	}

	// Before we build the snapshots, but after symbol resolution, we must resolve what
	// backtraces are to be flagged as ignore, as this will help flag allocations as ignore.
	auto ignore_functions = Settings::get().getSymbolsIgnoreFunctionsVector();
	for (auto& ignore_pair : ignore_functions)
	{
		if (!this->dynamic.building) {
			break;
		}

		for (auto& bt_pair : this->backtrace_map)
		{
			if (!this->dynamic.building) {
				break;
			}

			auto bt = bt_pair.second;

			ModuleInfo* prev_modinfo = nullptr;

			for (size_t i = 0; i < bt->count; i++)
			{
				if (!this->dynamic.building) {
					break;
				}

				auto modinfo = this->getModule(bt->backtrace[i], prev_modinfo);

				if ((modinfo != nullptr) && !ignore_pair.first.empty())
				{
					if (!Util::compareIgnoreCase(ignore_pair.first, modinfo->name)) {
						continue;
					}
				}

				uint64_t addend = 0;
				const std::string* mangled_symname = nullptr;

				if (this->getCallStackSymbolValue(bt->backtrace[i], modinfo, mangled_symname, addend, false))
				{
					if (mangled_symname->compare(ignore_pair.second) == 0)
					{
						bt->flags |= BACKTRACE_FLAGS_IGNORE;
						break;
					}
				}

			} // for (size_t i = 0; i < bt->count; i++)

		} // for (auto& bt_pair : this->backtrace_map)

	} // for (auto& ignore_pair : ignore_functions)

	// build the snapshots...
	for (auto& snapshot : this->snapshots)
	{
		if (!this->dynamic.building) {
			break;
		}

		snapshot->build();
	}

	this->dynamic.building = false;

#ifdef _DEBUG
	this->log(LogLevel::status, "Session::build() finished in %s\n", Util::timestamp2duration(start_timestamp, Util::timestamp()).c_str());
#endif
}

bool Session::ipcThread(void)
{
#ifdef _DEBUG
	SetThreadDescription(GetCurrentThread(), L"Session::ipcThread Thread");
#endif
	// we dont do dynamic profiling for a loaded snapshotC.
	DEBUGBREAK_ASSERT(this->dynamic.loaded == false);

	bool success = false;

	do
	{
		if (this->dynamic.ipc == nullptr) {
			break;
		}

		WonderLeakOpcodeData opdata(WonderLeakOpcode::opNone);

		if (!this->dynamic.ipc->wait_read(&opdata, sizeof(opdata))) {
			break;
		}

		if (opdata.opcode != WonderLeakOpcode::opHello)
		{
			this->log(LogLevel::error, "IPC unexpected opcode @ %s:%d\n", __FILE__, __LINE__);
			break;
		}

		success = true;

		bool goodbye = false;
		std::unordered_map<uint32_t, uint32_t> remapped_stacks;

		while (this->isState(ProfilingState::psProfiling) && !goodbye)
		{
			if (!this->dynamic.ipc->wait_read(&opdata, sizeof(opdata)))
			{
				// we are likely to get here after a terminate() has been issued (in the case where we never recieved an opGoodBye).
				if (this->dynamic.ipc->terminated()) {
					break;
				}

				success = false;
				break;
			}

			switch (opdata.opcode)
			{
			case WonderLeakOpcode::opBackTraceData:
			{
				// Note: we keep adding to existing backtrace_map for multiple snapshots.

				DEBUGBREAK_ASSERT(opdata.data.backtrace_data.map_count != 0);

				if (!trace_ipc_read_backtrace_map(this->dynamic.ipc, opdata.data.backtrace_data.map_count,
					this->backtrace_map, remapped_stacks)) {
					return false;
				}

				DEBUGBREAK_ASSERT(!this->backtrace_map.empty());

				this->dynamic.dirty = true;
				break;
			}
			case WonderLeakOpcode::opSnapshotCreate:
			{
				if (opdata.data.snapshot_create.timestamp == 0 ||
					wmemchr(
						opdata.data.snapshot_create.nameW,
						L'\0',
						ARRAYSIZE(opdata.data.snapshot_create.nameW)
					) == nullptr) {
					return false;
				}

				auto& snapshot = this->snapshots.emplace_back(
					std::make_shared<Snapshot>(
						this,
						opdata.data.snapshot_create.timestamp
						)
				);

				// If we disabled generating call stacks, then we will never have any source files
				// for any leak, so the ExcludeNoSourceFilterItem rule would exclude everything.
				// We disable this rule in this case so we display the leaks.
				if (this->dynamic.options.backtrace_max == 0) {
					snapshot->filter.disable(SnapshotFilter::ExcludeNoSourceFilterItem);
				}

				snapshot->session_index = this->snapshots.size() - 1;

				if (opdata.data.snapshot_create.nameW[0] != 0)
				{
					auto name = Util::wstring2string(opdata.data.snapshot_create.nameW);

					if (!name.empty()) {
						snapshot->setSnapshotName(name);
					}
				}

				this->dynamic.dirty = true;
				break;
			}
			case WonderLeakOpcode::opMemoryLeakData:
			{
				auto& leak = opdata.data.memory_leak_data.leak;
				const uint32_t valid_flags =
					LEAK_FLAGS_FREED |
					LEAK_FLAGS_REALLOCATED |
					LEAK_FLAGS_IGNORE_VIA_API |
					LEAK_FLAGS_IGNORE_VIA_SRC |
					LEAK_FLAGS_COMPARETO_ADDED |
					LEAK_FLAGS_COMPARETO_REMOVED |
					LEAK_FLAGS_COMPARETO_EQUAL |
					LEAK_FLAGS_NOSOURCE;
				if (leak.type == WonderLeakLeakType::ltNone ||
					leak.tid == INVALID_THREAD_ID ||
					leak.data_sz > sizeof(leak.data) ||
					(leak.flags & ~valid_flags) != 0 ||
					snapshots.empty() ||
					(leak.type >= WonderLeakLeakType::ltUserTypes &&
						this->userleaktypes_map.find(leak.type) ==
							this->userleaktypes_map.end())) {
					return false;
				}

				auto& snapshot = this->snapshots.back();

				// Note: hash may be BACKTRACE_HASH_NONE (0) if either capturing the backtrace
				// failed, or user disabled backtraces. Either way we need to add the leak in the memoryleak_map.

				if (!remapped_stacks.empty())
				{
					auto remap = remapped_stacks.find(leak.hash);
					if (remap != remapped_stacks.end()) {
						leak.hash = remap->second;
					}
				}

				auto it = snapshot->memoryleak_map.find(leak.hash);

				if (it == snapshot->memoryleak_map.end()) {

					it = snapshot->memoryleak_map.emplace(
						std::piecewise_construct,
						std::forward_as_tuple(opdata.data.memory_leak_data.leak.hash),
						std::forward_as_tuple(std::list<SnapshotMemoryLeak>{})
					).first;
				}
#ifdef SESSION_DEBUG_OPTIONS
				if (this->dynamic.debug_options.gen_many_allocations)
				{
					static uint64_t fake_allocation_id = 1000000;
					static uint64_t fake_sz = 31337;

					for (size_t i = 0; i < this->dynamic.debug_options.gen_many_allocations_count; i++)
					{
						auto& fake_leak = it->second.emplace_back(opdata.data.memory_leak_data.leak);

						fake_leak.sz = fake_sz;

						fake_leak.aid = fake_allocation_id++;
					}
				}
#endif
				// we expect the backtrace to come first, ensure we have a backtrace for this leak.
				// Note: We may not have the given backtrace if something in the target has corrupted
				// the our TRACE_METADATA::hash
				//DEBUGBREAK_ASSERT(this->backtrace_map->find(it->first) != this->backtrace_map->end());

				it->second.emplace_back(opdata.data.memory_leak_data.leak);

				this->dynamic.dirty = true;
				break;
			}
			case WonderLeakOpcode::opThreadName:
			{
				if (opdata.data.thread_name.tid == INVALID_THREAD_ID ||
					opdata.data.thread_name.nameW[0] == 0 ||
					wmemchr(
						opdata.data.thread_name.nameW,
						L'\0',
						ARRAYSIZE(opdata.data.thread_name.nameW)
					) == nullptr) {
					return false;
				}

				this->thread_name_map[opdata.data.thread_name.tid] = Util::wstring2string(opdata.data.thread_name.nameW);
				break;
			}
			case WonderLeakOpcode::opSymbolName:
			{
				static constexpr uint64_t maximum_symbol_name_characters =
					32768;
				if (opdata.data.symbol_name.sz == 0 ||
					opdata.data.symbol_name.sz >
						maximum_symbol_name_characters ||
					opdata.data.symbol_name.va == 0 ||
					opdata.data.symbol_name.addend >
						opdata.data.symbol_name.va) {
					return false;
				}

				// Note: opdata.data.symbol_name.nameW is *not* null terminated (as we are supplied an explicit sz).

				std::string name;

				if (opdata.data.symbol_name.sz <= ARRAYSIZE(opdata.data.symbol_name.nameW))
				{
					auto character_count =
						static_cast<size_t>(opdata.data.symbol_name.sz);
					if (wmemchr(
							opdata.data.symbol_name.nameW,
							L'\0',
							character_count
						) != nullptr) {
						return false;
					}
					std::wstring nameW(
						opdata.data.symbol_name.nameW,
						character_count
					);

					name = Util::wstring2string(nameW);
				}
				else
				{
					auto character_count =
						static_cast<size_t>(opdata.data.symbol_name.sz);
					if (character_count > SIZE_MAX / sizeof(wchar_t)) {
						return false;
					}
					auto buffer_size =
						character_count * sizeof(wchar_t);
					auto bufW =
						std::make_unique<wchar_t[]>(character_count);

					if (!this->dynamic.ipc->wait_read(
							bufW.get(),
							buffer_size
						)) {
						return false;
					}
					if (wmemchr(
							bufW.get(),
							L'\0',
							character_count
						) != nullptr) {
						return false;
					}

					std::wstring nameW(bufW.get(), character_count);

					name = Util::wstring2string(nameW);
				}
				if (name.empty()) {
					return false;
				}

				if (this->internal_symbols == nullptr) {
					this->internal_symbols = std::make_shared<Symbols>("", SymbolType::stInternal);
				}

				this->internal_symbols->addSymbol(
					opdata.data.symbol_name.va,
					name,
					opdata.data.symbol_name.addend
				);

				break;
			}
			case WonderLeakOpcode::opUserLeakTypeCreate:
			{
				if (opdata.data.userleaktype_create.leak_type <
						WonderLeakLeakType::ltUserTypes ||
					opdata.data.userleaktype_create.nameW[0] == 0 ||
					wmemchr(
						opdata.data.userleaktype_create.nameW,
						L'\0',
						ARRAYSIZE(
							opdata.data.userleaktype_create.nameW
						)
					) == nullptr) {
					return false;
				}

				this->userleaktypes_map[opdata.data.userleaktype_create.leak_type] = Util::wstring2string(opdata.data.userleaktype_create.nameW);
				break;
			}
			case WonderLeakOpcode::opGoodBye:
			{
				goodbye = true;
				break;
			}
			default: {
				this->log(LogLevel::error, "IPC unexpected opcode @ %s:%d\n", __FILE__, __LINE__);
				return false;
			}
			}
		}

	} while (0);

	return success;
}

bool Session::isState(ProfilingState _state)
{
	std::lock_guard<std::mutex> guard(this->dynamic.mutex);

	auto result = (this->dynamic.state == _state);

	return result;
}

void Session::setState(ProfilingState _state)
{
	std::lock_guard<std::mutex> guard(this->dynamic.mutex);

	this->dynamic.state = _state;
}

bool Session::start(std::function<void(void)> _onstart, std::function<void(void)> _onfinish)
{
	std::scoped_lock guard(this->dynamic.join_mutex, this->dynamic.mutex);
	if (this->dynamic.state != ProfilingState::psNone || this->dynamic.loaded) {
		return false;
	}

	this->dynamic.state = ProfilingState::psProfiling;

	this->dynamic.profiling_thread = std::move(
		std::thread(
			&Session::profilingThread,
			this,
			_onstart,
			_onfinish
		)
	);

	return true;
}

void Session::stopAndWait(bool _snapshot)
{
	bool cancel_build = false;
	{
		std::lock_guard<std::mutex> guard(this->dynamic.mutex);
		if (this->dynamic.state == ProfilingState::psProfiling && !this->dynamic.stop_requested)
		{
			// A stop during startup must survive until the process handle is available.
			this->dynamic.stop_requested = true;
			if (!_snapshot || !this->dynamic.options.snapshot_on_termination ||
				!this->addJobLocked(SessionJobType::sjSnapshotThenTerminate)) {
				this->terminateLocked();
			}
		}
		else if (this->dynamic.state == ProfilingState::psBuilding) {
			this->dynamic.building = false;
			cancel_build = true;
		}
	}
	if (cancel_build) {
		this->signalBuildingCancelEvents();
	}

	this->wait();
}

void Session::terminateLocked(void)
{
	// we dont do dynamic profiling for a loaded snapshot.
	DEBUGBREAK_ASSERT(this->dynamic.loaded == false);

	if (this->dynamic.target_process == NULL) {
		return;
	}

	// We have 3 options to stop profiling.
	// 1. Call terminate process and wait for the debugger to handle the EXIT_PROCESS_DEBUG_EVENT and then finish the profiling thread.
	// 2. Issue a DebugBreakProcess and set running = false, so the debugger will break for a EXCEPTION_DEBUG_EVENT and then break out of the debugger loop and terminate the process.
	// 3. Create a remote thread in the target that calls TerminateProcess on itself.

	// The best practise would seem to be #1 as this is the OS supported mechanism. We fall back to #2 is that fails (which seems unlikely).
	if (TerminateProcess(this->dynamic.target_process, EXITCODE_SUCCESS) == FALSE)
	{
		this->dynamic.running = false;

		DebugBreakProcess(this->dynamic.target_process);
	}
}

void Session::wait(void)
{
	// The CLI can already be waiting when its Ctrl+C handler calls stopAndWait.
	// Never hold dynamic.mutex while joining the worker.
	std::lock_guard<std::mutex> guard(this->dynamic.join_mutex);
	if (this->dynamic.profiling_thread.joinable()) {
		this->dynamic.profiling_thread.join();
	}
}

void Session::snapshot(void)
{
	std::lock_guard<std::mutex> guard(this->dynamic.mutex);
	if (this->dynamic.state == ProfilingState::psProfiling && !this->dynamic.stop_requested) {
		this->addJobLocked(SessionJobType::sjSnapshot);
	}
}

bool Session::addJobLocked(SessionJobType _type)
{
	do
	{
		if (this->dynamic.ipc == nullptr || this->dynamic.target_process == NULL) {
			break;
		}
#ifdef SESSION_DEBUG_OPTIONS
		// Job completion relies on the debug loop receiving a thread exit event.
		if (this->dynamic.debug_options.debug_target) {
			break;
		}
#endif

		auto header = (WonderLeakSharedMemory*)this->dynamic.ipc->smem();
		if (header == nullptr) {
			break;
		}

		LPTHREAD_START_ROUTINE callback_function = nullptr;
		void* callback_param = nullptr;

		switch (_type)
		{
		case SessionJobType::sjSnapshot:
			callback_function = (LPTHREAD_START_ROUTINE)header->config.callbacks.snapshot_generate_remote;
			// Note: We can optionally specify a snapshot name via callback_param (note: the callback_param must be in target address space).
			break;
		case SessionJobType::sjSnapshotThenTerminate:
			// we force this to be false as we are performing the snapshot on termination vis this job.
			// as we terminate() with TerminateProcess() our WonderLeakHook will not get the opportunity 
			// to unload, so it wont perform the snapshot on termination. Clearing this config option
			// prevents an unexpected snapshot if of WonderLeakHook somehow unloads.
			header->config.options.snapshot_on_termination = false;
			callback_function = (LPTHREAD_START_ROUTINE)header->config.callbacks.snapshot_generate_remote;
			break;
		default:
			break;
		}

		if (callback_function == nullptr) {
			break;
		}

		SessionJob job(_type);

		auto job_thread = CreateRemoteThread(this->dynamic.target_process, nullptr, 0, callback_function, callback_param, CREATE_SUSPENDED, &job.tid);
		if (job_thread == NULL) {
			break;
		}

		this->dynamic.session_jobs.emplace_back(std::move(job));

		auto resumed = ResumeThread(job_thread);

		CloseHandle(job_thread);

		if (resumed == static_cast<DWORD>(-1)) {
			this->dynamic.session_jobs.pop_back();
			break;
		}
		return true;
	} while (0);

	return false;
}

bool Session::hasJobs(void)
{
	std::lock_guard<std::mutex> guard(this->dynamic.mutex);

	bool result = !this->dynamic.session_jobs.empty();

	return result;
}

bool Session::updateDynamicBuildingStats(WonderLeakStat& _building_stats)
{
	std::lock_guard<std::mutex> guard(this->dynamic.mutex);

	_building_stats = this->dynamic.building_stats;

	return true;
}

bool Session::updateDynamicWonderLeakStats(const double& _mac_timestamp, Util::ScrollingBuffer& _mac_count, Util::ScrollingBuffer& _mac_sz)
{
	bool success = false;

	std::lock_guard<std::mutex> guard(this->dynamic.mutex);

	if (this->dynamic.ipc != nullptr)
	{
		auto header = (WonderLeakSharedMemory*)this->dynamic.ipc->smem();
		if (header != nullptr)
		{
			_mac_count.update(
				(Util::ScrollingBuffer::data_t)_mac_timestamp,
				(Util::ScrollingBuffer::data_t)(__int64)header->stats.memory_allocation_current.count
			);

			_mac_sz.update(
				(Util::ScrollingBuffer::data_t)_mac_timestamp,
				(Util::ScrollingBuffer::data_t)(__int64)header->stats.memory_allocation_current.sz
			);

			success = true;
		}
	}

	return success;
}

std::string Session::getSessionFile(void)
{
	return this->dynamic.session_file;
}

bool Session::save(std::string& _session_file, SessionFileFormat _format)
{
	bool success = false;

	try
	{
		std::unique_ptr<nlohmann::json> json = std::make_unique<nlohmann::json>();

		(*json)[APPLICATION_TITLE]["major"] = APPLICATION_VERSION_MAJOR;
		(*json)[APPLICATION_TITLE]["minor"] = APPLICATION_VERSION_MINOR;
		(*json)[APPLICATION_TITLE]["patch"] = APPLICATION_VERSION_PATCH;
		(*json)[APPLICATION_TITLE]["arch"] = APPLICATION_NATIVE_ARCH;

		(*json)["Session"] = *this;

		if (_format == SessionFileFormat::json)
		{
			auto data = json->dump(-1);
			if (data.empty() ||
				data.size() >= Session::maximumSessionFileSize()) {
				throw std::length_error("session exceeds file-size limit");
			}

			std::ofstream ofs(
				Util::string2wstring(_session_file).c_str(),
				std::ios::binary | std::ios::trunc
			);
			if (!ofs.is_open()) {
				throw std::runtime_error("unable to open session file");
			}
			ofs.write(
				data.data(),
				static_cast<std::streamsize>(data.size())
			);
			ofs.put('\n');
			ofs.close();
			if (!ofs) {
				throw std::runtime_error("unable to write session file");
			}
		}
		else
		{
			DEBUGBREAK_ASSERT(_format == SessionFileFormat::msgpack);

			auto data = nlohmann::json::to_msgpack(*json);
			if (data.empty() ||
				data.size() > Session::maximumSessionFileSize()) {
				throw std::length_error("session exceeds file-size limit");
			}

			std::ofstream ofs(
				Util::string2wstring(_session_file).c_str(),
				std::ios::binary | std::ios::trunc
			);
			if (!ofs.is_open()) {
				throw std::runtime_error("unable to open session file");
			}

			ofs.write(
				reinterpret_cast<const char*>(data.data()),
				static_cast<std::streamsize>(data.size())
			);
			ofs.close();
			if (!ofs) {
				throw std::runtime_error("unable to write session file");
			}
		}

		this->dynamic.session_file = _session_file;

		this->dynamic.dirty = false;

		success = true;
	}
	catch (...) {
		success = false;
	}

	return success;
}

std::shared_ptr<Session> Session::load(const std::string& _session_file, const std::atomic<bool>& _abort)
{
	std::shared_ptr<Session> result = nullptr;

	try
	{
		std::unique_ptr<nlohmann::json> json = std::make_unique<nlohmann::json>();

		std::ifstream ifs(Util::string2wstring(_session_file).c_str(), std::ios::binary);
		if (!ifs.is_open()) {
			return nullptr;
		}

		ifs.seekg(0, std::ios::end);

		auto end = ifs.tellg();
		if (end <= 0 ||
			static_cast<uint64_t>(end) > Session::maximumSessionFileSize() ||
			static_cast<uint64_t>(end) > (uint64_t)SIZE_MAX)
		{
			return nullptr;
		}

		auto length = static_cast<size_t>(end);
		std::vector<uint8_t> data(length);
		ifs.seekg(0, std::ios::beg);
		ifs.read(
			reinterpret_cast<char*>(data.data()),
			static_cast<std::streamsize>(length)
		);
		if (!ifs || static_cast<size_t>(ifs.gcount()) != length || _abort) {
			return nullptr;
		}

		size_t first = 0;
		if (data.size() >= 3 &&
			data[0] == 0xEF &&
			data[1] == 0xBB &&
			data[2] == 0xBF) {
			first = 3;
		}
		while (first < data.size() &&
			(data[first] == ' ' ||
				data[first] == '\t' ||
				data[first] == '\r' ||
				data[first] == '\n')) {
			first++;
		}
		if (first == data.size()) {
			return nullptr;
		}

		auto input_format =
			(data[first] == '{' || data[first] == '[') ?
				nlohmann::json::input_format_t::json :
				nlohmann::json::input_format_t::msgpack;
		BoundedJsonSax sax(*json, _abort);
		if (!nlohmann::json::sax_parse(
				data.begin(),
				data.end(),
				&sax,
				input_format,
				true
			) || _abort) {
			return nullptr;
		}

		if (!json->is_object() ||
			!json->contains("Session") ||
			!(*json)["Session"].is_object()) {
			return nullptr;
		}

		result = std::make_shared<Session>();

		result->dynamic.session_file = _session_file;

		result->dynamic.loaded = true;

		json->at("Session").get_to(*result.get());

		DEBUGBREAK_ASSERT(result->dynamic.loaded == true);
		if (!result->validateLoadedData()) {
			return nullptr;
		}

		if (_abort) {
			return nullptr;
		}

		size_t session_index = 0;

		for (auto& snapshot : result->snapshots)
		{
			snapshot->session = result.get();

			snapshot->session_index = session_index++;

			if (_abort) {
				return nullptr;
			}
		}

		result->setState(ProfilingState::psReady);

		result->dynamic.dirty = false;

		// Note: building the Session below may set dirty=true if something changed,
		// such as the external module path which may effect ModuleInfo::external and 
		// backtrace TRACE_METADATA::flags.
		result->build();

		if (_abort) {
			return nullptr;
		}
	}
	catch (...)
	{
		result.reset();
	}

	return result;
}

bool Session::validateLoadedData(void) const
{
	static constexpr size_t maximum_persistent_string_size =
		1024ULL * 1024ULL;
	static constexpr size_t maximum_entries =
		4ULL * 1024ULL * 1024ULL;
	static constexpr size_t maximum_filter_items = 64ULL * 1024ULL;

	if (this->target_exe.empty() ||
		this->target_exe.size() > maximum_persistent_string_size ||
		this->command_line.size() > maximum_persistent_string_size ||
		this->current_dir.size() > maximum_persistent_string_size ||
		this->enviroment.size() > maximum_persistent_string_size ||
		this->module_map.size() > maximum_entries ||
		this->backtrace_map.size() > maximum_entries ||
		this->snapshots.size() > maximum_entries ||
		this->thread_name_map.size() > maximum_entries ||
		this->userleaktypes_map.size() > maximum_entries ||
		this->stats.memory_allocation_total.count < 0 ||
		this->stats.memory_allocation_total.sz < 0 ||
		this->stats.memory_allocation_current.count < 0 ||
		this->stats.memory_allocation_current.sz < 0) {
		return false;
	}

	auto valid_symbols = [](
		const std::shared_ptr<Symbols>& _symbols,
		uint64_t _module_base,
		uint64_t _module_size
	)->bool
	{
		return _symbols == nullptr ||
			_symbols->validate(_module_base, _module_size);
	};

	for (const auto& pair : this->module_map)
	{
		auto& range = pair.first;
		auto& module = pair.second;
		if (module.size == 0 ||
			module.base > UINT64_MAX - (module.size - 1) ||
			range.getA() != module.base ||
			range.getB() != module.base + module.size - 1 ||
			(module.bits != 32 && module.bits != 64) ||
			module.mode < ModuleMode::mmUnknown ||
			module.mode >= ModuleMode::mmMAX ||
			module.path.empty() ||
			module.path.size() > maximum_persistent_string_size ||
			module.name.empty() ||
			module.name.size() > maximum_persistent_string_size ||
			(module.symbols != nullptr &&
				module.symbols->getSymbolType() == SymbolType::stInternal) ||
			!valid_symbols(
				module.symbols,
				module.base,
				module.size
			)) {
			return false;
		}
	}

	for (const auto& pair : this->backtrace_map)
	{
		auto backtrace = pair.second;
		if (pair.first == BACKTRACE_HASH_NONE ||
			backtrace == nullptr ||
			backtrace->refs == 0 ||
			backtrace->count == 0 ||
			backtrace->count > LEAK_BACKTRACE_MAX ||
			(backtrace->flags &
				~(BACKTRACE_FLAGS_EXTERNAL | BACKTRACE_FLAGS_IGNORE)) != 0) {
			return false;
		}
	}

	for (const auto& pair : this->thread_name_map)
	{
		if (pair.first == INVALID_THREAD_ID ||
			pair.second.empty() ||
			pair.second.size() > maximum_persistent_string_size) {
			return false;
		}
	}

	for (const auto& pair : this->userleaktypes_map)
	{
		if (pair.first < WonderLeakLeakType::ltUserTypes ||
			pair.second.empty() ||
			pair.second.size() > maximum_persistent_string_size) {
			return false;
		}
	}

	auto valid_table_column = [](AllocationColumnID _id)->bool {
		return _id >= AllocationColumnID::AllocationColumnID_MIN &&
			_id <= AllocationColumnID::AllocationColumnID_MAX;
	};
	const uint32_t valid_leak_flags =
		LEAK_FLAGS_FREED |
		LEAK_FLAGS_REALLOCATED |
		LEAK_FLAGS_IGNORE_VIA_API |
		LEAK_FLAGS_IGNORE_VIA_SRC |
		LEAK_FLAGS_COMPARETO_ADDED |
		LEAK_FLAGS_COMPARETO_REMOVED |
		LEAK_FLAGS_COMPARETO_EQUAL |
		LEAK_FLAGS_NOSOURCE;

	for (const auto& snapshot : this->snapshots)
	{
		if (snapshot == nullptr ||
			snapshot->timestamp == 0 ||
			snapshot->name.size() > maximum_persistent_string_size ||
			snapshot->memoryleak_map.size() > maximum_entries ||
			snapshot->filter.items.size() > maximum_filter_items ||
			!snapshot->filter.isValid() ||
			!valid_table_column(snapshot->group_by) ||
			snapshot->group_by == AllocationColumnID_Count ||
			!valid_table_column(snapshot->sort_by)) {
			return false;
		}

		for (const auto& filter : snapshot->filter.items)
		{
			if (filter.value.size() > maximum_persistent_string_size) {
				return false;
			}
		}

		for (const auto& leak_group : snapshot->memoryleak_map)
		{
			for (const auto& leak : leak_group.second)
			{
				if (leak.type == WonderLeakLeakType::ltNone ||
					leak.tid == INVALID_THREAD_ID ||
					leak.hash != leak_group.first ||
					leak.data_sz > sizeof(SnapshotMemoryLeak::data) ||
					(leak.flags & ~valid_leak_flags) != 0) {
					return false;
				}
				if (leak.type >= WonderLeakLeakType::ltUserTypes &&
					this->userleaktypes_map.find(leak.type) ==
						this->userleaktypes_map.end()) {
					return false;
				}
			}
		}
	}

	return (this->internal_symbols == nullptr ||
			this->internal_symbols->getSymbolType() ==
				SymbolType::stInternal) &&
		valid_symbols(this->internal_symbols, 0, 0);
}

size_t Session::compare(std::shared_ptr<Snapshot> _snapshotA, std::shared_ptr<Snapshot> _snapshotB)
{
	if (_snapshotA == nullptr || _snapshotB == nullptr) {
		return INVALID_SNAPSHOT_INDEX;
	}

	if (_snapshotA->isCompared() || _snapshotB->isCompared()) {
		return INVALID_SNAPSHOT_INDEX;
	}

	// as snapshots as sequential, always compare the older snapshot (A) against the newer snapshot (B).
	if (_snapshotA->getSnapshotTimestamp() > _snapshotB->getSnapshotTimestamp()) {
		std::swap(_snapshotA, _snapshotB);
	}

	// copy the A snapshotC, to avoid performing an unnessacary copy of the A
	// memoryleakgroups_vec, we move this vector into a tmp, perform the copy
	// then move the vector back.

	auto tmp = std::move(_snapshotA->memoryleakgroups_vec);

	auto snapshotC = std::make_shared<Snapshot>(*_snapshotA);

	_snapshotA->memoryleakgroups_vec = std::move(tmp);

	// as we moved _snapshotA->memoryleakgroups_vec before the copy we can expect this to be empty.
	DEBUGBREAK_ASSERT(snapshotC->memoryleakgroups_vec.empty());

	// flag this snapshot as being a compared snapshot.
	snapshotC->compared = true;

	for (auto& pairB : _snapshotB->memoryleak_map)
	{
		auto it = snapshotC->memoryleak_map.find(pairB.first);

		if (it == snapshotC->memoryleak_map.end())
		{
			auto it2 = snapshotC->memoryleak_map.insert(
				std::make_pair(
					pairB.first,
					pairB.second
				)
			).first;

			for (auto& leak : it2->second) {
				leak.flags |= LEAK_FLAGS_COMPARETO_ADDED;
			}
		}
		else
		{
			// With stack capture disabled all allocations share one bucket.
			// Index the copied list once instead of repeatedly scanning a copy of B.
			std::unordered_multimap<uint64_t, SnapshotMemoryLeak*> unmatched;
			unmatched.reserve(it->second.size());
			for (auto& allocation : it->second) {
				unmatched.emplace(allocation.aid, &allocation);
			}
			for (const auto& allocation : pairB.second)
			{
				auto match = unmatched.find(allocation.aid);
				if (match == unmatched.end()) {
					it->second.emplace_back(allocation).flags |= LEAK_FLAGS_COMPARETO_ADDED;
				}
				else {
					match->second->flags |= LEAK_FLAGS_COMPARETO_EQUAL;
					unmatched.erase(match);
				}
			}
			for (auto& entry : unmatched) {
				entry.second->flags |= LEAK_FLAGS_COMPARETO_REMOVED;
			}
		}
	}

	// if a list of leaks in A has no call stach hash in B then we wont
	// process it above, so we process them here as removed.
	for (auto& pairA : snapshotC->memoryleak_map)
	{
		auto it = _snapshotB->memoryleak_map.find(pairA.first);

		if (it != _snapshotB->memoryleak_map.end()) {
			continue;
		}

		for (auto& allocationA : pairA.second) {
			allocationA.flags |= LEAK_FLAGS_COMPARETO_REMOVED;
		}
	}

	snapshotC->build();

	snapshotC->setSnapshotName(Util::string_format("Compare %s to %s", _snapshotA->getSnapshotName().c_str(), _snapshotB->getSnapshotName().c_str()));

	this->snapshots.emplace_back(snapshotC);

	snapshotC->session_index = this->snapshots.size() - 1;

	this->dynamic.dirty = true;

	return snapshotC->session_index;
}

bool Session::destroy(std::shared_ptr<Snapshot> _snapshot)
{
	if (_snapshot != nullptr)
	{
		for (auto it = this->snapshots.begin(); it != this->snapshots.end(); ++it)
		{
			if (*it == _snapshot)
			{
				auto it_erase = it++;

				for (; it != this->snapshots.end(); ++it) {
					(*it)->session_index--;
				}

				this->snapshots.erase(it_erase);

				this->dynamic.dirty = true;

				return true;
			}
		}
	}

	return false;
}

void Session::addBuildingCancelEvent(HANDLE _event)
{
	if (_event == NULL) {
		return;
	}

	std::lock_guard<std::mutex> guard(this->dynamic.mutex);

	this->dynamic.building_cancel_events.emplace_back(_event);

	if (!this->dynamic.building) {
		SetEvent(_event);
	}
}

void Session::removeBuildingCancelEvent(HANDLE _event)
{
	if (_event == NULL) {
		return;
	}

	std::lock_guard<std::mutex> guard(this->dynamic.mutex);

	for (auto it = this->dynamic.building_cancel_events.begin(), max_it = this->dynamic.building_cancel_events.end(); it != max_it; ++it)
	{
		if (*it == _event)
		{
			this->dynamic.building_cancel_events.erase(it);
			break;
		}
	}
}

void Session::signalBuildingCancelEvents(void)
{
	std::lock_guard<std::mutex> guard(this->dynamic.mutex);

	for (auto& evnt : this->dynamic.building_cancel_events) {
		SetEvent(evnt);
	}
}

const char* Session::getSymbolTypeName(Symbols* _symbols)
{
	if (_symbols != nullptr) {
		return _symbols->getSymbolTypeName();
	}

	if (this->internal_symbols != nullptr) {
		return this->internal_symbols->getSymbolTypeName();
	}

	return nullptr;
}

bool Session::getSymbol(Symbols* _symbols, uint64_t _va, const std::string*& _orig_symname, const std::string*& _demangled_symname, uint64_t& _addend)
{
	if (_symbols != nullptr) {
		return _symbols->getSymbol(_va, _orig_symname, _demangled_symname, _addend);
	}

	if (this->internal_symbols != nullptr) {
		return this->internal_symbols->getSymbol(_va, _orig_symname, _demangled_symname, _addend);
	}

	return false;
}

bool Session::getSymbolSrcLine(Symbols* _symbols, uint64_t _va, const std::string*& _logical_src_file, const std::string*& _physical_src_file, uint32_t& _lineno)
{
	if (_symbols != nullptr) {
		return _symbols->getSymbolSrcLine(_va, _logical_src_file, _physical_src_file, _lineno);
	}

	if (this->internal_symbols != nullptr) {
		return this->internal_symbols->getSymbolSrcLine(_va, _logical_src_file, _physical_src_file, _lineno);
	}

	return false;
}

bool Session::getCallStackSymbolValue(uint64_t _backtrace_va, ModuleInfo* _modinfo, const std::string*& _symname, uint64_t& _addend, bool _demangle)
{
	bool success = false;

	do
	{
		uint64_t addend = 0;
		const std::string* orig_symname = nullptr;
		const std::string* demangled_symname = nullptr;

		if (!this->getSymbol(_modinfo == nullptr ? nullptr : _modinfo->symbols.get(), _backtrace_va, orig_symname, demangled_symname, addend)) {
			break;
		}

		auto symname = (_demangle && Settings::get().getCoreDemangle() ? demangled_symname : orig_symname);
		if (symname == nullptr) {
			break;
		}

		if (symname->empty()) {
			break;
		}

		_symname = symname;

		_addend = addend;

		success = true;

	} while (0);

	return success;
}

std::string Session::getCallStackValue(int _id, uint64_t _backtrace_va, ModuleInfo* _modinfo)
{
	std::string result;

	switch (_id)
	{
	case CallstackTableColumnID_Hint:
	{
		if (_modinfo != nullptr)
		{
			if (_modinfo->external) {
				result += LABEL_HINT_EXTERNAL_MODULE;
			}
		}
		else
		{
			result += LABEL_HINT_UNKNOWN_MODULE;
		}

		auto sym_typename = this->getSymbolTypeName(_modinfo == nullptr ? nullptr : _modinfo->symbols.get());
		if (sym_typename != nullptr)
		{
			if (!result.empty()) {
				result += ", ";
			}

			result += sym_typename;
		}

		break;
	}
	case CallstackTableColumnID_Module:
	{
		if (_modinfo == nullptr) {
			result = Util::string_format("0x%" PRIx64, _backtrace_va);
		}
		else {
			result = Util::string_format("%s + 0x%" PRIx64, _modinfo->name.c_str(), _backtrace_va - _modinfo->base);
		}
		break;
	}
	case CallstackTableColumnID_Symbol:
	{
		uint64_t addend = 0;
		const std::string* symname = nullptr;

		if (!this->getCallStackSymbolValue(_backtrace_va, _modinfo, symname, addend)) {
			break;
		}

		if (addend != 0) {
			result = Util::string_format("%s + %" PRIu64, symname->c_str(), addend);
		}
		else {
			result = *symname;
		}

		break;
	}
	case CallstackTableColumnID_Source:
	{
		const std::string* logical_src_file = nullptr;
		const std::string* physical_src_file = nullptr;
		uint32_t src_lineno = 0;

		if (!this->getSymbolSrcLine(_modinfo == nullptr ? nullptr : _modinfo->symbols.get(), _backtrace_va, logical_src_file, physical_src_file, src_lineno)) {
			break;
		}

		if (logical_src_file == nullptr) {
			break;
		}

		if (logical_src_file->empty()) {
			break;
		}

		result = Util::string_format("%s:%" PRIu32, logical_src_file->c_str(), src_lineno);

		break;
	}
	default:
		DEBUGBREAK_ASSERT(0);
		break;
	}

	return result;
}
