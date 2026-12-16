#include "../Common/pch.h"
#include "GuiInternal.h"
#include "gui.h"
#include "imgui.h"

Gui::SessionLoad::SessionLoad(const std::string& _file) : file(_file)
{
	result = std::async(std::launch::async, [this] {
		return Session::load(file, abort);
	});
}

static void rememberSession(const std::string& _file)
{
	Settings::get().addUIRecentSessionFile(_file);
#ifndef WONDERLEAK_GUI_TEST
	SHAddToRecentDocs(SHARD_PATHW, Util::string2wstring(_file).c_str());
#endif
}

// Only the render thread publishes a loaded session and its history. No worker
// needs sessions_mutex, including when shutdown is waiting for it.
void Gui::finishLoads(State& ui)
{
	for (auto it = ui.pending_loads.begin(); it != ui.pending_loads.end(); )
	{
		if (it->result.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
		{
			++it;
			continue;
		}

		auto session = it->result.get();
		if (it->abort) {
			gui_log(LogLevel::status, Util::string_format("Canceled loading file '%s'.\n", it->file.c_str()));
		}
		else if (!session) {
			gui_log(LogLevel::error, Util::string_format("Failed to load file '%s'.\n", it->file.c_str()));
		}
		else
		{
			auto& ss = ui.sessions.emplace_back(std::move(session));
			ss.rebuild_on_ready = it->rebuild_on_ready;
			rememberSession(it->file);
		}

		it = ui.pending_loads.erase(it);
	}
}

void Gui::cancelLoads(State& ui)
{
	for (auto& load : ui.pending_loads) {
		load.abort = true;
	}
	for (auto& load : ui.pending_loads) {
		load.result.wait();
	}
	ui.pending_loads.clear();
}

bool Gui::openSession(State& ui, HWND _hwnd, const std::string& _session_file)
{
	bool success = false;

	do
	{
		if (!Util::isValidFile(_session_file)) {
			break;
		}

		for (auto& session : ui.sessions)
		{
			if (session.session->getSessionFile().compare(_session_file) == 0)
			{
				ImGui::SetWindowFocus(session.tab_title.c_str());

				return true;
			}
		}

		ui.pending_loads.emplace_back(_session_file);

		success = true;

	} while (0);

	if (!success) {
		MessageBoxW(_hwnd, L"Failed to open the session file.", _T(APPLICATION_TITLE) L" - Open...", MB_OK | MB_ICONEXCLAMATION);
	}

	return success;
}

static std::string chooseSessionFile(HWND _hwnd, bool _save)
{
#ifdef WONDERLEAK_GUI_TEST
	if (_save) {
		return Gui::GuiChecks::roundtrip_file;
	}
#endif
	wchar_t file_path[Gui::max_path_chars] = {};

	OPENFILENAMEW ofn = {};
	ofn.lStructSize = sizeof(ofn);
	ofn.hwndOwner = _hwnd;
	ofn.lpstrFile = file_path;
	ofn.nMaxFile = ARRAYSIZE(file_path);
	ofn.lpstrFilter = _T(APPLICATION_TITLE) L" Session (*." _T(APPLICATION_SESSION_EXTENSION) L")\0*." _T(APPLICATION_SESSION_EXTENSION) L"\0All Files (*.*)\0*.*\0";
	ofn.nFilterIndex = 1;
	ofn.Flags = OFN_NOCHANGEDIR | OFN_PATHMUSTEXIST | (_save ? OFN_OVERWRITEPROMPT : OFN_FILEMUSTEXIST);
	ofn.lpstrDefExt = _T(APPLICATION_SESSION_EXTENSION);

	if (_save ? GetSaveFileNameW(&ofn) : GetOpenFileNameW(&ofn)) {
		return Util::wstring2string(file_path);
	}
	return {};
}

bool Gui::openSession(State& ui, HWND _hwnd)
{
	const auto path = chooseSessionFile(_hwnd, false);
	return !path.empty() && openSession(ui, _hwnd, path);
}

bool Gui::saveSession(HWND _hwnd, SessionState* _ss, bool _save_as)
{
	// Closing a background tab may save a different session from the active one.
	if (!_ss || !_ss->session) {
		return false;
	}

	auto path = _ss->session->getSessionFile();
	_save_as = _save_as || path.empty();
	if (_save_as)
	{
		path = chooseSessionFile(_hwnd, true);
		if (path.empty()) {
			return false;
		}
	}

	if (!_ss->session->save(path, SessionFileFormat::msgpack))
	{
		const auto caption = _save_as ? _T(APPLICATION_TITLE) L" - Save As..." : _T(APPLICATION_TITLE) L" - Save...";
		MessageBoxW(_hwnd, L"Failed to save the session file.", caption, MB_OK | MB_ICONEXCLAMATION);
		return false;
	}

	rememberSession(path);
	return true;
}

void Gui::closeSessions(State& ui, HWND _hwnd)
{
	// Other views keep a pointer to the active node. Unlink closed nodes
	// without moving the surviving sessions into their slots.
	ui.sessions.remove_if([&ui, _hwnd](SessionState& _ss)
	{
		bool erase = false;
		bool silent = false;

		assert(_ss.session != nullptr);
		assert(_ss.enabled != nullptr);

		if (_ss.session->isState(ProfilingState::psReady))
		{
			if (_ss.session->isEmpty())
			{
				erase = true;
				silent = true;
			}
			else  if (*_ss.enabled == false)
			{
				erase = true;
			}
		}

		if (erase && !silent)
		{
			bool cancel_close = false;

			auto caption = Util::string2wstring(Util::string_format(APPLICATION_TITLE " - %s", _ss.tab_title.c_str()));

			// XXX: This be an ImGui modal dialog instead of MessageBoxW as we are blocking the mesage pump.

			if (_ss.session->isDirty())
			{
				switch (MessageBoxW(_hwnd, L"Do you want to save this session?", caption.c_str(), MB_YESNOCANCEL | MB_ICONQUESTION))
				{
				case IDCANCEL:
					cancel_close = true;
					break;
				case IDYES:
					if (!saveSession(_hwnd, &_ss)) {
						cancel_close = true;
					}
					break;
				default:
					break;
				}
			}
			else if (MessageBoxW(_hwnd, L"Are you sure you want to close this session?", caption.c_str(), MB_YESNO | MB_ICONQUESTION) == IDNO) {
				cancel_close = true;
			}

			if (cancel_close)
			{
				*_ss.enabled = true;
				erase = false;
			}
		}
		if (erase && ui.current_ss == &_ss)
		{
			ui.current_ss = nullptr;
		}
		return erase;
	});
}
