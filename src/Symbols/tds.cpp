#include "../Common/pch.h"
#include "tds.h"
#include "../Common/Range.h"
#include "../Common/Hash.h"
#include "../Common/PEImage.h"
#include "../Common/Util.h"

enum CVSst : uint16_t
{
	stModule = 0x0120,
	stAlignSym = 0x0125,
	stSrcModule = 0x0127,
	stGlobalSym = 0x0129,
	stGlobalPub = 0x012a,
	stGlobalTypes = 0x012b,
	stSegMap = 0x012d,
	stNames = 0x0130,
	stStaticSym = 0x0134
};

enum CVSymKind : uint16_t
{
	skCompile = 0x0001,
	skRegister = 0x0002,
	skUDT = 0x0004,
	skSSearch = 0x0005,
	skEnd = 0x0006,
	skSkip = 0x0007,
	skGProcRef = 0x0020,
	skGDataRef = 0x0021,
	skNamespace = 0x0025,
	skUsing = 0x0026,
	skBPRel = 0x0200,
	skLocalData = 0x0201,
	skGlobalData = 0x0202,
	skPublic = 0x0203,
	skLocalProc = 0x0204,
	skGlobalProc = 0x0205,
	skBlock32 = 0x0207,
	skEntry32 = 0x0210,
	skOptVar32 = 0x0211,
	skProcRet32 = 0x0212,
	skSaveRegs32 = 0x0213,
	skProcRef = 0x0400,
	skDataRef = 0x0401,
	skAlign = 0x0402
};

#define TDS_HDR_SIGNATURE_DELPHI            0x39304246 // 'FB09' (0x39304246) for Delphi
#define TDS_HDR_SIGNATURE_CPPBUILDER        0x41304246 // 'FB0A' (0x41304246) for C++ Builder

struct CVHdr
{
	uint32_t signature;
	uint32_t lfoDir;
};

struct CVDirEntry
{
	CVSst subsection;
	uint16_t iMod;
	uint32_t lfo;
	uint32_t cb;
};

struct CVDirHdr
{
	uint16_t cbDirHdr;
	uint16_t cbDirEntry;
	uint32_t cDir;
	LONG lfoNextDir;
	uint32_t flags;
	CVDirEntry Items[1];
};

struct CVsymRecHdr
{
	uint16_t len;
	CVSymKind symKind;
};

struct TDSssGlobalSymHdr
{
	uint16_t symhash;
	uint16_t addrhash;
	uint32_t cbSymbol;
	uint32_t cbSymHash;
	uint32_t cbAddrHash;
	uint32_t numUserDefTypes;
	uint32_t numOtherSyms;
	uint32_t numSyms;
	uint32_t numNameSpcs;
};

struct CVssAlignSymHdr
{
	uint32_t signature;
};

struct TDSsrLocalProcPayloadHdr
{
	uint32_t parent;
	uint32_t end;
	uint32_t next;
	uint32_t procLen;
	uint32_t dbgStart;
	uint32_t dbgEnd;
	uint32_t offset;
	uint16_t segment;
	uint16_t flags;
	uint32_t typeIdx;
	uint32_t nameIdx;
	uint32_t brwsOffs;
	uint8_t linkerNameLen;
#pragma warning( suppress : 4200 )
	char linkerName[];
};

struct TDSsrLocalProcPayloadFixed
{
	uint32_t parent;
	uint32_t end;
	uint32_t next;
	uint32_t procLen;
	uint32_t dbgStart;
	uint32_t dbgEnd;
	uint32_t offset;
	uint16_t segment;
	uint16_t flags;
	uint32_t typeIdx;
	uint32_t nameIdx;
	uint32_t brwsOffs;
	uint8_t linkerNameLen;
};

static_assert(
	offsetof(TDSsrLocalProcPayloadFixed, linkerNameLen) ==
		offsetof(TDSsrLocalProcPayloadHdr, linkerNameLen),
	"TDS fixed record layout changed."
);
static_assert(
	offsetof(TDSsrLocalProcPayloadHdr, linkerName) <=
		sizeof(TDSsrLocalProcPayloadFixed),
	"TDS fixed record is too small."
);

