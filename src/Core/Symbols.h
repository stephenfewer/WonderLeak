#pragma once

#include "json.h"
#include "../Symbols/WonderLeakSymbols.h"
#include "../Common/Hash.h"

#define INVALID_SRCLINE_NUMBER		0

class ModuleInfo;
class Session;

class Symbols
{
public:

	Symbols(void);

	Symbols(const std::string& _file, SymbolType _type);

	~Symbols(void) = default;

	Symbols(const Symbols& _other) = default; // default copy constructor

	Symbols& operator=(const Symbols& _other) = default; // default copy operator

	Symbols(Symbols&& _other) = default; // default move constructor

	Symbols& operator=(Symbols&& _other) = default; // default move operator

	bool operator==(const Symbols& _other) const;

	bool operator!=(const Symbols& _other) const;

	bool loadSymbols(ModuleInfo& _info);

	std::string& getFilePath(void);

	SymbolType getSymbolType(void);

	const char* getSymbolTypeName(void);

	size_t getSymbolCount(void);

	bool validate(uint64_t _module_base, uint64_t _module_size) const;

	void addSymbolSrcFile(uint64_t _src_hash, const std::string& _logical_src_file, const std::string& _physical_src_file);

	void addSymbolSrcLine(uint64_t _va, uint64_t _src_hash, uint32_t _lineno);

	bool getSymbolSrcLine(uint64_t _va, const std::string*& _logical_src_file, const std::string*& _physical_src_file, uint32_t& _lineno);

	static bool srcFileGetIgnore(const std::string& _src_file, SourceLang _src_lang, uint32_t _lineno, bool& _ignore);

	static bool srcFileSetIgnore(const std::string& _src_file, SourceLang _src_lang, uint32_t _lineno);

	static SourceLang srcLangResolve(const std::string& _src_file);

	static std::string srcLangIgnoreTag(SourceLang _src_lang);

	static bool srcFileResolve(std::string& _src_file, SourceLang& _src_lang);

	void addSymbol(uint64_t _va, const std::string& _symname, uint64_t _addend);

	bool getSymbol(uint64_t _va, const std::string*& _orig_symname, const std::string*& _demangled_symname, uint64_t& _addend);

	static std::shared_ptr<Symbols> load(Session* _session, const std::string& _pdb_search_path, const std::string& _pdb_source_server_cache_path, bool _pdb_use_source_server, ModuleInfo& _mod_info, std::vector<uint64_t>& _va_vec);

#if defined(WONDERLEAK_CORE)
	NLOHMANN_DEFINE_TYPE_INTRUSIVE(Symbols, sym_map, symname_map, srcfile_map, srcline_map, file, type);
#endif

protected:

	bool demangleName(const std::string& _orig_symname, std::string& _demangled_symname);

	struct StringHashHash
	{
		std::size_t operator()(const uint64_t& _key) const 
		{
#ifdef _WIN64
			return _key;
#else
			return FNV_HASH_32(_key & 0xFFFFFFFF, _key >> 32);
#endif
		}
	};

	struct StringHashEqual
	{
		bool operator()(const uint64_t& _lhs, const uint64_t& _rhs) const {
			return _lhs == _rhs;
		}
	};

	// key is VA of the symbol, value is pair<name hash, addend>
	std::map<uint64_t, std::pair<uint64_t, uint64_t>> sym_map;

	// key is hash of orig_symname, value is pair<orig_symname, demangled_symname>
	std::unordered_map<uint64_t, std::pair<std::string, std::string>, StringHashHash, StringHashEqual> symname_map;

	// key is hash of logical_srcfile, value is pair<logical_srcfile, physical_srcfile>
	std::unordered_map<uint64_t, std::pair<std::string, std::string>, StringHashHash, StringHashEqual> srcfile_map;

	// key is va of the symbol, value is pair<logical_srcfile hash, lineno>
	std::map<uint64_t, std::pair<uint64_t, uint32_t>> srcline_map;

	std::string file;

	SymbolType type;
};
