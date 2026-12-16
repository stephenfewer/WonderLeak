#pragma once

#include "WonderLeakApplication.h"

#define EXTERNAL_MODULE_PATHS_DELIMINATOR		';'
#define IGNORE_FUNCTIONS_DELIMINATOR			';'
#define IGNORE_FUNCTIONS_MODULE_DELIMINATOR		'!'
#define SOURCE_SEARCH_PATHS_DELIMINATOR			';'
#define ENVIROMENT_VARIABLE_DELIMINATOR			';'
#define ENVIROMENT_VARIABLE_EQUAL_SEPERATOR		'='

#define EXITCODE_FAILURE		-1
#define EXITCODE_SUCCESS		0

#define PAGE_SIZE				4096

#define LEAK_BACKTRACE_MAX		96

#if defined(__BORLANDC__) && !defined(__clang__)
// BCC32.exe is not c++11 compatable so we help out here.
#define nullptr 				((void*)0)
#else

static_assert(LEAK_BACKTRACE_MAX <= 0xFFFF, "TRACE_BACKTRACE::count is a uint16_t and can only hold a max value of 0xFFFF.");

//#if defined(_DEBUG) and !defined(IPC_SERVER_IS_RELEASE_BUILD)
//#define _IPC_DEBUG_COOKIES
//#endif

#ifdef _IPC_DEBUG_COOKIES
#define IPCDATABLOCK_DEBUG_COOKIE		0xCAFEF00D

typedef uint32_t debug_cookie_type;
#endif

// Note: Store sizes as uint32_t and not size_t as we may be shared between a 64 and 32 bit process.
typedef struct _IPCDataBlock
{
	static constexpr size_t size = 512;

#ifdef _IPC_DEBUG_COOKIES
	debug_cookie_type cookie_begin;
#endif

	uint32_t sz;

	uint8_t data[
		_IPCDataBlock::size - sizeof(uint32_t)
#ifdef _IPC_DEBUG_COOKIES
			- sizeof(debug_cookie_type) - sizeof(debug_cookie_type)
#endif
	];

#ifdef _IPC_DEBUG_COOKIES
	debug_cookie_type cookie_end;
#endif

#pragma warning( suppress : 26495 )
	_IPCDataBlock(void) {
		this->sz = 0;
#ifdef _IPC_DEBUG_COOKIES
		this->cookie_begin = IPCDATABLOCK_DEBUG_COOKIE;
		this->cookie_end = IPCDATABLOCK_DEBUG_COOKIE;
#endif
	}

#pragma warning( suppress : 26495 )
	_IPCDataBlock(const _IPCDataBlock& _other)
	{
		this->sz =
			_other.sz <= sizeof(_IPCDataBlock::data) ?
				_other.sz :
				0;

		if (this->sz != 0) {
			memcpy(&this->data, _other.data, this->sz);
		}
	}

	_IPCDataBlock& operator=(const _IPCDataBlock& _other)
	{
		if (this != &_other)
		{
			this->sz =
				_other.sz <= sizeof(_IPCDataBlock::data) ?
					_other.sz :
					0;

			if (this->sz != 0) {
				memcpy(&this->data, _other.data, this->sz);
			}
		}

		return *this;
	}

} IPCDataBlock;

static_assert(sizeof(IPCDataBlock) == IPCDataBlock::size, "IPCDataBlock must be 512 bytes");

enum WonderLeakLeakType : uint32_t {
	ltNone = 0,
	// Internal (not exposed to user).
	ltInternalHooks,
	// Windows
	ltWindowsHeap,
	lpWindowsHandle,
	lpWindowsCriticalSection,
	lpWindowsTLS,
	lpWindowsFLS,
	// Third Party.
	ltBorlandHeap,
	// User Types (API). Note: This must me the last entry, as we allocate user tpyes after this.
	ltUserTypes,
	// End.
	ltMAX,
};

