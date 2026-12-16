#pragma once

#include "ipc.h"

class IPCServer : public IPCBase
{
public:

	IPCServer(void);

	IPCServer(const IPCServer& _other) = delete; // delete copy constructor.

	IPCServer& operator=(const IPCServer& _other) = delete; // delete copy operator.

	IPCServer(IPCServer&& _other) = delete; // delete move constructor.

	IPCServer& operator=(IPCServer&& _other) = delete; // delete move operator.

	bool init(const wchar_t* _env_base_name, const wchar_t* _env_size_name, uint64_t _header_sz, std::wstring& _enviromentW);

	inline void terminate(void) {
		if (this->data_stream == nullptr) {
			return;
		}

		return this->data_stream->terminate();
	}

	inline bool terminated(void) {
		if (this->data_stream == nullptr) {
			return true;
		}

		return this->data_stream->terminated();
	}

	inline bool wait_consume(size_t _sz) {
		if (this->data_stream == nullptr) {
			return false;
		}

		return this->data_stream->wait_consume(_sz);
	}

	inline bool wait_peek(size_t _sz, std::function<bool(void*)> _callback) {
		if (this->data_stream == nullptr) {
			return false;
		}

		return this->data_stream->wait_peek(_sz, _callback);
	}

	inline bool wait_read(void* _data, size_t _sz, bool _peeked=false) {
		if (this->data_stream == nullptr) {
			return false;
		}

		return this->data_stream->wait_read(_data, _sz, _peeked);
	}
};
