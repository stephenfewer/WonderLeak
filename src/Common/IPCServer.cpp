#include "pch.h"
#include "IPCServer.h"
#include "Hash.h" // rand64()

IPCServer::IPCServer(void) : IPCBase() { }

bool IPCServer::init(const wchar_t* _env_base_name, const wchar_t* _env_size_name, uint64_t _header_sz, std::wstring& _enviromentW)
{
	bool success = false;

	do
	{
		if (_env_base_name == nullptr || _env_size_name == nullptr) {
			BREAK_ASSERT;
		}

		// we must supply page aligned headers to the ipc smem is page aligned.
		if (_header_sz == 0 ||
			(_header_sz % PAGE_SIZE) != 0 ||
			_header_sz > (uint64_t)SIZE_MAX ||
			_header_sz >
				IPCDataStream::maximum_shared_memory_size() -
					IPCDataStream::queue_size()) {
			BREAK_ASSERT;
		}

		wchar_t profiler_ipc_base_nameW[WONDERLEAK_SHARED_MEMORY_NAME_MAX_LEN] = { 0 };

		swprintf_s(profiler_ipc_base_nameW, ARRAYSIZE(profiler_ipc_base_nameW), L"%s_%" PRIx64, _T(WONDERLEAK_SHARED_MEMORY_NAME), Hash::rand64());

		size_t ipc_memory_sz =
			IPCDataStream::queue_size() + (size_t)_header_sz;
		this->smem_sz = ipc_memory_sz;

		wchar_t profiler_ipc_size_nameW[WONDERLEAK_SHARED_MEMORY_NAME_MAX_LEN] = { 0 };

		swprintf_s(profiler_ipc_size_nameW, ARRAYSIZE(profiler_ipc_size_nameW), L"%" PRIuPTR, ipc_memory_sz);

		auto ipc_memory_nameW = IPCDataStream::makeNameMemory(profiler_ipc_base_nameW);

		this->smem_handle = CreateFileMappingW(INVALID_HANDLE_VALUE, NULL, PAGE_READWRITE, ((uint64_t)ipc_memory_sz >> 32), (ipc_memory_sz & 0xFFFFFFFF), ipc_memory_nameW.c_str());
		if (this->smem_handle == NULL) {
			BREAK_ASSERT;
		}

		this->smem_ptr = MapViewOfFile(this->smem_handle, FILE_MAP_ALL_ACCESS, 0, 0, ipc_memory_sz);
		if (this->smem_ptr == nullptr) {
			BREAK_ASSERT;
		}

		SecureZeroMemory(this->smem_ptr, ipc_memory_sz);

		void* ipc_raw_data = ((uint8_t*)this->smem_ptr) + _header_sz;

		auto ipc_slots_nameW = IPCDataStream::makeNameSlots(profiler_ipc_base_nameW);

		auto ipc_items_nameW = IPCDataStream::makeNameItems(profiler_ipc_base_nameW);

		this->data_stream = new (std::nothrow) IPCDataStream(ipc_raw_data, ipc_slots_nameW.c_str(), ipc_items_nameW.c_str());
		if (this->data_stream == nullptr) {
			BREAK_ASSERT;
		}

		if (!IPCDataStream::init_consumer(ipc_raw_data)) {
			BREAK_ASSERT;
		}

		if (!_enviromentW.empty())
		{
			if (_enviromentW.back() != _T(ENVIROMENT_VARIABLE_DELIMINATOR)) {
				_enviromentW += _T(ENVIROMENT_VARIABLE_DELIMINATOR);
			}
		}

		_enviromentW += _env_base_name;
		_enviromentW +=  L"=";
		_enviromentW += profiler_ipc_base_nameW;
		_enviromentW += _T(ENVIROMENT_VARIABLE_DELIMINATOR);

		_enviromentW += _env_size_name;
		_enviromentW += L"=";
		_enviromentW += profiler_ipc_size_nameW;
		_enviromentW += _T(ENVIROMENT_VARIABLE_DELIMINATOR);

		success = true;

	} while (0);

	return success;
}
