#include "../Common/pch.h"
#include "GuiInternal.h"
#include "GuiWidgets.h"
#include "../../lib/imgui/misc/cpp/imgui_stdlib.h"

typedef struct _TempSettings
{
	const char* error;
	bool valid;

	bool rebuild_sessions;
	bool reload_sources;

	bool ui_startmaximized;
	bool ui_shownewsession;
	bool ui_confirmmodifiedsourcefilereload;
	std::string ui_externaleditor;

	bool ui_theme_dark;
	std::string ui_theme_uifontname;
	std::string ui_theme_uifontsize;
	std::string ui_theme_codefontname;
	std::string ui_theme_codefontsize;
	bool ui_theme_syntaxhighlight;

	SnapshotFilter filter;
	FilterItem filter_item;

	std::string symbols_externalmodulepaths;
	std::string symbols_ignorefunctions;
	std::string symbols_sourcesearchpaths;
	bool symbols_pdb_usentsymbolpath;
	std::string symbols_pdb_customntsymbolpath;
	bool symbols_pdb_usesourceserver;
	std::string symbols_pdb_sourceservercachepath;
	bool symbols_displaysourcefiles;
	bool symbols_querysourcefiles;

	void reset(bool _default)
	{
		this->error = "";
		this->valid = true;

		this->rebuild_sessions = false;
		this->reload_sources = false;

		auto& settings = Settings::get();

		// UI
		this->ui_startmaximized = settings.getUIStartMaximized(_default);
		this->ui_shownewsession = settings.getUIShowNewSession(_default);
		this->ui_confirmmodifiedsourcefilereload = settings.getUIConfirmModifiedSourceFileReload(_default);
		this->ui_externaleditor = settings.getUIExternalEditor(_default);

		// UI.Theme
		this->ui_theme_dark = settings.getUIThemeDark(_default);
		this->ui_theme_uifontname = settings.getUIThemeUIFontName(_default);
		this->ui_theme_uifontsize = Util::string_format("%.0f", settings.getUIThemeUIFontSize(_default));
		this->ui_theme_codefontname = settings.getUIThemeCodeFontName(_default);
		this->ui_theme_codefontsize = Util::string_format("%.0f", settings.getUIThemeCodeFontSize(_default));
		this->ui_theme_syntaxhighlight = settings.getUIThemeSyntaxHighlight(_default);

		// UI.Filters
		this->filter_item = FilterItem();
		this->filter = settings.getCoreDefaultSnapshotFilter(_default);

		// Symbols
		this->symbols_externalmodulepaths = settings.getSymbolsExternalModulePaths(_default);
		this->symbols_ignorefunctions = settings.getSymbolsIgnoreFunctions(_default);
		this->symbols_sourcesearchpaths = settings.getSymbolsSourceSearchPaths(_default);
		this->symbols_pdb_usentsymbolpath = settings.getSymbolsPDBUseNTSymbolPath(_default);
		this->symbols_pdb_customntsymbolpath = settings.getSymbolsPDBCustomNTSymbolPath(_default);
		this->symbols_pdb_usesourceserver = settings.getSymbolsPDBUseSourceServer(_default);
		this->symbols_pdb_sourceservercachepath = settings.getSymbolsPDBSourceServerCachePath(_default);
		this->symbols_displaysourcefiles = settings.getSymbolsDisplaySourceFiles(_default);
		this->symbols_querysourcefiles = settings.getSymbolsQuerySourceFiles(_default);
	}

	void apply(HWND _hwnd)
	{
		auto& settings = Settings::get();

		// UI
		settings.setUIStartMaximized(this->ui_startmaximized);
		settings.setUIShowNewSession(this->ui_shownewsession);
		settings.setUIConfirmModifiedSourceFileReload(this->ui_confirmmodifiedsourcefilereload);
		settings.setUIExternalEditor(this->ui_externaleditor);

		// UI.Theme

		// we reload sources if we have enabled/disabled syntax highlighting.
		if (settings.getUIThemeSyntaxHighlight() != this->ui_theme_syntaxhighlight) {
			this->reload_sources = true;
		}

		settings.setUIThemeDark(this->ui_theme_dark);
		settings.setUIThemeUIFontName(this->ui_theme_uifontname);
		settings.setUIThemeUIFontSize(Util::string2float(this->ui_theme_uifontsize));
		settings.setUIThemeCodeFontName(this->ui_theme_codefontname);
		settings.setUIThemeCodeFontSize(Util::string2float(this->ui_theme_codefontsize));
		settings.setUIThemeSyntaxHighlight(this->ui_theme_syntaxhighlight);

		// UI.Filters
		settings.setCoreDefaultSnapshotFilter(this->filter);

		// Symbols

		// We must rebuild sessions if the external modules have changed, as what we consider external may have changed.
		if (settings.getSymbolsExternalModulePaths().compare(this->symbols_externalmodulepaths) != 0) {
			this->rebuild_sessions = true;
		}

		if (settings.getSymbolsIgnoreFunctions().compare(this->symbols_ignorefunctions) != 0) {
			this->rebuild_sessions = true;
		}

		// We must rebuild sessions if query source files has changed as this effects how allocation get tagged.
		if (settings.getSymbolsQuerySourceFiles() != this->symbols_querysourcefiles) {
			this->rebuild_sessions = true;
		}

		// We must reload sources if we changes the source search paths, as a previously invalid
		// SourceFile may now have a valid path (or vica versa).
		// We must also rebuild sessions as the nosource flag may be effected by the source search path.
		if (settings.getSymbolsSourceSearchPaths().compare(this->symbols_sourcesearchpaths) != 0)
		{
			this->reload_sources = true;
			this->rebuild_sessions = true;
		}

		settings.setSymbolsExternalModulePaths(this->symbols_externalmodulepaths);
		settings.setSymbolsIgnoreFunctions(this->symbols_ignorefunctions);
		settings.setSymbolsSourceSearchPaths(this->symbols_sourcesearchpaths);
		settings.setSymbolsPDBUseNTSymbolPath(this->symbols_pdb_usentsymbolpath);
		settings.setSymbolsPDBCustomNTSymbolPath(this->symbols_pdb_customntsymbolpath);
		settings.setSymbolsPDBUseSourceServer(this->symbols_pdb_usesourceserver);
		settings.setSymbolsPDBSourceServerCachePath(this->symbols_pdb_sourceservercachepath);
		settings.setSymbolsDisplaySourceFiles(this->symbols_displaysourcefiles);
		settings.setSymbolsQuerySourceFiles(this->symbols_querysourcefiles);

		settings.save();

	}

	void validate(void)
	{
		this->error = "";
		this->valid = true;

		auto& settings = Settings::get();

		// UI
		VALIDATE_SETTING(settings.validateUIStartMaximized(this->ui_startmaximized), "Invalid start maximized");
		VALIDATE_SETTING(settings.validateUIShowNewSession(this->ui_shownewsession), "Invalid show new session");
		VALIDATE_SETTING(settings.validateUIConfirmModifiedSourceFileReload(this->ui_confirmmodifiedsourcefilereload), "Invalid modified source file reload");
		VALIDATE_SETTING(settings.validateUIExternalEditor(this->ui_externaleditor), "Invalid external editor");

		// UI.Theme
		VALIDATE_SETTING(settings.validateUIThemeDark(this->ui_theme_dark), "Invalid theme dark");
		VALIDATE_SETTING(settings.validateUIThemeUIFontName(this->ui_theme_uifontname), "Invalid UI font name");
		VALIDATE_SETTING(settings.validateUIThemeUIFontSize(Util::string2float(this->ui_theme_uifontsize)), "Invalid UI font size");
		VALIDATE_SETTING(settings.validateUIThemeCodeFontName(this->ui_theme_codefontname), "Invalid code font name");
		VALIDATE_SETTING(settings.validateUIThemeCodeFontSize(Util::string2float(this->ui_theme_codefontsize)), "Invalid UI code size");
		VALIDATE_SETTING(settings.validateUIThemeSyntaxHighlight(this->ui_theme_syntaxhighlight), "Invalid UI syntax highlight");

		// Core.Filters
		VALIDATE_SETTING(settings.validateCoreDefaultSnapshotFilter(this->filter), "Invalid default filters");

		// Symbols
		VALIDATE_SETTING(settings.validateSymbolsExternalModulePaths(this->symbols_externalmodulepaths), "Invalid external module paths");
		VALIDATE_SETTING(settings.validateSymbolsIgnoreFunctions(this->symbols_ignorefunctions), "Invalid ignore functions");
		VALIDATE_SETTING(settings.validateSymbolsSourceSearchPaths(this->symbols_sourcesearchpaths), "Invalid source search paths");
		VALIDATE_SETTING(settings.validateSymbolsPDBUseNTSymbolPath(this->symbols_pdb_usentsymbolpath), "Invalid PDB use _NT_SYMBOL_PATH");
		VALIDATE_SETTING(settings.validateSymbolsPDBCustomNTSymbolPath(this->symbols_pdb_customntsymbolpath), "Invalid PDB custom _NT_SYMBOL_PATH");
		VALIDATE_SETTING(settings.validateSymbolsPDBUseSourceServer(this->symbols_pdb_usesourceserver), "Invalid PDB use source server");
		VALIDATE_SETTING(settings.validateSymbolsPDBSourceServerCachePath(this->symbols_pdb_sourceservercachepath), "Invalid PDB source server cache path");
		VALIDATE_SETTING(settings.validateSymbolsDisplaySourceFiles(this->symbols_displaysourcefiles), "Invalid display source files");
		VALIDATE_SETTING(settings.validateSymbolsQuerySourceFiles(this->symbols_querysourcefiles), "Invalid query source files");
	}

} TempSettings;

