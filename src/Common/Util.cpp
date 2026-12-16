#include "pch.h"
//
#include "Util.h"

namespace Util
{
	std::string quoteArgument(const std::string& _argument)
	{
		// In the Windows CRT, backslashes are special only before a quote,
		// including the closing quote that we add around each argument.
		std::string result = "\"";
		size_t backslashes = 0;
		for (char c : _argument)
		{
			if (c == '\\')
			{
				++backslashes;
				continue;
			}

			result.append(c == '"' ? backslashes * 2 + 1 : backslashes, '\\');
			result += c;
			backslashes = 0;
		}

		result.append(backslashes * 2, '\\');
		result += '"';
		return result;
	}

	std::string string_format(const char* _format, ...)
	{
		if (_format == nullptr)
		{
			DEBUGBREAK_ASSERT(0);

			return "";
		}

		va_list args1;

		va_start(args1, _format);

		va_list args2;

		va_copy(args2, args1);

		auto sz = _vscprintf(_format, args1);

		va_end(args1);

		if (sz <= 0)
		{
			va_end(args2);

			return "";
		}

		// allocate an extra character for a null terminator which vsnprintf will want to write.
		std::string result(sz + 1, '\0');

		vsnprintf_s(&result[0], result.size(), _TRUNCATE, _format, args2);

		va_end(args2);

		// resize to loose the null terminator character which is not required.
		result.resize(sz);

		return result;
	}

	std::wstring wstring_format(const wchar_t* _format, ...)
	{
		if (_format == nullptr)
		{
			DEBUGBREAK_ASSERT(0);

			return L"";
		}

		va_list args1;

		va_start(args1, _format);

		va_list args2;

		va_copy(args2, args1);

		auto sz = _vscwprintf(_format, args1);

		va_end(args1);

		if (sz <= 0)
		{
			va_end(args2);

			return L"";
		}

		// allocate an extra character for a null terminator which _vsnwprintf_s will want to write.
		std::wstring result(sz + 1, '\0');

		_vsnwprintf_s(&result[0], result.size(), _TRUNCATE, _format, args2);

		va_end(args2);

		// resize to loose the null terminator character which is not required.
		result.resize(sz);

		return result;
	}

	std::string sz2string(uint64_t _sz, bool _bytes)
	{
		std::string result;

		if (_bytes)
		{
			if (_sz >= 1024) {
				result = Util::sz2string(_sz, false) + " (";
			}

			result += Util::string_format("%" PRIu64 " byte%s", _sz, _sz == 1 ? "" : "s");

			if (_sz >= 1024) {
				result += ")";
			}
		}
		else
		{
			if (_sz >= 1099511627776) {
				result = Util::string_format("%.2f TB", static_cast<double>(_sz) / 1099511627776);
			}
			else if (_sz >= 1073741824) {
				result = Util::string_format("%.2f GB", static_cast<double>(_sz) / 1073741824);
			}
			else if (_sz >= 1048576) {
				result = Util::string_format("%.2f MB", static_cast<double>(_sz) / 1048576);
			}
			else if (_sz >= 1024) {
				result = Util::string_format("%.2f KB", static_cast<double>(_sz) / 1024);
			}
		}

		return result;
	}

	bool startsWithLower(const std::string& _haystack, const std::string& _needle)
	{
		return !_needle.empty() &&
			_needle.size() <= _haystack.size() &&
			std::equal(_needle.begin(), _needle.end(), _haystack.begin(), equalIgnoreCase);
	}

	bool compareIgnoreCase(const std::string& _lhs, const std::string& _rhs)
	{
		return _lhs.size() == _rhs.size() &&
			std::equal(_lhs.begin(), _lhs.end(), _rhs.begin(), equalIgnoreCase);
	}

	bool compareIgnoreCase(const std::wstring& _lhs, const wchar_t* _rhs)
	{
		return _rhs != nullptr && _lhs.size() == wcslen(_rhs) &&
			std::equal(_lhs.begin(), _lhs.end(), _rhs, [](wchar_t lhs, wchar_t rhs) {
				return std::towlower(lhs) == std::towlower(rhs);
			});
	}

	uint64_t timestamp(void)
	{
		FILETIME ft = { 0 };

		GetSystemTimeAsFileTime(&ft);

		return ((uint64_t)ft.dwHighDateTime << 32) | ft.dwLowDateTime;
	}

