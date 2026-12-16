#include "../Common/pch.h"
#include "dwarf.h"
#include "../Common/DwarfReader.h"
#include "../Common/Hash.h"

void dwarfLoad(const std::string& _mod_path, uint64_t _mod_base, uint64_t _mod_size, const uint64_t* _sym_va_array, const uint64_t _sym_va_count)
{
	(void)_mod_size;

	do
	{
		if (_sym_va_array == nullptr || _sym_va_count == 0) {
			BREAK_ASSERT;
		}

		std::vector<DwarfReader::Result> results;
		auto result = DwarfReader::resolveFile(
			_mod_path.c_str(),
			_mod_base,
			_sym_va_array,
			static_cast<size_t>(_sym_va_count),
			results
		);

		if (result != DwarfReader::Status::success) {
			break;
		}

		bool sent_type = false;

		for (const auto& resolved : results)
		{
			if (aborted()) {
				break;
			}

			if (!resolved.has_symbol && !resolved.has_source) {
				continue;
			}

			if (!sent_type)
			{
				sent_type = true;
				if (!ipcSendSymbolType(SymbolType::stDWARF, _mod_path)) {
					break;
				}
			}

			if (resolved.has_symbol &&
				!ipcSendSymbolName(
					resolved.va,
					resolved.symbol.c_str(),
					resolved.addend
				)) {
				break;
			}

			if (resolved.has_source)
			{
				auto src_hash = Hash::hash64(resolved.source_file);

				auto [it, inserted] = src_hash_set.insert(src_hash);
				if (inserted)
				{
					if (!ipcSendSrcFile(
						src_hash,
						resolved.source_file,
						""
					)) {
						break;
					}
				}

				if (!ipcSendSrcLine(
					resolved.va,
					src_hash,
					resolved.source_line
				)) {
					break;
				}
			}
		}

	} while (0);
}
