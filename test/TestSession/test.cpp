#include "../../src/Common/pch.h"

// Note: We define WONDERLEAK_CLI for this project so we get the expected PCH headers needed to link against WonderLeakCore.

#include "../test_main.h"

#include "../../src/Core/BorlandDemangle.h"
#include "../../src/Core/Session.h"
#include "../../src/Core/Settings.h"
#include "../../src/Core/Symbols.h"
#include "../../src/Core/trace_core.h"
#include "../../src/Common/Hash.h"
#include "../../src/Common/IPCServer.h"
#include "../../src/Common/Util.h"

#pragma comment(lib, "WonderLeakCore.lib")

#ifdef _WIN64
#define TESTWINHEAP_EXE	"TestWinHeap64.exe"
#else
#define TESTWINHEAP_EXE	"TestWinHeap32.exe"
#endif

std::string getTestRepository(void)
{
	auto repository_length = GetEnvironmentVariableA(
		"WONDERLEAK_TEST_SOURCE_ROOT",
		nullptr,
		0
	);
	RELEASE_ASSERT(repository_length > 1);
	std::vector<char> repository_buffer(repository_length);
	RELEASE_ASSERT(GetEnvironmentVariableA(
		"WONDERLEAK_TEST_SOURCE_ROOT",
		repository_buffer.data(),
		static_cast<DWORD>(repository_buffer.size())
	) == repository_length - 1);
	std::string repository = repository_buffer.data();
	while (!repository.empty() &&
		(repository.back() == '\\' || repository.back() == '/'))
	{
		repository.pop_back();
	}
	return repository;
}

void TESTCASE_API SessionSaveLoad(void)
{
	std::string session1_file = u8"TestSessionSaveLoad1_\u03A9." APPLICATION_SESSION_EXTENSION;
	std::string session2_file = "TestSessionSaveLoad1_session2." APPLICATION_SESSION_EXTENSION;
	std::string session3_file = u8"TestSessionSaveLoad1_\u03A9_3." APPLICATION_SESSION_EXTENSION;
	std::string current_dir;

	RELEASE_ASSERT(Util::isValidFile(TESTWINHEAP_EXE) == true);

	RELEASE_ASSERT(Util::getSpecialDirectory(Util::SpecialDirectories::sdCurrentDirectory, current_dir) == true);

	WonderLeakConfigOptions options;

	std::shared_ptr<Session> session1 = std::make_shared<Session>(
		TESTWINHEAP_EXE,
		"",
		current_dir,
		"",
		options,
		nullptr
		);

	RELEASE_ASSERT(session1->start(nullptr, nullptr) == true);

	session1->wait();

	RELEASE_ASSERT(session1->getTargetExitCode() == EXITCODE_SUCCESS);

	auto save_load = [](auto _session1, auto& _session1_file, SessionFileFormat _format)->auto
	{
		RELEASE_ASSERT(_session1 != nullptr);

		RELEASE_ASSERT(_session1->save(_session1_file, _format) == true);

		RELEASE_ASSERT(Util::isValidFile(_session1_file) == true);

		std::atomic<bool> abort_load = false;

		auto session2 = Session::load(_session1_file, abort_load);

		RELEASE_ASSERT(abort_load == false);

		RELEASE_ASSERT(session2 != nullptr);

		return session2;
	};

	auto session2 = save_load(session1, session1_file, SessionFileFormat::json);

	// test dynamically generated session1 is equal to its serialized/deserialized session2
	RELEASE_ASSERT(Util::isEqualSharedPtr(session1, session2) == true);

	auto session3 = save_load(session2, session2_file, SessionFileFormat::json);

	// test serialized/deserialized session2 is equal to its serialized/deserialized session3
	RELEASE_ASSERT(Util::isEqualSharedPtr(session2, session3) == true);

	// test dynamically generated session1 is equal to the serialized/deserialized session3 generated from serializing session2.
	RELEASE_ASSERT(Util::isEqualSharedPtr(session1, session3) == true);

	auto session4 = save_load(session3, session3_file, SessionFileFormat::msgpack);

	// test the msgpack loaded session is equal to the session that generated it.
	RELEASE_ASSERT(Util::isEqualSharedPtr(session4, session3) == true);

	std::string invalid_path = ".";
	session4->setDirty();
	RELEASE_ASSERT(!session4->save(invalid_path, SessionFileFormat::json));
	RELEASE_ASSERT(session4->isDirty());
	RELEASE_ASSERT(session4->getSessionFile() == session3_file);

	RELEASE_ASSERT(Util::deleteFile(session1_file) == true);

	RELEASE_ASSERT(Util::deleteFile(session2_file) == true);

	RELEASE_ASSERT(Util::deleteFile(session3_file) == true);
}

void TESTCASE_API SessionStartupStop(void)
{
	struct StartupSession : Session
	{
		using Session::Session;
		bool stopRequested(void)
		{
			std::lock_guard<std::mutex> guard(this->dynamic.mutex);
			return this->dynamic.stop_requested;
		}
	};

	WonderLeakConfigOptions options;
	StartupSession session(TESTWINHEAP_EXE, "", "", "", options, nullptr);
	bool finished = false;
	// Hold startup until the stop request has arrived. The target must never start.
	RELEASE_ASSERT(session.start([&session]()
	{
		auto start = GetTickCount64();
		while (!session.stopRequested()) {
			RELEASE_ASSERT(GetTickCount64() - start < 10000);
			Sleep(1);
		}
	}, [&finished]() { finished = true; }));
	std::thread waiter([&session]() { session.wait(); });
	session.stopAndWait(true);
	waiter.join();
	RELEASE_ASSERT(finished && session.getTargetPID() == 0);
	RELEASE_ASSERT(session.isState(ProfilingState::psReady));
	session.wait();
	session.stopAndWait(false);

	std::string directory(sizeof(WonderLeakConfig::orig_current_dirW) / sizeof(wchar_t), 'a');
	Session too_long(TESTWINHEAP_EXE, "", directory, "", options, nullptr);
	RELEASE_ASSERT(too_long.start(nullptr, nullptr));
	too_long.wait();
	RELEASE_ASSERT(too_long.getTargetPID() == 0);
	RELEASE_ASSERT(too_long.getTargetExitCode() == static_cast<DWORD>(EXITCODE_FAILURE));
}

