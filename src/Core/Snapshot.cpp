#include "../Common/pch.h"
//
#include "Snapshot.h"
#include "Session.h"
#include "Settings.h"
#include "../Common/Util.h"

namespace nlohmann
{
	void adl_serializer<class std::shared_ptr<class Snapshot>, void>::to_json(json& j, const std::shared_ptr<Snapshot>& t)
	{
		if (t == nullptr) {
			j = nullptr;
		}
		else {
			j = *t;
		}
	}

	void adl_serializer<class std::shared_ptr<class Snapshot>, void>::from_json(const json& j, std::shared_ptr<Snapshot>& t)
	{
		if (j.is_null()) {
			t = nullptr;
		}
		else {
			t = std::make_shared<Snapshot>(j.get<Snapshot>());
		}
	}
}

Snapshot::Snapshot(void)
{
	this->session = nullptr;
	this->session_index = INVALID_SNAPSHOT_INDEX;
	this->timestamp = 0;
	this->group_by = SnapshotFilter::DefaultGroupBy;
	this->sort_by = SnapshotFilter::DefaultSortBy;
	this->sort_asscend = SnapshotFilter::DefaultSortAsscend;
	this->filter = Settings::get().getCoreDefaultSnapshotFilter();
	this->compared = false;
}

Snapshot::Snapshot(Session* _session, uint64_t _timestamp)
{
	this->session = _session;
	this->session_index = INVALID_SNAPSHOT_INDEX;
	this->timestamp = _timestamp;
	this->group_by = SnapshotFilter::DefaultGroupBy;
	this->sort_by = SnapshotFilter::DefaultSortBy;
	this->sort_asscend = SnapshotFilter::DefaultSortAsscend;
	this->filter = Settings::get().getCoreDefaultSnapshotFilter();
	this->compared = false;

	this->setSnapshotName(Util::string_format("Snapshot %s", Util::timestamp2date(this->timestamp).c_str()));
}

// Note: we dont compare session or session_index.
bool Snapshot::operator==(const Snapshot& _other) const
{
	if (this->timestamp != _other.timestamp) { return false; }

	if (this->name != _other.name) { return false; }

	if (this->memoryleak_map != _other.memoryleak_map) { return false; }

	if (this->memoryleakgroups_vec.size() != _other.memoryleakgroups_vec.size()) {
		return false;
	}

	//std::vector<std::pair<SnapshotMemoryLeakGroup, std::vector<SnapshotMemoryLeak*>>> memoryleakgroups_vec;
	if (!std::equal(
		this->memoryleakgroups_vec.begin(),
		this->memoryleakgroups_vec.end(),
		_other.memoryleakgroups_vec.begin(),
		_other.memoryleakgroups_vec.end(),
		[](const auto& lhs, const auto& rhs)->bool
		{
			// SnapshotMemoryLeakGroup
			if (lhs.first != rhs.first) { return false; }

			//std::vector<SnapshotMemoryLeak*>
			if (lhs.second.size() != rhs.second.size()) { return false; }

			// while we expect the sorrt_by to be the same on both sodes, even if they
			// are sorted by the same thing (eg. size) the order may not be the exact same,
			// ie. two leaks with the same size may be in different order. The only way
			// we can ensure we compare exactly is to compare against the expected allocation id.
			for (const auto& lhs_leak : lhs.second)
			{
				const auto find_leak = [](const auto& _leaks, uint64_t _aid)->const SnapshotMemoryLeak*
				{
					for (const auto& leak : _leaks) {
						if (leak->aid == _aid) { return leak; }
					}

					return nullptr;
				};

				const auto rhs_leak = find_leak(rhs.second, lhs_leak->aid);

				if (rhs_leak == nullptr) { return false; }

				if (lhs_leak->operator!=(*rhs_leak)) { return false; }
			}

			return true;
		}
	)) {
		return false;
	}

	if (this->group_by != _other.group_by) { return false; }

	if (this->sort_by != _other.sort_by) { return false; }

	if (this->sort_asscend != _other.sort_asscend) { return false; }

	if (this->compared != _other.compared) { return false; }

	if (this->filter != _other.filter) { return false; }

	return true;
}

bool Snapshot::operator!=(const Snapshot& _other) const
{
	return !this->operator==(_other);
}

size_t Snapshot::getSessionIndex(void)
{
	return this->session_index;
}

uint64_t Snapshot::getSnapshotTimestamp(void)
{
	return this->timestamp;
}

bool Snapshot::isCompared(void)
{
	return this->compared;
}

