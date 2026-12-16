#include "../../src/Common/pch.h"

#include "../test_main.h"
#include "../../src/Common/DwarfReader.h"
#include "../../src/Common/PEImage.h"
#include "../../src/Common/RecursiveRWSpinLock.h"
#include "../../src/Common/Util.h"
#include "../../src/Common/ipc.h"
#include "../../src/Common/IPCClient.h"
#include "../../src/Common/IPCServer.h"
#include "../../src/WonderLeakAPI.h"

#define DEFAULT_SHARED_MEMORY_NAME			L"WonderLeakHook_12345678_memory"
#define DEFAULT_SHARED_SLOTS_NAME			L"WonderLeakHook_12345678_slots"
#define DEFAULT_SHARED_ITEMS_NAME			L"WonderLeakHook_12345678_items"

#define MAGIC_QUIT_VALUE					0xDEADC0DE
#define MAGIC_BYTE_VALUE					0x41
#define MAGIC_COOKIE_VALUE					0x41424344
#define MAGIC_COOKIE_ENV					L"WONDERLEAK_COOKIE"

typedef uint32_t test_number;

void TESTCASE_API TestRecursiveRWSpinLock(void)
{
	folly::RecursiveRWSpinLock lock;
	uint32_t writes = 0;
	auto write = [&]()
	{
		for (size_t i = 0; i < 1000; ++i)
		{
			folly::RecursiveRWSpinLock::WriteHolder writer(lock);
			folly::RecursiveRWSpinLock::ReadHolder reader(lock);
			RELEASE_ASSERT(lock.try_lock());
			++writes;
			lock.unlock();
		}
	};

	std::thread other(write);
	write();
	other.join();
	RELEASE_ASSERT(writes == 2000);

	{
		folly::RecursiveRWSpinLock::ReadHolder first(lock);
		folly::RecursiveRWSpinLock::ReadHolder second(lock);
		RELEASE_ASSERT(!lock.try_lock());
	}
	RELEASE_ASSERT(lock.try_lock());
	lock.unlock();
}

DWORD WINAPI server(LPVOID _queue_data)
{
	WonderLeakAPI_SetThreadName(L"TestcaseServerThread");

	log(stdout, "[server] starting.\n");

	RELEASE_ASSERT(_queue_data != nullptr);

	IPCDataStream stream(
		static_cast<char*>(_queue_data),
		DEFAULT_SHARED_SLOTS_NAME,
		DEFAULT_SHARED_ITEMS_NAME
	);

	test_number expect_number = 0;

	while (true)
	{
		test_number number = (test_number)-1;

		RELEASE_ASSERT(stream.wait_read(&number, sizeof(test_number)) == true);

		if (number == MAGIC_QUIT_VALUE)
		{
			log(stdout, "[server] got magic number to quit! waiting for termination alert...\n");

			// we expect wait_read to return false, as the clilent will call terminate()
			RELEASE_ASSERT(stream.wait_read(&number, sizeof(test_number)) == false);

			break;
		}

		// the client sends incremed numbers, verify we get what we expect
		RELEASE_ASSERT(number == expect_number);

		expect_number++;

		// read an arbitrary sized blob of data...
		uint32_t pkt_sz = 0;

		RELEASE_ASSERT(stream.wait_read(&pkt_sz, sizeof(pkt_sz)) == true);

		RELEASE_ASSERT(pkt_sz != 0);

		void* pkt_data = malloc(static_cast<size_t>(pkt_sz) + sizeof(uint32_t));

		RELEASE_ASSERT(pkt_data != nullptr);

		// The packet length may leave the trailing cookie unaligned.
		const uint32_t cookie = 0xCAFEF00D;
		auto tail = static_cast<uint8_t*>(pkt_data) + pkt_sz;
		memcpy(tail, &cookie, sizeof(cookie));

		RELEASE_ASSERT(stream.wait_read(pkt_data, static_cast<size_t>(pkt_sz)) == true);

		for (size_t i = 0; i < static_cast<size_t>(pkt_sz); i++) {
			RELEASE_ASSERT(((uint8_t*)pkt_data)[i] == MAGIC_BYTE_VALUE);
		}

		// verify we did not write past bounds pkt_sz bytes.
		RELEASE_ASSERT(memcmp(tail, &cookie, sizeof(cookie)) == 0);

		free(pkt_data);
	}

	log(stdout, "[server] finished.\n");

	return EXITCODE_SUCCESS;
}

#define CLIENT_ITERATIONS		10000

DWORD WINAPI client(LPVOID _queue_data)
{
	WonderLeakAPI_SetThreadName(L"TestcaseClientThread");

	log(stdout, "[client] starting.\n");

	RELEASE_ASSERT(_queue_data != nullptr);

	IPCDataStream stream(
		static_cast<char*>(_queue_data),
		DEFAULT_SHARED_SLOTS_NAME,
		DEFAULT_SHARED_ITEMS_NAME
	);

	// Note: From a perf perspective, we are calling malloc/free in each iteration
	// so that will incure a per cost, the same on the server side.
	for (test_number number = 0; number < CLIENT_ITERATIONS; number++)
	{
		// write a number the server will verify as expected
		RELEASE_ASSERT(stream.wait_write(&number, sizeof(test_number)) == true);

		// write a block of data that may be > then a single IPCDataBlock so
		// we will require multiple IPCDataBlock's to perform the write.
		uint32_t pkt_sz = (rand() % (sizeof(IPCDataBlock) * 5)) + 1;

		void* pkt_data = malloc(pkt_sz);

		RELEASE_ASSERT(pkt_data != nullptr);

		memset(pkt_data, MAGIC_BYTE_VALUE, pkt_sz);

		RELEASE_ASSERT(stream.wait_write(&pkt_sz, sizeof(pkt_sz)) == true);

		RELEASE_ASSERT(stream.wait_write(pkt_data, static_cast<size_t>(pkt_sz)) == true);

		free(pkt_data);
	}

	test_number quit = MAGIC_QUIT_VALUE;

	RELEASE_ASSERT(stream.wait_write(&quit, sizeof(test_number)) == true);

	// issue an alert to terminate so the other side will not wait forever.
	stream.terminate();

	log(stdout, "[client] finished.\n");

	return EXITCODE_SUCCESS;
}

