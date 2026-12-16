#include "pch.h"
//
#include "DwarfReader.h"
#include "Util_Base.h"
#include <queue>

namespace
{
	constexpr uint64_t DW_TAG_compile_unit = 0x11;
	constexpr uint64_t DW_TAG_subprogram = 0x2e;

	constexpr uint64_t DW_AT_name = 0x03;
	constexpr uint64_t DW_AT_stmt_list = 0x10;
	constexpr uint64_t DW_AT_low_pc = 0x11;
	constexpr uint64_t DW_AT_high_pc = 0x12;
	constexpr uint64_t DW_AT_comp_dir = 0x1b;
	constexpr uint64_t DW_AT_abstract_origin = 0x31;
	constexpr uint64_t DW_AT_specification = 0x47;
	constexpr uint64_t DW_AT_ranges = 0x55;
	constexpr uint64_t DW_AT_linkage_name = 0x6e;
	constexpr uint64_t DW_AT_MIPS_linkage_name = 0x2007;

	constexpr uint64_t DW_FORM_addr = 0x01;
	constexpr uint64_t DW_FORM_block2 = 0x03;
	constexpr uint64_t DW_FORM_block4 = 0x04;
	constexpr uint64_t DW_FORM_data2 = 0x05;
	constexpr uint64_t DW_FORM_data4 = 0x06;
	constexpr uint64_t DW_FORM_data8 = 0x07;
	constexpr uint64_t DW_FORM_string = 0x08;
	constexpr uint64_t DW_FORM_block = 0x09;
	constexpr uint64_t DW_FORM_block1 = 0x0a;
	constexpr uint64_t DW_FORM_data1 = 0x0b;
	constexpr uint64_t DW_FORM_flag = 0x0c;
	constexpr uint64_t DW_FORM_sdata = 0x0d;
	constexpr uint64_t DW_FORM_strp = 0x0e;
	constexpr uint64_t DW_FORM_udata = 0x0f;
	constexpr uint64_t DW_FORM_ref_addr = 0x10;
	constexpr uint64_t DW_FORM_ref1 = 0x11;
	constexpr uint64_t DW_FORM_ref2 = 0x12;
	constexpr uint64_t DW_FORM_ref4 = 0x13;
	constexpr uint64_t DW_FORM_ref8 = 0x14;
	constexpr uint64_t DW_FORM_ref_udata = 0x15;
	constexpr uint64_t DW_FORM_indirect = 0x16;
	constexpr uint64_t DW_FORM_sec_offset = 0x17;
	constexpr uint64_t DW_FORM_exprloc = 0x18;
	constexpr uint64_t DW_FORM_flag_present = 0x19;
	constexpr uint64_t DW_FORM_ref_sig8 = 0x20;
	constexpr uint64_t DW_FORM_implicit_const = 0x21;

	constexpr uint8_t DW_CHILDREN_yes = 1;

	constexpr uint8_t DW_LNS_copy = 1;
	constexpr uint8_t DW_LNS_advance_pc = 2;
	constexpr uint8_t DW_LNS_advance_line = 3;
	constexpr uint8_t DW_LNS_set_file = 4;
	constexpr uint8_t DW_LNS_set_column = 5;
	constexpr uint8_t DW_LNS_negate_stmt = 6;
	constexpr uint8_t DW_LNS_set_basic_block = 7;
	constexpr uint8_t DW_LNS_const_add_pc = 8;
	constexpr uint8_t DW_LNS_fixed_advance_pc = 9;
	constexpr uint8_t DW_LNS_set_prologue_end = 10;
	constexpr uint8_t DW_LNS_set_epilogue_begin = 11;
	constexpr uint8_t DW_LNS_set_isa = 12;

	constexpr uint8_t DW_LNE_end_sequence = 1;
	constexpr uint8_t DW_LNE_set_address = 2;
	constexpr uint8_t DW_LNE_define_file = 3;
	constexpr uint8_t DW_LNE_set_discriminator = 4;

	struct View
	{
		const uint8_t* data = nullptr;
		size_t size = 0;
	};

	bool checkedAdd(size_t _left, size_t _right, size_t& _result)
	{
		if (_left > SIZE_MAX - _right) {
			return false;
		}

		_result = _left + _right;
		return true;
	}

	class Reader
	{
	public:
		Reader(View _view, size_t _begin = 0, size_t _end = SIZE_MAX)
			: view(_view), position(_begin), end((std::min)(_end, _view.size))
		{
		}

		size_t getPosition(void) const
		{
			return position;
		}

		size_t getEnd(void) const
		{
			return end;
		}

		size_t remaining(void) const
		{
			return position <= end ? end - position : 0;
		}

		bool setPosition(size_t _position)
		{
			if (_position > end) {
				return false;
			}

			position = _position;
			return true;
		}

		bool setEnd(size_t _end)
		{
			if (_end > view.size || position > _end) {
				return false;
			}

			end = _end;
			return true;
		}

		bool skip(size_t _size)
		{
			size_t next = 0;
			if (!checkedAdd(position, _size, next) || next > end) {
				return false;
			}

			position = next;
			return true;
		}

		bool readU8(uint8_t& _value)
		{
			if (remaining() < 1) {
				return false;
			}

			_value = view.data[position++];
			return true;
		}

		bool readU16(uint16_t& _value)
		{
			uint64_t value = 0;
			if (!readUnsigned(2, value)) {
				return false;
			}
			_value = static_cast<uint16_t>(value);
			return true;
		}

		bool readU32(uint32_t& _value)
		{
			uint64_t value = 0;
			if (!readUnsigned(4, value)) {
				return false;
			}
			_value = static_cast<uint32_t>(value);
			return true;
		}

		bool readUnsigned(size_t _width, uint64_t& _value)
		{
			if ((_width != 1 && _width != 2 && _width != 4 && _width != 8) ||
				remaining() < _width) {
				return false;
			}

			_value = 0;
			for (size_t index = 0; index < _width; index++) {
				_value |= static_cast<uint64_t>(view.data[position + index]) << (index * 8);
			}

			position += _width;
			return true;
		}

		bool readULEB(uint64_t& _value)
		{
			_value = 0;

			for (size_t index = 0; index < 10; index++)
			{
				uint8_t byte = 0;
				if (!readU8(byte)) {
					return false;
				}

				if (index == 9 && (byte & 0xfe) != 0) {
					return false;
				}

				_value |= static_cast<uint64_t>(byte & 0x7f) << (index * 7);
				if ((byte & 0x80) == 0) {
					return true;
				}
			}

			return false;
		}

		bool readSLEB(int64_t& _value)
		{
			uint64_t value = 0;
			uint8_t byte = 0;
			size_t shift = 0;

			for (size_t index = 0; index < 10; index++)
			{
				if (!readU8(byte)) {
					return false;
				}

				// Only the sign bit remains in the tenth byte of a signed
				// 64-bit value. All six remaining payload bits must repeat it.
				if (index == 9 && byte != 0 && byte != 0x7f) {
					return false;
				}

				value |= static_cast<uint64_t>(byte & 0x7f) << shift;
				shift += 7;

				if ((byte & 0x80) == 0)
				{
					if (shift < 64 && (byte & 0x40) != 0) {
						value |= UINT64_MAX << shift;
					}
					_value = static_cast<int64_t>(value);
					return true;
				}
			}

			return false;
		}

