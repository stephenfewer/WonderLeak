#include "../Common/pch.h"
//
#include "Settings.h"
#include "../WonderLeak.h"

Settings& Settings::get(const std::string& _initial_file)
{
	static Settings settings(_initial_file);

	return settings;
}

Settings::Settings(const std::string& _file) : settings_file(_file)
{
	this->json = std::make_unique<nlohmann::json>();

	this->dirty = true;

	if (this->settings_file.empty() && !Util::getSpecialDirectory(Util::SpecialDirectories::sdApplicationLocal, this->settings_file, APPLICATION_TITLE, APPLICATION_SETTINGS_FILE, true)) {
		DEBUGBREAK_PRINT("Util::getSpecialDirectory failed.");
	}

	if (!this->load()) {
		this->reset();
	}
}

Settings::~Settings(void)
{
	this->save();
}

bool Settings::load(void)
{
	if (!Util::isValidFile(this->settings_file))
	{
		this->reset();
		return true;
	}

	try
	{
		std::ifstream ifs(Util::string2wstring(this->settings_file).c_str());
		auto settings = nlohmann::json::parse(ifs);
		if (!settings.is_object()) {
			return false;
		}

		// Getters insert defaults into missing sections. Drop malformed sections
		// before indexing them, preserving the rest of the user's preferences.
		auto ensure_section = [](nlohmann::json& _parent, const char* _name)->nlohmann::json&
		{
			auto& section = _parent[_name];
			if (!section.is_object()) {
				section = nlohmann::json::object();
			}
			return section;
		};
		const auto& version = ensure_section(settings, APPLICATION_TITLE);
		auto& core = ensure_section(settings, "Core");
		auto& pdb = ensure_section(ensure_section(settings, "Symbols"), "PDB");
		auto& ui = ensure_section(settings, "UI");
		ensure_section(ui, "Theme");
		ensure_section(ensure_section(ui, "LastSession"), "Options");

		const auto major = version.value("major", 0);
		const auto minor = version.value("minor", 0);
		if (major < 1 || (major == 1 && minor < 5))
		{
			// Older releases enabled source-server commands by default.
			// Reset that inherited preference so 1.5.0 requires a deliberate
			// opt-in after the security risk is visible in the UI and help.
			pdb.erase("UseSourceServer");
		}

		// Automatic updates were removed in 1.5.0.
		ui.erase("AutoUpdate");
		core.erase("LastUpdate");

		std::lock_guard<std::mutex> guard(this->settings_mutex);
		this->recent_session_file.from_json(ui, "RecentSessionFile");
		this->recent_target_file.from_json(ui, "RecentTargetFile");
		this->recent_target_directory.from_json(ui, "RecentTargetDirectory");
		this->recent_target_commandline.from_json(ui, "RecentTargetCommandLine");
		this->recent_target_enviroment.from_json(ui, "RecentTargetEnviroment");
		*this->json = std::move(settings);
		this->dirty = false;
		return true;
	}
	catch (...) {
		return false;
	}
}

bool Settings::save(void)
{
	std::lock_guard<std::mutex> guard(this->settings_mutex);
	bool success = true;

	try
	{
		(*this->json)[APPLICATION_TITLE]["major"] = APPLICATION_VERSION_MAJOR;
		(*this->json)[APPLICATION_TITLE]["minor"] = APPLICATION_VERSION_MINOR;
		(*this->json)[APPLICATION_TITLE]["patch"] = APPLICATION_VERSION_PATCH;
#ifdef _WIN64
		(*this->json)[APPLICATION_TITLE]["arch"] = "x64";
#else
		(*this->json)[APPLICATION_TITLE]["arch"] = "x86";
#endif
		(*this->json)["UI"]["RecentSessionFile"] = this->recent_session_file.to_json();

		(*this->json)["UI"]["RecentTargetFile"] = this->recent_target_file.to_json();

		(*this->json)["UI"]["RecentTargetDirectory"] = this->recent_target_directory.to_json();

		(*this->json)["UI"]["RecentTargetCommandLine"] = this->recent_target_commandline.to_json();

		(*this->json)["UI"]["RecentTargetEnviroment"] = this->recent_target_enviroment.to_json();

		auto data = this->json->dump(4);
		std::ofstream ofs(Util::string2wstring(this->settings_file).c_str());
		ofs << data << '\n';
		ofs.close();
		if (!ofs) {
			return false;
		}

		this->dirty = false;
	}
	catch (...) {
		success = false;
	}

	return success;
}

void Settings::reset(void)
{
	std::lock_guard<std::mutex> guard(this->settings_mutex);
	// we want to preserve contents of UI LastSession
	auto last_session = (*this->json)["UI"]["LastSession"];

	this->json->clear();

	(*this->json)[APPLICATION_TITLE]["major"] = APPLICATION_VERSION_MAJOR;
	(*this->json)[APPLICATION_TITLE]["minor"] = APPLICATION_VERSION_MINOR;
	(*this->json)[APPLICATION_TITLE]["patch"] = APPLICATION_VERSION_PATCH;
#ifdef _WIN64
	(*this->json)[APPLICATION_TITLE]["arch"] = "x64";
#else
	(*this->json)[APPLICATION_TITLE]["arch"] = "x86";
#endif

	(*this->json)["UI"]["LastSession"] = last_session;
	this->dirty = true;
}