	uint64_t unix2timestamp(uint32_t _timestamp)
	{
		uint64_t t = _timestamp;

		t *= 10000000;

		t += 116444736000000000i64;

		return t;
	}

	std::string timestamp2duration(uint64_t _timestamp_start, uint64_t _timestamp_finish)
	{
		// The wall clock can move backwards during profiling.
		auto seconds = (_timestamp_finish > _timestamp_start) ?
			(_timestamp_finish - _timestamp_start) / 10000000 : uint64_t{ 0 };

		auto minutes = seconds / 60;

		auto hours = minutes / 60;

		auto days = hours / 24;

		if (days > 0) {
			return Util::string_format("%" PRIu64 " days and %" PRIu64 " hours", days, hours % 24);
		}
		else if (hours > 0) {
			return Util::string_format("%" PRIu64 " hours and %" PRIu64 " minutes", hours, minutes % 60);
		}
		else if (minutes > 0) {
			return Util::string_format("%" PRIu64 " minutes and %" PRIu64 " seconds", minutes, seconds % 60);
		}

		return Util::string_format("%" PRIu64 " seconds", seconds);
	}

	std::string timestamp2date(uint64_t _timestamp)
	{
		static_assert(sizeof(LARGE_INTEGER) == sizeof(FILETIME), "we are overlaying a LARGE_INTEGER on a FILETIME");

		FILETIME ft = { 0 };

		ft.dwLowDateTime = _timestamp & 0xFFFFFFFF;
		ft.dwHighDateTime = (_timestamp >> 32) & 0xFFFFFFFF;

		SYSTEMTIME utc = { 0 };
		SYSTEMTIME local = { 0 };
		if (!FileTimeToSystemTime(&ft, &utc) ||
			!SystemTimeToTzSpecificLocalTime(nullptr, &utc, &local)) {
			return "Invalid timestamp";
		}

		static const char* months[] = { "Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec" };

		return Util::string_format("%d %s %d %02d:%02d:%02d:%03d", local.wDay, months[local.wMonth - 1], local.wYear, local.wHour, local.wMinute, local.wSecond, local.wMilliseconds);
	}

	float string2float(const std::string& _value)
	{
		std::istringstream iss(_value);

		float f;

		iss >> std::noskipws >> f;

		if (!iss.eof() || iss.fail()) {
			return std::numeric_limits<float>::quiet_NaN();
		}

		return f;
	}

	// https://stackoverflow.com/a/447307/14260
	bool isValidFloat(const std::string& _value)
	{
		std::istringstream iss(_value);

		float f;

		iss >> std::noskipws >> f; // noskipws considers leading whitespace invalid

		// Check the entire string was consumed and if either failbit or badbit is set
		return iss.eof() && !iss.fail();
	}

	bool openURL(const std::string& _url)
	{
		if (_url.find_first_of("\r\n") != std::string::npos ||
			(_url.rfind("http://", 0) != 0 &&
				_url.rfind("https://", 0) != 0)) {
			return false;
		}

		auto urlW = Util::string2wstring(_url);

		SHELLEXECUTEINFOW info = { 0 };

		info.cbSize = sizeof(SHELLEXECUTEINFO);
		info.fMask = 0;
		info.hwnd = NULL;
		info.lpVerb = L"open";
		info.lpFile = urlW.c_str();
		info.lpParameters = nullptr;
		info.lpDirectory = nullptr;
		info.nShow = SW_NORMAL;

		return (ShellExecuteExW(&info) != FALSE);
	}

	bool openFile(const std::string& _path)
	{
		if (!Util::isValidFile(_path)) {
			return false;
		}

		auto pathW = Util::string2wstring(_path);

		SHELLEXECUTEINFOW info = { 0 };

		info.cbSize = sizeof(SHELLEXECUTEINFO);
		info.fMask = 0;
		info.hwnd = NULL;
		info.lpVerb = L"open";
		info.lpFile = pathW.c_str();
		info.lpParameters = nullptr;
		info.lpDirectory = nullptr;
		info.nShow = SW_NORMAL;

		return (ShellExecuteExW(&info) != FALSE);
	}

