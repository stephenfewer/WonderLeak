#include "../Common/pch.h"
#include "Symbols.h"
#include "Session.h"
#include "../Common/Util.h"
#include "ModuleInfo.h"
#include "Settings.h"
#include "BorlandDemangle.h"
#include "../Common/Hash.h"
#include "../Common/IPCServer.h"
#include "../Symbols/WonderLeakSymbols.h"
#include "../WonderLeak.h"

#include <llvm/Demangle/Demangle.h>

namespace nlohmann
{
	void adl_serializer<class std::shared_ptr<class Symbols>, void>::to_json(json& j, const std::shared_ptr<Symbols>& t)
	{
		if (t == nullptr) {
			j = nullptr;
		}
		else {
			j = *t;
		}
	}

	void adl_serializer<class std::shared_ptr<class Symbols>, void>::from_json(const json& j, std::shared_ptr<Symbols>& t)
	{
		if (j.is_null()) {
			t = nullptr;
		}
		else {
			t = std::make_shared<Symbols>(j.get<Symbols>());
		}
	}
}

Symbols::Symbols(void)
{
	this->type = SymbolType::stNone;
}

Symbols::Symbols(const std::string& _file, SymbolType _type)
{
	this->file = _file;
	this->type = _type;
}

bool Symbols::operator==(const Symbols& _other) const
{
	if (this->sym_map != _other.sym_map) { return false; }

	if (this->symname_map != _other.symname_map) { return false; }

	if (this->srcfile_map != _other.srcfile_map) { return false; }

	if (this->srcline_map != _other.srcline_map) { return false; }

	if (this->file != _other.file) { return false; }

	if (this->type != _other.type) { return false; }

	return true;
}

bool Symbols::operator!=(const Symbols& _other) const
{
	return !this->operator==(_other);
}


std::string& Symbols::getFilePath(void)
{
	return this->file;
}

SymbolType Symbols::getSymbolType(void)
{
	return this->type;
}

const char* Symbols::getSymbolTypeName(void)
{
	switch (this->type)
	{
	case SymbolType::stInternal:
		break;
	case SymbolType::stTDS:
		return "TDS Symbols";
	case SymbolType::stCoff:
		return "COFF Symbols";
	case SymbolType::stCv:
		return "CV Symbols";
	case SymbolType::stPdb:
		return "PDB Symbols";
	case SymbolType::stExport:
		return "Export Symbols";
	case SymbolType::stDeferred:
		return "Deferred Symbols";
	case SymbolType::stSym:
		return "Sym Symbols";
	case SymbolType::stDia:
		return "Dia Symbols";
	case SymbolType::stVirtual:
		return "Virtual Symbols";
	case SymbolType::stDWARF:
		return "DWARF Symbols";
	case SymbolType::stMAP:
		return "MAP Symbols";
	default:
		DEBUGBREAK_ASSERT(0);
		break;
	}

	return nullptr;
}

size_t Symbols::getSymbolCount(void)
{
	return this->sym_map.size();
}

