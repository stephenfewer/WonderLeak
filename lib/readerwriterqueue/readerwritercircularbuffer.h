// ©2020 Cameron Desrochers.
// Distributed under the simplified BSD license (see the license file that
// should have come with this header).

// Provides a C++11 implementation of a single-producer, single-consumer wait-free concurrent
// circular buffer (fixed-size queue).

#pragma once

#include <utility>
#include <chrono>
#include <memory>
#include <cstdlib>
#include <cstdint>
#include <cassert>

// Note that this implementation is fully modern C++11 (not compatible with old MSVC versions)
// but we still include atomicops.h for its LightweightSemaphore implementation.
#include "atomicops.h"

#ifndef MOODYCAMEL_CACHE_LINE_SIZE
#define MOODYCAMEL_CACHE_LINE_SIZE 64
#endif

namespace moodycamel {

	typedef struct _CircularBufferSharedHeader
	{
		// sf: we make use uint32_t instead of std::size_t as we may be sharing across processes of different archs.

		alignas(MOODYCAMEL_CACHE_LINE_SIZE) volatile std::uint32_t nextSlot; // index of next free slot to enqueue into

		alignas(MOODYCAMEL_CACHE_LINE_SIZE) volatile std::uint32_t nextItem; // index of next element to dequeue from

		alignas(MOODYCAMEL_CACHE_LINE_SIZE) weak_atomic<spsc_sema::LightweightSemaphore::ssize_t> countSlots;

		alignas(MOODYCAMEL_CACHE_LINE_SIZE) weak_atomic<spsc_sema::LightweightSemaphore::ssize_t> countItems;

		_CircularBufferSharedHeader(std::size_t _capacity)
		{
			nextSlot = 0;
			nextItem = 0;
			countSlots = static_cast<spsc_sema::LightweightSemaphore::ssize_t>(_capacity);
			countItems = 0;
		}

	} CircularBufferSharedHeader;

	static_assert((offsetof(_CircularBufferSharedHeader, nextSlot) % MOODYCAMEL_CACHE_LINE_SIZE) == 0, "_CircularBufferSharedHeader::nextSlot should be cache line aligned");
	static_assert((offsetof(_CircularBufferSharedHeader, nextItem) % MOODYCAMEL_CACHE_LINE_SIZE) == 0, "_CircularBufferSharedHeader::nextItem should be cache line aligned");
	static_assert((offsetof(_CircularBufferSharedHeader, countSlots) % MOODYCAMEL_CACHE_LINE_SIZE) == 0, "_CircularBufferSharedHeader::countSlots should be cache line aligned");
	static_assert((offsetof(_CircularBufferSharedHeader, countItems) % MOODYCAMEL_CACHE_LINE_SIZE) == 0, "_CircularBufferSharedHeader::countItems should be cache line aligned");

	template<typename T>
	class BlockingReaderWriterCircularBuffer
	{
	public:
		typedef T value_type;

	public:
		explicit BlockingReaderWriterCircularBuffer(std::size_t _capacity, char* _rawData, const wchar_t* _slots_sema_name, const wchar_t* _items_sema_name)
			: maxcap(_capacity), mask(), rawData(_rawData), data(), sharedHeader(nullptr), slots(nullptr), items(nullptr)
		{
			// Round capacity up to power of two to compute modulo mask.
			// Adapted from http://graphics.stanford.edu/~seander/bithacks.html#RoundUpPowerOf2
			--_capacity;
			_capacity |= _capacity >> 1;
			_capacity |= _capacity >> 2;
			_capacity |= _capacity >> 4;
			for (std::size_t i = 1; i < sizeof(std::size_t); i <<= 1)
				_capacity |= _capacity >> (i << 3);
			mask = _capacity++;

			data = align_for<T>(rawData + sizeof(CircularBufferSharedHeader));

			sharedHeader = (CircularBufferSharedHeader*)rawData;

			slots.reset(new spsc_sema::LightweightSemaphore(&sharedHeader->countSlots, _slots_sema_name));

			items.reset(new spsc_sema::LightweightSemaphore(&sharedHeader->countItems, _items_sema_name));
		}

		BlockingReaderWriterCircularBuffer(BlockingReaderWriterCircularBuffer&& other)
			: maxcap(0), mask(0), rawData(nullptr), data(nullptr), sharedHeader(nullptr), slots(nullptr), items(nullptr)
		{
			swap(other);
		}

