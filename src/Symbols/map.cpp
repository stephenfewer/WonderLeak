#include "../Common/pch.h"
#include "map.h"
#include "../Common/PEImage.h"
#include "../Common/Util.h"
#include <charconv>
#include <string_view>

static constexpr size_t MAX_SEGMENTS = 65536;
static constexpr size_t MAX_SYMBOLS = 1024 * 1024;
static constexpr size_t MAX_LINE_SIZE = 64 * 1024;
static constexpr size_t MAX_SYMBOL_NAME_SIZE = 32768;

enum class MapGroups {
	mgNone = 0,
	mgSegment,
	mgPublics_BCB,
	mgPublics_MSVC
};

static std::string_view nextField(std::string_view& _line)
{
	auto end = _line.find_first_of(" \t\r");
	auto field = _line.substr(0, end);
	auto next = _line.find_first_not_of(" \t\r", end);
	_line = next == std::string_view::npos ? std::string_view() : _line.substr(next);
	return field;
}

static bool fieldEquals(std::string_view _field, std::string_view _expected)
{
	return _field.size() == _expected.size() &&
		_strnicmp(_field.data(), _expected.data(), _expected.size()) == 0;
}

static bool readHex(std::string_view _field, uint64_t& _value)
{
	if (_field.empty()) {
		return false;
	}
	auto end = _field.data() + _field.size();
	auto parsed = std::from_chars(_field.data(), end, _value, 16);
	return parsed.ec == std::errc() && parsed.ptr == end;
}

static MapGroups mapGroup(std::string_view _first, std::string_view _line)
{
	if (fieldEquals(_first, "Start") && fieldEquals(nextField(_line), "Length") &&
		fieldEquals(nextField(_line), "Name") && fieldEquals(nextField(_line), "Class")) {
		return MapGroups::mgSegment;
	}
	if (fieldEquals(_first, "Static") && fieldEquals(nextField(_line), "symbols")) {
		return MapGroups::mgPublics_MSVC;
	}
	if (fieldEquals(_first, "Address") && fieldEquals(nextField(_line), "Publics") &&
		fieldEquals(nextField(_line), "by"))
	{
		auto order = nextField(_line);
		if (fieldEquals(order, "Name") || fieldEquals(order, "Value"))
		{
			// MSVC adds an Rva+Base column after the symbol name.
			auto column = nextField(_line);
			if (fieldEquals(column.substr(0, 3), "Rva") ||
				fieldEquals(column.substr(0, 2), "Va")) {
				return MapGroups::mgPublics_MSVC;
			}
			return MapGroups::mgPublics_BCB;
		}
	}
	return MapGroups::mgNone;
}