bool Symbols::validate(
	uint64_t _module_base,
	uint64_t _module_size
) const
{
	static constexpr size_t maximum_entries = 4ULL * 1024ULL * 1024ULL;
	static constexpr size_t maximum_symbol_size = 32768;
	static constexpr size_t maximum_path_size = 1024 * 1024;

	if (this->type <= SymbolType::stNone ||
		this->type > SymbolType::stMAP ||
		this->file.size() > maximum_path_size ||
		this->sym_map.size() > maximum_entries ||
		this->symname_map.size() > maximum_entries ||
		this->srcfile_map.size() > maximum_entries ||
		this->srcline_map.size() > maximum_entries ||
		(_module_size != 0 &&
			_module_base > UINT64_MAX - (_module_size - 1))) {
		return false;
	}
	auto module_end =
		_module_size == 0 ?
			0 :
			_module_base + _module_size - 1;

	for (const auto& pair : this->symname_map)
	{
		if (pair.second.first.empty() ||
			pair.second.first.size() > maximum_symbol_size ||
			pair.second.second.size() > maximum_path_size ||
			pair.first != Hash::hash64(pair.second.first)) {
			return false;
		}
	}
	for (const auto& pair : this->sym_map)
	{
		if (pair.first == 0 ||
			this->symname_map.find(pair.second.first) ==
				this->symname_map.end() ||
			pair.second.second > pair.first ||
			(_module_size != 0 &&
				(pair.first < _module_base ||
					pair.first > module_end ||
					pair.second.second >
						pair.first - _module_base))) {
			return false;
		}
	}
	for (const auto& pair : this->srcfile_map)
	{
		if (pair.second.first.empty() ||
			pair.second.first.size() > maximum_path_size ||
			pair.second.second.size() > maximum_path_size ||
			pair.first != Hash::hash64(pair.second.first)) {
			return false;
		}
	}
	for (const auto& pair : this->srcline_map)
	{
		if (pair.first == 0 ||
			pair.second.second == INVALID_SRCLINE_NUMBER ||
			this->srcfile_map.find(pair.second.first) ==
				this->srcfile_map.end() ||
			(_module_size != 0 &&
				(pair.first < _module_base ||
					pair.first > module_end))) {
			return false;
		}
	}

	return true;
}

void Symbols::addSymbolSrcFile(uint64_t _src_hash, const std::string& _logical_src_file, const std::string& _physical_src_file)
{
	auto srcfile_it = this->srcfile_map.find(_src_hash);
	if (srcfile_it == this->srcfile_map.end())
	{
		this->srcfile_map.emplace(
			std::piecewise_construct,
			std::forward_as_tuple(_src_hash),
			std::forward_as_tuple(_logical_src_file, _physical_src_file)
		);
	}
}

void Symbols::addSymbolSrcLine(uint64_t _va, uint64_t _src_hash, uint32_t _lineno)
{
	DEBUGBREAK_ASSERT(_va != 0);

	DEBUGBREAK_ASSERT(this->srcfile_map.find(_src_hash) != this->srcfile_map.end());

	this->srcline_map[_va] = std::make_pair(_src_hash, _lineno);
}

bool Symbols::getSymbolSrcLine(uint64_t _va, const std::string*& _logical_src_file, const std::string*& _physical_src_file, uint32_t& _lineno)
{
	auto srcline_it = this->srcline_map.find(_va);
	if (srcline_it == this->srcline_map.end()) {
		return false;
	}

	auto srcfile_it = this->srcfile_map.find(srcline_it->second.first);
	if (srcfile_it == this->srcfile_map.end())
	{
		DEBUGBREAK_ASSERT(0);
		return false;
	}

	_logical_src_file = &srcfile_it->second.first;

	_physical_src_file = &srcfile_it->second.second;

	_lineno = srcline_it->second.second;

	return true;
}

bool Symbols::srcFileGetIgnore(const std::string& _src_file, SourceLang _src_lang, uint32_t _lineno, bool& _ignore)
{
	bool result = false;
	_ignore = false;

	do
	{
		if (_src_file.empty() || _src_lang == SourceLang::slUnknown || _lineno == INVALID_SRCLINE_NUMBER) {
			break;
		}

		const auto ignore_tag = Symbols::srcLangIgnoreTag(_src_lang);
		if (ignore_tag.empty()) {
			BREAK_ASSERT;
		}

		std::string src_buffer;

		if (!Util::readTextFile(_src_file, src_buffer, nullptr, nullptr, nullptr)) {
			break;
		}

		// bail out early if no ignore tag is found anywhere in the source file.
		if (src_buffer.find(ignore_tag) == std::string::npos) {
			break;
		}

		// by here, we know the source file has ignore tag(s) but we need to see if the
		// line number we are testing if tagged as ignore.
		result = true;

		std::istringstream iss(src_buffer);

		std::string src_line;

		while (std::getline(iss, src_line))
		{
			if (_lineno-- == 1)
			{
				if (src_line.find(ignore_tag) != std::string::npos) {
					_ignore = true;
				}

				break;
			}
		}

	} while (0);

	return result;
}

