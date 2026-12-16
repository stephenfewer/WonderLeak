#pragma once

#include "Util_Base.h"

enum class EncodingType { utf8, utf8_bom3, utf16le_bom2, utf16be_bom2, utf32le_bom4, utf32be_bom4 };

enum class SourceLang { slUnknown = 0, slCPlusPlus, slCSharp, slPascal, slRust, slGo };

namespace Util
{
	struct ScrollingBuffer
	{
		static constexpr size_t max_size = 512;

		typedef double data_t;

		std::vector<std::pair<data_t, data_t>> data;

		size_t offset;

		ScrollingBuffer(size_t _max_size = ScrollingBuffer::max_size)
		{
			this->offset = 0;

			this->data.reserve(_max_size);
		}

		virtual void update(data_t _x, data_t _y)
		{
			if (this->data.size() < this->data.capacity()) {
				this->data.emplace_back(_x, _y);
			}
			else
			{
				this->data[this->offset] = std::make_pair(_x, _y);

				this->offset = (this->offset + 1) % this->data.capacity();
			}
		}
	};

	struct ScrollingByteBuffer : public ScrollingBuffer
	{
		enum class ByteBufferFormat { bfByte = 0, bfKilobyte, bfMegabyte, bfGigabyte, bfTerrabyte };

		ByteBufferFormat fmt;

		data_t max_y;

		ScrollingByteBuffer(size_t _max_size = ScrollingBuffer::max_size) : ScrollingBuffer(_max_size), fmt(ByteBufferFormat::bfByte), max_y(0) { }

		ByteBufferFormat resample(ByteBufferFormat _next_fmt)
		{
			if (this->fmt != _next_fmt)
			{
				const auto scale = this->getDelta(this->fmt) / this->getDelta(_next_fmt);
				for (auto& pair : this->data) {
					pair.second *= scale;
				}
			}

			return _next_fmt;
		}

		// Keep the units chosen for the all-time peak as samples scroll out.

		void update(data_t _x, data_t _y) override
		{
			auto max = max(this->max_y, _y);

			if (max > this->max_y)
			{
				this->max_y = max;

				if (this->max_y >= sz1KB)
				{
					if (this->max_y >= sz1MB)
					{
						if (this->max_y >= sz1GB)
						{
							if (this->max_y >= sz1TB) {
								this->fmt = this->resample(ByteBufferFormat::bfTerrabyte);
							}
							else {
								this->fmt = this->resample(ByteBufferFormat::bfGigabyte);
							}
						}
						else {
							this->fmt = this->resample(ByteBufferFormat::bfMegabyte);
						}
					}
					else {
						this->fmt = this->resample(ByteBufferFormat::bfKilobyte);
					}
				}
			}

			ScrollingBuffer::update(_x, _y / this->getDelta(this->fmt));
		}

		static constexpr data_t sz1KB = 1024;
		static constexpr data_t sz1MB = 1024 * 1024;
		static constexpr data_t sz1GB = 1024 * 1024 * 1024;
		static constexpr data_t sz1TB = 1024 * 1024 * 1024 * 1024i64;

		const data_t getDelta(ByteBufferFormat _fmt)
		{
			switch (_fmt)
			{
			case ByteBufferFormat::bfByte:
				return 1.0;
			case ByteBufferFormat::bfKilobyte:
				return sz1KB;
			case ByteBufferFormat::bfMegabyte:
				return sz1MB;
			case ByteBufferFormat::bfGigabyte:
				return sz1GB;
			case ByteBufferFormat::bfTerrabyte:
				return sz1TB;
			default:
				BREAK_ASSERT;
			}

			return 0.0;
		}

		const char* getFormat(void)
		{
			switch (this->fmt)
			{
			case ByteBufferFormat::bfByte:
				return "%.0F B";
			case ByteBufferFormat::bfKilobyte:
				return "%.0F KB";
			case ByteBufferFormat::bfMegabyte:
				return "%.0F MB";
			case ByteBufferFormat::bfGigabyte:
				return "%.0F GB";
			case ByteBufferFormat::bfTerrabyte:
				return "%.0F TB";
			default:
				BREAK_ASSERT;
			}

			return "%.0F";
		}