TESTCASE_EXPORT void TESTCASE_API TestQueueIPC_client(void)
{
	log(stdout, "[TestQueueIPC_client, pid=%" PRIu32 "] starting...\n", GetCurrentProcessId());

	auto memory_handle = OpenFileMapping(FILE_MAP_READ | FILE_MAP_WRITE, FALSE, DEFAULT_SHARED_MEMORY_NAME);

	RELEASE_ASSERT(memory_handle != NULL);

	auto queue_data = MapViewOfFile(memory_handle, FILE_MAP_READ | FILE_MAP_WRITE, 0, 0, IPCDataStream::queue_size());

	RELEASE_ASSERT(queue_data != nullptr);

	RELEASE_ASSERT(client(queue_data) == EXITCODE_SUCCESS);

	if (queue_data != nullptr) {
		RELEASE_ASSERT(UnmapViewOfFile(queue_data) != FALSE);
	}

	if (memory_handle != NULL) {
		RELEASE_ASSERT(CloseHandle(memory_handle) != FALSE);
	}

	log(stdout, "[TestQueueIPC_client, pid=%" PRIu32 "] finished.\n", GetCurrentProcessId());
}

bool spawn(const std::string& _export_name, const std::wstring& _enviromentW, PROCESS_INFORMATION& _pi)
{
	std::unique_ptr<wchar_t[]> envW;

	// Note: We have to merge the current process enviroment so wininet.dll (via dbghelp) will work as expected,
	// as winintet may want to cache from the users profile and may fail unexpectadly if it cant do this.
	Util::mergeCurrentEnviromentStrings(envW, _enviromentW);

	// spawn client process (shared memory must be created first, above)...
	STARTUPINFOA si = { 0 };

	si.cb = sizeof(decltype(si));

	if (verbose)
	{
		si.dwFlags |= STARTF_USESTDHANDLES;

		si.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
		si.hStdOutput = GetStdHandle(STD_OUTPUT_HANDLE);
		si.hStdError = GetStdHandle(STD_ERROR_HANDLE);
	}

	std::string application = test_exe_path;
	std::string cmd = "\"" + application + "\"";

	if (verbose) {
		cmd += " /verbose";
	}

	cmd += " /export ";
	cmd += _export_name;

	RELEASE_ASSERT(CreateProcessA(
		application.c_str(),
		cmd.data(),
		nullptr,
		nullptr,
		TRUE,
		CREATE_UNICODE_ENVIRONMENT,
		envW.get(),
		nullptr,
		&si,
		&_pi
	) != FALSE);

	RELEASE_ASSERT(_pi.hProcess != NULL);

	RELEASE_ASSERT(_pi.hThread != NULL);

	return true;
}

void TESTCASE_API TestQueueIPC_server(void)
{
	log(stdout, "[TestQueueIPC_server, pid=%" PRIu32 "] starting...\n", GetCurrentProcessId());

	RELEASE_ASSERT(test_exe_path != nullptr);

	// init server in this process...
	auto memory_handle = CreateFileMappingW(INVALID_HANDLE_VALUE, NULL, PAGE_READWRITE /*| SEC_NOCACHE | SEC_COMMIT*/, 0, (DWORD)IPCDataStream::queue_size(), DEFAULT_SHARED_MEMORY_NAME);

	RELEASE_ASSERT(memory_handle != NULL);

	auto queue_data = MapViewOfFile(memory_handle, FILE_MAP_READ | FILE_MAP_WRITE, 0, 0, IPCDataStream::queue_size());

	RELEASE_ASSERT(queue_data != nullptr);

	SecureZeroMemory(queue_data, IPCDataStream::queue_size());

	RELEASE_ASSERT(IPCDataStream::init_consumer(queue_data) == true);

	// spawn client process (shared memory must be created first, above)...
	PROCESS_INFORMATION pi = { 0 };

	RELEASE_ASSERT(spawn("TestQueueIPC_client", L"", pi) == true);

	// run the server...
	RELEASE_ASSERT(server(queue_data) == EXITCODE_SUCCESS);

	RELEASE_ASSERT(UnmapViewOfFile(queue_data) != FALSE);

	if (memory_handle != NULL) {
		RELEASE_ASSERT(CloseHandle(memory_handle) != FALSE);
	}

	RELEASE_ASSERT(WaitForSingleObject(pi.hProcess, INFINITE) == WAIT_OBJECT_0);

	RELEASE_ASSERT(CloseHandle(pi.hThread) != FALSE);

	RELEASE_ASSERT(CloseHandle(pi.hProcess) != FALSE);

	log(stdout, "[TestQueueIPC_server, pid=%" PRIu32 "] finished.\n", GetCurrentProcessId());
}

// test writing and reading a sequence in ints.
// both producer and consumer are in the same address space.
void TESTCASE_API TestQueueWriteInts(void)
{
	auto queue_data = _aligned_malloc(IPCDataStream::queue_size(), alignof(IPCRawBuffer));

	RELEASE_ASSERT(queue_data != nullptr);

	SecureZeroMemory(queue_data, IPCDataStream::queue_size());

	RELEASE_ASSERT(IPCDataStream::init_consumer(static_cast<char*>(queue_data)) == true);

	auto server_handle = CreateThread(NULL, 0, &server, queue_data, 0, NULL);

	RELEASE_ASSERT(server_handle != NULL);

	auto client_handle = CreateThread(NULL, 0, &client, queue_data, 0, NULL);

	RELEASE_ASSERT(client_handle != NULL);

	HANDLE handles[2] =
	{
		server_handle,
		client_handle
	};

	// give it a max of 3 seconds to work, we should complete in about 2 seconds.
	auto wait_result = WaitForMultipleObjects(ARRAYSIZE(handles), handles, TRUE, 1000 * 3);

	// verify wait did not timeout or fail...
	RELEASE_ASSERT(wait_result != WAIT_TIMEOUT);

	RELEASE_ASSERT(wait_result != WAIT_FAILED);

	// verfy client exitcode...
	DWORD client_exitcode = static_cast<DWORD>(EXITCODE_FAILURE);

	RELEASE_ASSERT(GetExitCodeThread(client_handle, &client_exitcode) != FALSE);

	RELEASE_ASSERT(client_exitcode == EXITCODE_SUCCESS);

	RELEASE_ASSERT(CloseHandle(client_handle) != FALSE);

	// verify server exitcode...
	DWORD server_exitcode = static_cast<DWORD>(EXITCODE_FAILURE);

	RELEASE_ASSERT(GetExitCodeThread(server_handle, &server_exitcode) != FALSE);

	RELEASE_ASSERT(server_exitcode == EXITCODE_SUCCESS);

	RELEASE_ASSERT(CloseHandle(server_handle) != FALSE);

	_aligned_free(queue_data);
}

