#include "pch.h"
#include "ipc.h"

IPCDataStream::IPCDataStream(void* _rawData, const wchar_t* _slots_sema_name, const wchar_t* _items_sema_name) :
	moodycamel::BlockingReaderWriterCircularBuffer<IPCDataBlock>(IPCDataStream::queue_capacity(), static_cast<char*>(_rawData), _slots_sema_name, _items_sema_name)
{
	DEBUGBREAK_ASSERT((this->maxcap & this->mask) == 0);
	DEBUGBREAK_ASSERT(((this->maxcap + 1) & this->mask) == 1);
}

bool IPCDataStream::init_consumer(void* _rawData)
{
	auto rawBuffer = (IPCRawBuffer*)_rawData;

	rawBuffer->header.moodycamel::CircularBufferSharedHeader::_CircularBufferSharedHeader(IPCDataStream::queue_capacity());

	for (size_t i = 0; i < IPCDataStream::queue_capacity(); i++)
	{
		auto& p = rawBuffer->blocks[i];

		p.IPCDataBlock::_IPCDataBlock();
	}

	return true;
}

void IPCDataStream::terminate(void)
{
	this->slots->alert();
	this->items->alert();
}

bool IPCDataStream::terminated(void)
{
	return this->slots->alerted() || this->items->alerted();
}

bool IPCDataStream::wait_enqueue(std::function<bool(IPCDataBlock*)> _callback)
{
	while (!this->slots->wait())
	{
		if (this->slots->alerted()) {
			return false;
		}
	}

	std::size_t i = this->sharedHeader->nextSlot++;

	DEBUGBREAK_ASSERT((i & this->mask) < this->maxcap);

	auto rawBuffer = (IPCRawBuffer*)this->rawData;

	auto result = _callback(&rawBuffer->blocks[i & this->mask]);

	this->items->signal();

	return result;
}

bool IPCDataStream::wait_peek(size_t _sz, std::function<bool(void*)> _callback)
{
	if ((_sz == 0) || (_sz > sizeof(IPCDataBlock::data)))
	{
		DEBUGBREAK_ASSERT(0);
		return false;
	}

	while (!this->items->wait())
	{
		if (this->items->alerted()) {
			return false;
		}
	}

	std::size_t i = this->sharedHeader->nextItem;

	DEBUGBREAK_ASSERT((i & this->mask) < this->maxcap);

	auto rawBuffer = (IPCRawBuffer*)this->rawData;

	auto block = &rawBuffer->blocks[i & this->mask];

#ifdef _IPC_DEBUG_COOKIES
	DEBUGBREAK_ASSERT(block->cookie_begin == IPCDATABLOCK_DEBUG_COOKIE);
	DEBUGBREAK_ASSERT(block->cookie_end == IPCDATABLOCK_DEBUG_COOKIE);
#endif

	// Reserve the block only if the caller accepts its header. A rejected
	// header consumes a slot just like a malformed block.
	const auto size = block->sz;
	if (size >= _sz && size <= sizeof(IPCDataBlock::data))
	{
		try
		{
			if (_callback(block->data)) {
				return true;
			}
		}
		catch (...)
		{
			this->sharedHeader->nextItem++;
			this->slots->signal();
			throw;
		}
	}

	this->sharedHeader->nextItem++;
	this->slots->signal();
	return false;
}

bool IPCDataStream::wait_dequeue(uint8_t* _destination, size_t _sz, bool _peeked)
{
	auto raw_buffer = reinterpret_cast<IPCRawBuffer*>(this->rawData);
	while (_sz != 0)
	{
		if (!_peeked)
		{
			while (!this->items->wait())
			{
				if (this->items->alerted()) {
					return false;
				}
			}
		}

		const auto i = this->sharedHeader->nextItem++;
		auto block = &raw_buffer->blocks[i & this->mask];

#ifdef _IPC_DEBUG_COOKIES
		DEBUGBREAK_ASSERT(block->cookie_begin == IPCDATABLOCK_DEBUG_COOKIE);
		DEBUGBREAK_ASSERT(block->cookie_end == IPCDATABLOCK_DEBUG_COOKIE);
#endif

		// Each wait_write fills every block except possibly its last. Do not
		// truncate an oversized block or splice a short one into the next message.
		const auto expected = min(_sz, sizeof(IPCDataBlock::data));
		if (block->sz != expected)
		{
			this->slots->signal();
			return false;
		}

		if (_destination != nullptr)
		{
			memcpy(_destination, block->data, expected);
			_destination += expected;
		}

		this->slots->signal();
		_sz -= expected;
		_peeked = false;
	}

	return true;
}

bool IPCDataStream::wait_write(void* _data, size_t _sz)
{
	if (_data == nullptr || _sz == 0)
	{
		DEBUGBREAK_ASSERT(0);
		return false;
	}

	while (_sz != 0)
	{
		size_t written = 0;

		auto success = this->wait_enqueue(
			[_data, _sz, &written](IPCDataBlock* _block)->bool
			{
				DEBUGBREAK_ASSERT(_block != nullptr);
				DEBUGBREAK_ASSERT(_data != nullptr);
				DEBUGBREAK_ASSERT(_sz != 0);

#ifdef _IPC_DEBUG_COOKIES
				DEBUGBREAK_ASSERT(_block->cookie_begin == IPCDATABLOCK_DEBUG_COOKIE);
				DEBUGBREAK_ASSERT(_block->cookie_end == IPCDATABLOCK_DEBUG_COOKIE);
#endif
				written = min(_sz, sizeof(IPCDataBlock::data));

				memcpy(_block->data, _data, written);

				_block->sz = static_cast<decltype(IPCDataBlock::sz)>(written);

#ifdef _IPC_DEBUG_COOKIES
				DEBUGBREAK_ASSERT(_block->cookie_begin == IPCDATABLOCK_DEBUG_COOKIE);
				DEBUGBREAK_ASSERT(_block->cookie_end == IPCDATABLOCK_DEBUG_COOKIE);
#endif
				return true;
			}
		);

		if (!success) {
			return false;
		}

		_data = (uint8_t*)_data + written;

		_sz -= written;
	}

	return true;
}

bool IPCDataStream::wait_read(void* _data, size_t _sz, bool _peeked)
{
	if (_data == nullptr || _sz == 0)
	{
		DEBUGBREAK_ASSERT(0);
		return false;
	}

	return this->wait_dequeue(static_cast<uint8_t*>(_data), _sz, _peeked);
}

bool IPCDataStream::wait_consume(size_t _sz)
{
	if (_sz == 0)
	{
		DEBUGBREAK_ASSERT(0);
		return false;
	}

	return this->wait_dequeue(nullptr, _sz, false);
}

//
// IPCBase
//

IPCBase::IPCBase(void)
{
	this->smem_sz = 0;

	this->smem_handle = NULL;

	this->smem_ptr = nullptr;

	this->data_stream = nullptr;
}

IPCBase::~IPCBase(void)
{
	if (this->data_stream != nullptr)
	{
		delete this->data_stream;

		this->data_stream = nullptr;
	}

	if (this->smem_ptr != nullptr)
	{
		if (UnmapViewOfFile(this->smem_ptr) == FALSE) {
			DEBUGBREAK_ASSERT(0);
		}

		this->smem_ptr = nullptr;
	}

	if (this->smem_handle != NULL)
	{
		if (CloseHandle(this->smem_handle) == FALSE) {
			DEBUGBREAK_ASSERT(0);
		}

		this->smem_handle = NULL;
	}
}