static const char* WonderLeakLeakTypeNames[WonderLeakLeakType::ltMAX] = {
	"None",
	"Internal Hooks",
	"Windows Heap",
	"Windows Handle",
	"Windows Critical Section",
	"Windows Thread Local Storage",
	"Windows Fiber Local Storage",
	"Borland Heap",
	"User Heap/Handle Types (API)"
};

#define LEAK_FLAGS_NONE			0
#define INVALID_THREAD_ID		0
#define INVALID_HEAP_PTR		0

#pragma pack(push, 1)
typedef struct _WonderLeakMemoryLeak
{
	WonderLeakLeakType type;
	uint32_t flags;
	uint32_t tid;
	uint64_t heap;
	uint64_t value;
	uint64_t sz;
	uint64_t aid;
	uint32_t hash;
	// data may not exceed capacity of a single WonderLeakOpcodeData to be held in a single IPCDataBlock::data
	uint64_t data_sz;
	uint8_t data[256];

	bool operator==(const _WonderLeakMemoryLeak& _other) const
	{
		if (this->type != _other.type) { return false; }

		if (this->flags != _other.flags) { return false; }

		if (this->tid != _other.tid) { return false; }

		if (this->heap != _other.heap) { return false; }

		if (this->value != _other.value) { return false; }

		if (this->sz != _other.sz) { return false; }

		if (this->aid != _other.aid) { return false; }

		if (this->hash != _other.hash) { return false; }

		if (this->data_sz != _other.data_sz) { return false; }

		if (memcmp(&this->data, &_other.data, static_cast<size_t>(this->data_sz)) != 0) { return false; }

		return true;
	}

	bool operator!=(const _WonderLeakMemoryLeak& _other) const
	{
		return !this->operator==(_other);
	}

#if defined(WONDERLEAK_CORE)

	friend void to_json(nlohmann::json& j, const _WonderLeakMemoryLeak& t)
	{
		j["type"] = t.type;
		j["flags"] = t.flags;
		j["tid"] = t.tid;
		j["heap"] = t.heap;
		j["value"] = t.value;
		j["sz"] = t.sz;
		j["aid"] = t.aid;
		j["hash"] = t.hash;
		// we dont serialize data_sz, instead we base64 encode the data so
		// when we decode, we can get back both data_sz and data.
		j["data"] = base64_encode(t.data, (size_t)t.data_sz);
	}

	friend void from_json(const nlohmann::json& j, _WonderLeakMemoryLeak& t)
	{
		j.at("type").get_to(t.type);
		j.at("flags").get_to(t.flags);
		j.at("tid").get_to(t.tid);
		j.at("heap").get_to(t.heap);
		j.at("value").get_to(t.value);
		j.at("sz").get_to(t.sz);
		j.at("aid").get_to(t.aid);
		j.at("hash").get_to(t.hash);

		std::string buff;

		j.at("data").get_to(buff);

		static constexpr size_t maximum_encoded_data_size =
			((sizeof(_WonderLeakMemoryLeak::data) + 2) / 3) * 4;
		if (buff.size() > maximum_encoded_data_size ||
			(!buff.empty() && (buff.size() % 4) != 0))
		{
			throw std::runtime_error("invalid serialized allocation");
		}

		auto first_padding = buff.find('=');
		auto encoded_size =
			first_padding == std::string::npos ?
				buff.size() :
				first_padding;
		for (size_t index = 0; index < encoded_size; index++)
		{
			auto character = buff[index];
			if (!((character >= 'A' && character <= 'Z') ||
				(character >= 'a' && character <= 'z') ||
				(character >= '0' && character <= '9') ||
				character == '+' ||
				character == '/')) {
				throw std::runtime_error("invalid serialized allocation");
			}
		}
		if (first_padding != std::string::npos)
		{
			auto padding = buff.size() - first_padding;
			if (padding > 2 ||
				first_padding < buff.size() - 2) {
				throw std::runtime_error("invalid serialized allocation");
			}
			for (size_t index = first_padding;
				index < buff.size();
				index++)
			{
				if (buff[index] != '=') {
					throw std::runtime_error(
						"invalid serialized allocation"
					);
				}
			}
		}

		// XXX: ideally we decode directly into the t.data array.
		auto data = base64_decode(buff);

		if (t.type == WonderLeakLeakType::ltNone ||
			data.length() > sizeof(_WonderLeakMemoryLeak::data) ||
			base64_encode(data) != buff)
		{
			throw std::runtime_error("invalid serialized allocation");
		}

		t.data_sz = data.length();
		SecureZeroMemory(&t.data[0], sizeof(t.data));
		if (t.data_sz != 0) {
			memcpy(&t.data[0], data.data(), (size_t)t.data_sz);
		}
	}
#endif

} WonderLeakMemoryLeak;
#pragma pack(pop)