		BlockingReaderWriterCircularBuffer(BlockingReaderWriterCircularBuffer const&) = delete;

		// Note: The queue should not be accessed concurrently while it's
		// being deleted. It's up to the user to synchronize this.
		~BlockingReaderWriterCircularBuffer()
		{
			for (std::size_t i = 0, n = items->availableApprox(); i != n; ++i)
				reinterpret_cast<T*>(data)[(sharedHeader->nextItem + i) & mask].~T();
			// sf: we dont own rawData so we dont free it.
		}

		BlockingReaderWriterCircularBuffer& operator=(BlockingReaderWriterCircularBuffer&& other) noexcept
		{
			swap(other);
			return *this;
		}

		BlockingReaderWriterCircularBuffer& operator=(BlockingReaderWriterCircularBuffer const&) = delete;

		// Swaps the contents of this buffer with the contents of another.
		// Not thread-safe.
		void swap(BlockingReaderWriterCircularBuffer& other) noexcept
		{
			std::swap(maxcap, other.maxcap);
			std::swap(mask, other.mask);
			std::swap(sharedHeader, other.sharedHeader);
			std::swap(rawData, other.rawData);
			std::swap(data, other.data);
			std::swap(slots, other.slots);
			std::swap(items, other.items);
		}

		// Enqueues a single item (by copying it).
		// Fails if not enough room to enqueue.
		// Thread-safe when called by producer thread.
		// No exception guarantee (state will be corrupted) if constructor of T throws.
		bool try_enqueue(T const& item)
		{
			if (!slots->tryWait())
				return false;
			inner_enqueue(item);
			return true;
		}

		// Enqueues a single item (by moving it, if possible).
		// Fails if not enough room to enqueue.
		// Thread-safe when called by producer thread.
		// No exception guarantee (state will be corrupted) if constructor of T throws.
		bool try_enqueue(T&& item)
		{
			if (!slots->tryWait())
				return false;
			inner_enqueue(std::move(item));
			return true;
		}

		// Blocks the current thread until there's enough space to enqueue the given item,
		// then enqueues it (via copy).
		// Thread-safe when called by producer thread.
		// No exception guarantee (state will be corrupted) if constructor of T throws.
		bool wait_enqueue(T const& item)
		{
			while (!slots->wait())
			{
				if (slots->alerted())
					return false;
			}
			inner_enqueue(item);
			return true;
		}

		// Blocks the current thread until there's enough space to enqueue the given item,
		// then enqueues it (via move, if possible).
		// Thread-safe when called by producer thread.
		// No exception guarantee (state will be corrupted) if constructor of T throws.
		bool wait_enqueue(T&& item)
		{
			while (!slots->wait())
			{
				if (slots->alerted())
					return false;
			}
			inner_enqueue(std::move(item));
			return true;
		}

		// Blocks the current thread until there's enough space to enqueue the given item,
		// or the timeout expires. Returns false without enqueueing the item if the timeout
		// expires, otherwise enqueues the item (via copy) and returns true.
		// Thread-safe when called by producer thread.
		// No exception guarantee (state will be corrupted) if constructor of T throws.
		bool wait_enqueue_timed(T const& item, std::int64_t timeout_usecs)
		{
			if (!slots->wait(timeout_usecs))
				return false;
			inner_enqueue(item);
			return true;
		}

		// Blocks the current thread until there's enough space to enqueue the given item,
		// or the timeout expires. Returns false without enqueueing the item if the timeout
		// expires, otherwise enqueues the item (via move, if possible) and returns true.
		// Thread-safe when called by producer thread.
		// No exception guarantee (state will be corrupted) if constructor of T throws.
		bool wait_enqueue_timed(T&& item, std::int64_t timeout_usecs)
		{
			if (!slots->wait(timeout_usecs))
				return false;
			inner_enqueue(std::move(item));
			return true;
		}

		// Blocks the current thread until there's enough space to enqueue the given item,
		// or the timeout expires. Returns false without enqueueing the item if the timeout
		// expires, otherwise enqueues the item (via copy) and returns true.
		// Thread-safe when called by producer thread.
		// No exception guarantee (state will be corrupted) if constructor of T throws.
		template<typename Rep, typename Period>
		inline bool wait_enqueue_timed(T const& item, std::chrono::duration<Rep, Period> const& timeout)
		{
			return wait_enqueue_timed(item, std::chrono::duration_cast<std::chrono::microseconds>(timeout).count());
		}