	bool runCommand(const std::string& _cmd)
	{
		STARTUPINFO si = { 0 };

		PROCESS_INFORMATION pi = { 0 };

		si.cb = sizeof(si);
		auto cmdW = Util::string2wstring(_cmd);
		if (cmdW.empty()) {
			return false;
		}

		if (CreateProcessW(
			nullptr,
			cmdW.data(),
			nullptr,
			nullptr,
			FALSE,
			CREATE_UNICODE_ENVIRONMENT,
			nullptr,
			nullptr,
			&si,
			&pi
		) == FALSE) {
			return false;
		}

		CloseHandle(pi.hThread);

		CloseHandle(pi.hProcess);

		return true;
	}

	bool locateFile(const std::string& _path)
	{
		bool success = false;
		PIDLIST_ABSOLUTE item = nullptr;

		do
		{
			if (!isValidFile(_path)) {
				break;
			}

			// Windows XP/2003 (Shell32.lib)
			item = ILCreateFromPathW(Util::string2wstring(_path).c_str());
			if (item == nullptr) {
				break;
			}

			// Windows XP/2003 (Shell32.lib)
			if (FAILED(SHOpenFolderAndSelectItems(item, 0, NULL, 0))) {
				break;
			}

			success = true;

		} while (0);

		if (item != nullptr) {
			ILFree(item);
		}

		return success;
	}

	bool deleteFile(const std::string& _path)
	{
		return (DeleteFileW(Util::string2wstring(_path).c_str()) != FALSE);
	}

	bool isValidFile(const std::string& _path)
	{
		auto attrib = GetFileAttributesW(Util::string2wstring(_path).c_str());

		if ((attrib == INVALID_FILE_ATTRIBUTES) || ((attrib & FILE_ATTRIBUTE_DIRECTORY) == FILE_ATTRIBUTE_DIRECTORY)) {
			return false;
		}

		return true;
	}

	bool isValidDirectory(const std::string& _path)
	{
		auto attrib = GetFileAttributesW(Util::string2wstring(_path).c_str());

		if ((attrib == INVALID_FILE_ATTRIBUTES) || ((attrib & FILE_ATTRIBUTE_DIRECTORY) != FILE_ATTRIBUTE_DIRECTORY)) {
			return false;
		}

		return true;
	}

	bool createDirectory(const std::string& _path)
	{
		auto ret = SHCreateDirectoryExW(NULL, Util::string2wstring(_path).c_str(), nullptr);

		return ret == ERROR_SUCCESS ||
			((ret == ERROR_FILE_EXISTS || ret == ERROR_ALREADY_EXISTS) && isValidDirectory(_path));
	}

	bool resolveFilePath(std::string& _path)
	{
		bool success = false;

		do
		{
			auto pathW = Util::string2wstring(_path);

			auto sz = GetFullPathNameW(pathW.c_str(), 0, nullptr, nullptr);
			if (sz == 0) {
				break;
			}

			auto buffer = std::make_unique<wchar_t[]>(sz);

			// Note: the return value is size *not* including the null terminator.
			const auto length = GetFullPathNameW(pathW.c_str(), sz, buffer.get(), nullptr);
			if (length == 0 || length >= sz) {
				break;
			}

			_path = Util::wstring2string(buffer.get(), length);

			success = true;

		} while (0);

		return success;
	}

	bool getFilePath(HANDLE _file_handle, std::string& _path)
	{
		bool success = false;

		do
		{
			if (_file_handle == NULL) {
				break;
			}

			auto flags = FILE_NAME_NORMALIZED | VOLUME_NAME_DOS;

			// return value is size including the null terminator.
			auto sz = GetFinalPathNameByHandleW(_file_handle, nullptr, 0, flags);
			if (sz == 0)
			{
				flags &= ~VOLUME_NAME_DOS;

				// We can fail to get the DOS file path in some case, such as under the Windows Sandbox,
				// some module paths are:
				// \Device\vmsmb\VSMB-{dcc079ae-60ba-4d07-847c-3493609c0870}\os\Windows\System32\kernel32.dll
				// We can access these paths is we use \\.\vmsmb\ for the path.
				flags |= VOLUME_NAME_NT;

				sz = GetFinalPathNameByHandleW(_file_handle, nullptr, 0, flags);
				if (sz == 0) {
					break;
				}
			}

			auto buffer = std::make_unique<wchar_t[]>(sz);

			// Note: the return value is size *not* including the null terminator.
			const auto length = GetFinalPathNameByHandleW(_file_handle, buffer.get(), sz, flags);
			if (length == 0 || length >= sz) {
				break;
			}

			_path = Util::wstring2string(buffer.get(), length);

			// look for the win32 file namespace and remove it if we see it.
			// GetFinalPathNameByHandleW gives us paths like this.
			// https://docs.microsoft.com/en-us/windows/win32/fileio/naming-a-file
			if (_path.rfind("\\\\?\\UNC\\", 0) == 0) {
				_path = "\\\\" + _path.substr(8);
			}
			else if (_path.rfind("\\\\?\\", 0) == 0) {
				_path = _path.substr(4);
			}

			// change \Device\vmsmb\ paths to \\.\vmsmb\ so we can access them.
			if (((flags & VOLUME_NAME_NT) == VOLUME_NAME_NT) && (_path.rfind("\\Device\\") == 0))
			{
				_path = _path.substr(8);

				_path = std::string("\\\\.\\") + _path;
			}

			success = true;

		} while (0);

		return success;
	}

