#include "../Common/pch.h"
#include "GuiInternal.h"
#include "gui.h"
#include "hosted.h"
#include "NewSessionConfig.h"
#include "imgui_internal.h"

// The public entry points share one owner. Feature modules receive explicit
// references so the desktop and hosted paths use the same state and locks.
// State reads preferences on construction. Wait until wWinMain has selected
// the settings file, before the first desktop or hosted callback.
static Gui::State& guiState()
{
	static Gui::State state;
	return state;
}

static std::mutex log_mutex;
static std::string log_text;
static bool initial_dock_layout = false;
static ImGuiID dock_id_main = 0;
static ImGuiID dock_id_bottom_left = 0;
static ImGuiID dock_id_bottom_right = 0;

void gui_forSessions(std::function<bool(std::shared_ptr<Session>)> _callback)
{
	auto& ui = guiState();
	std::lock_guard<std::mutex> guard(ui.sessions_mutex);

	for (auto& ss : ui.sessions)
	{
		if (!_callback(ss.session)) {
			break;
		}
	}
}

void gui_log(LogLevel _level, const std::string& _text)
{
	auto& ui = guiState();
	if (ui.hosted) {
		hosted_log(_level, _text.c_str());
		return;
	}

	std::lock_guard<std::mutex> guard(log_mutex);
	log_text += _text;
}

void gui_hosted_theme(const std::map<std::string, uint32_t>& _color_map)
{
	auto& ui = guiState();
	// The pipe thread must never access the render thread's ImGui context.
	std::lock_guard<std::mutex> guard(ui.sessions_mutex);
	ui.theme.hosted_colors = _color_map;
	ui.theme.hosted_colors_dirty = true;
}

bool gui_style(HWND _hwnd)
{
	auto& ui = guiState();
	return Gui::applyStyle(ui, _hwnd);
}

bool gui_session_open(HWND _hwnd, const std::string& _session_file)
{
	auto& ui = guiState();
	return Gui::openSession(ui, _hwnd, _session_file);
}

static ITaskbarList3* pTaskbarList = nullptr;

void Gui::taskbarProgress(HWND _hwnd, bool _enable)
{
	if (pTaskbarList == nullptr) {
		return;
	}

	static volatile LONG taskbar_progress = 0;

	if (_enable)
	{
		if (InterlockedIncrement(&taskbar_progress) == 1) {
			pTaskbarList->SetProgressState(_hwnd, TBPF_INDETERMINATE);
		}
	}
	else
	{
		DEBUGBREAK_ASSERT(taskbar_progress != 0);

		if (InterlockedDecrement(&taskbar_progress) == 0) {
			pTaskbarList->SetProgressState(_hwnd, TBPF_NOPROGRESS);
		}
	}
}

void gui_init(HWND _hwnd, const std::vector<std::string>& _open_session_files, std::shared_ptr<NewSessionConfig> _new_session_config, bool _hosted)
{
	auto& ui = guiState();
	ui.hosted = _hosted;

	if (ui.hosted)
	{
		// we prevent closing these when we are hosted, so ensure they are displayed.
		ui.show_window_log = true;
		ui.show_window_memory = true;
		ui.show_window_source = true;
		ui.show_window_backtrace = true;
	}

	ui.theme.color_transparent_green0 = ImGui::GetColorU32(ImVec4(0.3f, 0.7f, 0.3f, 0.55f));
	ui.theme.color_transparent_green1 = ImGui::GetColorU32(ImVec4(0.3f, 0.7f, 0.3f, 0.65f));
	ui.theme.color_transparent_red0 = ImGui::GetColorU32(ImVec4(0.7f, 0.3f, 0.3f, 0.55f));
	ui.theme.color_transparent_red1 = ImGui::GetColorU32(ImVec4(0.7f, 0.3f, 0.3f, 0.65f));

	do
	{
		if (ui.hosted) {
			break;
		}

		auto hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
		if (FAILED(hr)) {
			break;
		}

		hr = CoCreateInstance(CLSID_TaskbarList, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&pTaskbarList));
		if (FAILED(hr)) {
			break;
		}

		hr = pTaskbarList->HrInit();
		if (FAILED(hr)) {
			break;
		}

	} while (0);

	if (!ui.hosted)
	{
		for (const auto& session_file : _open_session_files)
		{
			ui.pending_loads.emplace_back(session_file);

			ui.show_window_new = false;
		}

		if (_new_session_config != nullptr)
		{
			ui.new_session_config = std::move(_new_session_config);

			ui.show_window_new = true;
		}
	}
	else
	{
		ui.show_window_new = false;
	}

	if (ui.new_session_config == nullptr) {
		ui.new_session_config = std::make_shared<NewSessionConfig>();
	}

	gui_log(LogLevel::status, Util::string_format("Starting %s %s.\n", APPLICATION_TITLE, APPLICATION_VERSION_STRING));
}

