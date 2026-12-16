#include "../Common/pch.h"
#include "GuiInternal.h"
#include "GuiWidgets.h"
#include "../../lib/imgui/misc/cpp/imgui_stdlib.h"

static void drawModules(const Gui::Theme& theme, Gui::SessionState& _ss)
{
	if (ImGui::BeginTabItem("Modules"))
	{
		enum ModulesTableColumnID
		{
			ModulesTableColumnID_Name = 0,
			ModulesTableColumnID_Mode,
			ModulesTableColumnID_Base,
			ModulesTableColumnID_Size,
			ModulesTableColumnID_Path,
			ModulesTableColumnID_SymbolType,
			ModulesTableColumnID_SymbolCount,
			ModulesTableColumnID_SymbolPath,
			ModulesTableColumnID_MAX
		};

		static const char* ModulesTableColumnNames[ModulesTableColumnID_MAX] = {
			"Name",
			"Mode",
			"Base",
			"Size",
			"Path",
			"Symbol Type",
			"Symbol Count",
			"Symbol Path"
		};

		if (ImGui::BeginTable(
			"##ModulesTable",
			ModulesTableColumnID_MAX,
			(
				ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_Resizable | ImGuiTableFlags_Sortable | ImGuiTableFlags_RowBg |
				ImGuiTableFlags_ScrollX | ImGuiTableFlags_ScrollY | ImGuiTableFlags_Hideable
				),
			ImVec2(0.0f, 0.0f),
			0.0f)
			)
		{
			for (int id = 0; id < ModulesTableColumnID_MAX; id++)
			{
				int flags = ImGuiTableColumnFlags_None;

				if (id == ModulesTableColumnID_Base) {
					flags |= ImGuiTableColumnFlags_DefaultSort | ImGuiTableColumnFlags_PreferSortDescending;
				}

				ImGui::TableSetupColumn(ModulesTableColumnNames[id], flags, 0.0f, id);
			}

			ImGui::TableSetupScrollFreeze(0, 1); // Make row always visible
			ImGui::TableHeadersRow();

			auto& modules = _ss.session->getModuleVector();

			if (auto sorts_specs = ImGui::TableGetSortSpecs(); sorts_specs && sorts_specs->SpecsCount > 0)
			{
				if (sorts_specs->SpecsDirty && sorts_specs->SpecsCount == 1)
				{
					if (modules.size() > 1)
					{
						std::sort(
							modules.begin(),
							modules.end(),
							[
								ColumnUserID = sorts_specs->Specs[0].ColumnUserID,
								SortDirection = sorts_specs->Specs[0].SortDirection
							](auto& lhs, auto& rhs) -> bool
						{
							auto asscend = (SortDirection == ImGuiSortDirection_Ascending);

							switch (ColumnUserID)
							{
							case ModulesTableColumnID_Name:
								return asscend ? (lhs->name.compare(rhs->name) < 0) : (lhs->name.compare(rhs->name) > 0);
							case ModulesTableColumnID_Mode:
								return asscend ? (lhs->mode < rhs->mode) : (lhs->mode > rhs->mode);
							case ModulesTableColumnID_Base:
								return asscend ? (lhs->base < rhs->base) : (lhs->base > rhs->base);
							case ModulesTableColumnID_Size:
								return asscend ? (lhs->size < rhs->size) : (lhs->size > rhs->size);
								break;
							case ModulesTableColumnID_Path:
								return asscend ? (lhs->path.compare(rhs->path) < 0) : (lhs->path.compare(rhs->path) > 0);
							case ModulesTableColumnID_SymbolType:
							{
								auto s1 = lhs->symbols == nullptr ? SymbolType::stNone : lhs->symbols->getSymbolType();
								auto s2 = rhs->symbols == nullptr ? SymbolType::stNone : rhs->symbols->getSymbolType();
								return asscend ? (s1 < s2) : (s1 > s2);
							}
							case ModulesTableColumnID_SymbolCount:
							{
								auto s1 = lhs->symbols == nullptr ? 0 : lhs->symbols->getSymbolCount();
								auto s2 = rhs->symbols == nullptr ? 0 : rhs->symbols->getSymbolCount();
								return asscend ? (s1 < s2) : (s1 > s2);
							}
							case ModulesTableColumnID_SymbolPath:
							{
								auto s1 = lhs->symbols == nullptr ? "" : lhs->symbols->getFilePath();
								auto s2 = rhs->symbols == nullptr ? "" : rhs->symbols->getFilePath();
								return asscend ? (s1.compare(s2) < 0) : (s1.compare(s2) > 0);
							}
							default:
								break;
							}

							return false;
						}
						);
					}

					sorts_specs->SpecsDirty = false;
				}
			}

			ImGui::PushFont(theme.font_code, theme.code_font_size);

			static bool popup_modinfo_enable = false;

			ImGuiListClipper clipper;

			clipper.Begin(static_cast<int>(modules.size()));

			while (clipper.Step())
			{
				for (auto pos = clipper.DisplayStart; pos < clipper.DisplayEnd; pos++)
				{
					auto& mod = modules.at(static_cast<size_t>(pos));

					DEBUGBREAK_ASSERT(mod != nullptr);

					if (mod == nullptr) {
						continue;
					}

					ImGui::PushID(pos);
					ImGui::TableNextRow();

					ImGui::TableNextColumn();

					if (ImGui::Selectable(mod->name.c_str(), ((_ss.selected_modinfo == mod) ? true : false), ImGuiSelectableFlags_SpanAllColumns)) {
						_ss.selected_modinfo = mod;
					}

					if (ImGui::IsMouseReleased(ImGuiMouseButton_Right) && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenBlockedByPopup))
					{
						_ss.selected_modinfo = mod;
						popup_modinfo_enable = true;
					}

					ImGui::TableNextColumn();
					ImGui::TextUnformatted(mod->getModuleModeName());

					ImGui::TableNextColumn();
					ImGui::Text("0x%" PRIx64, mod->base);

					ImGui::TableNextColumn();
					ImGui::Text("%" PRIu64, mod->size);

					ImGui::TableNextColumn();
					ImGui::TextUnformatted(mod->path.c_str());

					ImGui::TableNextColumn();
					const char* sym_typename = "";
					if (mod->symbols != nullptr)
					{
						sym_typename = mod->symbols->getSymbolTypeName();
						if (sym_typename == nullptr) {
							sym_typename = "";
						}
					}
					ImGui::TextUnformatted(sym_typename);

					ImGui::TableNextColumn();
					if (mod->symbols == nullptr) {
						ImGui::TextUnformatted("");
					}
					else {
						ImGui::Text("%" PRIuPTR, mod->symbols->getSymbolCount());
					}

					ImGui::TableNextColumn();
					if (mod->symbols == nullptr) {
						ImGui::TextUnformatted("");
					}
					else {
						ImGui::TextUnformatted(mod->symbols->getFilePath().c_str());
					}

					ImGui::PopID();
				}
			}

			ImGui::PopFont();

			ImGui::EndTable();

			if (popup_modinfo_enable)
			{
				popup_modinfo_enable = false;

				ImGui::OpenPopup("ModulePopup");
			}

			if (ImGui::BeginPopup("ModulePopup"))
			{
				if (_ss.selected_modinfo != nullptr && ImGui::MenuItem("Locate Module in Explorer...")) {
					Util::locateFile(_ss.selected_modinfo->path);
				}

				ImGui::EndPopup();
			}
		}

		ImGui::EndTabItem();
	}
}