void TESTCASE_API SessionSettings(void)
{
	struct TestSettings : Settings
	{
		using Settings::settings_file;
		using Settings::dirty;
	};
	const std::string file = u8"TestSessionSettings_\u03A9.json";
	{
		TestSettings settings;
		settings.settings_file = file;
		const std::string data = R"({
			"UI": {"Theme":[], "StartMaximized":false, "LastSession":42,
				"RecentTargetCommandLine":["new",17,"old","new","old"]},
			"Symbols": "invalid",
			"Core": {"DefaultSnapshotFilter": {"items":[], "enabled_count":5}}
		})";
		RELEASE_ASSERT(Util::writeTextFile(file, data, EncodingType::utf8));
		RELEASE_ASSERT(settings.load());
		RELEASE_ASSERT(!settings.getUIStartMaximized());
		RELEASE_ASSERT(settings.getUIRecentTargetCommandLines() == std::list<std::string>({"new", "old"}));
		RELEASE_ASSERT(settings.getUIThemeDark() == settings.defaultUIThemeDark());
		RELEASE_ASSERT(settings.getUILastSessionOptionsCallStackMax() == LEAK_BACKTRACE_MAX);
		RELEASE_ASSERT(!settings.getSymbolsPDBUseSourceServer());
		RELEASE_ASSERT(settings.getCoreDefaultSnapshotFilter() == settings.defaultCoreDefaultSnapshotFilter());
		settings.setUIThemeDark(false);
		settings.addUIRecentTargetCommandLine("new");
		RELEASE_ASSERT(settings.dirty);
		RELEASE_ASSERT(settings.save());
		settings.setUIThemeDark(true);
		RELEASE_ASSERT(settings.load());
		RELEASE_ASSERT(!settings.getUIThemeDark());
		RELEASE_ASSERT(Util::writeTextFile(file, R"({"UI":{
			"Theme":{"UIFontSize":-1, "CodeFontSize":0},
			"LastSession":{"Options":{"CallStackMax":999, "MemoryDataSize":999}}
		}})", EncodingType::utf8));
		RELEASE_ASSERT(settings.load());
		RELEASE_ASSERT(settings.getUIThemeUIFontSize() == settings.defaultUIThemeUIFontSize());
		RELEASE_ASSERT(settings.getUIThemeCodeFontSize() == settings.defaultUIThemeCodeFontSize());
		RELEASE_ASSERT(settings.getUILastSessionOptionsCallStackMax() == LEAK_BACKTRACE_MAX);
		RELEASE_ASSERT(settings.getUILastSessionOptionsMemoryDataSize() == settings.defaultUILastSessionOptionsMemoryDataSize());
		settings.settings_file = ".";
		RELEASE_ASSERT(!settings.save());
	}
	RELEASE_ASSERT(Util::deleteFile(file));
}

void TESTCASE_API SessionLoadPreviousVersions(void)
{
	auto session_dir = getTestRepository() + "\\test\\TestSession\\sessions\\";

	std::string search_path = session_dir + "*." APPLICATION_SESSION_EXTENSION;

	WIN32_FIND_DATAW find_data = { 0 };

	auto find_handle = FindFirstFileW(Util::string2wstring(search_path).c_str(), &find_data);

	RELEASE_ASSERT(find_handle != INVALID_HANDLE_VALUE);

	do
	{
		auto session_file = session_dir + Util::wstring2string(find_data.cFileName);

		std::atomic<bool> abort_load = false;

		auto session = Session::load(session_file, abort_load);

		RELEASE_ASSERT(abort_load == false);

		RELEASE_ASSERT(session != nullptr);

	} while (FindNextFile(find_handle, &find_data) != 0);

	RELEASE_ASSERT(FindClose(find_handle) != FALSE);
}

