#include "../Common/pch.h"
#include "GuiInternal.h"
#include "GuiWidgets.h"
#include "imgui_internal.h"
#include "../../lib/imgui/misc/cpp/imgui_stdlib.h"

namespace
{
	using Groups = std::remove_reference_t<decltype(std::declval<Snapshot&>().getMemoryLeakGroupsVector())>;
	using Group = Groups::value_type;

	struct AllocationTable
	{
		Gui::State& ui;
		Gui::SessionState& session_view;
		Gui::SnapshotState& snapshot_state;
		Snapshot* snapshot;
		bool sort_ascending = true;
		bool popup_column_enable = false;
		int pos = 0;  // next visible row in this clipper range
		int curr = 0; // logical row, including skipped groups
		int end = 0;

		void draw();
		bool drawGroup(const Group& _group);
		bool drawLeak(const SnapshotMemoryLeak* _leak, uint64_t group_size);
		void drawMenu();
	};
}

void Gui::drawAllocations(State& ui, SessionState& _ss, SnapshotState& snapshot_state)
{
	AllocationTable table{ ui, _ss, snapshot_state, _ss.selected_snapshot.get() };
	table.draw();
}

void AllocationTable::draw()
{
	if (ImGui::BeginTable(
		"##AllocationsTable",
		AllocationColumnID::AllocationColumnID_MAX + 1,
		ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_Resizable | ImGuiTableFlags_Sortable | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollX | ImGuiTableFlags_ScrollY | ImGuiTableFlags_Hideable,
		ImVec2(0.0f, 0.0f),
		0.0f
	)
		)
	{
		for (int id = AllocationColumnID::AllocationColumnID_MIN; id <= AllocationColumnID::AllocationColumnID_MAX; id++)
		{
			// default sorting high to low.
			ImGuiTableColumnFlags flags = ImGuiTableColumnFlags_PreferSortDescending;

			switch (id)
			{
			case AllocationColumnID::AllocationColumnID_AllocationValue:
			case AllocationColumnID::AllocationColumnID_BacktraceHash:
			case AllocationColumnID::AllocationColumnID_Heap:
				flags |= ImGuiTableColumnFlags_DefaultHide;
				break;
			default:
				break;
			}

			if (id == SnapshotFilter::DefaultSortBy) {
				flags |= ImGuiTableColumnFlags_DefaultSort;
			}

			ImGui::TableSetupColumn(SnapshotFilter::AllocationColumnIDNames[id], flags, 0.0f, id);
		}

		ImGui::TableSetupScrollFreeze(0, 1); // Make row always visible
		ImGui::TableHeadersRow();

		auto& leak_groups = snapshot->getMemoryLeakGroupsVector();

		if (auto sorts_specs = ImGui::TableGetSortSpecs(); sorts_specs && sorts_specs->SpecsCount > 0)
		{
			sort_ascending = (sorts_specs->Specs[0].SortDirection == ImGuiSortDirection_Ascending);

			if (snapshot_state.force_leak_sort || (sorts_specs->SpecsDirty && sorts_specs->SpecsCount == 1))
			{
				// we always sort ascended (Snapshot::DefaultSortAsscend=true) as we leverage a reverse iterator below to emit items in descending order.
				snapshot->sortMemoryLeakGroupsVector(
					static_cast<AllocationColumnID>(sorts_specs->Specs[0].ColumnUserID),
					SnapshotFilter::DefaultSortAsscend,
					snapshot_state.force_leak_sort
				);

				sorts_specs->SpecsDirty = false;

				snapshot_state.force_leak_sort = false;

				// calculate the expected total visible rows (non clipped)...
				snapshot_state.leak_rows_visible = 0;

				for (auto& pair : leak_groups)
				{
					ImGui::PushID((int)pair.first.id);

					if (ImGui::TreeNodeGetOpen(ImGui::GetID("##Group"), ImGuiTreeNodeFlags_None)) {
						snapshot_state.leak_rows_visible += 1 + pair.second.size();
					}
					else {
						snapshot_state.leak_rows_visible += 1;
					}

					ImGui::PopID();
				}
			}
		}

		ImGui::PushFont(ui.theme.font_code, ui.theme.code_font_size);

		// ImGuiListClipper uses an int for its item counting, so 2,147,483,647 (0x7FFFFFFF) max rows can be handled.
		// If this is not enough we need to implement an ImGuiListClipper64 leveraging a 64bit item count.
		ImGuiListClipper clipper;

		clipper.Begin((int)snapshot_state.leak_rows_visible, ImGui::TableGetHeaderRowHeight());

		while (clipper.Step())
		{
			// A collapse can shorten the range after the clipper measured it.
			// Stop at the last group instead of wrapping to duplicate rows.
			end = clipper.DisplayEnd;
			pos = clipper.DisplayStart;
			curr = 0;
			if (sort_ascending)
			{
				for (const auto& group : leak_groups) {
					if (!drawGroup(group)) {
						break;
					}
				}
			}
			else
			{
				for (auto it = leak_groups.rbegin(); it != leak_groups.rend(); ++it) {
					if (!drawGroup(*it)) {
						break;
					}
				}
			}
		}

		ImGui::PopFont();
		ImGui::EndTable();
		drawMenu();
	}
}

