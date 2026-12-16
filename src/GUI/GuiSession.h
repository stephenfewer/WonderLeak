#pragma once

#include "../Core/Session.h"
#include "../Core/Settings.h"

// View state belongs to the GUI. Core owns the allocations, modules and snapshots.
namespace Gui
{
	struct SnapshotState
	{
		FilterItem filter;
		SnapshotFilter snapshot_filter;
		SnapshotFilter snapshot_filter_tmp;
		uint64_t snapshot_filter_enabled_count;
		uint64_t snapshot_filter_total_count;
		std::string snapshot_filter_title;
		size_t leak_rows_visible;
		bool force_leak_sort;

		int popup_column_id = 0;
		bool popup_columns_visible[AllocationColumnID_MAX + 1] = {};

		SnapshotState(void) = delete;

		explicit SnapshotState(std::shared_ptr<Snapshot> _snapshot)
		{
			this->filter.id = AllocationColumnID::AllocationColumnID_Size;
			this->filter.match = FilterMatch::fmIs;
			this->filter.action = FilterAction::faInclude;
			this->filter.value.clear();
			this->snapshot_filter = ((_snapshot == nullptr) ? Settings::get().getCoreDefaultSnapshotFilter() : _snapshot->getFilter());
			this->snapshot_filter_tmp = ((_snapshot == nullptr) ? SnapshotFilter{} : _snapshot->getFilter());
			this->snapshot_filter_enabled_count = (uint64_t)-1;
			this->snapshot_filter_total_count = (uint64_t)-1;
			this->leak_rows_visible = 0;
			this->force_leak_sort = true; // default to true so a loaded session will calculate the expected leak_rows_visible
		}

	};

	struct SessionState
	{
		explicit SessionState(std::shared_ptr<Session> _session)
		{
			this->session = std::move(_session);

			// The IPC thread can still be appending snapshots. Initialize their
			// views only when drawSession sees psReady.
			this->enabled = std::make_shared<bool>(true);
			this->selected_leak = nullptr;
			this->selected_modinfo = nullptr;
			this->src_lineno = INVALID_SRCLINE_NUMBER;
			this->open_treenode_id = INVALID_LEAKGROUP_ID;
			this->src_scrolled = true;
			this->src_external = true;
			this->profiling.timestamp = 0.0;
			this->selected_backtrace_idx = MAXSIZE_T;
		}

		SnapshotState& getSnapshotState(std::shared_ptr<Snapshot> _snapshot)
		{
			size_t idx = _snapshot->getSessionIndex();

			if (idx >= this->snapshot_states.size())
			{
				DEBUGBREAK_ASSERT(idx < this->session->countSnapshots());

				this->snapshot_states.reserve(this->session->countSnapshots());

				for (size_t i = this->snapshot_states.size(); i <= idx; i++) {
					this->snapshot_states.emplace_back(this->session->getSnapshot(i));
				}

				DEBUGBREAK_ASSERT(idx < this->snapshot_states.size());
			}

			return this->snapshot_states[idx];
		}

		void selectSnapshot(const std::shared_ptr<Snapshot>& _snapshot)
		{
			if (selected_snapshot == _snapshot) {
				return;
			}
			// Allocations are owned by one snapshot. Do not retain a borrowed
			// row after switching tabs, even if its old tab is still open.
			selected_leak = nullptr;
			selected_backtrace_idx = MAXSIZE_T;
			open_treenode_id = INVALID_LEAKGROUP_ID;
			src_path.clear();
			src_lineno = INVALID_SRCLINE_NUMBER;
			src_scrolled = true;
			selected_snapshot = _snapshot;
		}

		void eraseSnapshotState(std::shared_ptr<Snapshot> _snapshot)
		{
			if (selected_snapshot == _snapshot) {
				selectSnapshot(nullptr);
			}
			size_t idx = _snapshot->getSessionIndex();

			DEBUGBREAK_ASSERT(idx < this->snapshot_states.size());
			this->snapshot_states.erase(this->snapshot_states.begin() + idx);
		}

		struct
		{
			Util::ScrollingBuffer memory_allocation_current_count;

			Util::ScrollingByteBuffer memory_allocation_current_sz;

			WonderLeakStat building_stats;

			std::string title;

			double timestamp;

		} profiling;
		std::vector<SnapshotState> snapshot_states;
		bool rebuild_on_ready = false;
		std::string tab_title;

		std::wstring window_titleW;
		std::string allocation_stats;
		std::string src_path;
		size_t selected_backtrace_idx;
		uint32_t src_lineno;
		uint64_t open_treenode_id;
		const SnapshotMemoryLeak* selected_leak;
		const ModuleInfo* selected_modinfo;
		std::shared_ptr<Session> session;
		std::shared_ptr<Snapshot> selected_snapshot;
		std::shared_ptr<bool> enabled;
		bool src_scrolled;
		bool src_external;

	};
}
