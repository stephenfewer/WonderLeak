#include "../Common/pch.h"
#include "GuiInternal.h"
#include "GuiWidgets.h"
#include "gui.h"
#include "NewSessionConfig.h"
#include "imgui_internal.h"
#include "../../lib/imgui/misc/cpp/imgui_stdlib.h"
#include "../../lib/imgui_spinner/spinner.h"
#include "implot.h"

void Gui::drawNewSession(State& ui, HWND _hwnd)
{
	if (ui.show_window_new)
	{
		auto center = ImGui::GetMainViewport()->GetCenter();

		ImGui::SetNextWindowPos(center, ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));

		ImGui::SetNextWindowSize(ImVec2(ImGui::GetTextLineHeight() * 48, ImGui::GetTextLineHeight() * 22), ImGuiCond_Once);

		//ImGui::SetNextWindowSizeConstraints(ImVec2(ImGui::GetTextLineHeight() * 32, -1), ImVec2(FLT_MAX, -1));

		if (ImGui::Begin("New Session", &ui.show_window_new, ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoCollapse))
		{
			if (ImGui::CollapsingHeader("Target Application", ImGuiTreeNodeFlags_DefaultOpen))
			{
				ImGui::TextUnformatted("Application Path:");
				ImGui::PushItemWidth(-(ImGui::GetTextLineHeight() * 3));
				if (ImGui::InputText("##Application Path", &ui.new_session_config->target_application)) {
					ui.new_session_config->validate();
				}
				ImGui::PopItemWidth();
				ImGui::SameLine();
				ImGui::BeginDisabled(!Settings::get().hasUIRecentTargetFiles());
				if (ImGui::BeginCombo("##RecentTargetFiles", "", ImGuiComboFlags_NoPreview | ImGuiComboFlags_PopupAlignLeft))
				{
					for (auto& value : Settings::get().getUIRecentTargetFiles())
					{
						ImGui::PushID(&value);
						if (ImGui::Selectable(value.c_str(), ui.new_session_config->target_application == value))
						{
							ui.new_session_config->target_application = value;
							ui.new_session_config->validate();
						}
						ImGui::PopID();
					}
					ImGui::EndCombo();
				}
				ImGui::EndDisabled();
				ImGui::SameLine();
				if (ImGui::Button("..."))
				{
					auto target_applicationW = Util::string2wstring(ui.new_session_config->target_application);

					wchar_t file_pathW[Gui::max_path_chars] = { 0 };

					if (target_applicationW.size() < ARRAYSIZE(file_pathW)) {
						wcscpy_s(file_pathW, ARRAYSIZE(file_pathW), target_applicationW.c_str());
					}

					OPENFILENAMEW ofn = { 0 };

					ofn.lStructSize = sizeof(ofn);
					ofn.hwndOwner = _hwnd;
					ofn.lpstrFile = (LPWSTR)&file_pathW;
					ofn.nMaxFile = ARRAYSIZE(file_pathW);
					ofn.lpstrFilter = L"Application Files (*.exe)\0*.exe\0All Files (*.*)\0*.*\0";
					ofn.nFilterIndex = 1;
					ofn.lpstrFileTitle = nullptr;
					ofn.nMaxFileTitle = 0;
					ofn.lpstrInitialDir = nullptr;
					ofn.Flags = OFN_NOCHANGEDIR | OFN_PATHMUSTEXIST | OFN_FILEMUSTEXIST;

					if (GetOpenFileNameW(&ofn) != FALSE)
					{
						ui.new_session_config->target_application = Util::wstring2string(file_pathW);

						ui.new_session_config->validate();
					}
				}

				ImGui::TextUnformatted("Command Line:");
				ImGui::PushItemWidth(-(ImGui::GetTextLineHeight() * 2));
				ImGui::InputText("##Command Line", &ui.new_session_config->command_line);
				ImGui::PopItemWidth();
				ImGui::SameLine();
				ImGui::BeginDisabled(!Settings::get().hasUIRecentTargetCommandLines());
				if (ImGui::BeginCombo("##RecentTargetCommandLines", "", ImGuiComboFlags_NoPreview | ImGuiComboFlags_PopupAlignLeft))
				{
					for (auto& value : Settings::get().getUIRecentTargetCommandLines())
					{
						ImGui::PushID(&value);
						if (ImGui::Selectable(value.c_str(), ui.new_session_config->command_line == value))
						{
							ui.new_session_config->command_line = value;
							ui.new_session_config->validate();
						}
						ImGui::PopID();
					}
					ImGui::EndCombo();
				}
				ImGui::EndDisabled();

				ImGui::TextUnformatted("Working Directory:");
				ImGui::PushItemWidth(-(ImGui::GetTextLineHeight() * 2));
				if (ImGui::InputText("##Working Directory", &ui.new_session_config->working_directory)) {
					ui.new_session_config->validate();
				}
				ImGui::PopItemWidth();
				ImGui::SameLine();
				ImGui::BeginDisabled(!Settings::get().hasUIRecentTargetDirectories());
				if (ImGui::BeginCombo("##RecentTargetDirectories", "", ImGuiComboFlags_NoPreview | ImGuiComboFlags_PopupAlignLeft))
				{
					for (auto& value : Settings::get().getUIRecentTargetDirectories())
					{
						ImGui::PushID(&value);
						if (ImGui::Selectable(value.c_str(), ui.new_session_config->working_directory == value))
						{
							ui.new_session_config->working_directory = value;
							ui.new_session_config->validate();
						}
						ImGui::PopID();
					}
					ImGui::EndCombo();
				}
				ImGui::EndDisabled();

				ImGui::TextUnformatted("Enviroment Variables:");
				ImGui::PushItemWidth(-(ImGui::GetTextLineHeight() * 2));
				if (ImGui::InputText("##Enviroment Variables", &ui.new_session_config->enviroment_variables)) {
					ui.new_session_config->validate();
				}
				ImGui::PopItemWidth();
				ImGui::SameLine();
				ImGui::BeginDisabled(!Settings::get().hasUIRecentTargetEnviroments());
				if (ImGui::BeginCombo("##RecentTargetEnviroments", "", ImGuiComboFlags_NoPreview | ImGuiComboFlags_PopupAlignLeft))
				{
					for (auto& value : Settings::get().getUIRecentTargetEnviroments())
					{
						ImGui::PushID(&value);
						if (ImGui::Selectable(value.c_str(), ui.new_session_config->enviroment_variables == value))
						{
							ui.new_session_config->enviroment_variables = value;
							ui.new_session_config->validate();
						}
						ImGui::PopID();
					}
					ImGui::EndCombo();
				}
				ImGui::EndDisabled();
			}

			if (ImGui::CollapsingHeader("Profiling Groups"))
			{
				auto iterate_leak_types = [](std::function<void(int i)> _callback)->void
				{
					for (auto i = 0; i < WonderLeakLeakType::ltMAX; i++)
					{
						if ((i == WonderLeakLeakType::ltNone) || (i == WonderLeakLeakType::ltInternalHooks)) {
							continue;
						}

						_callback(i);
					}
				};

				iterate_leak_types([&ui](int i)->void { ImGui::Checkbox(WonderLeakLeakTypeNames[i], &ui.new_session_config->options.enabled_leaks[i]); });

				if (ImGui::Button("Select All")) {
					iterate_leak_types([&ui](int i)->void { ui.new_session_config->options.enabled_leaks[i] = true; });
				}

				ImGui::SameLine();

				if (ImGui::Button("Select None")) {
					iterate_leak_types([&ui](int i)->void { ui.new_session_config->options.enabled_leaks[i] = false; });
				}
			}
#ifdef SESSION_DEBUG_OPTIONS
			if (ImGui::CollapsingHeader("DEBUG BUILD"))
			{
				// for debug build, we may want to allow our MSVC debugger to debug the target process (ie. for debuging WonderLeakHook issues).
				ImGui::Checkbox("Debug target process", &ui.new_session_config->debug_options.debug_target);
				ImGui::Checkbox("Generate many allocations", &ui.new_session_config->debug_options.gen_many_allocations);
				ImGui::SliderInt("Generate many allocations count", (int*)&ui.new_session_config->debug_options.gen_many_allocations_count, 0, 10000);
			}
#endif
			if (ImGui::CollapsingHeader("Options"))
			{
				ImGui::Checkbox("Snapshot on termination", &ui.new_session_config->options.snapshot_on_termination);

				ImGui::Checkbox("Tag as ignore, all allocations that occur during DLL load", &ui.new_session_config->options.ignore_dllload_allocations);

				auto& options = ui.new_session_config->options;
				int depth = static_cast<int>(options.backtrace_max);
				if (ImGui::SliderInt("Call stack max depth", &depth, 0, LEAK_BACKTRACE_MAX, "%d", ImGuiSliderFlags_AlwaysClamp)) {
					options.backtrace_max = static_cast<uint32_t>(depth);
				}

				int bytes = static_cast<int>(options.memory_leak_data_maxsz);
				if (ImGui::SliderInt("Record allocation data max size", &bytes, 0, sizeof(WonderLeakOpcodeData::data.memory_leak_data.leak.data), "%d", ImGuiSliderFlags_AlwaysClamp)) {
					options.memory_leak_data_maxsz = static_cast<uint64_t>(bytes);
				}
			}

			ImGui::PushStyleColor(ImGuiCol_Text, (ImVec4)ImColor::ImColor(255, 0, 0, 192));
			ImGui::Text(ui.new_session_config->getError());
			ImGui::PopStyleColor(1);

			ImGui::BeginDisabled(!ui.new_session_config->isValid());
			if (actionButton("Profile##Button"))
			{
				ui.new_session_config->save();

				auto session = std::make_shared<Session>(
					ui.new_session_config->target_application,
					ui.new_session_config->command_line,
					ui.new_session_config->working_directory,
					ui.new_session_config->enviroment_variables,
					ui.new_session_config->options,
					[](LogLevel _level, std::string& _text)->void
					{
						gui_log(_level, _text);
					}
				);
#ifdef SESSION_DEBUG_OPTIONS
				session->setDebugOptions(ui.new_session_config->debug_options);
#endif
				if (session->start(
					[_hwnd](void)->void
					{
						Gui::taskbarProgress(_hwnd, true);
					},
					[_hwnd](void)->void
					{
						Gui::taskbarProgress(_hwnd, false);
					}
						))
				{
					// Note: caller holds session_mutex, so we dont need to here.
					ui.sessions.emplace_back(SessionState(session));
				}

					ui.show_window_new = false;
			}
			ImGui::EndDisabled();

			ImGui::SameLine();

			if (ImGui::Button("Cancel")) {
				ui.show_window_new = false;
			}
		}

		ImGui::End();
	}
}