void Gui::drawSettings(State& ui, HWND _hwnd)
{
	static TempSettings tmp_settings;
	if (ui.show_popup_settings)
	{
		tmp_settings.reset(false);

		ImGui::OpenPopup("Settings...");

		ui.show_popup_settings = false;
	}

	ImGui::SetNextWindowSize(ImVec2(ImGui::GetTextLineHeight() * 32, ImGui::GetTextLineHeight() * 30), ImGuiCond_Once);

	if (ImGui::BeginPopupModal("Settings...", nullptr, ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoCollapse))
	{
		if (ImGui::BeginTabBar("##SettingsTabs", ImGuiTabBarFlags_None))
		{
			if (ImGui::BeginTabItem("Application"))
			{
				if (!ui.hosted)
				{
					ImGui::Checkbox("Start application maximized", &tmp_settings.ui_startmaximized);

					ImGui::Checkbox("Show 'New Session' window upon startup", &tmp_settings.ui_shownewsession);

					ImGui::Checkbox("Confirm before reloading modified source files", &tmp_settings.ui_confirmmodifiedsourcefilereload);
				}

				ImGui::TextUnformatted("External Editor:");
				ImGui::PushItemWidth(-(ImGui::GetTextLineHeight() * 1));
				if (ImGui::InputText("##External Editor", &tmp_settings.ui_externaleditor)) {
					tmp_settings.validate();
				}
				ImGui::PopItemWidth();
				ImGui::SameLine();
				ImGui::HelpMarker(
					"Use %s for the current source code file and %s for the currently selected line number.",
					WONDERLEAK_EXTERNAL_EDITOR_SOURCE_PATH,
					WONDERLEAK_EXTERNAL_EDITOR_SOURCE_LINE
				);

				ImGui::EndTabItem();
			}

			if (ImGui::BeginTabItem("Filters"))
			{
				ImGui::TextUnformatted("Default filters for a new snapshot:");

				drawFilters(tmp_settings.filter, tmp_settings.filter_item);

				ImGui::EndTabItem();
			}

			if (ImGui::BeginTabItem("Symbols"))
			{
				ImGui::TextUnformatted("External module paths:");
				ImGui::PushItemWidth(-1.0f);
				if (ImGui::InputText("##External module paths", &tmp_settings.symbols_externalmodulepaths)) {
					tmp_settings.validate();
				}
				ImGui::PopItemWidth();

				ImGui::TextUnformatted("Tag as ignore, allocations with call stacks that contain these functions:");
				ImGui::PushItemWidth(-1.0f);
				if (ImGui::InputText("##Ignore functions", &tmp_settings.symbols_ignorefunctions)) {
					tmp_settings.validate();
				}
				ImGui::PopItemWidth();

				ImGui::Checkbox("Display source files", &tmp_settings.symbols_displaysourcefiles);

				ImGui::Checkbox("Query source files", &tmp_settings.symbols_querysourcefiles);

				ImGui::TextUnformatted("Source file local search paths:");
				ImGui::PushItemWidth(-1.0f);
				if (ImGui::InputText("##Source search paths", &tmp_settings.symbols_sourcesearchpaths)) {
					tmp_settings.validate();
				}
				ImGui::PopItemWidth();

				ImGui::NewLine();

				ImGui::TextUnformatted("PDB Symbols:");

				ImGui::Checkbox("Use _NT_SYMBOL_PATH", &tmp_settings.symbols_pdb_usentsymbolpath);

				int pdb_flags = ImGuiInputTextFlags_None;
				if (tmp_settings.symbols_pdb_usentsymbolpath) {
					pdb_flags |= ImGuiInputTextFlags_ReadOnly;
				}

				ImGui::BeginDisabled(tmp_settings.symbols_pdb_usentsymbolpath);
				ImGui::TextUnformatted("Custom symbol path:");
				ImGui::PushItemWidth(-1.0f);
				if (ImGui::InputText("##Custom symbol path", &tmp_settings.symbols_pdb_customntsymbolpath, pdb_flags)) {
					tmp_settings.validate();
				}
				ImGui::PopItemWidth();
				ImGui::EndDisabled();

				ImGui::Checkbox(
					"Use source server for trusted PDBs (can execute commands)",
					&tmp_settings.symbols_pdb_usesourceserver);

				pdb_flags = ImGuiInputTextFlags_None;
				if (!tmp_settings.symbols_pdb_usesourceserver) {
					pdb_flags |= ImGuiInputTextFlags_ReadOnly;
				}

				ImGui::BeginDisabled(!tmp_settings.symbols_pdb_usesourceserver);
				ImGui::TextUnformatted("Source server cache path:");
				ImGui::PushItemWidth(-1.0f);
				if (ImGui::InputText("##Source server cache path", &tmp_settings.symbols_pdb_sourceservercachepath, pdb_flags)) {
					tmp_settings.validate();
				}
				ImGui::PopItemWidth();
				ImGui::EndDisabled();

				ImGui::EndTabItem();
			}

			if (!ui.hosted)
			{
				if (ImGui::BeginTabItem("Theme"))
				{
					ImGui::TextUnformatted("UI font name:");
					ImGui::PushItemWidth(-1.0f);
					if (ImGui::InputText("##UI font name", &tmp_settings.ui_theme_uifontname)) {
						tmp_settings.validate();
					}
					ImGui::PopItemWidth();

					ImGui::TextUnformatted("UI font size:");
					ImGui::PushItemWidth(-1.0f);
					if (ImGui::InputText("##UI font size", &tmp_settings.ui_theme_uifontsize)) {
						tmp_settings.validate();
					}
					ImGui::PopItemWidth();

					ImGui::TextUnformatted("Code font name:");
					ImGui::PushItemWidth(-1.0f);
					if (ImGui::InputText("##Code font name", &tmp_settings.ui_theme_codefontname)) {
						tmp_settings.validate();
					}
					ImGui::PopItemWidth();

					ImGui::TextUnformatted("Code font size:");
					ImGui::PushItemWidth(-1.0f);
					if (ImGui::InputText("##Code font size", &tmp_settings.ui_theme_codefontsize)) {
						tmp_settings.validate();
					}
					ImGui::PopItemWidth();

					ImGui::Checkbox("Syntax Highlight", &tmp_settings.ui_theme_syntaxhighlight);

					ImGui::Checkbox("Dark mode", &tmp_settings.ui_theme_dark);

					ImGui::EndTabItem();
				}
			}

			ImGui::EndTabBar();
		}

		ImGui::PushStyleColor(ImGuiCol_Text, (ImVec4)ImColor::ImColor(255, 0, 0, 192));
		ImGui::Text(tmp_settings.error);
		ImGui::PopStyleColor(1);

		ImGui::BeginDisabled(!tmp_settings.valid);

		if (actionButton("Apply"))
		{
			tmp_settings.apply(_hwnd);

			ui.theme.style_dirty = true;

			ImGui::CloseCurrentPopup();
		}

		ImGui::EndDisabled();

		ImGui::SameLine();

		if (ImGui::Button("Reset to Defaults")) {
			tmp_settings.reset(true);
		}

		ImGui::SameLine();

		if (ImGui::Button("Cancel"))
		{
			ImGui::CloseCurrentPopup();
		}

		if (tmp_settings.rebuild_sessions)
		{
			tmp_settings.rebuild_sessions = false;

			rebuildSessions(ui);
		}

		if (tmp_settings.reload_sources)
		{
			tmp_settings.reload_sources = false;

			auto ui_theme_syntaxhighlight = Settings::get().getUIThemeSyntaxHighlight();

			for (auto& source : ui.source_map)
			{
				if (source.second.load())
				{
					auto editor = source.second.getTextEditor();
					if (editor != nullptr) {
						editor->SetPalette(ui.theme.editor_palette);
					}

					source.second.updateSyntaxHighlighting(ui_theme_syntaxhighlight);
				}
			}
		}

		ImGui::EndPopup();
	}
}

