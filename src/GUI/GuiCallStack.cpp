#include "../Common/pch.h"
#include "GuiInternal.h"
#include "GuiWidgets.h"
#include "hosted.h"

static void drawFrameMenu(Gui::State& ui, HWND _hwnd, TRACE_BACKTRACE* bt, size_t i,
	ModuleInfo* modinfo, int callstack_popup_id, const bool* callstack_popup_columns_visible)
{
#ifdef WONDERLEAK_GUI_TEST
	ui.checks.stack_menu = i == ui.checks.expected_frame && callstack_popup_id == CallstackTableColumnID_Symbol;
#endif

	std::string src_file = ui.current_ss->src_path;

	SourceLang src_lang = SourceLang::slUnknown;

	auto can_ignore = (
		// we only allow modifying source files from non external modules
		!ui.current_ss->src_external &&
		// we expect a 1-based line number so we know where to modify
		(ui.current_ss->src_lineno != INVALID_SRCLINE_NUMBER) &&
		// we can only modify a file the we can access
		Symbols::srcFileResolve(src_file, src_lang) &&
		// we can only modify a source file for a language we support
		(src_lang != SourceLang::slUnknown)
		);

	if (ImGui::MenuItem("Mark Source Line as Ignore", nullptr, false, can_ignore))
	{
		// XXX: display first time warning that this modifies source?

		if (Symbols::srcFileSetIgnore(src_file, src_lang, ui.current_ss->src_lineno))
		{
			// as we have edited the source file in-app we reload it here
			// to avoid asking the user.
			auto source_it = ui.source_map.find(ui.current_ss->src_path);

			if (source_it != ui.source_map.end())
			{
				if (source_it->second.load())
				{
					auto editor = source_it->second.getTextEditor();
					if (editor != nullptr) {
						editor->SetPalette(ui.theme.editor_palette);
					}
				}
			}

			// As we may have changed what allocations are now flagged as ignore, we must
			// rebuild all snapshots to account for this. Many allocations may be effected,
			// not just the currently selected allocation.

			Gui::rebuildSessions(ui);

			// if the selected allocation has now been flagged as ignore then clear it.
			if ((ui.current_ss->selected_leak->flags & LEAK_FLAGS_IGNORE_VIA_SRC) == LEAK_FLAGS_IGNORE_VIA_SRC) {
				ui.current_ss->selected_leak = nullptr;
			}
		}
		else
		{
			auto msg = Util::string_format("Failed to mark source file: %s:%" PRIu32, src_file.c_str(), ui.current_ss->src_lineno);

			MessageBoxW(_hwnd, Util::string2wstring(msg).c_str(), _T(APPLICATION_TITLE) L" - Mark source line as ignore", MB_OK | MB_ICONERROR);
		}
	}

	auto can_open = (
		// we only open a file that we can ignore (as we know we can access this file)
		can_ignore ||
		// *or* a file the we can access
		Symbols::srcFileResolve(src_file, src_lang)
		);

	if (ImGui::MenuItem("Open Source File in External Editor...", nullptr, false, can_open))
	{
		auto cmd = Settings::get().getUIExternalEditor();
		if (!cmd.empty())
		{
			Util::replace(cmd, WONDERLEAK_EXTERNAL_EDITOR_SOURCE_PATH, src_file);

			Util::replace(cmd, WONDERLEAK_EXTERNAL_EDITOR_SOURCE_LINE, std::to_string(ui.current_ss->src_lineno));

			Util::runCommand(cmd);
		}
	}

	if (ImGui::BeginMenu("Add Filter..."))
	{
		AllocationColumnID anyall[2] = { AllocationColumnID_AnyBacktraceHint, AllocationColumnID_AllBacktraceHint };

		switch (callstack_popup_id)
		{
		case 0:
			anyall[0] = AllocationColumnID_AnyBacktraceHint;
			anyall[1] = AllocationColumnID_AllBacktraceHint;
			break;
		case 1:
			anyall[0] = AllocationColumnID_AnyBacktraceModule;
			anyall[1] = AllocationColumnID_AllBacktraceModule;
			break;
		case 2:
			anyall[0] = AllocationColumnID_AnyBacktraceSymbol;
			anyall[1] = AllocationColumnID_AllBacktraceSymbol;
			break;
		case 3:
			anyall[0] = AllocationColumnID_AnyBacktraceSource;
			anyall[1] = AllocationColumnID_AllBacktraceSource;
			break;
		default:
			DEBUGBREAK_ASSERT(0);
			break;
		}

		for (int x = 0; x < ARRAYSIZE(anyall); x++)
		{
			auto cell_txt = SnapshotFilter::AllocationColumnIDNames[anyall[x]];

			auto txt1 = Util::string_format(
				"If '%s'...",
				cell_txt
			);

			if (ImGui::BeginMenu(txt1.c_str()))
			{
				auto value_txt = ui.current_ss->session->getCallStackValue(callstack_popup_id, bt->backtrace[i], modinfo);

				for (int fm = FilterMatch::fmBEGIN; fm < FilterMatch::fmEND; fm++)
				{
					auto txt2 = Util::string_format(
						"%s '%s' then...",
						SnapshotFilter::FilterMatchNames[fm],
						value_txt.c_str()
					);

					if (ImGui::BeginMenu(txt2.c_str()))
					{
						auto& snapshot_state = ui.current_ss->getSnapshotState(ui.current_ss->selected_snapshot);

						for (int fa = FilterAction::faBEGIN; fa < FilterAction::faEND; fa++)
						{
							if (ImGui::MenuItem(SnapshotFilter::FilterActionNames[fa]))
							{
								snapshot_state.snapshot_filter.items.emplace_back(
									anyall[x],
									(FilterMatch)fm,
									value_txt,
									(FilterAction)fa,
									true
								);

								snapshot_state.snapshot_filter.enabled_count++;

								if (ui.current_ss->selected_snapshot->filterMemoryLeakGroupsVector(
									ui.current_ss->selected_snapshot->getGroupBy(),
									snapshot_state.snapshot_filter
								)) {
									snapshot_state.force_leak_sort = true;
								}
							}
						}

						ImGui::EndMenu();
					}
				}

				ImGui::EndMenu();
			}
		}

		ImGui::EndMenu();
	}

	ImGui::Separator();

	if (ImGui::MenuItem("Copy Cell Value"))
	{
		auto cell_txt = ui.current_ss->session->getCallStackValue(callstack_popup_id, bt->backtrace[i], modinfo);

		ImGui::SetClipboardText(cell_txt.c_str());
	}

	if (ImGui::MenuItem("Copy Row Comma Separated Values (CSV)"))
	{
		std::string row_txt;

		for (int id = 0; id < CallstackTableColumnID_MAX; id++)
		{
			if (!callstack_popup_columns_visible[id]) {
				continue;
			}

			auto cell_txt = ui.current_ss->session->getCallStackValue(id, bt->backtrace[i], modinfo);

			Gui::appendCsvCell(row_txt, cell_txt);
		}

		ImGui::SetClipboardText(row_txt.c_str());
	}

	if (ImGui::MenuItem("Copy Table Comma Separated Values (CSV)"))
	{
		std::string table_txt;

		for (int id = 0; id < CallstackTableColumnID_MAX; id++)
		{
			if (!callstack_popup_columns_visible[id]) {
				continue;
			}

			if (!table_txt.empty()) {
				table_txt += ',';
			}

			table_txt += CallstackColumnNames[id];
		}

		ModuleInfo* prev_modinfo2 = nullptr;

		for (size_t i2 = 0; i2 < bt->count; i2++)
		{
			std::string row_txt;

			auto backtrace_va2 = bt->backtrace[i2];

			auto modinfo2 = ui.current_ss->session->getModule(backtrace_va2, prev_modinfo2);

			if (modinfo2 != nullptr) {
				prev_modinfo2 = modinfo2;
			}

			// Note: We may not have a modinfo2 for JITted code.

			for (int id = 0; id < CallstackTableColumnID_MAX; id++)
			{
				if (!callstack_popup_columns_visible[id]) {
					continue;
				}

				auto cell_txt = ui.current_ss->session->getCallStackValue(id, backtrace_va2, modinfo2);

				Gui::appendCsvCell(row_txt, cell_txt);
			}

			if (!table_txt.empty()) {
				table_txt += '\n';
			}

			table_txt += row_txt;
		}

		ImGui::SetClipboardText(table_txt.c_str());

	} // if (ImGui::MenuItem("Copy Table Value
}

