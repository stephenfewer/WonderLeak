#pragma once

typedef struct alignas(sizeof(IPCDataBlock)) _IPCRawBuffer
{
	moodycamel::CircularBufferSharedHeader header;

	alignas(alignof(IPCDataBlock)) IPCDataBlock blocks[1024]; // Note: must be a power of 2 for the mask to work.

} IPCRawBuffer;

class IPCDataStream : public moodycamel::BlockingReaderWriterCircularBuffer<IPCDataBlock>
{
public:

	IPCDataStream(void* _rawData, const wchar_t* _slots_sema_name, const wchar_t* _items_sema_name);

	~IPCDataStream(void) = default;

	static std::wstring makeNameMemory(const wchar_t* _base_name) { return std::wstring(_base_name) + L"_memory"; }

	static std::wstring makeNameSlots(const wchar_t* _base_name) { return std::wstring(_base_name) + L"_slots"; }

	static std::wstring makeNameItems(const wchar_t* _base_name) { return std::wstring(_base_name) + L"_items"; }

	static constexpr size_t queue_capacity(void) {
		return sizeof(IPCRawBuffer::blocks) / sizeof(IPCDataBlock);
	}

	static constexpr size_t queue_size(void)
	{
		return sizeof(IPCRawBuffer);
	}

	static constexpr uint64_t maximum_shared_memory_size(void)
	{
		return 512ULL * 1024ULL * 1024ULL;
	}

	static bool init_consumer(void* _rawData);

	void terminate(void);

	bool terminated(void);

	bool wait_write(void* _data, size_t _sz);

	bool wait_read(void* _data, size_t _sz, bool _peeked=false);

	bool wait_consume(size_t _sz);

	bool wait_peek(size_t _sz, std::function<bool(void*)> _callback);

protected:

	bool wait_enqueue(std::function<bool(IPCDataBlock*)> _callback);

	bool wait_dequeue(uint8_t* _destination, size_t _sz, bool _peeked);
};

class IPCBase
{
public:

	IPCBase(void);

	virtual ~IPCBase(void);

	IPCBase(const IPCBase& _other) = delete; // delete copy constructor.

	IPCBase& operator=(const IPCBase& _other) = delete; // delete copy operator.

	IPCBase(IPCBase&& _other) = delete; // delete move constructor.

	IPCBase& operator=(IPCBase&& _other) = delete; // delete move operator.

	inline void* smem(void) {
		return this->smem_ptr;
	}

	inline uint64_t size(void) const {
		return this->smem_sz;
	}

protected:

	HANDLE smem_handle;

	void* smem_ptr;

	IPCDataStream* data_stream;

	uint64_t smem_sz;
};
