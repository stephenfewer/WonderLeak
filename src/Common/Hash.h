#pragma once

#define FNV_32_PRIME							((uint32_t)0x01000193)

#define FNV_HASH_32( seed, value )				(( (uint32_t)(seed) ^ (uint32_t)(value) ) * FNV_32_PRIME )

#define FNV_64_PRIME							((uint64_t)0x100000001B3ULL)

#define FNV_HASH_64( seed, value )				(( (uint64_t)(seed) ^ (uint64_t)(value) ) * FNV_64_PRIME )

namespace Hash
{
	uint64_t hash64(const std::string& _text);

	uint32_t hash32(const std::wstring& _text, uint32_t _seed);

	uint64_t rand64(void);
}