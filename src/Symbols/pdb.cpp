#include "../Common/pch.h"
#include "pdb.h"
#include "../Common/Hash.h"
#include "../Common/Util.h"
#define DBGHELP_TRANSLATE_TCHAR
#include <dbghelp.h>

// Note: We delay load dbghelp.dll
#pragma comment( lib, "dbghelp.lib" )

typedef BOOL(CALLBACK* SYMBOLSERVERSETOPTIONS)(_In_ UINT_PTR options, _In_ ULONG64 data);

BOOL CALLBACK SymbolServerCallbackProc64(UINT_PTR ActionCode, ULONG64 CallbackData, ULONG64 UserContext)
{
	do
	{
		if (!aborted()) {
			break;
		}

		if (CallbackData == 0) {
			break;
		}

		if (ActionCode == SSRVACTION_QUERYCANCEL)
		{
			*((BOOL*)CallbackData) = TRUE;

			return TRUE;
		}
		else if (ActionCode == SSRVACTION_EVENT)
		{
			static constexpr char SYMSRV_PATH_TAG[] = "SYMSRV:  PATH: ";
			static constexpr size_t SYMSRV_PATH_TAG_LEN = sizeof(SYMSRV_PATH_TAG) - 1;

			auto cba_event = (struct _IMAGEHLP_CBA_EVENT*)CallbackData;

			if (cba_event->desc == nullptr ||
				strncmp(cba_event->desc, SYMSRV_PATH_TAG, SYMSRV_PATH_TAG_LEN) != 0) {
				break;
			}

			std::string path = cba_event->desc;

			auto pos = path.find_last_of('\\');

			if ((pos == std::string::npos) || (pos <= SYMSRV_PATH_TAG_LEN)) {
				break;
			}

			deleteRecentFiles(
				path.substr(SYMSRV_PATH_TAG_LEN, pos - SYMSRV_PATH_TAG_LEN + 1), 
				"*.error"
			);
		}

	} while (0);

	return FALSE;
}

