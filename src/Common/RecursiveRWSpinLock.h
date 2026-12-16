#pragma once

#include "RWSpinLock.h"

namespace folly
{
	// This is a recursive version of folly::RWSpinLock so if a thread already
	// has the write lock, it can recursively get the read/write lock multiple
	// times with no blocking. If a thread only has the read lock, it can recursively 
	// get the read lock multiple times (this is how RWSpinLock already works) but
	// it will never be able to get the write lock. So this case must only ever 
	// try_lock() as lock() will deadlock.
	class FOLLY_NODISCARD RecursiveRWSpinLock : protected RWSpinLock
	{
		static constexpr uint32_t InvalidThreadId = UINT32_MAX;

	public:

		constexpr RecursiveRWSpinLock(void) : RWSpinLock(), writer_tid(InvalidThreadId), writer_count(0) { }

		~RecursiveRWSpinLock(void) = default;

		RecursiveRWSpinLock(const RecursiveRWSpinLock& _other) = delete; // delete copy constructor.

		RecursiveRWSpinLock& operator=(const RecursiveRWSpinLock& _other) = delete; // delete copy operator.

		RecursiveRWSpinLock(RecursiveRWSpinLock&& _other) = delete; // delete move constructor.

		RecursiveRWSpinLock& operator=(RecursiveRWSpinLock&& _other) = delete; // delete move operator.

		// Note: If the current thread already has the read lock, this will deadlock.
		void lock(void)
		{
			auto tid = GetCurrentThreadId();

			// If our thread already has the write lock, just increment the counter
			// otherwise we need to acquire it (blocking).

			if (this->writer_tid.load(std::memory_order_relaxed) != tid)
			{
				RWSpinLock::lock();

				this->writer_tid.store(tid, std::memory_order_relaxed);

				DEBUGBREAK_ASSERT(this->writer_count == 0);
			}

			this->writer_count++;
		}

		bool try_lock(void)
		{
			auto tid = GetCurrentThreadId();

			if (this->writer_tid.load(std::memory_order_relaxed) != tid)
			{
				if (!RWSpinLock::try_lock()) {
					return false;
				}

				this->writer_tid.store(tid, std::memory_order_relaxed);

				DEBUGBREAK_ASSERT(this->writer_count == 0);
			}

			this->writer_count++;

			return true;
		}

		void unlock(void)
		{
			DEBUGBREAK_ASSERT(this->writer_tid.load(std::memory_order_relaxed) == GetCurrentThreadId());

			DEBUGBREAK_ASSERT(this->writer_count >= 1);

			DEBUGBREAK_ASSERT((this->bits() & RWSpinLock::WRITER) == RWSpinLock::WRITER);

			if (--this->writer_count == 0)
			{
				this->writer_tid.store(InvalidThreadId, std::memory_order_relaxed);

				RWSpinLock::unlock();
			}
		}

		void lock_shared(void)
		{
			if (this->writer_tid.load(std::memory_order_relaxed) == GetCurrentThreadId()) {
				return;
			}

			RWSpinLock::lock_shared();
		}

		void unlock_shared(void)
		{
			if (this->writer_tid.load(std::memory_order_relaxed) == GetCurrentThreadId()) {
				return;
			}

			// The WRITER cannot be set if we had the read lock, if our thread has the write
			// lock, lock_shared() would have simply returned.
			DEBUGBREAK_ASSERT((this->bits() & RWSpinLock::WRITER) != RWSpinLock::WRITER);

			RWSpinLock::unlock_shared();
		}

		class FOLLY_NODISCARD ReadHolder
		{
		public:

			explicit ReadHolder(RecursiveRWSpinLock& _lock) : lock(_lock) {
				this->lock.lock_shared();
			}

			~ReadHolder(void) {
				this->lock.unlock_shared();
			}

			ReadHolder(const ReadHolder& other) = delete; // delete copy constructor.

			ReadHolder& operator=(const ReadHolder& other) = delete; // delete copy operator.

			ReadHolder(ReadHolder&& _other) = delete; // delete move constructor.

			ReadHolder& operator=(ReadHolder&& _other) = delete; // delete move operator.

		private:
			RecursiveRWSpinLock& lock;
		};

		class FOLLY_NODISCARD WriteHolder
		{
		public:

			explicit WriteHolder(RecursiveRWSpinLock& _lock) : lock(_lock) {
				this->lock.lock();
			}

			~WriteHolder(void) {
				this->lock.unlock();
			}

			WriteHolder(const WriteHolder& other) = delete; // delete copy constructor.

			WriteHolder& operator=(const WriteHolder& other) = delete; // delete copy operator.

			WriteHolder(WriteHolder&& _other) = delete; // delete move constructor.

			WriteHolder& operator=(WriteHolder&& _other) = delete; // delete move operator.

		private:
			RecursiveRWSpinLock& lock;
		};

	private:

		// Recursion checks run before acquiring the lock. RWSpinLock provides
		// the acquire/release ordering for the protected data and writer_count.
		std::atomic<uint32_t> writer_tid;

		uint32_t writer_count;
	};
}
