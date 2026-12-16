#pragma once

#include "ipc.h"

class IPCClient : public IPCBase
{
public:

	IPCClient(void);

	IPCClient(const IPCClient& _other) = delete; // delete copy constructor.

	IPCClient& operator=(const IPCClient& _other) = delete; // delete copy operator.

	IPCClient(IPCClient&& _other) = delete; // delete move constructor.

	IPCClient& operator=(IPCClient&& _other) = delete; // delete move operator.

	bool init(const wchar_t* _env_base_name, const wchar_t* _env_size_name);
	
	inline void terminate(void) 
	{
		if (this->data_stream == nullptr) {
			return;
		}

		return this->data_stream->terminate();
	}

	inline bool wait_write(void* _data, size_t _sz)
	{
		if (this->data_stream == nullptr) {
			return false;
		}

		std::lock_guard<std::recursive_mutex> guard(this->mutex);

		return this->data_stream->wait_write(_data, _sz);
	}

	inline std::recursive_mutex& get_mutex(void) {
		return this->mutex;
	}

protected:

	std::recursive_mutex mutex;
};