void Gui::drawCallStack(State& ui, HWND _hwnd)
{
	if (!ui.show_window_backtrace) {
		return;
	}

	if (ImGui::Begin("Call Stack", ui.hosted ? nullptr : &ui.show_window_backtrace, ImGuiWindowFlags_NoCollapse))
	{
		if (ImGui::BeginTable(
			"##Call Stack",
			CallstackTableColumnID_MAX,
			ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_Resizable | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollX | ImGuiTableFlags_ScrollY | ImGuiTableFlags_Hideable,
			ImVec2(-FLT_MIN, -FLT_MIN - ImGui::GetTextLineHeight() * 2),
			0.0f
		)
			)
		{
			do
			{
				auto viewport = ImGui::GetMainViewport();

				// we / 2 as we split the viewpot into two dock sites.
				// we then /3 as we have 3 default columns visible.
				auto column_width = ((viewport->WorkSize.x / 2.0f) / 3.0f);

				for (int id = 0; id < CallstackTableColumnID_MAX; id++)
				{
					int flags = ImGuiTableColumnFlags_None;

					if (id == CallstackTableColumnID_Hint) {
						flags |= ImGuiTableColumnFlags_DefaultHide;
					}
					else if (id == CallstackTableColumnID_Source) {
						column_width *= 2.0f;// we make this bigger as we _ScrollX and source paths are typically large.
					}

					ImGui::TableSetupColumn(CallstackColumnNames[id], flags, column_width);
				}

				ImGui::TableSetupScrollFreeze(0, 1);
				ImGui::TableHeadersRow();

				if (ui.current_ss == nullptr) {
					break;
				}

				if (ui.current_ss->session == nullptr) {
					break;
				}

				if (ui.current_ss->selected_snapshot == nullptr) {
					break;
				}

				if (ui.current_ss->selected_leak == nullptr) {
					break;
				}

				auto bt = ui.current_ss->session->getBacktrace(ui.current_ss->selected_leak->hash);
				// If something went wrong in WonderLeakHook, we may see no backtrace data (someting
				// corrupted our metadata or uiser disabled backtraces).
				if (bt == nullptr) {
					break;
				}

				ImGui::PushFont(ui.theme.font_code, ui.theme.code_font_size);

#ifdef WONDERLEAK_GUI_TEST
				ui.checks.stack = bt->count > 0;
#endif
				bool prev_was_external = false;

				ModuleInfo* prev_modinfo = nullptr;

				bool displayed_popup = false;

				for (size_t i = 0; i < bt->count; i++)
				{
					bool external = false;

					auto modinfo = ui.current_ss->session->getModule(bt->backtrace[i], prev_modinfo);

					// We may not have a module for JITted code.
					if (modinfo == nullptr)
					{
						ImGui::PushID((int)i);
						ImGui::TableNextRow();

						bool first_column = true;
						for (int id = 0; id < CallstackTableColumnID_MAX; id++)
						{
							if (ImGui::TableNextColumn())
							{
								if (first_column)
								{
									first_column = false;
									ImGui::Selectable("##UnknownFrame", false, ImGuiSelectableFlags_SpanAllColumns);
									ImGui::SameLine();
								}

								auto cell_txt = ui.current_ss->session->getCallStackValue(id, bt->backtrace[i], nullptr);
								ImGui::TextUnformatted(cell_txt.c_str());
							}
						}
						ImGui::PopID();

						continue;
					}

					prev_modinfo = modinfo;

					external = modinfo->external;

					static auto emit_external_row = [](int _id)->void
					{
						ImGui::PushID(_id);

						ImGui::TableNextRow();

						for (int id = 0; id < CallstackTableColumnID_MAX; id++)
						{
							if (ImGui::TableNextColumn()) {
								ImGui::TextDisabled((id == CallstackTableColumnID_Module ? LABEL_MODULE_EXTERNAL : ""));
							}
						}

						ImGui::SameLine();

						ImGui::Selectable("##ExternalFrames", false, ImGuiSelectableFlags_SpanAllColumns);

						ImGui::PopID();
					};

					if (external && !ui.viewexternal_enabled)
					{
						prev_was_external = true;

						if ((i + 1) >= bt->count) {
							emit_external_row((int)i + 1);
						}

						continue;
					}

					if (prev_was_external)
					{
						prev_was_external = false;

						emit_external_row((int)i - 1);
					}

					ImGui::PushID((int)i);

					ImGui::TableNextRow();

					static int callstack_popup_id = 0;
					static bool callstack_popup_enabled = false;
					static bool callstack_popup_columns_visible[CallstackTableColumnID_MAX] = { false };
					bool emitted_selectable = false;
					bool selected = false;

					for (int id = 0; id < CallstackTableColumnID_MAX; id++)
					{
						if (ImGui::TableNextColumn())
						{
							if (!emitted_selectable)
							{
								emitted_selectable = true;
								selected = ImGui::Selectable("##Frame", ui.current_ss->selected_backtrace_idx == i, ImGuiSelectableFlags_SpanAllColumns);
#ifdef WONDERLEAK_GUI_TEST
								ui.checks.stackRow(i);
#endif
								const int column = contextMenuColumn();
								if (column >= 0)
								{
									callstack_popup_id = column;
									callstack_popup_enabled = true;
									selected = true;

									for (int id2 = 0; id2 < CallstackTableColumnID_MAX; id2++) {
										callstack_popup_columns_visible[id2] = (ImGui::TableGetColumnFlags(id2) & ImGuiTableColumnFlags_IsEnabled);
									}
								}
								if (selected) {
									ui.current_ss->selected_backtrace_idx = i;
								}

								ImGui::SameLine();
							}
							auto cell_txt = ui.current_ss->session->getCallStackValue(id, bt->backtrace[i], modinfo);

							if (external) {
								ImGui::TextDisabled("%s", cell_txt.c_str());
							}
							else {
								ImGui::TextUnformatted(cell_txt.c_str());
							}
						}
					}

					if (selected)
					{
						do
						{
							// Never offer a source action for the previously selected frame.
							ui.current_ss->src_path.clear();
							ui.current_ss->src_lineno = INVALID_SRCLINE_NUMBER;
							ui.current_ss->src_scrolled = true;

							if (!Settings::get().getSymbolsDisplaySourceFiles()) {
								break;
							}

							const std::string* logical_src_file = nullptr;
							const std::string* physical_src_file = nullptr;
							uint32_t src_lineno = INVALID_SRCLINE_NUMBER;

							if (!ui.current_ss->session->getSymbolSrcLine(modinfo->symbols.get(), bt->backtrace[i], logical_src_file, physical_src_file, src_lineno)) {
								break;
							}

							if (physical_src_file == nullptr) {
								break;
							}

							if (physical_src_file->empty()) {
								break;
							}

							ui.current_ss->src_path = *physical_src_file;
							ui.current_ss->src_lineno = src_lineno;
							ui.current_ss->src_scrolled = false;
							ui.current_ss->src_external = modinfo->external;

							if (ui.hosted) {
								hosted_open(ui.current_ss->src_path, ui.current_ss->src_lineno);
							}

						} while (0);

					} // if( selected

					if (callstack_popup_enabled)
					{
						callstack_popup_enabled = false;

						ImGui::OpenPopup("##CallstackPopup");
					}

					// to avoid setting callstack_popup_visible to false after the popup has been displayed for
					// a preceeding column, we use displayed_popup to avoid checking. We want callstack_popup_visible
					// to prevent the source window taking focus which will close our popup unexpectadly.
					if (!displayed_popup)
					{
						ui.callstack_popup_visible = ImGui::BeginPopup("##CallstackPopup");

						if (ui.callstack_popup_visible)
						{
							displayed_popup = true;
							drawFrameMenu(ui, _hwnd, bt, i, modinfo, callstack_popup_id, callstack_popup_columns_visible);
							ImGui::EndPopup();

						} // if (ImGui::BeginPopup("CallstackPopup
					}
					ImGui::PopID();

				} // for (size_t i = 0; i < bt->count

				ImGui::PopFont();

			} while (0);

			ImGui::EndTable();

		} // if (ImGui::BeginTable("##Backtrace"

		ImGui::Checkbox("View External Modules", &ui.viewexternal_enabled);

		ImGui::SameLine();

		if (ImGui::Checkbox("Demangle Names", &ui.demangle_enabled)) {
			Settings::get().setCoreDemangle(ui.demangle_enabled);
		}

	} // if (ImGui::Begin("Call Stack

	ImGui::End();
}