	bool getEnvironmentVariable(const wchar_t* _name, std::string& _value)
	{
		if (_name == nullptr) {
			return false;
		}

		size_t sz = GetEnvironmentVariableW(_name, nullptr, 0);
		if (sz == 0) {
			return false;
		}

		std::wstring valueW(sz, L'\0');

		if (GetEnvironmentVariableW(_name, &valueW[0], (DWORD)sz) != (sz - 1)) {
			return false;
		}

		valueW.resize(sz - 1);

		_value = Util::wstring2string(valueW);

		return true;
	}

	bool getSpecialDirectory(SpecialDirectories _dir, std::string& _result, const char* _addend_dir, const char* _addend_file, bool _create_dir)
	{
		bool success = false;
		wchar_t* pathW = nullptr;

		do
		{
			if (_dir == SpecialDirectories::sdApplication)
			{
				if (Util::getEnvironmentVariable(_T(WONDERLEAK_APPLICATION_PATH_ENV), _result))
				{
					success = true;
					break;
				}

				// Note: We should not use CommandLineToArgvW as it may contain only the EXE file, or a relative path
				if (!Util::getModulePath(GetModuleHandleW(NULL), _result)) {
					break;
				}

				auto pos = _result.find_last_of('\\');
				if (pos == std::string::npos) {
					break;
				}

				_result = _result.substr(0, pos);

				success = true;
				break;
			}
			else if (_dir == SpecialDirectories::sdCurrentDirectory)
			{
				const auto sz = GetCurrentDirectoryW(0, nullptr);
				if (sz == 0) {
					break;
				}

				auto bufferW = std::make_unique<wchar_t[]>(sz);

				const auto length = GetCurrentDirectoryW(sz, bufferW.get());
				if (length != 0 && length < sz)
				{
					_result = Util::wstring2string(bufferW.get(), length);

					success = true;
				}

				break;
			}

			auto folder_id = GUID_NULL;

			switch (_dir)
			{
			case SpecialDirectories::sdApplicationLocal:
				folder_id = FOLDERID_LocalAppData; // %LOCALAPPDATA% (%USERPROFILE%\AppData\Local)
				break;
			case SpecialDirectories::sdApplicationRoaming:
				folder_id = FOLDERID_RoamingAppData; // %LOCALAPPDATA% (%USERPROFILE%\AppData\Roaming)
				break;
			case SpecialDirectories::sdApplicationDocuments:
				folder_id = FOLDERID_Documents; // %USERPROFILE%\Documents
				break;
			case SpecialDirectories::sdWindows:
				folder_id = FOLDERID_Windows; // %windir%
				break;
			case SpecialDirectories::sdDownloads:
				folder_id = FOLDERID_Downloads; // %USERPROFILE%\Downloads
				break;
			case SpecialDirectories::sdProgramsLocal:
				folder_id = FOLDERID_UserProgramFiles; // %LOCALAPPDATA%\Programs
				break;
			case SpecialDirectories::sdProgramData:
				folder_id = FOLDERID_ProgramData; // %SystemDrive%\ProgramData (%ALLUSERSPROFILE%\Application Data)
				break;
			case SpecialDirectories::sdProgramFiles:
				folder_id = FOLDERID_ProgramFiles; // %SystemDrive%\Program Files
				break;
			case SpecialDirectories::sdProgramFilesX86:
				folder_id = FOLDERID_ProgramFilesX86; // %SystemDrive%\Program Files (x86) (or %SystemDrive%\Program Files on x86)
				break;
			default:
				DEBUGBREAK_ASSERT(0);
				break;
			}

			if (IsEqualGUID(folder_id, GUID_NULL)) {
				break;
			}

			if (FAILED(SHGetKnownFolderPath(folder_id, KF_FLAG_DEFAULT, NULL, &pathW))) {
				break;
			}

			if (pathW == nullptr) {
				break;
			}

			_result = Util::wstring2string(pathW);

			success = true;

		} while (0);

		if (pathW != nullptr) {
			CoTaskMemFree(pathW);
		}

		if (success)
		{
			if (_addend_dir != nullptr) {
				_result = Util::string_format("%s\\%s", _result.c_str(), _addend_dir);
			}

			if (_create_dir) {
				success = Util::createDirectory(_result);
			}

			if (success == true && _addend_file != nullptr) {
				_result = Util::string_format("%s\\%s", _result.c_str(), _addend_file);
			}
		}

		return success;
	}

