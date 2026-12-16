#pragma once

class Settings;

enum CallstackTableColumnID : int
{
	CallstackTableColumnID_Hint = 0,
	CallstackTableColumnID_Module,
	CallstackTableColumnID_Symbol,
	CallstackTableColumnID_Source,
	CallstackTableColumnID_MAX
};

static const char* CallstackColumnNames[CallstackTableColumnID_MAX] = { "Hint", "Module", "Symbol", "Source" };

enum AllocationColumnID : int
{
	AllocationColumnID_MIN = 0,
	AllocationColumnID_Type = AllocationColumnID_MIN,
	AllocationColumnID_AllocationID,
	AllocationColumnID_ThreadID,
	AllocationColumnID_Heap,
	AllocationColumnID_AllocationValue,
	AllocationColumnID_Count,
	AllocationColumnID_Size,
	AllocationColumnID_BacktraceHash,
	AllocationColumnID_SymbolHintUserCode,
	AllocationColumnID_SymbolHintExternalCode,
	AllocationColumnID_Flags,
	AllocationColumnID_MAX = AllocationColumnID_Flags,
	AllocationColumnID_AnyBacktraceHint,
	AllocationColumnID_AnyBacktraceModule,
	AllocationColumnID_AnyBacktraceSymbol,
	AllocationColumnID_AnyBacktraceSource,
	AllocationColumnID_AllBacktraceHint,
	AllocationColumnID_AllBacktraceModule,
	AllocationColumnID_AllBacktraceSymbol,
	AllocationColumnID_AllBacktraceSource,
	AllocationColumnID_END
};

enum FilterMatch : int { fmBEGIN = 0, fmIs = fmBEGIN, fmIsNot, fmLessThan, fmMoreThan, fmBeginsWith, fmEndsWith, fmContains, fmDoesNotContain, fmEND };

enum FilterAction : int { faBEGIN = 0, faInclude = faBEGIN, faExclude, faEND };

enum FilterCached : char { fcNone = 0, fcCached, fcUncachable };

typedef struct _FilterItem
{
	AllocationColumnID id;

	FilterMatch match;

	FilterAction action;

	std::string value;

	struct
	{
		uint64_t value;

		FilterCached cached;

	} cached_uint64_t;

	bool enabled;

	_FilterItem(void)
	{
		this->id = AllocationColumnID::AllocationColumnID_Type;
		this->match = FilterMatch::fmIs;
		this->action = FilterAction::faInclude;
		this->enabled = true;

		this->cached_uint64_t.value = 0;
		this->cached_uint64_t.cached = FilterCached::fcNone;
	}

	_FilterItem(AllocationColumnID _id, FilterMatch _match, std::string _value, FilterAction _action, bool _enabled)
	{
		this->id = _id;
		this->match = _match;
		this->action = _action;
		this->value = std::move(_value);
		this->enabled = _enabled;

		this->cached_uint64_t.value = 0;
		this->cached_uint64_t.cached = FilterCached::fcNone;
	}

	_FilterItem(const _FilterItem& _other) = default; // default copy constructor.

	_FilterItem& operator=(const _FilterItem& _other) = default; // default copy operator.

	_FilterItem(_FilterItem&& _other) = default; // default move constructor

	_FilterItem& operator=(_FilterItem&& _other) = default; // default move operator

	bool operator ==(const _FilterItem& _other) const
	{
		if (this->id != _other.id) {
			return false;
		}

		if (this->match != _other.match) {
			return false;
		}

		if (this->action != _other.action) {
			return false;
		}

		if (this->value.compare(_other.value) != 0) {
			return false;
		}

		if (this->enabled != _other.enabled) {
			return false;
		}

		// Note: We dont compare this->cached_uint64_t

		return true;
	}

#if defined(WONDERLEAK_CORE)
	// Note: We dont serialize/deserialize cached_uint64_t
	NLOHMANN_DEFINE_TYPE_INTRUSIVE(_FilterItem, id, match, action, value, enabled);
#endif

} FilterItem;