bool Symbols::srcFileSetIgnore(const std::string& _src_file, SourceLang _src_lang, uint32_t _lineno)
{
	if (_src_file.empty() || _src_lang == SourceLang::slUnknown || _lineno == INVALID_SRCLINE_NUMBER) {
		return false;
	}

	const auto ignore_tag = Symbols::srcLangIgnoreTag(_src_lang);
	std::string src_buffer;
	EncodingType src_encoding = EncodingType::utf8;
	if (ignore_tag.empty() || !Util::readTextFile(_src_file, src_buffer, nullptr, nullptr, &src_encoding)) {
		return false;
	}

	// Insert at the requested line only, retaining the original line endings and trailing whitespace.
	size_t begin = 0;
	while (--_lineno != 0)
	{
		auto newline = src_buffer.find('\n', begin);
		if (newline == std::string::npos) {
			return false;
		}
		begin = newline + 1;
	}
	if (begin == src_buffer.size()) {
		return false;
	}
	auto end = src_buffer.find('\n', begin);
	if (end == std::string::npos) {
		end = src_buffer.size();
	}
	if (src_buffer.find(ignore_tag, begin) < end) {
		return true;
	}
	while (end > begin && (src_buffer[end - 1] == '\r' || src_buffer[end - 1] == '\t' || src_buffer[end - 1] == ' ')) {
		--end;
	}
	src_buffer.insert(end, ignore_tag);
	return Util::writeTextFile(_src_file, src_buffer, src_encoding);
}

SourceLang Symbols::srcLangResolve(const std::string& _src_file)
{
	auto pos = _src_file.find_last_of('.');

	if (pos != std::string::npos)
	{
		auto ext = _src_file.substr(pos + 1);

		std::transform(
			ext.begin(),
			ext.end(),
			ext.begin(),
			[](char c)->char
			{
				return static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
			}
		);

		if (ext == "cpp" ||
			ext == "c" ||
			ext == "cc" ||
			ext == "cxx" ||
			ext == "hpp" ||
			ext == "hxx" ||
			ext == "h" ||
			ext == "hh" ||
			ext == "inl"
			) {
			return SourceLang::slCPlusPlus;
		}
		else if (ext == "cs") {
			return SourceLang::slCSharp;
		}
		else if (ext == "pas" || ext == "pp") {
			return SourceLang::slPascal;
		}
		else if (ext == "rs") {
			return SourceLang::slRust;
		}
		else if (ext == "go") {
			return SourceLang::slGo;
		}
	}

	return SourceLang::slUnknown;
};

std::string Symbols::srcLangIgnoreTag(SourceLang _src_lang)
{
	switch (_src_lang)
	{
	case SourceLang::slCPlusPlus:
	case SourceLang::slCSharp:
	case SourceLang::slPascal:
	case SourceLang::slRust:
	case SourceLang::slGo:
		return "// " APPLICATION_SOURCE_IGNORE_TAG;
	default:
		BREAK_ASSERT;
	}

	return "";
}