	bool getFileLastWriteTime(const std::string& _path, uint64_t& _timestamp)
	{
		WIN32_FILE_ATTRIBUTE_DATA file_info = { 0 };

		if (GetFileAttributesExW(Util::string2wstring(_path).c_str(), GET_FILEEX_INFO_LEVELS::GetFileExInfoStandard, &file_info) == FALSE) {
			return false;
		}

		_timestamp = (static_cast<uint64_t>(file_info.ftLastWriteTime.dwHighDateTime) << 32) | file_info.ftLastWriteTime.dwLowDateTime;

		return true;
	}

	using FileHandle = std::unique_ptr<void, decltype(&CloseHandle)>;

	bool fileWrite(const std::string& _path, const uint8_t* _buffer, size_t _sz)
	{
		if (_buffer == nullptr || _sz == 0) {
			return false;
		}

		auto handle = CreateFileW(
			Util::string2wstring(_path).c_str(),
			GENERIC_WRITE,
			0,
			nullptr,
			CREATE_ALWAYS,
			FILE_ATTRIBUTE_NORMAL,
			NULL
		);
		if (handle == INVALID_HANDLE_VALUE) {
			return false;
		}
		FileHandle file(handle, CloseHandle);

		while (_sz != 0)
		{
			// WriteFile takes a DWORD even on x64.
			const auto chunk = static_cast<DWORD>((std::min)(_sz, size_t{ 16 * 1024 * 1024 }));
			DWORD written = 0;
			if (!WriteFile(file.get(), _buffer, chunk, &written, nullptr) || written == 0) {
				return false;
			}
			_buffer += written;
			_sz -= written;
		}
		return true;
	}

	bool fileWrite(const std::string& _path, const std::string& _buffer)
	{
		return fileWrite(_path, reinterpret_cast<const uint8_t*>(_buffer.data()), _buffer.size());
	}

	bool fileWrite(const std::string& _path, const std::vector<uint8_t>& _buffer)
	{
		return fileWrite(_path, _buffer.data(), _buffer.size());
	}

	bool fileMappedRead(const std::string& _path, std::function<bool(size_t, uint8_t*, uint64_t)> _callback)
	{
		if (!_callback || !Util::isValidFile(_path)) {
			return false;
		}

		auto handle = CreateFileW(
			Util::string2wstring(_path).c_str(),
			GENERIC_READ,
			FILE_SHARE_READ,
			nullptr,
			OPEN_EXISTING,
			FILE_ATTRIBUTE_NORMAL,
			NULL
		);
		if (handle == INVALID_HANDLE_VALUE) {
			return false;
		}
		FileHandle file(handle, CloseHandle);

		BY_HANDLE_FILE_INFORMATION info = { 0 };
		if (!GetFileInformationByHandle(file.get(), &info)) {
			return false;
		}

		const auto size = (static_cast<uint64_t>(info.nFileSizeHigh) << 32) | info.nFileSizeLow;
		if (size == 0 || size > SIZE_MAX) {
			return false;
		}

		// The parser may throw. Release the view before closing the mapping
		// and file handles on every exit path.
		FileHandle mapping(
			CreateFileMappingW(file.get(), nullptr, PAGE_READONLY, 0, 0, nullptr),
			CloseHandle
		);
		if (!mapping) {
			return false;
		}

		const auto file_sz = static_cast<size_t>(size);
		std::unique_ptr<void, decltype(&UnmapViewOfFile)> view(
			MapViewOfFile(mapping.get(), FILE_MAP_READ, 0, 0, file_sz),
			UnmapViewOfFile
		);
		if (!view) {
			return false;
		}

		const auto write_time = (static_cast<uint64_t>(info.ftLastWriteTime.dwHighDateTime) << 32) |
			info.ftLastWriteTime.dwLowDateTime;
		return _callback(file_sz, static_cast<uint8_t*>(view.get()), write_time);
	}