struct PESection
{
	uint32_t rva;
	uint32_t sz;

	PESection(void)
	{
		this->rva = 0;
		this->sz = 0;
	}

	PESection(uint32_t _rva, uint32_t _sz)
	{
		this->rva = _rva;
		this->sz = _sz;
	}

	PESection(const PESection& _other) = default; // default copy constructor.

	PESection& operator=(const PESection& _other) = default; // default copy operator.

	PESection(PESection&& _other) = default; // default move constructor.

	PESection& operator=(PESection&& _other) = default; // default move operator.
};

class TDSSymbolLoader
{
public:

	TDSSymbolLoader(void)
	{
		this->file_sz = 0;
		this->file_base = nullptr;
	}

	bool load(size_t _file_sz, uint8_t* _file_base)
	{
		bool success = false;

		do
		{
			this->file_sz = _file_sz;
			this->file_base = _file_base;

			if (this->file_sz < sizeof(CVHdr) ||
				this->file_sz > maximum_file_size ||
				this->file_base == nullptr) {
				break;
			}

			CVHdr header = { 0 };
			memcpy(&header, this->file_base, sizeof(header));
			if (header.signature != TDS_HDR_SIGNATURE_DELPHI &&
				header.signature != TDS_HDR_SIGNATURE_CPPBUILDER) {
				break;
			}

			static constexpr size_t directory_header_size =
				offsetof(CVDirHdr, Items);
			if (!this->isValidOffset(
					header.lfoDir,
					directory_header_size
				)) {
				break;
			}

			CVDirHdr directory = { 0 };
			memcpy(
				&directory,
				this->file_base + header.lfoDir,
				directory_header_size
			);
			if (directory.cbDirHdr < directory_header_size ||
				directory.cbDirEntry < sizeof(CVDirEntry) ||
				directory.cDir > maximum_directory_entries ||
				!this->isValidOffset(
					header.lfoDir,
					directory.cbDirHdr
				) ||
				directory.cDir >
					(this->file_sz -
						header.lfoDir -
						directory.cbDirHdr) /
						directory.cbDirEntry) {
				break;
			}

			std::vector<CVDirEntry> entries;
			entries.reserve(directory.cDir);
			for (size_t index = 0; index < directory.cDir; index++)
			{
				auto entry_offset =
					static_cast<size_t>(header.lfoDir) +
						directory.cbDirHdr +
						(index * directory.cbDirEntry);
				CVDirEntry entry = { };
				memcpy(
					&entry,
					this->file_base + entry_offset,
					sizeof(entry)
				);
				if (!this->isValidOffset(entry.lfo, entry.cb)) {
					entries.clear();
					break;
				}
				entries.emplace_back(entry);
			}
			if (entries.size() != directory.cDir) {
				break;
			}

			uint8_t* subsection_names = nullptr;
			uint8_t* subsection_names_end = nullptr;
			bool names_valid = true;

			for (const auto& entry : entries)
			{
				if (entry.subsection == CVSst::stNames)
				{
					if (subsection_names != nullptr)
					{
						names_valid = false;
						break;
					}
					subsection_names = this->file_base + entry.lfo;
					subsection_names_end = subsection_names + entry.cb;
				}
			}

			if (!names_valid) {
				break;
			}
			if (subsection_names == nullptr)
			{
				// Note: We can break here for TDS symbols for a release build.
				success = true;
				break;
			}

			if (!this->loadNames(
					subsection_names,
					subsection_names_end
				)) {
				break;
			}

			success = true;
			for (const auto& entry : entries)
			{
				auto subsection = this->file_base + entry.lfo;
				auto subsection_end = subsection + entry.cb;
				switch (entry.subsection)
				{
				case CVSst::stSrcModule:
				{
					if (!this->loadSource(
							subsection,
							subsection_end
						)) {
						success = false;
						break;
					}
					break;
				}
				case CVSst::stAlignSym:
				{
					if (entry.cb < sizeof(CVssAlignSymHdr) ||
						!this->loadSymbols(
							subsection + sizeof(CVssAlignSymHdr),
							subsection_end
						)) {
						success = false;
						break;
					}
					break;
				}
				case CVSst::stGlobalSym:
				{
					if (entry.cb < sizeof(TDSssGlobalSymHdr)) {
						success = false;
						break;
					}
					auto global_header =
						this->readUnaligned<TDSssGlobalSymHdr>(
							subsection
						);
					auto payload_size =
						static_cast<uint64_t>(global_header.cbSymbol) +
							global_header.cbSymHash +
							global_header.cbAddrHash;
					auto available =
						static_cast<uint64_t>(entry.cb) -
							sizeof(TDSssGlobalSymHdr);
					if (payload_size > available ||
						!this->loadSymbols(
							subsection + sizeof(TDSssGlobalSymHdr),
							subsection +
								sizeof(TDSssGlobalSymHdr) +
								global_header.cbSymbol
						)) {
						success = false;
						break;
					}
					break;
				}
				default:
				{
					break;
				}
				}
				if (!success) {
					break;
				}
			}

			if (!success) {
				break;
			}

		} while (0);

		// the raw pointers in names are only valid during load().
		this->names.clear();

		this->file_sz = 0;
		this->file_base = nullptr;

		return success;
	}

