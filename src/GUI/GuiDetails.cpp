#include "../Common/pch.h"
#include "GuiInternal.h"
#include "GuiWidgets.h"
#include "../../lib/imgui_club/imgui_memory_editor/imgui_memory_editor.h"

static MemoryEditor memory_editor;

void Gui::configureMemoryEditor()
{
	memory_editor.ReadOnly = true;
	memory_editor.OptAddrDigitsCount = 16;
	memory_editor.OptShowOptions = false;
	memory_editor.OptShowDataPreview = false;
	memory_editor.OptUpperCaseHex = false;
	memory_editor.OptGreyOutZeroes = false;
}

void Gui::drawMemory(State& ui)
{
	if (!ui.show_window_memory) {
		return;
	}

	if (ImGui::Begin("Memory", ui.hosted ? nullptr : &ui.show_window_memory, ImGuiWindowFlags_NoCollapse))
	{
		do
		{
			if (ui.current_ss == nullptr) {
				break;
			}

			if (ui.current_ss->selected_leak == nullptr) {
				break;
			}

			if (ui.current_ss->selected_leak->data_sz == 0) {
				break;
			}

			if (ui.current_ss->selected_leak->data_sz > sizeof(SnapshotMemoryLeak::data)) {
				BREAK_ASSERT;
			}

			ImGui::PushFont(ui.theme.font_code, ui.theme.code_font_size);

#ifdef WONDERLEAK_GUI_TEST
			ui.checks.memory = memory_editor.ReadOnly;
#endif
			memory_editor.DrawContents((void*)&ui.current_ss->selected_leak->data, (size_t)ui.current_ss->selected_leak->data_sz, (size_t)ui.current_ss->selected_leak->value);

			ImGui::PopFont();

		} while (0);
	}

	ImGui::End();
}