std::string Snapshot::getSnapshotName(void)
{
	return this->name;
}

void Snapshot::setSnapshotName(std::string _name)
{
	if (this->name.compare(_name) == 0) {
		return;
	}

	this->name = std::move(_name);

	if (this->session != nullptr) {
		this->session->setDirty();
	}
}

decltype(Snapshot::memoryleakgroups_vec)& Snapshot::getMemoryLeakGroupsVector(void)
{
	return this->memoryleakgroups_vec;
}

AllocationColumnID Snapshot::getGroupBy(void)
{
	return this->group_by;
}

AllocationColumnID Snapshot::getSortBy(void)
{
	return this->sort_by;
}

SnapshotFilter Snapshot::getFilter(void)
{
	return this->filter;
}

std::string Snapshot::getLeakValueString(const SnapshotMemoryLeak& _leak, AllocationColumnID _id)
{
	switch (_id)
	{
	case AllocationColumnID::AllocationColumnID_Type:
		if (_leak.type >= WonderLeakLeakType::ltUserTypes)
		{
			if (this->session != nullptr) {
				return this->session->getLeakTypeName(_leak.type);
			}
			return WonderLeakLeakTypeNames[(size_t)WonderLeakLeakType::ltNone];
		}
		return WonderLeakLeakTypeNames[(size_t)_leak.type];
	case AllocationColumnID::AllocationColumnID_AllocationID:
		return Util::string_format("%" PRIu64, _leak.aid);
	case AllocationColumnID::AllocationColumnID_ThreadID:
		if (this->session != nullptr) {
			auto thread_name = this->session->getThreadName(_leak.tid);
			if (thread_name != nullptr) {
				return Util::string_format("%" PRIu32 " (%s)", _leak.tid, thread_name->c_str());
			}
		}
		return Util::string_format("%" PRIu32, _leak.tid);
	case AllocationColumnID::AllocationColumnID_Heap:
		return Util::string_format("0x%" PRIx64, _leak.heap);
	case AllocationColumnID::AllocationColumnID_AllocationValue:
		return Util::string_format("0x%" PRIx64, _leak.value);
	case AllocationColumnID::AllocationColumnID_Count:
		return "";
	case AllocationColumnID::AllocationColumnID_Size:
		return Util::string_format("%" PRIu64, _leak.sz);
	case AllocationColumnID::AllocationColumnID_BacktraceHash:
		return Util::string_format("0x%08" PRIx32, _leak.hash);
	case AllocationColumnID::AllocationColumnID_SymbolHintUserCode:
		if (_leak.symbol_hint_usercode.hint == nullptr) {
			break;
		}
		return *_leak.symbol_hint_usercode.hint;
	case AllocationColumnID::AllocationColumnID_SymbolHintExternalCode:
		if (_leak.symbol_hint_externalcode.hint == nullptr) {
			break;
		}
		return *_leak.symbol_hint_externalcode.hint;
	case AllocationColumnID::AllocationColumnID_Flags:
	{
		static_assert(LEAK_FLAGS_NONE == 0, "LEAK_FLAGS_NONE must be 0 for the below to work.");

		std::string txt;

		auto flags = _leak.flags;

		while (flags != LEAK_FLAGS_NONE)
		{
			DWORD idx = 0;

			if (_BitScanForward(&idx, flags) == FALSE) {
				BREAK_ASSERT;
			}

			flags &= ~(1 << idx);

			idx += 1;

			if (idx >= ARRAYSIZE(SnapshotFilter::LeakFlagNames)) {
				CONTINUE_ASSERT;
			}

			if (!txt.empty()) {
				txt += ", ";
			}

			txt += SnapshotFilter::LeakFlagNames[idx];
		}

		DEBUGBREAK_ASSERT((_leak.flags == LEAK_FLAGS_NONE) || !txt.empty());

		return txt;
	}
	default:
		DEBUGBREAK_ASSERT(0);
		break;
	}

	return "";
}

size_t Snapshot::getLeakCount(void)
{
	size_t count = 0;
	for (const auto& pair : this->memoryleak_map) {
		count += pair.second.size();
	}
	return count;
}

void Snapshot::forLeaks(const std::function<bool(const SnapshotMemoryLeak&)>& _callback)
{
	for (auto& pair : this->memoryleak_map)
	{
		for (auto& leak : pair.second)
		{
			if (!_callback(leak)) {
				return;
			}
		}
	}
}

