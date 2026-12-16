#pragma once

enum class SymbolType : uint32_t {
	stNone = 0,
	// Internal to the profiler.
	stInternal,
	// TDS Symbols
	stTDS,
	// Dbghelp Symbols
	stCoff,
	stCv,
	stPdb,
	stExport,
	stDeferred,
	stSym,
	stDia,
	stVirtual,
	// From the first-party PE/COFF DWARF reader.
	stDWARF,
	// MAP files
	stMAP
};

#pragma pack(push, 1)
typedef struct _WonderLeakSymbolsHeader
{
	static constexpr uint64_t InvalidOffset = ULLONG_MAX;
	static constexpr uint64_t MaximumSymbolAddressCount =
		4ULL * 1024ULL * 1024ULL;

	volatile bool aborted;

	bool pdb_use_source_server;

	uint64_t pdb_search_path_offset;
	uint64_t pdb_source_server_cache_path_offset;
	uint64_t mod_path_offset;
	uint64_t mod_base;
	uint64_t mod_size;
	uint64_t mod_bits;
	uint64_t sym_va_offset;
	uint64_t sym_va_count;

#pragma warning( suppress : 4200 )
	uint8_t data[];

	void reset(void)
	{
		this->aborted = false;
		this->pdb_use_source_server = false;
		this->pdb_search_path_offset = InvalidOffset;
		this->pdb_source_server_cache_path_offset = InvalidOffset;
		this->mod_path_offset = InvalidOffset;
		this->mod_base = 0;
		this->mod_size = 0;
		this->mod_bits = 0;
		this->sym_va_offset = InvalidOffset;
		this->sym_va_count = 0;
	}

	uint64_t emit(uint8_t*& _data_ptr, const void* _buff, size_t _sz)
	{
		if (_sz == 0) {
			return InvalidOffset;
		}

		memcpy(_data_ptr, _buff, _sz);

		uint64_t offset = _data_ptr - (uint8_t*)&this->data;

		_data_ptr += _sz + 1;

		return offset;
	}

	_WonderLeakSymbolsHeader(const _WonderLeakSymbolsHeader& _other) = delete; // delete copy constructor.

	_WonderLeakSymbolsHeader& operator=(const _WonderLeakSymbolsHeader& _other) = delete; // delete copy operator.

	_WonderLeakSymbolsHeader(_WonderLeakSymbolsHeader&& _other) = delete; // delete move constructor.

	_WonderLeakSymbolsHeader& operator=(_WonderLeakSymbolsHeader&& _other) = delete; // delete move operator.

} WonderLeakSymbolsHeader;
#pragma pack(pop)

enum class WonderLeakSymbolsOpcode : uint32_t { opNone = 0, opSymbolType, opSymbolName, opSrcFile, opSrcLine };

#pragma pack(push, 1)
typedef struct _WonderLeakSymbolsDataHeader
{
	static constexpr uint64_t MaximumSize = 16ULL * 1024ULL * 1024ULL;
	static constexpr size_t MaximumSymbolNameSize = 32768;

	WonderLeakSymbolsOpcode opcode;

	uint64_t sz;

	_WonderLeakSymbolsDataHeader(void)
	{
		this->opcode = WonderLeakSymbolsOpcode::opNone;

		this->sz = 0;
	}

	_WonderLeakSymbolsDataHeader(WonderLeakSymbolsOpcode _opcode, uint64_t _sz)
	{
		this->opcode = _opcode;

		this->sz = _sz;
	}

	_WonderLeakSymbolsDataHeader(const _WonderLeakSymbolsDataHeader& _other) = default; // default copy constructor.

	_WonderLeakSymbolsDataHeader& operator=(const _WonderLeakSymbolsDataHeader& _other) = default; // default copy operator.

	_WonderLeakSymbolsDataHeader(_WonderLeakSymbolsDataHeader&& _other) = default; // default move constructor.

	_WonderLeakSymbolsDataHeader& operator=(_WonderLeakSymbolsDataHeader&& _other) = default; // default move operator.

} WonderLeakSymbolsDataHeader;
#pragma pack(pop)

#pragma pack(push, 1)
typedef struct _WonderLeakSymbolsTypeData
{
	WonderLeakSymbolsDataHeader header;

	SymbolType sym_type;

#pragma warning( suppress : 4200 )
	uint8_t data[];

	_WonderLeakSymbolsTypeData(SymbolType _sym_type, const std::string& _sym_file)
		: header(WonderLeakSymbolsOpcode::opSymbolType, _WonderLeakSymbolsTypeData::_sizeof(_sym_type, _sym_file))
	{
		this->sym_type = _sym_type;

		memcpy(&this->data, _sym_file.c_str(), _sym_file.size() + 1);
	}

	_WonderLeakSymbolsTypeData(const _WonderLeakSymbolsTypeData& _other) = delete; // delete copy constructor.

	_WonderLeakSymbolsTypeData& operator=(const _WonderLeakSymbolsTypeData& _other) = delete; // delete copy operator.

	_WonderLeakSymbolsTypeData(_WonderLeakSymbolsTypeData&& _other) = delete; // delete move constructor.

	_WonderLeakSymbolsTypeData& operator=(_WonderLeakSymbolsTypeData&& _other) = delete; // delete move operator.

	static size_t _sizeof(SymbolType _sym_type, const std::string& _sym_file)
	{
		return offsetof(WonderLeakSymbolsTypeData, data) + (_sym_file.size() + 1);
	}

} WonderLeakSymbolsTypeData;
#pragma pack(pop)

