#pragma once

#include "../../src/Core/Session.h"
#include "imgui.h"

namespace Gui
{
	struct State;

	// TestGUI observes item rectangles instead of assuming a font size or DPI.
	struct GuiChecks
	{
		static constexpr const char* roundtrip_file = "roundtrip.wdls";
		int step = 0;
		bool done = false;
		ImVec2 group_pos;
		uint64_t group_id = INVALID_LEAKGROUP_ID;
		int collapsed_headers = 0;
		ImVec2 cell_pos;
		ImVec2 stack_pos;
		size_t expected_frame = MAXSIZE_T;
		bool stack_menu = false;
		const SnapshotMemoryLeak* expected = nullptr;
		bool matched = false;
		bool memory = false;
		bool stack = false;
		bool plot = false;
		inline static std::string copied;
		bool live = false;
		bool requested = false;
		int save_response = IDCANCEL;
		bool cancel = false;
		std::shared_ptr<Session> target;

		void require(bool _condition, const char* _description) const;
		void group(uint64_t _id);
		void cell(const SnapshotMemoryLeak* _leak);
		void menu(const SnapshotMemoryLeak* _leak, int _column);
		void stackRow(size_t _index);
		void input(bool _hosted);
		static bool visible(const char* _name);
		void hosted(State& ui, HWND _hwnd);
		void profile(State& ui);
		void desktop(State& ui);
		void frame(State& ui, HWND _hwnd);
	};
}
