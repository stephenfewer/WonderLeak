#include "pch.h"
#include "Hash.h"

volatile uint64_t rand_idx = 0;

namespace Hash
{
	uint64_t hash64(const std::string& _text)
	{
		uint64_t hash = 0;

		for (auto& c : _text) {
			hash = FNV_HASH_64(hash, c);
		}

		return hash;
	}

	uint32_t hash32(const std::wstring& _text, uint32_t _seed)
	{
		uint32_t hash = _seed;

		// Hash by byte rather than wchar_t to preserve the existing hash format.

		for (auto& c : _text) 
		{
			hash = FNV_HASH_32(hash, (c & 0xFF));
			hash = FNV_HASH_32(hash, ((c >> 8) & 0xFF));
		}

		return hash;
	}

	uint64_t rand64(void)
	{
		FILETIME ft = { 0 };

		GetSystemTimeAsFileTime(&ft);

		auto hash = FNV_HASH_64(__security_cookie, &rand64);

		hash = FNV_HASH_64(hash, ft.dwHighDateTime);

		hash = FNV_HASH_64(hash, GetTickCount64());

		hash = FNV_HASH_64(hash, ft.dwLowDateTime);

		hash = FNV_HASH_64(hash, InterlockedIncrement(&rand_idx));

		return hash;
	}
}