		bool readString(std::string& _value, size_t _limit)
		{
			auto begin = position;

			while (position < end &&
				view.data[position] != 0 &&
				position - begin <= _limit) {
				position++;
			}

			if (position >= end || position - begin > _limit) {
				return false;
			}

			_value.assign(
				reinterpret_cast<const char*>(view.data + begin),
				position - begin
			);
			position++;
			return true;
		}

	private:
		View view;
		size_t position = 0;
		size_t end = 0;
	};

	struct Section
	{
		std::string name;
		View bytes;
	};

	struct Image
	{
		uint64_t image_base = 0;
		std::unordered_map<std::string, View> sections;
	};

	bool readAt(View _view, size_t _offset, size_t _width, uint64_t& _value)
	{
		Reader reader(_view, _offset);
		return reader.readUnsigned(_width, _value);
	}

	bool readStringAt(
		View _view,
		size_t _offset,
		size_t _limit,
		std::string& _value)
	{
		Reader reader(_view, _offset);
		return reader.readString(_value, _limit);
	}

	bool parseImage(
		View _file,
		Image& _image,
		const DwarfReader::Limits& _limits,
		std::string& _error)
	{
		if (_file.data == nullptr || _file.size < 0x40 || _file.size > _limits.max_file_size)
		{
			_error = "File is empty, truncated, or exceeds the file-size limit.";
			return false;
		}

		uint64_t mz = 0;
		uint64_t pe_offset_value = 0;
		if (!readAt(_file, 0, 2, mz) ||
			mz != 0x5a4d ||
			!readAt(_file, 0x3c, 4, pe_offset_value) ||
			pe_offset_value > SIZE_MAX)
		{
			_error = "Invalid DOS/PE header.";
			return false;
		}

		auto pe_offset = static_cast<size_t>(pe_offset_value);
		size_t coff_offset = 0;
		if (!checkedAdd(pe_offset, 4, coff_offset) || coff_offset > _file.size)
		{
			_error = "PE header offset is out of range.";
			return false;
		}

		uint64_t signature = 0;
		uint64_t machine = 0;
		uint64_t section_count_value = 0;
		uint64_t symbol_table_value = 0;
		uint64_t symbol_count_value = 0;
		uint64_t optional_size_value = 0;

		if (!readAt(_file, pe_offset, 4, signature) ||
			signature != 0x00004550 ||
			!readAt(_file, coff_offset, 2, machine) ||
			(machine != IMAGE_FILE_MACHINE_I386 && machine != IMAGE_FILE_MACHINE_AMD64) ||
			!readAt(_file, coff_offset + 2, 2, section_count_value) ||
			section_count_value == 0 ||
			section_count_value > _limits.max_sections ||
			!readAt(_file, coff_offset + 8, 4, symbol_table_value) ||
			!readAt(_file, coff_offset + 12, 4, symbol_count_value) ||
			!readAt(_file, coff_offset + 16, 2, optional_size_value))
		{
			_error = "Invalid COFF header.";
			return false;
		}

		size_t optional_offset = 0;
		if (!checkedAdd(coff_offset, 20, optional_offset)) {
			_error = "Optional-header offset overflow.";
			return false;
		}

		auto optional_size = static_cast<size_t>(optional_size_value);
		size_t section_table = 0;
		if (!checkedAdd(optional_offset, optional_size, section_table) ||
			section_table > _file.size)
		{
			_error = "Optional header is out of range.";
			return false;
		}

		uint64_t optional_magic = 0;
		if (!readAt(_file, optional_offset, 2, optional_magic))
		{
			_error = "Missing PE optional header.";
			return false;
		}

		size_t image_base_offset = 0;
		size_t image_base_width = 0;
		if (machine == IMAGE_FILE_MACHINE_I386 &&
			optional_magic == IMAGE_NT_OPTIONAL_HDR32_MAGIC)
		{
			image_base_offset = 28;
			image_base_width = 4;
		}
		else if (machine == IMAGE_FILE_MACHINE_AMD64 &&
			optional_magic == IMAGE_NT_OPTIONAL_HDR64_MAGIC)
		{
			image_base_offset = 24;
			image_base_width = 8;
		}
		else
		{
			_error = "Unsupported PE optional-header format.";
			return false;
		}

		if (optional_size < image_base_offset + image_base_width ||
			!readAt(
				_file,
				optional_offset + image_base_offset,
				image_base_width,
				_image.image_base))
		{
			_error = "Missing PE image base.";
			return false;
		}

		size_t string_table = 0;
		size_t symbol_bytes = 0;
		bool has_string_table = false;
		uint64_t string_table_size = 0;

		if (symbol_table_value != 0)
		{
			if (symbol_count_value > SIZE_MAX / 18) {
				_error = "COFF symbol-table size overflow.";
				return false;
			}

			symbol_bytes = static_cast<size_t>(symbol_count_value) * 18;
			if (!checkedAdd(static_cast<size_t>(symbol_table_value), symbol_bytes, string_table) ||
				!readAt(_file, string_table, 4, string_table_size) ||
				string_table_size < 4 ||
				string_table_size > _file.size - string_table)
			{
				_error = "Invalid COFF string table.";
				return false;
			}

			has_string_table = true;
		}

		auto section_count = static_cast<size_t>(section_count_value);
		for (size_t index = 0; index < section_count; index++)
		{
			size_t header_offset = 0;
			if (index > (SIZE_MAX - section_table) / IMAGE_SIZEOF_SECTION_HEADER ||
				!checkedAdd(
					section_table,
					index * IMAGE_SIZEOF_SECTION_HEADER,
					header_offset) ||
				header_offset > _file.size ||
				_file.size - header_offset < IMAGE_SIZEOF_SECTION_HEADER)
			{
				_error = "Section table is truncated.";
				return false;
			}

			char raw_name[9] = { 0 };
			memcpy(raw_name, _file.data + header_offset, 8);
			std::string name(raw_name);

			if (!name.empty() && name.front() == '/')
			{
				if (!has_string_table || name.size() == 1) {
					_error = "Long section name has no COFF string table.";
					return false;
				}

				size_t name_offset = 0;
				for (size_t digit_index = 1; digit_index < name.size(); digit_index++)
				{
					auto character = static_cast<unsigned char>(name[digit_index]);
					if (!isdigit(character)) {
						_error = "Invalid long section-name offset.";
						return false;
					}

					auto digit = static_cast<size_t>(character - '0');
					if (name_offset > (SIZE_MAX - digit) / 10) {
						_error = "Long section-name offset overflow.";
						return false;
					}
					name_offset = (name_offset * 10) + digit;
				}

				if (name_offset < 4 || name_offset >= string_table_size ||
					!readStringAt(
						View{ _file.data + string_table, static_cast<size_t>(string_table_size) },
						name_offset,
						_limits.max_string,
						name))
				{
					_error = "Invalid long section name.";
					return false;
				}
			}

			uint64_t virtual_size = 0;
			uint64_t raw_size = 0;
			uint64_t raw_offset = 0;
			if (!readAt(_file, header_offset + 8, 4, virtual_size) ||
				!readAt(_file, header_offset + 16, 4, raw_size) ||
				!readAt(_file, header_offset + 20, 4, raw_offset) ||
				raw_offset > _file.size ||
				raw_size > _file.size - static_cast<size_t>(raw_offset))
			{
				_error = "Invalid section data range.";
				return false;
			}

			auto data_size = static_cast<size_t>(raw_size);
			if (virtual_size != 0) {
				data_size = (std::min)(data_size, static_cast<size_t>(virtual_size));
			}

			if (name.compare(0, 7, ".debug_") == 0)
			{
				if (_image.sections.find(name) != _image.sections.end()) {
					_error = "Duplicate DWARF section.";
					return false;
				}

				_image.sections.emplace(
					name,
					View{
						_file.data + static_cast<size_t>(raw_offset),
						data_size
					}
				);
			}
		}

		return true;
	}