void Gui::drawSource(State& ui, HWND _hwnd, ImGuiID _dock_id)
{
	if (!ui.show_window_source) {
		return;
	}

	const SourceFile* select_source = nullptr;

	do
	{
		if (ui.current_ss == nullptr) {
			break;
		}

		if (ui.current_ss->src_scrolled) {
			break;
		}

		if (ui.current_ss->src_lineno == INVALID_SRCLINE_NUMBER) {
			break;
		}

		if (ui.current_ss->src_path.empty()) {
			break;
		}

		auto source_it = ui.source_map.find(ui.current_ss->src_path);
		if (source_it == ui.source_map.end())
		{
			source_it = ui.source_map.emplace(
				std::piecewise_construct,
				std::forward_as_tuple(ui.current_ss->src_path),
				std::forward_as_tuple(ui.current_ss->src_path)
			).first;

			// if load fails, we leave it in the map so we dont try to build again next time user clicks.
			if (!source_it->second.load()) {
				break;
			}

			auto editor = source_it->second.getTextEditor();

			editor->SetPalette(ui.theme.editor_palette);
		}
		else
		{
			if (!source_it->second.isValid()) {
				break;
			}
		}

		DEBUGBREAK_ASSERT(source_it->second.isValid());
		DEBUGBREAK_ASSERT(source_it->second.getDataSize() != 0);

		source_it->second.setActive(true);

		select_source = &source_it->second;

	} while (0);

	for (auto& source : ui.source_map)
	{
		if (!source.second.isValid()) {
			continue;
		}

		if (!source.second.isActive()) {
			continue;
		}

		if (select_source == &source.second)
		{
			// This will close any popups, like the right click call stack popup.
			if (!ui.callstack_popup_visible) {
				ImGui::SetNextWindowFocus();
			}
		}

		ImGui::SetNextWindowDockID(_dock_id, ImGuiCond_Once);


		// Note: getFileNameUnique() will have a format of "filename##PATH_HASH" so we get a uniwque window
		// for two file with same name but different paths.
		auto visible = ImGui::Begin(source.second.getFileNameUnique(), source.second.getActivePtr(), ImGuiWindowFlags_NoCollapse);

		ImGui::BeginWindowPopupAndHover(
			[&source](void)->void
			{
				if (ImGui::MenuItem("Copy File Path to Clipboard")) {
					ImGui::SetClipboardText(source.second.getFilePath());
				}

				if (ImGui::MenuItem("Copy File Name to Clipboard")) {
					ImGui::SetClipboardText(source.second.getFileName());
				}

				if (ImGui::MenuItem("Locate File in Explorer...")) {
					Util::locateFile(source.second.getFilePath());
				}

				if (ImGui::MenuItem("Open File in External Editor...")) {

					auto cmd = Settings::get().getUIExternalEditor();
					if (!cmd.empty())
					{
						Util::replace(cmd, WONDERLEAK_EXTERNAL_EDITOR_SOURCE_PATH, source.second.getFilePath());

						int line = 0;

						auto editor = source.second.getTextEditor();
						if (editor != nullptr) {
							line = editor->GetCursorPosition().mLine + 1;
						}

						Util::replace(cmd, WONDERLEAK_EXTERNAL_EDITOR_SOURCE_LINE, std::to_string(line));

						Util::runCommand(cmd);
					}
				}
			},
			[&source](void)->void
			{
				ImGui::SetTooltip(
					"%s - %s - %s",
					source.second.getFilePath(),
					Util::sz2string(source.second.getFileSize()).c_str(),
					source.second.getEncoding()
				);
			}
			);

		if (visible)
		{
			// Check the selected file once per navigation, not every rendered frame.
			if (select_source == &source.second && Settings::get().getUIConfirmModifiedSourceFileReload() && source.second.changed()) {
				ImGui::OpenPopup("Reload?");
			}

			if (ImGui::BeginPopupModal("Reload?", nullptr, ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_AlwaysAutoResize))
			{
				ImGui::Text("The file:\n\n%s\n\nhas been modified, do you want to reload it?\n", source.second.getFilePath());

				if (ImGui::Button("Yes"))
				{
					if (source.second.load())
					{
						auto editor = source.second.getTextEditor();
						if (editor != nullptr) {
							editor->SetPalette(ui.theme.editor_palette);
						}

						// External edits may have changed ignore tags.
						rebuildSessions(ui);
					}

					ImGui::CloseCurrentPopup();
				}

				ImGui::SameLine();

				if (ImGui::Button("No")) {
					ImGui::CloseCurrentPopup();
				}

				ImGui::SameLine();

				if (ImGui::Button("No (Don't ask again)"))
				{
					source.second.setIgnoreChanges();

					ImGui::CloseCurrentPopup();
				}

				ImGui::EndPopup();
			}

			// A file can disappear or become unreadable while the dialog is open.
			if (!source.second.isValid())
			{
				ImGui::End();
				continue;
			}

			// Note: ImGuiWindowFlags_NoMove seems to gen a nullptr if we undock the source file window.
			if (ImGui::BeginChild("##source", ImVec2(), false, ImGuiWindowFlags_HorizontalScrollbar))
			{
				ImGui::PushFont(ui.theme.font_code, ui.theme.code_font_size);

				auto editor = source.second.getTextEditor();

				editor->Render("##source");

				// only scroll onces after user click backtrace entry.
				if (select_source == &source.second)
				{
					auto line_height = ImGui::GetTextLineHeight();

					auto select_line = ui.current_ss->src_lineno - 1;

					float scroll_line = static_cast<float>(select_line);

					auto visible_lines = std::floor(ImGui::GetWindowSize().y / line_height);
					if (select_line > visible_lines) {
						scroll_line -= std::floor(visible_lines / 2.0f);
					}

					ImGui::SetScrollY(line_height * scroll_line);

					if (!ui.current_ss->src_scrolled)
					{
						editor->SetSelection(TextEditor::Coordinates(select_line, 0), TextEditor::Coordinates(select_line, 0), TextEditor::SelectionMode::Line);

						ui.current_ss->src_scrolled = true;
					}
				}

				ImGui::PopFont();
			}

			ImGui::EndChild();

		} // if (ImGui::Begin

		ImGui::End();

	} // for
}
