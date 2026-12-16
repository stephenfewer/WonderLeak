#include "../Common/pch.h"

#include <io.h>
#include <fcntl.h>
#include <limits>

#include "../Core/Session.h"
#include "../Core/Settings.h"
#include "../Common/Util.h"
#include "../Common/ProcessSecurity.h"

#pragma comment(lib, "WonderLeakCore.lib")

// Reject partial numbers (a name like "1 second" is a snapshot name).
// Keep hexadecimal input, and treat zero-padded decimal values as decimal.
template<typename String, typename Number>
static bool parseNumber(const String& text, Number& value)
{
	if (text.empty() || text[0] < '0' || text[0] > '9') {
		return false;
	}

	const int base = text.size() > 2 && text[0] == '0' && (text[1] == 'x' || text[1] == 'X') ? 16 : 10;
	size_t end = 0;
	uint64_t number = 0;
	if (!Util::stoull(text, number, &end, base) || end != text.size() || number > (std::numeric_limits<Number>::max)()) {
		return false;
	}

	value = static_cast<Number>(number);
	return true;
}

//
// Helper to stop a running session if user enters Ctrl-C.
//
class CtrlC
{
public:

	explicit CtrlC(std::shared_ptr<Session> _session)
	{
		std::lock_guard<std::mutex> guard(mutex);
		CtrlC::session = std::move(_session);

		SetConsoleCtrlHandler(CtrlC::handler, TRUE);
	}

	~CtrlC(void)
	{
		SetConsoleCtrlHandler(CtrlC::handler, FALSE);

		std::lock_guard<std::mutex> guard(mutex);
		CtrlC::session.reset();
	}

private:

	static BOOL WINAPI handler(DWORD type)
	{
		if (type == CTRL_C_EVENT)
		{
			std::lock_guard<std::mutex> guard(mutex);
			if (CtrlC::session != nullptr) {
				CtrlC::session->stopAndWait(true);
			}

			return TRUE;
		}

		return FALSE;
	};

	inline static std::mutex mutex;
	inline static std::shared_ptr<Session> session;
};