void Settings::addUIRecentSessionFile(const std::string& _value) {
	std::lock_guard<std::mutex> guard(this->settings_mutex);
	this->dirty |= this->recent_session_file.add(_value);
}

void Settings::clearUIRecentSessionFiles(void) {
	std::lock_guard<std::mutex> guard(this->settings_mutex);
	this->recent_session_file.clear();
	this->dirty = true;
}

const std::list<std::string>& Settings::getUIRecentSessionFiles(void) {
	return this->recent_session_file.get();
}

void Settings::addUIRecentTargetFile(const std::string& _value) {
	std::lock_guard<std::mutex> guard(this->settings_mutex);
	this->dirty |= this->recent_target_file.add(_value);
}

const std::list<std::string>& Settings::getUIRecentTargetFiles(void) {
	return this->recent_target_file.get();
}

bool Settings::hasUIRecentTargetFiles(void) {
	return !this->recent_target_file.empty();
}

void Settings::addUIRecentTargetDirectory(const std::string& _value) {
	std::lock_guard<std::mutex> guard(this->settings_mutex);
	this->dirty |= this->recent_target_directory.add(_value);
}

const std::list<std::string>& Settings::getUIRecentTargetDirectories(void) {
	return this->recent_target_directory.get();
}

bool Settings::hasUIRecentTargetDirectories(void) {
	return !this->recent_target_directory.empty();
}

void Settings::addUIRecentTargetCommandLine(const std::string& _value) {
	std::lock_guard<std::mutex> guard(this->settings_mutex);
	this->dirty |= this->recent_target_commandline.add(_value);
}

const std::list<std::string>& Settings::getUIRecentTargetCommandLines(void) {
	return this->recent_target_commandline.get();
}

bool Settings::hasUIRecentTargetCommandLines(void) {
	return !this->recent_target_commandline.empty();
}

void Settings::addUIRecentTargetEnviroment(const std::string& _value) {
	std::lock_guard<std::mutex> guard(this->settings_mutex);
	this->dirty |= this->recent_target_enviroment.add(_value);
}

const std::list<std::string>& Settings::getUIRecentTargetEnviroments(void) {
	return this->recent_target_enviroment.get();
}

bool Settings::hasUIRecentTargetEnviroments(void) {
	return !this->recent_target_enviroment.empty();
}

std::vector<std::string> Settings::getSymbolsExternalModulePathsVector(void)
{
	// XXX: ideally we would cache this and update via setSymbolsExternalModulePaths();
	// then we can return a reference to the vector.

	// Note: We dont filter out invalid files/dirs so user can have anything they want
	// as a session may have been generated from a different system so the module
	// paths may not be present on the system running the GUI.

	auto paths = this->getSymbolsExternalModulePaths();

	return Util::split(paths, EXTERNAL_MODULE_PATHS_DELIMINATOR);
}

std::vector<std::pair<std::string, std::string>> Settings::getSymbolsIgnoreFunctionsVector(void)
{
	std::vector<std::pair<std::string, std::string>> result;

	auto functions = this->getSymbolsIgnoreFunctions();

	auto ignore_modfunc_vector = Util::split(functions, IGNORE_FUNCTIONS_DELIMINATOR);

	result.reserve(ignore_modfunc_vector.size());

	for (auto& ignore_modfunc : ignore_modfunc_vector)
	{
		auto pos = ignore_modfunc.find(IGNORE_FUNCTIONS_MODULE_DELIMINATOR);

		if (pos != std::string::npos)
		{
			result.emplace_back(
				std::make_pair(
					ignore_modfunc.substr(0, pos),
					ignore_modfunc.substr(pos + 1)
				)
			);
		}
		else
		{
			result.emplace_back(
				std::make_pair(
					"",
					std::move(ignore_modfunc)
				)
			);
		}
	}

	return result;
}

DEF2__(SnapshotFilter, Core, DefaultSnapshotFilter, return _value.isValid();, return SnapshotFilter::DefaultSnapshotFilter;);

std::string Settings::getSymbolsPDBSearchPath(void)
{
	std::string result;

	if (this->getSymbolsPDBUseNTSymbolPath())
	{
		auto sz = GetEnvironmentVariableW(_T(NT_SYMBOL_PATH), nullptr, 0);
		if (sz != 0)
		{
			auto varW = std::make_unique<wchar_t[]>(sz);

			if (GetEnvironmentVariableW(_T(NT_SYMBOL_PATH), varW.get(), sz) == (sz - 1)) {
				result = Util::wstring2string(varW.get());
			}
		}
	}
	else
	{
		result = this->getSymbolsPDBCustomNTSymbolPath();
	}

	return result;
}
