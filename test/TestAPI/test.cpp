#include "../../src/Common/pch.h"
#include "../../src/WonderLeakAPI.h"
#include "../test_main.h"
#include <thread>

// Set profile_only as we need the profiler present to access the API.
// 
// [TEST-CONFIG-BEGIN] @option=profile_only @usertype="TestHeap1;TestHandles1" @snapshots=5 [TEST-CONFIG-END]

void TESTCASE_API API_TestSetThreadName(void)
{
	RELEASE_ASSERT(WonderLeakAPI_SetThreadNameA("") == WONDERLEAK_API_FAILURE);

	RELEASE_ASSERT(WonderLeakAPI_SetThreadNameW(L"") == WONDERLEAK_API_FAILURE);

	RELEASE_ASSERT(WonderLeakAPI_SetThreadNameA("APITest") == WONDERLEAK_API_SUCCESS);

	RELEASE_ASSERT(WonderLeakAPI_SetThreadNameW(L"APITest") == WONDERLEAK_API_SUCCESS);
}

userheap_id user_heap1 = WonderLeakAPI_UserHeapCreateA("TestHeap1");

void TESTCASE_API API_TestUserHeapAllocateFree(void)
{
	RELEASE_ASSERT(user_heap1 != nullptr);

	// [TEST-BEGIN] @name="API_TestUserHeapAllocateFree" @type="TestHeap1" @line=~3 @sz=32 @falsepositive [TEST-END]
	auto ptr1 = WonderLeakAPI_UserHeapAllocate(user_heap1, 32);

	RELEASE_ASSERT(ptr1 != nullptr);

	RELEASE_ASSERT(WonderLeakAPI_UserHeapSize(user_heap1, ptr1) == 32);

	WonderLeakAPI_UserHeapFree(user_heap1, ptr1);
}

void TESTCASE_API API_TestUserHeapAllocateNoFree(void)
{
	RELEASE_ASSERT(user_heap1 != nullptr);

	// [TEST-BEGIN] @name="API_TestUserHeapAllocateNoFree" @type="TestHeap1" @line=~3 @sz=32 [TEST-END]
	auto ptr1 = WonderLeakAPI_UserHeapAllocate(user_heap1, 32);

	RELEASE_ASSERT(ptr1 != nullptr);

	RELEASE_ASSERT(WonderLeakAPI_UserHeapSize(user_heap1, ptr1) == 32);
}

void TESTCASE_API API_TestUserHeapAllocateNoFreeIgnore(void)
{
	RELEASE_ASSERT(user_heap1 != nullptr);

	// [TEST-BEGIN] @name="API_TestUserHeapAllocateNoFreeIgnore" @type="TestHeap1" @line=~3 @sz=32 @falsepositive [TEST-END]
	auto ptr1 = WonderLeakAPI_UserHeapAllocate(user_heap1, 32);

	RELEASE_ASSERT(ptr1 != nullptr);

	RELEASE_ASSERT(WonderLeakAPI_UserHeapSize(user_heap1, ptr1) == 32);

	RELEASE_ASSERT(WonderLeakAPI_IgnoreHeapAllocation(ptr1) == WONDERLEAK_API_SUCCESS);
}

void TESTCASE_API API_TestUserHeapReAllocateFree(void)
{
	RELEASE_ASSERT(user_heap1 != nullptr);

	// [TEST-BEGIN] @name="API_TestUserHeapReAllocateFree" @type="TestHeap1" @line=~3 @sz=32 @falsepositive [TEST-END]
	auto ptr1 = WonderLeakAPI_UserHeapAllocate(user_heap1, 32);

	RELEASE_ASSERT(ptr1 != nullptr);

	RELEASE_ASSERT(WonderLeakAPI_UserHeapSize(user_heap1, ptr1) == 32);

	// [TEST-BEGIN] @name="API_TestUserHeapReAllocateFree" @type="TestHeap1" @line=~3 @sz=64 @falsepositive [TEST-END]
	auto ptr2 = WonderLeakAPI_UserHeapReAllocate(user_heap1, ptr1, 64);

	RELEASE_ASSERT(ptr2 != nullptr);

	RELEASE_ASSERT(WonderLeakAPI_UserHeapSize(user_heap1, ptr2) == 64);

	WonderLeakAPI_UserHeapFree(user_heap1, ptr2);
}

void TESTCASE_API API_TestUserHeapReAllocateNoFree(void)
{
	RELEASE_ASSERT(user_heap1 != nullptr);

	// [TEST-BEGIN] @name="API_TestUserHeapReAllocateNoFree" @type="TestHeap1" @line=~3 @sz=32 @falsepositive [TEST-END]
	auto ptr1 = WonderLeakAPI_UserHeapAllocate(user_heap1, 32);

	RELEASE_ASSERT(ptr1 != nullptr);

	RELEASE_ASSERT(WonderLeakAPI_UserHeapSize(user_heap1, ptr1) == 32);

	// [TEST-BEGIN] @name="API_TestUserHeapReAllocateNoFree" @type="TestHeap1" @line=~3 @sz=64 [TEST-END]
	auto ptr2 = WonderLeakAPI_UserHeapReAllocate(user_heap1, ptr1, 64);

	RELEASE_ASSERT(ptr2 != nullptr);

	RELEASE_ASSERT(WonderLeakAPI_UserHeapSize(user_heap1, ptr2) == 64);
}

userhandles_id user_handles1 = WonderLeakAPI_UserHandlesCreateA("TestHandles1");

#define TEST_HANDLE1		((void*)0x41414141)
#define TEST_HANDLE2		((void*)0x42424242)

