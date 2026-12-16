#include "../Common/pch.h"
#include "../Common/Util.h"
#include "../Core/Session.h"
#include "../Core/Settings.h"

#pragma comment(lib, "WonderLeakCore.lib")

#define EXITCODE_FAILURE		-1
#define EXITCODE_SUCCESS		0

#define TEST_FOLDER				"test\\"
#define TEST_CPP				"\\test.cpp"
#define TEST_PAS				"\\test.pas"
#define TEST_CS					"\\test.cs"
#define TEST_RS					"\\test.rs"

// https://docs.microsoft.com/en-us/windows/console/console-virtual-terminal-sequences
#define ESCAPE_RED(TXT)			"\x1B[31m"##TXT"\x1B[0m"
#define ESCAPE_GREEN(TXT)		"\x1B[32m"##TXT"\x1B[0m"
#define ESCAPE_YELLOW(TXT)		"\x1B[33m"##TXT"\x1B[0m"

bool verbose = false;

std::string include_filter;

bool skip_optional_rad = false;

class RAIISourcePaths
{
public:

	RAIISourcePaths(std::string _src_path) : orig_src_paths(Settings::get().getSymbolsSourceSearchPaths())
	{
		auto pos = _src_path.find_last_of('\\');
		if (pos != std::string::npos) {
			_src_path = _src_path.substr(0, pos);
		}

		if (!_src_path.empty())
		{
			std::string tmp_src_paths = this->orig_src_paths;

			if (!tmp_src_paths.empty()) {
				tmp_src_paths += SOURCE_SEARCH_PATHS_DELIMINATOR;
			}

			tmp_src_paths += _src_path;

			Settings::get().setSymbolsSourceSearchPaths(tmp_src_paths);
		}
	}

	~RAIISourcePaths(void) {
		Settings::get().setSymbolsSourceSearchPaths(this->orig_src_paths);
	}

protected:
	std::string orig_src_paths;
};

void log(FILE* _stream, const char* _format, ...)
{
	if (_format == nullptr) {
		return;
	}

	va_list args;

	va_start(args, _format);

	if (_stream == stderr) {
		fprintf(_stream, "\x1B[31m");
	}

	auto timestamp_start = Util::timestamp();

	fprintf(_stream, "[%" PRIu32 ", %s] ", GetCurrentProcessId(), Util::timestamp2date(timestamp_start).c_str());

	if (_stream == stderr) {
		fprintf(_stream, "Error: ");
	}

	_vfprintf_l(_stream, _format, NULL, args);

	if (_stream == stderr) {
		fprintf(_stream, "\x1B[0m");
	}

	va_end(args);

	// CI redirects stdout to a pipe. Preserve the last complete line even
	// if a Debug assertion stops the runner before normal CRT shutdown.
	fflush(_stream);
};

size_t testcases = 0;

