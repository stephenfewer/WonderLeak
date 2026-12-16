#pragma once

// We compile Debug builds with warning level 4 (/W4) so disable the below which we are not interested in.
#pragma warning( disable : 4100 ) // unreferenced formal parameter
#pragma warning( disable : 4324 ) // structure was padded due to alignment specifier

// WonderLeak 1.5.0 supports Windows 10 and Windows 11.
#ifdef _WIN32_WINNT
#undef _WIN32_WINNT
#endif
#define _WIN32_WINNT    0x0A00

//
// Common to all projects
//
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <stdint.h> // uint64_t, ...
#include <inttypes.h> // PRIx64 and family
#include <tchar.h>

//
// WonderLeakGUI.exe (only)
//
#if defined(WONDERLEAK_GUI)
#include <commdlg.h> // GetOpenFileNameW in gui.cpp
#include <regex>
#endif

//
// WonderLeakCore.lib and WonderLeakSymbols.exe (only)
//
#if defined(WONDERLEAK_CORE) || defined(WONDERLEAK_SYMBOLS)
#include "../../lib/readerwriterqueue/readerwritercircularbuffer.h" // ipc.cpp
#include "../../lib/base64/base64.h" // WonderLeak.h
#endif

//
// WonderLeakSymbols.exe (only)
//
#if defined(WONDERLEAK_SYMBOLS)
#include <unordered_Set>
#endif

//
// WonderLeakCore.lib, WonderLeakGUI.exe, WonderLeakCLI.exe, WonderLeakSymbols.exe, WonderLeakTests.exe and all teh test EXE's
//
#if defined(WONDERLEAK_CORE) || defined(WONDERLEAK_GUI) || defined(WONDERLEAK_CLI) || defined(WONDERLEAK_SYMBOLS) || defined(WONDERLEAK_TESTS) || defined(WONDERLEAK_TEST)

#include <shellapi.h> // CommandLineToArgvW in util.cpp
#include <Shlobj.h> // SHCreateDirectoryExW in util.cpp

#include <string>
#include <sstream> // std::istringstream in Util.cpp
#include <cctype> // std::tolower in util.cpp
#include <cwctype> // std::towlower in util.cpp
#include <algorithm>
#include <fstream>
#include <iomanip>
#include <functional>

#if !defined(__BORLANDC__) || defined(__clang__) // *not* for Borlands non clang compiler bcc32.exe
#include <execution> // parallel std::for_each (C++17)
#endif

#include <map>
#include <unordered_map>
#include <unordered_set>
#include <list>
#include <vector>

#if !defined(__BORLANDC__) || defined(__clang__) // *not* for Borlands non clang compiler bcc32.exe
#include "../../lib/json/single_include/nlohmann/json.hpp" // Settings.h
#endif

#define NLOHMANN_DEFINE_TYPE_BASE_INTRUSIVE(Type, Base, ...)  \
    friend void to_json(nlohmann::json& nlohmann_json_j, const Type& nlohmann_json_t) { nlohmann::to_json(nlohmann_json_j, static_cast<Base>(nlohmann_json_t)); NLOHMANN_JSON_EXPAND(NLOHMANN_JSON_PASTE(NLOHMANN_JSON_TO, __VA_ARGS__)) } \
    friend void from_json(const nlohmann::json& nlohmann_json_j, Type& nlohmann_json_t) { nlohmann::from_json(nlohmann_json_j, static_cast<Base&>(nlohmann_json_t)); NLOHMANN_JSON_EXPAND(NLOHMANN_JSON_PASTE(NLOHMANN_JSON_FROM, __VA_ARGS__)) }

#define NLOHMANN_DEFINE_TYPE_BASE_INTRUSIVE2(Type, Base)  \
    friend void to_json(nlohmann::json& nlohmann_json_j, const Type& nlohmann_json_t) { nlohmann::to_json(nlohmann_json_j, static_cast<Base>(nlohmann_json_t)); } \
    friend void from_json(const nlohmann::json& nlohmann_json_j, Type& nlohmann_json_t) { nlohmann::from_json(nlohmann_json_j, static_cast<Base&>(nlohmann_json_t)); }

//
// WonderLeakHook[32|64].dll
//
#elif defined(WONDERLEAK_HOOK)

#include <winternl.h> // PUNICODE_STRING

#include <stdio.h>

#include <algorithm>
#include <functional>
#include <unordered_map>
#include <unordered_set>
#include <new>
#include <mutex>

#include "../../lib/readerwriterqueue/readerwritercircularbuffer.h"

#endif

//
// The testcase exe's...
//
#if defined(WONDERLEAK_TEST)
#if !defined(__BORLANDC__) || defined(__clang__) // *not* for Borlands non clang compiler bcc32.exe

#include <mutex>

#include "../../lib/readerwriterqueue/readerwritercircularbuffer.h"

#endif
#endif

//
// Common debugging code...
//
#ifdef _DEBUG
void _debug_printf(const char* msg, ...);
void _debug_wprintf(const wchar_t* msg, ...);
#define debug_printf					_debug_printf
#define debug_wprintf					_debug_wprintf
#if defined(WONDERLEAK_CORE)
// Without a debugger, a Core assertion otherwise leaves only STATUS_BREAKPOINT
// in the test log. Keep the breakpoint at the failing call site.
#define DEBUGBREAK_ASSERT(expression)	\
	do { \
		if (!(expression)) { \
			fwprintf(stderr, L"Core assertion failed at %hs:%d: %hs\n", __FILE__, __LINE__, #expression); \
			fflush(stderr); \
			__debugbreak(); \
		} \
	} while (0)
#else
#define DEBUGBREAK_ASSERT(expression)	if(!(expression)) { __debugbreak(); }
#endif
#define DEBUGBREAK_PRINT(txt)			{ debug_printf("[" APPLICATION_COMPONENT_HOOK "] %s @ %s:%d, GetLastError=0x%08X\n", (txt), __FILE__, __LINE__, GetLastError()); __debugbreak(); }
#define BREAK_ASSERT                    {DEBUGBREAK_ASSERT(0); break;}
#define CONTINUE_ASSERT                 {DEBUGBREAK_ASSERT(0); continue;}
#define RETURN_ASSERT                   {DEBUGBREAK_ASSERT(0); return;}
#else
#define debug_printf
#define debug_wprintf
#define DEBUGBREAK_ASSERT(expression)
#define DEBUGBREAK_PRINT(txt)
#define BREAK_ASSERT                    {break;}
#define CONTINUE_ASSERT                 {continue;}
#define RETURN_ASSERT                   {return;}
#endif

//
// Common to all projects (included after everything above so it can access nlohmann::json)
//
#include "../WonderLeak.h"