	struct AttributeSpec
	{
		uint64_t name = 0;
		uint64_t form = 0;
		int64_t implicit_value = 0;
	};

	struct Abbreviation
	{
		uint64_t tag = 0;
		bool has_children = false;
		std::vector<AttributeSpec> attributes;
	};

	using AbbreviationTable = std::unordered_map<uint64_t, Abbreviation>;

	struct AttributeValue
	{
		uint64_t form = 0;
		uint64_t unsigned_value = 0;
		int64_t signed_value = 0;
		std::string string_value;
		bool has_unsigned = false;
		bool has_signed = false;
		bool has_string = false;
	};

	struct NameRecord
	{
		std::string name;
		uint64_t reference = UINT64_MAX;
	};

	struct Function
	{
		std::string name;
		uint64_t name_reference = UINT64_MAX;
		bool has_low_pc = false;
		uint64_t low_pc = 0;
		bool has_high_pc = false;
		uint64_t high_pc = 0;
		bool high_pc_is_offset = false;
		bool has_ranges = false;
		uint64_t ranges_offset = 0;
		uint8_t address_size = 0;
		uint64_t compilation_unit_base = 0;
		std::vector<std::pair<uint64_t, uint64_t>> address_ranges;
	};

	struct LineFile
	{
		std::string name;
		uint64_t directory = 0;
	};

	struct LineRange
	{
		uint64_t begin = 0;
		uint64_t end = 0;
		std::string file;
		uint32_t line = 0;
	};

	struct CompilationUnit
	{
		size_t offset = 0;
		size_t end = 0;
		size_t offset_size = 0;
		uint16_t version = 0;
		uint8_t address_size = 0;
		uint64_t abbreviation_offset = 0;
		bool has_low_pc = false;
		uint64_t low_pc = 0;
		bool has_stmt_list = false;
		uint64_t stmt_list = 0;
		std::string compilation_directory;
	};

	class Parser
	{
	public:
		Parser(const Image& _image, const DwarfReader::Limits& _limits)
			: image(_image), limits(_limits)
		{
		}

		bool parse(std::string& _error)
		{
			auto info_it = image.sections.find(".debug_info");
			auto abbreviation_it = image.sections.find(".debug_abbrev");

			if (info_it == image.sections.end() ||
				abbreviation_it == image.sections.end()) {
				return true;
			}

			debug_info = info_it->second;
			debug_abbrev = abbreviation_it->second;

			auto string_it = image.sections.find(".debug_str");
			if (string_it != image.sections.end()) {
				debug_str = string_it->second;
			}

			auto ranges_it = image.sections.find(".debug_ranges");
			if (ranges_it != image.sections.end()) {
				debug_ranges = ranges_it->second;
			}

			auto line_it = image.sections.find(".debug_line");
			if (line_it != image.sections.end()) {
				debug_line = line_it->second;
			}

			Reader reader(debug_info);
			while (reader.getPosition() < reader.getEnd())
			{
				if (unit_count++ >= limits.max_units)
				{
					_error = "DWARF compilation-unit limit exceeded.";
					return false;
				}

				CompilationUnit unit;
				if (!parseUnitHeader(reader, unit, _error) ||
					!parseUnit(reader, unit, _error) ||
					!reader.setPosition(unit.end)) {
					return false;
				}

				if (unit.has_stmt_list &&
					!parseLineTable(unit, _error)) {
					return false;
				}
			}

			for (auto& function : functions)
			{
				if (function.name.empty() &&
					function.name_reference != UINT64_MAX) {
					resolveName(function.name_reference, function.name);
				}

				if (!finishRanges(function, _error)) {
					return false;
				}
			}

			return true;
		}

		const std::vector<Function>& getFunctions(void) const
		{
			return functions;
		}

		const std::vector<LineRange>& getLineRanges(void) const
		{
			return line_ranges;
		}

	private:
		bool parseUnitHeader(
			Reader& _reader,
			CompilationUnit& _unit,
			std::string& _error)
		{
			_unit.offset = _reader.getPosition();

			uint32_t initial_length = 0;
			if (!_reader.readU32(initial_length) || initial_length == 0)
			{
				_error = "Invalid DWARF compilation-unit length.";
				return false;
			}

			uint64_t unit_length = initial_length;
			_unit.offset_size = 4;

			if (initial_length == UINT32_MAX)
			{
				if (!_reader.readUnsigned(8, unit_length) || unit_length == 0) {
					_error = "Invalid 64-bit DWARF compilation-unit length.";
					return false;
				}
				_unit.offset_size = 8;
			}

			// Version, abbreviation offset, address width and a root DIE.
			if (unit_length < _unit.offset_size + 4 || unit_length > SIZE_MAX ||
				!checkedAdd(
					_reader.getPosition(),
					static_cast<size_t>(unit_length),
					_unit.end) ||
				_unit.end > _reader.getEnd() ||
				!_reader.readU16(_unit.version) ||
				_unit.version < 2 ||
				_unit.version > 4 ||
				!_reader.readUnsigned(_unit.offset_size, _unit.abbreviation_offset) ||
				!_reader.readU8(_unit.address_size) ||
				(_unit.address_size != 4 && _unit.address_size != 8))
			{
				_error = "Unsupported or truncated DWARF compilation-unit header.";
				return false;
			}

			if (_unit.abbreviation_offset >= debug_abbrev.size)
			{
				_error = "DWARF abbreviation offset is out of range.";
				return false;
			}

			return true;
		}