void Snapshot::forLeaksParallel(const std::function<void(const SnapshotMemoryLeak&)>& _callback)
{
	for (auto& pair : this->memoryleak_map)
	{
		std::for_each(
			std::execution::par,
			pair.second.begin(),
			pair.second.end(),
			_callback
		);
	}
}

void Snapshot::forLeakValueStrings(const SnapshotMemoryLeak& _leak, AllocationColumnID _id, const std::function<bool(const std::string&)>& _callback)
{
	if (this->session == nullptr) {
		return;
	}

	auto bt = this->session->getBacktrace(_leak.hash);
	if (bt == nullptr) {
		return;
	}

	auto id = CallstackTableColumnID::CallstackTableColumnID_Hint;

	switch (_id)
	{
	case AllocationColumnID::AllocationColumnID_AnyBacktraceHint:
	case AllocationColumnID::AllocationColumnID_AllBacktraceHint:
		id = CallstackTableColumnID::CallstackTableColumnID_Hint;
		break;
	case AllocationColumnID::AllocationColumnID_AnyBacktraceModule:
	case AllocationColumnID::AllocationColumnID_AllBacktraceModule:
		id = CallstackTableColumnID::CallstackTableColumnID_Module;
		break;
	case AllocationColumnID::AllocationColumnID_AnyBacktraceSymbol:
	case AllocationColumnID::AllocationColumnID_AllBacktraceSymbol:
		id = CallstackTableColumnID::CallstackTableColumnID_Symbol;
		break;
	case AllocationColumnID::AllocationColumnID_AnyBacktraceSource:
	case AllocationColumnID::AllocationColumnID_AllBacktraceSource:
		id = CallstackTableColumnID::CallstackTableColumnID_Source;
		break;
	default:
		RETURN_ASSERT;
	}

	ModuleInfo* prev_modinfo = nullptr;

	for (size_t i = 0; i < bt->count; i++)
	{
		auto modinfo = this->session->getModule(bt->backtrace[i], prev_modinfo);

		auto value = this->session->getCallStackValue(
			id,
			bt->backtrace[i],
			modinfo
		);

		if (!_callback(value)) {
			break;
		}

		if (modinfo != nullptr) {
			prev_modinfo = modinfo;
		}
	}
}

bool Snapshot::getLeakValue(const SnapshotMemoryLeak& _leak, AllocationColumnID _id, uint64_t& _value)
{
	switch (_id)
	{
	case AllocationColumnID::AllocationColumnID_Type:
		_value = static_cast<uint64_t>(_leak.type);
		return true;
	case AllocationColumnID::AllocationColumnID_AllocationID:
		_value = _leak.aid;
		return true;
	case AllocationColumnID::AllocationColumnID_ThreadID:
		_value = _leak.tid;
		return true;
	case AllocationColumnID::AllocationColumnID_Heap:
		_value = _leak.heap;
		return true;
	case AllocationColumnID::AllocationColumnID_AllocationValue:
		_value = _leak.value;
		return true;
	case AllocationColumnID::AllocationColumnID_Size:
		_value = _leak.sz;
		return true;
	case AllocationColumnID::AllocationColumnID_BacktraceHash:
		_value = _leak.hash;
		return true;
	case AllocationColumnID::AllocationColumnID_SymbolHintUserCode:
		_value = _leak.symbol_hint_usercode.value;
		return true;
	case AllocationColumnID::AllocationColumnID_SymbolHintExternalCode:
		_value = _leak.symbol_hint_externalcode.value;
		return true;
	case AllocationColumnID::AllocationColumnID_Flags:
		_value = _leak.flags;
		return true;
	default:
		DEBUGBREAK_ASSERT(0);
		break;
	}

	return false;
}