void TESTCASE_API SessionStackHashCollision(void)
{
	// Force two equal low halves at the wrap boundary. A collision must not
	// alias an older stack or take the reserved "no stack" value.
	const bt_ptr_t frames[] = { 0x100000001ULL, 0x200000001ULL };
	BacktraceMap stacks;
	for (size_t i = 0; i < ARRAYSIZE(frames); ++i)
	{
		uint32_t hash = UINT32_MAX;
		RELEASE_ASSERT(trace_find_stack(stacks, hash, &frames[i], 1) == nullptr);
		RELEASE_ASSERT(hash == (i == 0 ? UINT32_MAX : 1));
		auto trace = static_cast<TRACE_BACKTRACE*>(calloc(1, TRACE_BACKTRACE_SZ(1)));
		RELEASE_ASSERT(trace);
		trace->count = 1;
		trace->backtrace[0] = frames[i];
		stacks.emplace(hash, trace);
	}
	for (size_t i = 0; i < ARRAYSIZE(frames); ++i)
	{
		uint32_t hash = UINT32_MAX;
		auto match = trace_find_stack(stacks, hash, &frames[i], 1);
		RELEASE_ASSERT(match && match->backtrace[0] == frames[i]);
	}
	uint32_t hash = UINT32_MAX;
	RELEASE_ASSERT(!trace_find_stack(stacks, hash, frames, 2) && hash == 2);
	trace_clear_map(stacks);

	// A live stack can change slots when the hook collects the previous
	// occupant. Replay the wire records and check the session keeps one group.
	struct TestServer : IPCServer { using IPCServer::data_stream; };
	auto ipc = std::make_shared<TestServer>();
	std::wstring environment;
	RELEASE_ASSERT(ipc->init(L"TEST_BASE", L"TEST_SIZE", PAGE_SIZE, environment));
	std::unordered_map<uint32_t, uint32_t> remapped;
	auto receive = [&](uint32_t slot, bt_ptr_t frame)
	{
		TRACE_BACKTRACE_INFO info{ 1, slot };
		alignas(TRACE_BACKTRACE) uint8_t bytes[TRACE_BACKTRACE_SZ(1)]{};
		auto trace = reinterpret_cast<TRACE_BACKTRACE*>(bytes);
		trace->refs = 1;
		trace->count = 1;
		trace->backtrace[0] = frame;
		RELEASE_ASSERT(ipc->data_stream->wait_write(&info, sizeof(info)));
		RELEASE_ASSERT(ipc->data_stream->wait_write(bytes, sizeof(bytes)));
		RELEASE_ASSERT(trace_ipc_read_backtrace_map(ipc, 1, stacks, remapped));
		return remapped.count(slot) ? remapped.at(slot) : slot;
	};
	const auto base = FNV_HASH_32(0, frames[0]);
	const auto first = receive(base + 1, frames[1]);
	RELEASE_ASSERT(receive(base, frames[1]) == first);
	RELEASE_ASSERT(receive(base, frames[0]) != first);
	RELEASE_ASSERT(stacks.size() == 2);
	trace_clear_map(stacks);
}

void TESTCASE_API SessionSharedBacktrace(void)
{
	auto path = getTestRepository() + "\\test\\TestSession\\sessions\\Version_0_1_0_64.wdls";
	std::ifstream fixture(Util::string2wstring(path).c_str(), std::ios::binary);
	auto data = nlohmann::json::parse(fixture);
	auto& snapshots = data["Session"]["snapshots"];
	auto& first = snapshots[0];
	auto allocation = first["memoryleak_map"][0][1][0];
	allocation["hash"] = BACKTRACE_HASH_NONE;
	allocation["flags"] = LEAK_FLAGS_NONE;
	allocation["aid"] = 1;
	allocation["sz"] = 100;
	auto second = allocation;
	second["aid"] = 2;
	second["sz"] = 200;
	second["flags"] = LEAK_FLAGS_IGNORE_VIA_API;
	first["memoryleak_map"] = nlohmann::json::array({ { BACKTRACE_HASH_NONE, { allocation, second } } });
	auto next = first;
	next["timestamp"] = first.at("timestamp").get<uint64_t>() + 1;
	next["memoryleak_map"][0][1][0]["aid"] = 3;
	snapshots.push_back(next);

	const std::string file = "TestSessionSharedBacktrace.wdls";
	RELEASE_ASSERT(Util::writeTextFile(file, data.dump(), EncodingType::utf8));
	std::atomic<bool> abort_load = false;
	auto session = Session::load(file, abort_load);
	RELEASE_ASSERT(Util::deleteFile(file));
	RELEASE_ASSERT(session != nullptr);
	auto a = session->getSnapshot(0);
	auto b = session->getSnapshot(1);
	RELEASE_ASSERT(a != nullptr && b != nullptr && a->getLeakCount() == 2);

	SnapshotFilter filter({ FilterItem(AllocationColumnID_Size, fmIs, "100", faInclude, true) }, 1);
	auto& groups = a->getMemoryLeakGroupsVector();
	RELEASE_ASSERT(a->filterMemoryLeakGroupsVector(AllocationColumnID_Type, filter));
	RELEASE_ASSERT(groups.size() == 1 && groups.front().first.group_sz == 100);
	RELEASE_ASSERT(filter.items.front().cached_uint64_t.cached == FilterCached::fcNone);
	auto edited = a->getFilter();
	edited.items.front().value = "200";
	RELEASE_ASSERT(a->filterMemoryLeakGroupsVector(AllocationColumnID_Type, edited));
	RELEASE_ASSERT(groups.size() == 1 && groups.front().first.group_sz == 200);
	edited.items.front().value = "200extra";
	RELEASE_ASSERT(a->filterMemoryLeakGroupsVector(AllocationColumnID_Type, edited));
	RELEASE_ASSERT(groups.empty());

	auto c = session->getSnapshot(session->compare(a, b));
	RELEASE_ASSERT(c != nullptr && c->isCompared() && c->getLeakCount() == 3);
	const uint32_t expected[] = {
		LEAK_FLAGS_NONE, LEAK_FLAGS_COMPARETO_REMOVED,
		LEAK_FLAGS_COMPARETO_EQUAL | LEAK_FLAGS_IGNORE_VIA_API, LEAK_FLAGS_COMPARETO_ADDED
	};
	c->forLeaks([&expected](const SnapshotMemoryLeak& _leak)
	{
		RELEASE_ASSERT(_leak.aid > 0 && _leak.aid < ARRAYSIZE(expected));
		RELEASE_ASSERT(_leak.flags == (expected[static_cast<size_t>(_leak.aid)] | LEAK_FLAGS_NOSOURCE));
		return true;
	});
	RELEASE_ASSERT(a->getLeakCount() == 2 && b->getLeakCount() == 2);
}