	static constexpr size_t bom2_sz = 2;

	static constexpr size_t bom3_sz = 3;

	bool writeTextFile(const std::string& _path, const std::string& _file_buffer, EncodingType _file_encoding)
	{
		bool success = false;

		do
		{
			if (_path.empty()) {
				break;
			}

			switch (_file_encoding)
			{
			case EncodingType::utf8:
			{
				success = Util::fileWrite(_path, _file_buffer);
				break;
			}
			case EncodingType::utf8_bom3:
			{
				auto sz = bom3_sz + (_file_buffer.size() * sizeof(char));

				auto buffer = std::make_unique<uint8_t[]>(sz);

				memcpy(buffer.get(), "\xEF\xBB\xBF", bom3_sz);

				memcpy(buffer.get() + bom3_sz, &_file_buffer[0], sz - bom3_sz);

				success = Util::fileWrite(_path, buffer.get(), sz);
				break;
			}
			case EncodingType::utf16le_bom2:
			case EncodingType::utf16be_bom2:
			{
				auto file_bufferW = Util::string2wstring(_file_buffer);

				auto sz = bom2_sz + (file_bufferW.size() * sizeof(wchar_t));

				DEBUGBREAK_ASSERT((sz % sizeof(wchar_t)) == 0);

				auto buffer = std::make_unique<uint8_t[]>(sz);

				memcpy(buffer.get(), "\xFF\xFE", bom2_sz);

				memcpy(buffer.get() + bom2_sz, &file_bufferW[0], sz - bom2_sz);

				if (_file_encoding == EncodingType::utf16be_bom2)
				{
					for (size_t i = 0; (i + 1) < sz; i += bom2_sz)
					{
						auto tmp = buffer.get()[i + 0];

						buffer.get()[i + 0] = buffer.get()[i + 1];

						buffer.get()[i + 1] = tmp;
					}
				}

				success = Util::fileWrite(_path, buffer.get(), sz);
				break;
			}
			default:
				BREAK_ASSERT;
			}

		} while (0);

		return success;
	}