void pdbLoad(bool _exact, const std::string& _pdb_search_path, const std::string& _pdb_source_server_cache_path, bool _pdb_use_source_server, const std::string& _mod_path, uint64_t _mod_base, uint64_t _mod_size, const uint64_t* _sym_va_array, const uint64_t _sym_va_count)
{
	auto process = GetCurrentProcess();

	do
	{
		if (_sym_va_array == nullptr || _sym_va_count == 0) {
			BREAK_ASSERT;
		}

		// Note: _pdb_search_path may be empty, but dont pass in nullptr, pass in the empty string instead,
		// this way we let WonderLeakCore be explicit about the pdb path to use. If we pass in nullptr here,
		// DbgHelp will default to the current dir/_NT_SYMBOL_PATH/_NT_ALTERNATE_SYMBOL_PATH.
		if (SymInitializeW(process, Util::string2wstring(_pdb_search_path).c_str(), FALSE) == FALSE) {
			BREAK_ASSERT;
		}

		SymSetOptions(
#ifdef _DEBUG
			SYMOPT_DEBUG | // Pass debug output through OutputDebugString or the SymRegisterCallbackProc64 callback function.
#endif
			SYMOPT_NO_PROMPTS | // Prevents prompting for validation from the symbol server.
			SYMOPT_FAIL_CRITICAL_ERRORS | // Do not display system dialog boxes when there is a media failure such as no media in a drive. Instead, the failure happens silently.
			//SYMOPT_FAVOR_COMPRESSED | // If there is both an uncompressed and a compressed file available, favor the compressed file. This option is good for slow connections.
			(_exact ? SYMOPT_EXACT_SYMBOLS : 0) | // Do not load an unmatched .pdb file. Do not load export symbols if all else fails.
			SYMOPT_LOAD_LINES // Loads line number information.
		);

		std::string symsrv_path;
		if (!Util::getSpecialDirectory(
				Util::SpecialDirectories::sdApplication,
				symsrv_path,
				nullptr,
				"symsrv.dll"
			)) {
			BREAK_ASSERT;
		}
		auto symsrv = LoadLibraryExW(
			Util::string2wstring(symsrv_path).c_str(),
			nullptr,
			LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR |
				LOAD_LIBRARY_SEARCH_SYSTEM32
		);
		if (symsrv == NULL) {
			BREAK_ASSERT;
		}

		SYMBOLSERVERSETOPTIONS pSymbolServerSetOptions = (SYMBOLSERVERSETOPTIONS)GetProcAddress(symsrv, "SymbolServerSetOptions");
		if (pSymbolServerSetOptions == nullptr) {
			BREAK_ASSERT;
		}

		if (!pSymbolServerSetOptions(SSRVOPT_CALLBACK, (ULONG64)SymbolServerCallbackProc64)) {
			BREAK_ASSERT;
		}

		if (_pdb_use_source_server && !_pdb_source_server_cache_path.empty())
		{
			if (SymSetHomeDirectoryW(process, Util::string2wstring(_pdb_source_server_cache_path).c_str()) == nullptr) {
				BREAK_ASSERT;
			}
		}

		auto pdb_base = SymLoadModuleExW(
			process,
			NULL,
			Util::string2wstring(_mod_path).c_str(),
			nullptr,
			_mod_base,
			(DWORD)_mod_size,
			nullptr,
			0
		);

		if (pdb_base == 0)
		{
			if (GetLastError() != ERROR_SUCCESS)
			{
				DEBUGBREAK_ASSERT(!aborted());
				break;
			}

			// the module was already loaded, attempt to continue at the expected mod_base.
			pdb_base = _mod_base;
		}

		IMAGEHLP_MODULEW64 info = { 0 };

		info.SizeOfStruct = sizeof(IMAGEHLP_MODULEW64);

		if (SymGetModuleInfoW64(process, pdb_base, &info) == FALSE)
		{
			DEBUGBREAK_ASSERT(!aborted());
			break;
		}

		if (info.SymType == SYM_TYPE::SymNone) {
			break;
		}

		SymbolType sym_type = SymbolType::stNone;

		// Embedded symbols and exports belong to the module itself. Core
		// requires a nonempty file path for every symbol type.
		std::string sym_file = _mod_path;

		switch (info.SymType)
		{
		case SymCoff:
			sym_type = SymbolType::stCoff;
			break;
		case SymCv:
			sym_type = SymbolType::stCv;
			break;
		case SymPdb:
			sym_type = SymbolType::stPdb;
			if (info.LoadedPdbName[0] != 0) {
				sym_file = Util::wstring2string(info.LoadedPdbName);
			}
			break;
		case SymExport:
			sym_type = SymbolType::stExport;
			break;
		case SymDeferred:
			sym_type = SymbolType::stDeferred;
			break;
		case SymSym:
			sym_type = SymbolType::stSym;
			break;
		case SymDia:
			sym_type = SymbolType::stDia;
			break;
		case SymVirtual:
			sym_type = SymbolType::stVirtual;
			break;
		default:
			break;
		}

		if (sym_type == SymbolType::stNone) {
			break;
		}

		bool sent_type = false;
		for (uint64_t idx = 0; idx < _sym_va_count; idx++)
		{
			if (aborted()) {
				break;
			}

			auto va = _sym_va_array[idx];

			alignas(SYMBOL_INFOW) uint8_t buffer[offsetof(SYMBOL_INFOW, Name) + (MAX_SYM_NAME * sizeof(wchar_t))] = { 0 };

			uint64_t displacement = 0;

			auto symbol = (SYMBOL_INFOW*)&buffer;

			symbol->SizeOfStruct = sizeof(SYMBOL_INFOW);

			symbol->MaxNameLen = MAX_SYM_NAME;
			
			if (SymFromAddrW(process, ((va - _mod_base) + pdb_base), &displacement, symbol) == FALSE) {
				continue;
			}

			if (symbol->NameLen == 0 || displacement > va - _mod_base) {
				continue;
			}
			if (!sent_type)
			{
				if (!ipcSendSymbolType(sym_type, sym_file)) {
					break;
				}
				sent_type = true;
			}
			if (!ipcSendSymbolName(va, Util::wstring2string(symbol->Name), displacement)) {
				break;
			}

			uint32_t line_displacement = 0;

			IMAGEHLP_LINEW64 line = { 0 };

			line.SizeOfStruct = sizeof(IMAGEHLP_LINEW64);

			if (SymGetLineFromAddrW64(process, ((va - _mod_base) + pdb_base), (DWORD*)&line_displacement, &line) == FALSE ||
				line.LineNumber == 0 || line.FileName == nullptr || line.FileName[0] == 0) {
				continue;
			}
			
			auto logical_src_file = Util::wstring2string(line.FileName);

			auto src_hash = Hash::hash64(logical_src_file);

			auto [it, inserted] = src_hash_set.insert(src_hash);
			if (inserted)
			{
				std::string physical_src_file;

				if (_pdb_use_source_server)
				{
					wchar_t physical_src_bufferW[1024] = { 0 };

					if (SymGetSourceFileW(process, pdb_base, nullptr, line.FileName, physical_src_bufferW, ARRAYSIZE(physical_src_bufferW)) != FALSE) {
						physical_src_file = Util::wstring2string(physical_src_bufferW);
					}
				}

				// Note: In many cases logical_src_file == physical_src_file (as no source server either needed 
				// or available) so to prevent transmitting the same string twice over IPC we can let physical_src_file 
				// be empty and the server side will then set physical_src_file = logical_src_file in this case.

				if (!ipcSendSrcFile(
					src_hash,
					logical_src_file,
					physical_src_file
				)) {
					break;
				}
			}

			if (!ipcSendSrcLine(
				va,
				src_hash,
				line.LineNumber
			)) {
				break;
			}
		
		} // for (const auto& va : _sym_va)

	} while (0);

	// always call SymCleanup as we may call pdbLoad a second time to get export symbols.
	SymCleanup(process);
}
//
// Get an MD5 (?) checksumn for the file (contents/verion/path/...?)
//

/*
DWORD type = 0;
DWORD sz = 0;

if (SymGetSourceFileChecksumW(process, ((va - _mod_base) + pdb_base), line.FileName, &type, 0, 0, &sz) == FALSE) {
	continue;
}

auto checksum = std::make_unique<BYTE[]>(sz);

if (SymGetSourceFileChecksumW(process, ((va - _mod_base) + pdb_base), line.FileName, &type, checksum.get(), sz, &sz) == FALSE) {
	continue;
}
*/

//
// Retrieve the token and get a var from it.
// eg. %SRCSRVCMD% is teh command to get the source file
//

/*
DWORD token_sz = 0;
void* token_ptr = nullptr;

if (SymGetSourceFileTokenW(process, ((va - _mod_base) + pdb_base), line.FileName, &token_ptr, &token_sz) == FALSE) {
	continue;
}

wchar_t token_buffer[1024];

if (SymGetSourceVarFromTokenW(
	process,
	token_ptr,
	nullptr,
	L"%SRCSRVCMD%",
	token_buffer,
	ARRAYSIZE(token_buffer)
) == FALSE) {
	continue;
}

auto src_file = Util::wstring2string(token_buffer);

_debug_printf("token=%s\n", src_file.c_str());
*/