void Gui::drawLoading(State& ui, bool& _animating)
{
	if (ui.pending_loads.empty()) {
		return;
	}

	auto center = ImGui::GetMainViewport()->GetCenter();

	ImGui::SetNextWindowPos(center, ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));

	if (ImGui::Begin("Loading...", nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoDocking))
	{
		_animating = true;

		auto h = ImGui::GetTextLineHeight();

		for (auto& load : ui.pending_loads)
		{
			// Each window has its own ID stack. Two loads may share a path.
			ImGui::PushID(&load);
			ImGui::Spinner("##Loading Spinner", h / 2.0f, h / 8.0f, ui.theme.color_accent);

			ImGui::SameLine();

			ImGui::Text("Loading '%s'...", load.file.c_str());

			ImGui::BeginDisabled(load.abort);
			if (ImGui::Button("Cancel")) {
				load.abort = true;
			}
#ifdef WONDERLEAK_GUI_TEST
			load.cancel_id = ImGui::GetItemID();
#endif
			ImGui::EndDisabled();
			ImGui::PopID();
		}
	}

	ImGui::End();
}

void Gui::drawBuilding(const Theme& theme, SessionState& _ss, bool& _animating)
{
	if (!_ss.session->isState(ProfilingState::psBuilding)) {
		return;
	}

	_ss.session->updateDynamicBuildingStats(_ss.profiling.building_stats);

	if (ImGui::Begin(_ss.profiling.title.empty() ? "Profiling..." : _ss.profiling.title.c_str(), nullptr, ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoDocking))
	{
		_animating = true;

		auto h = ImGui::GetTextLineHeight();

		ImGui::Spinner("##Building Spinner", h / 2.0f, h / 8.0f, theme.color_accent);

		ImGui::SameLine();

		ImGui::TextUnformatted("Building the session...");

		const auto& stats = _ss.profiling.building_stats;
		float progress = stats.sz ? static_cast<float>(stats.count) / static_cast<float>(stats.sz) : 0.0f;

		ImGui::ProgressBar(progress, ImVec2(ImGui::GetTextLineHeight() * 38, 0.0f));

		if (ImGui::Button("Cancel Profiling"))
		{
			*_ss.enabled = false;

			_ss.session->stopAndWait(false);

			_ss.session->clear();
		}
	}

	ImGui::End();
}

