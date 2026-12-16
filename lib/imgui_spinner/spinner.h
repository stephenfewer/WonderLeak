#pragma once

// Feel free to use the snippet however you'd like. Consider the license on the snippet MIT, same as this repository.
// https://github.com/ocornut/imgui/issues/1901#issuecomment-755798471

// https://github.com/ocornut/imgui/issues/1901#issue-335266223
namespace ImGui {

	bool Spinner(const char* label, float radius, float thickness, const ImU32& color)
	{
		ImGuiWindow* window = GetCurrentWindow();

		if (window->SkipItems) {
			return false;
		}

		ImGuiContext& g = *GImGui;

		const ImGuiStyle& style = g.Style;

		const ImGuiID id = window->GetID(label);

		ImVec2 pos = window->DC.CursorPos;

		ImVec2 size((radius) * 2, (radius + style.FramePadding.y) * 2);

		const ImRect bb(pos, ImVec2(pos.x + size.x, pos.y + size.y));

		ItemSize(bb, style.FramePadding.y);

		if (!ItemAdd(bb, id)) {
			return false;
		}

		window->DrawList->PathClear();

		float time = (float)g.Time;

		float num_segments = 30.0f;

		float start = abs(ImSin(time * 1.8f) * (num_segments - 5.0f));

		const float a_min = (IM_PI * 2.0f * start) / num_segments;

		const float a_max = (IM_PI * 2.0f * (num_segments - 3)) / num_segments;

		const ImVec2 centre = ImVec2(pos.x + radius, pos.y + radius + style.FramePadding.y);

		for (int i = 0; i < num_segments; i++)
		{
			const float a = a_min + ((float)i / num_segments) * (a_max - a_min);

			window->DrawList->PathLineTo(
				ImVec2(
					centre.x + ImCos(a + time * 8) * radius,
					centre.y + ImSin(a + time * 8) * radius
				)
			);
		}

		window->DrawList->PathStroke(color, thickness, ImDrawFlags_None);

		return true;
	}

}