void TESTCASE_API SessionRejectMalformedFiles(void)
{
	const std::string session_file = "TestSessionMalformed.wdls";

	auto reject = [&session_file](const std::vector<uint8_t>& _data)->void
	{
		{
			std::ofstream output(session_file, std::ios::binary);
			RELEASE_ASSERT(output.good());
			if (!_data.empty()) {
				output.write(
					reinterpret_cast<const char*>(_data.data()),
					static_cast<std::streamsize>(_data.size())
				);
			}
			RELEASE_ASSERT(output.good());
		}

		std::atomic<bool> abort_load = false;
		auto session = Session::load(session_file, abort_load);
		RELEASE_ASSERT(abort_load == false);
		RELEASE_ASSERT(session == nullptr);
	};

	reject({});
	reject({ '{' });
	reject({ '[', ']' });
	reject({ '{', '"', 'S', 'e', 's', 's', 'i', 'o', 'n', '"', ':', '[', ']', '}' });
	reject({ 0x81, 0xA7, 'S', 'e', 's', 's', 'i', 'o', 'n' });
	reject({ 0xDC, 0xFF, 0xFF });

	auto fixture_path = getTestRepository() +
		"\\test\\TestSession\\sessions\\Version_0_1_0_64.wdls";
	std::ifstream fixture_input(Util::string2wstring(fixture_path).c_str(), std::ios::binary);
	RELEASE_ASSERT(fixture_input.good());
	auto fixture_json = nlohmann::json::parse(fixture_input);
	auto reject_json = [&reject](const nlohmann::json& _json)->void
	{
		auto text = _json.dump();
		reject(std::vector<uint8_t>(text.begin(), text.end()));
	};

	const char* invalid_base64[] = {
		"A",
		"AA=A",
		"AA.A",
		"====",
		"AB=="
	};
	for (const auto value : invalid_base64)
	{
		auto malformed = fixture_json;
		malformed["Session"]["snapshots"][0]["memoryleak_map"]
			[0][1][0]["data"] = value;
		reject_json(malformed);
	}

	{
		auto malformed = fixture_json;
		auto& backtraces = malformed["Session"]["backtrace_map"];
		backtraces.emplace_back(backtraces[0]);
		reject_json(malformed);
	}
	{
		auto malformed = fixture_json;
		malformed["Session"]["backtrace_map"][0][1]["count"] =
			LEAK_BACKTRACE_MAX + 1;
		reject_json(malformed);
	}
	{
		auto malformed = fixture_json;
		malformed["Session"]["snapshots"][0]["timestamp"] = 0;
		reject_json(malformed);
	}
	{
		auto malformed = fixture_json;
		auto& snapshot = malformed["Session"]["snapshots"][0];
		snapshot["group_by"] = AllocationColumnID_Count;
		reject_json(malformed);
		snapshot["group_by"] = AllocationColumnID_Type;
		snapshot["sort_by"] = AllocationColumnID_AnyBacktraceSymbol;
		reject_json(malformed);
		snapshot["sort_by"] = AllocationColumnID_Count;
		snapshot["filter"]["items"][0]["id"] = AllocationColumnID_Count;
		reject_json(malformed);
	}
	{
		auto malformed = fixture_json;
		malformed["Session"]["module_map"][0][1]["symbols"]["sym_map"]
			[0][1][0] = 0;
		reject_json(malformed);
	}

	std::string deep_json = "{\"Session\":";
	for (size_t index = 0; index < 130; index++) {
		deep_json += '[';
	}
	deep_json += '0';
	for (size_t index = 0; index < 130; index++) {
		deep_json += ']';
	}
	deep_json += '}';
	reject(std::vector<uint8_t>(deep_json.begin(), deep_json.end()));

	std::vector<uint8_t> deep_msgpack(130, 0x91);
	deep_msgpack.emplace_back(static_cast<uint8_t>(0xC0));
	reject(deep_msgpack);

	uint32_t random = 0x57444C53;
	for (size_t test_index = 0; test_index < 256; test_index++)
	{
		random = (random * 1664525u) + 1013904223u;
		auto length = (random >> 20) + 1;
		std::vector<uint8_t> data(length);
		for (auto& value : data)
		{
			random = (random * 1664525u) + 1013904223u;
			value = static_cast<uint8_t>(random >> 24);
		}
		reject(data);
	}

	auto fileW = Util::string2wstring(session_file);
	auto file = CreateFileW(
		fileW.c_str(),
		GENERIC_WRITE,
		0,
		nullptr,
		CREATE_ALWAYS,
		FILE_ATTRIBUTE_TEMPORARY,
		nullptr
	);
	RELEASE_ASSERT(file != INVALID_HANDLE_VALUE);
	LARGE_INTEGER oversized = { 0 };
	oversized.QuadPart = Session::maximumSessionFileSize() + 1;
	RELEASE_ASSERT(SetFilePointerEx(file, oversized, nullptr, FILE_BEGIN));
	RELEASE_ASSERT(SetEndOfFile(file));
	RELEASE_ASSERT(CloseHandle(file));

	std::atomic<bool> abort_load = false;
	RELEASE_ASSERT(Session::load(session_file, abort_load) == nullptr);
	RELEASE_ASSERT(Util::deleteFile(session_file));
}