	bool readTextFile(const std::string& _path, std::string& _file_buffer, size_t* _file_sz, uint64_t* _file_writetime, EncodingType* _file_encoding)
	{
		static constexpr size_t maximum_text_file_size =
			64ULL * 1024ULL * 1024ULL;

		return fileMappedRead(
			_path,
			[&_file_buffer, &_file_sz, &_file_writetime, &_file_encoding](size_t _sz, uint8_t* _data, uint64_t _writetime)->bool
			{
				_file_buffer.clear();

				if (_sz > maximum_text_file_size) {
					return false;
				}

				if (_file_sz != nullptr) {
					*_file_sz = _sz;
				}

				if (_file_writetime != nullptr) {
					*_file_writetime = _writetime;
				}

				// assume UTF8 with no BOM
				EncodingType encoding = EncodingType::utf8;

				if (_sz >= 4 &&
					_data[0] == 0xFF &&
					_data[1] == 0xFE &&
					_data[2] == 0x00 &&
					_data[3] == 0x00) {
					encoding = EncodingType::utf32le_bom4;
				}
				else if (_sz >= 4 &&
					_data[0] == 0x00 &&
					_data[1] == 0x00 &&
					_data[2] == 0xFE &&
					_data[3] == 0xFF) {
					encoding = EncodingType::utf32be_bom4;
				}
				else if (_sz >= 2 &&
					_data[0] == 0xFF &&
					_data[1] == 0xFE) {
					encoding = EncodingType::utf16le_bom2;
				}
				else if (_sz >= 2 &&
					_data[0] == 0xFE &&
					_data[1] == 0xFF) {
					encoding = EncodingType::utf16be_bom2;
				}
				else if (_sz >= 3 &&
					_data[0] == 0xEF &&
					_data[1] == 0xBB &&
					_data[2] == 0xBF)
				{
					encoding = EncodingType::utf8_bom3;
				}

				switch (encoding)
				{
				case EncodingType::utf8:
					_file_buffer = std::string((const char*)(_data), _sz);
					break;
				case EncodingType::utf8_bom3:
				{
					_file_buffer = std::string((const char*)(_data + bom3_sz), _sz - bom3_sz);
					break;
				}
				case EncodingType::utf16le_bom2:
				case EncodingType::utf16be_bom2:
				{
					auto tmp_data = _data;

					do
					{
						if ((_sz % sizeof(wchar_t)) != 0) {
							break;
						}

						if (encoding == EncodingType::utf16be_bom2)
						{
							tmp_data = (uint8_t*)malloc(_sz);
							if (tmp_data == nullptr) {
								break;
							}

							memcpy(tmp_data, _data, _sz);

							for (size_t i = 0; (i + 1) < _sz; i += bom2_sz)
							{
								tmp_data[i + 0] = _data[i + 1];
								tmp_data[i + 1] = _data[i + 0];
							}
						}

						auto required_sz = WideCharToMultiByte(
							CP_UTF8,
							0,
							(const wchar_t*)(tmp_data + bom2_sz),
							(int)((_sz - bom2_sz) / sizeof(wchar_t)),
							nullptr,
							0,
							nullptr,
							nullptr
						);

						if (required_sz == 0) {
							break;
						}

						std::string tmp_string(required_sz, '\x0');

						auto res = WideCharToMultiByte(
							CP_UTF8,
							0,
							(const wchar_t*)(tmp_data + bom2_sz),
							(int)((_sz - bom2_sz) / sizeof(wchar_t)),
							(char*)tmp_string.data(),
							(int)tmp_string.size(),
							nullptr,
							nullptr
						);

						if (res == 0) {
							break;
						}

						_file_buffer = std::move(tmp_string);

					} while (0);

					if ((tmp_data != _data) && (tmp_data != nullptr)) {
						free(tmp_data);
					}

					break;
				}
				default:
					BREAK_ASSERT;
				}

				if (_file_encoding != nullptr) {
					*_file_encoding = encoding;
				}

				return !_file_buffer.empty();
			}
		);
	}

	bool stob(const std::wstring& _str, bool& _result)
	{
		if (Util::compareIgnoreCase(_str, L"true"))
		{
			_result = true;
			return true;
		}
		else if (Util::compareIgnoreCase(_str, L"false"))
		{
			_result = false;
			return true;
		}
		else if (Util::compareIgnoreCase(_str, L"yes"))
		{
			_result = true;
			return true;
		}
		else if (Util::compareIgnoreCase(_str, L"no"))
		{
			_result = false;
			return true;
		}
		else if (Util::compareIgnoreCase(_str, L"1"))
		{
			_result = true;
			return true;
		}
		else if (Util::compareIgnoreCase(_str, L"0"))
		{
			_result = false;
			return true;
		}

		return false;
	}

	bool stoul(const std::wstring& _str, uint8_t& _result, size_t* _idx, int _base)
	{
		uint32_t value;

		if (!stoul(_str, value, _idx, _base)) {
			return false;
		}

		if (value > 0xFF) {
			return false;
		}

		_result = static_cast<uint8_t>(value);

		return true;
	}

	bool stoul(const std::wstring& _str, uint32_t& _result, size_t* _idx, int _base)
	{
		int& _Errno_ref = errno;
		const wchar_t* _Ptr = _str.c_str();
		wchar_t* _Eptr;
		_Errno_ref = 0;
		auto _Ans = _CSTD wcstoul(_Ptr, &_Eptr, _base);

		if (_Ptr == _Eptr) {
			return false;
		}

		if (_Errno_ref == ERANGE) {
			return false;
		}

		if (_idx != nullptr) {
			*_idx = static_cast<size_t>(_Eptr - _Ptr);
		}

		_result = _Ans;

		return true;
	}

	bool stoul(const std::string& _str, uint32_t& _result, size_t* _idx, int _base)
	{
		int& _Errno_ref = errno;
		const char* _Ptr = _str.c_str();
		char* _Eptr;
		_Errno_ref = 0;
		auto _Ans = _CSTD strtoul(_Ptr, &_Eptr, _base);

		if (_Ptr == _Eptr) {
			return false;
		}

		if (_Errno_ref == ERANGE) {
			return false;
		}

		if (_idx != nullptr) {
			*_idx = static_cast<size_t>(_Eptr - _Ptr);
		}

		_result = _Ans;

		return true;
	}

