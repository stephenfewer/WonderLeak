#include "../../src/Common/pch.h"
#include "../../src/GUI/GuiInternal.h"
#include "../../src/GUI/GuiWidgets.h"
#include "../../src/GUI/gui.h"
#include "../../src/GUI/hosted.h"
#include "../../src/GUI/NewSessionConfig.h"
#include "imgui_internal.h"
#include <set>

void Gui::GuiChecks::require(bool _condition, const char* _description) const
{
	if (!_condition)
	{
		fprintf(stderr, "GUI check failed at step %d: %s\n", step, _description);
		fflush(stderr);
		ExitProcess(1);
	}
}

void Gui::GuiChecks::group(uint64_t _id)
{
	if (step == 3 && group_pos.x == 0 && ImGui::IsItemVisible())
	{
		group_id = _id;
		group_pos = ImGui::GetItemRectMin();
		group_pos.x = ImGui::GetCurrentTable()->Columns[1].WorkMinX + 8;
		group_pos.y += ImGui::GetTextLineHeight() / 2;
	}
	if (step == 14 && group_id == _id) {
		++collapsed_headers;
	}
}

void Gui::GuiChecks::cell(const SnapshotMemoryLeak* _leak)
{
	if (step == 8 && !expected && ImGui::IsItemVisible())
	{
		cell_pos = ImGui::GetItemRectMin();
		cell_pos.x = ImGui::GetCurrentTable()->Columns[AllocationColumnID_AllocationID].WorkMinX + 8;
		cell_pos.y += ImGui::GetTextLineHeight() / 2;
		expected = _leak;
	}
}

void Gui::GuiChecks::menu(const SnapshotMemoryLeak* _leak, int _column)
{
	matched = expected && expected == _leak && _column == AllocationColumnID_AllocationID;
}

void Gui::GuiChecks::stackRow(size_t _index)
{
	if (step == 15 && expected_frame == MAXSIZE_T && ImGui::IsItemVisible())
	{
		stack_pos.x = ImGui::GetCurrentTable()->Columns[CallstackTableColumnID_Symbol].WorkMinX + 8;
		stack_pos.y = ImGui::GetItemRectMin().y + ImGui::GetTextLineHeight() / 2;
		expected_frame = _index;
	}
}

void Gui::GuiChecks::input(bool _hosted)
{
	if (live || _hosted || step < 4 || step > 28) {
		return;
	}

	auto& io = ImGui::GetIO();
	io.ConfigInputTrickleEventQueue = false;
	if (step == 27 || step == 28)
	{
		// Keep test data out of the system clipboard.
		ImGui::GetPlatformIO().Platform_SetClipboardTextFn = [](ImGuiContext*, const char* text) {
			copied = text;
		};
		io.AddKeyEvent(ImGuiMod_Ctrl, step == 27);
		io.AddKeyEvent(ImGuiKey_C, step == 27);
		return;
	}
	auto pos = step < 9 ? group_pos : (step < 16 ? cell_pos : stack_pos);
	io.AddMousePosEvent(pos.x, pos.y);
	if (step == 5 || step == 6) {
		io.AddKeyEvent(ImGuiKey_Space, step == 5);
	}
	if (step == 10 || step == 11 || step == 17 || step == 18) {
		io.AddMouseButtonEvent(ImGuiMouseButton_Right, step == 10 || step == 17);
	}
	if (step == 13 || step == 14 || step == 20 || step == 21) {
		io.AddKeyEvent(ImGuiKey_Escape, step == 13 || step == 20);
	}
}

bool Gui::GuiChecks::visible(const char* _name)
{
	const auto* window = ImGui::FindWindowByName(_name);
	return window && window->Active && !window->Hidden;
}