// We may have an absolute file path (which may or may not be valid):
//     C:\src\WonderLeak\src\GUI\SourceFile.cpp
// or a relative path (which may or may not follow the same structure on the current system, see belwo):
//     minkernel\crts\ucrt\src\appcrt\misc\errno.cpp 
//
// To locate the relative path we search against an array of source paths
//    C:\\Program Files (x86)\\Windows Kits\\10\\Source\\10.0.19041.0\\ucrt\\
//
// However we the paths cannot be simply appended, we need to decompose each path item in the input path: minkernel, crts, ucrt, src, appcrt, misc, errno.cpp 
// and, working backwards, test the recomposed portion against a search path
//    C:\\Program Files (x86)\\Windows Kits\\10\\Source\\10.0.19041.0\\ucrt\\errno.cpp <-- not valid
//    C:\\Program Files (x86)\\Windows Kits\\10\\Source\\10.0.19041.0\\ucrt\\misc\\errno.cpp <-- valid!
bool Symbols::srcFileResolve(std::string& _src_file, SourceLang& _src_lang)
{
	// XXX: do we need to normalize '/' to '\\'
	/*
	auto normalized_orig_path = this->orig_path;
	std::transform(
		normalized_orig_path.begin(),
		normalized_orig_path.end(),
		normalized_orig_path.begin(),
		[](char c)->char
		{
			return c == '/' ? '\\' : c;
		}
	);
	*/

	if (Util::isValidFile(_src_file))
	{
		_src_lang = Symbols::srcLangResolve(_src_file);
		return true;
	}

	auto curr_file_path_items = Util::split(_src_file, '\\');

	auto paths = Settings::get().getSymbolsSourceSearchPaths();

	auto source_paths = Util::split(paths, SOURCE_SEARCH_PATHS_DELIMINATOR);

	for (auto& source_path : source_paths)
	{
		std::string generated_file_path;

		for (auto it = curr_file_path_items.rbegin(); it != curr_file_path_items.rend(); ++it)
		{
			if (it->empty()) {
				continue;
			}

			if (generated_file_path.empty()) {
				generated_file_path = *it;
			}
			else {
				generated_file_path = *it + "\\" + generated_file_path;
			}

			auto maybe_path = Util::string_format(
				"%s%s%s",
				source_path.c_str(),
				((source_path.back() == '\\' || generated_file_path.front() == '\\') ? "" : "\\"),
				generated_file_path.c_str()
			);

			if (Util::isValidFile(maybe_path))
			{
				_src_file = std::move(maybe_path);

				_src_lang = Symbols::srcLangResolve(_src_file);

				return true;
			}
		}
	}

	_src_lang = SourceLang::slUnknown;

	return false;
}

void Symbols::addSymbol(uint64_t _va, const std::string& _symname, uint64_t _addend)
{
	if ((_va == 0) || _symname.empty()) {
		RETURN_ASSERT;
	}

	auto symname_hash = Hash::hash64(_symname);

	auto symname_it = this->symname_map.find(symname_hash);
	if (symname_it == this->symname_map.end())
	{
		std::string demangled_symname;

		this->demangleName(_symname, demangled_symname);

		// demangled_symname will be empty if the name was not mangled, we store the empty name
		// to avoid suplicating the orig symname.

		this->symname_map.emplace(
			std::piecewise_construct,
			std::forward_as_tuple(symname_hash),
			std::forward_as_tuple(_symname, demangled_symname)
		);
	}

	this->sym_map[_va] = std::make_pair(symname_hash, _addend);
}

bool Symbols::getSymbol(uint64_t _va, const std::string*& _orig_symname, const std::string*& _demangled_symname, uint64_t& _addend)
{
	auto sym_it = this->sym_map.find(_va);
	if (sym_it == this->sym_map.end()) {
		return false;
	}

	auto symname_it = this->symname_map.find(sym_it->second.first);
	if (symname_it == this->symname_map.end())
	{
		DEBUGBREAK_ASSERT(0);
		return false;
	}

	_orig_symname = &symname_it->second.first;

	if (symname_it->second.second.empty()) {
		_demangled_symname = _orig_symname;
	}
	else {
		_demangled_symname = &symname_it->second.second;
	}

	_addend = sym_it->second.second;

	return true;
}

