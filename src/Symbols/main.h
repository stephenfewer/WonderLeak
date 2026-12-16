#pragma once

#include "WonderLeakSymbols.h"

bool ipcSendSymbolType(SymbolType _sym_type, const std::string& _sym_file);

bool ipcSendSymbolName(uint64_t _va, const std::string& _sym_name, uint64_t _addend);

bool ipcSendSrcFile(uint64_t _src_hash, const std::string& _logical_src_file, const std::string& _physical_src_file);

bool ipcSendSrcLine(uint64_t _va, uint64_t _src_hash, uint32_t _lineno);

struct SectionSymbol
{
	uint64_t end_rva;
	std::string name;
};

void sendSectionSymbols(
	SymbolType _type,
	const std::string& _path,
	const std::map<uint64_t, SectionSymbol>& _symbols,
	uint64_t _mod_base,
	const uint64_t* _addresses,
	uint64_t _count
);

void deleteRecentFiles(const std::string& _path, const std::string& _glob);

bool aborted(void);

extern "C" std::unordered_set<uint64_t> src_hash_set;
