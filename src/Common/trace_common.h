#pragma once

#define BACKTRACE_HASH_NONE				0

#define LEAK_METADATA_COOKIE_BEGIN		0x41CAFE41
// On Win7 we see ntdll!RtlpAllocateListLookup set the byte at -1 of an allocation from RtlAllocateHeap to 0x01.
// we work around this by having the low byte of LEAK_METADATA_COOKIE_END be 0x01. This does not happen on Win10.
#define LEAK_METADATA_COOKIE_END		0x01CAFE41 

#define LEAK_FLAGS_NONE					0
#define LEAK_FLAGS_FREED				(1 << 0)
#define LEAK_FLAGS_REALLOCATED			(1 << 1)
#define LEAK_FLAGS_IGNORE_VIA_API		(1 << 2)
#define LEAK_FLAGS_IGNORE_VIA_SRC		(1 << 3)
#define LEAK_FLAGS_COMPARETO_ADDED		(1 << 4)
#define LEAK_FLAGS_COMPARETO_REMOVED	(1 << 5)
#define LEAK_FLAGS_COMPARETO_EQUAL		(1 << 6)
#define LEAK_FLAGS_NOSOURCE				(1 << 7)
// Note: update SnapshotFilter::LeakFlagNames (SnapshotFilter.cpp) for any new flags we add above.

#define BACKTRACE_FLAGS_NONE			0
#define BACKTRACE_FLAGS_EXTERNAL		(1 << 0)
#define BACKTRACE_FLAGS_IGNORE			(1 << 1)

#pragma pack(push, 1)
typedef struct _TRACE_METADATA
{
	uint32_t cookie_begin;

	uint32_t flags;

	uint64_t aid;

	uint32_t tid;

	uint32_t hash;

	uint32_t unused;

	uint32_t cookie_end;

} TRACE_METADATA;
#pragma pack(pop)

static_assert(sizeof(TRACE_METADATA) % 16 == 0, "TRACE_METADATA must be 16 byte aligned");

typedef uint64_t bt_ptr_t;

typedef struct _TRACE_BACKTRACE
{
#if defined(WONDERLEAK_HOOK)
	volatile
#endif
	uint32_t refs;

	uint16_t count;

	uint16_t flags;

#pragma warning( suppress : 4200 )
	bt_ptr_t backtrace[]; // we use uint64_t for both x86 and x64 as we send across ipc from target to core which may be 64 and target may be 32.

#if defined(WONDERLEAK_CORE)

	bool operator==(const _TRACE_BACKTRACE& _other) const
	{
		if (this->refs != _other.refs) { return false; }

		if (this->count != _other.count) { return false; }

		if (this->flags != _other.flags) { return false; }

		for (size_t i = 0; i < this->count; i++) {
			if (this->backtrace[i] != _other.backtrace[i]) { return false; }
		}

		return true;
	}

	bool operator!=(const _TRACE_BACKTRACE& _other) const
	{
		return !this->operator==(_other);
	}

	static void to_json(nlohmann::json& j, const struct _TRACE_BACKTRACE& obj)
	{
		j["refs"] = obj.refs;
		j["count"] = obj.count;
		j["flags"] = obj.flags;

		auto backtrace = nlohmann::json::array();

		for (size_t i = 0; i < obj.count; i++) {
			backtrace.emplace_back(obj.backtrace[i]);
		}

		j["backtrace"] = backtrace;
	}

	static void from_json(const nlohmann::json& j, struct _TRACE_BACKTRACE& obj)
	{
		j.at("refs").get_to(obj.refs);
		j.at("count").get_to(obj.count);
		j.at("flags").get_to(obj.flags);

		size_t i = 0;

		for (auto& element : j["backtrace"])
		{
			if (i >= obj.count)
			{
				DEBUGBREAK_ASSERT(0);
				break;
			}

			obj.backtrace[i++] = element;
		}
	}
#endif

} TRACE_BACKTRACE;

#define IS_TRACE_BACKTRACE(P)			(((P)->cookie_begin == LEAK_METADATA_COOKIE_BEGIN) && ((P)->cookie_end == LEAK_METADATA_COOKIE_END))

