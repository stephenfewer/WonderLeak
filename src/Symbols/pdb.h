#pragma once

#include "main.h"

void pdbLoad(bool _exact, const std::string& _pdb_search_path, const std::string& _pdb_source_server_cache_path, bool _pdb_use_source_server, const std::string& _mod_path, uint64_t _mod_base, uint64_t _mod_size, const uint64_t* _sym_va_array, const uint64_t _sym_va_count);
