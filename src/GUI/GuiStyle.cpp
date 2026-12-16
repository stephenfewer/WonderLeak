#include "../Common/pch.h"
#include "GuiInternal.h"
#include "imgui_impl_win32.h"

static void applyHostedTheme(Gui::Theme& theme, const std::map<std::string, uint32_t>& _color_map)
{
	auto style = &ImGui::GetStyle();

	auto& colors = style->Colors;

	auto set = [&_color_map, &colors](ImGuiCol_ _name, const char* _title)->void
	{
		auto it = _color_map.find(_title);

		if (it != _color_map.end())
		{
			auto argb = it->second;

			colors[_name] = std::move(ImVec4(
				static_cast<float>((argb >> 16) & 0xFF) / 255.0f, // red
				static_cast<float>((argb >> 8) & 0xFF) / 255.0f, // green
				static_cast<float>(argb & 0xFF) / 255.0f, // blue
				static_cast<float>((argb >> 24) & 0xFF) / 255.0f // alpha
			));
		}
	};

#define SET(N)		set(N,# N);

	SET(ImGuiCol_Text);
	SET(ImGuiCol_TextDisabled);
	SET(ImGuiCol_WindowBg);
	SET(ImGuiCol_ChildBg);
	SET(ImGuiCol_PopupBg);
	SET(ImGuiCol_Border);
	SET(ImGuiCol_BorderShadow);
	SET(ImGuiCol_FrameBg);
	SET(ImGuiCol_FrameBgHovered);
	SET(ImGuiCol_FrameBgActive);
	SET(ImGuiCol_TitleBg);
	SET(ImGuiCol_TitleBgActive);
	SET(ImGuiCol_TitleBgCollapsed);
	SET(ImGuiCol_MenuBarBg);
	SET(ImGuiCol_ScrollbarBg);
	SET(ImGuiCol_ScrollbarGrab);
	SET(ImGuiCol_ScrollbarGrabHovered);
	SET(ImGuiCol_ScrollbarGrabActive);
	SET(ImGuiCol_CheckMark);
	SET(ImGuiCol_SliderGrab);
	SET(ImGuiCol_SliderGrabActive);
	SET(ImGuiCol_Button);
	SET(ImGuiCol_ButtonHovered);
	SET(ImGuiCol_ButtonActive);
	SET(ImGuiCol_Header);
	SET(ImGuiCol_HeaderHovered);
	SET(ImGuiCol_HeaderActive);
	SET(ImGuiCol_Separator);
	SET(ImGuiCol_SeparatorHovered);
	SET(ImGuiCol_SeparatorActive);
	SET(ImGuiCol_ResizeGrip);
	SET(ImGuiCol_ResizeGripHovered);
	SET(ImGuiCol_ResizeGripActive);
	SET(ImGuiCol_Tab);
	SET(ImGuiCol_TabHovered);
	// The VSIX sends the original color names, including older installed versions.
	set(ImGuiCol_TabSelected, "ImGuiCol_TabActive");
	set(ImGuiCol_TabDimmed, "ImGuiCol_TabUnfocused");
	set(ImGuiCol_TabDimmedSelected, "ImGuiCol_TabUnfocusedActive");
	SET(ImGuiCol_DockingPreview);
	SET(ImGuiCol_DockingEmptyBg);
	SET(ImGuiCol_PlotLines);
	SET(ImGuiCol_PlotLinesHovered);
	SET(ImGuiCol_PlotHistogram);
	SET(ImGuiCol_PlotHistogramHovered);
	SET(ImGuiCol_TableHeaderBg);
	SET(ImGuiCol_TableBorderStrong);
	SET(ImGuiCol_TableBorderLight);
	SET(ImGuiCol_TableRowBg);
	SET(ImGuiCol_TableRowBgAlt);
	SET(ImGuiCol_TextSelectedBg);
	SET(ImGuiCol_DragDropTarget);
	set(ImGuiCol_NavCursor, "ImGuiCol_NavHighlight");
	SET(ImGuiCol_NavWindowingHighlight);
	SET(ImGuiCol_NavWindowingDimBg);
	SET(ImGuiCol_ModalWindowDimBg);

#undef SET

	theme.color_accent = ImGui::GetColorU32(colors[ImGuiCol_TextSelectedBg]);

	// We dont need to set the editor as this is only for hosted environments which
	// will display source code in their own editors.
}