		bool loadAbbreviations(
			uint64_t _offset,
			const AbbreviationTable*& _table,
			std::string& _error)
		{
			auto existing = abbreviation_tables.find(_offset);
			if (existing != abbreviation_tables.end())
			{
				_table = &existing->second;
				return true;
			}

			if (_offset > SIZE_MAX || _offset >= debug_abbrev.size)
			{
				_error = "DWARF abbreviation offset is out of range.";
				return false;
			}

			AbbreviationTable table;
			Reader reader(debug_abbrev, static_cast<size_t>(_offset));

			// Each table must end with an explicit zero abbreviation code.
			while (true)
			{
				uint64_t code = 0;
				if (!reader.readULEB(code))
				{
					_error = "Truncated DWARF abbreviation code.";
					return false;
				}

				if (code == 0) {
					break;
				}

				if (abbreviation_count++ >= limits.max_abbreviations)
				{
					_error = "DWARF abbreviation limit exceeded.";
					return false;
				}

				Abbreviation abbreviation;
				uint8_t children = 0;
				if (!reader.readULEB(abbreviation.tag) ||
					!reader.readU8(children) ||
					(children != 0 && children != DW_CHILDREN_yes))
				{
					_error = "Invalid DWARF abbreviation.";
					return false;
				}

				abbreviation.has_children = children == DW_CHILDREN_yes;

				while (true)
				{
					AttributeSpec attribute;
					if (!reader.readULEB(attribute.name) ||
						!reader.readULEB(attribute.form))
					{
						_error = "Truncated DWARF abbreviation attribute.";
						return false;
					}

					if (attribute.name == 0 && attribute.form == 0) {
						break;
					}
					if (attribute.name == 0 || attribute.form == 0)
					{
						_error = "Invalid DWARF abbreviation terminator.";
						return false;
					}

					if (attribute.form == DW_FORM_implicit_const &&
						!reader.readSLEB(attribute.implicit_value))
					{
						_error = "Truncated DWARF implicit constant.";
						return false;
					}

					if (abbreviation_attribute_count++ >=
						limits.max_abbreviations)
					{
						_error = "DWARF abbreviation-attribute limit exceeded.";
						return false;
					}
					abbreviation.attributes.push_back(attribute);
				}

				if (!table.emplace(code, std::move(abbreviation)).second)
				{
					_error = "Duplicate DWARF abbreviation code.";
					return false;
				}
			}

			auto inserted = abbreviation_tables.emplace(_offset, std::move(table));
			_table = &inserted.first->second;
			return true;
		}

		bool parseAttribute(
			Reader& _reader,
			const CompilationUnit& _unit,
			const AttributeSpec& _specification,
			AttributeValue& _value,
			std::string& _error,
			size_t _indirection = 0)
		{
			if (_indirection >= limits.max_reference_depth)
			{
				_error = "DWARF indirect-form depth exceeded.";
				return false;
			}

			auto form = _specification.form;
			_value.form = form;

			if (form == DW_FORM_implicit_const)
			{
				_value.signed_value = _specification.implicit_value;
				_value.has_signed = true;
				return true;
			}

			if (form == DW_FORM_indirect)
			{
				uint64_t indirect_form = 0;
				if (!_reader.readULEB(indirect_form) || indirect_form == DW_FORM_indirect)
				{
					_error = "Invalid DWARF indirect form.";
					return false;
				}

				AttributeSpec indirect = _specification;
				indirect.form = indirect_form;
				return parseAttribute(
					_reader,
					_unit,
					indirect,
					_value,
					_error,
					_indirection + 1
				);
			}

			size_t width = 0;
			bool unit_relative_reference = false;

			switch (form)
			{
			case DW_FORM_addr: width = _unit.address_size; break;
			case DW_FORM_data1:
			case DW_FORM_flag:
			case DW_FORM_ref1:
				width = 1;
				unit_relative_reference = form == DW_FORM_ref1;
				break;
			case DW_FORM_data2:
			case DW_FORM_ref2:
				width = 2;
				unit_relative_reference = form == DW_FORM_ref2;
				break;
			case DW_FORM_data4:
			case DW_FORM_ref4:
				width = 4;
				unit_relative_reference = form == DW_FORM_ref4;
				break;
			case DW_FORM_data8:
			case DW_FORM_ref8:
			case DW_FORM_ref_sig8:
				width = 8;
				unit_relative_reference = form == DW_FORM_ref8;
				break;
			case DW_FORM_strp:
			case DW_FORM_sec_offset:
				width = _unit.offset_size;
				break;
			case DW_FORM_ref_addr:
				width = _unit.version == 2 ? _unit.address_size : _unit.offset_size;
				break;
			default:
				break;
			}

			if (width != 0)
			{
				if (!_reader.readUnsigned(width, _value.unsigned_value))
				{
					_error = "Truncated fixed-width DWARF attribute.";
					return false;
				}

				if (unit_relative_reference)
				{
					if (_value.unsigned_value > UINT64_MAX - _unit.offset)
					{
						_error = "DWARF reference overflow.";
						return false;
					}
					_value.unsigned_value += _unit.offset;
				}

				_value.has_unsigned = true;

				if (form == DW_FORM_strp)
				{
					if (_value.unsigned_value > SIZE_MAX ||
						!readStringAt(
							debug_str,
							static_cast<size_t>(_value.unsigned_value),
							limits.max_string,
							_value.string_value))
					{
						_error = "Invalid DWARF string offset.";
						return false;
					}
					_value.has_string = true;
				}

				return true;
			}

			if (form == DW_FORM_string)
			{
				if (!_reader.readString(_value.string_value, limits.max_string))
				{
					_error = "Truncated inline DWARF string.";
					return false;
				}
				_value.has_string = true;
				return true;
			}

			if (form == DW_FORM_udata || form == DW_FORM_ref_udata)
			{
				if (!_reader.readULEB(_value.unsigned_value))
				{
					_error = "Truncated DWARF unsigned value.";
					return false;
				}

				if (form == DW_FORM_ref_udata)
				{
					if (_value.unsigned_value > UINT64_MAX - _unit.offset)
					{
						_error = "DWARF reference overflow.";
						return false;
					}
					_value.unsigned_value += _unit.offset;
				}

				_value.has_unsigned = true;
				return true;
			}

			if (form == DW_FORM_sdata)
			{
				if (!_reader.readSLEB(_value.signed_value))
				{
					_error = "Truncated DWARF signed value.";
					return false;
				}
				_value.has_signed = true;
				return true;
			}

			if (form == DW_FORM_flag_present)
			{
				_value.unsigned_value = 1;
				_value.has_unsigned = true;
				return true;
			}

			size_t block_size = 0;
			if (form == DW_FORM_block1)
			{
				uint8_t size = 0;
				if (!_reader.readU8(size)) {
					_error = "Truncated DWARF block.";
					return false;
				}
				block_size = size;
			}
			else if (form == DW_FORM_block2)
			{
				uint16_t size = 0;
				if (!_reader.readU16(size)) {
					_error = "Truncated DWARF block.";
					return false;
				}
				block_size = size;
			}
			else if (form == DW_FORM_block4)
			{
				uint32_t size = 0;
				if (!_reader.readU32(size)) {
					_error = "Truncated DWARF block.";
					return false;
				}
				block_size = size;
			}
			else if (form == DW_FORM_block || form == DW_FORM_exprloc)
			{
				uint64_t size = 0;
				if (!_reader.readULEB(size) || size > SIZE_MAX)
				{
					_error = "Invalid DWARF block size.";
					return false;
				}
				block_size = static_cast<size_t>(size);
			}
			else
			{
				_error = "Unsupported DWARF form " + std::to_string(form) + ".";
				return false;
			}

			if (!_reader.skip(block_size))
			{
				_error = "DWARF block extends beyond its compilation unit.";
				return false;
			}
			return true;
		}