void TESTCASE_API SessionSourceIgnore(void)
{
	const std::string file = "TestSessionSourceIgnore.tmp";
	const auto lang = SourceLang::slCPlusPlus;
	const auto tag = Symbols::srcLangIgnoreTag(lang);
	const auto encoding = EncodingType::utf8_bom3;
	RELEASE_ASSERT(Util::writeTextFile(file, "first\r\n\n \t\r\nlast", encoding));
	RELEASE_ASSERT(!Symbols::srcFileSetIgnore(file, lang, 5));
	RELEASE_ASSERT(Symbols::srcFileSetIgnore(file, lang, 2));
	RELEASE_ASSERT(Symbols::srcFileSetIgnore(file, lang, 2));
	RELEASE_ASSERT(Symbols::srcFileSetIgnore(file, lang, 3));
	RELEASE_ASSERT(Symbols::srcFileSetIgnore(file, lang, 4));
	bool ignored = false;
	RELEASE_ASSERT(Symbols::srcFileGetIgnore(file, lang, 2, ignored) && ignored);
	RELEASE_ASSERT(Symbols::srcFileGetIgnore(file, lang, 1, ignored) && !ignored);
	std::string contents;
	EncodingType actual = EncodingType::utf8;
	RELEASE_ASSERT(Util::readTextFile(file, contents, nullptr, nullptr, &actual));
	RELEASE_ASSERT(actual == encoding);
	RELEASE_ASSERT(contents == "first\r\n" + tag + "\n" + tag + " \t\r\nlast" + tag);
	RELEASE_ASSERT(Util::deleteFile(file));
}

void TESTCASE_API SessionLLVMDemangle(void)
{
	const struct
	{
		std::string mangled;
		std::string expected;
	} tests[] = {
		{ "?foo@@YAHH@Z", "int __cdecl foo(int)" },
		{ "_ZN2wl3fooEi", "wl::foo(int)" },
		{ "__Z3foov", "foo()" },
		{ "?foo@@Y", "?foo@@Y" },
		{ "_ZN2wl", "_ZN2wl" },
		{ "____", "____" },
	};

	Symbols symbols;
	for (size_t index = 0; index < _countof(tests); index++)
	{
		const auto va = static_cast<uint64_t>(index + 1);
		const std::string* original = nullptr;
		const std::string* demangled = nullptr;
		uint64_t addend = UINT64_MAX;

		symbols.addSymbol(va, tests[index].mangled, index);
		RELEASE_ASSERT(symbols.getSymbol(va, original, demangled, addend));
		RELEASE_ASSERT(original != nullptr && *original == tests[index].mangled);
		RELEASE_ASSERT(demangled != nullptr && *demangled == tests[index].expected);
		RELEASE_ASSERT(addend == index);
	}
}