		const char* getTitle(void)
		{
			switch (this->fmt)
			{
			case ByteBufferFormat::bfByte:
				return "Size (Bytes)";
			case ByteBufferFormat::bfKilobyte:
				return "Size (Kilobytes)";
			case ByteBufferFormat::bfMegabyte:
				return "Size (Megabytes)";
			case ByteBufferFormat::bfGigabyte:
				return "Size (Gigabytes)";
			case ByteBufferFormat::bfTerrabyte:
				return "Size (Terrabytes)";
			default:
				BREAK_ASSERT;
			}

			return "Size";
		}

	};

	template<typename T>
	bool isEqualSharedPtr(const std::shared_ptr<T>& _lhs, const std::shared_ptr<T>& _rhs)
	{
		if (_lhs == _rhs) {
			return true;
		}

		if (_lhs && _rhs) {
			return (*_lhs == *_rhs);
		}

		return false;
	}

	std::string string_format(const char* _format, ...);

	std::wstring wstring_format(const wchar_t* _format, ...);

	std::string quoteArgument(const std::string& _argument);

	std::string sz2string(uint64_t _sz, bool _bytes = true);

	bool startsWithLower(const std::string& _haystack, const std::string& _needle);

	bool compareIgnoreCase(const std::string& _lhs, const std::string& _rhs);

	bool compareIgnoreCase(const std::wstring& _lhs, const wchar_t* _rhs);

	uint64_t timestamp(void);

	uint64_t unix2timestamp(uint32_t _timestamp);

	std::string timestamp2duration(uint64_t _timestamp_start, uint64_t _timestamp_finish);

	std::string timestamp2date(uint64_t _timestamp);

	float string2float(const std::string& _value);

	bool isValidFloat(const std::string& _value);

	bool openURL(const std::string& _url);

	bool openFile(const std::string& _path);
	
	bool runCommand(const std::string& _path);

	bool locateFile(const std::string& _path);

	bool deleteFile(const std::string& _path);

	bool isValidFile(const std::string& _path);

	bool isValidDirectory(const std::string& _path);

	bool createDirectory(const std::string& _path);

	bool resolveFilePath(std::string& _path);

	bool getFilePath(HANDLE _file_handle, std::string& _path);

	bool getEnvironmentVariable(const wchar_t* _name, std::string& _value);

	enum class SpecialDirectories {
		sdApplication, sdCurrentDirectory, sdApplicationLocal, sdApplicationRoaming, sdApplicationDocuments, sdWindows, sdDownloads, sdProgramsLocal, sdProgramData, sdProgramFiles, sdProgramFilesX86
	};

	bool getSpecialDirectory(SpecialDirectories _dir, std::string& _result, const char* _addend_dir = nullptr, const char* _addend_file = nullptr, bool _create_dir = false);

	bool getFileLastWriteTime(const std::string& _path, uint64_t& _timestamp);

	bool fileWrite(const std::string& _path, const std::string& _buffer);

	bool fileWrite(const std::string& _path, const std::vector<uint8_t>& _buffer);

	bool fileMappedRead(const std::string& _path, std::function<bool(size_t, uint8_t*, uint64_t)> _callback);

	bool writeTextFile(const std::string& _path, const std::string& _file_buffer, EncodingType _file_encoding);

	bool readTextFile(const std::string& _path, std::string& _file_buffer, size_t* _file_sz, uint64_t* _file_writetime, EncodingType* _file_encoding);

	bool stob(const std::wstring& _str, bool& _result);

	bool stoul(const std::wstring& _str, uint8_t& _result, size_t* _idx = nullptr, int _base = 0);

	bool stoul(const std::wstring& _str, uint32_t& _result, size_t* _idx = nullptr, int _base = 0);

	bool stoul(const std::string& _str, uint32_t& _result, size_t* _idx = nullptr, int _base = 0);

	bool stoull(const std::wstring& _str, uint64_t& _result, size_t* _idx = nullptr, int _base = 0);

	bool stoull(const std::string& _str, uint64_t& _result, size_t* _idx = nullptr, int _base = 0);

	void replace(std::string& _str, const std::string& _old, const std::string& _new);

	std::vector<std::string> split(const std::string& _value, const char _deliminator, std::function<bool(std::string& _item)> _filter = nullptr);

	void mergeCurrentEnviromentStrings(std::unique_ptr<wchar_t[]>& _envW, const std::wstring& _enviromentW);
}
