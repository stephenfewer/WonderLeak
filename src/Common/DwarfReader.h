#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace DwarfReader
{
	enum class Status
	{
		success,
		no_dwarf,
		invalid,
	};

	struct Limits
	{
		size_t max_file_size = 256 * 1024 * 1024;
		size_t max_addresses = 262144;
		size_t max_sections = 128;
		size_t max_units = 65536;
		size_t max_abbreviations = 262144;
		size_t max_dies = 2000000;
		size_t max_ranges = 2000000;
		size_t max_line_rows = 5000000;
		size_t max_string = 32768;
		size_t max_reference_depth = 64;
	};

	struct Result
	{
		uint64_t va = 0;
		bool has_symbol = false;
		std::string symbol;
		uint64_t addend = 0;
		bool has_source = false;
		std::string source_file;
		uint32_t source_line = 0;
	};

	Status resolveImage(
		const uint8_t* _image,
		size_t _image_size,
		uint64_t _module_base,
		const uint64_t* _addresses,
		size_t _address_count,
		std::vector<Result>& _results,
		std::string* _error = nullptr,
		const Limits& _limits = Limits()
	);

	Status resolveFile(
		const std::string& _path,
		uint64_t _module_base,
		const uint64_t* _addresses,
		size_t _address_count,
		std::vector<Result>& _results,
		std::string* _error = nullptr,
		const Limits& _limits = Limits()
	);
}