bool AllocationTable::drawGroup(const Group& _group)
{
	auto tnode_flags = ImGuiTreeNodeFlags_SpanAllColumns | ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_OpenOnDoubleClick;
	DEBUGBREAK_ASSERT(_group.first.id != INVALID_LEAKGROUP_ID);

	ImGui::PushID((int)_group.first.id);

	// Keep tree state scoped to this table and independent of editable thread names.
	const auto group_id = ImGui::GetID("##Group");
	const bool prev_open = ImGui::TreeNodeGetOpen(group_id, tnode_flags);
	bool open = prev_open;
	const bool draw_header = curr++ >= pos;
	if (draw_header)
	{
		ImGui::TableNextRow();
		ImGui::TableNextColumn();
	}

	if (draw_header && !ImGui::GetCurrentWindow()->SkipItems)
	{
		if (session_view.open_treenode_id == _group.first.id)
		{
			session_view.open_treenode_id = INVALID_LEAKGROUP_ID;

			ImGui::SetNextItemOpen(!prev_open);
		}

		open = ImGui::TreeNodeBehavior(group_id, tnode_flags, _group.first.title.c_str());
#ifdef WONDERLEAK_GUI_TEST
		ui.checks.group(_group.first.id);
#endif
		if (prev_open == open && ImGui::IsItemHovered() && ImGui::IsKeyPressed(ImGuiKey_Space)) {
			session_view.open_treenode_id = _group.first.id;
		}
		if (prev_open != open)
		{
			if (prev_open) {
				snapshot_state.leak_rows_visible -= _group.second.size();
			}
			else {
				snapshot_state.leak_rows_visible += _group.second.size();
			}
		}
	}
	else if (open)
	{
		// Keep child row IDs and indentation stable when the header scrolls out of view.
		ImGui::TreePushOverrideID(group_id);
	}

	if (draw_header)
	{
		auto group_by = snapshot->getGroupBy();
		ImGui::TableNextColumn();
		if (group_by != AllocationColumnID::AllocationColumnID_AllocationID) {
			ImGui::TextDisabled(LABEL_DISABLED_CELL);
		}
		else {
			ImGui::TextUnformatted(snapshot->getLeakValueString(_group.first.leak, AllocationColumnID::AllocationColumnID_AllocationID).c_str());
		}

		ImGui::TableNextColumn();
		if (group_by != AllocationColumnID::AllocationColumnID_ThreadID) {
			ImGui::TextDisabled(LABEL_DISABLED_CELL);
		}
		else {
			ImGui::TextUnformatted(snapshot->getLeakValueString(_group.first.leak, AllocationColumnID::AllocationColumnID_ThreadID).c_str());
		}

		ImGui::TableNextColumn();
		if (group_by != AllocationColumnID::AllocationColumnID_Heap) {
			ImGui::TextDisabled(LABEL_DISABLED_CELL);
		}
		else
		{
			if (_group.first.leak.heap == INVALID_HEAP_PTR) {
				ImGui::TextDisabled(LABEL_DISABLED_CELL);
			}
			else {
				ImGui::TextUnformatted(snapshot->getLeakValueString(_group.first.leak, AllocationColumnID::AllocationColumnID_Heap).c_str());
			}
		}

		ImGui::TableNextColumn();
		if (group_by != AllocationColumnID::AllocationColumnID_AllocationValue) {
			ImGui::TextDisabled(LABEL_DISABLED_CELL);
		}
		else {
			ImGui::TextUnformatted(snapshot->getLeakValueString(_group.first.leak, AllocationColumnID::AllocationColumnID_AllocationValue).c_str());
		}

		// Note: For group header, display the count as the groups vector size.
		ImGui::TableNextColumn();
		ImGui::Text("%" PRIuPTR, _group.second.size());

		// Note: For group header, always display the group_sz aggregate.
		ImGui::TableNextColumn();
		if (_group.first.group_sz >= 1024) {
			ImGui::Text("%" PRIu64 " (%s)", _group.first.group_sz, Util::sz2string(_group.first.group_sz, false).c_str());
		}
		else {
			ImGui::Text("%" PRIu64, _group.first.group_sz);
		}

		ImGui::TableNextColumn();
		if (group_by != AllocationColumnID::AllocationColumnID_BacktraceHash) {
			ImGui::TextDisabled(LABEL_DISABLED_CELL);
		}
		else {
			ImGui::TextUnformatted(snapshot->getLeakValueString(_group.first.leak, AllocationColumnID::AllocationColumnID_BacktraceHash).c_str());
		}

		ImGui::TableNextColumn();
		if (group_by != AllocationColumnID::AllocationColumnID_SymbolHintUserCode) {
			ImGui::TextDisabled(LABEL_DISABLED_CELL);
		}
		else {
			ImGui::TextUnformatted(snapshot->getLeakValueString(_group.first.leak, AllocationColumnID::AllocationColumnID_SymbolHintUserCode).c_str());
		}

		ImGui::TableNextColumn();
		if (group_by != AllocationColumnID::AllocationColumnID_SymbolHintExternalCode) {
			ImGui::TextDisabled(LABEL_DISABLED_CELL);
		}
		else {
			ImGui::TextUnformatted(snapshot->getLeakValueString(_group.first.leak, AllocationColumnID::AllocationColumnID_SymbolHintExternalCode).c_str());
		}

		ImGui::TableNextColumn();
		if (group_by != AllocationColumnID::AllocationColumnID_Flags) {
			ImGui::TextDisabled(LABEL_DISABLED_CELL);
		}
		else {
			ImGui::TextUnformatted(snapshot->getLeakValueString(_group.first.leak, AllocationColumnID::AllocationColumnID_Flags).c_str());
		}

		if (++pos >= end)
		{
			if (open) {
				ImGui::TreePop();
			}

			ImGui::PopID();

			return false;
		}
	}

	if (open)
	{
		int skip = 0;

		if (curr < pos)
		{
			skip = pos - curr;

			if (skip > (int)_group.second.size()) {
				skip = (int)_group.second.size();
			}

			curr += skip;
		}

		if (sort_ascending)
		{
			for (auto leak_it = _group.second.begin() + skip, max_leak_it = _group.second.end(); leak_it != max_leak_it; ++leak_it, ++curr) {
				if (!drawLeak(*leak_it, _group.first.group_sz)) {
					break;
				}
			}
		}
		else
		{
			for (auto leak_it = _group.second.rbegin() + skip, max_leak_it = _group.second.rend(); leak_it != max_leak_it; ++leak_it, ++curr) {
				if (!drawLeak(*leak_it, _group.first.group_sz)) {
					break;
				}
			}
		}

		ImGui::TreePop();
	} // if (open)

	ImGui::PopID();

	return (pos < end);
}