void Gui::GuiChecks::hosted(State& ui, HWND _hwnd)
{
	if (step == 0)
	{
		if (!visible("New Session") || ui.theme.hosted_colors.empty() || ui.theme.hosted_colors_dirty) {
			return;
		}
		require(GetParent(_hwnd) != nullptr && (GetWindowLongW(_hwnd, GWL_STYLE) & WS_CHILD), "embedded child");
		require(visible("Memory") && visible("Call Stack") && !visible("Log"), "hosted layout");
		require(ui.new_session_config->command_line == "hosted argument", "NewSessionCustom payload");
		ui.show_window_new = false;
		auto log_worker = [](int id) {
			for (int i = 0; i < 8; ++i) {
				gui_log(LogLevel::status, Util::string_format("worker %d %d", id, i));
			}
		};
		std::thread first(log_worker, 1);
		std::thread second(log_worker, 2);
		first.join();
		second.join();
		gui_log(LogLevel::status, "hosted ready");
		++step;
		return;
	}

	if (!visible("Settings...") || ui.theme.hosted_colors_dirty || ImGui::GetFrameCount() < 6) {
		return;
	}
	auto& io = ImGui::GetIO();
	require(io.DisplaySize.x == 1024 && io.DisplaySize.y == 720, "host resize");
	require(gui_test_buffer_size(1024, 720), "resized Direct3D back buffer");
	require(ImGui::GetColorU32(ImGuiCol_TabSelected) == IM_COL32(17, 34, 51, 255), "active VS tab");
	require(ImGui::GetColorU32(ImGuiCol_TabDimmed) == IM_COL32(68, 85, 102, 255), "inactive VS tab");
	require(ImGui::GetColorU32(ImGuiCol_TabDimmedSelected) == IM_COL32(119, 136, 153, 255), "selected inactive VS tab");
	require(ImGui::GetColorU32(ImGuiCol_NavCursor) == IM_COL32(1, 2, 3, 255), "navigation color");
	hosted_open("source.cpp", 20);
	done = true;
}

void Gui::GuiChecks::profile(State& ui)
{
	if (!target)
	{
		auto& config = *ui.new_session_config;
		require(config.isValid() && config.command_line.find("/gui_wait") != std::string::npos, "explicit live fixture");
		target = std::make_shared<Session>(config.target_application, config.command_line,
			config.working_directory, config.enviroment_variables, config.options, nullptr);
		require(target->start(nullptr, nullptr), "start fixture");
		ui.sessions.emplace_back(target);
		ui.show_window_new = false;
		live = true;
		return;
	}
	if (target->isState(ProfilingState::psProfiling))
	{
		// A buffer exists before the target has initialized the profiler.
		const auto& samples = ui.sessions.back().profiling.memory_allocation_current_count.data;
		if (samples.empty() || samples.back().second <= 0 || target->hasJobs()) {
			return;
		}
		if (!requested && !cancel)
		{
			rebuildSessions(ui);
			require(target->isState(ProfilingState::psProfiling), "settings rebuild leaves running target alone");
			save_response = IDNO;
			require(!gui_quitting(nullptr), "quit cannot save or discard a running session");
			save_response = IDCANCEL;
			target->snapshot();
			requested = true;
			return;
		}
		target->stopAndWait(!cancel);
		if (cancel) {
			done = true;
		}
		return;
	}
	if (!target->isState(ProfilingState::psReady)) {
		return;
	}
	require(requested, "snapshot requested");
	require(target->countSnapshots() >= 2, "manual and final snapshots");
	if (!ui.current_ss) {
		return;
	}
	if (step++ == 0)
	{
		target->getSnapshot(1)->setSnapshotName(target->getSnapshot(0)->getSnapshotName());
		auto idx = target->compare(target->getSnapshot(0), target->getSnapshot(1));
		require(target->getSnapshot(idx)->isCompared(), "compare live snapshots");
		ui.current_ss->getSnapshotState(target->getSnapshot(idx));
	}
	if (step == 5)
	{
		auto* window = ImGui::FindWindowByName(ui.current_ss->tab_title.c_str());
		auto* tabs = ImGui::GetCurrentContext()->TabBars.GetByKey(window->GetID("##SessionTabs"));
		require(tabs && static_cast<size_t>(tabs->Tabs.Size) == target->countSnapshots() + 1,
			"distinct tabs for identically named snapshots and Modules");

		// Save an untitled session while a different tab is active.
		auto* background = ui.current_ss;
		require(background->session == target && target->getSessionFile().empty(), "untitled session");
		require(!gui_quitting(nullptr) && target->isDirty(), "cancel quit preserves unsaved session");
		ui.current_ss = &ui.sessions.emplace_front(std::make_shared<Session>());
		require(saveSession(nullptr, background), "save background session");
		require(ui.current_ss->session->getSessionFile().empty() && target->getSessionFile() == roundtrip_file,
			"Save As targets the requested tab");
		ui.current_ss = background;
		ui.sessions.pop_front();

		std::atomic<bool> abort_load = false;
		auto loaded = Session::load(roundtrip_file, abort_load);
		require(loaded && loaded->countSnapshots() == target->countSnapshots(), "reload");
		target.reset();
		cancel = true;
	}
}