		bool parseUnit(
			Reader& _reader,
			CompilationUnit& _unit,
			std::string& _error)
		{
			const AbbreviationTable* abbreviations = nullptr;
			if (!loadAbbreviations(
				_unit.abbreviation_offset,
				abbreviations,
				_error)) {
				return false;
			}

			Reader reader(debug_info, _reader.getPosition(), _unit.end);
			size_t depth = 0;

			while (reader.getPosition() < reader.getEnd())
			{
				auto die_offset = reader.getPosition();
				uint64_t abbreviation_code = 0;
				if (!reader.readULEB(abbreviation_code))
				{
					_error = "Truncated DWARF DIE abbreviation code.";
					return false;
				}

				if (abbreviation_code == 0)
				{
					if (depth == 0) {
						break;
					}
					depth--;
					continue;
				}

				if (die_count++ >= limits.max_dies)
				{
					_error = "DWARF DIE limit exceeded.";
					return false;
				}

				auto abbreviation_it = abbreviations->find(abbreviation_code);
				if (abbreviation_it == abbreviations->end())
				{
					_error = "Unknown DWARF abbreviation code.";
					return false;
				}

				const auto& abbreviation = abbreviation_it->second;
				std::unordered_map<uint64_t, AttributeValue> attributes;

				for (const auto& specification : abbreviation.attributes)
				{
					AttributeValue value;
					if (!parseAttribute(
						reader,
						_unit,
						specification,
						value,
						_error)) {
						return false;
					}

					if (specification.name == DW_AT_name ||
						specification.name == DW_AT_stmt_list ||
						specification.name == DW_AT_low_pc ||
						specification.name == DW_AT_high_pc ||
						specification.name == DW_AT_comp_dir ||
						specification.name == DW_AT_abstract_origin ||
						specification.name == DW_AT_specification ||
						specification.name == DW_AT_ranges ||
						specification.name == DW_AT_linkage_name ||
						specification.name == DW_AT_MIPS_linkage_name) {
						attributes.emplace(specification.name, std::move(value));
					}
				}

				NameRecord name_record;
				auto linkage = attributes.find(DW_AT_linkage_name);
				if (linkage == attributes.end()) {
					linkage = attributes.find(DW_AT_MIPS_linkage_name);
				}
				auto name = attributes.find(DW_AT_name);

				if (linkage != attributes.end() && linkage->second.has_string) {
					name_record.name = linkage->second.string_value;
				}
				else if (name != attributes.end() && name->second.has_string) {
					name_record.name = name->second.string_value;
				}

				auto origin = attributes.find(DW_AT_abstract_origin);
				if (origin == attributes.end()) {
					origin = attributes.find(DW_AT_specification);
				}
				if (origin != attributes.end() && origin->second.has_unsigned) {
					name_record.reference = origin->second.unsigned_value;
				}

				names[die_offset] = name_record;

				if (abbreviation.tag == DW_TAG_compile_unit)
				{
					auto low_pc = attributes.find(DW_AT_low_pc);
					if (low_pc != attributes.end() && low_pc->second.has_unsigned)
					{
						_unit.has_low_pc = true;
						_unit.low_pc = low_pc->second.unsigned_value;
					}

					auto stmt_list = attributes.find(DW_AT_stmt_list);
					if (stmt_list != attributes.end() && stmt_list->second.has_unsigned)
					{
						_unit.has_stmt_list = true;
						_unit.stmt_list = stmt_list->second.unsigned_value;
					}

					auto directory = attributes.find(DW_AT_comp_dir);
					if (directory != attributes.end() && directory->second.has_string) {
						_unit.compilation_directory = directory->second.string_value;
					}
				}
				else if (abbreviation.tag == DW_TAG_subprogram)
				{
					Function function;
					function.name = name_record.name;
					function.name_reference = name_record.reference;
					function.address_size = _unit.address_size;
					function.compilation_unit_base = _unit.has_low_pc ? _unit.low_pc : 0;

					auto low_pc = attributes.find(DW_AT_low_pc);
					if (low_pc != attributes.end() && low_pc->second.has_unsigned)
					{
						function.has_low_pc = true;
						function.low_pc = low_pc->second.unsigned_value;
					}

					auto high_pc = attributes.find(DW_AT_high_pc);
					if (high_pc != attributes.end())
					{
						if (high_pc->second.has_unsigned)
						{
							function.has_high_pc = true;
							function.high_pc = high_pc->second.unsigned_value;
							function.high_pc_is_offset =
								high_pc->second.form != DW_FORM_addr;
						}
						else if (high_pc->second.has_signed &&
							high_pc->second.signed_value >= 0)
						{
							function.has_high_pc = true;
							function.high_pc =
								static_cast<uint64_t>(high_pc->second.signed_value);
							function.high_pc_is_offset = true;
						}
					}

					auto ranges = attributes.find(DW_AT_ranges);
					if (ranges != attributes.end() && ranges->second.has_unsigned)
					{
						function.has_ranges = true;
						function.ranges_offset = ranges->second.unsigned_value;
					}

					if (function.has_low_pc || function.has_ranges) {
						functions.push_back(std::move(function));
					}
				}

				if (abbreviation.has_children)
				{
					if (depth++ >= limits.max_reference_depth)
					{
						_error = "DWARF DIE nesting limit exceeded.";
						return false;
					}
				}
			}

			if (depth != 0) {
				_error = "Unterminated DWARF child list.";
				return false;
			}
			_reader.setPosition(reader.getPosition());
			return true;
		}

		void resolveName(uint64_t _offset, std::string& _name) const
		{
			std::unordered_set<uint64_t> visited;

			for (size_t depth = 0; depth < limits.max_reference_depth; depth++)
			{
				if (!visited.insert(_offset).second) {
					return;
				}

				auto name = names.find(_offset);
				if (name == names.end()) {
					return;
				}

				if (!name->second.name.empty())
				{
					_name = name->second.name;
					return;
				}

				if (name->second.reference == UINT64_MAX) {
					return;
				}
				_offset = name->second.reference;
			}
		}

		bool finishRanges(Function& _function, std::string& _error)
		{
			if (_function.has_low_pc && _function.has_high_pc)
			{
				uint64_t end = _function.high_pc;
				if (_function.high_pc_is_offset)
				{
					if (_function.low_pc > UINT64_MAX - end)
					{
						_error = "DWARF high-PC overflow.";
						return false;
					}
					end += _function.low_pc;
				}

				if (end > _function.low_pc) {
					_function.address_ranges.emplace_back(_function.low_pc, end);
				}
			}

			if (!_function.has_ranges) {
				return true;
			}

			if (debug_ranges.data == nullptr ||
				_function.ranges_offset > SIZE_MAX ||
				_function.ranges_offset >= debug_ranges.size)
			{
				_error = "DWARF range-list offset is out of range.";
				return false;
			}

			Reader reader(debug_ranges, static_cast<size_t>(_function.ranges_offset));
			uint64_t base = _function.compilation_unit_base;
			auto maximum_address = _function.address_size == 4 ?
				static_cast<uint64_t>(UINT32_MAX) :
				UINT64_MAX;

			// A zero pair terminates the list, even at the end of the section.
			while (true)
			{
				if (range_count++ >= limits.max_ranges)
				{
					_error = "DWARF range-entry limit exceeded.";
					return false;
				}

				uint64_t begin = 0;
				uint64_t end = 0;
				if (!reader.readUnsigned(_function.address_size, begin) ||
					!reader.readUnsigned(_function.address_size, end))
				{
					_error = "Truncated DWARF range list.";
					return false;
				}

				if (begin == 0 && end == 0) {
					break;
				}

				if (begin == maximum_address)
				{
					base = end;
					continue;
				}

				// Linkers can leave an empty range for discarded code.
				if (begin == end) {
					continue;
				}

				if (base > UINT64_MAX - begin ||
					base > UINT64_MAX - end)
				{
					_error = "DWARF range-address overflow.";
					return false;
				}

				begin += base;
				end += base;
				if (end < begin)
				{
					_error = "Invalid DWARF address range.";
					return false;
				}
				_function.address_ranges.emplace_back(begin, end);
			}

			return true;
		}