void gui_destroy(HWND _hwnd)
{
	auto& ui = guiState();
	// The render loop has stopped processing commands. Wait outside the GUI lock.
	Gui::cancelLoads(ui);

	std::lock_guard<std::mutex> guard(ui.sessions_mutex);

	ui.current_ss = nullptr;
	ui.sessions.clear();

	if (pTaskbarList != nullptr)
	{
		pTaskbarList->Release();

		pTaskbarList = nullptr;
	}

	auto& settings = Settings::get();

	settings.setCoreDemangle(ui.demangle_enabled);
	settings.setUIViewExternal(ui.viewexternal_enabled);
	settings.setUILogAutoScroll(ui.log_autoscroll);

	settings.setUIShowWindowLog(ui.show_window_log);
	settings.setUIShowWindowMemory(ui.show_window_memory);
	settings.setUIShowWindowBacktrace(ui.show_window_backtrace);
	settings.setUIShowWindowSource(ui.show_window_source);
}

bool gui_quitting(HWND _hwnd)
{
	auto& ui = guiState();
	// Profiling and symbol workers still own their session data. Saving
	// it now would race them, and destruction would wait for the target.
	for (auto& ss : ui.sessions)
	{
		if (!ss.session->isState(ProfilingState::psReady))
		{
#ifndef WONDERLEAK_GUI_TEST
			MessageBoxW(_hwnd, L"Finish or cancel profiling before closing WonderLeak.", _T(APPLICATION_TITLE), MB_OK | MB_ICONINFORMATION);
#endif
			return false;
		}
	}

	for (auto& ss : ui.sessions)
	{
		if (ss.session->isDirty())
		{
#ifdef WONDERLEAK_GUI_TEST
			const int response = ui.checks.save_response;
#else
			auto caption = Util::string2wstring(Util::string_format(APPLICATION_TITLE " - %s", ss.tab_title.c_str()));
			const int response = MessageBoxW(_hwnd, L"Do you want to save this session?", caption.c_str(), MB_YESNOCANCEL | MB_ICONQUESTION);
#endif
			if (response != IDNO && (response != IDYES || !Gui::saveSession(_hwnd, &ss))) {
				return false;
			}
		}
	}
	return true;
}

static void drawMainMenu(HWND _hwnd)
{
	auto& ui = guiState();
	if (ImGui::BeginMainMenuBar())
	{
		if (ImGui::BeginMenu("File"))
		{
			if (ImGui::MenuItem("New Session...")) {
				ui.show_window_new = true;
			}

			auto& recent_files = Settings::get().getUIRecentSessionFiles();

			if (ImGui::BeginMenu("Recent Sessions", !recent_files.empty()))
			{
				for (auto& file : recent_files) {
					if (ImGui::MenuItem(file.c_str())) {
						Gui::openSession(ui, _hwnd, file);
					}
				}

				ImGui::Separator();

				if (ImGui::MenuItem("Clear Recent List")) {
					Settings::get().clearUIRecentSessionFiles();
				}

				ImGui::EndMenu();
			}

			if (ImGui::MenuItem("Open...")) {
				Gui::openSession(ui, _hwnd);
			}

			if (ImGui::MenuItem("Save...", nullptr, false, (ui.current_ss != nullptr))) {
				Gui::saveSession(_hwnd, ui.current_ss);
			}

			if (ImGui::MenuItem("Save As...", nullptr, false, (ui.current_ss != nullptr))) {
				Gui::saveSession(_hwnd, ui.current_ss, true);
			}

			ImGui::Separator();

			if (ImGui::MenuItem("Quit", "ALT+F4")) {
				PostMessageW(_hwnd, WM_CLOSE, 0, 0);
			}

			ImGui::EndMenu();
		}
		if (ImGui::BeginMenu("View"))
		{
#ifdef _DEBUG
			if (ImGui::MenuItem("Debug ImGui Metrics")) {
				ui.show_window_debug_metrics = true;
			}

			ImGui::Separator();
#endif
			ImGui::MenuItem("Log Window", "", &ui.show_window_log);

			ImGui::MenuItem("Memory Window", "", &ui.show_window_memory);

			ImGui::MenuItem("Source Window", "", &ui.show_window_source);

			ImGui::MenuItem("Call Stack Window", "", &ui.show_window_backtrace);

			ImGui::Separator();

			// XXX: not working, would be nice to have.
			//if (ImGui::MenuItem("Reset Layout")) {
			//	initial_dock_layout = false;
			//}

			if (ImGui::MenuItem("Settings...", "")) {
				ui.show_popup_settings = true;
			}

			ImGui::EndMenu();
		}

		if (ImGui::BeginMenu("Help"))
		{
			if (ImGui::MenuItem("View Help..."))
			{
				std::string path;

				if (Util::getSpecialDirectory(Util::SpecialDirectories::sdApplication, path, nullptr, APPLICATION_HELP_FILE)) {
					Util::openFile(path);
				}
			}

			if (ImGui::MenuItem("Online Support...")) {
				Util::openURL(APPLICATION_SUPPORT_URL);
			}

			if (ImGui::MenuItem("Release Notes...")) {
				ui.show_popup_release_notes = true;
			}

			if (ImGui::MenuItem("About")) {
				ui.show_popup_about = true;
			}

			ImGui::EndMenu();
		}

		ImGui::EndMainMenuBar();
	}
}