bool Gui::applyStyle(State& ui, HWND _hwnd)
{
	// Reapply the last VS theme after a font or settings change, too.
	if (ui.hosted)
	{
		std::lock_guard<std::mutex> guard(ui.sessions_mutex);
		if (!ui.theme.style_dirty && ui.theme.hosted_colors_dirty)
		{
			applyHostedTheme(ui.theme, ui.theme.hosted_colors);
			ui.theme.hosted_colors_dirty = false;
		}
	}
	if (!ui.theme.style_dirty) {
		return false;
	}

	ui.theme.style_dirty = false;

	auto dpi_scale = ImGui_ImplWin32_GetDpiScaleForHwnd(_hwnd);

	auto& io = ImGui::GetIO();

	float pixels_ui = std::floor(Settings::get().getUIThemeUIFontSize() * dpi_scale);
	ui.theme.code_font_size = std::floor(Settings::get().getUIThemeCodeFontSize() * dpi_scale);

	io.Fonts->Clear();

	// By default we use "C:\\Windows\\Fonts\\segoeui.ttf"
	auto* font_ui = io.Fonts->AddFontFromFileTTF(Settings::get().getUIThemeUIFontName().c_str(), pixels_ui);
	if (font_ui == nullptr) {
		font_ui = io.Fonts->AddFontDefault();
	}

	ui.theme.font_code = io.Fonts->AddFontFromFileTTF(Settings::get().getUIThemeCodeFontName().c_str(), ui.theme.code_font_size);
	if (ui.theme.font_code == nullptr) {
		ui.theme.font_code = io.Fonts->AddFontDefault();
	}

	// The DX11 backend builds glyphs on demand, including those in user source files.
	io.FontDefault = font_ui;
	auto style = &ImGui::GetStyle();
	style->FontSizeBase = pixels_ui;
	style->DisabledAlpha = 0.5f;

	if (Settings::get().getUIThemeDark())
	{
		auto& colors = style->Colors;

		// https://github.com/ocornut/imgui/issues/707#issuecomment-670976818
		auto ColorFromBytes = [](float r, float g, float b, float a = 255.0f)->ImVec4
		{
			return ImVec4(r / 255.0f, g / 255.0f, b / 255.0f, a / 255.0f);
		};

		auto ColorAlpha = [](ImVec4& _color, float _alpha)->ImVec4
		{
			return ImVec4(_color.x, _color.y, _color.z, _alpha);
		};

		auto bgColor = ColorFromBytes(37, 37, 38);
		auto lightBgColor = ColorFromBytes(82, 82, 85);
		auto veryLightBgColor = ColorFromBytes(90, 90, 95);

		auto panelColor = ColorFromBytes(51, 51, 55);
		auto panelHoverColor = ColorFromBytes(29, 151, 236);
		auto panelActiveColor = ColorFromBytes(0, 119, 200);

		auto greenActiveColor = ColorFromBytes(0, 127, 70); // This is the same green as Gui::actionButton

		auto textColor = ColorFromBytes(255, 255, 255);
		auto textDisabledColor = ColorFromBytes(151, 151, 151);
		auto borderColor = ColorFromBytes(78, 78, 78);

		colors[ImGuiCol_Text] = textColor;
		colors[ImGuiCol_TextDisabled] = textDisabledColor;
		colors[ImGuiCol_WindowBg] = bgColor; // Background of normal windows
		colors[ImGuiCol_ChildBg] = bgColor; // Background of child windows
		colors[ImGuiCol_PopupBg] = bgColor; // Background of popups, menus, tooltips windows
		colors[ImGuiCol_Border] = borderColor;
		colors[ImGuiCol_BorderShadow] = borderColor;
		colors[ImGuiCol_FrameBg] = panelColor; // Background of checkbox, radio button, plot, slider, text input
		colors[ImGuiCol_FrameBgHovered] = lightBgColor;
		colors[ImGuiCol_FrameBgActive] = veryLightBgColor;
		colors[ImGuiCol_TitleBg] = bgColor;
		colors[ImGuiCol_TitleBgActive] = bgColor;
		colors[ImGuiCol_TitleBgCollapsed] = bgColor;
		colors[ImGuiCol_MenuBarBg] = panelColor;
		colors[ImGuiCol_ScrollbarBg] = panelColor;
		colors[ImGuiCol_ScrollbarGrab] = lightBgColor;
		colors[ImGuiCol_ScrollbarGrabHovered] = veryLightBgColor;
		colors[ImGuiCol_ScrollbarGrabActive] = veryLightBgColor;
		colors[ImGuiCol_CheckMark] = panelActiveColor;
		colors[ImGuiCol_SliderGrab] = panelHoverColor;
		colors[ImGuiCol_SliderGrabActive] = panelActiveColor;
		colors[ImGuiCol_Button] = panelColor;
		colors[ImGuiCol_ButtonHovered] = panelHoverColor;
		colors[ImGuiCol_ButtonActive] = panelHoverColor;
		colors[ImGuiCol_Header] = panelActiveColor; // Header* colors are used for CollapsingHeader, TreeNode, Selectable, MenuItem
		colors[ImGuiCol_HeaderHovered] = panelHoverColor;
		colors[ImGuiCol_HeaderActive] = panelActiveColor;
		colors[ImGuiCol_Separator] = borderColor;
		colors[ImGuiCol_SeparatorHovered] = ColorAlpha(panelActiveColor, 0.2f);
		colors[ImGuiCol_SeparatorActive] = panelActiveColor;
		colors[ImGuiCol_ResizeGrip] = bgColor;
		colors[ImGuiCol_ResizeGripHovered] = ColorAlpha(panelActiveColor, 0.2f);
		colors[ImGuiCol_ResizeGripActive] = panelActiveColor;
		colors[ImGuiCol_Tab] = bgColor;
		colors[ImGuiCol_TabHovered] = panelHoverColor;
		colors[ImGuiCol_TabSelected] = panelActiveColor;
		colors[ImGuiCol_TabDimmed] = bgColor;
		colors[ImGuiCol_TabDimmedSelected] = panelActiveColor;
		colors[ImGuiCol_DockingPreview] = panelActiveColor; // Preview overlay color when about to docking something
		colors[ImGuiCol_DockingEmptyBg] = bgColor; // Background color for empty node (e.g. CentralNode with no window docked into it)
		colors[ImGuiCol_PlotLines] = panelActiveColor;
		colors[ImGuiCol_PlotLinesHovered] = panelHoverColor;
		colors[ImGuiCol_PlotHistogram] = greenActiveColor;
		colors[ImGuiCol_PlotHistogramHovered] = panelHoverColor;
		colors[ImGuiCol_TableHeaderBg] = panelColor; // Table header background
		colors[ImGuiCol_TableBorderStrong] = bgColor; // Table outer and header borders (prefer using Alpha=1.0 here)
		colors[ImGuiCol_TableBorderLight] = bgColor; // Table inner borders (prefer using Alpha=1.0 here)
		colors[ImGuiCol_TableRowBg] = ColorAlpha(panelColor, 0.4f); // Table row background (even rows)
		colors[ImGuiCol_TableRowBgAlt] = panelColor;// ColorAlpha(panelColor, 0.8f); // Table row background (odd rows)
		colors[ImGuiCol_TextSelectedBg] = panelActiveColor;
		colors[ImGuiCol_DragDropTarget] = bgColor;
		colors[ImGuiCol_NavCursor] = bgColor; // Gamepad/keyboard: current highlighted item
		colors[ImGuiCol_NavWindowingHighlight] = lightBgColor; // Highlight window when using CTRL+TAB
		colors[ImGuiCol_NavWindowingDimBg] = ColorAlpha(textDisabledColor, 0.2f); // Darken/colorize entire screen behind the CTRL+TAB window list, when active
		colors[ImGuiCol_ModalWindowDimBg] = ColorAlpha(textDisabledColor, 0.35f); // Darken/colorize entire screen behind a modal window, when one is active

		ui.theme.editor_palette = { {
			ImGui::GetColorU32(colors[ImGuiCol_Text]),	// Default
			0xffDFA0D8,	// Keyword x
			0xffA8CEB5,	// Number x
			0xff859DD6,	// String x
			0xff859DD6, // Char literal x
			0xffffffff, // Punctuation
			0xff748D8B,	// Preprocessor x
			0xffaaaaaa, // Identifier
			0xff9bc64d, // Known identifier
			0xffc040a0, // Preproc identifier
			0xff3B9D49, // Comment (single line) x
			0xff3B9D49, // Comment (multi line) x
			ImGui::GetColorU32(colors[ImGuiCol_WindowBg]), // Background
			0xffe0e0e0, // Cursor
			ImGui::GetColorU32(colors[ImGuiCol_TextSelectedBg]), // Selection
			0x803239DD, // ErrorMarker
			0x40f08000, // Breakpoint
			ImGui::GetColorU32(colors[ImGuiCol_Border]), // Line number
			ImGui::GetColorU32(colors[ImGuiCol_WindowBg]), // Current line fill
			ImGui::GetColorU32(colors[ImGuiCol_WindowBg]), // Current line fill (inactive)
			ImGui::GetColorU32(colors[ImGuiCol_Border]), // Current line edge
		} };

		ui.theme.color_accent = ImGui::GetColorU32(colors[ImGuiCol_TextSelectedBg]);
	}
	else
	{
		ImGui::StyleColorsLight();

		auto& colors = style->Colors;

		ui.theme.editor_palette = { {
			ImGui::GetColorU32(colors[ImGuiCol_Text]), // Default
			0xffff0c06,	// Keyword
			0xff008000,	// Number
			0xff2020a0,	// String
			0xff304070, // Char literal
			0xff000000, // Punctuation
			0xff406060,	// Preprocessor
			0xff404040, // Identifier
			0xff606010, // Known identifier
			0xffc040a0, // Preproc identifier
			0xff205020, // Comment (single line)
			0xff405020, // Comment (multi line)
			ImGui::GetColorU32(colors[ImGuiCol_WindowBg]), // Background
			0xff000000, // Cursor
			ImGui::GetColorU32(colors[ImGuiCol_TextSelectedBg]), // Selection
			0xa00010ff, // ErrorMarker
			0x80f08000, // Breakpoint
			ImGui::GetColorU32(colors[ImGuiCol_Border]), // Line number
			ImGui::GetColorU32(colors[ImGuiCol_WindowBg]), // Current line fill
			ImGui::GetColorU32(colors[ImGuiCol_WindowBg]), // Current line fill (inactive)
			ImGui::GetColorU32(colors[ImGuiCol_Border]), // Current line edge
		} };

		ui.theme.color_accent = ImGui::GetColorU32(colors[ImGuiCol_TextSelectedBg]);
	}

	for (auto& source : ui.source_map)
	{
		auto editor = source.second.getTextEditor();
		if (editor != nullptr) {
			editor->SetPalette(ui.theme.editor_palette);
		}
	}

	// XXX: dpi aware?? ie. scale with dpi_scale?

	/*style->WindowPadding = ImVec2(4.0f, 4.0f); // default 8
	style->FramePadding = ImVec2(6.0f, 6.0f);
	//style->CellPadding = ImVec2(6.0f, 6.0f);
	style->ItemSpacing = ImVec2(6.0f, 6.0f);
	style->ItemInnerSpacing = ImVec2(6.0f, 6.0f);
	style->IndentSpacing = 6.0f;*/

	style->ScrollbarSize = 18.0f; // default 14.0f
	style->ScrollbarRounding = 0.0f; // default 9.0f
	style->GrabMinSize = 12.0f; // default 10.0f
	style->TabRounding = 0.0f; // default 4.0f

	// Keep the previous hover-only close buttons and plain tab headers.
	style->TabCloseButtonMinWidthSelected = 0.0f;
	style->TabBarOverlineSize = 0.0f;

	if (ui.hosted)
	{
		std::lock_guard<std::mutex> guard(ui.sessions_mutex);
		applyHostedTheme(ui.theme, ui.theme.hosted_colors);
		ui.theme.hosted_colors_dirty = false;
	}
	configureMemoryEditor();
	return true;
}
