#pragma once

#include <future>
#include "GuiSession.h"
#include "SourceFile.h"
#include "imgui.h"
#include "TextEditor.h"
#ifdef WONDERLEAK_GUI_TEST
#include "../../test/TestGUI/GuiChecks.h"
#endif

class NewSessionConfig;

namespace Gui
{
	// The worker borrows its file and cancellation flag from a stable list node.
	// Keep the future last so it is destroyed before those fields.
	struct SessionLoad
	{
		explicit SessionLoad(const std::string& _file);
		SessionLoad(const SessionLoad&) = delete;
		SessionLoad& operator=(const SessionLoad&) = delete;

		const std::string file;
		std::atomic<bool> abort = false; // Session::load cancellation contract
		bool rebuild_on_ready = false;
#ifdef WONDERLEAK_GUI_TEST
		ImGuiID cancel_id = 0;
#endif
		std::future<std::shared_ptr<Session>> result;
	};

	struct Theme
	{
		ImFont* font_code = nullptr;
		float code_font_size = 0;
		TextEditor::Palette editor_palette{};
		ImU32 color_accent = 0;
		ImU32 color_transparent_green0 = 0;
		ImU32 color_transparent_green1 = 0;
		ImU32 color_transparent_red0 = 0;
		ImU32 color_transparent_red1 = 0;
		bool style_dirty = true;
		std::map<std::string, uint32_t> hosted_colors;
		bool hosted_colors_dirty = false;
	};

	// One instance per GUI process. gui.cpp owns it for the lifetime of the
	// hosted callbacks and load workers. Views borrow it for a single frame.
	struct State
	{
		// Held by gui_main while drawing, and by hosted commands
		// when publishing changes. Drawing helpers must not acquire it again.
		std::mutex sessions_mutex;
		std::list<SessionState> sessions;
		std::list<SessionLoad> pending_loads;
		SessionState* current_ss = nullptr; // Borrows a node in sessions.
		std::shared_ptr<NewSessionConfig> new_session_config;

		Theme theme;
		std::map<std::string, SourceFile> source_map;
		bool callstack_popup_visible = false;
		bool default_window_text = false;
		bool hosted = false;
		bool demangle_enabled = Settings::get().getCoreDemangle();
		bool viewexternal_enabled = Settings::get().getUIViewExternal();
		bool log_autoscroll = Settings::get().getUILogAutoScroll();

		bool show_window_new = Settings::get().getUIShowNewSession();
		bool show_window_log = Settings::get().getUIShowWindowLog();
		bool show_window_memory = Settings::get().getUIShowWindowMemory();
		bool show_window_backtrace = Settings::get().getUIShowWindowBacktrace();
		bool show_window_source = Settings::get().getUIShowWindowSource();

#ifdef _DEBUG
		bool show_window_debug_metrics = false;
#endif

		bool show_popup_about = false;
		bool show_popup_release_notes = false;
		std::string document_text;
		bool show_popup_settings = false;
#ifdef WONDERLEAK_GUI_TEST
		GuiChecks checks;
#endif
	};
}