// Note: We dont set the session as dirty when we resort.
bool Snapshot::sortMemoryLeakGroupsVector(AllocationColumnID _column, bool _asscend, bool _force)
{
	if (!_force && this->sort_by == _column && this->sort_asscend == _asscend) {
		return false;
	}

	this->sort_by = _column;
	this->sort_asscend = _asscend;

	if (this->memoryleakgroups_vec.size() > 1)
	{
		std::sort(
			this->memoryleakgroups_vec.begin(),
			this->memoryleakgroups_vec.end(),
			[_group_by = this->group_by, _column, _asscend](auto& lhs, auto& rhs)->bool
		{
			if (_column == AllocationColumnID::AllocationColumnID_Type && _group_by == AllocationColumnID::AllocationColumnID_Size) {
				return _asscend ? (lhs.first.leak.sz < rhs.first.leak.sz) : (lhs.first.leak.sz > rhs.first.leak.sz);
			}
			else if (_column == AllocationColumnID::AllocationColumnID_Count) {
				return _asscend ? (lhs.second.size() < rhs.second.size()) : (lhs.second.size() > rhs.second.size());
			}
			else if (_column == AllocationColumnID::AllocationColumnID_Size) {
				return _asscend ? (lhs.first.group_sz < rhs.first.group_sz) : (lhs.first.group_sz > rhs.first.group_sz);
			}

			uint64_t lhs_value = 0;

			if (Snapshot::getLeakValue(lhs.first.leak, _column, lhs_value))
			{
				uint64_t rhs_value = 0;

				if (Snapshot::getLeakValue(rhs.first.leak, _column, rhs_value)) {
					return _asscend ? (lhs_value < rhs_value) : (lhs_value > rhs_value);
				}
			}

			return false;
		}
		);
	}

	if (_column != AllocationColumnID::AllocationColumnID_Count)
	{
		for (auto& pair : this->memoryleakgroups_vec)
		{
			if (pair.second.size() > 1)
			{
				std::sort(
					pair.second.begin(),
					pair.second.end(),
					[
						_column,
						_asscend
					](auto& lhs, auto& rhs) -> bool
					{
						uint64_t lhs_value = 0;

						if (Snapshot::getLeakValue(*lhs, _column, lhs_value))
						{
							uint64_t rhs_value = 0;

							if (Snapshot::getLeakValue(*rhs, _column, rhs_value)) {
								return _asscend ? (lhs_value < rhs_value) : (lhs_value > rhs_value);
							}
						}

						return false;
					}
				);
			}
		}
	}

	return true;
}