#define IS_TRACE_CORRUPTED(P)			((((P)->cookie_begin == LEAK_METADATA_COOKIE_BEGIN) && ((P)->cookie_end != LEAK_METADATA_COOKIE_END)) || (((P)->cookie_begin != LEAK_METADATA_COOKIE_BEGIN) && ((P)->cookie_end == LEAK_METADATA_COOKIE_END)))

// Note: use offsetof(TRACE_BACKTRACE, backtrace) instead of sizeof(TRACE_BACKTRACE) to account for alignment.
#define TRACE_BACKTRACE_SZ(C)			(offsetof(TRACE_BACKTRACE, backtrace) + (sizeof(bt_ptr_t) * (C)))

#define PTR2TRACE(P)					((TRACE_METADATA*)(((uint8_t*)(P)) - sizeof(TRACE_METADATA)))
#define TRACE2PTR(T)					((void*)((uint8_t*)(T) + sizeof(TRACE_METADATA)))

#pragma pack(push, 1)
typedef struct _TRACE_BACKTRACE_INFO
{
	uint32_t count;

	uint32_t hash;

} TRACE_BACKTRACE_INFO;
#pragma pack(pop)

struct BacktraceMapHash
{
	std::size_t operator()(const uint32_t& _key) const {
		return _key;
	}
};

struct BacktraceMapEqual
{
	bool operator()(const uint32_t& _lhs, const uint32_t& _rhs) const {
		return _lhs == _rhs;
	}
};

#if defined(WONDERLEAK_HOOK)
#include <concurrent_unordered_map.h>
typedef concurrency::concurrent_unordered_map<decltype(TRACE_METADATA::hash), TRACE_BACKTRACE*, BacktraceMapHash, BacktraceMapEqual> BacktraceMap;
#else
typedef std::unordered_map<decltype(TRACE_METADATA::hash), TRACE_BACKTRACE*, BacktraceMapHash, BacktraceMapEqual> BacktraceMap;
#endif

void trace_clear_map(BacktraceMap& _bt_map);

// Return the matching trace, or leave _hash at the first free nonzero key.
TRACE_BACKTRACE* trace_find_stack(const BacktraceMap& _map, uint32_t& _hash, const bt_ptr_t* _frames, size_t _count);

#if defined(WONDERLEAK_CORE)
namespace nlohmann
{
	template <>
	struct adl_serializer<BacktraceMap>
	{
		static void to_json(json& j, const BacktraceMap& t)
		{
			auto arr = json::array();

			for (auto& pair : t)
			{
				auto arr2 = json::array();

				arr2.emplace_back(pair.first);

				arr2.emplace_back(json::object());

				TRACE_BACKTRACE::to_json(arr2.back(), *pair.second);

				arr.emplace_back(arr2);
			}

			j = arr;
		}

		static void from_json(const json& j, BacktraceMap& t)
		{
			if (!j.is_array())
			{
				DEBUGBREAK_ASSERT(0);
				throw json::type_error::create(500, "unexpected input", &j);
			}

			for (auto& item : j)
			{
				if (item.size() != 2)
				{
					DEBUGBREAK_ASSERT(0);
					throw json::type_error::create(
						501,
						"unexpected input",
						&item
					);
				}

				decltype(TRACE_METADATA::hash) key = 0;

				item.at(0).get_to(key);

				auto& v = item.at(1);

				decltype(TRACE_BACKTRACE::count) count = 0;

				v.at("count").get_to(count);
				auto& serialized_backtrace = v.at("backtrace");
				if (count == 0 ||
					count > LEAK_BACKTRACE_MAX ||
					!serialized_backtrace.is_array() ||
					serialized_backtrace.size() != count)
				{
					throw json::type_error::create(
						502,
						"invalid backtrace",
						&serialized_backtrace
					);
				}

				auto allocation = std::unique_ptr<
					TRACE_BACKTRACE,
					decltype(&free)
				>(
					static_cast<TRACE_BACKTRACE*>(
						malloc(TRACE_BACKTRACE_SZ((size_t)count))
					),
					&free
				);
				if (allocation == nullptr) {
					throw std::bad_alloc();
				}

				TRACE_BACKTRACE::from_json(v, *allocation);

				auto res = t.try_emplace(key, allocation.get());
				if (!res.second)
				{
					throw json::type_error::create(
						503,
						"duplicate backtrace",
						&item
					);
				}
				allocation.release();
			}
		}
	};
};
#endif