		static bool isAbsolutePath(const std::string& _path)
		{
			return (!_path.empty() && (_path.front() == '/' || _path.front() == '\\')) ||
				(_path.size() >= 2 && _path[1] == ':');
		}

		static std::string combinePath(
			const std::string& _left,
			const std::string& _right)
		{
			if (_left.empty() || isAbsolutePath(_right)) {
				return _right;
			}
			if (_right.empty()) {
				return _left;
			}

			auto separator =
				(_left.back() == '/' || _left.back() == '\\' ||
					_right.front() == '/' || _right.front() == '\\') ?
				"" :
				"\\";
			return _left + separator + _right;
		}

		std::string lineFilePath(
			const CompilationUnit& _unit,
			const std::vector<std::string>& _directories,
			const std::vector<LineFile>& _files,
			uint64_t _file_index) const
		{
			if (_file_index == 0 || _file_index > _files.size()) {
				return "";
			}

			const auto& file = _files[static_cast<size_t>(_file_index - 1)];
			if (isAbsolutePath(file.name)) {
				return file.name;
			}

			std::string directory;
			if (file.directory == 0) {
				directory = _unit.compilation_directory;
			}
			else if (file.directory <= _directories.size())
			{
				directory = _directories[static_cast<size_t>(file.directory - 1)];
				if (!isAbsolutePath(directory)) {
					directory = combinePath(_unit.compilation_directory, directory);
				}
			}

			return combinePath(directory, file.name);
		}

		bool parseLineFile(
			Reader& _reader,
			LineFile& _file,
			std::string& _error)
		{
			if (!_reader.readString(_file.name, limits.max_string))
			{
				_error = "Truncated DWARF line-table file name.";
				return false;
			}
			if (_file.name.empty()) {
				return true;
			}

			uint64_t modified = 0;
			uint64_t size = 0;
			if (!_reader.readULEB(_file.directory) ||
				!_reader.readULEB(modified) ||
				!_reader.readULEB(size))
			{
				_error = "Truncated DWARF line-table file entry.";
				return false;
			}

			return true;
		}