bool Symbols::demangleName(const std::string& _orig_symname, std::string& _demangled_symname)
{
	static constexpr size_t maximum_mangled_name_size = 4096;
	static constexpr size_t maximum_demangled_name_size = 32768;

	_demangled_symname.clear();

	if (!_orig_symname.empty() && _orig_symname.size() <= maximum_mangled_name_size)
	{
		switch (_orig_symname[0])
		{
		case '?':
		{
			auto demangled = llvm::microsoftDemangle(_orig_symname, nullptr, nullptr);
			if (demangled == nullptr) {
				break;
			}

			const auto demangled_size = strnlen(demangled, maximum_demangled_name_size + 1);
			if (demangled_size <= maximum_demangled_name_size) {
				_demangled_symname.assign(demangled, demangled_size);
			}

			std::free(demangled);

			return !_demangled_symname.empty();
		}
		case '_':
		{
			auto pos = _orig_symname.find_first_not_of('_');

			// A valid Itanium encoding requires 1-4 leading underscores, followed by 'Z'.
			if (pos == 0 || pos > 4 || _orig_symname[pos] != 'Z') {
				break;
			}

			auto demangled = llvm::itaniumDemangle(_orig_symname);
			if (demangled == nullptr) {
				break;
			}

			const auto demangled_size = strnlen(demangled, maximum_demangled_name_size + 1);
			if (demangled_size <= maximum_demangled_name_size) {
				_demangled_symname.assign(demangled, demangled_size);
			}

			std::free(demangled);

			return !_demangled_symname.empty();
		}
		case '@':
		{
			if (!BorlandDemangle::demangle(_orig_symname, _demangled_symname)) {
				break;
			}

			if (_demangled_symname.size() > maximum_demangled_name_size) {
				_demangled_symname.clear();
				break;
			}

			return true;
		}
		default: {
			break;
		}
		}
	}

	return false;
}