	bool hasSymbols(void) {
		return !this->symbol_map.empty() || !this->src_line_map.empty();
	}

	bool getSymbolName(uint64_t _rva, std::string& _name, uint64_t& _addend)
	{
		auto it = this->symbol_map.find(Range(_rva));

		if (it == this->symbol_map.end()) {
			return false;
		}

		_name = it->second;

		_addend = _rva - it->first.getA();

		return true;
	}

	bool getSourceFile(uint64_t _rva, std::string& _src_file, uint32_t& _lineno)
	{
		auto it_line = this->src_line_map.find(Range(_rva));

		if (it_line == this->src_line_map.end()) {
			return false;
		}

		auto it_file = this->src_file_map.find(it_line->second.first);

		if (it_file == this->src_file_map.end()) {
			return false;
		}

		_src_file = it_file->second;

		_lineno = it_line->second.second;

		return true;
	}

	void reservePESections(size_t _count) {
		this->pe_sections.reserve(_count);
	}

	void addPESection(uint32_t _rva, uint32_t _sz) {
		this->pe_sections.emplace_back(_rva, _sz);
	}

protected:

	const PESection* getPESection(size_t _index)
	{
		if (_index >= this->pe_sections.size()) {
			return nullptr;
		}

		return &this->pe_sections[_index];
	}

#define READ_T(V, P, T) \
	if (!this->isValidRange(P, _end, sizeof(T))) { \
		return false; \
	} \
	V = this->readUnaligned<T>(P); \
	P += sizeof(T);

#define READ_UINT16(V, P)	READ_T(V, P, uint16_t)
#define READ_UINT32(V, P)	READ_T(V, P, uint32_t)