void TESTCASE_API API_TestSnapshot(void)
{
	RELEASE_ASSERT(user_handles1 != SIZE_MAX);

	// Each filtered snapshot must skip one live handle without sending a blank IPC record.
	DWORD worker_tid = 0;
	std::thread worker([&worker_tid]()
	{
		worker_tid = GetCurrentThreadId();
		// [TEST-BEGIN] @name="API_TestSnapshot" @type="TestHandles1" @line=~3 @falsepositive [TEST-END]
		WonderLeakAPI_UserHandlesAllocate(user_handles1, TEST_HANDLE1);
	});
	worker.join();

	// [TEST-BEGIN] @name="API_TestSnapshot" @type="TestHandles1" @line=~3 @falsepositive [TEST-END]
	WonderLeakAPI_UserHandlesAllocate(user_handles1, TEST_HANDLE2);

	RELEASE_ASSERT(WonderLeakAPI_SnapshotA("Snapshot 1", WONDERLEAK_TID_CURRENT) == WONDERLEAK_API_SUCCESS);
	RELEASE_ASSERT(WonderLeakAPI_SnapshotW(L"Snapshot 2", worker_tid) == WONDERLEAK_API_SUCCESS);

	WonderLeakAPI_UserHandlesFree(user_handles1, TEST_HANDLE1);
	WonderLeakAPI_UserHandlesFree(user_handles1, TEST_HANDLE2);
}

void TESTCASE_API API_TestConcurrentSnapshots(void)
{
	auto start = CreateEventW(nullptr, TRUE, FALSE, nullptr);
	RELEASE_ASSERT(start != nullptr);
	std::thread worker([start]()
	{
		RELEASE_ASSERT(WaitForSingleObject(start, INFINITE) == WAIT_OBJECT_0);
		RELEASE_ASSERT(WonderLeakAPI_SnapshotW(L"Worker") == WONDERLEAK_API_SUCCESS);
	});

	RELEASE_ASSERT(SetEvent(start) != FALSE);
	RELEASE_ASSERT(WonderLeakAPI_SnapshotW(L"Main") == WONDERLEAK_API_SUCCESS);
	worker.join();
	RELEASE_ASSERT(CloseHandle(start) != FALSE);
}

void TESTCASE_API API_TestUserHandleAllocateFree(void)
{
	RELEASE_ASSERT(user_handles1 != SIZE_MAX);
	RELEASE_ASSERT(WonderLeakAPI_UserHandlesCreateA("") == SIZE_MAX);
	RELEASE_ASSERT(WonderLeakAPI_UserHandlesCreateW(nullptr) == SIZE_MAX);

	// [TEST-BEGIN] @name="API_TestUserHandleAllocateFree" @type="TestHandles1" @line=~3 @falsepositive [TEST-END]
	WonderLeakAPI_UserHandlesAllocate(user_handles1, TEST_HANDLE1);

	WonderLeakAPI_UserHandlesFree(user_handles1, TEST_HANDLE1);
}

// MSVC wants to tail call optimize the call to WonderLeakAPI_UserHandlesAllocate, which breaks our
// expected backtrace, so disable all optimizations here.
WONDERLEAK_BEGIN_NO_OPTIMIZE

void TESTCASE_API API_TestUserHandleAllocateNoFree(void)
{
	RELEASE_ASSERT(user_handles1 != SIZE_MAX);

	// [TEST-BEGIN] @name="API_TestUserHandleAllocateNoFree" @type="TestHandles1" @line=~3 [TEST-END]
	WonderLeakAPI_UserHandlesAllocate(user_handles1, TEST_HANDLE2);
}

WONDERLEAK_END_NO_OPTIMIZE

void TESTCASE_API API_TestUserHandleAllocateFreeMany(void)
{
	RELEASE_ASSERT(user_handles1 != SIZE_MAX);

	for (size_t i = 0; i < 10000; i++)
	{
		// [TEST-BEGIN] @name="API_TestUserHandleAllocateFreeMany" @type="TestHandles1" @line=~3 @falsepositive [TEST-END]
		WonderLeakAPI_UserHandlesAllocate(user_handles1, (void*)(0x40000000 + i));
	}

	for (size_t i = 0; i < 10000; i++) {
		WonderLeakAPI_UserHandlesFree(user_handles1, (void*)(0x40000000 + i));
	}
}

void TESTCASE_API API_TestUserHandleDuplicate(void)
{
	RELEASE_ASSERT(user_handles1 != SIZE_MAX);

	// [TEST-BEGIN] @name="API_TestUserHandleDuplicate" @type="TestHandles1" @line=~3 @falsepositive [TEST-END]
	WonderLeakAPI_UserHandlesAllocate(user_handles1, TEST_HANDLE1);
	WonderLeakAPI_UserHandlesAllocate(user_handles1, TEST_HANDLE1);
	WonderLeakAPI_UserHandlesFree(user_handles1, TEST_HANDLE1);
}

// 
//
//

const TESTCASE_ARRAY testcases[] = {
	TC(API_TestSnapshot),
	TC(API_TestConcurrentSnapshots),
	TC(API_TestSetThreadName),
	TC(API_TestUserHeapAllocateFree),
	TC(API_TestUserHeapAllocateNoFree),
	TC(API_TestUserHeapAllocateNoFreeIgnore),
	TC(API_TestUserHeapReAllocateFree),
	TC(API_TestUserHeapReAllocateNoFree),
	TC(API_TestUserHandleAllocateFree),
	TC(API_TestUserHandleAllocateNoFree),
	TC(API_TestUserHandleAllocateFreeMany),
	TC(API_TestUserHandleDuplicate),
	// End.
	TC_END
};
