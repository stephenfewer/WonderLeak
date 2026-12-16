#pragma once

#include <cstddef>
#include <string>

namespace BorlandDemangle
{
	struct Limits
	{
		size_t max_input = 4096;
		size_t max_output = 8192;
		size_t max_depth = 64;
		size_t max_parameters = 256;
	};

	// Demangle classic Borland/CodeGear names beginning with '@'. Returns false
	// for plain, unsupported, truncated, or limit-exceeding input.
	bool demangle(const std::string& _mangled, std::string& _result, const Limits& _limits = Limits());
}
