#pragma once

#include "GuiState.h"

// Private interfaces used by the desktop and hosted render paths. The Win32
// entry point and the Visual Studio bridge use only gui.h.
namespace Gui
{
	constexpr size_t max_path_chars = 4096;

	bool applyStyle(State& ui, HWND _hwnd);
	void configureMemoryEditor();
	void taskbarProgress(HWND _hwnd, bool _enable);

	void finishLoads(State& ui);
	void cancelLoads(State& ui);
	bool openSession(State& ui, HWND _hwnd, const std::string& _session_file);
	bool openSession(State& ui, HWND _hwnd);
	bool saveSession(HWND _hwnd, SessionState* _ss, bool _save_as = false);
	void closeSessions(State& ui, HWND _hwnd);

	void drawNewSession(State& ui, HWND _hwnd);
	void drawLoading(State& ui, bool& _animating);
	void drawBuilding(const Theme& theme, SessionState& _ss, bool& _animating);
	void drawProfiling(SessionState& _ss, bool& _animating);
	bool drawAllocationPlot(SessionState& _ss);

	void drawSession(State& ui, HWND _hwnd, SessionState& _ss);
	void rebuildSessions(State& ui);
	void drawAllocations(State& ui, SessionState& _ss, SnapshotState& snapshot_state);
	void drawCallStack(State& ui, HWND _hwnd);
	void drawMemory(State& ui);
	void drawSource(State& ui, HWND _hwnd, ImGuiID _dock_id);
	void drawSettings(State& ui, HWND _hwnd);
	void drawHelpDialogs(State& ui);
}