// Note: We dont set the session as dirty when we filter.
bool Snapshot::filterMemoryLeakGroupsVector(AllocationColumnID _group_by, const SnapshotFilter& _filter, bool _force)
{
	// unless we are forcing the filter, avoid unnecessary work if new groupby/filter is same as current groupby/filter.
	if (!_force && this->group_by == _group_by && this->filter == _filter) {
		return false;
	}

	this->group_by = _group_by;
	this->filter = _filter;

	// Compute numeric matches once on our own copy. Workers must never mutate
	// callers' rules or reuse cached values after a rule has been edited.
	for (auto& item : this->filter.items)
	{
		auto& number = item.cached_uint64_t;
		number.cached = FilterCached::fcUncachable;
		size_t parsed = 0;
		if (item.enabled && item.match <= fmMoreThan &&
			Util::stoull(item.value, number.value, &parsed) && parsed == item.value.size()) {
			number.cached = FilterCached::fcCached;
		}
	}

	this->memoryleakgroups_vec.clear();

	std::map<uint64_t, size_t> leak_group_map;

	uint64_t group_id = INVALID_LEAKGROUP_ID;

	auto run_filter = [this](const FilterItem& _filter_item, const SnapshotMemoryLeak& _leak)->FilterAction
	{
		bool matched = false;
		bool handled = false;

		do
		{
			// for performance we can short circuit this special default filter item with
			// a simply flag test (this avoids genning the string hint for every entry in
			// the backtrace and performing a string::find on the value).
			if (_filter_item == SnapshotFilter::ExcludeExternalBacktraceFilterItem)
			{
				auto bt = this->session->getBacktrace(_leak.hash);
				if (bt != nullptr) {
					matched = ((bt->flags & BACKTRACE_FLAGS_EXTERNAL) == BACKTRACE_FLAGS_EXTERNAL);
				}

				handled = true;
				break;
			}
			else if (_filter_item == SnapshotFilter::ExcludeNoSourceFilterItem)
			{
				matched = ((_leak.flags & LEAK_FLAGS_NOSOURCE) == LEAK_FLAGS_NOSOURCE);

				handled = true;
				break;
			}
			else if (_filter_item == SnapshotFilter::ExcludeIgnoreFilterItem)
			{
				matched = (
					((_leak.flags & LEAK_FLAGS_IGNORE_VIA_API) == LEAK_FLAGS_IGNORE_VIA_API) ||
					((_leak.flags & LEAK_FLAGS_IGNORE_VIA_SRC) == LEAK_FLAGS_IGNORE_VIA_SRC)
					);

				handled = true;
				break;
			}

			// fall back to string for the Type (ie. 'WinHeap', ...), or flags ('reallocated', 'added', ...)
			if ((_filter_item.id == AllocationColumnID::AllocationColumnID_Type) || (_filter_item.id == AllocationColumnID::AllocationColumnID_Flags)) {
				break;
			}

			// fall back to string for fmBeginsWith/fmEndsWith/fmContains/fmDoesNotContain
			if ((_filter_item.match == FilterMatch::fmBeginsWith) ||
				(_filter_item.match == FilterMatch::fmEndsWith) ||
				(_filter_item.match == FilterMatch::fmContains) ||
				(_filter_item.match == FilterMatch::fmDoesNotContain))
			{
				break;
			}

			// we cannot get the uint64_t value for anything > AllocationColumnID_MAX
			if (_filter_item.id > AllocationColumnID::AllocationColumnID_MAX) {
				break;
			}

			if (_filter_item.cached_uint64_t.cached != FilterCached::fcCached) {
				break;
			}

			const auto value2 = _filter_item.cached_uint64_t.value;
			uint64_t value1 = 0;

			if (!Snapshot::getLeakValue(_leak, _filter_item.id, value1)) {
				break;
			}

			switch (_filter_item.match)
			{
			case FilterMatch::fmIs:
				matched = value1 == value2;
				handled = true;
				break;
			case FilterMatch::fmIsNot:
				matched = value1 != value2;
				handled = true;
				break;
			case FilterMatch::fmLessThan:
				matched = value1 < value2;
				handled = true;
				break;
			case FilterMatch::fmMoreThan:
				matched = value1 > value2;
				handled = true;
				break;
			default:
				DEBUGBREAK_ASSERT(0);
				break;
			}

		} while (0);

		if (!handled)
		{
			auto filter_match = [](const std::string& _value, const FilterItem& _filter_item)->bool
			{
				// Note: All of these are case sensative.

				switch (_filter_item.match)
				{
				case FilterMatch::fmIs:
					return _value.compare(_filter_item.value) == 0; // Util::compareIgnoreCase(value, _filter_item.value);
				case FilterMatch::fmIsNot:
					return _value.compare(_filter_item.value) != 0; //!Util::compareIgnoreCase(value, _filter_item.value);
				case FilterMatch::fmLessThan:
					return  _value.compare(_filter_item.value) < 0;
				case FilterMatch::fmMoreThan:
					return _value.compare(_filter_item.value) > 0;
				case FilterMatch::fmBeginsWith:
					if (_value.size() < _filter_item.value.size()) {
						break;
					}
					return _value.compare(0, _filter_item.value.size(), _filter_item.value) == 0;
				case FilterMatch::fmEndsWith:
					if (_value.size() < _filter_item.value.size()) {
						break;
					}
					return _value.compare(_value.size() - _filter_item.value.size(), _filter_item.value.size(), _filter_item.value) == 0;
				case FilterMatch::fmContains:
					return _value.find(_filter_item.value) != std::string::npos;
				case FilterMatch::fmDoesNotContain:
					return _value.find(_filter_item.value) == std::string::npos;
				default:
					DEBUGBREAK_ASSERT(0);
					break;
				}

				return false;
			};

			// XXX: instead of gettgin all items in a vector, use a lambda callback
			// an keep searching or stop early.
			switch (_filter_item.id)
			{
			case AllocationColumnID::AllocationColumnID_AnyBacktraceHint:
			case AllocationColumnID::AllocationColumnID_AnyBacktraceModule:
			case AllocationColumnID::AllocationColumnID_AnyBacktraceSymbol:
			case AllocationColumnID::AllocationColumnID_AnyBacktraceSource:
			{
				this->forLeakValueStrings(
					_leak,
					_filter_item.id,
					[&matched, &filter_match, &_filter_item](const std::string& _value)->bool
					{
						matched = filter_match(_value, _filter_item);
						if (matched) {
							return false; // finish early as we are matching on any value.
						}

						return true;
					}
				);
				break;
			}
			case AllocationColumnID::AllocationColumnID_AllBacktraceHint:
			case AllocationColumnID::AllocationColumnID_AllBacktraceModule:
			case AllocationColumnID::AllocationColumnID_AllBacktraceSymbol:
			case AllocationColumnID::AllocationColumnID_AllBacktraceSource:
			{
				this->forLeakValueStrings(
					_leak,
					_filter_item.id,
					[&matched, &filter_match, &_filter_item](const std::string& _value)->bool
					{
						matched = filter_match(_value, _filter_item);
						if (!matched) {
							return false; // finish early as we must match on all values.
						}

						return true;
					}
				);
				break;
			}
			default:
			{
				auto value = this->getLeakValueString(_leak, _filter_item.id);

				matched = filter_match(value, _filter_item);
				break;
			}
			} // switch (_filter_item.id)

		} // if (!handled)

		if (matched) {
			return _filter_item.action;
		}

		if (_filter_item.action == FilterAction::faInclude) {
			return FilterAction::faExclude;
		}

		return FilterAction::faInclude;

	}; // run_filter lambda

	this->forLeaksParallel(
		[&](const SnapshotMemoryLeak& _leak)->void
		{
			// this starts a s the default action (include/exclude) if we have enabled filters or not.
			// if enabled filters == 0, default to include
			// if enabled filters >= 1, default to exclude

			if (this->filter.enabled() != 0)
			{
				FilterAction item_action = FilterAction::faExclude;

				for (const auto& filter_item : this->filter.items)
				{
					if (!filter_item.enabled) {
						continue;
					}

					item_action = run_filter(filter_item, _leak);

					// if we matched against faExclude, stop processing filters so
					// we bail out of this loop and exclude the current leak
					if (item_action == FilterAction::faExclude) {
						break;
					}
				}

				if (item_action == FilterAction::faExclude) {
					return;
				}

				DEBUGBREAK_ASSERT(item_action == FilterAction::faInclude);
			}

			// By here the leak has passed the filter and is to be included, we now perform grouping.

			uint64_t group_key = 0;

			if (!Snapshot::getLeakValue(_leak, this->group_by, group_key)) {
				return;
			}

			// XXX: This lock, while needed, is a perf bottleneck accordint to the MSVC
			// performance profiler. Release mode with gen_many_allocations_count=200000 give ius ~45% in 
			// the kernel due to this lock.
			// We probably need a MREW lock or a per group lock.

			std::lock_guard<std::mutex> guard(this->session->mutex());

			auto group_it = leak_group_map.find(group_key);
			if (group_it == leak_group_map.end())
			{
				this->memoryleakgroups_vec.emplace_back(
					std::piecewise_construct,
					std::forward_as_tuple(),
					std::forward_as_tuple()
				);

				auto vec_it = --this->memoryleakgroups_vec.end();

				// init the group leak item

				switch (this->group_by)
				{
				case AllocationColumnID::AllocationColumnID_Type:
					vec_it->first.leak.type = _leak.type;
					break;
				case AllocationColumnID::AllocationColumnID_AllocationID:
					vec_it->first.leak.aid = _leak.aid;
					break;
				case AllocationColumnID::AllocationColumnID_ThreadID:
					vec_it->first.leak.tid = _leak.tid;
					break;
				case AllocationColumnID::AllocationColumnID_Heap:
					vec_it->first.leak.heap = _leak.heap;
					break;
				case AllocationColumnID::AllocationColumnID_AllocationValue:
					vec_it->first.leak.value = _leak.value;
					break;
				case AllocationColumnID::AllocationColumnID_Size:
					vec_it->first.leak.sz = _leak.sz;
					break;
				case AllocationColumnID::AllocationColumnID_BacktraceHash:
					vec_it->first.leak.hash = _leak.hash;
					break;
				case AllocationColumnID::AllocationColumnID_SymbolHintUserCode:
					vec_it->first.leak.symbol_hint_usercode = _leak.symbol_hint_usercode;
					break;
				case AllocationColumnID::AllocationColumnID_SymbolHintExternalCode:
					vec_it->first.leak.symbol_hint_externalcode = _leak.symbol_hint_externalcode;
					break;
				case AllocationColumnID::AllocationColumnID_Flags:
					vec_it->first.leak.flags = _leak.flags;
					break;
				default:
					DEBUGBREAK_ASSERT(0);
					break;
				}

				vec_it->first.title = Util::string_format(
					"%s: %s",
					SnapshotFilter::AllocationColumnIDNames[this->group_by],
					this->getLeakValueString(vec_it->first.leak, this->group_by).c_str()
				);

				// we keep a unique id for the group that can survuve sorting (but not filtering)
				// this lets ImGui remember what leak group is open when sorting the leak table.
				vec_it->first.id = ++group_id;

				group_it = leak_group_map.emplace(
					group_key,
					this->memoryleakgroups_vec.size() - 1
				).first;

			} // if (group_it == leak_group_map.end()

			auto& group = this->memoryleakgroups_vec[group_it->second];

			// update leak group aggregate values...
			group.first.group_sz += _leak.sz;

			group.second.emplace_back(&_leak);

		} // [&](const SnapshotMemoryLeak& _leak)->void

	); // this->forLeaksParallel(

	return true;
}

