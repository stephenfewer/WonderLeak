#pragma once

#include "main.h"

void tdsLoad(const std::string& _mod_path, uint64_t _mod_base, uint64_t _mod_size, uint64_t _mod_bits, const uint64_t* _sym_va_array, const uint64_t _sym_va_count);