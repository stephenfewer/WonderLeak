#pragma once

#include "../Common/trace_common.h"
#include "SnapshotFilter.h"
#include "../Common/Util.h"

#define INVALID_LEAKGROUP_ID			0
#define INVALID_SNAPSHOT_INDEX			0

#define LABEL_DISABLED_CELL				"--"

class Session;
class ModuleInfo;

typedef struct _SnapshotMemoryLeak : public WonderLeakMemoryLeak
{
	typedef struct _SymbolHint
	{
		bt_ptr_t value;

		const std::string* hint;

		_SymbolHint(void) : value(0), hint(nullptr) {}

		_SymbolHint(const _SymbolHint& _other) = default; // default copy constructor

		_SymbolHint& operator=(const _SymbolHint& _other) = default; // default copy operator

		_SymbolHint(_SymbolHint&& _other) = default; // default move constructor

		_SymbolHint& operator=(_SymbolHint&& _other) = default; // default move operator

		bool operator==(const _SymbolHint& _other) const
		{
			if (this->value != _other.value) { return false; }

			if ((this->hint == nullptr) != (_other.hint == nullptr)) { return false; }

			if (this->hint != nullptr && _other.hint != nullptr) {
				if (this->hint->compare(*_other.hint) != 0) { return false; }
			}

			return true;
		}

		bool operator!=(const _SymbolHint& _other) const
		{
			return !this->operator==(_other);
		}

		void reset(void)
		{
			this->value = 0;
			this->hint = nullptr;
		}

	} SymbolHint;
	
	SymbolHint symbol_hint_usercode;

	SymbolHint symbol_hint_externalcode;

	_SnapshotMemoryLeak(void) : WonderLeakMemoryLeak() { }

	explicit _SnapshotMemoryLeak(const WonderLeakMemoryLeak& _leak) : WonderLeakMemoryLeak(_leak), symbol_hint_usercode(), symbol_hint_externalcode() { }

	_SnapshotMemoryLeak(const _SnapshotMemoryLeak& _other) = default; // default copy constructor

	_SnapshotMemoryLeak& operator=(const _SnapshotMemoryLeak& _other) = default; // default copy operator

	_SnapshotMemoryLeak(_SnapshotMemoryLeak&& _other) = default; // default move constructor

	_SnapshotMemoryLeak& operator=(_SnapshotMemoryLeak&& _other) = default; // default move operator

	bool operator==(const _SnapshotMemoryLeak& _other) const
	{
		if (WonderLeakMemoryLeak::operator!=(_other)) { return false; }

		if (this->symbol_hint_usercode != _other.symbol_hint_usercode) { return false; }

		if (this->symbol_hint_externalcode != _other.symbol_hint_externalcode) { return false; }

		return true;
	}

	bool operator!=(const _SnapshotMemoryLeak& _other) const
	{
		return !this->operator==(_other);
	}

#if defined(WONDERLEAK_CORE)
	// Note: We dont save symbol_hint_usercode or symbol_hint_externalcode as we gen these via build()
	NLOHMANN_DEFINE_TYPE_BASE_INTRUSIVE2(_SnapshotMemoryLeak, WonderLeakMemoryLeak);
#endif

} SnapshotMemoryLeak;

class Snapshot
{
public:

	Snapshot(void);

	Snapshot(Session* _session, uint64_t _timestamp);

	Snapshot(const Snapshot& _other) = default; // default copy constructor

	Snapshot& operator=(const Snapshot& _other) = default; // default copy operator

	Snapshot(Snapshot&& _other) = default; // default move constructor

	Snapshot& operator=(Snapshot&& _other) = default; // default move operator

	bool operator==(const Snapshot& _other) const;

	bool operator!=(const Snapshot& _other) const;

	size_t getSessionIndex(void);

	uint64_t getSnapshotTimestamp(void);

	bool isCompared(void);

	std::string getSnapshotName(void);

	void setSnapshotName(std::string _name);

	bool sortMemoryLeakGroupsVector(AllocationColumnID _column, bool _asscend, bool _force = false);

	bool filterMemoryLeakGroupsVector(AllocationColumnID _group_by, const SnapshotFilter& _filter, bool _force = false);

	void rebuildMemoryLeakGroupNames(void);

	void build(void);

	std::string getLeakValueString(const SnapshotMemoryLeak& _leak, AllocationColumnID _id);

	AllocationColumnID getGroupBy(void);

	AllocationColumnID getSortBy(void);

	SnapshotFilter getFilter(void);

	size_t getLeakCount(void);

	void forLeaks(const std::function<bool(const SnapshotMemoryLeak&)>& _callback);

	void forLeaksParallel(const std::function<void(const SnapshotMemoryLeak&)>& _callback);

private:

	void forLeakValueStrings(const SnapshotMemoryLeak& _leak, AllocationColumnID _id, const std::function<bool(const std::string&)>& _callback);

	typedef struct _SnapshotMemoryLeakGroup
	{
		SnapshotMemoryLeak leak;

		std::string title;

		uint64_t group_sz;

		uint64_t id;

		_SnapshotMemoryLeakGroup(void) : group_sz(0), id(0) { }

		bool operator==(const _SnapshotMemoryLeakGroup& _other) const
		{
			if (this->leak != _other.leak) { return false; }

			if (this->title != _other.title) { return false; }

			if (this->group_sz != _other.group_sz) { return false; }

			if (this->id != _other.id) { return false; }

			return true;
		}

		bool operator!=(const _SnapshotMemoryLeakGroup& _other) const
		{
			return !this->operator==(_other);
		}

#if defined(WONDERLEAK_CORE)
		NLOHMANN_DEFINE_TYPE_INTRUSIVE(_SnapshotMemoryLeakGroup, leak, title, group_sz, id);
#endif

	} SnapshotMemoryLeakGroup;

	static bool getLeakValue(const SnapshotMemoryLeak& _leak, AllocationColumnID _id, uint64_t& _value);

	friend Session;

	Session* session; // Note: We dont own this raw pointer, the Session own us.

	size_t session_index;

	uint64_t timestamp;

	std::string name;

	std::unordered_map<decltype(TRACE_METADATA::hash), std::list<SnapshotMemoryLeak>, BacktraceMapHash, BacktraceMapEqual> memoryleak_map;

	std::vector<std::pair<SnapshotMemoryLeakGroup, std::vector<const SnapshotMemoryLeak*>>> memoryleakgroups_vec; // Note: the raw SnapshotMemoryLeak* is owned by this->memoryleak_map.

	AllocationColumnID group_by;

	AllocationColumnID sort_by;

	bool sort_asscend;

	bool compared;

	SnapshotFilter filter;

#if defined(WONDERLEAK_CORE)
	// Note: We dont serialize session and the Session::load will patch it after deserialization.
	// Note: We dont serialize session_index as the Session will patch this after loading/genning the Snapshot.
	// Note: We dont serialize memoryleakgroups_vec as we will build it again via filterMemoryLeakGroupsVector
	NLOHMANN_DEFINE_TYPE_INTRUSIVE(Snapshot, timestamp, name, memoryleak_map, group_by, sort_by, sort_asscend, compared, filter);
#endif

public:

	decltype(Snapshot::memoryleakgroups_vec)& getMemoryLeakGroupsVector(void);
};