void mapLoad(const std::string& _mod_path, uint64_t _mod_base, uint64_t _mod_size, const uint64_t* _sym_va_array, const uint64_t _sym_va_count)
{
	do
	{
		std::string map_path = _mod_path.substr(0, _mod_path.find_last_of('.')) + ".map";

		if (!Util::isValidFile(map_path)) {
			break;
		}

		struct _Section
		{
			std::string name;

			uint64_t va;

			uint64_t sz;

			_Section(void) : va(0), sz(0) { }

			~_Section(void) = default; // default destructor.

			_Section(const _Section& _other) = default; // default copy constructor.

			_Section& operator=(const _Section& _other) = default; // default copy operator.

			_Section(_Section&& _other) = default; // default move constructor

			_Section& operator=(_Section&& _other) = default; // default move operator
		};

		uint64_t image_base = 0;

		std::map<std::string, _Section> section_map;

		if (!Util::fileMappedRead(
			_mod_path,
			[&image_base, &section_map](size_t _file_sz, uint8_t* _file_base, uint64_t _file_write_time)->bool
			{
				PEImage::View image;
				if (!image.initialize(_file_base, _file_sz)) {
					return false;
				}

				image_base = image.imageBase();
				for (const auto& section : image.sections())
				{
					// Only load symbols from executable sections.
					if ((section.Characteristics & IMAGE_SCN_MEM_EXECUTE) !=
						IMAGE_SCN_MEM_EXECUTE) {
						continue;
					}

					auto name_ptr = reinterpret_cast<const char*>(
						section.Name
					);
					auto terminator = static_cast<const char*>(
						memchr(name_ptr, 0, sizeof(section.Name))
					);
					std::string name(
						name_ptr,
						terminator == nullptr ?
							sizeof(section.Name) :
							static_cast<size_t>(terminator - name_ptr)
					);
					if (name.empty() ||
						section.Misc.VirtualSize == 0 ||
						image_base >
							UINT64_MAX - section.VirtualAddress ||
						section_map.find(name) != section_map.end()) {
						continue;
					}

					auto virtual_address =
						image_base + section.VirtualAddress;
					if (virtual_address >
						UINT64_MAX - section.Misc.VirtualSize) {
						continue;
					}
					auto& output = section_map[name];
					output.name = name;
					output.va = virtual_address;
					output.sz = section.Misc.VirtualSize;
				}

				return image_base != 0 && !section_map.empty();
			}
		)) {
			break;
		}

		if (image_base == 0 || section_map.empty()) {
			BREAK_ASSERT;
		}

		std::string map_buffer;

		if (!Util::readTextFile(map_path, map_buffer, nullptr, nullptr, nullptr)) {
			break;
		}

		auto current_group = MapGroups::mgNone;
		std::vector<const _Section*> map_segments;
		std::map<uint64_t, SectionSymbol> symbols;

		// Large RAD Studio maps can contain hundreds of thousands of lines
		// in several tables. Parse fields directly in the existing buffer.
		std::string_view remaining(map_buffer);
		while (!remaining.empty())
		{
			if (aborted()) {
				return;
			}
			auto newline = remaining.find('\n');
			auto line = remaining.substr(0, newline);
			remaining.remove_prefix(line.size() + (newline != std::string_view::npos));
			if (line.size() > MAX_LINE_SIZE) {
				return;
			}
			auto begin = line.find_first_not_of(" \t\r");
			if (begin == std::string_view::npos) {
				continue;
			}
			line.remove_prefix(begin);
			auto first = nextField(line);
			auto colon = first.find(':');
			if (colon == std::string_view::npos)
			{
				current_group = mapGroup(first, line);
				continue;
			}
			if (current_group == MapGroups::mgNone) {
				continue;
			}

			uint64_t segment_num = 0;
			uint64_t offset = 0;
			auto offset_field = first.substr(colon + 1);
			if (!readHex(first.substr(0, colon), segment_num) ||
				segment_num >= MAX_SEGMENTS ||
				offset_field.size() < 8 || offset_field.size() > 16 ||
				!readHex(offset_field, offset)) {
				continue;
			}
			auto index = static_cast<size_t>(segment_num);
			if (current_group == MapGroups::mgSegment)
			{
				auto length = nextField(line);
				if (!length.empty() && (length.back() == 'H' || length.back() == 'h')) {
					length.remove_suffix(1);
				}
				uint64_t segment_length = 0;
				auto name = nextField(line);
				if (!readHex(length, segment_length) || name.empty() || line.empty()) {
					continue;
				}

				if (index >= map_segments.size()) {
					map_segments.resize(index + 1);
				}
				auto section = section_map.find(std::string(name));
				if (section == section_map.end())
				{
					// MSVC contributions such as .text$mn share a PE section.
					auto suffix = name.find('$');
					if (suffix != std::string_view::npos) {
						section = section_map.find(std::string(name.substr(0, suffix)));
					}
				}
				if (section != section_map.end()) {
					map_segments[index] = &section->second;
				}
				else
				{
					// Borland may use a different section name but gives its VA.
					for (const auto& entry : section_map)
					{
						const auto& candidate = entry.second;
						if (offset >= candidate.va && offset - candidate.va < candidate.sz)
						{
							map_segments[index] = &candidate;
							break;
						}
					}
				}
				continue;
			}

			if (index >= map_segments.size() || map_segments[index] == nullptr) {
				continue;
			}
			const auto& segment = *map_segments[index];
			if (offset >= segment.sz) {
				continue;
			}

			std::string_view name;
			if (current_group == MapGroups::mgPublics_MSVC)
			{
				name = nextField(line);
				auto address = nextField(line);
				uint64_t va = 0;
				if (address.size() < 8 || address.size() > 16 || !readHex(address, va)) {
					continue;
				}
			}
			else
			{
				// Borland names may contain spaces.
				name = line.substr(0, line.find_last_not_of(" \t\r") + 1);
			}
			if (name.empty() || name.size() > MAX_SYMBOL_NAME_SIZE ||
				name.find('\0') != std::string_view::npos) {
				continue;
			}

			auto symbol_rva = segment.va - image_base + offset;
			if (symbol_rva >= _mod_size || _mod_base > UINT64_MAX - symbol_rva) {
				continue;
			}
			if (symbols.size() >= MAX_SYMBOLS && symbols.find(symbol_rva) == symbols.end()) {
				return;
			}
			symbols[symbol_rva] = {
				segment.va - image_base + segment.sz,
				std::string(name)
			};
		}

		sendSectionSymbols(SymbolType::stMAP, map_path, symbols, _mod_base, _sym_va_array, _sym_va_count);

	} while (0);
}