void help(void)
{
	fwprintf(stdout, L"Usage: %s [operation] [options]\n", _T(APPLICATION_COMPONENT_FILE));
	fwprintf(stdout, L"Operations:\n");
	fwprintf(stdout, L" -h, --help                                                 Display help information and exit.\n");
	fwprintf(stdout, L" -V, --version                                              Display version information and exit.\n");
	fwprintf(stdout, L" -P, --profile                                              Run the profiler against a target and save the session.\n");
	fwprintf(stdout, L" -Q, --query                                                Load a session file and query it.\n");
	fwprintf(stdout, L"General options:\n");
	fwprintf(stdout, L" -v, --verbose                                              Log output to stdout.\n");
	fwprintf(stdout, L"     --settings <filepath>                                  Load a %s file from <filepath> (Optional).\n", _T(APPLICATION_SETTINGS_FILE));
	fwprintf(stdout, L"Profiling options:\n");
	fwprintf(stdout, L" -X, --target-exitcode                                      Return the target processes exitcode as this processes exitcode once profiling is complete (Optional).\n");
	fwprintf(stdout, L" -S, --session <filepath>                                   Save the profiling session to this <filepath> (Required).\n");
	fwprintf(stdout, L" -D, --current-dir <dirpath>                                Set the target processes current working directory to <dirpath> (Optional).\n");
	fwprintf(stdout, L" -E, --environment <value>                                  Pass the <value> to the target processes environment block (Optional).\n");
	fwprintf(stdout, L"     --profile-enable-all                                   Enable all profiling groups by default (Default).\n");
	fwprintf(stdout, L"     --profile-disable-all                                  Disable all profiling groups by default (Optional).\n");
	fwprintf(stdout, L"     --profile-windows-heap <true|false>                    Enable or disable the Windows Heap profiling group (Optional).\n");
	fwprintf(stdout, L"     --profile-windows-thread-local-storage <true|false>    Enable or disable the Windows TLS profiling group (Optional).\n");
	fwprintf(stdout, L"     --profile-windows-fiber-local-storage <true|false>     Enable or disable the Windows FLS profiling group (Optional).\n");
	fwprintf(stdout, L"     --profile-windows-critical-section <true|false>        Enable or disable the Windows Critical Section profiling group (Optional).\n");
	fwprintf(stdout, L"     --profile-windows-handle <true|false>                  Enable or disable the Windows Handle profiling group (Optional).\n");
	fwprintf(stdout, L"     --profile-borland-heap <true|false>                    Enable or disable the Borland Heap profiling group (Optional).\n");
	fwprintf(stdout, L"     --profile-user-types <true|false>                      Enable or disable the user types profiling group (Optional).\n");
	fwprintf(stdout, L" -C, --call-stack-max <num>                                 Set the maximum depth of recorded call stacks, between 0 and %" PRId32 " (Default %" PRId32 ").\n", LEAK_BACKTRACE_MAX, LEAK_BACKTRACE_MAX);
	fwprintf(stdout, L" -M, --memory-data-size <num>                               Set the maximum amount of bytes to capture for allocated heap memory blocks, between 0 and %" PRIdPTR " (Default %" PRIdPTR ")\n", sizeof(WonderLeakOpcodeData::data.memory_leak_data.leak.data), sizeof(WonderLeakOpcodeData::data.memory_leak_data.leak.data));
	fwprintf(stdout, L"     --ignore-dllload-allocations <true|false>              Enable or disable ignoring allocations performed during a DLL load (Default false).\n");
	fwprintf(stdout, L" -T, --snapshot-on-termination <true|false>                 Enable or disable creating a snapshot upon target process termination (Default true).\n");
	//fwprintf(stdout, L"     --poision-allocate-data <true|false>\n");
	//fwprintf(stdout, L"     --poision-free-data <num>\n");
	//fwprintf(stdout, L"     --poision-allocate-byte <true|false>\n");
	//fwprintf(stdout, L"     --poision-free-byte <num>\n");
	fwprintf(stdout, L"     -- <targetfile> [<arg> ...]                            The <targetfile> to profile. Anything after <targetfile> will be passed as arguments to the target process (Required).\n");
	fwprintf(stdout, L"Query options:\n");
	fwprintf(stdout, L" -S, --session <filepath>                                   Load the profiling session from this <filepath> (Required).\n");
	fwprintf(stdout, L"     --list-snapshots                                       List the snapshots in a session (The number of snapshots listed is returned as the exitcode).\n");
	fwprintf(stdout, L"     --list-allocations <index|name> [<index|name>]         List the allocations in a snapshot specified by <index|name>, or compare two snapshots <index|name> <index|name> and list the results (The first snapshot has an index of 1. The number of allocations listed is returned as the exitcode).\n");
	fwprintf(stdout, L"     --filter-none                                          Do not apply any filters when listing allocations.\n");
	fwprintf(stdout, L"     --filter-default                                       Apply the default filters (specified in the settings file) when listing allocations (Default).\n");
	fwprintf(stdout, L"     --text-include <text>                                  Include any allocation entry containing <text>, otherwise it is excluded. --text-include can be specified multiple times.\n");
	fwprintf(stdout, L"     --text-exclude <text>                                  Exclude any allocation entry containing <text>. --text-exclude can be specified multiple times.\n");
	fwprintf(stdout, L"\nExample #1, profiling a target:\n");
	fwprintf(stdout, L".\\%s -P -S out1.%s -E \"PROFILING=1;FOO=BAR\" -- C:\\work\\MyApp.exe\n", _T(APPLICATION_COMPONENT_FILE), _T(APPLICATION_SESSION_EXTENSION));
	fwprintf(stdout, L"\nExample #2, listing all the allocations in the first snapshot in a session:\n");
	fwprintf(stdout, L".\\%s -Q -S out1.%s --list-allocations 1 --filter-none -v\n", _T(APPLICATION_COMPONENT_FILE), _T(APPLICATION_SESSION_EXTENSION));
	fwprintf(stdout, L"\nExample #3, comparing two snapshots by name and listing the allocations of the comparison that were added:\n");
	fwprintf(stdout, L".\\%s -Q -S out1.%s --list-allocations \"Snap 1\" \"Snap 2\" --filter-default --text-include added -v\n", _T(APPLICATION_COMPONENT_FILE), _T(APPLICATION_SESSION_EXTENSION));
}