		bool parseLineTable(
			const CompilationUnit& _unit,
			std::string& _error)
		{
			if (debug_line.data == nullptr ||
				_unit.stmt_list > SIZE_MAX ||
				_unit.stmt_list >= debug_line.size)
			{
				_error = "DWARF line-table offset is out of range.";
				return false;
			}

			Reader reader(debug_line, static_cast<size_t>(_unit.stmt_list));
			uint32_t initial_length = 0;
			if (!reader.readU32(initial_length) || initial_length == 0)
			{
				_error = "Invalid DWARF line-table length.";
				return false;
			}

			uint64_t unit_length = initial_length;
			size_t offset_size = 4;
			if (initial_length == UINT32_MAX)
			{
				if (!reader.readUnsigned(8, unit_length) || unit_length == 0)
				{
					_error = "Invalid 64-bit DWARF line-table length.";
					return false;
				}
				offset_size = 8;
			}

			if (unit_length > SIZE_MAX)
			{
				_error = "DWARF line table exceeds addressable size.";
				return false;
			}

			size_t unit_end = 0;
			if (!checkedAdd(reader.getPosition(), static_cast<size_t>(unit_length), unit_end) ||
				!reader.setEnd(unit_end))
			{
				_error = "DWARF line table is truncated.";
				return false;
			}

			uint16_t version = 0;
			uint64_t header_length = 0;
			if (!reader.readU16(version) ||
				version < 2 ||
				version > 4 ||
				!reader.readUnsigned(offset_size, header_length) ||
				header_length > SIZE_MAX)
			{
				_error = "Unsupported DWARF line-table version.";
				return false;
			}

			size_t header_end = 0;
			if (!checkedAdd(
				reader.getPosition(),
				static_cast<size_t>(header_length),
				header_end) ||
				header_end > unit_end || !reader.setEnd(header_end))
			{
				_error = "DWARF line-table header is out of range.";
				return false;
			}

			uint8_t minimum_instruction_length = 0;
			uint8_t maximum_operations = 1;
			uint8_t default_is_statement = 0;
			uint8_t line_base_byte = 0;
			uint8_t line_range = 0;
			uint8_t opcode_base = 0;

			if (!reader.readU8(minimum_instruction_length) ||
				minimum_instruction_length == 0 ||
				(version >= 4 &&
					(!reader.readU8(maximum_operations) || maximum_operations == 0)) ||
				!reader.readU8(default_is_statement) ||
				!reader.readU8(line_base_byte) ||
				!reader.readU8(line_range) ||
				line_range == 0 ||
				!reader.readU8(opcode_base) ||
				opcode_base == 0)
			{
				_error = "Invalid DWARF line-table prologue.";
				return false;
			}

			std::vector<uint8_t> standard_lengths(opcode_base - 1);
			for (auto& length : standard_lengths)
			{
				if (!reader.readU8(length))
				{
					_error = "Truncated DWARF standard-opcode lengths.";
					return false;
				}
			}

			std::vector<std::string> directories;
			while (true)
			{
				std::string directory;
				if (!reader.readString(directory, limits.max_string))
				{
					_error = "Truncated DWARF include-directory table.";
					return false;
				}
				if (directory.empty()) {
					break;
				}
				if (directories.size() >= limits.max_line_rows)
				{
					_error = "DWARF include-directory limit exceeded.";
					return false;
				}
				directories.push_back(std::move(directory));
			}

			std::vector<LineFile> files;
			while (true)
			{
				LineFile file;
				if (!parseLineFile(reader, file, _error)) {
					return false;
				}
				if (file.name.empty()) {
					break;
				}
				if (files.size() >= limits.max_line_rows)
				{
					_error = "DWARF line-file limit exceeded.";
					return false;
				}
				files.push_back(std::move(file));
			}

			if (!reader.setPosition(header_end) || !reader.setEnd(unit_end))
			{
				_error = "Invalid DWARF line-program offset.";
				return false;
			}

			struct LineState
			{
				uint64_t address = 0;
				uint64_t operation = 0;
				uint64_t file = 1;
				int64_t line = 1;
				bool is_statement = false;
			};

			LineState state;
			state.is_statement = default_is_statement != 0;
			bool has_previous = false;
			LineState previous;

			auto advance_address = [&](uint64_t _operations)->bool
			{
				if (state.operation > UINT64_MAX - _operations) {
					return false;
				}

				auto total_operations = state.operation + _operations;
				auto address_units = total_operations / maximum_operations;
				if (address_units > UINT64_MAX / minimum_instruction_length ||
					state.address >
						UINT64_MAX - (address_units * minimum_instruction_length)) {
					return false;
				}

				state.address += address_units * minimum_instruction_length;
				state.operation = total_operations % maximum_operations;
				return true;
			};

			auto emit = [&](bool _end_sequence)->bool
			{
				if (line_row_count++ >= limits.max_line_rows) {
					return false;
				}

				if (has_previous && state.address > previous.address)
				{
					auto path = lineFilePath(
						_unit,
						directories,
						files,
						previous.file
					);

					if (!path.empty() &&
						previous.line > 0 &&
						previous.line <= UINT32_MAX) {
						line_ranges.push_back(LineRange{
							previous.address,
							state.address,
							std::move(path),
							static_cast<uint32_t>(previous.line)
						});
					}
				}

				if (_end_sequence) {
					has_previous = false;
				}
				else
				{
					previous = state;
					has_previous = true;
				}
				return true;
			};

			while (reader.getPosition() < unit_end)
			{
				uint8_t opcode = 0;
				if (!reader.readU8(opcode))
				{
					_error = "Truncated DWARF line opcode.";
					return false;
				}

				if (opcode == 0)
				{
					uint64_t extended_length = 0;
					if (!reader.readULEB(extended_length) ||
						extended_length == 0 ||
						extended_length > reader.remaining())
					{
						_error = "Invalid extended DWARF line opcode.";
						return false;
					}

					size_t extended_end = 0;
					if (!checkedAdd(
						reader.getPosition(),
						static_cast<size_t>(extended_length),
						extended_end))
					{
						_error = "Extended DWARF line-opcode overflow.";
						return false;
					}

					uint8_t extended_opcode = 0;
					if (!reader.readU8(extended_opcode))
					{
						_error = "Truncated extended DWARF line opcode.";
						return false;
					}

					if (extended_opcode == DW_LNE_end_sequence)
					{
						if (!emit(true))
						{
							_error = "DWARF line-row limit exceeded.";
							return false;
						}
						state = LineState();
						state.is_statement = default_is_statement != 0;
					}
					else if (extended_opcode == DW_LNE_set_address)
					{
						if (!reader.readUnsigned(_unit.address_size, state.address)) {
							_error = "Truncated DWARF line address.";
							return false;
						}
						state.operation = 0;
					}
					else if (extended_opcode == DW_LNE_define_file)
					{
						LineFile file;
						if (!parseLineFile(reader, file, _error)) {
							return false;
						}
						if (file.name.empty() || files.size() >= limits.max_line_rows) {
							_error = "Invalid DWARF line-file definition.";
							return false;
						}
						files.push_back(std::move(file));
					}
					else if (extended_opcode == DW_LNE_set_discriminator)
					{
						uint64_t discriminator = 0;
						if (!reader.readULEB(discriminator))
						{
							_error = "Truncated DWARF line discriminator.";
							return false;
						}
					}

					if (reader.getPosition() > extended_end ||
						!reader.setPosition(extended_end))
					{
						_error = "Extended DWARF line opcode has an invalid length.";
						return false;
					}
					continue;
				}

				if (opcode < opcode_base)
				{
					switch (opcode)
					{
					case DW_LNS_copy:
						if (!emit(false))
						{
							_error = "DWARF line-row limit exceeded.";
							return false;
						}
						break;
					case DW_LNS_advance_pc:
					{
						uint64_t operations = 0;
						if (!reader.readULEB(operations) || !advance_address(operations))
						{
							_error = "Invalid DWARF line address advance.";
							return false;
						}
						break;
					}
					case DW_LNS_advance_line:
					{
						int64_t lines = 0;
						if (!reader.readSLEB(lines) ||
							(lines > 0 && state.line > INT64_MAX - lines) ||
							(lines < 0 && state.line < INT64_MIN - lines))
						{
							_error = "Invalid DWARF line-number advance.";
							return false;
						}
						state.line += lines;
						break;
					}
					case DW_LNS_set_file:
						if (!reader.readULEB(state.file))
						{
							_error = "Truncated DWARF file index.";
							return false;
						}
						break;
					case DW_LNS_set_column:
					case DW_LNS_set_isa:
					{
						uint64_t ignored = 0;
						if (!reader.readULEB(ignored))
						{
							_error = "Truncated DWARF line operand.";
							return false;
						}
						break;
					}
					case DW_LNS_negate_stmt:
						state.is_statement = !state.is_statement;
						break;
					case DW_LNS_set_basic_block:
					case DW_LNS_set_prologue_end:
					case DW_LNS_set_epilogue_begin:
						break;
					case DW_LNS_const_add_pc:
						if (!advance_address((255 - opcode_base) / line_range))
						{
							_error = "DWARF constant address advance overflow.";
							return false;
						}
						break;
					case DW_LNS_fixed_advance_pc:
					{
						uint16_t advance = 0;
						if (!reader.readU16(advance) ||
							state.address > UINT64_MAX - advance)
						{
							_error = "Invalid fixed DWARF address advance.";
							return false;
						}
						state.address += advance;
						state.operation = 0;
						break;
					}
					default:
					{
						size_t operand_count =
							opcode == 0 || opcode > standard_lengths.size() ?
							0 :
							static_cast<size_t>(standard_lengths[opcode - 1]);

						for (size_t operand = 0; operand < operand_count; operand++)
						{
							uint64_t ignored = 0;
							if (!reader.readULEB(ignored))
							{
								_error = "Truncated unknown DWARF line opcode.";
								return false;
							}
						}
						break;
					}
					}
					continue;
				}

				auto adjusted = static_cast<uint64_t>(opcode - opcode_base);
				auto operation_advance = adjusted / line_range;
				auto line_increment =
					static_cast<int64_t>(static_cast<int8_t>(line_base_byte)) +
					static_cast<int64_t>(adjusted % line_range);

				if (!advance_address(operation_advance) ||
					(line_increment > 0 && state.line > INT64_MAX - line_increment) ||
					(line_increment < 0 && state.line < INT64_MIN - line_increment))
				{
					_error = "Invalid special DWARF line opcode.";
					return false;
				}

				state.line += line_increment;
				if (!emit(false))
				{
					_error = "DWARF line-row limit exceeded.";
					return false;
				}
			}

			if (has_previous) {
				_error = "Unterminated DWARF line sequence.";
				return false;
			}
			return true;
		}

		const Image& image;
		const DwarfReader::Limits& limits;
		View debug_info;
		View debug_abbrev;
		View debug_str;
		View debug_ranges;
		View debug_line;
		size_t unit_count = 0;
		size_t abbreviation_count = 0;
		size_t abbreviation_attribute_count = 0;
		size_t die_count = 0;
		size_t range_count = 0;
		size_t line_row_count = 0;
		std::unordered_map<uint64_t, AbbreviationTable> abbreviation_tables;
		std::unordered_map<uint64_t, NameRecord> names;
		std::vector<Function> functions;
		std::vector<LineRange> line_ranges;
	};

}