void TESTCASE_API SessionBorlandDemangle(void)
{
	struct DemangleTest
	{
		const char* mangled;
		const char* expected;
	};

	const DemangleTest tests[] = {
		{ "@wl_corpus@nested@free_function$qv", "wl_corpus::nested::free_function()" },
		{ "@wl_corpus@nested@overloaded$qi", "wl_corpus::nested::overloaded(int)" },
		{ "@wl_corpus@nested@overloaded$qd", "wl_corpus::nested::overloaded(double)" },
		{ "@wl_corpus@Widget@$bctr$qv", "wl_corpus::Widget::Widget()" },
		{ "@wl_corpus@Widget@$bctr2$qv", "wl_corpus::Widget::Widget()" },
		{ "@wl_corpus@Widget@$bctr$qrx16wl_corpus@Widget", "wl_corpus::Widget::Widget(wl_corpus::Widget&)" },
		{ "@wl_corpus@Widget@$bctr2$qrx16wl_corpus@Widget", "wl_corpus::Widget::Widget(wl_corpus::Widget&)" },
		{ "@wl_corpus@Widget@$bdtr$qv", "wl_corpus::Widget::~Widget()" },
		{ "@wl_corpus@Widget@$bdtr1$qv", "wl_corpus::Widget::~Widget()" },
		{ "@wl_corpus@Widget@$bdtr2$qv", "wl_corpus::Widget::~Widget()" },
		{ "@wl_corpus@Widget@method$qi", "wl_corpus::Widget::method(int)" },
		{ "@wl_corpus@Widget@const_method$xqpxc", "wl_corpus::Widget::const_method(const char *) const" },
		{ "@wl_corpus@Widget@volatile_method$wql", "wl_corpus::Widget::volatile_method(long) volatile" },
		{ "@wl_corpus@Widget@cv_method$xwqv", "wl_corpus::Widget::cv_method() const volatile" },
		{ "@wl_corpus@Widget@cv_method$wxqv", "wl_corpus::Widget::cv_method() const volatile" },
		{ "@wl_corpus@Widget@$badd$xqi", "wl_corpus::Widget::operator +(int) const" },
		{ "@wl_corpus@Widget@$bsubs$qui", "wl_corpus::Widget::operator [](unsigned int)" },
		{ "@wl_corpus@Widget@$oo$xqv", "wl_corpus::Widget::operator bool() const" },
		{ "@wl_corpus@Widget@$oi$xqv", "wl_corpus::Widget::operator int() const" },
		{ "@wl_corpus@Widget@$od$xqv", "wl_corpus::Widget::operator double() const" },
		{ "@wl_corpus@Widget@Inner@method$qs", "wl_corpus::Widget::Inner::method(short)" },
		{ "@wl_corpus@%Box$i%@get$qrxi", "wl_corpus::Box<int>::get(const int&)" },
		{ "@wl_corpus@%Box$p16wl_corpus@Widget%@get$qrxp16wl_corpus@Widget", "wl_corpus::Box<wl_corpus::Widget *>::get(wl_corpus::Widget * const&)" },
		{ "@wl_corpus@%array_item$ii$i4$%$qra4$ii$i", "int wl_corpus::array_item<int, 4>(int[4]&, int)" },
		{ "@wl_corpus@pointers$qpipxixpirirxit1pqpxcul$iM16wl_corpus@Widgetqi$i", "wl_corpus::pointers(int *, const int *, int * const, int&, const int&, int *, int (*)(const char *, unsigned long), int (wl_corpus::Widget::*)(int))" },
		{ "@wl_corpus@call_cdecl$qi", "wl_corpus::call_cdecl(int)" },
		{ "@wl_corpus@call_stdcall$qqsi", "__stdcall wl_corpus::call_stdcall(int)" },
		{ "@wl_corpus@call_fastcall$qqri", "__fastcall wl_corpus::call_fastcall(int)" },
		{ "@WL_CORPUS@CALL_PASCAL$QI", "__pascal WL_CORPUS::CALL_PASCAL(int)" },
		{ "@WL_CORPUS@CALL_EMPTY$QV", "__pascal WL_CORPUS::CALL_EMPTY()" },
		{ "@wl_corpus@callback$qpqv$i", "wl_corpus::callback(int (*)())" },
		{ "@wl_corpus@member$qM1Aqv$i", "wl_corpus::member(int (A::*)())" },
		{ "@wl_corpus@__UNNS__corpus_01dd1d1d206080f4@AnonymousType@method$qv", "wl_corpus::__UNNS__corpus_01dd1d1d206080f4::AnonymousType::method()" },
		{ "@_$DCA$@wl_corpus@Widget@$bctr$qv", "__odtbl__ wl_corpus::Widget::Widget()" },
		{ "@_$DCC$@wl_corpus@Widget@$bctr$qrx16wl_corpus@Widget", "__odtbl__ wl_corpus::Widget::Widget(wl_corpus::Widget&)" },
		{ "@_$ECTB$@wl_corpus@Widget@$bctr$qv", "__ectbl__ wl_corpus::Widget::Widget()" },
		{ "@_$ECTD$@wl_corpus@Widget@$bctr$qrx16wl_corpus@Widget", "__ectbl__ wl_corpus::Widget::Widget(wl_corpus::Widget&)" },
		{ "@$xt$p16wl_corpus@Widget", "__tpdsc__ wl_corpus::Widget *" },
		{ "@$xt$16wl_corpus@Widget", "__tpdsc__ wl_corpus::Widget" },
	};

	for (const auto& test : tests)
	{
		std::string result;
		auto success = BorlandDemangle::demangle(test.mangled, result);

		if (!success) {
			log(stderr, "Demangle unexpectedly failed:\n  input: %s\n", test.mangled);
		}
		RELEASE_ASSERT(success == true);
		if (result != test.expected) {
			log(stderr, "Demangle mismatch:\n  input:    %s\n  expected: %s\n  actual:   %s\n",
				test.mangled,
				test.expected,
				result.c_str());
		}
		RELEASE_ASSERT(result == test.expected);
	}

	Symbols symbols;
	for (size_t index = 0; index < _countof(tests); index++)
	{
		auto va = static_cast<uint64_t>(index + 1);
		const std::string* original = nullptr;
		const std::string* demangled = nullptr;
		uint64_t addend = UINT64_MAX;

		symbols.addSymbol(va, tests[index].mangled, index);

		RELEASE_ASSERT(symbols.getSymbol(va, original, demangled, addend) == true);
		RELEASE_ASSERT(original != nullptr);
		RELEASE_ASSERT(demangled != nullptr);
		RELEASE_ASSERT(*original == tests[index].mangled);
		RELEASE_ASSERT(*demangled == tests[index].expected);
		RELEASE_ASSERT(addend == index);
	}

	const char* malformed[] = {
		"",
		"plain_symbol",
		"@",
		"@wl_corpus@",
		"@wl_corpus@function$",
		"@wl_corpus@function$qz",
		"@wl_corpus@function$qra$i",
		"@wl_corpus@function$qt1",
		"@wl_corpus@%Box$i@get$qv",
	};

	for (const auto& mangled : malformed)
	{
		std::string result = "not cleared";
		auto success = BorlandDemangle::demangle(mangled, result);

		if (success) {
			log(stderr, "Malformed symbol unexpectedly accepted:\n  input:  %s\n  output: %s\n", mangled, result.c_str());
		}
		RELEASE_ASSERT(success == false);
		RELEASE_ASSERT(result.empty());
	}

	std::string overlong(4097, '@');
	std::string result;
	RELEASE_ASSERT(BorlandDemangle::demangle(overlong, result) == false);

	std::string overdeep;
	for (size_t index = 0; index < 65; index++) {
		overdeep += "@a";
	}
	overdeep += "$qv";
	RELEASE_ASSERT(BorlandDemangle::demangle(overdeep, result) == false);

	std::string recursive = "@wl_corpus@Widget@$bctr$qv";
	for (size_t index = 0; index < 65; index++) {
		recursive = "@_$DCA$" + recursive;
	}
	RELEASE_ASSERT(BorlandDemangle::demangle(recursive, result) == false);

	BorlandDemangle::Limits limits;
	limits.max_depth = 3;
	RELEASE_ASSERT(!BorlandDemangle::demangle("@f$qpqpqi$i$i", result, limits));
	limits.max_depth = 8;
	RELEASE_ASSERT(BorlandDemangle::demangle("@f$qpqpqi$i$i", result, limits));
	RELEASE_ASSERT(result == "f(int (*)(int (*)(int)))");
	limits.max_output = strlen("wl_corpus::nested::free_function()") - 1;
	RELEASE_ASSERT(BorlandDemangle::demangle(
		"@wl_corpus@nested@free_function$qv",
		result,
		limits) == false);

	uint32_t random = 0x4a6f7921;
	const char alphabet[] = "@$%abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789";

	for (size_t test_index = 0; test_index < 10000; test_index++)
	{
		std::string mangled;
		auto length = (random >> 24) & 0x7f;

		for (size_t index = 0; index < length; index++)
		{
			random = (random * 1664525u) + 1013904223u;
			mangled += alphabet[random % (sizeof(alphabet) - 1)];
		}

		BorlandDemangle::demangle(mangled, result);
		RELEASE_ASSERT(result.size() <= BorlandDemangle::Limits().max_output);
	}
}