	bool loadSource(uint8_t* _ptr, uint8_t* _end)
	{
		bool success = false;

		do
		{
			if (!this->isValidRange(_ptr, _end, 0)) {
				break;
			}
			auto base_ptr = _ptr;

			READ_UINT16(auto file_count, _ptr);
			READ_UINT16(auto segment_count, _ptr);

			if (file_count == 0) {
				break;
			}

			auto base_src_files = std::make_unique<uint32_t[]>(file_count);
			for (size_t i = 0; i < file_count; i++) {
				READ_UINT32(base_src_files[i], _ptr);
			}

			auto segment_offsets = std::make_unique<uint32_t[]>(segment_count * 2);
			for (size_t i = 0; i < (size_t)segment_count * 2; i++) {
				READ_UINT32(segment_offsets[i], _ptr);
			}

			auto segment_indexes = std::make_unique<uint16_t[]>(segment_count);
			for (size_t i = 0; i < segment_count; i++) {
				READ_UINT16(segment_indexes[i], _ptr);
			}

			for (size_t i = 0; i < file_count; i++)
			{
				if (base_src_files[i] >=
					static_cast<size_t>(_end - base_ptr)) {
					return false;
				}
				auto src_ptr = base_ptr + base_src_files[i];

				READ_UINT16(auto src_segment_count, src_ptr);
				if (src_segment_count == 0) {
					continue;
				}

				READ_UINT32(auto src_name_index, src_ptr);
				if (src_name_index == 0) {
					return false;
				}

				auto src_name = this->getName(src_name_index - 1);
				if (src_name == nullptr) {
					return false;
				}

				auto src_base_src_lines = std::make_unique<uint32_t[]>(src_segment_count);
				for (size_t x = 0; x < src_segment_count; x++) {
					READ_UINT32(src_base_src_lines[x], src_ptr);
				}

				auto src_offsets = std::make_unique<uint32_t[]>(src_segment_count * 2);
				for (size_t x = 0; x < (size_t)src_segment_count * 2; x++) {
					READ_UINT32(src_offsets[x], src_ptr);
				}

				for (size_t x = 0; x < src_segment_count; x++)
				{
					if (src_base_src_lines[x] >=
						static_cast<size_t>(_end - base_ptr)) {
						return false;
					}
					auto line_ptr = base_ptr + src_base_src_lines[x];

					READ_UINT16(auto src_seg, line_ptr);
					if (src_seg == 0) {
						return false;
					}

					READ_UINT16(auto offset_count, line_ptr);
					if (offset_count == 0) {
						continue;
					}

					auto offsets = std::make_unique<uint32_t[]>(offset_count);
					for (size_t z = 0; z < offset_count; z++) {
						READ_UINT32(offsets[z], line_ptr);
					}

					auto lines = std::make_unique<uint32_t[]>(offset_count);
					for (size_t z = 0; z < offset_count; z++) {
						READ_UINT16(lines[z], line_ptr);
					}

					auto section = this->getPESection(src_seg - 1);
					if (section == nullptr) {
						return false;
					}

					std::string src_name_str = src_name;

					auto src_hash = Hash::hash64(src_name_str);

					if (this->src_file_map.find(src_hash) == this->src_file_map.end())
					{
						if (this->src_file_map.size() >=
							maximum_loaded_entries) {
							return false;
						}
						this->src_file_map.emplace(
							src_hash,
							std::move(src_name_str)
						);
					}

					for (size_t z = 0; z < offset_count; z++)
					{
						if (lines[z] == 0) {
							// Some classic TDS producers emit zero-line
							// padding/sentinel entries. They cannot be exposed
							// through the symbol protocol, but they do not make
							// the surrounding bounded table unsafe.
							continue;
						}
						auto start =
							static_cast<uint64_t>(section->rva) +
								offsets[z];
						auto finish = start;
						if ((z + 1) != offset_count)
						{
							auto next =
								static_cast<uint64_t>(section->rva) +
									offsets[z + 1];
							// Some C++Builder tables concatenate several
							// independently sorted line sequences. Do not
							// underflow a range at a sequence boundary.
							if (next > start) {
								finish = next - 1;
							}
						}
						if (start > UINT32_MAX ||
							finish > UINT32_MAX ||
							start >=
								static_cast<uint64_t>(section->rva) +
									section->sz ||
							finish >=
								static_cast<uint64_t>(section->rva) +
									section->sz) {
							return false;
						}
						if (this->src_line_map.size() >=
							maximum_loaded_entries) {
							return false;
						}
						this->src_line_map.emplace(
							Range(
								start,
								finish
							),
							std::make_pair(src_hash, lines[z])
						);
					}
				}

			} // for (size_t i = 0; i < file_count; i++)

			success = true;

		} while (0);

		return success;
	}

#undef READ_UINT16
#undef READ_UINT32
#undef READ_T

