#pragma once

#include <cctype>

template<typename T>
constexpr static T DEBUG_RELEASE(const T _debug, const T _release)
{
#ifdef _DEBUG
	return _debug;
#else
	return _release;
#endif
}

namespace Util
{
	std::wstring string2wstring(const std::string& _str);

	std::wstring string2wstring(const char* _str, size_t _sz = 0);

	std::string wstring2string(const std::wstring& _wstr);

	std::string wstring2string(const wchar_t* _wstr, size_t _sz = 0);

	// The CRT requires unsigned input for UTF-8 bytes above 0x7f.
	inline bool equalIgnoreCase(char _lhs, char _rhs)
	{
		return _lhs == _rhs ||
			std::tolower(static_cast<unsigned char>(_lhs)) == std::tolower(static_cast<unsigned char>(_rhs));
	}

	bool endsWithLower(const std::string& _haystack, const std::string& _needle);

	bool getModulePath(HMODULE _module_handle, std::string& _path);
}
