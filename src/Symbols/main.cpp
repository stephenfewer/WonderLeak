#include "../Common/pch.h"
#include "main.h"
#include "pdb.h"
#include "dwarf.h"
#include "tds.h"
#include "coff.h"
#include "map.h"
#include "../Common/Util.h"
#include "../Common/Hash.h"
#include "../Common/IPCClient.h"
#include "../Common/ProcessSecurity.h"

enum class SymbolStatus { ssNone = 0, ssAborted, ssLoaded };

SymbolStatus status = SymbolStatus::ssNone;

IPCClient ipc;

std::unordered_set<uint64_t> src_hash_set;

template<typename T, typename... Targs>
bool ipcSend(Targs... Args)
{
	auto size = T::_sizeof(Args...);
	if (size < sizeof(WonderLeakSymbolsDataHeader) ||
		size > WonderLeakSymbolsDataHeader::MaximumSize) {
		return false;
	}

	std::vector<uint8_t> buffer(size);
	auto data = new (buffer.data()) T(Args...);

	auto success = ipc.wait_write(data, (size_t)data->header.sz);

	data->~T();

	if (!success) {
		status = SymbolStatus::ssAborted;
	}

	return success;
}

bool ipcSendSymbolType(SymbolType _sym_type, const std::string& _sym_file)
{
	if (_sym_file.size() >
		WonderLeakSymbolsDataHeader::MaximumSize -
			offsetof(WonderLeakSymbolsTypeData, data) - 1) {
		return false;
	}
	auto success = ipcSend<WonderLeakSymbolsTypeData>(_sym_type, _sym_file);

	if (success) {
		status = SymbolStatus::ssLoaded;
	}

	return success;
}

bool ipcSendSymbolName(uint64_t _va, const std::string& _sym_name, uint64_t _addend)
{
	if (_sym_name.empty() ||
		_sym_name.size() >
			WonderLeakSymbolsDataHeader::MaximumSymbolNameSize) {
		return false;
	}
	return ipcSend<WonderLeakSymbolsNameData>(_va, _sym_name, _addend);
}

bool ipcSendSrcFile(uint64_t _src_hash, const std::string& _logical_src_file, const std::string& _physical_src_file)
{
	auto data_capacity =
		WonderLeakSymbolsDataHeader::MaximumSize -
			offsetof(WonderLeakSymbolsSrcFileData, data);
	if (_logical_src_file.size() >= data_capacity ||
		_physical_src_file.size() >=
			data_capacity - _logical_src_file.size() - 1) {
		return false;
	}
	return ipcSend<WonderLeakSymbolsSrcFileData>(_src_hash, _logical_src_file, _physical_src_file);
}

bool ipcSendSrcLine(uint64_t _va, uint64_t _src_hash, uint32_t _lineno)
{
	return ipcSend<WonderLeakSymbolsSrcLineData>(_va, _src_hash, _lineno);
}

// COFF and MAP give us symbol starts. A symbol can extend to the next
// symbol in the same section, but never into a gap or another section.
void sendSectionSymbols(
	SymbolType _type,
	const std::string& _path,
	const std::map<uint64_t, SectionSymbol>& _symbols,
	uint64_t _mod_base,
	const uint64_t* _addresses,
	uint64_t _count
)
{
	bool sent_type = false;
	for (uint64_t index = 0; index < _count; index++)
	{
		if (aborted()) {
			break;
		}

		auto va = _addresses[index];
		auto rva = va - _mod_base;
		auto it = _symbols.upper_bound(rva);
		if (it == _symbols.begin()) {
			continue;
		}
		--it;
		if (rva >= it->second.end_rva) {
			continue;
		}

		// Leave subsequent loaders available until there is an actual match.
		if (!sent_type)
		{
			if (!ipcSendSymbolType(_type, _path)) {
				break;
			}
			sent_type = true;
		}

		if (!ipcSendSymbolName(va, it->second.name, rva - it->first)) {
			break;
		}
	}
}

FILETIME process_filetime = { 0 };

// Delete files in a path that match a glob, that were created after our process.
void deleteRecentFiles(const std::string& _path, const std::string& _glob)
{
	WIN32_FIND_DATAW find_file_data = { 0 };

	auto find = FindFirstFileW(Util::string2wstring(_path + _glob).c_str(), &find_file_data);
	if (find == INVALID_HANDLE_VALUE) {
		return;
	}

	do
	{
		auto error_file = _path + Util::wstring2string(find_file_data.cFileName);

		if (Util::isValidFile(error_file))
		{
			if (CompareFileTime(&find_file_data.ftCreationTime, &process_filetime) == 1) {
				Util::deleteFile(error_file);
			}
		}

	} while (FindNextFileW(find, &find_file_data));

	FindClose(find);
}

bool aborted(void)
{
	auto header = (WonderLeakSymbolsHeader*)ipc.smem();

	if ((header == nullptr) || header->aborted)
	{
		status = SymbolStatus::ssAborted;

		return true;
	}

	return false;
}