DwarfReader::Status DwarfReader::resolveImage(
	const uint8_t* _image,
	size_t _image_size,
	uint64_t _module_base,
	const uint64_t* _addresses,
	size_t _address_count,
	std::vector<Result>& _results,
	std::string* _error,
	const Limits& _limits)
{
	_results.clear();
	if (_error != nullptr) {
		_error->clear();
	}

	auto fail = [&](const std::string& _message)->Status
	{
		if (_error != nullptr) {
			*_error = _message;
		}
		_results.clear();
		return Status::invalid;
	};

	if (_image == nullptr ||
		_image_size == 0 ||
		(_address_count != 0 && _addresses == nullptr) ||
		_address_count > _limits.max_addresses ||
		_image_size > _limits.max_file_size) {
		return fail("Invalid DWARF resolver input.");
	}

	Image image;
	std::string error;
	if (!parseImage(View{ _image, _image_size }, image, _limits, error)) {
		return fail(error);
	}

	if (image.sections.find(".debug_info") == image.sections.end() ||
		image.sections.find(".debug_abbrev") == image.sections.end()) {
		return Status::no_dwarf;
	}

	Parser parser(image, _limits);
	if (!parser.parse(error)) {
		return fail(error);
	}

	const auto& functions = parser.getFunctions();
	const auto& lines = parser.getLineRanges();

	struct IndexedFunction
	{
		uint64_t begin = 0;
		uint64_t end = 0;
		const Function* function = nullptr;
	};

	std::vector<IndexedFunction> function_index;
	for (const auto& function : functions)
	{
		for (const auto& range : function.address_ranges)
		{
			if (function_index.size() >= _limits.max_ranges) {
				return fail("DWARF function-range limit exceeded.");
			}
			function_index.push_back(IndexedFunction{
				range.first,
				range.second,
				&function
			});
		}
	}

	std::sort(
		function_index.begin(),
		function_index.end(),
		[](const IndexedFunction& _left, const IndexedFunction& _right)
		{
			if (_left.begin != _right.begin) {
				return _left.begin < _right.begin;
			}
			return _left.end < _right.end;
		}
	);

	std::vector<const LineRange*> line_index;
	line_index.reserve(lines.size());
	for (const auto& line : lines) {
		line_index.push_back(&line);
	}
	std::sort(
		line_index.begin(),
		line_index.end(),
		[](const LineRange* _left, const LineRange* _right)
		{
			if (_left->begin != _right->begin) {
				return _left->begin < _right->begin;
			}
			return _left->end < _right->end;
		}
	);

	struct Query
	{
		uint64_t address = 0;
		size_t result = 0;
	};

	std::vector<Query> queries;
	queries.reserve(_address_count);
	_results.resize(_address_count);

	for (size_t index = 0; index < _address_count; index++)
	{
		_results[index].va = _addresses[index];

		if (_addresses[index] >= _module_base)
		{
			auto relative = _addresses[index] - _module_base;
			if (relative <= UINT64_MAX - image.image_base)
			{
				queries.push_back(Query{
					image.image_base + relative,
					index
				});
			}
		}
	}

	std::sort(
		queries.begin(),
		queries.end(),
		[](const Query& _left, const Query& _right)
		{
			if (_left.address != _right.address) {
				return _left.address < _right.address;
			}
			return _left.result < _right.result;
		}
	);

	struct ActiveFunction
	{
		uint64_t begin = 0;
		uint64_t end = 0;
		const Function* function = nullptr;
	};

	struct ActiveFunctionCompare
	{
		bool operator()(
			const ActiveFunction& _left,
			const ActiveFunction& _right) const
		{
			auto left_size = _left.end - _left.begin;
			auto right_size = _right.end - _right.begin;
			if (left_size != right_size) {
				return left_size > right_size;
			}
			return _left.begin < _right.begin;
		}
	};

	std::priority_queue<
		ActiveFunction,
		std::vector<ActiveFunction>,
		ActiveFunctionCompare> active_functions;
	size_t function_position = 0;

	for (const auto& query : queries)
	{
		while (function_position < function_index.size() &&
			function_index[function_position].begin <= query.address)
		{
			const auto& function = function_index[function_position++];
			if (!function.function->name.empty())
			{
				active_functions.push(ActiveFunction{
					function.begin,
					function.end,
					function.function
				});
			}
		}

		while (!active_functions.empty() &&
			active_functions.top().end <= query.address) {
			active_functions.pop();
		}

		if (!active_functions.empty())
		{
			const auto& function = active_functions.top();
			auto& result = _results[query.result];
			result.has_symbol = true;
			result.symbol = function.function->name;
			result.addend = query.address - function.begin;
		}
	}

	struct ActiveLineCompare
	{
		bool operator()(
			const LineRange* _left,
			const LineRange* _right) const
		{
			auto left_size = _left->end - _left->begin;
			auto right_size = _right->end - _right->begin;
			if (left_size != right_size) {
				return left_size > right_size;
			}
			return _left->begin < _right->begin;
		}
	};

	std::priority_queue<
		const LineRange*,
		std::vector<const LineRange*>,
		ActiveLineCompare> active_lines;
	size_t line_position = 0;

	for (const auto& query : queries)
	{
		while (line_position < line_index.size() &&
			line_index[line_position]->begin <= query.address) {
			active_lines.push(line_index[line_position++]);
		}

		while (!active_lines.empty() &&
			active_lines.top()->end <= query.address) {
			active_lines.pop();
		}

		if (!active_lines.empty())
		{
			const auto* line = active_lines.top();
			auto& result = _results[query.result];
			result.has_source = true;
			result.source_file = line->file;
			result.source_line = line->line;
		}
	}

	return Status::success;
}

DwarfReader::Status DwarfReader::resolveFile(
	const std::string& _path,
	uint64_t _module_base,
	const uint64_t* _addresses,
	size_t _address_count,
	std::vector<Result>& _results,
	std::string* _error,
	const Limits& _limits)
{
	_results.clear();
	if (_error != nullptr) {
		_error->clear();
	}

	std::ifstream stream(Util::string2wstring(_path).c_str(), std::ios::binary | std::ios::ate);
	if (!stream)
	{
		if (_error != nullptr) {
			*_error = "Unable to open DWARF image.";
		}
		return Status::invalid;
	}

	auto length = stream.tellg();
	if (length <= 0 ||
		static_cast<uint64_t>(length) > _limits.max_file_size ||
		static_cast<uint64_t>(length) > SIZE_MAX)
	{
		if (_error != nullptr) {
			*_error = "DWARF image is empty or exceeds the file-size limit.";
		}
		return Status::invalid;
	}

	std::vector<uint8_t> image(static_cast<size_t>(length));
	stream.seekg(0, std::ios::beg);
	if (!stream.read(
		reinterpret_cast<char*>(image.data()),
		static_cast<std::streamsize>(image.size())))
	{
		if (_error != nullptr) {
			*_error = "Unable to read the complete DWARF image.";
		}
		return Status::invalid;
	}

	return resolveImage(
		image.data(),
		image.size(),
		_module_base,
		_addresses,
		_address_count,
		_results,
		_error,
		_limits
	);
}