static void drawLog()
{
	auto& ui = guiState();
	static size_t log_prev_size = 0;
	if (!ui.show_window_log)
		return;

	if (ImGui::Begin("Log", ui.hosted ? nullptr : &ui.show_window_log, ImGuiWindowFlags_NoCollapse))
	{
		{
			std::lock_guard<std::mutex> guard(log_mutex);
			ImGui::PushFont(ui.theme.font_code, ui.theme.code_font_size);
			ImGui::InputTextMultiline("##log", (char*)log_text.c_str(), log_text.length(), ImVec2(-FLT_MIN, -FLT_MIN - ImGui::GetTextLineHeight() * 2), ImGuiInputTextFlags_ReadOnly);
			ImGui::PopFont();

			// scroll to bottom upon new log data
			// XXX: this is not working if log window not displayed, new log text comes in and then we display log window.
			if (log_prev_size != log_text.length())
			{
				log_prev_size = log_text.length();

				if (ui.log_autoscroll)
				{
					if (ImGui::BeginChild("##log")) {
						ImGui::SetScrollY(ImGui::GetScrollMaxY());
					}

					ImGui::EndChild();
				}
			}
		}

		if (ImGui::Button("Clear Log"))
		{
			std::lock_guard<std::mutex> guard(log_mutex);
			log_text.clear();
		}

		ImGui::SameLine();

		ImGui::Checkbox("Auto-Scroll", &ui.log_autoscroll);
	}

	ImGui::End();
}

