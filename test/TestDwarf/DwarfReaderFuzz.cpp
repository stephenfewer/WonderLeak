#include "../../src/Common/pch.h"
//
#include "../../src/Common/DwarfReader.h"

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* _data, size_t _size)
{
	const uint64_t addresses[] = {
		0,
		0x1000,
		UINT64_MAX,
	};

	std::vector<DwarfReader::Result> results;
	DwarfReader::Limits limits;
	limits.max_file_size = 16 * 1024 * 1024;
	limits.max_units = 4096;
	limits.max_abbreviations = 16384;
	limits.max_dies = 100000;
	limits.max_ranges = 100000;
	limits.max_line_rows = 200000;

	DwarfReader::resolveImage(
		_data,
		_size,
		0,
		addresses,
		_countof(addresses),
		results,
		nullptr,
		limits
	);

	return 0;
}