void TESTCASE_API SessionDwarfSymbolsIntegration(void)
{
	auto repository = getTestRepository();

	const char* fixtures[] = {
		"fixture-x86.exe",
		"fixture-x64.exe",
	};

	for (const auto& fixture : fixtures)
	{
		ModuleInfo module;
		module.base = 0x50000000;
		module.size = 0x10000;
		module.bits = strstr(fixture, "x86") != nullptr ? 32 : 64;
		module.path =
			repository + "\\test\\TestDwarf\\fixtures\\" + fixture;

		std::vector<uint64_t> addresses = {
			module.base + 0x1010,
			module.base + 0x1011,
			module.base + 0x1030,
			module.base + 0x1034,
			module.base + 0x1100,
		};

		auto symbols = Symbols::load(
			nullptr,
			"",
			"",
			false,
			module,
			addresses
		);

		RELEASE_ASSERT(symbols != nullptr);
		RELEASE_ASSERT(symbols->getSymbolType() == SymbolType::stDWARF);

		struct Expected
		{
			const char* symbol;
			uint64_t addend;
			uint32_t line;
		};

		const Expected expected[] = {
			{ "dwarf_fixture_add", 0, 12 },
			{ "dwarf_fixture_add", 1, 12 },
			{ "dwarf_fixture_branch", 0, 20 },
			{ "dwarf_fixture_branch", 4, 20 },
		};

		for (size_t index = 0; index < _countof(expected); index++)
		{
			const std::string* original = nullptr;
			const std::string* demangled = nullptr;
			uint64_t addend = UINT64_MAX;
			RELEASE_ASSERT(symbols->getSymbol(
				addresses[index],
				original,
				demangled,
				addend));
			RELEASE_ASSERT(original != nullptr);
			RELEASE_ASSERT(demangled != nullptr);
			RELEASE_ASSERT(*original == expected[index].symbol);
			RELEASE_ASSERT(*demangled == expected[index].symbol);
			RELEASE_ASSERT(addend == expected[index].addend);

			const std::string* logical = nullptr;
			const std::string* physical = nullptr;
			uint32_t line = 0;
			RELEASE_ASSERT(symbols->getSymbolSrcLine(
				addresses[index],
				logical,
				physical,
				line));
			RELEASE_ASSERT(logical != nullptr);
			RELEASE_ASSERT(physical != nullptr);
			RELEASE_ASSERT(logical->size() >= strlen("test\\TestDwarf\\fixture.rs"));
			RELEASE_ASSERT(_stricmp(
				logical->c_str() +
					logical->size() -
					strlen("test\\TestDwarf\\fixture.rs"),
				"test\\TestDwarf\\fixture.rs") == 0);
			RELEASE_ASSERT(*physical == *logical);
			RELEASE_ASSERT(line == expected[index].line);
		}

		const std::string* original = nullptr;
		const std::string* demangled = nullptr;
		uint64_t addend = 0;
		RELEASE_ASSERT(!symbols->getSymbol(
			addresses.back(),
			original,
			demangled,
			addend));

		const std::string* logical = nullptr;
		const std::string* physical = nullptr;
		uint32_t line = 0;
		RELEASE_ASSERT(!symbols->getSymbolSrcLine(
			addresses.back(),
			logical,
			physical,
			line));
	}
}

