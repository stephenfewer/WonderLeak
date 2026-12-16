#pragma once

#if defined(WONDERLEAK_CORE)

#include "../Common/Util.h"

class Symbols;
class Snapshot;

namespace nlohmann
{
	//
	// std::wstring
	//
	template <>
	struct adl_serializer<std::wstring>
	{
		static void to_json(json& j, const std::wstring& t)
		{
			// We only want to to use std::string, so assert if we get here.
			DEBUGBREAK_ASSERT(0);

			j = Util::wstring2string(t);
		}

		static void from_json(const json& j, std::wstring& t)
		{
			// We only want to to use std::string, so assert if we get here.
			DEBUGBREAK_ASSERT(0);

			if (!j.is_null()) {
				t = Util::string2wstring(j.get<std::string>());
			}
		}
	};

	//
	// std::shared_ptr<Snapshot>
	//
	template <>
	struct adl_serializer<std::shared_ptr<Snapshot>>
	{
		static void to_json(json& j, const std::shared_ptr<Snapshot>& t);

		static void from_json(const json& j, std::shared_ptr<Snapshot>& t);
	};

	//
	// std::shared_ptr<Symbols>
	//
	template <>
	struct adl_serializer<std::shared_ptr<Symbols>>
	{
		static void to_json(json& j, const std::shared_ptr<Symbols>& t);

		static void from_json(const json& j, std::shared_ptr<Symbols>& t);
	};
}

#endif