void gui_main(HWND _hwnd, bool& _animating)
{
	auto& ui = guiState();
	_animating = false;

	std::lock_guard<std::mutex> guard(ui.sessions_mutex);

	auto viewport = ImGui::GetMainViewport();

	auto dock_id = ImGui::DockSpaceOverViewport(0, viewport);

	if (!initial_dock_layout)
	{
		ImGui::DockBuilderRemoveNode(dock_id);

		dock_id_main = ImGui::DockBuilderAddNode(dock_id, ImGuiDockNodeFlags_DockSpace);

		ImGui::DockBuilderSetNodeSize(dock_id_main, viewport->WorkSize);

		dock_id_bottom_left = ImGui::DockBuilderSplitNode(dock_id_main, ImGuiDir_Down, 0.33f, NULL, &dock_id_main);

		//dock_id_bottom_right = ImGui::DockBuilderSplitNode(dock_id_main, ImGuiDir_Right, 0.33f, NULL, &dock_id_main);
		dock_id_bottom_right = ImGui::DockBuilderSplitNode(dock_id_bottom_left, ImGuiDir_Right, 0.5f, NULL, &dock_id_bottom_left);

		// We disable the close button (to close all windows in dock) and the menu button
		// to hide the tab displaying hte docked windows as it is confusing and unnesasary.
		// XXX: However if we split new docks they will have the close/menu.
		auto node_main = ImGui::DockBuilderGetNode(dock_id_main);

		node_main->LocalFlags |= ImGuiDockNodeFlags_NoWindowMenuButton | ImGuiDockNodeFlags_NoCloseButton;

		auto node_bottom_left = ImGui::DockBuilderGetNode(dock_id_bottom_left);

		node_bottom_left->LocalFlags |= ImGuiDockNodeFlags_NoWindowMenuButton | ImGuiDockNodeFlags_NoCloseButton;

		auto node_bottom_right = ImGui::DockBuilderGetNode(dock_id_bottom_right);

		node_bottom_right->LocalFlags |= ImGuiDockNodeFlags_NoWindowMenuButton | ImGuiDockNodeFlags_NoCloseButton;

		ImGui::DockBuilderFinish(dock_id);

		initial_dock_layout = true;
	}

	Gui::closeSessions(ui, _hwnd);

	Gui::finishLoads(ui);
	Gui::drawLoading(ui, _animating);

	for (auto& ss : ui.sessions)
	{
		// Keep polling even if the profiling window is docked behind another
		// tab, or the worker finishes between drawing sessions and progress.
		if (!ss.session->isState(ProfilingState::psReady))
		{
			_animating = true;
			continue;
		}
		ImGui::SetNextWindowDockID(dock_id_main, ImGuiCond_Once);
		Gui::drawSession(ui, _hwnd, ss);
	}

	// The first window submitted to a new dock is its initially selected tab.
	if (ui.show_window_backtrace)
	{
		ImGui::SetNextWindowDockID(dock_id_bottom_left, ImGuiCond_Once);
		Gui::drawCallStack(ui, _hwnd);
	}

	if (!ui.hosted && ui.show_window_log)
	{
		ImGui::SetNextWindowDockID(dock_id_bottom_left, ImGuiCond_Once);
		drawLog();
	}

	// VS owns the log and source views. Keep both remaining panes visible.
	if (ui.show_window_memory)
	{
		ImGui::SetNextWindowDockID(dock_id_bottom_right, ImGuiCond_Once);
		Gui::drawMemory(ui);
	}

	if (!ui.hosted) {
		Gui::drawSource(ui, _hwnd, dock_id_bottom_right);
	}

	if (!ui.hosted) {
		drawMainMenu(_hwnd);
	}

	Gui::drawNewSession(ui, _hwnd);

	for (auto& ss : ui.sessions)
	{
		Gui::drawProfiling(ss, _animating);
		Gui::drawBuilding(ui.theme, ss, _animating);
	}

#ifdef _DEBUG
	if (ui.show_window_debug_metrics) { ImGui::ShowMetricsWindow(&ui.show_window_debug_metrics); }
#endif

	Gui::drawHelpDialogs(ui);

	Gui::drawSettings(ui, _hwnd);

	// A menu command can start a load or change fonts after those views ran.
	_animating = _animating || !ui.pending_loads.empty() || ui.theme.style_dirty;

#ifdef WONDERLEAK_GUI_TEST
	ui.checks.frame(ui, _hwnd);
#endif

	if (ui.current_ss == nullptr)
	{
		if (!ui.default_window_text)
		{
			if (SetWindowTextW(_hwnd, _T(APPLICATION_TITLE " " APPLICATION_VERSION_STRING)) != FALSE) {
				ui.default_window_text = true;
			}
		}
	}
}

// helper so hosted can display the new session dialog.
// Note: _new_session_config is optional and may be nullptr.
void gui_show_new_session(std::shared_ptr<NewSessionConfig> _new_session_config)
{
	auto& ui = guiState();
	std::lock_guard<std::mutex> guard(ui.sessions_mutex);

	if (_new_session_config != nullptr) {
		ui.new_session_config = std::move(_new_session_config);
	}

	ui.show_window_new = true;
}

void gui_show_settings(void)
{
	auto& ui = guiState();
	std::lock_guard<std::mutex> guard(ui.sessions_mutex);

	ui.show_popup_settings = true;
}

void gui_show_open(HWND _hwnd)
{
	auto& ui = guiState();
	std::lock_guard<std::mutex> guard(ui.sessions_mutex);

	Gui::openSession(ui, _hwnd);
}

void gui_show_save(HWND _hwnd)
{
	auto& ui = guiState();
	std::lock_guard<std::mutex> guard(ui.sessions_mutex);

	Gui::saveSession(_hwnd, ui.current_ss);
}

void gui_show_saveas(HWND _hwnd)
{
	auto& ui = guiState();
	std::lock_guard<std::mutex> guard(ui.sessions_mutex);

	Gui::saveSession(_hwnd, ui.current_ss, true);
}

void gui_show_help(void)
{
	std::string path;

	if (Util::getSpecialDirectory(Util::SpecialDirectories::sdApplication, path, nullptr, APPLICATION_HELP_FILE)) {
		Util::openFile(path);
	}
}

void gui_show_about(void)
{
	auto& ui = guiState();
	std::lock_guard<std::mutex> guard(ui.sessions_mutex);

	ui.show_popup_about = true;
}
#ifdef WONDERLEAK_GUI_TEST
void gui_test_input()
{
	auto& ui = guiState();
	ui.checks.input(ui.hosted);
}

bool gui_test_complete()
{
	auto& ui = guiState();
	return ui.checks.done;
}
#endif