bool Gui::drawAllocationPlot(SessionState& _ss)
{
	auto& count = _ss.profiling.memory_allocation_current_count;
	auto& bytes = _ss.profiling.memory_allocation_current_sz;
	if (count.data.empty() || bytes.data.empty()) {
		return false;
	}

	if (ImPlot::BeginPlot("Current Allocations", ImVec2(-1, ImGui::GetTextLineHeight() * 12)))
	{
		ImPlot::SetupAxis(ImAxis_X1, nullptr, ImPlotAxisFlags_NoTickLabels);
		ImPlot::SetupAxisLimits(ImAxis_X1, _ss.profiling.timestamp - Util::ScrollingBuffer::max_size,
			_ss.profiling.timestamp, ImPlotCond_Always);
		ImPlot::SetupAxis(ImAxis_Y1, nullptr, ImPlotAxisFlags_AutoFit);
		ImPlot::SetupAxis(ImAxis_Y2, nullptr, ImPlotAxisFlags_AutoFit | ImPlotAxisFlags_Opposite);
		ImPlot::SetupAxisFormat(ImAxis_Y1, "%.0f");
		ImPlot::SetupAxisFormat(ImAxis_Y2, bytes.getFormat());

		// Fit only the samples. PlotShaded would include the fill baseline in auto-fit.
		ImPlotSpec fill;
		fill.Stride = sizeof(count.data[0]);
		fill.Offset = static_cast<int>(count.offset);
		fill.Flags = ImPlotLineFlags_Shaded;
		fill.LineWeight = 0.0f;
		fill.FillAlpha = 0.25f;
		ImPlot::PlotLine("Count", &count.data[0].first, &count.data[0].second,
			static_cast<int>(count.data.size()), fill);

		ImPlot::SetAxis(ImAxis_Y2);
		ImPlotSpec line;
		line.Stride = sizeof(bytes.data[0]);
		line.Offset = static_cast<int>(bytes.offset);
		ImPlot::PlotLine(bytes.getTitle(), &bytes.data[0].first, &bytes.data[0].second,
			static_cast<int>(bytes.data.size()), line);
		ImPlot::EndPlot();
		return true;
	}
	return false;
}