void Gui::GuiChecks::desktop(State& ui)
{
	if (step > 33)
	{
		// Allow each popup to finish its first frame before inspecting it.
		if (step == 35)
		{
			require(visible("Release Notes") && ui.document_text.find("Version " APPLICATION_VERSION_STRING) == 0,
				"current release notes");
			ImGui::ActivateItemByID(ImGui::FindWindowByName("Release Notes")->GetID("Close"));
		}
		if (step == 37) {
			ui.show_popup_about = true;
		}
		if (step == 39 || step == 43)
		{
			require(visible("About..."), "About dialog");
			ImGui::ActivateItemByID(ImGui::FindWindowByName("About...")->GetID(
				step == 39 ? "MIT License" : "Third Party Licenses"));
		}
		if (step == 41)
		{
			require(visible("MIT License") && ui.document_text.find("Permission is hereby granted") != std::string::npos,
				"MIT license text");
			ImGui::ActivateItemByID(ImGui::FindWindowByName("MIT License")->GetID("Close"));
		}
		if (step == 45)
		{
			require(visible("Third Party Licenses") && ui.document_text.find("github.com/ocornut/imgui") != std::string::npos,
				"third-party notices");
			done = true;
		}
		++step;
		return;
	}

	if (!ui.pending_loads.empty() || !ui.current_ss || !ui.current_ss->selected_snapshot) {
		return;
	}
	auto& ss = *ui.current_ss;
	auto snapshot = ss.selected_snapshot;
	if (step == 3)
	{
		std::string row;
		appendCsvCell(row, "");
		appendCsvCell(row, "ordinary");
		appendCsvCell(row, "a,b");
		appendCsvCell(row, "a\"b");
		appendCsvCell(row, "a\r\nb");
		require(row == "\"\",ordinary,\"a,b\",\"a\"\"b\",\"a\r\nb\"", "CSV field boundaries");

		SnapshotFilter filters;
		FilterItem edit(AllocationColumnID_Size, fmLessThan, "1", faExclude, false);
		edit.cached_uint64_t.cached = fcCached;
		edit.cached_uint64_t.value = 1;
		edit.value = "32";
		addFilter(filters, edit);
		require(filters.isValid() && filters.enabled() == 1 && filters.items.front().value == "32" &&
			filters.items.front().cached_uint64_t.cached == fcNone, "add edited copy of disabled filter");

		require(group_pos.x > 0, "group bounds");
		require(visible("Memory"), "memory dock");
		require(visible("Call Stack"), "call stack dock");
		std::set<std::string> titles;
		for (const auto& tab : ui.sessions) {
			require(!tab.tab_title.empty() && titles.insert(tab.tab_title).second, "distinct session tabs");
		}
		const auto& stats = ss.session->getWonderLeakStats();
		if (ss.session->getSessionFile().find("WonderLeak_1_4_0_x64.wdls") != std::string::npos) {
			require(stats.memory_allocation_total.count == 737 && stats.memory_allocation_total.sz == 184521, "fixture totals");

			// Draw both loads before collecting either result, even on a fast disk.
			auto& first = ui.pending_loads.emplace_back(ss.session->getSessionFile());
			auto& second = ui.pending_loads.emplace_back(ss.session->getSessionFile());
			bool animating = false;
			drawLoading(ui, animating);
			require(animating && first.cancel_id && second.cancel_id && first.cancel_id != second.cancel_id,
				"distinct Cancel buttons for two loads of the same file");
			cancelLoads(ui);
			require(ui.pending_loads.empty() && ui.sessions.size() == 1, "cancel pending load");

			// A canceled session before the active tab must not move that tab.
			std::atomic<bool> abort_load = false;
			auto empty = Session::load(ss.session->getSessionFile(), abort_load);
			require(empty && empty->isState(ProfilingState::psReady), "second session");
			empty->clear();
			ui.sessions.emplace_front(std::move(empty));
			closeSessions(ui, nullptr);
			require(ui.sessions.size() == 1 && ui.current_ss == &ui.sessions.front() &&
				ui.current_ss->selected_snapshot == snapshot, "active tab survives closing an earlier session");

			// TestGUI runs in a private work directory.
			const char* reload_path = "source-reload.cpp";
			std::ofstream(reload_path, std::ios::binary) << std::string(1024 * 1024, 'x') << "\r\nline\r\n";
			SourceFile source(reload_path);
			require(source.load(), "load large source");
			auto lines = source.getTextEditor()->GetTextLines();
			require(lines.size() == 3 && lines[0].size() == 1024 * 1024 && lines[1] == "line" && lines[2].empty(),
				"source lines preserve CRLF boundaries and final empty line");
			source.updateSyntaxHighlighting(true);
			require(!source.getTextEditor()->IsColorizerEnabled(), "settings keep large-source highlighting disabled");
			std::ofstream(reload_path, std::ios::trunc).close();
			require(!source.load() && !source.isValid() && !source.getTextEditor(), "failed reload invalidates editor");
		}
	}
	if (step == 8) {
		require(expected != nullptr, "Space expands a visible group");
	}
	if (step == 13)
	{
		require(matched && ss.selected_leak == expected, "allocation context menu and selection");
		ss.open_treenode_id = group_id;
		for (const auto& pair : snapshot->getMemoryLeakGroupsVector())
		{
			for (auto* leak : pair.second)
			{
				if (leak->data_sz) {
					ss.selected_leak = leak;
					break;
				}
			}
		}
	}
	if (step == 14) {
		require(collapsed_headers == 1 && ss.open_treenode_id == INVALID_LEAKGROUP_ID, "collapse draws group header only once");
	}
	if (step == 15) {
		require(expected_frame != MAXSIZE_T, "visible call stack row");
	}
	if (step == 20) {
		require(stack_menu && ss.selected_backtrace_idx == expected_frame, "call stack symbol menu and selection");
	}
	if (step == 22)
	{
		require(memory && stack, "memory and call stack");
		ss.src_path = "source.cpp";
		require(Util::resolveFilePath(ss.src_path), "source path");
		ss.src_lineno = 20;
		ss.src_scrolled = false;
		Settings::get().setUIThemeDark(!Settings::get().getUIThemeDark());
		ui.theme.style_dirty = true;
	}
	if (step == 26)
	{
		auto file = ui.source_map.find(ss.src_path);
		require(ss.src_scrolled && file != ui.source_map.end(), "open source");
		auto* editor = file->second.getTextEditor();
		require(editor && editor->GetSelectedText().find("selected_line") != std::string::npos, "selected source line");
		auto* window = ImGui::FindWindowByName(file->second.getFileNameUnique());
		require(window && !window->DC.ChildWindows.empty(), "source pane");
		ImGui::FocusWindow(window->DC.ChildWindows.back());
	}
	if (step == 27)
	{
		require(copied.find(u8"selected_line = 20; // caf\u00e9 \u03a9") != std::string::npos, "copy UTF-8 source with Ctrl+C");
		auto& state = ss.getSnapshotState(snapshot);
		state.snapshot_filter = SnapshotFilter({ FilterItem(AllocationColumnID_Size, fmLessThan, "1", faExclude, true) }, 1);
		snapshot->filterMemoryLeakGroupsVector(AllocationColumnID_ThreadID, state.snapshot_filter, true);
		state.force_leak_sort = true;
		Util::ScrollingByteBuffer history;
		history.update(0, 512);
		history.update(1, 512 * history.sz1KB);
		history.update(2, history.sz1MB);
		require(history.data[0].second == 512 / history.sz1MB &&
			history.data[1].second == 0.5 && history.data[2].second == 1, "rescale existing allocation samples");
		for (int i = 0; i < 530; ++i)
		{
			ss.profiling.memory_allocation_current_count.update(i, (i % 64) + 5);
			ss.profiling.memory_allocation_current_sz.update(i, ((i % 128) + 5) * 100000.);
		}
		ss.profiling.timestamp = 530;
	}
	if (step >= 28)
	{
		ImGui::SetNextWindowSize(ImVec2(740, 460));
		if (ImGui::Begin("Chart"))
			plot = drawAllocationPlot(ss);
		ImGui::End();
	}
	if (step == 33)
	{
		require(ss.getSnapshotState(snapshot).snapshot_filter_title == "Filters (1/1)", "enabled and total filter counts");
		const auto& bytes = ss.profiling.memory_allocation_current_sz;
		require(plot && ss.profiling.memory_allocation_current_count.offset == 18 && bytes.offset == 18, "scrolling chart");
		require(bytes.fmt == Util::ScrollingByteBuffer::ByteBufferFormat::bfMegabyte, "size axis units");
		const auto& groups = snapshot->getMemoryLeakGroupsVector();
		require(snapshot->getGroupBy() == AllocationColumnID_ThreadID && !groups.empty(), "regroup");
		require(std::is_sorted(groups.begin(), groups.end(), [](const auto& a, const auto& b) {
			return a.first.group_sz < b.first.group_sz;
		}), "sort by allocation size");
		for (const auto& group : groups)
			for (const auto* leak : group.second)
				require(leak->sz > 0, "filter zero-sized allocations");
		require(ss.selected_leak && ss.selected_backtrace_idx != MAXSIZE_T, "selection before leaving snapshot");
		ss.selectSnapshot(nullptr);
		require(!ss.selected_leak && ss.selected_backtrace_idx == MAXSIZE_T && ss.src_path.empty(),
			"leaving a snapshot clears its allocation and frame");
		ui.show_popup_release_notes = true;
	}
	++step;
}

void Gui::GuiChecks::frame(State& ui, HWND _hwnd)
{
	// ImGui checks the previous frame's hovered ID against this frame's widgets.
	const auto& context = *ImGui::GetCurrentContext();
	if (context.HoveredIdPreviousFrameItemCount > 1)
	{
		fprintf(stderr, "%d visible items with conflicting ID 0x%08X\n",
			context.HoveredIdPreviousFrameItemCount, context.HoveredIdPreviousFrame);
		require(false, "unique hovered widget ID");
	}
	if (!live && !ui.hosted && (step == 5 || step == 10 || step == 17)) {
		require(context.HoveredIdPreviousFrameItemCount == 1, "one hovered group, allocation or call stack row");
	}
	if (done) {
		return;
	}
	if (ui.hosted) {
		hosted(ui, _hwnd);
	}
	else if (live || ui.show_window_new) {
		profile(ui);
	}
	else {
		desktop(ui);
	}
	if (done) {
		fprintf(stderr, "GUI checks passed\n");
	}
}