enum class WonderLeakOpcode : uint32_t { 
	opNone = 0, 
	opHello, 
	opGoodBye, 
	opBackTraceData, 
	opSnapshotCreate, 
	opMemoryLeakData, 
	opThreadName, 
	opSymbolName,
	opUserLeakTypeCreate
};

#pragma pack(push, 1)
typedef struct _WonderLeakOpcodeData
{
	WonderLeakOpcode opcode;

	union
	{
		struct {
			uint64_t map_count;
		} backtrace_data;

		struct {
			uint64_t timestamp;
			wchar_t nameW[(sizeof(_IPCDataBlock::data) - sizeof(WonderLeakOpcode) - sizeof(uint64_t)) / sizeof(wchar_t)];
		} snapshot_create;

		struct {
			WonderLeakMemoryLeak leak;
		} memory_leak_data;

		struct {
			DWORD tid;
			wchar_t nameW[(sizeof(_IPCDataBlock::data) - sizeof(WonderLeakOpcode) - sizeof(DWORD)) / sizeof(wchar_t)];
		} thread_name;

		struct {
			uint64_t sz;
			uint64_t va;
			uint64_t addend;
			wchar_t nameW[(sizeof(_IPCDataBlock::data) - sizeof(WonderLeakOpcode) - sizeof(uint64_t) - sizeof(uint64_t) - sizeof(uint64_t)) / sizeof(wchar_t)];
		} symbol_name;

		struct {
			WonderLeakLeakType leak_type;
			wchar_t nameW[(sizeof(_IPCDataBlock::data) - sizeof(WonderLeakOpcode) - sizeof(WonderLeakLeakType)) / sizeof(wchar_t)];
		} userleaktype_create;

	} data;

#pragma warning( suppress : 26495 )
	explicit _WonderLeakOpcodeData(WonderLeakOpcode _opcode)
	{
		this->opcode = _opcode;
	}

} WonderLeakOpcodeData;
#pragma pack(pop)

static_assert(sizeof(WonderLeakOpcodeData) <= sizeof(IPCDataBlock::data), "WonderLeakOpcodeData must fit in a single IPCDataBlock::data buffer.");

typedef struct _WonderLeakStat
{
	_WonderLeakStat(void)
	{
		this->count = 0;
		this->sz = 0;
	}

	bool operator==(const _WonderLeakStat& _other) const
	{
		if (this->count != _other.count) { return false; }

		if (this->sz != _other.sz) { return false; }

		return true;
	}

	bool operator!=(const _WonderLeakStat& _other) const
	{
		return !this->operator==(_other);
	}

	volatile __int64 count;

	volatile __int64 sz;

#if defined(WONDERLEAK_CORE)

	// To avoid numberout casting warnings about volatile, we implement
	// our own to-json/from_json instead of using NLOHMANN_DEFINE_TYPE_INTRUSIVE

	friend void to_json(nlohmann::json& j, const _WonderLeakStat& t)
	{
		j["count"] = (__int64)t.count;
		j["sz"] = (__int64)t.sz;
	}

	friend void from_json(const nlohmann::json& j, _WonderLeakStat& t)
	{
		__int64 value = 0;

		j.at("count").get_to(value);

		t.count = value;

		j.at("sz").get_to(value);

		t.sz = value;
	}

#endif

} WonderLeakStat;