TESTCASE_EXPORT void TESTCASE_API SessionFallbackSymbolsIntegration(void)
{
	// Use a temporary copy with no PDB directory so neither the local PDB
	// nor a configured symbol server can satisfy the lookup.
	auto self = GetModuleHandleW(nullptr);
	std::string path;
	RELEASE_ASSERT(Util::getModulePath(self, path));
	auto prefix = path + "." + std::to_string(GetCurrentProcessId());
	ModuleInfo module;
	module.path = prefix + ".exe";
	module.base = 0x50000000;
	module.bits = sizeof(void*) * CHAR_BIT;
	auto copy = Util::string2wstring(module.path);
	RELEASE_ASSERT(CopyFileW(Util::string2wstring(path).c_str(), copy.c_str(), TRUE));

	auto dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(self);
	auto nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(
		reinterpret_cast<const uint8_t*>(self) + dos->e_lfanew
	);
	module.size = nt->OptionalHeader.SizeOfImage;
	auto headers = *nt;
	headers.OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_DEBUG] = {};
	auto write_headers = [&]()
	{
		std::fstream stream(copy.c_str(), std::ios::in | std::ios::out | std::ios::binary);
		stream.seekp(dos->e_lfanew);
		stream.write(reinterpret_cast<const char*>(&headers), sizeof(headers));
		RELEASE_ASSERT(stream.good());
	};
	write_headers();

	auto exported = GetProcAddress(self, "SessionFallbackSymbolsIntegration");
	RELEASE_ASSERT(exported != nullptr);
	uint64_t rva = reinterpret_cast<uintptr_t>(exported) - reinterpret_cast<uintptr_t>(self);
	std::vector<uint64_t> addresses = { module.base + rva };
	auto symbols = Symbols::load(nullptr, "", "", false, module, addresses);
	RELEASE_ASSERT(symbols != nullptr);
	RELEASE_ASSERT(symbols->getSymbolType() == SymbolType::stExport);
	RELEASE_ASSERT(symbols->getFilePath() == module.path);
	const std::string* original = nullptr;
	const std::string* demangled = nullptr;
	uint64_t addend = UINT64_MAX;
	RELEASE_ASSERT(symbols->getSymbol(addresses.front(), original, demangled, addend));
	RELEASE_ASSERT(*original == "SessionFallbackSymbolsIntegration");
	RELEASE_ASSERT(addend == 0);

	// The same address is still valid when no symbol provider can resolve it.
	// The helper must complete normally, including in Debug builds.
	headers.OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXPORT] = {};
	headers.FileHeader.PointerToSymbolTable = 0;
	headers.FileHeader.NumberOfSymbols = 0;
	write_headers();
	RELEASE_ASSERT(Symbols::load(nullptr, "", "", false, module, addresses) == nullptr);

	// A lone COFF symbol covers the rest of .text, but cannot resolve
	// addresses before its start or at the first byte past the section.
	auto text = IMAGE_FIRST_SECTION(nt);
	RELEASE_ASSERT(memcmp(text->Name, ".text", 6) == 0);
	RELEASE_ASSERT(text->Misc.VirtualSize > 0x40);
	{
		std::fstream stream(copy.c_str(), std::ios::in | std::ios::out | std::ios::binary);
		stream.seekp(0, std::ios::end);
		headers.FileHeader.PointerToSymbolTable = static_cast<DWORD>(stream.tellp());
		headers.FileHeader.NumberOfSymbols = 1;
		IMAGE_SYMBOL symbol = {};
		memcpy(symbol.N.ShortName, "CoffName", 8);
		symbol.StorageClass = IMAGE_SYM_CLASS_EXTERNAL;
		symbol.SectionNumber = 1;
		symbol.Value = 0x40;
		const DWORD strings_size = sizeof(DWORD);
		stream.write(reinterpret_cast<const char*>(&symbol), sizeof(symbol));
		stream.write(reinterpret_cast<const char*>(&strings_size), sizeof(strings_size));
		stream.seekp(dos->e_lfanew);
		stream.write(reinterpret_cast<const char*>(&headers), sizeof(headers));
		RELEASE_ASSERT(stream.good());
	}
	auto start = module.base + text->VirtualAddress;
	auto end = start + text->Misc.VirtualSize;
	addresses = { start + 0x41, start + 0x22, end };
	symbols = Symbols::load(nullptr, "", "", false, module, addresses);
	RELEASE_ASSERT(symbols != nullptr && symbols->getSymbolType() == SymbolType::stCoff);
	RELEASE_ASSERT(symbols->getSymbolCount() == 1);
	RELEASE_ASSERT(symbols->getSymbol(addresses.front(), original, demangled, addend));
	RELEASE_ASSERT(*original == "CoffName" && addend == 1);

	// With no matching COFF symbol, fall through to a 64-bit MSVC MAP.
	auto map = prefix + ".map";
	RELEASE_ASSERT(Util::writeTextFile(
		map,
		" Start Length Name Class\n"
		" 0001:00000000 00000100H .text CODE\n"
		" Address Publics by Value Rva+Base Lib:Object\n"
		" 0001:00000020 MapName 0000000140001020 f test.obj\n",
		EncodingType::utf8
	));
	addresses = { start + 0x22, start + 0x1f, end };
	symbols = Symbols::load(nullptr, "", "", false, module, addresses);
	RELEASE_ASSERT(symbols != nullptr && symbols->getSymbolType() == SymbolType::stMAP);
	RELEASE_ASSERT(symbols->getSymbolCount() == 1);
	RELEASE_ASSERT(symbols->getSymbol(addresses.front(), original, demangled, addend));
	RELEASE_ASSERT(*original == "MapName" && addend == 2);

	// Borland MAPs list the same symbols twice and preserve spaces in names.
	RELEASE_ASSERT(Util::writeTextFile(
		map,
		" Start Length Name Class\r\n"
		" 0001:0000000180001000 00000100H .text CODE\r\n"
		" Detailed map of segments\r\n"
		" 0001:00000000 00000048 C=CODE S=.text\r\n"
		" Address Publics by Name\r\n"
		" 0001:00000020 Example(int, long)\r\n"
		" Address Publics by Value\r\n"
		" 0001:00000020 Example(int, long)\t ",
		EncodingType::utf8
	));
	symbols = Symbols::load(nullptr, "", "", false, module, addresses);
	RELEASE_ASSERT(symbols != nullptr && symbols->getSymbolType() == SymbolType::stMAP);
	RELEASE_ASSERT(symbols->getSymbolCount() == 1);
	RELEASE_ASSERT(symbols->getSymbol(addresses.front(), original, demangled, addend));
	RELEASE_ASSERT(*original == "Example(int, long)" && addend == 2);
	RELEASE_ASSERT(DeleteFileW(Util::string2wstring(map).c_str()));
	RELEASE_ASSERT(DeleteFileW(copy.c_str()));
}

const TESTCASE_ARRAY testcases[] = {
	TC(SessionSaveLoad),
	TC(SessionStartupStop),
	TC(SessionSettings),
	TC(SessionLoadPreviousVersions),
	TC(SessionSharedBacktrace),
	TC(SessionStackHashCollision),
	TC(SessionRejectMalformedFiles),
	TC(SessionSourceIgnore),
	TC(SessionLLVMDemangle),
	TC(SessionBorlandDemangle),
	TC(SessionDwarfSymbolsIntegration),
	TC(SessionFallbackSymbolsIntegration),
	TC_END
};