std::shared_ptr<Symbols> Symbols::load(Session* _session, const std::string& _pdb_search_path, const std::string& _pdb_source_server_cache_path, bool _pdb_use_source_server, ModuleInfo& _mod_info, std::vector<uint64_t>& _va_vec)
{
	std::shared_ptr<Symbols> result;

	std::thread thread;
	bool protocol_valid = true;

	IPCServer ipc;

	HANDLE cancel_handle = NULL;

	do
	{
		if (_mod_info.path.empty() ||
			_mod_info.size == 0 ||
			_mod_info.base > UINT64_MAX - (_mod_info.size - 1) ||
			_va_vec.empty() ||
			_va_vec.size() >
				WonderLeakSymbolsHeader::MaximumSymbolAddressCount) {
			BREAK_ASSERT;
		}
		const auto module_base = _mod_info.base;
		const auto module_end = _mod_info.base + _mod_info.size - 1;
		bool addresses_valid = true;
		for (auto address : _va_vec)
		{
			if (address < module_base || address > module_end)
			{
				addresses_valid = false;
				break;
			}
		}
		if (!addresses_valid) {
			BREAK_ASSERT;
		}

		// emit() leaves one separator byte after each value. Account for those
		// bytes and reject every overflow before allocating the shared mapping.
		uint64_t header_sz = offsetof(WonderLeakSymbolsHeader, data);
		auto add_header_size = [&header_sz](uint64_t _size)->bool
		{
			if (_size > UINT64_MAX - header_sz) {
				return false;
			}
			header_sz += _size;
			return true;
		};
		auto pdb_search_path_size =
			static_cast<uint64_t>(_pdb_search_path.size());
		auto source_cache_path_size =
			static_cast<uint64_t>(_pdb_source_server_cache_path.size());
		auto module_path_size =
			static_cast<uint64_t>(_mod_info.path.size());
		auto symbol_address_count =
			static_cast<uint64_t>(_va_vec.size());
		if (pdb_search_path_size > UINT64_MAX - 2 ||
			source_cache_path_size > UINT64_MAX - 2 ||
			module_path_size > UINT64_MAX - 2 ||
			symbol_address_count >
				(UINT64_MAX - 1) / sizeof(uint64_t) ||
			!add_header_size(pdb_search_path_size + 2) ||
			!add_header_size(
				source_cache_path_size + 2
			) ||
			!add_header_size(module_path_size + 2) ||
			!add_header_size(
				(symbol_address_count * sizeof(uint64_t)) + 1
			)) {
			BREAK_ASSERT;
		}

		if (header_sz % PAGE_SIZE != 0) {
			auto padding = PAGE_SIZE - (header_sz % PAGE_SIZE);
			if (!add_header_size(padding)) {
				BREAK_ASSERT;
			}
		}
		if (header_sz >
			IPCDataStream::maximum_shared_memory_size() -
				IPCDataStream::queue_size()) {
			BREAK_ASSERT;
		}

		std::wstring enviromentW;

		if (!ipc.init(_T(WONDERLEAK_IPC_BASE_ENV), _T(WONDERLEAK_IPC_SIZE_ENV), header_sz, enviromentW)) {
			BREAK_ASSERT;
		}

		if (enviromentW.empty()) {
			BREAK_ASSERT;
		}

		auto header = (WonderLeakSymbolsHeader*)ipc.smem();
		if (header == nullptr) {
			BREAK_ASSERT;
		}

		header->reset();

		auto data_ptr = (uint8_t*)&header->data;

		header->pdb_search_path_offset = header->emit(data_ptr, _pdb_search_path.c_str(), _pdb_search_path.size() + 1);

		header->pdb_source_server_cache_path_offset = header->emit(data_ptr, _pdb_source_server_cache_path.c_str(), _pdb_source_server_cache_path.size() + 1);

		header->pdb_use_source_server = _pdb_use_source_server;

		header->mod_path_offset = header->emit(data_ptr, _mod_info.path.c_str(), _mod_info.path.size() + 1);

		header->mod_base = _mod_info.base;

		header->mod_size = _mod_info.size;

		header->mod_bits = _mod_info.bits;

		header->sym_va_offset = header->emit(data_ptr, _va_vec.data(), (_va_vec.size() * sizeof(uint64_t)));

		header->sym_va_count = _va_vec.size();

		std::string symbol_helper_path;

		if (!Util::getSpecialDirectory(
				Util::SpecialDirectories::sdApplication,
				symbol_helper_path,
				nullptr,
				APPLICATION_COMPONENT_SYMBOLS
			)) {
			BREAK_ASSERT;
		}
		std::unique_ptr<wchar_t[]> envW;

		// Note: We have to merge the current process enviroment so wininet.dll (via dbghelp) will work as expected,
		// as winintet may want to cache from the users profile and may fail unexpectadly if it cant do this.
		Util::mergeCurrentEnviromentStrings(envW, enviromentW);

		// create the thread before we create the process, so we dont have to deal with the process if the thread fails.
		thread = std::move(std::thread(
			[
				&ipc,
				&result,
				&protocol_valid,
				module_base,
				module_end
			](void)->void
			{
#ifdef _DEBUG
				SetThreadDescription(GetCurrentThread(), L"Symbols::load ipc lambda Thread");
#endif
				std::unordered_set<uint64_t> source_hashes;
				try
				{
					while (true)
					{
						WonderLeakSymbolsDataHeader header;

						if (!ipc.wait_peek(
							sizeof(WonderLeakSymbolsDataHeader),
							[&header, &protocol_valid](void* _data)->bool
							{
								memcpy(&header, _data, sizeof(header));

								protocol_valid =
									header.sz >= sizeof(
										WonderLeakSymbolsDataHeader
									) &&
									header.sz <=
										WonderLeakSymbolsDataHeader::MaximumSize &&
									header.sz <= (uint64_t)SIZE_MAX;
								return protocol_valid;
							}
						)) {
							if (!protocol_valid) {
								ipc.terminate();
							}
							break;
						}

						std::vector<uint8_t> buffer((size_t)header.sz);

						if (!ipc.wait_read(
								buffer.data(),
								(size_t)header.sz,
								true
							))
						{
							protocol_valid = false;
							ipc.terminate();
							break;
						}

						auto message_header =
							reinterpret_cast<WonderLeakSymbolsDataHeader*>(
								buffer.data()
							);
						if (message_header->sz != header.sz ||
							message_header->opcode != header.opcode)
						{
							protocol_valid = false;
							ipc.terminate();
							break;
						}

						auto get_string = [](
							const uint8_t* _data,
							size_t _size,
							std::string& _value
						)->bool
						{
							auto terminator = static_cast<const uint8_t*>(
								memchr(_data, 0, _size)
							);
							if (terminator == nullptr) {
								return false;
							}
							_value.assign(
								reinterpret_cast<const char*>(_data),
								terminator - _data
							);
							return true;
						};

						switch (header.opcode)
						{
						case WonderLeakSymbolsOpcode::opSymbolType:
						{
							const size_t data_offset =
								offsetof(WonderLeakSymbolsTypeData, data);
							if (result != nullptr ||
								header.sz <= data_offset)
							{
								protocol_valid = false;
								break;
							}

							auto data = reinterpret_cast<
								WonderLeakSymbolsTypeData*
							>(buffer.data());
							if (data->sym_type <= SymbolType::stNone ||
								data->sym_type > SymbolType::stMAP)
							{
								protocol_valid = false;
								break;
							}

							std::string sym_file;
							if (!get_string(
									data->data,
									(size_t)header.sz - data_offset,
									sym_file
								)) {
								protocol_valid = false;
								break;
							}
							if (sym_file.empty() ||
								sym_file.size() + 1 !=
									(size_t)header.sz - data_offset) {
								protocol_valid = false;
								break;
							}

							result = std::make_shared<Symbols>(sym_file, data->sym_type);
							break;
						}
						case WonderLeakSymbolsOpcode::opSymbolName:
						{
							const size_t data_offset =
								offsetof(WonderLeakSymbolsNameData, data);
							if (result == nullptr ||
								header.sz <= data_offset)
							{
								protocol_valid = false;
								break;
							}

							auto data = reinterpret_cast<
								WonderLeakSymbolsNameData*
							>(buffer.data());

							std::string sym_name;
							if (!get_string(
									data->data,
									(size_t)header.sz - data_offset,
									sym_name
								) ||
								sym_name.empty() ||
								sym_name.size() >
									WonderLeakSymbolsDataHeader::
										MaximumSymbolNameSize ||
								sym_name.size() + 1 !=
									(size_t)header.sz - data_offset ||
								data->va < module_base ||
								data->va > module_end ||
								data->addend > data->va - module_base) {
								protocol_valid = false;
								break;
							}

							result->addSymbol(data->va, sym_name, data->addend);
							break;
						}
						case WonderLeakSymbolsOpcode::opSrcFile:
						{
							const size_t data_offset =
								offsetof(WonderLeakSymbolsSrcFileData, data);
							if (result == nullptr ||
								header.sz <= data_offset)
							{
								protocol_valid = false;
								break;
							}

							auto data = reinterpret_cast<
								WonderLeakSymbolsSrcFileData*
							>(buffer.data());
							auto data_size =
								(size_t)header.sz - data_offset;

							std::string logical_src_file;
							if (!get_string(
									data->data,
									data_size,
									logical_src_file
								)) {
								protocol_valid = false;
								break;
							}
							auto physical_offset =
								logical_src_file.size() + 1;
							std::string physical_src_file;
							if (physical_offset >= data_size ||
								!get_string(
									data->data + physical_offset,
									data_size - physical_offset,
									physical_src_file
								)) {
								protocol_valid = false;
								break;
							}
							if (logical_src_file.empty() ||
								physical_offset +
									physical_src_file.size() + 1 !=
										data_size ||
								data->src_hash !=
									Hash::hash64(logical_src_file)) {
								protocol_valid = false;
								break;
							}

							if (physical_src_file.empty()) {
								physical_src_file = logical_src_file;
							}

							source_hashes.emplace(data->src_hash);
							result->addSymbolSrcFile(data->src_hash, logical_src_file, physical_src_file);
							break;
						}
						case WonderLeakSymbolsOpcode::opSrcLine:
						{
							if (result == nullptr ||
								header.sz != sizeof(
									WonderLeakSymbolsSrcLineData
								)) {
								protocol_valid = false;
								break;
							}

							auto data = reinterpret_cast<
								WonderLeakSymbolsSrcLineData*
							>(buffer.data());
							if (data->va < module_base ||
								data->va > module_end ||
								data->lineno == INVALID_SRCLINE_NUMBER ||
								source_hashes.find(data->src_hash) ==
									source_hashes.end()) {
								protocol_valid = false;
								break;
							}

							result->addSymbolSrcLine(data->va, data->src_hash, data->lineno);
							break;
						}
						default: {
							protocol_valid = false;
							break;
						}
						}

						if (!protocol_valid) {
							ipc.terminate();
							break;
						}
					}
				}
				catch (...)
				{
					protocol_valid = false;
					ipc.terminate();
				}
			}
		));

		cancel_handle = CreateEventW(nullptr, FALSE, FALSE, nullptr);
		if (cancel_handle == NULL) {
			BREAK_ASSERT;
		}

		if (_session != nullptr) {
			_session->addBuildingCancelEvent(cancel_handle);
		}

		STARTUPINFO si = { 0 };

		PROCESS_INFORMATION pi = { 0 };

		si.cb = sizeof(si);
		auto symbol_helper_pathW =
			Util::string2wstring(symbol_helper_path);

		if (CreateProcessW(
			symbol_helper_pathW.c_str(),
			nullptr,
			nullptr,
			nullptr,
			FALSE,
			CREATE_UNICODE_ENVIRONMENT,
			envW.get(),
			nullptr,
			&si,
			&pi
		) == FALSE) {
			BREAK_ASSERT;
		}

		HANDLE handles[2] = { cancel_handle, pi.hProcess };

		auto wait_result = WaitForMultipleObjects(ARRAYSIZE(handles), handles, FALSE, INFINITE);

		DWORD exitcode = static_cast<DWORD>(EXITCODE_FAILURE);

		if (wait_result == (WAIT_OBJECT_0 + 0))
		{
			bool aborted = false;

			do
			{
				// give WonderLeakSymbols a chance to abort gracefully (maybe delete any temporary downloded files from a symbol server).
				header->aborted = true;

				// wait for 30 seconds before we TerminateProcess
				if (WaitForSingleObject(pi.hProcess, 1000 * 30) != WAIT_OBJECT_0) {
					BREAK_ASSERT;
				}

				aborted = true;

			} while (0);

			// Cancel was signaled so terminate the WonderLeakSymbols process.
			// Dont assert if TerminateProcess fails as we the process may have terminated 
			// itself before we force it to terminate.
			if (!aborted) {
				TerminateProcess(pi.hProcess, exitcode);
			}
		}
		else if (wait_result == (WAIT_OBJECT_0 + 1)) {
			// nothing to do if the WonderLeakSymbols process terminated.
		}
		else {
			BREAK_ASSERT;
		}

		if (GetExitCodeProcess(pi.hProcess, &exitcode) == FALSE) {
			BREAK_ASSERT;
		}

		if (CloseHandle(pi.hThread) == FALSE) {
			BREAK_ASSERT;
		}

		if (CloseHandle(pi.hProcess) == FALSE) {
			BREAK_ASSERT;
		}

		if (exitcode != EXITCODE_SUCCESS)
		{
			// Only assert if we didnt cancel.
			DEBUGBREAK_ASSERT(wait_result == (WAIT_OBJECT_0 + 0));
			break;
		}

	} while (0);

	// all ipc reads/writes will return false after we issue this.
	ipc.terminate();

	if (thread.joinable()) {
		thread.join();
	}
	if (!protocol_valid) {
		result.reset();
	}

	if (cancel_handle != NULL)
	{
		if (_session != nullptr) {
			_session->removeBuildingCancelEvent(cancel_handle);
		}

		if (CloseHandle(cancel_handle) == FALSE) {
			DEBUGBREAK_ASSERT(0);
		}
	}

	return result;
}
