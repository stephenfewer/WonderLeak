#pragma once

namespace PEImage
{
	class View
	{
	public:
		View(void)
		{
			this->reset();
		}

		bool initialize(const uint8_t* _data, size_t _size)
		{
			this->reset();
			this->data = _data;
			this->data_size = _size;

			IMAGE_DOS_HEADER dos = { 0 };
			if (!this->read(0, dos) ||
				dos.e_magic != IMAGE_DOS_SIGNATURE ||
				dos.e_lfanew < 0) {
				return false;
			}

			auto nt_offset = static_cast<size_t>(dos.e_lfanew);
			DWORD signature = 0;
			if (!this->read(nt_offset, signature) ||
				signature != IMAGE_NT_SIGNATURE ||
				!this->checkedAdd(nt_offset, sizeof(signature), nt_offset) ||
				!this->read(nt_offset, this->file_header)) {
				return false;
			}

			if (this->file_header.NumberOfSections == 0 ||
				this->file_header.NumberOfSections > maximum_sections ||
				!this->checkedAdd(
					nt_offset,
					sizeof(this->file_header),
					this->optional_offset
				) ||
				!this->contains(
					this->optional_offset,
					this->file_header.SizeOfOptionalHeader
				)) {
				return false;
			}

			WORD magic = 0;
			if (!this->read(this->optional_offset, magic)) {
				return false;
			}

			if (this->file_header.Machine == IMAGE_FILE_MACHINE_I386 &&
				magic == IMAGE_NT_OPTIONAL_HDR32_MAGIC &&
				this->file_header.SizeOfOptionalHeader >=
					sizeof(IMAGE_OPTIONAL_HEADER32))
			{
				if (!this->read(this->optional_offset, this->optional32)) {
					return false;
				}
				this->image_bits = 32;
			}
			else if (
				this->file_header.Machine == IMAGE_FILE_MACHINE_AMD64 &&
				magic == IMAGE_NT_OPTIONAL_HDR64_MAGIC &&
				this->file_header.SizeOfOptionalHeader >=
					sizeof(IMAGE_OPTIONAL_HEADER64))
			{
				if (!this->read(this->optional_offset, this->optional64)) {
					return false;
				}
				this->image_bits = 64;
			}
			else {
				return false;
			}

			size_t section_offset = 0;
			if (!this->checkedAdd(
					this->optional_offset,
					this->file_header.SizeOfOptionalHeader,
					section_offset
				) ||
				this->file_header.NumberOfSections >
					SIZE_MAX / sizeof(IMAGE_SECTION_HEADER)) {
				return false;
			}
			auto section_bytes =
				static_cast<size_t>(this->file_header.NumberOfSections) *
					sizeof(IMAGE_SECTION_HEADER);
			if (!this->contains(section_offset, section_bytes)) {
				return false;
			}

			this->section_headers.resize(
				this->file_header.NumberOfSections
			);
			memcpy(
				this->section_headers.data(),
				this->data + section_offset,
				section_bytes
			);

			if (this->imageSize() == 0 ||
				this->sizeOfHeaders() == 0) {
				return false;
			}

			this->valid = true;
			return true;
		}

		bool isValid(void) const {
			return this->valid;
		}

		uint16_t bits(void) const {
			return this->image_bits;
		}

		uint64_t imageBase(void) const
		{
			return this->image_bits == 32 ?
				this->optional32.ImageBase :
				this->optional64.ImageBase;
		}

		uint32_t imageSize(void) const
		{
			return this->image_bits == 32 ?
				this->optional32.SizeOfImage :
				this->optional64.SizeOfImage;
		}

		uint32_t sizeOfHeaders(void) const
		{
			return this->image_bits == 32 ?
				this->optional32.SizeOfHeaders :
				this->optional64.SizeOfHeaders;
		}

		const IMAGE_FILE_HEADER& fileHeader(void) const {
			return this->file_header;
		}

		const std::vector<IMAGE_SECTION_HEADER>& sections(void) const {
			return this->section_headers;
		}

		bool dataDirectory(
			size_t _index,
			IMAGE_DATA_DIRECTORY& _directory
		) const
		{
			if (!this->valid || _index >= IMAGE_NUMBEROF_DIRECTORY_ENTRIES) {
				return false;
			}

			if (this->image_bits == 32)
			{
				if (_index >= this->optional32.NumberOfRvaAndSizes) {
					return false;
				}
				_directory = this->optional32.DataDirectory[_index];
			}
			else
			{
				if (_index >= this->optional64.NumberOfRvaAndSizes) {
					return false;
				}
				_directory = this->optional64.DataDirectory[_index];
			}
			return true;
		}

		bool rvaToFileOffset(
			uint32_t _rva,
			size_t _length,
			size_t& _offset
		) const
		{
			if (!this->valid) {
				return false;
			}

			if (_rva < this->sizeOfHeaders())
			{
				_offset = _rva;
				return _length <=
						static_cast<uint64_t>(this->sizeOfHeaders()) -
							_rva &&
					this->contains(_offset, _length);
			}

			for (const auto& section : this->section_headers)
			{
				if (_rva < section.VirtualAddress) {
					continue;
				}
				auto delta =
					static_cast<uint64_t>(_rva) - section.VirtualAddress;
				if (delta >= section.SizeOfRawData ||
					_length >
						static_cast<uint64_t>(section.SizeOfRawData) -
							delta) {
					continue;
				}
				auto offset =
					static_cast<uint64_t>(section.PointerToRawData) +
						delta;
				if (offset > SIZE_MAX ||
					!this->contains(
						static_cast<size_t>(offset),
						_length
					)) {
					return false;
				}
				_offset = static_cast<size_t>(offset);
				return true;
			}
			return false;
		}

		bool contains(size_t _offset, size_t _length) const
		{
			return this->data != nullptr &&
				_offset <= this->data_size &&
				_length <= this->data_size - _offset;
		}

		template<typename T>
		bool read(size_t _offset, T& _value) const
		{
			if (!this->contains(_offset, sizeof(T))) {
				return false;
			}
			memcpy(&_value, this->data + _offset, sizeof(T));
			return true;
		}

		const uint8_t* pointer(size_t _offset, size_t _length) const
		{
			return this->contains(_offset, _length) ?
				this->data + _offset :
				nullptr;
		}

	private:
		static constexpr uint16_t maximum_sections = 96;

		void reset(void)
		{
			this->data = nullptr;
			this->data_size = 0;
			this->valid = false;
			this->image_bits = 0;
			this->optional_offset = 0;
			SecureZeroMemory(
				&this->file_header,
				sizeof(this->file_header)
			);
			SecureZeroMemory(&this->optional32, sizeof(this->optional32));
			SecureZeroMemory(&this->optional64, sizeof(this->optional64));
			this->section_headers.clear();
		}

		bool checkedAdd(
			size_t _left,
			size_t _right,
			size_t& _result
		) const
		{
			if (_right > SIZE_MAX - _left) {
				return false;
			}
			_result = _left + _right;
			return true;
		}

		const uint8_t* data;
		size_t data_size;
		bool valid;
		uint16_t image_bits;
		size_t optional_offset;
		IMAGE_FILE_HEADER file_header;
		IMAGE_OPTIONAL_HEADER32 optional32;
		IMAGE_OPTIONAL_HEADER64 optional64;
		std::vector<IMAGE_SECTION_HEADER> section_headers;
	};
}