int test_against_build(size_t _test_bits, const std::string& _out_dir, const std::string& _solution_dir)
{
	// path to the test bins: ./WonderLeak/build/x64/Debug/
	if (!Util::isValidDirectory(_out_dir))
	{
		log(stderr, "isValidDirectory _out_dir=%s (%s:%" PRIu32 ")\n", _out_dir.c_str(), __FILE__, __LINE__);
		return EXITCODE_FAILURE;
	}

	// path to the test project folders: ./WonderLeak/tests/
	std::string test_path = _solution_dir;

	test_path += TEST_FOLDER;

	if (!Util::isValidDirectory(test_path))
	{
		log(stderr, "isValidDirectory test_path=%s (%s:%" PRIu32 ")\n", test_path.c_str(), __FILE__, __LINE__);
		return EXITCODE_FAILURE;
	}

	test_path += "*.*";

	WIN32_FIND_DATAW find_data = { 0 };

	// enumerate test project folders...
	auto find_handle = FindFirstFileW(Util::string2wstring(test_path).c_str(), &find_data);
	if (find_handle == INVALID_HANDLE_VALUE)
	{
		log(stderr, "FindFirstFileW test_path=%s (%s:%" PRIu32 ")\n", test_path.c_str(), __FILE__, __LINE__);
		return EXITCODE_FAILURE;
	}

	do
	{
		if ((find_data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != FILE_ATTRIBUTE_DIRECTORY) {
			continue;
		}

		if (wcscmp(find_data.cFileName, L".") == 0)
			continue;

		if (wcscmp(find_data.cFileName, L"..") == 0)
			continue;

		auto test = [&](void)->bool
		{
			const auto project = Util::wstring2string(find_data.cFileName);
			const bool rad = project == "TestBCB" || project == "TestDelphi";
			if (rad && skip_optional_rad)
			{
				log(stdout, "" ESCAPE_YELLOW("Warning") ": Skipping optional RAD Studio fixture '%s'.\n", project.c_str());
				return true;
			}

#ifdef _WIN64
			// These projects only build the solution platform. All other fixtures also build Win32.
			if (_test_bits == 32 && (project == "TestSession" || project == "TestRust" || project == "TestDotNet")) {
				return true;
			}
#endif

			std::string test_src_path;
			for (auto suffix : { TEST_CPP, TEST_PAS, TEST_CS, TEST_RS })
			{
				auto path = _solution_dir + TEST_FOLDER + project + suffix;
				if (Util::isValidFile(path))
				{
					test_src_path = path;
					break;
				}
			}
			if (test_src_path.empty()) {
				return true;
			}

			// RAD Studio uses the bitness as part of the extension.
			const auto test_exe_path = _out_dir + project + (rad ? "." : "") + std::to_string(_test_bits) + ".exe";
			if (!include_filter.empty() && test_exe_path.find(include_filter) == std::string::npos)
			{
				log(stdout, "" ESCAPE_YELLOW("Warning") ": Skipping '%s' due to include filter '%s'...\n", test_exe_path.c_str(), include_filter.c_str());
				return true;
			}

			if (!Util::isValidFile(test_exe_path))
			{
				log(stderr, "Missing test executable '%s'.\n", test_exe_path.c_str());
				return false;
			}

			std::ifstream test_src_data_stream(Util::string2wstring(test_src_path).c_str());
			if (!test_src_data_stream)
			{
				log(stderr, "Cannot open test source '%s'.\n", test_src_path.c_str());
				return false;
			}

			std::string src_line_text;

			uint32_t current_line = 1;

			typedef struct _LEAK_TEST
			{
				std::string test_txt;

				std::string test_name;

				uint32_t test_lineno;

				std::string leak_type_name;

				uint64_t leak_sz;

				uint32_t leak_lineno_min;

				uint32_t leak_lineno_max;

				bool test_falsepositive;

				bool test_sawleak;

				bool skip;

				_LEAK_TEST(
					const std::string& _test_txt, 
					const std::string& _test_name,
					uint32_t _test_lineno, 
					const std::string& _leak_type_name, 
					uint64_t _leak_sz, 
					uint32_t _leak_lineno_min, 
					uint32_t _leak_lineno_max,
					bool _test_falsepositive, 
					bool _skip
				)
				{
					this->test_txt = _test_txt;
					this->test_name = _test_name;
					this->test_lineno = _test_lineno;
					this->leak_type_name = _leak_type_name;
					this->leak_sz = _leak_sz;
					this->leak_lineno_min = _leak_lineno_min;
					this->leak_lineno_max = _leak_lineno_max;
					this->test_falsepositive = _test_falsepositive;
					this->test_sawleak = false;
					this->skip = _skip;
				}

				_LEAK_TEST(const _LEAK_TEST& _other) = default; // default copy constructor.

				_LEAK_TEST& operator=(const _LEAK_TEST& _other) = default; // default copy operator.

				_LEAK_TEST(_LEAK_TEST&& _other) = default; // default move constructor

				_LEAK_TEST& operator=(_LEAK_TEST&& _other) = default; // default move operator

			} LEAK_TEST;

			std::vector<LEAK_TEST> leak_tests;

			struct {
				bool profile_only;
				uint32_t snapshots;
			} test_config = { false, 1 };

			while (std::getline(test_src_data_stream, src_line_text))
			{
				do
				{
					auto extract = [](std::string& _line, const char* _start, const char* _end, std::string& _result) -> bool
					{
						do
						{
							size_t begin_pos = _line.find(_start);
							if (begin_pos == std::string::npos) {
								break;
							}

							begin_pos += strlen(_start);

							size_t end_pos = _line.find(_end, begin_pos);
							if (end_pos == std::string::npos) {
								break;
							}

							if (end_pos <= begin_pos) {
								break;
							}

							_result = _line.substr(begin_pos, end_pos - begin_pos);

							return true;

						} while (0);

						return false;
					};

					std::string config_text;
					if (extract(src_line_text, "[TEST-CONFIG-BEGIN]", "[TEST-CONFIG-END]", config_text)) 
					{
						std::string option_text;
						if (extract(config_text, "@option=", " ", option_text))
						{
							if (option_text == "profile_only") {
								test_config.profile_only = true;
							}
						}

						std::string snapshots_text;
						if (extract(config_text, "@snapshots=", " ", snapshots_text)) 
						{
							if (!Util::stoul(snapshots_text, test_config.snapshots)) 
							{
								log(stderr, "could not parse @snapshots= (%s:%" PRIu32 ")\n", __FILE__, __LINE__);
								return false;
							}
						}

						break;
					}

					std::string test_text;
					if (!extract(src_line_text, "[TEST-BEGIN]", "[TEST-END]", test_text)) {
						break;
					}

					std::string test_name;
					if (!extract(test_text, "@name=\"", "\"", test_name))
					{
						log(stderr, "no @name= found (%s:%" PRIu32 ")\n", __FILE__, __LINE__);
						return false;
					}

					std::string test_leak_type_name;
					if (!extract(test_text, "@type=\"", "\"", test_leak_type_name))
					{
						log(stderr, "no @type= found (%s:%" PRIu32 ")\n", __FILE__, __LINE__);
						return false;
					}

					// optional
					std::string test_sz;
					if (!extract(test_text, "@sz=", " ", test_sz))
					{
						if (_test_bits == 64) {
							extract(test_text, "@sz64=", " ", test_sz);
						}
						else if (_test_bits == 32) {
							extract(test_text, "@sz32=", " ", test_sz);
						}
					}

					uint64_t sz = UINT64_MAX;
					if(!test_sz.empty())
					{
						if (test_sz == "sizeof(void*)") {
							sz = ((_test_bits == 64) ? 8 : 4);
						}
						else if (test_sz == "sizeof(CRITICAL_SECTION)") {
							sz = ((_test_bits == 64) ? 40 : 24);
						}
						else if (!Util::stoull(test_sz, sz))
						{
							log(stderr, "invalid @sz=%s (%s:%" PRIu32 ")\n", test_sz.c_str(), __FILE__, __LINE__);
							return false;
						}
					}

					std::string test_line;
					if (!extract(test_text, "@line=", " ", test_line))
					{
						if (_test_bits == 64) {
							extract(test_text, "@line64=", " ", test_line);
						}
						else if (_test_bits == 32) {
							extract(test_text, "@line32=", " ", test_line);
						}
					}

					bool skip = false;
					std::string test_skip;
					if (extract(test_text, "@skip=", " ", test_skip))
					{
						if ((test_skip == "x86") && (_test_bits == 32)) {
							skip = true;
						}
						else if ((test_skip == "x64") && (_test_bits == 64)) {
							skip = true;
						}
					}

					if (test_line.empty())
					{
						log(stderr, "no @line= found (%s:%" PRIu32 ")\n", __FILE__, __LINE__);
						return false;
					}

					enum class LineOperation { loNone = 0, loStatic, loForward, loBackwards, loApproximate };

					LineOperation lineop = LineOperation::loStatic;

					if (test_line == "none")
					{
						lineop = LineOperation::loNone;
					}
					else if (test_line.front() == '+')
					{
						lineop = LineOperation::loForward;

						test_line = test_line.substr(1);
					}
					else if (test_line.front() == '-')
					{
						lineop = LineOperation::loBackwards;

						test_line = test_line.substr(1);
					}
					else if (test_line.front() == '~')
					{
						lineop = LineOperation::loApproximate;

						test_line = test_line.substr(1);
					}

					uint32_t delta = 0;

					if (lineop != LineOperation::loNone)
					{
						if (!Util::stoul(test_line, delta))
						{
							log(stderr, "invalid @line=%s (%s:%" PRIu32 ")\n", test_line.c_str(), __FILE__, __LINE__);
							return false;
						}
					}

					uint32_t expected_lineno_min = 0;
					uint32_t expected_lineno_max = 0;

					if (lineop == LineOperation::loNone)
					{
						expected_lineno_min = UINT32_MAX;
						expected_lineno_max = UINT32_MAX;
					}
					else if (lineop == LineOperation::loForward)
					{
						expected_lineno_min = current_line + delta;
						expected_lineno_max = current_line + delta;
					}
					else if (lineop == LineOperation::loBackwards)
					{
						expected_lineno_min = current_line - delta;
						expected_lineno_max = current_line - delta;
					}
					else if (lineop == LineOperation::loApproximate)
					{
						expected_lineno_min = current_line;
						expected_lineno_max = current_line + delta;
					}
					else
					{
						expected_lineno_min = delta;
						expected_lineno_max = delta;
					}

					bool test_falsepositive = false;

					// a false positive test is a leak we *dont* expect to see.
					if (test_text.find("@falsepositive") != std::string::npos) {
						test_falsepositive = true;
					}

					leak_tests.emplace_back(
						test_text,
						test_name,
						current_line,
						test_leak_type_name,
						sz,
						expected_lineno_min,
						expected_lineno_max,
						test_falsepositive,
						skip
					);

				} while (0);

				current_line++;

			} // while (std::getline(test_src_data_stream, src_line_text))

			if (!test_src_data_stream.eof() || (test_config.profile_only && leak_tests.empty()))
			{
				log(stderr, "Cannot read test annotations in '%s'.\n", test_src_path.c_str());
				return false;
			}
			auto spawn = [&_out_dir](
				const std::string& _application,
				const std::string& _arguments
			)->int
			{
				int result = EXITCODE_FAILURE;

				STARTUPINFOW si = { 0 };

				PROCESS_INFORMATION pi = { 0 };

				si.cb = sizeof(si);
				auto applicationW =
					Util::string2wstring(_application);
				auto commandW = Util::string2wstring(
					"\"" + _application + "\"" + _arguments
				);
				auto output_directoryW =
					Util::string2wstring(_out_dir);

				log(stdout, "Running %s%s\n", _application.c_str(), _arguments.c_str());
				if (CreateProcessW(
					applicationW.c_str(),
					commandW.data(),
					nullptr,
					nullptr,
					FALSE,
					0,
					nullptr,
					output_directoryW.c_str(),
					&si,
					&pi
				))
				{
					WaitForSingleObject(pi.hProcess, INFINITE);

					DWORD exit_code = 0;

					if (GetExitCodeProcess(pi.hProcess, &exit_code)) {
						result = (int)exit_code;
					}

					CloseHandle(pi.hThread);

					CloseHandle(pi.hProcess);
				}

				return result;

			};

			// XXX: A mechanism to get the testcase name from the index would be nice.

			if (!test_config.profile_only)
			{
				// query the number of testcases...
				auto testcase_count =
					spawn(test_exe_path, " /count");
				if (testcase_count <= 0)
				{
					log(stderr, "'%s' -> testcase_count (%" PRId32 ") <= 0\n", test_exe_path.c_str(), testcase_count);
					return false;
				}

				// first we run each testcase in the EXE directly, so all test run, this will catch any RELEASE_ASSERTs that are triggered.
				for (auto i = 0; i < testcase_count; i++)
				{
					std::string test_arguments =
						" /testcase " + std::to_string(i + 1);

					if (verbose) {
						test_arguments += " /verbose";
					}

					auto exitcode =
						spawn(test_exe_path, test_arguments);
					auto test_exe_cmd =
						test_exe_path + test_arguments;

					if (exitcode == EXITCODE_SUCCESS)
					{
						testcases++;

						log(stdout, "Test " ESCAPE_GREEN("PASS") " - %s\n", test_exe_cmd.c_str());
					}
					else
					{
						// here the test EXE either asserted and returned -1, or an exception (eg. access violation)
						// occured and we get the exception code.
						log(stdout, "Test " ESCAPE_RED("FAIL") " - %s - (exitcode=0x%08" PRIx32 " (%" PRIu32 "))\n", test_exe_cmd.c_str(), (DWORD)exitcode, exitcode);

						log(stderr, "Testcase failed (%s:%" PRIu32 ")\n", __FILE__, __LINE__);
						return false;
					}

				} // for (auto i = 0; i < testcase_count; i++)
			}

			// If we have explicit tests for leaks, run the profiler here (in one go against all testcases in the EXE) and verify the leaks are identified.
			if (!leak_tests.empty())
			{
				if (test_config.snapshots == 0) 
				{
					log(stderr, "@snapshots == 0 (%s:%" PRIu32 ")\n", __FILE__, __LINE__);
					return false;
				}

				// add in this testcases source path so Core can read the source files for ignore tags when symbols only specify a relative path (ie. TD32).
				RAIISourcePaths p(test_src_path);

				WonderLeakConfigOptions options;

				options.snapshot_on_termination = true;

				std::function<void(LogLevel, std::string&)> session_log;
				if (verbose)
				{
					session_log = [](LogLevel, std::string& _message)
					{
						fputs(_message.c_str(), stdout);
					};
				}
				
				log(stdout, "Profiling %s\n", test_exe_path.c_str());
				auto session = std::make_shared<Session>(
					test_exe_path,
					"",
					_out_dir,
					"",
					options,
					session_log
					);

				if (!session->start(nullptr, nullptr))
				{
					log(stderr, "Failed to start Session for '%s' (%s:%" PRIu32 ")\n", test_exe_path.c_str(), __FILE__, __LINE__);
					return false;
				}

				session->wait();

				if (session->getTargetExitCode() != EXITCODE_SUCCESS)
				{
					log(stdout, "Test " ESCAPE_RED("FAIL") " - %s - (exitcode=0x%08" PRIx32 " (%" PRIu32 "))\n", test_exe_path.c_str(), session->getTargetExitCode(), session->getTargetExitCode());

					log(stderr, "Testcase failed (%s:%" PRIu32 ")\n", __FILE__, __LINE__);
					return false;
				}

				if (session->countSnapshots() != test_config.snapshots)
				{
					log(stderr, "Unexpected number of snapshots %" PRIuPTR " != % " PRIu32 " for this session (%s:%" PRIu32 ")\n", session->countSnapshots(), test_config.snapshots, __FILE__, __LINE__);
					return false;
				}

				const auto& snapshot = session->getSnapshot(test_config.snapshots - 1);

				for (auto& test : leak_tests)
				{
					if (test.skip) {
						continue;
					}

					unsigned matches = 0;
					const bool size_only = test.leak_lineno_min == UINT32_MAX;
					if (size_only && test.leak_sz == UINT64_MAX)
					{
						log(stderr, "Missing @sz for @line=none in '%s'.\n", test.test_name.c_str());
						return false;
					}

					snapshot->forLeaks(
						[&](const SnapshotMemoryLeak& _leak)->bool
						{
							do
							{
								if ((_leak.flags & (LEAK_FLAGS_IGNORE_VIA_API | LEAK_FLAGS_IGNORE_VIA_SRC)) != 0 ||
									(test.leak_sz != UINT64_MAX && _leak.sz != test.leak_sz) ||
									session->getLeakTypeName(_leak.type) != test.leak_type_name) {
									break;
								}

								// Size-only expectations require exactly one match, or none for a freed allocation.
								if (size_only) {
									return ++matches < 2;
								}

								auto bt = session->getBacktrace(_leak.hash);
								if (bt == nullptr) {
									break;
								}

								ModuleInfo* prev_modinfo = nullptr;

								for (size_t i = 0; i < bt->count; i++)
								{
									auto modinfo = session->getModule(bt->backtrace[i], prev_modinfo);

									if (modinfo != nullptr) {
										prev_modinfo = modinfo;
									}

									const std::string* logical_src_file = nullptr;
									const std::string* physical_src_file = nullptr;
									uint32_t src_lineno = 0;

									if (!session->getSymbolSrcLine(
										modinfo == nullptr ? nullptr : modinfo->symbols.get(),
										bt->backtrace[i],
										logical_src_file,
										physical_src_file,
										src_lineno
									)) {
										continue;
									}

									if (logical_src_file == nullptr) {
										continue;
									}

									if (logical_src_file->compare(test_src_path) != 0)
									{
										std::string test_src_file_name;

										// Some symbols (eg. TD32 from bcc32.exe) will only give us a path
										// relative to the projects solution directory, not an absolute path,
										// so we fall back to testing the file name here instead.
										auto pos = test_src_path.find_last_of('\\');
										if (pos != std::string::npos) {
											test_src_file_name = test_src_path.substr(pos + 1);
										}

										if (test_src_file_name.empty()) {
											continue;
										}

										std::string logical_src_file_name;

										pos = logical_src_file->find_last_of('\\');
										if (pos == std::string::npos) {
											logical_src_file_name = *logical_src_file;
										}
										else {
											logical_src_file_name = logical_src_file->substr(pos + 1);
										}

										if (logical_src_file_name.empty()) {
											continue;
										}

										if (logical_src_file_name.compare(test_src_file_name) != 0) {
											continue;
										}
									}

									if (src_lineno < test.leak_lineno_min || src_lineno > test.leak_lineno_max) {
										continue;
									}

									test.test_sawleak = true;
									return false;
								}
							} while (0);

							return true;
						}
					);

					if (size_only) {
						test.test_sawleak = test.test_falsepositive ? matches != 0 : matches == 1;
					}

				} // for (auto& test : leak_tests)

				for (auto& test : leak_tests)
				{
					if (test.skip) {
						continue;
					}

					if ((!test.test_sawleak && (test.test_falsepositive == false)) ||
						(test.test_sawleak && (test.test_falsepositive == true)))
					{
						log(stdout, "Test " ESCAPE_RED("FAIL") " - %s!%" PRIu32 " ->%s\n", test_src_path.c_str(), test.test_lineno, test.test_txt.c_str());
						log(stderr, "Testcase '%s' failed (%s:%" PRIu32 ")\n", test.test_name.c_str(), __FILE__, __LINE__);
						return false;
					}
					else
					{
						testcases++;

						log(stdout, "Test " ESCAPE_GREEN("PASS") " - %s!%" PRIu32 " ->%s\n", test_src_path.c_str(), test.test_lineno, test.test_txt.c_str());
					}
				}
			}

			// XXX: When we have CLI, we should do the same as above but through the CLI.

			// XXX: run all testcase in one go (single process)
			// XXX: when we support child processes, run with /createchild, for each single testcase, and all in one.

			return true;

		}; // auto test = [&](void)->bool

		if (!test())
		{
			FindClose(find_handle);

			return EXITCODE_FAILURE;
		}

	} while (FindNextFileW(find_handle, &find_data) != 0);

	const auto error = GetLastError();
	FindClose(find_handle);
	if (error != ERROR_NO_MORE_FILES)
	{
		log(stderr, "Fixture discovery failed with error %lu.\n", error);
		return EXITCODE_FAILURE;
	}

	return EXITCODE_SUCCESS;
}

int wmain(int argc, wchar_t* argv[])
{
#ifdef _DEBUG
	SetThreadDescription(GetCurrentThread(), L"Tests Main Thread");
#endif

	std::string out_dir = OUT_DIR;
	std::string solution_dir = SOLUTION_DIR;

	for (decltype(argc) i = 1; i < argc; i++)
	{
		if (wcscmp(argv[i], L"/verbose") == 0) {
			verbose = true;
		}
		else if (wcscmp(argv[i], L"/include") == 0 && i + 1 < argc && *argv[i + 1]) {
			include_filter = Util::wstring2string(argv[++i]);
		}
		else if (wcscmp(argv[i], L"/out_dir") == 0 && i + 1 < argc) {
			out_dir = Util::wstring2string(argv[++i]);
		}
		else if (wcscmp(argv[i], L"/solution_dir") == 0 && i + 1 < argc) {
			solution_dir = Util::wstring2string(argv[++i]);
		}
		else if (wcscmp(argv[i], L"/skip_optional_rad") == 0) {
			skip_optional_rad = true;
		}
		else {
			log(stderr, "Invalid or incomplete argument '%ls'.\n", argv[i]);
			return EXITCODE_FAILURE;
		}
	}

	// Resolve relative paths before changing the current directory below.
	if (!Util::resolveFilePath(out_dir) || !Util::isValidDirectory(out_dir))
	{
		log(stderr, "/out_dir is not a valid directory: %s\n", out_dir.c_str());
		return EXITCODE_FAILURE;
	}

	if (!Util::resolveFilePath(solution_dir) || !Util::isValidDirectory(solution_dir))
	{
		log(stderr, "/solution_dir is not a valid directory: %s\n", solution_dir.c_str());
		return EXITCODE_FAILURE;
	}
	if (out_dir.back() != '\\') {
		out_dir += '\\';
	}
	if (solution_dir.back() != '\\') {
		solution_dir += '\\';
	}
	if (!SetEnvironmentVariableW(
			L"WONDERLEAK_TEST_SOURCE_ROOT",
			Util::string2wstring(solution_dir).c_str()
		))
	{
		log(stderr, "Unable to publish the test source root.\n");
		return EXITCODE_FAILURE;
	}

	std::string app_path;

	if (!Util::getSpecialDirectory(Util::SpecialDirectories::sdApplication, app_path))
	{
		log(stderr, "Failed to get sdApplication path.\n");
		return EXITCODE_FAILURE;
	}

	// we must set the current dir to app_path if Detours uses rundll32 for a wow64 process
	if (SetCurrentDirectoryW(Util::string2wstring(app_path).c_str()) == FALSE)
	{
		log(stderr, "SetCurrentDirectoryW(\"%s\") failed (%s:%" PRIu32 ")\n", app_path.c_str(), __FILE__, __LINE__);
		return EXITCODE_FAILURE;
	}

	// we set the application directory as an enviroment var, so test processes we spawn will use the expected
	// applicaiton dir (Util::getSpecialDirectory will look for WONDERLEAK_APPLICATION_PATH_ENV).
	// this lets us run a release build of WonderLeakTests and an /out_dir of Debug build tests, but tests
	// like TestSession will use the release build path when looking for WonderLeakHook.
	if (SetEnvironmentVariableW(_T(WONDERLEAK_APPLICATION_PATH_ENV), Util::string2wstring(app_path).c_str()) == FALSE)
	{
		log(stderr, "Failed to set WONDERLEAK_APPLICATION_PATH_ENV enviroemnt variable.\n");
		return EXITCODE_FAILURE;
	}

	// WonderLeakCore will resolve the WonderLeakHook location via sdApplication which we have controlled above.
	// Some Tests will look for other tests, their current dir is explicitly specified to out_dir via spawn() or Session().

	// Use the fixture PDBs even on a fresh CI host. Do not inherit the
	// desktop profile's symbol servers or save test paths to that profile.
	auto& settings = Settings::get(out_dir + "WonderLeakTests.settings.json");
	settings.reset();
	settings.setSymbolsPDBUseNTSymbolPath(false);
	settings.setSymbolsPDBCustomNTSymbolPath(out_dir);

	auto timestamp_start = Util::timestamp();

	// For x64 we run the x64 WonderLeakCLI.exe against both the x64 tests exe's and the x86 test exe's
	// For x86 we only run x86 WonderLeakCLI.exe against x86 test exe's.

	int ret = EXITCODE_FAILURE;

#ifdef _WIN64
	ret = test_against_build(64, out_dir, solution_dir);
	if (ret != EXITCODE_SUCCESS) {
		return ret;
	}
#endif

	ret = test_against_build(32, out_dir, solution_dir);
	if (ret != EXITCODE_SUCCESS) {
		return ret;
	}

	if (!include_filter.empty())
	{
		log(stderr, "Unable to succeed as an include filter was used.\n", __FILE__, __LINE__);
		return EXITCODE_FAILURE;
	}

	if (testcases == 0)
	{
		log(stderr, "No test cases ran.\n");
		return EXITCODE_FAILURE;
	}

	log(stdout, "All %" PRIuPTR " testcases completed successfully in %s.\n", testcases, Util::timestamp2duration(timestamp_start, Util::timestamp()).c_str());
	return EXITCODE_SUCCESS;
}
