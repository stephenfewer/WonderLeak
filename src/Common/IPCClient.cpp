#include "pch.h"
#include "IPCClient.h"

IPCClient::IPCClient(void) : IPCBase() { }

bool IPCClient::init(const wchar_t* _env_base_name, const wchar_t* _env_size_name)
{
	bool success = false;

	do
	{
		if (_env_base_name == nullptr || _env_size_name == nullptr) {
			BREAK_ASSERT;
		}

		wchar_t ipc_size_nameW[WONDERLEAK_SHARED_MEMORY_NAME_MAX_LEN] = { 0 };

		auto size_name_length = GetEnvironmentVariableW(
			_env_size_name,
			ipc_size_nameW,
			ARRAYSIZE(ipc_size_nameW)
		);
		if (size_name_length == 0 ||
			size_name_length >= ARRAYSIZE(ipc_size_nameW)) {
			break;
		}

		wchar_t* endptrW = nullptr;

		errno = 0;
		this->smem_sz = wcstoull(ipc_size_nameW, &endptrW, 10);

		if (ipc_size_nameW == endptrW || *endptrW != L'\0') {
			break;
		}

		if (errno == ERANGE ||
			this->smem_sz > (uint64_t)SIZE_MAX ||
			this->smem_sz > IPCDataStream::maximum_shared_memory_size()) {
			break;
		}

		if (this->smem_sz <
			IPCDataStream::queue_size() + PAGE_SIZE) {
			break;
		}

		// the prepended header data must be page aligned (so the ipc smem starts on a page boundry)
		if (((this->smem_sz - IPCDataStream::queue_size()) % PAGE_SIZE) != 0) {
			break;
		}

		wchar_t ipc_base_nameW[WONDERLEAK_SHARED_MEMORY_NAME_MAX_LEN] = { 0 };

		auto base_name_length = GetEnvironmentVariableW(
			_env_base_name,
			ipc_base_nameW,
			ARRAYSIZE(ipc_base_nameW)
		);
		if (base_name_length == 0 ||
			base_name_length >= ARRAYSIZE(ipc_base_nameW)) {
			break;
		}

		const wchar_t expected_prefix[] =
			_T(WONDERLEAK_SHARED_MEMORY_NAME) L"_";
		auto prefix_length = ARRAYSIZE(expected_prefix) - 1;
		if (base_name_length <= prefix_length ||
			base_name_length > prefix_length + 16 ||
			wcsncmp(
				ipc_base_nameW,
				expected_prefix,
				prefix_length
			) != 0) {
			break;
		}
		bool valid_suffix = true;
		for (size_t index = prefix_length;
			index < base_name_length;
			index++)
		{
			auto character = ipc_base_nameW[index];
			if (!((character >= L'0' && character <= L'9') ||
				(character >= L'a' && character <= L'f') ||
				(character >= L'A' && character <= L'F'))) {
				valid_suffix = false;
				break;
			}
		}
		if (!valid_suffix) {
			break;
		}

		auto ipc_memory_nameW = IPCDataStream::makeNameMemory(ipc_base_nameW);

		this->smem_handle = OpenFileMappingW(FILE_MAP_ALL_ACCESS, FALSE, ipc_memory_nameW.c_str());
		if (this->smem_handle == NULL) {
			BREAK_ASSERT;
		}

		this->smem_ptr = MapViewOfFile(this->smem_handle, FILE_MAP_ALL_ACCESS, 0, 0, static_cast<size_t>(this->smem_sz));
		if (this->smem_ptr == nullptr) {
			BREAK_ASSERT;
		}

		void* ipc_raw_data = ((uint8_t*)this->smem_ptr) + (this->smem_sz - IPCDataStream::queue_size());

		auto ipc_slots_nameW = IPCDataStream::makeNameSlots(ipc_base_nameW);

		auto ipc_items_nameW = IPCDataStream::makeNameItems(ipc_base_nameW);

		this->data_stream = new (std::nothrow) IPCDataStream(ipc_raw_data, ipc_slots_nameW.c_str(), ipc_items_nameW.c_str());
		if (this->data_stream == nullptr) {
			BREAK_ASSERT;
		}

		success = true;

	} while (0);

	return success;
}