	bool loadSymbols(uint8_t* _ptr, uint8_t* _end)
	{
		size_t record_count = 0;
		while (_ptr < _end)
		{
			if (++record_count > maximum_symbol_records ||
				!this->isValidRange(
					_ptr,
					_end,
					sizeof(CVsymRecHdr)
				)) {
				return false;
			}

			auto record_header =
				this->readUnaligned<CVsymRecHdr>(_ptr);
			if (record_header.len < sizeof(record_header.symKind)) {
				return false;
			}
			auto record_size =
				sizeof(uint16_t) +
					static_cast<size_t>(record_header.len);
			if (!this->isValidRange(_ptr, _end, record_size)) {
				return false;
			}
			auto record_end = _ptr + record_size;

			switch (record_header.symKind)
			{
			case CVSymKind::skEnd:
			{
				break;
			}
			case CVSymKind::skLocalProc:
			case CVSymKind::skGlobalProc:
			{
				auto proc_ptr = _ptr + sizeof(CVsymRecHdr);
				// Classic C++Builder omits the optional linkerNameLen byte
				// when no linker name is present, so only the fixed fields
				// through brwsOffs are required.
				static constexpr size_t proc_header_size =
					offsetof(TDSsrLocalProcPayloadHdr, linkerNameLen);
				if (!this->isValidRange(
						proc_ptr,
						record_end,
						proc_header_size
					)) {
					return false;
				}
				TDSsrLocalProcPayloadFixed proc = { 0 };
				memcpy(&proc, proc_ptr, proc_header_size);

				if (this->isValidRange(
						proc_ptr +
							offsetof(
								TDSsrLocalProcPayloadHdr,
								linkerNameLen
							),
						record_end,
						sizeof(proc.linkerNameLen)
					)) {
					proc.linkerNameLen =
						*(proc_ptr +
							offsetof(
								TDSsrLocalProcPayloadHdr,
								linkerNameLen
							));
				}

				if (proc.procLen == 0) {
					return false;
				}

				if (proc.segment == 0xFFFF) {
					break;
				}

				if (proc.segment == 0) {
					return false;
				}
				auto section = this->getPESection(proc.segment - 1);
				if (section == nullptr) {
					return false;
				}

				if (proc.offset >= section->sz ||
					proc.procLen >
						static_cast<uint64_t>(section->sz) -
							proc.offset) {
					return false;
				}

				std::string symbol_name;

				auto linker_name =
					proc_ptr +
						offsetof(
							TDSsrLocalProcPayloadHdr,
							linkerName
						);
				if (proc.linkerNameLen != 0)
				{
					if (!this->isValidRange(
							linker_name,
							record_end,
							proc.linkerNameLen
						) ||
						*linker_name == 0) {
						return false;
					}

					symbol_name = std::string(
						reinterpret_cast<const char*>(linker_name),
						static_cast<size_t>(proc.linkerNameLen)
					);
				}
				else
				{
					if (proc.nameIdx == 0) {
						return false;
					}

					auto name =
						this->getName(
							static_cast<size_t>(proc.nameIdx) - 1
						);
					if (name == nullptr) {
						return false;
					}

					symbol_name = std::string(name);
				}

				auto start =
					static_cast<uint64_t>(section->rva) +
						proc.offset;
				auto finish = start + proc.procLen - 1;
				if (start > UINT32_MAX || finish > UINT32_MAX) {
					return false;
				}
				if (this->symbol_map.size() >=
					maximum_loaded_entries) {
					return false;
				}
				this->symbol_map.emplace(
					std::piecewise_construct,
					std::forward_as_tuple(
						start,
						finish
					),
					std::forward_as_tuple(
						symbol_name
					)
				);

				break;
			}
			default:
			{
				break;
			}
			}

			_ptr = record_end;
		}

		return _ptr == _end;
	}

	bool loadNames(uint8_t* _ptr, uint8_t* _end)
	{
		if (!this->isValidRange(_ptr, _end, sizeof(uint32_t))) {
			return false;
		}

		size_t maxIdx = this->readUnaligned<uint32_t>(_ptr);
		_ptr += sizeof(uint32_t);
		if (maxIdx > maximum_names ||
			maxIdx > static_cast<size_t>(_end - _ptr) / 2) {
			return false;
		}

		this->names.reserve(maxIdx);

		for (size_t i = 0; i < maxIdx; i++)
		{
			if (!this->isValidRange(_ptr, _end, 1)) {
				return false;
			}

			// size is stored as a single byte.
			size_t sz = *_ptr;

			// skip past size byte.
			_ptr++;

			if (!this->isValidRange(_ptr, _end, sz + 1) ||
				_ptr[sz] != 0) {
				return false;
			}
			this->names.emplace_back((const char*)_ptr);

			_ptr += sz + sizeof(uint8_t);
		}

		return true;
	}

	const char* getName(size_t _index)
	{
		if (_index >= this->names.size()) {
			return nullptr;
		}

		return this->names[_index];
	}