static void rebuildSession(Gui::SessionState& ss)
{
	ss.session->build();
	ss.rebuild_on_ready = false;
	// Rebuilding may change allocation flags and disable the no-source filter.
	for (size_t i = 0; i < ss.snapshot_states.size(); ++i)
	{
		auto& view = ss.snapshot_states[i];
		view.snapshot_filter = ss.session->getSnapshot(i)->getFilter();
		view.force_leak_sort = true;
	}
}

void Gui::rebuildSessions(State& ui)
{
	for (auto& load : ui.pending_loads) {
		load.rebuild_on_ready = true;
	}
	for (auto& ss : ui.sessions)
	{
		// The initial build after profiling will see the new settings. A
		// build already in progress may have read the previous settings.
		if (ss.session->isState(ProfilingState::psProfiling)) {
			continue;
		}
		if (ss.session->isState(ProfilingState::psReady)) {
			rebuildSession(ss);
		}
		else {
			ss.rebuild_on_ready = true;
		}
	}
}

void Gui::drawSession(State& ui, HWND _hwnd, SessionState& _ss)
{
	if (_ss.rebuild_on_ready) {
		rebuildSession(_ss);
	}

	if (_ss.tab_title.empty())
	{
		static int dupe_tab_idx = 0;
		auto name = _ss.session->getTargetName();

		auto base_title = std::move(Util::string_format("%s (%" PRIu32 ")", name.c_str(), _ss.session->getTargetPID()));

		auto tmp_title = base_title;

		// enforce unique tab names as ImGui expects them to be unique (otherwise we would render 1 tab for multiple sessions with the same tab_title).
		for (auto& session : ui.sessions)
		{
			if (session.tab_title.compare(tmp_title) == 0) {
				tmp_title = Util::string_format("%s #%d", base_title.c_str(), ++dupe_tab_idx);
			}
		}

		_ss.tab_title = tmp_title;
	}

	int tab_flags = ImGuiWindowFlags_NoCollapse;

	if (_ss.session->isDirty()) {
		tab_flags |= ImGuiWindowFlags_UnsavedDocument;
	}

	if (ImGui::Begin(_ss.tab_title.c_str(), _ss.enabled.get(), tab_flags))
	{
		if (ui.current_ss != &_ss)
		{
			ui.current_ss = &_ss;

			if (_ss.window_titleW.empty())
			{
				_ss.window_titleW = Util::string2wstring(
					Util::string_format(
						"%s %s - %s (%" PRIu32 ")",
						APPLICATION_TITLE,
						APPLICATION_VERSION_STRING,
						_ss.session->getTargetName().c_str(),
						_ss.session->getTargetPID()
					)
				);
			}

			if (SetWindowTextW(_hwnd, _ss.window_titleW.c_str()) != FALSE) {
				ui.default_window_text = false;
			}
		}

		if (_ss.allocation_stats.empty())
		{
			auto& stats = _ss.session->getWonderLeakStats();

			_ss.allocation_stats = std::move(Util::string_format(
				"Total Allocation Count: %" PRIu64 ". Total Allocation Size: %s.",
				stats.memory_allocation_total.count,
				Util::sz2string(stats.memory_allocation_total.sz).c_str()
			));
		}

		//ImGui::Text(_ss.allocation_stats.c_str());
		ImGui::PushItemWidth(-1.0f);
		ImGui::InputText("##AllocationStats", (char*)_ss.allocation_stats.c_str(), _ss.allocation_stats.size(), ImGuiInputTextFlags_ReadOnly);
		ImGui::PopItemWidth();

		if (ImGui::BeginTabBar("##SessionTabs", ImGuiTabBarFlags_None))
		{
			for (auto& snapshot : _ss.session->getSnapshots())
			{
				auto& snapshot_state = _ss.getSnapshotState(snapshot);

				bool snapshot_open = true;

				// Snapshot names can be repeated or edited. Scope both the tab
				// and its context menu to the same snapshot, selected or not.
				ImGui::PushID(snapshot.get());
				const auto label = snapshot->getSnapshotName() + "###Snapshot";
				auto visible = ImGui::BeginTabItem(label.c_str(), &snapshot_open, ImGuiTabItemFlags_NoPushId);

				auto rename_snapshot_popup = false;

				ImGui::BeginItemPopupAndHover(
					[&rename_snapshot_popup, &snapshot](void)->void
					{
						if (ImGui::MenuItem("Rename Snapshot...")) {
							rename_snapshot_popup = true;
						}
					},
					[&snapshot](void)->void
					{
						ImGui::SetTooltip(
							"%s",
							Util::timestamp2date(snapshot->getSnapshotTimestamp()).c_str()
						);
					}
					);

				static std::string rename_snapshot_name;

				if (rename_snapshot_popup)
				{
					rename_snapshot_name = snapshot->getSnapshotName();

					ImGui::OpenPopup("Rename Snapshot");
				}

				if (ImGui::BeginPopupModal("Rename Snapshot", nullptr, ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_AlwaysAutoResize))
				{
					ImGui::TextUnformatted("Snapshot Name:");
					ImGui::PushItemWidth(ImGui::GetTextLineHeight() * 20);
					ImGui::InputText("##Snapshot Name", &rename_snapshot_name);
					ImGui::PopItemWidth();

					ImGui::BeginDisabled(rename_snapshot_name.empty());
					if (ImGui::Button("Rename"))
					{
						snapshot->setSnapshotName(rename_snapshot_name);

						ImGui::CloseCurrentPopup();
					}
					ImGui::EndDisabled();

					ImGui::SameLine();

					if (ImGui::Button("Cancel"))
					{
						ImGui::CloseCurrentPopup();
					}

					ImGui::EndPopup();
				}

				if (visible)
				{
					_ss.selectSnapshot(snapshot);

					auto current_group_by = snapshot->getGroupBy();

					ImGui::Text("Group By:");

					ImGui::SameLine();

					ImGui::PushItemWidth(144.0f);
					if (ImGui::BeginCombo("##GroupBy", SnapshotFilter::AllocationColumnIDNames[current_group_by]))
					{
						for (int id = AllocationColumnID::AllocationColumnID_MIN; id <= AllocationColumnID::AllocationColumnID_MAX; id++)
						{
							if (id == AllocationColumnID::AllocationColumnID_Count) {
								continue; // dont allow group by count
							}

							ImGui::PushID(id);

							if (ImGui::Selectable(SnapshotFilter::AllocationColumnIDNames[id], id == current_group_by))
							{
								if (snapshot->filterMemoryLeakGroupsVector(static_cast<AllocationColumnID>(id), snapshot_state.snapshot_filter)) {
									snapshot_state.force_leak_sort = true;
								}
							}

							ImGui::PopID();
						}

						ImGui::EndCombo();
					}
					ImGui::PopItemWidth();

					ImGui::SameLine();

					if ((snapshot_state.snapshot_filter_total_count != snapshot_state.snapshot_filter.items.size()) ||
						(snapshot_state.snapshot_filter_enabled_count != snapshot_state.snapshot_filter.enabled()))
					{
						snapshot_state.snapshot_filter_total_count = snapshot_state.snapshot_filter.items.size();

						snapshot_state.snapshot_filter_enabled_count = snapshot_state.snapshot_filter.enabled();

						snapshot_state.snapshot_filter_title = Util::string_format("Filters (%" PRIu64 "/%" PRIu64 ")", snapshot_state.snapshot_filter_enabled_count, snapshot_state.snapshot_filter_total_count);
					}

					if (ImGui::Button(snapshot_state.snapshot_filter_title.c_str()))
					{
						snapshot_state.snapshot_filter_tmp = snapshot_state.snapshot_filter;

						ImGui::OpenPopup("Filters");
					}

					ImGui::SetNextWindowSize(ImVec2(ImGui::GetTextLineHeight() * 24, ImGui::GetTextLineHeight() * 27), ImGuiCond_Once);

					ImGui::SetNextWindowSizeConstraints(ImVec2(ImGui::GetTextLineHeight() * 24, -1), ImVec2(FLT_MAX, -1));

					if (ImGui::BeginPopupModal("Filters", nullptr, ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoCollapse))
					{
						ImGui::TextUnformatted("Filter items that match this condition:");

						drawFilters(snapshot_state.snapshot_filter_tmp, snapshot_state.filter);

						if (ImGui::Button("Reset All Filters")) {
							snapshot_state.snapshot_filter_tmp = Settings::get().getCoreDefaultSnapshotFilter();
						}

						ImGui::SameLine();

						if (ImGui::Button("Save All Filters as Default Filters")) {
							Settings::get().setCoreDefaultSnapshotFilter(snapshot_state.snapshot_filter_tmp);
						}

						ImGui::Separator();

						if (actionButton("Apply"))
						{
							if (snapshot->filterMemoryLeakGroupsVector(snapshot->getGroupBy(), snapshot_state.snapshot_filter_tmp))
							{
								snapshot_state.snapshot_filter = snapshot_state.snapshot_filter_tmp;

								snapshot_state.force_leak_sort = true;
							}

							ImGui::CloseCurrentPopup();
						}

						ImGui::SameLine();

						if (ImGui::Button("Cancel")) {
							ImGui::CloseCurrentPopup();
						}

						ImGui::EndPopup();
					}

					if (!snapshot->isCompared())
					{
						ImGui::SameLine();

						ImGui::Text("Compare To:");

						ImGui::SameLine();

						bool bailout = false;

						bool has_several_snapshots = (_ss.session->countSnapshots() > 1);

						ImGui::BeginDisabled(!has_several_snapshots);
						ImGui::PushItemWidth(256.0f);
						if (ImGui::BeginCombo("##CompareTo", ""))
						{
							for (auto& snapshot2 : _ss.session->getSnapshots())
							{
								if (snapshot == snapshot2) {
									continue;
								}

								if (snapshot2->isCompared()) {
									continue;
								}

								ImGui::PushID(&snapshot2);

								if (ImGui::Selectable(snapshot2->getSnapshotName().c_str(), false))
								{
									_ss.session->compare(snapshot, snapshot2);

									// Note: As we iterate over snapshots using auto& both snapshot and snapshot2
									// may now be destroyed as the shared_ptr in the resized vector may be destroyed
									// so the refs we hold will be dangling (but the Session* itself wont have been
									// destroyed).

									// Note: we may have resized the session snapshot vector, which we are iterating over
									// in a range based for loop above, we cannot continue to iterate so we must bail out.

									bailout = true;

									ImGui::PopID();
									break;
								}

								ImGui::PopID();
							}

							ImGui::EndCombo();
						}
						ImGui::PopItemWidth();
						ImGui::EndDisabled();

						if (bailout)
						{
							ImGui::EndTabItem();
							ImGui::PopID();
							break;
						}
					}
					drawAllocations(ui, _ss, snapshot_state);

					ImGui::EndTabItem();

				} // if (ImGui::BeginTabItem( snapshot
				ImGui::PopID();

				if (!snapshot_open)
				{
					if (MessageBoxW(
						_hwnd,
						L"Are you sure you want to destroy this snapshot?",
						Util::string2wstring(Util::string_format(APPLICATION_TITLE " - %s", snapshot->getSnapshotName().c_str())).c_str(),
						MB_YESNO | MB_ICONQUESTION
					) == IDYES)
					{
						// As snapshot is a reference to the shared ptr in the session, we copy it here to inc the
						// ref count so destroy() below wont actually destroy the object until we loose scope here.
						std::shared_ptr<Snapshot> snapshot_ptr = snapshot;

						if (_ss.session->destroy(snapshot_ptr))
						{
							_ss.eraseSnapshotState(snapshot_ptr);

							// we can no longer iterate with our range based for loop, so we must break out.
							break;
						}
					}
				}

			} // for( snapshot
			drawModules(ui.theme, _ss);

			ImGui::EndTabBar();
		}
	}

	ImGui::End();
}