		// Blocks the current thread until there's enough space to enqueue the given item,
		// or the timeout expires. Returns false without enqueueing the item if the timeout
		// expires, otherwise enqueues the item (via move, if possible) and returns true.
		// Thread-safe when called by producer thread.
		// No exception guarantee (state will be corrupted) if constructor of T throws.
		template<typename Rep, typename Period>
		inline bool wait_enqueue_timed(T&& item, std::chrono::duration<Rep, Period> const& timeout)
		{
			return wait_enqueue_timed(std::move(item), std::chrono::duration_cast<std::chrono::microseconds>(timeout).count());
		}

		// Attempts to dequeue a single item.
		// Returns false if the buffer is empty.
		// Thread-safe when called by consumer thread.
		// No exception guarantee (state will be corrupted) if assignment operator of U throws.
		template<typename U>
		bool try_dequeue(U& item)
		{
			if (!items->tryWait())
				return false;
			inner_dequeue(item);
			return true;
		}

		// Blocks the current thread until there's something to dequeue, then dequeues it.
		// Thread-safe when called by consumer thread.
		// No exception guarantee (state will be corrupted) if assignment operator of U throws.
		template<typename U>
		bool wait_dequeue(U& item)
		{
			while (!items->wait())
			{
				if (items->alerted())
					return false;
			}
			inner_dequeue(item);
			return true;
		}

		// Blocks the current thread until either there's something to dequeue
		// or the timeout expires. Returns false without setting `item` if the
		// timeout expires, otherwise assigns to `item` and returns true.
		// Thread-safe when called by consumer thread.
		// No exception guarantee (state will be corrupted) if assignment operator of U throws.
		template<typename U>
		bool wait_dequeue_timed(U& item, std::int64_t timeout_usecs)
		{
			if (!items->wait(timeout_usecs))
				return false;
			inner_dequeue(item);
			return true;
		}

		// Blocks the current thread until either there's something to dequeue
		// or the timeout expires. Returns false without setting `item` if the
		// timeout expires, otherwise assigns to `item` and returns true.
		// Thread-safe when called by consumer thread.
		// No exception guarantee (state will be corrupted) if assignment operator of U throws.
		template<typename U, typename Rep, typename Period>
		inline bool wait_dequeue_timed(U& item, std::chrono::duration<Rep, Period> const& timeout)
		{
			return wait_dequeue_timed(item, std::chrono::duration_cast<std::chrono::microseconds>(timeout).count());
		}

		// Returns a (possibly outdated) snapshot of the total number of elements currently in the buffer.
		// Thread-safe.
		inline std::size_t size_approx() const
		{
			return items->availableApprox();
		}

		// Returns the maximum number of elements that this circular buffer can hold at once.
		// Thread-safe.
		inline std::size_t max_capacity() const
		{
			return maxcap;
		}

	private:
		template<typename U>
		void inner_enqueue(U&& item)
		{
			std::size_t i = sharedHeader->nextSlot++;
			new (reinterpret_cast<T*>(data) + (i & mask)) T(std::forward<U>(item));
			items->signal();
		}

		template<typename U>
		void inner_dequeue(U& item)
		{
			std::size_t i = sharedHeader->nextItem++;
			T& element = reinterpret_cast<T*>(data)[i & mask];
			item = std::move(element);
			element.~T();
			slots->signal();
		}

	protected:

		template<typename U>
		static inline char* align_for(char* ptr)
		{
			const std::size_t alignment = std::alignment_of<U>::value;
			return ptr + (alignment - (reinterpret_cast<std::uintptr_t>(ptr) % alignment)) % alignment;
		}

		std::size_t maxcap;                           // actual (non-power-of-two) capacity
		std::size_t mask;                             // circular buffer capacity mask (for cheap modulo)
		CircularBufferSharedHeader* sharedHeader;     // sf: pointer to the shared memory header for producer/consumer processes.
		char* rawData;                                // raw circular buffer memory
		char* data;                                   // circular buffer memory aligned to element alignment
		std::unique_ptr<spsc_sema::LightweightSemaphore> slots;  // number of slots currently free
		std::unique_ptr<spsc_sema::LightweightSemaphore> items;  // number of elements currently enqueued
	};

}