void Gui::drawProfiling(SessionState& _ss, bool& _animating)
{
	if (!_ss.session->isState(ProfilingState::psProfiling)) {
		return;
	}

	// Note: updateDynamicWonderLeakStats() has to be called regardless if this window is visible or not
	// we we expect the plot data to continue to be generated in the background.
	if (_ss.session->updateDynamicWonderLeakStats(_ss.profiling.timestamp, _ss.profiling.memory_allocation_current_count, _ss.profiling.memory_allocation_current_sz))
	{
		// +1 is for a current sampling rate which is the current frame rate time interval (so probably non-constant, but close enough)
		_ss.profiling.timestamp += 1.0;
	}

	if (_ss.profiling.title.empty() && _ss.session->getTargetPID() != 0) {
		_ss.profiling.title = Util::string_format("Profiling (%" PRIu32 ")...", _ss.session->getTargetPID());
	}

	auto center = ImGui::GetMainViewport()->GetCenter();

	ImGui::SetNextWindowPos(center, ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));

	ImGui::SetNextWindowSize(ImVec2(ImGui::GetTextLineHeight() * 38, ImGui::GetTextLineHeight() * 20), ImGuiCond_Once);

	ImGui::SetNextWindowSizeConstraints(ImVec2(ImGui::GetTextLineHeight() * 38, -1), ImVec2(FLT_MAX, -1));

	// Note: This is *not* a modal dialog, so user can profile multiple session at once and can dock this window if they like (for a long running session maybe).
	if (ImGui::Begin(_ss.profiling.title.empty() ? "Profiling..." : _ss.profiling.title.c_str(), nullptr, ImGuiWindowFlags_NoCollapse))
	{
		_animating = true;

		drawAllocationPlot(_ss);

		if (actionButton("Finish Profiling")) {
			_ss.session->stopAndWait(true);
		}

		ImGui::SameLine();

		bool has_jobs = _ss.session->hasJobs();

		ImGui::BeginDisabled(has_jobs);

		if (ImGui::Button("Take Snapshot")) {
			_ss.session->snapshot();
		}

		ImGui::EndDisabled();

		ImGui::SameLine();

		if (ImGui::Button("Cancel Profiling"))
		{
			*_ss.enabled = false;

			_ss.session->stopAndWait(false);

			_ss.session->clear();
		}
	}

	ImGui::End();
}
