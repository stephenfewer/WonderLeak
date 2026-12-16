#pragma once

#include <mutex>
#include <type_traits>

#include "../Common/Util.h"
#include "SnapshotFilter.h"

#define DEF2_(T, N1, N2) \
	const T default##N1##N2(void); \
	const T get##N1##N2(bool _default=false); \
	void set##N1##N2(const T& _value); \
	bool validate##N1##N2(const T& _value);

#define DEF2__(T, N1, N2, V, B) \
	const T Settings::default##N1##N2(void){ B } \
	const T Settings::get##N1##N2(bool _default) { \
		if(_default){return default##N1##N2();} \
		std::lock_guard<std::mutex> guard(this->settings_mutex); \
		T result; \
		try { \
			result = (*this->json)[#N1][#N2].get<T>(); \
			if (validate##N1##N2(result)) {return result;} \
		} \
		catch (const nlohmann::json::exception&) {} \
		result = default##N1##N2(); \
		(*this->json)[#N1][#N2] = result; \
		this->dirty = true; \
		return result; \
	} \
	void Settings::set##N1##N2(const T& _value) { \
		std::lock_guard<std::mutex> guard(this->settings_mutex); \
		if((*this->json)[#N1][#N2] != _value) { \
			(*this->json)[#N1][#N2] = _value; \
			this->dirty = true; \
		} \
	} \
	bool Settings::validate##N1##N2(const T& _value) { \
		auto valid = [](const T& _value)->bool { V }; \
		return valid(_value); \
	}

#define DEF2(T, N1, N2, V, B) \
	const T default##N1##N2(void){ B } \
	const T get##N1##N2(bool _default=false) { \
		if(_default){return default##N1##N2();} \
		std::lock_guard<std::mutex> guard(this->settings_mutex); \
		T result; \
		try { \
			result = (*this->json)[#N1][#N2].get<T>(); \
		} \
		catch (...) { \
			result = default##N1##N2(); \
			(*this->json)[#N1][#N2] = result; \
			this->dirty = true; \
		} \
		return result; \
	} \
	void set##N1##N2(const T& _value) { \
		std::lock_guard<std::mutex> guard(this->settings_mutex); \
		if((*this->json)[#N1][#N2] != _value) { \
			(*this->json)[#N1][#N2] = _value; \
			this->dirty = true; \
		} \
	} \
	bool validate##N1##N2(const T& _value) { \
		auto valid = [](const T& _value)->bool { V }; \
		return valid(_value); \
	}

#define DEF3(T, N1, N2, N3, V, B) \
	const T default##N1##N2##N3(void){ B } \
	const T get##N1##N2##N3(bool _default=false) { \
		if(_default){return default##N1##N2##N3();} \
		std::lock_guard<std::mutex> guard(this->settings_mutex); \
		T result; \
		try { \
			result = (*this->json)[#N1][#N2][#N3].get<T>(); \
			if constexpr (!std::is_arithmetic_v<T>) {return result;} \
			else if (validate##N1##N2##N3(result)) {return result;} \
		} \
		catch (const nlohmann::json::exception&) {} \
		result = default##N1##N2##N3(); \
		(*this->json)[#N1][#N2][#N3] = result; \
		this->dirty = true; \
		return result; \
	} \
	void set##N1##N2##N3(const T& _value) { \
		std::lock_guard<std::mutex> guard(this->settings_mutex); \
		if((*this->json)[#N1][#N2][#N3] != _value) { \
			(*this->json)[#N1][#N2][#N3] = _value; \
			this->dirty = true; \
		} \
	} \
	bool validate##N1##N2##N3(const T& _value) { \
		auto valid = [](const T& _value)->bool { V }; \
		return valid(_value); \
	}

#define DEF4(T, N1, N2, N3, N4, V, B) \
	const T default##N1##N2##N3##N4(void){ B } \
	const T get##N1##N2##N3##N4(bool _default=false) { \
		if(_default){return default##N1##N2##N3##N4();} \
		std::lock_guard<std::mutex> guard(this->settings_mutex); \
		T result; \
		try { \
			result = (*this->json)[#N1][#N2][#N3][#N4].get<T>(); \
			if (validate##N1##N2##N3##N4(result)) {return result;} \
		} \
		catch (const nlohmann::json::exception&) {} \
		result = default##N1##N2##N3##N4(); \
		(*this->json)[#N1][#N2][#N3][#N4] = result; \
		this->dirty = true; \
		return result; \
	} \
	void set##N1##N2##N3##N4(const T& _value) { \
		std::lock_guard<std::mutex> guard(this->settings_mutex); \
		if((*this->json)[#N1][#N2][#N3][#N4] != _value) { \
			(*this->json)[#N1][#N2][#N3][#N4] = _value; \
			this->dirty = true; \
		} \
	} \
	static bool validate##N1##N2##N3##N4(const T& _value) { \
		auto valid = [](const T& _value)->bool { V }; \
		return valid(_value); \
	}

#define VALIDATE_SETTING(S,T)					if (!(S)) { this->valid = false; this->error = T; return; }

#define VALID_DEFAULT							return true;
#define VALID_FONT_SIZE							return std::isfinite(_value) && _value >= 1.0f;
#define VALID_FILE								return Util::isValidFile(_value);
#define VALID_DIRECTORY							return Util::isValidDirectory(_value);
#define VALID_DIRECTORY_OR_EMPTY				return (_value.empty() || Util::isValidDirectory(_value));
#define VALID_LESSTHANOREQUAL(N)				return (_value <= (N));
#define VALID_ENVVAR							for (const auto& item : Util::split(_value, ENVIROMENT_VARIABLE_DELIMINATOR)) { \
if (item.find(ENVIROMENT_VARIABLE_EQUAL_SEPERATOR) == std::string::npos) { \
	return false; \
} \
} \
return true;

#define NT_SYMBOL_PATH			"_NT_SYMBOL_PATH"

enum class StringHistoryType { shFile, shDirectory, shString };

template <StringHistoryType type, size_t depth>
class StringHistory
{
public:

	StringHistory(void) = default;

	~StringHistory(void) = default;

	StringHistory(StringHistory&) = default;

	StringHistory(StringHistory&&) = default;

	StringHistory& operator=(StringHistory&) = default;

	StringHistory& operator=(StringHistory&&) = default;

	bool add(const std::string& _string, bool _preserve_order = false)
	{
		if (_string.empty()) {
			return false;
		}

		for (auto it = this->history.begin(); it != this->history.end(); ++it)
		{
			// Note: On Windows file paths are case insensitive.
			if ((type == StringHistoryType::shString) ? (_string == *it) : Util::compareIgnoreCase(_string, *it))
			{
				if (!_preserve_order && it != this->history.begin())
				{
					this->history.splice(this->history.begin(), this->history, it);
					return true;
				}

				return false;
			}
		}

		if (_preserve_order)
		{
			if (this->history.size() >= depth) {
				return false;
			}

			this->history.push_back(_string);
		}
		else
		{
			if (this->history.size() >= depth) {
				this->history.pop_back();
			}

			this->history.push_front(_string);
		}

		return true;
	}

	void clear(void) {
		this->history.clear();
	}

	bool empty(void) {
		return this->history.empty();
	}

	const std::list<std::string>& get(void) {
		return this->history;
	}

	nlohmann::json to_json(void)
	{
		auto arr = nlohmann::json::array();

		for (auto& value : this->history) {
			arr.push_back(value);
		}

		return arr;
	}

	void from_json(const nlohmann::json& _ui, const char* _title)
	{
		this->history.clear();

		if (_title != nullptr && _ui.contains(_title))
		{
			auto& arr = _ui[_title];

			if (arr.is_array())
			{
				for (auto& item : arr)
				{
					if (this->history.size() >= depth) {
						break;
					}
					if (!item.is_string()) {
						continue;
					}
					const auto& value = item.get_ref<const std::string&>();

					switch (type)
					{
					case StringHistoryType::shFile:
						if (Util::isValidFile(value)) {
							this->add(value, true);
						}
						break;
					case StringHistoryType::shDirectory:
						if (Util::isValidDirectory(value)) {
							this->add(value, true);
						}
						break;
					case StringHistoryType::shString:
						this->add(value, true);
						break;
					default:
						break;
					}
				}
			}
		}
	}
protected:

	std::list<std::string> history;
};

class Settings
{
	// Loading sessions in parallel can read the same missing preference.
	// Even getters update the JSON when they supply a default.
	std::mutex settings_mutex;

public:

	// Each front end supplies its parsed settings path on the first call.
	static Settings& get(const std::string& _initial_file = {});

	explicit Settings(const std::string& _file = {});

	~Settings(void);

	Settings(Settings&) = delete;

	Settings(Settings&&) = delete;

	Settings& operator=(Settings&) = delete;

	Settings& operator=(Settings&&) = delete;

	bool load(void);

	bool save(void);

	void reset(void);

	// Symbols
	DEF2(bool, Symbols, DisplaySourceFiles, VALID_DEFAULT, return true;);
	DEF2(bool, Symbols, QuerySourceFiles, VALID_DEFAULT, return true;);
	DEF2(std::string, Symbols, SourceSearchPaths, VALID_DEFAULT,
		{
			// XXX: we could detect installs of popular IDE's (MSVC, ...)
			// Also for Windows SDK's
			return "";
		}
	);
	DEF3(bool, Symbols, PDB, UseNTSymbolPath, VALID_DEFAULT,
		{
			return (GetEnvironmentVariableW(_T(NT_SYMBOL_PATH), nullptr, 0) != 0);
		}
	);
	DEF3(std::string, Symbols, PDB, CustomNTSymbolPath, VALID_DEFAULT,
		{
			std::string result = "SRV*";

			std::string local_symbol_path;

			if (Util::getSpecialDirectory(Util::SpecialDirectories::sdApplicationDocuments, local_symbol_path, APPLICATION_TITLE "\\Symbols", nullptr, true)) {
				result += local_symbol_path + "*";
			}

			result += "https://msdl.microsoft.com/download/symbols";

			return result;
		}
	);
	DEF3(bool, Symbols, PDB, UseSourceServer, VALID_DEFAULT,
		{
			// Source-indexed PDBs can contain commands which DbgHelp executes
			// while retrieving source. Require an explicit opt-in.
			return false;
		}
	);
	DEF3(std::string, Symbols, PDB, SourceServerCachePath, VALID_DIRECTORY,
		{
			std::string result;

			if (Util::getSpecialDirectory(Util::SpecialDirectories::sdApplicationDocuments, result, APPLICATION_TITLE "\\Source", nullptr, true)) {
				return result;
			}

			return "";
		}
	);
	DEF2(std::string, Symbols, ExternalModulePaths, VALID_DEFAULT,
		{
			std::string result;
			std::string path;

			// All modules from c:\windows\ are external
			if (Util::getSpecialDirectory(Util::SpecialDirectories::sdWindows, path)) {
				result += path + EXTERNAL_MODULE_PATHS_DELIMINATOR;
			}

			// Our WonderLeakHook dll is external (Even though Hook will skip all entries from hook, the API
			// may insert an API function from hook as the _backtrace_lastentry, so we may still see the hook
			// dll in a call stack and we want it to be external).
			if (Util::getSpecialDirectory(Util::SpecialDirectories::sdApplication, path, nullptr, WONDERLEAK_HOOK64_DLL)) {
				result += path + EXTERNAL_MODULE_PATHS_DELIMINATOR;
			}

			if (Util::getSpecialDirectory(Util::SpecialDirectories::sdApplication, path, nullptr, WONDERLEAK_HOOK32_DLL)) {
				result += path + EXTERNAL_MODULE_PATHS_DELIMINATOR;
			}

			// Windows may load Defender into the process
			if (Util::getSpecialDirectory(Util::SpecialDirectories::sdProgramData, path, "Microsoft\\Windows Defender")) {
				result += path + EXTERNAL_MODULE_PATHS_DELIMINATOR;
			}

			// We want all CRT/RTL/VCL from any RAD Studio install to be external.
			if (Util::getSpecialDirectory(Util::SpecialDirectories::sdProgramFilesX86, path, "Embarcadero")) {
				result += path + EXTERNAL_MODULE_PATHS_DELIMINATOR;
			}

			return result;
		}
	);
	std::vector<std::string> getSymbolsExternalModulePathsVector(void);
	DEF2(std::string, Symbols, IgnoreFunctions, VALID_DEFAULT,
		{
			// eg. "oleaut32.dll!InitAppData;foo"
			// By default we dont specify any.
			return "";
		}
	);
	std::vector<std::pair<std::string,std::string>> getSymbolsIgnoreFunctionsVector(void);

	// Core
	DEF2(uint32_t, Core, LastUnixTime, VALID_DEFAULT, return 0;);
	DEF2(bool, Core, Demangle, VALID_DEFAULT, return true;);
	DEF2_(SnapshotFilter, Core, DefaultSnapshotFilter);

	// UI
	DEF2(bool, UI, StartMaximized, VALID_DEFAULT, return true;);
	DEF2(bool, UI, ShowNewSession, VALID_DEFAULT, return true;);
	DEF2(bool, UI, ConfirmModifiedSourceFileReload, VALID_DEFAULT, return true;);
	DEF2(bool, UI, ViewExternal, VALID_DEFAULT, return true;);
	DEF2(bool, UI, LogAutoScroll, VALID_DEFAULT, return true;);
	DEF2(bool, UI, ShowWindowLog, VALID_DEFAULT, return true;);
	DEF2(bool, UI, ShowWindowMemory, VALID_DEFAULT, return true;);
	DEF2(bool, UI, ShowWindowBacktrace, VALID_DEFAULT, return true;);
	DEF2(bool, UI, ShowWindowSource, VALID_DEFAULT, return true;);
	DEF2(std::string, UI, ExternalEditor, VALID_DEFAULT,
		{
			std::string path;
	
			if (Util::getSpecialDirectory(Util::SpecialDirectories::sdProgramsLocal, path, "Microsoft VS Code\\Code.exe"))
			{
				if (Util::isValidFile(path)) {
					return Util::string_format("\"%s\" -r -g \"%s\":%s", path.c_str(), WONDERLEAK_EXTERNAL_EDITOR_SOURCE_PATH, WONDERLEAK_EXTERNAL_EDITOR_SOURCE_LINE);
				}
			}

			if (Util::getSpecialDirectory(Util::SpecialDirectories::sdProgramFiles, path, "Sublime Text\\sublime_text.exe"))
			{
				if (Util::isValidFile(path)) {
					return Util::string_format("\"%s\" \"%s\":%s", path.c_str(), WONDERLEAK_EXTERNAL_EDITOR_SOURCE_PATH, WONDERLEAK_EXTERNAL_EDITOR_SOURCE_LINE);
				}
			}

			if (Util::getSpecialDirectory(Util::SpecialDirectories::sdProgramFilesX86, path, "Sublime Text\\sublime_text.exe"))
			{
				if (Util::isValidFile(path)) {
					return Util::string_format("\"%s\" \"%s\":%s", path.c_str(), WONDERLEAK_EXTERNAL_EDITOR_SOURCE_PATH, WONDERLEAK_EXTERNAL_EDITOR_SOURCE_LINE);
				}
			}

			if (Util::getSpecialDirectory(Util::SpecialDirectories::sdProgramFiles, path, "Sublime Text 3\\sublime_text.exe"))
			{
				if (Util::isValidFile(path)) {
					return Util::string_format("\"%s\" \"%s\":%s", path.c_str(), WONDERLEAK_EXTERNAL_EDITOR_SOURCE_PATH, WONDERLEAK_EXTERNAL_EDITOR_SOURCE_LINE);
				}
			}

			if (Util::getSpecialDirectory(Util::SpecialDirectories::sdProgramFilesX86, path, "Sublime Text 3\\sublime_text.exe"))
			{
				if (Util::isValidFile(path)) {
					return Util::string_format("\"%s\" \"%s\":%s", path.c_str(), WONDERLEAK_EXTERNAL_EDITOR_SOURCE_PATH, WONDERLEAK_EXTERNAL_EDITOR_SOURCE_LINE);
				}
			}

			if (Util::getSpecialDirectory(Util::SpecialDirectories::sdProgramFiles, path, "Notepad++\\notepad++.exe"))
			{
				if (Util::isValidFile(path)) {
					return Util::string_format("\"%s\" -n%s \"%s\"", path.c_str(), WONDERLEAK_EXTERNAL_EDITOR_SOURCE_LINE, WONDERLEAK_EXTERNAL_EDITOR_SOURCE_PATH);
				}
			}

			if (Util::getSpecialDirectory(Util::SpecialDirectories::sdProgramFilesX86, path, "Notepad++\\notepad++.exe"))
			{
				if (Util::isValidFile(path)) {
					return Util::string_format("\"%s\" -n%s \"%s\"", path.c_str(), WONDERLEAK_EXTERNAL_EDITOR_SOURCE_LINE, WONDERLEAK_EXTERNAL_EDITOR_SOURCE_PATH);
				}
			}

			if (Util::getSpecialDirectory(Util::SpecialDirectories::sdWindows, path, "System32\\notepad.exe"))
			{
				if (Util::isValidFile(path)) {
					return Util::string_format("\"%s\" \"%s\"", path.c_str(), WONDERLEAK_EXTERNAL_EDITOR_SOURCE_PATH);
				}
			}

			return "";
		}
	);
	// UI.Theme
	DEF3(bool, UI, Theme, Dark, VALID_DEFAULT, return true;);
	DEF3(std::string, UI, Theme, UIFontName, VALID_FILE, return "C:\\Windows\\Fonts\\segoeui.ttf"; );
	DEF3(float, UI, Theme, UIFontSize, VALID_FONT_SIZE, return 17.0f;);
	DEF3(std::string, UI, Theme, CodeFontName, VALID_FILE, return "C:\\Windows\\Fonts\\consola.ttf"; );
	DEF3(float, UI, Theme, CodeFontSize, VALID_FONT_SIZE, return 13.0f;);
	DEF3(bool, UI, Theme, SyntaxHighlight, VALID_DEFAULT, return true;);

	// UI.LastSession
	DEF3(std::string, UI, LastSession, TargetApplication, VALID_FILE, return DEBUG_RELEASE(SOLUTION_DIR "build\\x64\\Debug\\WinHeapLeak1.exe", ""); );
	DEF3(std::string, UI, LastSession, CommandLine, VALID_DEFAULT, return DEBUG_RELEASE("XX/block /testcase 1", ""); );
	DEF3(std::string, UI, LastSession, WorkingDirectory, VALID_DIRECTORY_OR_EMPTY, return DEBUG_RELEASE(SOLUTION_DIR "build\\x64\\Debug\\", ""); );
	DEF3(std::string, UI, LastSession, EnviromentVariables, VALID_ENVVAR, return DEBUG_RELEASE("WONDERLEAK=1;TEST=FOO;", ""); );
	// Note: Update WonderLeak.h _WonderLeakConfigOptions::reset() with new defaults if we change below.
	DEF4(uint32_t, UI, LastSession, Options, CallStackMax, VALID_LESSTHANOREQUAL(LEAK_BACKTRACE_MAX), return LEAK_BACKTRACE_MAX; );
	DEF4(uint64_t, UI, LastSession, Options, MemoryDataSize, VALID_LESSTHANOREQUAL(sizeof(WonderLeakOpcodeData::data.memory_leak_data.leak.data)), return sizeof(WonderLeakOpcodeData::data.memory_leak_data.leak.data); );
	DEF4(uint8_t, UI, LastSession, Options, PoisionAllocateByte, VALID_LESSTHANOREQUAL(255), return 0x41; );
	DEF4(uint8_t, UI, LastSession, Options, PoisionFreeByte, VALID_LESSTHANOREQUAL(255), return 0x42; );
	DEF4(bool, UI, LastSession, Options, PoisionAllocateData, VALID_DEFAULT, return false; );
	DEF4(bool, UI, LastSession, Options, PoisionFreeData, VALID_DEFAULT, return false; );
	DEF4(bool, UI, LastSession, Options, IgnoreDllLoadAllocations, VALID_DEFAULT, return false; );
	DEF4(bool, UI, LastSession, Options, SnapshotOnTermination, VALID_DEFAULT, return true; );

	void addUIRecentSessionFile(const std::string & _value);
	void clearUIRecentSessionFiles(void);
	const std::list<std::string>& getUIRecentSessionFiles(void);

	void addUIRecentTargetFile(const std::string & _value);
	const std::list<std::string>& getUIRecentTargetFiles(void);
	bool hasUIRecentTargetFiles(void);

	void addUIRecentTargetDirectory(const std::string & _value);
	const std::list<std::string>& getUIRecentTargetDirectories(void);
	bool hasUIRecentTargetDirectories(void);

	void addUIRecentTargetCommandLine(const std::string & _value);
	const std::list<std::string>& getUIRecentTargetCommandLines(void);
	bool hasUIRecentTargetCommandLines(void);

	void addUIRecentTargetEnviroment(const std::string & _value);
	const std::list<std::string>& getUIRecentTargetEnviroments(void);
	bool hasUIRecentTargetEnviroments(void);

	std::string getSymbolsPDBSearchPath(void);

protected:

	std::unique_ptr<nlohmann::json> json;

	StringHistory<StringHistoryType::shFile, 10> recent_session_file;

	StringHistory<StringHistoryType::shFile, 10> recent_target_file;

	StringHistory<StringHistoryType::shDirectory, 10> recent_target_directory;

	StringHistory<StringHistoryType::shString, 10> recent_target_commandline;

	StringHistory<StringHistoryType::shString, 10> recent_target_enviroment;

	std::string settings_file;

	bool dirty;
};