void Snapshot::rebuildMemoryLeakGroupNames(void)
{
	for (auto& pair : this->memoryleakgroups_vec)
	{
		pair.first.title = Util::string_format(
			"%s: %s",
			SnapshotFilter::AllocationColumnIDNames[this->group_by],
			this->getLeakValueString(pair.first.leak, this->group_by).c_str()
		);
	}
}

void Snapshot::build(void)
{
	struct _Src
	{
		std::string src_file;

		SourceLang src_lang;

		bool resolved;

		bool no_ignore_tags;

		std::unordered_map<uint32_t, bool> ignored_lines;

		_Src(std::string& _src_file, SourceLang _src_lang, bool _resolved) : src_file(std::move(_src_file)), src_lang(_src_lang), resolved(_resolved), no_ignore_tags(false) { }

		_Src(void) = default;

		~_Src(void) = default;

		_Src(const _Src& _other) = default; // default copy constructor.

		_Src& operator=(const _Src& _other) = default; // default copy operator.

		_Src(_Src&& _other) noexcept = default; // default move constructor.

		_Src& operator=(_Src&& _other) = default; // default move operator.
	};


	std::unordered_map<std::string, _Src> src_files;

	auto query_src = Settings::get().getSymbolsQuerySourceFiles();

	bool has_source = false;

	auto resolve_stack =
		[this, &src_files, query_src, &has_source](SnapshotMemoryLeak& _leak)
		{
			_leak.symbol_hint_usercode.reset();
			_leak.symbol_hint_externalcode.reset();

			// Set the 'no source' flag and we will clear it below if needed. (As the
			// source search path may have changed, so we may now have source).
			_leak.flags |= LEAK_FLAGS_NOSOURCE;

			// Clear the ignore via src flag and we will set it again below if needed.
			_leak.flags &= ~LEAK_FLAGS_IGNORE_VIA_SRC;

			// The "Call Stack Hint Origin" is the first non external symbol (less its addend).
			// The "Call Stack Hint Target" is the external symbol before the first non external symbol (less its addend).

			if (this->session == nullptr) {
				return;
			}

			auto bt = this->session->getBacktrace(_leak.hash);
			if (bt == nullptr) {
				return;
			}

			// If this backtrace is flagged as ignore, then this leak must be flagged as ignore.
			if((bt->flags & BACKTRACE_FLAGS_IGNORE) == BACKTRACE_FLAGS_IGNORE) {
				_leak.flags |= LEAK_FLAGS_IGNORE_VIA_SRC;
			}

			bool symbol_hint = false;
			bt_ptr_t target_value = 0;
			ModuleInfo* target_modinfo = nullptr;
			ModuleInfo* prev_modinfo = nullptr;

			for (size_t i = 0; i < bt->count; i++)
			{
				auto modinfo = this->session->getModule(bt->backtrace[i], prev_modinfo);

				if (modinfo != nullptr)
				{
					prev_modinfo = modinfo;

					if (!modinfo->external)
					{
						// We make querying the source (resolving path, checking file exists, reading file contents)
						// optional as it may be slow for large snapshots or environments where source is located
						// on a slow network location.
						if (query_src)
						{
							const std::string* logical_src_file = nullptr;
							const std::string* physical_src_file = nullptr;
							uint32_t src_lineno = 0;

							if (this->session->getSymbolSrcLine(modinfo->symbols.get(), bt->backtrace[i], logical_src_file, physical_src_file, src_lineno))
							{
								if (physical_src_file != nullptr)
								{
									auto src_it = src_files.find(*physical_src_file);

									if (src_it == src_files.end())
									{
										std::string src_file = *physical_src_file;

										SourceLang src_lang = SourceLang::slUnknown;

										auto src_resolved = Symbols::srcFileResolve(src_file, src_lang);

										src_it = src_files.insert(
											std::make_pair(
												*physical_src_file,
												_Src(
													src_file,
													src_lang,
													src_resolved
												)
											)
										).first;
									}

									if (src_it->second.resolved)
									{
										// clear the 'no source' flag as we have resolved a source file (which we can actually read from) for this leak. 
										_leak.flags &= ~LEAK_FLAGS_NOSOURCE;

										has_source = true;

										// keep checking source files for an ignore comment unless we have already found one.
										if (((_leak.flags & LEAK_FLAGS_IGNORE_VIA_SRC) != LEAK_FLAGS_IGNORE_VIA_SRC) && !src_it->second.no_ignore_tags)
										{
											auto ignore = false;

											// XXX: just because this is the first non external module, doesn't mean the first
											// source file actually belongs to the project, think headers from c++ libraries
											// so we would not want to add the ignore comment into these files
											// 1. we need to identify the correct file to set/get the ignore comment
											// 2. we need to let user pick via call stack entry and add ignore there.
											//        but we test all call stack entries here
											auto ignored_it = src_it->second.ignored_lines.find(src_lineno);

											if (ignored_it == src_it->second.ignored_lines.end())
											{
												// read the source file and check if we have an ignore comment in the source, if
												// found then we add the ignore flag to this leak.
												if (Symbols::srcFileGetIgnore(src_it->second.src_file, src_it->second.src_lang, src_lineno, ignore))
												{
													ignored_it = src_it->second.ignored_lines.insert(
														std::make_pair(
															src_lineno,
															ignore
														)
													).first;
												}
												else
												{
													DEBUGBREAK_ASSERT(ignore == false);

													// we have either failed to read the file of the file contains no ignore tags at all.
													src_it->second.no_ignore_tags = true;
												}
											}
											else
											{
												ignore = ignored_it->second;
											}

											if (ignore) {
												_leak.flags |= LEAK_FLAGS_IGNORE_VIA_SRC;
											}
										}

									} // if (src_it->second.resolved)

								} // if (physical_src_file != nullptr)

							} // if (this->session->getSymbolSrcLine

						} // if (query_src)
						else
						{
							// if we dont query the source, clear the no source flag
							_leak.flags &= ~LEAK_FLAGS_NOSOURCE;

							has_source = true;
						}

						// resolve the symbol hints (if possible) for the first non external backtrace entry.
						if (!symbol_hint)
						{
							uint64_t addend = 0;
							const std::string* symname = nullptr;

							if (this->session->getCallStackSymbolValue(bt->backtrace[i], modinfo, symname, addend))
							{
								_leak.symbol_hint_usercode.hint = symname;

								// We subtract the symbols addend from the backtrace entry to get the start of the symbol, 
								// This lets us sort as expected by the branch_hint.value
								_leak.symbol_hint_usercode.value = bt->backtrace[i] - addend;
							}

							if (target_value != 0 && target_modinfo != nullptr)
							{
								if (this->session->getCallStackSymbolValue(target_value, target_modinfo, symname, addend))
								{
									_leak.symbol_hint_externalcode.hint = symname;

									_leak.symbol_hint_externalcode.value = target_value - addend;
								}
							}

							symbol_hint = true;

						} // if (!symbol_hint)

						// We can break early if we found a non-external source file for this leak *and* an ignore comment,
						// if we have not yet seen an ignore comment we must keep searching for it.
						if (((_leak.flags & LEAK_FLAGS_NOSOURCE) != LEAK_FLAGS_NOSOURCE) &&
							((_leak.flags & LEAK_FLAGS_IGNORE_VIA_SRC) == LEAK_FLAGS_IGNORE_VIA_SRC)
							) {
							break;
						}

					} // if (!modinfo->external)

				} // if (modinfo != nullptr)

				target_value = bt->backtrace[i];

				target_modinfo = modinfo;

			} // for (size_t i = 0; i < bt->count; i++)
		};

	// Every allocation in a bucket shares a call stack. Resolve its source and
	// symbols once, keeping the per-allocation and comparison flags intact.
	constexpr uint32_t stack_flags = LEAK_FLAGS_NOSOURCE | LEAK_FLAGS_IGNORE_VIA_SRC;
	for (auto& pair : this->memoryleak_map)
	{
		auto it = pair.second.begin();
		if (it == pair.second.end()) {
			continue;
		}
		auto& first = *it++;
		resolve_stack(first);
		for (; it != pair.second.end(); ++it)
		{
			it->symbol_hint_usercode = first.symbol_hint_usercode;
			it->symbol_hint_externalcode = first.symbol_hint_externalcode;
			it->flags = (it->flags & ~stack_flags) | (first.flags & stack_flags);
		}
	}
	
	// If we found no source files for any allocation in this snapshot, we disable the 
	// default filter to exclude nosource, as otherwise we would display nothing to the 
	// user which is confusing. (A Session will also disable this rule if we dont gen
	// call stacks).
	// Note: Do this before we filter/sort below.
	if (!has_source) {
		this->filter.disable(SnapshotFilter::ExcludeNoSourceFilterItem);
	}

	this->filterMemoryLeakGroupsVector(this->group_by, this->filter, true);

	this->sortMemoryLeakGroupsVector(this->sort_by, this->sort_asscend, true);
}