bool AllocationTable::drawLeak(const SnapshotMemoryLeak* _leak, uint64_t group_size)
{
	ImGui::PushID(_leak);

	ImGui::TableNextRow();

	if ((_leak->flags & LEAK_FLAGS_COMPARETO_ADDED) == LEAK_FLAGS_COMPARETO_ADDED)
	{
		ImGui::TableSetBgColor(ImGuiTableBgTarget_RowBg1, ((pos % 2 == 0) ? ui.theme.color_transparent_green0 : ui.theme.color_transparent_green1));
	}
	else if ((_leak->flags & LEAK_FLAGS_COMPARETO_REMOVED) == LEAK_FLAGS_COMPARETO_REMOVED)
	{
		ImGui::TableSetBgColor(ImGuiTableBgTarget_RowBg1, ((pos % 2 == 0) ? ui.theme.color_transparent_red0 : ui.theme.color_transparent_red1));
	}

	bool first_column = true;
	for (int id = AllocationColumnID::AllocationColumnID_MIN; id <= AllocationColumnID::AllocationColumnID_MAX; id++)
	{
		if (ImGui::TableNextColumn())
		{
			auto str = snapshot->getLeakValueString(*_leak, (AllocationColumnID)id);
			if (first_column)
			{
				first_column = false;
				const bool selected = ImGui::Selectable("##Allocation", session_view.selected_leak == _leak, ImGuiSelectableFlags_SpanAllColumns);
#ifdef WONDERLEAK_GUI_TEST
				ui.checks.cell(_leak);
#endif
				const int column = Gui::contextMenuColumn();
				if ((selected || column >= 0) && session_view.selected_leak != _leak)
				{
					session_view.selected_leak = _leak;
					session_view.selected_backtrace_idx = MAXSIZE_T;
				}
				if (column >= 0)
				{
					for (int visible_id = AllocationColumnID::AllocationColumnID_MIN; visible_id <= AllocationColumnID::AllocationColumnID_MAX; visible_id++) {
						snapshot_state.popup_columns_visible[visible_id] = (ImGui::TableGetColumnFlags(visible_id) & ImGuiTableColumnFlags_IsEnabled);
					}

					snapshot_state.popup_column_id = column;
					popup_column_enable = true;
				}

				ImGui::SameLine(0, ImGui::GetTreeNodeToLabelSpacing());
				ImGui::TextUnformatted(str.c_str());
			}
			else
			{
				if (id == AllocationColumnID::AllocationColumnID_Count) {
					ImGui::TextDisabled(""); // render count as "" (not LABEL_DISABLED_CELL) to indicate its not a value for the leak.
				}
				else if ((id == AllocationColumnID::AllocationColumnID_Heap) && (_leak->heap == INVALID_HEAP_PTR)) {
					ImGui::TextDisabled("");// We dont emit LABEL_DISABLED_CELL in a row, only in the headers.
				}
				else if (id == AllocationColumnID::AllocationColumnID_Size)
				{
					ImGui::AddColumnProportionBar(
						group_size ? (float)_leak->sz / (float)group_size : 0.0f,
						&str[0],
						&str[str.size()] // Note: We address past the end of the string which is what ImGui wants.
					);
				}
				else {
					ImGui::TextUnformatted(str.c_str());
				}
			}
		}
	}

	ImGui::PopID();

	return (++pos < end);
}