// Read the bundled text directly so viewing it needs no Windows file association.
static void drawDocument(Gui::State& ui, const char* _title, const char* _file)
{
	const auto size = ImGui::GetMainViewport()->WorkSize;
	const float line = ImGui::GetTextLineHeight();
	ImGui::SetNextWindowSize(ImVec2(min(line * 50, size.x * 0.9f),
		min(line * 32, size.y * 0.9f)), ImGuiCond_Appearing);

	bool open = true;
	if (ImGui::BeginPopupModal(_title, &open, ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoCollapse))
	{
		if (ImGui::IsWindowAppearing())
		{
			std::string path;
			if (!Util::getSpecialDirectory(Util::SpecialDirectories::sdApplication, path, nullptr, _file) ||
				!Util::readTextFile(path, ui.document_text, nullptr, nullptr, nullptr)) {
				ui.document_text = Util::string_format("Could not read %s in the WonderLeak application folder.", _file);
			}
		}

		ImGui::InputTextMultiline("##document", &ui.document_text,
			ImVec2(-FLT_MIN, -ImGui::GetFrameHeightWithSpacing()),
			ImGuiInputTextFlags_ReadOnly | ImGuiInputTextFlags_WordWrap);
		if (ImGui::Button("Close")) {
			ImGui::CloseCurrentPopup();
		}
		ImGui::EndPopup();
	}
}

