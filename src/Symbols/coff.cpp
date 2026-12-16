#include "../Common/pch.h"
#include "coff.h"
#include "../Common/PEImage.h"
#include "../Common/Util.h"

static constexpr uint32_t maximum_symbol_records = 1024 * 1024;
static constexpr uint32_t maximum_string_table_size = 64 * 1024 * 1024;
static constexpr size_t maximum_symbol_name_size = 32768;

void coffLoad(const std::string& _mod_path, uint64_t _mod_base, uint64_t _mod_size, const uint64_t* _sym_va_array, const uint64_t _sym_va_count)
{
	do
	{
		std::map<uint64_t, SectionSymbol> symbols;

		auto parsed = Util::fileMappedRead(
			_mod_path,
			[&](size_t _sz, uint8_t* _base_ptr, uint64_t _writetime)->bool
			{
				PEImage::View image;
				if (!image.initialize(_base_ptr, _sz)) {
					return false;
				}

				const auto& file_header = image.fileHeader();
				if (file_header.PointerToSymbolTable == 0 ||
					file_header.NumberOfSymbols == 0 ||
					file_header.NumberOfSymbols >
						maximum_symbol_records) {
					return false;
				}
				if (file_header.NumberOfSymbols >
					SIZE_MAX / sizeof(IMAGE_SYMBOL)) {
					return false;
				}

				auto symbol_offset =
					static_cast<size_t>(
						file_header.PointerToSymbolTable
					);
				auto symbol_bytes =
					static_cast<size_t>(
						file_header.NumberOfSymbols
					) * sizeof(IMAGE_SYMBOL);
				if (!image.contains(symbol_offset, symbol_bytes)) {
					return false;
				}

				size_t string_offset = symbol_offset + symbol_bytes;
				uint32_t string_size = 0;
				if (!image.read(string_offset, string_size) ||
					string_size < sizeof(string_size) ||
					string_size > maximum_string_table_size ||
					!image.contains(string_offset, string_size)) {
					return false;
				}

				const auto& sections = image.sections();
				DWORD index = 0;
				while (index < file_header.NumberOfSymbols)
				{
					IMAGE_SYMBOL symbol = { 0 };
					auto entry_offset =
						symbol_offset +
							(static_cast<size_t>(index) *
								sizeof(IMAGE_SYMBOL));
					if (!image.read(entry_offset, symbol)) {
						return false;
					}

					auto entry_count =
						static_cast<uint64_t>(index) +
							1 +
							symbol.NumberOfAuxSymbols;
					if (entry_count > file_header.NumberOfSymbols) {
						return false;
					}
					index = static_cast<DWORD>(entry_count);

					if (symbol.StorageClass != IMAGE_SYM_CLASS_EXTERNAL ||
						symbol.SectionNumber <= 0 ||
						static_cast<size_t>(symbol.SectionNumber) > sections.size()) {
						continue;
					}

					std::string name;
					if (symbol.N.Name.Short == 0)
					{
						auto long_offset = symbol.N.Name.Long;
						if (long_offset < sizeof(uint32_t) ||
							long_offset >= string_size) {
							continue;
						}
						auto name_ptr = reinterpret_cast<const char*>(
							_base_ptr +
								string_offset +
								long_offset
						);
						auto available =
							static_cast<size_t>(string_size - long_offset);
						auto terminator = static_cast<const char*>(
							memchr(name_ptr, 0, (std::min)(available, maximum_symbol_name_size + 1))
						);
						if (terminator == nullptr) {
							if (available <= maximum_symbol_name_size) {
								return false;
							}
							continue;
						}
						name.assign(name_ptr, terminator - name_ptr);
					}
					else
					{
						auto name_ptr = reinterpret_cast<const char*>(
							symbol.N.ShortName
						);
						auto terminator = static_cast<const char*>(
							memchr(name_ptr, 0, sizeof(symbol.N.ShortName))
						);
						name.assign(
							name_ptr,
							terminator == nullptr ?
								sizeof(symbol.N.ShortName) :
								static_cast<size_t>(terminator - name_ptr)
							);
					}

					if (name.empty()) {
						continue;
					}

					const auto& section = sections[static_cast<size_t>(symbol.SectionNumber) - 1];
					auto section_size = section.Misc.VirtualSize != 0 ?
						section.Misc.VirtualSize : section.SizeOfRawData;
					auto section_rva = static_cast<uint64_t>(section.VirtualAddress);
					auto rva = section_rva + symbol.Value;
					auto end_rva = (std::min)(section_rva + section_size, uint64_t(image.imageSize()));
					if (rva < end_rva) {
						symbols[rva] = { end_rva, std::move(name) };
					}
				}

				return true;
			}
		);

		if (!parsed) {
			break;
		}

		sendSectionSymbols(SymbolType::stCoff, _mod_path, symbols, _mod_base, _sym_va_array, _sym_va_count);

	} while (0);
}