void AllocationTable::drawMenu()
{
	if (popup_column_enable)
	{
		DEBUGBREAK_ASSERT(session_view.selected_leak != nullptr);

		popup_column_enable = false;

		ImGui::OpenPopup("AllocationsPopup");
	}

	// as we use a modal popup, we can use a static here.
	static uint32_t rename_thread_tid = INVALID_THREAD_ID;

	if (ImGui::BeginPopup("AllocationsPopup"))
	{
#ifdef WONDERLEAK_GUI_TEST
		ui.checks.menu(session_view.selected_leak, snapshot_state.popup_column_id);
#endif
		if (ImGui::MenuItem("Rename Thread...")) {
			rename_thread_tid = session_view.selected_leak->tid;
		}

		if (snapshot_state.popup_column_id != AllocationColumnID::AllocationColumnID_Count)
		{
			if (ImGui::BeginMenu("Add Filter..."))
			{
				auto cell_txt = SnapshotFilter::AllocationColumnIDNames[snapshot_state.popup_column_id];

				auto value_txt = snapshot->getLeakValueString(*session_view.selected_leak, (AllocationColumnID)snapshot_state.popup_column_id);

				for (int fm = FilterMatch::fmBEGIN; fm < FilterMatch::fmEND; fm++)
				{
					auto txt = Util::string_format(
						"If '%s' %s '%s' then...",
						cell_txt,
						SnapshotFilter::FilterMatchNames[fm],
						value_txt.c_str()
					);

					if (ImGui::BeginMenu(txt.c_str()))
					{
						for (int fa = FilterAction::faBEGIN; fa < FilterAction::faEND; fa++)
						{
							if (ImGui::MenuItem(SnapshotFilter::FilterActionNames[fa]))
							{
								snapshot_state.snapshot_filter.items.emplace_back(
									(AllocationColumnID)snapshot_state.popup_column_id,
									(FilterMatch)fm,
									value_txt,
									(FilterAction)fa,
									true
								);

								snapshot_state.snapshot_filter.enabled_count++;

								if (snapshot->filterMemoryLeakGroupsVector(snapshot->getGroupBy(), snapshot_state.snapshot_filter)) {
									snapshot_state.force_leak_sort = true;
								}
							}
						}

						ImGui::EndMenu();
					}
				}

				ImGui::EndMenu();
			}

			ImGui::Separator();
		}

		if (ImGui::MenuItem("Copy Cell Value"))
		{
			auto cell_txt = snapshot->getLeakValueString(*session_view.selected_leak, (AllocationColumnID)snapshot_state.popup_column_id);

			ImGui::SetClipboardText(cell_txt.c_str());
		}

		if (ImGui::MenuItem("Copy Row Comma Seperated Values (CSV)"))
		{
			std::string row_txt;

			for (int id = AllocationColumnID::AllocationColumnID_MIN; id <= AllocationColumnID::AllocationColumnID_MAX; id++)
			{
				if (!snapshot_state.popup_columns_visible[id]) {
					continue;
				}

				auto cell_txt = snapshot->getLeakValueString(*session_view.selected_leak, (AllocationColumnID)id);

				Gui::appendCsvCell(row_txt, cell_txt);
			}

			ImGui::SetClipboardText(row_txt.c_str());
		}

		if (ImGui::MenuItem("Copy Table Comma Seperated Values (CSV)"))
		{
			std::string table_txt;

			for (int id = AllocationColumnID::AllocationColumnID_MIN; id <= AllocationColumnID::AllocationColumnID_MAX; id++)
			{
				if (!snapshot_state.popup_columns_visible[id]) {
					continue;
				}

				if (!table_txt.empty()) {
					table_txt += ',';
				}

				table_txt += SnapshotFilter::AllocationColumnIDNames[id];
			}

			auto& copy_leak_groups = snapshot->getMemoryLeakGroupsVector();
			for (auto& copy_leak_group : copy_leak_groups)
			{
				for (auto& copy_leak : copy_leak_group.second)
				{
					std::string row_txt;

					for (int id = AllocationColumnID::AllocationColumnID_MIN; id <= AllocationColumnID::AllocationColumnID_MAX; id++)
					{
						if (!snapshot_state.popup_columns_visible[id]) {
							continue;
						}

						auto cell_txt = snapshot->getLeakValueString(*copy_leak, (AllocationColumnID)id);

						Gui::appendCsvCell(row_txt, cell_txt);
					}

					if (!table_txt.empty()) {
						table_txt += '\n';
					}

					table_txt += row_txt;
				}
			}

			ImGui::SetClipboardText(table_txt.c_str());
		}

		ImGui::EndPopup();

	} // if (ImGui::BeginPopup("AllocationsPopup

	static std::string rename_thread_name;

	if (rename_thread_tid != INVALID_THREAD_ID)
	{
		if (!ImGui::IsPopupOpen("Rename Thread"))
		{
			auto name = session_view.session->getThreadName(rename_thread_tid);
			if (name != nullptr) {
				rename_thread_name = *name;
			}
			else {
				rename_thread_name.clear();
			}

			ImGui::OpenPopup("Rename Thread");
		}
	}

	if (ImGui::BeginPopupModal("Rename Thread", nullptr, ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_AlwaysAutoResize))
	{
		ImGui::TextUnformatted("Thread Name:");
		ImGui::PushItemWidth(ImGui::GetTextLineHeight() * 20);
		ImGui::InputText("##Thread Name", &rename_thread_name);
		ImGui::PopItemWidth();

		ImGui::BeginDisabled(rename_thread_name.empty());
		if (ImGui::Button("Rename"))
		{
			session_view.session->setThreadName(rename_thread_tid, rename_thread_name);

			for (auto& snap : session_view.session->getSnapshots())
			{
				if (snap->getGroupBy() == AllocationColumnID::AllocationColumnID_ThreadID) {
					snap->rebuildMemoryLeakGroupNames();
				}
			}

			rename_thread_tid = INVALID_THREAD_ID;

			ImGui::CloseCurrentPopup();
		}
		ImGui::EndDisabled();

		ImGui::SameLine();

		if (ImGui::Button("Cancel"))
		{
			rename_thread_tid = INVALID_THREAD_ID;

			ImGui::CloseCurrentPopup();
		}

		ImGui::EndPopup();
	}
}