	bool stoull(const std::wstring& _str, uint64_t& _result, size_t* _idx, int _base)
	{
		int& _Errno_ref = errno;
		const wchar_t* _Ptr = _str.c_str();
		wchar_t* _Eptr;
		_Errno_ref = 0;
		auto _Ans = _CSTD wcstoull(_Ptr, &_Eptr, _base);

		if (_Ptr == _Eptr) {
			return false;
		}

		if (_Errno_ref == ERANGE) {
			return false;
		}

		if (_idx != nullptr) {
			*_idx = static_cast<size_t>(_Eptr - _Ptr);
		}

		_result = _Ans;

		return true;
	}

	bool stoull(const std::string& _str, uint64_t& _result, size_t* _idx, int _base)
	{
		int& _Errno_ref = errno;
		const char* _Ptr = _str.c_str();
		char* _Eptr;
		_Errno_ref = 0;
		auto _Ans = _CSTD strtoull(_Ptr, &_Eptr, _base);

		if (_Ptr == _Eptr) {
			return false;
		}

		if (_Errno_ref == ERANGE) {
			return false;
		}

		if (_idx != nullptr) {
			*_idx = static_cast<size_t>(_Eptr - _Ptr);
		}

		_result = _Ans;

		return true;
	}

	void replace(std::string& _str, const std::string& _old, const std::string& _new)
	{
		size_t pos = 0;

		while ((pos = _str.find(_old, pos)) != std::string::npos)
		{
			_str.replace(pos, _old.length(), _new);

			pos += _new.length();
		}
	}

	std::vector<std::string> split(const std::string& _value, const char _deliminator, std::function<bool(std::string& _item)> _filter)
	{
		std::vector<std::string> result;

		do
		{
			if (_value.empty()) {
				break;
			}

			size_t start = 0;

			auto end = _value.find(_deliminator);

			while (end != std::string::npos)
			{
				auto item = _value.substr(start, end - start);
				if (!item.empty())
				{
					if ((_filter == nullptr) || _filter(item)) {
						result.emplace_back(item);
					}
				}

				start = end + 1;
				end = _value.find(_deliminator, start);
			}

			auto item = _value.substr(start);
			if (!item.empty())
			{
				if ((_filter == nullptr) || _filter(item)) {
					result.emplace_back(item);
				}
			}

		} while (0);

		return result;
	}

	void mergeCurrentEnviromentStrings(std::unique_ptr<wchar_t[]>& _envW, const std::wstring& _enviromentW)
	{
		if (_enviromentW.empty()) {
			return;
		}

		// Windows compares complete variable names without regard to case. A
		// substring in a different name or a value must not suppress a variable.
		auto less = [](const std::wstring& left, const std::wstring& right) {
			return CompareStringOrdinal(left.c_str(), -1, right.c_str(), -1, TRUE) == CSTR_LESS_THAN;
		};
		std::map<std::wstring, std::wstring, decltype(less)> variables(less);
		auto insert = [&variables](const std::wstring& entry)
		{
			// Inherited drive directories have names like "=C:".
			auto equal = entry.find(L'=', 1);
			if (equal != std::wstring::npos) {
				variables.emplace(entry.substr(0, equal), entry);
			}
		};

		// Insert overrides first, preserving the first occurrence of each name.
		for (size_t start = 0; start < _enviromentW.size();)
		{
			auto end = _enviromentW.find(_T(ENVIROMENT_VARIABLE_DELIMINATOR), start);
			insert(_enviromentW.substr(start, end - start));
			if (end == std::wstring::npos) {
				break;
			}
			start = end + 1;
		}

		std::unique_ptr<wchar_t, decltype(&FreeEnvironmentStringsW)> current(
			GetEnvironmentStringsW(), FreeEnvironmentStringsW);
		if (current)
		{
			for (auto entry = current.get(); *entry; entry += wcslen(entry) + 1) {
				insert(entry);
			}
		}

		std::wstring block;
		for (const auto& variable : variables)
		{
			block += variable.second;
			block += L'\0';
		}

		// Terminate the list as well as its last entry.
		_envW = std::make_unique<wchar_t[]>(block.size() + 2);
		std::copy(block.begin(), block.end(), _envW.get());
	}
}
