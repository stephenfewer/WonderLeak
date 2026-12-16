#include "pch.h"
//
#include "Util_Base.h"

namespace Util
{
	std::wstring string2wstring(const std::string& _str)
	{
		return string2wstring(_str.c_str(), _str.size());
	}

	std::wstring string2wstring(const char* _str, size_t _sz)
	{
		if (_str == nullptr) {
			return L"";
		}

		if (_sz == 0)
		{
			_sz = strlen(_str);
			if (_sz == 0) {
				return L"";
			}
		}

		if (_sz > INT_MAX) {
			return L"";
		}

		auto required_count = MultiByteToWideChar(
			CP_UTF8,
			0,
			_str,
			(int)_sz, // Note: size in bytes.
			nullptr,
			0
		);

		if (required_count == 0) {
			return L"";
		}

		std::wstring resultW(required_count, L'\0');

		if (MultiByteToWideChar(
			CP_UTF8,
			0,
			_str,
			(int)_sz, // Note: size in bytes.
			&resultW[0],
			required_count // Note: size in characters.
		) == 0) {
			return L"";
		}

		return resultW;
	}

	std::string wstring2string(const std::wstring& _wstr)
	{
		return wstring2string(_wstr.c_str(), _wstr.size());
	}

	std::string wstring2string(const wchar_t* _wstr, size_t _sz)
	{
		if (_wstr == nullptr) {
			return "";
		}

		if (_sz == 0)
		{
			_sz = wcslen(_wstr);
			if (_sz == 0) {
				return "";
			}
		}

		if (_sz > INT_MAX) {
			return "";
		}

		auto required_count = WideCharToMultiByte(
			CP_UTF8,
			0,
			_wstr,
			(int)_sz, // Note: size in characters.
			nullptr,
			0,
			nullptr,
			nullptr
		);

		if (required_count == 0) {
			return "";
		}

		std::string result(required_count, '\0');

		if (WideCharToMultiByte(
			CP_UTF8,
			0,
			_wstr,
			(int)_sz, // Note: size in characters.
			&result[0],
			required_count, // Note: size in bytes.
			nullptr,
			nullptr
		) == 0) {
			return "";
		}

		return result;
	}

	bool endsWithLower(const std::string& _haystack, const std::string& _needle)
	{
		return !_needle.empty() &&
			_needle.size() <= _haystack.size() &&
			std::equal(_needle.rbegin(), _needle.rend(), _haystack.rbegin(), equalIgnoreCase);
	}

	bool getModulePath(HMODULE _module_handle, std::string& _path)
	{
		if (_module_handle != NULL)
		{
			size_t buffer_sz = MAX_PATH;

			while (true)
			{
				auto buffer = std::make_unique<wchar_t[]>(buffer_sz);

				// Note: this is in kernel32 on Win7/2008 and above, below (XP/2003/Vista) it is in psapi.dll
				auto sz = GetModuleFileNameW(_module_handle, buffer.get(), (DWORD)buffer_sz);
				if (sz == 0) {
					break;
				}

				// Success need not clear a previous ERROR_INSUFFICIENT_BUFFER.
				if (sz < buffer_sz)
				{
					_path = Util::wstring2string(buffer.get(), sz);

					return !_path.empty();
				}

				buffer_sz *= 2;
			}
		}

		return false;
	}
}