void Gui::drawHelpDialogs(State& ui)
{
	if (ui.show_popup_release_notes)
	{
		ImGui::OpenPopup("Release Notes");
		ui.show_popup_release_notes = false;
	}
	drawDocument(ui, "Release Notes", APPLICATION_RELEASENOTES_FILE);

	if (ui.show_popup_about)
	{
		ImGui::OpenPopup("About...");
		ui.show_popup_about = false;
	}

	ImGui::SetNextWindowSize(ImVec2(ImGui::GetTextLineHeight() * 32, -FLT_MIN), ImGuiCond_Once);

	if (ImGui::BeginPopupModal("About...", nullptr, ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoCollapse))
	{
		ImGui::TextUnformatted(APPLICATION_TITLE " " APPLICATION_VERSION_STRING);

		ImGui::TextUnformatted(APPLICATION_ABOUT_COPYRIGHT);

		if (ImGui::SmallButton("MIT License")) {
			ImGui::OpenPopup("MIT License");
		}

		ImGui::SameLine();

		if (ImGui::SmallButton("Third Party Licenses")) {
			ImGui::OpenPopup("Third Party Licenses");
		}

		drawDocument(ui, "MIT License", APPLICATION_EULA_FILE);
		drawDocument(ui, "Third Party Licenses", APPLICATION_THIRDPARTYLICENSE_FILE);

#ifdef _DEBUG
		ImGui::Text("Application Framerate: %.3f ms/frame (%.1f FPS)", 1000.0f / ImGui::GetIO().Framerate, ImGui::GetIO().Framerate);
#endif
		if (ImGui::Button("Close")) {
			ImGui::CloseCurrentPopup();
		}

		ImGui::EndPopup();
	}
}