void TESTCASE_API TestQueueRejectsCorruptBlocks(void)
{
	auto queue_data = _aligned_malloc(IPCDataStream::queue_size(), alignof(IPCRawBuffer));
	RELEASE_ASSERT(queue_data != nullptr);

	SecureZeroMemory(queue_data, IPCDataStream::queue_size());
	RELEASE_ASSERT(IPCDataStream::init_consumer(queue_data));

	{
		IPCDataStream stream(
			queue_data,
			DEFAULT_SHARED_SLOTS_NAME L"_corrupt",
			DEFAULT_SHARED_ITEMS_NAME L"_corrupt"
		);
		auto raw = static_cast<IPCRawBuffer*>(queue_data);
		uint32_t input = MAGIC_COOKIE_VALUE;
		uint32_t output = 0;

		RELEASE_ASSERT(stream.wait_write(&input, sizeof(input)));
		raw->blocks[0].sz = 0;
		RELEASE_ASSERT(!stream.wait_read(&output, sizeof(output)));

		RELEASE_ASSERT(stream.wait_write(&input, sizeof(input)));
		raw->blocks[1].sz = UINT32_MAX;
		RELEASE_ASSERT(!stream.wait_peek(
			sizeof(input),
			[](void*)->bool { return true; }
		));

		RELEASE_ASSERT(stream.wait_write(&input, sizeof(input)));
		RELEASE_ASSERT(!stream.wait_peek(sizeof(input), [](void*) { return false; }));
		RELEASE_ASSERT(raw->header.nextItem == 3);

		RELEASE_ASSERT(stream.wait_write(&input, sizeof(input)));
		RELEASE_ASSERT(!stream.wait_consume(sizeof(input) - 1));

		// A short block must not consume any part of the next message.
		uint16_t truncated = 1;
		RELEASE_ASSERT(stream.wait_write(&truncated, sizeof(truncated)));
		RELEASE_ASSERT(stream.wait_write(&input, sizeof(input)));
		RELEASE_ASSERT(!stream.wait_read(&output, sizeof(output)));
		RELEASE_ASSERT(output == 0);
		RELEASE_ASSERT(stream.wait_read(&output, sizeof(output)));
		RELEASE_ASSERT(output == input);
		RELEASE_ASSERT(static_cast<size_t>(raw->header.countSlots.load()) == IPCDataStream::queue_capacity());
	}

	_aligned_free(queue_data);
}

void TESTCASE_API TestStringComparisons(void)
{
	bool value = false;
	RELEASE_ASSERT(!Util::stob(L"", value));
	RELEASE_ASSERT(!Util::stob(L"tru", value));
	RELEASE_ASSERT(!Util::stob(L"n", value));
	RELEASE_ASSERT(!Util::stob(L"falsehood", value));
	RELEASE_ASSERT(Util::stob(L"TrUe", value) && value);
	RELEASE_ASSERT(Util::stob(L"NO", value) && !value);

	const auto path = Util::wstring2string(L"C:\\M\u00fcnchen\\\u03c0.dll");
	RELEASE_ASSERT(Util::startsWithLower(path, Util::wstring2string(L"c:\\m\u00fcnchen")));
	RELEASE_ASSERT(Util::endsWithLower(path, Util::wstring2string(L"\u03c0.DLL")));
	RELEASE_ASSERT(!Util::compareIgnoreCase(path, Util::wstring2string(L"C:\\M\u00fcnchen\\\u03c1.dll")));
	RELEASE_ASSERT(!Util::startsWithLower(path, ""));
	RELEASE_ASSERT(!Util::endsWithLower(path, path + "x"));
}

void TESTCASE_API TestValueFormatting(void)
{
	RELEASE_ASSERT(Util::sz2string(1) == "1 byte");
	RELEASE_ASSERT(Util::sz2string(1024) == "1.00 KB (1024 bytes)");
	// One byte above the rounding threshold for 1.005 GB.
	RELEASE_ASSERT(Util::sz2string(1079110534, false) == "1.01 GB");
	RELEASE_ASSERT(Util::timestamp2duration(100, 99) == "0 seconds");
	RELEASE_ASSERT(Util::timestamp2date(UINT64_MAX) == "Invalid timestamp");
	RELEASE_ASSERT(Util::timestamp2date(Util::timestamp()) != "Invalid timestamp");
}