typedef struct _SnapshotFilter
{
	std::vector<FilterItem> items;

	uint64_t enabled_count;

	_SnapshotFilter(void)
	{
		this->enabled_count = 0;
	}

	_SnapshotFilter(std::vector<FilterItem> _items, uint64_t _enabled_count)
	{
		this->items = std::move(_items);

		this->enabled_count = _enabled_count;
	}

	_SnapshotFilter(const _SnapshotFilter& _other) = default; // default copy constructor.

	_SnapshotFilter& operator=(const _SnapshotFilter& _other) = default; // default copy operator.

	_SnapshotFilter(_SnapshotFilter&& _other) = default; // default move constructor

	_SnapshotFilter& operator=(_SnapshotFilter&& _other) = default; // default move operator

	bool operator==(const _SnapshotFilter& _other) const
	{
		if (this->items != _other.items) { return false; }

		if (this->enabled_count != _other.enabled_count) { return false; }

		return true;
	}

	bool operator!=(const _SnapshotFilter& _other) const
	{
		return !this->operator==(_other);
	}

	bool isValid(void) const
	{
		uint64_t count = 0;
		for (const auto& item : this->items)
		{
			if (item.id < AllocationColumnID_MIN || item.id >= AllocationColumnID_END ||
				item.id == AllocationColumnID_Count ||
				item.match < fmBEGIN || item.match >= fmEND ||
				item.action < faBEGIN || item.action >= faEND) {
				return false;
			}
			if (item.enabled) {
				++count;
			}
		}
		return count == this->enabled_count;
	}

	void disable(const FilterItem& _filter_item)
	{
		for (auto& filter_item : this->items)
		{
			// XXX: operator== will test enabled which is true by default for the constFilterItem's
			// we define, but this behavior is not expected.
			// As we want to set enabled to false it doesnt really matter, but we may want to change
			// operator== later to not test enabled.
			if (filter_item == _filter_item)
			{
				if (filter_item.enabled)
				{
					filter_item.enabled = false;

					this->enabled_count--;
				}

				break;
			}
		}

#ifdef _DEBUG
		uint64_t count = std::count_if(this->items.begin(), this->items.end(), [](const auto& item) { return item.enabled; });

		DEBUGBREAK_ASSERT(this->enabled_count == count);
#endif	
	}

	uint64_t enabled(void) const
	{
#ifdef _DEBUG
		uint64_t count = std::count_if(this->items.begin(), this->items.end(), [](const auto& item) { return item.enabled; });

		DEBUGBREAK_ASSERT(this->enabled_count == count);
#endif	
		return enabled_count;
	}

#if defined(WONDERLEAK_CORE)
	NLOHMANN_DEFINE_TYPE_INTRUSIVE(_SnapshotFilter, items, enabled_count);
#endif

	// static members...

	static const AllocationColumnID DefaultGroupBy;

	static const AllocationColumnID DefaultSortBy;

	static const bool DefaultSortAsscend;

	static const char* AllocationColumnIDNames[19];

	static const char* FilterMatchNames[8];

	static const char* FilterActionNames[2];

	static const char* LeakFlagNames[9];

	static const FilterItem ExcludeExternalBacktraceFilterItem;

	static const FilterItem ExcludeNoSourceFilterItem;

	static const FilterItem ExcludeIgnoreFilterItem;

private:

	friend Settings;

	static const struct _SnapshotFilter DefaultSnapshotFilter;

} SnapshotFilter;

static_assert(ARRAYSIZE(SnapshotFilter::AllocationColumnIDNames) == AllocationColumnID::AllocationColumnID_END, "AllocationColumnIDNames is missing some entries");

static_assert(ARRAYSIZE(SnapshotFilter::FilterMatchNames) == FilterMatch::fmEND, "FilterMatchNames is missing some entries");

static_assert(ARRAYSIZE(SnapshotFilter::FilterActionNames) == FilterAction::faEND, "FilterActionNames is missing some entries");