enum class CliOperation { coNone = 0, coProfile, coQuery };

enum class CliQueryOperation { qoNone = 0, qoListSnapshots, qoListAllocations };

enum class CliFilterOperation { foNone = 0, foDefault };

//
// WonderLeakCLI
//
int wmain(int argc, wchar_t* argv[])
{
#ifdef _DEBUG
	SetThreadDescription(GetCurrentThread(), L"CLI Main Thread");
#endif

	ProcessSecurity::Settings security_settings;

	security_settings.child_process = false; // we spawn target processes to profile.

	ProcessSecurity::harden(security_settings);

	CliOperation operation = CliOperation::coNone;

	CliQueryOperation query_operation = CliQueryOperation::qoNone;

	CliFilterOperation filter_operation = CliFilterOperation::foDefault;

	std::string session_file;
	std::string settings_file;

	std::string target_exe;

	std::string command_line;

	std::string current_dir;

	std::string environment;

	std::string snapshotA_name;

	std::string snapshotB_name;

	std::vector<std::string> text_include;

	std::vector<std::string> text_exclude;

	WonderLeakConfigOptions options;

	std::mutex mutex;

	bool verbose = false;

	bool enable_target_exitcode = false;

	auto log = [&verbose, &mutex](FILE* _stream, const wchar_t* _format, ...)->void
	{
		if ((!verbose && _stream != stderr) || _format == nullptr) {
			return;
		}

		std::lock_guard<std::mutex> guard(mutex);

		va_list args;

		va_start(args, _format);

		_vfwprintf_l(_stream, _format, NULL, args);

		va_end(args);
	};

	// to enable out logging to display unicode charachters, we must enable this mode.
	if (_setmode(_fileno(stdout), _O_U16TEXT) == -1) {
		return EXITCODE_FAILURE;
	}

	if (_setmode(_fileno(stderr), _O_U16TEXT) == -1) {
		return EXITCODE_FAILURE;
	}

#define VALIDATE_SETTING_CLI(CONDITION, ARGS, ...)			if (CONDITION) { log(stderr, ARGS, ##__VA_ARGS__); return EXITCODE_FAILURE; }

	//
	// Parse command line options. (Start at 1 to skip our exe path)
	//

	// Consume option values once, even when they look like switches. Validate
	// the operation afterwards so it can still appear after its options.
	const wchar_t* profile_option = nullptr;
	const wchar_t* query_option = nullptr;
	const std::map<std::wstring, WonderLeakLeakType> groups = {
		{ L"--profile-windows-heap", ltWindowsHeap },
		{ L"--profile-windows-thread-local-storage", lpWindowsTLS },
		{ L"--profile-windows-fiber-local-storage", lpWindowsFLS },
		{ L"--profile-windows-critical-section", lpWindowsCriticalSection },
		{ L"--profile-windows-handle", lpWindowsHandle },
		{ L"--profile-borland-heap", ltBorlandHeap },
		{ L"--profile-user-types", ltUserTypes }
	};
	bool explicit_group[ltMAX] = {};

	for (int idx = 1; idx < argc; idx++)
	{
		if ((wcscmp(argv[idx], L"--help") == 0) || (wcscmp(argv[idx], L"-h") == 0) || (wcscmp(argv[idx], L"/?") == 0))
		{
			help();
			return EXITCODE_SUCCESS;
		}
		else if ((wcscmp(argv[idx], L"--version") == 0) || (wcscmp(argv[idx], L"-V") == 0))
		{
			fwprintf(
				stdout,
				L"%s %" PRIu32 ".%" PRIu32 ".%" PRIu32 " (%s)\n",
				_T(APPLICATION_TITLE),
				APPLICATION_VERSION_MAJOR,
				APPLICATION_VERSION_MINOR,
				APPLICATION_VERSION_PATCH,
				_T(APPLICATION_NATIVE_ARCH)
			);

			return EXITCODE_SUCCESS;
		}
		else if ((wcscmp(argv[idx], L"--verbose") == 0) || (wcscmp(argv[idx], L"-v") == 0))
		{
			verbose = true;
		}
		else if ((wcscmp(argv[idx], L"--profile") == 0) || (wcscmp(argv[idx], L"-P") == 0))
		{
			VALIDATE_SETTING_CLI((operation != CliOperation::coNone), L"You can only specify one operation to perform (-P, --profile).\n");

			operation = CliOperation::coProfile;
		}
		else if ((wcscmp(argv[idx], L"--query") == 0) || (wcscmp(argv[idx], L"-Q") == 0))
		{
			VALIDATE_SETTING_CLI((operation != CliOperation::coNone), L"You can only specify one operation to perform (-Q, --query).\n");

			operation = CliOperation::coQuery;
		}
		else if (wcscmp(argv[idx], L"--profile-enable-all") == 0 || wcscmp(argv[idx], L"--profile-disable-all") == 0)
		{
			profile_option = argv[idx];
			const bool enabled = wcscmp(argv[idx], L"--profile-enable-all") == 0;
			for (const auto& group : groups)
			{
				if (!explicit_group[group.second]) {
					options.enabled_leaks[group.second] = enabled;
				}
			}
		}
		else if (auto group = groups.find(argv[idx]); group != groups.end())
		{
			profile_option = argv[idx];
			VALIDATE_SETTING_CLI(idx + 1 >= argc, L"Missing value for option %s\n", argv[idx]);
			VALIDATE_SETTING_CLI(!Util::stob(argv[idx + 1], options.enabled_leaks[group->second]), L"Invalid value \"%s\" for option %s\n", argv[idx + 1], argv[idx]);
			explicit_group[group->second] = true;
			++idx;
		}
		else if (((wcscmp(argv[idx], L"--target-exitcode") == 0) || (wcscmp(argv[idx], L"-X") == 0)))
		{
			profile_option = argv[idx];

			enable_target_exitcode = true;
		}
		else if ((wcscmp(argv[idx], L"--settings") == 0) && (idx + 1 < argc))
		{
			auto file = Util::wstring2string(argv[++idx]);
			if (Util::isValidFile(file) && Util::resolveFilePath(file)) {
				settings_file = std::move(file);
			}
		}
		else if (((wcscmp(argv[idx], L"--session") == 0) || (wcscmp(argv[idx], L"-S") == 0)) && (idx + 1 < argc))
		{
			session_file = Util::wstring2string(argv[++idx]);
		}
		else if (((wcscmp(argv[idx], L"--current-dir") == 0) || (wcscmp(argv[idx], L"-D") == 0)) && (idx + 1 < argc))
		{
			profile_option = argv[idx];

			current_dir = Util::wstring2string(argv[++idx]);

			VALIDATE_SETTING_CLI(!Util::isValidDirectory(current_dir), L"Invalid directory \"%s\" for option %s", argv[idx], argv[idx-1]);
		}
		else if (((wcscmp(argv[idx], L"--environment") == 0) || (wcscmp(argv[idx], L"-E") == 0)) && (idx + 1 < argc))
		{
			profile_option = argv[idx];

			if (!environment.empty() && environment.back() != ENVIROMENT_VARIABLE_DELIMINATOR) {
				environment += ENVIROMENT_VARIABLE_DELIMINATOR;
			}
			environment += Util::wstring2string(argv[++idx]);
		}
		else if (((wcscmp(argv[idx], L"--call-stack-max") == 0) || (wcscmp(argv[idx], L"-C") == 0)) && (idx + 1 < argc))
		{
			profile_option = argv[idx];

			uint32_t value = 0;

			VALIDATE_SETTING_CLI(!parseNumber(std::wstring(argv[idx + 1]), value), L"Invalid value \"%s\" for option %s", argv[idx + 1], argv[idx]);

			VALIDATE_SETTING_CLI(!Settings::validateUILastSessionOptionsCallStackMax(value), L"Invalid value \"%s\" for option %s", argv[idx + 1], argv[idx]);

			options.backtrace_max = value;

			++idx;
		}
		else if (((wcscmp(argv[idx], L"--memory-data-size") == 0) || (wcscmp(argv[idx], L"-M") == 0)) && (idx + 1 < argc))
		{
			profile_option = argv[idx];

			uint64_t value = 0;

			VALIDATE_SETTING_CLI(!parseNumber(std::wstring(argv[idx + 1]), value), L"Invalid value \"%s\" for option %s", argv[idx + 1], argv[idx]);

			VALIDATE_SETTING_CLI(!Settings::validateUILastSessionOptionsMemoryDataSize(value), L"Invalid value \"%s\" for option %s", argv[idx + 1], argv[idx]);

			options.memory_leak_data_maxsz = value;

			++idx;
		}
		else if ((wcscmp(argv[idx], L"--ignore-dllload-allocations") == 0) && (idx + 1 < argc))
		{
			profile_option = argv[idx];

			bool value = false;

			VALIDATE_SETTING_CLI(!Util::stob(argv[idx + 1], value), L"Invalid value \"%s\" for option %s", argv[idx + 1], argv[idx]);

			VALIDATE_SETTING_CLI(!Settings::validateUILastSessionOptionsIgnoreDllLoadAllocations(value), L"Invalid value \"%s\" for option %s", argv[idx + 1], argv[idx]);

			options.ignore_dllload_allocations = value;

			++idx;
		}
		else if (((wcscmp(argv[idx], L"--snapshot-on-termination") == 0) || (wcscmp(argv[idx], L"-T") == 0)) && (idx + 1 < argc))
		{
			profile_option = argv[idx];

			bool value = false;

			VALIDATE_SETTING_CLI(!Util::stob(argv[idx + 1], value), L"Invalid value \"%s\" for option %s", argv[idx + 1], argv[idx]);

			VALIDATE_SETTING_CLI(!Settings::validateUILastSessionOptionsSnapshotOnTermination(value), L"Invalid value \"%s\" for option %s", argv[idx + 1], argv[idx]);

			options.snapshot_on_termination = value;

			++idx;
		}
		else if (wcscmp(argv[idx], L"--list-snapshots") == 0)
		{
			query_option = argv[idx];

			query_operation = CliQueryOperation::qoListSnapshots;
		}
		else if ((wcscmp(argv[idx], L"--list-allocations") == 0) && (idx + 1 < argc))
		{
			query_option = argv[idx];
			
			snapshotA_name = Util::wstring2string(argv[++idx]);
			snapshotB_name.clear();

			VALIDATE_SETTING_CLI(snapshotA_name.empty(), L"Empty snapshot index/name.\n");

			if (idx + 1 < argc)
			{
				snapshotB_name = Util::wstring2string(argv[idx + 1]);

				VALIDATE_SETTING_CLI(snapshotB_name.empty(), L"Empty snapshot index/name.\n");

				if (snapshotB_name.front() == L'-') {
					snapshotB_name.clear();
				}
				else {
					++idx;
				}
			}

			query_operation = CliQueryOperation::qoListAllocations;
		}
		else if (wcscmp(argv[idx], L"--filter-none") == 0)
		{
			query_option = argv[idx];

			filter_operation = CliFilterOperation::foNone;
		}
		else if (wcscmp(argv[idx], L"--filter-default") == 0)
		{
			query_option = argv[idx];

			filter_operation = CliFilterOperation::foDefault;
		}
		else if ((wcscmp(argv[idx], L"--text-include") == 0) && (idx + 1 < argc))
		{
			query_option = argv[idx];

			text_include.emplace_back(Util::wstring2string(argv[++idx]));
		}
		else if ((wcscmp(argv[idx], L"--text-exclude") == 0) && (idx + 1 < argc))
		{
			query_option = argv[idx];

			text_exclude.emplace_back(Util::wstring2string(argv[++idx]));
		}
		else if ((wcscmp(argv[idx], L"--") == 0) && (idx + 1 < argc))
		{
			profile_option = argv[idx];

			target_exe = Util::wstring2string(argv[++idx]);

			VALIDATE_SETTING_CLI(!Util::resolveFilePath(target_exe), L"Failed to resolve the target file.\n");

			VALIDATE_SETTING_CLI(!Util::isValidFile(target_exe), L"Target is not a valid file.\n");

			for (auto i = idx + 1; i < argc; i++) {
				command_line += Util::quoteArgument(Util::wstring2string(argv[i])) + " ";
			}

			// stop processing arguments.
			break;
		}
		else
		{
			VALIDATE_SETTING_CLI(true, L"Unknown option %s\n", argv[idx]);
		}
	}

	VALIDATE_SETTING_CLI((operation == CliOperation::coNone), L"You must specify the operation to perform (-P, --profile or -Q, --query).\n");
	VALIDATE_SETTING_CLI(profile_option && operation != CliOperation::coProfile, L"You can only use %s if you are profiling (-P, --profile).\n", profile_option);
	VALIDATE_SETTING_CLI(query_option && operation != CliOperation::coQuery, L"You can only use %s if you are querying (-Q, --query).\n", query_option);

	Settings::get(settings_file);

	if (operation == CliOperation::coProfile)
	{
		VALIDATE_SETTING_CLI(target_exe.empty(), L"No target specified.\n");

		if (current_dir.empty()) {
			VALIDATE_SETTING_CLI(!Util::getSpecialDirectory(Util::SpecialDirectories::sdCurrentDirectory, current_dir), L"Failed to get current directory (-D, --current-dir).\n");
		}
		else {
			VALIDATE_SETTING_CLI(!Util::resolveFilePath(current_dir), L"Failed to resolve the current directory (-D, --current-dir).\n");
		}

		VALIDATE_SETTING_CLI(!Util::resolveFilePath(session_file), L"Failed to resolve the session file (-S, --session).\n");

		VALIDATE_SETTING_CLI(session_file.empty(), L"No session file specified (-S, --session).\n");

		//
		// Create a new session.
		//

		// We must set the current dir to app_path if Detours uses rundll32 for a wow64 process.
		std::string app_path;

		if (!Util::getSpecialDirectory(Util::SpecialDirectories::sdApplication, app_path))
		{
			log(stderr, L"Failed to get application path.\n");
			return EXITCODE_FAILURE;
		}

		if (SetCurrentDirectoryW(Util::string2wstring(app_path).c_str()) == FALSE)
		{
			log(stderr, L"Failed to set the current directory.\n");
			return EXITCODE_FAILURE;
		}

		std::shared_ptr<Session> session = std::make_shared<Session>(
			target_exe,
			command_line,
			current_dir,
			environment,
			options,
			[&log](LogLevel _level, std::string& _message)->void
			{
				// Session::log() callers append a \n so we dont add another one here.
				log(_level == LogLevel::error ? stderr : stdout, L"%s", Util::string2wstring(_message).c_str());
			}
		);

		if (!session->start(nullptr, nullptr))
		{
			log(stderr, L"Failed to start session.\n");

			return EXITCODE_FAILURE;
		}

		log(stdout, L"Started new session for target '%s'...\n", Util::string2wstring(target_exe).c_str());

		{
			CtrlC ctrlc(session);
			session->wait();
		}

		// start() starts the profiling thread. The target launch itself can fail.
		if (!session->getTargetPID()) {
			return EXITCODE_FAILURE;
		}

		//
		// Process the results.
		//
		if (!session->save(session_file, SessionFileFormat::msgpack))
		{
			log(stderr, L"Failed to save session to file '%s'.\n", Util::string2wstring(session_file).c_str());

			return EXITCODE_FAILURE;
		}

		log(stdout, L"Finished. Saved session to file '%s'.\n", Util::string2wstring(session_file).c_str());

		return (enable_target_exitcode ? session->getTargetExitCode() : EXITCODE_SUCCESS);
	}
	else if (operation == CliOperation::coQuery)
	{
		VALIDATE_SETTING_CLI(!Util::resolveFilePath(session_file), L"Failed to resolve the session file (-S, --session).\n");

		VALIDATE_SETTING_CLI(session_file.empty(), L"No session file specified (-S, --session).\n");

		std::atomic<bool> abort = false;

		auto session = Session::load(session_file, abort);
		if (session == nullptr)
		{
			log(stderr, L"Failed to load the session.\n");

			return EXITCODE_FAILURE;
		}

		if (query_operation == CliQueryOperation::qoListSnapshots)
		{
			if (!verbose) {
				return static_cast<int>(session->countSnapshots());
			}

			for (auto& snapshot : session->getSnapshots())
			{
				log(stdout, L"Snapshot #%" PRIuPTR":\n", snapshot->getSessionIndex() + 1);

				log(stdout, L"\tName: %s\n", Util::string2wstring(snapshot->getSnapshotName()).c_str());

				log(stdout, L"\tTimestamp: %s\n", Util::string2wstring(Util::timestamp2date(snapshot->getSnapshotTimestamp())).c_str());

				log(stdout, L"\tAllocation Count: %" PRIuPTR "\n", snapshot->getLeakCount());
			}

			return static_cast<int>(session->countSnapshots());
		}
		else if (query_operation == CliQueryOperation::qoListAllocations)
		{
			size_t snapshotA_index = INVALID_SNAPSHOT_INDEX;
			size_t snapshotB_index = INVALID_SNAPSHOT_INDEX;

			if (!parseNumber(snapshotA_name, snapshotA_index)) {
				snapshotA_index = session->getSnapshot1BasedIndex(snapshotA_name);
			}

			if (snapshotA_index == INVALID_SNAPSHOT_INDEX)
			{
				log(stderr, L"Failed to get the snapshot \"%s\".\n", Util::string2wstring(snapshotA_name).c_str());
					
				return EXITCODE_FAILURE;
			}
			
			if (!snapshotB_name.empty())
			{
				if (!parseNumber(snapshotB_name, snapshotB_index)) {
					snapshotB_index = session->getSnapshot1BasedIndex(snapshotB_name);
				}

				if (snapshotB_index == INVALID_SNAPSHOT_INDEX)
				{
					log(stderr, L"Failed to get the snapshot \"%s\".\n", Util::string2wstring(snapshotB_name).c_str());

					return EXITCODE_FAILURE;
				}
			}
			
			if (snapshotA_index == snapshotB_index)
			{
				log(stderr, L"You must specify two different snapshots.\n");

				return EXITCODE_FAILURE;
			}

			auto snapshot = session->getSnapshot(snapshotA_index - 1);
			if (snapshot == nullptr)
			{
				log(stderr, L"Failed to get the snapshot at index %" PRIuPTR ".\n", snapshotA_index);

				return EXITCODE_FAILURE;
			}

			if (snapshotB_index != INVALID_SNAPSHOT_INDEX)
			{
				auto snapshotB = session->getSnapshot(snapshotB_index - 1);

				if (snapshotB == nullptr)
				{
					log(stderr, L"Failed to get the snapshot at index %" PRIuPTR ".\n", snapshotB_index);

					return EXITCODE_FAILURE;
				}

				auto snapshotC_index = session->compare(snapshot, snapshotB);
				if (snapshotC_index == INVALID_SNAPSHOT_INDEX)
				{
					log(stderr, L"Failed to compare snapshot at index %" PRIuPTR " against snapshot at index %" PRIuPTR ".\n", snapshotA_index, snapshotB_index);

					return EXITCODE_FAILURE;
				}

				snapshot = session->getSnapshot(snapshotC_index);
				if (snapshot == nullptr)
				{
					log(stderr, L"Failed to get the compared snapshot.\n");

					return EXITCODE_FAILURE;
				}
			}

			SnapshotFilter filters{};

			if (filter_operation == CliFilterOperation::foDefault)
			{
				filters = Settings::get().getCoreDefaultSnapshotFilter();

				// Snapshot::build disables this rule when no allocation has source.
				// Applying the current settings must preserve that exception even
				// when the saved session used a different set of filters.
				const auto& no_source = SnapshotFilter::ExcludeNoSourceFilterItem;
				if (std::find(filters.items.begin(), filters.items.end(), no_source) != filters.items.end())
				{
					bool has_source = false;
					snapshot->forLeaks([&has_source](const SnapshotMemoryLeak& leak)
					{
						has_source = (leak.flags & LEAK_FLAGS_NOSOURCE) == 0;
						return !has_source;
					});
					if (!has_source) {
						filters.disable(no_source);
					}
				}
			}

			// A count without filters needs neither regrouping nor row formatting.
			const bool count_only = !verbose && text_include.empty() && text_exclude.empty();
			if (count_only && filters.enabled() == 0) {
				return static_cast<int>(snapshot->getLeakCount());
			}

			snapshot->filterMemoryLeakGroupsVector(AllocationColumnID::AllocationColumnID_Type, filters, false);

			size_t count = 0;
			size_t allocation_idx = 0;

			for (auto& leak_group : snapshot->getMemoryLeakGroupsVector())
			{
				if (count_only)
				{
					count += leak_group.second.size();
					continue;
				}

				for (auto& leak : leak_group.second)
				{
					auto allocation_text = Util::string_format("Allocation #%" PRIuPTR":\n", ++allocation_idx);

					for (int id = AllocationColumnID::AllocationColumnID_MIN; id <= AllocationColumnID::AllocationColumnID_MAX; id++)
					{
						if (id == AllocationColumnID::AllocationColumnID_Count) {
							continue;
						}

						auto str = snapshot->getLeakValueString(*leak, (AllocationColumnID)id);

						allocation_text += Util::string_format("\t%s: %s\n", SnapshotFilter::AllocationColumnIDNames[id], str.c_str());
					}

					auto bt = session->getBacktrace(leak->hash);
					if (bt != nullptr)
					{
						allocation_text += "\tCall Stack:\n";

						ModuleInfo* prev_modinfo = nullptr;

						for (uint16_t bt_idx = 0; bt_idx < bt->count; bt_idx++)
						{
							auto modinfo = session->getModule(bt->backtrace[bt_idx], prev_modinfo);

							if (modinfo == nullptr)
							{
								allocation_text += Util::string_format("\t\t0x%" PRIx64 ", , \n", bt->backtrace[bt_idx]);
							}
							else
							{
								prev_modinfo = modinfo;
								auto mod_txt = session->getCallStackValue(CallstackTableColumnID_Module, bt->backtrace[bt_idx], modinfo);
								auto sym_txt = session->getCallStackValue(CallstackTableColumnID_Symbol, bt->backtrace[bt_idx], modinfo);
								auto src_txt = session->getCallStackValue(CallstackTableColumnID_Source, bt->backtrace[bt_idx], modinfo);

								allocation_text += Util::string_format("\t\t%s, %s, %s\n",
									mod_txt.c_str(),
									sym_txt.c_str(),
									src_txt.c_str()
								);
							}
						}
					}

					bool include = text_include.empty();

					for (auto& text : text_include)
					{
						if (allocation_text.find(text) != std::string::npos)
						{
							include = true;
							break;
						}
					}

					if (include)
					{
						bool exclude = false;

						for (auto& text : text_exclude)
						{
							if (allocation_text.find(text) != std::string::npos)
							{
								exclude = true;
								break;
							}
						}

						if (!exclude)
						{
							if (verbose) {
								log(stdout, L"%s\n", Util::string2wstring(allocation_text).c_str());
							}

							count++;
						}
					}
				}
			}

			return static_cast<int>(count);
		}
	}

	return EXITCODE_FAILURE;
}