void TESTCASE_API TestFileCleanup(void)
{
	std::string path;
	SetLastError(ERROR_INSUFFICIENT_BUFFER);
	RELEASE_ASSERT(Util::getModulePath(GetModuleHandleW(nullptr), path));
	path += "." + std::to_string(GetCurrentProcessId()) + Util::wstring2string(L".\u03c0.tmp");
	RELEASE_ASSERT(Util::fileWrite(path, "initial"));
	RELEASE_ASSERT(!Util::createDirectory(path));

	auto handle = CreateFileW(Util::string2wstring(path).c_str(), GENERIC_READ, 0,
		nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
	RELEASE_ASSERT(handle != INVALID_HANDLE_VALUE);
	std::string final_path;
	RELEASE_ASSERT(Util::getFilePath(handle, final_path));
	RELEASE_ASSERT(Util::isValidFile(final_path));
	RELEASE_ASSERT(!Util::fileWrite(path, "locked"));
	RELEASE_ASSERT(!Util::fileMappedRead(path, [](size_t, uint8_t*, uint64_t) { return true; }));
	RELEASE_ASSERT(CloseHandle(handle));

	bool threw = false;
	try
	{
		Util::fileMappedRead(path, [](size_t, uint8_t*, uint64_t)->bool {
			throw std::runtime_error("parser failed");
		});
	}
	catch (const std::runtime_error&)
	{
		threw = true;
	}
	RELEASE_ASSERT(threw);
	RELEASE_ASSERT(Util::fileWrite(path, "replacement"));
	RELEASE_ASSERT(Util::deleteFile(path));
}

void TESTCASE_API TestTextFileEncodings(void)
{
	std::string module_path;
	RELEASE_ASSERT(Util::getModulePath(
		GetModuleHandleW(nullptr),
		module_path
	));

	auto exercise = [&module_path](
		EncodingType _encoding,
		const char* _suffix,
		const std::vector<uint8_t>& _expected
	)->void
	{
		auto path =
			module_path +
			"." +
			std::to_string(GetCurrentProcessId()) +
			_suffix;

		RELEASE_ASSERT(Util::writeTextFile(path, "ABC", _encoding));

		std::vector<uint8_t> actual;
		RELEASE_ASSERT(Util::fileMappedRead(
			path,
			[&actual](
				size_t _size,
				uint8_t* _data,
				uint64_t
			)->bool
			{
				actual.assign(_data, _data + _size);
				return true;
			}
		));
		RELEASE_ASSERT(actual == _expected);

		std::string text;
		EncodingType detected = EncodingType::utf8;
		RELEASE_ASSERT(Util::readTextFile(
			path,
			text,
			nullptr,
			nullptr,
			&detected
		));
		RELEASE_ASSERT(text == "ABC");
		RELEASE_ASSERT(detected == _encoding);
		RELEASE_ASSERT(Util::deleteFile(path));
	};

	exercise(
		EncodingType::utf16le_bom2,
		".utf16le.tmp",
		{ 0xff, 0xfe, 0x41, 0x00, 0x42, 0x00, 0x43, 0x00 }
	);
	exercise(
		EncodingType::utf16be_bom2,
		".utf16be.tmp",
		{ 0xfe, 0xff, 0x00, 0x41, 0x00, 0x42, 0x00, 0x43 }
	);
}

void TESTCASE_API TestPEImageRejectsMalformedHeaders(void)
{
	std::string module_path;
	RELEASE_ASSERT(Util::getModulePath(
		GetModuleHandleW(nullptr),
		module_path
	));

	std::vector<uint8_t> original;
	RELEASE_ASSERT(Util::fileMappedRead(
		module_path,
		[&original](
			size_t _size,
			uint8_t* _data,
			uint64_t
		)->bool
		{
			original.assign(_data, _data + _size);
			return true;
		}
	));
	RELEASE_ASSERT(!original.empty());

	PEImage::View valid;
	RELEASE_ASSERT(valid.initialize(original.data(), original.size()));
	RELEASE_ASSERT(valid.bits() == (sizeof(void*) * CHAR_BIT));
	RELEASE_ASSERT(valid.imageSize() != 0);
	RELEASE_ASSERT(valid.sizeOfHeaders() != 0);

	size_t file_offset = 0;
	RELEASE_ASSERT(!valid.rvaToFileOffset(
		valid.sizeOfHeaders() - 1,
		2,
		file_offset
	));
	IMAGE_DATA_DIRECTORY directory = { 0 };
	RELEASE_ASSERT(!valid.dataDirectory(
		IMAGE_NUMBEROF_DIRECTORY_ENTRIES,
		directory
	));

	PEImage::View empty;
	RELEASE_ASSERT(!empty.initialize(nullptr, 0));

	IMAGE_DOS_HEADER dos = { 0 };
	memcpy(&dos, original.data(), sizeof(dos));
	RELEASE_ASSERT(dos.e_lfanew >= 0);
	auto pe_offset = static_cast<size_t>(dos.e_lfanew);
	RELEASE_ASSERT(pe_offset + 24 <= original.size());

	auto reject = [&original](
		size_t _offset,
		const void* _replacement,
		size_t _replacement_size
	)->void
	{
		RELEASE_ASSERT(_offset <= original.size());
		RELEASE_ASSERT(
			_replacement_size <= original.size() - _offset
		);
		auto malformed = original;
		memcpy(
			malformed.data() + _offset,
			_replacement,
			_replacement_size
		);
		PEImage::View image;
		RELEASE_ASSERT(!image.initialize(
			malformed.data(),
			malformed.size()
		));
	};

	WORD invalid_word = 0;
	reject(offsetof(IMAGE_DOS_HEADER, e_magic), &invalid_word, sizeof(invalid_word));

	LONG invalid_nt_offset = LONG_MAX;
	reject(
		offsetof(IMAGE_DOS_HEADER, e_lfanew),
		&invalid_nt_offset,
		sizeof(invalid_nt_offset)
	);

	DWORD invalid_signature = 0;
	reject(pe_offset, &invalid_signature, sizeof(invalid_signature));

	WORD invalid_section_count = 0;
	reject(
		pe_offset + sizeof(DWORD) +
			offsetof(IMAGE_FILE_HEADER, NumberOfSections),
		&invalid_section_count,
		sizeof(invalid_section_count)
	);
	invalid_section_count = 97;
	reject(
		pe_offset + sizeof(DWORD) +
			offsetof(IMAGE_FILE_HEADER, NumberOfSections),
		&invalid_section_count,
		sizeof(invalid_section_count)
	);

	WORD invalid_optional_size = 0;
	reject(
		pe_offset + sizeof(DWORD) +
			offsetof(IMAGE_FILE_HEADER, SizeOfOptionalHeader),
		&invalid_optional_size,
		sizeof(invalid_optional_size)
	);
	reject(
		pe_offset + sizeof(DWORD) + sizeof(IMAGE_FILE_HEADER),
		&invalid_word,
		sizeof(invalid_word)
	);
}

TESTCASE_EXPORT void TESTCASE_API TestIPCClient(void)
{
	log(stdout, "[TestIPCClient, pid=%" PRIu32 "] starting...\n", GetCurrentProcessId());

	IPCClient client;

	RELEASE_ASSERT(client.init(_T(WONDERLEAK_IPC_BASE_ENV), _T(WONDERLEAK_IPC_SIZE_ENV)) == true);

	wchar_t env_profilerW[WONDERLEAK_SHARED_MEMORY_NAME_MAX_LEN] = { 0 };

	RELEASE_ASSERT(GetEnvironmentVariableW(MAGIC_COOKIE_ENV, env_profilerW, ARRAYSIZE(env_profilerW)) != 0);

	RELEASE_ASSERT(wcstoull(env_profilerW, nullptr, 16) == MAGIC_COOKIE_VALUE);

	auto smem = (uint32_t*)client.smem();

	RELEASE_ASSERT(smem != nullptr);

	RELEASE_ASSERT(*smem == MAGIC_COOKIE_VALUE);

	uint8_t buff32[32] = { 0 };

	RELEASE_ASSERT(client.wait_write(&buff32, sizeof(buff32)) == true);

	for (test_number number = 0; number < CLIENT_ITERATIONS; number++)
	{
		// write a block of data that may be > then a single IPCDataBlock so
		// we will require multiple IPCDataBlock's to perform the write.
		uint32_t pkt_sz = (rand() % (sizeof(IPCDataBlock) * 5)) + 1;
		if (pkt_sz < sizeof(uint32_t)) {
			continue;
		}

		auto pkt_data = std::make_unique<uint8_t[]>(pkt_sz);

		memset(pkt_data.get(), MAGIC_BYTE_VALUE, pkt_sz);

		*((uint32_t*)pkt_data.get()) = pkt_sz;

		RELEASE_ASSERT(client.wait_write(pkt_data.get(), static_cast<size_t>(pkt_sz)) == true);
	}

	client.terminate();

	log(stdout, "[TestIPCClient, pid=%" PRIu32 "] finished.\n", GetCurrentProcessId());
}

void TESTCASE_API TestIPCServer(void)
{
	log(stdout, "[TestIPCServer, pid=%" PRIu32 "] starting...\n", GetCurrentProcessId());

	IPCServer server;

	// the client will test that this value is passed accross in the env vars.
	std::wstring env = Util::wstring_format(L"%s=0x%" PRIx32 ";", MAGIC_COOKIE_ENV, MAGIC_COOKIE_VALUE);

	RELEASE_ASSERT(server.init(_T(WONDERLEAK_IPC_BASE_ENV), _T(WONDERLEAK_IPC_SIZE_ENV), PAGE_SIZE, env) == true);

	auto smem = (uint32_t*)server.smem();

	RELEASE_ASSERT(smem != nullptr);

	*smem = MAGIC_COOKIE_VALUE;

	PROCESS_INFORMATION pi = { 0 };

	RELEASE_ASSERT(spawn("TestIPCClient", env, pi) == true);

	RELEASE_ASSERT(server.wait_consume(32) == true);

	RELEASE_ASSERT(server.terminated() == false);

	while (true)
	{
		uint32_t pkt_sz = 0;

		if (!server.wait_peek(
			sizeof(uint32_t),
			[&pkt_sz](void* _data)->bool
			{
				RELEASE_ASSERT(_data != nullptr);

				pkt_sz = *(uint32_t*)_data;

				return true;
			})
			)
		{
			RELEASE_ASSERT(server.terminated() == true);
			break;
		}

			RELEASE_ASSERT(pkt_sz != 0);

			RELEASE_ASSERT(pkt_sz != 0x41414141);

			RELEASE_ASSERT(pkt_sz <= (sizeof(IPCDataBlock) * 5));

			auto pkt_data = std::make_unique<uint8_t[]>(pkt_sz);

			if (!server.wait_read(pkt_data.get(), pkt_sz, true))
			{
				RELEASE_ASSERT(server.terminated() == true);
				break;
			}

			for (size_t i = sizeof(uint32_t); i < pkt_sz; i++) {
				RELEASE_ASSERT(pkt_data.get()[i] == MAGIC_BYTE_VALUE);
			}
	}

	RELEASE_ASSERT(WaitForSingleObject(pi.hProcess, INFINITE) == WAIT_OBJECT_0);

	RELEASE_ASSERT(CloseHandle(pi.hThread) != FALSE);

	RELEASE_ASSERT(CloseHandle(pi.hProcess) != FALSE);

	log(stdout, "[TestIPCServer, pid=%" PRIu32 "] finished.\n", GetCurrentProcessId());
}

static void dwarfFixtureWrite(
	std::vector<uint8_t>& _image,
	size_t _offset,
	uint64_t _value,
	size_t _width)
{
	RELEASE_ASSERT(_width == 1 || _width == 2 || _width == 4 || _width == 8);
	RELEASE_ASSERT(_offset <= _image.size());
	RELEASE_ASSERT(_width <= _image.size() - _offset);

	for (size_t index = 0; index < _width; index++) {
		_image[_offset + index] =
			static_cast<uint8_t>(_value >> (index * 8));
	}
}

static std::vector<uint8_t> dwarfCyclicReferenceFixture(uint16_t _version)
{
	constexpr size_t info_offset = 0x100;
	constexpr size_t info_size = 30;
	constexpr size_t abbreviation_offset = 0x120;
	constexpr size_t abbreviation_size = 17;
	constexpr size_t string_table_offset = 0x180;
	constexpr uint64_t image_base = 0x140000000;

	std::vector<uint8_t> image(0x1a0, 0);

	// A minimal PE32+ image with two long-named COFF sections.
	dwarfFixtureWrite(image, 0, IMAGE_DOS_SIGNATURE, 2);
	dwarfFixtureWrite(image, 0x3c, 0x40, 4);
	dwarfFixtureWrite(image, 0x40, IMAGE_NT_SIGNATURE, 4);
	dwarfFixtureWrite(image, 0x44, IMAGE_FILE_MACHINE_AMD64, 2);
	dwarfFixtureWrite(image, 0x46, 2, 2);
	dwarfFixtureWrite(image, 0x4c, string_table_offset, 4);
	dwarfFixtureWrite(image, 0x54, 0x20, 2);
	dwarfFixtureWrite(image, 0x58, IMAGE_NT_OPTIONAL_HDR64_MAGIC, 2);
	dwarfFixtureWrite(image, 0x70, image_base, 8);

	memcpy(image.data() + 0x78, "/4", 2);
	dwarfFixtureWrite(image, 0x80, info_size, 4);
	dwarfFixtureWrite(image, 0x88, info_size, 4);
	dwarfFixtureWrite(image, 0x8c, info_offset, 4);

	memcpy(image.data() + 0xa0, "/16", 3);
	dwarfFixtureWrite(image, 0xa8, abbreviation_size, 4);
	dwarfFixtureWrite(image, 0xb0, abbreviation_size, 4);
	dwarfFixtureWrite(image, 0xb4, abbreviation_offset, 4);

	const char section_names[] = ".debug_info\0.debug_abbrev";
	dwarfFixtureWrite(image, string_table_offset, sizeof(section_names) + 4, 4);
	memcpy(
		image.data() + string_table_offset + 4,
		section_names,
		sizeof(section_names)
	);

	// One compile unit and one subprogram. The subprogram's abstract-origin
	// reference points back to itself, exercising the cycle guard.
	dwarfFixtureWrite(image, info_offset, info_size - 4, 4);
	dwarfFixtureWrite(image, info_offset + 4, _version, 2);
	dwarfFixtureWrite(image, info_offset + 10, 8, 1);
	dwarfFixtureWrite(image, info_offset + 11, 1, 1);
	dwarfFixtureWrite(image, info_offset + 12, 2, 1);
	dwarfFixtureWrite(image, info_offset + 13, image_base + 0x1000, 8);
	dwarfFixtureWrite(image, info_offset + 21, 0x10, 4);
	dwarfFixtureWrite(image, info_offset + 25, 12, 4);

	const uint8_t abbreviations[] = {
		1, 0x11, 1, 0, 0,
		2, 0x2e, 0,
		0x11, 0x01,
		0x12, 0x06,
		0x31, 0x13,
		0, 0,
		0
	};
	static_assert(sizeof(abbreviations) == abbreviation_size);
	memcpy(
		image.data() + abbreviation_offset,
		abbreviations,
		sizeof(abbreviations)
	);

	return image;
}

void TESTCASE_API TestDwarfReader(void)
{
	std::string repository;
	RELEASE_ASSERT(Util::getEnvironmentVariable(L"WONDERLEAK_TEST_SOURCE_ROOT", repository));
	while (!repository.empty() &&
		(repository.back() == '\\' || repository.back() == '/'))
	{
		repository.pop_back();
	}

	struct Expected
	{
		uint64_t rva = 0;
		std::string symbol;
		uint64_t addend = 0;
		std::string source_suffix;
		uint32_t line = 0;
	};

	std::vector<Expected> expected;
	auto expected_path = repository + "\\test\\TestDwarf\\expected.tsv";
	std::ifstream expected_stream(Util::string2wstring(expected_path).c_str());
	RELEASE_ASSERT(expected_stream.good());

	std::string row;
	RELEASE_ASSERT(static_cast<bool>(std::getline(expected_stream, row)));

	while (std::getline(expected_stream, row))
	{
		std::vector<std::string> columns;
		size_t begin = 0;

		while (true)
		{
			auto separator = row.find('\t', begin);
			columns.push_back(row.substr(begin, separator - begin));
			if (separator == std::string::npos) {
				break;
			}
			begin = separator + 1;
		}

		RELEASE_ASSERT(columns.size() == 5);

		Expected item;
		char* end = nullptr;
		item.rva = strtoull(columns[0].c_str(), &end, 0);
		RELEASE_ASSERT(end != nullptr && *end == '\0');
		item.symbol = columns[1];
		item.addend = strtoull(columns[2].c_str(), &end, 0);
		RELEASE_ASSERT(end != nullptr && *end == '\0');
		item.source_suffix = columns[3];
		item.line = static_cast<uint32_t>(strtoul(columns[4].c_str(), &end, 0));
		RELEASE_ASSERT(end != nullptr && *end == '\0');
		expected.push_back(std::move(item));
	}

	RELEASE_ASSERT(!expected.empty());

	auto ends_with = [](const std::string& _value, const std::string& _suffix)->bool
	{
		if (_suffix.size() > _value.size()) {
			return false;
		}

		auto offset = _value.size() - _suffix.size();
		return _stricmp(_value.c_str() + offset, _suffix.c_str()) == 0;
	};

	const char* fixtures[] = {
		"fixture-x86.exe",
		"fixture-x64.exe",
	};

	for (const auto& fixture : fixtures)
	{
		auto path = repository + "\\test\\TestDwarf\\fixtures\\" + fixture;
		const uint64_t module_base = 0x50000000;
		std::vector<uint64_t> addresses;

		for (const auto& item : expected) {
			addresses.push_back(module_base + item.rva);
		}

		std::vector<DwarfReader::Result> results;
		std::string error;
		auto status = DwarfReader::resolveFile(
			path,
			module_base,
			addresses.data(),
			addresses.size(),
			results,
			&error
		);

		RELEASE_ASSERT(status == DwarfReader::Status::success);
		RELEASE_ASSERT(error.empty());
		RELEASE_ASSERT(results.size() == expected.size());

		for (size_t index = 0; index < expected.size(); index++)
		{
			const auto& actual = results[index];
			const auto& wanted = expected[index];

			RELEASE_ASSERT(actual.va == addresses[index]);
			RELEASE_ASSERT(actual.has_symbol == !wanted.symbol.empty());
			RELEASE_ASSERT(actual.symbol == wanted.symbol);
			RELEASE_ASSERT(actual.addend == wanted.addend);
			RELEASE_ASSERT(actual.has_source == !wanted.source_suffix.empty());
			RELEASE_ASSERT(actual.source_line == wanted.line);

			if (!wanted.source_suffix.empty()) {
				RELEASE_ASSERT(ends_with(actual.source_file, wanted.source_suffix));
			}
			else {
				RELEASE_ASSERT(actual.source_file.empty());
			}
		}

		// UTF-8 module paths must resolve even when the ANSI code page cannot represent them.
		auto pathW = Util::string2wstring(path);
		auto copyW = L"TestDwarf-\u6E2C\u8A66-" + std::to_wstring(GetCurrentProcessId()) + L".tmp";
		RELEASE_ASSERT(CopyFileW(pathW.c_str(), copyW.c_str(), TRUE));
		status = DwarfReader::resolveFile(
			Util::wstring2string(copyW),
			module_base,
			addresses.data(),
			addresses.size(),
			results,
			&error
		);
		RELEASE_ASSERT(DeleteFileW(copyW.c_str()));
		RELEASE_ASSERT(status == DwarfReader::Status::success);
		RELEASE_ASSERT(results.size() == expected.size());
		RELEASE_ASSERT(results.front().symbol == expected.front().symbol);

		std::ifstream fixture_stream(pathW.c_str(), std::ios::binary | std::ios::ate);
		RELEASE_ASSERT(fixture_stream.good());
		auto fixture_size = fixture_stream.tellg();
		RELEASE_ASSERT(fixture_size > 0);
		std::vector<uint8_t> image(static_cast<size_t>(fixture_size));
		fixture_stream.seekg(0, std::ios::beg);
		RELEASE_ASSERT(static_cast<bool>(fixture_stream.read(
			reinterpret_cast<char*>(image.data()),
			static_cast<std::streamsize>(image.size())
		)));

		const size_t truncations[] = {
			1,
			0x3f,
			0x40,
			0x80,
			0x100,
			image.size() / 2,
		};

		for (const auto truncated_size : truncations)
		{
			results = { DwarfReader::Result() };
			status = DwarfReader::resolveImage(
				image.data(),
				truncated_size,
				module_base,
				addresses.data(),
				addresses.size(),
				results,
				&error
			);
			RELEASE_ASSERT(status == DwarfReader::Status::invalid);
			RELEASE_ASSERT(results.empty());
			RELEASE_ASSERT(!error.empty());
		}

		DwarfReader::Limits limits;
		limits.max_file_size = image.size() - 1;
		RELEASE_ASSERT(DwarfReader::resolveImage(
			image.data(),
			image.size(),
			module_base,
			addresses.data(),
			addresses.size(),
			results,
			&error,
			limits) == DwarfReader::Status::invalid);

		limits = DwarfReader::Limits();
		limits.max_sections = 1;
		RELEASE_ASSERT(DwarfReader::resolveImage(
			image.data(),
			image.size(),
			module_base,
			addresses.data(),
			addresses.size(),
			results,
			&error,
			limits) == DwarfReader::Status::invalid);

		limits = DwarfReader::Limits();
		limits.max_units = 0;
		RELEASE_ASSERT(DwarfReader::resolveImage(
			image.data(),
			image.size(),
			module_base,
			addresses.data(),
			addresses.size(),
			results,
			&error,
			limits) == DwarfReader::Status::invalid);

		limits = DwarfReader::Limits();
		limits.max_abbreviations = 0;
		RELEASE_ASSERT(DwarfReader::resolveImage(
			image.data(),
			image.size(),
			module_base,
			addresses.data(),
			addresses.size(),
			results,
			&error,
			limits) == DwarfReader::Status::invalid);

		limits = DwarfReader::Limits();
		limits.max_dies = 0;
		RELEASE_ASSERT(DwarfReader::resolveImage(
			image.data(),
			image.size(),
			module_base,
			addresses.data(),
			addresses.size(),
			results,
			&error,
			limits) == DwarfReader::Status::invalid);

		limits = DwarfReader::Limits();
		limits.max_line_rows = 0;
		RELEASE_ASSERT(DwarfReader::resolveImage(
			image.data(),
			image.size(),
			module_base,
			addresses.data(),
			addresses.size(),
			results,
			&error,
			limits) == DwarfReader::Status::invalid);

		limits = DwarfReader::Limits();
		limits.max_string = 3;
		RELEASE_ASSERT(DwarfReader::resolveImage(
			image.data(),
			image.size(),
			module_base,
			addresses.data(),
			addresses.size(),
			results,
			&error,
			limits) == DwarfReader::Status::invalid);

		limits = DwarfReader::Limits();
		limits.max_reference_depth = 0;
		RELEASE_ASSERT(DwarfReader::resolveImage(
			image.data(),
			image.size(),
			module_base,
			addresses.data(),
			addresses.size(),
			results,
			&error,
			limits) == DwarfReader::Status::invalid);

		uint64_t overflow_address = UINT64_MAX;
		RELEASE_ASSERT(DwarfReader::resolveImage(
			image.data(),
			image.size(),
			1,
			&overflow_address,
			1,
			results,
			&error) == DwarfReader::Status::success);
		RELEASE_ASSERT(results.size() == 1);
		RELEASE_ASSERT(!results[0].has_symbol);
		RELEASE_ASSERT(!results[0].has_source);

		RELEASE_ASSERT(DwarfReader::resolveImage(
			image.data(),
			image.size(),
			module_base,
			nullptr,
			1,
			results,
			&error) == DwarfReader::Status::invalid);

		RELEASE_ASSERT(DwarfReader::resolveImage(
			image.data(),
			image.size(),
			module_base,
			nullptr,
			0,
			results,
			&error) == DwarfReader::Status::success);
		RELEASE_ASSERT(results.empty());

		uint32_t random = 0xbadc0ffe;
		for (size_t iteration = 0; iteration < 512; iteration++)
		{
			auto mutated = image;
			auto mutations = 1 + (random & 3);

			for (size_t mutation = 0; mutation < mutations; mutation++)
			{
				random = (random * 1664525u) + 1013904223u;
				auto offset = random % mutated.size();
				random = (random * 1664525u) + 1013904223u;
				mutated[offset] ^= static_cast<uint8_t>(random >> 24);
			}

			status = DwarfReader::resolveImage(
				mutated.data(),
				mutated.size(),
				module_base,
				addresses.data(),
				addresses.size(),
				results,
				nullptr
			);

			RELEASE_ASSERT(
				status == DwarfReader::Status::success ||
				status == DwarfReader::Status::no_dwarf ||
				status == DwarfReader::Status::invalid);
			RELEASE_ASSERT(results.empty() || results.size() == addresses.size());

			for (const auto& result : results)
			{
				RELEASE_ASSERT(result.symbol.size() <= DwarfReader::Limits().max_string);
				RELEASE_ASSERT(result.source_file.size() <=
					(DwarfReader::Limits().max_string * 3) + 2);
			}
		}
	}

	std::vector<DwarfReader::Result> empty_results;
	RELEASE_ASSERT(DwarfReader::resolveImage(
		nullptr,
		0,
		0,
		nullptr,
		0,
		empty_results) == DwarfReader::Status::invalid);

	const uint64_t cyclic_address = 0x60000000 + 0x1000;
	for (uint16_t version = 2; version <= 4; version++)
	{
		auto cyclic_image = dwarfCyclicReferenceFixture(version);
		std::string cyclic_error;
		RELEASE_ASSERT(DwarfReader::resolveImage(
			cyclic_image.data(),
			cyclic_image.size(),
			0x60000000,
			&cyclic_address,
			1,
			empty_results,
			&cyclic_error) == DwarfReader::Status::success);
		RELEASE_ASSERT(cyclic_error.empty());
		RELEASE_ASSERT(empty_results.size() == 1);
		RELEASE_ASSERT(!empty_results[0].has_symbol);
		RELEASE_ASSERT(!empty_results[0].has_source);
	}

	auto reject = [&](const std::vector<uint8_t>& _image)
	{
		std::string error;
		RELEASE_ASSERT(DwarfReader::resolveImage(
			_image.data(),
			_image.size(),
			0x60000000,
			&cyclic_address,
			1,
			empty_results,
			&error) == DwarfReader::Status::invalid);
		RELEASE_ASSERT(!error.empty());
		RELEASE_ASSERT(empty_results.empty());
	};
	reject(dwarfCyclicReferenceFixture(5));

	// The bytes are still present in the file, but beyond the declared
	// COFF string table, abbreviation table or DIE list respectively.
	auto truncated = dwarfCyclicReferenceFixture(4);
	truncated[0x180]--;
	reject(truncated);
	truncated = dwarfCyclicReferenceFixture(4);
	truncated[0xa8]--;
	reject(truncated);
	truncated = dwarfCyclicReferenceFixture(4);
	truncated[0x80]--;
	truncated[0x100]--;
	reject(truncated);

	// Replace the cyclic subprogram with a named function using a range
	// list. A discarded code range must not hide the subsequent real one.
	auto ranges = dwarfCyclicReferenceFixture(4);
	ranges.resize(0x1b0);
	const char section_name[] = ".debug_ranges";
	auto name_offset = ranges[0x180];
	auto name = "/" + std::to_string(name_offset);
	memcpy(ranges.data() + 0xc8, name.c_str(), name.size());
	memcpy(ranges.data() + 0x180 + name_offset, section_name, sizeof(section_name));
	dwarfFixtureWrite(ranges, 0x180, name_offset + sizeof(section_name), 4);
	dwarfFixtureWrite(ranges, 0x46, 3, 2);
	dwarfFixtureWrite(ranges, 0xd0, 48, 4);
	dwarfFixtureWrite(ranges, 0xd8, 48, 4);
	dwarfFixtureWrite(ranges, 0xdc, 0x140, 4);
	const uint8_t attributes[] = {
		0x55, 0x17, // DW_AT_ranges, DW_FORM_sec_offset
		0x03, 0x08, // DW_AT_name, DW_FORM_string
		0, 0, 0
	};
	memcpy(ranges.data() + 0x128, attributes, sizeof(attributes));
	memset(ranges.data() + 0x10d, 0, 17);
	memcpy(ranges.data() + 0x111, "method", 6);
	dwarfFixtureWrite(ranges, 0x140, 0x140000100, 8);
	dwarfFixtureWrite(ranges, 0x148, 0x140000100, 8);
	dwarfFixtureWrite(ranges, 0x150, 0x140001000, 8);
	dwarfFixtureWrite(ranges, 0x158, 0x140001010, 8);
	RELEASE_ASSERT(DwarfReader::resolveImage(
		ranges.data(), ranges.size(), 0x60000000, &cyclic_address, 1,
		empty_results) == DwarfReader::Status::success);
	RELEASE_ASSERT(empty_results.size() == 1 && empty_results[0].symbol == "method");
	dwarfFixtureWrite(ranges, 0xd0, 32, 4); // Remove the terminating pair.
	reject(ranges);
}

const TESTCASE_ARRAY testcases[] = {
	TC(TestRecursiveRWSpinLock),
	TC(TestQueueWriteInts),
	TC(TestQueueRejectsCorruptBlocks),
	TC(TestStringComparisons),
	TC(TestValueFormatting),
	TC(TestFileCleanup),
	TC(TestTextFileEncodings),
	TC(TestPEImageRejectsMalformedHeaders),
	TC(TestQueueIPC_server),
	TC(TestIPCServer),
	TC(TestDwarfReader),
	TC_END
};
