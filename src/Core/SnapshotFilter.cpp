#include "../Common/pch.h"
#include "SnapshotFilter.h"
#include "ModuleInfo.h" // LABEL_HINT_EXTERNAL_MODULE
#include "../Common/trace_common.h" // LEAK_FLAGS_NOSOURCE

const char* SnapshotFilter::AllocationColumnIDNames[19] = {
	"Type",
	"Allocation ID",
	"Thread ID",
	"Heap",
	"Allocation Value",
	"Count",
	"Size",
	"Call Stack Hash",
	"User Code Hint",
	"External Code Hint",
	"Allocation Hint",
	"Any Call Stack Hint",
	"Any Call Stack Module",
	"Any Call Stack Symbol",
	"Any Call Stack Source",
	"All Call Stack Hint",
	"All Call Stack Module",
	"All Call Stack Symbol",
	"All Call Stack Source"
};

const char* SnapshotFilter::FilterMatchNames[8] = {
	"is equal to",
	"is not equal to",
	"is less than",
	"is more than",
	"begins with",
	"ends with",
	"contains",
	"does not contain"
};

const char* SnapshotFilter::FilterActionNames[2] = {
	"include",
	"exclude"
};

#define LABEL_FLAG_IGNORE		"ignore"
#define LABEL_FLAG_NOSOURCE		"nosource"

const char* SnapshotFilter::LeakFlagNames[9] = {
	"",
	"freed",
	"reallocated",
	LABEL_FLAG_IGNORE, // _VIA_API
	LABEL_FLAG_IGNORE, // _VIA_SRC
	"added",
	"removed",
	"equal",
	LABEL_FLAG_NOSOURCE
};

// Note: these are the same as the GUI so we only filter and sort once upon the initial buid()
// and not again for the GUI (unless users changes the filter/sort).

const AllocationColumnID SnapshotFilter::DefaultGroupBy = AllocationColumnID::AllocationColumnID_Type;

const AllocationColumnID SnapshotFilter::DefaultSortBy = AllocationColumnID::AllocationColumnID_Size;

// We default to true so we sort low to high, and the GUI leverages this to use 
// reverse iterators for fast descending sort.
const bool SnapshotFilter::DefaultSortAsscend = true;

const FilterItem SnapshotFilter::ExcludeExternalBacktraceFilterItem = FilterItem(
	AllocationColumnID::AllocationColumnID_AllBacktraceHint,
	FilterMatch::fmContains,
	LABEL_HINT_EXTERNAL_MODULE,
	FilterAction::faExclude,
	true
); 

const FilterItem SnapshotFilter::ExcludeNoSourceFilterItem = FilterItem(
	AllocationColumnID::AllocationColumnID_Flags,
	FilterMatch::fmContains,
	LABEL_FLAG_NOSOURCE,
	FilterAction::faExclude,
	true
);

const FilterItem SnapshotFilter::ExcludeIgnoreFilterItem = FilterItem(
	AllocationColumnID::AllocationColumnID_Flags,
	FilterMatch::fmContains,
	LABEL_FLAG_IGNORE,
	FilterAction::faExclude,
	true
);

const SnapshotFilter SnapshotFilter::DefaultSnapshotFilter = {
	std::vector<FilterItem>{
		SnapshotFilter::ExcludeExternalBacktraceFilterItem,
		SnapshotFilter::ExcludeNoSourceFilterItem,
		SnapshotFilter::ExcludeIgnoreFilterItem
	}, // items
	3 // enabled_count
};