static_assert(offsetof(WonderLeakSymbolsTypeData, header) == 0, "header must be at offset 0.");

#pragma pack(push, 1)
typedef struct _WonderLeakSymbolsNameData
{
	WonderLeakSymbolsDataHeader header;

	uint64_t va;

	uint64_t addend;

#pragma warning( suppress : 4200 )
	uint8_t data[];

	_WonderLeakSymbolsNameData(uint64_t _va, const std::string& _sym_name, uint64_t _addend)
		: header(WonderLeakSymbolsOpcode::opSymbolName, _WonderLeakSymbolsNameData::_sizeof(_va, _sym_name, _addend))
	{
		this->va = _va;
		this->addend = _addend;

		memcpy(&this->data, _sym_name.c_str(), _sym_name.size() + 1);
	}

	_WonderLeakSymbolsNameData(const _WonderLeakSymbolsNameData& _other) = delete; // delete copy constructor.

	_WonderLeakSymbolsNameData& operator=(const _WonderLeakSymbolsNameData& _other) = delete; // delete copy operator.

	_WonderLeakSymbolsNameData(_WonderLeakSymbolsNameData&& _other) = delete; // delete move constructor.

	_WonderLeakSymbolsNameData& operator=(_WonderLeakSymbolsNameData&& _other) = delete; // delete move operator.

	static size_t _sizeof(uint64_t _va, const std::string& _sym_name, uint64_t _addend)
	{
		return offsetof(_WonderLeakSymbolsNameData, data) + (_sym_name.size() + 1);
	}

} WonderLeakSymbolsNameData;
#pragma pack(pop)

static_assert(offsetof(WonderLeakSymbolsNameData, header) == 0, "header must be at offset 0.");

#pragma pack(push, 1)
typedef struct _WonderLeakSymbolsSrcFileData
{
	WonderLeakSymbolsDataHeader header;

	uint64_t src_hash;

#pragma warning( suppress : 4200 )
	uint8_t data[];

	_WonderLeakSymbolsSrcFileData(uint64_t _src_hash, const std::string& _logical_src_file, const std::string& _physical_src_file)
		: header(WonderLeakSymbolsOpcode::opSrcFile, _WonderLeakSymbolsSrcFileData::_sizeof(_src_hash, _logical_src_file, _physical_src_file))
	{
		this->src_hash = _src_hash;

		memcpy(&this->data, _logical_src_file.c_str(), _logical_src_file.size() + 1);

		memcpy(&this->data[_logical_src_file.size() + 1], _physical_src_file.c_str(), _physical_src_file.size() + 1);
	}

	_WonderLeakSymbolsSrcFileData(const _WonderLeakSymbolsSrcFileData& _other) = delete; // delete copy constructor.

	_WonderLeakSymbolsSrcFileData& operator=(const _WonderLeakSymbolsSrcFileData& _other) = delete; // delete copy operator.

	_WonderLeakSymbolsSrcFileData(_WonderLeakSymbolsSrcFileData&& _other) = delete; // delete move constructor.

	_WonderLeakSymbolsSrcFileData& operator=(_WonderLeakSymbolsSrcFileData&& _other) = delete; // delete move operator.

	static size_t _sizeof(uint64_t _src_hash, const std::string& _logical_src_file, const std::string& _physical_src_file)
	{
		return offsetof(_WonderLeakSymbolsSrcFileData, data) + (_logical_src_file.size() + 1) + (_physical_src_file.size() + 1);
	}

} WonderLeakSymbolsSrcFileData;
#pragma pack(pop)

static_assert(offsetof(WonderLeakSymbolsSrcFileData, header) == 0, "header must be at offset 0.");

#pragma pack(push, 1)
typedef struct _WonderLeakSymbolsSrcLineData
{
	WonderLeakSymbolsDataHeader header;

	uint64_t va;

	uint64_t src_hash;

	uint32_t lineno;

	_WonderLeakSymbolsSrcLineData(uint64_t _va, uint64_t _src_hash, uint32_t _lineno)
		: header(WonderLeakSymbolsOpcode::opSrcLine, _WonderLeakSymbolsSrcLineData::_sizeof(_va, _src_hash, _lineno))
	{
		this->va = _va;

		this->src_hash = _src_hash;

		this->lineno = _lineno;
	}

	_WonderLeakSymbolsSrcLineData(const _WonderLeakSymbolsSrcLineData& _other) = delete; // delete copy constructor.

	_WonderLeakSymbolsSrcLineData& operator=(const _WonderLeakSymbolsSrcLineData& _other) = delete; // delete copy operator.

	_WonderLeakSymbolsSrcLineData(_WonderLeakSymbolsSrcLineData&& _other) = delete; // delete move constructor.

	_WonderLeakSymbolsSrcLineData& operator=(_WonderLeakSymbolsSrcLineData&& _other) = delete; // delete move operator.

	static size_t _sizeof(uint64_t _va, uint64_t _src_hash, uint32_t _lineno)
	{
		return sizeof(_WonderLeakSymbolsSrcLineData);
	}

} WonderLeakSymbolsSrcLineData;
#pragma pack(pop)

static_assert(offsetof(WonderLeakSymbolsSrcLineData, header) == 0, "header must be at offset 0.");