typedef struct _WonderLeakStats
{
	WonderLeakStat memory_allocation_total;

	WonderLeakStat memory_allocation_current;

	_WonderLeakStats(void) = default;

	bool operator==(const _WonderLeakStats& _other) const
	{
		if (this->memory_allocation_total != _other.memory_allocation_total) { return false; }

		if (this->memory_allocation_current != _other.memory_allocation_current) { return false; }

		return true;
	}

	bool operator!=(const _WonderLeakStats& _other) const
	{
		return !this->operator==(_other);
	}

#if defined(WONDERLEAK_CORE)
	NLOHMANN_DEFINE_TYPE_INTRUSIVE(_WonderLeakStats, memory_allocation_total, memory_allocation_current);
#endif

} WonderLeakStats;

// Note: We share this across process which may be of differing archs, 
// so not size_t or void* data types should be used.

typedef struct _WonderLeakConfigOptions
{
	uint64_t memory_leak_data_maxsz;

	uint32_t backtrace_max;

	bool snapshot_on_termination;

	bool ignore_dllload_allocations;

	bool enabled_leaks[WonderLeakLeakType::ltMAX];

	void reset(void)
	{
		// Note: We hard code these to the defaults from Settings.h

		this->memory_leak_data_maxsz = sizeof(WonderLeakOpcodeData::data.memory_leak_data.leak.data);
		
		this->backtrace_max = LEAK_BACKTRACE_MAX;

		this->snapshot_on_termination = true;

		this->ignore_dllload_allocations = false;

		for (auto i = 0; i < WonderLeakLeakType::ltMAX; i++) {
			this->enabled_leaks[i] = true;
		}
	}

	_WonderLeakConfigOptions(void)
	{
		this->reset();
	}

	_WonderLeakConfigOptions(const _WonderLeakConfigOptions& _other) = default; // default copy constructor.

	_WonderLeakConfigOptions& operator=(const _WonderLeakConfigOptions& _other) = default; // default copy operator.

	_WonderLeakConfigOptions(_WonderLeakConfigOptions&& _other) = default; // default move constructor.

	_WonderLeakConfigOptions& operator=(_WonderLeakConfigOptions&& _other) = default; // default move operator.

} WonderLeakConfigOptions;

typedef struct _WonderLeakConfig
{
	wchar_t orig_current_dirW[512];

	struct
	{
		uint64_t snapshot_generate_remote;

	} callbacks;

	WonderLeakConfigOptions options;

	void reset(void)
	{
		this->orig_current_dirW[0] = 0;

		this->callbacks.snapshot_generate_remote = 0;

		this->options.reset();
	}

	_WonderLeakConfig(const _WonderLeakConfig& _other) = default; // default copy constructor.

	_WonderLeakConfig& operator=(const _WonderLeakConfig& _other) = default; // default copy operator.

	_WonderLeakConfig(_WonderLeakConfig&& _other) = default; // default move constructor.

	_WonderLeakConfig& operator=(_WonderLeakConfig&& _other) = default; // default move operator.

} WonderLeakConfig;

typedef struct alignas(PAGE_SIZE) _WonderLeakSharedMemory
{
	WonderLeakStats stats;

	WonderLeakConfig config;

	_WonderLeakSharedMemory(const _WonderLeakSharedMemory& _other) = delete; // delete copy constructor.

	_WonderLeakSharedMemory& operator=(const _WonderLeakSharedMemory& _other) = delete; // delete copy operator.

	_WonderLeakSharedMemory(_WonderLeakSharedMemory&& _other) = delete; // delete move constructor.

	_WonderLeakSharedMemory& operator=(_WonderLeakSharedMemory&& _other) = delete; // delete move operator.

} WonderLeakSharedMemory;

static_assert(sizeof(WonderLeakSharedMemory) % PAGE_SIZE == 0, "sizeof(WonderLeakSharedMemory) should be page aligned.");

#endif // #if defined(__BORLANDC__) && !defined(__clang__)