	template<typename T>
	T readUnaligned(const uint8_t* _ptr) const
	{
		T value;
		memcpy(&value, _ptr, sizeof(value));
		return value;
	}

	bool isValidOffset(size_t _offset, size_t _length) const
	{
		return _offset <= this->file_sz &&
			_length <= this->file_sz - _offset;
	}

	bool isValidRange(
		const uint8_t* _ptr,
		const uint8_t* _end,
		size_t _length
	) const
	{
		if (_ptr == nullptr || _end == nullptr ||
			_ptr < this->file_base ||
			_end < _ptr ||
			_end > this->file_base + this->file_sz) {
			return false;
		}
		return _length <= static_cast<size_t>(_end - _ptr);
	}

	static constexpr size_t maximum_file_size = 256ULL * 1024ULL * 1024ULL;
	static constexpr size_t maximum_directory_entries = 1ULL * 1024ULL * 1024ULL;
	static constexpr size_t maximum_names = 4ULL * 1024ULL * 1024ULL;
	static constexpr size_t maximum_symbol_records = 4ULL * 1024ULL * 1024ULL;
	static constexpr size_t maximum_loaded_entries =
		4ULL * 1024ULL * 1024ULL;

	size_t file_sz;

	uint8_t* file_base;

	std::map<Range, std::string> symbol_map;

	std::map<Range, std::pair<uint64_t, uint32_t>> src_line_map;

	std::map<uint64_t, std::string> src_file_map;

	std::vector<PESection> pe_sections;

	std::vector<const char*> names;
};

void tdsLoad(const std::string& _mod_path, uint64_t _mod_base, uint64_t _mod_size, uint64_t _mod_bits, const uint64_t* _sym_va_array, const uint64_t _sym_va_count)
{
	do
	{
		// we only expect TDS symbols for 32bit modules.
		if (_mod_bits != 32) {
			break;
		}

		std::string tds_path = _mod_path.substr(0, _mod_path.find_last_of('.')) + ".tds";

		if (!Util::isValidFile(tds_path)) {
			break;
		}

		TDSSymbolLoader loader;

		if (!Util::fileMappedRead(
			_mod_path,
			[&loader](size_t _file_sz, uint8_t* _file_base, uint64_t _file_write_time)->bool
			{
				PEImage::View image;
				if (!image.initialize(_file_base, _file_sz)) {
					return false;
				}

				loader.reservePESections(image.sections().size());
				for (const auto& section : image.sections())
				{
					loader.addPESection(
						section.VirtualAddress,
						max(
							section.Misc.VirtualSize,
							section.SizeOfRawData
						)
					);
				}
				return true;
			}
		)) {
			break;
		}

		if (!Util::fileMappedRead(
			tds_path,
			[&loader](size_t _file_sz, uint8_t* _file_base, uint64_t _file_write_time)->bool
			{
				return loader.load(_file_sz, _file_base);
			}
		)) {
			break;
		}

		if (!loader.hasSymbols()) {
			break;
		}

		if (!ipcSendSymbolType(SymbolType::stTDS, tds_path)) {
			break;
		}

		for (size_t idx = 0; idx < _sym_va_count; idx++)
		{
			if (aborted()) {
				break;
			}

			std::string sym_name;

			uint64_t addend = 0;

			if (loader.getSymbolName(_sym_va_array[idx] - _mod_base, sym_name, addend))
			{
				if (!ipcSendSymbolName(
					_sym_va_array[idx],
					sym_name,
					addend
				)) {
					break;
				}
			}

			std::string src_file;

			uint32_t lineno = 0;

			if (loader.getSourceFile(_sym_va_array[idx] - _mod_base, src_file, lineno))
			{
				auto src_hash = Hash::hash64(src_file);

				auto [it, inserted] = src_hash_set.insert(src_hash);
				if (inserted)
				{
					if (!ipcSendSrcFile(
						src_hash,
						src_file,
						""
					)) {
						break;
					}
				}

				if (!ipcSendSrcLine(
					_sym_va_array[idx],
					src_hash,
					lineno
				)) {
					break;
				}
			}

		} // for (size_t idx = 0; idx < _sym_va_count; idx++)

	} while (0);
}