int WINAPI wWinMain(
	_In_ HINSTANCE hInstance,
	_In_opt_ HINSTANCE hPrevInstance,
	_In_ LPWSTR lpCmdLine,
	_In_ int nShowCmd
)
{
	int success = EXITCODE_FAILURE;

	do
	{
#ifdef _DEBUG
		SetThreadDescription(GetCurrentThread(), L"Symbols Main Thread");
#endif

		ProcessSecurity::Settings security_settings;

		ProcessSecurity::harden(security_settings);

		GetSystemTimeAsFileTime(&process_filetime);

		if (!ipc.init(_T(WONDERLEAK_IPC_BASE_ENV), _T(WONDERLEAK_IPC_SIZE_ENV))) {
			BREAK_ASSERT;
		}

		auto header = (WonderLeakSymbolsHeader*)ipc.smem();
		if (header == nullptr ||
			ipc.size() <
				IPCDataStream::queue_size() +
					offsetof(WonderLeakSymbolsHeader, data)) {
			BREAK_ASSERT;
		}

		auto header_size =
			ipc.size() - IPCDataStream::queue_size();
		auto data_size =
			header_size - offsetof(WonderLeakSymbolsHeader, data);
		auto source_server_flag =
			*(reinterpret_cast<const uint8_t*>(header) +
				offsetof(
					WonderLeakSymbolsHeader,
					pdb_use_source_server
				));
		if (source_server_flag > 1) {
			BREAK_ASSERT;
		}
		auto pdb_use_source_server = source_server_flag != 0;
		auto read_string = [header, data_size](
			uint64_t _offset,
			std::string& _value
		)->bool
		{
			if (_offset == WonderLeakSymbolsHeader::InvalidOffset ||
				_offset >= data_size ||
				_offset > (uint64_t)SIZE_MAX) {
				return false;
			}
			auto data = &header->data[(size_t)_offset];
			auto available = (size_t)(data_size - _offset);
			auto terminator =
				static_cast<const uint8_t*>(memchr(data, 0, available));
			if (terminator == nullptr) {
				return false;
			}
			_value.assign(
				reinterpret_cast<const char*>(data),
				terminator - data
			);
			return true;
		};

		std::string pdb_search_path;
		std::string pdb_source_server_cache_path;
		std::string mod_path;
		if (!read_string(
				header->pdb_search_path_offset,
				pdb_search_path
			) ||
			!read_string(
				header->pdb_source_server_cache_path_offset,
				pdb_source_server_cache_path
			) ||
			!read_string(header->mod_path_offset, mod_path) ||
			mod_path.empty() ||
			header->mod_size == 0 ||
			header->mod_size > MAXDWORD ||
			header->mod_base >
				UINT64_MAX - (header->mod_size - 1) ||
			(header->mod_bits != 32 && header->mod_bits != 64) ||
			header->sym_va_offset ==
				WonderLeakSymbolsHeader::InvalidOffset ||
			header->sym_va_offset >= data_size ||
			header->sym_va_count == 0 ||
			header->sym_va_count >
				WonderLeakSymbolsHeader::MaximumSymbolAddressCount ||
			header->sym_va_count >
				(data_size - header->sym_va_offset) /
					sizeof(uint64_t) ||
			header->sym_va_count > (uint64_t)SIZE_MAX)
		{
			BREAK_ASSERT;
		}

		std::vector<uint64_t> sym_va_array(
			(size_t)header->sym_va_count
		);
		memcpy(
			sym_va_array.data(),
			&header->data[(size_t)header->sym_va_offset],
			sym_va_array.size() * sizeof(uint64_t)
		);
		auto module_end =
			header->mod_base + header->mod_size - 1;
		for (auto address : sym_va_array)
		{
			if (address < header->mod_base ||
				address > module_end) {
				sym_va_array.clear();
				break;
			}
		}
		if (sym_va_array.empty()) {
			break;
		}

		if (aborted()) 
		{
			success = EXITCODE_SUCCESS;
			break;
		}

		// *********************************
		// * Symbols with line information *
		// *********************************

		// Try for PDB/DBG (via DbgHelp.dll).
		pdbLoad(true, pdb_search_path, pdb_source_server_cache_path, pdb_use_source_server, mod_path, header->mod_base, header->mod_size, sym_va_array.data(), sym_va_array.size());
		if (status != SymbolStatus::ssNone) 
		{
			success = EXITCODE_SUCCESS;
			break;
		}

		// Try for embedded PE/COFF DWARF.
		dwarfLoad(mod_path, header->mod_base, header->mod_size, sym_va_array.data(), sym_va_array.size());
		if (status != SymbolStatus::ssNone)
		{
			success = EXITCODE_SUCCESS;
			break;
		}

		// Try for TD32/TDS.
		tdsLoad(mod_path, header->mod_base, header->mod_size, header->mod_bits, sym_va_array.data(), sym_va_array.size());
		if (status != SymbolStatus::ssNone)
		{
			success = EXITCODE_SUCCESS;
			break;
		}

		// ************************************
		// * Symbols with no line information *
		// ************************************

		// Try for embedded COFF (no line information supported).
		coffLoad(mod_path, header->mod_base, header->mod_size, sym_va_array.data(), sym_va_array.size());
		if (status != SymbolStatus::ssNone)
		{
			success = EXITCODE_SUCCESS;
			break;
		}

		// Try for MAP (no line information supported).
		mapLoad(mod_path, header->mod_base, header->mod_size, sym_va_array.data(), sym_va_array.size());
		if (status != SymbolStatus::ssNone)
		{
			success = EXITCODE_SUCCESS;
			break;
		}

		// *******************************************
		// * Fall back for something with no symbols *
		// *******************************************

		// Try dbghelp and enable export symbols.
		pdbLoad(false, pdb_search_path, pdb_source_server_cache_path, pdb_use_source_server, mod_path, header->mod_base, header->mod_size, sym_va_array.data(), sym_va_array.size());

		// Exhausting all providers is a valid result. With no opSymbolType
		// message Core keeps the module's symbols null. A nonzero process
		// exit would instead report that the helper itself failed.
		success = EXITCODE_SUCCESS;

	} while (0);

	ipc.terminate();

	// as we call TerminateProcess below, we destruct our ipc client here.
	ipc.~IPCClient();

	// bring down the process as fast as possible.
	TerminateProcess(GetCurrentProcess(), success);

	return success;
}
